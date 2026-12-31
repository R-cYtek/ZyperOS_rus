"""Rewind end to end against the stub core: its key held and let go, on the
script's pad and the test clock (port/desktop.c), and what the core ran
written down by the stub (STUBCORE_INPUT_LOG, a frame's number and its pad).

  - held for two seconds and let go, the game plays on from earlier, one
    frame after another, and the core never sees SELECT, L2 or Y
  - R2 under it goes forward again: it lands later than it would have
  - Y goes back to the frame the rewind began at
  - with no RUN rewind= nothing is kept and SELECT+L2 is the game's
  - with RUN slow= a tap of the key is slow motion, on and off, and nothing is
    rewound; it is normal speed again from fast forward; where there is no tape
    the key held is slow motion for as long
  - Fast Forward's key: a tap stays on, a hold lasts as long as it is held, and
    gives back the slow motion it was held in
  - RUN alone=: L2 and R2 without SELECT, held only, never seen by the game;
    without it, or with the button given to another, they are the game's

Needs build/desktop (diatom and stubcore.so) and SKIPS without it, as
check-hotkeys does. SDL's dummy drivers: no window, no sound.

    python3 test/rewind.py
"""
import os, socket, struct, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
BIN = f"{ROOT}/build/desktop/diatom"
STUB = f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = scratch.folder("diatom-rewind-")
SELECT, L2, R2, Y = 1 << 2, 1 << 12, 1 << 13, 1 << 1      # the RetroPad's
fails = []
def check(name, ok, got=None):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

def run(tag, script, rewinds, frames, words="rewind=30\thotkeys=rewind:l2", then=(), core={}):
    """A game under `script` until `rewinds` of them are over and the stub has
    run past `frames`. Its frames as (number, pad), and Diatom's log."""
    sock, out, log = f"{TMP}/{tag}.sock", f"{TMP}/{tag}.out", f"{TMP}/{tag}.log"
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
               SDL_AUDIODRIVER="dummy", DIATOM_TEST_CLOCK="0",
               DIATOM_INPUT_SCRIPT=script, STUBCORE_INPUT_LOG=log)
    env.update(core)
    with open(out, "w") as f:
        p = subprocess.Popen([BIN, "--socket", sock, "--save", TMP, "--system", TMP],
                             env=env, stdout=f, stderr=subprocess.STDOUT)
    end = time.time() + 60
    while not os.path.exists(sock) and time.time() < end: time.sleep(0.02)
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(sock)
    said = b""
    s.sendall(f"RUN\tcore={STUB}\t{words}\n".encode())
    s.setblocking(False)
    text = lambda: open(out, errors="replace").read()
    def ran():
        try: return [tuple(map(int, l.split()[:2])) for l in open(log) if l.endswith("\n")]
        except OSError: return []
    while time.time() < end and p.poll() is None:
        try: said += s.recv(65536)
        except BlockingIOError: pass
        for t in [t for t in then if len(ran()) >= t[0]]:
            then = [u for u in then if u is not t]
            s.setblocking(True); s.sendall(t[1]); s.setblocking(False)
        if text().count("rewind held") >= rewinds and len(ran()) > frames: break
        time.sleep(0.02)
    s.setblocking(True)
    s.sendall(b"STOP\n")
    while time.time() < end and p.poll() is None and "frames in" not in text(): time.sleep(0.02)
    s.sendall(b"QUIT\n")
    try: p.wait(20)
    except subprocess.TimeoutExpired: p.kill()
    global speeds
    speeds = [l.split("x=")[1].split("\t")[0] for l in said.decode(errors="replace").splitlines() if l.startswith("SPEED")]
    drawn.update(l.endswith("drawn=1") for l in said.decode(errors="replace").splitlines() if l.startswith("SPEED"))
    return ran(), text()
speeds, drawn = [], set()

def jumps(ran):
    """Where the frame number is not the last one's next: (from, to)"""
    return [(a[0], b[0]) for a, b in zip(ran, ran[1:]) if b[0] != a[0] + 1]

# Two seconds back at 60 polls a second, then the same with R2 for its last half
# second (longer, and it would be back where it began, with no jump to see)
ran, text = run("back", "300:select;303:select+l2;423:", 1, 500)
j = jumps(ran)
check("a rewind goes back once", len(j) == 1 and 100 < j[0][0] - j[0][1] < 290 if j else False, (j, text[-600:]))
check("and plays on from there", len(ran) > 500 and ran[-1][0] > (j[0][1] if j else 0) + 100, ran[-1:])
check("the core never saw its keys", not any(b & (SELECT | L2) for _, b in ran), [r for r in ran if r[1]][:5])
check("it landed", "landed in" in text and "FAILED" not in text, text[-600:])

