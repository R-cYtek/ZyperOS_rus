#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The first launcher is already alive when launch.sh decides about Apps."""
import hashlib
import importlib.util
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import time

import deskwalk
import scratch

spec = importlib.util.spec_from_file_location("store", Path(__file__).with_name("store-ui-check.py"))
S = importlib.util.module_from_spec(spec)
spec.loader.exec_module(S)
check, until = S.check, S.until
PAIR = "block-drop=" + hashlib.sha256(b"block-drop").hexdigest()


def answer(base, pid, mode):
    # The actual shell functions, with volatile files and image facts on a scratch card.
    text = (S.ROOT / "sd/zyperos/launch.sh").read_text()
    functions = text[text.index("APPS_FIRST_PACKS="):text.index("# The folder picker (the SDK")]
    functions = functions.replace("/run/zyperos-apps", '"$PWD"/flags/zyperos-apps')
    script = r'''
EARLY=$1
GONE=
SYSTEM_FILE=$PWD/system
SYSTEM_NOW=$PWD/ordinary
LOG=$PWD/log
APPS_KERNEL_LINE=$PWD/kernel
APPS_KEPT=$PWD/apps-box
APPS_CAN=0
APPS_KERNEL=1
APPS_BOX=2
HAS_APPS=1
ZYRUN=/bin/sh
ZYAPP=/bin/sh
APPS_OPEN=
case "$2" in
    open) APPS_OPEN=1 ;;
    hidden) ZYAPP=$PWD/missing ;;
    disabled) HAS_APPS=0; APPS_KERNEL= ;;
esac
echo "$EARLY" > flags/early.pid
echo $$ > flags/early.done
''' + functions + r'''
APPS_FIRST_PACKS=$3
apps_ask
apps_publish_early || exit 2
printf '%s\n%s\n%s\n' "$APPS_CAN" "$ZYPEROS_SYSTEM_FILE" "$ZYPEROS_APPS_FIRST"
'''
    if mode == 'closed':
        (base / 'apps-box').write_text("fixture|version 9.9.9-rc.3|1|2\nno prior probe failure\n")
    can, system, pairs = subprocess.check_output(['sh', '-c', script, 'fixture', str(pid), mode, PAIR],
                                                 cwd=base, text=True).splitlines()
    check(can == ('ask' if mode in ('first', 'open') else '0'), mode + ': kernel decision')
    return system, pairs


def launcher(base, env, device, early):
    d = S.Desk.__new__(S.Desk)
    d.base, d.name = base, ('first ' if early else 'ordinary ') + device
    d.sock = Path(tempfile.gettempdir()) / f'app-{os.getpid()}.sock'
    d.logpath = base / ('early.log' if early else 'ordinary.log')
    d.log = d.logpath.open('w')
    e = dict(env, ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(d.sock))
    e.pop('ZYPEROS_HEADLESS', None)  # Desk test channel, SDL dummy video and audio
    if early:
        e['ZYPEROS_APPS_FIRST'] = 'old-app=' + 'f' * 64  # never the shell decision
        with (base / 'partition').open('wb') as f:
            f.truncate(512 << 20)
        e['ZYPEROS_DESK_STATE'] = str(base / 'partition')
    began = time.monotonic()
    d.p = subprocess.Popen([str(S.BINARY), '--device', device], env=e, stdout=d.log, stderr=subprocess.STDOUT)
    d.rise()
    print(d.name, 'Home observed in %.3f s' % (time.monotonic() - began))
    return d


