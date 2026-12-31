#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-mp4-cover-looks: MP4 looks on the card for an album's cover once,
not once a frame while the album's card waits for its picture
(src/mp4_screen.c's cover_file and g_found).

The native album browser requests art asynchronously. This walk uses three
large, differently colored covers and checks the pixels of all three before
measuring the steady state. The launcher's general artwork flag alone cannot
say whether the MP4 thumbnail worker has finished.

The card lookup counter must stay within three reads per album during the
first visit, and must not increase while Right is held across all three.

Every wait is for an event, never a time. build-native/zyperos must be built
(make native)."""
import importlib.machinery
import importlib.util
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

import scratch

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
fails = []

ALBUMS = ('First Light', 'Night Drive', 'Quiet Hours')
COLORS = tuple((40 + 60 * k, 90, 160 - 40 * k) for k in range(len(ALBUMS)))
SIDE = 3000                      # a cover's side: a decode of many frames
EACH = 3                         # the most looks an album may take: for a file MP4 keeps, for its size, and one to spare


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


quit_check = module('mp4quit_check', ROOT / 'tools/mp4quit-check.py')
walk = quit_check.walk
CEILING = walk.CEILING
FOOT = quit_check.FOOT


def big_png(path, side, rgb):
    """A square PNG of one color, large and quick to write"""
    def chunk(kind, body):
        out = struct.pack('>I', len(body)) + kind + body
        return out + struct.pack('>I', zlib.crc32(kind + body) & 0xFFFFFFFF)
    raw = (b'\x00' + bytes(rgb) * side) * side
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', side, side, 8, 2, 0, 0, 0)) +
                     chunk(b'IDAT', zlib.compress(raw, 1)) + chunk(b'IEND', b''))


def run(desk, tmp, card):
    short = Path(tempfile.gettempdir())
    msock = short / f'zymc-m-{os.getpid()}.sock'
    dsock = short / f'zymc-d-{os.getpid()}.sock'
    cdir = short / f'zymc-c-{os.getpid()}'
    cdir.mkdir(mode=0o700, exist_ok=True)
    flags = tmp / 'flags'
    flags.mkdir(exist_ok=True)
    daemon = quit_check.Daemon(str(msock), str(card / 'Music/none.mp3'))
    daemon.state = 'stopped'
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(dsock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(cdir),
               ZYPEROS_MP4_SOCKET=str(msock), ZYPEROS_EQ_FILE=str(tmp / 'eq'))
    env.pop('ZYPEROS_HEADLESS', None)
    logp = tmp / 'launcher.log'

    def log():
        return logp.read_text(errors='replace')

    def drawn(text):
        return text in walk.drawn_lines(log())

    def waited(ok, what):
        if walk.until(ok):
            return True
        check(False, f'{what}, within {CEILING} s')
        keep = [l for l in log().splitlines() if 'fit: drawn: ' in l or l.startswith('mp4')]
        print('    ' + '\n    '.join(keep[-20:]))
        return False

    def shot(tag):
        path = tmp / f'{tag}.png'
        walk.ask(dsock, f'shot {path}')
        return path

    def on_screen(tag):
        """A stable footer in two successive frames"""
        seen = []

        def ok():
            seen.append(quit_check.rows(shot(tag), *FOOT))
            return any(seen[-1]) and len(seen) > 1 and seen[-2] == seen[-1]
        return ok

    with open(logp, 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        w = walk.Walk(dsock, p, logp)

        def looks():
            return int(w.state().get('cover_looks', -1))

        def settled():
            """Every picture asked for is on its card, and no look is on its way: twice the same"""
            a, b = w.state(), w.state()
            return a.get('art') is True and b.get('art') is True and a.get('cover_looks') == b.get('cover_looks')

        def covers_ready():
            # A line through the center of the covers, above the text and
            # below the feature image. Each fixture must fill a real card.
            bpp, pixels = quit_check.png.load(str(shot('covers')), 337)
            line = pixels[336]
            return all(sum(all(abs(line[x + k] - rgb[k]) <= 2 for k in range(3))
                           for x in range(0, len(line), bpp)) >= 70 for rgb in COLORS)

        try:
            ok = (waited(lambda: dsock.exists() or p.poll() is not None, 'the launcher up') and
                  dsock.exists() and waited(lambda: drawn('Open games'), 'the home drawn') and
                  waited(settled, 'the home pictures are ready'))
            if ok:
                before = looks()
                ok = check(before >= 0, 'the launcher counts card reads') and check(walk.to_mp4(dsock), 'open MP4 from Quick Settings')
                ok = ok and waited(lambda: w.at('MP4 / Library'), 'MP4 Home')
            if ok:
                ok = w.step('down', 'MP4 / Library', 'Music') and w.step('a', 'MP4 / Music / Albums', ALBUMS[0])
                check(ok, 'Music opens the album browser directly')
            if ok:
                ok = waited(on_screen('albums'), 'the album controls') and waited(covers_ready, 'all three decoded covers')
            if ok:
                took = looks() - before
                check(0 < took <= EACH * len(ALBUMS),
                      f'{len(ALBUMS)} albums with a cover in their folder: {took} looks on the card until their '
                      f'pictures were in (no more than {EACH} an album)')
                check(not [l for l in log().splitlines() if 'a cover too large to show' in l],
                      'and none of the three was turned away for its size')
                # Move across the covers while all three remain visible.
                at = looks()
                walk.ask(dsock, 'press right')
                ok = (waited(lambda: 'right' in w.state().get('held', []), 'Right held: the launcher has it down') and
                      waited(lambda: w.at('MP4 / Music / Albums', ALBUMS[-1]), 'last album selected') and
                      waited(on_screen('held'), 'the held direction settles') and waited(covers_ready, 'covers stay visible'))
                held = looks() - at
                walk.ask(dsock, 'release right')
                check(ok and held == 0, f'Right held over the album browser: {held} looks on the card')
            check(ok, 'completed the album browser walk')
            if ok:
                # All Songs has three consecutive tracks on each album.
                # Capture the selected record at both boundaries of a held
                # scroll. Compare the sleeve itself, not a generic art flag.
                songs = 'Demo Library / All Songs'
                ok = (w.step('r1', 'MP4 / Music / Artists', 'Demo Library') and
                      w.step('a', 'Artists / Demo Library', 'All Songs') and
                      w.step('a', songs, 'First Light'))
                check(ok, 'open the mixed song list')
            if ok:
                def sleeve():
                    bpp, pixels = quit_check.png.load(str(shot('sleeve')), 211)
                    rgb = pixels[210][136*bpp:136*bpp+3]
                    return next((k for k, color in enumerate(COLORS)
                                 if all(abs(rgb[j] - color[j]) <= 2 for j in range(3))), -1)

                def cursor():
                    return w.state().get('cursor', -1)

                # Visit each first so disk or decoder speed cannot fail
                # the cache test. Use the selected row's own title order.
                for i in range(9):
                    if i:
                        w.press('down')
                    if i % 3 == 0:
                        ok = waited(lambda: cursor() == i and sleeve() == i // 3, f'sleeve at {i}')
                        if not ok:
                            break
                if ok:
                    for key, edges in [('up', (5, 2)), ('down', (3, 6))]:
                        walk.ask(dsock, 'press ' + key)
                        try:
                            for edge in edges:
                                passed = (lambda: cursor() <= edge) if key == 'up' else (lambda: cursor() >= edge)
                                if not waited(passed, f'{key} to album at {edge}'):
                                    break
                                got = sleeve()
                                check(got == edge // 3, f'held {key}, song {edge}: cover {got}, expected {edge // 3}')
                        finally:
                            walk.ask(dsock, 'release ' + key)
                        if key == 'up':
                            for _ in range(3):
                                if cursor() == 0:
                                    break
                                w.press('up')
                            check(cursor() == 0, 'start the downward scroll on the first song')
            walk.ask(dsock, 'quit')
            p.wait(timeout=CEILING)
        except (OSError, subprocess.TimeoutExpired, ValueError) as e:
            check(False, f'the launcher answered its socket ({e})')
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
            daemon.close()
            shutil.rmtree(cdir, ignore_errors=True)
            if dsock.exists():
                dsock.unlink()


def main():
    if not BINARY.is_file():
        print('check-mp4-cover-looks: build-native/zyperos missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-mp4cover-'))
    try:
        card = tmp / 'card'
        rs.media_card(card)
        desk.card_sounds(card)
        quit_check.no_song_popup(card)
        for k, album in enumerate(ALBUMS):
            big_png(card / 'Music/Demo Library' / album / 'cover.png', SIDE, COLORS[k])
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                       stdout=subprocess.DEVNULL)
        run(desk, tmp, card)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-mp4-cover-looks: {len(fails)} failed (the log in {tmp})')
        return 1
    print('check-mp4-cover-looks: an album\'s cover is looked for on the card once, not once a frame while its card waits')
    return 0


if __name__ == '__main__':
    sys.exit(main())
