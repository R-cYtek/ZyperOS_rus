"""A software core's frames reach the panel without a second copy, end to end
against the stub core.

Diatom copies a frame once, out of the core's buffer (diatom_on_video), and
hands that buffer to the port in exchange for an old one
(diatom_port_present_swap): a DS frame is 393 KB, and the port's own copy was
on the thread the game runs on. A frame run undrawn under frameskip=late is
never on the panel, so its pixels are not copied at all.

What is held here:

  - every picture shown was exchanged, and every frame left undrawn was left
    where it was, by the summary's counts against the stub's own log;
  - what reads the picture afterwards reads the one on the panel and not the
    old frame the port gave back: the preview of a pause, of a game that went
    on after it, and of an exit. The desktop port fills the buffer it gives
    back with 0xA5 (DIATOM_TEST_SWAP=1), a color the stub never draws;
  - so does a preview made again after the presents were stopped, the game
    stopped from its pause (the port may have let its buffers go by then: the
    desktop one writes over the last it took);
  - a core that hands over its new picture on the undrawn frame and nothing
    (NULL, "the last one again") on the drawn one after it has its frames
    copied from then on;
  - a new game's first preview is its own, and so is one of two screens;
  - a picture that stands still while others go to the panel over it (fast
    forward's words, and the picture without them after, and the tape) is
    still the frame: the desktop port writes over the buffer it took once it
    is given other pixels, as a handheld's port does after a turn or two. That
    was a crash there, where a larger picture needed the buffer grown.

A screenshot and the blurred Border read the same frame by paths of their own:
test/shotfeel.py and test/border.py run with the buffer filled the same way.

On the desktop port's test clock, so the same frames are late on any machine.
Needs build/desktop (diatom and stubcore.so) and SKIPS without it.

    python3 test/frameswap.py [diatom stubcore.so]
"""
import os, re, socket, struct, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
BIN = sys.argv[1] if len(sys.argv) > 2 else f"{ROOT}/build/desktop/diatom"
STUB = sys.argv[2] if len(sys.argv) > 2 else f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = scratch.folder("diatom-frameswap-")
fails = []

def check(name, ok, got=""):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

# What the stub draws with (stubcore.c), RGB565 and back as the preview has it
INKS = [(24, 24, 32), (48, 52, 64), (200, 200, 210), (255, 255, 255), (220, 90, 40)]

def near(a, b):
    return all(abs(x - y) <= 8 for x, y in zip(a, b))

def picture(path):
    """None, or how many of a preview's pixels are no color of the stub's,
    and whether its border is white all round, as every frame of the stub's"""
    try:
        with open(path, "rb") as f: d = f.read()
        at, (w, h) = struct.unpack_from("<I", d, 10)[0], struct.unpack_from("<ii", d, 18)
    except (OSError, struct.error):
        return None
    pitch, odd, known = (w * 3 + 3) & ~3, 0, {}
    def px(x, y):
        o = at + y * pitch + x * 3
        return d[o + 2], d[o + 1], d[o]
    for y in range(abs(h)):
        for x in range(w):
            c = px(x, y)
            if c not in known: known[c] = any(near(c, i) for i in INKS)
            odd += not known[c]
    edge = all(near(px(x, y), INKS[3]) for x in range(w) for y in (0, abs(h) - 1))
    return odd, edge

