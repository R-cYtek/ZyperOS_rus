#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Every "MENU > ..." the docs, the app guide and the handheld's own texts name is there.

    make check-menu-paths            docs/, sdk/docs/ and res/strings
    tools/menu-paths-check.py --released
                                     the texts of the released version too

A row that moves to another tab leaves every text that names its old place
wrong, and nothing else notices. MENU's tabs and rows are read from
src/sys_menu.c, their English names from res/strings. A path is right when

  - its first name is a tab of MENU, and the second a row of that tab;
  - or its first name is a row by itself ("MENU > Downloads"), of MENU or of
    another menu a screen has (a game's, MP4's shelf);
  - each name after those is a text the handheld has.

The site, README.md, SECURITY.md, SUPPORT.md, the Board and the Discord texts
say what the released version does, so they are looked at only when asked
(--released): on a release's day, on the branch with its texts. The posts of a
version (site/blog/zyperos-1-*.html, docs/releases) tell of their own time and
are left out, and so is docs/feature-matrix.md, which quotes the code's own
comments."""
import html
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
END = re.compile(r"\*\*|`|</|<br|\||\"|[,;:()\[\]→]|\.(?:\s|$)|\n\s*\n")
# A row whose name is not a T(...) of its own in full[], by its row there
NAMED = {"PM_HOTKEYS": "Hotkeys"}
# Rows that carry a name no language changes, so res/strings has them not
BRANDS = {"SteamGridDB"}


def strings():
    """{ID: English} of res/strings/*.txt"""
    out = {}
    for f in sorted((ROOT / "res/strings").glob("*.txt")):
        key = None
        for line in f.read_text(encoding="utf-8").splitlines():
            if m := re.match(r"\[([a-z0-9_.]+)\]\s*$", line):
                key = "S_" + m[1].replace(".", "_").upper()
            elif key and line.startswith("en = "):
                out[key] = line[5:].strip()
    return out


def menu(text):
    """({tab: {its rows}}, {names of the rows of every other menu})"""
    src = (ROOT / "src/sys_menu.c").read_text(encoding="utf-8")
    header = (ROOT / "src/sys_menu.h").read_text(encoding="utf-8")
    xfer = [text[s] for s in re.findall(r"#define XFER_NAME_\w+\s+T\((S_\w+)\)", header)]
    names = {}
    for row, value in re.findall(r"full\[(PM_\w+)\]\s*=\s*([^;]+);", src):
        first = value[value.find("(menu_row){"):]
        m = re.match(r'\(menu_row\)\{\s*(?:T\((S_\w+)\)|"([^"]+)")', first)
        if row == "PM_XFER":
            names[row] = set(xfer)
        elif m:
            names.setdefault(row, set()).add(text[m[1]] if m[1] else m[2])
        elif row in NAMED:
            names[row] = {NAMED[row]}
    tab_text = dict(re.findall(r"case (PT_\w+):\s*return T\((S_\w+)\);", src))
    body = src[src.index("pm_tab sys_menu_tab_of("):]
    body = body[:body.index("\n}")]
    tabs, waiting = {}, []
    for case, ret in re.findall(r"case (PM_\w+):|return (PT_\w+);", body):
        if case:
            waiting.append(case)
        elif ret in tab_text:
            rows = tabs.setdefault(text[tab_text[ret]], set())
            for r in waiting:
                if r not in names:
                    sys.exit(f"check-menu-paths: src/sys_menu.c's {r} has no name this check can read")
                rows |= names[r]
            waiting = []
    if len(tabs) != len(tab_text) or not all(tabs.values()):
        sys.exit("check-menu-paths: MENU's tabs in src/sys_menu.c are not read whole")
    other = set()
    for f in sorted((ROOT / "src").glob("*.c")):
        for s, lit in re.findall(r'\(menu_row\)\{\s*(?:T\((S_\w+)\)|"([^"]+)")', f.read_text(encoding="utf-8")):
            other.add(text.get(s, "") if s else lit)
    # A game's own menu: its tabs, and its rows by their ids (a table of them)
    game = (ROOT / "src/game_menu.c").read_text(encoding="utf-8")
    table = re.search(r"\{\s*S_GAMEMENU_CONTINUE,[^}]*\}", game)
    if not table:
        sys.exit("check-menu-paths: src/game_menu.c's rows are not read")
    other |= {text[s] for s in re.findall(r"S_\w+", table[0])}
    other |= {text[s] for s in text if s.startswith("S_GAMEMENU_TAB_")}
    return tabs, other - {""}


def starts(said, names):
    """Whether `said` is one of `names`, or goes on after one as a sentence does"""
    return any(said == n or (said.startswith(n) and not (said[len(n)].isalnum() or said[len(n)] == "-")) for n in names)


def wrong(path, tabs, other, words):
    """What is not there in ["System", "About ZyperOS", ...], or None"""
    first, rest = path[0], path[1:]
    rows = set().union(*tabs.values())
    if starts(first, tabs) and rest:
        tab = max((t for t in tabs if starts(first, [t])), key=len)
        if not starts(rest[0], tabs[tab] | (other if tab in GAME else set())):
            home = [t for t in tabs if starts(rest[0], tabs[t])]
            return f'MENU\'s {tab} tab has no row "{rest[0]}"' + (f": it is in {home[0]}" if home else "")
        rest = rest[1:]
    elif not starts(first, set(tabs) | rows | other):
        return f'MENU has no tab or row "{first}"'
    for name in rest:
        if not starts(name, words):
            return f'no text of the handheld is "{name}"'
    return None


# Tabs a game's own menu has under the same name
GAME = {"Display"}


def paths(text):
    """(line, [names]) of each MENU > ... in a page"""
    text = html.unescape(text) if "&gt;" in text else text
    for m in re.finditer(r"\bMENU\s*>\s*", text):
        end = END.search(text, m.end())
        said = re.sub(r"\s+(?:>\s+(?=\S))?", lambda s: " > " if ">" in s[0] else " ", text[m.end():end.start() if end else None])
        names = [re.sub(r"\s+", " ", p).strip() for p in said.split(" > ")]
        if names[0] and names[0][0] not in "%$":   # a name the text is given
            yield text.count("\n", 0, m.start()) + 1, [n for n in names if n]


RELEASED = ["site/*.html", "README.md", "SECURITY.md", "SUPPORT.md", "portal/src/*.js", "discord/*.py", "discord/*.js"]


def files(released):
    where = ["docs/*.md", "sdk/docs/*.md"] + (RELEASED if released else [])
    out = subprocess.run(["git", "-C", str(ROOT), "ls-files", "--"] + where, capture_output=True, text=True, check=True).stdout
    for f in out.splitlines():
        if not re.match(r"docs/releases/|docs/feature-matrix\.md|site/blog/zyperos-\d", f):
            yield f


def known(tabs, other, words):
    """The check on paths it must refuse and must take, before it judges a page"""
    for page, right in (("**MENU > System > About ZyperOS** shows it", True), ("MENU > Downloads, then A", True),
                        ("<b>MENU &gt; Display\n&gt; Night Mode</b>", True), ("**MENU > Disc** changes it", True),
                        ("**MENU > About > Report a Bug**", False), ("MENU > Connections > Developer Mode.", False),
                        ("MENU > System > Storage > Nowhere", False), ("MENU > Nowhere", False)):
        got = [wrong(p, tabs, other, words) for _, p in paths(page)]
        if len(got) != 1 or (got[0] is None) != right:
            sys.exit(f"check-menu-paths: {page!r} should be {'right' if right else 'wrong'}, it said {got}")


def main():
    text = strings()
    tabs, other = menu(text)
    words = set(text.values()) | other | BRANDS
    known(tabs, other, words)
    n, bad = 0, 0
    pages = [(f, (ROOT / f).read_text(encoding="utf-8")) for f in files("--released" in sys.argv)]
    pages += [("res/strings " + k, v) for k, v in text.items() if "MENU" in v]
    for f, body in pages:
        for line, path in paths(body):
            n += 1
            if why := wrong(path, tabs, other, words):
                bad += 1
                print(f"  FAIL {f}:{line}: MENU > {' > '.join(path)[:90]}: {why}")
    if n < 50:
        sys.exit(f"check-menu-paths: only {n} paths found in the pages, so this looked at nothing")
    if bad:
        sys.exit(f"check-menu-paths: {bad} of {n} paths are not in the menu")
    print(f"check-menu-paths: {n} paths, each one in the menu")


if __name__ == "__main__":
    main()
