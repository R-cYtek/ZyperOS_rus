#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-sysrec's second half: a recording of the whole system as a player
makes one on the launcher's screens (src/sysrec_screen.h, DESIGN.md 11.61), in
desk mode over its control socket, with the real encoder and the capture over
a source made here (tools/zycap-fake.c).

MENU+L1 let go is a screenshot and no recording; held, no screenshot and a
recording, which runs as the player goes on and ends as it is pressed again, and
pressed once more while it is saved nothing (the recorder is held still for as
long as that takes, so it is not a race with the disk): one
video in Screenshots/ZyperOS, as long as it ran. The capture hears from the
launcher that its screen may be seen, that it is hidden before the keyboard is
up, and that it may be seen again after (src/private.h).
build-native/ must have zyperos, zyrec and zycap-fake."""
import importlib.util
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
spec = importlib.util.spec_from_file_location('menukeys_check', ROOT / 'tools/menukeys-check.py')
mk = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mk)
ask, check, until = mk.ask, mk.check, mk.until


def main():
    built = ROOT / 'build-native'
    # A socket's name is short: not in the folder macOS gives for these
    tmp = Path(tempfile.mkdtemp(prefix='zysr.', dir='/tmp'))
    base = tmp / 'card'
    for d in ('ZyperOS', 'Roms', 'userdata', 'shared', 'web'):
        (base / d).mkdir(parents=True)
    (tmp / 'flags').mkdir()
    sfc = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
           if l.startswith('sys|') and l.split('|')[4] == 'SFC']
    (base / 'ZyperOS/systems.cfg').write_text(sfc[0] + '\n')
    (base / 'ZyperOS/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    # The recorder, with its pid said: a save as long as this check wants it
    (base / 'ZyperOS/real').mkdir()
    shutil.copy(built / 'zyrec', base / 'ZyperOS/real/zyrec')
    shutil.copy(built / 'zycap-fake', base / 'ZyperOS/real/zycap')
    # The launcher starts both daemons with extra descriptors closed.
    # Restore only the check's private writer before each exec. The process
    # number still belongs to the recorder when the test stops and resumes it.
    for name in ('zycap', 'zyrec'):
        wrapper = base / 'ZyperOS' / name
        wrapper.write_text(f"""#!/usr/bin/env python3
import os, socket, sys
from pathlib import Path
with socket.socket(socket.AF_UNIX) as client:
    client.connect({scratch.detached_writer()!r})
    number, (writer,), _, _ = socket.recv_fds(client, 32, 1)
    os.dup2(writer, int(number), inheritable=True)
    if writer != int(number):
        os.close(writer)
if {name!r} == 'zyrec':
    Path({str(tmp / 'zyrec.pid')!r}).write_text(str(os.getpid()))
