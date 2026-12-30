#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-port-clocks: the CPU's clock while a port runs (sd/zyperos/launch.sh,
port_clocks_hold, and cpu_back after it).

launch.sh's run_port on a copy with the card, /tmp and /sys in a scratch
folder: a stand-in launcher asks for one port, the port's stand-in reads
ondemand's two values while it runs, and the next launcher reads them again
and powers off.

1. On the device.sh of each handheld with HAS_PORT_CLOCKS: 50 and 100 while
   the port runs, a log line that says so, and what was there before by the
   time the launcher is back: after a port that ended by itself, and after
   one that crashed.
2. With the give-back taken out of launch.sh the same test must find the
   values still changed, or it proves nothing.
3. HAS_PORT_CLOCKS off: nothing is written, and the log says nothing.
4. A system with no ondemand: the port runs, and no file is made.
5. The handhelds that ask have ondemand set by their system's S01governor.

Each wait is for an event (the port's own line), never for a time."""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parent.parent
FAILS = []
WAS = {'up_threshold': '80', 'sampling_down_factor': '1'}
HELD = {'up_threshold': '50', 'sampling_down_factor': '100'}


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        FAILS.append(what)


def run(tmp, device, extra='', ondemand=True, end='exit 0', give=True):
    """launch.sh with one port: ondemand's values as the port sees them, as
    the next launcher does, the log, and whether the port ran"""
    d = tmp / 'sh'
    shutil.rmtree(d, ignore_errors=True)
    card, bin_ = d / 'card', d / 'bin'
    zy = card / 'ZyperOS'
    calls = d / 'calls'
    od = d / 'sys/devices/system/cpu/cpufreq/ondemand'

    def edit(src):
        text = src.read_text()
        for pat in ('/mnt/SDCARD', '/tmp/', '/sys/devices/system/cpu/cpufreq', '\tcpu_back\n'):
            if src.name == 'launch.sh' and pat not in text:
                check(False, f'launch.sh has {pat!r}')
        if not give:
            text = text.replace('\tcpu_back\n', '')
        # /tmp/ first: the scratch folder is itself under /tmp on Linux
        return (text.replace('/tmp/', f'{d}/tmp/').replace('/mnt/SDCARD', str(card))
                .replace('/sys/', f'{d}/sys/')
                .replace('/usr/share/zyperos/card', str(d / 'seed')).replace('/dev/kmsg', str(d / 'kmsg')))

    def put(path, text, run=True):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        if run:
            path.chmod(0o755)

    for p in (zy, bin_, d / 'tmp', card / '.userdata' / device, card / 'Roms/Ports'):
        p.mkdir(parents=True, exist_ok=True)
    if ondemand:
        for f, v in WAS.items():
            put(od / f, v + '\n', False)

    put(zy / 'launch.sh', edit(ROOT / 'sd/zyperos/launch.sh'), False)
    put(zy / 'device.sh', edit(ROOT / f'sd/{device}/device.sh') + '\ndevice_radios() { :; }\n' + extra, False)
    for c in ('poweroff', 'reboot', 'sync'):
        put(bin_ / c, f'#!/bin/sh\necho {c} >> "{calls}"\n')
    put(bin_ / 'pidof', '#!/bin/sh\nexit 1\n')
    put(bin_ / 'dmesg', '#!/bin/sh\n:\n')
    put(bin_ / 'killall', '#!/bin/sh\n:\n')
    put(bin_ / 'setsid', '#!/usr/bin/env python3\nimport os, sys\nos.setsid()\n'
                         'os.execvp(sys.argv[1], sys.argv[1:])\n')
    put(zy / 'diatom', '#!/bin/sh\nexit 0\n')
    look = f'for f in up_threshold sampling_down_factor; do echo "WHO $f $(cat "{od}/$f" 2> /dev/null)" >> "{calls}"; done'
    port = card / 'Roms/Ports/Game.sh'
    put(zy / 'zyperos.elf', f'''#!/bin/sh
case $1 in --kernel-follow|--port-played) exit 0 ;; --port-menu) exit 10 ;; esac
n=$(cat "{d}/runs" 2> /dev/null || echo 0); n=$((n + 1)); echo $n > "{d}/runs"
if [ $n = 1 ]; then printf '%s\\n' '{port}' > "{d}/tmp/zyperos_port"
else {look.replace("WHO", "after")}; : > "{d}/tmp/zyperos_poweroff"; fi
exit 0
''')
    put(port, f'#!/bin/bash\n{look.replace("WHO", "port")}\n{end}\n')
    env = dict(os.environ, PATH=f'{bin_}:{os.environ["PATH"]}')
    sh = subprocess.Popen(['sh', str(zy / 'launch.sh')], env=env, stdin=subprocess.DEVNULL,
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        sh.wait(timeout=60)
    except subprocess.TimeoutExpired:
        check(False, 'launch.sh ended (it ran 60 s)')
        sh.kill()
        sh.wait()
    seen = {'port': {}, 'after': {}}
    for row in calls.read_text().splitlines() if calls.exists() else []:
        who, _, rest = row.partition(' ')
        if who in seen:
            f, _, v = rest.partition(' ')
            seen[who][f] = v
    log = ''.join(f.read_text(errors='replace') for f in (card / '.userdata').glob('*/logs/zyperos.log*'))
    return seen['port'], seen['after'], log, od.exists()


def main():
    said = "port: the CPU's clock goes up sooner"
    ask = [p.parent.name for p in sorted((ROOT / 'sd').glob('*/device.sh'))
           if any(ln.startswith('HAS_PORT_CLOCKS=1') for ln in p.read_text().splitlines())]
    check(ask == ['g350', 'pixel2', 'r36s'], f'the handhelds that ask are the RK3326 ones ({", ".join(ask)})')
    gov = (ROOT / 'plastron/buildroot/board/px2/rootfs-overlay/etc/init.d/S01governor').read_text()
    check('echo ondemand >' in gov and 'cpufreq/ondemand\n' in gov, "their system's S01governor sets ondemand")
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        for dev in ask:
            for end, what in (('exit 0', 'a port that ends by itself'), ('kill -SEGV $$', 'a port that crashes')):
                print(f'{dev}, {what}:')
                port, after, log, _ = run(tmp, dev, end=end)
                check(port == HELD, f'up sooner and down later while it runs ({port})')
                check(after == WAS, f'as before once the launcher is back ({after})')
                check(said in log, 'the log says so')
        print('launch.sh without its give-back (this has to be seen):')
        port, after, log, _ = run(tmp, 'pixel2', give=False)
        check(port == HELD and after == HELD, f'the values stay changed ({after})')
        print('HAS_PORT_CLOCKS off:')
        port, after, log, _ = run(tmp, 'pixel2', 'HAS_PORT_CLOCKS=\n')
        check(port == WAS and after == WAS, 'nothing written')
        check(said not in log, 'the log says nothing of clocks')
        print('a system with no ondemand:')
        port, after, log, there = run(tmp, 'pixel2', ondemand=False)
        check(set(port.values()) == {''} and not there, 'the port ran, and no file was made')
        check(said not in log, 'the log says nothing of clocks')

    print('port-clocks-check:', f'{len(FAILS)} FAILED' if FAILS else 'all passed')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
