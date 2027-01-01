# SPDX-License-Identifier: GPL-3.0-only
"""One ID and one public shape for every entry in the design library."""
import json
import re
import shutil
import sys
import tempfile
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

from PIL import Image, ImageColor

from . import glyph_vectors, pixel_vectors


# These are photographs, full-color renders or text-heavy screen captures.
# Their original image is more useful than a collection of pixel outlines.
RASTER = {'board-card.png', 'zyper-photo.png', 'room.png', 'lineup.png', 'singles.png'}


def identifier(item):
    src = item.get('src', item.get('atlas'))
    if src in ('assets/site/pixel/icons/sd.png', 'assets/installer/icons/sdcard.png'):
        return 'media/microsd'
    if item.get('atlas'):
        return 'systems/' + item['key'].lower()
    base = str(Path(src).with_suffix('')).removeprefix('assets/').removeprefix('design/')
    # An angle is signed. Keep the distinction after normalizing punctuation.
    return re.sub(r'[^a-z0-9/_-]+', '-', base.lower().replace('+', '-plus-')).strip('-')


def brand(item, tool):
    """Use original letter strokes and cell geometry at the exact PNG layout."""
    w, h = item['width'], item['height']
    name = Path(item['path']).stem
    if name == 'wordmark':
        z = tool.Z
        k = h / (z.CAPH + 45 + 2*z.STROKE)
        content = tool.svg_word(z.STROKE*k, (z.CAPH + z.STROKE)*k, k)
    elif name.startswith('lockup'):
        n = tool.README_CPX
        f, box, (x, y), (wx, base, k), (width, _) = tool.lockup_layout(tool.README_N, n)
        dx = (w - round(width)) // 2
        content = tool.svg_cells(f, box, x+dx, y, n) + tool.svg_word(wx+dx, base, k, name == 'lockup')
    else:
        assert name == 'zyper'
        f = tool.frame(tool.HEAD_N)
        box = tool.union([f])
        k = w // max(box[2:])
        content = tool.svg_cells(f, box, (w-box[2]*k)//2, (h-box[3]*k)//2, k)
    return tool.svg_doc((0, 0, w, h), content, 'ZyperOS', cells=False)


def export(root, page, data):
    """Create a portable manifest, named files and self-contained per-asset metadata."""
    sys.path.insert(0, str(root / 'design/tools'))
    import genzyper
    out = page / 'library'
    index = {}

    def register(key, name, group, kind, source, w=None, h=None, programs=()):
        if key in index:
            raise ValueError('Two assets use ' + key)
        item = dict(id=key, name=name, group=group, kind=kind, source=source,
                    width=w, height=h, files={}, programs=sorted(programs))
        index[key] = item
        (out / key).mkdir(parents=True, exist_ok=True)
        return item

    def put(record, variant, file=None, suffix=None):
        ext = suffix or variant
        name = ('asset' if variant == ext else variant) + '.' + ext
        rel = record['id'] + '/' + name
        if file:
            shutil.copyfile(file, out / rel)
        record['files'][variant] = rel
        return out / rel

    def picture(a, glyphs):
        key = identifier(a)
        a['id'] = key
        original = root / a['path']
        if key == 'media/microsd':
            source = 'design/library/sources/media/microsd.json'
            spec = json.loads((root / source).read_text())
            card = Image.new('RGBA', (spec['width'], spec['height']))
            card.putdata([ImageColor.getcolor(spec['palette'][c], 'RGBA') if c!='.' else (0,0,0,0)
                          for row in spec['rows'] for c in row])
            with Image.open(original) as existing:
                if card.resize(existing.size, Image.Resampling.NEAREST).tobytes() != existing.convert('RGBA').tobytes():
                    raise ValueError(f'{original}: microSD pixels differ from the source')
            if key not in index:
                r = register(key, 'microSD card', 'Media', 'pixel', source, *card.size)
                put(r, 'cells', root / source, 'json')
                card.save(put(r,'png'))
                card.save(put(r,'webp'), lossless=True)
                pixel_vectors.write(card, put(r,'svg'))
            return

        if a.get('atlas'):
            r = register(key, a['name'], a['group'], 'sheet', a['path'], a['width'], a['height'])
            put(r, 'atlas', original, 'png')
            r['timeline'] = {k: a[k] for k in ('tiles','cols','times')}
            with Image.open(original) as sheet:
                col, row = a['tiles'][0] % a['cols'], a['tiles'][0] // a['cols']
                w,h = a['width'],a['height']
                tile = sheet.crop((col*w,row*h,(col+1)*w,(row+1)*h))
                tile.save(put(r, 'png'))
                pixel_vectors.write(tile, put(r, 'svg'))
            return

        image = page / a['src']
        ext = image.suffix[1:]
        raster = a['group']=='Tour' or ext in ('webp','jpg') or original.name in RASTER or original.name.startswith('home-')
        kind = ('raster' if raster else 'vector' if ext == 'svg' or a['group'] in ('Launcher glyphs','Brand')
                else 'pixel')
        r = register(key, a['name'], a['group'], kind, a['path'], a['width'], a['height'], a.get('programs',()))
        if a.get('mask'):
            r['mask'] = True
        # The gallery downscales the music captures. The portable library keeps originals.
        if a['group'] == 'Now Playing':
            put(r, 'png', original)
        else:
            put(r, ext, image)
        if a.get('drawing'):
            put(r, 'txt', original)
        if a['group'] == 'Handhelds':
            put(r, 'glb', root / a['model'])
        if ext == 'svg' or raster:
            return
        if a['group'] == 'Launcher glyphs':
            put(r, 'svg', glyphs / (image.stem + '.svg'))
        elif a['group'] == 'Brand':
            put(r,'svg').write_text(brand(a, genzyper))
        else:
            with Image.open(image) as im:
                pixel_vectors.write(im, put(r, 'svg'))

    with tempfile.TemporaryDirectory() as tmp:
        glyph_vectors.build(root, Path(tmp))
        for item in data['assets'] + [a for a in data['animations'] if a['group'] in ('Systems', 'Folders')]:
            picture(item, Path(tmp)/'vectors/launcher')

    for voice in data['sounds']:
        path = 'design/sounds/' + voice
        r = register('sounds/'+voice[:-4], Path(voice).stem, 'Sounds', 'audio', path)
        put(r, 'wav', root/path)
    for source in sorted((root/'design/fonts').rglob('*')):
        if source.suffix in ('.ttf','.otf','.woff2'):
            r = register('fonts/'+source.stem, source.stem, 'Fonts','font', source.relative_to(root).as_posix())
            put(r, source.suffix[1:], source)
    for device in data['devices']:
        for pose, img in device['drawings'].items():
            key = f"drawings/{device['id']}/{pose}"
            source = ('src/device/deskface.c' if pose == 'desk' else 'src/tourdevice.c')
            with Image.open(page/img) as im:
                r = register(key, device['name']+' '+pose,'Drawings','render',source,*im.size)
            put(r, 'png', page/img)
    for r in index.values():
        (out / r['id'] / 'asset.json').write_text(json.dumps(r, indent=2, ensure_ascii=False)+'\n')
    manifest = dict(version=1, assets=index)
    (out/'manifest.json').write_text(json.dumps(manifest, indent=2, ensure_ascii=False)+'\n')
    # UI clients can open the same metadata from disk without fetching JSON.
    (page/'registry.js').write_text('window.assetIndex = '+json.dumps(index,ensure_ascii=False)+';\n')
    licenses = [root/'LICENSE', root/'NOTICE', root/'TRADEMARK.md', root/'THIRD-PARTY-LICENSES.md',
                *sorted((root/'design/fonts').glob('OFL*.txt'))]
    with ZipFile(page/'asset-library.zip', 'w', compression=ZIP_DEFLATED) as bundle:
        bundle.write(out/'manifest.json','manifest.json')
        for r in index.values():
            for rel in [r['id']+'/asset.json', *r['files'].values()]:
                bundle.write(out/rel, rel)
        for file in licenses:
            bundle.write(file, file.name)
    print(f'{len(index)} library IDs, {sum("svg" in a["files"] for a in index.values())} SVG variants')
    return index
