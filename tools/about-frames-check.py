#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""About makes no text again while it stands still: on each of its pages, and
on the Thanks page at its top and walked down, the font measures
and renders next to nothing over 160 frames (`state`'s text_work,
src/ui.h). A page whose every row was drawn, those outside its window too,
had more texts than ui.c keeps, and made all of them again in each frame.

The real launcher in desk mode's dummy window as the Pixel 2, on
readme-shots' demo card. Every wait is for an event (tools/deskwalk.py).

    python3 tools/about-frames-check.py       (make check-about-frames, after make native)
    python3 tools/about-frames-check.py --binary PATH    another launcher's
"""
import importlib.machinery
import importlib.util
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import scratch  # noqa: E402

BINARY = Path(sys.argv[2]).resolve() if sys.argv[1:2] == ['--binary'] else ROOT / 'build-native/zyperos'
FRAMES = 160      # more than the two seconds after which About reads its values again
MOST = 40         # a minute's turn, a battery's step, the values read again
PAGES = ('the system', 'its details', 'the name', 'the thanks', 'the Discord', 'the tip')
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what, flush=True)
    if not ok:
        fails.append(what)
    return ok


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    m = importlib.util.module_from_spec(spec)
    loader.exec_module(m)
    return m


def main():
    if not BINARY.is_file():
        print(f'check-about-frames: {BINARY} missing (make native)')
        return 1
    desk, rs = module('desk', ROOT / 'tools/desk'), module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(scratch.folder('zyaf-'))
    rs.demo_card(tmp / 'card', None, {'artwork': {}})
    (tmp / 'flags').mkdir()
    sock = Path(tempfile.gettempdir()) / f'zyaf-{os.getpid()}.sock'
    env = desk.card_env(tmp / 'card', None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CTL_DIR=str(tmp / 'ctl'))
    env.pop('ZYPEROS_HEADLESS', None)
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    with open(tmp / 'log', 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
    w = dw.Walk(sock, p, tmp / 'log')

    def still(what):
        dw.ask(sock, 'wait-frames 20', dw.CEILING)
        was = w.state().get('text_work')
        dw.ask(sock, f'wait-frames {FRAMES}', dw.CEILING)
        made = w.state().get('text_work', 0) - (was or 0)
        check(was is not None and made <= MOST, f'{what}: {made} texts made in {FRAMES} frames that stand still')

    try:
        if not check(w.up('systems') and w.leaves('menu') and w.tab('System') and
                     w.to('down', 'About ZyperOS', 'System', most=30), 'MENU, System, on About ZyperOS'):
            return 1
        w.press('a')
        if not check(dw.until(lambda: any('Awake' in s for s in w.drawn())), 'A opens it'):
            return 1
        for page in PAGES:
            still(page)
            if page == 'the thanks':
                for _ in range(12):
                    w.press('down')
                still('the thanks, walked down')
            # R1 turns the page as Right does (DESIGN.md 11.3)
            w.press('right' if page == 'the system' else 'r1')
    finally:
        if p.poll() is None:
            p.kill()
        p.wait()
        sock.unlink(missing_ok=True)
    print(f'check-about-frames: {"ok" if not fails else f"{len(fails)} FAIL"}')
    return bool(fails)


if __name__ == '__main__':
    sys.exit(main())
