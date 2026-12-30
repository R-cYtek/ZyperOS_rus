#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The place in a game that a power-off leaves, and the next start.

    make check-powerplace

The real host launcher on a card with one game, Diatom a stand-in
(tools/fakediatom.py). POWER marks the record of the game being played
(.playing, src/place.c) at once, "off" and "asked", and "off" again once the
way out is done; so a handheld that goes dark in between, as when POWER is
held, says how far it came. Then the next start, on each record there can be:

- the state whole and newer than the press, by its name or still as the .tmp
  Diatom wrote: back into the game, on that state;
- no state since the press, as from a game that stood still: the home, and the
  record gone;
- a game that did stand still, which the launcher itself ended after POWER: its
  way out is never said to be done, so the next start is the home; and one that
  wrote its state and then died: back into the game;
- the way out done, by this launcher or by one from before "asked": back into
  the game, on the state there is;
- no mark, a crash or a power cut: the home; and the game, opened again, on
  the whole state that was still a .tmp."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import fakediatom

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build-native/powerplace'
BIN = Path(os.environ.get('ZYPEROS_BIN', ROOT / 'build-native/zyperos'))
TAG, FOLDER, GAME = 'SFC', 'SNES', 'Super Metroid (USA).sfc'
STATUS = '10:08 24h wifi=3 bt batt=82'
SOCKS = tempfile.TemporaryDirectory(prefix='zpp', dir='/tmp')
M64 = (1 << 64) - 1
fails = []


def check(name, ok, got=''):
    print(('  ok   ' if ok else '  FAIL ') + name + ('' if ok else f'\n         got  {got}'))
    if not ok:
        fails.append(name)


def whole_state(seed):
    """A state as Diatom writes it, not packed: its header, the core's bytes,
    its sum (diatom/include/diatom_statesum.h), the save mark"""
    core = bytes((seed * 31 + i * 7) & 255 for i in range(20000))
    f = b'DIATOMST' + struct.pack('<II64s32sII', 2, len(core), b'Snes9x 2010', b'1.52', 0, len(core)) + core
    mark = b'DSRM' + struct.pack('<IQq', 0, 0, 0)

    def add(h, b):
        for i in range(0, len(b), 8):
            h = (h ^ int.from_bytes(b[i:i + 8], 'little')) * 0x9e3779b97f4a7c15 & M64
            h ^= h >> 32
        return h
    h = add(add(add(0, f), mark), (len(f) + 40).to_bytes(8, 'little'))
    return f + b'DSUM\0\0\0\0' + h.to_bytes(8, 'little') + mark


def card():
    base = OUT / 'card'
    if base.exists():
        shutil.rmtree(base)
    for d in ('root', f'Roms/{FOLDER}', 'userdata', 'shared', 'flags'):
        (base / d).mkdir(parents=True)
    row = next(l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
               if l.startswith('sys|') and l.split('|')[4] == TAG)
    (base / 'root/systems.cfg').write_text(row + '\n')
    (base / 'Roms' / FOLDER / GAME).write_bytes(b'\0' * 4096)
    (base / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    fakediatom.install(base / 'root')
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(base / 'root'),
                        'ZYPEROS_CARD': str(base), 'ZYPEROS_ROMS': str(base / 'Roms'),
                        'ZYPEROS_USERDATA': str(base / 'userdata'), 'ZYPEROS_SHARED': str(base / 'shared'),
                        'ZYPEROS_WEB': str(base), 'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf'),
                        'ZYPEROS_FLAG_DIR': str(base / 'flags'),
                        'ZYPEROS_DIATOM_SOCKET': f'{SOCKS.name}/d.sock',
                        'ZYPEROS_DIATOM_PIDFILE': f'{SOCKS.name}/d.pid'}
    env.pop('ZYPEROS_AUTOLAUNCH', None)
    run(env, '--shot', str(base / 'first.png'), '--screen', 'systems', '--status', STATUS)
    return base, env


def run(env, *args):
    r = subprocess.run([str(BIN), *args], env=env, cwd=ROOT, capture_output=True, text=True, timeout=60)
    assert r.returncode == 0, (args, r.stderr[-1500:])
    return r.stderr


def launch(base, env):
    """A on the game: the keys its RUN had"""
    (base / 'root/diatom-args.txt').unlink(missing_ok=True)
    log = run(env | {'ZYPEROS_AUTOLAUNCH': f'{TAG}\t{GAME}'})
    got = fakediatom.games(base / 'root')
    assert len(got) == 1, log[-1500:]
    return got[0]


def start(base, env):
    """A start of the handheld: the game it went back into, or None, and
    whether the record is still there, once the start has decided"""
    args = base / 'root/diatom-args.txt'
    args.unlink(missing_ok=True)
    said = open(base / 'start.log', 'w+')
    p = subprocess.Popen([str(BIN)], env=env, cwd=ROOT, stdout=said, stderr=said)
    try:
        for _ in range(400):          # 40 s at most; either end is an event
            games = fakediatom.games(base / 'root')
            if games:
                return games[0], True
            if not (base / 'root/.playing').exists():
                time.sleep(1)         # the home: a game it started would have been asked for by now
                games = fakediatom.games(base / 'root')
                return (games[0] if games else None), False
            time.sleep(0.1)
        return None, True
    finally:
        p.kill()
        p.wait()


