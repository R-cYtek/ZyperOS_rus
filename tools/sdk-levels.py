#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Compare the SDK contract and exercise the Linux loader with real clients."""
import argparse
from collections import Counter
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
SDK = ROOT / 'sdk'
TOOLS = ROOT / 'tools'
SHEET = {'zy_sheet_draw', 'zy_sheet_row_box'}
SONAME = 'libzyper.so.1'


def require(ok, message):
    if not ok:
        raise SystemExit('FAIL SDK ' + message)


def names(path):
    values = [line.strip() for line in path.read_text().splitlines()
              if line.strip() and not line.startswith('#')]
    require(values and len(set(values)) == len(values), 'empty or repeated entry in ' + str(path))
    return set(values)


def equal(got, want, where):
    have, need = Counter(got), Counter(want)
    require(have == need, f'{where} missing {need - have}, extra {have - need}')


def check_contract():
    # This reference remains independent of the current map and header.
    base = names(TOOLS / 'sdk-level1.names')
    equal(names(SDK / 'abi/zyper-1.txt'), base, 'published level 1')
    equal(names(SDK / 'abi/zyper-2.txt'), SHEET, 'level 2')
    equal(names(SDK / 'abi/needed-2.txt'), names(SDK / 'abi/needed-1.txt'), 'library promises')
    text = re.sub(r'/\*.*?\*/', '', (SDK / 'src/zyper.map').read_text(), flags=re.S)
    nodes = re.findall(r'(ZYPER_\d+)\s*\{([^{}]*)\}\s*(ZYPER_\d+)?\s*;', text)
    require([(tag, parent) for tag, _, parent in nodes] ==
            [('ZYPER_1', ''), ('ZYPER_2', 'ZYPER_1')], 'version order or inherited parent')
    for (tag, block, _), wanted in zip(nodes, (base, SHEET)):
        public = block.partition('global:')[2].partition('local:')[0]
        equal([entry.strip() for entry in public.split(';') if entry.strip()], wanted, tag)
    for header, macro in [(SDK / 'include/zyper/zyper.h', 'ZY_API'),
                          (ROOT / 'src/zyapp.h', 'ZYAPP_API')]:
        require(re.findall(r'^#define\s+' + macro + r'\s+(\d+)\b', header.read_text(), re.M) == ['2'],
                macro + ' must be 2')
    return base


def elf(path, *options):
    return subprocess.check_output(['readelf', '-W', *options, str(path)], text=True,
                                   env=dict(os.environ, LC_ALL='C'))


def symbols(path, imported=False):
    result = []
    for line in elf(path, '--dyn-syms').splitlines():
        fields = line.split()
        if len(fields) < 8 or not re.fullmatch(r'\d+:', fields[0]) or fields[4] == 'LOCAL':
            continue
        if (fields[6] == 'UND') != imported:
            continue
        name = fields[7]
        if imported:
            if name.startswith('zy_'):
                result.append(name)
        elif not (fields[6] == 'ABS' and name in ('ZYPER_1', 'ZYPER_2')):
            result.append(name)
    return result


def provider(path, generation, base):
    require('[' + SONAME + ']' in next((line for line in elf(path, '-d').splitlines()
                                        if '(SONAME)' in line), ''), 'wrong SONAME')
    wanted = [name + '@@ZYPER_1' for name in base]
    if generation == 2:
        wanted.extend(name + '@@ZYPER_1' for name in SHEET)
    if generation == 3:
        for name in SHEET:
            wanted.extend([name + '@ZYPER_1', name + '@@ZYPER_2'])
        require(re.search(r'Name: ZYPER_2\s*\n[^\n]*Parent 1: ZYPER_1\b', elf(path, '-V')),
                'ELF version definition lost the level 1 parent')
    equal(symbols(path), wanted, 'Linux exports generation ' + str(generation))


