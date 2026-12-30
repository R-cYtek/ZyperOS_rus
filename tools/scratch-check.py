#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The checks' scratch folders go when the checks pass (tools/scratch.py),
their programs end however they end, and no two checks share a Diatom's
pid file.

    make check-scratch

First the helper itself, with small scripts in a temporary folder of this
check's own: a pass, and a stop by SIGTERM, a closed terminal or Ctrl-C, take
the folder; a failure (a status, a message, an exception, main()'s own
status in sys.exit(main())) keeps it and says its path; a killed run's goes
later, as do a prefix's fourth and one past its days; a folder that did not
come from the helper, and one whose script still runs, are left alone.

And its programs, of every shape that was left behind once: a job of a
launch.sh that has ended, waiting on a FIFO; one with a session of its own;
a sleep that names nothing. Each ends with the script, on a pass, a failure,
an exception, SIGTERM, SIGHUP, Ctrl-C and SIGKILL; one that is not the
script's lives on. And every check of tools/ that starts a program asks the
helper for that.

Then every Python file of the repository, read and not run: a folder from
tempfile.mkdtemp has to be one that its own function takes away in a finally
or at exit, or be inside another (dir=). Any other comes from
scratch.folder. And a script that uses scratch.folder never ends by raise
SystemExit or os._exit, which the helper cannot see.

Last, whatever in tools/ and diatom/test names a Diatom's socket
(ZYPEROS_DIATOM_SOCKET), or is a program built with the launcher's
src/resident.c, names a pid file of its own beside it
(ZYPEROS_DIATOM_PIDFILE). Without one it is /tmp/diatom.pid for all of them,
and the launcher ends the Diatom that file names before it starts another: on
Linux one check ended another's game.
"""
import ast
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def script(top, body, sig=None):
    """body run after it made a folder: its status, its output, the folder"""
    code = (f'import os, sys, time\nsys.path.insert(0, {str(ROOT / "tools")!r})\nimport scratch\n'
            f'd = scratch.folder("one-")\nopen(d + "/log", "w").close()\nprint(d, flush=True)\n{body}\n')
    p = subprocess.Popen([sys.executable, '-c', code], env=dict(os.environ, TMPDIR=str(top)), text=True,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    d = Path(p.stdout.readline().strip())
    if sig:
        p.send_signal(sig)
    # read() and not communicate(timeout=): that one reads past what readline
    # took into its buffer, so a quick script's last words were lost
    with p.stdout:
        out = p.stdout.read()
    return p.wait(timeout=30), out, d


def by_main(top, status):
    """The checks' own ending, sys.exit(main()), the folder made inside main()"""
    code = (f'import sys\nsys.path.insert(0, {str(ROOT / "tools")!r})\nimport scratch\n'
            f'def main():\n    print(scratch.folder("main-"), flush=True)\n    return {status}\nsys.exit(main())\n')
    p = subprocess.run([sys.executable, '-c', code], env=dict(os.environ, TMPDIR=str(top)), text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
    d = Path(p.stdout.split('\n')[0])
    return p.returncode, p.stdout, d


def helper(top):
    for body, what in (('', 'its last line'), ('sys.exit(0)', 'sys.exit(0)'), ('sys.exit()', 'sys.exit()')):
        rc, out, d = script(top, body)
        check(rc == 0 and not d.exists() and not out, f'a pass by {what}: the folder goes, nothing said')
    for sig in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT):
        rc, out, d = script(top, 'time.sleep(60)', sig)
        check(rc != 0 and not d.exists() and 'kept' not in out, f'stopped by {sig.name}: the folder goes')
    entries = top / 'zy-scratch-list'
    check(not list(entries.iterdir()), 'and none is left on the list')
    for body, what in (('sys.exit(1)', 'a status'), ('sys.exit("no")', 'a message'), ('1 / 0', 'an exception')):
        rc, out, d = script(top, body)
        check(rc == 1 and (d / 'log').exists() and f'scratch folder kept: {d}' in out,
              f'failed by {what}: the folder stays, its path said')
    rc, out, d = by_main(top, 1)
    check(rc == 1 and d.is_dir() and f'scratch folder kept: {d}' in out,
          'failed by sys.exit(main()): the folder stays, its path said')
    rc, out, d = by_main(top, 0)
    check(rc == 0 and not d.exists(), 'a pass by sys.exit(main()): the folder goes')
    kept = sorted(p.name for p in top.glob('one-*'))
    rc, out, d = script(top, 'os.kill(os.getpid(), 9)')
    check(rc == -9 and d.exists(), 'killed: nothing can take the folder then')
    script(top, '')
    left = sorted(p.name for p in top.glob('one-*'))
    check(len(kept) == 3 and len(left) == 3 and d.name in left, 'the next run leaves the newest three of the prefix')
    mine, other = top / 'one-notthehelpers', top / 'one-running'
    mine.mkdir()
    other.mkdir()
    (entries / other.name).write_text(f'{os.getpid()}\none-\n')
    long_ago = time.time() - 3 * 86400
    for e in entries.iterdir():
        os.utime(e, (long_ago, long_ago))
    script(top, '')
    check(not any((top / n).exists() for n in left), 'and takes those of three days ago')
    check(mine.exists() and other.exists(), 'never one that is not on the list, nor one whose script still runs')


