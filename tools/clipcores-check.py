#!/usr/bin/env python3
"""A clip is made only in a core that plays one as the game was played, and
which do is measured on the core's own file (mk/clipcores-check.sh), written in
diatom/src/clipcores.h. So each row there must be of the file that ships: its
sum is the one a build or a download script pins. A core whose pin moved is
another core until it is measured again, and Diatom would say NO CLIP / IN THIS
GAME in it, which nobody asked for. And each core of a system whose games
rewind from the start (config/systems.cfg) has a row, whichever it says.

    python3 tools/clipcores-check.py            (make check-clipcores)
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main():
    text = (ROOT / "diatom/src/clipcores.h").read_text()
    rows = re.findall(r'^\t\{ "(\w+)",\s+"([0-9a-f]{64})",\s+(true|false)\s+\},', text, re.M)
    bad = [f"a row is not of its form: {l.strip()}" for l in text.splitlines()
           if l.startswith("\t{ ") and not re.match(r'\t\{ "\w+",\s+"[0-9a-f]{64}",\s+(true|false)\s+\},', l)]
    names = [r[0] for r in rows]
    bad += [f"{n}: two rows" for n in sorted(set(names)) if names.count(n) > 1]

    # Every sum a script of mk/ holds, and which core it is of: the script's
    # own name or the line says it
    pins = [(p.name, l) for p in [ROOT / "mk/fetch-vendor.sh", *sorted((ROOT / "mk").glob("build-*.sh"))]
            for l in p.read_text().splitlines() if re.search(r"[0-9a-f]{64}", l)]
    for name, have, _ in rows:
        if not any(have in l for _, l in pins):
            bad.append(f"{name}: its file is another one now. Measure it (sh mk/clipcores-check.sh) and write its new row")

    cfg = [l.split("|") for l in (ROOT / "config/systems.cfg").read_text().splitlines() if "|" in l and l[0] != "#"]
    on = {r[1] for r in cfg if r[0] == "rewind" and r[2] == "on"}
    for r in cfg:
        if r[0] == "sys" and r[4] in on:
            bad += [f"{c}: {r[1]}'s games rewind, and it has no row" for c in r[3].split(",") if c not in names]

    for b in dict.fromkeys(bad):
        print("  FAIL", b)
    if bad or not rows:
        sys.exit(f"check-clipcores: {len(bad) or 'no rows, a'} wrong in diatom/src/clipcores.h")
    none = [n for n, _, plays in rows if plays == "false"]
    print(f"check-clipcores: {len(rows)} cores measured on the files that ship, {len(none)} with no clips" + (f" ({', '.join(none)})" if none else ""))


if __name__ == "__main__":
    main()
