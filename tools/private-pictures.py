#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-private-pictures: no picture of a recording holds a secret, looked
for in what was drawn and not in what the launcher says of itself
(tools/private-watch.c follows each secret from its text to the frame).

1. Every pose there is (tools/i18n-shots.py's), drawn with a capture
   listening: a frame with a secret goes up only once the capture has said it
   is hidden. The joining code follows the same rule. CAP_SENSITIVE
   allows only the confirmed live sender (make check-zycap-sign).
   A CAP_LIVE frame must never contain a secret.
   Each name from outside (a network, a headset, an account, a computer,
   another handheld, an address) comes from src/posename.h, which starts it
   with one odd word here, so the one word finds them all, and a new one too.
   An address is known by its form as well, and a QR code is read: a page
   anybody may open is no secret, one with the ticket of somebody's logs is.
   Not looked for here is the code that two handhelds of Sync compare, which is
   made of their IDs: each page with it has the other's name too, so the frame
   is hidden by that, and make check-private holds the code's own mark.
   The word, the code and what a pose searches for have to be seen in at least
   one pose, so a watcher that sees nothing fails.
2. Recordings as a player makes them, in desk mode, with the real capture and
   encoder over the launcher's own frames (tools/private-panel.c): each private
   page opened and left, a jump from it, the lock replacing it, Quick
   Settings over one, and the
   launcher killed with the page up. What was typed to search is on the page of
   what it found too, and in no file's name, a screenshot's neither. The
   screenshot's button ends a recording and takes no picture of the page.
   Every picture of the file is read back. The same walk with a capture
   that hides nothing (zycap --show) has to show the secret, or the test is
   blind.

    tools/private-pictures.py [--poses-only] [--walk-only] [NAME...]

A NAME is a pose, or with --walk-only a word of a recording's name ("lock").
build-native/ must have zyperos, zyrec, private-watch and private-panel."""
import importlib.util
import mmap
import multiprocessing
import os
import re
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILT = ROOT / 'build-native'
BINARY = BUILT / 'zyperos'
WATCH = BUILT / 'private-watch.so'
PRELOAD = 'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD'

# What the poses show that is a secret (src/private.h). A pose gets each name
# from outside from src/posename.h, which starts it with this word here, and
# each code of four digits is this one: no list of what the poses call things.
# make check-private finds a pose with a name of its own.
WORD, CODE = 'Qxz', '7392'
# A pose's own: what it types to search, and the made-up devices' IDs
TYPED_FLAGS = ('--search', '--cheats-query')


def secrets(shots):
    """The words to look for, and how many of them have to be seen"""
    typed = {v[2][i + 1] for v in shots.values() for i, f in enumerate(v[2][:-1]) if f in TYPED_FLAGS}
    must = [WORD, CODE] + sorted(w for w in typed if len(w) > 2)
    ids = re.findall(r'#define SHOT_\w+\s+"([A-Z0-9]{7})-', (ROOT / 'src/syncd.c').read_text())
    return must + ids, len(must)


# Poses that are here for the name on them: each has to show it, or its green
# says nothing. A name of Quick Settings stands alone in its own, since one
# mark hides the frame for two
NAMED_POSES = ('quick-network', 'quick-headset')
# Drawn as the Pixel 2, but what it has not: Bluetooth's tile, which says the
# headset's name where it is a wide one, as on the Smart Pro
DRAWN_AS = {'quick-headset': 'smartpro'}
# What the walk types: whatever letter the keyboard opens on, three times
TYPED = [chr(c) * 3 for c in range(ord('a'), ord('z') + 1)] + ['AAA', 'GGG', 'QQQ']
# A QR code, read (tools/qrread.h): a page on the web with none of the words in
# its address is no secret, and has no bit
QR = 31
# An address, by its form: one can be made of a number, with no text to put a
# word in front of
ADDRESS = 30
# src/capshare.h's hello, as this tree has it: five words, one more with the
# cast (`share`), then the program's name
_CAP = (ROOT / 'src/capshare.h').read_text()
MAGIC, VERSION = 0x5041435A, int(re.search(r'#define CAP_VERSION\s+(\d+)', _CAP)[1])
HELLO = struct.Struct(f'{5 + _CAP.split("} cap_hello;")[0].rsplit("typedef struct", 1)[1].count("share;")}I16s')
HIDE, SENSITIVE = 2, 4
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}', flush=True)
    if not ok:
        fails.append(what)


# ---- a pose, run in the launcher's place by i18n-shots -----------------------

def capture(door, state, joined):
    """A capture that answers: what it was told last, in `state` before the answer goes"""
    while True:
        try:
            s, _ = door.accept()
        except OSError:
            return
        hello = b''
        while len(hello) < HELLO.size:
            b = s.recv(HELLO.size - len(hello))
            if not b:
                break
            hello += b
        if len(hello) == HELLO.size and HELLO.unpack(hello)[:3] == (MAGIC, VERSION, 2):
            state[0] = HIDE  # A new screen blocks the capture until its first message.
            joined.append(HELLO.unpack(hello)[-1].split(b'\0')[0].decode())
            s.sendall(struct.pack('5I', MAGIC, VERSION, 1, 30, 0))
            while True:
                m = s.recv(4, socket.MSG_WAITALL)
                if len(m) < 4:
                    break
                state[0] = struct.unpack('I', m)[0]
                s.sendall(m)
        state[0] = 0
        s.close()


def pose(argv):
    out = Path(os.environ['PRIVATE_PICTURES_OUT'])
    name = Path(argv[argv.index('--shot') + 1]).stem
    tmp = Path(tempfile.mkdtemp(prefix='zypv.', dir='/tmp'))
    env = dict(os.environ)
    flags = Path(env.get('ZYPEROS_FLAG_DIR') or tmp)
    # By a short name: a socket's whole path has about a hundred letters
    (tmp / 'f').symlink_to(flags)
    env['ZYPEROS_FLAG_DIR'] = str(tmp / 'f')
    (tmp / 'state').write_bytes(b'\0')
    (tmp / 'log').touch()
    door = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM if sys.platform == 'darwin' else socket.SOCK_SEQPACKET)
    door.bind(str(tmp / 'capture.sock'))
    door.listen(2)
    if flags != tmp:
        (flags / 'capture.sock').unlink(missing_ok=True)
        (flags / 'capture.sock').symlink_to(tmp / 'capture.sock')
    joined = []
    with open(tmp / 'state', 'r+b') as f:
        state = mmap.mmap(f.fileno(), 1)
        threading.Thread(target=capture, args=(door, state, joined), daemon=True).start()
        env.update({PRELOAD: str(WATCH), 'PRIVATE_WATCH_LOG': str(tmp / 'log'), 'PRIVATE_WATCH_STATE': str(tmp / 'state')})
        r = subprocess.run([str(BINARY), *argv], env=env)
    with open(out / f'{name}.frames', 'w') as f:
        f.write(f'joined {len(joined)}\n' + (tmp / 'log').read_text())
    shutil.rmtree(tmp, ignore_errors=True)
    return r.returncode


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def some(args):
    names, out, words, template = args
    os.environ.update(PRIVATE_PICTURES_OUT=out, PRIVATE_WATCH_WORDS=words, ZYPEROS_HEADLESS='1',
                      ZYPEROS_POSE_WORD=WORD, ZYPEROS_POSE_CODE=CODE, PRIVATE_WATCH_ADDRESSES='1',
                      SDL_VIDEODRIVER='dummy', SDL_RENDER_DRIVER='software')
    shots = load('i18n_shots', 'tools/i18n-shots.py')
    broke = []
    for device in ('pixel2', *sorted(set(DRAWN_AS.values()))):
        on_it = [n for n in names if DRAWN_AS.get(n, 'pixel2') == device]
        if on_it:
            got = shots.run_language('en', shots.shot_list(on_it), Path(__file__).resolve(), Path(out) / 'png',
                                     device=device, template=Path(template))
            broke += [f for f in got[3] if 'failed twice' in f]
    return broke


def poses(only):
    shots = load('i18n_shots', 'tools/i18n-shots.py')
    SECRETS, must = secrets(shots.shot_list())
    listed = shots.shot_list()
    names = sorted(n for n in listed if not only or n in only)
    sensitive = 0
    seen = [0] * 32
    hidden = clean = 0
    with tempfile.TemporaryDirectory(prefix='zypp.', dir='/tmp') as tmp:
        words = Path(tmp) / 'words'
        words.write_text('\n'.join(SECRETS) + '\n')
        out = Path(tmp) / 'out'
        (out / 'png').mkdir(parents=True)
        shots.make_cards(Path(tmp) / 'template')
        n = 3
        with multiprocessing.get_context('spawn').Pool(n) as pool:
            drawn = pool.map_async(some, [(names[i::n], str(out), str(words), str(Path(tmp) / 'template'))
                                          for i in range(n)])
            # Said as they are drawn: a check that writes nothing for two
            # minutes is taken for one that hangs (tools/check-run.py)
            said = 0
            while not drawn.ready():
                drawn.wait(20)
                done = len(list(out.glob('*.frames')))
                if done > said:
                    print(f'       {done} of {len(names)} poses drawn', flush=True)
                said = done
            broke = sum(drawn.get(), [])
            # Finish each worker's scratch cleanup before Pool.__exit__
            # tries to terminate it while it closes its own resources.
            pool.close()
            pool.join()
        for b in broke:
            check(False, b)
        for name in names:
            f = out / f'{name}.frames'
            lines = f.read_text().split('\n') if f.is_file() else ['joined 0']
            frames = [l.split() for l in lines[1:] if l]
            if lines[0] != 'joined 1' or not frames:
                check(False, f'{name}: drawn with no capture listening ({lines[0]}, {len(frames)} frames)')
                continue
            bad = set()
            if name in ('share-code', 'share-watching', 'share-watching-open', 'share-code-long',
                        'share-hotspot', 'share-hotspot-address'):
                check(any(int(f[2], 16) and int(f[1]) == SENSITIVE for f in frames),
                      f'{name}: the synthetic code is present and needs consent')
            if name in NAMED_POSES:
                check(any(int(f[2], 16) & 1 for f in frames), f'{name}: its name is on it')
            for k, said, bits in frames:
                bits = int(bits, 16)
                for i in range(32):
                    if bits >> i & 1:
                        seen[i] += 1
                        if int(said) not in (HIDE, SENSITIVE):
                            bad.add({QR: 'a QR code', ADDRESS: 'an address'}.get(i) or SECRETS[i])
                hidden += int(said) == HIDE
                sensitive += int(said) == SENSITIVE
                clean += not bits
            if bad:
                check(False, f'{name}: on the panel with the capture looking: {", ".join(sorted(bad))}')
    if not only:
        for i, s in [*enumerate(SECRETS[:must]), (QR, 'a QR code'), (ADDRESS, 'an address')]:
            check(seen[i] > 0, f'{s}: seen in {seen[i]} frames')
    check(len(names) > 0, f'{len(names)} poses: {hidden} frames hidden, {sensitive} for a confirmed viewer only, {clean} with no secret')


# ---- recordings --------------------------------------------------------------

mk = None


class Walk:
    """The launcher in desk mode, recording itself"""

    def __init__(self, show):
        global mk
        mk = mk or load('menukeys_check', 'tools/menukeys-check.py')
        self.tmp = tmp = Path(tempfile.mkdtemp(prefix='zypw.', dir='/tmp'))
        self.base = base = tmp / 'card'
        for d in ('ZyperOS', 'Roms', 'userdata', 'shared', 'web'):
            (base / d).mkdir(parents=True)
        (tmp / 'flags').mkdir()
        sfc = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
               if l.startswith('sys|') and l.split('|')[4] == 'SFC']
        (base / 'ZyperOS/systems.cfg').write_text(sfc[0] + '\n')
        (base / 'ZyperOS/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
        shutil.copy(BUILT / 'zyrec', base / 'ZyperOS/zyrec')
        shutil.copy(BUILT / 'private-panel', base / 'ZyperOS/zycap-real')
        (base / 'ZyperOS/zycap').write_text(
            f'#!/bin/sh\nexec "{base}/ZyperOS/zycap-real" "$@"{" --show" if show else ""}\n')
        (base / 'ZyperOS/zycap').chmod(0o755)
        folder = base / 'Roms' / sfc[0].split('|')[2]
        folder.mkdir(parents=True)
        for g in mk.GAMES:
            (folder / f'{g}.sfc').touch()
        (tmp / 'words').write_text('\n'.join(TYPED) + '\n')
        (tmp / 'panel').write_bytes(b'\0' * (8 + 640 * 480 * 4))
        env = dict(os.environ, ZYPEROS_ROOT=str(base / 'ZyperOS'), ZYPEROS_CARD=str(base),
                   ZYPEROS_ROMS=str(base / 'Roms'), ZYPEROS_USERDATA=str(base / 'userdata'),
                   ZYPEROS_SHARED=str(base / 'shared'), ZYPEROS_WEB=str(base / 'web'),
                   ZYPEROS_FONT=str(ROOT / 'design/fonts/menu.ttf'))
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
        (base / 'ZyperOS/.last').write_text('SFC\nAlpha.sfc\n\n')
        self.sock = tmp / 'desk.sock'
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='software',
                   ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_FLAG_DIR=str(tmp / 'flags'),
                   ZYPEROS_CTL_DIR=str(tmp / 'ctl'), PRIVATE_WATCH_WORDS=str(tmp / 'words'),
                   PRIVATE_WATCH_LOG=str(tmp / 'log'), PRIVATE_WATCH_PANEL=str(tmp / 'panel'))
        env.pop('ZYPEROS_HEADLESS', None)
        env[PRELOAD] = str(WATCH)
        self.logfile = tmp / 'launcher.log'
        self.p = subprocess.Popen([str(BINARY), '--device', 'brick'], env=env, stdout=open(self.logfile, 'w'),
                                  stderr=subprocess.STDOUT)
        mk.until(lambda: self.sock.exists() or self.p.poll() is not None, bool, 10.0)
        time.sleep(1.0)

    def ask(self, line):
        return mk.ask(self.sock, line)

    def tap(self, *keys, wait=0.7):
        for k in keys:
            self.ask(f'tap {k} 40')
            time.sleep(wait)

    def said(self, what):
        return self.logfile.read_text(errors='replace').count(what)

    def hold(self, key, secs):
        """MENU held with `key`: l1 is a screenshot if it is let go at once, l2 locks"""
        self.ask('press menu')
        time.sleep(0.2)
        self.ask(f'press {key}')
        time.sleep(secs)
        self.ask(f'release {key}')
        time.sleep(0.1)
        self.ask('release menu')

    def record(self):
        """MENU held with L1 until the launcher says a recording began or
        ends. How long a hold is it counts by its own clock, from the poll
        that sees the press: let go after a time of this check's own, a
        loaded machine's launcher saw a shorter one and took a screenshot.
        False when it said neither for a minute: a recorder that is broken,
        which some ways out of it leave without a word (src/sysrec_screen.c,
        held()). That limit only ends a check that would never end."""
        n = self.said('sysrec: ')
        self.ask('press menu')
        time.sleep(0.2)
        self.ask('press l1')
        heard = mk.until(lambda: self.said('sysrec: ') > n or self.p.poll() is not None, bool, 60.0)
        if self.p.poll() is None:
            self.ask('release l1')
            time.sleep(0.1)
            self.ask('release menu')
        return heard

    def start(self):
        return self.record() and mk.until(lambda: self.said('zyrec: 640x480'), bool, 10.0) == 1

    def stop(self):
        """The recording ended at its own door (src/zyrec/ctl.h)"""
        with socket.socket(socket.AF_UNIX) as s:
            s.connect(str(self.tmp / 'flags/zyrec.sock'))
            s.sendall(b'STOP\n')
            s.settimeout(10)
            while s.recv(1024):
                pass

    def secrets(self):
        """Frames with a secret that went on the panel so far"""
        return sum(1 for l in (self.tmp / 'log').read_text().splitlines() if len(l.split()) == 3 and l.split()[2] != '0')

    def last(self):
        """Whether the frame on the panel now holds a secret"""
        l = [l.split() for l in (self.tmp / 'log').read_text().splitlines()]
        return next(int(f[2], 16) != 0 for f in reversed(l) if len(f) == 3)

    def videos(self):
        return [p for p in self.files() if p.suffix == '.mp4']

    def files(self):
        return sorted(p for p in (self.base / 'Screenshots').rglob('*') if p.is_file() and p.name[0] != '.')

    def end(self):
        if self.p.poll() is None:
            try:
                self.ask('quit')
                self.p.wait(10)
            except (OSError, subprocess.TimeoutExpired):
                self.p.kill()
                self.p.wait()

    def gone(self):
        self.end()
        try:
            self.stop()         # one that a red row left
        except OSError:
            pass
        shutil.rmtree(self.tmp, ignore_errors=True)


def pictures(video):
    """How many of the file's pictures hold a secret, hold none, and are the card"""
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', str(video), '-vf', 'crop=32:32:16:16,scale=1:1:flags=area',
                          '-fps_mode', 'passthrough', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'],
                         capture_output=True, check=True).stdout
    n = [0, 0, 0]
    for i in range(0, len(raw) - 2, 3):
        r, g, b = raw[i:i + 3]
        n[0 if r > 160 and b > 160 and g < 110 else 1 if g > 160 and r < 110 and b < 110 else 2] += 1
    return n


