#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Every Python script in the tree that opens an SQLite database closes it
itself: sqlite3.connect inside contextlib.closing, or bound to a name that
.close() is called on in the same function.

    make check-db-close

sqlite3's own `with sqlite3.connect(...) as db:` commits at its end and
does not close. The connection's statement cache holds it in a cycle, so
it stays open until Python's collector gets to it, and that can be in the
next launcher run of a check, after the launcher has started. The last
connection to close a database in WAL mode checkpoints it under an
exclusive lock, a few ms on a loaded computer, and the launcher's open,
which does not wait for a lock (src/db.c), fails in that time: the launcher
starts on the shipped defaults, with no favorites ("settings: cannot open
the database"), or --set says "cannot open the settings database".
check-recents-played failed that way in a gate run (2026-12-04), and
check-homesys-groups (2026-12-10): main's failed 10 runs in 10 under 6
writers and 8 busy CPUs, and 10 in 10 passed with its two connections
closed."""
import ast
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def is_connect(node):
    f = node.func
    return (isinstance(f, ast.Attribute) and f.attr == 'connect'
            and isinstance(f.value, ast.Name) and f.value.id == 'sqlite3')


def is_closing(node):
    f = node.func
    return ((isinstance(f, ast.Name) and f.id == 'closing')
            or (isinstance(f, ast.Attribute) and f.attr == 'closing'))


def closes(scope, name):
    """name.close() called somewhere in scope"""
    return any(isinstance(n, ast.Call) and isinstance(n.func, ast.Attribute) and n.func.attr == 'close'
               and isinstance(n.func.value, ast.Name) and n.func.value.id == name
               for n in ast.walk(scope))


def problems(path, text):
    tree = ast.parse(text, str(path))
    parent, scope = {}, {}
    stack = [(tree, tree)]
    while stack:
        node, sc = stack.pop()
        for child in ast.iter_child_nodes(node):
            parent[child] = node
            scope[child] = child if isinstance(child, (ast.FunctionDef, ast.AsyncFunctionDef, ast.Lambda)) else sc
            stack.append((child, scope[child]))
    out = []
    for node in ast.walk(tree):
        if not (isinstance(node, ast.Call) and is_connect(node)):
            continue
        up = parent.get(node)
        if isinstance(up, ast.Call) and is_closing(up) and node in up.args:
            continue
        if (isinstance(up, ast.Assign) and len(up.targets) == 1 and isinstance(up.targets[0], ast.Name)
                and closes(scope[up], up.targets[0].id)):
            continue
        how = ('its with only commits' if isinstance(up, ast.withitem)
               else 'nothing closes it')
        out.append(f'{path}:{node.lineno}: sqlite3.connect left open ({how}): '
                   'wrap it in contextlib.closing, or .close() it')
    return out


def self_test():
    bad = {
        'with sqlite3.connect(p) as db:\n    db.execute("x")\n': 'its with only commits',
        'db = sqlite3.connect(p)\ndb.execute("x")\n': 'nothing closes it',
        'f = lambda: sqlite3.connect(p).execute("x").fetchone()\n': 'nothing closes it',
        'def f():\n    db = sqlite3.connect(p)\n    return db\ndb.close()\n': 'nothing closes it',
    }
    good = [
        'with closing(sqlite3.connect(p)) as db, db:\n    db.execute("x")\n',
        'with contextlib.closing(sqlite3.connect(p)) as db:\n    pass\n',
        'db = sqlite3.connect(p)\ntry:\n    db.execute("x")\nfinally:\n    db.close()\n',
        'def f():\n    c = sqlite3.connect(p)\n    c.execute("x")\n    c.close()\n',
    ]
    for src, why in bad.items():
        got = problems('t.py', src)
        assert len(got) == 1 and why in got[0], (src, got)
    for src in good:
        assert not problems('t.py', src), (src, problems('t.py', src))


self_test()
files = subprocess.run(['git', 'ls-files', '*.py'], cwd=ROOT, capture_output=True, text=True,
                       check=True).stdout.split()
found = []
n = 0
for f in files:
    text = (ROOT / f).read_text(encoding='utf-8')
    if 'sqlite3.connect' not in text:
        continue
    n += 1
    found += problems(f, text)
for line in found:
    print(line)
if found:
    print(f'check-db-close: {len(found)} connection(s) left for the collector to close', file=sys.stderr)
    sys.exit(1)
print(f'check-db-close: every sqlite3.connect in {n} scripts is closed by the script itself')