def visited(d, base, mode):
    if mode == 'hidden':
        check('APPS' not in d.home(), 'missing helpers: no Apps shelf')
    elif mode in ('closed', 'disabled'):
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as ctl:
            ctl.settimeout(5)
            ctl.connect(str(base / 'ctl/ctl.sock'))
            ctl.sendall(f'open\tpath={base}/Apps/block-drop\n'.encode())
            check('code=not-ready' in ctl.recv(1024).decode() and d.running() and
                  not (base / 'flags/zyperos_app').exists(), d.name + ': the closed state refuses a direct request')
        visible = d.to_system('APPS')
        check(visible, d.name + ': ' + mode + ' shows the warning shelf')
        if visible:
            d.tap('a')
            check(until(d.state, lambda s: s.get('screen') == 'store closed', 4).get('screen') == 'store closed',
                  d.name + ': A opens only the warning')
    else:
        if not d.to_system('APPS'):
            check(False, 'Apps opens after the answer')
            return
        if mode == 'first':
            d.tap('a')
            state = until(d.state, lambda s: s.get('screen') == 'games', 4)
            check(state.get('focus') == 'Block Drop', d.name + ': saved app focus is ' + str(state.get('focus')))
            d.tap('b')
            until(d.state, lambda s: s.get('screen') == 'systems', 4)
        S.open_store(d)
        names = S.rows(d)
        check('Block Drop' in names and ('Hop Frog' in names) == (mode == 'open'),
              'only offers that fit the decision: ' + str(names))
        want = PAIR if mode == 'first' else 'unset'
        log = base / 'effective'
        check(until(lambda: log.exists() and ('refresh ' + want) in log.read_text().splitlines(), bool, 5),
              'refresh inherits the exact decision: ' + mode)
    if mode in ('closed', 'hidden', 'disabled'):
        check('apps: raw-app' not in d.text() and not S.calls(base), 'no app scan or store worker')
    if mode != 'open':
        check(not (base / 'extract').exists(), 'no background extraction')


def trial(tmp, mode, device, delay=False):
    base = tmp / (mode + device)
    env = S.store_card(base, pictures=False, only=('block-drop', 'hop-frog'), stops=(), left=())
    for k in ('ZYPEROS_APPS_FIRST', 'ZYPEROS_DESK_STATE'):
        env.pop(k, None)
    (base / 'kernel').write_text('fixture\n')
    has = 'usbdrive' if mode == 'disabled' else 'apps store usbdrive'
    (base / 'system').write_text(f'version 9.9.9-rc.3\nhas {has}\n')
    S.A.app(base, 'raw-app', words=False)
    S.installed(base, 'block-drop')
    (base / 'Apps/block-drop/app.zyper').write_bytes(b'block-drop')
    os.utime(base / 'Apps/.store/state-2.txt', (1, 1))
    extract = base / 'zyapp'
    extract.write_text('#!/bin/sh\necho called >> "$ZYPEROS_CARD/extract"\nexit 125\n')
    extract.chmod(0o755)
    env['ZYPEROS_ZYAPP'] = str(extract)
    program = Path(S.standin(base, {}))
    program.write_text(program.read_text().replace('plan = json.load', """with open(os.path.join(here, 'effective'), 'a') as out:
    print(cmd, os.environ.get('ZYPEROS_APPS_FIRST', 'unset'), file=out)
plan = json.load"""))
    env['ZYPEROS_ZYSTORE'] = str(program)
    record = base / 'flags/zyperos-apps'
    print('---', device, mode)
    if mode in ('first', 'open'):
        (base / 'ZyperOS/.last').write_text('APPS\nblock-drop\n\n')
    d = launcher(base, env, device, True)
    try:
        check(d.state().get('screen') == 'systems', 'Home draws before the decision')
        if delay:
            # Stay on Home past the first 30 s automatic store opportunity.
            end = time.monotonic() + 33
            while time.monotonic() < end and d.running():
                time.sleep(0.25)
        check('APPS' not in d.home(), 'no Apps while the shell has not answered')
        check('apps: raw-app' not in d.text() and 'apps: block-drop' not in d.text(), 'no installed metadata read')
        check(not S.calls(base) and not (base / 'extract').exists(),
              f'no pending extraction or worker: extract={(base / "extract").exists()} calls={S.calls(base)}')
        if delay:
            with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as ctl:
                ctl.settimeout(5)
                ctl.connect(str(base / 'ctl/ctl.sock'))
                ctl.sendall(f'open\tpath={base}/Apps/block-drop\n'.encode())
                check('code=not-ready' in ctl.recv(1024).decode() and d.running() and
                      not (base / 'flags/zyperos_app').exists(), 'direct opening is refused before the decision')
            (base / 'flags/early.pid').write_text(f'{d.p.pid}\n')
            (base / 'flags/early.done').write_text('55\n')
            for wrong in (f'1 {d.p.pid+1} 55 open\n', f'1 {d.p.pid} 54 open\n', f'1 {d.p.pid} 55 first \n',
                          f'1 {d.p.pid} 55 open'):
                record.write_text(wrong)
                record.chmod(0o600)
                d.frames(3)
                check('APPS' not in d.home() and not S.calls(base), 'invalid transfer grants nothing')
        if mode == 'open':
            d.tap('right')
            moved = d.state()['focus']
        system, pairs = answer(base, d.p.pid, mode)
        check(until(lambda: not record.exists(), bool, 6), 'one decision consumed')
        d.frames(2)
        if mode == 'first':
            check(d.state().get('focus') == 'APPS', 'the saved Apps selection returns')
        if mode == 'open':
            check(d.state().get('focus') == moved, 'the answer keeps the new selection')
        visited(d, base, mode)
    finally:
        d.end()
    # Start the ordinary comparison from the same saved selection.
    if mode == 'first':
        (base / 'ZyperOS/.last').write_text('APPS\nblock-drop\n\n')
    # Simulate return from USB: a leftover open result must not win.
    record.write_text('1 42 55 open\n')
    for name in ('effective', 'zystore.calls', 'extract'):
        (base / name).unlink(missing_ok=True)
    if system:
        env['ZYPEROS_SYSTEM_FILE'] = system
    if pairs:
        env['ZYPEROS_APPS_FIRST'] = pairs
    d = launcher(base, env, device, False)
    try:
        visited(d, base, mode)
    finally:
        d.end()



