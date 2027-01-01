# SPDX-License-Identifier: GPL-3.0-only
"""Reproducible inputs for Pages. Only the offline export step needs Pillow."""
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import shutil
import sys
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[2]
MEDIA = ROOT / 'site/docs-art'
CHUNK = 16 * 1024 * 1024


def put(bundle, key, data):
    # No local timestamps, permissions or paths in the archive.
    info = ZipInfo(key)
    info.compress_type = ZIP_DEFLATED
    bundle.writestr(info, data)


def screenshots(files):
    from PIL import Image
    for path in files:
        encoded = BytesIO()
        with Image.open(path) as image:
            image.save(encoded, 'WEBP', lossless=True, method=3)
        yield path.with_suffix('.webp'), encoded.getvalue()


def freeze(source, dest):
    """Prepare the native-only media once. Reuse models and fonts from Git."""
    dest.mkdir(exist_ok=True, parents=True)
    known = {}
    for directory in ('design/handhelds/models','design/fonts','design/sounds'):
        for path in sorted((ROOT/directory).rglob('*')):
            if path.is_file():
                known[sha256(path.read_bytes()).digest()] = path.relative_to(ROOT).as_posix()
    copies = {}
    groups = {}
    locales = {}
    for path in sorted(source.rglob('*')):
        if not path.is_file():
            continue
        key = path.relative_to(source).as_posix()
        if key in ('index.html','offline.js','asset-library.zip','sleep.js','tokens.js') or (ROOT/'design/reference'/key).is_file():
            continue
        if key.endswith(('.glb.js','.png.js')):
            continue
        if key.startswith(('screens/','captures/')) or (key.startswith('handhelds/') and key.count('/')==2
                                                       and not key.startswith('handhelds/glyphs/')):
            locale = key.split('/')[1] if key.startswith('captures/') else 'en'
            assert path.suffix=='.png', key
            locales.setdefault(locale,[]).append(path)
            continue
        digest = sha256(path.read_bytes()).digest()
        if digest in known:
            copies[key] = known[digest]
        else:
            name = key.partition('/')[0] if '/' in key else 'reference'
            groups.setdefault(name,[]).append(path)

    def render(locale):
        with ZipFile(dest/f'panels-{locale}.zip','w') as bundle:
            for path, pixels in screenshots(locales[locale]):
                put(bundle,path.relative_to(source).as_posix(),pixels)
        print(locale, len(locales[locale]), flush=True)

    with ThreadPoolExecutor(max_workers=5) as pool:
        list(pool.map(render, sorted(locales)))
    for name, files in groups.items():
        with ZipFile(dest/f'{name}.zip','w') as bundle:
            for path in files:
                put(bundle,path.relative_to(source).as_posix(),path.read_bytes())
    (dest/'sources.json').write_text(json.dumps(copies,indent=1,sort_keys=True)+'\n')
    present = {f'{k}.zip' for k in groups} | {f'panels-{l}.zip' for l in locales}
    for archive in dest.glob('*.zip'):
        if archive.name not in present:
            archive.unlink()


def chunks(folder):
    """Keep the single library download under the host's per-file limit."""
    library = folder/'library'
    with BytesIO() as stream:
        with ZipFile(stream,'w') as bundle:
            for file in sorted(library.rglob('*')):
                if file.is_file():
                    put(bundle, file.relative_to(library).as_posix(), file.read_bytes())
            for file in [ROOT/'LICENSE', ROOT/'NOTICE', ROOT/'TRADEMARK.md', ROOT/'THIRD-PARTY-LICENSES.md',
                         *sorted((ROOT/'design/fonts').glob('OFL*.txt'))]:
                put(bundle,file.name,file.read_bytes())
        stream.seek(0)
        parts = []
        while data := stream.read(CHUNK):
            name = 'library-'+sha256(data).hexdigest()[:20]+'.bin'
            (folder/name).write_bytes(data)
            parts.append(name)
    (folder/'download.json').write_text(json.dumps(parts))


def install(folder):
    """Python standard library only. Never load preview fixtures as articles."""
    folder.mkdir(parents=True, exist_ok=True)
    for archive in sorted(MEDIA.glob('*.zip')):
        with ZipFile(archive) as bundle:
            for item in bundle.infolist():
                if item.filename.startswith('/') or '..' in Path(item.filename).parts:
                    raise ValueError(item.filename)
                bundle.extract(item,folder)
    for key, source in json.loads((MEDIA/'sources.json').read_text()).items():
        if not (ROOT/source).resolve().is_relative_to(ROOT) or not (folder/key).resolve().is_relative_to(folder):
            raise ValueError(key)
        (folder/key).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT/source, folder/key)
    shutil.copyfile(ROOT/'design/mock/tokens.js',folder/'tokens.js')
    shutil.copyfile(ROOT/'design/pixel/sleep.js',folder/'sleep.js')
    chunks(folder)


if __name__ == '__main__':
    freeze(Path(sys.argv[1]),MEDIA)
