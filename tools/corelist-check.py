#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The Core row's list on the real launcher: every core it offers by name.

    make check-corelist

2026-12-29, Last Night on the Board (#531): the Core list had a row for each
core and no names in them. The Genesis shelf here offers two libretro cores
and a program of its own ("run:", the Dreamcast's Flycast), which core_label
(src/main.c) names in two ways: a core by its own name, given back as it is,
and a program by its script's, written into the caller's buffer. As every
handheld in config/handhelds, with each of the three chosen in turn, the open
list says all three.

The words are read from the launcher's own "fit: drawn:" lines (src/ui.c).
The shots are in build-native/corelist-shots."""
import os
import re
import shutil
import sqlite3
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from handhelds import ids  # noqa: E402
OUT = ROOT / 'build-native/corelist-shots'
BIN = ROOT / 'build-native/zyperos'
STATUS = '10:08 24h wifi=3 batt=82'
SCRIPT = 'Emulators/Flycast/Flycast.sh'
# Each core as systems.cfg has it, and as the list says it
CORES = {'genesis_plus_gx': 'genesis_plus_gx', 'picodrive': 'picodrive', 'run:' + SCRIPT: 'Flycast'}


def card():
    base = OUT / 'card'
    if base.exists():
        shutil.rmtree(base)
    for d in ('root/cores', 'Roms/Genesis', 'userdata', 'shared', Path(SCRIPT).parent):
        (base / d).mkdir(parents=True)
    row = next(l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
               if l.startswith('sys|') and l.split('|')[4] == 'MD').split('|')
    row[3] = ','.join(CORES)
    (base / 'root/systems.cfg').write_text('|'.join(row) + '\n')
    (base / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    # A core is offered where its file is
    for c in CORES:
        (base / (c[4:] if c.startswith('run:') else f'root/cores/{c}_libretro.so')).write_bytes(b'x')
    (base / 'Roms' / row[2] / 'Sonic.md').write_bytes(b'x')
    (base / 'root/.last').write_text('MD\nSonic.md\n')
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(base / 'root'),
                        'ZYPEROS_CARD': str(base), 'ZYPEROS_ROMS': str(base / 'Roms'),
                        'ZYPEROS_USERDATA': str(base / 'userdata'), 'ZYPEROS_SHARED': str(base / 'shared'),
                        'ZYPEROS_WEB': str(base), 'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf')}
    # The first start makes the settings
    run(env, '--shot', str(base / 'first.png'), '--screen', 'systems', '--status', STATUS)
    return base, env


def run(env, *args):
    r = subprocess.run([str(BIN), *args], env=env, cwd=ROOT, capture_output=True, text=True)
    assert r.returncode == 0, (args, r.stderr[-1500:])
    return r.stderr


def choose(base, core):
    d = sqlite3.connect(base / 'userdata/zyperos.db')
    with d:
        d.execute("INSERT OR REPLACE INTO settings(key, value) VALUES ('core.MD', ?)", (core,))
    d.close()


if not BIN.exists():
    sys.exit(f'FAIL no {BIN}: make native first')
OUT.mkdir(parents=True, exist_ok=True)
base, env = card()
bad = shots = 0
for core, name in CORES.items():
    choose(base, core)
    for device in ids():   # every handheld in config/handhelds
        err = run(env, '--shot', str(OUT / f'{device}-{name}.png'), '--screen', 'games', '--menu', 'Core',
                  '--press', 'a', '--device', device, '--status', STATUS)
        shots += 1
        assert f'core: Genesis runs on {core}' in err, f'{device}: the shelf is not on {core}'
        drawn = re.findall(r'^fit: drawn: (.*)$', err, re.M)
        gone = [n for n in CORES.values() if n not in drawn]
        if gone:
            bad += 1
            print(f'  FAIL {device}, on {name}: the Core list does not say {", ".join(gone)}')
if bad:
    sys.exit(f'FAIL {bad} of {shots} Core lists have a core with no name')
print(f'ok: the Core list says every core it offers by name, two of Diatom\'s and a program of its own ({shots} lists)')