def transfer(tmp, mode):
    """File Transfer opened before the answer has the apps' folders as soon as
    it comes, with its own page still open"""
    base = tmp / ('transfer-' + mode)
    env = S.store_card(base, pictures=False, only=('block-drop',), stops=(), left=())
    for k in ('ZYPEROS_APPS_FIRST', 'ZYPEROS_DESK_STATE'):
        env.pop(k, None)
    (base / 'kernel').write_text('fixture\n')
    (base / 'system').write_text('version 9.9.9-rc.3\nhas apps store usbdrive\n')
    S.A.app(base, 'page-turner')
    env['ZYPEROS_ZYSTORE'] = str(S.standin(base, {}))
    # Desk mode's cable (src/device/deskcable.h): a computer on it, the link off
    for name, text in (('peer', 'computer'), ('gadget/UDC', ''), ('udc/fake.udc/state', 'not attached'),
                       ('udc/fake.udc/soft_connect', ''), ('net/usb0/carrier', '0'), ('address', '0'),
                       ('answers', '0')):
        f = base / 'cable' / name
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(text + '\n')
    env.update(ZYPEROS_DESK_CABLE=str(base / 'cable'), ZYPEROS_DESK_CABLE_DELAY_MS='10')
    print('--- File Transfer', mode)
    d = launcher(base, env, 'pixel2', True)
    try:
        w = deskwalk.Walk(d.sock, d.p, d.logpath)
        check(deskwalk.cable_told(w) and deskwalk.cable_choose(w) and
              deskwalk.until(lambda: 'xfer: opened in ' in w.text()), 'File Transfer opens before the answer')
        d.frames(3)
        check(not (base / 'Books').exists(), 'and has no folder of an app then')
        answer(base, d.p.pid, mode)
        check(until(lambda: not (base / 'flags/zyperos-apps').exists(), bool, 6), 'the page takes the answer')
        d.frames(3)
        there = until(lambda: (base / 'Books').is_dir(), bool, 6 if mode == 'open' else 1)
        check(there == (mode == 'open'), mode + ': Books is ' + ('a place' if there else 'no place') +
              ' of the page that is open')
        check(d.running() and 'xfer: closed' not in w.text(), 'and File Transfer is still open')
    finally:
        d.end()


if __name__ == '__main__':
    scratch.programs()
    with tempfile.TemporaryDirectory() as t:
        subprocess.run([str(S.ROOT / 'build-native/apphandoff-check')], cwd=t, check=True)
        print('record checks passed')
        trial(Path(t), 'first', 'pixel2', True)
        trial(Path(t), 'closed', 'pixel2')
        trial(Path(t), 'disabled', 'rg35xxsp')
        trial(Path(t), 'open', 'r36s')
        trial(Path(t), 'hidden', 'r36s')
        transfer(Path(t), 'open')
        transfer(Path(t), 'closed')
    print('store-early:', len(S.fails), 'failed')
    raise SystemExit(bool(S.fails))
