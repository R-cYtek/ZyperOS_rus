# ZyperOS Installer

Puts [ZyperOS](../README.md) on a microSD card, updates a card that already
has it without touching the games, music and saves on it, and copies games
and files to one: from this computer, or from another system's card. For
macOS, Windows and Linux.

Its window is in ZyperOS's design ([DESIGN.md](../design/DESIGN.md): Lexend, the
Beard and Salt & Pepper themes, Zyper).

## Download

Every ZyperOS release on the
[releases page](https://github.com/tarikbc/ZyperOS/releases/latest), from
1.0.0 on, carries the installer with ZyperOS's card images, at ZyperOS's
version: one for each device the release is for (`config/devices`).

| | |
|---|---|
| **macOS** (Apple Silicon and Intel) | `ZyperOS-Installer-<version>-macOS.zip` |
| **Windows** 10 and 11 | `ZyperOS-Installer-<version>-Windows.exe` |
| **Linux** (Debian, Ubuntu, Mint) | `ZyperOS-Installer-<version>-amd64.deb` |
| **Linux** (Fedora) | `ZyperOS-Installer-<version>-x86_64.rpm` |

The release's other installer files (`-macOS-update.tar.gz`, the `.sig`
files and `latest.json`) are for the installer's own updates.

The first time it opens:

- **macOS:** unzip it and open the app. From 1.1.1 it is signed with a
  Developer ID and notarized by Apple, so macOS opens it after one question.
  Writing a card asks for your password, and macOS asks once to let the
  installer use removable volumes. (An older one, ad-hoc signed, is stopped
  the first time: open *System Settings > Privacy & Security*, scroll down,
  and choose *Open Anyway*.)
- **Windows:** the exe needs nothing installed. If Windows says it protected
  your PC, choose *More info* and *Run anyway*. It asks to run as
  administrator, which writing a card needs.
- **Linux:** install the package, `sudo apt install ./ZyperOS-Installer-*.deb`
  or `sudo dnf install ./ZyperOS-Installer-*.rpm`, and open ZyperOS
  Installer from your apps. Writing a card asks for your password.

## Using it