def trial(tmp, label, headers, linked, level, client_api, sheet_version, providers):
    # Mirror the device pack's relative layout even in a native Linux run.
    pack = tmp / label
    client = pack / 'bin/aarch64/level-client'
    bundled = pack / 'lib/aarch64' / SONAME
    for folder in (client.parent, bundled.parent, pack / 'data', pack / 'cache'):
        folder.mkdir(parents=True, exist_ok=True)
    (pack / 'zyper.manifest').write_text('zyper-pack 1\nid check\napi ' + str(client_api) + '\n')
    shutil.copyfile(linked, bundled)
    subprocess.run([*shlex.split(os.environ.get('CC', 'cc')), '-std=gnu11', '-Wall', '-Wextra', '-Werror',
                    '-DEXPECT_HEADER=' + str(level), '-DCLIENT_API=' + str(client_api),
                    '-DHAVE_SHEET=' + str(int(bool(sheet_version))), '-I' + str(headers),
                    str(TOOLS / 'sdk-level-client.c'), str(linked), '-ldl',
                    '-Wl,-z,now', '-Wl,--enable-new-dtags', '-Wl,-rpath,$ORIGIN/../../lib/aarch64',
                    '-o', str(client)], check=True)
    dyn = elf(client, '-d')
    require('(RUNPATH)' in dyn and '[$ORIGIN/../../lib/aarch64]' in dyn and
            re.search(r'\(NEEDED\).*\[libzyper\.so\.1\]', dyn), 'unexpected link layout for ' + label)
    wanted = [name + '@ZYPER_1' for name in ('zy_open', 'zy_close', 'zy_error', 'zy_level')]
    if sheet_version:
        wanted.extend(name + '@ZYPER_' + str(sheet_version) for name in SHEET)
    equal(symbols(client, imported=True), wanted, label + ' imported names')

    def execute(provider_file, runtime, expected_error=None):
        env = dict(LC_ALL='C', HOME=str(tmp), LD_BIND_NOW='1', SDL_VIDEODRIVER='dummy',
                   SDL_RENDER_DRIVER='software', SDL_AUDIODRIVER='dummy', ZYPEROS_HEADLESS='1',
                   ZY_FACTS=str(SDK / 'facts/pixel2.txt'), ZY_FONTS=str(ROOT / 'design/fonts'),
                   ZY_APP_DIR=str(pack), ZY_DATA_DIR=str(pack / 'data'), ZY_CACHE_DIR=str(pack / 'cache'))
        if provider_file != bundled:
            env['LD_LIBRARY_PATH'] = str(provider_file.parent)
        result = subprocess.run([str(client), str(provider_file), str(runtime)], env=env, cwd=pack,
                                text=True, capture_output=True, timeout=30)
        if expected_error:
            require(result.returncode != 0 and re.search(expected_error, result.stderr),
                    f'{label} unexpected loader result with {provider_file}: {result.stderr}')
        else:
            require(result.returncode == 0,
                    f'{label} with {provider_file} returned {result.returncode}: {result.stderr}')

        print('ok', label, 'with', 'bundled' if provider_file == bundled else provider_file.parent.name,
              'expected loader refusal' if expected_error else 'loaded')

    execute(bundled, level)
    # A second series removes the bundled library from the search path.
    bundled.rename(bundled.with_suffix('.aside'))
    for generation, library in providers.items():
        if generation == 0 and label != 'rc2':
            continue
        error = None
        if sheet_version == 1 and generation in (0, 1):
            error = r'undefined symbol: zy_sheet_(draw|row_box).*ZYPER_1'
        elif sheet_version == 2 and generation < 3:
            error = r'ZYPER_2.*not found'
        execute(library, 2 if generation == 3 else 1, error)
    print('ok SDK', label)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--library', type=Path)
    cli.add_argument('--history', type=Path)
    cli.add_argument('--without-compat', type=Path, help='test the same rc.2 client against a build without aliases')
    args = cli.parse_args()
    require(not args.without_compat or args.history, '--without-compat requires --history')
    base = check_contract()
    if not args.library:
        require(not args.history, '--history also needs --library')
        print('ok SDK lists, map and levels only')
        return
    current = args.library.absolute()
    if sys.platform == 'darwin':
        require(not args.history, 'ELF compatibility needs native Linux')
        data = subprocess.check_output(['nm', '-gU', str(current)], text=True)
        equal([line.split()[-1].lstrip('_') for line in data.splitlines() if line.strip()],
              base | SHEET, 'Darwin exports')
        print('ok SDK Darwin names only')
        return
    require(sys.platform.startswith('linux'), 'use native Linux for ELF symbols')
    provider(current, 3, base)
    providers = {}
    if args.without_compat:
        providers[0] = args.without_compat.resolve()
        equal(symbols(providers[0]), [name + '@@ZYPER_1' for name in base] +
              [name + '@@ZYPER_2' for name in SHEET], 'negative control exports')
    providers[3] = current
    clients = [('current', SDK / 'include', current, 2, 2, 2),
               ('minimum1', SDK / 'include', current, 2, 1, 0)]
    if args.history:
        for generation, label in ((1, 'rc1'), (2, 'rc2')):
            old = args.history.resolve() / label
            lib = old / SONAME
            provider(lib, generation, base)
            providers[generation] = lib
            clients.append((label, old / 'include', lib, 1, 1, int(generation == 2)))
    else:
        print('SKIP historical clients. Use --history for the cross-version matrix.')
    with tempfile.TemporaryDirectory(prefix='sdk-levels-') as directory:
        for client in clients:
            trial(Path(directory), *client, providers)


if __name__ == '__main__':
    main()
