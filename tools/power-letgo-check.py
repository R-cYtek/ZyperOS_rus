#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-power-letgo: POWER let go after a screen threw its input away, on the
real launcher in desk mode's dummy window (check-powerlock's launcher and
card). A screen that opens or a start flushes what the buttons queued, and the
engine every screen reads forgets what was held (src/inengine.h, ie_forget);
POWER's own state (src/platform.c, g_power) is shared with the watch over a
game and is not forgotten, so its let-go has to reach it all the same.

- A start a charger made, on Press: POWER held on the charging screen starts
  ZyperOS, the hand lets go on the home, and the next press turns the handheld
  off, to the charging screen again with the charger still in. On an R36S that press did nothing, and the one after it worked.
- Y on the charging screen requests 100% for one cable, through a dark
  screen, POWER, a new launcher and a full battery. Check the System row,
  the saved choice and the driver separately (Board 513). Also leave for
  an app. A disconnect and reconnect before its exit restore the saved
  limit. The same cable keeps the request.
- Hold: POWER goes down, MENU opens under it, and POWER is let go before its
  second: nothing turns the handheld off (it did, a second after the press),
  and POWER held after that does. The hold's clock stands still from the press
  to the let-go (tools/desk power-clock), so the let-go is before its second
  on a busy computer too, and then goes on: a hold still under way would end.
- A power-off on a charger, on Press and on Hold: POWER goes on being held as
  the charging screen comes, for a hundred of its frames, over a second and a
  half: it stays (it started ZyperOS again a second later). Let go and held
  anew, it starts.

