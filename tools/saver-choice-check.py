#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-saver-choice: MENU > Screensaver > Shows, a choice under the cursor
shown running and large (src/saver_choice.c), in the launcher itself, in desk mode
(src/device/desk.h) over its control socket, with a stand-in mp4d that says
which clip it is asked for.

The shelf is drawn behind a menu each frame and stops whatever clip plays
while nothing of its own does. The choice's clip has to go on over it, and to
stop once the player is back in the list. And Album on a new card, whose one
picture is the screenshot the tutorial asked for, shows three frames
of Fetch, its card going as each has been read (needs Pillow). build-native/zyperos must be built
(make native)."""
import importlib.util
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))   # $(PYIMG) -I leaves it out
import scratch  # noqa: E402

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('chords', ROOT / 'tools/tour-chords-check.py')
desk = importlib.util.module_from_spec(spec)
spec.loader.exec_module(desk)
ask, until = desk.ask, desk.until
spec = importlib.util.spec_from_file_location('zyper_check', ROOT / 'tools/zyper-check.py')
pngs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pngs)

bad = 0


def check(ok, what):
    global bad
    print('  %s %s' % ('ok  ' if ok else 'FAIL', what))
    bad += not ok


def look(sock, png):
    """The screen as it is now, a grid of its pixels"""
    ask(sock, 'shot %s' % png)
    img = until(lambda: shot_read(png), bool, 5)
    w, h = len(img[1][0]) // img[0], len(img[1])
    return [pngs.px(img, x, y) for y in range(h // 40, h, h // 20) for x in range(w // 40, w, w // 20)]


def shot_read(png):
    try:
        return pngs.load(str(png), 9999)
    except Exception:      # not all of it is on the disk yet
        return None


def apart(a, b):
    """The part of two looks that is not the same picture"""
    return sum(max(abs(p - q) for p, q in zip(x, y)) > 24 for x, y in zip(a, b)) / len(a)


class Mp4d:
    """The daemon's socket: READY, and every clip it is asked for ('' for none)"""
    def __init__(self, path):
        self.asked = []
        self.s = socket.socket(socket.AF_UNIX)
        self.s.bind(str(path))
        self.s.listen(2)
        threading.Thread(target=self.accept, daemon=True).start()

    def accept(self):
        while True:
            c, _ = self.s.accept()
            c.sendall(b'READY\tproto=7\nSTATE\tstate=stopped\tpath=\nSINK\tdevice=default\n')
            threading.Thread(target=self.read, args=(c,), daemon=True).start()

    def read(self, c):
        buf = b''
        while b := c.recv(4096):
            *lines, buf = (buf + b).split(b'\n')
            for line in lines:
                if line.startswith(b'SNAP'):
                    kv = dict(x.split('=', 1) for x in line.decode().split('\t')[1:])
                    self.asked.append(kv.get('path', ''))


def surface():
    """The boxes' color, in both themes"""
    row = re.search(r'\("surface",\s*"(\w{6})",\s*"(\w{6})"', (ROOT / 'design/tools/designdef.py').read_text())
    return [tuple(bytes.fromhex(c)) for c in row.groups()]


def card_seen(sock, png, colors):
    """Whether the card is at the demo's foot: its color, left of the middle"""
    ask(sock, 'shot %s' % png)
    im = Image.open(png).convert('RGB')
    w, h = im.size
    foot = im.crop((int(w * .08), int(h * .72), int(w * .5), int(h * .86)))
    n = sum(k for k, c in foot.getcolors(1 << 24) if c in colors)
    return n > foot.width * foot.height * .08


