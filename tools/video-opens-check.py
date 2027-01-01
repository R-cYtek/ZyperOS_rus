#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-video-opens: what the player shows from the press until a video's
first picture (DESIGN.md 11.93), on the real launcher in desk mode's dummy
window against check-pico8-mp4's stand-in daemon. A real one says a file's
size, and that it plays, once it has opened it: half a second and more on a
slow CPU. The stand-in says so when this check tells it to, and has frames of
its own (ZYPEROS_MP4_FRAMES), so every wait is for an event.

A song's page is told by its keys' words, which no video's page draws. From
the press on none is drawn, whatever comes meanwhile:
  - the title and the keys stand at once over an empty picture, and past
    hold-load the ring turns in it until the picture is here;
  - Up, Down, X, and back from the lock, all before the file is open;
  - A before it is open holds it, and is no second PLAY; once more lets it go;
  - B and then A on it before it is open: it goes on, also after a pause;
  - R1 to the next and the next by itself: an empty picture again, not the
    last one of the video before;
  - Repeat One: a round goes on over the last picture of the one before;
  - a file that does not open;
  - one with sound alone has the song's page, once it is open.

--binary PATH checks another launcher; --pictures DIR [--device ID] writes
the start as pictures instead, 0, 300 and 700 ms after the press and with the
picture there. build-native/zyperos must be built (make native)."""
import argparse
import importlib.machinery
import importlib.util
import mmap
import os
import shutil
import sqlite3
import struct
import subprocess
import sys
import tempfile
import time
from contextlib import closing
from pathlib import Path

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
SHOW = 'Videos/Night Ferry/'
ONE, TWO, THREE, FOUR, FIVE = (SHOW + f'Night Ferry - S01E0{n}.mp4' for n in (
    '1 - Low Tide', '2 - The Rope Locker', '3 - Harbor Watch', '4 - The Lamp Room', '5 - Fog Signal'))
SONG = {'Track', 'Mode', 'Stopped'}        # a song's page draws them, a video's never
W, H = 640, 360                            # the stand-in's pictures
BLUE, RED = (0, 0, 255), (254, 0, 0)       # as they are seen, BT.601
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


class Frames:
    """The daemon's shared pictures (src/mp4frame.h, version 2)"""
    HEAD, SLOT = 4096, 1920 * 1088 * 3 // 2

    def __init__(self, path):
        with open(path, 'wb') as f:
            f.truncate(self.HEAD + 3 * self.SLOT)
        self.f = open(path, 'r+b')
        self.m = mmap.mmap(self.f.fileno(), 0)
        self.serial = self.file = 0
        struct.pack_into('<II', self.m, 0, 0x4d503446, 2)

    def opened(self):
        """A file is open: the pictures there are the one before's"""
        self.file += 1
        struct.pack_into('<IIII', self.m, 16, self.file, 1, 1, 1)

    def picture(self, play, yuv):
        """One picture of PLAY `play`, a multiple of 128 wide"""
        self.serial += 1
        s = self.serial % 3
        at = self.HEAD + s * self.SLOT
        seq = struct.unpack_from('<I', self.m, 32 + 40 * s)[0]
        struct.pack_into('<I', self.m, 32 + 40 * s, seq | 1)
        self.m[at:at + len(yuv)] = yuv
        struct.pack_into('<IIIIII', self.m, 32 + 40 * s + 4, W, H, W, 0, self.serial, self.file)
        struct.pack_into('<IIIII', self.m, 180 + 20 * s, self.serial, play, 0, 1, 1)
        struct.pack_into('<I', self.m, 32 + 40 * s, (seq | 1) + 1)
        struct.pack_into('<II', self.m, 8, s, self.serial)


