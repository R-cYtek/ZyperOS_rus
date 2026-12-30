#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""MENU > Downloads counts what a download gets (src/dlcount.c,
src/scraper_screen.c's scraper_count_sys, src/cheatsdl.c's cheats_count_sys,
src/radl.c's radl_plan_card2), on the real launcher headless as the R36S with
a second card in TF2.

    python3 tools/dl-count-check.py        (make check-dl-count, after make native)
    python3 tools/dl-count-check.py --binary PATH    another launcher's walk

My R36S on 1.1.2-rc.2, most of its games on a second card (12,317 of
them): the page said 61 MB to download, A started the download, and it got
nothing. The count took games and rules no run took:

  - Cheats counted every game on a shelf, the second card's too, as "to
    check"; a run then listed the system card's Roms/<folder> alone;
  - Covers counted the missing covers of a shelf a run passes over, with no
    collection of libretro's and no SteamGridDB key (Ports: "not in the
    table" in the run's log);
  - Videos counted the games of a system ScreenScraper does not know (Ports),
    whose video only its lookup brings, and Splore's entry on the PICO-8
    shelf, which is no file a run lists.

Since then a run takes a second card's games too, while its card is in and
its games are used (src/dlcard2.h, DESIGN.md 11.53 and 11.77), so the count
takes them then and only then.

