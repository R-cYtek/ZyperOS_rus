#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-padgift: who has the joypad while the in-game menu is over a port. portkeys's own
lines, cut out of tools/portkeys.c as they stand (one that moved fails loudly), built with
tools/padgift-check.c and run on a pad made through /dev/uinput: Linux, as root."""
import os
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = (ROOT / 'tools/portkeys.c').read_text()


def function(head):
    if SRC.count(head) != 1:
        sys.exit(f'check-padgift: tools/portkeys.c has {SRC.count(head)} of: {head}')
    at = SRC.index(head)
    return f'#line {SRC[:at].count(chr(10)) + 1} "tools/portkeys.c"\n' + SRC[at:SRC.index('\n}\n', at) + 3]


CUT = [
    'static bool has_pidfds(void)\n{',
    'static bool pad_take(int fd)\n{',
    'static int node_of(const char *path)\n{',
    'static bool pads_name(char *v, size_t len)\n{',
    'static void pads_give(void)\n{',
    'static void pads_free(void)\n{',
    'static pid_t menu_spawn(pid_t pg, const char *arg)\n{',
    'static bool read_device(int i, pk_key *keys, int *nk, bool *unreliable, bool *plugged, int64_t *cutoff)\n{',
]
code = '#ifndef SYS_pidfd_open\n#define SYS_pidfd_open 434\n#endif\n#define PK_READ_CALLS 16\n' + ''.join(map(function, CUT))
if not sys.platform.startswith('linux'):
    print('check-padgift: skipped, needs Linux (tools/linux-run.py --root -- make check-padgift)')
    sys.exit(0)
with tempfile.TemporaryDirectory(prefix='padgift-') as tmp:
    (Path(tmp) / 'padgift.inc').write_text(code)
    exe = str(Path(tmp) / 'padgift')
    subprocess.run(shlex.split(os.environ.get('CC', 'cc')) + [
        '-std=gnu11', '-D_GNU_SOURCE', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
        '-I' + tmp, '-I' + str(ROOT / 'src'), '-o', exe, str(ROOT / 'tools/padgift-check.c')], check=True)
    run = [exe]
    if os.geteuid() != 0 and subprocess.run(['sudo', '-n', 'true'], capture_output=True).returncode == 0:
        run = ['sudo', '-n', exe]
    sys.exit(subprocess.run(run, timeout=60).returncode)
