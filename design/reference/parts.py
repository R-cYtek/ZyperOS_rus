# SPDX-License-Identifier: GPL-3.0-only
"""Index standalone animation artwork and write a portable asset pack."""
from base64 import b64encode
import json
import os
from pathlib import Path
import subprocess
from zipfile import ZIP_DEFLATED, ZipFile

from PIL import Image, ImageColor

HERE = Path(__file__).resolve().parent


def faces(root, out):
    path = 'installer/ui/zyper/intro-data.js'
    data = json.loads((root / path).read_text().split('const ZYPER_INTRO = ')[1].rstrip(';\n'))
    target = out / 'parts/faces'
    target.mkdir(exist_ok=True, parents=True)
    palette = {str(k): ImageColor.getcolor(color, 'RGBA') for k, color in enumerate(data['rgb'])}
    palette['.'] = (0, 0, 0, 0)
    names = {'sleep2': 'Deep sleep', 'up1': 'Jump start', 'up2': 'Rise', 'top': 'Peak',
             'down': 'Descent', 'mid': 'Center', 'leftp': 'Look left and pant'}
    for pose, (_, _, rows) in data['poses'].items():
        image = Image.new('RGBA', (len(rows[0]), len(rows)))
        image.putdata([palette[c] for row in rows for c in row])
        src = f'parts/faces/{pose}.png'
        image.save(out / src)
        yield dict(name=names.get(pose, pose.title()), src=src, group='Expressions', path=path,
                   programs=['sunrise'], width=image.width, height=image.height)


def collect(root, out):
    # All renderers run against the local stand-ins. No Tauri backend is present.
    env = os.environ.copy()
    env.setdefault('NODE_PATH', str(root / 'build-native/design-tools/node_modules'))
    chrome = Path('/Applications/Google Chrome.app/Contents/MacOS/Google Chrome')
    if chrome.exists():
        env.setdefault('CHROME', str(chrome))
    for script in ('posters', 'machines', 'play-parts', 'visit-parts', 'body-parts'):
        subprocess.run([env.get('NODE', 'node'), HERE / (script + '.cjs'), out], check=True, env=env)
    return read(root, out)


def read(root, out):
    records = []
    for name in ('machines', 'play', 'visits', 'body'):
        records.extend(json.loads((out / f'parts/{name}.json').read_text()))
    records.extend(faces(root, out))
    return [dict(a, part=True) for a in records]


def archive(root, out, assets, registry):
    """Pack each sprite once with its group, dimensions, origin and program links."""
    records = [a for a in assets if a.get('part')]
    vectors = ["library/" + registry[a["id"]]["files"]["svg"] for a in records
               if not a["src"].endswith(".svg")]
    (out / 'parts').mkdir(exist_ok=True)
    index = out / 'parts/index.json'
    index.write_text(json.dumps(records, ensure_ascii=False, indent=2) + '\n')
    with ZipFile(out / 'animation-art.zip', 'w', compression=ZIP_DEFLATED) as bundle:
        bundle.write(index, 'parts/index.json')
        for item in records:
            bundle.write(out / item['src'], item['src'])
        for rel in vectors:
            bundle.write(out / rel, rel)
        for file in ('LICENSE', 'NOTICE', 'TRADEMARK.md'):
            bundle.write(root / file, file)
    # Browsers can ignore the download attribute between file: URLs. Only
    # the offline viewer needs the same bytes as in-page download links.
    files = {}
    for rel in ['animation-art.zip', *(a['src'] for a in records), *vectors]:
        mime = {'.svg': 'image/svg+xml', '.zip': 'application/zip', '.png': 'image/png'}[Path(rel).suffix]
        files[rel] = f'data:{mime};base64,' + b64encode((out / rel).read_bytes()).decode()
    (out / 'offline.js').write_text('window.localDownloads = ' + json.dumps(files) + ';\n')
    print(f'{len(records)} individual animation assets')
