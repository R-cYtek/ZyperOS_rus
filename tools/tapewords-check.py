#!/usr/bin/env python3
"""The words over a game on a rewind's tape, in every language (make
check-tapewords): the launcher writes each language's file, and Diatom's side
reads them, all lines there and none too long (diatom/test/tapewords_test.c)."""
import argparse
import importlib.util
import os
import pathlib
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("rs", ROOT / "tools" / "readme-shots.py")
R = importlib.util.module_from_spec(spec)
spec.loader.exec_module(R)
# English has no file. Exercise the recorder bitmap separately.
def translations():
    text = (ROOT / "res/strings/tape.txt").read_text(encoding="utf-8")
    lines = text.split("[tape.skips]", 1)[1].split("[", 1)[0].splitlines()
    codes = [line.split("=", 1)[0].strip() for line in lines if "=" in line]
    assert "en" in codes
    return tuple(code for code in codes if code not in ("en", "note"))


LANGS = translations()


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--keep", help="keep a picture of every line there")
    keep = ap.parse_args().keep
    if keep:
        os.makedirs(keep, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        card = pathlib.Path(tmp) / "card"
        R.demo_card(card, None, {"artwork": {}})
        env = R.env_for(card)

        def write(code):
            out = f"{tmp}/{code}"
            r = subprocess.run([str(ROOT / "build-native/zyperos"), "--shot", f"{tmp}/{code}.bmp", "--lang", code,
                                "--tapewords", out], cwd=ROOT, env=env, capture_output=True, text=True)
            return out if r.returncode == 0 and os.path.exists(out) else f"{code}: {r.stderr[-300:]}"

        with ThreadPoolExecutor(4) as pool:
            files = list(pool.map(write, LANGS))
        bad = [f for f in files if not os.path.exists(f)]
        for b in bad:
            print("check-tapewords: not written,", b)
        if bad:
            return 1
        return subprocess.run([str(ROOT / "build-native/tapewords-test"), *(["--keep", keep] if keep else []), "--english", *files]).returncode


if __name__ == "__main__":
    sys.exit(main())
