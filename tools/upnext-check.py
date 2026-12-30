#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-up-next: Up Next's cursor stays on its song when the list moves
(DESIGN.md 11.92). The real launcher in desk mode's dummy window, as
check-music-pages runs it, on the README's media card with an album of five
songs, against check-pico8-mp4's stand-in daemon.

Up Next lists the queue from the song playing on, so each song that ends
takes the first row away and the list moves up one. The cursor is on a song:

- The album plays from its first song, Down on Now Playing opens Up Next, and
  the cursor goes down to the fourth song. The first song ends by itself: the
  second plays, the list is one row shorter, and the cursor is still on the
  fourth song, one row higher.
- X there opens that song's Details; the second song ends behind them; B
  closes them, and the cursor is on the song whose Details were open. A plays
  that song, not the fifth.
- The cursor on the first row, the song playing: the song ends, and the
  cursor is on the first row still, on the song that plays now.
- Y in Up Next changes the order without restarting the song. Y on the
  album starts a shuffled queue of that album's songs alone.

Every wait is for an event, never a time: what the desk's `state` says is in
front (the page by its heading, the cursor's row and its song), and what the
stand-in daemon was sent. build-native/zyperos must be built (make native)."""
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
ALBUM = 'Music/Demo Library/First Light'
# The album's songs: the media card's three, and two more for a list that is
# still long after two have ended
SONGS = ['01 First Light.mp3', '02 Open Road.mp3', '03 Home Again.mp3', '04 Far Shore.mp3', '05 Last Train.mp3']
PAGE = 'Now Playing / Up Next'      # res/strings/mp4.txt: mp4.lib_now, mp4.up_next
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


def title(song):
    """A song with no tags is named by its file, without its number"""
    return song[3:-4]


def run(desk, tmp, card):
    short = Path(tempfile.gettempdir())
    msock = short / f'zyun-m-{os.getpid()}.sock'
    dsock = short / f'zyun-d-{os.getpid()}.sock'
    cdir = short / f'zyun-c-{os.getpid()}'
    cdir.mkdir(mode=0o700, exist_ok=True)
    flags = tmp / 'flags'
    flags.mkdir(exist_ok=True)
    daemon = quit_check.Daemon(str(msock), str(card / 'Music/none.mp3'))
    daemon.state = 'stopped'
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(dsock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(cdir),
               ZYPEROS_MP4_SOCKET=str(msock), ZYPEROS_EQ_FILE=str(tmp / 'eq'))
    env.pop('ZYPEROS_HEADLESS', None)
    logp = tmp / 'launcher.log'

    def waited(ok, what):
        if walk.until(ok):
            return True
        check(False, f'{what}, within {CEILING} s')
        print(f'    in front: {w.state()}')
        print(f'    played: {plays()}')
        return False

    def plays():
        """The songs the daemon was told to play, in order, by their files' names"""
        out = []
        for line in list(daemon.got):
            f = line.split('\t')
            if f[0] == 'PLAY':
                path = next((x[5:] for x in f[1:] if x.startswith('path=')), '')
                out.append(path.rsplit('/', 1)[-1])
        return out

    def played(n, song):
        return lambda: len(plays()) >= n and plays()[n - 1] == song

    def mode():
        with closing(sqlite3.connect(f'file:{card / "userdata/zyperos.db"}?mode=ro', uri=True)) as db:
            row = db.execute("SELECT value FROM settings WHERE key='mp4.mode'").fetchone()
        return row[0] if row else None

    def front(row, song):
        """Up Next in front, the cursor on row `row`, which is `song`"""
        def ok():
            s = w.state()
            return s.get('screen', '').startswith(PAGE) and s.get('cursor') == row and s.get('focus') == title(song)
        return ok

    with open(logp, 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        w = walk.Walk(dsock, p, logp)
        try:
            ok = (waited(lambda: dsock.exists() or p.poll() is not None, 'the launcher up') and dsock.exists() and
                  waited(lambda: 'Open games' in w.drawn(), 'the home drawn'))
            if ok:
                ok = (walk.to_mp4_category(dsock, 'Music') and quit_check.demo_album(w) and
                      waited(lambda: w.at('Demo Library / First Light', title(SONGS[0])) and title(SONGS[3]) in w.drawn(),
                             'A on the first album: the album of five songs'))
            if ok:
                w.press('a')
                ok = (waited(played(1, SONGS[0]), 'A on the first song: PLAY sent for it') and
                      waited(lambda: 'Pause' in w.drawn(), 'Now Playing drawn, playing'))
            if ok:
                w.press('down')
                ok = waited(front(0, SONGS[0]), 'Down on Now Playing: Up Next, the cursor on the song playing')
            check(ok, 'the album of five songs plays from its first, and Up Next opens on the song playing')

            # A song ends while the cursor is lower in the list
            if ok:
                ok = w.to('down', title(SONGS[3]), PAGE) and waited(front(3, SONGS[3]), 'Down to the fourth song')
            if ok:
                daemon.end()
                ok = waited(played(2, SONGS[1]), 'the first song ends: the second plays by itself')
            if ok:
                ok = waited(front(2, SONGS[3]), 'the list moved up one, and the cursor with its song')
            check(ok, 'a song ends: the cursor stays on the song it was on, one row higher')

            # A song ends behind the Details of a song that waits
            if ok:
                w.press('x')
                ok = waited(lambda: 'Remove from Up Next' in w.drawn(), 'X on a song that waits: its Details')
            if ok:
                daemon.end()
                ok = waited(played(3, SONGS[2]), 'the second song ends behind them: the third plays by itself')
            if ok:
                w.press('b')
                ok = waited(front(1, SONGS[3]), 'B: Up Next again, the cursor on the song whose Details were open')
            check(ok, 'a song ends behind a song\'s Details: the cursor is on that song when they close')
            if ok:
                w.press('a')
                ok = waited(lambda: len(plays()) >= 4, 'A: a song played')
            check(ok and plays()[3] == SONGS[3], 'A then plays the song under the cursor, not the one after it')
            if ok and plays()[3] == SONGS[3]:
                # The list goes on from it: it is the first row, with the cursor
                ok = waited(front(0, SONGS[3]), 'the song played is the first row now')

            # The cursor on the song playing stays on the song playing
            if ok:
                daemon.end()
                ok = (waited(played(5, SONGS[4]), 'the fourth song ends: the fifth plays by itself') and
                      waited(front(0, SONGS[4]), 'the cursor on the first row, the song that plays now'))
            check(ok, 'the cursor on the song playing stays on the first row when the song ends')

            # The queue goes round (Repeat All): the list is five rows again, and
            # the cursor does not go down with the song that has just played
            if ok:
                daemon.end()
                ok = (waited(played(6, SONGS[0]), 'the last song ends: the first plays again, on Repeat All') and
                      waited(front(0, SONGS[0]), 'the cursor on the first row still, the song that plays'))
            check(ok, 'the cursor on the song playing stays on the first row when the queue goes round')

            # Any permutation is valid, including the original order. Check
            # membership and the playing row instead of assuming a random draw.
            expected = [title(song) for song in SONGS]
            if ok:
                before = plays()
                ok = (w.press('y') and waited(lambda: mode() == 'shuffle', 'Y in Up Next: shuffle saved') and
                      front(0, SONGS[0])() and sorted(w.rows()) == sorted(expected) and plays() == before)
            check(ok, 'Up Next shuffles all five songs without restarting the current song')
            if ok:
                ok = (w.press('y') and waited(lambda: mode() == 'in order', 'Y again: album order saved') and
                      front(0, SONGS[0])() and w.rows() == expected and plays() == before)
            check(ok, 'turning shuffle off restores album order without another PLAY')
            if ok:
                ok = (w.press('b') and waited(lambda: w.state().get('screen') == 'Now Playing', 'B: Now Playing') and
                      w.step('b', 'Demo Library / First Light', 'First Light') and
                      w.step('y', 'Now Playing') and waited(lambda: len(plays()) == len(before) + 1, 'Y: a fresh PLAY') and
                      mode() == 'shuffle' and plays()[-1] in SONGS and w.step('down', PAGE, title(plays()[-1])) and
                      sorted(w.rows()) == sorted(expected))
            check(ok, 'Y on the album plays a new shuffled queue of only that album')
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
        print('check-up-next: build-native/zyperos missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-upnext-'))
    try:
        card = tmp / 'card'
        rs.media_card(card)
        desk.card_sounds(card)
        quit_check.no_song_popup(card)
        for song in SONGS[3:]:
            with open(card / ALBUM / song, 'wb') as f:
                f.truncate(4200000)
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                       stdout=subprocess.DEVNULL)
        # Repeat All, which --set cannot write: it takes no setting a new card has not
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as dev, dev:
            dev.execute('INSERT OR REPLACE INTO settings(key, value) VALUES (?, ?)', ('mp4.mode', 'repeat all'))
        run(desk, tmp, card)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-up-next: {len(fails)} failed (the log in {tmp})')
        return 1
    print('check-up-next: a song that ends moves Up Next\'s list, and the cursor stays on its song')
    return 0


if __name__ == '__main__':
    sys.exit(main())
