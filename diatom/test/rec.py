"""A screen recording (src/rec.h; ZyperOS's DESIGN.md 11.61), end to end
against the stub core: MENU's screenshot chord by script
(DIATOM_INPUT_SCRIPT), and in the encoder's place (RUN rec=) test/fakerec.c,
which writes down what it is handed (src/recproto.h) and can be as slow, as
stuck or as broken as an encoder can.

  - The chord: let go before hold-record it is a screenshot, of the frame at
    the press; held that long it starts a recording and takes none; a press
    while one runs ends it and takes none either, nor does one while its file
    is still being closed, and the buttons kept down start no other. With RUN rec=off a
    hold is the screenshot and says so; with none the press is one at once.
  - What is handed over: every frame the panel gets, the core's own, and all
    the core's sound, each at its place on the sound's clock, evenly, also
    where the core hands its sound over in bursts, or changes its size.
  - The file keeps the frame's pixels and takes its shape from the display
    mode at the start, including a turned game or a border's window.
  - The game never waits: with an encoder that takes four frames a second, or
    none at all until the game is long past the recording's end, the frame
    loop goes on, frames are dropped and counted, and no sound is. That it
    also runs at its rate is on the clock, which a busy machine moves: --rate.
  - It ends by itself: its file at 4 GB, the card nearly full, the
    game's end; and an encoder that dies, or that is not there, ends the
    recording and not the game.
  - The menu's time is not in it: it goes on as the game does, or ends there
    where the launcher says so. SELECT under MENU pauses the same way, for the
    launcher's Quick Settings, and one asked for over the paused game (SETREC
    begin=1) begins with the first frame after it.
  - Fast forward is its silence in the file, as long as it took.

On the wall clock, since that is what the encoder's slowness is on: what is
held to a number here is a count, a place on the sound's clock, or a rate
beside the core's own of the same frames. A computer can stand still anywhere
in a run and it says nothing of the recording: where a press itself would be
another in that time, the run is on the test clock (PRESSED), and so is the one
whose fast part is held to how long it took.

Needs build/desktop (diatom, stubcore.so and fakerec) and SKIPS without it. SDL's dummy
drivers: no window, no sound.

    python3 test/rec.py [-k WORD]    only the runs whose name has WORD
    python3 test/rec.py --rate       the game's rate with those two encoders,
                                     on a machine that does nothing else
"""
import glob, os, re, shutil, signal, socket, struct, subprocess, sys, time, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
BIN = f"{ROOT}/build/desktop/diatom"
STUB = f"{ROOT}/build/desktop/stubcore.so"

FAKE = f"{ROOT}/build/desktop/fakerec"
if not (os.path.exists(BIN) and os.path.exists(STUB) and os.path.exists(FAKE)):
    print("skipped: no build/desktop/diatom, stubcore.so and fakerec (make; make stub check-rec)")
    sys.exit(0)

RATE_ROWS = "--rate" in sys.argv[1:]      # make check-recrate
ONLY = sys.argv[2] if len(sys.argv) > 2 and sys.argv[1] == "-k" else ""
TMP = scratch.folder("diatom-rec-")
# Who shares the screen, for the desktop build (DIATOM_SHARE_STATE): the file
# in /tmp is one for the whole computer, and a launcher of another check takes
# it away as a share of its own ends
STATE = f"{TMP}/share.state"

FPS = 59.7275
RATE = 32040.0
HOLD = int(re.search(r"#define DS_MS_HOLD_RECORD (\d+)", open(f"{ROOT}/port/design.h").read()).group(1))
F = lambda ms: int(ms * FPS / 1000) + 1       # that long, in frames, and one more
HELD = F(HOLD) + 6                            # held past the hold, a loaded machine's turn or two more

fails = []
def check(name, ok, got=None):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

class Run:
    pass

def came(path):
    """What fakerec wrote down"""
    g = {"argv": [], "frames": [], "sound": [], "end": None}
    for l in open(path):
        k, *v = l.rstrip("\n").split("\t")
        if k == "A": g["argv"] = v
        elif k == "F": g["frames"].append([int(x) for x in v])
        elif k == "S": g["sound"].append([int(v[0]), int(v[1]), v[2] == "1"])
        elif k == "E": g["end"] = int(v[0])
    return g

