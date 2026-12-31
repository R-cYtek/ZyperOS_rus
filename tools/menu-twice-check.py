#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-menu-twice: MENU pressed twice is Quick Settings, however quickly the
second press follows the first, and a third closes both (DESIGN.md 11.4).

The real launcher in desk mode's dummy window as the Pixel 2, on the demo card
with music. MENU is the computer's own key here (desk's `key`), in the queue as
it comes and gone with a flush: a screen that empties the queue as it opens
loses the press made while it was on its way, which is what this is for. A
command's `press` is never thrown away and would show nothing.

  - On the home: MENU, let go, and MENU again 3 to 70 ms later: Quick Settings
    over the menu each time; MENU once more: the home.
  - With the menu up: MENU, and MENU again as quickly: the sheet and gone.
  - The same in MP4, over its Library.

And without a screen (tools/padq-check.c), the kernel's queue as the menu over
a game reads it. Every wait but the gap between two presses is for an event.

    python3 tools/menu-twice-check.py        (make check-menu-twice, after make native)
"""
import argparse
import importlib.machinery
import importlib.util
import os
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import scratch  # noqa: E402

GAPS = (3, 8, 15, 25, 40, 70)       # ms between a let-go and the next press
DOWN = 0.030                        # a quick finger's press


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    m = importlib.util.module_from_spec(spec)
    loader.exec_module(m)
    return m


sw = module('selectwalk', ROOT / 'tools/select-walk-check.py')
check = sw.check


def key(w, name='menu'):
    dw.ask(w.sock, f'key down {name}')
    time.sleep(DOWN)
    dw.ask(w.sock, f'key up {name}')


def twice(w, gap):
    key(w)
    time.sleep(gap / 1000)
    key(w)


def settled(w, screen, secs=5):
    """`screen` in front, and still there a moment later"""
    return dw.until(lambda: w.at(screen), secs) and not dw.until(lambda: not w.at(screen), 0.3)


def walk(w, home, name):
    lost, stay = [], []
    for gap in GAPS:
        twice(w, gap)
        if not settled(w, dw.SHEET, 2):
            lost.append(f'{gap} ms: "{w.state().get("screen")}"')
            w.step('b', home)
            continue
        key(w)
        if not settled(w, home):
            stay.append(f'{gap} ms: "{w.state().get("screen")}"')
            break
    check(not lost, f'{name}: MENU twice, {GAPS[0]} to {GAPS[-1]} ms apart, is Quick Settings' +
          (f' (not at {"; ".join(lost)})' if lost else ''))
    check(not stay, f'{name}: MENU once more is back' + (f' ({stay[0]})' if stay else ''))
    lost = []
    for gap in GAPS:
        key(w)
        if not dw.until(lambda: not w.at(home) and w.state().get('screen')):
            lost.append(f'{gap} ms: no menu')
            break
        time.sleep(0.4)         # the menu has arrived and is at rest
        twice(w, gap)
        if not settled(w, home, 2):
            lost.append(f'{gap} ms: "{w.state().get("screen")}"')
            if w.at(dw.SHEET):
                w.press('b')
                dw.until(lambda: not w.at(dw.SHEET))
            w.step('b', home)
    check(not lost, f'{name}: from its menu, MENU twice is the sheet and gone' +
          (f' (not at {"; ".join(lost)})' if lost else ''))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-menu-twice: {binary} missing (make native)')
        return 1
    os.environ['SDL_RENDER_DRIVER'] = 'software'
    c = sw.Checks(binary, Path(scratch.folder('zymt-')))
    with sw.Run(c, 'twice') as r:
        w = r.w
        if check(w.up('systems'), 'the home is up'):
            walk(w, 'systems', 'the home')
            if check(w.mp4(sw.LIBRARY), 'MP4 is up'):
                walk(w, sw.LIBRARY, 'MP4')
    print('check-menu-twice: ' + (f'{len(sw.fails)} FAILED' if sw.fails else 'ok'))
    return 1 if sw.fails else 0


if __name__ == '__main__':
    end = main()
    sys.exit(end)
