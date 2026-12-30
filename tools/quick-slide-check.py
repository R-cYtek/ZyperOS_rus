#!/usr/bin/env python3
"""A line too long for its tile of Quick Settings slides while the cursor is
on that tile, and only then (DESIGN.md 11.99).

    python3 tools/quick-slide-check.py       (make check-quick-slide)

The host launcher draws the sheet at single moments of the slide (--phase),
headless, on a 4:3 canvas and on a wide one. With the cursor on Wi-Fi's tile a
long network's name stands still for the first 1.4 seconds and is elsewhere
after them, and nothing but that line changes. With the cursor on another tile
it is cut and stands still, and so does a short name under the cursor. Player
2's "Phone · Connected" has all its words, and slides where the tile is too
narrow for them. And by the sheet's own rule for a frame (`paced`) none is
drawn while nothing slides, nor in the rest before a slide.
"""
import importlib.util
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LONG, SHORT = "Grandma's House 5 GHz Extender", "Home"
REST, STILL, MOVED = 0, 1200, 2600   # ms into the slide: slide-hold is 1400
LINE = 56   # a line of a tile with its marks, in units


def module(name, file):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools" / file)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


R = module("rs", "readme-shots.py")
Z = module("zees", "charging-zees-check.py")


def shot(card, device, tag, phase, words, extra=()):
    """The picture's rows, how often it would be drawn, and what the launcher said of its texts"""
    out = card.parent / "s.png"
    (card / "ZyperOS/.last").write_text("PS1\n" + R.FOCUS + ".chd\n" if tag == "PS1" else tag + "\n")
    r = subprocess.run([str(ROOT / "build-native/zyperos"), "--shot", str(out), "--lang", "en", "--screen", "systems",
                        "--status", "10:08 24h wifi=3 batt=82 date=2026-03-04", "--device", device, "--phase", str(phase),
                        *extra, "--quick", "0", *words, "paced"],
                       cwd=ROOT, env=R.env_for(card), stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True,
                       errors="replace", timeout=180, check=True)
    pace = re.search(r"^quick-pace: on (\S+) frames=(\d+) rest=(\d+)$", r.stderr, re.M)
    if not pace:
        raise SystemExit("FAIL %s: no quick-pace line for %s" % (device, " ".join(words)))
    _, _, bpp, rows = Z.png_pixels(out)
    return (bpp, rows), (pace[1], int(pace[2]), int(pace[3])), re.findall(r"^i18n: ([^:]+): (.*)$", r.stderr, re.M)


def moved(a, b):
    """The box of what differs between two pictures, x0 y0 x1 y1; None for nothing"""
    (bpp, first), (_, second) = a, b
    ys = [y for y in range(len(first)) if first[y] != second[y]]
    if not ys:
        return None
    xs = [i // bpp for y in ys for i in range(len(first[y])) if first[y][i] != second[y][i]]
    return min(xs), ys[0], max(xs) + 1, ys[-1] + 1


def one(fails, card, device, what, tag, words, extra, tile, slides):
    """The cursor on `tile`: its line slides, or all stands still"""
    at = {ms: shot(card, device, tag, ms, words, extra) for ms in (REST, STILL, MOVED)}
    pics = {ms: v[0] for ms, v in at.items()}
    on, frames, rest = at[REST][1]
    where = "%s, %s" % (device, what)
    if on != tile:
        fails.append("%s: the cursor is on %s" % (where, on))
    if moved(pics[REST], pics[STILL]):
        fails.append("%s: it moves in its first %d ms" % (where, STILL))
    box = moved(pics[REST], pics[MOVED])
    if slides and not box:
        fails.append("%s: the line does not slide" % where)
    if not slides and box:
        fails.append("%s: something moves (%s)" % (where, box))
    if slides and box and (box[3] - box[1] > LINE or box[2] - box[0] > len(pics[REST][1][0]) / pics[REST][0] / 2):
        fails.append("%s: more than the line moves (%s)" % (where, box))
    if slides and not frames:
        fails.append("%s: no frame is drawn for the slide" % where)
    # the clock's own ten seconds may end once in the count
    if frames > 1 and not slides or rest > 1:
        fails.append("%s: %d frames drawn while nothing slides" % (where, rest if slides else frames))
    return at[REST][2]


def main():
    if subprocess.call(["pkg-config", "--exists", "sdl2", "SDL2_image", "SDL2_ttf"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0:
        print("skipped: no SDL2 here to build the launcher with")
        return 0
    fails = []
    with tempfile.TemporaryDirectory() as tmp:
        card = Path(tmp) / "card"
        R.demo_card(card, None, {"artwork": {}})
        for device, phone in (("r36s", True), ("smartpro", False)):
            said = one(fails, card, device, "a long name under the cursor", "PS1", ["net=" + LONG, "on=wifi"], (), "wifi",
                       True)
            if ("slides under the cursor", LONG) not in said:
                fails.append("%s: the long name is not said to slide" % device)
            one(fails, card, device, "a long name with the cursor elsewhere", "PS1", ["net=" + LONG, "on=night"], (),
                "night", False)
            said = one(fails, card, device, "a short name under the cursor", "PS1", ["net=" + SHORT, "on=wifi"], (),
                       "wifi", False)
            fails += ["%s: with short names, %s: %s" % (device, how, text) for how, text in said]
            said = one(fails, card, device, "Player 2 with a phone", "SFC", ["game", "on=player-2"],
                       ("--player2", "connected"), "player-2", phone)
            if phone and ("slides under the cursor", "Phone · Connected") not in said:
                fails.append("%s: Player 2's line has not all its words: %s" % (device, said))
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("check-quick-slide: a long line slides under the cursor alone, and no frame is drawn while nothing slides")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
