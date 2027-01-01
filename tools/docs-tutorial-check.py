#!/usr/bin/env python3
"""Run the docs' tutorial "Your first app" (sdk/docs/start.md) as a reader
does, in a scratch folder, with no window: `make check-docs-tutorial`.

The page is the script. Its code blocks are taken out of the Markdown in
their order and run or applied as the words around them say: `zyper
version`, `zyper new`, the new `draw` function in place of the template's,
the `case` for A's sound, a run that is driven by a button script, the same
app as each handheld the page names and in the dark theme, and `zyper
check`. Then the commands of "On a handheld" (sdk/docs/handheld.md) for a
Mac with Docker, see on_a_mac(). It fails when a command fails, when the compiler warns, when a run
writes no picture, or when what a command prints is not what the page's
"It prints" block says. So a step that stops working stops this check, and
the page cannot say what `zyper` no longer does.

The SDK that runs is the reader's: step 2's clone line names a release, so
the paths of the page's sparse checkout are taken out of that tag with git
(never from the network) and every step runs on them, not on this tree's
`sdk/`, which may be a level ahead of the release. A clone without the tag
fails: nothing would be compared. One case more: a page that names this
tree's own version (the Makefile's VERSION), before that version has a tag,
runs on this tree, which is that SDK. A page that names no tag runs on this
tree.

    python3 tools/docs-tutorial-check.py              the check
    python3 tools/docs-tutorial-check.py --shots DIR  and the page's five pictures, written
                                                      into DIR as PNG (`make docs-shots`)

It needs what the SDK needs to build for a computer: a C compiler,
pkg-config, SDL2 and SDL2_ttf. Steps 1 (the install lines) and 8 (a
handheld on a cable) are not run: a check cannot do either. The Mac's
commands run with stand-ins for `curl` and `docker`: nothing is downloaded
and no container starts.
"""
import hashlib
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PAGE = ROOT / 'sdk/docs/start.md'
HANDHELD = ROOT / 'sdk/docs/handheld.md'
KEYS = '20 RIGHT down\n+12 RIGHT up\n+2 A down\n+6 shot lit\n+2 A up\n+4 quit\n'


def fail(why):
    print(f'check-docs-tutorial: {why}', file=sys.stderr)
    sys.exit(1)


def blocks(text):
    """The page's fenced blocks in order: (the step's heading, language, title, text)."""
    out, step = [], ''
    lines = text.split('\n')
    i = 0
    while i < len(lines):
        m = re.match(r'^## (.+)$', lines[i])
        if m:
            step = m.group(1)
        m = re.match(r'^```(\w*)\s*(?:title="([^"]*)")?\s*$', lines[i])
        if m:
            j = i + 1
            while not lines[j].startswith('```'):
                j += 1
            out.append((step, m.group(1), m.group(2) or '', '\n'.join(lines[i + 1:j])))
            i = j
        i += 1
    return out


def release(tag, get, tmp):
    """The files a reader's clone of `tag` has (step 2's sparse checkout), taken
    out of this repository into tmp"""
    paths = re.search(r'^git sparse-checkout set (.+)$', get, re.M)
    if not paths:
        fail(f'step 2 takes {tag} and has no `git sparse-checkout set` line: the check follows the page')

    def git(*args):
        return subprocess.run(['git', '-C', str(ROOT), *args], capture_output=True)

    if git('rev-parse', '-q', '--verify', f'refs/tags/{tag}^{{commit}}').returncode != 0:
        own = re.search(r'^VERSION \?= (\S+)', (ROOT / 'Makefile').read_text(encoding='utf-8'), re.M)
        if own and tag == f'v{own.group(1)}':
            return ROOT
        fail(f'the page takes the SDK of {tag}, and this clone has no such tag, so nothing was compared. '
             f'Fetch it: git fetch --depth 1 origin refs/tags/{tag}:refs/tags/{tag}')
    # a sparse checkout has the files at the top too
    top = [l.split('\t', 1)[1] for l in git('ls-tree', tag).stdout.decode().splitlines() if ' blob ' in l]
    made = git('archive', '--format=tar', tag, '--', *top, *paths.group(1).split())
    if made.returncode != 0:
        fail(f'{tag} has not all that step 2 checks out:\n{made.stderr.decode()[-800:]}')
    root = tmp / 'release'
    root.mkdir()
    subprocess.run(['tar', '-x', '-C', str(root)], input=made.stdout, check=True)
    return root


