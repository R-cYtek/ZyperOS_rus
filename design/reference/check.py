#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Check the static design docs against their owning files after a build."""
import json
import re
import sys
from zipfile import ZipFile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'build-native/design-review/docs/system/design'


def check(out):
    data = json.loads((out / 'library.js').read_text().split(' = ', 1)[1].rstrip(';\n'))
    tokens = json.loads((out / 'tokens.js').read_text().split(' = ', 1)[1].rstrip(';\n'))
    headers = '\n'.join((ROOT / f).read_text() for f in ('src/design.h', 'src/ds/layout.h'))
    for kind, prefix in [('space', ''), ('shape', ''), ('layout', ''), ('type', 'TYPE_'), ('motion', 'MS_')]:
        for key, val in tokens[kind].items():
            name = 'DS_' + prefix + key.replace('-', '_').upper()
            number = val['ms'] if kind == 'motion' else val['px'] if kind == 'type' else val
            assert re.search(rf'^#define {name}\s+{number}$', headers, re.M), name
    html = (out / 'index.html').read_text()
    for path in re.findall(r'(?:src|href)="([^"#]+)"', html):
        if '://' not in path:
            assert (out / path).is_file(), path
    for item in data['assets'] + data['animations']:
        for key in ('path', 'model'):
            if key in item:
                assert (ROOT / item[key]).is_file(), item[key]
        for key in ('src', 'atlas', 'bar', 'overlay'):
            if key in item:
                assert (out / item[key]).is_file(), item[key]
    for item in data['animations']:
        n = item['frames']
        assert n > 0 and item['ms'] > 0, item['name']
        for key in ('tiles', 'times', 'cells'):
            if key in item:
                assert len(item[key]) == n, item['name']
        assert all(t > 0 for t in item.get('times', [])), item['name']
    for path in data['sounds']:
        assert (out / 'sounds' / path).read_bytes() == (ROOT / 'design/sounds' / path).read_bytes()
    drawings = {str(p.relative_to(ROOT)) for p in (ROOT / 'design/pixel').glob('*/*.txt') if p.name != 'palette.txt'}
    missing = drawings - {a['path'] for a in data['assets']}
    assert not missing, missing
    clock = [i['egg'] for i in data['animations'] if i['group'] == 'Clock']
    count = int(re.search(r'CLOCKSCENE_EGGS\s+(\d+)', (ROOT / 'src/clockrules.h').read_text())[1])
    assert clock == list(range(count)), clock
    for shot in data['components']:
        assert (ROOT / shot['path']).is_file()
        assert (out / shot['light']).read_bytes() != (out / shot['dark']).read_bytes()
        assert any(rule['title'].startswith(shot['section'] + " ") for rule in data['rules']), shot
    assert {item['model'] for item in data['devices']} == {
        path.relative_to(ROOT).as_posix() for path in (ROOT/'design/handhelds/models').glob('*.glb')}
    assert len({c['key'] for c in data['controls']}) == len(data['controls']) > 0
    assert {a['group'] for a in data['assets'] if '/pixel/zyper/' in a['path']} == {'Zyper frames'}
    assert {a['group'] for a in data['assets'] if '/pixel/pad/' in a['path']} == {'Player 2'}
    assert all(a['name'].startswith('Fetch ') for a in data['assets'] if '/tour/album/' in a['path'])
    assert any(a['kind']=='nap' and a['loopFrom']>0 for a in data['animations'])
    for number, device in enumerate(data['devices']):
        assert device['drawing']['index'] == number and device['drawing']['controls']
        assert not device.get('example'), device['id']
        keys = {g['id']:g for g in device['glyphs']}
        assert 'MENU' in keys and 'L1' in keys
        assert {g['code'] for g in keys.values()} == {c['code'] for c in device['drawing']['controls']}
        for glyph in keys.values():
            for ink in ('light','dark','focus'):
                assert (out/glyph[ink]).is_file(), (device['id'],glyph['id'],ink)
        assert {'front-light', 'front-dark', 'shoulder-light', 'shoulder-dark'} <= device['drawings'].keys()
        for part in ('step-', 'controls-tab-'):
            assert any(Path(p).name.startswith(part) for p in device['shots']) == ('example' not in device), device['id']
        assert (out / 'handhelds' / (device['id'] + '.glb.js')).is_file()
        for image in [*device['drawings'].values(), *device['shots'], device['poster'], device['thumb']]:
            assert (out / image).is_file(), image
    source = (out / 'installer/data.js').read_text()
    programs = json.loads(re.search(r'"theater":(\{.*\})\} \};', source)[1])
    keys = {key for items in programs.values() for key, title in items}
    assert {'mech', 'backhoe', 'extra/wagon'} <= keys
    assert {key.replace('/', '-') for key in keys} == {p.stem for p in (out/'posters').glob('*.webp')}
    keys.update('pose/' + item['pose'] for item in data['animations'] if item.get('pose'))
    keys.update('scene/' + item['scene'] for item in data['animations'] if item.get('scene'))
    keys.add('sunrise')
    records = [item for item in data['assets'] if item.get('part')]
    for item in records:
        assert set(item['programs']) <= keys, item
    with ZipFile(out / 'animation-art.zip') as bundle:
        assert bundle.testzip() is None
        assert json.loads(bundle.read('parts/index.json')) == records
        assert {item['src'] for item in records} <= set(bundle.namelist())
    assert len({a['src'] for a in data['assets']}) == len(data['assets'])
    sys.path.insert(0, str(ROOT))
    from design.library import AssetLibrary
    from xml.etree import ElementTree as ET
    registry = AssetLibrary(out / 'library')
    for key, item in registry.assets.items():
        assert key == item['id'] and (ROOT / item['source']).is_file(), key
        assert item == json.loads((out / 'library' / key / 'asset.json').read_text()), key
        for variant in item['files']:
            path = registry.file(key, variant)
            assert path.is_file() and path.stat().st_size > 0, path
            if variant == 'svg':
                doc = ET.parse(path)
                assert not doc.findall('.//{*}image'), key
    for variant in ('cells', 'png', 'svg', 'webp'):
        assert registry.file('media/microsd', variant).is_file()
    assert all(item['id'] in registry.assets for item in data['assets'])
    languages = json.loads((ROOT / 'site/i18n/languages.json').read_text())['languages']
    for lang in languages:
        if not lang['dir']:
            continue
        base = out / 'captures' / lang['dir']
        for screen in data['components']:
            for mode in ('light','dark'):
                path = base / screen[mode]
                assert path.is_file() and path.stat().st_size, path
        for device in data['devices']:
            for shot in device['shots']:
                assert (base / shot).is_file(), base / shot
    assert (out / 'handhelds/drawing.js').is_file()
    with ZipFile(out / 'asset-library.zip') as full:
        assert full.testzip() is None
    print(f"Design reference passed. {len(data['rules'])} rule sections, "
          f"{len(data['assets'])} assets plus system art, {len(data['sounds'])} sounds.")


if __name__ == '__main__':
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else OUT)
