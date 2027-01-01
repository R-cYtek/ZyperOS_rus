// Card Backup, for a computer with one card reader: the old card copied
// whole to a folder on this computer, then read from there, so the ZyperOS
// card can go in its place. Every file is copied through a .part, and read
// back against the checksum taken as it was read from the card; the backup
// is the old card's only when every file matches. Each file keeps its date:
// the newer of two saves is told by it (migsource.rs, dated). A note in the folder
// (NOTE) marks it as one of these, so deleting it afterwards can only ever
// delete a backup this made.

use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};

use serde::Serialize;
use sha2::{Digest, Sha256};

use crate::migsource::{dated, noting, unread, Entry, Reader, Source, Unread, GONE, NO_NAME};

/// The note a backup folder holds: a line saying what it is, then the card's
/// links and the files no file here can be named as, one a line (LEFT),
/// which are not in the backup
pub const NOTE: &str = ".zyperos-card-backup";
const LEFT: &str = "left out: ";
/// The most bytes of a note read: some ten thousand lines. A larger file under its name is not a note
const NOTE_MOST: u64 = 1 << 20;

#[derive(Serialize, Clone, Debug)]
pub struct Backup {
    pub path: PathBuf,
    pub files: u32,
    pub bytes: u64,
}

fn left_in(note: &str) -> Vec<String> {
    note.lines().filter_map(|l| l.strip_prefix(LEFT)).map(str::to_string).collect()
}

/// What a backup's note says was left out, by its path on the card; none for a
/// source that is no backup, or a backup from before they were named
pub fn left_out_of(r: &Reader) -> Vec<String> {
    if !r.entries("").unwrap_or_default().iter().any(|(e, link)| e.name == NOTE && !e.dir && !link && e.bytes <= NOTE_MOST) {
        return Vec::new();
    }
    let note = r.read(NOTE).unwrap_or_else(|e| {
        log_line!("the backup's note: {e}");
        Vec::new()
    });
    left_in(&String::from_utf8_lossy(&note))
}

/// Every file in the source, from its top, by its path: folders to 32
/// down. The ._ files macOS leaves are left out (migsource.rs). And its
/// links, by their paths: a system's settings partition is full of them
/// (ROCKNIX's .config, from its first start), to its own places, most not on
/// the card. What one on the card points to is there under its own name
fn all_files(r: &Reader) -> (Vec<(String, Entry)>, Vec<String>) {
    let mut out = Vec::new();
    let mut links = Vec::new();
    let mut stack = vec![(String::new(), 0usize)];
    while let Some((dir, d)) = stack.pop() {
        let Some(names) = r.entries(&dir) else {
            unread(&dir, GONE);
            continue;
        };
        for (e, link) in names {
            let p = if dir.is_empty() { e.name.clone() } else { format!("{dir}/{}", e.name) };
            if link {
                links.push(p);
            } else if e.dir {
                if d < 32 {
                    stack.push((p, d + 1));
                }
            } else {
                out.push((p, e));
            }
        }
    }
    out.sort_by(|a, b| a.0.cmp(&b.0));
    links.sort();
    (out, links)
}

/// What a backup leaves out and lists: the links, and each file or folder whose name nothing here can have (on
/// Windows a paired controller's folder, named by its address with colons in it, is one). The rest of what was
/// missed stops it
fn to_leave(mut links: Vec<String>, missed: Vec<Unread>) -> (Vec<String>, Vec<Unread>) {
    let (names, missed): (Vec<_>, Vec<_>) = missed.into_iter().partition(|m| m.why == NO_NAME);
    links.extend(names.into_iter().map(|m| m.path));
    links.sort();
    (links, missed)
}

/// The free bytes there would be in folder `dir`, whether it's there yet or
/// not: those of the nearest folder over it that is
pub fn free_for(dir: &Path) -> Option<u64> {
    dir.ancestors().find(|d| d.is_dir()).and_then(crate::portmaster::free_bytes)
}