def plain(y, u, v):
    return bytes([y]) * (W * H) + bytes([u]) * (W * H // 4) + bytes([v]) * (W * H // 4)


class Daemon(quit_check.Daemon):
    """The stand-in, whose file is open when opens() says so"""

    def __init__(self, path, playing, frames):
        self.frames, self.asked, self.held, self.open = frames, {}, False, ''
        super().__init__(path, playing)
        self.state = 'stopped'

    def command(self, line):
        verb = line.split('\t')[0]
        if verb == 'PLAY':
            with self.lock:
                self.asked = dict(kv.split('=', 1) for kv in line.split('\t')[1:] if '=' in kv)
                self.held = False
                self.got.append(line)
        elif verb in ('PAUSE', 'RESUME') and self.asked:
            with self.lock:
                self.held = verb == 'PAUSE'
                self.got.append(line)
        else:
            super().command(line)

    def opens(self, video=f'{W}x{H}', why=None):
        """The file the last PLAY named is open, or does not open"""
        with self.lock:
            if not self.asked:                 # nothing waits: said by the check that waited for it
                return
            f, self.asked = self.asked, {}
            self.file, self.at = f['path'], float(f.get('at', 0))
            tail = f'\tpath={self.file}\tplay={f["play"]}'
            if why:
                self.state = 'stopped'
                self.send(f'ERROR\twhy={why}{tail}')
                self.send(f'STATE\tstate=stopped{tail}')
                return
            self.state = 'paused' if self.held or f.get('paused') == '1' else 'playing'
            self.play = int(f['play'])
            self.send(f'META\ttitle=\tartist=\talbum=\tlen={self.len:.1f}\tchapters=0\tvideo={video}\tsound=1')
            self.send(f'STATE\tstate={self.state}{tail}')
            # The same file again keeps its decoder, and its pictures' number
            if video != '0x0' and self.open != self.file:
                self.frames.opened()
            self.open = self.file

    def shows(self, yuv):
        self.frames.picture(self.play, yuv)


class Run:
    """One launcher on `card`, on the player's list of the show"""

    def __init__(self, desk, tmp, card, binary, device):
        short = Path(tempfile.gettempdir())
        self.tmp, self.device = tmp, device
        self.msock = short / f'zyvo-m-{os.getpid()}.sock'
        self.dsock = short / f'zyvo-d-{os.getpid()}.sock'
        self.cdir = short / f'zyvo-c-{os.getpid()}'
        self.cdir.mkdir(mode=0o700, exist_ok=True)
        (tmp / 'flags').mkdir(exist_ok=True)
        self.frames = Frames(tmp / 'frames')
        self.daemon = Daemon(str(self.msock), str(card / 'Videos/none.mp4'), self.frames)
        env = desk.card_env(card, None)
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                   ZYPEROS_DESK_SOCK=str(self.dsock), ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CTL_DIR=str(self.cdir),
                   ZYPEROS_MP4_SOCKET=str(self.msock), ZYPEROS_MP4_FRAMES=str(tmp / 'frames'), ZYPEROS_EQ_FILE=str(tmp / 'eq'))
        env.pop('ZYPEROS_HEADLESS', None)
        logp = tmp / 'launcher.log'
        self.out = open(logp, 'w')
        self.p = subprocess.Popen([str(binary), '--device', device], env=env, stdout=self.out, stderr=subprocess.STDOUT)
        self.view = walk.Walk(self.dsock, self.p, logp)
        self.n = 0

    def end(self):
        try:
            walk.ask(self.dsock, 'quit')
            self.p.wait(timeout=CEILING)
        except (OSError, subprocess.TimeoutExpired, ValueError):
            pass
        if self.p.poll() is None:
            self.p.kill()
            self.p.wait()
        self.daemon.close()
        self.out.close()
        if self.dsock.exists():
            self.dsock.unlink()
        shutil.rmtree(self.cdir, ignore_errors=True)

    def waited(self, ok, what):
        if walk.until(ok):
            return True
        check(False, f'{what}, within {CEILING} s')
        keep = [l for l in self.view.text().splitlines() if 'fit: drawn: ' in l or l.startswith(('mp4', 'lock'))]
        print('    ' + '\n    '.join(keep[-30:] + [l for l in list(self.daemon.got) if l.startswith('PLAY')]))
        return False

    def key(self, k):
        walk.tap(self.dsock, k)

    def to_show(self):
        v = self.view
        return (self.waited(lambda: v.up(), 'the launcher up') and walk.to_mp4_category(self.dsock, 'Videos') and
                self.waited(lambda: v.at('MP4 / Videos / Shows', 'Night Ferry'), 'MP4 > Videos: the show') and
                v.step('a', 'MP4 / Videos / Night Ferry', 'Low Tide'))

    def shot(self, path=None):
        self.n += 1
        path = path or self.tmp / f'{self.n:03d}.png'
        walk.ask(self.dsock, f'shot {path}')
        return path

    def middle(self):
        """The middle of the picture's place: the pixels of a box as wide as
        the ring's disc, (r, g, b) each"""
        bpp, img = quit_check.png.load(str(self.shot()), 480)
        return [tuple(img[y][x * bpp:x * bpp + 3]) for y in range(215, 265) for x in range(295, 345)]

    def empty(self):
        return all(max(p) < 12 for p in self.middle())

    def ring(self):
        """The white dots on black"""
        px = self.middle()
        return sum(min(p) > 180 for p in px) >= 20 and sum(max(p) < 12 for p in px) > len(px) // 3

    def colored(self, want):
        return lambda: all(sum(abs(a - b) for a, b in zip(p, want)) < 40 for p in self.middle()[::50])

    def song(self):
        return SONG & set(self.view.drawn_afresh())


