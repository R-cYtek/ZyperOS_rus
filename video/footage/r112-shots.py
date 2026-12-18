#!/usr/bin/env python3
"""The 1.1.2 Reddit video's takes of 1.1.2's own screens (src/r112): Sync, a
second card, LED Lights, the Battery Icon, Same Buttons, Vietnamese and
Korean, Developer Tools, Updating the library.

These screens need the stand-ins tools/i18n-shots.py already sets up for
them (Sync's devices, the second card's slot and mount, the LED Lights'
tree, the battery's directory), so each picture is that tool's own shot of
the screen, by its name, or a shot of ours added to its list with the same
stand-ins. The pictures are held one after another into a take, as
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
ART = Path.home() / 'Library/Caches/zyperos-readme-art'
NES_SNAP = str(ART / 'Nintendo_-_Nintendo_Entertainment_System/Named_Snaps/Super Mario Bros. 3 (USA).png')

spec = importlib.util.spec_from_file_location('i18nshots', ROOT / 'tools/i18n-shots.py')
M = importlib.util.module_from_spec(spec)
sys.modules['i18nshots'] = M
spec.loader.exec_module(M)


def ours(name, card, tag, flags, settings=None, status=None):
    """A shot added to the tool's list under our own name"""
    M.EXTRA[name] = (card, tag, flags)
    if settings:
        M.SHOT_SETTINGS[name] = settings
    if status:
        M.SHOT_STATUS[name] = status
    return name


NES_GM = ['--screen', 'games', '--backdrop', NES_SNAP]
# MENU > Display > Battery Icon: the row on Bars, its list down to Both, the row on Both
for _k, _icon in enumerate(('bars', 'percent', 'time', 'both')):
    ours(f'r112-batt-list-{_k}', 'demo', 'PS1', ['--menu-tab', '1', '--menu', 'Battery Icon', '--press', 'a',
                                                  '--pick-at', str(_k)], status='10:08 24h wifi=off batt=82 eta=95 icon=bars')
for _icon in ('bars', 'both'):
    ours(f'r112-batt-row-{_icon}', 'demo', 'PS1', ['--menu-tab', '1', '--menu', 'Battery Icon'],
         status=f'10:08 24h wifi=off batt=82 eta=95 icon={_icon}')
# Same Buttons over Super Mario Bros. 3, a two-player game that takes turns
ours('r112-same-gm', 'demo', 'NES', NES_GM + ['--gamemenu', '4', '--player2', 'none'])
ours('r112-same-pick', 'demo', 'NES', NES_GM + ['--player2', 'pick-same'])
ours('r112-same-on', 'demo', 'NES', NES_GM + ['--player2', 'same'])
ours('r112-same-gm-on', 'demo', 'NES', NES_GM + ['--gamemenu', '4', '--player2', 'same'])
# MENU in Vietnamese and in Korean, then MENU > Language on each
for _code in ('vi', 'ko'):
    ours(f'r112-lang-{_code}', 'demo', 'PS1', ['--lang', _code, '--menu', 'Language'])
# Developer Tools: About's row, its list, the 3D model, the buttons
DEV = {'devmode': '1'}
ours('r112-dev-row', 'demo', 'PS1', ['--menu', 'Developer Tools'], settings=DEV)
for _w in ('list', 'model', 'buttons'):
    ours(f'r112-dev-{_w}', 'demo', 'PS1', ['--devtools', _w], settings=DEV)
# Updating the library: Zyper on the home as File Transfer's games come in
ours('r112-lib-found', 'demo', 'PS1', ['--libpop', 'found:12'])
ours('r112-lib-result', 'demo', 'PS1', ['--libpop', 'result:12,0,1'])
# LED Lights: the page at rest, Color's list stepped, Effect's, then FN Switch
for _k in (1, 3, 5):
    ours(f'r112-lights-color-{_k}', 'demo', 'PS1', ['--lights-pick', '7', '--pick-at', str(_k)])
ours('r112-lights-effect', 'demo', 'PS1', ['--lights-pick', '8', '--pick-at', '2'])
ours('r112-fn-list', 'demo', 'PS1', ['--menu', 'FN Switch', '--press', 'a'], settings={'fnswitch': 'ffwd'})
M.SOME_HANDHELDS.add('r112-fn-list')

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
    # A game's newer save on its way from the Brick, then Two Saves
    'sp-twosaves': ('smartpro', [('sync-loading-getting', 2200), ('sync-conflict', 3200)], {}),
    # The second card on the R36S: the question, its games joined, Storage's
    # Second Card tab, a game's Card row
    'r36-card2': ('r36s', [('ask-card2-ask-top', 1700), ('card2-pop-joined', 1400), ('storage-card2', 2000),
                           ('card2-info-second', 1600)], {}),
    'sp-lights112': ('smartpro', [('lights-rest', 1000), ('r112-lights-color-1', 450), ('r112-lights-color-3', 450),
                                  ('r112-lights-color-5', 700), ('r112-lights-effect', 1100), ('r112-fn-list', 1800)], {}),
    'brick-battery': ('brick', [('r112-batt-row-bars', 1100), ('r112-batt-list-0', 400), ('r112-batt-list-1', 600),
                                ('r112-batt-list-2', 600), ('r112-batt-list-3', 800), ('r112-batt-row-both', 2200)], {}),
    'brick-same': ('brick', [('r112-same-gm', 1200), ('r112-same-pick', 1500), ('r112-same-on', 1700),
                             ('r112-same-gm-on', 1700)], {}),
    'sp-langs': ('smartpro', [('r112-lang-vi', 2600), ('r112-lang-ko', 2600)], {}),
    'sp-devtools': ('smartpro', [('r112-dev-row', 1000), ('r112-dev-list', 1300), ('r112-dev-model', 2500),
                                 ('r112-dev-buttons', 2000)], {}),
    'sp-libpop': ('smartpro', [('r112-lib-found', 2600), ('r112-lib-result', 3400)], {}),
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
