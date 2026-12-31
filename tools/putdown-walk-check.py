#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-putdown-walk: the screensaver ends by itself, and the home has the
screen again (src/putdown.h, src/putdown_home.c, src/saver_screen.c).
tools/putdown-check.c holds the clock's rules alone; this is the launcher's
own loop, where the clock, the screensaver and the shelf take turns. A clock
that stayed at the screensaver after it had ended locked the home: each pass
started it again, and the shelf never had one to say "Getting hot" in.

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the R36S, on the README's demonstration card, the screensaver at
SAVER_S seconds and Plays For and Auto Off far away, once for each:
  - a low battery: the gauge falls under the screensaver's 20% while it plays;
  - a hot chip: the sensor goes to 90 C while it plays, and the shelf says it.
Each time it ends once, the home is lit and not dim, and it stays away for
AWAY times its own time with the gauge or the chip fine again. After a press
it comes again, at its time.
The gauge and the sensor are the launcher's stand-in files, in a
ZYPEROS_FLAG_DIR of this check's own.

And the memory's clock (`state`'s ram_slow), which a home left still slows
after 2 s: the screensaver comes on such a home, and its pictures that move
have the memory at full, as every screen that moves does, while the clock's
ten small frames a second leave it as it was. The dark home after it has it
slow again.

    python3 tools/putdown-walk-check.py          (make check-putdown-walk, after make native)
    python3 tools/putdown-walk-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import time
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
fails = []

SAVER_S = 3
STILL_S = 6          # past the start's own reading of the card, and 2 s more
HELD_S = 5           # a volume key held: twice the 2 s the slow memory waits, and more
PLAY_S = 8
PLAY_HELD_S = 25     # with the hold in it, on a busy computer too: a key held on into the dim lights the home
DARK_S = PLAY_HELD_S + 20 + 10  # the dark comes after the play time and 20 s of dim (PUTDOWN_DIM_MS), and is waited for longer
FAR_S = 600
AWAY = 3
STARTS, ENDED = 'saver: starts', 'saver: ended'
SAID = 'getting hot (on the shelf)'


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


dw = module('deskwalk', ROOT / 'tools/deskwalk.py')


class Start:
    """One launcher on `card` as the R36S, desk mode, its battery at 62% off
    the cable and its chip at 45 C"""

    def __init__(self, binary, desk, tmp, card, name):
        self.sock = Path(tempfile.gettempdir()) / f'zyperos-putdown-{os.getpid()}-{name}.sock'
        self.sock.unlink(missing_ok=True)
        self.flags = tmp / f'{name}-flags'
        self.flags.mkdir()
        self.gauge(62)
        self.chip(45)
        env = desk.card_env(card, None)
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                   ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_FLAG_DIR=str(self.flags),
                   ZYPEROS_CTL_DIR=str(tmp / f'{name}-ctl'),
                   ZYPEROS_DIATOM_SOCKET=str(tmp / f'{name}-d.sock'),
                   ZYPEROS_DIATOM_PIDFILE=str(tmp / f'{name}-diatom.pid'))
        env.pop('ZYPEROS_HEADLESS', None)
        self.log = tmp / f'{name}.log'
        self.out = open(self.log, 'w')
        self.proc = subprocess.Popen([str(binary), '--device', 'r36s'], env=env,
                                     stdout=self.out, stderr=subprocess.STDOUT)
        self.walk = dw.Walk(self.sock, self.proc, self.log)

    def gauge(self, pct):
        dw.write_whole(self.flags / 'zyperos_fake_charge', f'{pct} -300 3800 unknown 0\n')

    def chip(self, c):
        dw.write_whole(self.flags / 'zyperos_fake_temp', f'{c}\n')

    def count(self, line):
        return self.walk.text().count(line)

    def waited(self, ok, ceiling=None):
        return dw.until(lambda: ok() or self.proc.poll() is not None, ceiling) and self.proc.poll() is None

    def stop(self):
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
        self.out.close()
        self.sock.unlink(missing_ok=True)


def walk(s, name, spoil, mend, why, said):
    if not check(s.walk.up('systems') and s.waited(lambda: s.count(STARTS) == 1), f'{name}: the screensaver comes'):
        return
    spoil()
    if not check(s.waited(lambda: s.count(ENDED) >= 1) and why in s.walk.text(), f'{name}: it ends by itself ("{why}"; it said {[l for l in s.walk.text().splitlines() if l.startswith(("saver:", "heat:"))][-4:]})'):
        return
    if said:
        # The next pass of the shelf says it. A locked home never does: the
        # screensaver starts and ends for as long as anybody waits
        check(s.waited(lambda: s.count(said) == 1 or s.count(STARTS) > 3) and s.count(said) == 1,
              f'{name}: the home says it ("{said}")')
    mend()
    end = time.monotonic() + AWAY * SAVER_S
    while time.monotonic() < end and s.proc.poll() is None:
        time.sleep(0.05)
    st = s.walk.state()
    check(s.count(STARTS) == 1 and s.count(ENDED) == 1,
          f'{name}: once, and it stays away ({s.count(STARTS)} starts, {s.count(ENDED)} ends)')
    check(st.get('lit') is True and st.get('dim') is False, f'{name}: the home is lit (lit {st.get("lit")}, dim {st.get("dim")})')
    s.walk.press('right')
    check(s.waited(lambda: s.count(STARTS) == 2), f'{name}: after a press it comes again')


