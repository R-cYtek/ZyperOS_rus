#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-startwrites' walk: a card that answers a removal late does not hold the
home (src/startwrites.h), on the real launcher (build-native/zyperos, make
native) in desk mode's dummy window as the Pixel 2.

A start takes three files off the card: the note of the accessory powered at the
last power-off (usb-kept), the record of a game it cannot go back into (.playing),
and, once the home is up, the start's own marker (.plastron/starting.txt). On a
slow card one such removal took seconds, and the home waited with it. Here they
do not end at all until the check says so (tools/slowcard.c, SLOWCARD_HOLD):

1. a start to the home, the three removals held: the home comes up, and a press
   moves its cursor, with all three files still on the card; let go, all three
   go, the launcher still up;
2. a start straight back into a game: the note goes while the game runs, and does
   not wait for its end. The start's marker stays: no home was drawn.

Also on an R36S with a recording updater: refuse a change in either
direction if the database or the copy is blocked, then reconcile on startup.

Every wait is for an event (tools/deskwalk.py), with a ceiling reached only when
it never comes. --binary runs another launcher, to show this check fails there."""
import argparse
from contextlib import closing
import importlib.machinery
import importlib.util
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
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
desk = module('desk', ROOT / 'tools/desk')
mp4 = module('mp4start', ROOT / 'tools/mp4resume-start.py')     # its Diatom, and the game a power-off left


def shim(tmp):
    """tools/slowcard.c, built for this machine"""
    out = tmp / 'slowcard.so'
    subprocess.run([os.environ.get('CC', 'cc'), '-std=gnu11', '-O1', '-shared', '-fPIC', '-o', str(out),
                    str(ROOT / 'tools/slowcard.c'), '-ldl'], check=True)
    return out


class Start:
    def __init__(self, binary, card, tmp, name, extra, device='pixel2'):
        self.sock = Path(tempfile.gettempdir()) / f'zysw-{os.getpid()}-{name}.sock'
        env = desk.card_env(card, None)
        flags = tmp / f'{name}-flags'
        flags.mkdir()
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                   ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_FLAG_DIR=str(flags),
                   ZYPEROS_CTL_DIR=str(tmp / f'{name}-ctl'),
                   **extra)
        env.pop('ZYPEROS_HEADLESS', None)
        self.logp = tmp / f'{name}.log'
        self.out = open(self.logp, 'w')
        self.proc = subprocess.Popen([str(binary), '--device', device], env=env, cwd=ROOT,
                                     stdout=self.out, stderr=subprocess.STDOUT)
        self.w = dw.Walk(self.sock, self.proc, self.logp)

    def runs(self):
        return self.proc.poll() is None

    def end(self):
        try:
            dw.ask(self.sock, 'quit')
            self.proc.wait(timeout=dw.CEILING)
        except (OSError, subprocess.TimeoutExpired, ValueError):
            pass
        if self.runs():
            self.proc.kill()
            self.proc.wait()
        self.out.close()
        self.sock.unlink(missing_ok=True)


def files(card):
    """The accessory's note and the start's marker, as the last power-off and this start's boot leave them"""
    note, marker = card / 'userdata/usb-kept', card / '.plastron/starting.txt'
    note.write_text('accessory plug 1\n')
    marker.parent.mkdir(exist_ok=True)
    marker.write_text('start\n')
    return note, marker


def home(binary, card, tmp, slow):
    print('a start to the home, the card answering no removal')
    note, marker = files(card)
    record = card / 'ZyperOS/.playing'
    record.write_text('GBC\nNot There.gbc\noff\n')
    three = (note, record, marker)
    hold = tmp / 'hold'
    hold.write_text('')
    s = Start(binary, card, tmp, 'home',
              {'SLOWCARD_HOLD': str(hold), 'SLOWCARD_HELD': ':'.join(p.name for p in three),
               'ZYPEROS_DIATOM_SOCKET': str(tmp / 'no-diatom.sock'), 'ZYPEROS_DIATOM_PIDFILE': str(tmp / 'home-diatom.pid'),
               'DYLD_INSERT_LIBRARIES' if sys.platform == 'darwin' else 'LD_PRELOAD': str(slow)})
    try:
        if not check(s.w.up('systems'), 'the home is up'):
            return
        was = s.w.state().get('cursor')
        s.w.press('right')
        check(dw.until(lambda: s.w.state().get('cursor') not in (None, was)), 'a press moves its cursor')
        there = [p.name for p in three if p.exists()]
        check(len(there) == 3, f'meanwhile none of the three was off the card ({", ".join(there)} there)')
        hold.unlink()
        check(dw.until(lambda: not any(p.exists() for p in three)) and s.runs(),
              'the card answers: all three go, the launcher still up')
    finally:
        hold.unlink(missing_ok=True)
        s.end()


