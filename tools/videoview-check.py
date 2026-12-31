#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-videoview: the Video view (src/videoview.h, DESIGN.md 11.57) as a
player meets it, in desk mode (src/device/desk.h) in SDL's dummy window,
over its control socket: a shelf of eight games, MENU > View > Video, its
snap playing (`--snap 1`, the test picture).

The snap playing holds the screensaver (DESIGN.md 11.37): past its delay
with nothing pressed, Right still steps to the next game. The screensaver
took the screen over the view with videos of its own, and ate the press
that ended it (2026-11-19, on the 1.1.0 test build: on full-screen video
every key only brought the collapsed bar up). The covers' glide is
check-games' (vv_draw's frames), the snap held under a page check-snapshelf's.

build-native/zyperos must be built (make native)."""
import json
import os
import shutil
import socket
import sqlite3
from contextlib import closing
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
GAMES = ['Alpha', 'Bravo', 'Charlie', 'Delta', 'Echo', 'Foxtrot', 'Golf', 'Hotel']
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def ask(sock, line, timeout=30):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(str(sock))
    s.sendall((line + '\n').encode())
    out = b''
    while True:
        b = s.recv(4096)
        if not b:
            break
        out += b
    return json.loads(out.decode() or '{}')


def press_once(sock, key):
    """One press and no repeat, however slowly the launcher draws: desk
    mode's own tap (src/device/desk.c), down at once and let go by a timer's
    event 40 ms on. The let-go is read at a poll after the one that read the
    press, so the pass that read it sees the key down; and it comes long
    before the repeat's 300 ms (src/keyrepeat.h), so no pass sees it held
    that long. A press held instead for two drawn frames repeated on a slow
    runner (2026-11-21, CI: a tap of Down two groups on, Right three games)"""
    ask(sock, f'tap {key} 40')


def until(get, ok, secs=30.0):
    """get() again until ok(it) holds or `secs` pass (a busy computer draws
    late); the last one got. It ends as soon as ok holds, so the ceiling is
    only how long a loaded machine may take (2026-11-24: 3 s to 10 s were
    guesses at one, under make check's parallel run)"""
    end = time.time() + secs
    got = get()
    while not ok(got) and time.time() < end:
        time.sleep(0.1)
        got = get()
    return got


VIDEO = (8, 144, 185)


def run(tmp, name, snaps, saver, extra, view='video', enabled=True):
    base = tmp / name
    for d in ('ZyperOS', 'Roms', 'userdata', 'shared', 'web'):
        (base / d).mkdir(parents=True)
    sfc = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
           if l.startswith('sys|') and l.split('|')[4] == 'SFC']
    (base / 'ZyperOS/systems.cfg').write_text(sfc[0] + '\n')
    (base / 'ZyperOS/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    folder = base / 'Roms' / sfc[0].split('|')[2]
    (folder / '.media').mkdir(parents=True)
    games = GAMES if view == 'video' else [f'Clip {i:02d}' for i in range(42)]
    for g in games:
        (folder / f'{g}.sfc').touch()
        if snaps and (view == 'video' or g == games[35]):
            (folder / '.media' / f'{g}.mp4').write_bytes(b'\0' * 64)
    env = dict(os.environ, ZYPEROS_ROOT=str(base / 'ZyperOS'), ZYPEROS_CARD=str(base),
               ZYPEROS_ROMS=str(base / 'Roms'), ZYPEROS_USERDATA=str(base / 'userdata'),
               ZYPEROS_SHARED=str(base / 'shared'), ZYPEROS_WEB=str(base / 'web'),
               ZYPEROS_FONT=str(ROOT / 'design/fonts/menu.ttf'))
    if view == 'grid':
        Image.new('RGB', (320, 240), VIDEO).save(base / 'clip.png')
        env['ZYPEROS_SHOT_VIDEO'] = str(base / 'clip.png')
    env['ZYPEROS_MP4_SOCKET'] = str(base / 'player.sock')
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    with closing(sqlite3.connect(base / 'userdata/zyperos.db')) as db, db:
        db.execute("insert or replace into settings(key,value) values('view.SFC',?)", (view,))
        db.execute("insert or replace into settings(key,value) values('saver',?)", (str(saver),))
        if not enabled:
            db.execute("insert or replace into settings(key,value) values('snaps.play','0')")
    (base / 'ZyperOS/.last').write_text('SFC\n' + ('Alpha' if view == 'video' else games[35]) + '.sfc\n\n')
    sock = Path(tempfile.gettempdir()) / f'zyperos-vvcheck-{os.getpid()}-{name}.sock'
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(tmp / f'{name}-flags'),
               ZYPEROS_CTL_DIR=str(tmp / f'{name}-ctl'))
    (tmp / f'{name}-flags').mkdir()
    env.pop('ZYPEROS_HEADLESS', None)
    log = open(tmp / f'{name}.log', 'w')
    p = subprocess.Popen([str(BINARY), '--device', 'brick' if view == 'video' else 'pixel2', *extra], env=env, stdout=log,
                         stderr=subprocess.STDOUT)
    try:
        end = time.time() + 30
        while time.time() < end and not sock.exists() and p.poll() is None:
            time.sleep(0.05)
        check(sock.exists(), f'{name}: the control socket is up')
        if not sock.exists():
            print((tmp / f'{name}.log').read_text()[-2000:])
            return None
        time.sleep(0.5)
        # A on the first system: its shelf, looked for as late as a slow
        # runner draws it (once: a second A would be on the shelf's game)
        press_once(sock, 'a')
        until(lambda: ask(sock, 'state').get('screen'), lambda s: s == 'games')
        return sock, p, log, tmp / f'{name}.log'
    except Exception:
        p.kill()
        raise


