#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""MENU > Downloads counts what a download gets (src/dlcount.c,
src/scraper_screen.c's scraper_count_sys, src/cheatsdl.c's cheats_count_sys),
on the real launcher headless as the R36S with a second card in TF2.

    python3 tools/dl-count-check.py        (make check-dl-count, after make native)
    python3 tools/dl-count-check.py --binary PATH    another launcher's walk

My R36S on 1.1.2-rc.2, most of its games on a second card (12,317 of
them): the page said 61 MB to download, A started the download, and it got
nothing. The count took games and rules no run takes:

  - Cheats counted every game on a shelf, the second card's too, as "to
    check"; a run lists the system card's Roms/<folder> alone (DESIGN.md
    11.77: Downloads stay the system card's);
  - Covers counted the missing covers of a shelf a run passes over, with no
    collection of libretro's and no SteamGridDB key (Ports: "not in the
    table" in the run's log);
  - Videos counted the games of a system ScreenScraper does not know (Ports),
    whose video only its lookup brings, and Splore's entry on the PICO-8
    shelf, which is no file a run lists.

The card here is that card in small (ZYPEROS_DOWNLOADS_TEST's `card2`,
`count` and `sums` steps; a host build has no ScreenScraper account, so the
sums are the count's own, as a linked account would see them):

  - the system card's Game Boy with one game that has everything (its cover,
    its video, its cheats checked, its achievements checked) and one that has
    nothing; Ports with three scripts and no covers; a PICO-8 shelf with
    Splore's entry alone; every system's Videos on;
  - a second card (cardslot's state file, its Use for Games on) with Game
    Boy games and a Game Boy Color, which the system card has none of.

Then each kind counts the one game that lacks it: Covers 1, Videos 1,
Achievements 1, Cheats 1, and Download gets those four; the Game Boy has its
two games and Ports its three, and neither PICO-8 (no game, Splore alone)
nor the Game Boy Color (the second card's alone) is a system of the count.
The second card's games are on the shelves first, or the check proves
nothing.
"""
import argparse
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

SERIAL = "5E1A-0C2D"
HAVE, NEED = "Have All (World)", "Need All (World)"
PORTS = ["Alpha Port.sh", "Beta Port.sh", "Gamma Port.sh"]
CARD2_GB = 40
OUT = ROOT / "build-native" / "dl-count-check.log"

SUM = re.compile(r"downloads-test: sum (\w+) todo=(-?\d+) have=(-?\d+) none=(-?\d+) all=(-?\d+) on=(-?\d+)")
PLAN = re.compile(r"downloads-test: plan n=(\d+) covers=(\d+) videos=(\d+) names=(\d+) ach=(\d+) cheats=(\d+) bytes=(\d+)")
SYSTEM = re.compile(r"downloads-test: system (.+) games=(\d+)$")
JOINED = re.compile(r"downloads-test: card2 joined=(-?\d+)")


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
    for i in range(5):
        (c2 / "roms" / "gbc" / ("Second Card Color %d (USA).gbc" % i)).write_bytes(b"\0" * 4096)
    settings = {"tour.done": "1", "card2." + SERIAL: "1", "snaps.for": "all"}
    for folder in ("Game Boy", "Ports", "PICO-8"):
        settings["snaps.get." + folder] = "1"
    R.set_settings(card, settings, True)
    return card, c2


def walk(binary, tmp):
    card, c2 = make_cards(tmp)
    state = tmp / "cardslot-state"
    state.write_text(mounted(SERIAL))
    (tmp / "system").write_text("has cardslot\n")
    env = dict(R.env_for(card), ZYPEROS_DOWNLOADS_TEST="counted,card2,count,sums",
               ZYPEROS_CARDSLOT_STATE=str(state), ZYPEROS_CARD2=str(c2),
               ZYPEROS_SYSTEM_FILE=str(tmp / "system"), ZYPEROS_CARDSLOT_CTL=str(tmp / "cardslot-ctl"))
    p = subprocess.run([str(binary), "--lang", "en", "--device", "r36s"], cwd=ROOT, env=env, text=True,
                       errors="replace", stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
    return p.returncode, p.stdout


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
    joined = [int(m.group(1)) for m in JOINED.finditer(log)]
    if need(joined and joined[-1] >= CARD2_GB,
            "the second card's games never joined the shelves (%s): the check proves nothing" % joined):
        sums = {m.group(1): {"todo": int(m.group(2)), "have": int(m.group(3))} for m in SUM.finditer(log)}
        plans = PLAN.findall(log)
        systems = {m.group(1): int(m.group(2)) for m in (SYSTEM.match(l) for l in log.splitlines()) if m}
        want = {"covers": 1, "videos": 1, "names": 0, "ach": 1, "cheats": 1}
        why = {"covers": "Ports' covers counted, which a run with no source passes over",
               "videos": "Ports' and Splore's videos counted, which no ScreenScraper lookup brings",
               "names": "names counted with no account",
               "ach": "the achievements of another game than the one with none checked",
               "cheats": "the second card's games counted to check, which a run never lists"}
        for kind, n in want.items():
            got = sums.get(kind, {}).get("todo")
            need(got == n, "%s: %s to get, not %d (%s)" % (kind, got, n, why[kind]))
        if need(len(plans) == 1, "no plan said (%d)" % len(plans)):
            n, covers, videos, names, ach, cheats, _ = (int(x) for x in plans[0])
            need((covers, videos, names, ach, cheats, n) == (1, 1, 0, 1, 1, 4),
                 "Download would get covers %d, videos %d, names %d, achievements %d, cheats %d (%d in all), "
                 "not 1, 1, 0, 1, 1 (4): the one game that lacks them" % (covers, videos, names, ach, cheats, n))
        need(systems.get("Game Boy") == 2, "Game Boy counted with %s games, not its 2 on the system card"
             % systems.get("Game Boy"))
        need(systems.get("Ports") == len(PORTS), "Ports counted with %s games, not %d" % (systems.get("Ports"), len(PORTS)))
        need("PICO-8" not in systems, "PICO-8 counted (%s games): Splore's entry is no game" % systems.get("PICO-8"))
        need("Game Boy Color" not in systems,
             "the Game Boy Color counted (%s games): its games are the second card's alone"
             % systems.get("Game Boy Color"))
    if fails:
        for f in fails:
            print("FAIL", f)
        print("(the launcher's output: %s)" % OUT.relative_to(ROOT))
        return 1
    print("ok: MENU > Downloads counts what a download gets, with a second card's games on the shelves")
    return 0


if __name__ == "__main__":
    sys.exit(main())