def game(binary, card, tmp):
    print('a start straight back into a game')
    note, marker = files(card)
    mp4.game_left_running(card)
    dsock = Path(tempfile.gettempdir()) / f'zysw-{os.getpid()}-d.sock'
    dsock.unlink(missing_ok=True)
    diatom = mp4.Diatom(dsock)
    s = Start(binary, card, tmp, 'game', {'ZYPEROS_DIATOM_SOCKET': str(dsock), 'ZYPEROS_DIATOM_PIDFILE': str(tmp / 'game-diatom.pid')})
    try:
        if not check(dw.until(lambda: any(line.startswith('RUN') for line in diatom.lines) or not s.runs()) and s.runs(),
                     'the game runs'):
            return
        check(dw.until(lambda: not note.exists()), "the accessory's note goes while it runs")
        check(s.runs() and not any(line.startswith('STOP') for line in diatom.lines), 'the game still runs')
        check(marker.exists(), "the start's marker stays: no home was drawn")
    finally:
        s.end()
        diatom.close()
        dsock.unlink(missing_ok=True)


def channel(binary, tmp):
    """The saved setting and the copy used outside the launcher must agree."""
    card = tmp / 'channel-card'
    desk.make_card(card, 'r36s', False)
    dev = card / '.userdata/r36s'
    dev.parent.mkdir(exist_ok=True)
    shutil.move(card / 'userdata', dev)
    calls = card / 'calls'
    updater = card / 'ZyperOS/zyperos-update'
    updater.write_text('''#!/bin/sh
if [ "$1" = prepare-stable ]; then
    file=$ZYPEROS_USERDATA/update/update_channel
    [ -d "$file.pending" ] && [ "$(cat "$file")" = stable ] || exit 2
    [ ! -e "$ZYPEROS_CARD/block-slot" ] || exit 2
    if [ -e "$ZYPEROS_CARD/block-cleanup" ]; then touch "$file.pending/held"; fi
    exit 0
fi
printf "%s %s %s\\n" "$1" "$5" "$7" >> "$ZYPEROS_CARD/calls"
''')
    updater.chmod(0o700)
    copy = dev / 'update/update_channel'
    pending = copy.with_suffix('.pending')
    block = copy.with_suffix('.tmp')

    def stored():
        with closing(sqlite3.connect(dev / 'zyperos.db')) as db:
            row = db.execute("SELECT value FROM settings WHERE key='update_channel'").fetchone()
            return row[0] if row else 'stable'

    def pair(want):
        return stored() == want and copy.is_file() and copy.read_text() == want + '\n' and not pending.exists()

    def start(name, looked=True):
        # Once a start is 30 seconds old the launcher looks for an update by itself, unless the last look is
        # a recent one (src/sysupdate.h, su_auto_step). A busy computer takes that long to come to a refused
        # change, and its rule is that nothing was asked of the program: so the last look is a recent one.
        if looked:
            (dev / 'update/status').write_text(f'state idle\ntime {int(time.time())}\n')
        return Start(binary, card, tmp, name, {'ZYPEROS_USERDATA': str(dev),
                     'ZYPEROS_DIATOM_SOCKET': str(tmp / 'no-diatom.sock'),
                     'ZYPEROS_DIATOM_PIDFILE': str(tmp / 'none.pid')}, device='r36s')

    s = start('first', looked=False)
    try:
        if not check(s.w.up('systems') and dw.until(lambda: pair('stable')), 'stable on a card with no update folder yet'):
            return
    finally:
        s.end()

    for old, new in [('stable', 'test'), ('test', 'stable')]:
        s = start('to-' + new)
        try:
            w = s.w
            if not check(w.up('systems') and dw.until(lambda: pair(old)), f'{old} on a fresh start'):
                return
            if not check(w.leaves('menu') and w.tab('System') and w.to('down', 'Update Channel', 'System', 40),
                         'the Update Channel row'):
                return

            def choose():
                if new == 'test':
                    if not (w.step('a', 'Switch to Test', 'Cancel') and w.step('right', 'Switch to Test', 'Switch to Test')):
                        return False
                return w.press('a') and dw.until(lambda: w.at('System', 'Update Channel'))

            calls.unlink(missing_ok=True)

            def refused(why):
                mark = len(w.text())
                failed = 'update: could not save the channel'
                picked = f'channel {new}, chosen'
                answered = choose() and dw.until(lambda: failed in w.text()[mark:] or picked in w.text()[mark:])
                said = w.text()[mark:]
                row, held = stored(), copy.read_text().strip() if copy.is_file() else 'no copy'
                asked = calls.read_text().split('\n')[:-1] if calls.exists() else []
                good = check(answered and failed in said and picked not in said and pair(old) and not asked,
                             f'{why}: keep {old} in both places, no check for {new}')
                if not good:
                    print(f'       the question answered, back on its row: {answered}; the log: '
                          f'{"refused" if failed in said else "no refusal"}, {"chosen" if picked in said else "not chosen"}\n'
                          f'       the database: {row}; the copy: {held}{", its change not ended" if pending.exists() else ""}\n'
                          f'       the program was asked: {", ".join(asked) or "nothing"}')
                return good

            block.mkdir()
            try:
                if not refused('blocked copy'):
                    return
            finally:
                block.rmdir()
            with closing(sqlite3.connect(dev / 'zyperos.db')) as writer:
                writer.execute('BEGIN IMMEDIATE')
                if not refused('blocked database'):
                    return
            if new == 'stable':
                stop = card / 'block-slot'
                stop.touch()
                try:
                    if not refused('blocked boot slot'):
                        break
                finally:
                    stop.unlink()
                (card / 'block-cleanup').touch()
            if not check(choose() and dw.until(lambda: calls.is_file() and calls.read_text() == f'check r36s {new}\n'),
                         f'one check on {new} when the card accepts it'):
                return
            if new == 'stable':
                check(stored() == new and copy.read_text() == 'stable\n' and (pending / 'held').exists() and
                      'channel stable, chosen' in w.text(), 'cleanup failure cannot reject a committed choice')
                (pending / 'held').unlink(missing_ok=True)
            else:
                check(pair(new), f'{new} in both places')
        finally:
            s.end()
    # The immutable fallback misses the new Stable row still in the WAL.
    # It must never replace a durable file or clear an interrupted change.
    with closing(sqlite3.connect(dev / 'zyperos.db')) as owner:
        owner.execute('PRAGMA locking_mode=EXCLUSIVE')
        owner.execute('PRAGMA journal_mode=WAL')
        owner.execute("INSERT OR REPLACE INTO settings(key,value) VALUES('update_channel','test')")
        owner.commit()
        owner.execute('PRAGMA wal_checkpoint(TRUNCATE)')
        owner.execute("UPDATE settings SET value='stable' WHERE key='update_channel'")
        owner.commit()
        copy.write_text('stable\n')
        pending.mkdir(exist_ok=True)
        s = start('immutable')
        try:
            check(s.w.up('systems') and 'opened to read only' in s.w.text(), 'database fallback with Test outside the WAL')
        finally:
            s.end()
        check(copy.read_text() == 'stable\n' and pending.is_dir() and 'update: channel test' not in s.w.text(),
              'read-only fallback cannot publish old Test or clear the marker')
        # Older launchers could leave the Test copy behind without a marker.
        pending.rmdir()
        copy.write_text('test\n')
        s = start('old-copy')
        try:
            w = s.w
            check(w.up('systems') and 'opened to read only' in w.text() and w.leaves('menu') and
                  w.tab('System') and w.to('down', 'Update Channel', 'System', 40) and
                  w.step('a', 'Switch to Test', 'Cancel'), 'old Test copy alone cannot select Test')
        finally:
            s.end()
    # Power cut between publishing the file and committing the new row:
    # the launcher repairs the copy from the committed database, then opens the gate.
    copy.write_text('test\n')
    block.mkdir()
    s = start('blocked-reconcile')
    try:
        check(s.w.up('systems') and dw.until(lambda: 'could not reconcile the saved channel' in s.w.text()) and
              pending.is_dir() and stored() == 'stable', 'unrepairable old Test copy stays behind the marker')
    finally:
        s.end()
        block.rmdir()
    s = start('reconcile')
    try:
        check(s.w.up('systems') and dw.until(lambda: pair('stable')), 'startup finishes the interrupted change')
    finally:
        s.end()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    if subprocess.run(['pkg-config', '--exists', 'sdl2', 'SDL2_image', 'SDL2_ttf']).returncode != 0:
        print('skipped: no SDL2 here to build the launcher with')
        return 0
    binary = Path(args.binary).resolve()
    if not binary.is_file():
        print(f'FAIL no {binary}: make native first')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='startwrites-'))
    card = tmp / 'card'
    for d in ('ZyperOS', 'userdata', 'shared', 'web', 'Roms/NES', 'Roms/Game Boy'):
        (card / d).mkdir(parents=True)
    shutil.copy(ROOT / 'config/systems.cfg', card / 'ZyperOS/systems.cfg')
    (card / 'Roms/NES/One.nes').write_bytes(b'')
    (card / 'Roms/Game Boy/Two.gb').write_bytes(b'')
    mp4.game_on(card)       # from the first start on: the next one reads the saved library
    subprocess.run([str(binary), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        home(binary, card, tmp, shim(tmp))
        game(binary, card, tmp)
        channel(binary, tmp)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f"\n{len(fails)} FAILED (the launcher's logs: {tmp})")
        return 1
    print("ok: the home does not wait for the card's removals, and a game does not hold them")
    return 0


if __name__ == '__main__':
    sys.exit(main())