/// Whether `dir` is on what the backup is read from: a card can't be backed up to itself
pub fn on_source(src: &Source, dir: &Path) -> bool {
    match src {
        Source::Folder { path } => {
            let real = |p: &Path| p.canonicalize().unwrap_or_else(|_| p.to_path_buf());
            real(dir).starts_with(real(path))
        }
        Source::Split { games, linux } => on_source(games, dir) || on_source(linux, dir),
        Source::Ext4 { .. } | Source::Exfat { .. } => false,
    }
}
pub const ON_SOURCE: &str = "That folder is on the card being backed up. Choose a folder somewhere else.";

/// The largest file a FAT drive holds
const FAT_MOST: u64 = u32::MAX as u64;

/// Whether `dir`, or the nearest folder over it that is there, is on a FAT drive
#[cfg(any(target_os = "macos", target_os = "linux"))]
fn fat(dir: &Path) -> bool {
    use std::os::unix::ffi::OsStrExt;
    let Some(c) = dir.ancestors().find(|d| d.is_dir()).and_then(|d| std::ffi::CString::new(d.as_os_str().as_bytes()).ok()) else { return false };
    // SAFETY: statfs fills the struct it is given from a NUL-terminated path
    let mut st: libc::statfs = unsafe { std::mem::zeroed() };
    if unsafe { libc::statfs(c.as_ptr(), &mut st) } != 0 {
        return false;
    }
    #[cfg(target_os = "macos")]
    // SAFETY: the kernel's own NUL-terminated name
    return unsafe { std::ffi::CStr::from_ptr(st.f_fstypename.as_ptr()) }.to_bytes() == b"msdos";
    // (MSDOS_SUPER_MAGIC)
    #[cfg(target_os = "linux")]
    return st.f_type as i64 == 0x4d44;
}
#[cfg(windows)]
fn fat(dir: &Path) -> bool {
    use std::os::windows::ffi::OsStrExt;
    use windows::core::PCWSTR;
    use windows::Win32::Storage::FileSystem::{GetVolumeInformationW, GetVolumePathNameW};
    let Some(d) = dir.ancestors().find(|d| d.is_dir()) else { return false };
    let wide: Vec<u16> = d.as_os_str().encode_wide().chain(Some(0)).collect();
    let (mut root, mut name) = ([0u16; 512], [0u16; 64]);
    // SAFETY: NUL-terminated paths and buffers to fill
    if unsafe { GetVolumePathNameW(PCWSTR(wide.as_ptr()), &mut root) }.is_err()
        || unsafe { GetVolumeInformationW(PCWSTR(root.as_ptr()), None, None, None, None, Some(&mut name)) }.is_err()
    {
        return false;
    }
    String::from_utf16_lossy(&name).starts_with("FAT")
}

/// A size as the page says it: "3.2 GB", "540 MB"
fn size_text(b: u64) -> String {
    if b >= 1_000_000_000 {
        format!("{:.1} GB", b as f64 / 1e9)
    } else {
        format!("{} MB", b.div_ceil(1_000_000))
    }
}

/// A writer that takes a checksum of what goes through it
struct Hashing<W> {
    inner: W,
    hash: Sha256,
}

impl<W: Write> Write for Hashing<W> {
    fn write(&mut self, buf: &[u8]) -> std::io::Result<usize> {
        let n = self.inner.write(buf)?;
        self.hash.update(&buf[..n]);
        Ok(n)
    }
    fn flush(&mut self) -> std::io::Result<()> {
        self.inner.flush()
    }
}

fn sha_of(p: &Path) -> Result<Vec<u8>, String> {
    let mut f = std::fs::File::open(p).map_err(|e| format!("{}: {e}", p.display()))?;
    let mut h = Sha256::new();
    let mut buf = vec![0u8; 1 << 20];
    loop {
        let n = f.read(&mut buf).map_err(|e| format!("{}: {e}", p.display()))?;
        if n == 0 {
            return Ok(h.finalize().to_vec());
        }
        h.update(&buf[..n]);
    }
}

