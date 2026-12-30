"""Each number of Frame Rate's rule (src/framerate.h) taken out in turn: test/framerate_test.c must fail
without it, or the number is not checked. Compiles the rule and its test once for each, in a folder of its own.

    python3 test/framerate_mutate.py [cc]
"""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CC = (sys.argv[1] if len(sys.argv) > 1 else os.environ.get("CC", "cc")).split()
H, C = open(f"{ROOT}/src/framerate.h").read(), open(f"{ROOT}/src/framerate.c").read()

def define(name, to):
    out, n = re.subn(rf"(#define {name}\s+)\S+", rf"\g<1>{to}", H, count=1)
    return (out, C) if n else None

def code(old, new):
    return (H, C.replace(old, new)) if C.count(old) == 1 else None

MUTANTS = {
    "as it is": (H, C),
    "the minute of room before a climb": define("FR_UP_S", "5.0"),
    "the most climbs, two": define("FR_CLIMBS", "99"),
    "the 35 a second a game may show itself": define("FR_OWN_FPS", "0.0"),
    "a failed climb ends climbing": define("FR_FAIL_S", "0.0"),
    "a 60 that held gives a climb back": define("FR_HELD_S", "1e9"),
    "minutes of it, not one": define("FR_HELD_S", "61.0"),
    "a let go that failed is no failed climb": code("if (f->climbed) f->stay = true;", "f->stay = true;"),
    "a longer wait after a let go that failed": define("FR_AGAIN", "1"),
    "a second wait shorter than the longest": define("FR_AGAIN", "100000"),
    "an end to that wait": define("FR_WAIT_S", "1000000"),
    "a longest wait of minutes": define("FR_WAIT_S", "40"),
    "8 bad seconds, not 2": define("FR_BAD", "2"),
    "5 slow seconds, not 2": define("FR_SLOW", "2"),
    "a share of pictures left out": define("FR_BAD_SHARE", "0.05"),
    "the margin of the room": define("FR_ROOM", "1.0"),
    "light pictures prove nothing": define("FR_LIGHT", "0.0"),
    "the seconds after a state": define("FR_SETTLE_S", "0.0"),
    "a turn slept in": define("FR_STALL_US", "1e12"),
    "the GPU's part of a picture": code(" || gpu > room", ""),
    "a climb with the GPU not known": code("if (f->undrawn ||", "if (gpu_us < 0 || f->undrawn ||"),
    "a late picture's word on the room": code("if (f->undrawn ||", "if ("),
    "a slow second parted from one minutes later": code("f->slow = (f->slow << 1 | slow)", "if (!own) f->slow = (f->slow << 1 | slow)"),
    "a bad second parted from one minutes later": code("f->bad = (f->bad << 1 | bad)", "if (!own) f->bad = (f->bad << 1 | bad)"),
    "a light game's pictures are its room": code("if (f->own_wait && work < light", "if (work < light"),
    "a 30 that the limit halves": code('if (halved(f)) return up(f, false, "the game shows 30 or fewer by itself");', ""),
    "5 halved seconds, not 1": define("FR_HALVED_S", "1"),
    "the share the limit halves by": define("FR_HALVED", "0.1"),
    "a still screen told from a picture left out": define("FR_STILL", "1e9"),
    "a picture left out told from a still screen": define("FR_STILL", "3.5"),
    "a text told from a game of its own 30": code("if (moving < f->still) return false;", ""),
    "another second that takes 5 of them back, not all": code("f->halved > FR_HALVED_S ? f->halved - FR_HALVED_S : 0", "0"),
    "halved seconds that end with a change": code("f->halved = 0;\n	return true;", "return true;"),
    "halved seconds that end with a state loaded": code("f->halved = 0;\n	f->settle", "f->settle"),
    "a 30 of the game's own": code("if (!f->own_wait && !f->limited) return false;", ""),
}
tmp = tempfile.mkdtemp(prefix="diatom-framerate-")
wrong = []
try:
    for name, texts in MUTANTS.items():
        if not texts:        # the rule was written new, and this did not follow
            print(f"  FAIL without {name}: its text is not in the rule")
            wrong.append(name)
            continue
        for f, text in zip(("framerate.h", "framerate.c"), texts):
            with open(f"{tmp}/{f}", "w") as o: o.write(text)
        subprocess.run(CC + ["-std=gnu11", "-O1", f"-I{tmp}", "-o", f"{tmp}/t",
                             f"{ROOT}/test/framerate_test.c", f"{tmp}/framerate.c", "-lm"], check=True)
        r = subprocess.run([f"{tmp}/t"], capture_output=True, text=True)
        ok = (r.returncode == 0) == (name == "as it is")
        print(("  ok   " if ok else "  FAIL ") + (name if name == "as it is" else f"without {name}: the test fails"))
        if not ok: wrong.append(name)
finally:
    shutil.rmtree(tmp, ignore_errors=True)
if wrong: sys.exit(f"{len(wrong)} not checked: {', '.join(wrong)}")
print("ok: every number of Frame Rate's rule is checked")
