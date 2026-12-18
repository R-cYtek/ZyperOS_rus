#!/usr/bin/env python3
"""The r/SBCGaming video's takes of Sync's screens (src/r112), on the Smart
Pro and on the Brick, the two sides of one pairing.

These screens need the stand-ins tools/i18n-shots.py already sets up for
them (Sync's devices), so each picture is that tool's own shot of the
screen, by its name. The pictures are held one after another into a take, as
takes.py's shots are: video/public/footage/NAME.mp4 and NAME.json (its
length, and its cuts, where a press is seen).

    make native
    python3 video/footage/r112-shots.py [TAKE ...]

ZYPEROS_SHOT_SYNC_PEER (src/syncd.c) names the other handheld in Sync's
pages, so the Brick's side of a pairing names the Smart Pro.
"""
import importlib.util
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'video/public/footage'
FPS = 60

spec = importlib.util.spec_from_file_location('i18nshots', ROOT / 'tools/i18n-shots.py')
M = importlib.util.module_from_spec(spec)
sys.modules['i18nshots'] = M
spec.loader.exec_module(M)


# TAKE: (device, [(shot, ms), ...], env)
TAKES = {
    # Sync on the Smart Pro: its page, Add a Handheld finding the Brick, the
    # six digits both show, paired, then Up to date
    'sp-sync': ('smartpro', [('sync-page', 900), ('sync-handheld-list', 900), ('sync-handheld-code', 2000),
                             ('sync-handheld-paired', 1400), ('sync-page-up-to-date', 2200)], {}),
    # ...and the same pairing on the Brick: its page, the Smart Pro asking,
    # the same six digits, paired, its Devices
    'brick-sync': ('brick', [('sync-page', 1800), ('sync-incoming', 2000), ('sync-handheld-paired', 1400),
                             ('sync-devices-up-to-date', 2200)], {'ZYPEROS_SHOT_SYNC_PEER': 'Smart Pro 7F2A'}),
}


def shoot(device, names, env, keep):
    old = {k: os.environ.get(k) for k in env}
    os.environ.update(env)
    try:
        shots = M.shot_list(names)
        missing = [n for n in names if n not in shots]
        if missing:
            sys.exit(f'no shot called {", ".join(missing)}')
        res = M.run_language('en', shots, ROOT / 'build-native/zyperos', keep, theme='light', device=device)
    finally:
        for k, v in old.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
    return res


def make_take(name, device, seq, env):
    with tempfile.TemporaryDirectory(prefix=f'r112-{name}-') as tmp:
        keep = Path(tmp)
        shoot(device, sorted({s for s, _ in seq}), env, keep)
        listing, total, cuts = [], 0, []
        for i, (shot, ms) in enumerate(seq):
            png = keep / f'{shot}.png'
            if not png.is_file():
                sys.exit(f'{name}: {shot} was not drawn')
            if i:
                cuts.append(round(total))
            listing.append((png, ms))
            total += ms
        lst = keep / 'list.txt'
        lst.write_text(''.join(f"file '{p}'\nduration {ms / 1000:.6f}\n" for p, ms in listing) +
                       f"file '{listing[-1][0]}'\n")
        subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-f', 'concat', '-safe', '0', '-i', str(lst),
                        '-vf', f'fps={FPS},scale=out_color_matrix=bt709:out_range=tv', '-c:v', 'libx264',
                        '-preset', 'fast', '-crf', '10', '-pix_fmt', 'yuv420p', '-color_range', 'tv',
                        '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709',
                        '-movflags', '+faststart', str(OUT / f'{name}.mp4')], check=True)
        (OUT / f'{name}.json').write_text(json.dumps({'fps': FPS, 'ms': round(total), 'cuts': cuts}) + '\n')
        stills = OUT.parent / 'stills' / name
        if stills.exists():
            shutil.rmtree(stills)
        stills.mkdir(parents=True)
        for png, _ in listing:
            shutil.copyfile(png, stills / png.name)


def main():
    only = sys.argv[1:] or list(TAKES)
    unknown = [t for t in only if t not in TAKES]
    if unknown:
        sys.exit(f'no take called {", ".join(unknown)}; there are {", ".join(TAKES)}')
    OUT.mkdir(parents=True, exist_ok=True)
    for name in only:
        make_take(name, *TAKES[name])
        print(name, flush=True)
    index = {p.stem: json.loads(p.read_text()) for p in sorted(OUT.glob('*.json')) if p.stem != 'index'}
    (OUT / 'index.json').write_text(json.dumps(index) + '\n')


if __name__ == '__main__':
    main()
