"""The launcher's lines that wait behind a game's RUN, end to end against the
stub core: what the game's first frame has of them (src/main.c's
take_waiting_lines, and the display's keys on RUN).

  - RUN and the lines the launcher sends with a game, in one write: the
    display's mode, its filter and its strength are in force before RUNNING,
    and the mute is answered before it too. Before this the frame loop read
    them one a frame, so a game showed its first frames in Diatom's own mode
    and then jumped into the player's.
  - The three on RUN itself, with no line behind it: in force before RUNNING,
    however late a SETDISPLAY comes, and one that comes later still changes
    them. The next RUN with none, an older launcher's, starts in Diatom's own
    again, not the last game's; and a word that Diatom does not know leaves
    all three out, with no ERROR, as the game starts.
  - The achievement set: RUN's own, then the one the launcher sent while the
    game loaded, which stands.
  - A notice among them (OVERLAY, the launcher's "2 cheats on"): put up once
    the game goes, as its time runs from then.
  - STOP among the lines: the game ends in the first frame of its warmup,
    with none on the panel, and its state is written.
  - A launcher that goes away right behind its lines: the game goes on, and
    the next launcher finds it running.
  - QUIT among the lines: Diatom ends.

Needs build/desktop (diatom and stubcore.so) and SKIPS without them, as
test/startpaused.py does. SDL's dummy drivers; the frames go to a desk frame
file (DIATOM_DESKFB). Every wait ends at its event, under a ceiling only a
broken Diatom reaches.

    python3 test/startlines.py [diatom stubcore.so]
"""
import os, socket, struct, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
BIN = sys.argv[1] if len(sys.argv) > 2 else f"{ROOT}/build/desktop/diatom"
STUB = sys.argv[2] if len(sys.argv) > 2 else f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = scratch.folder("diatom-startlines-")
ROM = f"{TMP}/A Game.stub"
with open(ROM, "wb") as f:
    f.write(b"STUB" + bytes(range(60)))
# One achievement, of the stub's memory (test/cheats.py's)
SET = f"{TMP}/stub.set"
with open(SET, "w") as f:
    f.write("5001\t0xH0002<d0xH0002_0xH0001=10\n")
FB, SOCK, ERR = f"{TMP}/d.fb", f"{TMP}/d.sock", f"{TMP}/d.err"
fails = []

def check(name, ok, got=""):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

err = open(ERR, "w")
p = subprocess.Popen([BIN, "--socket", SOCK, "--save", TMP, "--system", TMP],
                     env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                              SDL_AUDIODRIVER="dummy", DIATOM_DESKFB=FB, DIATOM_SURFACE="640x480"),
                     stdout=err, stderr=err)
end = time.time() + 30
while not os.path.exists(SOCK) and time.time() < end:
    time.sleep(0.02)

def connect():
    """A launcher's link, and what is left of its lines"""
    global s, buf
    s, buf = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM), b""
    s.connect(SOCK)
    return lines("READY")

def send(*what):
    """All of it in one write, so Diatom has the last line when it reads the first"""
    s.sendall("".join(l + "\n" for l in what).encode())

def lines(until, timeout=15):
    """The lines Diatom says until one starts with `until` (that one too)"""
    global buf
    out, end = [], time.time() + timeout
    s.settimeout(0.02)
    while time.time() < end:
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1)
            out.append(l.decode(errors="replace").strip())
            if out[-1].startswith(until): return out
        try:
            d = s.recv(65536)
        except socket.timeout:
            continue
        if not d: break
        buf += d
    return out

def look(got):
    """The mode, the filter and the strength in force after these lines: the last DISPLAY's"""
    said = [dict(kv.split("=", 1) for kv in l.split("\t")[1:]) for l in got if l.startswith("DISPLAY\t")]
    return tuple(said[-1][k] for k in ("mode", "filter", "strength")) if said else None

def shown():
    """How many frames the panel has had (the desk frame file's count)"""
    try:
        with open(FB, "rb") as f:
            return struct.unpack_from("<I", f.read(64), 28)[0]
    except (OSError, struct.error):
        return 0

def until(cond, timeout=15):
    end = time.time() + timeout
    while time.time() < end:
        if cond(): return True
        time.sleep(0.005)
    return cond()

def stop():
    send("STOP")
    return lines("EXIT")

connect()
RUN = f"RUN\tcore={STUB}\trom={ROM}"
# The lines the launcher sends with a game, behind its RUN (src/resident.c's
# plat_resident_send, src/launch_screen.c)
BEHIND = ["SETLEVEL\tkind=volume\tindex=6\tcount=11\tboost=0",
          "SETLEVEL\tkind=brightness\tindex=8\tcount=12\tboost=0",
          "SETMUTE\ton=0",
          "SETDISPLAY\tmode=square\tfilter=shimmerless\tstrength=40",
          "SETIDLE\tms=600000"]

