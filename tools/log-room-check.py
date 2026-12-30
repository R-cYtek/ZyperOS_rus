#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The largest log pack a handheld can make is one the Board takes.

    make check-log-room

The Board refuses an archive of logs with more than LOOK_MB of text
(portal/src/log-secrets.js) or more than FILES files (portal/src/scrub.js),
since it searches each one for passwords. So a pack whose every log is as
large as it can be must stay under both, or a player is refused the file
their own handheld made. What sets its size is read from where it is set:
src/logcap.h, src/logpack.h, launch.sh's count of boots and the crash
reports' (plastron's crashlog). A log src/logpack.c packs that has no row
here fails too: give it one, with the most it can hold.

Two packs in one (what Report a Bug saved on the card goes in the next one) can
be more than that. src/logpack.c holds those to the Board's numbers itself, and
its copies of them, LOGPACK_BOARD_*, must be the Board's.

The Board's own suite packs the same files for real
(portal/test/log-secrets.test.js), but runs only for a change to the Board."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CAP, PACK, PACK_C = 'src/logcap.h', 'src/logpack.h', 'src/logpack.c'
LAUNCH = 'sd/zyperos/launch.sh'
CRASH = 'plastron/buildroot/board/px2/rootfs-overlay/usr/sbin/crashlog'
MB, FILES = 'portal/src/log-secrets.js', 'portal/src/scrub.js'
TICKET, ADDED = 'portal/src/tickets.js', 'portal/src/media.js'
# What has no size of its own in the pack: a system log's buffer (1 << 16 in
# src/logpack.c), and what is far smaller (usb.log is 50 lines of 320)
SMALL = 65536


def find(path, pattern, what):
    m = re.search(pattern, (ROOT / path).read_text(), re.M)
    if not m:
        sys.exit(f'check-log-room: {what} is not found in {path}: its line is written another way now, '
                 'so teach tools/log-room-check.py to read it')
    return m.group(1)


def size(path, name):
    """A #define's number: factors, with C's suffixes and a cast"""
    text = find(path, rf'^#define {name}[ \t]+(.+?)[ \t]*(?:/\*.*)?$', name)
    n = 1
    for part in re.sub(r'\(size_t\)|[()\s]', '', text).split('*'):
        if not re.fullmatch(r'\d+[uUlL]*', part):
            sys.exit(f'check-log-room: {name} in {path} is "{text}", no plain product of numbers')
        n *= int(part.rstrip('uUlL'))
    return n


def product(path, name):
    """A number the Board writes as factors: 10 * 1024 * 1024"""
    n = 1
    for part in find(path, rf'^const {name} = ([\d* ]+)', name).split('*'):
        n *= int(part)
    return n


def main():
    room = int(find(MB, r'^export const LOOK_MB = (\d+);', 'LOOK_MB')) * 1048576
    files_max = int(find(FILES, r'^const FILES = (\d+);', 'FILES'))
    # zyperos.log and zyperos.log.1 to .9
    boots = int(find(LAUNCH, r'^\ti=(\d+)\n\twhile \[ \$i -gt 1 \]', 'the count of boots')) + 1
    crashes = int(find(CRASH, r'^CRASH_KEEP=\$\{CRASH_KEEP:-(\d+)\}', 'CRASH_KEEP'))
    tail, ports = size(PACK, 'LOGPACK_WIFI_TAIL'), size(PACK, 'LOGPACK_PORT_LOGS') + 1   # and PortMaster's own
    setup = re.findall(r'"([^"]+)"', find(PACK, r'^#define LOGPACK_SETUP_LOGS ((?:.*\\\n)*.*)', 'LOGPACK_SETUP_LOGS'))

    # Each log by the name src/logpack.c has: how many files, the most each holds
    rows = {
        'zyperos.log': (boots, size(CAP, 'LOGCAP_MAX')),
        'wifi.log': (1, tail), 'wifi.log.1': (1, tail), 'syncthing.log': (1, tail),
        'update.log': (1, tail), 'update.log.1': (1, tail),
        'kernel.log': (1, 1 << 18),   # klog in src/xfer_screen.c
        'usb.log': (1, SMALL), 'card-check.txt': (1, SMALL), 'second-card-check.txt': (1, SMALL),
        'battery.log': (1, SMALL), 'system.log': (1, SMALL), 'about.txt': (1, SMALL),
        'crash-*.txt': (crashes, SMALL),
        'the system\'s own logs': (size(PACK, 'LOGPACK_SYSTEM_LOGS'), tail),
        'the setup record': (1, size(PACK, 'LOGPACK_SETUP_MAX')),
        'the ports\' log.txt': (ports, tail),
        'the ports\' setup logs': (ports * len(setup), size(PACK, 'LOGPACK_SETUP_TAIL')),
    }
    code = re.sub(r'/\*.*?\*/', '', (ROOT / PACK_C).read_text(), flags=re.S)
    named = set(re.findall(r'"(?:%s/)?([\w-]+\.(?:log|txt)(?:\.\d+)?)"', code))
    bad = [f'{PACK_C} packs {n}, which has no row in tools/log-room-check.py' for n in sorted(named - set(rows))]

    # A handheld's own report and logs added to a post have a size each
    for name, board, where in (('LOGPACK_BOARD_SIZE', product(TICKET, 'MAX'), TICKET),
                               ('LOGPACK_BOARD_SIZE', product(ADDED, 'LOG_MAX'), ADDED),
                               ('LOGPACK_BOARD_TEXT', room, MB), ('LOGPACK_BOARD_FILES', files_max, FILES)):
        if size(PACK, name) != board:
            bad.append(f'{name} in {PACK} is {size(PACK, name)}, and the Board takes {board} ({where})')

    # The folders are entries too: the pack's, ports/ and one for each port
    entries = sum(n for n, _ in rows.values()) + 2 + ports
    text = sum(n * most for n, most in rows.values())
    if text > room:
        bad.append(f'the largest pack has {text / 1048576:.1f} MB of text, and the Board takes {room // 1048576} '
                   f'(LOOK_MB, {MB})')
    if entries > files_max:
        bad.append(f'the largest pack has {entries} entries, and the Board takes {files_max} (FILES, {FILES})')
    if bad:
        for b in bad:
            print('check-log-room: ' + b, file=sys.stderr)
        if text > room or entries > files_max:
            for name, (n, most) in sorted(rows.items(), key=lambda r: -r[1][0] * r[1][1]):
                print(f'  {n * most / 1048576:6.2f} MB  {n:3} x {name}', file=sys.stderr)
        return 1
    print(f'check-log-room: the largest pack, {text / 1048576:.1f} MB and {entries} entries, is under '
          f'the Board\'s {room // 1048576} MB and {files_max}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
