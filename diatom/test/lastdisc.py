"""The disc a game on several discs was left on, end to end against the stub
core, which keeps its tray as pcsx_rearmed does (test/stubcore.c): each load
starts on the first disc, unless the frontend named another with
set_initial_image before it.

  - left on disc 2 and started again without a state, the game has disc 2 in,
    in the same Diatom and in a new one (the handheld was off between)
  - started over by the player (RUN firstdisc=1), it starts on disc 1
  - left on disc 1 again, it starts on disc 1
  - another game starts on its own disc 1, and one never on another disc has
    no file kept for it
  - a list whose second disc is another file now, with its discs in another
    order or with one alone starts on disc 1, and so does one with a file that
    was cut short, one whose disc is gone from the card and one whose disc the
    core refuses
  - a state made on disc 2 finds disc 2 in, so the core has no lid to open and
    shut; one that brings another disc has that disc kept
  - a .pbp with both discs inside, as a list, and under a new name too
  - disc 2 put in from the menu and the game reset there: the core is reset
    with disc 2 in and the lid shut, and that disc is kept
  - a core whose tray cannot be told a first disc, or that has none before the
    load, starts on disc 1 as it did, and nothing is kept

A PlayStation game that is started from its memory card instead of a state
needs this: with a save made on disc 2 it met disc 1 at every start.

Needs build/desktop (diatom and stubcore.so) and SKIPS without it, as
check-stateplane does. SDL's dummy drivers: no window, no sound.

    python3 test/lastdisc.py
"""
import os, shutil, socket, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
BIN = f"{ROOT}/build/desktop/diatom"
STUB = f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = scratch.folder("diatom-lastdisc-")
SOCK = f"/tmp/diatom-lastdisc-{os.getpid()}.sock"    # a socket's name is short

def game(name, *discs):
    """A game of two made-up discs: their files, and the list that names them"""
    for d in discs:
        with open(f"{TMP}/{d}", "wb") as f: f.write(b"STUB" + bytes(range(60)))
    with open(f"{TMP}/{name}.m3u", "w") as f: f.write("".join(d + "\n" for d in discs))
    return f"{TMP}/{name}.m3u"

fails = []
def check(name, got, want):
    ok = got == want
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}\n         want {want}"))
    if not ok: fails.append(name)

class Diatom:
    def __init__(self, core=STUB, **more):
        self.core = core
        if os.path.exists(SOCK): os.unlink(SOCK)
        self.log = open(f"{TMP}/diatom.log", "a")
        self.p = subprocess.Popen([BIN, "--socket", SOCK, "--save", TMP, "--system", TMP],
                                  env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                                           SDL_AUDIODRIVER="dummy", STUBCORE_EXTS="m3u|pbp", STUBCORE_FULLPATH="1",
                                           **more),
                                  stdout=self.log, stderr=self.log)
        end = time.time() + 30
        while not os.path.exists(SOCK) and time.time() < end: time.sleep(0.05)
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.s.connect(SOCK)
        self.buf = b""
        self.line("READY")

    def line(self, start):
        """The next line that starts with `start`, or None after 30 s"""
        end = time.time() + 30
        self.s.settimeout(0.2)
        while time.time() < end:
            while b"\n" in self.buf:
                l, self.buf = self.buf.split(b"\n", 1)
                if l.decode().startswith(start): return l.decode().strip()
            try: d = self.s.recv(65536)
            except socket.timeout: continue
            if not d: break
            self.buf += d
        return None

    def ask(self, m, start):
        self.s.sendall((m + "\n").encode())
        return self.line(start) or ""

    def play(self, rom, change=None, more="", load=None):
        """The game started without a state (`more`: RUN's other words): the
        disc it starts on. Left on disc `change` (0 or 1), on the one the
        state `load` brings, or on the one it had."""
        if not self.ask(f"RUN\tcore={self.core}\trom={rom}{more}", ("RUNNING", "ERROR")).startswith("RUNNING"):
            return ["refused"]
        first = self.ask("DISC", "DISC\t")
        if change is not None: self.ask(f"SETDISC\tindex={change}", "DISC\t")
        if load: self.ask(f"LOAD\tpath={load}", "LOADED")
        self.ask("STOP", "EXIT")
        return first.split("\t")[1:2]

    def close(self):
        self.s.sendall(b"QUIT\n")
        try: self.p.wait(30)
        except subprocess.TimeoutExpired: self.p.kill()
        self.log.close()
        if os.path.exists(SOCK): os.unlink(SOCK)

def kept(name):
    """What is kept for the game, or None"""
    p = f"{TMP}/{name}.disc"
    if not os.path.exists(p): return None
    with open(p) as f: return f.read()

one, two = ["index=0"], ["index=1"]
A1, A2 = "A Game (Disc 1).cue", "A Game (Disc 2).cue"
a = game("A Game", A1, A2)
b = game("Another", "Another (Disc 1).cue", "Another (Disc 2).cue")

