#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-film-next: L1 and R1 on a playing film (DESIGN.md 11.93), on the real
launcher in desk mode's dummy window against check-pico8-mp4's stand-in
daemon, as check-video-next runs it.

Three films and a show of two episodes. A film is an album of one, and its
queue was that one: R1 said its sound and played nothing. It is the films of
the list it was opened from, so each list is opened, and its order is not the
library's: Films, by name; Continue Watching, the newest first; Recently Added,
with the show's episodes between the films; and Search.

Every wait is for an event, never a time. build-native/zyperos must be built
(make native)."""
import importlib.machinery
import importlib.util
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from contextlib import closing
from pathlib import Path

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
QUARRY, QUAY, QUIET = (f'Videos/{n}.mp4' for n in ('Quarry Road', 'Quay Lights', 'Quiet Harbor'))
LOW, ROPE = (f'Videos/Night Ferry/Night Ferry - S01E0{n}.mp4' for n in ('1 - Low Tide', '2 - The Rope Locker'))
# Newest first, as Recently Added has them
ADDED = (QUIET, ROPE, LOW, QUARRY, QUAY)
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


quit_check = module('mp4quit_check', ROOT / 'tools/mp4quit-check.py')
walk = quit_check.walk
CEILING = walk.CEILING
FOOT = quit_check.FOOT


class Daemon(quit_check.Daemon):
    """The stand-in, whose files are videos"""

    def send(self, line):
        super().send(line.replace('\tvideo=0x0', '\tvideo=640x360\tsound=1') if line.startswith('META') else line)


def run(desk, tmp, card):
    short = Path(tempfile.gettempdir())
    msock = short / f'zyfn-m-{os.getpid()}.sock'
    dsock = short / f'zyfn-d-{os.getpid()}.sock'
    cdir = short / f'zyfn-c-{os.getpid()}'
    cdir.mkdir(mode=0o700, exist_ok=True)
    (tmp / 'flags').mkdir(exist_ok=True)
    daemon = Daemon(str(msock), str(card / 'Videos/none.mp4'))
    daemon.state = 'stopped'
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(dsock), ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CTL_DIR=str(cdir),
               ZYPEROS_MP4_SOCKET=str(msock), ZYPEROS_EQ_FILE=str(tmp / 'eq'))
    env.pop('ZYPEROS_HEADLESS', None)
    logp = tmp / 'launcher.log'

    def log():
        return logp.read_text(errors='replace')

    def drawn(text):
        return text in walk.drawn_lines(log())

    def on_screen(tag):
        seen = []

        def ok():
            path = tmp / f'{tag}.png'
            walk.ask(dsock, f'shot {path}')
            seen.append(quit_check.rows(path, *FOOT))
            return any(seen[-1]) and len(seen) > 1 and seen[-2] == seen[-1]
        return ok

    def waited(ok, what):
        if walk.until(ok):
            return True
        check(False, f'{what}, within {CEILING} s')
        keep = [l for l in log().splitlines() if 'fit: drawn: ' in l or l.startswith('mp4')]
        print('    ' + '\n    '.join(keep[-30:] + [l for l in list(daemon.got) if l.startswith('PLAY')]))
        return False

    def key(*keys):
        for k in keys:
            walk.ask(dsock, f'press {k}')
            walk.ask(dsock, f'release {k}')

    def taken():
        """what was pressed and what the daemon has said so far is read: the
        launcher answers its socket once a pass of its loop"""
        for _ in range(3):
            walk.ask(dsock, 'state')

    def goes_to(second):
        with daemon.lock:
            daemon.at = second
            daemon.send(f'POS\tat={second:.1f}\tlen={daemon.len:.1f}')
        taken()

    def row(name):
        with closing(sqlite3.connect(f'file:{card / "userdata/zyperos.db"}?mode=ro', uri=True, timeout=5)) as db:
            r = db.execute('SELECT value FROM settings WHERE key=?', (name,)).fetchone()
        return r[0] if r else ''

    def plays():
        """Each PLAY sent: its file on the card, where it began and how fast"""
        out = []
        for line in list(daemon.got):
            if line.startswith('PLAY\t'):
                f = dict(kv.split('=', 1) for kv in line.split('\t')[1:] if '=' in kv)
                out.append((f.get('path', '').replace(f'{card}/', ''), f.get('at', ''), f.get('speed', '')))
        return out

    def turns(k, film, what):
        """`k` plays `film`, and it alone"""
        n = len(plays())
        key(k)
        return waited(lambda: len(plays()) == n + 1 and plays()[-1][0] == film, what)

    def stays(k, what):
        """`k` plays nothing"""
        n = len(plays())
        key(k)
        taken()
        check(len(plays()) == n, f'{what} ({plays()[n:]})')

    with open(logp, 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        view = walk.Walk(dsock, p, logp)
        try:
            ok = (waited(lambda: dsock.exists() or p.poll() is not None, 'the launcher up') and
                  dsock.exists() and waited(lambda: drawn('Open games'), 'the home drawn') and
                  waited(on_screen('home'), 'the home on the screen'))
            if ok:
                ok = (walk.to_mp4_category(dsock, 'Videos') and
                      waited(lambda: view.at('MP4 / Videos / All'), 'A on Videos: shows and films together'))
            if ok:
                key('down')
                ok = (waited(lambda: view.at('MP4 / Videos', 'Continue Watching'), 'Down: the video library') and
                      waited(on_screen('front'), 'it stands'))

            # Choose Films from the library. The existing browser changes tabs.
            if ok:
                key('down', 'right')
                ok = waited(lambda: view.at('MP4 / Videos', 'Films'), 'Down to Shows, Right to Films')
            if ok:
                key('a')
                ok = (waited(lambda: view.at('MP4 / Videos / Films', 'Quarry Road'), 'A on Films') and
                      waited(on_screen('films'), 'the list stands'))
            if ok:
                key('a')
                ok = waited(lambda: view.at('MP4 / Videos / Quarry Road'), 'A on the first poster: film details')
                check(ok and not plays(), 'film details start nothing')
            ok = ok and turns('a', QUARRY, 'A in Details: play the first film')
            if ok:
                goes_to(100.0)
                ok = waited(lambda: row(f'video.{QUARRY}').startswith('100'), 'a place of its own')
            ok = ok and turns('r1', QUAY, 'R1: the next film of Films')
            check(ok, 'opened from Films, R1 is the next film')
            check(ok and plays()[-1][1:] == ('40.0', '1.50'), f'from its own place and at its own speed ({plays()[-1:]})')
            if ok:
                goes_to(100.0)
            ok = ok and turns('r1', QUIET, 'R1: the last film')
            check(ok and plays()[-1][1:] == ('0.0', '1.00'), f'and the one after it from its start, at 1x ({plays()[-1:]})')
            if ok:
                stays('r1', 'R1 on the last goes nowhere')
                ok = turns('l1', QUAY, 'L1: the one before') and turns('r1', QUIET, 'R1: the last again')
            check(ok, 'L1 is the film before')
            if ok:
                goes_to(100.0)
                key('b')
                ok = (waited(lambda: view.at('MP4 / Videos / Films', 'Quiet Harbor'), 'B: the last poster') and
                      waited(on_screen('reached'), 'the list again'))
            if ok:
                # From the third row, which the player reached, to the first
                key('left', 'left')
                ok = turns('x', QUARRY, 'Left, Left, X: play the first film') and turns('r1', QUAY, 'R1: the second')
            check(ok, 'B is the list on the film the player reached')
            if ok:
                n = len(plays())
                goes_to(daemon.len - 12)
                check(not any(t.startswith('Next in') for t in walk.drawn_lines(log())), 'no card names a next film')
                daemon.end()
                ok = waited(lambda: drawn('Finished'), 'its end: Finished') and waited(on_screen('ended'), 'the list again')
                taken()
                check(ok and len(plays()) == n, f'the end of a film starts no other ({plays()[n:]})')
                ok = ok and turns('x', QUAY, 'X: the film that ended')
                check(ok, 'and the list is on the one that ended')

            # Continue Watching: Quarry Road, left last, and Quiet Harbor; Quay Lights, between them in Films,
            # was watched
            if ok:
                key('b')
                ok = waited(lambda: view.at('MP4 / Videos / Films', 'Quay Lights'), 'B: the film that ended')
            if ok:
                key('up')
                ok = waited(lambda: view.at('MP4 / Videos', 'Continue Watching'), 'Up: the video library')
            if ok:
                key('x')
                ok = (waited(lambda: view.at('MP4 / Videos / Continue Watching', 'Quarry Road'), 'Continue Watching') and
                      waited(on_screen('continue'), 'the list stands'))
            ok = ok and turns('a', QUARRY, 'A on the one left last') and turns('r1', QUIET, 'R1: the one before it')
            check(ok, 'opened from Continue Watching, R1 is that list\'s next film')
            if ok:
                stays('r1', 'and nothing after its last')
                key('l1')              # its start, and then the one before it
                ok = turns('l1', QUARRY, 'L1: the one before')

            # Recently Added: Quiet Harbor, the two episodes, Quarry Road, Quay Lights
            if ok:
                key('b', 'b', 'down', 'left', 'left', 'a')
                ok = (waited(lambda: view.at('MP4 / Videos / Recently Added', 'Quiet Harbor'), 'Recently Added') and
                      waited(on_screen('added'), 'the list stands'))
            ok = (ok and turns('a', QUIET, 'A on the newest') and turns('r1', QUARRY, 'R1: the next film of it') and
                  turns('r1', QUAY, 'R1: the one after'))
            check(ok, 'opened from Recently Added, R1 is that list\'s next film')

            # Search, on the keyboard's first letter
            if ok:
                key('b', 'b', 'right', 'a')
                ok = waited(lambda: 'fit: drawn: q\n' in log() or 'fit: drawn: Q\n' in log(), 'Search: the keyboard')
            if ok:
                key('a', 'start')
                ok = (waited(lambda: view.at('MP4 / Videos / Search', 'Quarry Road'), 'Q: what it found') and
                      waited(on_screen('found'), 'the list stands'))
            ok = ok and turns('a', QUARRY, 'A on the first found') and turns('r1', QUAY, 'R1: the next one found')
            check(ok, 'opened from Search, R1 is the next film found')
            walk.ask(dsock, 'quit')
            p.wait(timeout=CEILING)
        except (OSError, subprocess.TimeoutExpired, ValueError) as e:
            check(False, f'the launcher answered its socket ({e})')
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
            daemon.close()
            if dsock.exists():
                dsock.unlink()
            shutil.rmtree(cdir, ignore_errors=True)


def main():
    if not BINARY.is_file():
        print('check-film-next: build-native/zyperos missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-filmnext-'))
    try:
        card = tmp / 'card'
        rs.media_card(card)
        desk.card_sounds(card)
        quit_check.no_song_popup(card)
        for d in ('Music', 'Audiobooks', 'Videos'):
            shutil.rmtree(card / d, ignore_errors=True)
        media = card / 'Videos/.media'
        media.mkdir(parents=True)
        for f in ADDED:
            (card / f).parent.mkdir(exist_ok=True)
            (card / f).write_bytes(b'stand-in')
        # The daemon's index, for the time each file has
        (media / 'index.tsv').write_text('ZyperOS video index 1\n' + ''.join('\t'.join((
            'video', f, '8', str(1766400000 - ADDED.index(f)), '200000', '640', '360', '24000', 'h264',
            '1\x1fp\x1feng\x1f\x1e', '')) + '\n' for f in sorted(ADDED)))
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                       stdout=subprocess.DEVNULL)
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db, db:
            for key, value in ((f'video.{QUAY}', '40.0'), ('videospeed.Videos/Quay Lights', '1.50')):
                db.execute('INSERT OR REPLACE INTO settings(key,value) VALUES(?,?)', (key, value))
        run(desk, tmp, card)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-film-next: {len(fails)} failed (logs and shots in {tmp})')
        return 1
    print('check-film-next: L1 and R1 go through the films of the list one was opened from, and its end starts no other')
    return 0


if __name__ == '__main__':
    sys.exit(main())
