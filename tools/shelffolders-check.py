#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-shelffolders: one shelf with the games of every folder its system
has on the card (src/library.h, "The folders of one shelf"), on the real
launcher (build-native/zyperos, make native), headless.

A card from Knulli has Arcade's games in Roms/cps1, Roms/cps2 and Roms/cps3,
all EmulationStation names of the one system (config/systems.cfg's es line).
The shelf read only the one with the most games, and the other two's were
nowhere (the Board's 333). On a scratch card with those three folders and an
empty Roms/Arcade:

1. a start with no saved library: every folder's games on the shelf, a set
   that is in two of them once, and the log says what it left out;
2. a start from the saved library: the same shelf at once, and the card as
   the shelves show it;
3. a game put in cps1 while it was off: the check after the start sees that
   folder changed, and the cursor stays on its game, which is in cps1 too;
4. cps2 gone from the card: its games go;
5. a game of cps1 started (px2-open's command): Diatom is given Roms/cps1's
   file, and its save state's folder is cps1's, as when cps1 was the shelf's
   own; with an auto state there it goes on from it, and px2-open --fresh
   starts it from its beginning;
6. Delete Game on it: its file, cover, state and details in cps1 go, and
   what the same name has in another folder stays;
7. the copy on the shelf of a set in two folders deleted: the other one is
   listed in its place;
8. a set in two folders with a save state in the one that comes later: that
   one is the shelf's, from the card and from the saved library alike;
9. a card with one folder a system: the log says nothing new, and the saved
   library is the file it always was;
10. a game moved on the File Transfer page, its rows not followed yet: the
    start ends the move and reads the card, not the saved library, which has
    the game at its old path;
11. the first game in a system's own folder, Roms/Game Boy Advance, with 30 in
    Roms/GBA: 31 on the shelf, and the 30 keep their favorites, their place in
    Recents and their covers. The shelf changes its own folder there, and the
    30 were gone from it with one folder a shelf.

Every wait is for a line of the launcher's log or a file. --binary runs
another launcher, to show this check fails there."""
import argparse
import importlib.machinery
import importlib.util
import os
import re
import shutil
import socket
import sqlite3
import struct
import subprocess
import sys
import time
import zlib
from datetime import datetime
from pathlib import Path
from zoneinfo import ZoneInfo

import fakediatom
import scratch

ROOT = Path(__file__).resolve().parents[1]
CPS = {'cps1': ['ffight', 'sf2', 'pang'],
       'cps2': ['ssf2t', 'PANG', 'xmcota'],
       'cps3': ['jojo', 'redearth', 'sfiii3', 'warzard', 'sfiii2']}
# an empty zip archive: the launcher starts no file shorter than one
GAME = b'PK\x05\x06' + bytes(18) + b'game'
GBA = [f'Game {i:02}.gba' for i in range(1, 31)]
COVER = (230, 20, 200)      # a color of no theme and no system
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}', flush=True)
    if not ok:
        fails.append(what)
    return ok


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


desk = module('desk', ROOT / 'tools/desk')
png_pixels = module('charging_zees_check', ROOT / 'tools/charging-zees-check.py').png_pixels


def env_of(card):
    # Memory comes filled, not as it happens to be: a field nobody set is a
    # wrong answer every time (macOS's malloc, which wants both, and glibc's)
    return dict(desk.card_env(card, None), ZYPEROS_HEADLESS='1', SDL_VIDEODRIVER='dummy',
                SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software',
                MallocScribble='1', MallocPreScribble='1', MALLOC_PERTURB_='85')


def until(ok):
    """True as soon as ok() says so; False at a ceiling far beyond a busy
    machine's answer"""
    end = time.monotonic() + 30
    while not ok():
        if time.monotonic() > end:
            return False
        time.sleep(0.02)
    return True


class Start:
    """One start of the launcher on the card, up to its read of the card"""

    def __init__(self, binary, card, tmp, name):
        # a socket's path is short: not in the scratch folder
        self.ctl = Path(scratch.folder('zysf-'))
        flags = tmp / f'{name}-flags'
        flags.mkdir(exist_ok=True)
        env = dict(env_of(card), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(self.ctl),
                   ZYPEROS_DIATOM_SOCKET=str(self.ctl / 'd.sock'), ZYPEROS_DIATOM_PIDFILE=str(self.ctl / 'd.pid'))
        self.logp = tmp / f'{name}.log'
        self.out = open(self.logp, 'w')
        self.proc = subprocess.Popen([str(binary), '--device', 'pixel2'], env=env, cwd=ROOT,
                                     stdout=self.out, stderr=subprocess.STDOUT)
        self.up = until(lambda: self.checked() or self.proc.poll() is not None) and self.proc.poll() is None

    def log(self):
        return self.logp.read_text(errors='replace')

    def checked(self):
        """The read after the start is over, and what it changed is on the
        shelves"""
        return re.search(r'^saved library: (the card is as the shelves show it|\d+ new games?, .*\n(.*\n)*?'
                         r'saved library: still on )', self.log(), re.M)

    def games(self, folder):
        """The shelf's games, from its scan lines, one a build"""
        return [int(n) for n in re.findall(rf'^scan: {folder} +(\d+) games?(?:, .*)?$', self.log(), re.M)]

    def has(self, text):
        return text in self.log()

    def open(self, path, more=''):
        """px2-open's command (src/ctl.h): the game started as A on it does"""
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(30)
        s.connect(str(self.ctl / 'ctl.sock'))
        s.sendall(f'open\tpath={path}{more}\n'.encode())
        try:
            return s.recv(1400).decode(errors='replace').strip()
        except OSError as e:
            return str(e)
        finally:
            s.close()

    def end(self):
        if self.proc.poll() is None:
            self.proc.terminate()
        try:
            self.proc.wait(timeout=30)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()
        self.out.close()
        shutil.rmtree(self.ctl, ignore_errors=True)


def card_of(binary, card, folders):
    shutil.rmtree(card, ignore_errors=True)
    for d in ('ZyperOS', 'userdata', 'shared', 'web'):
        (card / d).mkdir(parents=True)
    shutil.copy(ROOT / 'config/systems.cfg', card / 'ZyperOS/systems.cfg')
    for folder, names in folders.items():
        (card / 'Roms' / folder).mkdir(parents=True)
        for n in names:
            (card / 'Roms' / folder / n).write_bytes(GAME)
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=env_of(card), cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def walk(binary, card, tmp, name, body):
    s = Start(binary, card, tmp, name)
    try:
        if check(s.up, 'the launcher up and the card read'):
            body(s)
    finally:
        s.end()


def three_folders(binary, card, tmp):
    card_of(binary, card, {'Arcade': [], 'NES': ['Contra.nes'],
                           **{f: [g + '.zip' for g in v] for f, v in CPS.items()}})
    print('a start that reads the card: cps1, cps2 and cps3 on one shelf')

    def first(s):
        check(s.games('cps3') == [10], f'10 games on the shelf of cps3, the one with the most ({s.games("cps3")})')
        check(s.has('reads Roms/cps1 too (3 games)') and s.has('reads Roms/cps2 too (3 games)'),
              'the log names the other two')
        check(s.has('left out 1 of Roms/cps2: on the shelf from a folder before it') and
              not s.has('left out 1 of Roms/cps1'), 'the set in two folders is left out of the later one, and said')
    walk(binary, card, tmp, '1-first', first)

    print('a start from the saved library')

    def second(s):
        check(s.games('cps3') == [10], f'the 10 at once ({s.games("cps3")})')
        check(s.has('saved library: the card is as the shelves show it'), 'and the card is as they show it')
    walk(binary, card, tmp, '2-saved', second)

    print('a game put in cps1 while it was off')
    (card / 'Roms/cps1/strider.zip').write_bytes(GAME)
    (card / 'ZyperOS/.last').write_text('ARCADE\nsf2.zip\n')

    def third(s):
        check(s.has('saved library: the card changed (cps1)'), 'the check sees cps1 changed')
        check(s.games('cps3') == [10, 11], f'and the shelf has it ({s.games("cps3")})')
        check(s.has('saved library: still on ARCADE, sf2.zip'), "the cursor stays on cps1's game")
    walk(binary, card, tmp, '3-added', third)

    print('cps2 taken off the card')
    shutil.rmtree(card / 'Roms/cps2')

    def fourth(s):
        check(s.has('saved library: the card changed (cps2)'), 'the check sees it gone')
        check(s.games('cps3') == [11, 9], f'its two games go ({s.games("cps3")})')
    walk(binary, card, tmp, '4-gone', fourth)


def one_game(binary, card, tmp):
    print("a game of cps1, played: Diatom's own words")
    # A stand-in the launcher starts itself: RUN's keys and values, one a line
    argv = fakediatom.install(card / 'ZyperOS').with_name('diatom-args.txt')
    (card / 'ZyperOS/cores').mkdir(exist_ok=True)
    for c in ('fbneo', 'fbalpha2012'):
        (card / f'ZyperOS/cores/{c}_libretro.so').write_bytes(b'')
    (card / 'ZyperOS/.last').write_text('ARCADE\nsf2.zip\n')

    def played(s):
        said = s.open(card / 'Roms/cps1/sf2.zip')
        ok = until(lambda: argv.is_file() and 'sf2.zip' in argv.read_text())
        check(ok, f'Diatom is started with it ({said})')
        words = argv.read_text().splitlines() if argv.is_file() else []
        check(str(card / 'Roms/cps1/sf2.zip') in words, "on Roms/cps1's file")
        state = [w for w in words if w.endswith('.state')]
        check(bool(state) and all('/.zyperos/cps1/' in w for w in state), f"its state in cps1's folder ({state[:1]})")
        check('--firstdisc' not in words, 'with no auto state yet it is not said to be started over')
    walk(binary, card, tmp, '5-play', played)

    # With an auto state: it goes on from there, but for --fresh
    auto = Path(fakediatom.games(card / 'ZyperOS')[-1]['--exit_state'])
    auto.parent.mkdir(parents=True, exist_ok=True)
    auto.write_text('x')
    for name, more, resume in (('5-goes-on', '', str(auto)), ('5-fresh', '\tfresh=1', '')):
        def again(s):
            n = len(fakediatom.games(card / 'ZyperOS'))
            said = s.open(card / 'Roms/cps1/sf2.zip', more)
            ok = until(lambda: len(fakediatom.games(card / 'ZyperOS')) > n)
            got = fakediatom.games(card / 'ZyperOS')[-1].get('--resume', '') if ok else said
            check(ok and got == resume, f'px2-open{" --fresh" if more else ""}: '
                  f'{"from its beginning" if more else "on from its auto state"} ({got!r})')
            # Several discs: started over is on the first one (diatom/src/lastdisc.h)
            first = fakediatom.games(card / 'ZyperOS')[-1].get('--firstdisc') if ok else said
            check(first == ('1' if more else None), f'and {"" if more else "not "}on its first disc ({first!r})')
        walk(binary, card, tmp, name, again)

    print('Delete Game on it')
    for rel in ('Roms/cps1/.media/sf2.png', 'Roms/cps3/.media/sf2.png', 'shared/.zyperos/cps1/sf2.zip.auto.state',
                'shared/.zyperos/cps3/sf2.zip.auto.state'):
        (card / rel).parent.mkdir(parents=True, exist_ok=True)
        (card / rel).write_text('x')
    lib = sqlite3.connect(card / 'shared/.zyperos/library.db')
    with lib:
        for folder in ('cps1', 'cps3'):
            lib.execute('INSERT OR REPLACE INTO games(folder, file, title) VALUES (?, ?, ?)',
                        (folder, 'sf2.zip', 'Street Fighter II'))
    lib.close()
    (card / 'ZyperOS/.last').write_text('ARCADE\nsf2.zip\n')
    r = subprocess.run([str(binary), '--shot', str(tmp / 'deleted.png'), '--screen', 'games', '--delete-now'],
                       env=env_of(card), cwd=ROOT, capture_output=True, text=True)
    (tmp / '6-delete.log').write_text(r.stderr)
    check('delete: deleted.' in r.stderr, 'it is deleted')
    check(not (card / 'Roms/cps1/sf2.zip').exists() and not (card / 'Roms/cps1/.media/sf2.png').exists() and
          not (card / 'shared/.zyperos/cps1/sf2.zip.auto.state').exists(), 'its file, its cover and its state go')
    check((card / 'Roms/cps3/.media/sf2.png').exists() and
          (card / 'shared/.zyperos/cps3/sf2.zip.auto.state').exists(), "cps3's of the same name stay")
    lib = sqlite3.connect(card / 'shared/.zyperos/library.db')
    rows = [f for (f,) in lib.execute("SELECT folder FROM games WHERE file = 'sf2.zip'")]
    lib.close()
    check(rows == ['cps3'], f"and its details, cps1's alone ({rows})")


def twice(binary, card, tmp):
    print('a set in two folders, the one on the shelf deleted')
    (card / 'Roms/cps2').mkdir(exist_ok=True)
    (card / 'Roms/cps2/pang.zip').write_bytes(GAME)
    (card / 'ZyperOS/.last').write_text('ARCADE\npang.zip\n')
    r = subprocess.run([str(binary), '--shot', str(tmp / 'twice.png'), '--screen', 'games', '--delete-now'],
                       env=env_of(card), cwd=ROOT, capture_output=True, text=True)
    (tmp / '7-twice.log').write_text(r.stderr)
    check('delete: deleted.' in r.stderr and not (card / 'Roms/cps1/pang.zip').exists() and
          (card / 'Roms/cps2/pang.zip').exists(), "cps1's goes, cps2's stays")
    n = len(list((card / 'Roms').glob('cps[123]/*.zip')))

    def back(s):
        check(s.has('reads Roms/cps2 too (1 game)') or s.has('the card changed (cps2)'), 'the read finds it')
        check(s.games('cps3')[-1:] == [n], f'and it is on the shelf ({s.games("cps3")}, {n} on the card)')
    walk(binary, card, tmp, '8-twice', back)


def played_copy(binary, card, tmp):
    print('a set in two folders, played from the one with fewer games')
    card_of(binary, card, {'cps1': ['ffight.zip', 'sf2.zip'], 'cps2': ['ssf2t.zip', 'sf2.zip', 'xmcota.zip']})
    state = card / 'shared/.zyperos/cps1/sf2.zip.auto.state'
    state.parent.mkdir(parents=True)
    state.write_bytes(b'state')

    def first(s):
        check(s.has("left out 1 of Roms/cps2: a save of it is another folder's") and s.games('cps2') == [4],
              f"cps1's copy, with its state, is the one listed ({s.games('cps2')})")
    walk(binary, card, tmp, '11-played', first)

    def second(s):
        check(s.has('saved library: the card is as the shelves show it') and s.games('cps2') == [4],
              'and from the saved library, the card as they show it')
    walk(binary, card, tmp, '12-played-saved', second)
    (card / 'ZyperOS/.last').write_text('ARCADE\nsf2.zip\n')
    r = subprocess.run([str(binary), '--shot', str(tmp / 'played.png'), '--screen', 'games', '--delete-now'],
                       env=env_of(card), cwd=ROOT, capture_output=True, text=True)
    (tmp / '13-played-delete.log').write_text(r.stderr)
    check('delete: deleted.' in r.stderr and not (card / 'Roms/cps1/sf2.zip').exists() and not state.exists() and
          (card / 'Roms/cps2/sf2.zip').exists(), "Delete Game on it takes cps1's, with its state")

    def third(s):
        check(s.games('cps2')[-1:] == [4] and not s.has('a save of it is'), "and cps2's is listed then")
    walk(binary, card, tmp, '14-played-back', third)


def shots(binary, card, tmp):
    print('Screenshots: two of the folders\', one of a game that is gone, OpenBOR\'s own and the launcher\'s')
    card_of(binary, card, {'cps1': ['sf2.zip', 'ffight.zip', 'pang.zip'], 'cps2': ['ssf2t.zip'],
                           'OpenBOR': ['Streets Demo.pak']})
    newest = ['Screenshots/cps1/sf2 2026-11-20 09.12.45.png', 'Screenshots/cps2/ssf2t 2026-11-20 09.12.44.png',
              'Screenshots/cps2/xmcota 2026-11-20 09.12.43.png', 'Screenshots/ZyperOS/ZyperOS 2026-11-20 09.12.42.png',
              'Saves/openbor/ScreenShots/Streets Demo - 0000.png', 'Saves/openbor/ScreenShots/Gone Mod - 0000.png']
    for k, f in enumerate(newest):
        (card / f).parent.mkdir(parents=True, exist_ok=True)
        (card / f).write_bytes(b'x')
        if 'openbor' in f:      # its time is its file's
            # in the launcher's zone (src/db.c's timezone), not this computer's
            t = datetime(2026, 11, 20, 9, 12, 45 - k, tzinfo=ZoneInfo('America/New_York')).timestamp()
            os.utime(card / f, (t, t))
    # Album's page has them all (its group's shelf is no shelf of its own): it
    # names its first two, so the first two are taken off and the next asked for
    seen = []
    for k in range(0, len(newest), 2):
        r = subprocess.run([str(binary), '--shot', str(tmp / 'shots.png'), '--album', 'library'],
                           env=env_of(card), cwd=ROOT, capture_output=True, text=True)
        (tmp / f'10-shots-{k // 2}.log').write_text(r.stderr)
        got = re.search(r'^album: (\d+) pictures, first \[(.*?)\] second \[(.*?)\]', r.stderr, re.M)
        check(r.returncode == 0 and got and got[1] == str(len(newest) - k),
              f'Album has the {len(newest) - k} on the card ({r.returncode}, {got and got[1]})')
        seen += got.groups()[1:] if got else []
        for f in newest[k:k + 2]:
            (card / f).unlink()
    check(seen == newest, f'each by its own folder, the newest first ({seen})')


def one_folder(binary, card, tmp):
    print('a card with one folder a system')
    card_of(binary, card, {'NES': ['Contra.nes', 'Kirby.nes'], 'cps2': ['ssf2t.zip', 'xmcota.zip']})

    def body(s):
        check(s.games('cps2') == [2] and s.games('NES') == [2], 'its shelves')
        check(s.has('reads Roms/cps2 (2 games): Roms/Arcade has none') and ' too' not in ''.join(
              x for x in s.log().splitlines() if x.startswith('scan: ')), 'the log says what it always did')
    walk(binary, card, tmp, '9-one', body)
    text = (card / 'userdata/saved-library').read_text().splitlines()
    check([x.split('\t')[1] for x in text if x.startswith('shelf\t') and x.split('\t')[-1] in CPS] == ['2'] and
          sum(x.startswith('game\t') for x in text) == 4, 'and the saved library has its one listing')


def moved(binary, card, tmp):
    print('a game moved from the page, its rows not followed yet')
    game, old, new = 'Kirby.nes', card / 'Roms/NES/Kirby.nes', card / 'Roms/NES/Sets/Kirby.nes'
    st = old.stat()
    new.parent.mkdir()
    old.rename(new)
    # The note as gr_move_note writes it (src/gamern_ask.c)
    note = '\n'.join(['0', '0', 'NES', 'NES', game, f'Sets/{game}', str(old), str(new),
                      str(st.st_size), str(int(st.st_mtime)), ''])
    lib = sqlite3.connect(card / 'shared/.zyperos/library.db')
    with lib:
        lib.execute('INSERT INTO settings(key, value) VALUES (?, ?)', (f'moving.{st.st_size}.{old}', note))
        lib.execute('INSERT OR REPLACE INTO games(folder, file, title) VALUES (?, ?, ?)', ('NES', game, 'Kirby'))
    lib.close()

    def body(s):
        check(s.has("rename: 1 moved games' rows followed"), 'the start ends the move')
        check(s.has('saved library: not used, a game moved since'), 'and reads the card')
        check(s.games('NES') == [2] and s.has('saved library: the card is as the shelves show it'),
              f'the shelf is right from the first frame ({s.games("NES")})')
    walk(binary, card, tmp, '11-moved', body)
    lib = sqlite3.connect(card / 'shared/.zyperos/library.db')
    rows = [f for (f,) in lib.execute("SELECT file FROM games WHERE title = 'Kirby'")]
    left = lib.execute("SELECT count(*) FROM settings WHERE key LIKE 'moving.%'").fetchone()[0]
    lib.close()
    check(rows == [f'Sets/{game}'] and not left, f'its details are at the new path, and no note is left ({rows}, {left})')

    def again(s):
        check(not s.has('not used, a game moved') and s.has('saved library: the card is as the shelves show it'),
              'the next start is from the saved library')
    walk(binary, card, tmp, '12-after', again)


def cover(path):
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 64, 64, 8, 2, 0, 0, 0)) +
                     chunk(b'IDAT', zlib.compress((b'\0' + bytes(COVER) * 64) * 64)) + chunk(b'IEND', b''))


