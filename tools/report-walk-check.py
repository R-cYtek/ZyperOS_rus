#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-report-walk: logs that Report a Bug saved on the card go with the next
ones, whichever way those leave the handheld (src/logpack.h, logpack_saved).

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window as the Pixel 2, with a pack of the day before in ZyperOS/logs and a
log of now, over the page's own routes and Report a Bug's own screen:

  - File Transfer's page: "Download Them" and Download logs give the logs of
    now with the saved ones in them, twice over with another log between; the
    page's "sent" takes the card's copy, and one saved since then stays;
  - a saved pack that cannot go in: the logs of now, the file's name says so,
    and "sent" leaves the card's copy;
  - Report a Bug with a way out: the Board (a stand-in on this computer) gets
    both, and the card keeps the saved ones under another name, so the page
    offers them no more.

tools/portal-check.py has the page's own part of it.

    python3 tools/report-walk-check.py          (make check-report-walk, after make native)
"""
import http.client
import importlib.machinery
import importlib.util
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import deskwalk as dw  # noqa: E402
import scratch  # noqa: E402

BINARY = ROOT / 'build-native/zyperos'
THEN = 'zyperos-logs-2026-12-28-2203'
SAVED = {'zyperos.log': 'the crash of the 28th\n', 'kernel.log': 'the kernel at that moment\n'}
LINK = 'https://zyperos.com/board/r?h=pixel2&v=1.1.2&r=K1W\n'
fails = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        fails.append(what)
    return bool(ok)


def module(name, file):
    """tools/`file`, for what it has"""
    loader = importlib.machinery.SourceFileLoader(name, str(ROOT / 'tools' / file))
    m = importlib.util.module_from_spec(importlib.util.spec_from_loader(name, loader))
    loader.exec_module(m)
    return m


class Page:
    """File Transfer's page, past its PIN"""

    def __init__(self, walk, w):
        self.port, self.cookie = None, None
        maybe = walk.pins(w)
        for port in (80, 8080, 8081):
            for pin in maybe:
                try:
                    r, _ = self.ask('POST', '/api/auth', pin, port)
                except (OSError, http.client.HTTPException):
                    break
                if r.status == 200:
                    self.port, self.cookie = port, r.getheader('Set-Cookie').split(';')[0]
                    return

    def ask(self, method, path, body=None, port=None):
        h = http.client.HTTPConnection('127.0.0.1', port or self.port, timeout=dw.CEILING)
        h.request(method, path, body, {'Cookie': self.cookie} if self.cookie else {})
        r = h.getresponse()
        data = r.read()
        h.close()
        return r, data

    def pack(self, portal, path):
        """The file's name and its files, {name: text}"""
        r, data = self.ask('GET', path)
        name = re.search(r'filename="([^"]+)"', r.getheader('Content-Disposition') or '')
        return name.group(1) if name else '', (portal.pack_files(data) if r.status == 200 else None) or {}


