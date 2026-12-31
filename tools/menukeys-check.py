#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-menukeys: MENU's chords on every screen (src/menukeys.h, DESIGN.md
11.61) as a player meets them, in desk mode (src/device/desk.h) in SDL's
dummy window, over its control socket, on a shelf.

MENU held and L1 pressed saves the screen to Screenshots/ZyperOS on the card,
a PNG at the drawing's size, and MENU let go after it opens nothing; the shot
is in Album, where it opens whole and is deleted with X; MENU
tapped alone still opens the menu, as it is let go. MENU held and L2 pressed
locks: SELECT+START held for less than Hold to Unlock keeps it locked, held
past it unlocks. MENU > System > Hotkeys' footer says what the row under
the cursor is; MENU's capture keeps MENU's glyph as its screen leaves;
Hold to Unlock at 0.5 s opens the lock in less than a second; and a lock
asked for with no chord, as a tile does, is the same one. And the
tutorial, pressed through to its lock lessons: MENU+L2 locks only the stage,
SELECT+START held opens it, and Music takes SELECT alone. And in a game:
RUN carries menukeys= to Diatom, and its PAUSED for=lock locks the
handheld over the paused game until SELECT+START opens it (RESUME). The
landscape replaces the paused frame whether Diatom sent a preview or not.
PAUSED for=quick opens the sheet with no menu to close, unlike MENU again.
build-native/zyperos must be built (make native)."""
import json
import os
import re
import shutil
import socket
import sqlite3
import struct
import subprocess
import sys
import tempfile
import time
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
BINARY = ROOT / 'build-native/zyperos'
GAMES = ['Alpha', 'Bravo', 'Charlie']
fails = []
# Far beyond the slowest computer's answer: reached only when it never comes
CEILING = 30
# A tutorial step takes no press in its first moments (src/tour.c): this long
# after its line in the log they are over
DEAF = int(re.search(r'^#define DEAF_MS +(\d+)', (ROOT / 'src/tour.c').read_text(), re.M)[1]) / 1000 + 0.01


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)
    return ok


def ask(sock, line, timeout=10):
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


def put(sock, line):
    """`line` sent, its answer not waited for: one the launcher reads only
    after a game it went back to, at the next lock"""
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(str(sock))
    s.sendall((line + '\n').encode())
    s.close()


def until(get, ok, secs=5.0):
    end = time.time() + secs
    got = get()
    while not ok(got) and time.time() < end:
        time.sleep(0.1)
        got = get()
    return got


def until_step(get, ok, p):
    """until's wait for the launcher `p`'s next step, taken by its own clock
    or frames: as long as a loaded machine takes to come to it, ended only
    by the step or the launcher's end. A wall-clock limit there is a guess
    at the load, and the machine that runs the check decides the time."""
    got = get()
    while not ok(got) and p.poll() is None:
        time.sleep(0.1)
        got = get()
    return got


def went(sock, key, field):
    """`key` tapped, then a wait for what it does: the state's `field` (the
    panel drawn last, src/menu_runner.c) other than it was. A state read a
    fixed time after a tap can come before the frame that takes it, and a
    walk counted on it tapped again and went past its row (on a slow CI
    runner System > Hotkeys landed on About, a tab further on). And the key
    seen let go: a tap of one still down is no new press"""
    was = ask(sock, 'state').get(field)
    ask(sock, f'tap {key} 40')
    got = until(lambda: ask(sock, 'state').get(field), lambda v: v != was, 10.0)
    reads(sock, [])
    return got


def reads(sock, keys):
    """Until the launcher has read `keys` down and no other: a chord's next
    press sent before that can be read in the same late pass as its let-go"""
    return until(lambda: sorted(ask(sock, 'state').get('held', [])), lambda h: h == sorted(keys), CEILING)


def chord(sock, key):
    """MENU held, `key` tapped under it, MENU let go; each seen to be read"""
    ask(sock, 'press menu')
    reads(sock, ['menu'])
    ask(sock, f'press {key}')
    reads(sock, ['menu', key])
    ask(sock, f'release {key}')
    reads(sock, ['menu'])
    ask(sock, 'release menu')
    reads(sock, [])


def on(sock, screens):
    """The screen in front, once it is one of `screens` (its first frame
    drawn, so it takes presses: one sent before is let go by as the panel
    over it closes)"""
    return until(lambda: ask(sock, 'state').get('screen'), lambda x: x in screens, CEILING)


def setting(base, key):
    """`key` in the device's database while the launcher runs, None for none"""
    try:
        with closing(sqlite3.connect(f'file:{base / "userdata/zyperos.db"}?mode=ro', uri=True, timeout=5)) as db:
            row = db.execute('SELECT value FROM settings WHERE key=?', (key,)).fetchone()
    except sqlite3.Error:
        return None
    return row[0] if row else None


def png_size(path):
    with open(path, 'rb') as f:
        head = f.read(24)
    return struct.unpack('>II', head[16:24]) if head[:8] == b'\x89PNG\r\n\x1a\n' else None


def frames(sock, tmp, name, timeout=10):
    """The window as it is now, for a before and after"""
    f = tmp / f'{name}.png'
    ask(sock, f'shot {f}', timeout)
    return f


def green(png, top, bottom, left=0.0, right=1.0):
    """The share of a band of the shot (fractions of its height and width)
    that is the green frame, scrim.game over it or not"""
    from PIL import Image

    im = Image.open(png).convert('RGB')
    w, h = im.size
    band = im.crop((int(left * w), int(top * h), int(right * w), int(bottom * h)))
    px = list(band.getdata())[::7]
    return sum(1 for r, g, b in px if g > 25 and g > 2 * r + 8 and g > 2 * b + 8) / max(len(px), 1)


