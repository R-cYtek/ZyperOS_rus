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
it shows no empty cell, at the smallest size and at the one it opens at, and
a game's details opened and closed let none of them go. Then a shelf of more
covers than they may hold: what they hold stays under the bound; Favorites
First turned on, which sorts it in place, brings favorites from far down it
up under the cursor, and once it rests none of them is empty; and a game that
a question comes before (its last run stopped by itself with cheats on)
starts with no more held than one that starts at once. And an arcade game
with no picture given another shown name has the card the shelf draws for
that name when it is opened again, its ground too.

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

import fakediatom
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
    """The launcher on `system`'s shelf of `n` games, their covers (none of
    them has one without `art`) read `ms` apart, `lib` in its library's
    settings"""

    def __init__(self, tmp, n, zoom, ms, lib=(), system='SFC', art=True):
        base = self.base = Path(tmp) / f'{system}{zoom}'
        for d in ('ZyperOS', 'Roms', 'userdata', 'shared', 'web', 'flags', 'ctl'):
            (base / d).mkdir(parents=True)
        row = next(l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
                   if l.startswith('sys|') and l.split('|')[4] == system)
        (base / 'ZyperOS/systems.cfg').write_text(row + '\n')
        (base / 'ZyperOS/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
        media = base / 'Roms' / row.split('|')[2] / '.media'
        kind = row.split('|')[7].split(',')[0]
        media.mkdir(parents=True)
        for k in range(6):
            im = Image.new('RGB', (357, 512), (40 + 30 * k, 90, 200 - 25 * k))
            ImageDraw.Draw(im).rectangle((40, 60, 317, 160 + 40 * k), fill=(230, 200 - 20 * k, 60))
            im.save(base / f'art{k}.png')
        for i in range(n):
            (media.parent / f'Game {i:04d}.{kind}').write_bytes(b'\0' * 4096)
            if art:
                os.link(base / f'art{i % 6}.png', media / f'Game {i:04d}.png')
        fakediatom.install(base / 'ZyperOS')
        (base / 'ZyperOS/cores').mkdir()
        for core in row.split('|')[3].split(','):
            (base / f'ZyperOS/cores/{core}_libretro.so').write_bytes(b'\177ELF' + bytes(4096))
        # the shelf it opens on, its first game
        (base / 'ZyperOS/.last').write_text(f'{system}\nGame 0000.{kind}\n\n')
        # a socket's path is short (104 on a Mac)
        self.sock = Path('/tmp') / f'zy-gridcovers-{os.getpid()}-{system}{zoom}.sock'
        env = self.env = dict(os.environ, ZYPEROS_ROOT=str(base / 'ZyperOS'), ZYPEROS_CARD=str(base),
                   ZYPEROS_ROMS=str(base / 'Roms'), ZYPEROS_USERDATA=str(base / 'userdata'),
                   ZYPEROS_SHARED=str(base / 'shared'), ZYPEROS_WEB=str(base / 'web'),
                   ZYPEROS_FONT=str(ROOT / 'design/fonts/menu.ttf'), ZYPEROS_MP4_SOCKET=str(base / 'player'),
                   ZYPEROS_FLAG_DIR=str(base / 'flags'), ZYPEROS_CTL_DIR=str(base / 'ctl'),
                   ZYPEROS_DIATOM_SOCKET=f'{self.sock}.d', ZYPEROS_DIATOM_PIDFILE=f'{self.sock}.p',
                   ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_DESK_FRAME='0',
                   ZYPEROS_DESK_ZOOM='0.5', ZYPEROS_DESK_DECODE_MS=str(ms),
                   SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software')
        env.pop('ZYPEROS_HEADLESS', None)
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
        with closing(sqlite3.connect(base / 'userdata/zyperos.db')) as db, db:
            for k, v in ((f'view.{system}', 'grid'), ('saver', '0'), ('grid.zoom', str(zoom))):
                db.execute('insert or replace into settings(key, value) values(?, ?)', (k, v))
        with closing(sqlite3.connect(base / 'shared/.zyperos/library.db')) as db, db:
            for k, v in lib:
                db.execute('insert or replace into settings(key, value) values(?, ?)', (k, v))

    def __enter__(self):
        self.log = open(self.base / 'log', 'w')
        self.p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=self.env, stdout=self.log,
                                  stderr=subprocess.STDOUT)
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
        for end in ('', '.d', '.p'):
            Path(f'{self.sock}{end}').unlink(missing_ok=True)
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
        """Down, and let go: a key still down takes no second press"""
        ask(self.sock, f'tap {key} 40')
        until(self.state, lambda s: not s.get('held'), 2)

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

    def to(self, key, ok, what):
        """`key`, then the state `ok` says"""
        self.tap(key)
        got = until(self.state, ok, 20)
        if not ok(got):
            raise RuntimeError(f'{what}: {got.get("screen")}, {got.get("focus")}')

    def held(self, key, secs):
        ask(self.sock, f'press {key}')
        time.sleep(secs)
        ask(self.sock, f'release {key}')


def pages(s, key, n):
    for _ in range(n):
        s.tap(key)
        time.sleep(0.2)


def details(s):
    """X and B: what was in hand is"""
    s.rest()
    was = s.grid()['bytes']
    s.to('x', lambda t: t.get('screen') not in ('games', '', None), 'X, the details')
    s.to('b', lambda t: t.get('screen') == 'games', 'B, the shelf')
    now = s.grid()['bytes']
    check(now >= was > 0, f'its details closed: {now / 2**20:.1f} MB of {was / 2**20:.1f} still in hand')


def favorites_first(s):
    """Turned on in the shelf's menu, the cursor's game the first favorite, so
    its place, the window and the list are the same with others in them"""
    s.rest()
    s.to('menu', lambda t: t.get('screen') not in ('games', '', None), 'MENU')
    for _ in range(30):
        at = s.state()
        if at.get('focus') == 'Favorites First':
            break
        s.to('down', lambda t: t.get('cursor') != at.get('cursor'), 'Down in the menu')
    s.tap('a')
    s.to('b', lambda t: t.get('screen') == 'games', 'B, the shelf')
    s.rest()
    # drawn again as it is: the menu opened over it, and closed
    a = s.grid()
    s.to('menu', lambda t: t.get('screen') not in ('games', '', None), 'MENU')
    s.to('b', lambda t: t.get('screen') == 'games', 'B, the shelf')
    time.sleep(0.5)
    b = s.grid()
    cells, empty = b['cells'] - a['cells'], b['empty'] - a['empty']
    check(cells > 0 and not empty and s.state()['cursor'] == 0,
          f'sorted in place, at rest: {empty} of {cells} cells drawn were empty')


def played(s):
    """A: a game runs, and what was held as it did. The launcher reads the
    socket again only after it, so a line sent meanwhile is answered first
    thing then, when a picture or two at most can have come again"""
    plays = s.base / 'plays'
    ask(s.sock, 'tap a 40')
    if not until(plays.exists, bool, 20):
        raise RuntimeError(f'A, no game: {s.state().get("screen")}, {s.state().get("focus")}')
    held = s.grid()['bytes']
    until(s.state, lambda t: t.get('screen') == 'games' and not t.get('held'))
    return held


def before_games(s, asked):
    """What is held as a game runs: the shelf's first, then the one beside it,
    `asked` about first"""
    plays = s.base / 'plays'
    (s.base / 'ZyperOS/diatom-plays').write_text(f': > "{plays}"\nsleep 1\nrm "{plays}"\n')
    s.rest()
    plain = played(s)
    s.to('right', lambda t: t.get('focus') == asked, 'Right')
    s.rest()
    s.to('a', lambda t: t.get('screen') not in ('games', '', None), 'A, the question')
    s.rest()
    behind = s.grid()['bytes']
    held = played(s)
    check(plain < behind / 2 and held < behind / 2,
          f'a game asked about first: {held / 2**20:.1f} MB held, {plain / 2**20:.1f} with nothing asked, '
          f'{behind / 2**20:.1f} behind the question')


def first_card(s):
    """The first game's cell as it is drawn, the cursor two games on"""
    for _ in range(9):
        at = s.state()['cursor']
        if at == 2:
            break
        s.to('right', lambda t: t.get('cursor') != at, 'Right')
    s.rest()
    time.sleep(1)
    ask(s.sock, f'shot {s.base}/shot.png')
    with Image.open(s.base / 'shot.png') as im:
        return im.convert('RGB').crop((0, im.height // 6, im.width // 5, im.height // 2))


def shown_name(tmp):
    """Rename on a game with no picture, whose card is its name on a ground
    that comes from the name: the shelf's card is the one it draws opened
    again"""
    s = shelf(tmp, 8, 1, 0, system='ARCADE', art=False)
    with s:
        was = first_card(s)
        for _ in range(2):
            at = s.state()['cursor']
            s.to('left', lambda t: t.get('cursor') != at, 'Left')
        s.to('x', lambda t: t.get('screen') not in ('games', '', None), 'X, the details')
        for _ in range(30):
            at = s.state()
            if at.get('focus') == 'Rename':
                break
            s.to('down', lambda t: t.get('cursor') != at.get('cursor'), 'Down in the details')
        s.to('a', lambda t: t.get('focus') == 'Game 0000', 'A, its shown name')
        ask(s.sock, 'type Two')
        s.to('start', lambda t: t.get('focus') == 'Rename', 'START, the name kept')
        s.to('b', lambda t: t.get('screen') == 'games', 'B, the shelf')
        now = first_card(s)
    with s:
        again = first_card(s)
    a, b = now.tobytes(), again.tobytes()
    off = sum(a[i:i + 3] != b[i:i + 3] for i in range(0, len(a), 3))
    check(a != was.tobytes() and not off,
          f'a game with no picture given another name: {off} of {now.width * now.height} pixels of its card are '
          f'not the ones the shelf opened again draws')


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
                # to the top, where Up stops, and pages short of the foot, which R1 goes round from
                s.shown('a turn back', lambda: s.held('up', 2.6))
                s.shown('three pages down', lambda: pages(s, 'r1', 3))
                s.shown('a page up', lambda: pages(s, 'l1', 1))
                s.shown('Up held again', lambda: s.held('up', 1.2))
                details(s)
        print('gridcovers: the largest size, 200 games')
        far = [f'Game {i:04d}.sfc' for i in (0, *range(150, 162))]
        lib = [(f'fav.SFC\t{g}', '1') for g in far]
        lib += [(f'cheats.SFC.{far[1]}', '0'), (f'cheats-crash.SFC.{far[1]}', '1')]
        with shelf(tmp, 200, 0, 60, lib) as s:
            favorites_first(s)
            before_games(s, far[1][:-4])
            s.held('down', 2.0)
            s.rest()
            most = s.grid().get('most', 0)
            check(0 < most <= ROOM * 1.1, f'they hold {most / 2**20:.1f} MB at most, of {ROOM >> 20}')
        print('gridcovers: an arcade shelf with no pictures')
        shown_name(tmp)
    if fails:
        print(f'gridcovers: {len(fails)} failed')
        return 1
    print('gridcovers: every cover there as its row comes, and their room kept')
    return 0


if __name__ == '__main__':
    sys.exit(main())