def walk(kind, steps, show=False, crash=False, first=None, ended=False):
    w = Walk(show)
    what = f'{kind}{", with a capture that hides nothing" if show else ""}'
    ok = False
    try:
        if first:
            first(w)
        if not w.start():
            check(False, f'{what}: no recording')
            return
        time.sleep(0.6)
        before = w.secrets()
        steps(w)
        put = w.secrets() - before
        if crash:
            w.p.send_signal(signal.SIGKILL)
            w.p.wait()
            # The recording goes on without it, for the next launcher to end
            time.sleep(0.8)
            w.stop()
        elif not ended:         # a press more would begin a second one
            time.sleep(0.8)
            w.record()
        got = mk.until(w.videos, bool, 15.0)
        if not got:
            check(False, f'{what}: no file')
            return
        bad, clean, card = pictures(got[0])
        names = [p.name for p in w.files()]
        check(names and all(NAMED.fullmatch(n) for n in names), f'{what}: files named by the time alone: {names}')
        ok = put > 0 and (clean > 0 or first) and (bad > 0 if show else bad == 0 and card > 0)
        check(ok, f'{what}: {put} frames with a secret on the panel, {bad} in the recording '
                  f'({clean} without one, {card} of the card)')
        if not show:
            check(not w.said('did not say it is hidden'), f'{what}: the launcher never waited in vain')
    finally:
        w.end()
        if not ok:
            print(w.logfile.read_text(errors='replace')[-2500:])
            keep = os.environ.get('PRIVATE_KEEP')
            if keep:
                shutil.copytree(w.tmp, Path(keep) / re.sub(r'\W+', '-', what), ignore=shutil.ignore_patterns('*.sock'),
                                symlinks=True, dirs_exist_ok=True)
        w.gone()


