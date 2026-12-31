#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Exercise the Text sheet and reopening with a generated book and a private card."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
ROWS = ("Size", "Typeface", "Line Space", "Margins", "Text Edges", "Page", "Page Foot")
MODES = (7, 2, 3, 3, 2, 3, 5)


def require(value, message):
    if not value:
        raise SystemExit("check-text: " + message)


def exercise(tmp, program, sdk):
    for folder in ("media/Books", "data", "saved", "cache"):
        (tmp / folder).mkdir(parents=True, exist_ok=True)
    shutil.copy(ROOT / "zyper.manifest", tmp)
    shutil.copytree(ROOT / "i18n", tmp / "i18n")
    for folder in ("faces", "hyph"):
        shutil.copytree(ROOT / "data" / folder, tmp / "data" / folder)
    subprocess.run([sys.executable, "-I", ROOT / "check/notes-book.py", tmp / "media/Books/notes.epub"], check=True)
    keys = tmp / "text.keys"
    env = dict(os.environ, ZY_APP_DIR=str(tmp), ZY_MEDIA_DIR=str(tmp / "media"),
               ZY_DATA_DIR=str(tmp / "saved"), ZY_CACHE_DIR=str(tmp / "cache"),
               ZY_FONTS=str(sdk / "build/fonts"), ZY_KEYS=str(keys), ZY_LANG="en",
               SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", SDL_RENDER_DRIVER="software",
               ZYPEROS_HEADLESS="1", BOOKS_SAY="1", BOOKS_QUIET="1")

    def run(script, device="pixel2"):
        with keys.open("w") as out:
            subprocess.run(["awk", "-f", ROOT / "tools/keys.awk"], input=script, text=True, stdout=out, check=True)
        p = subprocess.run([program], cwd=tmp, env=dict(env, ZY_FACTS=str(sdk / f"facts/{device}.txt")),
                           capture_output=True, text=True, timeout=30)
        require(p.returncode == 0, p.stderr[-1000:])
        return p.stderr

    def at(log, when):
        m = re.search(r"^books: " + when + r" in (notes\.epub, .*)$", log, re.M)
        require(m, log[-1000:])
        return m[1]

    def settings():
        line = (tmp / "saved/state").read_text().splitlines()[1].split()
        require(line[0] == "set" and len(line) == 10, "bad settings record")
        return list(map(int, line[1:]))

    # The synthetic EPUB has several files. Start away from its first page.
    first = run("a.r.r....")
    position = at(first, "leaves")
    require("file 0, block 0, byte 0," not in position, "the position never advanced")
    start_place = position.partition(", size ")[0]
    print("opened", position)
    expected = settings()
    wait = "." * 20
    menu = "x" + wait + "a" + wait
    for i, row in enumerate(ROWS):
        opened = run(menu + "d" * i + wait)
        require(at(opened, "starts") == position, row + ": the saved location changed")
        require(f"panel {i}, tab -1" in opened, row + ": wrong Text row")
        changed = run(menu + "d" * i + "r" + wait + "b" + wait)
        require("panel -1, tab -1" in changed, row + ": B did not return to the page")
        position = at(changed, "leaves")
        require(position.partition(", size ")[0] == start_place, row + ": changed the reading position")
        expected[i] = (expected[i] + 1) % MODES[i]
        current = settings()
        require(current == expected, f"{row}: saved {current}, wanted {expected}")
        print(row, "changed and closed with B:", current[:7])
    for device in ("pixel2", "smartpro", "r36splus"):
        opened = run("....", device)
        require(at(opened, "starts") == position and settings() == expected, device + ": wrong location or settings")
        print("reopened", device, position)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="books-text-") as scratch:
        exercise(Path(scratch), Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
    print("check-text: ok")
