#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The checks that read the handhelds' list or go over the handhelds: the ones
a new handheld, or a new row of one in a shared file, can break.

    python3 tools/handheld-checks.py list   the checks that say "#@ handhelds"
                                            in their mk/checks file: what
                                            make check-handhelds runs
    python3 tools/handheld-checks.py scan   every check the scan finds, and
                                            what in it was found
    python3 tools/handheld-checks.py check  make check-handheld-list: fails on
                                            a check the scan finds that does
                                            not say "#@ handhelds"

A pull request that adds a handheld, or a row of one (a device line in a
shared file, a profile, a build), runs make check-handhelds before it is
ready. One night four of seven failed trains were a new handheld that a check
going over config/handhelds had never met, each found after a 75-minute
train. The list is what each check says of itself, so two pull requests that
each add one meet nowhere; this check keeps it whole: a check that goes over
the handhelds and does not say so fails it, with what gave it away.

What the scan reads of a check: its recipe and the recipes of what it builds
under build-native/ (make's own database, `make -pnq`), the check's own
files those name (tools/, plastron/scripts/, diatom/tools/, diatom/test/,
mk/: never src/, which is what is checked), the files these name in turn,
and a Python module of tools/ one imports. What gives it away (MARKS):

  - config/handhelds or config/devices (the released ones), read whole;
  - src/device/handhelds.h's X-macro, ZY_HANDHELDS, used;
  - tools/handhelds.py, imported or run;
  - the Makefile's lists made from config/handhelds (DEVICE_IDS,
    DEVICE_CARRIED, DEVICE_PROFILES, DEVICE_BUILDS);
  - a pattern over every handheld's files (src/device/*_profile.c,
    [a-z0-9]+_measures.h, {dev}_model.c ...), a listing of src/device or
    config/device, every plastron defconfig.

A check can say "#@ handhelds" without any of these: one that holds two
handhelds' shared files to each other (check-smartpro-board), or a shared
file's per-device rows (check-brick-pad). The scan only ever adds.
"""
import io
import os
from pathlib import Path
import re
import subprocess
import sys
import tokenize

ROOT = Path(__file__).resolve().parent.parent
DECL_DIR = ROOT / 'mk' / 'checks'

MARKS = [
    # (not a web API's path, as Syncthing's /rest/config/devices)
    ('config/handhelds', re.compile(r'(?<!/rest/)config[\'"]?\s*[/,]\s*[\'"]?handhelds\b')),
    ('config/devices', re.compile(r'(?<!/rest/)config[\'"]?\s*[/,]\s*[\'"]?devices\b')),
    ('ZY_HANDHELDS', re.compile(r'\bZY_HANDHELDS\b')),
    ('tools/handhelds.py', re.compile(r'^\s*(?:from\s+handhelds\s+import|import\s+handhelds\b)|\bhandhelds\.py\b',
                                      re.M)),
    ('the Makefile\'s lists of them', re.compile(r'\$\(DEVICE_(?:IDS|CARRIED|BUILDS|PROFILES)\)')),
    ('a tool\'s list of every handheld', re.compile(r'\b[a-z_]\w*\.(?:DEVICES|HANDHELDS)\b')),
    ('a pattern over every handheld\'s files',
     re.compile(r'(?:\*|\]\+|\]\*|\\w\+|%|\{\w*\}|\$\{?\w+\}?|\$\(\w+\))'
                r'_(?:profile|model|measures|build|input|coreopts|tour|face|kit)\\?\.[ch]\b')),
    ('a listing of every device\'s folder',
     re.compile(r'(?:listdir|iterdir|scandir|glob|rglob|os\.walk|wildcard|opendir)\b[^\n]{0,60}\bdevice\b'
                r'|["\']src["\'],\s*["\']device["\']|config/device/\*|\*_defconfig')),
]
# The ones a helper module passes on to the checks that import it: the list
# itself, not a helper's own walk over files
STRONG = {'config/handhelds', 'config/devices', 'ZY_HANDHELDS', 'tools/handhelds.py'}
OWN = re.compile(r'(?<![\w/.-])((?:tools|plastron/scripts|diatom/tools|diatom/test|mk)/[\w.-]+(?:/[\w.-]+)*)')
SPLIT_PATH = re.compile(r'[\'"](tools|plastron/scripts|diatom/tools|diatom/test)[\'"]\s*[/,]\s*[\'"]([\w.-]+)[\'"]')
SOURCED = re.compile(r'^\s*(?:\.|source)\s+["\']?((?:tools|plastron/scripts|mk)/[\w./-]+)', re.M)
IMPORT = re.compile(r'^\s*(?:from\s+(\w+)\s+import|import\s+(\w+))', re.M)


def checks():
    return sorted(f.stem for f in DECL_DIR.glob('*.mk')
                  if re.search(r'^CHECKS\s*\+=\s*%s\s*$' % re.escape(f.stem), f.read_text(), re.M))


def says(check):
    try:
        return any(re.match(r'^#@\s*handhelds\s*$', line)
                   for line in (DECL_DIR / f'{check}.mk').read_text().splitlines())
    except OSError:
        return False


def rules():
    """make's database: each target's prerequisites and recipe lines"""
    env = {k: v for k, v in os.environ.items() if k not in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL')}
    r = subprocess.run(['make', '-pnq', '--no-print-directory', 'no-such-target-here'], cwd=ROOT, env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    got, cur = {}, None
    for line in r.stdout.splitlines():
        if line.startswith('\t'):
            if cur is not None:
                got[cur][1].append(line[1:])
            continue
        m = re.match(r'^([^\s#:=%][^\s:=]*):(?![:=])\s*(.*)$', line)
        if m:
            cur = m.group(1)
            got.setdefault(cur, ([], []))[0].extend(m.group(2).split('|')[0].split())
        elif not line.startswith('#'):
            cur = None
    return got


def code(text, path):
    """text without its comments (and a Python file without its docstrings):
    a file that only speaks of config/handhelds, or names another tool in a
    comment, reads nothing"""
    if path.endswith('.py'):
        lines = text.splitlines(keepends=True)
        starts = [0]
        for line in lines:
            starts.append(starts[-1] + len(line))
        cut, last = [], tokenize.NEWLINE
        try:
            for tok in tokenize.generate_tokens(io.StringIO(text).readline):
                if tok.type == tokenize.COMMENT or (tok.type == tokenize.STRING and last in (
                        tokenize.NEWLINE, tokenize.INDENT, tokenize.DEDENT)):
                    cut.append((starts[tok.start[0] - 1] + tok.start[1], starts[tok.end[0] - 1] + tok.end[1]))
                if tok.type not in (tokenize.NL, tokenize.COMMENT):
                    last = tok.type
        except (tokenize.TokenError, IndentationError, SyntaxError):
            return text
        for a, b in reversed(cut):
            text = text[:a] + re.sub(r'[^\n]', ' ', text[a:b]) + text[b:]
        return text
    if path.endswith(('.c', '.h', '.js', '.mjs')):
        return re.sub(r'/\*.*?\*/|//[^\n]*', ' ', text, flags=re.S)
    return re.sub(r'(?m)^\s*#.*$', '', text)


def found(text):
    return [name for name, rx in MARKS if rx.search(text)]


def named(text):
    """The repository's tools a text names: as a path ('tools/desk',
    tools/x-check.py), or built from its parts (ROOT / "tools" / "x.py",
    os.path.join(ROOT, "tools", "x.py")), that are files"""
    got = OWN.findall(text) + ['%s/%s' % m for m in SPLIT_PATH.findall(text)]
    return [f for f in dict.fromkeys(got) if (ROOT / f).is_file()]


def kind(path):
    """A file's language for code(), by its name or its first line"""
    if path.suffix:
        return path.name
    try:
        first = path.read_text(errors='replace').split('\n', 1)[0]
    except OSError:
        return path.name
    return path.name + ('.py' if 'python' in first else '.sh')