class Game:
    """One Diatom, one game at a time"""
    def __init__(self, tag, **extra):
        self.sock, self.log = f"{TMP}/{tag}.sock", f"{TMP}/{tag}.shown"
        self.out = f"{TMP}/{tag}.out"
        self.f = open(self.out, "w")
        self.p = subprocess.Popen(
            [BIN, "--socket", self.sock, "--save", TMP, "--system", TMP], stdout=self.f,
            stderr=subprocess.STDOUT,
            env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                     SDL_AUDIODRIVER="dummy", DIATOM_TEST_CLOCK="0", DIATOM_TEST_SWAP="1",
                     STUBCORE_SKIPPABLE="1", STUBCORE_SHOWN_LOG=self.log, **extra))
        self.until(lambda: os.path.exists(self.sock))
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.s.connect(self.sock)
        self.buf = b""
        self.lines("READY")

    def until(self, cond, timeout=60):
        end = time.time() + timeout
        while time.time() < end:
            if cond(): return True
            time.sleep(0.01)
        return cond()

    def send(self, line): self.s.sendall((line + "\n").encode())

    def lines(self, until, timeout=60):
        got, end = [], time.time() + timeout
        self.s.settimeout(0.05)
        while time.time() < end:
            while b"\n" in self.buf:
                l, self.buf = self.buf.split(b"\n", 1)
                got.append(l.decode(errors="replace").strip())
                if got[-1].startswith(until): return got
            try: d = self.s.recv(65536)
            except socket.timeout: continue
            if not d: break
            self.buf += d
        return got

    def shown(self):
        try:
            with open(self.log) as f: return "".join(l.split()[0] for l in f if len(l.split()) == 2)
        except OSError:
            return ""

    def ran(self, n): return self.until(lambda: len(self.shown()) >= n)

    def quit(self):
        self.send("QUIT")
        try: self.p.wait(60)
        except subprocess.TimeoutExpired: self.p.kill()
        self.f.close()
        with open(self.out, errors="replace") as f: return f.read()

def counts(text):
    """(exchanged, not copied) of each game, from its summary"""
    return [(int(a), int(b)) for a, b in
            re.findall(r"(\d+) picture\(s\) taken by the port without a copy, (\d+) frame\(s\) not copied", text)]

# Slow from the 60th frame on: 25 ms a frame, two left out and one drawn, so a
# pause or a stop is as likely as not right after frames left out
SLOW = "0:2000,60:25000"
g = Game("game", STUBCORE_FRAME_US_AT=SLOW)
p1, p2, p3, p4, p5 = (f"{TMP}/{n}.bmp" for n in ("first", "second", "null", "paused", "two"))
g.send(f"RUN\tcore={STUB}\tframeskip=late\tpreview={p1}")
check("the game ran into its slow stretch", g.ran(200), len(g.shown()))
g.send("PAUSE")
got = g.lines("PAUSED")
check("PAUSED", bool(got) and got[-1].startswith("PAUSED"), got)
got = picture(p1)
check("the pause's preview is the stub's picture, whole", got == (0, True), got)
os.remove(p1) if os.path.exists(p1) else None
n = len(g.shown())
g.send("RESUME")
check("it goes on after the pause", g.ran(n + 90), len(g.shown()) - n)
g.send("PAUSE")
g.until(lambda: os.path.exists(p1))
g.lines("PAUSED")
got = picture(p1)
check("...and the next pause's preview is whole too", got == (0, True), got)
os.remove(p1) if os.path.exists(p1) else None
g.send("RESUME")
g.ran(len(g.shown()) + 45)
g.send("STOP")
g.lines("EXIT")
got = picture(p1)
check("the exit's preview is whole", got == (0, True), got)
one = g.shown()

# A second game in the same Diatom, stopped at once
g.send(f"RUN\tcore={STUB}\tframeskip=late\tpreview={p2}")
g.lines("RUNNING")
g.send("STOP")
g.lines("EXIT")
# ...and one ended from its pause, its preview made again there
got = picture(p2)
check("a second game's first preview is its own, whole", got == (0, True), got)
g.send(f"RUN\tcore={STUB}\tframeskip=late\tpreview={p4}")
g.lines("RUNNING")
g.ran(100)
g.send("PAUSE")
g.lines("PAUSED")
if os.path.exists(p4): os.remove(p4)
g.send("STOP")
g.lines("EXIT")
got = picture(p4)
check("a game ended from its pause: the preview made then is whole", got == (0, True), got)
# Two screens (a DS game): the preview is put together from the frame
g.send(f"RUN\tcore={STUB}\tscreens=2\tframeskip=late\tpreview={p5}")
g.lines("RUNNING")
g.ran(100)
g.send("STOP")
g.lines("EXIT")
got = picture(p5)
check("a game of two screens: its preview has no pixel of the old buffer", got is not None and got[0] == 0, got)
text = g.quit()
c = counts(text)
# The warmup's three frames are presented without an exchange
check("every picture shown was exchanged, every frame left out left where it was",
      bool(c) and c[0] == (one[3:].count("1"), one.count("0")) and c[0][1] > 60,
      (c, one[3:].count("1"), one.count("0")))

