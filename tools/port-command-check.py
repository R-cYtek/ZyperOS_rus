#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""An empty PATH, synthetic ARM launch records and temporary logs only.
The scripts run in host shells. No game or ARM executable is run."""
from pathlib import Path
import subprocess
import tempfile
import os
import shlex
import tarfile

root = Path(__file__).resolve().parents[1]
launch = (root / 'sd/zyperos/launch.sh').read_text()
call = launch.index('\n\t\trun_port "$PORT"')
block = launch[launch.rindex('\n\t\tesac\n', 0, call + 1) + 8:launch.index('\n\t\t# POWER', call)]
assert block.count('run_port ') == 1 and block.count('--port-played') == 1
allowed = ('#', 'PORT_LOG_FROM=', 'if [ -z "$GAME"', 'fi', 'run_port "',
           'ZYPEROS_PORT_LOG_FROM=', '"$ZYPEROS_DIR/zyperos.elf"')
assert all(line.strip().startswith(allowed) for line in block.splitlines() if line.strip())
main = (root / 'src/main.c').read_text()
start = 'static void port_command_log(void)'
body = main[main.index(start if start in main else '/* --port-played (src/stats.h'):main.index('/* --port-recording FOLDER')]
driver = r'''
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdbool.h>
#include <sys/stat.h>
#include <string.h>
#include <assert.h>
#if __has_include("portcmd.h")
#include "portcmd.h"
#endif
#define CFG_STR 16
#define LIB_PATH 128
#define paths_init() ((void)0)
#define db_paths_ready(d,dn,l,ln,e,en) ((void)(d),(void)(l),(void)(e))
#define db_init(...) (!getenv("NODB"))
#define stats_handed_back(...) true
#define portgfx_failed_key(...) false
#define plat_flag(...) "unused"
#define db_set_str(...) ((void)0)
#define PORTGFX_OPENGL "GL"
#define unlink(...) ((void)0)
#define db_shutdown() ((void)0)
/* macOS has no /proc. Supply a second description of this synthetic
 * log; leave both identity checks and the real stderr append in place. */
#define open(path,flags) open(getenv("OTHER") ? "other" : "boot",flags)
''' + body + '\nint main(void) { return port_played_main(); }\n'
shell = r'''
LOG=boot
ZYPEROS_DIR=.
PORT=synthetic.sh
stat() {
    [ "$1" = -c ] && [ "$2" = %s ] && [ "$3" = boot ] && [ -z "$NO_STAT" ] || return 1
    /usr/bin/wc -c < boot | /usr/bin/tr -d ' '
}
run_port() {
    printf 'port: /synthetic/%s.sh\n' "$ABI" >> "$LOG"
    /bin/bash "$1" >> "$LOG" 2>&1
    rc=$?
    echo "port: ended, $rc" >> "$LOG"
    echo "$rc" > status
    if [ -n "$PARTIAL" ]; then printf 'partial' >> "$LOG"; fi
}
''' + block
with tempfile.TemporaryDirectory() as d:
    tmp = Path(d)
    (tmp / 'driver.c').write_text(driver)
    (tmp / 'other').write_text('sh: wrongfile: not found\n')
    (tmp / 'empty').mkdir()
    (tmp / 'sudo').write_bytes((root / 'res/portmaster/sudo').read_bytes())
    cc = shlex.split(os.environ.get('CC', 'cc'))
    subprocess.run([*cc, '-std=gnu11', '-Wall', '-Wextra', '-Werror',
                    '-I', root / 'src', 'driver.c', '-o', 'zyperos.elf'], cwd=d, check=True)
    failures = []
    def case(abi, script, status, names, **env):
        log = tmp / 'boot'
        log.write_text('sh: stale: not found\n')
        (tmp / 'synthetic.sh').write_text(script + '\n')
        run = subprocess.run(['/bin/sh', '-c', shell], cwd=d,
                             env=dict(PATH=str(tmp / 'empty'), LC_ALL='C', ABI=abi, **env))
        lines = log.read_text().splitlines()
        assert run.returncode == int('NODB' in env)
        assert (tmp / 'status').read_text().strip() == str(status)
        assert 'port: ended, ' + str(status) in lines
        notes = [x for x in lines if x.startswith('port: missing command ')]
        ok = notes == ['port: missing command ' + x for x in names]
        print('ok' if ok else 'FAIL', abi, 'exit', status, 'expected', names, 'got', notes)
        if not ok:
            failures.append(abi)

    case('armhf32', 'helper=dialog; "$helper" --test; dialog; exit 0', 0, ['dialog'])
    case('aarch64', "/bin/bash -c 'xrandr --test'; /bin/sh ./sudo -E jq --test", 127, ['xrandr', 'jq'])
    case('armhf32', "printf 'port: synthetic again, Display 2\\n'; /bin/sh -c 'wget'; exit 42", 42, ['wget'])
    case('aarch64', 'jq 2> log.txt; dialog 2>/dev/null; exit 0', 0, [])
    assert 'jq' in (tmp / 'log.txt').read_text()
    case('aarch64', 'dialog', 127, ['dialog'], NODB='1')
    case('partial', 'jq', 127, ['jq'], PARTIAL='1')
    case('other-game', 'dialog', 127, [], GAME='argument')
    case('no-offset', 'dialog', 127, [], NO_STAT='1')
    case('other-file', 'dialog', 127, [], OTHER='1')
    case('armhf32', """printf 'sh: first: not found\\n'