/// The source copied into a new folder `name` in `parent`. `progress`:
/// bytes copied and checked, of all (each counted twice: copied, then
/// checked). Stopped: the folder is deleted, nothing half left. A folder of
/// the source that can't be read stops it before it begins, as what is in it
/// would be missing from a backup that says it is whole
pub fn backup(src: &Source, parent: &Path, name: &str, progress: &mut dyn FnMut(u64, u64), stop: &AtomicBool)
              -> Result<Backup, String> {
    if on_source(src, parent) {
        return Err(ON_SOURCE.into());
    }
    let r = Reader::open(src)?;
    let ((files, links), missed) = noting(|| all_files(&r));
    let (left, missed) = to_leave(links, missed);
    if card_gone(src) {
        return Err(CARD_GONE.into());
    }
    if let Some(m) = missed.first() {
        // (each a whole message, which a language says in its own order)
        return Err(match (m.path.as_str(), missed.len() - 1) {
            ("/", 0) => format!("The card could not be read, so no backup was made: {}.", m.why),
            ("/", more) => format!("The card could not be read, nor {more} more, so no backup was made: {}.", m.why),
            (path, 0) => format!("\u{201c}{path}\u{201d} on the card could not be read, so no backup was made: {}.", m.why),
            (path, more) => format!("\u{201c}{path}\u{201d} on the card could not be read, nor {more} more, so no backup was made: {}.", m.why),
        });
    }
    if let Some((name, _)) = files.iter().find(|(_, e)| e.bytes > FAT_MOST).filter(|_| fat(parent)) {
        return Err(format!("{name} is larger than 4 GB, and that drive cannot hold a file that large. Save the backup somewhere else."));
    }
    let bytes: u64 = files.iter().map(|(_, e)| e.bytes).sum();
    if let Some(free) = free_for(parent) {
        if free < bytes {
            return Err(format!(
                "The backup needs {}, and {} is free there.",
                size_text(bytes),
                size_text(free)
            ));
        }
    }
    let dest = (1..)
        .map(|n| if n == 1 { parent.join(name) } else { parent.join(format!("{name} {n}")) })
        .find(|p| !p.exists())
        .expect("a free name");
    std::fs::create_dir_all(&dest).map_err(|e| format!("{}: {e}", dest.display()))?;
    let mut note = String::from("A card's files, copied by the ZyperOS Installer's Migration Assistant.\n");
    for l in &left {
        note.push_str(&format!("{LEFT}{}\n", l.replace(['\n', '\r'], " ")));
    }
    if !left.is_empty() {
        log_line!("backup: {} links and names left out, listed in {NOTE}; the first is {}", left.len(), left[0]);
    }
    std::fs::write(dest.join(NOTE), note)
        .map_err(|e| format!("{}: {e}", dest.display()))?;
    let out = copy_all(&r, &files, &dest, bytes, progress, stop).map_err(|e| why(e, src, &dest));
    if out.is_err() {
        let _ = crate::unlink::tree(&dest);
    }
    out.map(|()| Backup { path: dest, files: files.len() as u32, bytes })
}

pub const PLACE_GONE: &str = "The drive the backup was being saved to was disconnected.";
pub const CARD_GONE: &str = "The card was taken out.";

/// Why a backup stopped, as the page says it: the drive it was going to or
/// the card no longer there, or else the error itself
fn why(e: String, src: &Source, dest: &Path) -> String {
    if e == "cancelled" {
        e
    } else if !dest.is_dir() {
        PLACE_GONE.into()
    } else if card_gone(src) {
        CARD_GONE.into()
    } else {
        e
    }
}

/// (a partition the installer reads itself has no folder to look for)
fn card_gone(src: &Source) -> bool {
    match src {
        Source::Folder { path } => !path.is_dir(),
        Source::Split { games, linux } => card_gone(games) || card_gone(linux),
        Source::Ext4 { .. } | Source::Exfat { .. } => false,
    }
}

