#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-desk-fonts: desk mode's own words (the note at the window's foot, the
keys' names, src/device/deskface.c) open their faces as the launcher's are
opened, one thread in SDL_ttf's library at a time (src/ui.h, ui_face_open).

The first note comes with the first frame, as the cards' workers open faces of
their own. Two threads that open and close faces at once can crash the library,
each with faces of its own. That is the likely cause, not a proven one, of a
launcher in desk mode, which every walk is, that crashed in the library three
times in 138 checks on a Mac (2026-12-31).

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window on the README's media card, with tools/fontcalls.c loaded into it, in
five starts: no call meets another thread's, no face is closed once the library
has ended, and the library is let go as often as it was taken. The keys' names
are put on and the zoom is changed on the way, which opens the other sizes.

    python3 tools/desk-fonts-check.py [--binary FILE]
"""
import argparse
import importlib.machinery
import importlib.util
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import scratch  # noqa: E402

STARTS = 5
PRELOAD = 'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD'
fails = []


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)
    return ok


def shim(tmp):
    """tools/fontcalls.c, built for this machine"""
    so = tmp / 'fontcalls.so'
    libs = subprocess.run(['pkg-config', '--libs', 'SDL2_ttf'], check=True, capture_output=True, text=True).stdout.split()
    subprocess.run([os.environ.get('CC', 'cc'), '-std=gnu11', '-O1', '-Wall', '-Wextra', '-shared', '-fPIC', '-o', str(so),
                    str(ROOT / 'tools/fontcalls.c'), *libs, '-ldl', '-lpthread'], check=True)
    return so


def start(n, binary, desk, rs, tmp, so):
    """One start: the home, the keys' names on, another zoom, the end"""
    card = tmp / f'card-{n}'
    rs.media_card(card)
    desk.card_sounds(card)
    env = desk.card_env(card, None)
    sock = Path(tempfile.gettempdir()) / f'zy-fonts-{os.getpid()}-{n}.sock'
    said, log, change = tmp / f'calls-{n}.txt', tmp / f'{n}.log', tmp / f'change-{n}'
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(card), ZYPEROS_CTL_DIR=str(tmp / f'ctl-{n}'), ZYPEROS_DESK_DISPLAY_CHANGE=str(change),
               ZYPEROS_DIATOM_SOCKET=str(tmp / f'd-{n}.sock'), ZYPEROS_DIATOM_PIDFILE=str(tmp / f'd-{n}.pid'))
    env.pop('ZYPEROS_HEADLESS', None)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    env.update({PRELOAD: str(so), 'FONTCALLS_OUT': str(said)})
    with log.open('w') as out:
        p = subprocess.Popen([str(binary), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        try:
            w = dw.Walk(sock, p, log)
            up = w.up() and w.at('systems')
            if up:
                for line in ('hints on', 'zoom 1.7', 'zoom 0.9'):
                    dw.ask(sock, line)
                    dw.ask(sock, 'wait-frames 2', dw.CEILING)
                change.touch()
            ended = up and dw.until(lambda: p.poll() is not None)
        finally:
            if p.poll() is None:
                p.kill()
            p.wait()
            sock.unlink(missing_ok=True)
    lines = said.read_text().splitlines() if said.exists() else []
    seen = re.search(r'^opened first=(\d+) other=(\d+) holds=(-?\d+)$', '\n'.join(lines), re.M)
    if not (check(bool(ended) and p.returncode == 0, f'start {n}: the home, and its end ({p.returncode})') and
            check(seen is not None and int(seen[1]) > 0 and int(seen[2]) > 0,
                  f'start {n}: faces opened by the thread that draws and by the workers ({seen and seen[0]})')):
        print('    ' + '\n    '.join(log.read_text(errors='replace').splitlines()[-12:]))
        return
    bad = [l for l in lines if not l.startswith('opened ')]
    check(not bad, f'start {n}: one thread in the library at a time, and none after its end'
          + ''.join(f'\n         {l}' for l in bad[:6]))
    check(int(seen[3]) == 0, f'start {n}: the library let go as often as it was taken ({seen[3]} left)')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    binary = Path(ap.parse_args().binary).resolve()
    if not binary.is_file():
        print(f'check-desk-fonts: {binary} missing (make native)')
        return 1
    desk, rs = module('desk', ROOT / 'tools/desk'), module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(scratch.folder('zyperos-deskfonts-'))
    so = shim(tmp)
    for n in range(1, STARTS + 1):
        start(n, binary, desk, rs, tmp, so)
    if fails:
        print(f'check-desk-fonts: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: desk mode opens its faces as the launcher does, one thread at a time')
    return 0


if __name__ == '__main__':
    sys.exit(main())