def stop(sock, p, log):
    try:
        ask(sock, 'quit')
        p.wait(timeout=10)
    except Exception:
        pass
    if p.poll() is None:
        p.kill()
        p.wait()
    log.close()
    if sock.exists():
        sock.unlink()


def saver(tmp):
    got = run(tmp, 'saver', True, 3, ['--snap', '1'])
    if not got:
        return
    sock, p, log, logfile = got
    try:
        time.sleep(6.0)                   # twice the screensaver's delay, nothing pressed
        c0 = ask(sock, 'state')['cursor']
        press_once(sock, 'right')
        c1 = until(lambda: ask(sock, 'state')['cursor'], lambda c: c != c0)
        started = 'saver: starts' in logfile.read_text()
        check(not started and c1 == (c0 + 1) % len(GAMES),
              f'the snap playing holds the screensaver: Right steps on past its delay '
              f'(cursor {c0} -> {c1}; the screensaver {"started" if started else "did not start"})')
    finally:
        stop(sock, p, log)


def grid(tmp, name, extra, enabled=True):
    # A high cursor is a game number, never a bit in the demo's choice mask.
    got = run(tmp, name, True, 0, extra, view='grid', enabled=enabled)
    if not got:
        return
    sock, p, log, logfile = got
    try:
        def full():
            path = tmp / 'grid.png'
            assert ask(sock, 'shot ' + str(path))['ok']
            with Image.open(path) as picture:
                w, h = picture.size
                return all(picture.getpixel((w // 2, y))[:3] == VIDEO for y in (4, h // 2, h - 5))

        state = ask(sock, 'state')
        check(state['screen'] == 'games' and state['cursor'] == 35, 'Grid focuses game 35')
        check(not full(), 'the focused cover stays on the grid at first')
        if not enabled or not extra:
            check(not until(full, bool, 2.6), f'{name}: no video without an enabled, decoded frame')
            press_once(sock, 'b')
            check(until(lambda: ask(sock, 'state')['screen'], lambda s: s != 'games', 3) == 'systems',
                  f'{name}: B leaves the grid')
            return
        check(until(full, bool, 6), 'the focused preview fills the screen over the heading and keys')
        press_once(sock, 'b')
        until(full, lambda up: not up, 2)
        time.sleep(2.5)  # past another hold and open
        st = ask(sock, 'state')
        check(st['screen'] == 'games' and st['cursor'] == 35 and not full(),
              'B puts the preview away until the focus moves')
        if st['screen'] != 'games':
            return
        for turn in ('menu', 'still'):
            press_once(sock, 'right')
            check(until(lambda: ask(sock, 'state')['cursor'], lambda i: i == 36, 3) == 36,
                  'Right selects a game without a preview')
            check(not until(full, bool, 2.6), 'no clip or stale picture on a still')
            press_once(sock, 'left')
            check(until(full, bool, 6), 'movement arms the preview again')
            if turn == 'menu':
                press_once(sock, 'menu')
                screen = until(lambda: ask(sock, 'state')['screen'], lambda s: s != 'games', 3)
                check(screen != 'games' and not full(), 'MENU takes the screen from the preview')
                press_once(sock, 'b')
                check(until(lambda: ask(sock, 'state')['screen'], lambda s: s == 'games', 3) == 'games'
                      and not full(), 'the menu returns to the grid')
        press_once(sock, 'right')
        check(until(lambda: ask(sock, 'state')['cursor'], lambda i: i == 36, 3) == 36 and not full(),
              'Right from the full preview moves to the still immediately')
    finally:
        stop(sock, p, log)


def main():
    if not BINARY.is_file():
        print('check-videoview: build-native/zyperos missing (make native)')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-vvcheck-'))
    try:
        grid(tmp, 'grid', ['--snap', '1'])
        grid(tmp, 'off', ['--snap', '1'], enabled=False)
        grid(tmp, 'no-frame', [])
        saver(tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(f'videoview: {"all passed" if not fails else f"{len(fails)} failed"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