fn copy_all(r: &Reader, files: &[(String, Entry)], dest: &Path, bytes: u64, progress: &mut dyn FnMut(u64, u64),
            stop: &AtomicBool) -> Result<(), String> {
    let total = bytes * 2;
    let mut done = 0u64;
    let mut sums = Vec::with_capacity(files.len());
    for (rel, e) in files {
        if stop.load(Ordering::Relaxed) {
            return Err("cancelled".into());
        }
        let to = dest.join(rel);
        if let Some(d) = to.parent() {
            std::fs::create_dir_all(d).map_err(|e| format!("{}: {e}", d.display()))?;
        }
        let part = to.with_file_name(format!("{}.part", to.file_name().unwrap_or_default().to_string_lossy()));
        let f = std::fs::File::create(&part).map_err(|e| format!("{}: {e}", part.display()))?;
        let mut w = Hashing { inner: std::io::BufWriter::new(f), hash: Sha256::new() };
        let n = r.copy(rel, &mut w)?;
        w.flush().map_err(|e| format!("{}: {e}", part.display()))?;
        if n != e.bytes {
            return Err(format!("{rel} changed while it was copied."));
        }
        sums.push(w.hash.finalize().to_vec());
        // (closed first: what is written after its date is set gives it another)
        drop(w.inner);
        dated(&part, e.modified)?;
        std::fs::rename(&part, &to).map_err(|e| format!("{}: {e}", to.display()))?;
        done += e.bytes;
        progress(done, total);
    }
    // each read back against what was read from the card
    for ((rel, e), sum) in files.iter().zip(&sums) {
        if stop.load(Ordering::Relaxed) {
            return Err("cancelled".into());
        }
        if &sha_of(&dest.join(rel))? != sum {
            return Err(format!("{rel} did not copy right: it reads back different."));
        }
        done += e.bytes;
        progress(done, total);
    }
    Ok(())
}

