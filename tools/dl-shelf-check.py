#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""MENU > Downloads counts a shelf with EmulationStation's pictures and
videos, and its loop looks at none of the files itself (src/dlcount.c,
src/scraper_screen.c's scraper_part_list, src/esmedia.c's es_take).

    python3 tools/dl-shelf-check.py        (make check-dl-shelf, after make native)
    python3 tools/dl-shelf-check.py --binary PATH    another launcher's walk

An R36S on 1.1.3-rc.1 (#519), a second card of 9,785 games from another
system, 7,842 of them NES: the page stood still as it opened, and after a
minute the watchdog turned the screen off. The count asked the card for each
game's picture and video by every name EmulationStation gives one, on the
launcher's loop. On exFAT a name that is not there is found out by a read of
the whole folder.

Here the real launcher, headless, counts a Game Boy shelf of 240 games with
each way a game can have a picture or a video, and some that only seem to:
pictures by the game's name in images/ (-image.png, -thumb.jpg), pictures in a
folder of their own that gamelist.xml alone names, pictures and videos it
names that are not on the card, covers of the shelf's own, videos in videos/.
It fails unless

  - the count has the covers missing and the videos to get that are;
  - the loop looked at no file of images/ or videos/ while it counted
    (tools/cardlooks.c, loaded into the launcher, counts each stat by its
    thread);
  - a console's list of games on the page, opened after the count, says of a
    game of each way what the card has, and the loop looked at the files of
    the games asked for alone, not of the shelf.

The reader of a slow second card (tools/slowcard.c: each entry of its folders
takes SLOW_US) then stops when it is told to: Eject has the card after the
folder being read, not after all of them; the card pulled, the page counts
again without it; POWER ends the launcher at once.
"""
import argparse
import importlib.util
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]


def module(name, path):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools" / path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


R = module("rs", "readme-shots.py")
C = module("dlcount", "dl-count-check.py")      # its second card

GAMES = 240
OUT = ROOT / "build-native" / "dl-shelf-check.log"
SUM = re.compile(r"downloads-test: sum (\w+) todo=(-?\d+) have=(-?\d+) ")
LOOK = re.compile(r"downloads-test: look Game Boy\|(.*) covers=0 videos=1 was 0=(\w+) 1=(\w+).* now 0=(\w+) 1=(\w+)")
LOOKS = re.compile(r"first=(\d+) other=(\d+)")
COUNTED = re.compile(r"downloads: counted \d+ systems in (\d+) ms")
LET_GO = re.compile(r"downloads-test: let go ms=(\d+) reading=(\d)")
READING = "downloads-test: reading=1"
SLOW_GAMES, SLOW_US = 120, 8000
# One game's own look: es_media's names, for its cover twice and its video
ONE_GAME = 60


def name(i):
    return "Shelf Game %03d (USA)" % i


# What each game has, by its number
BY_NAME, BY_THUMB = range(0, 40), range(40, 60)     # images/<name>-image.png, -thumb.jpg
LISTED, GONE = range(60, 80), range(80, 100)        # named by gamelist.xml alone: there, and not there
OWN = range(110, 120)                               # .media/<name>.png
CLIP, CLIP_LISTED, CLIP_GONE = range(100, 110), range(60, 65), range(80, 85)
COVERS = len(BY_NAME) + len(BY_THUMB) + len(LISTED) + len(OWN)
VIDEOS = len(CLIP) + len(CLIP_LISTED)


def make_card(card):
    R.card_dirs(card)
    gb = card / "Roms" / "Game Boy"
    for d in (".media", "images/boxes", "videos"):
        (gb / d).mkdir(parents=True)
    for i in range(GAMES):
        (gb / (name(i) + ".gb")).write_bytes(b"\0" * 64)
    for i in BY_NAME:
        (gb / "images" / (name(i) + "-image.png")).write_bytes(b"\x89PNG")
    for i in BY_THUMB:
        (gb / "images" / (name(i) + "-thumb.jpg")).write_bytes(b"\xff\xd8")
    for i in LISTED:
        (gb / "images" / "boxes" / ("%03d.png" % i)).write_bytes(b"\x89PNG")
    for i in OWN:
        R.png_rgb(gb / ".media" / (name(i) + ".png"), 8, 8, [[(200, 90, 60)] * 8] * 8)
    for i in CLIP:
        (gb / "videos" / (name(i) + "-video.mp4")).write_bytes(b"\0\0\0\x18ftypmp42")
    for i in CLIP_LISTED:
        (gb / "videos" / ("clip %03d.mp4" % i)).write_bytes(b"\0\0\0\x18ftypmp42")
    games = []
    for i in list(LISTED) + list(GONE):
        video = "<video>./videos/clip %03d.mp4</video>" % i if i in CLIP_LISTED or i in CLIP_GONE else ""
        games.append("<game><path>./%s.gb</path><image>./images/boxes/%03d.png</image>%s</game>" % (name(i), i, video))
    (gb / "gamelist.xml").write_text("<gameList>\n%s\n</gameList>\n" % "\n".join(games))
    R.set_settings(card, {"tour.done": "1", "snaps.for": "all", "snaps.get.Game Boy": "1"}, True)
    return gb


def shim(tmp, name):
    """tools/NAME.c, built for this machine"""
    out = tmp / (name + ".so")
    subprocess.run([os.environ.get("CC", "cc"), "-std=gnu11", "-O1", "-shared", "-fPIC", "-o", str(out),
                    str(ROOT / "tools" / (name + ".c")), "-ldl", "-lpthread"], check=True)
    return out


PRELOAD = "DYLD_INSERT_LIBRARIES" if sys.platform == "darwin" else "LD_PRELOAD"


def walk(binary, tmp, so, script):
    """The page's script on a new card: the launcher's end, what it said, and
    the looks of its loop and of its other threads"""
    with tempfile.TemporaryDirectory(dir=tmp) as d:
        card, said = Path(d) / "card", Path(d) / "looks"
        gb = make_card(card)
        env = dict(R.env_for(card), ZYPEROS_DOWNLOADS_TEST=script, CARDLOOKS_ROOT=str(gb), CARDLOOKS_OUT=str(said))
        env[PRELOAD] = str(so)
        p = subprocess.run([str(binary), "--lang", "en"], cwd=ROOT, env=env, text=True, errors="replace",
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
        looks = [(int(a), int(b)) for a, b in LOOKS.findall(said.read_text() if said.exists() else "")]
    return p.returncode, p.stdout, sum(a for a, _ in looks), sum(b for _, b in looks)


def slow_walk(binary, tmp, so, script, pulled=False):
    """The page with a slow second card in: the launcher's end, what it said,
    and how long it lived once its reader had been seen at work; `pulled`: the
    card goes out then"""
    with tempfile.TemporaryDirectory(dir=tmp) as d:
        d = Path(d)
        card, c2 = C.make_cards(d)
        gb = c2 / "roms" / "gb"
        for sub in ("images", ".media"):
            (gb / sub).mkdir()
        for i in range(SLOW_GAMES):
            (gb / (name(i) + ".gb")).write_bytes(b"\0" * 64)
            (gb / "images" / (name(i + SLOW_GAMES) + "-image.png")).write_bytes(b"\x89PNG")
            (gb / ".media" / (name(i + SLOW_GAMES) + ".png")).write_bytes(b"\x89PNG")
        state = d / "cardslot-state"
        C.write_whole(state, C.mounted(C.SERIAL))
        (d / "system").write_text("has cardslot\n")
        env = dict(R.env_for(card), ZYPEROS_DOWNLOADS_TEST=script, ZYPEROS_CARDSLOT_STATE=str(state),
                   ZYPEROS_CARD2=str(c2), ZYPEROS_SYSTEM_FILE=str(d / "system"),
                   ZYPEROS_CARDSLOT_CTL=str(d / "cardslot-ctl"), SLOWCARD_ROOT=str(c2), SLOWCARD_US=str(SLOW_US))
        env[PRELOAD] = str(so)
        p = subprocess.Popen([str(binary), "--lang", "en", "--device", "r36s"], cwd=ROOT, env=env, text=True,
                             errors="replace", stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        out, seen = [], None
        timer = threading.Timer(120, p.kill)
        timer.start()
        try:
            for line in p.stdout:
                out.append(line)
                if line.startswith(READING) and seen is None:
                    seen = time.monotonic()
                    if pulled:
                        C.write_whole(state, "seq 2\nstate absent\nslot TF2\ndisk mmcblk1\n")
            code = p.wait()
        finally:
            timer.cancel()
    return code, "".join(out), time.monotonic() - seen if seen is not None else None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--binary", default=str(ROOT / "build-native" / "zyperos"))
    args = ap.parse_args()
    binary = Path(args.binary).resolve()
    if subprocess.call(["pkg-config", "--exists", "sdl2", "SDL2_image", "SDL2_ttf"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0:
        print("skipped: no SDL2 here to build the launcher with")
        return 0
    if not binary.is_file():
        print("FAIL no %s: make native first" % binary)
        return 1
    fails, logs = [], []

    def need(cond, what):
        if not cond:
            fails.append(what)
        return cond

    # One game of each way: its cover, its video
    asked = {BY_NAME[3]: ("have", "miss"), BY_THUMB[3]: ("have", "miss"), LISTED[2]: ("have", "have"),
             GONE[2]: ("miss", "miss"), OWN[3]: ("have", "miss"), CLIP[3]: ("miss", "have"), 200: ("miss", "miss")}
    with tempfile.TemporaryDirectory(prefix="zyperos-dl-shelf-") as d:
        tmp = Path(d)
        so = shim(tmp, "cardlooks")
        code, log, first, other = walk(binary, tmp, so, "count,sums")
        logs.append(log)
        need(code == 0, "the count: the launcher ended with %d" % code)
        sums = {m.group(1): (int(m.group(2)), int(m.group(3))) for m in SUM.finditer(log)}
        need(sums.get("covers") == (GAMES - COVERS, COVERS),
             "covers to get and there: %s, not %s" % (sums.get("covers"), (GAMES - COVERS, COVERS)))
        need(sums.get("videos", (None,))[0] == GAMES - VIDEOS,
             "videos to get: %s, not %d" % (sums.get("videos"), GAMES - VIDEOS))
        need(other > 0, "no other thread looked at the shelf's folder: cardlooks sees nothing")
        need(first == 0, "the loop looked at %d files of the shelf while it counted %d games" % (first, GAMES))

        code, log, first, _ = walk(binary, tmp, so, "count," + ",".join("look=Game Boy|" + name(i) for i in asked))
        logs.append(log)
        need(code == 0, "the list: the launcher ended with %d" % code)
        got = {m.group(1): m.groups()[1:] for m in LOOK.finditer(log)}
        for i, want in asked.items():
            # the list's answer, then the game's own look at the card
            need(got.get(name(i)) == want + want,
                 "the list and the look at the card say of %s (cover, video): %s, not %s twice" % (name(i), got.get(name(i)), want))
        need(first <= ONE_GAME * len(asked),
             "the loop looked at %d files for a list of %d games and %d games' own looks" % (first, GAMES, len(asked)))

        slow = shim(tmp, "slowcard")
        code, log, seen = slow_walk(binary, tmp, slow, "card2,count,card2,reading,letgo")
        logs.append(log)
        whole = max([int(x) for x in COUNTED.findall(log)] or [0])
        went = LET_GO.search(log)
        if need(code == 0 and seen is not None and went, "Eject: ended with %d, no reader seen at work" % code):
            need(went.group(2) == "0" and int(went.group(1)) < whole / 2,
                 "Eject waited %s ms for the reader, of a count of %d ms (still reading: %s)"
                 % (went.group(1), whole, went.group(2)))
        code, log, seen = slow_walk(binary, tmp, slow, "card2,reading,card2=out,count,sums", pulled=True)
        logs.append(log)
        need(code == 0 and seen is not None, "the card pulled: ended with %d, no reader seen at work" % code)
        covers = [m.group(2) for m in SUM.finditer(log) if m.group(1) == "covers"]
        need(covers == ["1"], "the card pulled as it was read: covers to get %s, not the system card's 1" % covers)
        code, log, seen = slow_walk(binary, tmp, slow, "card2,reading,POWER,sums")
        logs.append(log)
        if need(code == 0 and seen is not None, "POWER: ended with %d, no reader seen at work" % code):
            need("downloads-test: POWER" in log and not SUM.search(log) and seen < 10,
                 "POWER as the card was read: the launcher ended after %.1f s" % seen)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text("\n----\n".join(logs))
    if fails:
        for f in fails:
            print("FAIL", f)
        print("(the launcher's output: %s)" % OUT.relative_to(ROOT))
        return 1
    print("ok: MENU > Downloads counts a shelf's EmulationStation pictures and videos right, "
          "the loop looks at none of its files, and Eject, a card pulled and POWER stop its reader")
    return 0


if __name__ == "__main__":
    sys.exit(main())
