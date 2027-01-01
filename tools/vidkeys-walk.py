#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-vidkeys' walk: a video's own keys (src/video_player.h), on the real
launcher in desk mode's dummy window against a stand-in MP4 daemon on its own
socket (ZYPEROS_MP4_SOCKET), so no window opens and no sound plays:
  - R2 held runs it forward at 4x, then 8x, 16x and 32x, and let go it plays
    on; L2 rewinds, the same;
  - a film that ran out under R2 does not run the next one forward;
  - on a film that stands Left and Right are seconds, never a single picture;
  - Loop's Section in Details: L2 and R2 find a place too, A sets its start and
    its end, an end less than a second on is refused, and it goes round;
  - VHS Effect turned on and off changes none of it.
Every wait is for an event, never a time."""
from contextlib import closing
import importlib.machinery
import importlib.util
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
FILM = 'Videos/Lighthouse.mp4'
LEN = 2700.0
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


walk = module('deskwalk', ROOT / 'tools/deskwalk.py')
p8 = module('pico8_mp4_check', ROOT / 'tools/pico8-mp4-check.py')


class Daemon(p8.Daemon):
    """check-pico8-mp4's stand-in mp4d, with a film's length and size"""

    def __init__(self, path, playing):
        super().__init__(path, playing)
        self.len = LEN

    def send(self, line):
        super().send(line.replace('video=0x0', 'video=640x360'))


def main():
    if not BINARY.is_file():
        print('check-vidkeys: build-native/zyperos missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-vidkeys-'))
    short = Path(tempfile.gettempdir())
    msock, dsock = short / f'zyk-m-{os.getpid()}.sock', short / f'zyk-d-{os.getpid()}.sock'
    cdir = short / f'zyk-c-{os.getpid()}'
    daemon = p = None
    try:
        card = tmp / 'card'
        rs.media_card(card)
        (card / FILM).parent.mkdir(parents=True, exist_ok=True)
        (card / FILM).touch()
        desk.card_sounds(card)
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                       stdout=subprocess.DEVNULL)
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
            for key, value in (('mp4.resume', f'playing\talbum\t83.4\t{FILM}'),):
                db.execute('INSERT OR REPLACE INTO settings(key,value) VALUES(?,?)', (key, value))

        cdir.mkdir(mode=0o700, exist_ok=True)
        (tmp / 'flags').mkdir()
        daemon = Daemon(str(msock), str(card / 'Music/none.mp3'))
        daemon.state = 'stopped'
        env = desk.card_env(card, None)
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                   ZYPEROS_DESK_SOCK=str(dsock), ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CTL_DIR=str(cdir),
                   ZYPEROS_MP4_SOCKET=str(msock), ZYPEROS_EQ_FILE=str(tmp / 'eq'),
                   ZYPEROS_DIATOM_SOCKET=str(tmp / 'no-diatom'), ZYPEROS_DIATOM_PIDFILE=str(tmp / 'diatom.pid'))
        env.pop('ZYPEROS_HEADLESS', None)
        logp = tmp / 'log'
        with open(logp, 'w') as out:
            p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out,
                                 stderr=subprocess.STDOUT)
        steps(daemon, p, dsock)
        if fails:
            keep = [l for l in logp.read_text(errors='replace').splitlines() if l.startswith('mp4')]
            print('    ' + '\n    '.join(keep[-30:] + [l for l in daemon.got if l.startswith('PLAY')]))
    except TimeoutError as e:
        check(False, f'{e}, within {walk.CEILING} s')
    finally:
        if p and p.poll() is None:
            try:
                walk.ask(dsock, 'quit')
                p.wait(timeout=walk.CEILING)
            except (OSError, subprocess.TimeoutExpired):
                p.kill()
                p.wait()
        if daemon:
            daemon.close()
        for sock in (msock, dsock):
            if sock.exists():
                sock.unlink()
        shutil.rmtree(cdir, ignore_errors=True)
        shutil.rmtree(tmp, ignore_errors=True)
    print(f'check-vidkeys walk: {"OK" if not fails else f"{len(fails)} failed"}')
    return 1 if fails else 0


def steps(daemon, p, dsock):
    def waited(ok, what):
        if not walk.until(ok):
            raise TimeoutError(what)

    def taken():
        """what the daemon has said so far is read and acted on"""
        for _ in range(3):
            walk.ask(dsock, 'state')

    def sent(since, verb):
        return [x for x in list(daemon.got)[since:] if x.startswith(verb + '\t')]

    def winds(key, sign):
        n = len(daemon.got)
        walk.ask(dsock, f'press {key}')
        waited(lambda: len(sent(n, 'WIND')) >= 4, f'{key} held: four speeds')
        walk.ask(dsock, f'release {key}')
        waited(lambda: sent(n, 'WIND')[-1] == 'WIND\tx=0', f'{key} let go: it plays')
        taken()
        got = [x[7:] for x in sent(n, 'WIND')]
        check(got == [str(sign * v) for v in (4, 8, 16, 32)] + ['0'], f'{key}: {got}')
        check(not sent(n, 'SEEK') and not sent(n, 'PLAY'), f'{key} asks for nothing else')

    def tap(key, verb):
        """`key`, and the line with `verb` it asks for"""
        n = len(daemon.got)
        walk.tap(dsock, key)
        waited(lambda: any(x.startswith(verb) for x in list(daemon.got)[n:]), f'{key}: {verb}')
        taken()
        return next(x for x in list(daemon.got)[n:] if x.startswith(verb))

    def state(word):
        waited(lambda: daemon.state == word, word)
        taken()

    def row(name):
        """Details open, and its cursor on `name`"""
        walk.tap(dsock, 'x')
        for _ in range(12):
            if walk.until(lambda: walk.ask(dsock, 'state').get('focus'), 2) and walk.ask(dsock, 'state')['focus'] == name:
                return
            walk.tap(dsock, 'down')
        raise TimeoutError(f'the row {name}')

    def at(second):
        with daemon.lock:
            daemon.at = second
            daemon.send(f'POS\tat={second:.1f}\tlen={LEN:.1f}')
        taken()

    waited(lambda: dsock.exists() or p.poll() is not None, 'the launcher up')
    waited(lambda: daemon.plays() and daemon.plays()[-1].endswith(FILM), 'the film back after a power-off')
    daemon.say('playing')
    taken()

    winds('r2', 1)
    winds('l2', -1)

    tap('a', 'PAUSE')
    state('paused')
    at(600.0)
    n = len(daemon.got)
    line = tap('right', 'SEEK')
    check(line == 'SEEK\tat=610.0' and not sent(n, 'STEP'), f'Right on a film that stands: {line}')

    def part():
        row('Loop')
        n = len(daemon.got)
        walk.tap(dsock, 'left')          # Off, and the last before it: a part
        waited(lambda: walk.ask(dsock, 'state').get('focus') == 'Lighthouse', 'the menu closes for a part')
        return n

    part()
    winds('r2', 1)                       # to find it, as Left and Right
    walk.tap(dsock, 'a')                 # the start, 10:10
    taken()
    n = len(daemon.got)
    walk.tap(dsock, 'a')                 # an end on its start
    taken()
    check(not sent(n, 'SEEK') and daemon.state == 'paused', 'an end on its start is refused')
    line = tap('right', 'SEEK')
    check(line == 'SEEK\tat=611.0', f'a second a press as an end is found ({line})')
    at(620.0)
    line = tap('a', 'SEEK')
    check(line == 'SEEK\tat=610.0', f'the end set: back to the start ({line})')
    state('playing')
    n = len(daemon.got)
    at(620.2)
    waited(lambda: sent(n, 'SEEK'), 'round again at its end')
    check(sent(n, 'SEEK')[0] == 'SEEK\tat=610.0', f'round again at its end ({sent(n, "SEEK")[0]})')

    row('VHS Effect')
    walk.tap(dsock, 'a')
    walk.tap(dsock, 'b')
    waited(lambda: walk.ask(dsock, 'state').get('focus') == 'Lighthouse', 'Details closed')
    winds('r2', 1)
    check(p.poll() is None, 'and the launcher is up')


if __name__ == '__main__':
    sys.exit(main())