def bmp_rows(path):
    """A BMP as zyper writes it (24 or 32 bits, not compressed): its width,
    its height and its rows of RGB bytes, top first."""
    d = path.read_bytes()
    off, = struct.unpack_from('<I', d, 10)
    w, h, _, bits = struct.unpack_from('<iiHH', d, 18)
    if d[:2] != b'BM' or bits not in (24, 32):
        fail(f'{path.name} is no picture this check reads')
    step = bits // 8
    stride = (w * step + 3) & ~3
    rows = []
    for y in range(abs(h)):
        line = d[off + y * stride:off + y * stride + w * step]
        rows.append(b''.join(line[x + 2:x + 3] + line[x + 1:x + 2] + line[x:x + 1] for x in range(0, w * step, step)))
    if h > 0:
        rows.reverse()
    return w, abs(h), rows


def write_png(path, w, h, rows):
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    raw = b''.join(b'\x00' + r for r in rows)
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                     + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


CURL = """#!/bin/sh
# the release's two files: an archive with a few bytes in it, and its sum in the list
for a; do url=$a; done
f=${url##*/}
echo "$url" >> "$STAND/curl.calls"
case $f in SHA256SUMS) cp "$STAND/sums" "$f" ;; *) printf archive > "$f" ;; esac
"""
DOCKER = """#!/bin/sh
{ for a; do printf '%s\\n' "$a"; done; echo "ZYPER_CC=$ZYPER_CC"; echo "ZYPER_SYSROOT=$ZYPER_SYSROOT"; echo ==; } >> "$STAND/docker.calls"
"""


def on_a_mac(tag, run, app, tmp):
    """The commands for a Mac with Docker, as the page has them: the archive is the
    one of the tutorial's release, it is unpacked only when its sum is right, and
    `zyper build --device` then starts the same image with the same volume, at the
    place where the compiler was unpacked."""
    bl = blocks(HANDHELD.read_text(encoding='utf-8').replace('\n### ', '\n## '))
    linux = [t for s, l, _, t in bl if s == 'The compiler, one time' and l == 'sh']
    mac = [t for s, l, _, t in bl if s == 'On a Mac with Apple silicon' and l == 'sh']
    if len(linux) != 1 or len(mac) != 3 or not mac[0].startswith('brew install'):
        fail('sdk/docs/handheld.md has no longer one block for ARM Linux and three for a Mac: change this check with it')
    get, exports = mac[1:]
    for name, text in (('ARM Linux', linux[0]), ('a Mac', get)):
        found = set(re.findall(r'toolchain-([0-9][\w.]*?(?:-rc\.\d+)?)-linux', text)) | {v[1:] for v in re.findall(r'download/(v[^/\s]+)', text)}
        if tag and found != {tag[1:]}:
            fail(f'the toolchain for {name} is of {", ".join(sorted(found))}, and the tutorial takes the SDK of {tag}')
    archive = re.search(r'^archive=(\S+)$', get, re.M).group(1)
    stand = tmp / 'stand'
    stand.mkdir()
    for name, text in (('curl', CURL), ('docker', DOCKER)):
        (stand / name).write_text(text)
        (stand / name).chmod(0o755)
    extra = {'STAND': str(stand), 'PATH': f'{stand}:' + os.environ['PATH']}

    def calls():
        f = stand / 'docker.calls'
        got = f.read_text().split('==\n')[:-1] if f.is_file() else []
        f.unlink(missing_ok=True)
        return [c.split('\n') for c in got]

    def mounts(call):
        return [call[i + 1] for i, a in enumerate(call) if a == '-v']

    for sum_, want in (('0' * 64, 0), (hashlib.sha256(b'archive').hexdigest(), 1)):
        (stand / 'sums').write_text(f'{sum_}  {archive}\n')
        at = tmp / f'mac-{want}'
        at.mkdir()
        run(get, at, extra, ok=bool(want))
        unpack = calls()
        if len(unpack) != want:
            fail(f'the Mac\'s commands start Docker {len(unpack)} times with a {"right" if want else "wrong"} checksum, not {want}')
    volume = next((m for m in mounts(unpack[0]) if '/' not in m.split(':')[0]), '')
    name, _, place = volume.partition(':')
    words = '\n'.join(unpack[0])
    if not place or f'tar -xJf /in/{archive} -C {place} ' not in words or f'{place}/relocate-sdk.sh' not in words:
        fail(f'the Mac\'s commands do not unpack {archive} into the volume and relocate it there:\n{words}')
    image = unpack[0][unpack[0].index('sh') - 1]
    run(f'{exports}\nzyper build --device', app, dict(extra, PATH=f'{stand}:' + run('echo "$PATH"', app).stdout.strip()))
    build = calls()
    compiler = [p.replace('$T', place) for p in re.findall(r'^export ZYPER_(?:CC|SYSROOT)="([^"]+)"$', linux[0], re.M)]
    if len(build) != 1 or f'{name}:{place}:ro' not in mounts(build[0]) or image not in build[0]:
        fail(f'`zyper build --device` does not start {image} with the volume {name} at {place}: {build}')
    if len(compiler) != 2 or build[0][-3:-1] != [f'ZYPER_CC={compiler[0]}', f'ZYPER_SYSROOT={compiler[1]}']:
        fail(f'the Mac\'s compiler is not where the archive has it, {compiler}: {build[0][-3:-1]}')