The card here is that card in small (ZYPEROS_DOWNLOADS_TEST's `card2`,
`count`, `sums` and `card2=in|out` steps; a host build has no ScreenScraper
account, so the sums are the count's own, as a linked account would see
them):

  - the system card's Game Boy with one game that has everything (its cover,
    its video, its cheats checked, its achievements checked) and one that has
    nothing; Ports with three scripts and no covers; a PICO-8 shelf with
    Splore's entry alone; Videos on for the Game Boy, Ports and PICO-8;
  - a second card (cardslot's state file, its Use for Games on) as ROCKNIX
    leaves one, roms/gb and roms/gbc: 40 Game Boy games and 5 Game Boy
    Color ones, a system the system card has none of.

With the card in, each kind counts the system card's one game that lacks it
and the second card's games that lack it, by the same rules: covers 46 (the
"gb" and "gbc" folders are their systems', with libretro's collections),
videos 41 (the Game Boy Color's are off), achievements 46, cheats 46; the
Game Boy has its 42 games, the Game Boy Color its 5. Then the card is pulled
(cardslot's state "absent") with the page open: it counts again, and each
kind is the system card's one game again, the Game Boy has its two and the
Game Boy Color is no system of the count. Back in: the first numbers again.
Ports' scripts and Splore's entry add nothing throughout. The second card's
games are on the shelves first, and the page sees the card go and come, or
the check proves nothing.
"""
import argparse
import importlib.util
import os
import re
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("rs", ROOT / "tools" / "readme-shots.py")
R = importlib.util.module_from_spec(spec)
spec.loader.exec_module(R)

SERIAL = "5E1A-0C2D"
HAVE, NEED = "Have All (World)", "Need All (World)"
PORTS = ["Alpha Port.sh", "Beta Port.sh", "Gamma Port.sh"]
CARD2_GB = 40
CARD2_GBC = 5
OUT = ROOT / "build-native" / "dl-count-check.log"

SUM = re.compile(r"downloads-test: sum (\w+) todo=(-?\d+) have=(-?\d+) none=(-?\d+) all=(-?\d+) on=(-?\d+)")
PLAN = re.compile(r"downloads-test: plan n=(\d+) covers=(\d+) videos=(\d+) names=(\d+) ach=(\d+) cheats=(\d+) bytes=(\d+)")
SYSTEM = re.compile(r"downloads-test: system (.+) games=(\d+)$")
JOINED = re.compile(r"downloads-test: card2 joined=(-?\d+)")
CARD2_IN = re.compile(r"downloads-test: card2 in=(\d)")


def mounted(serial):
    return (f"seq 1\nstate mounted\nslot TF2\ndisk mmcblk1\ndev /dev/mmcblk1p1\nfs exfat\nkind exFAT\n"
            f"label GAMES\nserial {serial}\nsize 255870000000\n")


def make_cards(tmp):
    card, c2 = tmp / "card", tmp / "card2"
    R.card_dirs(card)
    gb = card / "Roms" / "Game Boy"
    (gb / ".media").mkdir(parents=True)
    for name in (HAVE, NEED):
        (gb / (name + ".gb")).write_bytes(b"\0" * 32768)
    # The one with everything: its cover, its video, its cheats checked
    # (libretro has none: .none), its achievements checked (none either)
    R.png_rgb(gb / ".media" / (HAVE + ".png"), 8, 8, [[(200, 90, 60)] * 8] * 8)
    (gb / ".media" / (HAVE + ".mp4")).write_bytes(b"\0\0\0\x18ftypmp42" + b"\0" * 64)
    cht = card / "Cheats" / "Game Boy" / ".libretro" / HAVE
    cht.mkdir(parents=True)
    (cht / ".none").write_bytes(b"")
    (gb / ".cheevos").mkdir()
    (gb / ".cheevos" / (HAVE + ".none")).write_bytes(b"")
    # Ports: scripts, no covers; no SteamGridDB key on this card
    ports = card / "Roms" / "Ports"
    ports.mkdir(parents=True)
    for name in PORTS:
        (ports / name).write_text("#!/bin/sh\nexit 0\n")
    # PICO-8: no cart, the shelf's Splore entry alone (the card's ZyperOS has
    # the script that runs PICO-8)
    (card / "Roms" / "PICO-8").mkdir(parents=True)
    (card / "ZyperOS" / "pico8").mkdir(parents=True, exist_ok=True)
    (card / "ZyperOS" / "pico8" / "PICO-8.sh").write_text("#!/bin/sh\nexit 0\n")
    # The second card, as another firmware leaves one
    (c2 / "roms" / "gb").mkdir(parents=True)
    (c2 / "roms" / "gbc").mkdir(parents=True)
    for i in range(CARD2_GB):
        (c2 / "roms" / "gb" / ("Second Card Game %02d (USA).gb" % i)).write_bytes(b"\0" * 4096)
    for i in range(CARD2_GBC):
        (c2 / "roms" / "gbc" / ("Second Card Color %d (USA).gbc" % i)).write_bytes(b"\0" * 4096)
    settings = {"tour.done": "1", "card2." + SERIAL: "1", "snaps.for": "all"}
    for folder in ("Game Boy", "Ports", "PICO-8"):
        settings["snaps.get." + folder] = "1"
    R.set_settings(card, settings, True)
    return card, c2


def write_whole(path, text):
    """cardslot's way: the new state beside the file, renamed over it"""
    part = path.with_name(path.name + ".part")
    part.write_text(text)
    os.replace(part, path)


def walk(binary, tmp):
    """The page counted with the second card in, then pulled (cardslot's state
    "absent"), then back: the state file written as each count is said"""
    card, c2 = make_cards(tmp)
    state = tmp / "cardslot-state"
    write_whole(state, mounted(SERIAL))
    (tmp / "system").write_text("has cardslot\n")
    env = dict(R.env_for(card), ZYPEROS_DOWNLOADS_TEST="counted,card2,slice=Game Boy,count,sums,card2=out,count,sums,"
                                                       "card2=in,count,sums",
               ZYPEROS_CARDSLOT_STATE=str(state), ZYPEROS_CARD2=str(c2),
               ZYPEROS_SYSTEM_FILE=str(tmp / "system"), ZYPEROS_CARDSLOT_CTL=str(tmp / "cardslot-ctl"))
    p = subprocess.Popen([str(binary), "--lang", "en", "--device", "r36s"], cwd=ROOT, env=env, text=True,
                         errors="replace", stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    out, said = [], 0
    timer = threading.Timer(120, p.kill)
    timer.start()
    try:
        for line in p.stdout:
            out.append(line)
            if line.startswith("downloads-test: sums view="):
                said += 1
                if said == 1:
                    write_whole(state, "seq 2\nstate absent\nslot TF2\ndisk mmcblk1\n")
                elif said == 2:
                    write_whole(state, mounted(SERIAL).replace("seq 1", "seq 3"))
        code = p.wait()
    finally:
        timer.cancel()
    return code, "".join(out)


def blocks(log):
    """Each sums step's numbers: the lines it said before its own step line"""
    out, cur = [], []
    for line in log.splitlines():
        if line.startswith("downloads-test: sums view="):
            out.append(cur)
            cur = []
        else:
            cur.append(line)
    return out


def numbers(lines):
    text = "\n".join(lines)
    sums = {m.group(1): {"todo": int(m.group(2)), "have": int(m.group(3))} for m in SUM.finditer(text)}
    plans = PLAN.findall(text)
    systems = {m.group(1): int(m.group(2)) for m in (SYSTEM.match(l) for l in lines) if m}
    return sums, plans, systems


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
    fails = []

    def need(cond, what):
        if not cond:
            fails.append(what)
        return cond

    with tempfile.TemporaryDirectory(prefix="zyperos-dl-count-") as tmp:
        code, log = walk(binary, Path(tmp))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(log)
    need(code == 0, "the launcher ended with %d" % code)
    need("downloads-test: inside shelf=1" in log, "one step consumed the whole Game Boy shelf")
    joined = [int(m.group(1)) for m in JOINED.finditer(log)]
    ins = [int(m.group(1)) for m in CARD2_IN.finditer(log)]
    if need(joined and joined[-1] >= CARD2_GB,
            "the second card's games never joined the shelves (%s): the check proves nothing" % joined) and \
       need(ins == [0, 1], "the page never saw the card go out and come back (%s): the check proves nothing" % ins):
        got = blocks(log)
        need(len(got) == 3, "%d counts said, not 3 (in, out, back)" % len(got))
        # In: each kind counts the system card's one game that lacks it and
        # the second card's games, which a run given the card gets, there
        with_card = {"covers": 1 + CARD2_GB + CARD2_GBC, "videos": 1 + CARD2_GB, "names": 0,
                     "ach": 1 + CARD2_GB + CARD2_GBC, "cheats": 1 + CARD2_GB + CARD2_GBC}
        # Out: the system card's alone, its one game that lacks each kind
        without = {"covers": 1, "videos": 1, "names": 0, "ach": 1, "cheats": 1}
        why = {"covers": "Ports' covers counted, which a run with no source passes over, or the second card's not",
               "videos": "Ports' and Splore's videos counted, which no ScreenScraper lookup brings, or the second "
                         "card's not (the Game Boy Color's Videos are off)",
               "names": "names counted with no account",
               "ach": "the achievements of another game than the one with none checked, or the second card's not",
               "cheats": "the cheats of the second card's games counted with its card out, or not with it in"}
        for i, (label, want, card2) in enumerate((("in", with_card, True), ("out", without, False),
                                                  ("back", with_card, True))):
            if i >= len(got):
                break
            sums, plans, systems = numbers(got[i])
            for kind, n in want.items():
                t = sums.get(kind, {}).get("todo")
                need(t == n, "card %s: %s %s to get, not %d (%s)" % (label, kind, t, n, why[kind]))
            if need(len(plans) == 1, "card %s: no plan said (%d)" % (label, len(plans))):
                n, covers, videos, names, ach, cheats, _ = (int(x) for x in plans[0])
                wn = (want["covers"], want["videos"], 0, want["ach"], want["cheats"])
                need((covers, videos, names, ach, cheats) == wn and n == sum(wn),
                     "card %s: Download would get covers %d, videos %d, names %d, achievements %d, cheats %d "
                     "(%d in all), not %s" % (label, covers, videos, names, ach, cheats, n, wn))
            gb = 2 + (CARD2_GB if card2 else 0)
            need(systems.get("Game Boy") == gb, "card %s: Game Boy counted with %s games, not %d"
                 % (label, systems.get("Game Boy"), gb))
            need(systems.get("Ports") == len(PORTS), "card %s: Ports counted with %s games, not %d"
                 % (label, systems.get("Ports"), len(PORTS)))
            need("PICO-8" not in systems, "card %s: PICO-8 counted (%s games): Splore's entry is no game"
                 % (label, systems.get("PICO-8")))
            if card2:
                need(systems.get("Game Boy Color") == CARD2_GBC,
                     "card %s: the Game Boy Color, the second card's alone, counted with %s games, not %d"
                     % (label, systems.get("Game Boy Color"), CARD2_GBC))
            else:
                need("Game Boy Color" not in systems,
                     "card out: the Game Boy Color counted (%s games): its games left with the card"
                     % systems.get("Game Boy Color"))
    if fails:
        for f in fails:
            print("FAIL", f)
        print("(the launcher's output: %s)" % OUT.relative_to(ROOT))
        return 1
    print("ok: MENU > Downloads counts what a download gets, the second card's games with their card in, "
          "none with it out, and again with it back")
    return 0


if __name__ == "__main__":
    sys.exit(main())