def steps(r):
    v, d = r.view, r.daemon
    ok = r.to_show()
    check(ok, "the show's page")
    if not ok:
        return
    blue, red = plain(41, 240, 110), plain(81, 90, 240)

    # The press, and the file not open yet
    v.afresh()
    r.key('a')
    ok = r.waited(lambda: len(d.plays()) == 1, 'A: PLAY sent') and \
        r.waited(lambda: 'Low Tide' in ' '.join(v.drawn_afresh()) and {'Pause', 'Episodes'} <= set(v.drawn_afresh()),
                 "the video's page, its title and its keys")
    check(ok, 'from the press on its title and its keys, before the file is open')
    ok = r.waited(r.ring, 'the ring, past hold-load')
    check(ok, 'the ring turns where the picture will be')

    # What can be pressed meanwhile
    r.key('up')
    ok = r.waited(lambda: 'No subtitles for this video' in v.drawn_afresh(), 'Up: its subtitles')
    r.key('down')
    ok = ok and r.waited(lambda: v.state().get('focus', '').endswith('Low Tide'), 'Down: its episodes')
    r.key('b')
    ok = ok and r.waited(r.ring, 'B: the ring again')
    r.key('x')
    ok = ok and r.waited(lambda: 'VHS Effect' in v.drawn_afresh(), 'X: its details')
    r.key('b')
    ok = ok and r.waited(r.ring, 'B: the ring again')
    check(ok, 'Up, Down and X have their panels before it is open')

    def count(line):
        return v.text().count(line)

    n = count('lock: unlocked')
    walk.ask(r.dsock, 'press menu')
    ok = r.waited(lambda: 'menu' in v.state().get('held', []), 'MENU held')
    walk.ask(r.dsock, 'press l2')
    ok = ok and r.waited(lambda: count('lock: locked') == 1, 'MENU and L2: locked')
    walk.ask(r.dsock, 'release l2')
    walk.ask(r.dsock, 'release menu')
    walk.ask(r.dsock, 'press select+start')
    ok = ok and r.waited(lambda: count('lock: unlocked') > n, 'SELECT and START held: unlocked')
    walk.ask(r.dsock, 'release select+start')
    ok = ok and r.waited(r.ring, 'back from the lock: the ring again')
    check(ok, 'and the lock comes and goes over it')

    def held():
        return [l for l in list(d.got) if l in ('PAUSE', 'RESUME')]

    r.key('a')
    ok = r.waited(lambda: 'PAUSE' in d.got, 'A: held')
    check(ok and len(d.plays()) == 1, f'A holds what is opening: PAUSE, and no second PLAY ({len(d.plays())})')
    r.key('a')
    ok = r.waited(lambda: len(held()) == 2, 'A: let go')
    r.key('a')
    ok = ok and r.waited(lambda: len(held()) == 3, 'A: held again')
    check(ok and held() == ['PAUSE', 'RESUME', 'PAUSE'], f'and lets it go, and holds it ({held()})')
    got = r.song()
    check(not got, f"no pass of all this drew a song's page ({sorted(got)})")

    d.opens()
    ok = r.waited(lambda: 'Play' in v.drawn_afresh(), 'open, and held: A plays')
    r.key('a')
    d.shows(blue)
    ok = ok and r.waited(r.colored(BLUE), 'its first picture')
    check(ok, 'the picture takes the place of the ring')

    # The next, by a key and by itself
    for how, name, yuv, rgb in (('R1', TWO, red, RED), ('its end', THREE, blue, BLUE)):
        n = len(d.plays())
        v.afresh()
        if how == 'R1':
            r.key('r1')
        else:
            d.end()
        ok = r.waited(lambda: len(d.plays()) > n and d.plays()[-1].endswith(name), f'{how}: the next')
        ok = ok and r.waited(lambda: r.empty() or r.ring(), 'an empty picture')
        ok = ok and r.waited(r.ring, 'and then the ring')
        d.opens()
        for _ in range(3):
            walk.ask(r.dsock, 'state')
        check(ok and r.ring(), f'{how}: no picture of the video before, open or not')
        d.shows(yuv)
        ok = r.waited(r.colored(rgb), 'its own first picture')
        got = r.song()
        check(ok and not got, f"{how}: the video's page from one to the next ({sorted(got)})")

    # B, and A on it again before it is open
    v.afresh()
    r.key('a')
    ok = r.waited(lambda: d.state == 'paused' and 'Play' in v.drawn_afresh(), 'A: the third paused')
    r.key('b')
    ok = ok and r.waited(lambda: v.at('MP4 / Videos / Night Ferry'), "B: the show's page") and v.to('up', 'The Rope Locker')
    for press, want in (('nothing', []), ('A, held', ['PAUSE', 'RESUME'])):
        n, plays = len(held()), len(d.plays())
        v.afresh()
        r.key('a')
        ok = ok and r.waited(lambda: len(d.plays()) > plays and d.plays()[-1].endswith(TWO), 'A: the second') and r.waited(r.ring, 'the ring')
        if want:
            r.key('a')
            ok = ok and r.waited(lambda: len(held()) > n, 'A: held')
        r.key('b')
        ok = ok and r.waited(lambda: v.at('MP4 / Videos / Night Ferry', 'The Rope Locker'), "B: the show's page")
        r.key('a')
        ok = ok and r.waited(r.ring, 'A on it again: the ring')
        got = held()[n:]
        check(ok and got == want and len(d.plays()) == plays + 1, f'{press}, then B and A before it is open: {got or "nothing"} sent')
        d.opens()
        ok = ok and r.waited(lambda: d.state == 'playing', 'it plays')
        d.shows(red)
        check(ok and r.waited(r.colored(RED), 'its picture'), 'and it opens playing')
        if not want:
            # The first again as another plays, so that the second is asked for anew
            r.key('b')
            ok = ok and r.waited(lambda: v.at('MP4 / Videos / Night Ferry'), "B: the show's page") and v.to('up', 'Low Tide')
            r.key('a')
            ok = ok and r.waited(lambda: d.plays()[-1].endswith(ONE), 'A: the first')
            d.opens()
            d.shows(blue)
            ok = ok and r.waited(r.colored(BLUE), 'its picture')
            r.key('b')
            ok = ok and r.waited(lambda: v.at('MP4 / Videos / Night Ferry'), "B: the show's page") and v.to('down', 'The Rope Locker')
    r.key('r1')
    ok = r.waited(lambda: d.plays()[-1].endswith(THREE), 'R1: the third')
    d.opens()
    d.shows(blue)
    ok = ok and r.waited(r.colored(BLUE), 'its picture')

    # One that does not open
    v.afresh()
    r.key('r1')
    ok = r.waited(lambda: d.plays()[-1].endswith(FOUR), 'R1: the fourth') and r.waited(r.ring, 'the ring')
    d.opens(why='Invalid data found when processing input')
    ok = ok and r.waited(lambda: v.at('MP4 / Videos / Night Ferry'), "the show's page again")
    got = r.song()
    check(ok and not got, f"one that does not open: the video's page until it is left ({sorted(got)})")

    # Sound alone
    ok = v.to('down', 'Fog Signal')
    v.afresh()
    r.key('a')
    ok = ok and r.waited(lambda: d.plays()[-1].endswith(FIVE), 'A on the fifth') and r.waited(r.ring, 'the ring')
    got = r.song()
    d.opens(video='0x0')
    ok = ok and r.waited(lambda: r.song(), "a song's page")
    check(ok and not got, f"sound alone: a song's page, once it is open ({sorted(got)})")


