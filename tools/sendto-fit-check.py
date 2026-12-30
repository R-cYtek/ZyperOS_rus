#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Send To keeps its size and its key hints on the screen, however many
handhelds are near (src/share_screen.c, DESIGN.md 11.101).

    python3 tools/sendto-fit-check.py          (make check-sendto-fit)

The host launcher, as each handheld, lays the list out with 1, 3, 4, 8 and 12
near (the most it lists), with games, a port and an app's files, in every
language, the cursor walked down, round and back up (--sendto-fit). At every
place the handheld under the cursor and every row under the list are to be
seen whole: the list scrolls in its own room."""
import importlib.util
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("readme_shots", ROOT / "tools" / "readme-shots.py")
R = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(R)
sys.path.insert(0, str(ROOT / "tools"))
from handhelds import ids  # noqa: E402
import i18n  # noqa: E402

LINE = re.compile(r"sendto-fit: (\S+) (\S+) n=(\d+) places=\d+ lost=(\d+) foot=(\d+)")
NEAR, WHAT = (1, 3, 4, 8, 12), ("games", "port", "app")


def main():
    if subprocess.call(["pkg-config", "--exists", "sdl2", "SDL2_image", "SDL2_ttf"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0:
        print("skipped: no SDL2 here to build the launcher with")
        return 0
    binary = ROOT / "build-native" / "zyperos"
    if not binary.is_file():
        print("FAIL no build-native/zyperos: make native first")
        return 1
    want = {(lang, what, n) for lang in i18n.CODES for what in WHAT for n in NEAR}
    fails = []
    with tempfile.TemporaryDirectory() as tmp:
        card = Path(tmp) / "card"
        R.demo_card(card, None, {"artwork": {}})
        (card / "ZyperOS/.last").write_text("PS1\n" + R.FOCUS + ".chd\n")
        for device in ids():
            r = subprocess.run([str(binary), "--shot", str(Path(tmp) / "s.png"), "--screen", "systems",
                                "--status", "10:08 24h wifi=off batt=82", "--device", device, "--sendto-fit"],
                               cwd=ROOT, env=R.env_for(card), text=True, errors="replace",
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=600)
            laid = {}
            for lang, what, n, lost, foot in LINE.findall(r.stdout):
                laid[(lang, what, int(n))] = (int(lost), int(foot))
            if r.returncode or set(laid) != want:
                fails.append("%s: exit %d, %d of %d lists laid out: %s"
                             % (device, r.returncode, len(laid), len(want), r.stdout[-400:]))
                continue
            bad = {k: v for k, v in laid.items() if v != (0, 0)}
            if bad:
                fails.append("%s: %d of %d lists with a row off the screen (%s); %s"
                             % (device, len(bad), len(want),
                                ", ".join("%s with %d" % (w, min(n for _, x, n in bad if x == w))
                                          for w in WHAT if any(x == w for _, x, _ in bad)),
                                "the first: %s %s n=%d, at %d places the cursor's row, at %d a row under the list"
                                % (min(bad) + bad[min(bad)])))
            else:
                print("  %s: %d lists whole" % (device, len(laid)))
    for f in fails:
        print("FAIL " + f)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