ran, text = run("forward", "300:select;303:select+l2;393:select+l2+r2;423:", 1, 500)
f = jumps(ran)
check("R2 goes forward again", len(f) == 1 and j and j[0][1] + 60 < f[0][1] < f[0][0], (j, f))
check("and the core never saw it", not any(b & R2 for _, b in ran))

ran, text = run("undo", "300:select;303:select+l2;423:;500:select;503:select+l2;530:select+l2+y;532:", 2, 600)
u = jumps(ran)
check("Y goes back to where it began", len(u) == 2 and u[1][1] == u[0][0] + 1, u)
check("undone, it says", "undone in" in text, text[-600:])

ran, text = run("off", "300:select;303:select+l2;363:", 0, 500, "hotkeys=rewind:l2")
check("with none asked for, the game's own", not jumps(ran) and any(b & L2 for _, b in ran) and "rewind held" not in text, jumps(ran))

ALL = "rewind=30\tslow=0.5\tvhs=1\thotkeys=rewind:l2,ffwd:r2"
TAP_L = "%d:select;%d:select+l2;%d:;"
TAP_R = "%d:select;%d:select+r2;%d:;"
at = lambda n, long=6: (n, n + 3, n + 3 + long)

ran, text = run("tap", TAP_L % at(200) + TAP_L % at(300), 2, 400, ALL)
check("a tap is slow motion, and another normal speed", speeds == ["0.5", "1"] and "a tap" in text, (speeds, text[-400:]))
check("and rewinds nothing", not jumps(ran) and not any(b & (SELECT | L2) for _, b in ran), jumps(ran))
check("no sound is lost over it", "audio dropped 0 frame" in text, [l for l in text.splitlines() if "dropped" in l])
check("the words are on the picture, it says", drawn == {True}, drawn)

ran, text = run("ffwd", "".join(TAP_R % at(n) for n in (200, 400, 600, 800)) + TAP_R % at(1000, 90), 0, 1300, ALL)
check("each tap of Fast Forward is the next speed, and after Max normal speed; held it lasts as long",
      speeds == ["2", "3", "max", "1", "2", "1"], speeds)
check("the core never saw its keys", not any(b & (SELECT | R2) for _, b in ran))
ran, text = run("ffwd-from", "".join(TAP_R % at(n) for n in (200, 400, 600)), 0, 800, ALL + "\tffspeed=3")
check("from the speed it is given", speeds == ["3", "max", "1"], speeds)

ran, text = run("both", TAP_R % at(200) + TAP_L % at(400) + TAP_L % at(600) + TAP_R % at(700, 90) + TAP_R % at(900), 2, 1000, ALL)
check("tapped in fast forward, normal speed; fast forward held in slow motion gives it back, tapped it is normal speed",
      speeds == ["2", "1", "0.5", "2", "0.5", "2", "1"], speeds)

ran, text = run("bare", "200:l2;290:;500:l2;506:;600:r2;690:;800:r2;806:;", 2, 900, ALL + "\talone=l2r2")
check("L2 and R2 alone, for as long as they are held", len(jumps(ran)) == 2 and speeds == ["2", "1", "2", "1"], (jumps(ran), speeds))
check("and the core never saw them", not any(b & (L2 | R2) for _, b in ran))
ran, text = run("bare-r", "200:l2;290:;300:r2;390:;", 0, 500, ALL + "\talone=r2")
check("R2 alone's alone: L2 is the game's", speeds == ["2", "1"] and not jumps(ran) and any(b & L2 for _, b in ran) and not any(b & R2 for _, b in ran), (speeds, jumps(ran)))
ran, text = run("bare-none", "200:l2;290:;500:r2;590:;", 1, 700, ALL + "\talone=l2r2",
                then=((100, b"SETMAP\tmap=l2:none,r2:none\n"),))
check("a button given nothing is rewind's too", len(jumps(ran)) == 1 and speeds == ["2", "1"], (jumps(ran), speeds))
ran, text = run("bare-given", "200:l2;290:;500:r2;590:;", 0, 700, ALL + "\talone=l2r2",
                then=((100, b"SETMAP\tmap=l2:a,r2:b\nSETHOTKEYS\tkeys=rewind:l2,ffwd:r2\trewind=30\n"),))