def memory(s, shows, slow):
    """The screensaver on a home that slowed the memory, to its end and into the dark"""
    if not check(s.walk.up('systems') and s.waited(lambda: s.walk.state().get('ram_slow') is True) and s.count(STARTS) == 0,
                 f'{shows}: the still home slows the memory before the screensaver comes'):
        return
    if not check(s.waited(lambda: s.count(STARTS) == 1), f'{shows}: the screensaver comes'):
        return
    seen = []
    while s.count(ENDED) == 0 and s.proc.poll() is None and len(seen) < 40:
        seen.append(s.walk.state().get('ram_slow'))
        time.sleep(0.1)
    # The first look can come before its first pass is over
    check(len(seen) == 40 and set(seen[5:]) == {slow}, f'{shows}: the memory is {"slow" if slow else "at full"} while it plays '
          f'({seen.count(True)} of {len(seen)} looks slow)')
    if slow:
        held(s, shows)
    check(s.waited(lambda: s.walk.state().get('lit') is False, DARK_S) and s.waited(lambda: s.walk.state().get('ram_slow') is True),
          f'{shows}: and slow in the dark after it')
    word = 'slow' if slow else 'at full'
    check(s.waited(lambda: s.count(f', the memory {word}\n') == 1), f'{shows}: its line in the log says "the memory {word}"')


def held(s, shows):
    """A volume key held over it is one change to full, and one back once it is
    let go: a memory clock that goes up and down with the passes is how a
    handheld freezes"""
    was = s.walk.state().get('ram_changes')
    dw.ask(s.sock, 'press volup')
    end = time.monotonic() + HELD_S
    while time.monotonic() < end and s.proc.poll() is None:
        time.sleep(0.05)
    st = s.walk.state()
    dw.ask(s.sock, 'release volup')
    check(s.count(ENDED) == 0 and st.get('held') == ['volup'], f'{shows}: a volume key held leaves it be (held {st.get("held")})')
    check(st.get('ram_changes') == was + 1 and st.get('ram_slow') is False,
          f'{shows}: the held key has the memory at full, in one change ({st.get("ram_changes") - was} in {HELD_S} s)')
    check(s.waited(lambda: s.walk.state().get('ram_slow') is True) and s.count(ENDED) == 0 and
          s.walk.state().get('ram_changes') == was + 2, f'{shows}: let go, it is slow again, in one more')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-putdown-walk: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-putdown-'))
    try:
        base = tmp / 'base'
        rs.demo_card(base, None, {'artwork': {}})
        desk.card_sounds(base)
        subprocess.run([str(binary), '--set', 'tour.done=1'], env=desk.card_env(base, None), check=True,
                       stdout=subprocess.DEVNULL)
        with closing(sqlite3.connect(base / 'userdata/zyperos.db')) as dev, dev:
            for kv in (('saver', SAVER_S), ('saver.play', FAR_S), ('autooff', FAR_S)):
                dev.execute('INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?)', kv)
        for name in ('a low battery', 'a hot chip'):
            key = name.split()[-1]
            card = tmp / key
            shutil.copytree(base, card, symlinks=True)
            print(f'as the r36s, the screensaver at {SAVER_S} s, {name}:', flush=True)
            s = Start(binary, desk, tmp, card, key)
            try:
                if key == 'battery':
                    walk(s, name, lambda: s.gauge(15), lambda: s.gauge(62), 'the home is wanted', None)
                else:
                    walk(s, name, lambda: s.chip(90), lambda: s.chip(45), 'the chip is getting hot', SAID)
            except OSError as e:
                check(False, f'{name}: the launcher answered its socket ({e})')
            finally:
                s.stop()
        art = module('saver_art', ROOT / 'tools/saver-art-check.py')
        for shows, kind, slow in (('Clock', 0, True), ('Game Videos', 1, False)):
            card = tmp / f'memory-{kind}'
            shutil.copytree(base, card, symlinks=True)
            for rom in [p for p in sorted((card / 'Roms').glob('*/*')) if p.is_file() and p.suffix != '.xml'][:6]:
                (rom.parent / '.media').mkdir(exist_ok=True)
                art.png(rom.parent / '.media' / f'{rom.stem}.png')
            with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as dev, dev:
                for kv in (('saver', STILL_S), ('saver.play', PLAY_HELD_S if slow else PLAY_S), ('autooff', 0), ('saver.shows', kind)):
                    dev.execute('INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?)', kv)
            print(f'as the r36s, {shows} on a home left still:', flush=True)
            s = Start(binary, desk, tmp, card, f'memory-{kind}')
            try:
                memory(s, shows, slow)
            except OSError as e:
                check(False, f'{shows}: the launcher answered its socket ({e})')
            finally:
                s.stop()
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-putdown-walk: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: a low battery and a hot chip end the screensaver once, the home is lit and says it, '
          'and it comes again after a press; what moves in it has the memory at full, and the dark has it slow')
    return 0


if __name__ == '__main__':
    sys.exit(main())