# A core with a new picture every second frame, NULL between: where the new
# one falls on a frame left out, the drawn one after it says NULL
g = Game("null", STUBCORE_FRAME_US_AT=SLOW, STUBCORE_DUPE="2")
g.send(f"RUN\tcore={STUB}\tframeskip=late\tpreview={p3}")
g.ran(240)
g.send("STOP")
g.lines("EXIT")
one = g.shown()
text = g.quit()
c = counts(text)
check("a core whose drawn frame repeats the undrawn one: copied from then on",
      "until the core said one was the next's" in text and bool(c) and 0 < c[0][1] < 10,
      ([l for l in text.splitlines() if "without a copy" in l], one.count("0")))
got = picture(p3)
check("...and its preview is whole", got == (0, True), got)

# No new picture from frame 90 on, and SELECT+R2 or L2 from poll 110
def still(tag, script, words, frames, menus=1):
    path = f"{TMP}/{tag}.bmp"
    g = Game(tag, STUBCORE_FRAME_US="2000", STUBCORE_STILL="90", DIATOM_INPUT_SCRIPT=script)
    g.send(f"RUN\tcore={STUB}\tslow=0.5\t{words}\tpreview={path}")
    got = []
    for m in range(menus):
        if m: g.send("RESUME")
        g.ran(frames + m * 200)
        if os.path.exists(path): os.remove(path)
        g.send("PAUSE")
        got += g.lines("PAUSED")
    said, pic = [l for l in got if l.startswith("SPEED")], picture(path)
    g.send("STOP")
    g.lines("EXIT")
    return said, pic, picture(path), g.quit()

FAST = "110:select;113:select+r2;116:select;119:"
said, paused, left, text = still("fast", FAST, "vhs=1", 400)
check("fast forward over a still picture, the tape drawn over it: whole at the pause",
      bool(said) and said[-1].endswith("drawn=1") and paused == (0, True), (said, paused, text[-400:]))
check("...and at the exit", left == (0, True), left)
# The look off, in a language whose words are drawn (src/tapewords.h): over the picture too
with open(f"{TMP}/words", "wb") as f:
    f.write(b"DTTW" + struct.pack("<HH", 1, 1) + b"\0\x05START\x01" + struct.pack("<4H", 32, 16, 2, 11) + bytes(range(256)) * 2)
said, paused, left, text = still("plain", FAST, f"tapewords={TMP}/words", 400)
check("...so without the tape's look, in a language whose words are drawn",
      bool(said) and "the player's language's" in text and paused == (0, True) and left == (0, True), (said, paused, left))
said, paused, left, text = still("menu", FAST, "vhs=1", 400, menus=3)
check("...the menu opened and closed over it, twice", bool(said) and paused == (0, True) and left == (0, True),
      (said, paused, left))
said, paused, left, text = still("back", FAST + ";160:select;163:select+l2;166:select;169:", "vhs=1", 500)
check("...and back at full speed", len(said) > 1 and paused == (0, True) and left == (0, True), (said, paused, left))
said, paused, left, text = still("tape", "400:select;403:select+l2;443:", "rewind=30\thotkeys=rewind:l2", 600)
check("a rewind inside the still picture: whole after it", "landed in" in text and paused == (0, True) and left == (0, True),
      (paused, left, text[-400:]))

if fails:
    print(f"{len(fails)} failed")
    sys.exit(1)
print("ok: each picture goes to the port without a second copy, a frame not shown is not copied, "
      "and a preview is the picture on the panel")