The window goes a page at a time, with **Back** and the button for the next
page at its foot, named for the page it opens, and the three parts of the
job at the top: Setup, Files and Finish. When the next page can't be opened
yet, the line beside the button says what is missing. **Help**, at the top
of every page, says what the page asks and what comes after it, and has the
[logs](#its-logs).

What stops the copy is in a box at the top of the page, with the button that
fixes it: **Fix It…**, or **Fix 3 Problems…**, which goes through them one
at a time.

### Setup

Setup is one page of numbered steps. Choosing in one opens the next, and
**Change** goes back to it. A step with nothing to ask is left out.

1. **What do you want to do?** The first page asks it, before the handheld
   and the card, and **Change** on its line asks it again. What was already
   answered is kept wherever it still holds.
   - **Install ZyperOS** erases the card, then installs ZyperOS. The ZYPEROS
     partition for your games is made on this computer, where the handheld's
     first start would make it: formatted exFAT as its `mkfs.exfat` formats
     it (`src-tauri/src/exfat.rs`), with ZyperOS's own files on it from the
     same image (`src-tauri/src/seed.rs`). The partition table is written
     last.
   - **Update ZyperOS** writes the system part, and keeps the games, music,
     saves and settings. The card must be one for the handheld chosen: to go
     to another handheld, [migrate](#migrating-from-another-system). For a
     handheld connected by its USB cable the update is copied to its Flash
     Drive: see [What it never writes](#what-it-never-writes).
   - **Add or manage games** copies to the ZYPEROS partition of a card that
     has it, and renames or deletes what is there. No system is written, and
     no password is asked.
   - **Migrate from another system**: see
     [Migrating](#migrating-from-another-system).

   **Restore last session** shows here when the last run added files and
   didn't finish. It puts back the folders, games, BIOS files, music, audiobooks,
   videos and settings, and asks for the same card. Games compressed for that run are kept on this computer
   until they are on the card; **Delete them** removes them.
2. **Choose your handheld.** Each one this installer's release carries, and
   any the newest release has a card image for
   (`ZyperOS-v<version>-<id>.img.xz`). One marked *In testing* is in no
   release yet, and takes an image file. A card already in the computer
   with ZyperOS on it chooses its handheld, and so does an image file
   dropped on the window. The one chosen shows as a 3D model, or as its picture
   where the computer's web view can't draw 3D (WebKitGTK on some Linux
   systems has no WebGL).

   The TrimUI Brick Pro (TG4040 only) has no image of its own: the Brick's
   carries it, and its card has `zy_handheld=brickpro` in `brick-boot.txt`
   on the boot partition (`src-tauri/src/carried.rs`). A Brick card updated
   as the Brick Pro's becomes one. A Brick Pro's card can't be updated as
   the Brick's, which would lose that line and start it with the Brick's
   keys.

   The ZyperOS image starts downloading as soon as the handheld is chosen
   (`src-tauri/src/prefetch.rs`).
3. **Choose your card.** A card shows up by itself when it is put in, with
   what is on it. The only card is chosen by itself. One with its lock
   switch down, one the computer calls a fixed disk, and one that could not
   be read are shown, but can't be chosen.

   A card is known by the ids on it (`cards.rs`, `Card`'s `key`: its
   partitions' and volumes', the disk's own on Windows) and its size, asked
   again before the write and once more with the disk open. A card that was
   taken out, or had another in its place, is chosen again before anything
   erases or updates it. Two blank cards of one size are alike, and so are
   two just written from one image and not started yet: the name and size
   on the page are all there is to tell them by.

   A card with no ZyperOS on it can't be updated, and can't have games added:
   a red box says so, with **Install ZyperOS…**, which makes the job an
   install of that card.
4. **Add games now or later** (New Install). **Add games now** goes on to
   Add Files while ZyperOS installs, and copies the files once it has.
   **Add games later** installs ZyperOS only.
5. **Choose the board** (the R36S, the BatleXP G350 and the Anbernic RG35XX
   SP, when a system is written). For the R36S it is the name printed on the
   board, under the back cover; for the others, the screen panel.
   *Not sure*, for the R36S, keeps the card's default. The answer goes in a file on the
   image's boot partition on its way to the card (`zy_panel=<panel>` in
   `r36s-boot.txt`, for the R36S: `src-tauri/src/r36s.rs`,
   `src-tauri/src/panels.rs`). If the screen stays black, pick another and
   install again. For an R36S board that can take one, a window then asks
   whether a rumble motor was added. An update keeps two of the card's own
   lines whatever the board, once each: `zy_start=plain` (its last line) and
   `zy_quick=0` (any line of it); every other line is the image's.

   **Read That Card…** opens a window that finds the board from the card the
   handheld came with. **Read Card** shows the boards that card fits, by the
   device tree its boot partition starts, and **Choose a .dtb File…** the
   same from a copy of the tree
   (`src-tauri/src/stocktree.rs`; what each board's tree says is
   `stock-boards.json`, which `make installer-data` writes). It reads only a
   volume the computer has mounted, and asks for no password. The only board
   it fits is selected; of several the player chooses one, or *Not sure*,
   before going on. Where the name printed on a board and its tree disagree
   about the panel, the tree is right, as it drives that screen. The stock
   card is never the card written unless its own checkbox is selected.
   The Installer reads `r36s-boot.txt` on a ZyperOS card. It selects the
   board named there, except on the card you chose for **New Install**.
   That card may belong to another handheld. If the file names only a
   panel, choose a board from the matching rows. **Read Again** replaces
   an automatic selection. It keeps a matching board you chose by hand.
6. **Choose your ZyperOS.** **Latest release**, downloaded from GitHub and
   checked against the release's `SHA256SUMS`; or **Image file**, an
   `.img.xz` or `.img` on this computer. A file with a `SHA256SUMS` beside
   it that names it is checked against that first. An image that isn't
   ZyperOS's, or is another handheld's, is refused.
7. **Erase and install** (New Install). Says what will be erased, and waits
   for **Erase this card** to be selected. **Verify data after writing**, on
   to start with, reads back everything written. An Update is always read
   back. Its last page is **Ready to update**.

   An R36S card's update has **Fix a dark screen** here, for a handheld that
   shows nothing since an update: the same update, with `zy_start=plain` and
   `zy_quick=0` written in `r36s-boot.txt` once each whatever the card had
   (`install.rs`, `Dark`). Refused, with nothing written, for any other
   handheld's image.

### Add Files

Drop folders or files anywhere on the page, or use **Add Folders…** and
**Add Files…**. They are sorted for you: each game to its system's folder,
and songs, menu music, audiobooks, videos and BIOS files to theirs. Files
that can't be copied are listed with the reason, and systems ZyperOS doesn't
have are named.

**Easy** copies everything ZyperOS can play, with a line for each kind and
where it goes on the card. **Choose systems…** leaves whole systems out.

**Advanced** lists every file:

- **Games**, **Audio and Video** and **BIOS** each have a table: size, size
  once compressed, whether the card has it, and its artwork. Selection works
  as in Finder (click, ⌘-click, shift-click, ⌘A, Space). A BIOS file the
  selected games need and don't have is marked.
- **Manage SD card** shows what is on the card, to rename, move or delete.
  Nothing on the card changes until **Save to Card**, and until then it can
  be undone. A file's tags can be edited in both lists.

On both:

- **Download missing artwork while copying** gets box art
  ([libretro-thumbnails](https://github.com/libretro-thumbnails)) and album
  art (MusicBrainz, the Cover Art Archive and Open Library) for what has
  none. It is off until selected. Box art, videos and game details that came with the games
  (EmulationStation's `gamelist.xml` and media folders) are copied without
  it. With a free [ScreenScraper](https://www.screenscraper.fr) account,
  games also get their videos and details. **Choose Source…** on a picture
  in a game's, an album's or a video's window picks where that one comes
  from: a search, a file on the computer, or none.
- **PICO-8** takes the "PICO-8 for Raspberry Pi" zip you bought from
  Lexaloffle (`pico-8_<version>_raspi.zip`). The installer never downloads
  PICO-8, and keeps no copy of it: it copies `pico8_64`, `pico8.dat`, the
  zip's `license.txt` and a `version.txt` to `Bios/PICO-8` on the card. Zips
  for other computers are refused, as are those with no `pico8_64`, and
  versions 0.2.5d and 0.2.5e, whose `pico8_64` shows a black screen on the
  handheld.
- **PortMaster** (a handheld that runs ports) downloads PortMaster's own
  full installer, `Install.Full.PortMaster.sh` from the latest release of
  [PortMaster-GUI](https://github.com/PortsMaster/PortMaster-GUI/releases/latest),
  about 664 MB, and checks it against the size and SHA-256 GitHub keeps for
  it. It is copied to `Roms/Ports/PortMaster-offline` on the card, where the
  handheld's **Install** on PortMaster's page takes it with no network
  (docs/guide.md, "PortMaster without Wi-Fi"). The download is kept for the
  next card, and never run here (`src-tauri/src/portmaster.rs`).

When the files don't fit, the box at the top says by how much and offers
the ways to fix it: compress them, copy fewer, make room on the card, or use
a larger one.

### Compression

Off unless you turn it on. **Compress files** has a slider from the smallest
size to the original, with the smallest change that fits marked.
**Compression Settings…** has each kind on its own:

- **Games:** `.hive` (Beehive's pack: the smallest, for the Beehive cores) or
  `.chd` (a compressed disc image), with Beehive's seven steps of audio
  quality for a `.hive`. Each game can have its own format and quality, and
  shows its size now and about its size after.
- **Audio and Video:** a format and quality for each kind.
- **Artwork:** box art and game videos made smaller.

Compressing never changes the files on this computer: copies of them are
compressed. Those are deleted once they are on the card, or kept in a folder you choose, so the
next card is faster. Games in `.7z` files are copied as `.zip`, which
ZyperOS opens, except where their system takes a `.7z` (Arcade).

### Review and copying

**Review** lists everything about to be done, with **Change** beside each.
**Save to Card** (**Update Card** for an Update) starts it.
**Verify copied files**, off to start with, reads each file back from the
card and compares it before it is put in place. It is slower.

Each file is copied under a hidden name and renamed when all of it is on the
card, so a copy cut short never looks finished. Games are compressed while
others are copied. A `.hive` with music adds its tracks to the music player
at the foot as soon as it is made.

The last page says what was copied and what is on the card now.
**Eject Card** ejects it; nothing ejects it by itself. **Add More Files**
goes back to Add Files for the same card, and **Done** starts again for
another. If the copy stopped or some files failed, the page says why, with a
button that copies the rest.

### Migrating from another system

Copies the games, saves and settings from another system's card, a card from
another ZyperOS handheld, or a backup of one, to a ZyperOS card. The card you're migrating from is only
ever read.

- **From:** ArkOS, dArkOS, AmberELEC, EmuELEC, UnofficialOS, ROCKNIX,
  AURKNIX, Knulli, Batocera, muOS, MinUI, NextUI, spruceOS, TrimUI's own
  system, CrossMix and ZyperOS. Which one is on the card is told by its
  folders and partition names (`src-tauri/src/otheros.rs`). **Choose a
  folder…** takes a backup on this computer or on the network. A card this
  computer can't open (ext4, and exFAT that macOS won't mount) is read by
  the installer itself.
- **To:** a card with ZyperOS on it can be kept or erased. Any other is
  erased, and gets ZyperOS.
- **With two card readers,** the files go from one card to the other. **With
  one,** the card is first copied to this computer and every file checked,
  then a page asks for the cards to be swapped. The backup goes in **ZyperOS
  Backups** in your home folder, or where **Change…** says, and stays until
  you delete it.

**Migration Settings** lists what will be copied: games, saves, BIOS files,
music, menu music, audiobooks, videos, box art, favorites and collections.
From a ZyperOS card also its save states, library (play time and
achievements), Wi-Fi networks, accounts, and each handheld's settings, for
the same model only. **Not copied** says what stays behind and why: another
system's save states, which its emulators wrote and ZyperOS's can't load,
its ports, and its own files.

On a card that is kept, its own games and saves stay. Where both have a save
of a game, the newer one is used and the older kept beside it as a backup, which
the game's Saves section can restore. Collections and libraries are merged,
and a BIOS file on the card is replaced only when its size is wrong
(`src-tauri/src/migcopy.rs`).

A game a gamelist.xml marks as a favorite becomes one in ZyperOS, whether it
was copied now or was on the card before. One with no game on the card is
said at the end. The high scores and memory of arcade games go with the saves,
FinalBurn Neo's to `Saves/fbneo` and MAME 2003-Plus's to
`Saves/mame2003-plus`; those of other MAME versions are listed under
**Not copied**.

### The closed files some handhelds need

The Brick (and the Smart Pro, which runs its system) needs closed files for its graphics and its Wi-Fi
and Bluetooth: Imagination's PowerVR driver and GPU firmware, and XRadio's
firmware, which come with its chip and which ZyperOS does not pass on. The
image says which: its system's own lists, `/usr/share/zyperos/closed/*.list`,
which the handheld checks the card against at every start. So for a card of
a handheld whose images list them (its row's `closed` in
`src-tauri/src/cards.rs`, which a test holds to its image's build), Install
and Update first read those lists out of the image itself
(the system partition is a squashfs; `squashfs.rs` reads just the lists,
which takes the image's decompression once, a few seconds), then get each
file they name from where they say it is published, check it against
their size and SHA-256, and put it only on that card, in `closed/` on its
boot partition, under the name the list gives it. An image whose lists
name other files than this installer's release did gets its own, so an
installer never writes a card its image can't start; an image from before
the lists (1.0.5 and older) carries its own copies and gets none. Images
from 1.0.6 to 1.1.0 list only each file's size and name: for those the
installer knows the sum and URL they were built against (Creality's Sonic
Pad SDK on GitHub, at commit 7f37a7f). From 1.1.1 on, each line has its
sum and URL too (the Wi-Fi firmware itself is TrimUI's own, which Knulli
carries on GitHub, at commit 7dabcbb). System Update never writes over a
file: when a new system needs other bytes, it fetches them from the same
place, under their own name, before it switches (docs/updates.md, "Closed
files"). They are fetched before anything is written: when one can't be
had, the installer says which and why, and writes nothing. A copy is kept
on the computer, so the next card needs no download. On Linux, where the
write runs as root through `pkexec`, the helper reads the lists from the
image again itself and checks each file against them.

### What it never writes

- Only removable media is listed: an SD card in a reader (the Mac's built-in
  reader included) or a flash drive. Fixed disks are never offered, external
  ones included.
- The disk the computer runs from is never offered, removable or not: a Mac
  or a PC started from a USB drive, a Linux live stick.
- Just before the disk is opened, the card is looked for again: it must be
  the one confirmed, at the size confirmed. A card swapped in the same reader
  meanwhile is refused.
- A card with its lock switch down is shown, but can't be chosen.
- A handheld's Flash Drive is never written an image. It is only the
  ZYPEROS part of the card in the handheld, shared as a disk of its own with
  no partition table and no system around it, so a card image written there
  would land inside ZYPEROS and the card would no longer start. The
  installer knows it by what the drive says it is (its vendor, ZyperOS, the
  same from every ZyperOS that has Flash Drive), not by what is on it. An
  update, an erase or Add asked of it is refused before anything is opened.
- A Flash Drive whose handheld says what it is (its `.zyperos-handheld`,
  from a ZyperOS with Update over Flash Drive) can be chosen for one thing:
  **Update over Flash Drive**. The installer copies the release the handheld
  takes on its Update Channel to its card, each file checked
  against the release's SHA256SUMS; its finished page's **Eject Flash
  Drive** ejects it. The handheld installs it
  from MENU > System Update, after checking the list's signature and every
  file itself ([docs/updates.md](../docs/updates.md#over-flash-drive)).
  Nothing else on the card is written, and no password is asked. A Flash
  Drive with no note (an older ZyperOS), or whose handheld takes no update,
  is shown with why, and says to put the card in a card reader.

### Its settings

The gear beside **Help** opens **Settings**: light or dark, sound, the
notification when a run is complete, the view Add Files opens in, checking
every file copied, whether color and non-color games (Game Boy, Neo Geo
Pocket, WonderSwan) found in one folder stay together or are
sorted by system, the region and language of downloaded artwork and details,
the ScreenScraper account, and the size of each cache with a button to clear
it. The account is kept in the installer's configuration folder, in a file
only the player's account can read (`src-tauri/src/screenscraper.rs`).

### Its logs

**Help**, at the top of every page, has **Save Logs…**: one zip on the
Desktop with the logs of the last five times the installer was open, and
`installer-report.txt`, which says its version, the computer's system, the
handheld, the card, the page and the last error. Send it to whoever looks
into a problem. In the zip, a file's path has only the folder it is in and
its name: the rest of its folders, the drive or share and the account's name
are left out (`src-tauri/src/savelogs.rs`). When the Desktop can't be
written, a save window asks where.

**Report a Bug…**, beside it and in Settings, shows what is sent, then sends
the same files to the [ZyperOS Board](https://zyperos.com/board) and opens its
bug form in the browser with them attached. The report is public; only its
writer and the developers can open the logs. Nothing is sent until **Send Logs
and Open Report** is clicked. If the logs cannot be sent, the form can be
opened without them.

When the installer doesn't open, the logs themselves are in
`~/Library/Logs/com.tarikbc.zyperos-installer` on a Mac,
`%LOCALAPPDATA%\com.tarikbc.zyperos-installer\logs` on Windows and
`~/.local/share/com.tarikbc.zyperos-installer/logs` on Linux. Those have
whole paths in them.

### Its own updates

When it opens, the installer looks for a newer version of itself. If one is
out, a chip in the window's header says so:

- **macOS and Windows:** *Update to 1.0.7* downloads the new installer and
  checks its signature against the key this one carries; then *Restart to
  update* puts it in this one's place and opens it. Nothing downloads before
  the click, it never restarts by itself, and never while a card is being
  written: the chip waits for the write to end. The new one opens with no
  first-time question from macOS, as the installer downloaded it itself. On
  Windows the exe keeps its name, so shortcuts still work. A Mac app in a
  folder your account can't write to asks for an administrator's password.
- **Linux:** *Installer 1.0.7 is out* opens the releases page: update the
  package as you installed it.
- An update that didn't work says so, and its click opens the releases page.

A Mac app opened straight from Downloads runs from a read-only copy macOS
makes of it, even after *Open Anyway*: the update replaces the app in
Downloads and opens that one, and from then on macOS runs it where it is.

Installers up to 1.0.5 can't update themselves: their chip opens the releases
page.

### How each system writes

- **macOS:** the card's volumes are unmounted, and its raw disk is opened
  through `authopen`, Apple's tool for this: it asks for the password and
  hands the open disk back, so the installer never runs as root.
- **Windows:** the installer runs as administrator (its manifest asks UAC),
  and every volume on the card is locked or dismounted first.
- **Linux:** the window never runs as root: it runs itself again through
  `pkexec` (polkit asks for the password), in a helper mode with no window
  that writes the card and reports its progress.

From the start of a write to its end, its downloads too, the computer
doesn't go to sleep by itself: on macOS through a power assertion (the one
`caffeinate -i` takes), on Linux through logind's lock (`systemd-inhibit
--what=idle:sleep`), on Windows through the thread's execution state
(`SetThreadExecutionState`). It is given back as the write ends, however it
ends, and by the system if the installer is closed by force.

## Building

Everything is built on a Mac: the macOS app natively, the Windows exe and the
Linux packages in Docker.

1. Install Rust with rustup, add the Intel target for the macOS app
   (`rustup target add x86_64-apple-darwin`), and either install the Tauri CLI
   (`cargo install tauri-cli --version "^2"`) or have Node, for
   `npx @tauri-apps/cli@2`.
2. Run `tools/release.sh` in this folder. It checks the page against
   ZyperOS's design (`tools/check-design.sh`: the colors against
   `res/web/app.css`, and every file the page takes from the rest of the
   repository there), copies those files into `ui/` (`tools/design-files.py`),
   checks that
   `THIRD-PARTY.md` is the list `tools/third-party-list.py` makes now and is
   committed, runs the tests, then builds all four files into `dist/<version>/` with their
   `SHA256SUMS`. Nothing is published. The first run takes a while: it
   builds the Linux image from `tools/linux.Dockerfile` and fetches the
   Windows SDK for `cargo-xwin`.

The installer is released with ZyperOS, at ZyperOS's version
(`tools/set-version.sh` at the top sets both): `make release PUBLISH=1` makes
the release with the card image, and GitHub builds these four files for it
on the tag (`.github/workflows/release.yml`; see
[docs/releases](../docs/releases/README.md)). GitHub also builds the Linux
packages and the Windows exe, with the tests, for every pull request that
changes this folder (`.github/workflows/installer.yml`).

For a quick look while working:

```bash
cd src-tauri && cargo test
```

```bash
cd src-tauri && npx --yes @tauri-apps/cli@2 dev
```

The page takes some of its files from the rest of the repository, so each
one is kept in one place: Lexend from `design/fonts` (`ui/fonts`), the
lettering from `res/web` (`ui/mark*.svg`), and the
handhelds' 3D models, the site's own files, so the page and zyperos.com show
the same handhelds: the renderer `site/pixel2.js`, the list that frames and
lights each one (`site/devices.json`), each one's poster (WebP) in
`design/handhelds/models` and its model in `design/handhelds/packed` (packed
from the same folder's by `tools/pack-models.py`, which a changed model needs
run again), and the ZyperOS screen the site puts on it
(`res/readme/<captures>/systems.png`), in `ui/3d` with the site's layout, for
the handhelds `ui/app.js` knows. `tools/design-files.py` copies them into
`ui/` before every build: Tauri runs it before `tauri dev` and `tauri build`
(`src-tauri/tauri.conf.json`), and `tools/release.sh` before its Docker
builds, which see only this folder. None of them is in git. Before a
plain `cargo build`, which runs no hook, run `python3 tools/design-files.py`
here. three.js,
which draws the models, is in `ui/vendor/three`: the files `site/pixel2.js`
imports, put there by `tools/design-files.py --three <npm's node_modules/three>`,
and found through the import map in `ui/index.html` (the CSP lets the page
load nothing from elsewhere; Tauri adds the map's hash to it).

`ZYPEROS_IMAGE` (Pixel 2), `ZYPEROS_BRICK_IMAGE` (Brick),
`ZYPEROS_SMARTPRO_IMAGE` (Smart Pro), `ZYPEROS_R36S_IMAGE` (R36S),
`ZYPEROS_G350_IMAGE` (G350) and `ZYPEROS_SMARTPROS_IMAGE` (Smart Pro S) name a local
image the release row uses in place of a download, for trying a build before
it is published; its device is offered even when the release has no image
for it. Looking up video posters on
[TMDB](https://www.themoviedb.org) is written but off (`tmdbOn` in
`ui/app.js`), until its terms are settled; `TMDB_API_KEY`, set while
building, is its key. `SS_DEVID` and `SS_DEVPASS` are the developer
pair ScreenScraper asks of an app; a build without them has no ScreenScraper.
The page also opens in a plain browser, on made-up cards and a
made-up write, to look at the design: serve `ui/` and open it (add
`?r36s` for an image file that is the R36S's, which shows its board choice,
`?image=brickpro` for a Brick image file that carries the TrimUI Brick Pro,
`?release` for a release to download, the Pixel 2's only, `&brick` for the
Brick's too, `?nocard` for no card, and
`?update=available` for a newer installer to update to; `downloading`,
`ready`, `installing`, `failed` and `page` show the chip's other states;
`?zip=windows` makes the PICO-8 row's Choose take a zip it refuses;
`?pm=offline` makes PortMaster's row find no GitHub; `?more` adds a started
Brick card with PICO-8 and PortMaster's file, a new R36S card, a Pixel 2
card whose games partition isn't mounted and a locked card; `?image=bad`
makes the image file one it refuses, `?image=smartpro` the TrimUI Smart
Pro's, with no `SHA256SUMS` beside it; `?fail=get` stops the write with a
failed download, `?fail=write` partway through the write; `?no3d` is a web
view with no WebGL, which shows each handheld's poster in place of its
model).

### A new or changed text

The page is in ZyperOS's eleven languages (`ui/i18n.js`), and a text's English
is its key. Three steps for a new or changed one:

1. Write it in English inside `tr("...")`, a count inside
   `trn(n, "{n} file", "{n} files")`, and an element's in `ui/index.html` with
   `data-tr` on the element. An error from Rust is written in English as it is;
   the page translates it when it shows it (`trSaid`).
2. Put its translation in each of the ten files of `ui/lang/`, under the same
   English. `node tools/words.mjs` prints every text in the files' order. A
   changed English text is a new key: change it in all ten.
3. Run `node tools/check-lang.mjs`. It names each text a language has not,
   each one left over, and each one the page shows without `tr()`. A sample's
   name or a joke that stays in English is in its list, `ENGLISH`.

"Update ZyperOS" is also in a picture on the handheld: the screen of a TrimUI
card without the maker's files names the button. After a change of its
translation, change `boot.closed_step2` in `res/strings/boot.txt` and run
`make genclosed`. `check-lang.mjs` is red until the two have the same word.

### The installer's own updates

Tauri's updater ([tauri-plugin-updater](https://v2.tauri.app/plugin/updater/))
does the looking, the download and the signature check (`src/selfupdate.rs`):

- It reads `https://github.com/tarikbc/ZyperOS/releases/latest/download/latest.json`
  (`plugins.updater` in `src-tauri/tauri.conf.json`). Each release carries
  one, written by `tools/latest-json.py` in `.github/workflows/release.yml`:
  the macOS app as `ZyperOS-Installer-<version>-macOS-update.tar.gz` for both
  kinds of Mac, and the Windows exe itself, each with its signature. No Linux
  entry. When the latest release has none, or the look fails, the
  installer asks GitHub's releases list instead (`src/release.rs`), and the
  chip opens the releases page.
- The files are signed with the updater key, a minisign key that `tauri
  signer` makes. Its public half is `plugins.updater.pubkey`; the signature
  must also name the version `latest.json` announces (`requireSignedVersion`),
  so an older release can't be passed off as a newer one.
- macOS: the updater's own install swaps the new app in for the old one. An
  app macOS runs translocated (from a read-only copy, as it runs a download
  opened where it was saved) has the original replaced instead, found as
  that copy's mount source (`statfs`), and the original opened.
  Windows: the updater only installs Windows installers, and this exe is
  portable, so the installer renames itself to `<name>.old`, puts the new exe
  in its place, starts it, and the new one removes the `.old` file.

`tools/try-selfupdate.sh` tries it end to end on a Mac, with nothing
published: two debug builds signed with a throwaway key, a `latest.json` on
`127.0.0.1`, and the old app updating itself three times: as it is, marked
as a download the user allowed and moved, and marked as one allowed but left
where it was saved (which macOS translocates). Each time it must open again
as the new one, where the user has it, with no quarantine mark. Debug builds update with no click when
`ZYPEROS_INSTALLER_SELFUPDATE_TEST` names a file to log the steps to.

#### The updater key

The private key is on the Mac that makes releases, in
`~/.config/zyperos/installer-updater.key` (no password; never in the
repository), and in the repository's `INSTALLER_UPDATER_KEY` secret, which
only a release tag's build reads (a pull request signs with a throwaway key):

```bash
gh secret set INSTALLER_UPDATER_KEY --repo tarikbc/ZyperOS < ~/.config/zyperos/installer-updater.key
```

A release whose files don't check out against `plugins.updater.pubkey` stops
before anything is uploaded. Keep a copy of the key somewhere safe. If it is
ever lost or leaked, make a new one
(`npx --yes @tauri-apps/cli@2 signer generate --ci -p "" -w <file>`), put its
`.pub` file's text in `plugins.updater.pubkey`, and set the secret again: the
installers already out there refuse the next release's files, so for that one
update their chip opens the releases page, and from then on they use the new
key.

### Signing on macOS

A release tag's macOS app is signed with the Developer ID of PARLUNO LTDA
(team `59CR35D456`) and notarized by Apple (`.github/workflows/release.yml`).
A pull request's or a branch's build, and one made here with
`tools/release.sh`, is ad-hoc signed as before.

Why it matters beyond Gatekeeper: macOS keeps the "access files on a
removable volume" answer against the app's signature. An ad-hoc signature
changes with every build, so each new installer asked again, and an answer
kept for an older build made macOS ask over and over while a card was
written. A Developer ID signature stays the same across versions, so the
answer is kept.

The files are on the Mac that makes releases, in a signing folder
outside the repository (never in it): `devid.p12` (the
certificate and its key), `p12-password.txt`, and `AuthKey_<id>.p8`, an App
Store Connect API key with the Developer role, for the notary service. Keep a
copy of them somewhere safe. They go into five secrets, which only a release
tag's build reads:

```bash
S=/path/to/signing
base64 -i $S/devid.p12 | tr -d '\n' | gh secret set APPLE_CERTIFICATE --repo tarikbc/ZyperOS
gh secret set APPLE_CERTIFICATE_PASSWORD --repo tarikbc/ZyperOS < $S/p12-password.txt
gh secret set APPLE_API_KEY_P8 --repo tarikbc/ZyperOS < $S/AuthKey_<id>.p8
gh secret set APPLE_API_KEY_ID --repo tarikbc/ZyperOS --body <id>
gh secret set APPLE_API_ISSUER --repo tarikbc/ZyperOS --body <issuer id>
```

The issuer id is on App Store Connect's *Users and Access > Integrations >
App Store Connect API* page. A tag's build with any of them missing stops
before it builds, and a tag's app that is not signed by that team, not
accepted by Gatekeeper or not stapled stops before anything is uploaded.

If the certificate or the API key ever leaks, revoke it (the certificate in
*Certificates, Identifiers & Profiles*, the key on the API page), make a new
one, and set the secrets again. The certificate expires on 2027-12-30: make
a new one before then (a certificate signing request from a new key with
`openssl req`, then *Developer ID Application* on the portal).

## Thanks

The disk writer, the card listing and the way each system opens a disk
started in Eric Reinsmidt's
[TortOS Installer](https://github.com/ericreinsmidt/TortOS-Installer), whose
history this folder keeps (a subtree, as `diatom/` is). Thank you, Eric.

## License

ZyperOS Installer is under the GNU General Public License, version 3
(`LICENSE`), with the additional terms in the repository's `NOTICE`. The name
and Zyper are trademarks; see the repository's `TRADEMARK.md`. It started from TortOS Installer by
Eric Reinsmidt, in its MIT-licensed versions; that code keeps his MIT notice,
in the repository's `LICENSES/MIT-TortOS-Installer.txt`.

The fonts in `ui/fonts` are Lexend, from `design/fonts`, under the SIL Open
Font License (`design/fonts/OFL.txt`). three.js, in `ui/vendor/three`, is under the MIT
license (`ui/vendor/three/LICENSE`).

What the apps are built from is listed in [THIRD-PARTY.md](THIRD-PARTY.md):
every Rust crate compiled into them, with its license, its repository and
which apps carry it, and Tauri, the system web views, the fonts and
three.js.
`tools/third-party-list.py` makes it from `src-tauri/Cargo.lock` and the font
files; never edit it by hand. After changing a dependency, make it again with
`python3 tools/third-party-list.py` in this folder and commit it:
`tools/release.sh` stops when it is out of date.
