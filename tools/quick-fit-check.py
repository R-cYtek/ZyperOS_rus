#!/usr/bin/env python3
"""No word of Quick Settings is cut, in any language, on any handheld
(src/quick.h, src/quick_layout.h, DESIGN.md 11.99).

    python3 tools/quick-fit-check.py          (make check-quick-fit)

The host launcher, as each handheld, measures its tiles in each of the ten
languages with the fonts it draws with (--quick-fit: the tile's name on one
line and on two, the longest word its state can say, whether a switch or a
meter stands beside it) and places them on that handheld's canvas. Six cards
a language: the tiles the handheld has at home ("own"), and those with no
Wi-Fi ("no-wifi"); its tiles over a game ("game"); every tile of the build
("build"), for a part that is put in later; and with a computer on the cable,
which has USB Cable in File Transfer's place ("cable", "cable-build"). This fails on a language or a card
missing, on a card that breaks a rule of the layout (a name cut, a state's
word cut, a hole), on a tile that is there and has no place, on a switch
whose state's word has no room under its name in a wide place (it would never
be said), and on a state's line longer than every word its tile lists.

First it shows that it sees a cut word: with every name made too long for any
place (--quick-fit-red) each language must fail.

It prints, a handheld and a language, the handheld's tiles that stand in a
wide place because of their words, so a new long word is seen in review.
"""
import importlib.util
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("rs", ROOT / "tools" / "readme-shots.py")
R = importlib.util.module_from_spec(spec)
spec.loader.exec_module(R)

sys.path.insert(0, str(ROOT / "tools"))
from handhelds import ids  # noqa: E402
DEVICES = tuple(ids())
LANGS = ("en", "zh-Hans", "es", "pt-BR", "fr", "de", "ja", "it", "vi", "ko", "ru")
CARDS = ("own", "no-wifi", "game", "build", "cable", "cable-build")
PLAN = re.compile(r"quick-fit: (\S+) card=(\S+) plan tiles=(\d+) placed=(\d+) pages=(\d+) ok=(\d) fault=(.*)")
TILE = re.compile(r"quick-fit: (\S+) card=(\S+) tile (\S+) form=(\S+) w=(\d+) name=(\d+) two=(\d+) say=(\d+) "
                  r"gauge=(\d) lost=(\d) unlisted=(\d)")


def lay(device, tmp, red=False):
    card = Path(tmp) / "card"
    if not card.exists():
        R.demo_card(card, None, {"artwork": {}})
        (card / "ZyperOS/.last").write_text("PS1\n" + R.FOCUS + ".chd\n")
    cmd = [str(ROOT / "build-native/zyperos"), "--shot", str(Path(tmp) / "s.png"), "--lang", "en",
           "--screen", "systems", "--status", "10:08 24h wifi=off batt=82", "--device", device,
           "--screen-share", "where",   # its helper is not on this machine: the tile is there as in an image
           "--recording", "off",         # nor does it record
           "--mesh", "value-off",       # signed in, as a handheld may be
           "--share", "value-waiting",  # a radio, as Share Games sees it: this machine has none of its own
           "--quick-fit-red" if red else "--quick-fit"]
    r = subprocess.run(cmd, cwd=ROOT, env=R.env_for(card), text=True, errors="replace",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180)
    plans, tiles = {}, {}
    for line in r.stdout.splitlines():
        m = PLAN.match(line)
        if m:
            code, every, n, placed, pages, ok, fault = m.groups()
            plans[(code, every)] = dict(tiles=int(n), placed=int(placed), pages=int(pages), ok=int(ok),
                                        fault=fault.strip())
            continue
        m = TILE.match(line)
        if m:
            code, every, word, form, w, name, two, say, gauge, lost, unlisted = m.groups()
            tiles.setdefault((code, every), {})[word] = dict(form=form, w=int(w), name=int(name), two=int(two),
                                                             say=int(say), gauge=int(gauge), lost=int(lost),
                                                             unlisted=int(unlisted))
    return r, plans, tiles