printf '%600000s\\n' x
printf 'sh: last: not found\\n'""", 0, ['first', 'last'])
    # Pack the same output that the host shells produced. Include a
    # command only the port's own log saw. Do not read host logs.
    logs = tmp / 'logs'
    logs.mkdir()
    port = tmp / 'Ports' / 'fixture'
    port.mkdir(parents=True)
    (tmp / 'log.txt').rename(port / 'log.txt')
    (tmp / 'Ports/fixture.sh').write_text('# synthetic\n')
    case('armhf32', 'dialog --private-argument; exit 0', 0, ['dialog'])
    (tmp / 'boot').rename(logs / 'zyperos.log.1')
    case('aarch64', 'private-word --private-argument; /bin/sh ./sudo -E xrandr', 127, ['private-word', 'xrandr'])
    (tmp / 'boot').rename(logs / 'zyperos.log')
    # Both the boot log and a redirected port log can contain progress
    # records and summaries joined to the tail of an incomplete line.
    mixed = (b'ordinary start\rnext progress\r\n'
             b'progress\r/private/test.sh: line 3: private-word: command not found\n'
             b'partialport: missing command private-word\n'
             b'progress2\rport: missing command hidden-token\r\n'
             b'progress3\r/bin/sh: 9: tee: not found\rnormal end\n'
             b'progress4\rport: missing command tar\n'
             b'/private/start.sh: line 4: port: missing command private-word: command not found\n'
             b'ordinary tail')
    mixed += (b'\nprogress sh: 1: joined-private: not found\n'
              b'loadingbash: joined-helper: command not found\r\n'
              b"waiting env: can't execute 'joined-env': No such file or directory\n"
              b'progress: ./sudo: 50: exec: private-word: not found\n'
              b'progress: 80%: /synthetic/helper: 12: exec: private-helper: command not found\r\n'
              b'progress: 50: file: not found\n'
              b'progress: 50: exec: completed\n'
              b'ordinary log: file not found\n'
              b'fixtureport: ended, 42\n'
              b'port: /synthetic/new.sh\nsh: nice: not found\n'
              b'partialport: ended, 0\nsh: pgrep: not found\n'
              b'port: /synthetic/second.sh\n'
              b'sh: joined-exit: not foundport: ended, 127\nsh: pidof: not found\n')
    originals = {}
    for path in [logs / 'zyperos.log', logs / 'zyperos.log.1', port / 'log.txt']:
        data = path.read_bytes()
        if path.parent == logs:
            data = (b'/private/start.sh: line 8: curl: command not found\n' + data +
                    b'app: sample\n/private/app.sh: line 9: gzip: command not found\n')
        originals[path] = data + mixed
        path.write_bytes(originals[path])
    for name in ('zyperos.lo', 'zyperos.lo-private', 'zyperos.log.2026'):
        (logs / name).write_bytes(mixed)
    for name in ('zyperos.log.9', 'zyperos.log.prev'):
        path = logs / name
        originals[path] = mixed
        path.write_bytes(mixed)
    (tmp / 'pack.c').write_text(r'''
#include "logpack.h"
int main(void) {
    char error[256];
    const char *const masked[] = {"fixtureport"};
    logpack_system_logs[0] = NULL;
    return !logpack_build("logs", NULL, "Ports", NULL, NULL, "synthetic", NULL, masked, 1,
                          "proof", "proof.tar.gz", error, sizeof error);
}
''')
    subprocess.run([*cc, '-std=gnu11', '-D_GNU_SOURCE', '-I', root / 'src', 'pack.c', root / 'src/logpack.c',
                    root / 'src/logsaved.c', '-lz', '-o', 'pack'], cwd=d, check=True)
    subprocess.run(['./pack'], cwd=d, check=True)
    with tarfile.open(tmp / 'proof.tar.gz') as archive:
        for p, original in originals.items():
            assert p.read_bytes() == original
        for name in ('zyperos.lo', 'zyperos.lo-private', 'zyperos.log.2026'):
            if 'proof/' + name in archive.getnames():
                failures.append(name)
                print('FAIL unexpected boot file', name)
        for path in ('zyperos.log', 'zyperos.log.1', 'zyperos.log.9', 'zyperos.log.prev', 'ports/fixture/log.txt'):
            data = archive.extractfile('proof/' + path).read()
            tests = {
                'numbered helper': b'./sudo:' not in data and b'private-word' not in data,
                'nested progress': b'/synthetic/helper' not in data and b'private-helper' not in data,
                'ordinary progress': b'progress: 50: file: not found\nprogress: 50: exec: completed\n' in data,
                'unfinished shell output': b'joined-private' not in data and b'joined-helper' not in data,
                'unfinished wrapper output': b'joined-env' not in data,
                'diagnostic joined to exit': b'joined-exit' not in data and b'port: ended, 127\n' in data,
                'mask across exit': b'fixtureport' not in data and b'f...t: ended, 42' in data,
                'ordinary text': b'ordinary log: file not found\n' in data and b'partialport: ended, 0\n' in data,
                'port span': b'port: missing command nice\n' in data,
                'private path': b'/private/' not in data,
                'partial summary': b'private-word' not in data and b'partial' in data,
                'CR summary': b'hidden-token' not in data and b'port: missing command tar' in data,
                'ordinary output': all(w in data for w in (b'ordinary start\rnext progress\r\n', b'progress3', b'normal end', b'ordinary tail')),
                'port source': (b'port: missing command tee' in data) == path.startswith('ports/'),
                'startup and app': not any(b'port: missing command ' + x in data for x in (b'curl', b'gzip')),
            }
            for name in (b'pgrep', b'pidof'):
                label = b'port' if path.startswith('ports/') else b'shell'
                tests['after exit ' + name.decode()] = label + b': missing command ' + name + b'\n' in data
            if path in ('zyperos.log', 'zyperos.log.1'):
                tests['neutral notes'] = all(b'shell: missing command ' + name + b'\n' in data
                                             for name in (b'curl', b'gzip', b'tee'))
            problems = [key for key, ok in tests.items() if not ok]
            print('FAIL' if problems else 'ok', path, problems)
            failures.extend(problems)
        for path, expected in [('zyperos.log.1', b'dialog'), ('zyperos.log', b'xrandr'),
                               ('ports/fixture/log.txt', b'jq')]:
            data = archive.extractfile('proof/' + path).read()
            assert data.count(b'port: missing command ' + expected + b'\n') == 1, path
            assert b'--private-argument' not in data, path
            assert b'synthetic.sh:' not in data, path
    if not failures:
        print('ok: both launch logs and the redirected error in the private report')
    raise SystemExit(bool(failures))
