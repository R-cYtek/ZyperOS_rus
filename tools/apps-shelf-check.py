#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-apps-shelf, its second part: the Apps shelf in the real launcher
(src/apps_screen.c, DESIGN.md 11.102 and 11.105), on scratch cards made here.

Each card's apps are folders of Apps/ with an empty app.zyper, then the
manifest and the icon `zyapp extract` would have left beside it (written
after the pack, so nothing is asked of zyapp), and a pixel icon drawn here
on a 16 grid. The image's "has" line is a file of the check's
(ZYPEROS_SYSTEM_FILE): `apps`, or `apps store` for the store's entry, as an
image with the store's engine and its key says.

What it holds, in desk mode in SDL's dummy window, driven over its control
socket as check-homekeys drives the home:

  - where the image has no `apps`, a card full of apps has no Apps on the
    home; where it has, Apps is on the home before MP4;
  - where the has line says `apps-closed` (launch.sh's no), Apps is on the
    home with nothing of the card's on it, and A opens its one page, which
    starts and asks for nothing and which B and MENU leave to the home;
    back from an app that was not started, the launcher is on the home and
    not on that shelf; and on a card with no game, Apps with that page or
    with the store's entry alone counts as none: the empty home stays, and
    systems turned off come back;
  - the shelf lists the apps in their names' order with the line under each
    name (what it is, From the card, Stopped, Broken, Update, No longer in
    the store), and never a hostile folder: "..", a link, a name of 200
    letters, a capital, a dot folder;
  - A on a stopped app and on a broken one starts nothing (no request is
    written, the launcher stays) and says why; A on an app writes the
    request launch.sh reads, the play's note and the way back to the shelf;
  - X opens Details, what is known of it in its rows, then Favorite and Remove App;
    Remove App asks, Cancel keeps everything, Remove
    takes the app's folder with its saves and nothing else: the app beside
    it, the card folder it named and a file a link in its saves points at
    stay, and the shelf goes on without it;
  - with All Games on, its shelf has the games and no app, the keys that
    the Apps shelf also reads leave the launcher running on a game there,
    and the Apps shelf has no game;
  - an app with no manifest shows by its id, and with a zyapp (a stand-in
    here) it is asked for its files off the frame and shows by its name;
  - with a store, an empty Apps has Get Apps alone, and A on it opens the
    store, which says so where the system has no zystore
    (tools/store-ui-check.py walks the store itself);
  - an icon whose header says 30000 by 30000 and a JPEG named icon.png are
    refused, a plain plate in their place; a stop whose line is faulty or
    comes after an update still shows Stopped and starts nothing; a state
    file over its size is said in the log.

`--shots DIR` writes the pictures instead: the shelf with three apps in each
View, the details, the question, a stopped app, a broken one and the empty
shelf with the store's entry, in both themes, as a 4:3 handheld, the 16:9
one and the square one. build-native/zyperos must be built (make native)."""
import contextlib
import json
import os
import shutil
import socket
import sqlite3
import struct
import subprocess
import sys
import tempfile
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
fails = []
sys.path.insert(0, str(ROOT / 'tools'))
from deskwalk import CEILING  # noqa: E402

import scratch
# The walk waits for what happened, never for a time (tools/deskwalk.py): a
# press is a button down and up, each taken by the launcher's loop in the
# order sent; what a press does is waited for by what it changes, and what
# it must not do is looked at after the frames that answer it were drawn.
# CEILING ends a wait for something that never comes, with a FAIL of the
# row that waited: it is far over any run's time and is no part of a pass.
# FRAMES is the same for a launcher that draws no frame at all.
FRAMES = 120


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


# ---- the card ---------------------------------------------------------------

def png(path, cells, palette, scale=4):
    """A pixel icon: `cells` rows of palette letters on a 16 grid, each cell
    `scale` pixels, written as an RGB PNG with no library"""
    rows = []
    for line in cells:
        row = b''.join(bytes(palette[c]) * scale for c in line)
        rows.extend([b'\x00' + row] * scale)
    side = len(cells) * scale
    raw = zlib.compress(b''.join(rows), 9)

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', side, side, 8, 2, 0, 0, 0))
                     + chunk(b'IDAT', raw) + chunk(b'IEND', b''))


def icon(path, plate, ink, light, shape):
    """16 x 16: a flat plate, its four corners the plate's own color, and a
    shape of two inks in the middle"""
    grid = [['.'] * 16 for _ in range(16)]
    for (x, y, c) in shape:
        grid[y][x] = c
    png(path, [''.join(r) for r in grid], {'.': plate, '#': ink, 'o': light})


def blocks():     # four falling blocks
    s = []
    for (bx, by, c) in ((3, 3, '#'), (6, 3, '#'), (6, 6, '#'), (9, 6, 'o'), (3, 10, 'o'), (6, 10, 'o'),
                        (9, 10, '#'), (12, 10, '#')):
        s += [(bx + i, by + j, c) for i in range(3) for j in range(3) if i < 2 or j < 2 or True]
    return [(x, y, c) for (x, y, c) in s if x < 15 and y < 14]


def die():        # a die's face, five pips
    s = [(x, y, 'o') for x in range(3, 13) for y in range(3, 13)]
    for (px, py) in ((4, 4), (10, 4), (7, 7), (4, 10), (10, 10)):
        s += [(px + i, py + j, '#') for i in range(2) for j in range(2)]
    return s


def watch():      # a stopwatch
    s = [(x, y, 'o') for x in range(4, 12) for y in range(5, 13) if (x - 7.5) ** 2 + (y - 8.5) ** 2 < 18]
    s += [(7, 2, '#'), (8, 2, '#'), (7, 3, '#'), (8, 3, '#'), (7, 6, '#'), (7, 7, '#'), (7, 8, '#'), (8, 8, '#'),
          (9, 8, '#')]
    return s


def leaf():       # a leaf on its stem
    s = [(x, y, 'o') for x in range(4, 12) for y in range(3, 11) if abs((x - 7.5) - (y - 6.5)) < 3 and
         (x - 7.5) ** 2 + (y - 6.5) ** 2 < 20]
    s += [(4 + i, 12 - i, '#') for i in range(6)]
    return s


def book():       # an open book
    s = [(x, y, 'o') for x in range(2, 14) for y in range(4, 12)]
    s += [(7, y, '#') for y in range(4, 13)] + [(8, y, '#') for y in range(4, 13)]
    s += [(x, y, '#') for y in (6, 8) for x in (4, 5, 10, 11)]
    return s


APPS = {
    'block-drop': ('Block Drop', 'Puzzle game', 'kaori', '3.2.0', 'GPL-3.0-or-later',
                   'asks rumble When a line clears\nasks lights They count your lines\n',
                   ((36, 44, 92), (250, 214, 74), (104, 198, 255), blocks)),
    'dice-tray': ('Dice Tray', 'Dice roller', 'ines', '1.0.4', 'MIT', '',
                  ((150, 40, 50), (40, 24, 28), (248, 240, 226), die)),
    'lap-timer': ('Lap Timer', 'Stopwatch', 'tomasz', '1.1.0', 'Apache-2.0',
                  'asks card To keep your laps in a folder you choose\n',
                  ((24, 96, 84), (20, 40, 44), (226, 244, 236), watch)),
    'moss-quest': ('Moss Quest', 'Adventure game', 'yuki', '0.9.3', 'GPL-3.0-only', '',
                   ((60, 110, 54), (34, 60, 30), (178, 226, 120), leaf)),
    'page-turner': ('Page Turner', 'Book reader', 'amara', '2.4.1', 'GPL-3.0-or-later',
                    'asks internet To fetch a book you name\nfolder Books\n',
                    ((112, 74, 40), (60, 36, 18), (246, 232, 204), book)),
    'old-game': ('Old Game', 'Arcade game', 'rui', '1.0.0', 'MIT', '',
                 ((70, 60, 120), (30, 24, 60), (200, 190, 250), die)),
}


def app(card, aid, words=True, from_card=False):
    d = card / 'Apps' / aid
    d.mkdir(parents=True)
    (d / 'app.zyper').write_bytes(b'')
    past = time.time() - 600
    os.utime(d / 'app.zyper', (past, past))
    if from_card:
        (d / 'from-card').write_bytes(b'')
    if not words:
        return d
    name, what, by, version, lic, more, art = APPS.get(
        aid, (aid.replace('-', ' ').title(), 'Test app', 'me', '1.0.0', 'MIT', '', APPS['dice-tray'][6]))
    (d / 'zyper.manifest').write_text(
        f'zyper-pack 1\nid {aid}\nname {name}\nby {by}\nkind games\nwhat {what}\n'
        f'line One sentence about it.\nversion {version}\nbuild 12\napi 1\nruntime native\n'
        f'exec bin/aarch64/app\nlicense {lic}\nsource https://git.example.org/{by}/{aid}\n{more}')
    icon(d / 'icon.png', art[0], art[1], art[2], art[3]())
    return d


def card(base, has, apps=(), state='', games=True):
    """A card with one game (the home is no empty home), `apps` on it and
    the image's has line `has`; the environment the launcher runs in"""
    for d in ('ZyperOS', 'Roms', 'userdata', 'shared', 'web', 'flags', 'ctl'):
        (base / d).mkdir(parents=True, exist_ok=True)
    rows = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines() if l.startswith('sys|')]
    rows = [l for l in rows if l.split('|')[4] in ('GB', 'SFC')][:2] or rows[:2]
    for line in rows if games else []:
        f = line.split('|')
        (base / 'Roms' / f[2]).mkdir(parents=True, exist_ok=True)
        (base / 'Roms' / f[2] / ('Example.' + f[7].split(',')[0])).touch()
    (base / 'ZyperOS/systems.cfg').write_text('\n'.join(rows) + '\n')
    if not (base / 'ZyperOS/system-icons').exists():
        (base / 'ZyperOS/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    (base / 'system').write_text(f'has {has}\n')
    for a in apps:
        if isinstance(a, tuple):
            app(base, a[0], **a[1])
        else:
            app(base, a)
    if state:
        (base / 'Apps/.store').mkdir(parents=True, exist_ok=True)
        (base / 'Apps/.store/state-2.txt').write_text(state)
    # Work that can wait begins ten seconds after the home's first frame
    # (src/latework.h). A check names a short wait so that it stands no ten
    # real seconds for each launcher (nothing but a check sets this name);
    # the rows that hold "nothing was started with the home just drawn" take
    # the name out again (real_wait) and so have the real ten seconds
    env = dict(os.environ, ZYPEROS_LATE_WORK_MS='300', ZYPEROS_ROOT=str(base / 'ZyperOS'), ZYPEROS_CARD=str(base),
               ZYPEROS_ROMS=str(base / 'Roms'), ZYPEROS_USERDATA=str(base / 'userdata'),
               ZYPEROS_SHARED=str(base / 'shared'), ZYPEROS_WEB=str(base / 'web'),
               ZYPEROS_FONT=str(ROOT / 'design/fonts/menu.ttf'), ZYPEROS_SYSTEM_FILE=str(base / 'system'),
               ZYPEROS_FLAG_DIR=str(base / 'flags'), ZYPEROS_CTL_DIR=str(base / 'ctl'),
               ZYPEROS_ZYAPP=str(base / 'no-zyapp'),
               SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software')
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=dict(env, ZYPEROS_HEADLESS='1'), check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return env


STATES = ('moss-quest stopped It sent data it did not say it would.\n'
          'page-turner update 2.5.0\nold-game left\n')
BROKEN = 'bent-pack'


def states_card(base, has='apps'):
    env = card(base, has, ('block-drop', 'dice-tray', ('lap-timer', dict(from_card=True)), 'moss-quest',
                           'page-turner', 'old-game'), STATES)
    d = app(base, BROKEN, words=False)
    (d / 'zyper.manifest').write_text('zyper-pack 1\nid bent-pack\nname\n')
    return env


def hostile(base):
    """Folders of Apps that are no apps, each a way a name could go wrong"""
    apps = base / 'Apps'
    (apps / ('a' * 200)).mkdir()
    (apps / ('a' * 200) / 'app.zyper').touch()
    (apps / 'Capital').mkdir()
    (apps / 'Capital/app.zyper').touch()
    (apps / '.partial/half-app').mkdir(parents=True)
    (apps / '.partial/half-app/app.zyper').touch()
    (apps / '.runtimes').mkdir()
    (apps / 'link-app').symlink_to('dice-tray', target_is_directory=True)
    (apps / 'no-pack').mkdir()


# ---- desk mode --------------------------------------------------------------

def ask(sock, line, timeout=FRAMES):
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


def real_wait(env):
    """`env` with no shorter wait named for work that can wait: the launcher's own ten seconds"""
    return {k: v for k, v in env.items() if k != 'ZYPEROS_LATE_WORK_MS'}


def until(get, ok, secs=CEILING):
    """What get() says, as soon as ok() takes it, looked at every 20 ms. At
    the ceiling, what it said last, and a line that says the ceiling was
    reached: the row that waited then fails on what it got, and the line
    tells a wait that never ended from an answer that was wrong"""
    end = time.monotonic() + secs
    got = get()
    while not ok(got):
        if time.monotonic() > end:
            print(f'  wait: nothing came in {secs:.0f} s, the ceiling of every wait: the next row says what was waited for')
            break
        time.sleep(0.02)
        got = get()
    return got


class Desk:
    """The launcher in desk mode on `base`, as a 4:3 handheld"""

    def __init__(self, base, env, name):
        self.base, self.name = base, name
        self.sock = Path(tempfile.gettempdir()) / f'zyperos-apps-{os.getpid()}-{name}.sock'
        e = dict(env, ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(self.sock))
        e.pop('ZYPEROS_HEADLESS', None)
        self.logpath = base / 'launcher.log'
        self.log = open(self.logpath, 'w')
        self.p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=e, stdout=self.log,
                                  stderr=subprocess.STDOUT)
        self.rise()

    def rise(self):
        """The launcher's socket there (it is there once it listens), or
        the launcher gone; then its first screen drawn"""
        until(lambda: self.sock.exists() or self.p.poll() is not None, lambda there: there)
        self.up = self.sock.exists()
        check(self.up, f'{self.name}: the launcher is up in desk mode')
        if self.up:
            until(self.state, lambda s: s.get('screen') in ('systems', 'games'))
            self.frames(2)

    def state(self):
        try:
            return ask(self.sock, 'state')
        except (OSError, ValueError):
            return {}

    def frames(self, n=2):
        """`n` frames drawn from now on, counted by the launcher itself
        (desk's wait-frames, answered at a present). Asked after a press, it
        is back only once the pass that read the press has drawn: the
        launcher's loop takes the socket's lines in order, the press before
        this, and counts a present of that pass or of a later one. A still
        screen draws a frame a second (its heartbeat), so this is never
        long, and a slow launcher only makes it longer. A launcher that has
        gone answers nothing, and whoever waits for its end says so; one
        that is there and draws no frame in FRAMES seconds hangs, and that
        is said here in its own words"""
        try:
            ask(self.sock, f'wait-frames {n}', timeout=FRAMES)
        except socket.timeout:
            check(False, f'{self.name}: the launcher drew no {n} frames in {FRAMES} s: it hangs')
        except (OSError, ValueError):
            pass

    def tap(self, key, n=2):
        """One press, and the frames that answer it. The button goes down
        and comes up by two lines the launcher's loop takes in the order
        they were sent (a press and a let-go in one pass are a press to
        every screen), never by desk's `tap`, whose let-go is a timer's on
        another thread: late on a busy computer, it came after the next
        press of the same button, which was then no press at all. What a
        press changes later than its own pass (a list read from the card,
        zystore's end) is waited for by what it changes (until)"""
        try:
            ask(self.sock, f'press {key}')
            ask(self.sock, f'release {key}')
        except socket.timeout:
            check(False, f'{self.name}: the launcher took no press of {key} in {FRAMES} s: it hangs')
            return
        except (OSError, ValueError):
            return
        self.frames(n)

    def message(self, key):
        """`key`, and the message it brings, until that has gone by itself:
        desk's `state` counts the messages that came and says whether one
        is up. Nothing is pressed to send it away: a press closes a message
        only while it is up, and the same press a moment later is the
        screen's under it (B on the shelf is the home), so which of the two
        it was would be the clock's to say"""
        had = self.state().get('messages', 0)
        self.tap(key)
        return until(self.state, lambda s: s.get('messages', 0) > had and not s.get('message'))

    def text(self):
        self.log.flush()
        return self.logpath.read_text(errors='replace')

    def running(self):
        return self.p.poll() is None

    def home(self):
        """Every system on the home, by walking it once round: their tags, as
        desk mode's state names the focused one"""
        names, first = [], None
        for _ in range(40):
            st = self.state()
            if st.get('screen') != 'systems':
                break
            if first is None:
                first = st['cursor']
            elif st['cursor'] == first:
                break
            names.append(st['focus'])
            was = st['cursor']
            self.tap('right')
            # a shelf of one entry goes nowhere: it is the whole walk (the
            # press's frames are drawn, so the cursor is where it put it)
            if self.state().get('cursor') == was:
                break
        return names

    def to_system(self, name):
        for _ in range(40):
            st = self.state()
            if st.get('screen') == 'systems' and st.get('focus') == name:
                return True
            was = st.get('cursor')
            self.tap('right')
            if self.state().get('cursor') == was:
                break
        return False

    def shelf(self, on='right'):
        """The shelf's entries in order, by walking it once round with `on`, the
        key that goes to the next entry: Right on covers, Down in the List,
        where Right jumps a letter"""
        names, first = [], None
        for _ in range(60):
            st = self.state()
            if st.get('screen') != 'games':
                break
            if first is None:
                first = st['cursor']
            elif st['cursor'] == first:
                break
            names.append(st['focus'])
            was = st['cursor']
            self.tap(on)
            # a shelf of one entry goes nowhere: it is the whole walk (the
            # press's frames are drawn, so the cursor is where it put it)
            if self.state().get('cursor') == was:
                break
        return names

    def to_entry(self, name):
        for _ in range(60):
            st = self.state()
            if st.get('screen') == 'games' and st.get('focus') == name:
                return True
            was = st.get('cursor')
            self.tap('right')
            if self.state().get('cursor') == was:
                break
        return False

    def end(self):
        if self.up and self.running():
            try:
                ask(self.sock, 'quit')
            except (OSError, ValueError):
                pass
            try:
                self.p.wait(timeout=CEILING)
            except subprocess.TimeoutExpired:
                self.p.kill()
        elif self.running():
            self.p.kill()
        self.log.close()
        try:
            self.sock.unlink()
        except OSError:
            pass


def lines_of(log):
    """The shelf as the launcher's log has it at its last read: {id: line}"""
    out = {}
    for l in log.splitlines():
        if l.startswith('apps: ') and ' "' in l:
            head, rest = l[6:].split(' "', 1)
            name, line = rest.split('" ', 1) if '" ' in rest else (rest.rstrip('"'), '')
            out[head] = (name, line.strip())
    return out


def tree(base):
    """Everything of the card that is the player's or an app's: not the
    launcher's own databases and flags, which it writes as it runs"""
    return sorted(str(p.relative_to(base)) for d in ('Apps', 'Books', 'Roms', 'Music')
                  for p in (base / d).rglob('*'))


# ---- the checks -------------------------------------------------------------

def home_order(tmp):
    # Start with a real library, then read its saved listings. The systems
    # deliberately have a different order on the two passes.
    base = tmp / 'home-order'
    env = card(base, 'apps', ('dice-tray',))
    cfg = base / 'ZyperOS/systems.cfg'
    rows = {r.split('|')[4]: r for r in (ROOT / 'config/systems.cfg').read_text().splitlines()
            if r.startswith('sys|')}
    cfg.write_text(''.join(rows[k] + '\n' for k in ('SFC', 'PRT', 'GB')))
    for folder, name in (('Roms/Ports', 'Sample.sh'), ('Music', 'Song.mp3'),
                         ('Pictures', 'Map.png'), ('Collections', 'Together.txt')):
        path = base / folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(b'/Roms/SNES/Example.sfc\n' if folder == 'Collections' else b'ID3')
    subprocess.run([str(BINARY), '--shot', str(base / 'first.png'), '--screen', 'systems'],
                   env=dict(env, ZYPEROS_HEADLESS='1'), check=True, capture_output=True)
    with contextlib.closing(sqlite3.connect(base / 'shared/.zyperos/library.db')) as lib, lib:
        lib.executemany('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)',
                        [('fav.SFC\tExample.sfc', '1'), ('fav.APPS\tdice-tray', '1'),
                         ('sess.1763000000.900.PRT\tSample.sh', '600\tquit')])
    for order, hidden, expected in (
            ('az', '', ['FAV', 'APPS', 'MP4', 'SHOT', 'PRT', 'RECENT', 'COLL', 'ALL', 'GB', 'SFC']),
            ('release', '', ['FAV', 'APPS', 'MP4', 'SHOT', 'PRT', 'RECENT', 'COLL', 'ALL', 'SFC', 'GB']),
            ('az', 'PRT,SFC,SHOT', ['FAV', 'APPS', 'MP4', 'RECENT', 'COLL', 'ALL', 'GB'])):
        with contextlib.closing(sqlite3.connect(base / 'userdata/zyperos.db')) as dev, dev:
            dev.executemany('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)',
                            [('systems.order', order), ('home.all', 'on'), ('home.hidden', hidden),
                             ('home', 'spotlight'), ('sort.GB', 'played'), ('sort.SFC', 'added')])
        (base / 'ZyperOS/.last').write_text('GB\nExample.gb\n\n')
        d = Desk(base, env, 'order-' + order + ('-hidden' if hidden else ''))
        if d.up:
            check(d.state().get('focus') == 'GB' and d.state().get('cursor') == expected.index('GB'),
                  f'{order}: saved Game Boy selected by tag')
            if order == 'release':
                check('shelves from it' in d.text(), 'release order reads the saved library')
            check(d.to_system('FAV') and d.state().get('cursor') == 0, 'Favorites leads the row')
            actual = d.home()
            check(actual == expected, f'{order} hidden={hidden} Home order {actual}')
            for key, index in (('r1', 3), ('l1', 0), ('l1', -3), ('r1', 0)):
                d.tap(key)
                check(d.state().get('focus') == expected[index], f'{key} goes to {expected[index]}')
            if hidden:
                check(d.to_system('RECENT'), 'Recents stays when Ports is hidden')
                d.tap('a')
                state = until(d.state, lambda s: s.get('screen') == 'games')
                check(state.get('screen') == 'games' and 'Sample' in d.shelf(),
                      'Recents still resolves the hidden port')
        d.end()

        with contextlib.closing(sqlite3.connect(base / 'userdata/zyperos.db')) as dev:
            values = dict(dev.execute("SELECT key, value FROM settings"))
            check(values['sort.GB'] == 'played' and values['sort.SFC'] == 'added' and
                  values['home.hidden'] == hidden and values['systems.order'] == order,
                  'the display order preserves hidden shelves and sort choices')

    base = tmp / 'only-media'
    env = card(base, 'usbdrive', games=False)
    (base / 'Music').mkdir(exist_ok=True)
    (base / 'Music/Light.mp3').write_bytes(b'ID3')
    d = Desk(base, env, 'only-media')
    if d.up:
        check(d.home() == ['MP4'], 'only media gives just MP4')
        for key in ('l1', 'r1', 'up', 'down'):
            d.tap(key)
            check(d.state().get('focus') == 'MP4', f'{key} stays on the only shelf')
    d.end()


def run_checks(tmp):
    home_order(tmp)
    # 1. An image that starts no apps: no Apps, whatever the card holds
    base = tmp / 'no-apps'
    env = card(base, 'usbdrive', ('block-drop', 'dice-tray'))
    d = Desk(base, env, 'no-apps')
    if d.up:
        check('APPS' not in d.home(), 'an image whose has line names no apps: no Apps on the home')
        check('scan: Apps' not in d.text(), 'and its card\'s Apps folder is not read')
    d.end()

    # ...and a handheld that starts none yet, as launch.sh says it: Apps on
    # the home, its one page behind it, and nothing behind that. A stand-in
    # zystore and zyapp write a line when they are run
    base = tmp / 'closed'
    env = card(base, 'usbdrive apps-closed', ('block-drop', ('raw-app', dict(words=False))))
    for name in ('ZYPEROS_ZYSTORE', 'ZYPEROS_ZYAPP'):
        prog = base / name.lower()
        prog.write_text(f'#!/bin/sh\necho "$0 $@" >> "{base}/ran"\nexit 1\n')
        prog.chmod(0o755)
        env[name] = str(prog)
    d = Desk(base, env, 'closed')
    if d.up:
        home = d.home()
        check(home.count('APPS') == 1, f'a has line that says apps-closed: Apps is on the home ({home})')
        check('apps: block-drop' not in d.text() and 'apps: raw-app' not in d.text(),
              'and its card\'s Apps folder is not read')
        check(d.to_system('APPS'), 'the home reaches it')
        for key, leave in (('a', 'b'), ('a', 'menu')):
            d.tap(key)
            st = until(d.state, lambda s: s.get('screen') == 'store closed')
            check(st.get('screen') == 'store closed', f'A opens the page that says so ({st.get("screen")})')
            # it draws as its lock moves (14 of the loop's 32 steps of
            # 80 ms) and once a second, not every pass of its loop: 24
            # frames are 2 s and more, where 60 a second made them in 0.4.
            # A slow computer only makes it longer
            began = time.time()
            d.frames(24)
            took = time.time() - began
            check(took > 1.2, f'at rest it draws when its picture changes: 24 frames took {took:.1f} s')
            for other in ('a', 'x', 'y', 'l1', 'r1', 'left', 'down'):
                d.tap(other)
            st = d.state()
            check(st.get('screen') == 'store closed' and d.running(),
                  f'A, X, Y, L1, R1 and the d-pad do nothing on it ({st.get("screen")})')
            d.tap(leave)
            st = until(d.state, lambda s: s.get('screen') == 'systems')
            check(st.get('screen') == 'systems' and st.get('focus') == 'APPS',
                  f'{leave.upper()} goes back to the home, on Apps ({st.get("screen")}, {st.get("focus")})')
        # past the moment of the work that waits (ZYPEROS_LATE_WORK_MS)
        time.sleep(1)
        d.frames()
        ran = (base / 'ran').read_text() if (base / 'ran').exists() else ''
        check(not ran and 'store: opened' not in d.text() and not (base / 'flags/zyperos_app').exists(),
              f'no list was asked for, no program run and no app requested, in all of that ({ran!r})')
    d.end()

    # ...the launcher back from the start that found it out: an app was asked
    # for, the kernel's first answer was no, and the port's return and the
    # place kept name the Apps shelf. The home, never the shelf with Get Apps
    at(base, 'block-drop')
    (base / 'flags/zyperos_port_return').touch()
    d = Desk(base, env, 'closed-back')
    if d.up:
        st = d.state()
        check(st.get('screen') == 'systems' and st.get('focus') == 'APPS',
              f'back from an app that was not started, with apps-closed: the home, on Apps ({st.get("screen")}, {st.get("focus")})')
        check(not (base / 'flags/zyperos_port_return').exists(), 'and the return is taken, not left for the next start')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'store closed')
        check(st.get('screen') == 'store closed', f'A there opens the page that says so ({st.get("screen")})')
        time.sleep(1)
        ran = (base / 'ran').read_text() if (base / 'ran').exists() else ''
        check(not ran and 'store: opened' not in d.text(), f'and asks for no list ({ran!r})')
    d.end()

    # ...and with no game on the card. Apps is no game, closed or with the
    # store's entry alone: the empty home stays, with its steps to copy
    # games, and it looks at Roms every two seconds (empty_watch), which it
    # does on the empty home alone, so a game copied in is found
    for name, has in (('closed-empty', 'usbdrive apps-closed'), ('store-empty', 'apps store')):
        base = tmp / name
        env = card(base, has, games=False)
        d = Desk(base, env, name)
        if d.up:
            check('Apps ' in d.text() and d.state().get('focus') == 'APPS', f'{name}: Apps is there ({d.state()})')
            f = next(l for l in (base / 'ZyperOS/systems.cfg').read_text().splitlines() if l.startswith('sys|')).split('|')
            (base / 'Roms' / f[2]).mkdir(parents=True, exist_ok=True)
            (base / 'Roms' / f[2] / ('Example.' + f[7].split(',')[0])).touch()
            until(d.text, lambda t: f'scan: {f[2]:<16} 1 game' in t)
            check(f'scan: {f[2]:<16} 1 game' in d.text(),
                  f'{name}: a card with no game has the empty home, which finds the game copied in')
        d.end()

    # ...and with every system that has games off the home: Apps does not
    # stand for them, and they are shown (show_off_systems)
    base = tmp / 'closed-off'
    env = card(base, 'usbdrive apps-closed')
    tags = [l.split('|')[4] for l in (base / 'ZyperOS/systems.cfg').read_text().splitlines()]
    with contextlib.closing(sqlite3.connect(base / 'userdata/zyperos.db')) as dev, dev:
        dev.execute('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)', ('home.hidden', ','.join(tags)))
    d = Desk(base, env, 'closed-off')
    if d.up:
        home = d.home()
        check(all(t in home for t in tags) and 'APPS' in home,
              f'every system off the home and apps-closed: the systems are back on it ({home})')
    d.end()

    # 2. A card with no app, an image with no store: no Apps
    base = tmp / 'none'
    env = card(base, 'apps')
    (base / 'Apps/.store').mkdir(parents=True)
    d = Desk(base, env, 'none')
    if d.up:
        check('APPS' not in d.home(), 'a card with no app and no store: no Apps on the home')
    d.end()

    # 3. The states, the order, the lines, the hostile names
    base = tmp / 'states'
    env = states_card(base)
    hostile(base)
    (base / 'Music').mkdir()
    (base / 'Music/Song.mp3').write_bytes(b'ID3')
    (base / 'Pictures').mkdir()
    (base / 'Pictures/World Map.png').write_bytes(b'not read here')
    d = Desk(base, env, 'states')
    if d.up:
        home = d.home()
        check('APPS' in home, f'Apps is on the home ({home})')
        # by their places: the home goes round, so its first shelf is beside its last too
        shelf_at = {tag: d.state().get('cursor') for tag in ('APPS', 'MP4', 'SHOT') if d.to_system(tag)}
        check(len(shelf_at) == 3 and shelf_at['APPS'] + 1 == shelf_at['MP4'],
              f'right before MP4 ({home}, {shelf_at})')
        check(len(shelf_at) == 3 and shelf_at['MP4'] + 1 == shelf_at['SHOT'] == 2,
              f'and Album after MP4, before the systems ({home}, {shelf_at})')
        check(d.to_system('APPS'), 'the home reaches Apps')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'games')
        names = d.shelf()
        want = ['bent-pack', 'Block Drop', 'Dice Tray', 'Lap Timer', 'Moss Quest', 'Old Game', 'Page Turner']
        check(sorted(names) == sorted(want) and len(names) == 7, f'the shelf has the seven apps and nothing else ({names})')
        first = names.index('bent-pack') if 'bent-pack' in names else 0
        check(names[first:] + names[:first] == want, 'in their names\' order')
        log = d.text()
        lines = lines_of(log)
        check(lines.get('block-drop') == ('Block Drop', 'what "Puzzle game"'), 'Block Drop\'s line is what it is')
        check(lines.get('lap-timer', ('', ''))[1] == 'from-card', 'Lap Timer, pushed over the cable: From the card')
        check(lines.get('moss-quest', ('', ''))[1] == 'stopped', 'Moss Quest: Stopped')
        check(lines.get('bent-pack', ('', ''))[1] == 'broken', 'a manifest that does not read: Broken, by its id')
        check(lines.get('page-turner', ('', ''))[1] == 'update', 'Page Turner: Update')
        check(lines.get('old-game', ('', ''))[1] == 'left', 'Old Game: No longer in the store')
        check(not any(k in lines for k in ('a' * 200, 'Capital', 'link-app', 'no-pack', 'half-app', '.partial',
                                           '.store', '.runtimes', '..')),
              'never listed: a name of 200 letters, a capital, a link, a folder with no pack, the dot folders')
        check('folders of' in log and 'left out' in log, 'and the log says how many folders were left out')

        # A on a stopped app, and on a broken one
        for name, aid, why in (('Moss Quest', 'moss-quest', 'stopped'), ('bent-pack', 'bent-pack', 'broken')):
            check(d.to_entry(name), f'the shelf reaches {name}')
            st = d.message('a')
            check(d.running() and not (base / 'flags/zyperos_app').exists() and
                  not (base / 'flags/zyperos_port_played').exists(),
                  f'A on {name} ({why}): nothing is started, no request written')
            check(f'apps: {aid} not started: {why}' in d.text(), f'and it says why ({why})')
            check(st.get('screen') == 'games' and st.get('focus') == name,
                  f'its message goes by itself, and the shelf is where it was ({st.get("screen")}, {st.get("focus")})')

        # X on a pack that asks for the whole card: its row, with the others'
        check(d.to_entry('Lap Timer'), 'the shelf reaches Lap Timer')
        d.tap('x')
        st = until(d.state, lambda s: s.get('screen') == 'Lap Timer')
        rows, seen = [], set()
        for _ in range(12):
            st = d.state()
            if st.get('focus') in seen:
                break
            seen.add(st.get('focus'))
            rows.append(st.get('focus'))
            d.tap('down')
        check(rows == ['The whole card', 'Favorite', 'Remove App'],
              f'an app that asks for the whole card: Details has The whole card\'s row, with its reason, then Favorite '
              f'and Remove App ({rows})')
        d.tap('x')
        st = until(d.state, lambda s: s.get('screen') == 'games')
        check(st.get('screen') == 'games', f'X closes Details ({st.get("screen")})')
        # X: Details, and Remove App
        check(d.to_entry('Page Turner'), 'the shelf reaches Page Turner')
        data = base / 'Apps/page-turner/data'
        data.mkdir()
        (data / 'save.bin').write_bytes(b'x' * 4096)
        (base / 'Books').mkdir()
        (base / 'Books/novel.txt').write_text('the player\'s own')
        (data / 'last-book').symlink_to('../../../Books/novel.txt')
        (data / 'shelf').symlink_to('../../../Books', target_is_directory=True)
        before = tree(base)
        d.tap('x')
        st = until(d.state, lambda s: s.get('screen') == 'Page Turner')
        check(st.get('screen') == 'Page Turner', f'X opens Details ({st.get("screen")}, {st.get("focus")})')
        rows, seen = [], set()
        for _ in range(12):
            st = d.state()
            if st.get('focus') in seen:
                break
            seen.add(st.get('focus'))
            rows.append(st.get('focus'))
            d.tap('down')
        check(rows == ['The internet', 'Favorite', 'Remove App'],
              f'the cursor has its rows that do something: a thing it asks for with its reason, Favorite, and '
              f'Remove App last ({rows})')
        for _ in range(12):
            if d.state().get('focus') == 'Remove App':
                break
            d.tap('down')
        check(d.state().get('focus') == 'Remove App', 'the cursor reaches Remove App')
        # The question: B is Cancel. The question up is its heading with the
        # cursor on Cancel; the details back are their row under the cursor
        def asked(s):
            return s.get('screen') == 'Remove App' and s.get('focus') == 'Cancel'

        def details(s):
            return s.get('screen') == 'Page Turner' and s.get('focus') == 'Remove App'
        d.tap('a')
        st = until(d.state, asked)
        check(asked(st), f'A on Remove App asks, the cursor on Cancel ({st.get("screen")}, {st.get("focus")})')
        d.tap('b')
        st = until(d.state, details)
        d.frames()
        check(tree(base) == before, 'Remove App, then Cancel: the card is as it was')
        check(details(st), 'and the details are still there')
        # A on Cancel, where the cursor starts, is Cancel too
        d.tap('a')
        until(d.state, asked)
        d.tap('a')
        until(d.state, details)
        d.frames()
        check(tree(base) == before, 'A with the cursor where it starts is Cancel: nothing removed')
        # Remove: Right, then A
        d.tap('a')
        until(d.state, asked)
        d.tap('right')
        st = d.message('a')             # "Removed.", which goes by itself
        gone = until(lambda: not (base / 'Apps/page-turner').exists(), lambda g: g)
        check(gone, 'Remove App, then Remove: the app\'s folder is gone, its saves with it')
        after = tree(base)
        lost = [p for p in before if p not in after and not p.startswith('Apps/page-turner')]
        check(not lost, f'and nothing else went ({lost[:4]})')
        check((base / 'Books/novel.txt').read_text() == 'the player\'s own',
              'the card folder it named stays, and the file its saves linked to')
        check((base / 'Apps/link-app').is_symlink() and (base / 'Apps/dice-tray/app.zyper').exists() and
              (base / 'Apps' / ('a' * 200)).exists() and (base / 'Apps/.store/state-2.txt').exists(),
              'the link, the app it points at, the long name and the store\'s files stay')
        check(st.get('screen') == 'games' and st.get('focus') != 'Page Turner',
              f'the shelf goes on without it, in place ({st.get("screen")}, {st.get("focus")})')
        names = d.shelf()
        check('Page Turner' not in names and len(names) == 6, f'six apps are left on it ({names})')

        # A on an app that starts
        check(d.to_entry('Dice Tray'), 'the shelf reaches Dice Tray')
        d.tap('a')
        try:
            d.p.wait(timeout=CEILING)
        except subprocess.TimeoutExpired:
            pass
        check(not d.running(), 'A on Dice Tray: the launcher steps aside')
        req = base / 'flags/zyperos_app'
        check(req.exists() and req.read_text().split('\t')[0] == 'dice-tray',
              'its request names the app for launch.sh')
        note = base / 'flags/zyperos_port_played'
        check(note.exists() and note.read_text().rstrip('\n').split('\t')[3:] == ['APPS', 'dice-tray'],
              'its play is handed over as a port\'s, under APPS and its id')
        check((base / 'flags/zyperos_port_return').exists(), 'and the shelf comes back on it (the port\'s return)')
        last = (base / 'ZyperOS/.last').read_text().split('\n')
        check(last[:2] == ['APPS', 'dice-tray'], f'the place kept is the app on its shelf ({last[:2]})')
    d.end()

    # 3b. Back from it: closed as launch.sh closes a port's play, on Recents
    if (base / 'flags/zyperos_port_played').exists():
        r = subprocess.run([str(BINARY), '--port-played'], env=dict(env, ZYPEROS_HEADLESS='1'),
                           capture_output=True, text=True)
        check(r.returncode == 0 and not (base / 'flags/zyperos_port_played').exists(),
              '--port-played closes the app\'s play')
        d = Desk(base, env, 'back')
        if d.up:
            st = until(d.state, lambda s: s.get('screen') == 'games')
            check(st.get('screen') == 'games' and st.get('focus') == 'Dice Tray',
                  f'the launcher comes back on the app on its shelf ({st.get("screen")}, {st.get("focus")})')
            d.tap('b')
            home = d.home()
            check('RECENT' in home, f'and the app played is on Recents ({home})')
        d.end()

    # 4. No manifest yet: by its id; with a zyapp, asked for, by its name
    base = tmp / 'extract'
    env = card(base, 'apps', (('lap-timer', dict(words=False)),))
    donor = tmp / 'donor'
    app(donor, 'lap-timer')
    fake = base / 'zyapp'
    fake.write_text('#!/bin/sh\n# a stand-in for zyapp extract PACK DIR\n'
                    f'echo "$@" >> "{base}/zyapp.calls"\n'
                    f'[ "$1" = extract ] || exit 125\ncp "{donor}/Apps/lap-timer/zyper.manifest" '
                    f'"{donor}/Apps/lap-timer/icon.png" "$3/"\n')
    fake.chmod(0o755)
    d = Desk(base, env, 'by-id')
    if d.up:
        check(d.to_system('APPS'), 'an app with no manifest: Apps is on the home')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'games')
        check(st.get('focus') == 'lap-timer', f'with no zyapp it shows by its id ({st.get("focus")})')
    d.end()
    # A release candidate that is open for its first test alone: no pack is
    # asked for its files, which would mount it
    first = tmp / 'first'
    env1 = card(first, 'apps-first apps', (('lap-timer', dict(words=False)),))
    asked = first / 'zyapp.calls'
    other = first / 'zyapp'
    other.write_text(f'#!/bin/sh\necho "$@" >> "{asked}"\nexit 1\n')
    other.chmod(0o755)
    d = Desk(first, dict(env1, ZYPEROS_ZYAPP=str(other)), 'first')
    if d.up:
        # past the moment of the work that waits (ZYPEROS_LATE_WORK_MS)
        time.sleep(2)
        check(not asked.exists(), 'with the word apps-first no pack is asked for its files')
        check(d.to_system('APPS'), 'and Apps is on the home')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'games')
        check(st.get('focus') == 'lap-timer', f'with the app on its shelf by its id ({st.get("focus")})')
    d.end()
    # The real wait first (work that can wait begins ten seconds after the
    # home's first frame, src/latework.h): a launcher with no shorter wait
    # named, looked at as soon as its home is up, and ended
    d = Desk(base, real_wait(dict(env, ZYPEROS_ZYAPP=str(fake))), 'extract')
    if d.up:
        early = (base / 'zyapp.calls').read_text() if (base / 'zyapp.calls').exists() else ''
        check(early == '', f'with the home just drawn, no zyapp was started for its files: they wait for their '
                           f'moment, and it shows by its id until then ({early!r})')
    d.end()
    # Then one with the short wait that card() names for every launcher
    d = Desk(base, dict(env, ZYPEROS_ZYAPP=str(fake)), 'extract')
    if d.up:
        got = until(lambda: lines_of(d.text()).get('lap-timer', ('', ''))[0], lambda n: n == 'Lap Timer')
        check(got == 'Lap Timer', f'with a zyapp its files are asked for, and it shows by its name ({got})')
        calls = (base / 'zyapp.calls').read_text().split('\n') if (base / 'zyapp.calls').exists() else []
        check(len([c for c in calls if c]) == 1 and calls[0] ==
              f'extract {base}/Apps/lap-timer/app.zyper {base}/Apps/lap-timer',
              f'zyapp extract <pack> <its folder>, once ({calls})')
        check(d.to_system('APPS'), 'Apps is still on the home')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'games' and s.get('focus') == 'Lap Timer')
        check(st.get('focus') == 'Lap Timer', 'the shelf has it by its name')
    d.end()

    # 5. A store: an empty Apps has Get Apps alone
    base = tmp / 'store'
    env = card(base, 'apps store')
    d = Desk(base, env, 'store')
    if d.up:
        check(d.to_system('APPS'), 'with a store, a card with no app has Apps on the home')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'games')
        check(st.get('focus') == 'Get Apps' and d.shelf() == ['Get Apps'], 'its one entry is Get Apps')
        d.tap('x')
        check(d.state().get('screen') == 'games', 'X on it opens nothing: the store\'s entry has no Details')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'store nostore')
        check(d.running() and not (base / 'flags/zyperos_app').exists() and st.get('screen') == 'store nostore' and
              'this system has no zystore' in d.text(),
              f'A on it opens the store, which says a system with no zystore has none ({st.get("screen")})')
        d.tap('b')
        st = until(d.state, lambda s: s.get('screen') == 'games')
        check(st.get('focus') == 'Get Apps', 'and B is back on Get Apps')
    d.end()
    base = tmp / 'store-first'
    env = card(base, 'apps store', ('block-drop', 'dice-tray'), 'dice-tray update 2.0.0\n')
    d = Desk(base, env, 'store-first')
    if d.up:
        d.to_system('APPS')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'games')
        names = d.shelf()
        first = names.index('Get Apps') if 'Get Apps' in names else 0
        check(names[first:] + names[:first] == ['Get Apps', 'Block Drop', 'Dice Tray'],
              f'with apps, Get Apps is the shelf\'s first entry ({names})')
    d.end()


    # 6. An icon that is no icon, and a stop whose line is faulty
    base = tmp / 'faults'
    env = card(base, 'apps', ('big-icon', 'jpeg-icon', 'dice-tray'),
               'dice-tray update 2.0.0\ndice-tray stopped  a text that is none\n')
    head = b'\x89PNG\r\n\x1a\n' + struct.pack('>I', 13) + b'IHDR' + struct.pack('>II', 30000, 30000)
    (base / 'Apps/big-icon/icon.png').write_bytes(head + bytes(200))
    (base / 'Apps/jpeg-icon/icon.png').write_bytes(b'\xff\xd8\xff\xe0\x00\x10JFIF\x00\x01' + bytes(200))
    d = Desk(base, env, 'faults')
    if d.up:
        check(d.to_system('APPS'), 'a card with two icons that are none: Apps is on the home')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'games')
        names = d.shelf()
        check(sorted(names) == ['Big Icon', 'Dice Tray', 'Jpeg Icon'], f'its three apps are on the shelf ({names})')
        log = until(d.text, lambda t: 'big-icon/icon.png refused' in t and 'jpeg-icon/icon.png refused' in t)
        check('big-icon/icon.png refused: a size no icon has' in log,
              'an icon whose header says 30000 by 30000 is refused from its header')
        check('jpeg-icon/icon.png refused: no PNG' in log, 'a JPEG named icon.png is refused')
        check(d.running(), 'and the launcher goes on, a plain plate for each')
        check(lines_of(log).get('dice-tray', ('', ''))[1] == 'stopped',
              'an update, then a stop whose text is none: the shelf says Stopped')
        check(d.to_entry('Dice Tray'), 'the shelf reaches Dice Tray')
        d.message('a')
        check(d.running() and not (base / 'flags/zyperos_app').exists() and
              'apps: dice-tray not started: stopped' in d.text(), 'and A on it starts nothing')
    d.end()
    (base / 'Apps/.store/state-2.txt').write_bytes(b'dice-tray stopped\n' + b'x' * (64 * 1024))
    d = Desk(base, env, 'unread')
    if d.up:
        check('state-2.txt is there and cannot be read' in d.text(),
              'a state file over its size is not read, and the log says so')
    d.end()

    # All Games beside Apps. Its view has no list of its own: the game under
    # the cursor is read through the view (sv_game), and a read of the
    # view's list there is a read of nothing. So every key that the Apps
    # shelf also looks at is pressed on All Games, with apps on the card
    # and the store's entry on the Apps shelf, and the launcher must go on.
    base = tmp / 'all-games'
    env = card(base, 'apps store', ('block-drop', 'dice-tray'))
    # The menu writes this setting the first time it is changed, so a new card
    # has none for --set to change
    with contextlib.closing(sqlite3.connect(base / 'userdata/zyperos.db')) as dev, dev:
        dev.execute('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)', ('home.all', 'on'))
    d = Desk(base, env, 'all-games')
    if d.up:
        home = d.home()
        check('ALL' in home and 'APPS' in home, f'All Games and Apps are both on the home ({home})')
        check(d.to_system('ALL'), 'the home reaches All Games')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'games')
        check(d.running() and st.get('screen') == 'games', f'A opens All Games, and the launcher goes on ({st.get("screen")})')
        # All Games opens as the List, unlike the shelves above
        names = d.shelf('down')
        check(names == ['Example', 'Example'], f'All Games lists the two games, and no app or store entry ({names})')
        for key in ('right', 'left', 'y', 'y', 'l1', 'r1'):
            d.tap(key)
            if not d.running():
                break
        check(d.running(), 'each key the Apps shelf also reads, pressed on a game of All Games: the launcher goes on')
        check(d.state().get('screen') == 'games', f'and it is still on the shelf ({d.state().get("screen")})')
        d.tap('x')
        st = until(d.state, lambda s: s.get('screen') != 'games')
        check(d.running() and st.get('screen') not in ('games', None), f'X opens the game\'s Details there ({st.get("screen")})')
        d.tap('b')
        st = until(d.state, lambda s: s.get('screen') == 'games')
        check(st.get('screen') == 'games', f'B closes them ({st.get("screen")})')
        d.tap('b')
        until(d.state, lambda s: s.get('screen') == 'systems')
        check(d.to_system('APPS'), 'back on the home, Apps is reached')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'games')
        names = d.shelf()
        check(d.running() and 'Block Drop' in names and 'Dice Tray' in names and 'Example' not in names,
              f'and the Apps shelf has its apps and no game, with All Games on ({names})')
    d.end()