def keyboard(w):
    w.tap('menu', wait=1.0)
    w.tap('a', wait=1.0)
    for _ in range(4):
        w.tap('a', wait=0.15)
    time.sleep(0.4)


def leave(w):
    """From what the search found: its keyboard again, and Cancel"""
    w.tap('b', 'menu', wait=1.0)
    check(not w.last(), 'the search left: nothing typed is on the panel')


def results(w):
    keyboard(w)
    w.tap('start', wait=1.0)
    check(w.said('search: ') > 0, 'the search went, and its page is up')


def typed(w):
    results(w)
    leave(w)


def cancelled(w):
    keyboard(w)
    w.tap('menu', wait=1.0)
    check(not w.last(), 'the keyboard cancelled: nothing typed is on the panel')


def pictured(w):
    """A screenshot of the page of what the search found: before a recording,
    since a press while one runs is its end (src/record.h, record_pressed)"""
    results(w)
    w.hold('l1', 0.1)
    check(mk.until(lambda: [p for p in w.files() if p.suffix == '.png'], bool, 10.0), 'a screenshot of that page')


def pressed(w):
    """The screenshot's button with that page up and a recording running: the
    recording's end, and no picture of the page"""
    w.hold('l1', 0.1)
    check(mk.until(lambda: w.said(': saved, '), bool, 15.0) and w.said("the screenshot's button: it ends") == 1,
          "the screenshot's button ends the recording")
    time.sleep(1.0)
    check([p.suffix for p in w.files()] == ['.mp4'], f'and takes no picture: {[p.name for p in w.files()]}')
    leave(w)