/// A backup deleted, once it was read: only a folder with this one's note
pub fn delete(path: &Path) -> Result<(), String> {
    if !path.join(NOTE).is_file() {
        return Err("That folder is not a card backup the installer made.".into());
    }
    crate::unlink::tree(path).map_err(|e| format!("{}: {e}", path.display()))
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::migsource::from_top;

    /// What a migration finds on a card is what it finds in the card's
    /// backup: the games folder is another path there, and with the card's
    /// own every save beside a game, its box art and the favorites were left
    /// out without a word (a KNULLI card, 2026-12-25)
    #[test]
    fn a_backup_gives_the_plan_its_card_gave() {
        let base = std::env::temp_dir().join(format!("zyperos-migbackup-plan-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&base);
        for (at, data) in [
            ("roms/snes/Zelda.sfc", &b"g"[..]), ("roms/snes/Zelda.srm", b"s"), ("roms/snes/images/Zelda-image.png", b"p"),
            ("roms/snes/gamelist.xml", b"<gameList><game><path>./Zelda.sfc</path><image>./images/Zelda-image.png</image><favorite>true</favorite></game></gameList>"),
            ("roms/gba/Golden Sun.gba", b"g"), ("roms/gba/Golden Sun.srm", b"s"), ("bios/gba_bios.bin", b"b"), ("music/a.mp3", b"m"),
            ("saves/megadrive/Sonic.srm", b"s"), ("roms/megadrive/Sonic.md", b"g"), ("system/batocera.conf", b"x=1"),
        ] {
            let p = base.join("card").join(at);
            std::fs::create_dir_all(p.parent().unwrap()).unwrap();
            std::fs::write(p, data).unwrap();
        }
        let labels = ["SHARE".to_string()];
        let plan_of = |src: &Source, games: &str, os| {
            let r = Reader::open(src).unwrap();
            let p = crate::migplan::plan(&r, os, &from_top(src, games).unwrap());
            serde_json::to_value(&p).unwrap()
        };
        let card = Source::Folder { path: base.join("card") };
        let det = crate::otheros::detect_in(&card, &labels).unwrap();
        let (os, games) = (det.candidates.first().map(|c| c.os), det.games.unwrap());
        let b = backup(&card, &base, "Knulli card", &mut |_, _| {}, &AtomicBool::new(false)).unwrap();
        let there = Source::Folder { path: b.path.clone() };
        let was = plan_of(&card, games.to_str().unwrap(), os);
        let now = plan_of(&there, b.path.join("roms").to_str().unwrap(), os);
        assert!(was.to_string().contains("Golden Sun.srm") && was.to_string().contains("Zelda.srm"), "{was}");
        // (the backup's own note is the one file more, and no part of a plan)
        assert_eq!(was, now);
        // the card's own path is refused for the backup, not read as empty
        assert!(from_top(&there, games.to_str().unwrap()).is_err());
        // a partition the installer reads itself: its top is /
        let ext4 = Source::Ext4 { card: "disk4".into(), slot: 1 };
        assert_eq!((from_top(&ext4, "/roms").unwrap().as_str(), from_top(&ext4, "/").unwrap().as_str()), ("roms", ""));
        assert_eq!((from_top(&ext4, "").unwrap().as_str(), from_top(&ext4, "Music/A").unwrap().as_str()), ("", "Music/A"));
        std::fs::remove_dir_all(&base).unwrap();
    }

    /// A folder nobody may read; false where this user reads it anyway (root)
    #[cfg(unix)]
    fn closed(p: &Path) -> bool {
        use std::os::unix::fs::PermissionsExt;
        std::fs::set_permissions(p, std::fs::Permissions::from_mode(0)).unwrap();
        std::fs::read_dir(p).is_err()
    }

    #[cfg(unix)]
    fn opened(p: &Path) {
        use std::os::unix::fs::PermissionsExt;
        std::fs::set_permissions(p, std::fs::Permissions::from_mode(0o755)).unwrap();
    }

    /// A folder that can't be read is no empty one: the backup says which and
    /// makes nothing. One of the computer's own (a Mac's .Trashes) stops none
    #[cfg(unix)]
    #[test]
    fn a_folder_not_read_stops_the_backup() {
        let base = std::env::temp_dir().join(format!("zyperos-migbackup-closed-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&base);
        let (card, parent) = (base.join("card"), base.join("backups"));
        for at in ["roms/gba/A.gba", "saves/gba/A.srm", ".Trashes/501/x"] {
            std::fs::create_dir_all(card.join(at).parent().unwrap()).unwrap();
            std::fs::write(card.join(at), b"1").unwrap();
        }
        std::fs::create_dir_all(&parent).unwrap();
        let (saves, trash) = (card.join("saves/gba"), card.join(".Trashes"));
        let run = || backup(&Source::Folder { path: card.clone() }, &parent, "Card", &mut |_, _| {}, &AtomicBool::new(false));
        if closed(&saves) && closed(&trash) {
            let e = run().unwrap_err();
            assert!(e.contains("saves/gba") && !e.contains("Trashes") && !e.contains("more"), "{e}");
            assert_eq!(std::fs::read_dir(&parent).unwrap().count(), 0, "nothing made");
            opened(&saves);
            assert_eq!(run().unwrap().files, 2);
        } else {
            eprintln!("not checked: this user reads every folder");
        }
        opened(&saves);
        opened(&trash);
        std::fs::remove_dir_all(&base).unwrap();
    }

    /// A name nothing here can have is left out and listed; a folder that can't be read still stops the backup
    #[test]
    fn a_name_not_allowed_stops_no_backup() {
        let m = |path: &str, why: &str| Unread { path: path.into(), why: why.into() };
        let (left, missed) = to_leave(vec!["b".into()], vec![m(".cache/bluetooth/AA:BB", NO_NAME), m("saves", "Permission denied")]);
        assert_eq!(left, [".cache/bluetooth/AA:BB", "b"]);
        assert_eq!(missed, [m("saves", "Permission denied")]);
    }

    /// Links, as ROCKNIX's .config has: to a file, a folder and nothing here.
    /// The rest is backed up, and a migration from it names them
    #[cfg(unix)]
    #[test]
    fn a_link_is_named_and_the_rest_backed_up() {
        use std::os::unix::fs::symlink;
        let base = std::env::temp_dir().join(format!("zyperos-migbackup-links-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&base);
        let card = base.join("card");
        for (at, data) in [("roms/gba/A.gba", "game"), ("roms/bios/x.bin", "bios"), (".config/a.cfg", "a longer file than its name")] {
            std::fs::create_dir_all(card.join(at).parent().unwrap()).unwrap();
            std::fs::write(card.join(at), data).unwrap();
        }
        symlink("a.cfg", card.join(".config/b.cfg")).unwrap();
        symlink("../roms/bios", card.join(".config/kickstarts")).unwrap();
        symlink("/storage/roms/none", card.join(".config/locale")).unwrap();
        let b = backup(&Source::Folder { path: card }, &base, "Card backup", &mut |_, _| {}, &AtomicBool::new(false)).unwrap();
        assert_eq!(b.files, 3);
        let r = Reader::open(&Source::Folder { path: b.path }).unwrap();
        let links = [".config/b.cfg", ".config/kickstarts", ".config/locale"];
        assert_eq!(left_out_of(&r), links);
        let p = crate::migplan::plan(&r, None, "roms");
        for l in links {
            assert!(p.skipped.iter().any(|s| s.path == l), "{l}: {:?}", p.skipped);
        }
        std::fs::remove_dir_all(&base).unwrap();
    }

    /// The folder has its name in the page's language ("ROCKNIX カード 2026-12-31"): each language's makes one on
    /// this computer, which on Windows takes no : and the like, nor a dot or a space at the end
    #[test]
    fn a_backup_has_its_name_in_every_language() {
        let base = std::env::temp_dir().join(format!("zyperos-migbackup-names-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&base);
        let card = base.join("card");
        std::fs::create_dir_all(card.join("roms/gba")).unwrap();
        std::fs::write(card.join("roms/gba/A.gba"), b"game").unwrap();
        let lang = Path::new(env!("CARGO_MANIFEST_DIR")).join("../ui/lang");
        let mut names = Vec::new();
        for f in std::fs::read_dir(lang).unwrap() {
            let f = f.unwrap().path();
            let js = std::fs::read_to_string(&f).unwrap();
            for key in ["\"Card\": \"", "\"{os} card\": \""] {
                let at = js.find(key).unwrap_or_else(|| panic!("{} has no {key}", f.display())) + key.len();
                let word = js[at..].split('"').next().unwrap().replace("{os}", "ROCKNIX");
                names.push(format!("{word} 2026-12-31"));
            }
        }
        assert_eq!(names.len(), 20, "two in each of the ten languages");
        for name in names {
            assert!(!name.contains(['<', '>', ':', '"', '/', '\\', '|', '?', '*']), "{name}: Windows takes no such name");
            let b = backup(&Source::Folder { path: card.clone() }, &base, &name, &mut |_, _| {}, &AtomicBool::new(false)).unwrap();
            assert_eq!(b.path, base.join(&name));
            // (as the computer lists it, not only as it was asked for)
            assert!(std::fs::read_dir(&base).unwrap().any(|e| e.unwrap().file_name() == name.as_str()), "{name} is not in its folder");
            assert_eq!(std::fs::read(b.path.join("roms/gba/A.gba")).unwrap(), b"game");
            delete(&b.path).unwrap();
        }
        std::fs::remove_dir_all(&base).unwrap();
    }

    #[test]
    fn a_card_backed_up_and_deleted() {
        let base = std::env::temp_dir().join(format!("zyperos-migbackup-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&base);
        let card = base.join("card");
        std::fs::create_dir_all(card.join("roms/gba")).unwrap();
        std::fs::write(card.join("roms/gba/A.gba"), vec![7u8; 3000]).unwrap();
        std::fs::write(card.join("bios.bin"), b"b").unwrap();
        // (one from a handheld with a clock, one from a handheld with none)
        for (f, at) in [("roms/gba/A.gba", 1_600_000_000), ("bios.bin", 86_400)] {
            dated(&card.join(f), at).unwrap();
        }
        let parent = base.join("backups");
        std::fs::create_dir_all(&parent).unwrap();
        let mut seen = Vec::new();
        let b = backup(&Source::Folder { path: card.clone() }, &parent, "ROCKNIX card", &mut |d, t| seen.push((d, t)),
                       &AtomicBool::new(false)).unwrap();
        assert_eq!((b.files, b.bytes), (2, 3001));
        assert_eq!(std::fs::read(b.path.join("roms/gba/A.gba")).unwrap(), vec![7u8; 3000]);
        assert_eq!(seen.last(), Some(&(6002, 6002)));
        // each with its own date, not the backup's
        let of = |p: &str| std::fs::metadata(b.path.join(p)).unwrap().modified().unwrap().duration_since(std::time::UNIX_EPOCH).unwrap().as_secs();
        assert_eq!((of("roms/gba/A.gba"), of("bios.bin")), (1_600_000_000, 86_400));
        // a second is beside it, never over it
        let b2 = backup(&Source::Folder { path: card.clone() }, &parent, "ROCKNIX card", &mut |_, _| {}, &AtomicBool::new(false)).unwrap();
        assert_eq!(b2.path, parent.join("ROCKNIX card 2"));
        // never onto the card itself
        let itself = backup(&Source::Folder { path: card.clone() }, &card.join("roms"), "Itself", &mut |_, _| {}, &AtomicBool::new(false));
        assert!(itself.is_err_and(|e| e == ON_SOURCE) && !card.join("roms/Itself").exists());
        assert!(!on_source(&Source::Folder { path: card.clone() }, &base.join("card 2")));
        // stopped: nothing left
        let stopped = backup(&Source::Folder { path: card }, &parent, "Stopped", &mut |_, _| {}, &AtomicBool::new(true));
        assert!(stopped.is_err() && !parent.join("Stopped").exists());
        // what it was saved to, or the card, gone partway: said so
        let two = base.join("two");
        std::fs::create_dir_all(&two).unwrap();
        std::fs::write(two.join("a.bin"), vec![1u8; 100]).unwrap();
        std::fs::write(two.join("b.bin"), vec![2u8; 100]).unwrap();
        let src = Source::Folder { path: two.clone() };
        let drive = base.join("drive");
        std::fs::create_dir_all(&drive).unwrap();
        let gone = backup(&src, &drive, "B", &mut |_, _| { let _ = std::fs::remove_dir_all(&drive); }, &AtomicBool::new(false));
        assert_eq!(gone.err().as_deref(), Some(PLACE_GONE));
        let gone = backup(&src, &parent, "Out", &mut |_, _| { let _ = std::fs::remove_dir_all(&two); }, &AtomicBool::new(false));
        assert_eq!(gone.err().as_deref(), Some(CARD_GONE));
        assert!(!parent.join("Out").exists());
        // the room asked of a folder not there yet, which stays not there
        let later = base.join("later/ZyperOS Backups");
        assert!(free_for(&later).is_some_and(|b| b > 0) && !base.join("later").exists());
        // only its own deleted
        assert!(delete(&base.join("card")).is_err() && base.join("card").exists());
        delete(&b.path).unwrap();
        assert!(!b.path.exists());
        std::fs::remove_dir_all(&base).unwrap();
    }
}
