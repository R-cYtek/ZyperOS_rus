#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A page with a code makes no text again while it stands still, on every
screen that has one (part of make check-codepage-still).

Each page is taken with the host launcher as tools/i18n-shots.py takes its
shot, and then drawn for 160 frames more with its clock going on, its dots too
(--shot-still, src/shots.h). The font may measure and render next to nothing
in them (ui_text_work, src/ui.h). With a send's percent going up ten times
that line's words alone are made. A page whose words were broken into lines in
each frame measured 8 to 640 texts in each, and on a handheld too.

    python3 tools/codepage-still-check.py [--binary PATH]    (after make native)
"""
import importlib.machinery
import importlib.util
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
BINARY = Path(sys.argv[2]).resolve() if sys.argv[1:2] == ["--binary"] else ROOT / "build-native/zyperos"
FRAMES = 160
MOST = 8            # texts, in all those frames
A_PERCENT = 3       # more for each time the percent goes up: its line measured and drawn
STEPS = FRAMES // 16
# the widest and the narrowest column, and a language of long words and one with no spaces
WAYS = (("r36s", "en"), ("r36s", "de"), ("smartpro", "ja"))
PAGES = {
    "Share Screen": ("share-code", "share-watching"),
    "File Transfer": ("hotspot-waiting", "steps-wifi-browser", "steps-wifi-pin", "steps-phone-browser", "steps-phone-unplugged"),
    "Player 2": ("player2-hotspot", "player2-network-players4"),
    "Private Network": ("mesh-qr", "mesh-need", "mesh-ts-qr", "mesh-ts-qr-getting", "mesh-ts-qr-silent"),
    "Immich": ("immich-need",),
    "Sync": ("sync-away-qr", "sync-away-text"),
    "Report a Bug": ("report-sending", "report-sent", "report-saved-wifi", "report-idea"),
    "Test This Build": ("testbuild-start", "testbuild-sending", "testbuild-last"),
    "About": ("about-4", "about-5"),
}


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    m = importlib.util.module_from_spec(importlib.util.spec_from_loader(name, loader))
    loader.exec_module(m)
    return m


def main():
    if not BINARY.is_file():
        print(f"check-codepage-still: {BINARY} missing (make native)")
        return 1
    shots = module("i18n_shots", ROOT / "tools/i18n-shots.py")
    every = {**shots.R.SHOTS, **shots.EXTRA}
    fails = 0
    with tempfile.TemporaryDirectory(prefix="zycs-") as tmp:
        shots.make_cards(Path(tmp) / "cards")
        for screen, names in PAGES.items():
            for name in names:
                if name not in every:
                    print(f"  FAIL {screen}: no shot {name}")
                    fails += 1
                    continue
                card, _, flags = every[name]
                card = Path(tmp) / "cards" / card
                most = MOST + (STEPS * A_PERCENT if name == "testbuild-sending" else 0)
                made = []
                for device, lang in WAYS:
                    r = subprocess.run(
                        [str(BINARY), "--shot", str(Path(tmp) / "shot.png"), "--shot-unread", "--shot-still", str(FRAMES),
                         "--lang", lang, "--screen", "systems", "--phase", "3200", "--status", "10:08 24h wifi=off batt=82",
                         "--device", device, *(f.replace("{card}", str(card)) for f in flags)],
                        env=shots.R.env_for(card), capture_output=True, text=True, errors="replace", timeout=300)
                    said = re.search(r"^still: (\d+) texts", r.stderr, re.M)
                    made.append(int(said.group(1)) if said else -1)
                bad = [n for n in made if n < 0 or n > most]
                fails += bool(bad)
                print(f"  {'FAIL' if bad else 'ok  '} {screen}, {name}: {', '.join(map(str, made))} texts made in {FRAMES} frames, "
                      f"{most} at most", flush=True)
    print(f"check-codepage-still: {'ok' if not fails else f'{fails} FAIL'}")
    return bool(fails)


if __name__ == "__main__":
    sys.exit(main())
