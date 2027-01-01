#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-port-needs: a port that runs on PortMaster, with no PortMaster on
the card (Board #241).

Every PortMaster port's script starts with its control.txt, in the system
card's Roms/Ports/PortMaster. With no PortMaster there the script ended at
once, and the shelf came back with nothing said. The real launcher
(build-native/zyperos, make native) in desk mode's dummy window as the R36S,
a card with the PortMaster installer and no PortMaster, a second card in:

  - X on a port shows Graphics, including on Search. Default is a fact;
    a second-card port with matching FNA3D libraries can switch renderers;
  - A on a port whose script names control.txt starts nothing: Install
    PortMaster's page opens and says which port needs it, and B is back on
    that port. From the Ports shelf, Favorites and Recents, and for a port
    on the second card, whose own PortMaster folder, another system's, is not
    the one a port runs on;
  - while the installer works, the same page says it too;
  - a folder whose files have nothing in them, as a handheld that stopped soon
    after an install can leave it, is no PortMaster: Favorites and Recents
    are asked with one;
  - a script that names no control.txt, or only in a comment, starts as it
    always did;
  - with PortMaster on the system card, the ports start, the second card's
    among them; and with its folder there but its entry's script gone.

Every wait is for an event (tools/deskwalk.py).

    python3 tools/port-needs-check.py          (make check-port-needs, after make native)
    python3 tools/port-needs-check.py --binary PATH    another launcher's walk
"""
import argparse
import fcntl
import importlib.machinery
import importlib.util
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402

import scratch

FIX = ROOT / 'tools/fixtures/ports'
PAGE = 'Install PortMaster'
fails = []


def check(ok, what, got=''):
    print(('  ok   ' if ok else '  FAIL ') + what + ('' if ok or not got else f' ({got})'))
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    m = importlib.util.module_from_spec(spec)
    loader.exec_module(m)
    return m


class Start:
    """One launcher on the card as the R36S, its walk and its log"""

    def __init__(self, binary, env, tmp, name):
        self.sock = Path(tempfile.gettempdir()) / f'zypn-{os.getpid()}-{name}.sock'
        self.sock.unlink(missing_ok=True)
        e = dict(env, ZYPEROS_DESK_SOCK=str(self.sock), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                 ZYPEROS_DESK_FORCE='1')
        e.pop('ZYPEROS_HEADLESS', None)
        self.log = tmp / f'{name}.log'
        self.proc = subprocess.Popen([str(binary), '--device', 'r36s'], env=e, stdout=open(self.log, 'w'),
                                     stderr=subprocess.STDOUT)
        self.walk = dw.Walk(self.sock, self.proc, self.log)

    def said(self):
        return self.log.read_text(errors='replace')

    def stop(self):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.sock.unlink(missing_ok=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    binary = Path(ap.parse_args().binary)
    if not binary.is_file():
        print(f'check-port-needs: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(scratch.folder('zyperos-portneeds-'))
    starts = []

    def start(name):
        for f in (tmp / 'flags').iterdir():     # no way back from an earlier start
            f.unlink()
        (card / 'ZyperOS/.last').unlink(missing_ok=True)
        s = Start(binary, env, tmp, name)
        starts.append(s)
        return s

    def on_shelf(w, tag, game):
        """`game` on the shelf `tag`, from the home"""
        first = w.state().get('focus')
        for _ in range(40):
            if w.at('systems', tag):
                break
            was = w.state().get('cursor')
            w.press('right')
            if not dw.until(lambda: w.state().get('cursor') != was, 10) or w.state().get('focus') == first:
                break
        return w.at('systems', tag) and w.step('a', 'games') and w.to('right', game, 'games', most=40)

    def drawn(w, text):
        return dw.until(lambda: any(text in d for d in w.drawn()), 10)

    def graphics_keys():
        with closing(sqlite3.connect(card / 'userdata/zyperos.db')) as db:
            return dict(db.execute("SELECT key,value FROM settings WHERE key LIKE 'graphics.%'"))

    def fixed_graphics(w, game, where, back='games'):
        """The first frame must show Graphics even when the cursor skips it."""
        before = graphics_keys()
        w.afresh()
        opened = w.step('x', game)
        check(opened and w.at(game, 'Favorite') and dw.until(
            lambda: {'Graphics', 'Default'} <= set(w.drawn_afresh()), 10),
            f'{where}: Graphics says Default on entry, cursor on Favorite', w.drawn_afresh())
        stops = w.rows()
        check('Add to Collection' in stops and 'Graphics' not in stops and graphics_keys() == before,
              'the cursor skips it and the graphics settings stay as they were', stops)
        check(w.step('b', back, game), f'back to {game}')

    def refused(s, game, file, where):
        """A on `game` opens the page, which says so; B is back on it"""
        w = s.walk
        fixed_graphics(w, game, where)
        w.press('a')
        ok = drawn(w, PAGE)
        check(ok and s.proc.poll() is None and not request.exists(),
              f'{where}: A on {game} opens {PAGE}, nothing started', s.said()[-300:])
        if not ok:
            return
        check(drawn(w, f'{game} needs PortMaster to run.'), f'and it says "{game} needs PortMaster to run."')
        check(f'refused: {file} needs PortMaster' in s.said(), 'and the log')
        w.press('b')
        check(dw.until(lambda: w.at('games', game), 10), f'B: back on {game}')

    def starts_port(name, tag, game, path, what):
        """A on `game` hands its script to launch.sh"""
        s = start(name)
        w = s.walk
        ok = w.up('systems') and on_shelf(w, tag, game)
        if ok:
            w.press('a')
        check(ok and dw.until(lambda: f'port: {path}' in s.said(), 10) and dw.until(request.exists, 10) and
              request.read_text().startswith(f'{path}\t'), what, s.said()[-300:])
        s.stop()

    try:
        card, c2, state = tmp / 'card', tmp / 'card2', tmp / 'cardslot-state'
        rs.ports_card(card)
        desk.card_sounds(card)
        ports = card / 'Roms/Ports'
        shutil.copy(FIX / 'Star Farm.sh', ports)
        shutil.copytree(FIX / 'starfarm', ports / 'starfarm')
        shutil.copy(FIX / 'Plain.sh', ports)
        shutil.copy(FIX / 'Plain.sh', ports / 'Quest.sh')
        # Year, Genre and no synopsis: the first stop is far enough down
        # that the R36S scrolls on entry, with the Card row also present.
        (ports / 'gamelist.xml').write_text(
            '<gameList><game><path>./Star Farm.sh</path><releasedate>20040101T000000</releasedate>'
            '<genre>Puzzle</genre></game></gameList>')
        (ports / 'Said Only.sh').write_text('#!/bin/bash\n  # runs without PortMaster and its control.txt\n./said\n')
        # The second card's port, beside a PortMaster another system left
        two = c2 / 'roms/ports'
        (two / 'PortMaster').mkdir(parents=True)
        (two / 'PortMaster.sh').write_text('#!/bin/bash\n')
        for f in ('pugwash', 'gptokeyb', 'control.txt'):
            (two / 'PortMaster' / f).write_text('#\n')
        shutil.copy(FIX / 'Lone Key.sh', two)
        shutil.copytree(FIX / 'lonekey', two / 'lonekey')
        dw.write_whole(state, 'seq 1\nstate mounted\nslot TF2\ndisk mmcblk1\ndev /dev/mmcblk1p1\nfs exfat\n'
                              'kind exFAT\nlabel GAMES\nserial 1A2B-3C4D\nsize 255870000000\n')
        (tmp / 'system').write_text('has cardslot\n')
        (tmp / 'flags').mkdir()
        (tmp / 'pm').mkdir()
        request = tmp / 'flags/zyperos_port'
        env = desk.card_env(card, None)
        system = tmp / 'fna3d'
        env.update(ZYPEROS_FNA3D=str(system), ZYPEROS_FLAG_DIR=str(tmp / 'flags'), ZYPEROS_CARDSLOT_STATE=str(state),
                   ZYPEROS_CARD2=str(c2), ZYPEROS_SYSTEM_FILE=str(tmp / 'system'),
                   ZYPEROS_PM_STATUS=str(tmp / 'pm/status'))
        env.pop('ZYPEROS_CARDSLOT_CTL', None)
        subprocess.run([str(binary), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)

        shots = module('i18n_shots', ROOT / 'tools/i18n-shots.py')
        lib = 'libFNA3D.so.0'
        (two / 'lonekey' / lib).write_bytes(shots.fna3d_elf())
        # A choice kept earlier must not turn on a switch with no system library.
        key = 'graphics.PRT.Lone Key.sh'
        rs.set_settings(card, {key: 'vulkan'}, True)
        print('no PortMaster on the card:')
        s = start('ask')
        w = s.walk
        check(w.up() and dw.until(lambda: w.at('A second card is in TF2'), 20), 'the second card\'s question')
        w.press('a')
        check(drawn(w, 'joined from the second card') and dw.until(lambda: w.at('systems'), 10), 'its port joined')
        check(on_shelf(w, 'PRT', 'Star Farm'), 'on the Ports shelf, Star Farm')
        refused(s, 'Star Farm', 'Star Farm.sh', 'the Ports shelf')
        check(w.to('right', 'Lone Key', 'games', most=40), 'Lone Key, on the second card')
        refused(s, 'Lone Key', 'Lone Key.sh', 'a port on the second card, a PortMaster folder beside it')

        # The installer at work: its status file, and its lock held
        (tmp / 'pm/status').write_text('state downloading\nversion 2026.06.23-0015\ntotal 24121702\ndone 6100000\n')
        with open(tmp / 'pm/lock', 'w') as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            w.press('a')
            check(drawn(w, 'Downloading') and drawn(w, 'Lone Key needs PortMaster to run.'),
                  'while it installs, the page says so too')
            w.press('b')
            check(dw.until(lambda: w.at('games', 'Lone Key'), 10), 'B: back on Lone Key')
        (tmp / 'pm/status').unlink()
        s.stop()

        # What a handheld that stopped soon after PortMaster was unpacked can
        # leave on the card (Board #601): its files' names, none of their bytes
        (ports / 'PortMaster').mkdir()
        for f in ('pugwash', 'gptokeyb'):
            (ports / 'PortMaster' / f).touch()
        with closing(sqlite3.connect(card / 'shared/.zyperos/library.db')) as db, db:
            db.execute('INSERT OR REPLACE INTO settings(key,value) VALUES(?,?)', ('fav.PRT\tStar Farm.sh', '1'))
            db.execute('INSERT OR REPLACE INTO settings(key,value) VALUES(?,?)',
                       ('sess.1766400000.1.PRT\tStar Farm.sh', '600\tended'))
        print('its folder there with nothing in its files:')
        s = start('favorites')
        w = s.walk
        check(w.up('systems') and on_shelf(w, 'FAV', 'Star Farm'), 'Star Farm on Favorites')
        refused(s, 'Star Farm', 'Star Farm.sh', 'Favorites')
        w.press('b')
        check(dw.until(lambda: w.at('systems'), 10) and on_shelf(w, 'RECENT', 'Star Farm'), 'Star Farm on Recents')
        refused(s, 'Star Farm', 'Star Farm.sh', 'Recents')
        s.stop()

        s = start('search')
        w = s.walk
        if (w.up('systems') and w.step('menu', None, 'Search Games') and
                w.step('a', 'Search Games', '', lambda: w.state().get('cursor') == 10) and
                w.step('a', 'Search Games', 'q') and w.step('start', 'search', 'Quest')):
            fixed_graphics(w, 'Quest', 'Search', 'search')
        else:
            check(False, 'Quest in Search', w.state())
        s.stop()

        # The same port on the second card, now with a matching system library.
        system.mkdir()
        (system / lib).write_bytes(shots.fna3d_elf())
        s = start('graphics')
        w = s.walk
        if w.up('systems') and on_shelf(w, 'PRT', 'Lone Key') and w.step('x', 'Lone Key', 'Graphics'):
            check(drawn(w, 'Vulkan'), 'the saved choice on the second card')
            for button, value in [('a', 'OpenGL'), ('right', 'Vulkan'), ('left', 'OpenGL')]:
                w.afresh()
                want = {key: 'vulkan'} if value == 'Vulkan' else {}
                changed = w.step(button, 'Lone Key', 'Graphics', lambda: graphics_keys() == want and
                                 value in w.drawn_afresh())
                check(changed and s.proc.poll() is None, f'{button} selects {value} and keeps only an override')
        else:
            check(False, 'the second card offers a real choice', w.state())
        s.stop()

        starts_port('plain', 'PRT', 'Plain', ports / 'Plain.sh', 'a script of its own, with no control.txt, starts')
        starts_port('said', 'PRT', 'Said Only', ports / 'Said Only.sh', 'and one that names it in a comment alone')

        print('PortMaster on the card:')
        for f in ('pugwash', 'gptokeyb'):
            (ports / 'PortMaster' / f).write_text('#\n')
        starts_port('folder', 'PRT', 'Star Farm', ports / 'Star Farm.sh',
                    'its folder there and its entry\'s script gone: Star Farm starts')
        (ports / 'PortMaster.sh').write_text('#!/bin/bash\n')
        starts_port('whole', 'PRT', 'Star Farm', ports / 'Star Farm.sh', 'whole: Star Farm starts')
        starts_port('second', 'PRT', 'Lone Key', two / 'Lone Key.sh', 'and the second card\'s Lone Key')
    finally:
        for s in starts:
            s.stop()
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-port-needs: {len(fails)} failed (logs in {tmp})')
        return 1
    print('ok: with no PortMaster a port that runs on it opens the page that installs it, which says why')
    return 0


if __name__ == '__main__':
    sys.exit(main())