os.execv({str(base / 'ZyperOS/real' / name)!r}, sys.argv)
""")
        wrapper.chmod(0o755)
    folder = base / 'Roms' / sfc[0].split('|')[2]
    folder.mkdir(parents=True)
    for g in mk.GAMES:
        (folder / f'{g}.sfc').touch()
    env = dict(os.environ, ZYPEROS_ROOT=str(base / 'ZyperOS'), ZYPEROS_CARD=str(base),
               ZYPEROS_ROMS=str(base / 'Roms'), ZYPEROS_USERDATA=str(base / 'userdata'),
               ZYPEROS_SHARED=str(base / 'shared'), ZYPEROS_WEB=str(base / 'web'),
               ZYPEROS_FONT=str(ROOT / 'design/fonts/menu.ttf'))
    subprocess.run([str(mk.BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)
    (base / 'ZyperOS/.last').write_text('SFC\nAlpha.sfc\n\n')
    sock = tmp / 'desk.sock'
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CTL_DIR=str(tmp / 'ctl'))
    env.pop('ZYPEROS_HEADLESS', None)
    logfile = tmp / 'launcher.log'
    p = subprocess.Popen([str(mk.BINARY), '--device', 'brick'], env=env, stdout=open(logfile, 'w'),
                         stderr=subprocess.STDOUT)
    shots = base / 'Screenshots/ZyperOS'

    def files(end):
        return sorted(shots.glob(f'*.{end}')) if shots.is_dir() else []

    def said(what):
        return logfile.read_text(errors='replace').count(what)

    def chord(secs):
        ask(sock, 'press menu')
        time.sleep(0.2)
        ask(sock, 'press l1')
        time.sleep(secs)
        ask(sock, 'release l1')
        time.sleep(0.1)
        ask(sock, 'release menu')

    try:
        until(lambda: sock.exists() or p.poll() is not None, bool, 10.0)
        check(sock.exists(), 'the control socket is up')
        if not sock.exists():
            print(logfile.read_text()[-2000:])
            return 1
        time.sleep(1.0)

        chord(0.05)
        got = until(lambda: files('png'), bool, 8.0)
        time.sleep(0.8)
        check(len(got) == 1 and not files('mp4') and not said('sysrec:'), 'let go: a screenshot, and no recording')

        asked = time.time()
        chord(1.0)
        check(until(lambda: said('zyrec: 320x240'), bool, 10.0) == 1, 'held: a recording')
        check(until(lambda: said('the screen may be seen'), bool, 5.0) == 1, 'the capture hears that the screen may be seen')
        runs = time.time()
        ask(sock, 'tap right 40')
        time.sleep(1.0)

        # The keyboard: Search Games, in MENU
        ask(sock, 'tap menu 40')
        time.sleep(1.0)
        if os.environ.get('SYSREC_KEEP'):
            ask(sock, f'shot {os.environ["SYSREC_KEEP"]}/menu.png')
            print(ask(sock, 'state'))
        ask(sock, 'tap a 40')
        hid = until(lambda: said('the screen is hidden'), bool, 5.0)
        time.sleep(0.5)
        if os.environ.get('SYSREC_KEEP'):
            ask(sock, f'shot {os.environ["SYSREC_KEEP"]}/keys.png')
        check(hid == 1, 'the keyboard is up: hidden')
        ask(sock, 'tap start 40')
        time.sleep(0.6)
        ask(sock, 'tap b 40')
        check(until(lambda: said('the screen may be seen'), lambda n: n == 2, 5.0) == 2, 'and gone: seen again')

        ran = time.time() - runs
        # The second press comes while the first one's file is being saved. A
        # computer saves this one in less time than a press takes, so the
        # recorder stands still until the launcher has had both
        rec = int((tmp / 'zyrec.pid').read_text())
        ends = "record: the screenshot's button: it ends"
        os.kill(rec, signal.SIGSTOP)
        try:
            chord(0.05)
            chord(0.05)
            check(until(lambda: said(ends), lambda n: n == 2, 10.0) == 2, 'pressed, and again while it is saved: the button is its end both times')
        finally:
            os.kill(rec, signal.SIGCONT)
        got = until(lambda: files('mp4'), bool, 10.0)
        most = time.time() - asked
        check(len(got) == 1 and len(files('png')) == 1, f'pressed twice: one video, and no screenshot ({[f.name for f in got]})')
        if got:
            out = subprocess.run([str(built / 'zyrec-check'), '--read', str(got[0])], capture_output=True, text=True).stdout
            secs = float(out.split(' v=')[1].split()[0]) if ' v=' in out else 0
            # It begins inside the hold and ends inside the press, so
            # nothing here sees its two ends: it is longer than what lies
            # between them, and shorter than both with what followed
            # The file has its name before zyrec says that it is saved
            until(lambda: said('zyrec: SAVED'), bool, 5.0)
            word = re.search(r'zyrec: SAVED\tms=(\d+)', logfile.read_text(errors='replace'))
            told = int(word.group(1)) / 1000 if word else 0
            check(ran < secs < most and out.startswith('codec=h264'), f'as long as it ran ({secs:.1f} s, more than {ran:.1f} and less than {most:.1f}: {out.strip()})')
            check(abs(secs - told) < 0.1, f'and as long as the recorder says ({secs:.2f} s of {told:.2f})')
        check(until(lambda: said(', 0 ms') + said(': saved, '), bool, 5.0) == 1, 'and it is said on the screen')
        check(not said('did not say it is hidden'), 'the launcher never waited for an answer that did not come')
        # Kept down, the press that ends one starts no other
        chord(1.0)
        check(until(lambda: said('zyrec: 320x240'), lambda n: n == 2, 10.0) == 2, 'held: a second one')
        time.sleep(1.0)
        chord(1.5)
        check(len(until(lambda: files('mp4'), lambda f: len(f) == 2, 10.0)) == 2, 'pressed and kept down: it ends')
        time.sleep(1.0)
        check(said('zyrec: 320x240') == 2 and len(files('png')) == 1, 'and no third begins, nor is there a screenshot')
        chord(0.05)
        check(len(until(lambda: files('png'), lambda f: len(f) == 2, 8.0)) == 2, 'with none running, a press is a screenshot again')
        # Quick Settings' tile, with no hold. The sheet has left the screen
        # before the capture starts: the home has the keys by then
        w = dw.Walk(sock, p, logfile)
        dw.until(lambda: w.at('systems'))
        ok = w.step('select', dw.SHEET)
        dw.sheet_tiles(w, 'Record Screen')
        check(ok and w.state().get('focus') == 'Record Screen', "Quick Settings: the cursor on Record Screen")
        ask(sock, 'tap a 40')
        check(until(lambda: said('zyrec: 320x240'), lambda n: n == 3, 10.0) == 3 and w.at('systems'),
              'A: the sheet has gone, and a recording runs')
        time.sleep(1.0)
        ok = w.step('select', dw.SHEET)
        dw.sheet_tiles(w, 'Record Screen')
        ask(sock, 'tap a 40')
        check(ok and len(until(lambda: files('mp4'), lambda f: len(f) == 3, 10.0)) == 3 and w.at(dw.SHEET),
              'A again ends it, saved, and the sheet stays')
        ask(sock, 'quit')
        try:
            p.wait(10)
        except subprocess.TimeoutExpired:
            pass
    finally:
        if p.poll() is None:
            p.kill()
        if mk.fails:
            print(logfile.read_text(errors='replace')[-3500:])
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    print('sysrec, on the launcher: ' + (f'{len(mk.fails)} failed' if mk.fails else 'all passed'))
    return 1 if mk.fails else 0


if __name__ == '__main__':
    sys.exit(main())
