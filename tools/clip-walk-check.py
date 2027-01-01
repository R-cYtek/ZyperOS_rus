#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-clip-walk: a clip of a rewind, the launcher and Diatom together
(DESIGN.md 11.68, src/clip_screen.h, diatom/src/clipfile.h).

    make check-clip-walk          (after make native; builds Diatom and its stub)

The real launcher in desk mode's dummy window on tools/desk's sample card, as
the Pixel 2, with Diatom's desktop build as the resident and its stub core
standing in for the NES's:

  - a game is played, and X while Rewind is held saves one clip, a picture by
    the screenshots' own name and no video;
  - Album has it, the newest, and A in the viewer plays it in Diatom;
  - X there is its menu: Name (typed, and Album says it), Save This Frame,
    Trim (two presses of A), Loop, and Play from Here, a practice run: the
    quick save's keys write nothing there, and MENU has Continue and Back to
    Clip, and no Save;
  - B is Album again, on that clip, with the frame and the part in its list;
  - every file of the card but the pictures, the clips and the logs, the
    game's save, states, slots and tape among them, its time played and
    Recents are what they were before any of it;
  - a computer plugged in while a clip plays, and still there as the game is
    played on from it: both go on, SELECT opens nothing over them or over
    their menus, so there is no way to Flash Drive with a clip on, and the
    computer is told of once the player is back at the home;
  - a clip whose game is not on the card, one of another version of its
    core, and one cut short are not shown, and Album says which;
  - and VHS Effect as nobody has set it: on for a clip, off for a recording of
    a game and for a film, which a stand-in for MP4's daemon plays; turned on
    for the recording, the film has none still.

Every wait is for an event (tools/deskwalk.py)."""
import hashlib
import importlib.machinery
import importlib.util
import os
import re
import shutil
import sqlite3
import struct
import subprocess
import sys
import tempfile
import time
import zlib
from contextlib import closing
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import scratch  # noqa: E402

scratch.programs()
ROOT = Path(__file__).resolve().parent.parent
BINARY = ROOT / 'build-native/zyperos'
DIATOM = ROOT / 'diatom/build/desktop/diatom'
STUB = ROOT / 'diatom/build/desktop/stubcore.so'
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what, flush=True)
    if not ok:
        fails.append(what)
    return ok


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def chunks(data):
    at, out = 8, []
    while at < len(data):
        n, kind = struct.unpack('>I4s', data[at:at + 8])
        out.append((kind, data[at + 8:at + 8 + n]))
        at += 12 + n
    return out


def meta(path):
    said = dict(chunks(path.read_bytes())).get(b'zyMt', b'').decode()
    return dict(line.split('=', 1) for line in said.splitlines())


def resaid(path, **new):
    """The clip's bytes with lines of what it says changed"""
    out = b'\x89PNG\r\n\x1a\n'
    said = {**meta(path), **new}
    for kind, body in chunks(path.read_bytes()):
        if kind == b'zyMt':
            body = ''.join(f'{k}={v}\n' for k, v in said.items()).encode()
        out += struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body))
    return out