LEAVES = """
import subprocess
open(d + '/launch.sh', 'w').write('mkfifo "$1/late"\\n{ read -r _ < "$1/late"; } &\\necho $! >> "$1/pids"\\n')
subprocess.run(['sh', d + '/launch.sh', d])
own = subprocess.Popen([sys.executable, '-c', 'import os, time; os.setsid(); time.sleep(600)'])
sh = subprocess.Popen(['sh', '-c', 'sleep 600 & echo $! >> "$1/pids"; wait', 'x', d])
while len(open(d + '/pids').read().split()) < 2: time.sleep(0.02)
print(*open(d + '/pids').read().split(), own.pid, sh.pid, flush=True)
sys.stdin.readline()
"""


def programs(top):
    """Each way a script ends, with four programs of its own running"""
    other = subprocess.Popen(['sleep', '600'])
    try:
        for end, what in (('', 'a pass'), ('sys.exit(1)', 'a failure'), ('1 / 0', 'an exception'),
                          (signal.SIGTERM, 'SIGTERM'), (signal.SIGHUP, 'SIGHUP'), (signal.SIGINT, 'Ctrl-C'),
                          (signal.SIGKILL, 'SIGKILL')):
            sig = end if isinstance(end, signal.Signals) else None
            code = (f'import os, signal, sys, time\nsignal.signal(signal.SIGINT, signal.default_int_handler)\n'
                    f'sys.path.insert(0, {str(ROOT / "tools")!r})\nimport scratch\n'
                    f'd = scratch.folder("prog-")\n{LEAVES}\n{"" if sig else end}\n')
            p = subprocess.Popen([sys.executable, '-c', code], env=dict(os.environ, TMPDIR=str(top)), text=True,
                                 stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
            pids = [int(x) for x in p.stdout.readline().split()]
            lived = [q for q in pids if living(q)]
            if sig:
                p.send_signal(sig)
            else:
                p.stdin.write('\n')
            p.stdin.close()
            p.wait(timeout=60)
            p.stdout.close()
            # at the script's end; a killed one's by its keeper, soon after
            until = time.monotonic() + (30 if sig == signal.SIGKILL else 0)
            while any(living(q) for q in pids) and time.monotonic() < until:
                time.sleep(0.1)
            left = [q for q in pids if living(q)]
            ok_status = p.returncode == 0 if not end else p.returncode != 0
            check(ok_status and len(pids) == 4 and lived == pids and not left,
                  f'{what}: its four programs end with it ({len(lived)} ran, {len(left)} left)')
        check(other.poll() is None, 'and a program that is not the script\'s lives on')
    finally:
        other.kill()
        other.wait()


def living(pid):
    """Runs: a zombie, which its parent has not asked about, does not"""
    out = subprocess.run(['ps', '-o', 'stat=', '-p', str(pid)], stdout=subprocess.PIPE, text=True).stdout.strip()
    return bool(out) and not out.startswith('Z')


def forks(top):
    """A worker forked by Python must not delay cleanup, even on SIGKILL.
    Keep its input open until the verdict, then release it even on failure."""
    code = """
import os, sys, signal
sys.path.insert(0, "tools")
import scratch
scratch.programs()
ready, started = os.pipe()
if not os.fork():
    os.close(ready)
    print(os.getpid(), flush=True)
    os.close(started)
    os.read(0, 1)
    os._exit(0)
os.close(started)
os.read(ready, 1)
"""
    for stop in ('pass', 'kill'):
        body = code + ('os.kill(os.getpid(), signal.SIGKILL)\n' if stop == 'kill' else '')
        with subprocess.Popen([sys.executable, '-c', body], cwd=ROOT, env=dict(os.environ, TMPDIR=str(top)),
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE) as p:
            child = int(p.stdout.readline())
            try:
                until = time.monotonic() + 5
                while living(child) and time.monotonic() < until:
                    time.sleep(0.02)
                check(not living(child) and p.wait(timeout=5) == (0 if stop == 'pass' else -signal.SIGKILL),
                      f'fork worker never holds up cleanup after {stop}')
            finally:
                p.stdin.close()
                p.wait(timeout=10)


def between_scans(top):
    """The first ps snapshot contains the writer. Make it fork and leave
    before the keeper sees that snapshot. Only the new child holds the pipe."""
    import shutil
    with tempfile.TemporaryDirectory(dir=top) as work:
        d = Path(work)
        for name in ('go', 'ready'):
            os.mkfifo(d / name)
        # Only the first scan pauses. The child sees EOF on its parent's
        # separate pipe before releasing this snapshot to the keeper.
        shim = d / 'ps'
        shim.write_text(f"""#!{sys.executable}
import os, subprocess, sys
from pathlib import Path
d = Path({work!r})
rows = subprocess.check_output([{shutil.which('ps')!r}, *sys.argv[1:]])
if not (d / 'pid').exists():
    with open(d / 'go', 'w') as go:
        go.write('go')
    with open(d / 'ready') as ready:
        assert ready.read() == 'forked'
sys.stdout.buffer.write(rows)
""")
        shim.chmod(0o700)
        child = f"""
import os, sys
from pathlib import Path
d = Path({work!r})
with open(d / 'go') as go:
    assert go.read() == 'go'
r, w = os.pipe()
if os.fork():
    os._exit(0)
os.close(w)
assert os.read(r, 1) == b''
(d / 'pid').write_text(str(os.getpid()))
with open(d / 'ready', 'w') as ready:
    ready.write('forked')
os.read(0, 1)
"""
        owner = ('import subprocess, sys\nsys.path.insert(0, "tools")\nimport scratch\nscratch.programs()\n'
                 f'subprocess.Popen([sys.executable, "-c", {child!r}])\n')
        env = dict(os.environ, TMPDIR=work, PATH=work + ':' + os.environ['PATH'])
        with subprocess.Popen([sys.executable, '-c', owner], cwd=ROOT, env=env, stdin=subprocess.PIPE) as p:
            try:
                status = p.wait(timeout=30)
                pid = int((d / 'pid').read_text())
                check(not living(pid) and status == 0, 'a new writer after the process snapshot is found and stopped')
            finally:
                p.stdin.close()


def detached_diatom():
    """Like spawn_away, start the installed stand-in without any of the
    owner's descriptors. It must acquire its run's writer before READY."""
    import socket
    for stop in ('pass', 'kill'):
        with tempfile.TemporaryDirectory(prefix='zy-d-', dir='/tmp') as d:
            code = ('import sys\nsys.path.insert(0, "tools")\nimport scratch, fakediatom\n'
                    'from concurrent.futures import ThreadPoolExecutor\nfrom pathlib import Path\n'
                    'scratch.programs()\nother = Path(sys.argv[1]) / "other"\nother.mkdir()\n'
                    'with ThreadPoolExecutor(2) as pool: list(pool.map(fakediatom.install, [sys.argv[1], other]))\n'
                    'assert (other / ".diatom-check").read_text() == (other.parent / ".diatom-check").read_text()\n'
                    'print("installed", flush=True)\n'
                    'sys.stdin.readline()\n')
            with subprocess.Popen([sys.executable, '-c', code, d], cwd=ROOT, env=dict(os.environ, TMPDIR=d),
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as owner:
                assert owner.stdout.readline() == b'installed\n'
                with tempfile.TemporaryDirectory(prefix='d-', dir='/tmp') as addr:
                    sock = str(Path(addr) / 'd')
                    hook = Path(d) / 'hook'
                    (Path(d) / 'diatom-plays').write_text(
                        f'sleep 3 &\necho "$$ $!" > "{hook}.tmp"\nmv "{hook}.tmp" "{hook}"\nwait\n')
                    with subprocess.Popen([str(Path(d) / 'diatom'), '--socket', sock], start_new_session=True) as fake, \
                            subprocess.Popen(['sleep', '60']) as other:
                        try:
                            until = time.monotonic() + 10
                            while not os.path.exists(sock) and time.monotonic() < until and fake.poll() is None:
                                time.sleep(0.01)
                            with socket.socket(socket.AF_UNIX) as c:
                                c.settimeout(10)
                                c.connect(sock)
                                assert c.recv(100).startswith(b'READY')
                                c.sendall(b'RUN\nSETIDLE\n')
                                until = time.monotonic() + 10
                                while not hook.exists() and time.monotonic() < until:
                                    time.sleep(0.01)
                                shell, command = map(int, hook.read_text().split())
                                assert living(shell) and living(command)
                            if stop == 'kill':
                                owner.kill()
                            _, err = owner.communicate(timeout=30)
                            check(not err and owner.returncode == (0 if stop == 'pass' else -signal.SIGKILL)
                                  and fake.poll() == -signal.SIGKILL,
                                  f'a detached Diatom ends after {stop} even when the launcher closed its descriptors')
                            check(not living(shell) and not living(command) and other.poll() is None,
                                  f'{stop}: the play hook and its command end, an unrelated sleep stays')
                            # The old hook exits on its own if the regression fails.
                            until = time.monotonic() + 5
                            while (living(shell) or living(command)) and time.monotonic() < until:
                                time.sleep(0.02)
                        finally:
                            other.kill()
                            other.wait()
                            fake.kill()
                            fake.wait()


def ownership(top):
    """Only a writer of this run's private pipe belongs to it. Simulate a
    recycled PID by presenting a live stand-in after the old reference died."""
    import scratch
    from unittest.mock import patch
    read, write = os.pipe()
    with subprocess.Popen(['sleep', '60'], pass_fds=(write,)) as owned, \
            subprocess.Popen(['sleep', '60']) as replacement:
        try:
            old = scratch._reference(owned.pid, read, write)
            check(old is not None and scratch._reference(replacement.pid, read, write) is None,
                  'a group peer without the inherited pipe is excluded')
            owned.kill()
            owned.wait()
            # A recycled number now resolves to the replacement. A pidfd stays
            # on the old process. A Mac must carry the old pid version too.
            if sys.platform == 'darwin':
                old[5] = replacement.pid
            with patch.object(os, 'kill', side_effect=AssertionError('numeric signal')):
                scratch._signal(old)
            check(replacement.poll() is None, 'a recycled PID cannot redirect the signal')
        finally:
            for p in (owned, replacement):
                p.kill()
                p.wait()
            os.close(read)
            os.close(write)
    rc, out, _ = script(top, 'scratch._keeper.kill()')
    check(rc != 0 and 'keeper' in out, 'a keeper that dies fails its check')
    code = ('import os, sys, subprocess\nsys.path.insert(0, "tools")\nimport scratch\n'
            'd = scratch.folder("probe-")\nopen(d + "/log", "w").close()\n'
            'p = subprocess.Popen(["sleep", "60"])\nprint(d, flush=True)\nprint(p.pid, flush=True)\n'
            'sys.stdin.readline()\n')
    with subprocess.Popen([sys.executable, '-c', code], env=dict(os.environ, TMPDIR=str(top)), cwd=ROOT,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True) as owner:
        d = Path(owner.stdout.readline().strip())
        child = int(owner.stdout.readline())
        entries = top / 'zy-scratch-list'
        old_name = 'probe-anotherrun'
        old = entries / old_name
        old.write_text(f'{owner.pid}\nprobe-\nold-run\n')
        row = (entries / d.name).read_text().splitlines()
        check(len(row) == 3 and row[2] and row[2] != 'old-run', 'the registry distinguishes runs with the same PID')
        readers = []
        try:
            for path in (d / 'log', str(d) + '-other', top / old_name):
                reader = ('import sys,time,os; p=sys.argv[1]; '
                          'f=open(p) if os.path.isfile(p) else None; print("ready", flush=True); time.sleep(60)')
                p = subprocess.Popen([sys.executable, '-c', reader, str(path)], stdout=subprocess.PIPE,
                                     env=dict(os.environ, LOG=str(d)))
                readers.append(p)
                assert p.stdout.readline() == b'ready\n'
            owner.kill()
            # The keeper holds stderr until it has finished the scan.
            _, err = owner.communicate(timeout=30)
            check(not err and not living(child) and all(p.poll() is None for p in readers),
                  'a reader, a similar folder and an older run survive the scan')
        finally:
            for p in readers:
                p.kill()
                p.wait()
                p.stdout.close()
    rc, out, d = script(top, 'from pathlib import Path\n'
                        'entry = Path(d).parent / "zy-scratch-list" / Path(d).name\n'
                        'entry.write_text(f"{os.getpid()}\\none-\\nother-run\\n")')
    check(rc != 0 and d.exists(), 'a replacement registry entry prevents deletion and fails the check')


def shells(top):
    """Exercise the exact two entry points with a blocked shell subshell.
    Replace only the check body to avoid touching any real device or card."""
    for name in ('latehook', 'launch-start'):
        original = (ROOT / 'tools' / (name + '-check.sh')).read_text()
        setup = original[:original.index('fails=0')]
        script = top / (name + '.sh')
        setup = setup.replace('$(dirname "$0")/scratch.py', str(ROOT / 'tools/scratch.py'))
        setup = setup.replace('cd "$(dirname "$0")/.."', 'cd "$PWD"')
        script.write_text(setup + 'mkfifo "$TMPDIR/blocked" || exit 1\n'
                          '( read -r _ < "$TMPDIR/blocked" ) &\n'
                          'echo "$$ $!"\nread -r word\nif [ "$word" = kill ]; then kill -9 $$; fi\n')
        for stop in ('shell', 'wrapper', 'pass', 'failure'):
            with tempfile.TemporaryDirectory(dir=top) as t:
                env = dict(os.environ, TMPDIR=t)
                if stop == 'failure':
                    ps = Path(t) / 'ps'
                    ps.write_text('#!/bin/sh\nexit 1\n')
                    ps.chmod(0o700)
                    env['PATH'] = t + ':' + os.environ['PATH']
                with subprocess.Popen(['sh', str(script)], cwd=ROOT, env=env, text=True, stdin=subprocess.PIPE,
                                      stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as p:
                    shell, fifo = map(int, p.stdout.readline().split())
                    check(p.pid != shell and living(fifo), f'{name} starts under the keeper with a FIFO reader')
                    if stop == 'shell':
                        # Ask the shell to kill itself while it still owns the FIFO.
                        p.stdin.write('kill\n')
                    elif stop == 'wrapper':
                        p.kill()
                    else:
                        p.stdin.write('done\n')
                    p.stdin.close()
                    status = p.wait(timeout=30)
                    if stop == 'failure':
                        check(status != 0, f'{name} passes a failed scan back to make')
                    else:
                        until = time.monotonic() + 10
                        while living(fifo) and time.monotonic() < until:
                            time.sleep(0.02)
                        check(not living(fifo) and (status == 0) == (stop == 'pass'),
                              f'{name} {stop}: the FIFO reader ends and the status is correct')
                    # Release the synthetic reader even if the injected scan failed.
                    try:
                        fd = os.open(Path(t) / 'blocked', os.O_RDWR | os.O_NONBLOCK)
                    except FileNotFoundError:
                        pass
                    else:
                        os.write(fd, b'done\n')
                        os.close(fd)
                    until = time.monotonic() + 10
                    while living(fifo) and time.monotonic() < until:
                        time.sleep(0.02)
                    check(not living(fifo), f'{name} {stop}: no synthetic reader stays')


STARTS = {'check-run.py', 'merge-train-check.py', 'check-run-check.py', 'scratch-check.py'}


def registered(text):
    """Look for a call or a real walk import, never a comment or a bare
    scratch import. Some walks load deskwalk by file name."""
    for n in ast.walk(ast.parse(text)):
        if isinstance(n, ast.Import) and any(a.name == 'deskwalk' for a in n.names):
            return True
        if isinstance(n, ast.ImportFrom) and n.module == 'deskwalk':
            return True
        if isinstance(n, ast.Call):
            if ast.unparse(n.func) in ('scratch.folder', 'scratch.programs', 'programs'):
                return True
            if called(n, 'module') and n.args and isinstance(n.args[0], ast.Constant) and \
                    n.args[0].value in ('deskwalk', 'mp4quit_check'):
                return True
    return False


def asks():
    """Those of STARTS start programs to end them, or to see them ended"""
    check(not registered("import scratch\n# see deskwalk\n"), 'an import or a comment alone is insufficient')
    bad = []
    for path in sorted((ROOT / 'tools').glob('*check*.py')):
        text = path.read_text(encoding='utf-8', errors='replace')
        if 'Popen(' in text and path.name not in STARTS and not registered(text):
            bad.append(path.name)
    check(not bad, f'every check that starts a program ends it with tools/scratch.py ({", ".join(bad) or "all"})')
    # python3 -I leaves a script's own folder off its path
    rules = (ROOT / 'Makefile').read_text() + ''.join(p.read_text() for p in sorted((ROOT / 'mk/checks').glob('*.mk')))
    lost = []
    isolated = r'(?:python3|\$\(PYIMG\))\s+-I\s+(tools/[\w-]+\.py)'
    check(re.findall(isolated, '$(PYIMG) -I tools/saver-choice-check.py') == ['tools/saver-choice-check.py'],
          'a check run by the image interpreter in isolated mode is found')
    for name in sorted(set(re.findall(isolated, rules))):
        text = (ROOT / name).read_text(encoding='utf-8')
        asked = re.search(r'^(?:import|from) (?:scratch|deskwalk)\b', text, re.M)
        if asked and 'sys.path.insert(' not in text[:asked.start()]:
            lost.append(name)
    check(not lost, f'one run with python3 -I puts tools/ on its path first ({", ".join(lost) or "all"})')


def called(n, *names):
    return isinstance(n, ast.Call) and (getattr(n.func, 'attr', None) in names or getattr(n.func, 'id', None) in names)


def names(n):
    return {x.id for x in ast.walk(n) if isinstance(x, ast.Name)}


def problems(text):
    """What of the rule a Python file breaks: (line, what)"""
    tree = ast.parse(text)
    parent = {c: p for p in ast.walk(tree) for c in ast.iter_child_nodes(p)}

    def up(n, kinds):
        while n in parent and not isinstance(n, kinds):
            n = parent[n]
        return n

    def in_finally(n):
        while n in parent:
            if isinstance(parent[n], ast.Try) and n in parent[n].finalbody:
                return True
            n = parent[n]
        return False
    uses = False
    out = []
    for n in ast.walk(tree):
        uses = uses or isinstance(n, ast.Call) and ast.unparse(n.func) == 'scratch.folder'
        if not called(n, 'mkdtemp') or any(k.arg == 'dir' for k in n.keywords):
            continue
        a = up(n, ast.stmt)
        mine = names(a.targets[0]) if isinstance(a, ast.Assign) else set()
        scope = up(a, (ast.FunctionDef, ast.AsyncFunctionDef, ast.Module))
        if not any(called(c, 'rmtree') and c.args and names(c.args[0]) & mine and in_finally(c) or
                   called(c, 'register') and names(c) & mine for c in ast.walk(scope)):
            out.append((n.lineno, 'a folder of tempfile.mkdtemp that nothing takes away: '
                                  'scratch.folder (tools/scratch.py)'))
    if uses:
        for n in ast.walk(tree):
            if isinstance(n, ast.Raise) and n.exc and 'SystemExit' in names(n.exc) or \
                    isinstance(n, ast.Call) and ast.unparse(n.func) == 'os._exit':
                out.append((n.lineno, 'an end that tools/scratch.py cannot see: sys.exit'))
    return out


def rule():
    leak = 'import tempfile\ntmp = tempfile.mkdtemp(prefix="x-")\n'
    for text, n, what in (
            (leak, 1, 'a folder left is found'),
            (leak + 'shutil.rmtree(tmp)\n', 1, 'so is one that goes on a pass alone'),
            (leak + 'try:\n    pass\nfinally:\n    shutil.rmtree(tmp)\n', 0, 'one taken away in a finally is fine'),
            ('import scratch\nd = scratch.folder("x-")\nraise SystemExit(1)\n', 1, 'raise SystemExit is found')):
        check(len(problems(text)) == n, what)
    files = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '-co', '--exclude-standard', '-z', '--', '*.py'],
                           stdout=subprocess.PIPE, check=True).stdout.decode().split('\0')
    seen, bad = 0, []
    for f in files:
        path = ROOT / f
        if not f or f == 'tools/scratch.py' or not path.is_file():
            continue
        text = path.read_text(encoding='utf-8', errors='replace')
        if 'mkdtemp' in text or 'scratch.folder' in text:
            seen += 1
            bad += [f'{f}:{line}: {what}' for line, what in problems(text)]
    for b in bad:
        print('       ' + b)
    check(seen > 50 and not bad, f'every scratch folder of {seen} Python files goes')


SOCKET, PIDFILE = 'ZYPEROS_DIATOM_SOCKET', 'ZYPEROS_DIATOM_PIDFILE'
PID_WHAT = f'{SOCKET} with no {PIDFILE} of its own beside it: /tmp/diatom.pid, which every check shares'


def given(n):
    """The environment names a Python node gives a value, each with the value"""
    if isinstance(n, ast.Call):
        return {k.arg: k.value for k in n.keywords}
    if isinstance(n, ast.Dict):
        return {k.value: v for k, v in zip(n.keys, n.values) if isinstance(k, ast.Constant)}
    if isinstance(n, ast.Assign) and isinstance(n.targets[0], ast.Subscript) and \
            isinstance(n.targets[0].slice, ast.Constant):
        return {n.targets[0].slice.value: n.value}
    return {}


def shared_pid(name, text, resident=False):
    """The lines of a file that name a Diatom's socket and no pid file of
    their own with it. In Python in the same call or dict, for an assignment
    in the same file; in C and shell in the same file. `resident`: a program
    built with src/resident.c, which reads the pid file whatever it sets"""
    if name.endswith('.py') or text.startswith('#!/usr/bin/env python3'):
        sets = [(n, given(n)) for n in ast.walk(ast.parse(text))]
        own = {type(n) for n, g in sets if PIDFILE in g and not isinstance(g[PIDFILE], ast.Constant)}
        return [n.lineno for n, g in sets if SOCKET in g and
                (ast.Assign not in own if isinstance(n, ast.Assign) else
                 isinstance(g.get(PIDFILE, ast.Constant(None)), ast.Constant))]
    sets = r'setenv\("%s"' if name.endswith('.c') else r'(?m)^[^#\n]*\b%s='
    first = re.search(sets % SOCKET, text)
    if not (first or resident) or re.search(sets % PIDFILE, text):
        return []
    return [text.count('\n', 0, first.start()) + 1 if first else 1]


def pid_rule():
    both = f"env.update({SOCKET}=str(s), {PIDFILE}=str(p))\n"
    for name, text, resident, n, what in (
            ('a.py', f'env.update({SOCKET}=str(s))\n', False, 1, 'a socket with no pid file is found'),
            ('a.py', f"env = {{'{SOCKET}': str(s)}}\n", False, 1, 'so is one in a dict'),
            ('a.py', f"env['{SOCKET}'] = str(s)\n", False, 1, 'and one assigned'),
            ('a.py', both + f'env.update({SOCKET}=str(s))\n', False, 1, 'and a second launcher\'s, the first\'s fine'),
            ('a.py', f"env.update({SOCKET}=str(s), {PIDFILE}='/tmp/diatom.pid')\n", False, 1,
             'and one with the same file for every run'),
            ('a.py', both, False, 0, 'one with its own is fine'),
            ('a.c', f'setenv("{SOCKET}", s, 1);\n', False, 1, 'a C program\'s is found'),
            ('a.c', 'int main(void) {}\n', True, 1, 'so is one built with src/resident.c that sets neither'),
            ('a.c', f'setenv("{SOCKET}", s, 1);\nsetenv("{PIDFILE}", p, 1);\n', True, 0, 'one with its own is fine'),
            ('a.sh', f'{SOCKET}=$D/d.sock ./zyperos\n', False, 1, 'a shell script\'s is found')):
        check(len(shared_pid(name, text, resident)) == n, what)
    make = ''.join(p.read_text(errors='replace') for p in (ROOT / 'Makefile', *(ROOT / 'mk').rglob('*.mk')))
    resident = {c for rule in re.findall(r'(?m)^build-native/[^\n:]*:(?:[^\n]*\\\n)*[^\n]*', make)
                if 'src/resident.c' in rule.split() for c in re.findall(r'tools/[\w-]+\.c\b', rule)}
    files = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '-co', '--exclude-standard', '-z', '--',
                            'tools', 'diatom/test'], stdout=subprocess.PIPE, check=True).stdout.decode().split('\0')
    seen, bad = 0, []
    for f in files:
        path = ROOT / f
        if not f or f == 'tools/scratch-check.py' or not path.is_file():
            continue
        text = path.read_text(encoding='utf-8', errors='replace')
        if SOCKET in text or f in resident:
            seen += 1
            bad += [f'{f}:{line}: {PID_WHAT}' for line in shared_pid(f, text, f in resident)]
    for b in bad:
        print('       ' + b)
    check(seen > 20 and len(resident) > 1 and not bad,
          f'every Diatom of {seen} scripts and programs has a pid file of its own')


def main():
    with tempfile.TemporaryDirectory(prefix='zyperos-scratch-check-') as top:
        helper(Path(top).resolve())
        programs(Path(top).resolve())
        forks(Path(top).resolve())
        between_scans(Path(top).resolve())
        detached_diatom()
        ownership(Path(top).resolve())
        shells(Path(top).resolve())
    asks()
    rule()
    pid_rule()
    print('check-scratch:', f'FAIL {len(fails)}' if fails else 'ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
