#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The kernel's own frame buffer over a port's start and end (make
check-kernelfb; src/kernelfb.h).

A DRM handheld's panel shows that frame buffer whenever no program has the
display, so what launch.sh's run_port leaves in it is what the player sees
between the launcher, the held loading screen and the port. launch.sh runs on
a copy with the card, /tmp and /dev/fb0 in a scratch folder. The word HOME is
in the frame buffer, as the start left its first home there, and the launcher
left LOADING and SHELF as its two pictures. Stand-ins say what the frame
buffer holds at the moments it is on the panel: splash as it is ended, and
the launcher as it comes back.
"""
import fcntl
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import scratch  # noqa: E402

fails = []
ran = {}        # the run a check looks at: launch.sh's end, its log and what it did, line by line


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)
        if ran:
            why()


def why():
    """After a red: how launch.sh ended, and its own lines from the loading screen on"""
    print(f'       launch.sh ended with {ran["rc"]}; the loading screen\'s stand-in '
          f'{"still runs" if ran["left"] else "is gone"}; the log:')
    for line in ran['log'].splitlines()[-12:]:
        print('         ' + line)
    did = ran['did'].splitlines()
    begin = max((i for i, line in enumerate(did) if 'port_still' in line), default=0)
    print('       what it did from the last loading screen on:')
    for line in did[begin:][-160:]:
        print('         ' + line[:200])


def put(path, text, run=True):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    if run:
        path.chmod(0o755)


# Which descriptors of 3 to 9 a stand-in was started with, said in its own words: a dup of a closed one fails
FDS = 'for n in 3 4 5 6 7 8 9; do (: >&$n) 2> /dev/null && printf " %s" $n; done'


def run(tmp, device, script, gfx=False, sync=True, splash='', shell=('bash',), ends=False, pipe=''):
    """One port, `script` its body, then the launcher, then a power-off.
    What the stand-ins said, in order. `gfx`: it asks for Vulkan. `splash`:
    what goes wrong with it before its word: it fails, is killed, is missing,
    is no program that can start, or is silent (a second, and then it ends).
    `pipe`: what its word's pipe is instead, a folder, which mkfifo refuses,
    or a name that no open can follow. `shell` runs launch.sh.
    `ends`: a job of launch.sh ends at any moment, which its shell is told
    of by SIGCHLD"""
    # A folder for each: launch.sh's jobs outlive it here (the card's sweep, 8 s after a start), where a
    # handheld's power-off ends them, and in one folder they wrote on the next start's card
    d = Path(tempfile.mkdtemp(dir=tmp))
    card, bin_, lib, calls = d / 'card', d / 'bin', d / 'lib', d / 'calls'
    zy, fb = card / 'ZyperOS', d / 'fb0'

    def edit(src):
        text = src.read_text()
        for pat in ('KERNEL_FB=/dev/fb0', 'PORT_BACK=/tmp/zyperos_back.raw', '/usr/lib/zyperos/splash --still'):
            if src.name == 'launch.sh' and pat not in text:
                check(False, f'launch.sh has {pat!r}')
        return (text.replace('/tmp/', f'{d}/tmp/').replace('=/dev/fb0', f'={fb}').replace('/mnt/SDCARD', str(card))
                .replace('/sys/', f'{d}/sys/').replace('/usr/share/zyperos/card', str(d / 'seed'))
                .replace('/dev/kmsg', str(d / 'kmsg')).replace('/usr/lib/zyperos/', f'{lib}/')
                .replace('/usr/lib/fna3d/', f'{lib}/fna3d/'))

    for p in (d / 'tmp', card / '.userdata' / device):
        p.mkdir(parents=True)
    put(zy / 'launch.sh', edit(ROOT / 'sd/zyperos/launch.sh'), False)
    # Its panel not turned here: which way is asked of the display's folder
    put(zy / 'device.sh', edit(ROOT / 'sd' / device / 'device.sh') +
        '\ndevice_radios() { :; }\ndevice_display() { :; }\nHAS_PORTS=1\nHAS_PORT_TURN=0\n', False)
    for c, does in (('poweroff', ':'), ('reboot', ':'), ('sync', ':'), ('killall', ':'), ('dmesg', ':'),
                    ('mount', ':'), ('pidof', 'exit 1')):
        put(bin_ / c, f'#!/bin/sh\n{does}\n')
    put(bin_ / 'setsid', '#!/usr/bin/env python3\nimport os, sys\nos.setsid()\nos.execvp(sys.argv[1], sys.argv[1:])\n')
    put(zy / 'diatom', '#!/bin/sh\nexit 0\n')
    put(zy / 'portkeys', f"#!/bin/sh\necho \"portkeys$({FDS})\" >> '{d}/fds'\ntrap 'exit 0' TERM\n"
        'if [ "$1" = --pad ]; then echo > "$2"; fi\nwhile :; do sleep 0.05; done\n')
    put(lib / 'portroot', '#!/bin/sh\nexec "$@"\n')
    said = f'$(tr "\\\\0" 0 < "{fb}")'
    # Force the old race: without a handoff the second splash only opens
    # its card after the port starts. Keep both ends of the gate open so
    # that the synchronized case never needs a reader for the port's word.
    gate = d / 'go'
    os.mkfifo(gate)
    gate_fd = os.open(gate, os.O_RDWR)
    early = {'': ':', 'fails': 'exit 1', 'killed': 'kill -KILL $$', 'silent': 'sleep 1; exit 0', 'missing': '', 'no program': ''}[splash]
    put(lib / 'splash', f'''#!/bin/sh
echo "splash$({FDS})" >> "{d}/fds"
trap 'echo "gap {said}" >> "{calls}"; exit 0' TERM
echo $$ > "{d}/splash.pid"
{early}
if [ {int(gfx)} = 1 ] && grep -q '^port' "{calls}" && [ "$SPLASH_READY_FD" != 3 ]; then
    read -r go < "{gate}"
fi
echo "held $(cat "$2") over {said}" >> "{calls}"
if [ "$SPLASH_READY_FD" = 3 ]; then echo ready >&3; exec 3>&-; fi
while :; do sleep 0.02; done
''')
    if splash == 'missing':
        (lib / 'splash').unlink()
    if splash == 'no program':
        put(lib / 'splash', f'#!{d}/no-such-shell\n')
    ready = d / 'tmp/zyperos_still_ready'
    if pipe == 'a folder':
        (ready / 'in it').mkdir(parents=True)
    if pipe == 'not to be opened':
        put(bin_ / 'mkfifo', f'#!/bin/sh\nfor p; do :; done\n[ "$p" != "{ready}" ] || exec ln -s "{d}/nowhere/x" "$p"\n'
            f'exec {shutil.which("mkfifo")} "$@"\n')
    put(fb, 'HOME', False)
    put(d / 'tmp/zyperos_loading.raw', 'LOADING', False)
    put(d / 'tmp/zyperos_back.raw', 'SHELF', False)
    put(card / 'Roms/Ports/Short.sh', f'''#!/bin/bash
echo "port$({FDS})" >> "{d}/fds"
if grep -q '^port' "{calls}"; then
    echo restart >> "{calls}"
    echo go > "{gate}"
fi
echo port >> "{calls}"
{script.replace('TMP', f'{d}/tmp')}
''')
    fna = card / 'Roms/Ports/short/libFNA3D.so.0'
    put(fna, 'its own', False)
    put(lib / 'fna3d/libFNA3D.so.0', 'the system\'s', False)
    request = '\t'.join((str(card / 'Roms/Ports/Short.sh'), '', '', 'aspect', '', '', '', str(fna) if gfx else ''))
    put(zy / 'zyperos.elf', f'''#!/bin/sh
case $1 in --*) exit 0 ;; esac
n=$(cat "{d}/runs" 2> /dev/null || echo 0); n=$((n + 1)); echo $n > "{d}/runs"
echo "launcher over {said}" >> "{calls}"
if [ $n = 1 ]; then printf '%s\\n' '{request}' > "{d}/tmp/zyperos_port"; else : > "{d}/tmp/zyperos_poweroff"; fi
''')
    ran.update(rc='no end in 40 s', log='', did='', left=False, fds=[], took=0)
    did = d / 'did'
    low = os.open(did, os.O_WRONLY | os.O_CREAT | os.O_APPEND)
    trace = fcntl.fcntl(low, fcntl.F_DUPFD, 50)     # launch.sh has the numbers under 10 for itself
    os.close(low)
    began = time.monotonic()
    p = subprocess.Popen(
        [*shell, '-x', str(zy / 'launch.sh')], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL if shell[0] == 'bash' else trace,
        env=dict(os.environ, SPLASH_STILL_SYNC=str(int(sync)), PATH=f'{bin_}:{os.environ["PATH"]}',
                 BASH_XTRACEFD=str(trace), PS4='+ $$ $LINENO '), pass_fds=(trace,))
    if ends:
        def tell():
            while p.poll() is None:
                p.send_signal(signal.SIGCHLD)
                time.sleep(0.00005)
        threading.Thread(target=tell, daemon=True).start()
    try:
        ran['rc'] = p.wait(timeout=40)
    except subprocess.TimeoutExpired:
        p.kill()
        p.wait()
        check(False, 'launch.sh ended (it ran 40 s)')
    finally:
        os.close(gate_fd)
        os.close(trace)
    ran['took'] = time.monotonic() - began
    ran['did'] = did.read_text(errors='replace')
    ran['fds'] = sorted(set((d / 'fds').read_text().splitlines())) if (d / 'fds').exists() else []
    logs = card / '.userdata' / device / 'logs/zyperos.log'
    ran['log'] = logs.read_text(errors='replace') if logs.exists() else ''
    try:
        os.kill(int((d / 'splash.pid').read_text()), 0)
        ran['left'] = True
    except (OSError, ValueError):
        pass
    return calls.read_text().splitlines(), sorted(p.name for p in (d / 'tmp').glob('zyperos_*.raw'))


def main():
    print('check-kernelfb, launch.sh\'s part:')
    first, last = 'launcher over HOME', ['gap SHELF', 'launcher over SHELF']
    held = ['held LOADING over LOADING', 'port']
    t = scratch.folder('zyperos-kernelfb-')
    got, left = run(Path(t), 'pixel2', 'exit 0')
    check(got == [first] + held + last,
          f'a port: the loading screen until it draws, the shelf from its end until the launcher draws ({got})')
    check(left == [], f'and no picture left for the next program ({left})')
    got, _ = run(Path(t), 'pixel2', 'exit 1', gfx=True)
    check(got == [first] + held + ['gap LOADING', held[0], 'restart', 'port'] + last,
          f'started again without Vulkan: the loading screen between the two starts ({got})')
    got, _ = run(Path(t), 'pixel2', 'exit 4', splash='fails')
    check(got == [first, 'port', last[-1]], f'a splash that fails before it is ready releases the port ({got})')
    got, _ = run(Path(t), 'pixel2', 'exit 0', sync=False)
    check('port' in got and got[-1] == last[-1], f'an older image needs no ready signal ({got})')
    got, _ = run(Path(t), 'pixel2', ': > TMP/zyperos_poweroff')
    check(got == [first] + held + ['gap 00000'], f'POWER over it: black, no home and no shelf ({got})')
    shells = [('bash',)]
    if shutil.which('busybox'):
        shells.append(('busybox', 'sh'))    # what an image runs launch.sh with
    else:
        print("  skipped: in BusyBox's shell, no busybox here")
    for shell in shells:
        said = f'in {" ".join(shell)}: '
        got, _ = run(Path(t), 'pixel2', 'exit 0', shell=shell, ends=True)
        check(got == [first] + held + last and 'could not hold' not in ran['log'],
              f'{said}the loading screen is held, whatever job of launch.sh ends meanwhile ({got})')
        check(ran['fds'] == ['port', 'portkeys', 'splash 3'],
              f'{said}the pipe is splash\'s alone, and the port and portkeys have no end of it ({ran["fds"]})')
        for how in ('killed', 'missing', 'no program', 'silent'):
            got, _ = run(Path(t), 'pixel2', 'exit 0', splash=how, shell=shell)
            check(got == [first, 'port', last[-1]] and ran['rc'] == 0,
                  f'{said}a splash that is {how} before its word: the port starts ({got}, {ran["took"]:.1f} s)')
        for how in ('a folder', 'not to be opened'):
            got, _ = run(Path(t), 'pixel2', 'exit 0', pipe=how, shell=shell)
            check(got == [first, 'port', last[-1]] and ran['rc'] == 0 and 'cannot make the loading screen pipe' in ran['log'],
                  f'{said}the pipe of its word is {how}: the port starts, and launch.sh lives on ({got})')
    for dev in sorted(p.parent.name for p in (ROOT / 'sd').glob('*/device.sh')
                      if 'HAS_PORT_STILL=0' in p.read_text() and 'HAS_PORTS=1' in p.read_text()):
        got, _ = run(Path(t), dev, 'exit 0')
        check(got == [first, 'port', first], f'{dev}, with no DRM splash: its frame buffer is never written ({got})')
    print('check-kernelfb:', f'FAIL {len(fails)}' if fails else 'ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