OUT.mkdir(parents=True, exist_ok=True)
base, env = card()
record = base / 'root/.playing'
state = Path(launch(base, env)['--exit_state'])
tmp = Path(str(state) + '.tmp')
state.parent.mkdir(parents=True, exist_ok=True)
OLD, NEW = whole_state(1), whole_state(2)
PRESS = int(time.time()) - 3600


def left(lines, old=None, new=None, new_tmp=None):
    """The card as the power-off left it: the record's lines after the game's
    name, written at the press, and the states, each with its time after it"""
    for f, what in ((state, old), (state, new), (tmp, new_tmp)):
        if f is tmp or what is old:
            f.unlink(missing_ok=True)
        if what:
            f.write_bytes(what[0])
            os.utime(f, (PRESS + what[1],) * 2)
    record.write_text(f'{TAG}\n{GAME}\n' + ''.join(l + '\n' for l in lines))
    os.utime(record, (PRESS,) * 2)


print('POWER in a game marks its record at once, and again once the way out is done:')
(base / 'root/diatom-idle').write_text('1')
(base / 'root/diatom-plays').write_text(f'cp "{record}" "{base}/at-stop"\n')
launch(base, env)
(base / 'root/diatom-idle').unlink()
(base / 'root/diatom-plays').unlink()
at = (base / 'at-stop').read_text().splitlines() if (base / 'at-stop').exists() else None
check('as Diatom hears STOP the record says the power-off was asked for', at == [TAG, GAME, 'off', 'asked'], at)
now = record.read_text().splitlines() if record.exists() else None
check('and once the launcher is done, that too', now == [TAG, GAME, 'off', 'asked', 'off'], now)

print('POWER in a game that ends without a word:')


def ends_as(how, new=None):
    """The record a power-off leaves, the game ending as `how`, with a state
    from long before and maybe one from this power-off"""
    state.write_bytes(new or OLD)
    os.utime(state, (PRESS - 900,) * 2)
    (base / 'root/diatom-idle').write_text('1')
    (base / 'root/diatom-ends').write_text(how)
    launch(base, env)
    if new and state.exists():                        # just after the press, however long the start took
        os.utime(state, (record.stat().st_mtime + 1,) * 2)
    (base / 'root/diatom-idle').unlink()
    (base / 'root/diatom-ends').unlink()
    return record.read_text().splitlines() if record.exists() else None


now = ends_as('stuck')
check('it stood still, and the launcher ended it: its way out is not said to be done',
      now == [TAG, GAME, 'off', 'asked'], now)
got, there = start(base, env)
check('the next start is the home, not the same stand-still again', got is None and not there, got)
check('and its state is as it was', state.read_bytes() == OLD)
now = ends_as('crash', NEW)
got, _ = start(base, env)
check('it wrote its state and died after it: back into the game', bool(got), (now, got))
record.unlink(missing_ok=True)

print('the next start, the handheld dark before the way out was done:')
left(['off', 'asked'], old=(OLD, -900), new_tmp=(NEW, 1))
got, _ = start(base, env)
check('a whole state that had no name yet: back into the game', bool(got), got)
check('on that state', state.read_bytes() == NEW and not tmp.exists())
left(['off', 'asked'], new_tmp=(NEW, 1))
got, _ = start(base, env)
check("a game's first state too", bool(got) and state.exists() and state.read_bytes() == NEW, got)
left(['off', 'asked'], new=(NEW, 0))
got, _ = start(base, env)
check('a state with its name: back into the game', bool(got), got)
left(['off', 'asked'], new=(NEW, 25))
got, _ = start(base, env)
check('one that took a slow card 25 s: the same', bool(got), got)
left(['off', 'asked'], old=(OLD, 30 * 86400))
got, there = start(base, env)
check('a state 30 days after the press, as with a clock that starts anew: the home', got is None and not there, got)
left(['off', 'asked'], old=(OLD, -900))
got, there = start(base, env)
check('no state since the press, as from a game that stood still: the home', got is None, got)
check('and the record is gone', not there)
left(['off', 'asked'], old=(OLD, -900), new_tmp=(NEW[:-9000], 1))
got, _ = start(base, env)
check('a part of a state: the home, the old state as it was', got is None and state.read_bytes() == OLD, got)

print('the way out done:')
left(['off', 'asked', 'off'], old=(OLD, -900))
got, _ = start(base, env)
check('back into the game, on the state there is', bool(got), got)
left(['off'], old=(OLD, -900))
got, _ = start(base, env)
check('from a launcher before "asked": the same', bool(got), got)

print('a crash or a power cut:')
left([], old=(OLD, -900), new_tmp=(NEW, 1))
got, there = start(base, env)
check('the home, and the record is gone', got is None and not there, got)
check('nothing taken for a game nobody opened', state.read_bytes() == OLD and tmp.exists())
keys = launch(base, env)
check('the game, opened: on the whole state that had no name yet',
      keys.get('--resume') == str(state) and state.read_bytes() == NEW and not tmp.exists(), keys)

print(f'powerplace: {len(fails)} failed' if fails else 'ok: the place in a game after a power-off')
sys.exit(bool(fails))
