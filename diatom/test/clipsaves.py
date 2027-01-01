"""A clip never writes to its game: everything in the game's folder (battery
save, memory card, save folder, resume point, tape, slots) compared by its sums
and its times before and after one, end to end against the stub core
(rewindplay.py).

Most cores ask for the save folder themselves and write there. When they ask
differs, and so does what a resident core keeps of the answer: one that asks as
it is opened or initialized hears it once for as long as it is open. So each
kind of save is tried with each of those, in one Diatom as on a handheld:

  - the game, its clip, the game again: the clip is played, played on from
    past a save, asked for a state, gone back to and left; nothing of the
    game's changes, and the game after it goes on with its own;
  - the clip first, left while it is played on from, then the game: what the
    game saves then is in its folder;
  - the power gone in the clip and in the part played on, then the game.

One more kind writes its game's save only as the core is put down, to the
folder it was told of, wherever that is now: its game's goes to the game's
folder before the clip begins, and the clip's never does.

Nor does a clip earn anything: an achievement set that arrives while it is
played on is not watched.

And a clip whose write is cut by an empty battery is never half there.

    python3 test/clipsaves.py
"""
import hashlib, os, resource, shutil, signal, socket, struct, subprocess, time, zlib

from rewindplay import BIN, NOW, Play, STUB, TMP, check, ended, older

H = "select+l2"
older("made")
p = Play("made", 900, f"700:select;703:{H};715:{H}+x;718:{H};730:;", f"shots={TMP}/made/shots/Game\tclipof=GB/game.gb", save="850:77")
CLIP = next((f"{TMP}/made/shots/{f}" for f in os.listdir(f"{TMP}/made/shots") if f.endswith(".clip")), None) if os.path.isdir(f"{TMP}/made/shots") else None
check("a clip to play", CLIP, p.text[-900:])
if not CLIP: ended("clipsaves")

def sums(folder):
    """Every file under it and every folder, each with its time"""
    when = lambda p: os.stat(p).st_mtime_ns
    out = {"./": when(folder)}
    for at, dirs, files in os.walk(folder):
        for d in dirs: out[os.path.relpath(f"{at}/{d}", folder) + "/"] = when(f"{at}/{d}")
        for f in files: out[os.path.relpath(f"{at}/{f}", folder)] = (hashlib.sha256(open(f"{at}/{f}", "rb").read()).hexdigest()[:12], when(f"{at}/{f}"))
    return out
def changed(a, b): return sorted(k for k in a.keys() | b.keys() if a.get(k) != b.get(k))

class Handheld:
    """One Diatom for all its games, `card` with one game on it"""
    def __init__(self, name, most=None, **env):
        """`most`: the bytes it can write to one file before its power is gone"""
        self.dir, self.card, self.apart = f"{TMP}/{name}", f"{TMP}/{name}/card", f"{TMP}/{name}/apart"
        os.makedirs(self.card, exist_ok=True)
        self.rom = f"{self.card}/game.gb"
        open(self.rom, "wb").write(b"\0" * 32768)
        for f in ("game.1.state", "game.1.bmp", "game.quick.state", "game.undo.state"):
            open(f"{self.card}/{f}", "wb").write(f.encode() * 40)
        self.out, self.log = f"{self.dir}/out", f"{self.dir}/ran"
        sock = f"{self.dir}/s"
        for f in (sock, self.log):                                 # another's, its power gone
            if os.path.exists(f): os.remove(f)
        self.proc = subprocess.Popen([BIN, "--socket", sock, "--save", self.card, "--system", self.dir], stdout=open(self.out, "w"), stderr=subprocess.STDOUT,
                                     env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software", SDL_AUDIODRIVER="dummy",
                                              DIATOM_TEST_CLOCK="0", STUBCORE_SAVE="64", STUBCORE_INPUT_LOG=self.log) | env,
                                     preexec_fn=(lambda: resource.setrlimit(resource.RLIMIT_FSIZE, (most, most))) if most else None)
        self.until(lambda: os.path.exists(sock))
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.s.connect(sock)
        self.s.setblocking(False)
        self.said = ""
    def hear(self):
        try: self.said += self.s.recv(65536).decode(errors="replace")
        except OSError: pass
        return self.said
    def until(self, what, most=30):
        end = time.time() + most
        while time.time() < end and self.proc.poll() is None:
            if what(): return True
            time.sleep(0.005)
        return bool(what())
    def say(self, line):
        self.s.setblocking(True); self.s.sendall(line.encode() + b"\n"); self.s.setblocking(False)
    def text(self): return open(self.out, errors="replace").read()
    def ran(self): return open(self.log).read().count("\n") if os.path.exists(self.log) else 0
    def frames(self, n):
        at = self.ran()
        return self.until(lambda: self.ran() >= at + n)
    def over(self):
        """STOP, and what the session said from its RUN to its EXIT"""
        self.say("STOP")
        self.until(lambda: "\nEXIT" in "\n" + self.hear())
        said, self.said = self.said, ""
        return said
    def game(self, n=200):
        self.say(f"RUN\tcore={STUB}\trom={self.rom}\tsaves={self.card}\tresume={self.card}/game.auto.state\texit_state={self.card}/game.auto.state\t"
                 "rewind=30\tslow=0.5\thotkeys=rewind:l2\trewsave=1")
        self.frames(n)
        return self.over()
    def clip(self, back=True, cut=None, seen=None, sets=None):
        """Shown, played on from for a while, a state asked for there, gone back to (`back`) and left.
        `cut`: the power gone as it is "shown" or played "on" from"""
        shutil.rmtree(self.apart, ignore_errors=True)
        os.makedirs(self.apart)
        shown, on = self.text().count("clip: shown from"), self.text().count("clip: played on from")
        self.say(f"RUN\tcore={STUB}\trom={self.rom}\tsaves={self.apart}\tpreview={self.dir}/paused.bmp\tslow=0.5\thotkeys=rewind:l2\tclip={CLIP}")
        if not self.until(lambda: self.text().count("clip: shown from") > shown or "clip_refused" in self.hear()) or "clip_refused" in self.said:
            said, self.said = self.said, ""
            return said
        self.frames(60)
        if seen: seen()
        if cut == "shown": return self.cut()
        self.say("PAUSE")
        self.until(lambda: "PAUSED" in self.hear())
        self.say("SETCLIP\tdo=here"); self.say("RESUME")
        self.until(lambda: self.text().count("clip: played on from") > on)
        if sets: self.say(f"SETCHEEVOS\tpath={sets}\tconsole=4")
        self.frames(300)
        if cut == "on": return self.cut()
        self.say("PAUSE")
        self.until(lambda: self.hear().count("PAUSED") == 2)
        self.say(f"SAVE\tpath={self.card}/game.2.state\tpreview={self.card}/game.2.bmp")
        self.say("RESUME")
        self.frames(60)
        self.say(f"SAVE\tpath={self.card}/game.quick.state")       # and one while it runs
        self.frames(60)
        if back:
            self.say("PAUSE")
            self.until(lambda: self.hear().count("PAUSED") == 3)
            self.say("SETCLIP\tdo=back"); self.say("RESUME")
            self.frames(60)
        return self.over()
    def cut(self):
        self.proc.send_signal(signal.SIGKILL)
        self.proc.wait()
    def end(self):
        self.say("QUIT")
        try: self.proc.wait(20)
        except subprocess.TimeoutExpired: self.proc.kill()

