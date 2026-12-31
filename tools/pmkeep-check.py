#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-pmkeep: a good PortMaster stays through a handheld that stops.

launch.sh (sd/zyperos/launch.sh with the R36S's device.sh, its paths moved to
a scratch folder and the device's commands stood in for):

  - a start with no PortMaster/ and the old one moved aside (pm-install.py cut
    off between its two moves), in .PortMaster-old or where 1.1.3-rc.2 and
    older put it, the staging folder: it is back in its place, its runtime
    with it;
  - a start with a PortMaster/ there: the one aside is left for the installer,
    and one with neither makes nothing;
  - a port's start: ZyperOS's three files in PortMaster's folder are not
    written when they are there as they are, and one that differs, or that a
    power cut left empty, is put back;
  - after PortMaster ends, what it wrote is synced to the card; not after
    another port, whose saves are its own.

    python3 tools/pmkeep-check.py          (make check-pmkeep)
"""
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import scratch  # noqa: E402

OURS = ('control.txt', 'libgl_ZyperOS.txt', 'mod_ZyperOS.txt')
fails = 0


def check(ok, what, got=''):
    global fails
    print(('  ok   ' if ok else '  FAIL ') + what + ('' if ok or not got else f' ({got})'))
    fails += not ok


def put(path, text, run=False):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    if run:
        path.chmod(0o755)


class Card:
    def __init__(self, d):
        self.d = d
        shutil.rmtree(d, ignore_errors=True)
        self.zy, self.ports, self.bin = d / 'card/ZyperOS', d / 'card/Roms/Ports', d / 'bin'
        self.pm = self.ports / 'PortMaster'
        self.old = self.ports / '.PortMaster-old'
        for p in (self.zy, self.bin, d / 'tmp', d / 'card/.userdata/r36s', self.ports):
            p.mkdir(parents=True)
        for src in ('sd/zyperos/launch.sh', 'sd/r36s/device.sh'):
            text = (ROOT / src).read_text()
            for a, b in (('/tmp/', f'{d}/tmp/'), ('/sys/', f'{d}/sys/'), ('/mnt/SDCARD2', f'{d}/second'),
                         ('/mnt/SDCARD', f'{d}/card'), ('/proc/mounts', f'{d}/mounts'),
                         ('/usr/share/zyperos/card', f'{d}/seed'), ('/dev/kmsg', f'{d}/kmsg')):
                text = text.replace(a, b)
            put(self.zy / Path(src).name, text + ('\ndevice_radios() { :; }\n' if 'device.sh' in src else ''))
        shutil.copytree(ROOT / 'res/portmaster', self.zy / 'portmaster')
        put(d / 'mounts', '')
        for c in ('poweroff', 'reboot', 'dmesg', 'killall'):
            put(self.bin / c, '#!/bin/sh\n:\n', True)
        put(self.bin / 'pidof', '#!/bin/sh\nexit 1\n', True)
        put(self.bin / 'sync', f'#!/bin/sh\necho sync >> "{d}/did"\n', True)
        # Which of PortMaster's files a start writes
        put(self.bin / 'cp', f'#!/bin/sh\nfor to; do :; done\necho "cp ${{to##*/}}" >> "{d}/did"\nexec /bin/cp "$@"\n', True)
        put(self.bin / 'setsid', '#!/usr/bin/env python3\nimport os, sys\nos.setsid()\n'
                                 'os.execvp(sys.argv[1], sys.argv[1:])\n', True)
        put(self.zy / 'diatom', '#!/bin/sh\nexit 0\n', True)
        put(self.zy / 'portkeys', '#!/bin/sh\ntrap "exit 0" TERM\nwhile :; do sleep 0.05; done\n', True)

    def portmaster(self, at):
        put(at / 'pugwash', '#!/usr/bin/env python3\n')
        put(at / 'PortMaster.sh', f'#!/bin/bash\necho port >> "{self.d}/did"\n')
        put(at / 'libs/mono-6.12.squashfs', 'a runtime')
        for f in OURS:
            shutil.copy(ROOT / 'res/portmaster' / f, at / f)

    def start(self, script=None):
        """launch.sh from its start: the port asked for, then a power-off.
        What it did, a line each, from the port's request on"""
        d = self.d
        if script:
            put(self.ports / script, f'#!/bin/bash\necho port >> "{d}/did"\n')
            put(d / 'request', '\t'.join([str(self.ports / script), '', 'PRT', 'stretch']) + '\n')
        put(self.zy / 'zyperos.elf', f'''#!/bin/sh
case $1 in -*) exit 0 ;; esac
ls "{self.ports}" > "{d}/launcher-saw"
if [ -f "{d}/request" ]; then mv "{d}/request" "{d}/tmp/zyperos_port"; echo asked >> "{d}/did"
else echo off >> "{d}/did"; : > "{d}/tmp/zyperos_poweroff"; fi
exit 0
''', True)
        env = dict(os.environ, PATH=f'{self.bin}:{os.environ["PATH"]}')
        try:
            subprocess.run(['sh', str(self.zy / 'launch.sh')], env=env, stdin=subprocess.DEVNULL,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60)
        except subprocess.TimeoutExpired:
            check(False, 'launch.sh ended (it ran 60 s)')
        return self.did()

    def did(self):
        did = (self.d / 'did').read_text().split('\n') if (self.d / 'did').exists() else []
        return did[did.index('asked') + 1:] if 'asked' in did else did


def main():
    tmp = Path(scratch.folder('zyperos-pmkeep-'))
    try:
        print('a start after a cut-off reinstall:')
        for aside in ('.PortMaster-old', '.zyperos-portmaster/old'):
            c = Card(tmp / 'c')
            c.old = c.ports / aside
            c.portmaster(c.old)
            c.start()
            check((c.pm / 'pugwash').is_file() and (c.pm / 'libs/mono-6.12.squashfs').is_file() and not c.old.exists(),
                  f'the PortMaster that was moved to {aside} is back, its runtime with it')
            check('PortMaster' in (tmp / 'c/launcher-saw').read_text().split('\n'), 'before the launcher looks')
        c = Card(tmp / 'c')
        c.portmaster(c.pm)
        put(c.pm / 'version', 'new\n')
        c.portmaster(c.old)
        c.start()
        check((c.pm / 'version').is_file() and c.old.is_dir(), 'with one in its place, nothing is moved')
        c = Card(tmp / 'c')
        c.start()
        check(not list(c.ports.iterdir()), 'with neither, nothing is made', os.listdir(c.ports))

        print('a port\'s start:')
        c = Card(tmp / 'c')
        c.portmaster(c.pm)
        did = c.start('Star Farm.sh')
        check('port' in did and not [x for x in did if x[3:] in OURS],
              'PortMaster\'s folder is not written with ZyperOS\'s files in it', did)
        c = Card(tmp / 'c')
        c.portmaster(c.pm)
        (c.pm / 'control.txt').write_text('# PortMaster\'s own\n')
        (c.pm / 'mod_ZyperOS.txt').write_text('')
        did = c.start('Star Farm.sh')
        check(all((c.pm / f).read_bytes() == (ROOT / 'res/portmaster' / f).read_bytes() for f in OURS) and
              [x for x in did if x[3:] in OURS] == ['cp control.txt', 'cp mod_ZyperOS.txt'],
              'one that differs and one left empty are put back, alone', did)

        print('after it:')
        off = did.index('off') if 'off' in did else len(did)
        check('port' in did and 'sync' not in did[:off], 'no sync after a port', did)
        c = Card(tmp / 'c')
        c.portmaster(c.pm)
        did = c.start('PortMaster.sh')
        # Beside launch.sh, which may end first: its own word is waited for
        end = time.monotonic() + 20
        while did.count('sync') < 2 and time.monotonic() < end:
            time.sleep(0.05)
            did = c.did()
        check('port' in did and did.count('sync') == 2 and did.index('sync') > did.index('port'),
              'one after PortMaster, and the power-off\'s', did)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-pmkeep: {fails} failed (in {tmp})')
        return 1
    print('ok: a good PortMaster stays')
    return 0


if __name__ == '__main__':
    sys.exit(main())