def rounds(r):
    """Repeat One: the last picture of a round stands until the next one's
    first, open or not, and the ring does not come over it"""
    d = r.daemon
    if not r.to_show():
        return
    r.key('a')
    ok = r.waited(lambda: len(d.plays()) == 1, 'A: PLAY sent')
    for n, yuv, rgb in ((2, plain(41, 240, 110), BLUE), (3, plain(81, 90, 240), RED)):
        d.opens()
        d.shows(yuv)
        ok = ok and r.waited(r.colored(rgb), "the round's picture")
        d.end()
        ok = ok and r.waited(lambda: len(d.plays()) == n and d.plays()[-1].endswith(ONE), 'its end: the same once more')
        stands = True
        until = time.monotonic() + 1          # twice hold-load
        while ok and stands and time.monotonic() < until:
            stands = r.colored(rgb)()
        check(ok and stands, f'round {n}: the last picture stands as it opens')
    d.opens()
    for _ in range(3):
        walk.ask(r.dsock, 'state')
    check(ok and r.colored(RED)(), 'and once it is open, until its own first')


def pictures(r, into):
    """The start as it is seen, with a file that opens 700 ms after the press"""
    if not r.to_show():
        return
    r.key('a')
    if not r.waited(lambda: len(r.daemon.plays()) == 1, 'A: PLAY sent'):
        return
    at = time.monotonic()
    into.mkdir(parents=True, exist_ok=True)
    for ms in (0, 300, 700):
        # The press's own frame is drawn a pass after PLAY went out
        time.sleep(max(0, at + (ms or 40) / 1000 - time.monotonic()))
        r.shot(into / f'{r.device}-{ms:03d}.png')
    r.daemon.opens()
    r.daemon.shows(Path(os.environ['OPENS_YUV']).read_bytes() if 'OPENS_YUV' in os.environ else plain(41, 240, 110))
    time.sleep(0.4)
    r.shot(into / f'{r.device}-picture.png')
    print(f'check-video-opens: pictures in {into}')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--binary', type=Path, default=ROOT / 'build-native/zyperos')
    ap.add_argument('--pictures', type=Path)
    ap.add_argument('--device', default='pixel2')
    o = ap.parse_args()
    if not o.binary.is_file():
        print(f'check-video-opens: {o.binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-videoopens-'))
    run = None
    try:
        card = tmp / 'card'
        rs.media_card(card)
        desk.card_sounds(card)
        quit_check.no_song_popup(card)
        for kind in ('Music', 'Audiobooks', 'Videos'):
            shutil.rmtree(card / kind, ignore_errors=True)
        (card / SHOW).mkdir(parents=True)
        for f in (ONE, TWO, THREE, FOUR, FIVE):
            (card / f).write_bytes(b'stand-in')
        subprocess.run([str(o.binary), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                       stdout=subprocess.DEVNULL)
        if o.pictures:
            run = Run(desk, tmp, card, o.binary, o.device)
            pictures(run, o.pictures)
        else:
            again = tmp / 'again'
            shutil.copytree(card, again / 'card')
            with closing(sqlite3.connect(again / 'card/userdata/zyperos.db')) as db, db:
                db.execute("INSERT OR REPLACE INTO settings(key,value) VALUES('video.mode','repeat one')")
            run = Run(desk, tmp, card, o.binary, o.device)
            steps(run)
            run.end()
            run = Run(desk, again, again / 'card', o.binary, o.device)
            rounds(run)
    except (OSError, subprocess.TimeoutExpired, ValueError) as e:
        check(False, f'the launcher answered its socket ({e})')
    finally:
        if run:
            run.end()
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-video-opens: {len(fails)} failed (logs and shots in {tmp})')
        return 1
    if not o.pictures:
        print("check-video-opens: a video's page from the press to its first picture, and no song's page on the way")
    return 0


if __name__ == '__main__':
    sys.exit(main())
