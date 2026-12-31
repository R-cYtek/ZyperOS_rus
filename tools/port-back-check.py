#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-port-back: back into a port after a power-off (src/portstates.h), the
launcher's half and launch.sh's; portkeys' is check-portkeys-flow's, the
helper's check-portstate's.

The real launcher (build-native/zyperos) in desk mode's dummy window, a port on
portstates.txt, a stand-in for the image's helper and one for CRIU, and the
"playing" record as a power-off left it:
  - turned off with its state saved: the start goes back into the port by
    itself, and its record has no "off" before the port is asked for;
  - so the start after one that never came to its end (the power cut in the
    load) is the home: one power-off, one try;
  - a crash (no "off"), no state, a state that a start has used, or a port
    that is no longer on the list: the home, and nothing is asked for;
  - a state that did not load: the launcher says so over the shelf, and the
    state is the next press of A's again.
launch.sh's run_port gives the helper --back for such a start alone, and what
the helper says of a state that did not load is there for the launcher after it.
The launcher's half needs Linux's /proc, and is left out elsewhere.

    python3 tools/port-back-check.py     (make check-port-back)
"""
import importlib.machinery
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
loader = importlib.machinery.SourceFileLoader('port_nostates', str(ROOT / 'tools/port-nostates-check.py'))
ns = importlib.util.module_from_spec(importlib.util.spec_from_loader('port_nostates', loader))
loader.exec_module(ns)
dw, check, put, PORT = ns.dw, ns.check, ns.put, ns.PORT
RECORD = f'PRT\n{PORT}\n'
BACK = 'zyperos-port-back'


class Card:
    """A card with the port on the list, and starts of the launcher on it"""
    def __init__(self, tmp, desk, name, record, state=True, used=False, listed=True):
        self.d = tmp / name
        self.card, self.flags = self.d / 'card', self.d / 'flags'
        ns.module('readme_shots', ROOT / 'tools/readme-shots.py').portdocs_card(self.card)
        desk.card_sounds(self.card)
        put(self.card / 'Roms/Ports/PortMaster/pugwash', '#\n')
        self.flags.mkdir()
        put(self.card / 'ZyperOS/portstates.txt', f'# the ports with states\n{PORT if listed else "Another.sh"}\n')
        self.auto = self.card / f'shared/.zyperos/Ports/{PORT}.auto.state'
        self.used = Path(f'{self.auto}.used')
        self.auto.parent.mkdir(parents=True, exist_ok=True)
        if state:
            put(self.auto, 'an Auto state')
        if used:
            put(self.used, '')
        for helper in ('helper', 'criu', 'clock'):
            put(self.d / helper, '#!/bin/sh\nexit 0\n', True)
        self.sock = Path(tempfile.gettempdir()) / f'zypb-{os.getpid()}.sock'
        self.env = desk.card_env(self.card, None)
        self.env.update(ZYPEROS_FLAG_DIR=str(self.flags), ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_DESK_FORCE='1',
                        ZYPEROS_PORTSTATE_HELPER=str(self.d / 'helper'), DIATOM_CRIU=str(self.d / 'criu'),
                        DIATOM_CLOCK=str(self.d / 'clock'), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
        self.env.pop('ZYPEROS_HEADLESS', None)
        subprocess.run([str(ns.BINARY), '--set', 'tour.done=1'], env=self.env, check=True, stdout=subprocess.DEVNULL)
        self.record = self.card / 'ZyperOS/.playing'
        self.record.write_text(record)
        self.request, self.hand = self.flags / 'zyperos_port', self.flags / ns.HAND
        self.starts = 0

    def reboot(self):
        """What a restart takes: /tmp"""
        shutil.rmtree(self.flags)
        self.flags.mkdir()

    def start(self, look):
        self.sock.unlink(missing_ok=True)
        self.starts += 1
        logp = self.d / f'start-{self.starts}.log'
        with open(logp, 'w') as log:
            p = subprocess.Popen([str(ns.BINARY), '--device', 'pixel2'], env=self.env, stdout=log,
                                 stderr=subprocess.STDOUT)
        try:
            return look(dw.Walk(self.sock, p, logp))
        finally:
            if p.poll() is None:
                p.kill()
            p.wait()
            self.sock.unlink(missing_ok=True)

    def home(self, what):
        up = self.start(lambda w: w.up('systems') and dw.until(lambda: not self.record.exists()))
        check(up and not self.request.exists() and not self.hand.exists(),
              f'{what}: the home, its record gone, and no port asked for')


def launcher(tmp, desk):
    print('turned off over the port, its state saved:')
    c = Card(tmp, desk, 'back', RECORD + 'off\n')
    check(c.start(lambda w: dw.until(c.request.exists)), 'the start asks for the port by itself')
    lines = c.hand.read_text().split('\n') if c.hand.exists() else []
    check(lines[1:5] == [str(c.auto), 'taken', 'back', str(c.record)],
          f'its state, taken, "back" and the record are handed over ({lines})')
    check(c.record.exists() and c.record.read_text() == RECORD, 'and the record has lost its "off"')
    check(c.used.exists(), 'and the state is marked as used')
    print('the power cut while it loads:')
    c.reboot()
    c.home('the start after it')
    check(c.auto.exists(), 'the state is still on the card')

    print('no way back:')
    for name, what, kw in (('crash', 'no "off", a crash or a power cut', {'record': RECORD}),
                           ('none', 'no state', {'state': False}),
                           ('used', 'a state that a start has used', {'used': True}),
                           ('unlisted', 'a port no longer on the list', {'listed': False})):
        kw.setdefault('record', RECORD + 'off\n')
        Card(tmp, desk, name, **kw).home(what)

    print('its state did not load:')
    c = Card(tmp, desk, 'failed', RECORD, used=True)
    put(c.flags / BACK, f'damaged\n{c.auto}\n')
    put(c.flags / 'zyperos_port_return', '')
    put(c.flags / 'zyperos_port_ran', f'2 76\n{c.card}/Roms/Ports/{PORT}\n')
    put(c.card / 'ZyperOS/.last', f'PRT\n{PORT}\n\n')
    said = c.start(lambda w: dw.until(lambda: 'This state cannot be read' in ' '.join(dw.drawn_lines(w.text()))))
    check(said, 'the launcher says why over the shelf')
    check(not c.used.exists() and c.auto.exists(), 'and the state is there for the next press of A')
    check(not (c.flags / BACK).exists() and not c.request.exists(), 'said once, and nothing is started')


def launch_sh(tmp):
    fields = ['', '', 'PRT']      # the request, its first field put in by launch_run
    stem = '{d}/card/states/' + PORT
    state, rec = stem + '.auto.state', '{d}/card/ZyperOS/.playing'
    fail = 'while [ $# -gt 0 ]; do [ "$1" != --back ] || printf "damaged\\nX\\n" > "$2"; shift; done; exit 76'

    print('launch.sh, a start that goes back:')
    d = tmp / 'sh-back'
    helped = ns.launch_run(d, fields, [stem, state, 'taken', 'back', rec], fail) or ''
    check(f'--resume {d}/card/states/{PORT}.auto.state --back {d}/tmp/{BACK} ' in helped, f'the helper is told ({helped})')
    check(not (d / 'ran').exists(), 'and the script does not run when the state does not load')
    left = d / 'after' / BACK
    check(left.exists() and left.read_text().startswith('damaged\n'), 'the launcher after it finds why')
    for name, what, hand in (('a', 'A on the port', [stem, state, 'taken', '', rec]),
                             ('fresh', '"back" with no state', [stem, '', '', 'back', rec])):
        d = tmp / f'sh-{name}'
        helped = ns.launch_run(d, fields, hand, '') or ''
        check(helped.startswith('run ') and '--back' not in helped, f'{what}: no --back ({helped})')


def main():
    if not ns.BINARY.is_file():
        print('check-port-back: build-native/zyperos missing (make native)')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-portback-')).resolve()
    try:
        launch_sh(tmp)
        if Path('/proc/self/timers').exists():
            launcher(tmp, ns.module('desk', ROOT / 'tools/desk'))
        else:
            print('  (no /proc/self/timers here: the launcher\'s half is left out)')
        if ns.fails:
            for log in sorted(tmp.rglob('*.log')):
                print(f'--- {log.relative_to(tmp)}\n' + '\n'.join(log.read_text(errors='replace').splitlines()[-12:]))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    if ns.fails:
        print(f'check-port-back: {len(ns.fails)} failed')
        return 1
    print('ok port-back: one power-off over a port is one way back into it, and no more')
    return 0


if __name__ == '__main__':
    sys.exit(main())