def scan(check, db):
    """What gives check away: (where, mark) pairs. Its recipe, and the
    recipes of what it builds under build-native/, are read whole, and so
    is every file of its own they name; a module one of those imports, or
    a shell file one sources, is read for the list itself (STRONG) only.
    Another check's tool loaded for a function of it (tools/desk's card,
    a PNG reader) is not followed: that would make every desk mode check a
    handheld one, which one that drives a single handheld is not"""
    hits, seen, own, todo = [], set(), [], [check]
    while todo:
        t = todo.pop()
        if t in seen or t not in db:
            continue
        seen.add(t)
        pre, recipe = db[t]
        text = '\n'.join(recipe)
        hits += [(f'the recipe of {t}', m) for m in found(text)]
        for p in pre:
            if p.startswith('build-native/') and p != 'build-native/zyperos':
                todo.append(p)
            elif (ROOT / p).is_file() and OWN.fullmatch(p):
                own.append(p)
        own += named(text)
    helpers = []
    for f in dict.fromkeys(own):
        path = ROOT / f
        if path.suffix == '.mk':
            continue
        text = code(path.read_text(errors='replace'), kind(path))
        hits += [(f, m) for m in found(text)]
        if kind(path).endswith('.py'):
            helpers += [(f, path.parent / f'{a or b}.py') for a, b in IMPORT.findall(text)]
        else:
            helpers += [(f, ROOT / h) for h in SOURCED.findall(text)]
    for f, h in dict.fromkeys(helpers):
        if h.is_file() and h != ROOT / f:
            hits += [(f'{f} (with {h.relative_to(ROOT)})', m)
                     for m in found(code(h.read_text(errors='replace'), kind(h))) if m in STRONG]
    return list(dict.fromkeys(hits))


def main(argv):
    what = argv[1] if len(argv) > 1 else 'check'
    names = checks()
    if what == 'list':
        print('\n'.join(c for c in names if says(c)))
        return 0
    db = rules()
    if not db:
        print('handheld-checks: make printed no database (make -pnq)')
        return 1
    found_in = {c: scan(c, db) for c in names}
    if what == 'scan':
        for c in names:
            if found_in[c]:
                print(f'{c}{" (says #@ handhelds)" if says(c) else ""}: '
                      + '; '.join(f'{w}: {m}' for w, m in found_in[c]))
        return 0
    if what != 'check':
        print(__doc__)
        return 2
    missing = [c for c in names if found_in[c] and not says(c)]
    for c in missing:
        w, m = found_in[c][0]
        print(f'FAIL {c} goes over the handhelds ({w}: {m}) and mk/checks/{c}.mk does not say "#@ handhelds": '
              f'add the line, so make check-handhelds runs it for a new handheld')
    if missing:
        return 1
    listed = [c for c in names if says(c)]
    print(f'ok: every check that goes over the handhelds says so ({sum(1 for c in names if found_in[c])} found; '
          f'make check-handhelds runs {len(listed)})')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