def main():
    if not all(p.exists() for p in (BINARY, DIATOM, STUB)):
        print('check-clip-walk: skipped, not built')
        return 0
    desk, dw = module('desk', ROOT / 'tools/desk'), module('deskwalk', ROOT / 'tools/deskwalk.py')
    dw.CEILING = 15
    tmp = Path(scratch.folder('clip-walk-'))
    place = Path(tempfile.mkdtemp(prefix='zyk-', dir='/tmp'))
    card, cores = tmp / 'card', tmp / 'cores'
    desk.make_card(card, 'pixel2', False)
    desk.card_sounds(card)
    for f in (card / 'Roms/NES').glob('*.nes'):
        if f.stat().st_size == 0:
            f.write_bytes(b'NES\x1a' + bytes(range(256)) * 64)
    cores.mkdir()
    shutil.copy(STUB, cores / 'fceumm_libretro.so')
    for d in ('Saves', 'Bios'):
        (card / d).mkdir(exist_ok=True)
    (card / 'ZyperOS/diatom').symlink_to(DIATOM)
    (card / 'ZyperOS/cores').symlink_to(cores)
    w, h = desk.PANEL['pixel2']
    env = desk.card_env(card, None)
    ran, dlog = tmp / 'ran', tmp / 'diatom.log'
    env.update(ZYPEROS_DIATOM_SOCKET=str(place / 'diatom'), ZYPEROS_DIATOM_PIDFILE=str(tmp / 'diatom.pid'),
               ZYPEROS_DESK_FB=str(tmp / 'fb'), DIATOM_DESKFB=str(tmp / 'fb'), DIATOM_SURFACE=f'{w}x{h}',
               SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='dummy', STUBCORE_SAVE='64', STUBCORE_SAVE_WRITE='60:77',
               STUBCORE_INPUT_LOG=str(ran), ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(place / 'desk'),
               ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CTL_DIR=str(tmp / 'ctl'))
    env.pop('ZYPEROS_HEADLESS', None)
    (tmp / 'flags').mkdir()
    diatom = subprocess.Popen([str(DIATOM), '--socket', str(place / 'diatom'), '--cores', str(cores), '--save',
                               str(card / 'Saves'), '--system', str(card / 'Bios')],
                              env=env, stdout=open(dlog, 'w'), stderr=subprocess.STDOUT)
    (tmp / 'diatom.pid').write_text(f'{diatom.pid}\n')
    keep = lambda key: subprocess.run([str(BINARY), '--set', key], env=env, check=True, stdout=subprocess.DEVNULL)
    keep('tour.done=1')
    procs = [diatom]

    def launcher(name, **more):
        log = tmp / f'{name}.log'
        proc = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env={**env, **more}, stdout=open(log, 'w'), stderr=subprocess.STDOUT)
        procs.append(proc)
        return dw.Walk(place / 'desk', proc, log)

    text = lambda: dlog.read_text(errors='replace')
    frames = lambda: ran.read_text().count('\n') if ran.exists() else 0
    had = set((card / 'Screenshots').rglob('*.*')) if (card / 'Screenshots').exists() else set()
    found = lambda kind: sorted(p for p in (card / 'Screenshots').rglob(f'*.{kind}') if p not in had)
    until = dw.until

    def theirs():
        """All that is the game's or the player's: each file that a play writes, and the database's rows"""
        out = {}
        for p in sorted(card.rglob('*')):
            rel = str(p.relative_to(card))
            # What Album saves, the pause's own picture, and what no game is in
            if p.is_dir() or rel.startswith(('Screenshots/', 'ZyperOS/cores/', 'ZyperOS/diatom')) or p.name == 'pause.bmp':
                continue
            if '.db' in p.name or p.suffix == '.log':
                continue
            # and the launcher's language for the boot's own pictures (src/db.c),
            # which it writes a moment after any start
            if rel == 'userdata/language':
                continue
            out[rel] = hashlib.md5(p.read_bytes()).hexdigest()
        for p in card.rglob('*.db'):
            with closing(sqlite3.connect(f'file:{p}?mode=ro', uri=True)) as db:
                for (t,) in db.execute("select name from sqlite_master where type='table'").fetchall():
                    if t == 'games':
                        out['games'] = db.execute('select * from games').fetchall()
        return out

    def other():
        """What of it is not as it was"""
        now = theirs()
        return sorted(k for k in now.keys() | was.keys() if now.get(k) != was.get(k))

    def quick(v):
        """SELECT and R1, Quick Save's own keys"""
        dw.ask(v.sock, 'press select')
        time.sleep(0.15)
        v.press('r1')
        time.sleep(0.15)
        dw.ask(v.sock, 'release select')

    try:
        # A game, played a while, and X as it is rewound
        v = launcher('play')
        check(v.up('systems'), 'the home is up')
        v.press('a')
        check(until(lambda: v.state().get('screen') == 'games' and v.state().get('focus')), 'A opens the shelf')
        v.press('a')
        check(until(lambda: frames() > 240), 'A starts a game, and it is played a while')
        dw.ask(v.sock, 'press select')
        dw.ask(v.sock, 'press l2')
        time.sleep(0.6)
        v.press('x')
        dw.ask(v.sock, 'release l2')
        dw.ask(v.sock, 'release select')
        check(until(lambda: found('clip')) and len(found('clip')) == 1 and not found('mp4') and not found('png'),
              'X as it is rewound saves one clip, and no video or picture beside it')
        if not found('clip'):
            return 1
        clip = found('clip')[0]
        said = meta(clip)
        check(said.get('file') == 'fceumm' and said.get('rom', '').startswith('NES/'), f'which says its core and its game ({said.get("file")}, {said.get("rom")})')
        at = frames()
        check(until(lambda: frames() > at + 30), 'the game goes on')
        quick(v)
        check(until(lambda: any(k.rsplit('.', 2)[-2:] == ['1', 'state'] for k in theirs())), 'SELECT and R1 are its quick save')
        v.press('menu')
        check(until(lambda: v.state().get('focus') == 'Continue'), 'MENU')
        v.press('x')
        check(until(lambda: v.state().get('screen') == 'games'), 'X quits it')
        dw.ask(v.sock, 'quit')
        v.proc.wait(30)
        was = theirs()
        check(any(k.endswith('.srm') for k in was) and any(k.endswith('.state') for k in was) and was.get('games'),
              f'it left a save, a state and its time played ({sorted(was)})')

        # From Album
        def to_album(v):
            # By name: with a game gone the home drops a row as it is read
            # again, so a shelf's place in it is not the same for long
            on = v.up('systems')
            for _ in range(30):
                name = v.state().get('focus')
                if not on or name == 'SHOT':
                    break
                v.press('right')
                on = until(lambda: v.state().get('focus') != name)
            # The newest first: what was saved from the clip is before it
            return on and v.at('systems', 'SHOT') and v.step('a', 'Album Library', then=lambda: v.state().get('focus')) and v.to('right', rel, 'Album Library')
        v = launcher('album')
        rel = str(clip.relative_to(card))
        here = lambda: v.state().get('screen') == 'Album Viewer' and v.state().get('focus')
        if not check(to_album(v) and v.step('a', 'Album Viewer', rel), 'Album has it, and A opens it in the viewer'):
            return 1

        def shown(what):
            n, at = text().count(f'diatom: clip: {card}'), frames()
            v.press('a')
            return check(until(lambda: text().count(f'diatom: clip: {card}') > n and frames() > at + 20), what)

        def menu(row=None):
            v.press('x')
            ok = until(lambda: v.state().get('screen') == 'Clip' and v.state().get('focus') == 'Play from Here')
            return ok and (row is None or v.to('down', row, 'Clip'))

        shown('A plays it')
        check(menu('Name'), 'X is its menu, on Play from Here, and Down goes to Name')
        dw.ask(v.sock, f'shot {tmp / "menu.png"}')
        v.press('a')
        time.sleep(0.6)
        dw.ask(v.sock, 'type Best jump')
        time.sleep(0.6)
        v.press('start')
        check(until(lambda: meta(clip).get('name') == 'Best jump'), f'the name typed is in the file ({meta(clip).get("name")})')
        check(clip.read_bytes()[:8] == b'\x89PNG\r\n\x1a\n' and dict(chunks(clip.read_bytes())).get(b'zyRw'), 'which is whole')
        check(until(lambda: v.state().get('screen') == 'Clip') and v.to('up', 'Save This Frame', 'Clip'), 'and the menu is there again')
        v.press('a')
        check(until(lambda: len(found('png')) == 1), 'Save This Frame saves a picture')
        check(menu('Trim'), 'X, Trim')
        v.press('a')
        check(until(lambda: "diatom: clip: a part's start is asked for" in text()), 'which asks for its start')
        v.press('a')
        check(until(lambda: 'diatom: clip: and its end' in text()), 'and with A for its end')
        at = frames()             # wound on for it
        dw.ask(v.sock, 'press r2')
        until(lambda: frames() > at + 120)
        dw.ask(v.sock, 'release r2')
        v.press('a')
        check(until(lambda: len(found('clip')) == 2), 'A at its start and A at its end: a second clip')
        check(menu('Speed'), 'X, Speed')
        v.press('right')
        check(v.to('down', 'VHS Effect', 'Clip'), 'and VHS Effect')
        v.press('a')
        v.press('b')
        check(until(lambda: 'diatom: clip: at 1.25x' in text() and 'diatom: clip: plain' in text()), 'it goes on at 1.25x, and as the game drew it: nobody set the tape, and it was on')
        check(menu('VHS Effect'), 'X again: the tape')
        v.press('a')
        check(v.to('up', 'Speed', 'Clip'), 'and its own speed')
        v.press('left')
        v.press('b')
        check(until(lambda: text().count('diatom: clip: at 1x') >= 2 and text().rindex('on a tape') > text().rindex('plain')), 'both back')
        check(menu('Loop'), 'X, Loop')
        v.press('a')
        v.press('b')
        check(menu('Play from Here') is not None and until(lambda: v.state().get('screen') == 'Clip'), 'X again')
        v.to('up', 'Play from Here', 'Clip')
        v.press('a')
        check(until(lambda: 'diatom: clip: played on from' in text()), 'Play from Here plays the game on')
        at = frames()
        check(until(lambda: frames() > at + 60), 'the game runs')
        quick(v)
        at = frames()
        check(until(lambda: frames() > at + 60) and not other(), f'SELECT and R1 write nothing there ({other()})')
        v.press('menu')
        check(until(lambda: v.state().get('screen') == 'Played' and v.state().get('focus') == 'Continue'), 'MENU there is a menu of its own')
        dw.ask(v.sock, f'shot {tmp / "played.png"}')
        check(v.to('down', 'Back to Clip', 'Played'), 'with Back to Clip')
        check(v.to('down', 'Continue', 'Played'), 'and nothing else')
        at = frames()
        v.press('a')
        check(until(lambda: frames() > at + 60), 'Continue goes on with the game')
        v.press('menu')
        check(until(lambda: v.state().get('screen') == 'Played') and v.to('down', 'Back to Clip', 'Played'), 'MENU, Back to Clip')
        n = text().count('diatom: clip: shown from')
        v.press('a')
        check(until(lambda: text().count('diatom: clip: shown from') > n), 'is the clip')
        v.press('b')
        check(until(lambda: here() == rel), f'and B is Album, on that clip ({v.state().get("focus")})')
        names = {str(p.relative_to(card)) for p in found('png') + found('clip')} - {rel}
        seen = set()
        for _ in range(6):
            seen.add(v.state().get('focus'))
            v.press('left')
            time.sleep(0.15)
        seen.add(v.state().get('focus'))
        check(names <= seen, f'with the picture and the part in its list ({names - seen or "both"})')
        check(not other(), f'the game\'s save, states, slots, tape, time and Recents are as they were ({other()})')
        check('Best jump' in v.drawn(), 'and its name is on the screen')
        dw.ask(v.sock, 'quit')
        v.proc.wait(30)

        # A computer on the cable, with xferopen-check's stand-in
        cable = module('xferopen_check', ROOT / 'tools/xferopen-check.py').cable
        usb = tmp / 'cable'
        cable(usb, True, 'not attached', False, False)
        (usb / 'peer').write_text('none\n')
        v = launcher('cable', ZYPEROS_DESK_CABLE=str(usb), ZYPEROS_DESK_CABLE_DELAY_MS='0')
        if not check(to_album(v) and v.step('a', 'Album Viewer', rel), 'again from the start, the clip in the viewer'):
            return 1

        def select_runs(what):
            """SELECT, and the clip or the game runs on with no sheet over it"""
            at = frames()
            v.press('select')
            check(until(lambda: frames() > at + 90) and v.state().get('screen') != dw.SHEET, what)

        def select_stays(screen, *way):
            """SELECT over a menu, and the keys after it are that menu's still"""
            v.press('select')
            return all(v.to(key, row, screen) for key, row in way)
        n_log = len(text())
        shown('it plays')
        cable(usb, True, 'configured', True, True)
        select_runs('a computer plugged in: the clip plays on, and SELECT opens nothing')
        check(menu() and select_stays('Clip', ('down', 'Save This Frame'), ('up', 'Play from Here')), 'nor over its menu')
        v.press('a')
        check(until(lambda: 'diatom: clip: played on from' in text()[n_log:]), 'Play from Here, with the computer there')
        select_runs('the game runs, and SELECT opens nothing')
        v.press('menu')
        check(until(lambda: v.state().get('screen') == 'Played') and select_stays('Played', ('down', 'Back to Clip')), 'nor over its menu')
        n = text().count('diatom: clip: shown from')
        v.press('a')
        check(until(lambda: text().count('diatom: clip: shown from') > n), 'back to the clip')
        check('usb: told of a computer' not in v.text(), 'nothing was said over them')
        v.press('b')
        check(until(lambda: here() == rel), 'B is Album')
        for _ in range(4):
            if v.state().get('screen') == 'systems':
                break
            was_on = v.state().get('screen')
            v.press('b')
            until(lambda: v.state().get('screen') != was_on)
        check(v.state().get('screen') == 'systems' and dw.cable_told(v) and v.text().count('usb: told of a computer') == 1,
              'and at the home the computer is told of, once')
        check(not other(), f'the game\'s own files are as they were ({other()})')
        dw.ask(v.sock, 'quit')
        v.proc.wait(30)
        v = launcher('broken')
        if not check(to_album(v) and v.step('a', 'Album Viewer', rel), 'with no computer again, the clip in the viewer'):
            return 1

        # Those that cannot be shown: the file is read at each A
        good = clip.read_bytes()

        def refused(name, what):
            v.press('a')
            check(until(lambda: what in ' '.join(v.drawn())), f'{name}: Album says why')
            v.press('b')
            check(until(lambda: here() == rel) and v.proc.poll() is None, f'{name}: and is where it was')
        v.to('right', rel, 'Album Viewer')
        clip.write_bytes(resaid(clip, version='0'))
        refused('another version', 'another version of the emulator')
        clip.write_bytes(good[:len(good) * 2 // 3])
        refused('cut short', 'This clip is damaged')
        clip.write_bytes(good)
        dw.ask(v.sock, 'quit')
        v.proc.wait(30)
        (card / 'Roms' / said['rom']).unlink()
        for p in found('png') + [c for c in found('clip') if c != clip]:
            p.unlink()
        v = launcher('gone')
        check(to_album(v) and v.step('a', 'Album Viewer', rel), 'its game taken off the card: the clip is in Album still')
        refused('no game', 'The game of this clip is not on this card')
        dw.ask(v.sock, 'quit')
        v.proc.wait(30)
        check(diatom.poll() is None, 'and Diatom is the one there was')

        # A recording of a game, and a film: as they are until VHS Effect is
        # turned on. On a tape the time left is in the recorder's letters, and
        # the launcher never says it drew it; the keys' words it says in both
        recs = module('album_walk_check', ROOT / 'tools/album-walk-check.py')
        d = recs.Daemon(place / 'mp4')
        rel = str((clip.parent / 'Recorded 2099-01-01 10.00.00.mp4').relative_to(card))
        (card / rel).write_bytes(recs.mp4(34200, recs.PNG))

        def taped():
            """Whether what plays now is on a tape; None when no page of a video came"""
            v.afresh()
            if not until(lambda: 'Pause' in v.drawn_afresh()):
                return None
            for _ in range(3):
                v.state()
            return not any(re.fullmatch(r'-\d+:\d\d', s) for s in v.drawn_afresh())
        v = launcher('recording', ZYPEROS_MP4_SOCKET=str(place / 'mp4'))
        if not check(to_album(v) and v.step('a', 'Album Viewer', rel), 'a recording in the viewer'):
            return 1
        v.press('a')
        check(until(lambda: d.got == [f'PLAY {card / rel}'] and v.at('Now Playing')), 'A plays it')
        check(taped() is False, 'with no tape over it')
        v.press('x')
        check(until(lambda: v.state().get('focus') == 'Speed') and v.to('down', 'VHS Effect', v.state().get('screen')), 'X, VHS Effect')
        v.press('a')
        v.press('b')
        check(until(lambda: v.at('Now Playing')) and taped() is True, 'turned on, it is on one')
        dw.ask(v.sock, 'quit')
        v.proc.wait(30)
        film = 'Videos/Lighthouse.mp4'
        (card / film).parent.mkdir(exist_ok=True)
        (card / film).write_bytes(recs.mp4(34200, recs.PNG))
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
            db.execute('INSERT OR REPLACE INTO settings(key,value) VALUES(?,?)', ('mp4.resume', f'playing\talbum\t0.0\t{film}'))
        n = len(d.got)
        v = launcher('film', ZYPEROS_MP4_SOCKET=str(place / 'mp4'))
        check(until(lambda: any(film in g for g in d.got[n:]) and v.at('Now Playing')), 'a film')
        v.press('a')
        check(taped() is False, 'has none, though the recording was given one')
        dw.ask(v.sock, 'quit')
        v.proc.wait(30)
    finally:
        if '--keep' in sys.argv:
            shutil.copytree(tmp, sys.argv[sys.argv.index('--keep') + 1], dirs_exist_ok=True, symlinks=True,
                            ignore=shutil.ignore_patterns('*.sock'))
        for p in procs:
            if p.poll() is None:
                p.kill()
            p.wait()
        shutil.rmtree(place, ignore_errors=True)
    print(f'check-clip-walk: {"ok" if not fails else f"{len(fails)} failed"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