# ---- no look asked for: Diatom's own ----------------------------------------
# Square is the player's below, so it must not be what a game has anyway
send(RUN)
own = look(lines("RUNNING"))
check("a game with no look of the player's starts in Diatom's own", own and own[0] != "square", own)
stop()

# ---- RUN and its lines in one write -------------------------------------------
send(RUN, *BEHIND)
got = lines("RUNNING")
check("RUN and SETDISPLAY in one write: mode, filter and strength in force before RUNNING",
      look(got) == ("square", "shimmerless", "40"), got)
check("...and the other lines with it taken before RUNNING too (the mute's answer)",
      any(l.startswith("MUTE\t") for l in got), got)
stop()

# ---- on RUN itself, whatever comes behind it, or nothing ------------------------
send(f"{RUN}\tmode=square\tfilter=crt\tstrength=25")
got = lines("RUNNING")
check("mode, filter and strength on RUN alone: in force before RUNNING",
      look(got) == ("square", "crt", "25"), got)
send("SETDISPLAY\tmode=fill")
got = lines("DISPLAY")
check("...and a SETDISPLAY that comes later changes what it names, the rest kept",
      look(got) == ("fill", "crt", "25"), got)
stop()
send(RUN)
got = lines("RUNNING")
check("the next RUN with none, an older launcher's: Diatom's own again", look(got) == own, (own, got))
stop()
send(f"{RUN}\tmode=square\tfilter=no-such\tstrength=25")
got = lines("RUNNING")
check("a word on RUN that Diatom does not know: the game starts in Diatom's own, with no ERROR",
      look(got) == own and got[-1:] == ["RUNNING"] and not any(l.startswith("ERROR") for l in got), got)
stop()

# ---- the set the launcher sent while the game loaded ------------------------------
send(f"{RUN}\tcheevos={SET}")
lines("RUNNING")
send("CHEEVOS")
got = lines("CHEEVOS\t")
check("RUN's achievement set is watched", "count=1" in got[-1], got)
stop()
send(f"{RUN}\tcheevos={SET}", "SETCHEEVOS\tpath=", "SETMUTE\ton=0")
lines("RUNNING")
send("CHEEVOS")
got = lines("CHEEVOS\t")
check("...and one sent behind RUN, here an empty one, stands over it", "count=0" in got[-1], got)
stop()

# ---- a notice among the lines -------------------------------------------------------
NOTICE = f"{TMP}/notice.raw"
with open(NOTICE, "wb") as f:
    f.write(b"DTOV" + struct.pack("<2H", 8, 8) + bytes(8 * 8 * 4))
send(RUN, *BEHIND, f"OVERLAY\tpath={NOTICE}\tms=1500")
got = lines("RUNNING")
check("a notice behind RUN is not put up before RUNNING: its time would run in the warmup",
      got[-1:] == ["RUNNING"] and not any(l.startswith("OVERLAID") for l in got), got)
got = lines("OVERLAID", 5)
check("...and is, once the game goes", got[-1:] == ["OVERLAID"], got)
stop()

# ---- STOP among the lines ---------------------------------------------------------
STATE = f"{TMP}/A Game.auto"
f0 = shown()
send(f"{RUN}\texit_state={STATE}", *BEHIND, "STOP")
got = lines("EXIT")
err.flush()
warm = [l for l in open(ERR, errors="replace").read().splitlines() if l.startswith("diatom: warmup ")][-1]
check("STOP among the lines: the game ends", got and got[-1].startswith("EXIT"), got)
# Diatom counts the frames it finished; the one a STOP ends is not among them
check("...in the first frame of its warmup, not after all of them", warm.startswith("diatom: warmup 0 frames"), warm)
check("...with none of it on the panel", shown() == f0, f"{shown() - f0} frames shown")
check("...and its state written on the way out", os.path.exists(STATE))

# ---- the launcher gone behind its lines -----------------------------------------------
f0 = shown()
send(RUN, *BEHIND)
s.close()
check("a launcher that goes away behind its lines: the game goes on", until(lambda: shown() > f0 + 20),
      f"{shown() - f0} frames shown")
got = connect()
check("...and the next one finds it running", "state=running" in got[-1], got)
stop()

# ---- QUIT among the lines ---------------------------------------------------------------
send(RUN, *BEHIND, "QUIT")
got = lines("EXIT")
try:
    code = p.wait(30)
except subprocess.TimeoutExpired:
    p.kill()
    code = "none in 30 s"
check("QUIT among the lines: the game ends, then Diatom", got and got[-1].startswith("EXIT") and code == 0, (code, got))
err.close()

print("startlines: " + (f"{len(fails)} failed" if fails else "all passed"))
sys.exit(1 if fails else 0)
