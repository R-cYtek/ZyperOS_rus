#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-home-select: the home's foot names SELECT, Quick Settings, on every
card (DESIGN.md 11.1).

The sheet opens with nothing on the card too, so the hint stands whatever is
on it: on a card with no music and on one with a song, on Spotlight, Grid and
the empty home. In every language it is whole and clear of the place beside
it ("7 / 23"): bare ground between the two, and none of it past the margin.
No other hint is in the foot, beside it or under it.

Shot by the launcher itself (`--shot`), light and dark. Gallery's foot has A
there and no SELECT.
build-native/zyperos must be built (make native)."""
import os
import shutil
import sqlite3
import subprocess
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / 'build-native/zyperos'
OUT = ROOT / 'build-native/home-select'
STATUS = '10:08 24h wifi=3 bt batt=82'
# The foot's line (DS_FOOT_Y 720), and where its right margin begins
# (HOME_MARGIN, HG_MARGIN)
FOOT = (0, 700, 1024, 742)
EDGE = 1024 - 64
APART = 24          # wider than a word's space or a key's gap to its word, under DS_HINTS_GAP
# Ink is all that is not ground, a key's circle too, which is the faintest of
# it: 13 from the ground in the light theme. Without its circle MENU's three
# dots stand alone, further from their word than APART
INK = 8
MARGIN, KEY = 64, 32   # where MENU's key begins, and a key's width (DS_HINT_GLYPH)
LANGS = ('en', 'zh-Hans', 'es', 'pt-BR', 'fr', 'de', 'ja', 'it', 'vi', 'ko')


def fixture(name, music, games=True):
    base = OUT / name
    if base.exists():
        shutil.rmtree(base)
    for d in ('root', 'Roms', 'userdata', 'shared'):
        (base / d).mkdir(parents=True)
    rows = [l for l in (ROOT / 'config/systems.cfg').read_text().splitlines()
            if l.startswith('sys|') and l.split('|')[4] in ('NES', 'GB', 'SFC')]
    (base / 'root/systems.cfg').write_text('\n'.join(rows) + '\n')
    (base / 'root/system-icons').symlink_to(ROOT / 'design/systems/system-icons', target_is_directory=True)
    for l in rows:
        f = l.split('|')
        folder = base / 'Roms' / f[2]
        folder.mkdir(parents=True, exist_ok=True)
        if games:
            (folder / ('Example.' + f[7].split(',')[0])).touch()
    if music:
        song = base / 'Music/Radiohead/The Bends/01 Planet Telex.mp3'
        song.parent.mkdir(parents=True)
        song.write_bytes(b'\0' * 32)
    env = os.environ | {'ZYPEROS_HEADLESS': '1', 'SDL_VIDEODRIVER': 'dummy',
                        'SDL_RENDER_DRIVER': 'software', 'ZYPEROS_ROOT': str(base / 'root'),
                        'ZYPEROS_CARD': str(base), 'ZYPEROS_ROMS': str(base / 'Roms'),
                        'ZYPEROS_USERDATA': str(base / 'userdata'), 'ZYPEROS_SHARED': str(base / 'shared'),
                        'ZYPEROS_WEB': str(base), 'ZYPEROS_FONT': str(ROOT / 'design/fonts/menu.ttf')}
    (base / 'root/.last').write_text('NES\n')
    return base, env


def shot(base, env, name, layout, theme, lang='en', extra=()):
    file = base / f'{name}.png'
    r = subprocess.run([str(BIN), '--shot', str(file), '--screen', 'systems', '--status', STATUS,
                        '--home', layout, '--theme', theme, '--lang', lang, *extra], env=env, cwd=ROOT,
                       capture_output=True, text=True)
    assert r.returncode == 0, (name, r.stderr[-2000:])
    return Image.open(file).convert('RGB'), r.stderr


def pieces(img):
    """The foot's pieces, left to right, as (from, to): columns with ink in
    them, one piece while no gap reaches APART"""
    line = img.crop(FOOT)
    w, h = line.size
    px = line.load()
    flat = [px[x, y] for x in range(w) for y in range(h)]
    ground = max(set(flat), key=flat.count)
    out = []
    for x in range(w):
        if max(abs(a - b) for y in range(h) for a, b in zip(px[x, y], ground)) < INK:
            continue
        if out and x - out[-1][1] < APART:
            out[-1][1] = x
        else:
            out.append([x, x])
    return out


def keys(img):
    """The foot's keys, left to right, as (from, to), by their circle's color,
    MENU's at the margin: a key that lies on another hint's word is seen too,
    which is no piece of its own"""
    line = img.crop(FOOT)
    w, h = line.size
    px = line.load()
    circle = px[MARGIN + 5, h // 2 - 1]
    out = []
    for x in range(w):
        # A word's soft edge has the color in a dot or two, a key in a column
        if sum(px[x, y] == circle for y in range(h)) < KEY // 4:
            continue
        if out and x - out[-1][1] < KEY // 4:
            out[-1][1] = x
        else:
            out.append([x, x])
    return out


def judge(img, home):
    """What is wrong with SELECT's hint in `img`'s foot, or None"""
    p, k = pieces(img), keys(img)
    # MENU, START, SELECT and the place; the empty home has MENU and SELECT
    want = 3 if home else 2
    if len(k) != want:
        return f'{len(k)} keys in the foot, not {want}: {k}'
    if len(p) != want + home:
        return f'{len(p)} pieces in the foot, not {want + home}: {p}'
    if not EDGE - 6 <= p[-1][1] <= EDGE:
        return f'SELECT ends at {p[-1][1]}, not by the margin at {EDGE}'
    return None


OUT.mkdir(parents=True, exist_ok=True)
fails = []
none, env_none = fixture('none', False)
song, env_song = fixture('song', True)
empty, env_empty = fixture('empty', False, games=False)
blank, env_blank = fixture('blank', False, games=False)
db = sqlite3.connect(blank / 'userdata/zyperos.db')
with db:
    db.execute("CREATE TABLE settings(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL)")
    db.execute("INSERT INTO settings VALUES('home.hidden','MP4')")
db.close()


def look(what, base, env, layout, theme, lang='en', home=True):
    img, said = shot(base, env, f'{layout}-{theme}-{lang}', layout, theme, lang)
    bad = judge(img, home)
    print(f'  {"FAIL" if bad else "ok  "} {what}{": " + bad if bad else ""}')
    if bad:
        fails.append(f'{what}: {bad}')
    return img, said


# A menu replaces the Home legend. B stands on the same baseline as
# Home's first key, outside the panel, with its word to the right.
for theme in ('light', 'dark'):
    menu, said = shot(none, env_none, 'menu-' + theme, 'spotlight', theme, extra=('--menu',))
    k = keys(menu)
    if len(k) != 1 or abs(k[0][0] - MARGIN) > 2 or abs(k[0][1] - MARGIN - KEY) > 3:
        fails.append(f'{theme}: Back is not alone at the left of the menu foot: {k}')
    if 'fit: drawn: Back' not in said:
        fails.append(f'{theme}: no Back caption')

    # The paused picture stays dark in either theme. Check the caption
    # itself, clear of the circle, and the last row above it.
    game, said = shot(none, env_none, 'paused-' + theme, 'spotlight', theme,
                      extra=('--screen', 'games', '--gamemenu', '0'))
    # The renderer can log a clipped seventh row too. Check the ink
    # inside the sixth row, centered at y=631 on a 1024x768 canvas.
    row = game.crop((MARGIN + KEY, 611, EDGE // 2, 651)).convert('L')
    low, high = row.getextrema()
    if 'fit: drawn: Core Settings' not in said or high - low < 100:
        fails.append(f'{theme}: missing sixth game row')
    caption = game.crop((MARGIN + KEY + 8, FOOT[1], MARGIN + 4 * KEY, FOOT[3]))
    low, high = caption.convert('L').getextrema()
    if high - low < 100:
        fails.append(f'{theme}: Back is missing or too dark over a paused game')

for layout in ('spotlight', 'grid'):
    for theme in ('light', 'dark'):
        bare, said = look(f'{layout} {theme}, no music', none, env_none, layout, theme)
        if 'no music, books or videos' not in said:
            fails.append(f'{layout} {theme}: the bare card had music after all')
        full, said = look(f'{layout} {theme}, a song', song, env_song, layout, theme)
        if '1 tracks' not in said:
            fails.append(f'{layout} {theme}: the card with a song had no MP4')
    for lang in LANGS[1:]:
        look(f'{layout} in {lang}', none, env_none, layout, 'light', lang)
for lang in LANGS:
    look(f'the empty home in {lang}', empty, env_empty, 'spotlight', 'light', lang, home=True)
    look(f'transfer only in {lang}', blank, env_blank, 'spotlight', 'light', lang, home=False)

# The judge sees what it is for: the hint gone, one that runs off, and a hint
# too many, in the free room of the foot and on SELECT's own word
gone = shot(none, env_none, 'proof', 'grid', 'light')[0]
ground = gone.getpixel((8, 720))
first = pieces(gone)[-1][0]
cut = gone.copy()
cut.paste(ground, (first - 2, 690, 1024, 750))
far = cut.copy()
far.paste(gone.crop((first, 690, EDGE, 750)), (first + 40, 690))
menu, place = pieces(gone)[0], pieces(gone)[2]
fifth = gone.copy()
fifth.paste(gone.crop((menu[0], 690, menu[1] + 1, 750)),
            ((place[1] + first - (menu[1] - menu[0])) // 2, 690))
under = gone.copy()
under.paste(gone.crop((first, 690, first + KEY, 750)), (EDGE - 3 * KEY, 690))
for name, img in (('no SELECT', cut), ('SELECT past the margin', far),
                  ('a fifth hint in the foot', fifth), ("another hint's key on SELECT's word", under)):
    if not judge(img, True):
        fails.append(f'the check does not see: {name}')
if fails:
    raise SystemExit('check-home-select: ' + '; '.join(fails) + f' (shots in {OUT})')
print('check-home-select: ok')