def locked(w):
    """The lock replaces the keyboard, including during the unlock hold.
    The recording check below still inspects every frame for typed text."""
    keyboard(w)
    check(w.last(), 'the keyboard marks its frame before the lock')
    w.hold('l2', 0.1)
    over = mk.until(lambda: w.said('fit: drawn: 2 s to unlock') and not w.last(), bool, 10.0)
    before = w.secrets()
    w.ask('press select+start')
    w.ask('wait-frames 3')
    still = not w.said('lock: unlocked') and not w.last() and w.secrets() == before
    opened = mk.until(lambda: w.said('lock: unlocked'), bool, 20.0)
    w.ask('release select+start')
    check(over and still and opened, 'the landscape replaces the private keyboard until unlock')
    check(mk.until(w.last, bool, 10.0), 'the keyboard marks its frames again after unlock')
    time.sleep(0.7)
    w.tap('start', wait=1.0)
    leave(w)


def sheeted(w):
    """Quick Settings over the page of what the search found, which it keeps
    as a picture under it: its own frames alone are counted, with the cursor
    moved on it. Closed by SELECT again, and the page left."""
    def sheet():
        return w.ask('state').get('screen') == 'Quick Settings'
    results(w)
    w.tap('select', wait=1.0)
    up, before = sheet(), w.secrets()
    w.tap('down', 'up', wait=0.5)
    seen, still = w.secrets() - before, sheet()
    w.tap('select', wait=1.0)
    check(up and still and seen > 0 and not sheet(),
          f'Quick Settings over what the search found: {seen} frames of its own with the page under them')
    leave(w)