def main():
    shots = Path(sys.argv[sys.argv.index('--shots') + 1]).resolve() if '--shots' in sys.argv else None
    page = PAGE.read_text(encoding='utf-8')
    bl = blocks(page)

    def block(step, lang, starts=''):
        for s, l, _, text in bl:
            if step in s and l == lang and text.lstrip().startswith(starts):
                return text
        fail(f'sdk/docs/start.md has no {lang} block{" that starts with " + starts if starts else ""} under "{step}": the check follows the page')

    with tempfile.TemporaryDirectory(prefix='zy-docs-tutorial-') as tmp:
        tmp = Path(tmp)
        get = block('Get the SDK', 'sh')
        tag = re.search(r'^git clone\b[^\n]* --branch (\S+)', get, re.M)
        root = release(tag.group(1), get, tmp) if tag else ROOT
        env = dict(os.environ, PATH=f'{root / "sdk/bin"}:{os.environ["PATH"]}', ZYPER_SDK_BUILD=str(tmp / 'sdk-build'))
        env.pop('ZY_THEME', None)
        env.pop('ZYPER_SDK', None)

        def run(line, cwd, extra=None, ok=True):
            e = dict(env, **(extra or {}))
            p = subprocess.run(line, shell=True, cwd=cwd, env=e, capture_output=True, text=True, timeout=600)
            if ok and p.returncode != 0:
                fail(f'`{line}` failed ({p.returncode}):\n{(p.stdout + p.stderr)[-1500:]}')
            return p

        # 2. Get the SDK: what `zyper version` says
        says = block('Get the SDK', 'out').strip()
        got = run('zyper version', tmp).stdout.strip()
        if got.split(' the SDK at ')[0] != says.split(' the SDK at ')[0]:
            fail(f'`zyper version` says "{got}", and the page says "{says}"')

        # 3. Make an app and run it
        lines = [l for l in block('Make an app', 'sh').split('\n') if l.strip()]
        if lines[:2] != ['zyper new "Lantern Run"', 'cd lantern-run'] or lines[2] != 'zyper run':
            fail('step 3 of the page is no longer `zyper new "Lantern Run"`, `cd lantern-run`, `zyper run`: change this check with it')
        got = run(lines[0], tmp).stdout.strip()
        if got != block('Make an app', 'out').strip():
            fail(f'`{lines[0]}` prints:\n{got}\nand the page says:\n{block("Make an app", "out").strip()}')
        app = tmp / 'lantern-run'
        keys = tmp / 'light.keys'
        keys.write_text(KEYS)
        first = run(f'zyper run --as pixel2 --headless --keys {keys} --shots {tmp / "new"}', app)
        if 'warning' in first.stderr:
            fail(f'the new app builds with a warning:\n{first.stderr[-800:]}')
        if not (tmp / 'new/lit.bmp').is_file():
            fail('the new app wrote no picture under the button script')
        if not (app / 'build/data/place').is_file():
            fail('the new app saved nothing when it was told to leave: the page says the square is where you left it')

        # 4. Read what you have: the loop on the page is the template's
        src = (app / 'main.c').read_text()
        loop = block('Read what you have', 'c')
        squeeze = lambda s: re.sub(r'\s+', ' ', re.sub(r'/\*.*?\*/', '', s, flags=re.S)).strip()
        if squeeze(loop) not in squeeze(src):
            fail('the loop the page shows in step 4 is not the loop of the template\'s main.c any more')

        # 5. Make it look like ZyperOS: the page's draw in place of the template's, px gone, A's sound
        draw = block('Make it look like ZyperOS', 'c', 'static void draw(')
        case = block('Make it look like ZyperOS', 'c', 'case ZY_EV_DOWN:')
        a, b = src.index('static void draw('), src.index('int main(')
        src = src[:a] + draw + '\n\n' + src[b:]
        a, b = src.index('/* Units to pixels */'), src.index('/* Keep the square inside the safe area */')
        src = src[:a] + src[b:]
        at = src.index('\t\t\tcase ZY_EV_PAUSE:')
        src = src[:at] + ''.join('\t\t\t' + l + '\n' for l in case.split('\n')) + src[at:]
        (app / 'main.c').write_text(src)
        (app / 'build/data/place').unlink()
        made = run(f'zyper run --as pixel2 --headless --keys {keys} --shots {tmp / "look"}', app)
        if 'warning' in made.stderr:
            fail(f'the app of step 5 builds with a warning: the page says it does not\n{made.stderr[-800:]}')
        pictures = {'first-app-new': tmp / 'new/lit.bmp', 'first-app-look': tmp / 'look/lit.bmp'}

        # 6. See it on other screens: each line of the page's block, with no window
        for line in block('See it on other screens', 'sh').split('\n'):
            line = line.split('#')[0].strip()
            if not line:
                continue
            m = re.fullmatch(r'(?:(ZY_THEME)=(\w+) )?zyper run(?: --as (\w+))?', line)
            if not m:
                fail(f'step 6 has a line this check does not know: {line}')
            name = 'first-app-' + {'smartpro': 'wide', 'r36splus': 'square'}.get(m.group(3) or '', m.group(2) or m.group(3) or 'x')
            out = tmp / name
            (app / 'build/data/place').unlink(missing_ok=True)
            run(f'zyper run {"--as " + m.group(3) if m.group(3) else "--as pixel2"} --headless --keys {keys} --shots {out}', app,
                {m.group(1): m.group(2)} if m.group(1) else None)
            if not (out / 'lit.bmp').is_file():
                fail(f'`{line}` wrote no picture')
            pictures[name] = out / 'lit.bmp'

        # 7. Check it: what `zyper check` prints is the page's block, line for line
        got = run('zyper check', app).stdout.strip().split('\n')
        want = block('Check it', 'out').strip().split('\n')
        if got != want:
            for g, w in zip(got + [''] * len(want), want + [''] * len(got)):
                if g != w:
                    fail(f'`zyper check` prints\n  {g}\nwhere the page says\n  {w}')

        # "On a handheld": the handheld build on a Mac with Docker
        on_a_mac(tag.group(1) if tag else '', run, app, tmp)

        if shots:
            shots.mkdir(parents=True, exist_ok=True)
            # the new app's picture is the template at rest: no button held
            rest = tmp / 'rest.keys'
            rest.write_text('20 shot rest\n+2 quit\n')
            fresh = tmp / 'fresh'
            run('zyper new "Lantern Run" ' + str(fresh), tmp)
            run(f'zyper run --as pixel2 --headless --keys {rest} --shots {tmp / "rest"}', fresh)
            pictures['first-app-new'] = tmp / 'rest/rest.bmp'
            for name, bmp in sorted(pictures.items()):
                write_png(shots / f'{name}.png', *bmp_rows(bmp))
                print(f'docs-shots: {name}.png')
    print('check-docs-tutorial: ok')


if __name__ == '__main__':
    main()