def main():
    if not desk.BINARY.is_file():
        print('FAIL no build-native/zyperos: make native first', file=sys.stderr)
        return 1
    base = Path(tempfile.mkdtemp(prefix='zysc-', dir='/tmp'))
    env = desk.card(base / 'card')
    games = next(p for p in (base / 'card/Roms').iterdir() if p.is_dir())
    (games / '.media').mkdir()
    (games / '.media/Alpha.mp4').write_bytes(b'a clip')
    # What a new card has after the tutorial: its Take a Screenshot, no more
    tour = base / 'card/ZyperOS/res/tour'
    tour.parent.mkdir()
    tour.symlink_to(ROOT / 'design/illustrations/tour', target_is_directory=True)
    # The tutorial owns only Fetch stills. They must be distinct, or the
    # captions could cycle over the same picture and the timing test pass.
    frames = sorted((tour / 'album').glob('*.png'))
    check([f.name for f in frames] == [f'Fetch-{n}.png' for n in (1, 2, 3)],
          "the tutorial has exactly three Fetch frames")
    with_pixels = set()
    for frame in frames:
        with Image.open(frame) as img:
            with_pixels.add(img.convert("RGB").tobytes())
    check(len(with_pixels) == 3, "the Fetch frames show three different moments")
    shot = base / 'card/Screenshots/ZyperOS'
    shot.mkdir(parents=True)
    shutil.copyfile(ROOT / 'design/illustrations/tour/home-spotlight-dark.png', shot / 'ZyperOS 2026-12-23 08.12.54.png')
    for d in ('flags', 'ctl'):
        (base / d).mkdir()
    sock, mp4 = base / 's', base / 'm'
    env.pop('ZYPEROS_HEADLESS', None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_MP4_SOCKET=str(mp4), ZYPEROS_FLAG_DIR=str(base / 'flags'),
               ZYPEROS_CTL_DIR=str(base / 'ctl'))
    daemon = Mp4d(mp4)
    subprocess.run([str(desk.BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    log = open(base / 'log', 'w')
    p = subprocess.Popen([str(desk.BINARY), '--device', 'pixel2'], env=env, stdout=log, stderr=subprocess.STDOUT)
    on = lambda: str(ask(sock, 'state').get('focus'))
    try:
        until(sock.exists, bool, 20)
        time.sleep(1.5)
        ask(sock, 'tap menu 40')
        time.sleep(0.8)
        def row(name, tabs):
            """The cursor on the row `name`, through `tabs` of the menu's tabs"""
            for _ in range(tabs):
                for _ in range(20):
                    if name in on():
                        return True
                    ask(sock, 'tap down 40')
                    time.sleep(0.08)
                ask(sock, 'tap r1 40')
                time.sleep(0.4)
            return name in on()

        check(row('Screensaver', 9), 'MENU has Screensaver (%s)' % on())
        ask(sock, 'tap a 40')
        time.sleep(0.5)
        check(row('Shows', 1), 'its page has Shows (%s)' % on())
        ask(sock, 'tap a 40')
        time.sleep(0.5)
        check('Clock' in on(), "A opens its list, on Clock, the one that is on (%s)" % on())
        # Before the line is round, and once the picture has grown
        small = look(sock, base / 'small.png')
        big = until(lambda: look(sock, base / 'big.png'), lambda b: apart(small, b) > 0.6, 6)
        check(apart(small, big) > 0.6, "resting on it shows the clock over the list and most of the screen (%d%% of it another picture)"
              % (100 * apart(small, big)))
        ask(sock, 'tap b 40')
        back = until(lambda: look(sock, base / 'back.png'), lambda b: apart(small, b) < 0.3, 4)
        check(apart(small, back) < 0.3 and 'Clock' in on(), 'and B puts it back, the list still there (%d%%, %s)' % (100 * apart(small, back), on()))
        ask(sock, 'tap down 40')
        time.sleep(0.5)
        check('Game Videos' in on(), 'its list, on Game Videos (%s)' % on())
        clip = until(lambda: daemon.asked[-1:], lambda a: a and a[0].endswith('Alpha.mp4'), 6)
        check(clip and clip[0].endswith('Alpha.mp4'), "resting on it asks for a game's clip (%s)" % clip)
        # From the line's start until it is large and a while after, every word
        # the daemon got: the card has one clip, so it is never asked to stop
        since = len(daemon.asked) - 1
        time.sleep(3)
        dark = daemon.asked[since:].count('')
        check(not dark, 'which goes on as it grows, and with the shelf drawn behind it (stopped %d times)' % dark)
        ask(sock, 'tap b 40')
        gone = until(lambda: daemon.asked[-1:], lambda a: a == [''], 4)
        check(gone == [''], 'and B, back to the list, stops it (%s)' % gone)
        check('Game Videos' in on(), 'with the cursor where it was (%s)' % on())
        said = lambda: [l for l in (base / 'log').read_text(errors='replace').splitlines() if 'starts, Album' in l][-1:]
        ask(sock, 'tap down 40')
        got = until(said, bool, 6)
        check(got and got[0].endswith("3 of ZyperOS's own"),
              "Album, on a card with the tutorial's screenshot alone, shows three Fetch frames (%s)" % got)
        # Its card: there as the picture grows, then the picture alone for a
        # while, then there for the next picture
        seen, end = [], time.monotonic() + 14
        while time.monotonic() < end:
            seen.append((time.monotonic(), card_seen(sock, base / 'shot.png', surface())))
            time.sleep(0.1)
        turns = [x for i, x in enumerate(seen) if not i or x[1] != seen[i - 1][1]] + [seen[-1]]
        spans = [(on_, b[0] - a) for (a, on_), b in zip(turns, turns[1:])]
        alone = [i for i, (on_, s) in enumerate(spans) if not on_ and s > 1.5]
        check(alone and any(on_ and s > 1.5 for on_, s in spans[alone[0] + 1:]),
              "its card goes, the picture has the screen, and the next one's comes (%s)"
              % ', '.join('%s %.1f s' % ('card' if on_ else 'none', s) for on_, s in spans))
    finally:
        if p.poll() is None:
            p.kill()
        p.wait()
        log.close()
        if bad:
            print(''.join((base / 'log').read_text(errors='replace').splitlines(True)[-15:]))
        shutil.rmtree(base, ignore_errors=True)
    return 1 if bad else 0


sys.exit(main())