# What a file made on the launcher's screens is called: the time, no more
NAMED = re.compile(r'ZyperOS \d{4}-\d\d-\d\d \d\d\.\d\d\.\d\d( \d+)?\.(mp4|png)')

WALKS = [('the keyboard, typed on, its search seen and left', typed, {}),
         ('the keyboard, typed on and cancelled', cancelled, {}),
         ('begun on what a search found and a screenshot of it, and left', leave, {'first': pictured}),
         ("begun on what a search found, ended with the screenshot's button", pressed, {'first': results, 'ended': True}),
         ('the keyboard, locked over and left', locked, {}),
         ('Quick Settings over what the search found', sheeted, {}),
         ('the launcher killed with the keyboard up', keyboard, {'crash': True}),
         ('the keyboard, typed on, its search seen and left', typed, {'show': True})]


def walks(only):
    did = [walk(kind, steps, **how) for kind, steps, how in WALKS if not only or any(o in kind for o in only)]
    check(bool(did), f'{len(did)} recordings')


def main():
    args = sys.argv[1:]
    if '--shot' in args:
        return pose(args)
    only = [a for a in args if not a.startswith('--')]
    if '--walk-only' not in args:
        poses(only)
    if '--poses-only' not in args and (not only or '--walk-only' in args):
        walks(only)
    print('private pictures: ' + (f'{len(fails)} failed' if fails else 'all passed'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