def count(path):
    try: return int(open(path).read().split()[0])
    except (OSError, ValueError, IndexError): return None

KEPT = {"file": "game.gb.own", "card": "game.gb.card", "folder": "STUB/game.gb/DATA.BIN"}
for kind, its in KEPT.items():
    for asks in ("open", "init", "load"):
        name = f"{kind}-{asks}"
        d = Handheld(name, STUBCORE_KEEPS=kind, STUBCORE_ASKS=asks, STUBCORE_SAVE_WRITE="850:99")
        d.game()
        was = sums(d.card)
        check(f"a {kind}, its folder asked for at {asks}: the game leaves its own", count(f"{d.card}/{its}") == 1 and "game.auto.state" in was, sorted(was))
        said = d.clip()
        check("  its clip is played, and played on from", "clip_refused" not in said and "EXIT" in said, (said[-300:], d.text()[-600:]))
        check("  and nothing in the game's folder is another", sums(d.card) == was, changed(sums(d.card), was))
        check("  a state asked for there is refused, and said so", said.count("code=save_failed") == 2, said[-400:])
        check("  and the clip is there again after it", d.text().count("clip: shown from") == 2, d.text()[-600:])
        d.game()
        check("  the game goes on with its own after it", count(f"{d.card}/{its}") == 2, (count(f"{d.card}/{its}"), count(f"{d.apart}/{its}")))
        d.end()
        # A handheld just started: the clip is the first the core is opened for
        d = Handheld(name, STUBCORE_KEEPS=kind, STUBCORE_ASKS=asks)
        was = sums(d.card)
        d.clip(back=False)
        check("  the clip first: the same", sums(d.card) == was, changed(sums(d.card), was))
        d.game()
        check("  and the game after it saves in its own folder", count(f"{d.card}/{its}") == 3, (count(f"{d.card}/{its}"), count(f"{d.apart}/{its}")))
        was = sums(d.card)
        d.clip(cut="on" if asks == "load" else "shown")
        check("  the power gone in the clip: the same", sums(d.card) == was, changed(sums(d.card), was))
        d = Handheld(name, STUBCORE_KEEPS=kind, STUBCORE_ASKS=asks)
        was = sums(d.card)
        d.clip(cut="shown" if asks == "load" else "on")
        check("  and as the first thing after a start", sums(d.card) == was, changed(sums(d.card), was))
        d = Handheld(name, STUBCORE_KEEPS=kind, STUBCORE_ASKS=asks)
        d.game()
        check("  and the game goes on with its own", count(f"{d.card}/{its}") == 4, count(f"{d.card}/{its}"))
        d.end()