check("and one given a game button is the game's, as the launcher says with its map", not jumps(ran) and not speeds, (jumps(ran), speeds))
ran, text = run("bare-map", "200:l2;290:;500:r2;590:;", 1, 700, ALL + "\talone=l2r2\tmap=l1:l2,l2:l1,r1:r2,r2:r1")
check("on a system whose own map moves them (Dreamcast), theirs all the same", len(jumps(ran)) == 1 and speeds == ["2", "1"] and
      not any(b for _, b in ran), (jumps(ran), speeds))
ran, text = run("lead", "200:l2;203:l2+select;209:;400:r2;403:r2+select;409:;", 1, 600, ALL + "\talone=l2r2")
check("SELECT a moment after them is their chord, a tap", speeds[:1] == ["0.5"] and speeds[1:] == ["2", "1"] and not jumps(ran), (speeds, jumps(ran)))
ran, text = run("bare-off", "200:l2;290:;300:r2;390:;", 0, 500, ALL)
check("with no alone= both are the game's", not speeds and any(b & L2 for _, b in ran) and any(b & R2 for _, b in ran), speeds)

ran, text = run("no-tape", TAP_L % at(200, 60) + TAP_L % at(300) + TAP_L % at(400), 0, 500, "slow=0.25\tvhs=1\thotkeys=rewind:l2")
check("with no tape, slow motion while held, and by taps", speeds == ["0.25", "1", "0.25", "1"], speeds)

# Last Time On...: the settings the launcher sends right after RUN do not end it
KEEP = ALL + f"\trewsave=1\tlasttime=always\texit_state={TMP}/last.auto.state"
SETS = b"SETMAP\tmap=l2:none\nSETDISPLAY\tmode=stretch\n"
run("last-a", "", 0, 900, KEEP)
check("a saved rewind is beside the state", os.path.exists(f"{TMP}/last.auto.rew"), os.listdir(TMP))
ran, text = run("last-b", "1200:a;1206:;", 0, 700, KEEP + f"\tresume={TMP}/last.auto.state", ((0, SETS),))
check("Last Time On... plays through, whatever is set meanwhile", "last time on: played" in text and "map: l2:none" in text, text[-900:])
ran, text = run("last-c", "20:a;26:;", 0, 700, KEEP + f"\tresume={TMP}/last.auto.state", ((0, SETS),))
check("and a button skips it", "last time on: skipped" in text, text[-900:])
ran, text = run("set", "300:select;303:select+l2;423:", 1, 500, ALL, ((320, SETS),))
check("a setting does not end a rewind", len(jumps(ran)) == 1 and 100 < jumps(ran)[0][0] - jumps(ran)[0][1] < 290, jumps(ran))

# A core hands over no picture for a screen that stands still, and none for most
# of fast forward: the tape's last one is old, and the game goes back from where
# it is all the same. Tekken 3 at 2x on the R36S went back to before fast
# forward, some 500 frames, by a tap (2026-12-30)
back_by = lambda ran: [a - b for a, b in jumps(ran)]
STILL = "700:select;703:select+l2;823:"
ran, text = run("still-screen", STILL, 1, 900, ALL, core={"STUBCORE_DUPE": "400"})
check("a screen that stood still goes back no further", len(jumps(ran)) == 1 and 100 < back_by(ran)[0] < 290, (jumps(ran), text[-600:]))
ran, text = run("no-picture", STILL, 1, 900, ALL, core={"STUBCORE_DUPE": "5000"})
check("and as far with no picture on the tape at all", " 0 pictures " in text and len(jumps(ran)) == 1 and 100 < back_by(ran)[0] < 290, (jumps(ran), text[-600:]))
for n in range(4):     # wherever the core's pictures fall among those that are shown
    ran, text = run(f"fast-still-{n}", TAP_R % at(300 + n) + "600:select;603:select+l2;633:", 1, 900, ALL,
                    core={"STUBCORE_DUPE": "4", "STUBCORE_SKIPPABLE": "1"})
    check(f"nor does fast forward, which had few pictures ({n})", speeds[:1] == ["2"] and len(jumps(ran)) == 1 and 0 < back_by(ran)[0] < 120,
          (speeds, jumps(ran), text[-600:]))

