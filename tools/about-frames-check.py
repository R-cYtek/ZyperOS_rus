#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""About makes no text again while it stands still: on each of its pages, and
on the Thanks page at its top and walked down, the font measures
and renders next to nothing over 160 frames (`state`'s text_work,
src/ui.h), and nothing at all in most of them. About reads its values again
every two seconds, so a computer that draws those frames slowly sees more
readings and no fault: the 40 texts are for eight seconds of them, and every
one of the 160 is looked at however long they take. Auto Off is off here: a
page stands with no key for as long as its frames take, over its two minutes
on GitHub's runner, and the handheld was turned off under the check (run
52892702551, 2026-12-31). Each page says how many
texts it made as it came too, and none is a red: then nothing was counted. A page whose every row was drawn, those outside its window too,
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
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import scratch  # noqa: E402

BINARY = Path(sys.argv[2]).resolve() if sys.argv[1:2] == ['--binary'] else ROOT / 'build-native/zyperos'
FRAMES = 160      # more than the two seconds after which About reads its values again
STEP = 2          # of them between two looks. One wait for them all has one ceiling, and GitHub's
                  # runner draws under five a second of the page with the photo (2026-12-29)
MOST = 40         # a minute's turn, a battery's step, the values read again
SPAN = 8.0        # in as many seconds: 160 frames take three on a computer that keeps up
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
    for kv in ('tour.done=1', 'autooff=0'):
        subprocess.run([str(BINARY), '--set', kv], env=env, check=True, stdout=subprocess.DEVNULL)
    with open(tmp / 'log', 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
    w = dw.Walk(sock, p, tmp / 'log')

    def work():
        # Not w.state(), which gives a launcher ten seconds to answer: it does
        # between two frames, and a slow computer can take longer for one
        return dw.ask(sock, 'state', dw.CEILING)['text_work']

    def shown():
        return dw.ask(sock, 'stats', dw.CEILING)['frames']

    def still(what, before):
        """The page came after a key pressed when text_work was before"""
        for _ in range(0, 20, STEP):
            dw.ask(sock, f'wait-frames {STEP}', dw.CEILING)
        looks, first = [(time.monotonic(), work())], shown()
        for _ in range(0, FRAMES, STEP):
            dw.ask(sock, f'wait-frames {STEP}', dw.CEILING)
            looks.append((time.monotonic(), work()))
        frames, came = shown() - first, looks[0][1] - before
        made = [b[1] - a[1] for a, b in zip(looks, looks[1:])]
        most = max(max(n for t, n in looks if t <= t0 + SPAN) - n0 for t0, n0 in looks)
        none, took = made.count(0), looks[-1][0] - looks[0][0]
        check(came > 0 and frames >= FRAMES and most <= MOST and none * 2 > len(made),
              f'{what}: {came} texts made as it came, then {sum(made)} in {frames} frames that stand still ({took:.0f} s, '
              f'at most {most} in {SPAN:.0f} s), and none in {none} of {len(made)} looks')

    try:
        if not check(w.up('systems') and w.leaves('menu') and w.tab('System') and
                     w.to('down', 'About ZyperOS', 'System', most=30), 'MENU, System, on About ZyperOS'):
            return 1
        before = work()
        w.press('a')
        if not check(dw.until(lambda: any('Awake' in s for s in w.drawn())), 'A opens it'):
            return 1
        for page in PAGES:
            still(page, before)
            before = work()
            if page == 'the thanks':
                for _ in range(12):
                    w.press('down')
                still('the thanks, walked down', before)
                before = work()
            # R1 turns the page as Right does (DESIGN.md 11.3)
            w.press('right' if page == 'the system' else 'r1')
    except (OSError, ValueError, KeyError) as e:
        # No answer, or an empty one: the launcher has ended, or is about to
        try:
            p.wait(timeout=5)
        except subprocess.TimeoutExpired:
            pass
        last = [s for s in w.text().splitlines() if s and not s.startswith(('fit: ', 'ALSA '))][-4:]
        check(False, f'the launcher answers ({type(e).__name__}: {e}; its end: {p.poll()}; its last words: {last})')
    finally:
        if p.poll() is None:
            p.kill()
        p.wait()
        sock.unlink(missing_ok=True)
    print(f'check-about-frames: {"ok" if not fails else f"{len(fails)} FAIL"}')
    return bool(fails)


if __name__ == '__main__':
    sys.exit(main())