def cover_seen(binary, card, tmp, name, file):
    """The share of the shelf, on `file`, in the cover's color"""
    (card / 'ZyperOS/.last').write_text(f'GBA\n{file}\n')
    out = tmp / f'{name}.png'
    r = subprocess.run([str(binary), '--shot', str(out), '--screen', 'games'], env=env_of(card), cwd=ROOT,
                       capture_output=True, text=True)
    (tmp / f'{name}.log').write_text(r.stderr)
    if not out.is_file():
        return -1
    w, h, bpp, rows = png_pixels(out)
    n = sum(all(abs(row[x + k] - COVER[k]) < 24 for k in range(3)) for row in rows for x in range(0, w * bpp, bpp))
    return n / (w * h)


def first_game(binary, card, tmp):
    print("the first game in Roms/Game Boy Advance, with 30 in Roms/GBA")
    card_of(binary, card, {'Game Boy Advance': [], 'GBA': GBA, 'NES': ['Contra.nes']})
    cover(card / 'Roms/GBA/.media/Game 07.png')
    now = int(time.time())
    (card / 'shared/.zyperos').mkdir(parents=True, exist_ok=True)
    lib = sqlite3.connect(card / 'shared/.zyperos/library.db')
    with lib:
        lib.execute('CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL)')
        for f in ('Game 07.gba', 'Game 21.gba'):
            lib.execute('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)', (f'fav.GBA\t{f}', '1'))
        for k, f in enumerate(('Game 07.gba', 'Game 12.gba', 'Game 30.gba')):
            start = now - 86400 * (k + 1)
            lib.execute('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)',
                        (f'sess.{start}.{start % 100000}.GBA\t{f}', '600\tquit'))
    lib.close()

    def before(s):
        check(s.games('GBA') == [30] and s.has('reads Roms/GBA (30 games): Roms/Game Boy Advance has none'),
              f'30 on the shelf of Roms/GBA ({s.games("GBA")})')
        check(s.games('Favorites') == [2] and s.games('Recents') == [3], 'two favorites, three played')
    walk(binary, card, tmp, '11-before', before)
    was = cover_seen(binary, card, tmp, '12-cover', 'Game 07.gba')
    check(was > 0.02, f"a game's cover is on its shelf ({was:.3f} of the picture)")

    (card / 'Roms/Game Boy Advance/New Game.gba').write_bytes(GAME)
    (card / 'ZyperOS/.last').write_text('GBA\nGame 07.gba\n')

    def after(s):
        own = s.games('Game Boy Advance')
        check(own[-1:] == [31], f'31 on the shelf once the folder has its first ({own})')
        check(s.has('saved library: 1 new game, 0 gone, '), 'the read counts one new game and none gone')
        check(s.has('saved library: still on GBA, Game 07.gba'), 'the cursor stays on its game')
        check(s.games('Favorites')[-1:] == [2] and not s.has('fav: unresolved'),
              f'both favorites stay ({s.games("Favorites")})')
        check(s.games('Recents')[-1:] == [3], f'and the three in Recents ({s.games("Recents")})')
    walk(binary, card, tmp, '13-after', after)

    def again(s):
        check(s.games('Game Boy Advance') == [31] and s.has('saved library: the card is as the shelves show it'),
              f'the same from the saved library ({s.games("Game Boy Advance")})')
        check(s.games('Favorites') == [2] and s.games('Recents') == [3], 'with the favorites and Recents')
    walk(binary, card, tmp, '14-again', again)
    now_seen = cover_seen(binary, card, tmp, '15-cover', 'Game 07.gba')
    other = cover_seen(binary, card, tmp, '16-none', 'Game 21.gba')
    check(now_seen > 0.02 and other < 0.002,
          f'its cover is still on its shelf ({now_seen:.3f}), and not on a game with none ({other:.3f})')
    check(all((card / 'Roms/GBA' / f).read_bytes() == GAME for f in GBA), 'and the 30 files are where they were')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    ap.add_argument('--keep', help='keep the card and logs in this folder')
    args = ap.parse_args()
    if subprocess.run(['pkg-config', '--exists', 'sdl2', 'SDL2_image', 'SDL2_ttf']).returncode != 0:
        print('skipped: no SDL2 here to build the launcher with')
        return 0
    binary = Path(args.binary).resolve()
    if not binary.is_file():
        print(f'FAIL no {binary}: make native first')
        return 1
    tmp = Path(args.keep).resolve() if args.keep else Path(scratch.folder('shelffolders-'))
    tmp.mkdir(parents=True, exist_ok=True)
    card = tmp / 'card'
    try:
        three_folders(binary, card, tmp)
        one_game(binary, card, tmp)
        twice(binary, card, tmp)
        played_copy(binary, card, tmp)
        shots(binary, card, tmp)
        one_folder(binary, card, tmp)
        moved(binary, card, tmp)
        first_game(binary, card, tmp)
    finally:
        if not args.keep and not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f"\n{len(fails)} FAILED (the launcher's logs: {tmp})")
        return 1
    print("\nok: one shelf has the games of every folder its system has on the card, each kept by its own")
    return 0


if __name__ == '__main__':
    sys.exit(main())