def run(tag, script, frames, rec=FAKE, keys="", env=None, fake="", resume=0.0, until=None, stop=True, say="", menu="", held=0):
    """One game: its lines, its log, and the recordings' own logs. `held`: the
    encoder that is stuck is let go when the game has gone on that far"""
    if ONLY and ONLY not in tag or RATE_ROWS and fake not in ("slow", "stuck"): return None
    print(f"{tag}:")
    r = Run()
    sock, base = f"{TMP}/s{len(os.listdir(TMP))}", f"{TMP}/{tag}/Screenshots/Stub/Game"
    inp = f"{TMP}/{tag}.input"
    for old in (inp, f"{inp}.at"):               # a run done again counts its own frames
        if os.path.exists(old): os.remove(old)
    e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software", SDL_AUDIODRIVER="dummy",
             DIATOM_INPUT_SCRIPT=script, STUBCORE_INPUT_LOG=inp, STUBCORE_SHOWN_LOG=f"{inp}.at",
             DIATOM_HOLD_LOG="1", FAKE_REC=fake, DIATOM_SHARE_STATE=STATE,
             # the buffer the port gives back is written over: a recording's
             # picture or a shot made of it is not the game's (test/frameswap.py)
             DIATOM_TEST_SWAP="1")
    # Room for the whole of a recording, but where it is the encoder that is
    # slow: a busy machine can keep a quick one from its turn for longer than
    # the 0.8 s a handheld's has room for, and what is dropped then is right
    if fake not in ("slow", "stuck"): e["DIATOM_REC_RING"] = "600"
    go = f"{TMP}/{tag}.go"
    if held: e["FAKE_REC_GO"] = go
    e.update(env or {})
    logf = open(f"{TMP}/{tag}.log", "w")
    p = subprocess.Popen([BIN, "--socket", sock, "--save", TMP, "--system", TMP], env=e,
                         stdout=logf, stderr=subprocess.STDOUT)
    end = time.time() + 30
    while not os.path.exists(sock) and time.time() < end: time.sleep(0.02)
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(sock)
    s.settimeout(0.05)
    r.got, buf = [], b""
    def pump(seconds, done):
        nonlocal buf
        end = time.time() + seconds
        while time.time() < end and not done():
            try:
                d = s.recv(65536)
                if not d: return
                buf += d
            except socket.timeout: pass
            while b"\n" in buf:
                l, buf = buf.split(b"\n", 1)
                l = l.decode().strip()
                r.got.append(l)
                if l.startswith("PAUSED"):
                    if menu: s.sendall(f"{menu}\n".encode())
                    time.sleep(resume)
                    s.sendall(b"RESUME\n")
    def polls():
        try:
            with open(inp) as f: return sum(1 for _ in f)
        except OSError: return 0
    pump(30, lambda: any(l.startswith("READY") for l in r.got))
    extra = (f"\trec={rec}" if rec else "") + keys
    s.sendall(f"RUN\tcore={STUB}\tmenukeys=shot:l1,lock:l2\tshots={base}{extra}\n".encode())
    if held:
        ended = lambda: "diatom: rec pill off" in open(f"{TMP}/{tag}.log").read()
        pump(90, lambda: polls() >= held and ended())
        r.went, r.ended, r.early = polls(), ended(), [l for l in r.got if l.startswith("REC\t")]
        open(go, "w").close()
    if say:
        pump(30, lambda: polls() >= frames // 2)
        s.sendall(f"{say}\n".encode())
    pump(90, lambda: polls() >= frames and (until is None or until(r.got)))
    r.polls = polls()
    r.told = until is None or until(r.got)        # before the game is asked to end
    if stop: s.sendall(b"STOP\n")
    pump(30, lambda: any(l.startswith("EXIT") for l in r.got))
    s.sendall(b"QUIT\n")
    try: p.wait(30)
    except subprocess.TimeoutExpired: p.kill()
    r.log = open(f"{TMP}/{tag}.log").read()
    r.at = [int(l.split()[1]) for l in open(f"{inp}.at") if l.endswith("\n")]
    r.shots = sorted(glob.glob(f"{glob.escape(os.path.dirname(base))}/*.png"))
    r.files = sorted(glob.glob(f"{glob.escape(os.path.dirname(base))}/*.mp4"))
    r.recs = [came(f) if rec == FAKE else f for f in sorted(glob.glob(f"{glob.escape(os.path.dirname(base))}/*.mp4"))]
    r.names = [os.path.basename(f) for f in sorted(glob.glob(f"{glob.escape(os.path.dirname(base))}/*.mp4"))]
    m = re.search(r"diatom: (\d+) frames in ([\d.]+)s = ([\d.]+) fps", r.log)
    r.fps = float(m.group(3)) if m else 0
    m = re.search(r"recording saved .*?: \d+x\d+, ([\d.]+) s, (\d+) frame\(s\), (\d+) dropped, (\d+) piece", r.log)
    r.saved = (float(m.group(1)), int(m.group(2)), int(m.group(3)), int(m.group(4))) if m else None
    m = re.search(r"recording saved .*?: (\d+x\d+), .* the game at ([\d.]+)% of its speed( \(and fast forward\))?,", r.log)
    r.said = (m.group(1), float(m.group(2)), bool(m.group(3))) if m else None
    m = re.search(r"recording saved .*, the encoder ([\d.]+) s of CPU", r.log)
    r.cpu = float(m.group(1)) if m else None
    return r

lines = lambda r, word: [l for l in r.got if l.startswith(word)]
said = lambda word: lambda got: any(l.startswith(word) for l in got)

def png(path):
    """The pixels of a PNG as Diatom writes it"""
    data, at, idat = open(path, "rb").read(), 8, b""
    while at < len(data):
        n, kind = struct.unpack(">I4s", data[at:at + 8])
        if kind == b"IDAT": idat += data[at + 8:at + 8 + n]
        at += 12 + n
    return zlib.decompress(idat)

def turns(on, off):
    """The least and the most turns of the game in a recording that a hold from
    frame `on` starts and the press at `off` ends. It begins with the hold's
    two buttons down, at which of its frames is the clock's to say (a hold is
    600 ms, however many frames a busy computer gets into it), and ends at the
    press, not a hold later"""
    return off - (on + HELD), off + 3 - on

def speed(r, g, off, menu=0, rest=0.0):
    """Between what the game ran at, per cent of its speed, while recording `g`
    was made, which the press at frame `off` ended: from when the core started
    each of its frames, a frame or two more or less at each end. The whole
    run's rate is another: a computer can stand still before the recording or
    after it. The launcher's menu, opened at frame `menu`, is not the game's
    time: `rest` seconds of it at least, and at most all of that frame's"""
    n = round(g["end"] / RATE * FPS)
    most = max(r.at[i + 1] - r.at[i] for i in range(menu - 2, menu + 2)) if menu else 0
    ran = [100 * (b - a) / FPS / ((r.at[b] - r.at[a] - out) / 1e6) for out in (rest * 1e6, most)
           for a in range(off - n - 2, off - n + 3) for b in range(off - 2, off + 3)]
    return min(ran), max(ran)

def whole(r, i=0, dropped=False):
    """A recording as it came: its sound with nothing missing, its frames in
    their order and evenly on the clock"""
    g = r.recs[i]
    at, gaps = None, 0
    for a, n, _ in g["sound"]:
        if at is not None and a != at: gaps += 1
        at = a + n
    check("its sound whole, each piece where the last one ended", g["sound"] and not gaps, (len(g["sound"]), gaps))
    fr = [f[0] for f in g["frames"]]
    check("its frames in order, the first at the start", fr and fr[0] == 0 and all(b > a for a, b in zip(fr, fr[1:])), fr[:4])
    if not dropped:
        step = RATE / FPS
        off = [b - a - step for a, b in zip(fr[1:], fr[2:])]
        check("and evenly: each a frame after the last, within 2 ms", off and max(map(abs, off)) <= 2 * RATE / 1000,
              (min(off or [0]), max(off or [0])))
    check("the end where the sound ends", g["end"] == at, (g["end"], at))
    return g

M, ML = "menu", "menu+l1"
# A press is let go by its frames and judged by the clock: a computer that
# stands still in it for longer than hold-record would make a hold of it. With
# nothing recorded a run can be on Diatom's test clock (port/desktop.c), which
# goes on by the frames alone
PRESSED = {"DIATOM_TEST_CLOCK": "1"}

r = run("a press", f"40:{M};43:{ML};60:{M};63:;", 90, env=PRESSED, until=said("SHOT\t"))
if r:
    check("a screenshot, taken once it is let go, and no recording",
          lines(r, "HOTKEY") == ["HOTKEY\tkey=shot"] and len(r.shots) == 1 and not r.recs and "recording" not in r.log, r.got)
    check("MENU let go after it opens nothing", not lines(r, "PAUSED"), r.got)
    first = r.shots[0] if r.shots else None
    q = run("a press as long", f"40:{M};43:{ML};46:{M};49:;", 90, env=PRESSED, until=said("SHOT\t")) if not ONLY else None
    if q and first:
        check("of the frame at the press, however long the press is", png(first) == png(q.shots[0]), "another frame")

T0 = 40
r = run("held, and pressed again and kept down", f"{T0}:{M};{T0+3}:{ML};{T0+3+HELD}:;200:{M};203:{ML};{203+HELD}:;", 203 + HELD + 10, until=said("REC\t"))
if r:
    check("HOTKEY key=rec as it starts, REC path= once it is saved, and no screenshot",
          lines(r, "HOTKEY") == ["HOTKEY\tkey=rec"] and len(lines(r, "REC\tpath=")) == 1 and not r.shots, r.got)
    check("the file is named as a screenshot is, .mp4",
          len(r.names) == 1 and re.fullmatch(r"Game \d{4}-\d\d-\d\d \d\d\.\d\d\.\d\d\.mp4", r.names[0]), r.names)
    g = whole(r)
    least, most = turns(T0 + 3, 203)          # that none between is lost is whole()'s
    check("from the hold to the press", least <= len(g["frames"]) <= most, (least, len(g["frames"]), most))
    check("the core's own frames, 256x224 RGB565, each another", all(f[1:4] == [256, 224, 0] and f[5] == 256 * 224 * 2 for f in g["frames"])
          and len({f[4] for f in g["frames"]}) >= 32, (g["frames"][:2], len({f[4] for f in g["frames"]})))
    a = g["argv"]
    check("the encoder is told the rate, the pictures a second and the shape",
          abs(float(a[3]) - RATE) < 1 and abs(float(a[5]) - FPS) < 0.01 and abs(float(a[7]) - 4 / 3) < 0.01, a)
    check("and to leave 200 MB on the card", a[8:10] == ["--min-free", "200000000"], a)
    check("none dropped", r.saved and r.saved[2] == 0 and r.saved[3] == 0, r.saved)
    ran = speed(r, g, 203)
    check("the log says its size, and the speed of the game while it recorded",
          r.said and r.said[0] == "256x224" and ran[0] - 1 < r.said[1] < ran[1] + 1 and not r.said[2], (r.said, ran))
    pill = re.findall(r"rec pill (on|off)", r.log)
    check("the pill is up from the one to the other", pill == ["on", "off"], pill)

r = run("a press while it records", f"40:{M};43:{ML};{43+HELD}:;130:{M};133:{ML};136:{M};139:;200:{M};203:{ML};{203+HELD}:;",
        203 + HELD + 10, until=lambda got: sum(l == "HOTKEY\tkey=rec" for l in got) == 2)
if r:
    check("the first press ends it with no screenshot, and a hold after it starts another",
          lines(r, "HOTKEY") == ["HOTKEY\tkey=rec"] * 2 and not r.shots and len(r.recs) == 2
          and len(r.recs[0]["frames"]) <= 133 + 3 - 43, (r.got, [len(g["frames"]) for g in r.recs]))

r = run("a press while it is saved", f"40:{M};43:{ML};{43+HELD}:;130:{M};133:{ML};136:{M};139:{ML};142:{M};145:;",
        200, fake="slow", until=said("REC\t"))
if r:
    check("the second press is nothing: one file, and no screenshot",
          lines(r, "HOTKEY") == ["HOTKEY\tkey=rec"] and not r.shots and len(r.recs) == 1, r.got)

r = run("not this system's", f"40:{M};43:{ML};{43+HELD}:;", 120, rec="off", until=said("SHOT\t"))
if r:
    check("rec=off: a hold is the screenshot, and why", lines(r, "HOTKEY") == ["HOTKEY\tkey=norec", "HOTKEY\tkey=shot"] and
          len(r.shots) == 1 and not r.recs, r.got)

r = run("not this system's, and the whole screen can be", f"40:{M};43:{ML};{43+HELD}:;", 120, rec="off", keys="\trecwhole=1")
if r:
    check("recwhole=1: a hold is the launcher's, with no screenshot", lines(r, "HOTKEY") == ["HOTKEY\tkey=recwhole"] and
          not r.shots and not r.recs, r.got)

# One at a time: the screen is shared, by a program called what the sender is
# (port/sharesign.h), and its file is this test's own
os.symlink(sys.executable, f"{TMP}/zystream")
def sender():
    """One that lives longer than any run here, and its file"""
    p = subprocess.Popen([f"{TMP}/zystream", "-c", "import time; time.sleep(3600)"])
    with open(STATE, "w") as f: f.write(f"pid {p.pid}\nviewers 1\n")
    return p
def asked(p, within):
    """It is asked to end, in that many seconds: not that it ended by itself"""
    try: return p.wait(within) == -signal.SIGTERM
    except subprocess.TimeoutExpired: return False
share = sender()
r = run("the screen shared, a press", f"40:{M};43:{ML};46:{M};49:;", 90, env=PRESSED, until=said("SHOT\t"))
if r: check("a screenshot: a shared screen is no recording", lines(r, "HOTKEY") == ["HOTKEY\tkey=shot"] and len(r.shots) == 1, r.got)
r = run("the screen shared and recorded, a press", f"40:{M};43:{ML};46:{M};49:;", 90, env=PRESSED, keys="\trecwhole=2")
if r: check("the recording's end, and no screenshot", lines(r, "HOTKEY") == ["HOTKEY\tkey=recstop"] and not r.shots, r.got)
# The second hold has 8 s from the first, so the test clock here too
r = run("the screen shared", f"40:{M};43:{ML};{43+HELD}:;200:{M};203:{ML};{203+HELD}:;", 203 + HELD + 60, env=PRESSED)
if r:
    check("the first hold says so and records nothing, the second ends the share and records",
          lines(r, "HOTKEY") == ["HOTKEY\tkey=recshared", "HOTKEY\tkey=rec"] and len(r.recs) == 1 and not r.shots, r.got)
    check("the sender was asked to end", asked(share, 5), share.poll())
if share.poll() is None: share.kill(); share.wait()
# The pill of a share: one the display refuses ends it, after five seconds with no two looks more than one apart,
# and one it takes does not. 480 frames are eight on the test clock
for refused in (False, True):
    share = sender()
    r = run(f"the screen shared, and the display {'refuses' if refused else 'takes'} the pill", "", 480,
            env=dict(PRESSED, DIATOM_PILL_REFUSED="1") if refused else PRESSED)
    if r:
        check("the share ends, and the log says why" if refused else "the share goes on",
              (asked(share, 5) if refused else not asked(share, 1) and share.poll() is None) and
              ("takes no sign" in r.log) == refused, (share.poll(), r.log[-400:]))
    if share.poll() is None: share.kill()
    share.wait()
os.unlink(STATE)

r = run("no rec= at all, and the whole screen can be", f"40:{M};43:{ML};46:{M};49:;80:{M};83:{ML};{83+HELD}:;", 160, env=PRESSED,
        rec="", keys="\trecwhole=1", until=said("SHOT\t"))
if r:
    check("a press is a screenshot, and a hold the launcher's", lines(r, "HOTKEY") == ["HOTKEY\tkey=shot", "HOTKEY\tkey=recwhole"] and
          len(r.shots) == 1, r.got)

r = run("this system's, and the whole screen can be", f"40:{M};43:{ML};{43+HELD}:;200:{M};203:{ML};{203+HELD}:;", 203 + HELD + 10,
        keys="\trecwhole=1", until=said("REC\t"))
if r:
    check("the hold is the game's own", lines(r, "HOTKEY") == ["HOTKEY\tkey=rec"] and len(r.recs) == 1, r.got)

r = run("this system's, and one of the whole screen runs", f"40:{M};43:{ML};{43+HELD}:;", 120, keys="\trecwhole=2")
if r:
    check("recwhole=2: the press ends that one, kept down it begins none", lines(r, "HOTKEY") == ["HOTKEY\tkey=recstop"] and
          not r.shots and not r.recs, r.got)

r = run("SELECT's screenshot, and one of the whole screen runs", "40:select;43:select+l1;46:;", 90,
        keys="\trecwhole=2\thotkeys=shot:l1")
if r:
    check("ends it too", lines(r, "HOTKEY") == ["HOTKEY\tkey=recstop"] and not r.shots, r.got)

r = run("the whole screen's, and its pill", f"40:{M};43:;", 120, keys="\trecwhole=2\trecms=65000")
if r:
    at = [int(x) for x in re.findall(r"rec pill beside the frame at=(\d+)", r.log)]
    check("beside the frame, from the time it has", at and 65000 <= at[0] < 95000 and not re.findall(r"rec pill on", r.log),
          r.log[-400:])
    check("and again after the game's menu, later", len(at) == 2 and at[1] > at[0], at)

words = f"{TMP}/words.dtov"
with open(words, "wb") as f: f.write(b"DTOV" + bytes([40, 0, 8, 0]) + b"\xff" * (40 * 8 * 4))
for again in (False, True):
    r = run(f"the whole screen's, and {'its second' if again else 'its first'} words", "", 120, keys="\trecwhole=2\trecms=100",
            say=f"SETREC\tpath={words}" + ("\trecagain=1" if again else ""))
    if r:
        got = re.findall(r"rec pill (on words=\d+x\d+|again)", r.log)
        check("SETREC: the words, and open again only for the second", got == ["on words=40x8"] + ["again"] * again, r.log[-400:])

# Never let go: a picture while the game runs is one of the press alone
r = run("no recording here", f"40:{M};43:{ML}", 80, rec="", until=said("SHOT\t"))
if r:
    check("no rec=: the screenshot at the press, still held", lines(r, "HOTKEY") == ["HOTKEY\tkey=shot"] and r.told and
          len(r.shots) == 1, (r.told, r.got))

r = run("sound in bursts", f"40:{M};43:{ML};{43+HELD}:;260:{M};263:{ML};{263+HELD}:;", 263 + HELD + 10,
        env={"STUBCORE_SOUND_BURST": "6"}, until=said("REC\t"))
if r:
    g = r.recs[0] if r.recs else {"frames": [], "sound": []}
    fr = [f[0] for f in g["frames"]]
    off = [b - a for a, b in zip(fr[2:], fr[3:])]
    check("a core that hands its sound over every few frames: its frames still a frame apart",
          len(off) > 150 and max(off) < 2 * RATE / FPS and min(off) > RATE / FPS / 3, (min(off or [0]), max(off or [0])))
    s = g["sound"]
    check("and its sound whole", all(a[0] + a[1] == b[0] for a, b in zip(s, s[1:])), len(s))

r = run("frames drawn every third turn", f"40:{M};43:{ML};{43+HELD}:;200:{M};203:{ML};{203+HELD}:;", 203 + HELD + 10,
        env={"STUBCORE_DUPE": "3"}, until=said("REC\t"))
if r:
    g = whole(r, dropped=True)
    least, most = turns(43, 203)
    check("only new pictures are handed over", least // 3 <= len(g["frames"]) <= most // 3 + 1, (least // 3, len(g["frames"]), most // 3 + 1))

r = run("a size that changes", f"250:{M};253:{ML};{253+HELD}:;350:{M};353:{ML};{353+HELD}:;", 353 + HELD + 10, until=said("REC\t"))
if r:
    g = whole(r)
    sizes = [tuple(f[1:3]) for f in g["frames"]]
    check("each frame is handed over at its own size", set(sizes) == {(256, 224), (512, 224)}, set(sizes))
    check("none dropped at the larger", r.saved and r.saved[2] == 0, r.saved)

r = run("a slow encoder", f"40:{M};43:{ML};{43+HELD}:;400:{M};403:{ML};{403+HELD}:;", 403 + HELD + 10, fake="slow", until=said("REC\t"))
if r:
    g = whole(r, dropped=True)
    if RATE_ROWS: check("the game runs at its rate", r.fps > FPS * 0.97, r.fps)
    least, most = turns(43, 403)
    # It takes four a second, and has a ring of 48 behind it
    room = 48 + 4 * (r.at[403] - r.at[43]) / 1e6 + 2
    check("frames are dropped, and said", r.saved and r.saved[2] > 0 and len(g["frames"]) <= room and
          least <= len(g["frames"]) + r.saved[2] <= most, (least, len(g["frames"]), room, r.saved, most))
    check("no sound is", r.saved and r.saved[3] == 0, r.saved)

# A hold is 600 ms by the clock, and frames that catch up are short: held for
# twice that. The second begins early: the ring has room for 138 turns of sound
END = 135 + 2 * HELD
r = run("an encoder that takes nothing", f"40:{M};43:{ML};{43+2*HELD}:;132:{M};135:{ML};{END}:;", END + 70, fake="stuck",
        until=said("REC\t"), held=END + 60)
if r:
    # By what comes first and not by the clock: a loop that waited for this
    # encoder would never come so far. The pill goes in the turn after the end
    check("the game goes on, through the end of the recording too", r.went >= END + 60 and r.ended and not r.early, (r.went, r.ended, r.early))
    if RATE_ROWS: check("and at its rate", r.fps > FPS * 0.97, r.fps)
    check("and the file is whole when it wakes", r.saved and r.saved[3] == 0 and len(r.recs) == 1, r.saved)

r = run("an encoder that dies", f"40:{M};43:{ML};{43+HELD}:;", 200, fake="dies", until=said("ERROR"))
if r:
    check("ERROR code=rec_failed, and the game goes on", len(lines(r, "ERROR\tcode=rec_failed")) == 1 and r.polls >= 200 and
          "EXIT\treason=user" in r.got, r.got)
    check("the pill goes", re.findall(r"rec pill (on|off)", r.log) == ["on", "off"], r.log[-400:])

r = run("an encoder that crashes in the middle", f"40:{M};43:{ML};{43+HELD}:;", 200, fake="crash", until=said("REC\t"))
if r:
    check("what it had is a recording, and said as one", len(lines(r, "REC\tpath=")) == 1 and not lines(r, "ERROR") and
          len(r.recs) == 1 and len(r.recs[0]["frames"]) == 30 and r.saved and r.saved[1] == 30, r.got)
    check("the pill goes, and the game goes on", re.findall(r"rec pill (on|off)", r.log) == ["on", "off"] and r.polls >= 200, r.log[-400:])

r = run("one that crashes before its file is its own", f"40:{M};43:{ML};{43+HELD}:;", 200, fake="early", until=said("ERROR"))
if r: check("what has the name is not said to be this one", len(lines(r, "ERROR\tcode=rec_failed")) == 1 and not lines(r, "REC\tpath=") and not r.recs, r.got)

r = run("no encoder", f"40:{M};43:{ML};{43+HELD}:;", 150, rec=f"{TMP}/nothing", until=said("ERROR"))
if r: check("the same", len(lines(r, "ERROR\tcode=rec_failed")) == 1 and r.polls >= 150, r.got)

r = run("its file at 4 GB", f"40:{M};43:{ML};{43+HELD}:;", 200, fake="big", until=said("REC\t"))
if r:
    check("it ends when the encoder says so, and is saved", len(r.recs) == 1 and "ended by its file at 4 GB" in r.log, r.log[-300:])
    check("and the launcher hears why", len(lines(r, "REC\tend=size\tpath=")) == 1, r.got)

# Its line comes with the game's end: nothing ends the recording before it
r = run("its name another file's", f"40:{M};43:{ML};{43+HELD}:;", 200, fake="when")
if r:
    check("the launcher hears the name it has", len(r.recs) == 1 and [l.endswith(" 2001-02-03 04.05.06.mp4") for l in lines(r, "REC\t")] == [True],
          lines(r, "REC\t"))

r = run("the card nearly full", f"40:{M};43:{ML};{43+HELD}:;", 200, fake="full", until=said("REC\t"))
if r:
    check("it ends when the encoder says so, and is saved", len(r.recs) == 1 and "the card nearly full" in r.log, r.log[-300:])
    check("and the launcher hears why", len(lines(r, "REC\tend=room\tpath=")) == 1, r.got)

r = run("a card with no room", f"40:{M};43:{ML};{43+HELD}:;", 200, fake="noroom", until=said("ERROR"))
if r: check("ERROR code=rec_failed with room=0, and the game goes on",
            len(lines(r, "ERROR\tcode=rec_failed\troom=0\tmsg=")) == 1 and r.polls >= 200, r.got)

r = run("the menu", f"40:{M};43:{ML};{43+HELD}:;150:{M};153:;250:{M};253:{ML};{253+HELD}:;", 253 + HELD + 10, resume=2.0, until=said("REC\t"))
if r:
    check("the menu opens and closes in it, and the hold ends it",
          len(r.recs) == 1 and "ended by the chord" in r.log and "PAUSED" in [l.split("\t")[0] for l in r.got], r.got)
    if r.recs:
        g = whole(r)
        check("the menu's two seconds are not in it", g["end"] < 5.5 * RATE, g["end"] / RATE)
        ran = speed(r, g, 253, menu=153, rest=2.0)
        check("nor held against the game's speed", r.said and ran[0] - 1 < r.said[1] < ran[1] + 1, (r.said, ran))
    at = [int(x) for x in re.findall(r"rec pill at=(\d+)", r.log)]
    check("its pill is up again with the time it has", len(at) == 1 and 500 < at[0] < 3000, at)

r = run("ended from the menu", f"40:{M};43:{ML};{43+HELD}:;150:{M};153:;", 220, resume=0.3, menu="SETREC\tend=1", until=said("REC\t"))
if r:
    i = [i for i, l in enumerate(r.got) if l.startswith("REC\tpath=")]
    check("SETREC end=1 in the menu: whole and said there, before the game goes on",
          len(r.recs) == 1 and len(i) == 1 and "RUNNING" in r.got[i[0]:], r.got)

r = run("ended from the menu with none", f"150:{M};153:;", 220, resume=0.3, menu="SETREC\tend=1")
if r: check("SETREC end=1 with none is answered", lines(r, "REC") == ["REC\tend=none"], r.got)

# Quick Settings' pause (test/menuquick.py holds the chord itself)
MS = "menu+select"
r = run("the sheet over the game", f"40:{M};43:{ML};{43+HELD}:;150:{M};153:{MS};156:;", 260, keys="\tmenuquick=1", resume=2.0)
if r:
    said_ms = [re.fullmatch(r"PAUSED\tfor=quick\trecms=(\d+)", l) for l in lines(r, "PAUSED")]
    check("it pauses for the sheet, and says how long the recording has run",
          len(said_ms) == 1 and said_ms[0] and 500 < int(said_ms[0][1]) < 3000, r.got)
    if r.recs:
        g = whole(r)
        check("one recording, and the sheet's two seconds are not in it", len(r.recs) == 1 and g["end"] < 5.5 * RATE,
              (len(r.recs), g["end"] / RATE))

def recording_shape(r):
    """What the encoder was asked to show, and the frame it got."""
    if len(r.recs) != 1: return None, None
    g = r.recs[0]
    args = dict(zip(g["argv"][::2], g["argv"][1::2]))
    return float(args.get("--aspect", 0)), g["frames"][0][1:3] if g["frames"] else None

# The file keeps the whole frame even in fill and overscale, so its shape
# is the destination rect before clipping. The stub asks for 4:3
# but draws 256x224. Each choice is made while paused, before the first frame.
for mode, turn, w, h in (("integer", 2, 768, 672), ("square", 1, 630, 720),
                         ("integer-vertical", 0, 896, 672), ("aspect", 0, 960, 720),
                         ("fill", 0, 1280, 960), ("stretch", 1, 1280, 720),
                         ("overscale", 0, 1280, 1120), ("native", 3, 224, 256)):
    r = run(f"recording shape {mode}", f"40:{M};43:;", 90,
            env=dict(PRESSED, DIATOM_SURFACE="1280x720", STUBCORE_ROTATION=str(turn)),
            menu=f"SETDISPLAY\tmode={mode}\nSETREC\tbegin=1")
    if r:
        shown = lines(r, "DISPLAY")[-1]
        aspect, frame = recording_shape(r)
        check(f"{mode}: the frame turned {turn} times, in its displayed shape",
              f"mode={mode}\t" in shown and f"rect={w}x{h}+" in shown and
              frame == ([224, 256] if turn % 2 else [256, 224]) and abs(aspect - w / h) < 1e-6,
              (shown, aspect, frame))

# The hold starts the game's recorder where a whole-screen recording is
# available but idle. The core's 10:9 still goes to the launcher's mode list.
GB = dict(PRESSED, STUBCORE_GB="1", DIATOM_SURFACE="1024x768")
r = run("recording shape Game Boy", f"40:{M};43:{ML};{43+HELD}:;", 120, env=GB, keys="\trecwhole=1")
if r:
    shown = lines(r, "DISPLAY")[-1]
    aspect, frame = recording_shape(r)
    check("stretch: 160x144 at 4:3, the core still says 10:9",
          "rect=1024x768+" in shown and "source=160x144\taspect=1.11111" in shown and
          frame == [160, 144] and abs(aspect - 4 / 3) < 1e-6, (shown, aspect, frame))

r = run("recording shape border", f"40:{M};43:;", 90, env=GB,
        menu=f"SETBORDER\tpath={words}\trect=720x600+152+84\nSETREC\tbegin=1")
if r:
    shown = lines(r, "DISPLAY")[-1]
    aspect, frame = recording_shape(r)
    check("the border's window sets the shape even on stretch",
          "rect=720x600+152+84" in shown and frame == [160, 144] and abs(aspect - 720 / 600) < 1e-6,
          (shown, aspect, frame))

# A DS recording is the core's stacked pair even when only one screen is up.
r = run("recording shape two screens", f"40:{M};43:;", 90, keys="\tscreens=2",
        env=dict(PRESSED, DIATOM_SURFACE="1280x720"), menu="SETREC\tbegin=1")
if r:
    aspect, frame = recording_shape(r)
    check("the stacked frame keeps the core's shape", "two screens of 256x112" in r.log and
          frame == [256, 224] and abs(aspect - 4 / 3) < 1e-6, (r.got, aspect, frame))

r = run("begun from the menu", f"100:{M};103:;160:{M};163:;", 260, resume=0.5, menu="SETREC\tbegin=1")
if r:
    words = [l.split("\t")[0] for l in r.got]
    check("it begins as the game goes on, never in the pause, and a second begin over it is nothing",
          len(r.recs) == 1 and lines(r, "HOTKEY") == ["HOTKEY\tkey=rec"] and
          words.index("PAUSED") < words.index("RUNNING", words.index("PAUSED")) < words.index("HOTKEY"), r.got)
    if r.recs:
        g = whole(r)
        check("from there on: the frames after the menu, and no more", len(g["frames"]) <= 260 - 103 + 30, len(g["frames"]))

r = run("begun and taken back", f"100:{M};103:;", 200, resume=0.3, menu="SETREC\tbegin=1\nSETREC\tend=1")
if r: check("an end before the game goes on: none is made", not r.recs and lines(r, "REC") == ["REC\tend=none"], r.got)

r = run("begun where none can be", f"100:{M};103:;", 200, rec="off", resume=0.3, menu="SETREC\tbegin=1", until=said("ERROR"))
if r: check("said so, once, and the game goes on", not r.recs and lines(r, "ERROR") == ["ERROR\tcode=rec_failed\tmsg="] and r.polls >= 200, r.got)

r = run("the game's end", f"40:{M};43:{ML};{43+HELD}:;", 160)
if r:
    rec = [i for i, l in enumerate(r.got) if l.startswith("REC\tend=game\tpath=")]
    check("the game's end ends it: the file is there, and said with why, before EXIT",
          len(r.recs) == 1 and rec and rec[0] < [i for i, l in enumerate(r.got) if l.startswith("EXIT")][0], r.got)

# A core that takes 25 ms a frame: a handheld too slow for its game
r = run("a slow game", f"40:{M};43:{ML};{43+HELD}:;130:{M};133:{ML};{133+HELD}:;", 133 + HELD + 10, env={"STUBCORE_FRAME_US": "25000"}, until=said("REC\t"))
if r:
    g = whole(r)
    ran = speed(r, g, 133)
    check("nothing is dropped, and the log says how slow the game was", r.said and r.said[1] < 75 and ran[0] - 1 < r.said[1] < ran[1] + 1, (r.said, ran))

# On Diatom's test clock, so a busy machine makes no part of it longer. The game's
# frames take 30 ms for a while and 4 ms after, so the fast turns are not all
# as long: 1.5x for 6 polls, then 2x, about 270 frames
r = run("fast forward", f"40:{M};43:{ML};{43+HELD}:;130:select;133:select+r2;136:select;139:select+r2;142:;"
        f"400:select;403:select+l2;406:select;409:select+l2;412:;460:{M};463:{ML};{463+HELD}:;", 463 + HELD + 10, until=said("REC\t"),
        env={"DIATOM_TEST_CLOCK": "1", "STUBCORE_FRAME_US": "4000", "STUBCORE_FRAME_US_AT": "133:30000,240:4000"})
if r:
    g = whole(r, dropped=True)
    quiet = sum(n for _, n, loud in g["sound"] if not loud) / RATE
    fast = (r.at[409] - r.at[133]) / 1e6                  # from the first R2 to the last L2
    ran = (r.at[463] - r.at[43]) / 1e6 - HOLD / 1000      # from the hold's end to the press
    near = 4 / FPS                                        # two turns: where in its turn a key fell
    check("the fast part is silence, as long as it took", abs(quiet - fast) < near, (quiet, fast))
    check("the log says there was fast forward in it", r.said and r.said[2], r.said)
    check("and as fast in the file as on the screen", abs(g["end"] / RATE - ran) < near, (g["end"] / RATE, ran))

# The real one, where ZyperOS's check-zyrec built it: its file read back
if os.environ.get("ZYREC"):
    def read_mp4(r):
        got = subprocess.run([os.environ["ZYREC_READ"], "--read", r.files[0]], capture_output=True, text=True).stdout if r.files else ""
        return got, dict(x.split("=") for x in got.split())

    # The keys go by the game's frames and a hold by the clock, so on a busy
    # machine the hold is over some frames sooner, and the recording longer by
    # them. On Diatom's test clock (port/desktop.c) a frame takes its own time,
    # whatever the machine does. From the hold's end to the press: 240 frames.
    LAST = 43 + 240 + F(HOLD)
    r = run("zyrec", f"40:{M};43:{ML};{43+HELD}:;{LAST-3}:{M};{LAST}:{ML};{LAST+HELD}:;", LAST + HELD + 10, rec=os.environ["ZYREC"],
            env={"DIATOM_TEST_CLOCK": "0"}, until=said("REC\t"))
    got, g = read_mp4(r)
    check("a game recorded through zyrec is a file", bool(g) and len(lines(r, "REC\t")) == 1, (got, r.got, r.log[-600:]))
    if g:
        n, v, a = int(g["frames"]), float(g["v"]), float(g["a"])
        check("the game's size, in the shape it is shown at", (g["w"], g["h"], g["sar"], g["cover"]) == ("256", "224", "7:6", "256x224"), got)
        check("every frame, as the game drew them: none longer than two", r.saved[2] == 0 and abs(n - 240) <= 4 and float(g["longest"]) < 2.5 / FPS, (r.saved, got))
        # Its processor's time and not the clock's: that is what says it keeps up
        check("and quick enough to keep up: under half of the time it records", r.cpu is not None and r.cpu < 2.0, r.cpu)
        check("four seconds, picture and sound the same within 50 ms", abs(v - 240 / FPS) < 0.1 and abs(v - a) < 0.05, got)
        left = [f for f in os.listdir(os.path.dirname(r.files[0])) if f.startswith(".")]
        check("and nothing beside it", not left, left)

    r = run("zyrec Game Boy", f"40:{M};43:;", 160, rec=os.environ["ZYREC"], env=GB, menu="SETREC\tbegin=1")
    got, g = read_mp4(r)
    check("a stretched Game Boy MP4 keeps 160x144 with 6:5 pixels for a 4:3 picture",
          g and (g["w"], g["h"], g["sar"]) == ("160", "144", "6:5"), got or r.got)

if fails:
    print(f"FAIL: {len(fails)} recording check(s)")
    sys.exit(1)
if RATE_ROWS:
    print("ok: the game runs at its rate with an encoder that is slow, and with one that takes nothing")
    sys.exit(0)
print("ok: a recording is the game's own frames and sound, and the game never waits for it")