# ---- the pictures -------------------------------------------------------------

def shot(env, out, *args):
    r = subprocess.run([str(BINARY), '--shot', str(out), *args], env=dict(env, ZYPEROS_HEADLESS='1'),
                       capture_output=True, text=True)
    ok = r.returncode == 0 and out.exists()
    if not ok:
        print(f'  FAIL shot {out.name}: {r.stderr[-400:]}')
        fails.append(f'shot {out.name}')
    return ok


def at(base, aid):
    (base / 'ZyperOS/.last').write_text(f'APPS\n{aid}\n')


def run_shots(tmp, outdir):
    outdir.mkdir(parents=True, exist_ok=True)
    three = tmp / 'three'
    env3 = card(three, 'apps', ('block-drop', 'dice-tray', ('lap-timer', dict(from_card=True))))
    states = tmp / 'states'
    envs = states_card(states)
    store = tmp / 'store'
    envst = card(store, 'apps store')
    storef = tmp / 'store-apps'
    envsf = card(storef, 'apps store', ('block-drop', 'dice-tray', 'page-turner'), 'page-turner update 2.5.0\n'
                 'dice-tray update 1.1.0\n')
    n = 0
    for dev in ('pixel2', 'smartpro', 'r36splus'):
        for theme in ('light', 'dark'):
            common = ('--device', dev, '--theme', theme)
            tag = f'{dev}-{theme}'

            def take(name, env, base, aid, *more):
                nonlocal n
                at(base, aid)
                n += shot(env, outdir / f'{name}-{tag}.png', '--screen', 'games', *more, *common)
            take('home', env3, three, 'dice-tray', '--screen', 'systems')
            take('shelf', env3, three, 'dice-tray')
            take('shelf-grid', env3, three, 'dice-tray', '--view', 'grid')
            take('shelf-list', env3, three, 'dice-tray', '--view', 'list')
            take('shelf-from-card', env3, three, 'lap-timer')
            take('details', env3, three, 'block-drop', '--info')
            take('details-remove', env3, three, 'block-drop', '--info-delete')
            take('remove-ask', env3, three, 'dice-tray', '--delete-ask')
            take('remove-ask-folder', envs, states, 'page-turner', '--delete-ask')
            take('stopped', envs, states, 'moss-quest')
            take('broken', envs, states, BROKEN)
            take('update', envs, states, 'page-turner')
            take('left', envs, states, 'old-game')
            take('states-grid', envs, states, 'moss-quest', '--view', 'grid')
            take('states-list', envs, states, 'moss-quest', '--view', 'list')
            take('details-broken', envs, states, BROKEN, '--info')
            take('store-empty', envst, store, '.store')
            take('store-first', envsf, storef, '.store')
    print(f'apps-shelf: {n} pictures in {outdir}')


def main():
    if not BINARY.exists():
        print(f'apps-shelf: {BINARY} is not built (make native)')
        return 1
    tmp = Path(scratch.folder('zyperos-apps-shelf-'))
    try:
        if len(sys.argv) > 2 and sys.argv[1] == '--shots':
            run_shots(tmp, Path(sys.argv[2]))
        else:
            run_checks(tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'apps-shelf: {len(fails)} FAILED')
        return 1
    print('apps-shelf: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