d = Diatom()
check("a game's first start is on disc 1", d.play(a, change=1), one)
check("left on disc 2, it starts on disc 2", d.play(a), two)
check("the disc is kept by its place and its file", kept("A Game"), f"disc=2\nfile={A2}\n")
check("another game starts on its own disc 1", d.play(b), one)
check("and has no file, as it never left disc 1", kept("Another"), None)
d.close()
d = Diatom()
check("left on disc 2, it starts on disc 2 in a new Diatom", d.play(a), two)
check("started over by the player, it starts on disc 1", d.play(a, more="\tfirstdisc=1"), one)
check("and on disc 1 the next time", d.play(a, change=1), one)
check("left on disc 2 again, it starts on disc 2", d.play(a, change=0), two)
check("left on disc 1 again, it starts on disc 1", d.play(a, change=1), one)
game("A Game", A1, "A Game (Bonus).cue")
check("a list whose second disc is another file starts on disc 1", d.play(a), one)
game("A Game", A1, A2)
d.play(a, change=1)
game("A Game", A2, A1)
check("a list in another order starts on its first disc", d.play(a), one)
game("A Game", A1, A2)
d.play(a, change=1)
game("A Game", A1)
check("a list with one disc left starts on it", d.play(a), one)
game("A Game", A1, A2)
for what, text in (("cut short", f"disc=2\nfile={A2}"), ("empty", ""), ("of other words", "disc=two\nfile=\n"),
                   ("past the list", f"disc=9\nfile={A2}\n")):
    with open(f"{TMP}/A Game.disc", "w") as f: f.write(text)
    check(f"a file {what} starts on disc 1", d.play(a), one)
d.play(a, change=1)
os.unlink(f"{TMP}/{A2}")
check("a disc gone from the card starts on disc 1", d.play(a), one)
game("A Game", A1, A2)
d.play(a, change=1)
def spoil():
    with open(f"{TMP}/{A2}", "wb") as f: f.write(b"BAD" + bytes(61))
spoil()
check("a disc the core refuses starts on disc 1", d.play(a), one)
check("and disc 1 is kept", kept("A Game"), f"disc=1\nfile={A1}\n")
game("A Game", A1, A2)
d.close()

# A core that is closed after each game, as one ZyperOS did not ship is
# (core.c, core_is_shipped): the index beside its folder does not name it
os.mkdir(f"{TMP}/cores")
shutil.copy(STUB, f"{TMP}/cores/added.so")
with open(f"{TMP}/.files", "w") as f: f.write(f"{'0' * 64} 1 cores/other.so\n")
d = Diatom(core=f"{TMP}/cores/added.so")
d.play(a, change=1)
check("in a core that is closed after each game it starts on disc 2 too", d.play(a), two)
spoil()
check("which refuses a disc that cannot be read", d.play(a), ["refused"])
check("and starts on disc 1 the next time", d.play(a), one)
game("A Game", A1, A2)
d.close()

# The disc in a state, and the lid the core opens and shuts to change to it
LID, AUTO, SLOT = f"{TMP}/lid.log", f"{TMP}/c.auto.state", f"{TMP}/c.1.state"
def lids():
    if not os.path.exists(LID): return 0
    with open(LID) as f: return f.read().split("\n").count("lid")
c = game("C", "C (Disc 1).cue", "C (Disc 2).cue")
d = Diatom(STUBCORE_TRAY_STATE="1", STUBCORE_TRAY_LOG=LID)
d.play(c, more=f"\texit_state={SLOT}")
d.play(c, change=1, more=f"\texit_state={AUTO}")
check("a state made on disc 2 starts on disc 2", d.play(c, more=f"\tresume={AUTO}"), two)
check("with disc 2 in before it, so no lid opens", lids(), 0)
check("a state of disc 1 loaded in the game changes the disc", (d.play(c, load=SLOT), lids()), (two, 1))
check("and that disc is kept: it starts on disc 1", d.play(c), one)
check("a state of disc 2 starts on disc 2 from there too", d.play(c, more=f"\tresume={AUTO}"), two)
check("and that one is kept", d.play(c), two)
d.close()

# Both discs in one file
def pbp(name):
    with open(f"{TMP}/{name}.pbp", "wb") as f: f.write(b"STUB" + bytes(range(60)))
    return f"{TMP}/{name}.pbp"
d = Diatom()
p = pbp("P")
d.play(p, change=1)
check("a .pbp left on its disc 2 starts on it", d.play(p), two)
check("another .pbp starts on its own disc 1", d.play(pbp("Q")), one)
os.rename(p, f"{TMP}/P New.pbp")
os.rename(f"{TMP}/P.disc", f"{TMP}/P New.disc")
check("under a new name it starts on disc 2", d.play(f"{TMP}/P New.pbp"), two)
d.close()

# Disc 2 and Reset in the menu, over the game it holds
d = Diatom(STUBCORE_TRAY_LOG=LID)
for what, r in (("a list", game("R", "R (Disc 1).cue", "R (Disc 2).cue")), ("a .pbp", pbp("R2"))):
    if os.path.exists(LID): os.unlink(LID)
    d.ask(f"RUN\tcore={STUB}\trom={r}", "RUNNING")
    d.ask("PAUSE", "PAUSED")
    d.ask("SETDISC\tindex=1", "DISC\t")
    d.ask("RESET", "RESETDONE")
    d.s.sendall(b"RESUME\n")
    now = d.ask("DISC", "DISC\t").split("\t")[1:2]
    d.ask("STOP", "EXIT")
    with open(LID) as f: said = f.read()
    check(f"{what} reset with disc 2 in is on disc 2", (now, said), (two, "reset, disc 2\n"))
    check(f"and {what} starts on disc 2 the next time", d.play(r), two)
d.close()

# Cores that cannot be told. Each start in a Diatom of its own, as blueMSX's is
for how in ("plain", "late"):
    t = game(f"T {how}", "T (Disc 1).cue", "T (Disc 2).cue")
    d = Diatom(STUBCORE_TRAY=how)
    check(f"a {how} tray starts on disc 1", d.play(t, change=1), one)
    d.close()
    d = Diatom(STUBCORE_TRAY=how)
    check(f"a {how} tray left on disc 2 starts on disc 1", d.play(t), one)
    d.close()
    check(f"and nothing is kept for a {how} tray", kept(f"T {how}"), None)

print(f"\n{'FAILED: ' + ', '.join(fails) if fails else 'the last disc: all ok'}")
sys.exit(1 if fails else 0)
