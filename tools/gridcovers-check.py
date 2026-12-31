#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-gridcovers: a games shelf's Grid never shows an empty cover once its
shelf is in hand (src/gridcovers.h, DESIGN.md 11.47), in desk mode
(src/device/desk.h) in SDL's dummy window, over its control socket.

A shelf of games with a cover each, and the art workers held to 60 ms a
picture (ZYPEROS_DESK_DECODE_MS), four times what the GKD Pixel 2 takes: a
cover asked for as its row comes is late by far, so only one that was in
hand before the press is there. Opened from the home at rest, and once the
shelf rests with Down held, a turn back, pages down and up and Up held again,
it shows no empty cell, at the smallest size and at the one it opens at. Then
a shelf of more covers than they may hold: what they hold stays under the
bound.

    tools/gridcovers-check.py [BINARY]

build-native/zyperos must be built (make native)."""
import json
import os
import socket
import sqlite3
import subprocess
import sys
import tempfile
import time
from contextlib import closing
from pathlib import Path

from PIL import Image, ImageDraw

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
BINARY = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT / 'build-native/zyperos'
ROOM = 32 << 20                # GRIDCOVERS_BYTES
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def ask(sock, line):
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
        s.settimeout(30)
        s.connect(str(sock))
        s.sendall((line + '\n').encode())
        out = b''
        while b := s.recv(4096):
            out += b
    return json.loads(out.decode() or '{}')


def until(get, ok, secs=60.0):
    end = time.time() + secs
    got = get()
    while not ok(got) and time.time() < end:
        time.sleep(0.05)
        got = get()
    return got


class shelf:
    """The launcher on a shelf of `n` games, their covers read `ms` apart"""

    def __init__(self, tmp, n, zoom, ms):
        base = self.base = Path(tmp) / f'z{zoom}'
        for d in ('ZyperOS', 'Roms', 'userdata', 'shared', 'web', 'flags', 'ctl'):
            (base / d).mkdir(parents=True)
        row = next(l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
                   if l.startswith('sys|') and l.split('|')[4] == 'SFC')
        (base / 'ZyperOS/systems.cfg').write_text(row + '\n')
        (base / 'ZyperOS/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
        media = base / 'Roms' / row.split('|')[2] / '.media'
        media.mkdir(parents=True)
        for k in range(6):
            im = Image.new('RGB', (357, 512), (40 + 30 * k, 90, 200 - 25 * k))
            ImageDraw.Draw(im).rectangle((40, 60, 317, 160 + 40 * k), fill=(230, 200 - 20 * k, 60))
            im.save(base / f'art{k}.png')
        for i in range(n):
            (media.parent / f'Game {i:04d}.sfc').touch()
            os.link(base / f'art{i % 6}.png', media / f'Game {i:04d}.png')
        # the shelf it opens on, its first game
        (base / 'ZyperOS/.last').write_text('SFC\nGame 0000.sfc\n\n')
        # a socket's path is short (104 on a Mac)
        self.sock = Path('/tmp') / f'zy-gridcovers-{os.getpid()}-{zoom}.sock'
        env = dict(os.environ, ZYPEROS_ROOT=str(base / 'ZyperOS'), ZYPEROS_CARD=str(base),
                   ZYPEROS_ROMS=str(base / 'Roms'), ZYPEROS_USERDATA=str(base / 'userdata'),
                   ZYPEROS_SHARED=str(base / 'shared'), ZYPEROS_WEB=str(base / 'web'),
                   ZYPEROS_FONT=str(ROOT / 'design/fonts/menu.ttf'), ZYPEROS_MP4_SOCKET=str(base / 'player'),
                   ZYPEROS_FLAG_DIR=str(base / 'flags'), ZYPEROS_CTL_DIR=str(base / 'ctl'),
                   ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_DESK_FRAME='0',
                   ZYPEROS_DESK_ZOOM='0.5', ZYPEROS_DESK_DECODE_MS=str(ms),
                   SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software')
        env.pop('ZYPEROS_HEADLESS', None)
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
        with closing(sqlite3.connect(base / 'userdata/zyperos.db')) as db, db:
            for k, v in (('view.SFC', 'grid'), ('saver', '0'), ('grid.zoom', str(zoom))):
                db.execute('insert or replace into settings(key, value) values(?, ?)', (k, v))
        self.log = open(base / 'log', 'w')
        self.p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=self.log,
                                  stderr=subprocess.STDOUT)

    def __enter__(self):
        until(self.sock.exists, bool)
        until(self.state, lambda s: s.get('screen') == 'systems')
        self.rest()
        self.tap('a')
        until(self.state, lambda s: s.get('screen') == 'games')
        return self

    def __exit__(self, *why):
        try:
            ask(self.sock, 'quit')
            self.p.wait(timeout=20)
        except (OSError, subprocess.TimeoutExpired, ValueError):
            self.p.kill()
            self.p.wait()
        self.log.close()
        self.sock.unlink(missing_ok=True)
        if why[0]:
            print((self.base / 'log').read_text()[-3000:])

    def state(self):
        try:
            return ask(self.sock, 'state')
        except (OSError, ValueError):
            return {}

    def grid(self):
        return ask(self.sock, 'stats')['grid']

    def tap(self, key):
        ask(self.sock, f'tap {key} 40')

    def rest(self):
        """At rest with no picture on its way, for three looks in a row"""
        calm = 0
        end = time.time() + 120
        while calm < 3 and time.time() < end:
            time.sleep(0.25)
            calm = calm + 1 if self.state().get('art') else 0

    def shown(self, what, do):
        a, at = self.grid(), self.state()['cursor']
        do()
        time.sleep(0.5)
        b = self.grid()
        cells, empty = b['cells'] - a['cells'], b['empty'] - a['empty']
        check(cells > 0 and not empty and self.state()['cursor'] != at,
              f'{what}: {empty} of {cells} cells drawn were empty')

    def held(self, key, secs):
        ask(self.sock, f'press {key}')
        time.sleep(secs)
        ask(self.sock, f'release {key}')


def pages(s, key, n):
    for _ in range(n):
        s.tap(key)
        time.sleep(0.2)


def main():
    with tempfile.TemporaryDirectory(prefix='zyperos-gridcovers-') as tmp:
        for zoom, n, name in ((3, 150, 'the smallest size'), (1, 90, 'the size it opens at')):
            print(f'gridcovers: {name}, {n} games')
            with shelf(tmp, n, zoom, 60) as s:
                time.sleep(0.3)
                g = s.grid()
                check(g['cells'] > 0 and not g['empty'],
                      f'opened from the home at rest: {g["empty"]} of {g["cells"]} cells drawn were empty')
                s.rest()
                s.shown('Down held', lambda: s.held('down', 1.6))
                s.shown('a turn back', lambda: s.held('up', 0.9))
                s.shown('five pages down', lambda: pages(s, 'r1', 5))
                s.shown('a page up', lambda: pages(s, 'l1', 1))
                s.shown('Up held again', lambda: s.held('up', 1.2))
        print('gridcovers: the largest size, 200 games')
        with shelf(tmp, 200, 0, 0) as s:
            s.rest()
            s.held('down', 2.0)
            s.rest()
            most = s.grid().get('most', 0)
            check(0 < most <= ROOM * 1.1, f'they hold {most / 2**20:.1f} MB at most, of {ROOM >> 20}')
    if fails:
        print(f'gridcovers: {len(fails)} failed')
        return 1
    print('gridcovers: every cover there as its row comes, and their room kept')
    return 0


if __name__ == '__main__':
    sys.exit(main())