def main():
    if not BINARY.is_file():
        print(f'check-report-walk: {BINARY} missing (make native)')
        return 1
    os.environ['COPYFILE_DISABLE'] = '1'     # a Mac's tar: no ._ files beside the logs
    walk = module('hdmi_walk', 'hdmi-walk-check.py')
    portal = module('portal_check', 'portal-check.py')
    desk = module('desk', 'desk')
    rs = module('readme_shots', 'readme-shots.py')
    xfer = module('xferopen', 'xferopen-check.py')
    tmp = Path(scratch.folder('zyperos-report-walk-'))
    card, flags = tmp / 'card', tmp / 'flags'
    flags.mkdir()
    rs.media_card(card)
    desk.card_sounds(card)
    xfer.cable(tmp / 'cable', True, 'configured', True, True)
    board = portal.Board()
    env = dict(desk.card_env(card, None), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(tmp / 'ctl'),
               SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_CABLE=str(tmp / 'cable'), ZYPEROS_BOARD_URL=board.origin + '/board')
    env.pop('ZYPEROS_HEADLESS', None)
    subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=env, check=True, stdout=subprocess.DEVNULL)
    pack, link = card / 'ZyperOS/logs/zyperos-logs.tar.gz', card / 'userdata/report-logs.txt'
    aside = pack.with_name('zyperos-logs-sent.tar.gz')
    log = card / 'userdata/logs/zyperos.log'
    log.parent.mkdir(parents=True, exist_ok=True)

    def save(files):
        portal.saved_pack(pack, THEN, files)
        link.write_text(LINK)

    def both(files, now):
        return files.get('zyperos.log') == now and all(files.get(f'{THEN}/{n}') == t for n, t in SAVED.items())

    def run(name, steps):
        print(name + ':')
        sock = Path(tempfile.gettempdir()) / f'zyrw-{os.getpid()}.sock'
        sock.unlink(missing_ok=True)
        out = tmp / (re.sub(r'\W+', '-', name) + '.log')
        with out.open('w') as f:
            p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=dict(env, ZYPEROS_DESK_SOCK=str(sock)),
                                 stdout=f, stderr=subprocess.STDOUT)
        w = dw.Walk(sock, p, out)
        was = len(fails)
        try:
            if check(w.up('systems'), 'the launcher is up'):
                steps(w)
        finally:
            if p.poll() is None:
                p.kill()
            p.wait()
            sock.unlink(missing_ok=True)
        if len(fails) > was:
            print(w.text()[-2500:])

    def page_gives(w):
        if not check(dw.cable_told(w, most=10) and dw.cable_choose(w) and
                     dw.until(lambda: "xfer: the page's first frame" in w.text()), 'File Transfer is open'):
            return
        page = Page(walk, w)
        if not check(page.cookie, 'past its PIN'):
            return
        check(b'"on":true' in page.ask('GET', '/api/report')[1].replace(b' ', b''), 'the page has the box')
        for now, path in (('the first crash of the 29th\n', '/api/report/pack'),
                          ('the second crash of the 29th\n', '/api/report/pack'),
                          ('the third crash of the 29th\n', '/api/logs')):
            log.write_text(now)
            name, files = page.pack(portal, path)
            check(both(files, now) and f'Saved by Report a Bug before: {THEN}\n' in files.get('about.txt', '') and
                  re.fullmatch(r'zyperos-logs-[\d-]+\.tar\.gz', name),
                  f'{path} after {now.strip()}: {name}, {sorted(files)}, {files.get("zyperos.log")!r}')
        save(dict(SAVED, **{'usb.log': 'a save after the download\n'}))
        page.ask('POST', '/api/report/sent')
        check(pack.exists() and link.exists(), '"sent" leaves one saved after the pack was made')
        page.pack(portal, '/api/report/pack')
        page.ask('POST', '/api/report/sent')
        check(not pack.exists() and not link.exists(), '"sent" takes the one that went')
        check(b'"on":true' not in page.ask('GET', '/api/report')[1].replace(b' ', b''), 'and the box is gone')
        pack.write_bytes(b'\x1f\x8b no pack')
        name, files = page.pack(portal, '/api/report/pack')
        page.ask('POST', '/api/report/sent')
        check(files.get('zyperos.log') == now and name.endswith('-without-saved.tar.gz') and
              'not in this pack, still on the card' in files.get('about.txt', '') and pack.exists(),
              f'one that cannot go in: the logs of now, {name}, and the card keeps it')

    def report_sends(w):
        now = 'the fourth crash of the 29th\n'
        log.write_text(now)
        save(SAVED)
        whole = pack.read_bytes()
        check(walk.to_menu_row(w, 'Help', 'Report a Bug') and w.press('a') and
              dw.until(lambda: 'report: the Board has the logs' in w.text()), 'Report a Bug sent its logs')
        check(both(portal.pack_files(board.got or b'') or {}, now), 'the logs of now and the saved ones')
        check(dw.until(lambda: aside.exists()) and not pack.exists() and not link.exists() and
              aside.read_bytes() == whole, "the card keeps the saved ones as zyperos-logs-sent.tar.gz, and the page's box is gone")

    try:
        save(SAVED)
        run("File Transfer's page", page_gives)
        run('Report a Bug with a way out', report_sends)
    finally:
        board.close()
    if fails:
        print(f'check-report-walk: {len(fails)} failed')
        return 1
    print('ok: the logs of now leave the handheld each way, with what Report a Bug saved in them')
    return 0


if __name__ == '__main__':
    sys.exit(main())