# A turn of the rewind that takes 0.4 s, as a long walk back did there, does not
# make a hold of a tap: what counts is how long the key was seen held
SLOW_L = "%d:select;%d:select+l2;%d:select+l2+slow=400;%d:;"
held = []
for n in (1, 2):
    ran, text = run(f"slow-tap-{n}", SLOW_L % (300, 303, 303 + n, 304 + n), 1, 500, ALL)
    held.append("rewind held 0.4s, a tap" in text)
    check(f"a tap is one in a turn of 0.4 s too ({n})", speeds == ["0.5"] and not jumps(ran) and "a tap" in text, (speeds, jumps(ran), text[-600:]))
check("and that turn was one of the rewind's", any(held), text[-600:])
held = []
for n in range(4):     # the tap in each frame of a fast turn: one is its last, which the rewind follows
    ran, text = run(f"slow-tap-fast-{n}", TAP_R % at(300 + n) + SLOW_L % (480, 483, 484, 485), 0, 700, ALL,
                    core={"STUBCORE_DUPE": "290", "STUBCORE_SKIPPABLE": "1"})
    held.append("rewind held 0.4s, a tap" in text)
    check(f"in fast forward with no new picture as well: normal speed, and nothing goes back ({n})", speeds == ["2", "1"] and not jumps(ran),
          (speeds, jumps(ran), text[-600:]))
check("and that turn was the rewind's there", any(held), text[-600:])

# The words in the player's language: a file the launcher drew (src/tapewords.h),
# here one line of it, and one that is not such a file
one = bytes(range(256)) * 2
open(f"{TMP}/words", "wb").write(b"DTTW" + struct.pack("<HH", 1, 1) + b"\0\x05START\x01" + struct.pack("<4H", 32, 16, 2, 11) + one)
open(f"{TMP}/notwords", "wb").write(b"DTTW" + struct.pack("<HH", 1, 1) + b"\0\x05START\x01" + struct.pack("<4H", 32, 17, 2, 11) + one)
ran, text = run("words", "300:select;303:select+l2;423:", 1, 500, ALL + f"\ttapewords={TMP}/words")
check("the words over a game are the player's language's", "the player's language's" in text and len(jumps(ran)) == 1, text[-900:])
ran, text = run("notwords", "300:select;303:select+l2;423:", 1, 500, ALL + f"\ttapewords={TMP}/notwords")
check("a file of none leaves them English", "so they are English" in text and len(jumps(ran)) == 1, text[-900:])

# The tape's remote control: L2 held and another button
A, B, X, UP, DOWN, LEFT, RIGHT = 1 << 8, 1 << 0, 1 << 9, 1 << 4, 1 << 5, 1 << 6, 1 << 7
H = "select+l2"
ran, text = run("step", f"300:select;303:{H};340:{H}+left;343:{H};350:{H}+left;353:{H};360:{H}+right;363:{H};400:;", 1, 500, ALL)
back = ran and jumps(ran)
check("left and right step one picture, and it stands there", len(back) >= 1 and "FAILED" not in text and "landed" in text, (back, text[-400:]))
check("and the core never saw them", not any(b & (LEFT | RIGHT) for _, b in ran))
ran, text = run("mark", f"300:select;303:{H};340:{H}+a;343:{H};380:;500:select;503:{H};510:{H}+b;513:;700:select;703:{H};710:{H}+b;713:;", 3, 800, ALL)
j = [b for a, b in jumps(ran)]
check("A marks, B goes back to it, each time to the same frame", "back at the mark" in text and text.count("back at the mark") == 2 and "FAILED" not in text and len(j) >= 3 and j[-1] == j[-2], (jumps(ran), text[-500:]))
check("and the core never saw A or B", not any(b & (A | B) for _, b in ran))
ran, text = run("nomark", f"300:select;303:{H};310:{H}+b;313:{H};360:;", 1, 450, ALL)
check("B with no mark is nothing", "landed" in text and "at the mark" not in text, text[-300:])
ran, text = run("reset", f"300:select;303:{H};370:;500:select;503:{H};520:{H}+up;523:{H};540:;", 2, 600, ALL, [(250, b"RESET\n")])
check("a rewind stops just before a reset, and undoes it", "landed before a cut" in text and "FAILED" not in text, text[-600:])
ran, text = run("menuless", f"300:select;303:{H};310:{H}+up;313:{H};340:;", 1, 450, ALL)
check("up with no place to go to stays where it is", "landed" in text and "FAILED" not in text, text[-300:])

print(f"rewind: {len(fails)} failed" if fails else "rewind: ok")
sys.exit(bool(fails))