def main():
    binary = ROOT / "build-native" / "zyperos"
    if subprocess.call(["pkg-config", "--exists", "sdl2", "SDL2_image", "SDL2_ttf"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0:
        print("skipped: no SDL2 here to build the launcher with")
        return 0
    if not binary.is_file():
        print("FAIL no build-native/zyperos: make native first")
        return 1
    fails = []
    # Red once: a name too long for any place is seen, in every language
    with tempfile.TemporaryDirectory() as tmp:
        r, plans, _ = lay(DEVICES[0], tmp, red=True)
        for code in LANGS:
            p = plans.get((code, "build"))
            if not p or p["ok"] or p["fault"] == "none":
                fails.append("%s %s: a name too long for any place is not seen (%s)" % (DEVICES[0], code, p))
        if not fails:
            print("  red once: every name made too long fails in all %d languages (%s)" % (
                len(LANGS), plans[("en", "build")]["fault"]))
    for device in DEVICES:
        with tempfile.TemporaryDirectory() as tmp:
            r, plans, tiles = lay(device, tmp)
            if r.returncode:
                fails.append("%s: the launcher ended with %d: %s" % (device, r.returncode, r.stdout[-400:]))
                continue
            print("  %s: pages, and the tiles in a wide place for their words" % device)
            for code in LANGS:
                for every in CARDS:
                    p = plans.get((code, every))
                    mine = tiles.get((code, every), {})
                    if not p:
                        fails.append("%s %s: no card \"%s\" laid out" % (device, code, every))
                        continue
                    if not p["ok"] or p["fault"] != "none":
                        fails.append("%s %s %s: %s" % (device, code, every,
                                                       p["fault"] if p["fault"] != "none" else "no plan"))
                    if len(mine) != p["placed"]:
                        fails.append("%s %s %s: %d tiles said, %d placed" % (device, code, every, len(mine),
                                                                           p["placed"]))
                    if p["placed"] != p["tiles"]:
                        fails.append("%s %s %s: %d of %d tiles placed" % (device, code, every, p["placed"],
                                                                         p["tiles"]))
                    if "share-screen" not in mine:
                        fails.append("%s %s %s: no Share Screen tile" % (device, code, every))
                    if ("share-games" in mine) == (every == "game"):
                        fails.append("%s %s %s: Share Games' tile is %s" % (
                            device, code, every, "over a game" if every == "game" else "not there"))
                    if "record" not in mine:
                        fails.append("%s %s %s: no Record Screen tile" % (device, code, every))
                    if ("network" in mine) == (every == "game"):
                        fails.append("%s %s %s: Private Network's tile is %s" % (
                            device, code, every, "over a game" if every == "game" else "not there"))
                    # the game is a PlayStation one, which a second player can join
                    if ("player-2" in mine) != (every in ("game", "build", "cable-build")):
                        fails.append("%s %s %s: Player 2's tile is %s" % (
                            device, code, every, "there" if "player-2" in mine else "not there"))
                    for n, v in sorted(mine.items()):
                        if v["lost"]:
                            fails.append("%s %s %s: %s's state word (%d units) has no room under its name in a "
                                         "place %d wide, so it is never said" % (device, code, every, n, v["say"],
                                                                                 v["w"]))
                        if v["unlisted"]:
                            fails.append("%s %s %s: %s says a line that its tile does not list (`says`)"
                                         % (device, code, every, n))
                if (code, "own") not in plans:
                    continue
                mine = tiles.get((code, "own"), {})
                least = min((v["w"] for v in mine.values() if v["form"] == "small"), default=0)
                moved = sorted(n for n, v in mine.items()
                               if least and v["form"] in ("small", "wide") and v["w"] > least
                               and (v["name"] > least - 40 or (not v["gauge"] and v["say"] > least - 108)))
                print("    %-7s %d pages; %s" % (code, plans[(code, "own")]["pages"], ", ".join(moved) or "none"))
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("check-quick-fit: each handheld's tiles in %d languages on %s: no name and no word cut, no hole" % (
            len(LANGS), ", ".join(DEVICES)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