# One that writes as it is put down
for asks in ("open", "init", "load"):
    d = Handheld(f"late-{asks}", STUBCORE_KEEPS="late", STUBCORE_ASKS=asks)
    d.game()
    at, was = f"{d.card}/game.gb.late", sums(d.card)
    check(f"a core that writes as it is put down, its folder asked for at {asks}: not yet", not os.path.exists(at))
    then = []
    said = d.clip(seen=lambda: then.append(sums(d.card)))
    check("  the clip is played", "clip_refused" not in said and "EXIT" in said and then, (said[-300:], d.text()[-600:]))
    check("  its game's was written before the clip began, to its game's folder", then and changed(then[0], was) == ["./", "game.gb.late"], then and changed(then[0], was))
    check("  and the clip's is not there", then and sums(d.card) == then[0], then and changed(sums(d.card), then[0]))
    check("  the game after it is played", "EXIT" in d.game(), d.text()[-300:])
    d.end()

# A set that arrives late: in a game it is watched, in a clip it is not
sets = f"{TMP}/set.txt"
open(sets, "w").write("5001\t0xH0000>=0\n")
d = Handheld("earn")
said = d.clip(sets=sets)
check("an achievement set sent while a clip is played on is not watched", "count=0" in said and "CHEEVO\t" not in said, said[-500:])
d.say(f"RUN\tcore={STUB}\trom={d.rom}\tsaves={d.card}")
d.frames(60)
d.say(f"SETCHEEVOS\tpath={sets}\tconsole=4")
d.until(lambda: "count=1" in d.hear(), 10)
check("  in the game after it, it is", "count=1" in d.over())
d.end()

# The battery went empty while a clip was written
def whole(path):
    b, at, kinds = open(path, "rb").read(), 8, []
    while at + 12 <= len(b):
        n, kind = struct.unpack(">I4s", b[at:at + 8])
        if len(b) < at + 12 + n or zlib.crc32(b[at + 4:at + 8 + n]) != struct.unpack(">I", b[at + 8 + n:at + 12 + n])[0]: return False
        kinds.append(kind)
        at += 12 + n
    return at == len(b) and b[:8] == b"\x89PNG\r\n\x1a\n" and kinds[-1:] == [b"IEND"] and b"zyRw" in kinds and b"zyMt" in kinds
def writing(name, most=None):
    """A Diatom that writes a clip, its card with room for `most` bytes of it, and what is there of the clip whenever it is asked"""
    shots = f"{TMP}/{name}/shots"
    d = Handheld(name, most, DIATOM_INPUT_SCRIPT=f"300:select;303:{H};315:{H}+x;318:{H};330:;", STUBCORE_STATE_PAD="4000000 noise",
                 STUBCORE_INPUT_LOG="/dev/null")      # its log of every frame would be at that byte first
    d.say(f"RUN\tcore={STUB}\trom={d.rom}\tsaves={d.card}\trewind=30\thotkeys=rewind:l2\tshots={shots}/Game\tclipof=GB/game.gb")
    return d, lambda: [f"{shots}/{n}" for n in os.listdir(shots)] if os.path.isdir(shots) else []
LONG = 120                               # s, for a slow computer: no wait ends by it where all is well
def first(there, end=""):
    """When a file with that `end` of its name is there"""
    until = time.monotonic() + LONG
    while time.monotonic() < until and not any(n.endswith(end) for n in there()): pass
    return time.monotonic()
# One written to its end: how long it is, and how long it goes without its name,
# which is a moment on one computer and much more on another
d, there = writing("whole")
at = first(there)
unnamed = first(there, ".clip") - at
d.until(lambda: "clip written" in d.text(), LONG)
d.cut()
done = there()
check("a clip is written to its end, and is there whole", len(done) == 1 and done[0].endswith(".clip") and whole(done[0]), (done, d.text()[-600:]))
size = os.path.getsize(done[0]) if done else 0
if not size: ended("clipsaves")          # no length to cut one at
# The power goes at any moment of that: a clip is there whole, or under no
# clip's name. Until it has gone as the file was there and had not got its name
halves, part, i = [], [], 0
while i < 5 or (i < 24 and not part):
    d, there = writing(f"cut{i}")
    first(there)
    time.sleep(unnamed * (i % 5) / 4)
    d.cut()
    part += [n for n in there() if not n.endswith(".clip")]
    halves += [n for n in there() if n.endswith(".clip") and not whole(n)]
    i += 1
check(f"the power gone {i} times in the {unnamed * 1000:.1f} ms it has no name, {len(part)} before it had it: a clip is there whole, or is not there", not halves and part, (halves, part))
for share in (3, 6, 9):
    d, there = writing(f"full{share}", size * share // 10)
    d.until(lambda: "clip failed" in d.text() or "clip written" in d.text(), LONG)
    d.cut()
    check(f"  a card with room for {share} tenths of it: nothing of it is there, and it says so", not there() and "clip failed" in d.text(), (there(), d.text()[-600:]))

ended("clipsaves")
