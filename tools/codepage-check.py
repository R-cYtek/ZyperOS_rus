#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""make check-codepage: every screen with a code to scan has it from
src/codepage.c, so the tile, the light round the code, the column beside it and
the marks that keep it out of a recording are one drawing.

  codepage-check.py            the source here
  codepage-check.py --prove    the check against itself, in copies
  codepage-check.py DIR        another tree's src (an older one is red)
"""
import re
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parent.parent / "src"
# Who may do each: what makes a code's modules, what puts them on a tile, and
# the page with its tile and column
MAKES = {"qr.c", "qr.h", "hotpanel.c"}
DRAWS = {"hotpanel.c", "hotpanel.h", "codepage.c"}
# hotpanel.c's that draw nothing: how large a code is
MEASURES = {"hotpanel_code_side", "hotpanel_code_modules"}
# The code is shown by one of these
SHOWS = ("codepage_draw(", "codepage_show(", "codepage_tile(")
# A file that has a code's text and hands it to another, which shows it
HANDS_ON = {
    "p2page.c": "player2_screen.c", "player2_screen.c": "p2panel.c",
}


def plain(text):
    """The source without its comments and texts, its lines kept"""
    keep = lambda m: re.sub(r"[^\n]", " ", m.group(0)) if m.group(0)[0] == "/" else '""'
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"', keep, text, flags=re.S)


def look(src):
    bad = []
    shown = 0
    for f, text in sorted(src.items()):
        code = plain(text)
        at = lambda m: f"src/{f}:{code[:m.start()].count(chr(10)) + 1}"
        for m in re.finditer(r"\bqr_encode\s*\(", code):
            if f not in MAKES:
                bad.append(f"{at(m)}: a code made past src/hotpanel.c")
        for m in re.finditer(r"\b(hotpanel_code\w*)\s*\(", code):
            if f not in DRAWS and m.group(1) not in MEASURES:
                bad.append(f"{at(m)}: {m.group(1)}, a code drawn past src/codepage.c")
        m = re.search(r"\bqr\s*=[^=]", code)
        if not m or f in MAKES | DRAWS or f in HANDS_ON:
            continue
        if any(s in code for s in SHOWS):
            shown += 1
        elif f != "main.c":      # its poses
            bad.append(f"{at(m)}: a code's text, and no page of src/codepage.h shows it")
    if shown < 8:
        bad.append(f"{shown} files show a code, 8 at least: the check no longer sees them")
    return bad


def read(d):
    """Every source and header, by its path in src: src/ds and src/device too"""
    return {p.relative_to(d).as_posix(): p.read_text() for p in d.rglob("*.[ch]")}


def prove(src):
    """Each way past the page, in a copy, must be seen"""
    planted = {
        "a tile of a screen's own": ("about_screen.c", "\nvoid x(void) { hotpanel_code_in_open(r, 0, 0, 9, 1, q); }\n"),
        "a code's modules on a screen": ("sync_screen.c", "\nvoid x(void) { qr_encode(t, m); }\n"),
        "a code's modules in the kit": ("ds/new.c", "\nvoid x(void) { qr_encode(t, m); }\n"),
        "a code drawn in a handheld's file": ("device/new.c", "\nvoid x(void) { hotpanel_code_in_open(r, 0, 0, 9, 1, q); }\n"),
        "a code drawn in a header": ("new.h", "\nstatic void x(void) { hotpanel_code_in_open(r, 0, 0, 9, 1, q); }\n"),
        "a new screen that shows none": ("new_screen.c", "\nvoid x(void) { p.qr = link; }\n"),
    }
    missed = 0
    for what, (f, more) in planted.items():
        if not look({**src, f: src.get(f, "") + more}):
            print(f"codepage-check: {what} is not seen")
            missed += 1
    if not missed:
        print(f"codepage-check --prove: {len(planted)} ways past the page, each seen")
    return missed


def main():
    arg = sys.argv[1] if len(sys.argv) > 1 else None
    src = read(Path(arg) if arg and arg != "--prove" else SRC)
    bad = look(src)
    for line in bad:
        print(line)
    if bad:
        return 1
    if arg == "--prove":
        return 1 if prove(src) else 0
    print("codepage-check: every code to scan is on a page of src/codepage.c")
    return 0


if __name__ == "__main__":
    sys.exit(main())
