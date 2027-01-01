#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build the design system at the existing English developer docs address."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import re
import runpy
import math
import shutil
import subprocess
import sys
from pathlib import Path

import controls
import handhelds
import screens
import parts
import catalog
import installer
import motion

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / 'mk'))
import docs  # noqa: E402
sys.path.insert(0, str(ROOT))
from design.library import export as library_export  # noqa: E402


from docsite.rules import chapters, notes  # noqa: E402


def clock(out):
    files = ['clockplace', 'clockzyper', 'clockfriend', 'zyperbody', 'zyperhead']
    subprocess.run(['emcc', '-Isrc', HERE / 'clock.c', *['src/' + f + '.c' for f in files],
                    '-O2', '-sSINGLE_FILE', '-sMODULARIZE', '-sEXPORT_NAME=ZyperClock',
                    '-sENVIRONMENT=web', '-sEXPORTED_RUNTIME_METHODS=HEAPU8',
                    '-o', out / 'clock.js'], check=True, cwd=ROOT)
    path = 'design/pixel/clock-scenes.txt'
    items = []
    for line in (ROOT / path).read_text().splitlines():
        if not line or line.startswith('#'):
            continue
        if line.startswith('@'):
            if line.startswith('@busy'):
                ms = int(line.split()[1])
            continue
        key, duration, when, place, sky, season, day, text = line.split(maxsplit=7)
        items.append(dict(name=key.capitalize(), group='Clock', kind='clock', width=160, height=120,
                          path=path, frames=round(float(duration) * 1000 / ms), ms=ms, egg=len(items),
                          night=when == 'night' or key == 'friendnight', place=place, season=season,
                          day=day, description=text))
    # Real weather spells in the launcher's deterministic 2026 calendar.
    # For rare events force just the sky flag, leaving the renderer intact.
    samples = [
        ('Clouds', 4, 1, 14), ('Rain', 4, 2, 12), ('Rainbow', 4, 2, 16),
        ('Storm', 6, 2, 14), ('Snow', 1, 1, 14), ('Fog', 9, 5, 6),
        ('Aurora', 1, 17, 21, 1), ('Comet', 6, 8, 22, 2),
        ('Red moon', 6, 27, 20, 4), ('Golden coat', 6, 8, 12, 8),
        ('Balloon', 6, 8, 10, 16), ('Meteors', 8, 12, 22, 32),
        ('Christmas', 12, 25, 10), ('New Year', 1, 1, 0),
        ('Birthday', 11, 5, 12), ('Dog Day', 8, 26, 12),
        ('Festa Junina', 6, 24, 20), ('Maringá Day', 5, 10, 20),
    ]
    for name, month, date, hour, *sky in samples:
        south = name in ('Festa Junina', 'Maringá Day')
        items.append(dict(name=name, group='Clock skies and dates', kind='clock',
                          width=160, height=120, path='src/clockmore.c',
                          frames=120, ms=100, egg=-1, calendar=[month, date, hour],
                          event=sky[0] if sky else 0, place='maringa' if south else 'valley',
                          description='A 12-second sample. ' + ('The preview selects this rare event.' if sky else
                                      'The clock uses the date and time in the launcher calendar.')))
    return items


def localized_screens(out, devices):
    # Profiles and languages each get independent scratch cards. One distinct
    # sample per language is enough for every page that uses that same screen.
    def capture(lang):
        dest = out / 'captures' / lang['dir']
        screens.examples(ROOT, dest, lang['code'])
        profiles = {d['id']: {} for d in devices}
        handhelds.captures(ROOT, dest, profiles, lang['code'])
        print(f"Captured {lang['code']} screens", flush=True)

    with ThreadPoolExecutor(max_workers=5) as pool:
        list(pool.map(capture, (l for l in docs.i18n.site().LANGS if l['dir'])))


def build(out):
    out.mkdir(parents=True, exist_ok=True)
    for name in ('reference.css', 'reference.js', 'player.js', 'installer.js', 'motion.js', 'handhelds.js', 'handhelds.css',
                 'components.js', 'components.css'):
        shutil.copyfile(HERE / name, out / name)
    shutil.copyfile(ROOT / 'design/mock/tokens.js', out / 'tokens.js')
    for name in ('lexend-v26-latin.woff2', 'lexend-v26-latin-ext.woff2'):
        shutil.copyfile(ROOT / 'design/fonts/web' / name, out / name)
    for name in ('lockup.png', 'lockup-light.png'):
        shutil.copyfile(ROOT / 'design/export/web' / name.replace('.', '@2x.'), out / name)
    shutil.copyfile(ROOT / 'design/illustrations/zyper-side/fly.png', out / 'fly.png')
    shutil.copyfile(ROOT / 'design/brand/icon.svg', out / 'icon.svg')
    shutil.copytree(ROOT / 'design/sounds', out / 'sounds', dirs_exist_ok=True)
    sounds = sorted(str(p.relative_to(ROOT / 'design/sounds')) for p in (ROOT / 'design/sounds').glob('*/*.wav'))
    theme = (ROOT / 'installer/ui/style.css').read_text().split('/* generated:installer */')[1].split('/* /generated:installer */')[0]
    tokens = dict(re.findall(r'--([\w-]+): ([^;]+);', theme))
    guide = docs.Page(dict(file='docs/system/design.md', kind='reference'), {}, {})
    assets = catalog.assets(ROOT, out)
    animations = installer.animations(ROOT, out)
    assets = parts.collect(ROOT, out) + assets
    pipeline = docs.Page(dict(file="design/library/README.md", kind="home"), {}, {})
    content = dict(sections=json.loads((HERE / 'sections.json').read_text()),
                   pipeline=pipeline.body, components=screens.examples(ROOT, out), devices=handhelds.build(ROOT, out),
                   rules=chapters(), notes=notes(), desktop=tokens, sounds=sounds,
                   guide=f'<p>{guide.lead}</p>{guide.body}', assets=assets,
                   animations=animations + motion.animations(ROOT, out) + clock(out))
    # Use the exact same cells and timing as Player 2, with one full cycle
    # of breathing and floating letters after the settling motion.
    shutil.copyfile(ROOT/'design/pixel/sleep.js', out/'sleep.js')
    rig = runpy.run_path(str(ROOT/'design/tools/genpad.py'))
    content['nap'] = rig['sleep_data']()
    times = json.loads((out/'tokens.js').read_text().split(' = ',1)[1].rstrip(';\n'))['motion']
    intro = times['move']['ms'] + times['zyper-doze']['ms']
    cycle = math.lcm(times['zyper-sleep']['ms'], times['zyper-z']['ms'])
    intro += 900  # Let the three letters finish fading in before looping.
    ms = math.gcd(20, intro, cycle)
    content['animations'].append(dict(kind='nap', name='Doze off', group='Zyper', width=72,
                                     height=48, frames=(intro+cycle)//ms, ms=ms, loopFrom=intro,
                                     path='design/pixel/sleep.js'))
    controls.catalogue(ROOT, content)
    localized_screens(out, content["devices"])
    index = library_export.export(ROOT, out, content)
    parts.archive(ROOT, out, assets, index)
    (out / 'library.js').write_text('window.library = ' + json.dumps(content, ensure_ascii=False) + ';\n')
    template = (HERE / 'index.html').read_text()
    (out / 'index.html').write_text(template.replace('<!--GUIDE-->', content['guide']))
    print(out / 'index.html')


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--out', type=Path, default=ROOT / 'build-native/design-review',
                    help='Static site root')
    build(ap.parse_args().out.resolve() / 'docs/system/design')