Every wait is for an event (a log line, a string drawn, the desk's state,
frames drawn), never a time. --binary runs another launcher, to show this check fails on one
from before the fix. build-native/zyperos must be built (make native)."""
import argparse
import importlib.machinery
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
import time
from contextlib import contextmanager
from pathlib import Path

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


pl = module('powerlock_check', ROOT / 'tools/powerlock-check.py')
check, OFF, PILL = pl.check, pl.OFF, pl.PILL
SHORT = 'power: let go before the hold was done'


def charger_start(binary, desk, tmp):
    print('Press, a start a charger made:')
    flags = tmp / 'charger-flags'
    flags.mkdir()
    (flags / 'zyperos_charge_boot').touch()
    (flags / 'zyperos_fake_charge').write_text('62 1480 4120 wall 1\n')
    L = pl.Launcher(binary, desk, tmp, 'charger', 'press')
    try:
        if not L.waited(lambda: L.at('charging: the charging screen') >= 0 and L.state(), 'the charging screen'):
            return
        L.ask('press power')
        if not L.waited(lambda: L.at('charging: POWER, starting') >= 0, 'POWER held: the start goes on'):
            return
        # the home is up with the key still down, as a hand is a moment late
        if not pl.home(L):
            return
        L.ask('release power')
        check(L.waited(lambda: not L.held('power'), 'POWER let go') and OFF not in L.log(),
              'POWER held on the charging screen starts ZyperOS, and letting it go turns nothing off')
        L.click()
        # the charger is still in, so off is the charging screen again
        check(L.waited(lambda: L.count('charging: the charging screen') > 1, 'the next press of POWER: off'),
              'the next press of POWER, on the home, turns the handheld off, to the charging screen')
    finally:
        L.end()


def charge_choice(binary, desk, tmp):
    """Board 513. Observe the menu, the saved choice and each new request
    to the test driver separately. Only a cold boot gets a new /tmp."""
    dw = pl.walk
    card, flags = tmp / 'limit-card', tmp / 'limit-flags'
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    rs.demo_card(card, None, {'artwork': {}})
    rs.set_settings(card, {'tour.done': '1', 'chargelimit': '80', 'power.button': 'press'}, True)
    flags.mkdir()
    gauge = flags / 'zyperos_fake_charge'
    limit = flags / 'zyperos_fake_charge_limit'
    mark = flags / 'zyperos_charge_full'
    restart = flags / 'zyperos_restart'
    sock = Path(tempfile.gettempdir()) / f'zychg-{os.getpid()}.sock'
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(tmp / 'limit-ctl'))
    env.pop('ZYPEROS_HEADLESS', None)

    @contextmanager
    def launch(name):
        limit.unlink(missing_ok=True)  # require a fresh driver write at each start
        log = tmp / f'limit-{name}.log'
        with log.open('w') as out:
            p = subprocess.Popen([str(binary), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        try:
            yield dw.Walk(sock, p, log)
        finally:
            if p.poll() is None:
                p.kill()
            p.wait()
            sock.unlink(missing_ok=True)

    def target(pct):
        return limit.exists() and limit.read_text().strip() == str(pct) and mark.exists() == (pct == 100)

    def menu(w):
        return w.leaves('menu') and w.tab('System') and w.to('down', 'Charge Limit', 'System')

    def check_home(w, name):
        check(w.up('systems') and target(100), f'{name}: the driver still has 100% on the same cable')
        if not menu(w):
            check(False, 'System > Charge Limit')
            return
        check('fit: value: 100%\n' in w.text() and 'fit: value: 80%\n' not in w.text(),
              'System shows 100% for this cable')
        check(w.step('a', 'Charge Limit', '80%'), 'the list keeps the saved 80%')
        check(w.step('b', 'System', 'Charge Limit') and w.step('b', 'systems'), 'back home')

    def power_off(w):
        screens = w.text().count('charging: the charging screen')
        return w.press('power') and dw.until(lambda: w.text().count('charging: the charging screen') > screens)

    def relaunch(w):
        dw.ask(sock, 'press power')
        check(w.ends() == 0 and restart.exists(), 'POWER requests a new launcher')
        restart.unlink(missing_ok=True)  # launch.sh takes only this flag

    print('Charge Limit, 80% saved, Y for this cable:')
    dw.write_whole(gauge, '81 600 4100 wall 1\n')
    (flags / 'zyperos_charge_boot').touch()
    with launch('charger') as w:
        if not (w.up() and dw.until(lambda: 'charging: the charging screen' in w.text())):
            check(False, 'the charging screen at a charger start')
            return
        check(target(80), 'the charging screen starts at 80%')
        check(w.press('y') and dw.until(lambda: target(100)), 'Y asks the driver for 100%')
        check(dw.until(lambda: w.state().get('lit') is False) and target(100), 'the dark screen keeps 100%')
        check(w.press('y') and dw.until(lambda: w.state().get('lit')) and target(100), 'wake keeps 100%')
        dw.ask(sock, 'press power')
        check(dw.until(lambda: 'charging: POWER, starting' in w.text()), 'POWER continues the start')
        dw.ask(sock, 'release power')
        check_home(w, 'charger start')
        check(power_off(w), 'POWER returns to the charging screen')
        relaunch(w)

    with launch('relaunch') as w:
        check_home(w, 'launcher restart')
        check(power_off(w), 'POWER returns to the charging screen')
        relaunch(w)

    dw.write_whole(gauge, '100 0 4300 wall 1\n')
    with launch('full') as w:
        check(w.up('systems') and target(100), 'the home keeps 100% at full charge')
        check(power_off(w) and dw.until(lambda: 'Fully charged' in w.drawn()) and target(100) and
              'Charging to 100% this time' not in w.drawn(), 'full: keep 100% without a charging hint')
        dw.write_whole(gauge, '79 -250 4080 wall 0\n')
        check(dw.until(lambda: target(80)), 'unplug restores 80%')
        dw.write_whole(gauge, '79 600 4080 wall 1\n')
        check(dw.until(lambda: 'Working out the time to 80%' in w.drawn()) and target(80),
              'the next cable starts at 80%')
        check(w.press('y') and dw.until(lambda: target(100)), 'Y on the next cable')
        relaunch(w)

    with launch('edit') as w:
        check(w.up('systems') and target(100) and menu(w), 'the next cable after POWER')
        check(w.press('right') and dw.until(lambda: 'fit: value: 85%\n' in w.text()) and target(85),
              'an explicit change to 85% takes effect')
        check(w.press('left') and dw.until(lambda: target(80)) and w.step('b', 'systems'), 'set 80% again')
        check(power_off(w) and w.press('y') and dw.until(lambda: target(100)), 'Y before a cold boot')

    flags.rename(tmp / 'old-flags')
    flags.mkdir()
    dw.write_whole(gauge, '81 600 4100 wall 1\n')
    with launch('cold') as w:
        check(w.up('systems') and target(80), 'a cold boot uses the saved 80%')


def app_charge(binary, tmp):
    """Use the real app handoff and --port-played return. Feed gauge the
    disconnect while the launcher is absent, not a sample after it starts."""
    dw = pl.walk
    apps = module('apps_shelf', ROOT / 'tools/apps-shelf-check.py')
    apps.BINARY = binary
    base = tmp / 'charge-app'
    env = apps.card(base, 'apps', ('dice-tray',))
    module('readme_shots', ROOT / 'tools/readme-shots.py').set_settings(
        base, {'chargelimit': '80', 'power.button': 'press'}, True)
    flags = base / 'flags'
    gauge, mark = flags / 'zyperos_fake_charge', flags / 'zyperos_charge_full'
    limit = flags / 'zyperos_fake_charge_limit'
    sock = Path(tempfile.gettempdir()) / f'zyappchg-{os.getpid()}.sock'
    env.update(ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock))
    env.pop('ZYPEROS_HEADLESS', None)
    dw.write_whole(gauge, '81 500 4100 wall 1\n')
    (flags / 'zyperos_charge_boot').touch()
    (flags / 'uevent_seqnum').write_text('40\n')
    (flags / 'sys/rk817-charger').mkdir(parents=True)
    online = flags / 'sys/rk817-charger/online'
    online.write_text('1\n')

    @contextmanager
    def launch(name):
        log = base / (name + '.log')
        with log.open('w') as out:
            p = subprocess.Popen([str(binary), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        try:
            yield dw.Walk(sock, p, log)
        finally:
            if p.poll() is None:
                p.kill()
            p.wait()
            sock.unlink(missing_ok=True)

    def open_app(w):
        req = flags / 'zyperos_app'
        ok = w.to('right', 'Dice Tray', 'games') and w.ends('a') == 0 and req.exists()
        check(ok, 'the launcher exits for Dice Tray')
        if ok:
            req.unlink()
        return ok

    def event(seq, plugged, name='rk817-charger'):
        msg = (f'change@/devices/test\0SUBSYSTEM=power_supply\0POWER_SUPPLY_NAME={name}\0'
               f'POWER_SUPPLY_ONLINE={plugged}\0SEQNUM={seq}\0')
        subprocess.run([ROOT / 'build-native/charging-check', '--cable-event'], cwd=flags,
                       input=msg.encode(), check=True)

    print('Charge Limit while the launcher is away for an app:')
    with launch('start') as w:
        if not (w.up() and dw.until(lambda: 'charging: the charging screen' in w.text()) and
                w.press('y') and dw.until(mark.exists)):
            check(False, 'Y at the charger start')
            return
        dw.ask(sock, 'press power')
        check(dw.until(lambda: 'charging: POWER, starting' in w.text()), 'POWER after Y')
        dw.ask(sock, 'release power')
        if not (w.up('systems') and w.to('right', 'APPS', 'systems') and w.step('a', 'games') and open_app(w)):
            check(False, 'start an app with 100% active')
            return

    for name, want in [('same', 100), ('replug', 80)]:
        if name == 'same':
            event(40, 0)  # queued before Y
            event(41, 0, 'other')
            event(42, 1)
            check(mark.exists() and limit.read_text().strip() == '100', 'same cable keeps 100%')
        else:
            os.link(limit, flags / 'sys/charge_control_end_threshold')
            dw.write_whole(gauge, '81 -250 4100 wall 0\n')
            online.write_text('0\n')
            dw.write_whole(gauge, '81 500 4100 wall 1\n')
            online.write_text('1\n')
            # Both events queued. Even the first sysfs read now sees online.
            event(43, 0)
            event(44, 1)
            check(not mark.exists() and limit.read_text().strip() == '80', '80% before the app exits')
        subprocess.run([binary, '--port-played'], env=dict(env, ZYPEROS_HEADLESS='1'), check=True,
                       capture_output=True)
        # A FIFO preserves the first request even if a later write corrects it.
        limit.unlink()
        os.mkfifo(limit)
        fd = os.open(limit, os.O_RDWR | os.O_NONBLOCK)
        try:
            with launch(name) as w:
                check(w.up('games'), 'return to Apps')
                try:
                    writes = os.read(fd, 256).splitlines()
                except BlockingIOError:
                    writes = []
                check(writes[:1] == [str(want).encode()], f'{name}: first write {want}%')
                if name == 'same':
                    limit.unlink()
                    limit.write_text('100\n')
                    if not open_app(w):
                        return
                else:
                    check(w.step('b', 'systems') and w.leaves('menu') and w.tab('System') and
                          w.to('down', 'Charge Limit', 'System') and 'fit: value: 80%\n' in w.text() and
                          'fit: value: 100%\n' not in w.text(), 'System shows 80% on the next cable')
        finally:
            os.close(fd)


def charge_menus(binary, desk, tmp):
    """Both processes can observe the same unplug. Run portkeys' actual
    --port-menu command and deliver the gauge event on each side of its poll.
    No main launcher runs here to correct a bad threshold after the fact."""
    dw = pl.walk
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    card, flags = tmp / 'menu-limit-card', tmp / 'menu-limit-flags'
    rs.demo_card(card, None, {'artwork': {}})
    module('apps_shelf', ROOT / 'tools/apps-shelf-check.py').app(card, 'dice-tray')
    (flags / 'sys/rk817-charger').mkdir(parents=True)
    online = flags / 'sys/rk817-charger/online'
    mark, gauge = flags / 'zyperos_charge_full', flags / 'zyperos_fake_charge'
    # Capture every write separately, so a second writer cannot mask a
    # wrong first threshold, or redundantly restore the same value.
    outputs = {'menu': flags / 'zyperos_fake_charge_limit', 'gauge': flags / 'sys/charge_control_end_threshold'}
    for path in outputs.values():
        os.mkfifo(path)

    def writes(fds):
        seen = {}
        for source, fd in fds.items():
            try:
                seen[source] = os.read(fd, 256).decode().splitlines()
            except BlockingIOError:
                pass
        return seen

    sock = Path(tempfile.gettempdir()) / f'zychgmenu-{os.getpid()}.sock'
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(tmp / 'menu-limit-ctl'))
    env.pop('ZYPEROS_HEADLESS', None)

    def disconnect(rejected=False):
        msg = b'change@/devices/test\0SUBSYSTEM=power_supply\0POWER_SUPPLY_NAME=rk817-charger\0' \
              b'POWER_SUPPLY_ONLINE=0\0SEQNUM=41\0'
        rc = subprocess.run([ROOT / 'build-native/charging-check', '--cable-event'], cwd=flags, input=msg).returncode
        if rc != int(rejected):
            check(False, f'charger event returned {rc}, expected {int(rejected)}')

    def offline_poll(w):
        # Deliver an offline sample only when the menu opens the gauge. The
        # next desk input poll acknowledges completion of that pass.
        text = '81 -250 4100 wall 0\n'
        pipe = flags / 'next-reading'
        os.mkfifo(pipe)
        os.replace(pipe, gauge)

        def deliver():
            fd = os.open(gauge, os.O_WRONLY | os.O_NONBLOCK)
            try:
                dw.write_whole(gauge, text)
                os.write(fd, text.encode())
            finally:
                os.close(fd)
            return True
        return dw.until(deliver) and w.state().get('ok')

    for saved in (80, 85, 90):
        rs.set_settings(card, {'chargelimit': str(saved)}, True)
        for tag, game in [('APPS', card / 'Apps/dice-tray'), ('PRT', card / 'Roms/Ports/test.sh')]:
            for first, reject in [('menu', False), ('gauge', False), ('menu', True), ('gauge', True)]:
                name = f'{tag}-{saved}-{first}' + ('-rejected' if reject else '')
                log = tmp / (name + '.log')
                (flags / 'zyperos-port-menu-mem').unlink(missing_ok=True)
                online.write_text('1\n')
                dw.write_whole(gauge, '81 600 4100 wall 1\n')
                mark.write_text(f'{saved} 40\n')
                fds = {k: os.open(path, os.O_RDWR | os.O_NONBLOCK) for k, path in outputs.items()}
                with log.open('w') as out:
                    p = subprocess.Popen([str(binary), '--port-menu', tag, str(game), '--device', 'pixel2'],
                                         env=env, stdout=out, stderr=subprocess.STDOUT)
                w = dw.Walk(sock, p, log)
                try:
                    if not (w.up() and dw.until(lambda: w.state().get('focus') == 'Continue')):
                        check(False, f'{name}: menu did not open')
                        return
                    check(mark.exists() and not writes(fds), f'{name}: continuous power keeps Y')
                    online.write_text('0\n')
                    # Refuse the first writer without relying on permissions
                    # (the check also runs as root). Keep its FIFO for later.
                    out = outputs[first]
                    parked = flags / 'parked-output'
                    pending = flags / 'zyperos_charge_full.restore'
                    if reject:
                        out.rename(parked)
                        out.mkdir()
                    if first == 'gauge':
                        disconnect(reject)
                    if not offline_poll(w):
                        check(False, f'{name}: menu did not read the cable')
                        return
                    if first == 'menu':
                        if reject:
                            check(not mark.exists() and pending.exists(), f'{name}: only the restore is pending')
                        disconnect()
                    if reject:
                        out.rmdir()
                        parked.rename(out)
                    online.write_text('1\n')
                    dw.write_whole(gauge, '81 600 4100 wall 1\n')
                    # A duplicate observation cannot apply a second restore.
                    disconnect()
                    got = writes(fds)
                    writer = ('gauge' if first == 'menu' else 'menu') if reject else first
                    check(not mark.exists() and not pending.exists() and got == {writer: [str(saved)]},
                          f'{name}: only {writer} restores {saved}% before the launcher returns ({got})')
                finally:
                    for fd in fds.values():
                        os.close(fd)
                    if p.poll() is None:
                        p.kill()
                    p.wait()
                    sock.unlink(missing_ok=True)


def off_on_a_charger(binary, desk, tmp, button):
    print(f'{button.capitalize()}, a power-off on a charger, POWER held on:')
    name = f'off-{button}'
    flags = tmp / f'{name}-flags'
    flags.mkdir()
    (flags / 'zyperos_fake_charge').write_text('62 1480 4120 wall 1\n')
    screen, start = 'charging: the charging screen', 'charging: POWER, starting'
    L = pl.Launcher(binary, desk, tmp, name, button)

    def frames(n):
        """n frames drawn; each one rests 16 ms, so it is never sooner. Asked
        for one at a time, each within the ceiling: a hundred in one wait took
        longer than that on a busy computer, and the check said that the key
        had started something. A slow one says how far it is, or the runner
        takes its silence for a hang"""
        said = time.monotonic()
        try:
            for k in range(n):
                if not pl.ask(L.sock, 'wait-frames 1', timeout=pl.CEILING).get('ok', False):
                    return False
                if time.monotonic() - said > 20:
                    said = time.monotonic()
                    print(f'  {k + 1} of {n} frames', flush=True)
            return True
        except (OSError, ValueError):
            return False
    try:
        if not pl.home(L):
            return
        L.ask('press power')
        if not L.waited(lambda: L.at(screen) >= 0, 'POWER held: off, to the charging screen'):
            return
        drawn = frames(100)
        check(start not in L.log(),
              'the hold that turned it off starts nothing, a second and a half into the screen')
        if L.gone() or start in L.log():
            return
        ran = drawn and L.waited(lambda: L.held('power'), 'POWER still down')
        check(ran, 'the screen drew for that long, POWER down')
        if not ran:
            return
        L.ask('release power')
        check(L.waited(lambda: not L.held('power'), 'POWER let go') and frames(5) and start not in L.log(),
              'let go: the charging screen stays')
        L.ask('press power')
        check(L.waited(lambda: start in L.log(), 'POWER held anew: the start'), 'POWER held anew starts ZyperOS')
    finally:
        L.end()


def let_go_under_menu(binary, desk, tmp):
    print('Hold, POWER let go under a screen that opened:')
    L = pl.Launcher(binary, desk, tmp, 'menu', 'hold')
    try:
        if not pl.home(L):
            return
        L.ask('power-clock 0')
        L.ask('press power')
        L.key('menu')
        if not L.waited(lambda: PILL in L.log() and L.state().get('screen') not in (None, 'systems'),
                        'POWER down, then MENU: its menu open'):
            return
        L.ask('release power')
        if not L.waited(lambda: L.state() and not L.held('power'), 'POWER let go under the menu'):
            return
        L.ask('power-clock 1')
        # The one or the other: let go in time, or taken for held to its end
        short = L.waited(lambda: SHORT in L.log() or OFF in L.log(), 'the hold over') and SHORT in L.log()
        check(short and OFF not in L.log(), 'let go before its second: the pill goes and nothing turns off')
        check(short and L.hold_off(), 'POWER held after it: the pill, then the power-off')
    finally:
        L.end()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--binary', default=str(pl.BINARY), help='the launcher to walk (build-native/zyperos)')
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print(f'check-power-letgo: {binary} missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-powerletgo-'))
    try:
        charge_menus(binary, desk, tmp)
        app_charge(binary, tmp)
        for walk in (charger_start, charge_choice, let_go_under_menu):
            walk(binary, desk, tmp)
        for button in ('press', 'hold'):
            off_on_a_charger(binary, desk, tmp, button)
    finally:
        if pl.fails:
            print(f'check-power-letgo: the walks\' logs kept in {tmp}')
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    if pl.fails:
        print(f'check-power-letgo: {len(pl.fails)} failed')
        return 1
    print('check-power-letgo: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