def lock_landscape(png):
    """The green game is hidden. The sky and the ground differ."""
    from PIL import Image
    im = Image.open(png).convert('RGB')
    w, h = im.size
    return (green(png, 0.80, 0.96) == 0 and
            im.getpixel((w // 2, h // 3)) != im.getpixel((w // 2, h - 5)) and
            len(im.crop((0, 0, w, h // 2)).getcolors(1000000)) > 12)


def preview_bmp(path, w, h):
    """A paused frame as Diatom writes its preview, a 24-bit BMP; all green"""
    row = bytes([0, 255, 0]) * w
    data = (row + b'\0' * ((4 - len(row) % 4) % 4)) * h
    path.write_bytes(b'BM' + struct.pack('<IHHI', 54 + len(data), 0, 0, 54) +
                     struct.pack('<IiiHHIIiiII', 40, w, h, 1, 24, 0, len(data), 2835, 2835, 0, 0) + data)


def apart(a, b):
    """How much of the screen differs between two shots, 0 to 1: the clock
    in the corner and the focused card's motion move a little on their own,
    a menu opening moves a great deal"""
    from PIL import Image, ImageChops

    x, y = Image.open(a).convert('RGB'), Image.open(b).convert('RGB')
    if x.size != y.size:
        return 1.0
    d = ImageChops.difference(x, y).convert('L').point(lambda v: 255 if v > 24 else 0)
    return d.histogram()[255] / (x.size[0] * x.size[1])


def tour(tmp, env):
    """The tutorial's lock lessons in desk mode, pressed through from the
    language step (the Pixel 2 test of 1.1.1-test.3): MENU+L2 in Lock the
    Screen locks nothing but the stage, and is its press; SELECT+START held
    past Hold to Unlock in Unlock the Screen is its press; and Music takes
    SELECT alone, a shoulder there a wrong press."""
    env = dict(env)
    sock = Path(tempfile.gettempdir()) / f'zyperos-mkcheck-tour-{os.getpid()}.sock'
    env['ZYPEROS_DESK_SOCK'] = str(sock)
    # the tutorial from its start, with Hold to Unlock back at 2 s
    subprocess.run([str(BINARY), '--set', 'tour.done=0'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([str(BINARY), '--set', 'menukeys='], env=env, check=True, stdout=subprocess.DEVNULL)
    logfile = tmp / 'tour.log'
    log = open(logfile, 'w')
    p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=log, stderr=subprocess.STDOUT)

    def step():
        said = [l for l in logfile.read_text().splitlines() if l.startswith('tour: the ') and l.endswith(' step')]
        return said[-1][len('tour: the '):-len(' step')] if said else None

    def to(name, secs=CEILING):
        """Until step `name` is on and takes a press; the step that is on"""
        until(step, lambda s: s == name or p.poll() is not None, secs)
        time.sleep(DEAF)
        return step()

    def tap(key):
        """A press, and the launcher seen to have acted on it"""
        ask(sock, f'tap {key} 40')
        reads(sock, [])
        ask(sock, 'wait-frames 2', CEILING)

    try:
        for _ in range(200):
            if sock.exists() or p.poll() is not None:
                break
            time.sleep(0.05)
        check(sock.exists(), 'the tutorial\'s control socket is up')
        if not sock.exists():
            return
        until(step, bool, CEILING)
        time.sleep(DEAF)
        for key, then in (('a', 'welcome'), ('a', 'move'), ('right', None), ('left', 'a'), ('a', 'b'),
                          ('b', 'x'), ('x', 'fav'), ('y', 'menu'), ('menu', 'quit')):
            tap(key)
            if then:
                to(then)
        tap('menu')
        tap('x')
        to('shot')
        chord(sock, 'l1')
        check(to('lock') == 'lock', f'pressed through Take a Screenshot to Lock the Screen ({step()})')
        chord(sock, 'l2')
        check(to('unlock') == 'unlock', f'MENU+L2 is the lock lesson\'s press ({step()})')
        check('lock: locked' not in logfile.read_text(),
              'and locks nothing but the stage: the launcher\'s lock never comes')
        ask(sock, 'press select+start')
        time.sleep(1.0)
        ask(sock, 'release select+start')
        time.sleep(0.6)
        check(step() == 'unlock' and 'tour: tour.done' in logfile.read_text(),
              'SELECT+START let go after 1 s: still locked')
        # Held until Music comes, then let go, as a player watching the bar
        # does: the launcher times the hold by its own frames, and a fixed
        # 2.4 s seen through frames 470 ms apart came out short of 2 s.
        ask(sock, 'press select+start')
        got = to('select')
        ask(sock, 'release select+start')
        check(got == 'select', f'held past Hold to Unlock: the unlock lesson\'s press, and Quick Settings comes ({got})')
        # a line of the lock's own, not the clock's ("clock: auto zone ...")
        check(not any(l.startswith('lock: ') for l in logfile.read_text().splitlines()),
              'and the launcher was never locked or unlocked')
        for key in ('l1', 'l2', 'r2'):
            ask(sock, f'tap {key} 40')
            time.sleep(1.3)
            check(step() == 'select', f'{key.upper()} in Quick Settings is no right answer: it still waits for SELECT')
        ask(sock, 'tap select 40')
        check(to('quick') == 'quick', f'SELECT leads to the game exercise ({step()})')
        for key in ('menu', 'menu', 'b', 'b'):
            tap(key)
        check(to('vol') == 'vol', f'MENU twice and B twice lead to Volume ({step()})')
    finally:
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
        if fails:
            print(logfile.read_text()[-2000:])


# Auto Off's time in the rows of a lock that nobody opens
OFF_S = 5


def off_under_lock(sock, diatom, logfile, p, flags, why, where):
    """A lock asked for with the screen over a paused game about to go (both
    keys wait in desk mode's queue while the game runs, and are read in the
    screen's first pass), then nobody: Auto Off stops the game, which saves,
    and turns the handheld off. The game never goes on under the lock or after
    it, and the light stays off."""
    ask(sock, 'wait-frames 8', timeout=None)
    ask(sock, 'tap b 40', timeout=None)
    until_step(lambda: diatom.words().count('RESUME'), lambda n: n >= 1, p)
    time.sleep(0.3)
    n = diatom.words().count('RESUME')
    put(sock, 'lock')
    if where == 'the menu closing':
        put(sock, 'press b')
    diatom.push('PAUSED' + (f'\tfor={why}' if why else ''))
    locked = until_step(lambda: 'lock: locked (Quick Settings' in logfile.read_text(), bool, p)
    check(locked and diatom.words().count('RESUME') == n, f'{where}: locked, and the game still paused')
    until_step(diatom.words, lambda w: 'STOP' in w or w.count('RESUME') > n, p)
    try:
        p.wait(timeout=30)
    except subprocess.TimeoutExpired:
        pass
    text = logfile.read_text()
    check('STOP' in diatom.words() and diatom.words().count('RESUME') == n,
          f'{where}: Auto Off under the lock stops the game, which never goes on')
    check(p.poll() is not None and (flags / 'zyperos_poweroff').exists() and 'lock: unlocked' not in text,
          f'{where}: and the handheld turns off, never unlocked')
    lights = [l for l in text.splitlines() if l.startswith('desk: backlight ')]
    check(lights and lights[-1].startswith('desk: backlight off'), f'{where}: dark at the end ({lights[-1:]})')


def in_game(tmp, off=None):
    """MENU's lock chord in a game, the launcher's half (Diatom's own is its
    test/hotkeys.py): RUN carries menukeys= with every game, and PAUSED
    for=lock from Diatom locks the handheld over the paused game, SELECT+
    START held opens it and the game goes on (RESUME). The real launcher in
    desk mode with a Diatom of the check's own on the resident's socket, as
    check-ingame-colors runs it: a game a power-off left running, so the
    start goes straight back into it with the menu up."""
    import importlib.machinery
    import threading

    def module(name, path):
        loader = importlib.machinery.SourceFileLoader(name, str(path))
        spec = importlib.util.spec_from_loader(name, loader)
        mod = importlib.util.module_from_spec(spec)
        loader.exec_module(mod)
        return mod

    import importlib.util
    gm = module('ingame_colors', ROOT / 'tools/ingame-colors-check.py')
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')

    class Diatom(gm.Diatom):
        """And a line of its own to the launcher, as a hotkey's pause is"""
        def __init__(self, path):
            self.conns = []
            super().__init__(path)

        def talk(self, c):
            self.conns.append(c)
            super().talk(c)

        def push(self, line):
            for c in list(self.conns):
                try:
                    c.sendall((line + '\n').encode())
                except OSError:
                    pass

    card = tmp / 'game-card'
    rs.demo_card(card, None, {'artwork': {}})
    desk.card_sounds(card)
    for kv in ('tour.done=1',) + ((f'autooff={OFF_S}',) if off else ()):
        subprocess.run([str(BINARY), '--set', kv], env=desk.card_env(card, None), check=True,
                       stdout=subprocess.DEVNULL)
    gm.game_left_running(card)
    sock = Path(tempfile.gettempdir()) / f'zyperos-mkcheck-game-{os.getpid()}.sock'
    dsock = Path(tempfile.gettempdir()) / f'zyperos-mkcheck-game-{os.getpid()}-d.sock'
    for f in (sock, dsock):
        if f.exists():
            f.unlink()
    (tmp / 'game-flags').mkdir(exist_ok=True)
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(tmp / 'game-flags'),
               ZYPEROS_CTL_DIR=str(tmp / 'game-ctl'), ZYPEROS_DIATOM_SOCKET=str(dsock),
               ZYPEROS_DIATOM_PIDFILE=str(tmp / 'game-diatom.pid'))
    env.pop('ZYPEROS_HEADLESS', None)
    diatom = Diatom(dsock)
    logfile = tmp / 'game.log'
    log = open(logfile, 'w')
    p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=log, stderr=subprocess.STDOUT)
    try:
        # Each wait for the launcher's next step is until_step's, and each
        # question to it waits for its answer (timeout None: a launcher that
        # ends closes the socket): 5 s for a game's RESUME after the lock
        # opened ran out on a CI runner
        until_step(lambda: sock.exists() and 'PAUSE' in diatom.words(), bool, p)
        check(sock.exists() and 'PAUSE' in diatom.words(), 'a game: the start goes back into it, the menu up')
        if not sock.exists():
            return
        if off:
            off_under_lock(sock, diatom, logfile, p, tmp / 'game-flags', *off)
            return
        run = [l for l in diatom.lines if l.startswith('RUN\t')]
        check(run and '\tmenukeys=shot:l1,lock:l2' in run[-1],
              f'RUN carries MENU\'s chords to Diatom: menukeys=shot:l1,lock:l2 ({run[-1][:60] if run else None}...)')
        check(run and '\tmenuquick=1' in run[-1], 'and menuquick=1: MENU+SELECT is Quick Settings (src/sheetdoor.h)')
        ask(sock, 'wait-frames 8', timeout=None)
        ask(sock, 'tap b 40', timeout=None)
        resumed = until_step(lambda: diatom.words().count('RESUME'), lambda n: n >= 1 or 'STOP' in diatom.words(), p)
        check(resumed >= 1, 'B closes the menu, the game goes on')
        time.sleep(0.3)
        diatom.push('PAUSED\tfor=lock')
        locked = until_step(lambda: "lock: locked (MENU's chord, over a game)" in logfile.read_text(), bool, p)
        check(locked, 'PAUSED for=lock: the handheld locks over the paused game')
        # No PREVIEW from this Diatom yet.
        until_step(lambda: ask(sock, 'state', timeout=None).get('lit'), lambda x: x is True, p)
        f = frames(sock, tmp, 'game-lock-ground', None)
        check(lock_landscape(f),
              'a landscape with no preview from Diatom')
        time.sleep(0.5)
        ask(sock, 'press select+start', timeout=None)
        time.sleep(1.0)
        ask(sock, 'release select+start', timeout=None)
        time.sleep(0.4)
        check(diatom.words().count('RESUME') == 1 and 'lock: unlocked' not in logfile.read_text(),
              'SELECT+START held 1 s: still locked, the game still paused')

        def hold_open(opens):
            """SELECT+START held until the lock opens (its `opens`th "lock:
            unlocked"), then let go, as a player watching the bar does; then
            the wait for the game to go on: RESUME, or STOP if the launcher
            ends it instead. The lock times the hold by its own frames
            (src/mp4lock.c), and a fixed 2.6 s seen through frames 880 ms
            apart came out at 1.8 s, short of Hold to Unlock's 2 s. Once the
            game goes on the launcher waits on it, and desk mode's socket
            with it, so the let-go is read only at the next lock and is not
            waited for. Both waits are until_step's: the 5 s they had in all
            ran out on a CI runner with the lock open and RESUME not sent
            yet, the hold's 2 s and the two frames of work after it
            (game_lock's gm_resume) stretched by the load."""
            ask(sock, 'press select+start', timeout=None)
            until_step(lambda: logfile.read_text().count('lock: unlocked'), lambda n: n >= opens, p)
            put(sock, 'release select+start')
            return until_step(lambda: diatom.words().count('RESUME'),
                              lambda n: n >= opens + 1 or 'STOP' in diatom.words(), p)

        back = hold_open(1)
        check('lock: unlocked' in logfile.read_text() and back >= 2,
              'held past Hold to Unlock: open, and the game goes on (RESUME)')
        # Locked again, Diatom's preview written before PAUSED as for its
        # menu: the lock over that frame, as the in-game menu is
        pv = tmp / 'game-preview.bmp'
        preview_bmp(pv, 320, 240)
        n = logfile.read_text().count("lock: locked (MENU's chord, over a game)")
        diatom.push(f'PREVIEW\tpath={pv}')
        diatom.push('PAUSED\tfor=lock')
        locked = until_step(lambda: logfile.read_text().count("lock: locked (MENU's chord, over a game)"),
                            lambda x: x > n, p)
        lit = until_step(lambda: ask(sock, 'state', timeout=None).get('lit'), lambda x: x is True, p)
        check(locked > n and lit is True
              and lock_landscape(frames(sock, tmp, 'game-lock-lit', None)),
              'the landscape hides Diatom\'s green preview')
        dark = until_step(lambda: ask(sock, 'state', timeout=None).get('lit'), lambda x: x is False, p)
        check(dark is False, 'then the screen dark, by itself, still locked')
        ask(sock, 'tap a 80', timeout=None)
        woke = until_step(lambda: ask(sock, 'state', timeout=None), lambda s: s.get('lit') is True and s.get('dim') is True, p)
        check(woke.get('lit') is True and lock_landscape(frames(sock, tmp, 'game-lock-again', None)),
              'a press while dark: the landscape again at the lowest rung')
        back = hold_open(2)
        check(back >= 3, 'held past Hold to Unlock: open again, and the game goes on (RESUME)')
        # A recording of the game stopped in its menu, which closes at once:
        # the end is said where the player then is
        n = diatom.words().count('RESUME')
        film = card / 'Screenshots/Super Nintendo/A Game.mp4'
        film.parent.mkdir(parents=True, exist_ok=True)
        film.write_bytes(b'')
        diatom.push('HOTKEY\tkey=rec')
        diatom.push('PAUSED')
        ask(sock, 'wait-frames 8', timeout=None)
        ask(sock, 'press menu', timeout=None)
        ask(sock, 'press l1', timeout=None)
        until_step(lambda: 'SETREC\tend=1' in diatom.lines, bool, p)
        # Read once Diatom has answered: B is the menu's next press
        for line in ('release l1', 'release menu', 'tap b 40'):
            put(sock, line)
        diatom.push(f'REC\tpath={film}')
        until_step(lambda: diatom.words().count('RESUME'), lambda x: x > n or 'STOP' in diatom.words(), p)
        words, lines = diatom.words(), list(diatom.lines)
        last = len(words) - 1 - words[::-1].index('RESUME')
        end = lines.index('SETREC\tend=1') if 'SETREC\tend=1' in lines else last
        said = [i for i, w in enumerate(words) if w == 'OVERLAY' and i > end]
        check(said and said[0] < last and 'said over the game: Recording saved / Screenshots/Super Nintendo'
              in logfile.read_text(), 'a recording stopped as the menu closes: "Recording saved" over the game')
        check(diatom.words().count('STOP') == 0, 'and the game was never stopped')

        # The direct shortcut and the menu use the same paused-game backdrop.
        # Switch paths on one renderer so the cached footer must change too.
        w = dw.Walk(sock, p, logfile)
        for direct, leave in ((True, 'b'), (False, 'menu'), (True, 'menu'), (True, 'select')):
            before = len(diatom.words())
            mark = len(w.text())
            diatom.push('PAUSED\tfor=quick' if direct else 'PAUSED')
            if not direct and not check(w.up('Game', 'Continue') and w.step('menu', dw.SHEET),
                                        'MENU over the game opens the sheet'):
                return
            if not check(w.up(dw.SHEET), 'the paused game has Quick Settings'):
                return
            labels = dw.drawn_lines(w.text()[mark:])
            check(('Close both' in labels) != direct, f'Close both only over a menu (direct={direct})')
            keep = os.environ.get('MENUKEYS_KEEP')
            if keep:
                ask(sock, 'wait-frames 20', CEILING)
                frames(sock, Path(keep), 'quick-direct' if direct else 'quick-menu')
            if not direct:
                if not check(w.step('b', 'Game', 'Continue') and 'RESUME' not in diatom.words()[before:],
                             'B returns to the same menu without resuming'):
                    return
                if not check(w.step('select', dw.SHEET), 'SELECT can reopen the sheet'):
                    return
            ask(sock, f'tap {leave} 40')
            done = dw.until(lambda: any(x in ('RESUME', 'STOP') for x in diatom.words()[before:]))
            sent = [x for x in diatom.words()[before:] if x in ('RESUME', 'STOP')]
            if not check(done and sent == ['RESUME'], f'{leave} from the sheet: one resume, no stop ({sent})'):
                return
    finally:
        try:
            ask(sock, 'quit', timeout=2)
            p.wait(timeout=10)
        except Exception:
            pass
        if p.poll() is None:
            p.kill()
            p.wait()
        log.close()
        diatom.close()
        for f in (sock, dsock):
            if f.exists():
                f.unlink()
        if fails:
            print(logfile.read_text()[-2000:])


def main():
    if not BINARY.is_file():
        print('check-menukeys: build-native/zyperos missing (make native)')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-mkcheck-'))
    base = tmp / 'card'
    for d in ('ZyperOS', 'Roms', 'userdata', 'shared', 'web'):
        (base / d).mkdir(parents=True)
    sfc = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
           if l.startswith('sys|') and l.split('|')[4] == 'SFC']
    (base / 'ZyperOS/systems.cfg').write_text(sfc[0] + '\n')
    (base / 'ZyperOS/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    folder = base / 'Roms' / sfc[0].split('|')[2]
    folder.mkdir(parents=True)
    for g in GAMES:
        (folder / f'{g}.sfc').touch()
    env = dict(os.environ, ZYPEROS_ROOT=str(base / 'ZyperOS'), ZYPEROS_CARD=str(base),
               ZYPEROS_ROMS=str(base / 'Roms'), ZYPEROS_USERDATA=str(base / 'userdata'),
               ZYPEROS_SHARED=str(base / 'shared'), ZYPEROS_WEB=str(base / 'web'),
               ZYPEROS_FONT=str(ROOT / 'design/fonts/menu.ttf'))
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    (base / 'ZyperOS/.last').write_text('SFC\nAlpha.sfc\n\n')
    sock = Path(tempfile.gettempdir()) / f'zyperos-mkcheck-{os.getpid()}.sock'
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(tmp / 'flags'),
               ZYPEROS_CTL_DIR=str(tmp / 'ctl'))
    (tmp / 'flags').mkdir()
    env.pop('ZYPEROS_HEADLESS', None)
    logfile = tmp / 'launcher.log'
    log = open(logfile, 'w')
    p = subprocess.Popen([str(BINARY), '--device', 'brick'], env=env, stdout=log, stderr=subprocess.STDOUT)
    shots = base / 'Screenshots/ZyperOS'
    try:
        for _ in range(200):
            if sock.exists() or p.poll() is not None:
                break
            time.sleep(0.05)
        check(sock.exists(), 'the control socket is up')
        if not sock.exists():
            print(logfile.read_text()[-2000:])
            return 1
        on(sock, ('systems',))
        ask(sock, 'tap a 40')
        on(sock, ('games',))

        def still():
            """The shelf at rest: its art in, no pop-up of the music's song,
            and two shots of it, frames apart, the same"""
            st = ask(sock, 'state')
            if st.get('art') is not True or st.get('songpop') is not False:
                return False
            a = frames(sock, tmp, 'before-1')
            ask(sock, 'wait-frames 4', CEILING)
            return apart(a, frames(sock, tmp, 'before')) < 0.01
        check(until(still, bool, CEILING), 'the shelf at rest')
        before = tmp / 'before.png'

        # MENU+L1: the screen on the card, and no menu as MENU is let go
        chord(sock, 'l1')
        got = until(lambda: sorted(shots.glob('ZyperOS *.png')) if shots.is_dir() else [], lambda l: l, CEILING)
        keep = os.environ.get('MENUKEYS_KEEP')      # a folder for the pictures, to look at
        if keep:
            time.sleep(0.4)
            Path(keep).mkdir(parents=True, exist_ok=True)
            shutil.copy(frames(sock, tmp, 'notice'), Path(keep) / 'notice.png')
            if got:
                shutil.copy(got[0], Path(keep) / 'screenshot.png')
        check(len(got) == 1, f'MENU+L1 saves one screenshot in Screenshots/ZyperOS ({[g.name for g in got]})')
        if got:
            check(png_size(got[0]) == (1024, 768), f'  ...a PNG of the drawing, 1024 x 768 ({png_size(got[0])})')
        # The notice up and gone, waited for as the shelf as it was again: a
        # fixed 2.5 s reads a busy machine's screen before the notice has
        # gone. A menu the chord's let-go opened stays, and fails at the
        # ceiling.
        k = until(lambda: apart(before, frames(sock, tmp, 'after')), lambda k: k < 0.05, 10.0)
        check('notice: Screenshot saved / Screenshots/ZyperOS\n' in logfile.read_text(), '  ...and says that folder')
        check(k < 0.05, f'MENU let go after the chord opens no menu: the shelf as it was ({k:.1%} apart)')

        # MENU alone: the menu, as it is let go
        ask(sock, 'press menu')
        reads(sock, ['menu'])
        time.sleep(0.3)
        down = frames(sock, tmp, 'held')
        ask(sock, 'release menu')
        k = apart(before, down)
        check(k < 0.05, f'MENU held alone opens nothing yet ({k:.1%} apart)')
        # The menu waited for as it is drawn, not read a fixed second after
        # the let-go: a busy machine drew it later (3.6% apart at 1 s)
        k = until(lambda: apart(before, frames(sock, tmp, 'opened')), lambda k: k > 0.15, 10.0)
        check(k > 0.15, f'MENU let go alone opens the menu ({k:.1%} apart)')
        ask(sock, 'tap b 40')
        on(sock, ('games',))

        # MENU+L2: locked; SELECT+START held 1 s keeps it, 2.5 s opens it
        chord(sock, 'l2')
        locked = until(lambda: 'lock: locked' in logfile.read_text(), lambda x: x, CEILING)
        check(locked, 'MENU+L2 locks')
        check(until(lambda: '2 s to unlock' in dw.drawn_lines(logfile.read_text()), bool, CEILING)
              and lock_landscape(frames(sock, tmp, 'lock-landscape')), 'landscape and default hold on the launcher')
        if keep:
            shutil.copy(frames(sock, tmp, 'locked'), Path(keep) / 'locked.png')
        ask(sock, 'press select+start')
        # The ring follows the shared OSDBAR_UNLOCK hold state.
        # Let go as it is seen there: the lock times the hold by its own
        # frames, so a fixed second here is another share of it there
        end = time.time() + CEILING
        while time.time() < end:
            st = ask(sock, 'state')
            osd = st.get('osd')
            if osd and osd[0] == 5 and osd[1] >= 6:
                break
            time.sleep(0.01)
        ask(sock, 'release select+start')
        check(osd is not None and osd[0] == 5 and 6 <= osd[1] <= 14 and st.get('osd_done') is False,
              f'SELECT+START held short of 2 s: the unlock\'s pill about half full, its padlock shut ({osd}, {st.get("osd_done")})')
        osd = until(lambda: ask(sock, 'state').get('osd'), lambda o: o == [0, 0], 2.0)
        check(osd == [0, 0], f'let go early, the pill goes at once ({osd})')
        time.sleep(0.5)
        check('lock: unlocked' not in logfile.read_text(), 'SELECT+START let go halfway keeps it locked (Hold to Unlock 2 s)')
        # Held until it opens, then let go, as a player watching the bar
        # does: the lock times the hold by its own frames (src/mp4lock.c),
        # and a fixed hold seen through late frames comes out short.
        ask(sock, 'press select+start')
        unlocked = until(lambda: 'lock: unlocked' in logfile.read_text(), lambda x: x, CEILING)
        ask(sock, 'release select+start')
        st = ask(sock, 'state')
        osd = st.get('osd')
        check(unlocked and 'lock: unlocked (Hold to Unlock 2000 ms)' in logfile.read_text(),
              'SELECT+START held unlocks, at Hold to Unlock\'s 2 s')
        check(osd == [5, 20] and st.get('osd_done') is True,
              f'and the pill full as it opens, its padlock open, over the shelf that comes back ({osd})')
        check(logfile.read_text().count('osd: the hold done (unlock)') == 1,
              'the unlock done once, with the motor\'s tap where there is a motor')
        ask(sock, 'tap right 40')
        moved = until(lambda: ask(sock, 'state').get('cursor'), lambda c: c == 1, 4.0)
        check(moved == 1, f'and the shelf takes presses again (cursor {moved})')

        # The shot is in Album: counted on the home, shown on its page under
        # its own folder, opened whole, deleted in its More
        text = logfile.read_text()
        check('scan: Album            1 picture' in text, 'Album\'s group is read again with the shot in it')
        ask(sock, 'tap b 40')
        until(lambda: ask(sock, 'state').get('screen'), lambda x: x == 'systems', 5.0)
        for _ in range(6):
            if ask(sock, 'state').get('focus') == 'SHOT':
                break
            went(sock, 'left', 'cursor')
        st = ask(sock, 'state')
        check(st.get('focus') == 'SHOT', f'the home has Album ({st.get("screen")}, {st.get("focus")})')
        ask(sock, 'tap a 40')
        st = until(lambda: ask(sock, 'state'), lambda x: x.get('screen') == 'Album Library', 5.0)
        check(st.get('focus', '').startswith('Screenshots/ZyperOS/ZyperOS '),
              f'on its page the launcher\'s shot, in ZyperOS\'s folder ({st.get("focus")})')
        shelf = frames(sock, tmp, 'shots-shelf')
        ask(sock, 'tap a 40')                      # the viewer, the shot whole
        until(lambda: ask(sock, 'state').get('screen'), lambda x: x == 'Album Viewer', 5.0)
        k = until(lambda: apart(shelf, frames(sock, tmp, 'viewing')), lambda k: k > 0.15, CEILING)
        check(k > 0.15, f'A opens it whole ({k:.1%} apart)')
        if keep:
            shutil.copy(frames(sock, tmp, 'viewer'), Path(keep) / 'viewer.png')
        ask(sock, 'tap x 40')                      # More, and Delete in it
        until(lambda: ask(sock, 'state').get('screen'), lambda x: x == 'Album Sheet', 5.0)
        for _ in range(12):
            if ask(sock, 'state').get('focus') == 'Delete':
                break
            went(sock, 'down', 'focus')
        ask(sock, 'tap a 40')                      # deleted at once
        gone = until(lambda: sorted(shots.glob('ZyperOS *.png')), lambda l: not l, 5.0)
        check(not gone, f'Delete in More takes it from its folder ({[g.name for g in gone]})')
        for _ in range(3):
            if ask(sock, 'state').get('screen') == 'systems':
                break
            went(sock, 'b', 'screen')

        # MENU > System > Hotkeys: the footer says what the row under the
        # cursor is (the Pixel 2 test of 1.1.1-test.3: "Home Screen is
        # fixed" on every row); MENU's capture keeps MENU's glyph as it
        # leaves (it turned into SELECT's); Hold to Unlock has 0.5 s
        on(sock, ('systems', 'games'))
        ask(sock, 'tap b 40')
        on(sock, ('systems',))
        ask(sock, 'tap menu 40')
        until(lambda: ask(sock, 'state').get('screen'), lambda x: x not in ('systems', 'games'), 4.0)
        for _ in range(8):
            if ask(sock, 'state').get('screen') == 'System':
                break
            went(sock, 'r1', 'screen')
        for _ in range(16):
            if ask(sock, 'state').get('focus') == 'Hotkeys':
                break
            went(sock, 'down', 'cursor')
        went(sock, 'a', 'screen')

        def footer():
            said = [l for l in logfile.read_text().splitlines() if l.startswith("hotkeys: the footer says '")]
            return said[-1][len("hotkeys: the footer says '"):-1] if said else None

        rows = []
        for _ in range(18):
            st = ask(sock, 'state')
            if rows and st.get('cursor') == rows[0][0]:
                break
            rows.append((st.get('cursor'), st.get('focus'), footer()))
            went(sock, 'down', 'cursor')
        game = 'In a game, with SELECT held.'
        names = [r[1] for r in rows]
        check(names[:2] == ['Quick Save', 'Quick Load'] and names[-3:] == ['Screenshot', 'Lock Screen', 'Hold to Unlock'],
              f'the Hotkeys list from Quick Save to Hold to Unlock ({names})')
        # Rewind and Fast Forward are each a hold and a tap, and say both
        two = [(r[1], r[2]) for r in rows if r[1] in ('Rewind', 'Fast Forward')]
        check(names[2:4] == ['Rewind', 'Fast Forward'] and
              [t[1] for t in two] == ['Hold: rewind. Tap: slow motion.', 'Hold: fast. Tap: next speed.'],
              f'Rewind and Fast Forward, after Quick Load, say their hold and tap ({two})')
        keys = [r for r in rows[:-3] if r[1] not in ('Rewind', 'Fast Forward', 'MENU Button', 'Microphone')]
        # The Microphone, last of the game's hotkeys, says its own: held, and
        # only a DS game hears it
        mic = [r for r in rows if r[1] == 'Microphone']
        check(len(mic) == 1 and mic[0][2] == 'Held: a DS game hears a blow.' and
              names[names.index('Microphone') - 1:names.index('Microphone')] == ['Quit'],
              f'the Microphone, after Quit, says its line ({mic})')
        mb = [r for r in rows if r[1] == 'MENU Button']
        check(len(mb) == 1 and mb[0][2] == 'Opens MENU. Games never see it.' and
              names[-4:-3] == ['MENU Button'],
              f'MENU Button, before MENU\'s chords, says its line ({mb})')
        check(all(r[2] == game for r in keys),
              f'each of the game\'s hotkeys: "{game}" ({[(r[1], r[2]) for r in keys]})')
        check([r[2] for r in rows[-3:]] == ['On every screen, in a game too.'] * 2 + ['How long to hold SELECT+START.'],
              f'MENU\'s chords and Hold to Unlock say theirs ({[(r[1], r[2]) for r in rows[-3:]]})')
        check(not any(r[2] and 'Home' in r[2] for r in rows), 'and no row says the Home row\'s line')

        # MENU's Screenshot: MENU held, R1, MENU let go; the glyph stays MENU's
        for _ in range(16):
            if ask(sock, 'state').get('focus') == 'Lock Screen':
                break
            went(sock, 'down', 'cursor')
        went(sock, 'up', 'cursor')
        mark = len(logfile.read_text().splitlines())

        def captured():
            return [l[len('hotkeys: the capture shows '):] for l in logfile.read_text().splitlines()[mark:]
                    if l.startswith('hotkeys: the capture shows ')]
        # The capture up (its first frame drawn, so it takes keys: MENU is a
        # word of its own there), MENU seen in it, R1 seen in it, and MENU let
        # go: kept once the screen has left, so every key it showed is said
        ask(sock, 'tap a 40')
        check(until(lambda: 'Waiting for the keys' in dw.drawn_lines(logfile.read_text()), bool, CEILING),
              'A on Screenshot: its capture is up')
        ask(sock, 'press menu')
        until(captured, lambda l: l[-1:] == ['MENU'], CEILING)
        ask(sock, 'press r1')
        until(captured, lambda l: l[-1:] == ['MENU+R1'], CEILING)
        ask(sock, 'release r1')
        ask(sock, 'release menu')
        until(lambda: setting(base, 'menukeys'), lambda v: v and 'shot:r1' in v.lower(), CEILING)
        shown = captured()
        check(shown and shown[-1] == 'MENU+R1' and all(k.startswith('MENU') for k in shown),
              f'MENU+R1 captured, and its glyph stays MENU\'s as the screen leaves ({shown})')

        # Hold to Unlock: 2 s, left to 1 s and to 0.5 s; the lock opens in 0.8 s
        for _ in range(4):
            if ask(sock, 'state').get('focus') == 'Hold to Unlock':
                break
            went(sock, 'down', 'cursor')
        for _ in range(2):
            was = setting(base, 'menukeys')
            ask(sock, 'tap left 40')
            until(lambda: setting(base, 'menukeys'), lambda v: v != was, CEILING)
            reads(sock, [])
        ask(sock, 'tap menu 40')            # MENU closes every screen
        on(sock, ('systems', 'games'))
        n0 = logfile.read_text().count('lock: unlocked')
        shut = logfile.read_text().count('lock: locked')
        chord(sock, 'l2')
        until(lambda: logfile.read_text().count('lock: locked'), lambda x: x > shut, CEILING)
        # Held until it opens, as above; the hold it took is the one set here
        ask(sock, 'press select+start')
        opened = until(lambda: logfile.read_text().count('lock: unlocked'), lambda x: x > n0, CEILING)
        ask(sock, 'release select+start')
        check(opened > n0 and logfile.read_text().count('lock: unlocked (Hold to Unlock 500 ms)') == 1,
              'Hold to Unlock at 0.5 s: SELECT+START held opens the lock, at 0.5 s')

        # A tile's lock (mk_lock_now, desk's `lock`), with no chord held: the
        # same landscape, and asked twice it is one
        n0 = logfile.read_text().count('lock: unlocked')
        mark = len(logfile.read_text().splitlines())
        check(ask(sock, 'lock').get('ok') is True, 'a tile asks for the lock')
        check(until(lambda: 'lock: locked (Quick Settings)' in logfile.read_text().splitlines()[mark:],
                    bool, CEILING) and lock_landscape(frames(sock, tmp, 'lock-tile')), 'the tile opens the same landscape')
        check(ask(sock, 'lock').get('ok') is False, 'locked already, it is refused')
        ask(sock, 'press select+start')
        opened = until(lambda: logfile.read_text().count('lock: unlocked'), lambda x: x > n0, 2.8)
        ask(sock, 'release select+start')
        time.sleep(0.6)
        locks = sum(l.startswith('lock: locked') for l in logfile.read_text().splitlines()[mark:])
        check(opened == n0 + 1 and locks == 1, f'SELECT+START opens it, once locked and not again ({opened - n0}, {locks})')

        # MENU Button on Hold SELECT (src/menubutton.h): SELECT held alone
        # fills the settings pill's MENU kind (desk's `osd` 4) over the
        # second, full once it is MENU, and gone as MENU opens on its
        # let-go; under the lock it shows none (the unlock's pill is the lock's)
        until(lambda: ask(sock, 'state').get('osd'), lambda o: o == [0, 0], 3.0)
        ask(sock, 'tap menu 40')
        until(lambda: ask(sock, 'state').get('screen'), lambda x: x not in ('systems', 'games'), 4.0)
        for _ in range(8):
            if ask(sock, 'state').get('screen') == 'System':
                break
            went(sock, 'r1', 'screen')
        for _ in range(16):
            if ask(sock, 'state').get('focus') == 'Hotkeys':
                break
            went(sock, 'down', 'cursor')
        went(sock, 'a', 'screen')
        for _ in range(18):
            if ask(sock, 'state').get('focus') == 'MENU Button':
                break
            went(sock, 'down', 'cursor')
        ask(sock, 'tap right 40')
        held = until(lambda: [l for l in logfile.read_text().splitlines() if l.startswith('menubutton: ')],
                     lambda l: l and l[-1] == 'menubutton: select', 3.0)
        check(held and held[-1] == 'menubutton: select', f'MENU Button: Hold SELECT ({held[-1:] if held else held})')
        ask(sock, 'tap menu 40')
        on(sock, ('systems', 'games'))
        done0 = logfile.read_text().count('osd: the hold done (MENU)')
        ask(sock, 'press select')
        first = until(lambda: ask(sock, 'state'), lambda s: s.get('osd') and s['osd'][0] == 4, CEILING)
        full = until(lambda: ask(sock, 'state').get('osd'), lambda o: o == [4, 20], CEILING)
        time.sleep(0.6)
        kept = ask(sock, 'state')
        ask(sock, 'release select')
        check(first.get('osd') is not None and first['osd'][0] == 4 and first['osd'][1] < 20 and
              first.get('osd_done') is False,
              f'Hold SELECT: SELECT held alone, the MENU pill up and filling, no check yet ({first.get("osd")})')
        check(full == [4, 20] and kept.get('osd') == [4, 20] and kept.get('osd_done') is True,
              f'and full at the second, its check, kept full while held ({full}, {kept.get("osd")})')
        check(logfile.read_text().count('osd: the hold done (MENU)') == done0 + 1,
              'MENU armed once, with the motor\'s tap where there is a motor')
        opened = until(lambda: ask(sock, 'state').get('screen'), lambda x: x not in ('systems', 'games'), 4.0)
        osd = until(lambda: ask(sock, 'state').get('osd'), lambda o: o == [0, 0], 2.0)
        check(opened not in ('systems', 'games') and osd == [0, 0],
              f'let go: MENU opens, the pill gone ({opened}, {osd})')
        check('menu: SELECT held as MENU, its pill up' in logfile.read_text(), 'the launcher says the pill came up')
        ask(sock, 'tap menu 40')
        check(on(sock, ('Quick Settings',)) == 'Quick Settings', 'the physical key opens the sheet after Hold SELECT')
        ask(sock, 'tap menu 40')
        check(on(sock, ('systems', 'games')) in ('systems', 'games'), 'the physical key closes both')
        n0 = logfile.read_text().count('lock: unlocked')
        chord(sock, 'l2')
        until(lambda: logfile.read_text().count('lock: locked'), lambda x: x >= 4, CEILING)
        ask(sock, 'press select')
        time.sleep(1.3)
        osd = ask(sock, 'state').get('osd')
        ask(sock, 'release select')
        check(osd == [0, 0], f'Hold SELECT under the lock: no MENU pill, MENU opens nothing there ({osd})')
        time.sleep(0.4)
        ask(sock, 'press select+start')
        opened = until(lambda: logfile.read_text().count('lock: unlocked'), lambda x: x > n0, CEILING)
        ask(sock, 'release select+start')
        check(opened > n0, 'and SELECT+START held still opens it')

        # The two fingers land together and R1, which the screenshot is on
        # since its capture above, is said first, as a pad read in turns has
        # it (the Brick's): the screenshot all the same, R1 no jump along the
        # home's row and MENU no menu. And R1 a moment before MENU (the
        # engine's clock stands still between, whatever the machine's load):
        # R1 has jumped, and the home goes back. From Album's card, there
        # again once it has a screenshot
        on(sock, ('systems', 'games'))
        if ask(sock, 'state').get('screen') == 'games':
            ask(sock, 'tap b 40')
        on(sock, ('systems',))
        had = set(shots.glob('ZyperOS *.png'))
        chord(sock, 'r1')
        new = until(lambda: set(shots.glob('ZyperOS *.png')) - had, bool, CEILING)
        check(len(new) == 1 and ask(sock, 'state').get('screen') == 'systems',
              f'MENU, then R1: the moved shortcut takes the screenshot ({len(new)})')

        def at_album():
            if ask(sock, 'state').get('focus') != 'SHOT':
                ask(sock, 'tap left 40')
                reads(sock, [])
            return ask(sock, 'state').get('focus') == 'SHOT'
        check(until(at_album, bool, CEILING), 'the home on Album, with a screenshot in it again')
        for before_menu in (False, True):
            # The last one's notice gone, and its second over: a file is
            # named by the second
            time.sleep(1.1)
            until(lambda: ask(sock, 'state').get('message'), lambda m: not m, 10.0)
            how = 'R1 a moment before MENU' if before_menu else 'R1 and MENU at once, R1 first'
            had = set(shots.glob('ZyperOS *.png'))
            if before_menu:
                ask(sock, 'menu-clock 0')
                ask(sock, 'press r1')
                to = until(lambda: ask(sock, 'state').get('focus'), lambda f: f != 'SHOT', CEILING)
                check(to != 'SHOT', f'R1 alone jumps along the home (to {to})')
                ask(sock, 'press menu')
            else:
                ask(sock, 'press r1+menu')
            reads(sock, ['r1', 'menu'])
            ask(sock, 'menu-clock 1')
            ask(sock, 'release r1+menu')
            reads(sock, [])
            new = until(lambda: set(shots.glob('ZyperOS *.png')) - had, bool, 5.0)
            check(len(new) == 1, f'{how}: one screenshot ({len(new)})')
            ask(sock, 'wait-frames 4', CEILING)
            st = until(lambda: ask(sock, 'state'),
                       lambda s: (s.get('screen'), s.get('focus')) == ('systems', 'SHOT'), 3.0)
            check((st.get('screen'), st.get('focus')) == ('systems', 'SHOT'),
                  f'{how}: the home where it was, no menu ({st.get("screen")}, {st.get("focus")})')
    finally:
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
        if fails:
            print(logfile.read_text()[-3000:])
        else:
            tour(tmp, env)
        if not fails:
            in_game(tmp)
            # A lock nobody opens over a paused game: as the menu closes, and
            # over a question that waits for its answer
            for name, off in (('menu', ('', 'the menu closing')), ('reset', ('reset', 'a question open'))):
                (tmp / name).mkdir()
                in_game(tmp / name, off)
        shutil.rmtree(tmp, ignore_errors=True)
    print(f'menukeys: {"all passed" if not fails else f"{len(fails)} failed"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
