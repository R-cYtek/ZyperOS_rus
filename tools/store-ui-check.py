#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-store-ui, its second part: the store's screens in the real launcher
(src/store_screen.c, src/store_page.c; DESIGN.md 11.103 to 11.105), on scratch
cards made here, with a stand-in for zystore.

The launcher starts the image's zystore and draws what it leaves on the
card (store/store.h). On a computer there is none, so ZYPEROS_ZYSTORE names
a stand-in, as ZYPEROS_ZYAPP names zyapp's in check-apps-shelf: a script
that writes down how it was called and then plays one status sequence from
a plan the check wrote beside it (the status file's lines in store.h's
order, each held for a moment), with what the real program would leave on
the card at its end: the kept list, an installed app's folder, state-2.txt,
an app's pictures. The kept list is in the catalog's format with a sign
line of the right shape and no key behind it: the launcher reads that file
for what it shows and never checks a signature (src/store_model.h).

What it holds, in desk mode in SDL's dummy window, over its control socket:

  - A on Get Apps opens the store and asks zystore for a new list; the kept
    list is on the screen meanwhile; L1 and R1 turn the four tabs and go
    round; each tab lists its kind's apps in the list's order, Installed
    the card's; an app that needs a stick is on a handheld with sticks and
    on no other; an app the catalog stopped is offered nowhere;
  - A on a row opens its page; Get on an app that asks for something asks
    Install App first, Cancel starts nothing, Install passes exactly the
    words asked for; an app that asks for nothing installs with no
    question; the page follows the status file to Open, and the app is on
    the shelf;
  - an update that asks for more: zystore's status 6 puts Update App's
    question, Not Now keeps the version on the card, Update passes the new
    word alone;
  - an app that asks for the whole card: its page counts it and lists it
    with the sentence that says what it means; Install App has The whole
    card's row and that sentence, and no row for the card folder the app
    names beside it, and Install passes both words; rows that do not all
    fit the question stand in a window, the right answer reads Next while
    rows are hidden under it, A on Next shows the next and installs
    nothing, B is Cancel there too, and Install answers once the window's
    end is shown; an update that adds the card asks for it alone; a status
    that names more than the record's rows puts no question;
  - each picture is on the screen as its file comes, while zystore is at the
    others; one zystore gets them for the app under the cursor and the ones
    round it, is told to stop for an app it has nothing of, and goes on after
    an install that stopped it;
  - the store opens on the first tab that has something, and stays on it;
  - a look with no network is made again when a lease is written or the
    network is back, once each, and not while neither happens;
  - with no list and no network the page says so, and Try Again asks again;
    a system with no store says so and lists nothing; a card with no room
    leaves the button on Get;
  - a download cut by the network is Paused, and goes on by itself;
  - in the list, X opens Details over it on an app that is on the card, and
    nothing on one that is not; on the shelf, X opens Details: on an app of the
    store's its Store Page opens the page, and a pack from the cable has its details in the rows; A
    on a stopped app asks Stopped App, and Update leads to the page with
    the safe version asked for; Open on a page starts the app as the shelf
    does; X on a page opens Details, whose Remove App removes it, and Y does
    nothing there;
  - state-2.txt older than the kept list is asked for again when the shelf is
    built, once; `zystore auto` is wired to the launcher's quiet clock and
    never to a game's.

A part of it is run alone by its name (front, pictures, tabs, network, sticks, get, more, offline,
states, space, yes, card, shelf, wiring).

No wait in the walk is a time (tools/deskwalk.py, tools/apps-shelf-check.py's
Desk): a press is the button down and up, taken by the launcher's loop in
order; what a press does is waited for by what it changes (the screen and
the word under the cursor in desk's `state`, a call written down by the
stand-in, a line of the launcher's log); what a press must not do is looked
at after the frames that answer it were drawn, and by the launcher's own
log line for a copy of zystore it starts, written as it starts one. The
stand-in leaves on the card what zystore leaves, in zystore's order
(state-2.txt before its last word), and where a row is about a state on its
way (the ring's percent) the stand-in holds that state at a gate the walk
opens once it has seen it. A slow computer makes the walk slower and
changes nothing it says.

`--shots DIR` writes the pictures instead: the front with eight apps, each
tab, an app's page before, during and after an install, the questions, an
app that asks for the whole card, a question whose rows stand in a window
(its right answer reading Next, and Install at the window's end), an
update that asks for more, no network,
no store, a full card and a stopped app, in both themes, as a 4:3 handheld,
the 16:9 one and the square one; `--shots DIR NAME...` the ones named.
build-native/zyperos must be built (make native)."""
import hashlib
import importlib.util
import json
import os
import shutil
import struct
import sqlite3
import subprocess
import sys
import tempfile
import time
import zlib
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'

_spec = importlib.util.spec_from_file_location('apps_shelf_check', ROOT / 'tools/apps-shelf-check.py')
A = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(A)
check, until, Desk = A.check, A.until, A.Desk
fails = A.fails
from deskwalk import write_whole  # noqa: E402 (apps-shelf-check put tools/ on the path)
_spec = importlib.util.spec_from_file_location('charging_zees_check', ROOT / 'tools/charging-zees-check.py')
_zees = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_zees)
png_pixels = _zees.png_pixels

import scratch
# The ceiling of a wait for something that is to come (deskwalk's): every
# wait ends as soon as what it waits for is there, and this is reached only
# when that never comes. Then until() says so in a line of its own, and the
# row that waited fails. It decides no row that passes.
WAIT = A.CEILING

# ---- the catalog ------------------------------------------------------------

# id: name, by, kind, what, line, version, build, asks lines, folder, needs,
# pack bytes, license, pictures, icon (plate, ink, light, shape)
CATALOG = [
    ('block-drop', 'Block Drop', 'kaori', 'games', 'Puzzle game', 'Stack the falling blocks and clear the lines.',
     '3.2.0', 32, (('rumble', 'When a line clears'), ('lights', 'They count your lines')), '', (), 1800000,
     'GPL-3.0-or-later', 4, ((36, 44, 92), (250, 214, 74), (104, 198, 255), A.blocks)),
    ('gem-cave', 'Gem Cave', 'oak', 'games', 'Arcade game', 'Dig down, grab the gems, mind the rocks.',
     '2.0.3', 20, (('rumble', 'When a rock falls'),), '', (), 3400000, 'MIT', 3,
     ((43, 29, 63), (120, 80, 160), (240, 200, 90), A.die)),
    ('hop-frog', 'Hop Frog', 'kaori', 'games', 'Arcade game', 'Cross the pond one lily pad at a time.',
     '1.3.0', 13, (), '', (), 900000, 'GPL-3.0-only', 3, ((30, 111, 168), (20, 60, 90), (180, 236, 120), A.leaf)),
    ('moss-quest', 'Moss Quest', 'fern', 'games', 'Adventure game', 'A small knight, a large forest, one sword.',
     '0.9.4', 10, (), '', (), 12000000, 'GPL-3.0-only', 4, ((60, 110, 54), (34, 60, 30), (178, 226, 120), A.leaf)),
    ('night-drive', 'Night Drive', 'bramble', 'games', 'Racing game', 'Drive until morning. The road never ends.',
     '1.0.2', 5, (), '', ('stick',), 8100000, 'MIT', 3, ((26, 26, 46), (240, 90, 120), (250, 220, 120), A.watch)),
    ('star-hop', 'Star Hop', 'nightsky', 'games', 'Platform game', 'Jump from star to star before they fade.',
     '1.1.0', 7, (), '', (), 2600000, 'MIT', 2, ((26, 35, 88), (250, 240, 200), (140, 180, 255), A.die)),
    ('tiny-tactics', 'Tiny Tactics', 'bramble', 'games', 'Strategy game', 'Six soldiers, one hill, ten turns.',
     '1.1.0', 11, (), '', (), 6200000, 'GPL-3.0-or-later', 4, ((168, 68, 46), (90, 31, 20), (255, 241, 214), A.blocks)),
    ('word-nest', 'Word Nest', 'lumen', 'games', 'Word game', 'Find the words hidden in the letters.',
     '2.2.1', 22, (), '', (), 1100000, 'MIT', 2, ((120, 96, 40), (60, 44, 16), (250, 236, 190), A.book)),
    ('zip-line', 'Zip Line', 'tick', 'games', 'Arcade game', 'Hold on, let go, land on the dot.',
     '1.0.0', 1, (), '', (), 700000, 'MIT', 1, ((40, 120, 110), (20, 50, 48), (220, 250, 240), A.watch)),
    ('page-turner', 'Page Turner', 'amara', 'apps', 'Book reader', 'Read the books on your card, a page at a time.',
     '2.5.0', 25, (('internet', 'To fetch a cover for a book you name'),), 'Books', (), 1400000,
     'GPL-3.0-or-later', 3, ((112, 74, 40), (60, 36, 18), (246, 232, 204), A.book)),
    ('pixel-paint', 'Pixel Paint', 'lumen', 'apps', 'Drawing', 'Draw with the d-pad, one pixel at a time.',
     '1.4.2', 14, (), '', (), 2200000, 'MIT', 3, ((42, 38, 48), (255, 140, 66), (255, 210, 63), A.blocks)),
    ('star-map', 'Star Map', 'nightsky', 'apps', 'Sky chart', 'The night sky over where you are.',
     '1.0.0', 3, (), '', (), 9600000, 'MIT', 2, ((16, 22, 60), (143, 180, 255), (255, 255, 255), A.die)),
    ('lap-timer', 'Lap Timer', 'tick', 'tools', 'Stopwatch', 'Time your laps and keep the best one.',
     '1.2.0', 12, (('rumble', 'At each lap'), ('lights', 'They flash at your best lap')), '', (), 400000,
     'Apache-2.0', 2, ((24, 96, 84), (20, 40, 44), (226, 244, 236), A.watch)),
    ('dice-tray', 'Dice Tray', 'ines', 'tools', 'Dice roller', 'Roll any dice, as many as you need.',
     '1.1.0', 11, (), '', (), 300000, 'MIT', 2, ((150, 40, 50), (40, 24, 28), (248, 240, 226), A.die)),
    ('tuner', 'Tuner', 'tick', 'tools', 'Music tool', 'A reference tone for every string.',
     '1.1.0', 4, (), '', (), 500000, 'Apache-2.0', 1, ((184, 51, 106), (60, 16, 34), (255, 220, 236), A.watch)),
    # The one app that asks for the whole card, and names a card folder too
    ('file-desk', 'File Desk', 'moss', 'tools', 'File manager', 'Copy, move and rename what is on your card.',
     '1.0.0', 6, (('rumble', 'When a long copy ends'), ('card', 'To copy, move and rename your files')), 'Inbox', (),
     600000, 'GPL-3.0-or-later', 2, ((54, 76, 110), (22, 32, 52), (214, 228, 250), A.blocks)),
]
BY_ID = {c[0]: c for c in CATALOG}
SIGN = 'sign 0123456789abcdef ' + 'A' * 85 + 'Q=='
STOP_WHY = 'It sent data it did not say it would.'


# The handhelds an app was tested on, where not the two most are: one that
# no shot's handheld is among, and one alone
TESTED = {'star-map': 'r46h rgb20s', 'dice-tray': 'rgb20s'}


def list_text(seq=12, level=2, only=None, stops=(('moss-quest', 9, STOP_WHY),), left=('old-game',), tested='pixel2 brick'):
    """The kept list, in the catalog's format (src/appcat.h)"""
    out = [f'zyper-catalog 1', f'seq {seq}', f'api {level}']
    n = 0
    for (aid, name, by, kind, what, line, version, build, asks, folder, needs, size, lic, shots, _art) in CATALOG:
        if only is not None and aid not in only:
            continue
        n += 1
        out += [f'app {aid} {build} {version}', f'name {name}', f'by {by}', f'kind {kind}', f'what {what}',
                f'line {line}', 'api 1', 'runtime native']
        out += [f'asks {w} {r}' for (w, r) in asks]
        if folder:
            out.append(f'folder {folder}')
        out += [f'needs {w}' for w in needs]
        digest = hashlib.sha256(aid.encode()).hexdigest()
        out += [f'size {size} {size + size // 3}', f'sha256 {digest}',
                f'url https://apps.example.org/{aid}-{build}.zyper',
                f'icon {digest} 900 https://apps.example.org/{aid}/icon.png']
        out += [f'shot {digest} 9000 https://apps.example.org/{aid}/{k}.png' for k in range(1, shots + 1)]
        out += [f'tested {TESTED.get(aid, tested)}', f'license {lic}', f'source https://git.example.org/{by}/{aid}', 'end-app']
    out += [f'left {x}' for x in left]
    out += [f'stop {i} {b} {why}' for (i, b, why) in stops]
    out += [f'end {n}', SIGN]
    return '\n'.join(out) + '\n'


def window_list(**kw):
    """The kept list with File Desk asking for four things, two of them
    with a reason too long to share its row: with the whole card's sentence
    that is more than a question holds on the 4:3 and the 16:9 canvas, so
    its rows stand in a window (DESIGN.md 11.105)"""
    return list_text(**kw).replace(
        'asks rumble When a long copy ends\n',
        'asks rumble When a long copy ends\n'
        'asks lights They show how far a long copy has come, red to green\n'
        'asks internet To send a file to a computer on your Wi-Fi, when you ask\n')


def scene(path, plate, ink, light, seed):
    """A picture of an app, 640 x 480: its colors in blocks on a 40 x 30
    grid, written as a PNG with no library"""
    w, h, s = 40, 30, 16
    rows = []
    for y in range(h):
        row = b''
        for x in range(w):
            k = (x * 7 + y * 13 + seed * 5) % 23
            c = plate
            if y > 21:
                c = ink
            elif k == 0 or (x + seed * 3) % 11 == 0 and 8 < y < 20:
                c = light
            elif (y + seed) % 9 == 0 and x % 3:
                c = tuple((a + b) // 2 for a, b in zip(plate, light))
            row += bytes(c) * s
        rows.extend([b'\x00' + row] * s)
    raw = zlib.compress(b''.join(rows), 6)

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w * s, h * s, 8, 2, 0, 0, 0))
                     + chunk(b'IDAT', raw) + chunk(b'IEND', b''))


_ART = {}


def art(base, aid):
    """An app's icon and pictures as `zystore art` leaves them"""
    c = BY_ID[aid]
    d = base / 'Apps/.store/art' / aid
    d.mkdir(parents=True, exist_ok=True)
    if aid not in _ART:
        keep = Path(tempfile.gettempdir()) / f'zyperos-store-art-{os.getpid()}' / aid
        keep.mkdir(parents=True, exist_ok=True)
        plate, ink, light, shape = c[14]
        A.icon(keep / 'icon.png', plate, ink, light, shape())
        for k in range(1, c[13] + 1):
            scene(keep / f'{k}.png', plate, ink, light, k)
        _ART[aid] = keep
    for f in _ART[aid].iterdir():
        shutil.copy(f, d / f.name)


def installed(base, aid, version=None, build=None, asks=None, folder=None, from_card=False, about=True, news=''):
    """An app on the card as an install leaves it: its pack, and its
    manifest, icon and texts beside it"""
    c = BY_ID[aid]
    d = base / 'Apps' / aid
    d.mkdir(parents=True, exist_ok=True)
    (d / 'app.zyper').write_bytes(b'\0' * 2048)
    past = time.time() - 600
    os.utime(d / 'app.zyper', (past, past))
    asks = c[8] if asks is None else asks
    folder = c[9] if folder is None else folder
    lines = [f'zyper-pack 1', f'id {aid}', f'name {c[1]}', f'by {c[2]}', f'kind {c[3]}', f'what {c[4]}',
             f'line {c[5]}', f'version {version or c[6]}', f'build {build or c[7]}', 'api 1', 'runtime native',
             'exec bin/aarch64/app', f'license {c[12]}', f'source https://git.example.org/{c[2]}/{aid}']
    lines += [f'asks {w} {r}' for (w, r) in asks]
    if folder:
        lines.append(f'folder {folder}')
    (d / 'zyper.manifest').write_text('\n'.join(lines) + '\n')
    plate, ink, light, shape = c[14]
    A.icon(d / 'icon.png', plate, ink, light, shape())
    if about:
        (d / 'about.txt').write_text(
            f'{c[5]}\n\n{c[1]} is small on purpose: it starts at once, it saves when you leave, and every '
            f'button does one thing. Play a round while the kettle boils.\n\nMade by {c[2]} for ZyperOS, '
            f'with the handheld in hand. Ideas and bug reports are welcome on its page.\n')
    if news:
        (d / 'news.txt').write_text(news)
    if from_card:
        (d / 'from-card').write_bytes(b'')
    return d


def store_files(base, on_card=(), state='', listed=True, pictures=True, status='', **kw):
    """The store's files onto a card: the kept list, the pictures of every
    app, the apps on the card, state-2.txt and the status file"""
    store = base / 'Apps/.store'
    store.mkdir(parents=True, exist_ok=True)
    if listed:
        (store / 'apps-2.txt').write_text(list_text(**kw))
    if pictures:
        for c in CATALOG:
            art(base, c[0])
    for x in on_card:
        if isinstance(x, tuple):
            installed(base, x[0], **x[1])
        else:
            installed(base, x)
    (store / 'state-2.txt').write_text(state)
    if status:
        (store / 'status').write_text(status)


def store_card(base, has='apps store', **kw):
    """A scratch card with the store's files on it, and the environment the
    launcher runs in"""
    env = A.card(base, has)
    store_files(base, **kw)
    return env


# ---- the stand-in for zystore ---------------------------------------------------

STANDIN = r'''#!/usr/bin/env python3
# A stand-in for zystore (tools/store-ui-check.py): the calls written down,
# one status sequence played from plan.json, and what the real one leaves
import json, os, shutil, signal, sys, time
here = os.path.dirname(os.path.abspath(__file__))
args = sys.argv[1:]
card = args[args.index('--card') + 1] if '--card' in args else here
allow = args[args.index('--allow') + 1] if '--allow' in args else None
words = [a for i, a in enumerate(args)
         if not a.startswith('--') and (i == 0 or args[i - 1] not in ('--card', '--allow', '--build', '--folder'))]
cmd, aid = words[0], (words[1] if len(words) > 1 else '')
with open(os.path.join(here, 'worker-profile'), 'a') as p:
    print(cmd, os.environ.get('ZYPEROS_STORE_HAS', '?').replace(' ', '+') or '-', os.environ.get('ZYPEROS_STORE_PIN', ''), file=p)
with open(os.path.join(here, 'zystore.calls'), 'a') as f:
    f.write(' '.join(args[:args.index('--card')] if '--card' in args else args) + '\n')
plan = json.load(open(os.path.join(here, 'plan.json')))
store = os.path.join(card, 'Apps', '.store')
os.makedirs(store, exist_ok=True)
ORDER = ('state', 'cmd', 'id', 'build', 'version', 'seq', 'apps', 'done', 'total', 'files', 'need', 'more',
         'updated', 'waiting', 'message')
EXIT = {'done': 0, 'nothing': 1, 'failed': 2, 'refused': 2, 'needs-system': 2, 'nolist': 2, 'none-yet': 2, 'unknown': 2,
        'running': 2, 'cancelled': 2, 'nostore': 4, 'stopped': 5, 'asks': 6, 'space': 7, 'offline': 8, 'paused': 8}
last = {}
def say(st, end=False):
    st = dict(st, cmd=cmd)
    if aid: st['id'] = aid
    lines = ['%s %s' % (k, st[k]) for k in ORDER if k in st and st[k] != '']
    if not end: lines.append('pid %d' % os.getpid())
    lines.append('time %d' % time.time())
    tmp = os.path.join(store, 'status.%d' % os.getpid())
    open(tmp, 'w').write('\n'.join(lines) + '\n')
    os.replace(tmp, os.path.join(store, 'status'))
    last.clear(); last.update(st)
def term(*_):
    say(dict(last, state='paused'), True); sys.exit(8)
signal.signal(signal.SIGTERM, term)
key = '%s:%s:%s' % (cmd, aid, allow if allow is not None else '')
steps = plan.get(key) or plan.get('%s:%s' % (cmd, aid)) or plan.get(cmd) or [{'state': 'nothing'}]
def whole(path, text):                         # a file written whole, as zystore writes its own
    tmp = '%s.%d' % (path, os.getpid())
    open(tmp, 'w').write(text)
    os.replace(tmp, path)
for i, s in enumerate(steps):
    s = dict(s)
    ms, do, gate, before = s.pop('ms', 0), s.pop('do', None), s.pop('gate', None), s.pop('before', None)
    end = i == len(steps) - 1
    # A copy the check is to see before it has said a word waits here
    while before and not os.path.exists(os.path.join(here, 'gate.' + before)) and os.path.isdir(store):
        time.sleep(0.02)
    # What the real one leaves on the card before it says this step's word,
    # one thing or a list of them, in its order
    for one in (do if isinstance(do, list) else [do] if do else []):
        if one.startswith('copy '):            # copy SRC DEST, DEST under the card
            _, src, dest = one.split(' ', 2)
            dest = os.path.join(card, dest)
            if os.path.isdir(src): shutil.copytree(src, dest, dirs_exist_ok=True)
            else:
                os.makedirs(os.path.dirname(dest), exist_ok=True); shutil.copy(src, dest)
        elif one.startswith('state '):         # state-2.txt's whole text
            whole(os.path.join(store, 'state-2.txt'), one[6:].replace('\\n', '\n'))
    say(s, end)
    # A state the check is to see on its way is held until the check says
    # it saw it (a file it makes), never for a time; the check's card gone,
    # nobody waits
    while gate and not os.path.exists(os.path.join(here, 'gate.' + gate)) and os.path.isdir(store):
        time.sleep(0.02)
    time.sleep(ms / 1000.0)
sys.exit(EXIT.get(steps[-1]['state'], 0))
'''


def replan(base, plan):
    """The stand-in's plan, written whole: a copy the launcher starts by
    itself (a look for pictures) may read it at any moment"""
    write_whole(base / 'plan.json', json.dumps(plan))


def standin(base, plan):
    """The stand-in beside the card, and the environment that names it"""
    p = base / 'zystore'
    p.write_text(STANDIN)
    p.chmod(0o755)
    replan(base, plan)
    calls = base / 'zystore.calls'
    if calls.exists():
        calls.unlink()
    return str(p)


def started(d, what):
    """The copies of zystore the launcher has started for `what` ("install",
    "update lap-timer"), by its own log: the line is written as it starts
    one, so it is there before the stand-in has run a line of its own"""
    return [l[15:] for l in d.text().splitlines() if l.startswith('store: zystore ' + what) and ' ended' not in l]


def ended(d, what, how):
    """The launcher's log once it says the copy of zystore for `what` ended
    as `how` ("no network", "installed"): the try is over, and what the
    page says from then on is what it says of that end"""
    line = f'store: zystore {what} ended: {how}'
    return line in until(d.text, lambda t: line in t, WAIT)


def open_gate(base, name):
    """The stand-in goes on from the state it holds at gate `name`"""
    (base / f'gate.{name}').write_bytes(b'')


def calls(base):
    f = base / 'zystore.calls'
    return [l for l in f.read_text().split('\n') if l] if f.exists() else []


def donor(tmp, aid, **kw):
    """An installed app's folder to copy in at an install's end"""
    d = tmp / 'donors' / (aid + '-' + str(kw.get('version', '')))
    if not d.exists():
        installed(d, aid, **kw)
    return str(d / 'Apps' / aid)


def download(total, do=None, ms=20, gate=None, state=None):
    """An install's states to its end: the bytes coming, the check, into
    place, done. `gate`: the first of them held until the walk has seen it
    (open_gate). `state`: state-2.txt's text as this end leaves it, written
    before the last word as zystore writes it (store/main.c: state_write,
    then say "done"), where the app had a line there"""
    steps = [{'state': 'downloading', 'done': total * k // 4, 'total': total, 'ms': ms} for k in range(1, 5)]
    if gate:
        steps[0]['gate'] = gate
    steps += [{'state': 'verifying', 'done': total, 'total': total, 'ms': ms},
              {'state': 'installing', 'done': total, 'total': total, 'ms': ms}]
    last = {'state': 'done', 'done': total, 'total': total, 'message': 'installed'}
    last['do'] = ([do] if do else []) + ([f'state {state}'] if state is not None else [])
    return steps + [last]


# ---- the checks -------------------------------------------------------------

def open_store(d):
    """From the home to the store's front"""
    check(d.to_system('APPS'), f'{d.name}: Apps is on the home')
    d.tap('a')
    until(d.state, lambda s: s.get('screen') == 'games')
    check(d.to_entry('Get Apps'), f'{d.name}: the shelf has Get Apps')
    d.tap('a')
    return until(d.state, lambda s: str(s.get('screen', '')).startswith('store'), WAIT)


def favorite(base, aid):
    """Whether the app is a favorite, by the card's library"""
    with closing(sqlite3.connect(base / 'shared/.zyperos/library.db', timeout=5)) as db:
        return db.execute('SELECT 1 FROM settings WHERE key = ?', (f'fav.APPS\t{aid}',)).fetchone() is not None


def tab(d):
    return str(d.state().get('screen', ''))[6:]


def rows(d):
    """The rows of the tab that is on, by walking it once round"""
    names, first = [], None
    for _ in range(40):
        st = d.state()
        if not str(st.get('screen', '')).startswith('store') or not st.get('focus'):
            break
        if first is None:
            first = st['focus']
        elif st['focus'] == first:
            break
        names.append(st['focus'])
        was = st['focus']
        d.tap('down')
        # the press's frames are drawn: a list of one row stays where it is
        if d.state().get('focus') == was:
            break
    return names


def to_row(d, name):
    for _ in range(40):
        if d.state().get('focus') == name:
            return True
        was = d.state().get('focus')
        d.tap('down')
        if d.state().get('focus') == was:
            break
    return d.state().get('focus') == name


def to_tab(d, name):
    for _ in range(5):
        if tab(d) == name:
            return True
        was = tab(d)
        d.tap('r1')
        until(lambda: tab(d), lambda t: t != was, WAIT)
    return tab(d) == name


GAMES = [c[1] for c in CATALOG if c[3] == 'games']


def looks(base):
    """The apps of each look for pictures that zystore was asked for"""
    return [c.split()[1:] for c in calls(base) if c.startswith('art ')]


def seen(d, color):
    """How much of the screen is of `color`: a part of an app's own drawing
    that nothing else on the page has"""
    d.frames()
    f = d.base / 'seen.png'
    A.ask(d.sock, f'shot {f}')
    w, h, bpp, lines = png_pixels(f)
    return sum(all(abs(l[x + k] - color[k]) <= 2 for k in range(3)) for l in lines for x in range(0, w * bpp, bpp))


def part_pictures(tmp):
    # A picture is on the screen as its file comes, not when the look ends
    base = tmp / 'pictures'
    env = store_card(base, pictures=False)
    kept = tmp / 'pictures-kept'
    for aid in ('block-drop', 'gem-cave'):
        art(kept, aid)
    from_, to = kept / 'Apps/.store/art', 'Apps/.store/art'
    env['ZYPEROS_ZYSTORE'] = standin(base, {'refresh': [{'state': 'nothing', 'seq': 12, 'apps': 16}], 'art': [{'state': 'nothing'}], 'art:block-drop': [
        {'state': 'fetching', 'files': '0 21', 'gate': 'none'},
        {'state': 'fetching', 'files': '2 21', 'gate': 'icons',
         'do': [f'copy {from_}/{x}/icon.png {to}/{x}/icon.png' for x in ('block-drop', 'gem-cave')]},
        {'state': 'fetching', 'files': '3 21', 'gate': 'one', 'do': f'copy {from_}/block-drop/1.png {to}/block-drop/1.png'},
        {'state': 'done', 'files': '3 21'}]})
    block, gem = BY_ID['block-drop'][14][0], BY_ID['gem-cave'][14][0]
    d = Desk(base, env, 'pictures')
    if d.up:
        open_store(d)
        got = until(lambda: looks(base), lambda c: c, WAIT)
        check(got == [['block-drop', 'gem-cave', 'hop-frog', 'moss-quest', 'star-hop']],
              f'one zystore is asked for the app under the cursor and the ones round it, the cursor\'s first ({got})')
        none = (seen(d, block), seen(d, gem))
        open_gate(base, 'none')
        icons = until(lambda: (seen(d, block), seen(d, gem)), lambda n: n[0] > none[0] and n[1] > none[1], WAIT)
        check(icons[0] > none[0] and icons[1] > none[1] and not (base / 'gate.icons').exists(),
              f'two icons came and the look goes on: both are on the screen ({none}, {icons})')
        open_gate(base, 'icons')
        one = until(lambda: seen(d, block), lambda n: n > icons[0] * 2, WAIT)
        check(one > icons[0] * 2 and not (base / 'gate.one').exists(),
              f'its first picture came and the look goes on: it is on the screen ({icons[0]}, {one})')
        # The next row is of the same look: nothing is stopped for it. One
        # the look has nothing of is in front of the player now
        d.tap('down')
        check(to_row(d, 'Star Hop') and len(looks(base)) == 1 and 'told to stop' not in d.text(),
              'a row that the look has already: it goes on')
        d.tap('down')
        got = until(lambda: looks(base), lambda c: len(c) > 1, WAIT)
        check(len(got) == 2 and got[1][0] == 'tiny-tactics' and 'store: zystore art told to stop for art tiny-tactics' in d.text(),
              f'a row that it has nothing of: that app is asked for now ({got[1:]})')
    d.end()
    # A look that an install stopped goes on after it
    base = tmp / 'pictures-install'
    env = store_card(base, pictures=False)
    env['ZYPEROS_ZYSTORE'] = standin(base, {'refresh': [{'state': 'nothing', 'seq': 12, 'apps': 16}], 'art': [
        {'state': 'fetching', 'files': '0 21', 'gate': 'never'}], 'install': download(900000, f'copy {donor(tmp, "hop-frog")} Apps/hop-frog')})
    d = Desk(base, env, 'pictures-install')
    if d.up:
        open_store(d)
        until(lambda: looks(base), lambda c: c, WAIT)
        to_row(d, 'Hop Frog')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'app hop-frog', WAIT)
        d.tap('a')
        got = until(lambda: calls(base), lambda c: len(c) > 3, WAIT)
        check([c.split()[0] for c in got] == ['refresh', 'art', 'install', 'art'] and got[1] == got[3],
              f'pictures stopped for an install are asked for again after it ({[c.split()[0] for c in got]})')
        open_gate(base, 'never')
    d.end()


def part_tabs(tmp):
    # The store opens on the first tab that has something, and stays there
    # when a newer list has something before it
    base = tmp / 'tabs'
    env = store_card(base, pictures=False, only=('pixel-paint', 'lap-timer'), stops=())
    keep = tmp / 'list-with-games.txt'
    keep.write_text(list_text(seq=13))
    env['ZYPEROS_ZYSTORE'] = standin(base, {'art': [{'state': 'nothing'}], 'refresh': [
        {'state': 'refreshing', 'gate': 'list'},
        {'state': 'done', 'seq': 13, 'apps': 16, 'do': f'copy {keep} Apps/.store/apps-2.txt'}]})
    d = Desk(base, env, 'tabs')
    if d.up:
        open_store(d)
        st = until(d.state, lambda s: s.get('screen') not in ('games', 'store loading'), WAIT)
        check(st.get('screen') == 'store Apps' and st.get('focus') == 'Pixel Paint',
              f'no game in the list: the store opens on Apps ({st.get("screen")}, {st.get("focus")})')
        open_gate(base, 'list')
        ended(d, 'refresh', 'done')
        until(lambda: rows(d), lambda r: len(r) == 3, WAIT)
        st = d.state()
        check(st.get('screen') == 'store Apps', f'a newer list with games: the player\'s tab stays ({st.get("screen")})')
        d.tap('l1')
        check(until(lambda: tab(d), lambda t: t == 'Games', WAIT) == 'Games' and len(rows(d)) > 3, 'and they are one tab to the left')
    d.end()


def part_network(tmp):
    # A look with no network is made again when one comes: by the lease that
    # is written, once each, and never by a clock
    base = tmp / 'network'
    env = store_card(base, listed=False, pictures=False)
    route = base / 'route'
    way = 'Iface\tDestination\tGateway\nwlan0 00000000 0101A8C0 0003 0 0 0\n'
    route.write_text(way)
    env['ZYPEROS_DESK_ROUTE'] = str(route)
    keep = tmp / 'list-that-came.txt'
    keep.write_text(list_text())
    offline = [{'state': 'offline', 'message': 'no network (Could not resolve host: github.com)'}]
    env['ZYPEROS_ZYSTORE'] = standin(base, {'refresh': offline, 'art': [{'state': 'nothing'}]})

    def asked():
        return sum(c == 'refresh' for c in calls(base))
    d = Desk(base, env, 'network')
    if d.up:
        open_store(d)
        st = until(d.state, lambda s: s.get('screen') == 'store offline', WAIT)
        check(st.get('screen') == 'store offline' and asked() == 1, f'an address and no name server yet: no network, and asked once ({asked()})')
        d.frames(4)
        check(asked() == 1, f'the same lease still: not asked again ({asked()})')
        route.write_text(way)
        until(asked, lambda n: n > 1, WAIT)
        ended(d, 'refresh', 'no network')
        d.frames(4)
        check(asked() == 2, f'the lease is written again: asked once more ({asked()})')
        route.write_text('')
        d.frames(4)
        check(asked() == 2, f'the network gone: not asked ({asked()})')
        replan(base, {'art': [{'state': 'nothing'}], 'refresh': [
            {'state': 'done', 'seq': 12, 'apps': 16, 'do': f'copy {keep} Apps/.store/apps-2.txt'}]})
        route.write_text(way)
        st = until(d.state, lambda s: s.get('screen') == 'store Games', WAIT)
        check(st.get('screen') == 'store Games' and asked() == 3, f'and back: the list comes with no press ({st.get("screen")}, {asked()})')
    d.end()


def part_front(tmp):
    # 1. The store opens on the kept list, asks for a new one; the tabs
    base = tmp / 'front'
    env = store_card(base, on_card=('dice-tray', ('lap-timer', dict(version='1.1.0', build=11, asks=(('rumble', 'At each lap'),))),
                                    ('moss-quest', dict(version='0.9.3', build=9))),
                     state=f'lap-timer update 1.2.0\nmoss-quest stopped {STOP_WHY}\n')
    env['ZYPEROS_ZYSTORE'] = standin(base, {'refresh': [{'state': 'refreshing', 'ms': 150},
                                                        {'state': 'nothing', 'seq': 12, 'apps': 16}],
                                            'art': [{'state': 'nothing'}]})
    d = Desk(base, env, 'front')
    if d.up:
        st = open_store(d)
        check(st.get('screen') == 'store Games', f'A on Get Apps opens the store on Games ({st.get("screen")})')
        got = until(lambda: calls(base), lambda c: 'refresh' in c, WAIT)
        check('refresh' in got, f'and zystore is asked for a new list ({got[:3]})')
        check('store: opened' in d.text(), 'the log says the store opened')
        names = rows(d)
        want = [n for n in GAMES if n not in ('Night Drive',)]
        check(names == want, f'Games lists the games of the list, in its order, without the one that needs a stick ({names})')
        seen = []
        for _ in range(4):
            was = tab(d)
            d.tap('r1')
            seen.append(until(lambda: tab(d), lambda t: t != was, WAIT))
        check(seen == ['Apps', 'Tools', 'Installed', 'Games'], f'R1 turns the tabs and goes round ({seen})')
        d.tap('l1')
        now = until(lambda: tab(d), lambda t: t != 'Games', WAIT)
        check(now == 'Installed', f'L1 from the first is the last ({now})')
        names = rows(d)
        check(names == ['Dice Tray', 'Lap Timer', 'Moss Quest'], f'Installed lists what is on the card ({names})')
        to_tab(d, 'Apps')
        check(rows(d) == ['Page Turner', 'Pixel Paint', 'Star Map'], 'Apps lists the apps')
        to_tab(d, 'Tools')
        check(rows(d) == ['Lap Timer', 'Dice Tray', 'Tuner', 'File Desk'], 'Tools lists the tools')
        # an app's page, and back
        to_tab(d, 'Games')
        check(to_row(d, 'Hop Frog'), 'the list reaches Hop Frog')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'app hop-frog', WAIT)
        check(st.get('screen') == 'app hop-frog' and st.get('focus') == 'Install',
              f'A on a row opens its page, its button Install ({st.get("screen")}, {st.get("focus")})')
        got = until(lambda: looks(base), lambda c: any('hop-frog' in x for x in c), WAIT)
        check(any('hop-frog' in x for x in got), 'and its pictures are asked of zystore')
        d.tap('b')
        st = until(d.state, lambda s: str(s.get('screen', '')).startswith('store'), WAIT)
        check(st.get('screen') == 'store Games' and st.get('focus') == 'Hop Frog', 'B is back on its row')
        # X is Details: an app that is not on the card has none
        d.tap('x')
        d.frames()
        st = d.state()
        check(st.get('screen') == 'store Games' and st.get('focus') == 'Hop Frog',
              f'X on an app that is not on the card opens nothing ({st.get("screen")}, {st.get("focus")})')
        to_tab(d, 'Installed')
        check(to_row(d, 'Lap Timer'), 'Installed reaches Lap Timer')
        d.tap('x')
        st = until(d.state, lambda s: s.get('screen') == 'Lap Timer', WAIT)
        check(st.get('screen') == 'Lap Timer' and st.get('focus') == 'Favorite',
              f'X on an app that is on the card opens its Details over the list, on Favorite ({st.get("screen")}, {st.get("focus")})')
        d.tap('y')
        d.frames()
        check(until(lambda: favorite(base, 'lap-timer'), lambda f: f, WAIT), 'Y in it marks it a favorite')
        d.tap('a')
        check(until(lambda: not favorite(base, 'lap-timer'), lambda f: f, WAIT), 'A on Favorite takes the mark off')
        d.tap('down')
        until(d.state, lambda s: s.get('focus') == 'Open', WAIT)
        d.tap('y')
        st = until(d.state, lambda s: s.get('focus') == 'Favorite', WAIT)
        check(until(lambda: favorite(base, 'lap-timer'), lambda f: f, WAIT) and st.get('focus') == 'Favorite',
              f'Y from another row marks it, the cursor on Favorite ({st.get("focus")})')
        d.tap('down')
        st = until(d.state, lambda s: s.get('focus') == 'Open', WAIT)
        check(st.get('focus') == 'Open', f'its next row is Open, since an update waits ({st.get("focus")})')
        d.tap('x')
        st = until(d.state, lambda s: s.get('screen') == 'store Installed', WAIT)
        check(st.get('screen') == 'store Installed' and st.get('focus') == 'Lap Timer',
              f'X closes it, back on its row ({st.get("screen")}, {st.get("focus")})')
        to_tab(d, 'Games')
        check(to_row(d, 'Hop Frog'), 'the list reaches Hop Frog again')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'app hop-frog', WAIT)
        # MENU on a page is one press out of the store, not one step back
        d.tap('menu')
        st = until(d.state, lambda s: s.get('screen') == 'games', WAIT)
        check(st.get('screen') == 'games' and st.get('focus') == 'Get Apps',
              f'MENU on an app\'s page closes the store too: the shelf, on Get Apps ({st.get("screen")}, {st.get("focus")})')
        d.tap('a')
        until(d.state, lambda s: str(s.get('screen', '')).startswith('store'), WAIT)
        d.tap('b')
        st = until(d.state, lambda s: s.get('screen') == 'games', WAIT)
        check(st.get('screen') == 'games' and st.get('focus') == 'Get Apps', 'and B from the list is the shelf, on Get Apps')
    d.end()


def part_sticks(tmp):
    # 1b. A handheld with sticks is offered the app that needs one
    base = tmp / 'sticks'
    env = store_card(base)
    env['ZYPEROS_ZYSTORE'] = standin(base, {'refresh': [{'state': 'nothing'}]})
    sticks = [f.stem for f in (ROOT / 'sdk/facts').glob('*.txt') if '\nstick ' in '\n' + f.read_text()]
    if 'r36s' in sticks:
        d = Desk(base, env, 'sticks')
        d.end()
        e = dict(env, ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(d.sock))
        e.pop('ZYPEROS_HEADLESS', None)
        log = open(base / 'r36s.log', 'w')
        p = subprocess.Popen([str(BINARY), '--device', 'r36s'], env=e, stdout=log, stderr=subprocess.STDOUT)
        d.p, d.log, d.logpath, d.name = p, log, base / 'r36s.log', 'sticks, as an R36S'
        d.rise()
        if d.up:
            open_store(d)
            check('Night Drive' in rows(d), 'a handheld with sticks is offered the app that needs one')
            profile = base / 'worker-profile'
            check(until(lambda: profile.exists() and 'refresh stick ' in profile.read_text(), bool, WAIT),
                  'the R36S refresh worker gets the stick capability')
        d.end()


def part_get(tmp):
    # 2. Get: the question, its words, the page to Open
    base = tmp / 'get'
    env = store_card(base)
    plan = {'refresh': [{'state': 'nothing'}], 'art': [{'state': 'nothing'}],
            'install:block-drop': download(1800000, f'copy {donor(tmp, "block-drop")} Apps/block-drop', gate='ring'),
            'install:hop-frog': download(900000, f'copy {donor(tmp, "hop-frog")} Apps/hop-frog')}
    env['ZYPEROS_ZYSTORE'] = standin(base, plan)
    d = Desk(base, env, 'get')
    if d.up:
        open_store(d)
        check(to_row(d, 'Block Drop'), 'the list reaches Block Drop')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'app block-drop', WAIT)
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'Install App', WAIT)
        check(st.get('screen') == 'Install App' and st.get('focus') == 'Cancel',
              f'Get on an app that asks for something asks Install App, the cursor on Cancel ({st.get("screen")}, {st.get("focus")})')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'app block-drop', WAIT)
        d.frames()
        check(not started(d, 'install') and not any(c.startswith('install') for c in calls(base)) and
              st.get('focus') == 'Install', 'Cancel installs nothing')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'Install App', WAIT)
        d.tap('right')
        d.tap('a')
        got = until(lambda: calls(base), lambda c: any(x.startswith('install') for x in c), WAIT)
        expected = 'install video ' + hashlib.sha256(b'block-drop').hexdigest()
        check(expected in (base / 'worker-profile').read_text().splitlines(),
              'the Pixel 2 install worker gets what it has, video and no stick, and the digest the player saw')
        check('install block-drop --allow rumble lights --build 32' in got,
              f'Install passes exactly the rows it showed, and the build they were for '
              f'({[c for c in got if c.startswith("install")]})')
        st = until(d.state, lambda s: str(s.get('focus', '')).endswith('%'), WAIT)
        check(str(st.get('focus', '')).endswith('%'), f'the button is the ring with its percent ({st.get("focus")})')
        open_gate(base, 'ring')
        st = until(d.state, lambda s: s.get('focus') == 'Open', WAIT)
        check(st.get('focus') == 'Open', f'and Open when it is on the card ({st.get("focus")})')
        check((base / 'Apps/block-drop/app.zyper').exists(), 'the app is on the card')
        d.tap('b')
        until(d.state, lambda s: str(s.get('screen', '')).startswith('store'), WAIT)
        to_tab(d, 'Installed')
        check('Block Drop' in rows(d), 'and on Installed')
        # an app that asks for nothing: no question
        to_tab(d, 'Games')
        check(to_row(d, 'Hop Frog'), 'the list reaches Hop Frog')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'app hop-frog', WAIT)
        d.tap('a')
        got = until(lambda: calls(base), lambda c: any(x.startswith('install hop-frog') for x in c), WAIT)
        check('install hop-frog --allow  --build 13' in got,
              f'an app that asks for nothing installs with no question, and no word ({[c for c in got if "hop-frog" in c]})')
        st = until(d.state, lambda s: s.get('focus') == 'Open', WAIT)
        check(st.get('focus') == 'Open', 'its page follows it to Open')
        # Open starts it as the shelf does
        d.tap('a')
        try:
            d.p.wait(timeout=WAIT)
        except subprocess.TimeoutExpired:
            pass
        req = base / 'flags/zyperos_app'
        check(not d.running() and req.exists() and req.read_text().split('\t')[0] == 'hop-frog',
              'Open hands the app to launch.sh, as A on the shelf does')
        check((base / 'flags/zyperos_port_return').exists() and
              (base / 'ZyperOS/.last').read_text().split('\n')[:2] == ['APPS', 'hop-frog'],
              'and the shelf comes back on it')
    d.end()


def part_more(tmp):
    # 3. An update that asks for more
    base = tmp / 'more'
    env = store_card(base, on_card=(('lap-timer', dict(version='1.1.0', build=11, asks=(('rumble', 'At each lap'),))),),
                     state='lap-timer update 1.2.0\n')
    plan = {'refresh': [{'state': 'nothing'}], 'art': [{'state': 'nothing'}],
            'update:lap-timer:': [{'state': 'asks', 'build': 12, 'version': '1.2.0', 'more': 'lights',
                                   'message': 'build 12 asks for more: lights'}],
            # the update in place, and state-2.txt with no line for it any more
            'update:lap-timer:lights': download(400000, f'copy {donor(tmp, "lap-timer")} Apps/lap-timer', state='')}
    env['ZYPEROS_ZYSTORE'] = standin(base, plan)
    d = Desk(base, env, 'more')
    if d.up:
        open_store(d)
        to_tab(d, 'Installed')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'app lap-timer', WAIT)
        check(st.get('focus') == 'Update', f'an app with a newer version: its button says Update ({st.get("focus")})')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'Update App', WAIT)
        check(st.get('screen') == 'Update App' and st.get('focus') == 'Not Now',
              f'it asks for more (status 6): Update App, the cursor on Not Now ({st.get("screen")}, {st.get("focus")})')
        check('update lap-timer --allow  --build 12' in calls(base),
              f'the first ask passes no word, and names the build the page shows '
              f'({[c for c in calls(base) if c.startswith("update")]})')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'app lap-timer', WAIT)
        d.frames()
        check(st.get('focus') == 'Update' and not any('lights' in c for c in started(d, 'update') + calls(base)),
              'Not Now keeps the version on the card')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'Update App', WAIT)
        d.tap('right')
        d.tap('a')
        got = until(lambda: calls(base), lambda c: 'update lap-timer --allow lights --build 12' in c, WAIT)
        check('update lap-timer --allow lights --build 12' in got,
              f'Update passes the row it showed alone ({[c for c in got if c.startswith("update")]})')
        st = until(d.state, lambda s: s.get('focus') == 'Open', WAIT)
        check(st.get('focus') == 'Open', f'and the page follows it to Open ({st.get("focus")})')
    d.end()


def part_offline(tmp):
    # 4. No list and no network; Try Again; then a list
    base = tmp / 'offline'
    env = store_card(base, listed=False, pictures=False)
    plan = {'refresh': [{'state': 'refreshing', 'ms': 100}, {'state': 'offline', 'message': 'no network'}]}
    env['ZYPEROS_ZYSTORE'] = standin(base, plan)
    d = Desk(base, env, 'offline')
    if d.up:
        st = open_store(d)
        st = until(d.state, lambda s: s.get('screen') == 'store offline', WAIT)
        check(st.get('screen') == 'store offline', f'no list and no network: the page says so ({st.get("screen")})')
        keep = tmp / 'list-to-keep.txt'
        keep.write_text(list_text())
        replan(base, {'refresh': [
            {'state': 'refreshing', 'ms': 100},
            {'state': 'done', 'seq': 12, 'apps': 16, 'do': f'copy {keep} Apps/.store/apps-2.txt'}]})
        n = len(calls(base))
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'store Games', WAIT)
        check(len(calls(base)) > n and st.get('screen') == 'store Games',
              f'Try Again asks again, and the list that came is shown ({st.get("screen")})')
    d.end()


def part_states(tmp):
    # 5. A system with no store; a list that needs a newer ZyperOS; one refused;
    # a catalog that answered and has no list yet (a release before the
    # store's first list: a calm page, and no word of a fault)
    # (a look that failed for another reason is said as no network where the
    # launcher finds none, which a computer in a check has not: its words
    # are in the pictures)
    for name, state, want in (('nostore', 'nostore', 'store nostore'), ('newer', 'needs-system', 'store needs-system'),
                              ('refused', 'refused', 'store refused'), ('noneyet', 'none-yet', 'store none-yet')):
        base = tmp / name
        env = store_card(base, listed=name == 'nostore', pictures=False)
        env['ZYPEROS_ZYSTORE'] = standin(base, {'refresh': [{'state': state, 'message': 'said by the check'}]})
        d = Desk(base, env, name)
        if d.up:
            open_store(d)
            st = until(d.state, lambda s: s.get('screen') == want, WAIT)
            check(st.get('screen') == want, f'zystore refresh ends {state}: the page says it ({st.get("screen")})')
        d.end()
    # ...and that page is only a handheld's that never had a list. One that
    # keeps a list, whose catalog then answers that it has none (a fault of
    # the catalog's, an address that moved), shows the list it last had,
    # with what is installed
    base = tmp / 'noneyet-kept'
    env = store_card(base, on_card=ON_CARD, state=STATE)
    env['ZYPEROS_ZYSTORE'] = standin(base, {'refresh': [{'state': 'none-yet', 'message': 'said by the check'}],
                                            'art': [{'state': 'nothing'}]})
    d = Desk(base, env, 'noneyet-kept')
    if d.up:
        open_store(d)
        end = time.time() + WAIT
        while time.time() < end and not any(c.startswith('refresh') for c in calls(base)):
            time.sleep(0.05)
        asked = any(c.startswith('refresh') for c in calls(base))
        time.sleep(0.5)
        st = d.state()
        check(asked and st.get('screen') == 'store Games',
              f'a kept list and a catalog that then has none: the kept list is shown, not "Nothing here yet" ({st.get("screen")}, asked: {asked})')
        # The stand-in records a call before it writes the result. Both
        # refresh and the queued artwork lookup can still change the frame.
        check(ended(d, 'refresh', 'said by the check'), 'the empty refresh ended')
        check(ended(d, 'art block-drop', 'done'), 'the first row artwork lookup ended')
        # The list with nothing moving on it, and then an app's page: a frame
        # a second (src/pace.h's heartbeat) and no more, so three take over a
        # second. Every pass drew before, three in 0.05 s. A slow computer
        # only makes it longer
        for where in ('the list', 'an app\'s page'):
            time.sleep(1.5)
            began = time.time()
            d.frames(3)
            took = time.time() - began
            check(took > 1.0, f'{where} at rest draws once a second: three frames took {took:.1f} s')
            if where == 'the list':
                d.tap('a')
                until(d.state, lambda s: str(s.get('screen')).startswith('app '), WAIT)
        # back from the app's page, where L1 and R1 turn no tab
        d.tap('b')
        until(d.state, lambda s: s.get('screen') == 'store Games', WAIT)
        d.tap('r1'); d.tap('r1'); d.tap('r1')
        st = until(d.state, lambda s: s.get('screen') == 'store Installed', WAIT)
        check(st.get('screen') == 'store Installed' and bool(st.get('focus')),
              f'...and Installed lists what is on the card ({st.get("screen")}, on {st.get("focus")})')
    d.end()


def part_space(tmp):
    # 6. A full card; a download cut by the network, going on by itself
    base = tmp / 'space'
    env = store_card(base)
    plan = {'refresh': [{'state': 'nothing'}], 'art': [{'state': 'nothing'}],
            'install:hop-frog': [{'state': 'space', 'need': 200900000, 'message': 'it needs 200900000 bytes free'}],
            # the copy held before its first word, until the walk has looked
            'install:zip-line': [{'state': 'downloading', 'done': 200000, 'total': 700000, 'ms': 150, 'before': 'begin'},
                                 {'state': 'offline', 'done': 200000, 'total': 700000, 'message': 'no network'}]}
    env['ZYPEROS_ZYSTORE'] = standin(base, plan)
    d = Desk(base, env, 'space')
    if d.up:
        open_store(d)
        check(to_row(d, 'Hop Frog'), 'the list reaches Hop Frog')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'app hop-frog', WAIT)
        d.tap('a')
        log = until(d.text, lambda t: 'zystore install hop-frog ended' in t, WAIT)
        st = d.state()
        check('zystore install hop-frog ended: it needs 200900000 bytes free' in log and st.get('focus') == 'Install',
              f'a card with no room: the try ends, and the button is Get again ({st.get("focus")})')
        check(not (base / 'Apps/hop-frog').exists(), 'nothing of it is on the card')
        d.tap('b')
        until(d.state, lambda s: str(s.get('screen', '')).startswith('store'), WAIT)
        check(to_row(d, 'Zip Line'), 'the list reaches Zip Line')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'app zip-line', WAIT)
        d.tap('a')
        # Asked for, started, and not a word said yet (the stand-in is held
        # before its first): the ring at nothing. Paused is a download
        # that waits for the network, and this one has not begun
        until(lambda: started(d, 'install zip-line'), lambda s: s, WAIT)
        d.frames()
        st = d.state()
        check(st.get('focus') == '0%', f'asked for and not begun: the ring at nothing, never Paused ({st.get("focus")})')
        open_gate(base, 'begin')
        # Its end, then the word: the try is over, cut by the network
        cut = ended(d, 'install zip-line', 'no network')
        st = until(d.state, lambda s: s.get('focus') == 'Paused', WAIT)
        check(cut and st.get('focus') == 'Paused', f'a download cut by the network: Paused ({st.get("focus")})')
        replan(base, dict(plan, **{
            'install:zip-line': download(700000, f'copy {donor(tmp, "zip-line")} Apps/zip-line', gate='again')}))
        d.tap('a')
        # asked to go on: the ring again, from the bytes it has, and Paused no more
        st = until(d.state, lambda s: str(s.get('focus', '')).endswith('%'), WAIT)
        check(str(st.get('focus', '')).endswith('%'), f'A on Paused: it goes on, the ring again ({st.get("focus")})')
        open_gate(base, 'again')
        st = until(d.state, lambda s: s.get('focus') == 'Open', WAIT)
        check(st.get('focus') == 'Open' and len([c for c in calls(base) if c.startswith('install zip-line')]) == 2,
              f'asked again, it goes on to Open ({st.get("focus")})')
    d.end()


def part_yes(tmp):
    # 6b. A yes is for the rows that were seen, of the record they were made
    # from: never a wider set, never another record's
    base = tmp / 'yes'
    env = store_card(base, on_card=(('lap-timer', dict(version='1.1.0', build=11, asks=(('rumble', 'At each lap'),))),),
                     state='lap-timer update 1.2.0\n')
    kept = base / 'Apps/.store/apps-2.txt'
    plan = {'refresh': [{'state': 'nothing'}], 'art': [{'state': 'nothing'}],
            'install:page-turner': download(1400000, f'copy {donor(tmp, "page-turner")} Apps/page-turner'),
            # zystore names a thing the list's record has no row for
            'update:lap-timer': [{'state': 'asks', 'build': 12, 'version': '1.2.0', 'more': 'lights internet',
                                  'message': 'build 12 asks for more: lights internet'}],
            'install:block-drop': [{'state': 'downloading', 'done': 200000, 'total': 1800000, 'ms': 100},
                                   {'state': 'offline', 'done': 200000, 'total': 1800000, 'message': 'no network'}]}
    env['ZYPEROS_ZYSTORE'] = standin(base, plan)

    def relist(text):
        """Another list in the kept one's place, as a refresh leaves it: its
        file's time moved on"""
        kept.write_text(text)
        later = time.time() + 5
        os.utime(kept, (later, later))

    d = Desk(base, env, 'yes')
    if d.up:
        open_store(d)
        to_tab(d, 'Apps')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'app page-turner', WAIT)
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'Install App', WAIT)
        d.tap('right')
        d.tap('a')
        got = until(lambda: calls(base), lambda c: any(x.startswith('install page-turner') for x in c), WAIT)
        check('install page-turner --allow internet folder --build 25 --folder Books' in got,
              f'a card folder: the yes names the folder with the build ({[c for c in got if c.startswith("install")]})')
        until(d.state, lambda s: s.get('focus') == 'Open', WAIT)
        d.tap('b')
        until(d.state, lambda s: str(s.get('screen', '')).startswith('store'), WAIT)
        # a status wider than the record: no question with it, nothing granted
        to_tab(d, 'Installed')
        check(to_row(d, 'Lap Timer'), 'Installed reaches Lap Timer')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'app lap-timer', WAIT)
        d.tap('a')
        log = until(d.text, lambda t: 'lap-timer: zystore\'s answer is not about the record the list has; nothing granted' in t, WAIT)
        ups = [c for c in calls(base) if c.startswith('update lap-timer')]
        st = d.state()
        check('nothing granted' in log and st.get('screen') == 'app lap-timer' and st.get('focus') == 'Update',
              f'zystore names a thing the record has no row for: no question is put ({st.get("screen")}, {st.get("focus")})')
        check(ups == ['update lap-timer --allow  --build 12'] * 3,
              f'the list is read again and zystore asked again, twice, and no word is ever passed ({ups})')
        # the list changes while the question is up
        d.tap('b')
        until(d.state, lambda s: str(s.get('screen', '')).startswith('store'), WAIT)
        to_tab(d, 'Games')
        check(to_row(d, 'Block Drop'), 'Games reaches Block Drop')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'app block-drop', WAIT)
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'Install App', WAIT)
        relist(list_text().replace('app block-drop 32 3.2.0', 'app block-drop 33 3.3.0')
               .replace('asks lights They count your lines\n', 'asks lights They count your lines\nasks internet To post your score\n'))
        d.tap('right')
        st = until(d.state, lambda s: s.get('focus') == 'Install', WAIT)
        d.tap('a')
        # the question that comes again is the same heading, its cursor
        # back where every question starts
        st = until(d.state, lambda s: s.get('screen') == 'Install App' and s.get('focus') == 'Cancel', WAIT)
        d.frames()
        check(st.get('screen') == 'Install App' and st.get('focus') == 'Cancel' and
              not started(d, 'install block-drop') and not any(c.startswith('install block-drop') for c in calls(base)),
              f'the list changed while the question was up: Install grants nothing, and the question is put again '
              f'({st.get("screen")}, {st.get("focus")})')
        # three rows and the rule over the answers are taller than the 4:3
        # panel: the last row is behind Next
        d.tap('right')
        st = until(d.state, lambda s: s.get('focus') in ('Next', 'Install'), WAIT)
        presses = read_on(d)
        check(st.get('focus') == 'Next' and presses == 1 and d.state().get('focus') == 'Install' and
              not any(c.startswith('install block-drop') for c in calls(base)),
              f'its third row is behind Next, and reading on to it installs nothing ({st.get("focus")}, {presses} presses, '
              f'{d.state().get("focus")})')
        d.tap('a')
        got = until(lambda: calls(base), lambda c: any(x.startswith('install block-drop') for x in c), WAIT)
        check([c for c in got if c.startswith('install block-drop')] ==
              ['install block-drop --allow rumble lights internet --build 33'],
              f'and its yes is for the new record\'s rows and build ({[c for c in got if c.startswith("install block-drop")]})')
        # that install waits for the network; the list changes; A does not replay the yes
        cut = ended(d, 'install block-drop', 'no network')
        st = until(d.state, lambda s: s.get('focus') == 'Paused', WAIT)
        check(cut and st.get('focus') == 'Paused', 'that install is cut by the network: Paused')
        relist(list_text().replace('app block-drop 32 3.2.0', 'app block-drop 34 3.4.0'))
        def installs():      # (a look for pictures may come between: only what installs counts)
            return [c for c in calls(base) if c.startswith('install block-drop')]
        n = len(installs())
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'Install App', WAIT)
        check(st.get('screen') == 'Install App' and len(installs()) == n and
              'no longer waits: the yes it had was for another record' in d.text(),
              f'the record is another when A asks it to go on: the yes it had is dropped, and the question comes again '
              f'({st.get("screen")})')
        d.tap('right')
        d.tap('a')
        got = until(installs, lambda c: len(c) > n, WAIT)
        check(got[-1] == 'install block-drop --allow rumble lights --build 34',
              f'and the new yes is for the record as it is now ({got[-1]})')
    d.end()


def read_on(d):
    """In a question whose rows stand in a window: A on Next until the right
    answer reads another word (it installs nothing); the presses"""
    n = 0
    while n < 8 and d.state().get('focus') == 'Next':
        d.tap('a')      # its frames are drawn: the word is the window's now
        n += 1
    return n


CARD_MEANS = 'It can see, change and delete your games, saves and other files. ZyperOS\'s own folders stay hidden.'


def drawn(env, base, *flags):
    """The strings one frame draws, as the host launcher says each
    ("fit: drawn: TEXT", src/ui.c): a shot nobody keeps"""
    out = base / 'drawn.png'
    (base / 'ZyperOS/.last').write_text('APPS\n.store\n')
    r = subprocess.run([str(BINARY), '--shot', str(out), '--screen', 'games', *flags, '--device', 'pixel2'],
                       env=dict(env, ZYPEROS_HEADLESS='1'), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    return [l[12:] for l in r.stdout.splitlines() if l.startswith('fit: drawn: ')]


def part_card(tmp):
    # 6c. The whole card (11.105): the one thing an app asks for that can
    # lose a player's files. Its row and its sentence on the page and in
    # the question; the card folder beside it has no row in a question, and
    # a yes grants both
    base = tmp / 'card-drawn'
    env = store_card(base)
    said = drawn(env, base, '--app-page', 'file-desk')
    check('3 things' in said, f'an app that asks for rumble, the whole card and a card folder: Asks for counts three ({said[-12:]})')
    said = drawn(env, base, '--app-page', 'file-desk', '9')
    check('The whole card' in said and 'To copy, move and rename your files' in said and 'The card\'s Inbox folder' in said,
          f'its page lists The whole card with the maker\'s reason, and its card folder ({said})')
    check(CARD_MEANS in said, 'and says under the rows what the whole card means')
    said = drawn(env, base, '--app-page', 'page-turner', '9')
    check('The card\'s Books folder' in said and CARD_MEANS not in said and 'The whole card' not in said,
          'a page with a card folder and no whole card says nothing of the card')
    said = drawn(env, base, '--app-page', 'file-desk', 'ask')
    check('Install App' in said and 'The whole card' in said and 'Rumble' in said and
          'To copy, move and rename your files' in said,
          f'Install App has The whole card\'s row, with the maker\'s reason ({said})')
    said += drawn(env, base, '--app-page', 'file-desk', 'ask-end')
    check(CARD_MEANS in said, 'and the sentence that says what it means, under the rows at the window\'s end')
    check('The card\'s Inbox folder' not in said, 'the card folder has no row beside The whole card: it is inside it')
    said = drawn(env, base, '--app-page', 'block-drop', 'ask')
    check('Install App' in said and CARD_MEANS not in said and 'The whole card' not in said,
          'a question with no whole card has no such sentence')

    base = tmp / 'card'
    env = store_card(base)
    plan = {'refresh': [{'state': 'nothing'}], 'art': [{'state': 'nothing'}],
            'install:file-desk': download(600000, f'copy {donor(tmp, "file-desk")} Apps/file-desk')}
    env['ZYPEROS_ZYSTORE'] = standin(base, plan)
    d = Desk(base, env, 'card')
    if d.up:
        open_store(d)
        to_tab(d, 'Tools')
        check(to_row(d, 'File Desk'), 'Tools reaches File Desk')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'app file-desk', WAIT)
        check(st.get('focus') == 'Install', f'its page, its button Install ({st.get("screen")}, {st.get("focus")})')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'Install App', WAIT)
        check(st.get('screen') == 'Install App' and st.get('focus') == 'Cancel',
              f'Get on an app that asks for the whole card asks Install App, the cursor on Cancel '
              f'({st.get("screen")}, {st.get("focus")})')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'app file-desk', WAIT)
        d.frames()
        check(not started(d, 'install') and not any(c.startswith('install') for c in calls(base)) and
              st.get('focus') == 'Install' and not (base / 'Apps/file-desk').exists() and not (base / 'Inbox').exists(),
              'Cancel installs nothing and grants nothing')
        d.tap('b')
        until(d.state, lambda s: str(s.get('screen', '')).startswith('store'), WAIT)
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'app file-desk', WAIT)
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'Install App', WAIT)
        d.tap('b')
        st = until(d.state, lambda s: s.get('screen') == 'app file-desk', WAIT)
        d.frames()
        check(not started(d, 'install') and not any(c.startswith('install') for c in calls(base)) and
              st.get('focus') == 'Install', 'nor does B')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'Install App', WAIT)
        # two rows and the sentence are taller than the 4:3 panel: what the
        # whole card means is read before Install can be pressed
        d.tap('right')
        st = until(d.state, lambda s: s.get('focus') in ('Next', 'Install'), WAIT)
        presses = read_on(d)
        check(st.get('focus') == 'Next' and presses >= 1 and d.state().get('focus') == 'Install' and
              not any(c.startswith('install') for c in calls(base)),
              f'the sentence on the whole card is behind Next, so it is shown before Install is there to press '
              f'({st.get("focus")}, {presses} presses, {d.state().get("focus")})')
        d.tap('a')
        got = until(lambda: calls(base), lambda c: any(x.startswith('install') for x in c), WAIT)
        check([c for c in got if c.startswith('install')] ==
              ['install file-desk --allow rumble card folder --build 6 --folder Inbox'],
              f'Install grants the whole card and the folder inside it, for that build and that folder '
              f'({[c for c in got if c.startswith("install")]})')
        st = until(d.state, lambda s: s.get('focus') == 'Open', WAIT)
        check(st.get('focus') == 'Open', f'and its page follows it to Open ({st.get("focus")})')
    d.end()

    # Four rows and the sentence do not fit a question on the 4:3 canvas:
    # they stand in a window. While rows are hidden under it the right
    # answer reads Next, and A on it reads on; it reads Install, and
    # answers, with the window's end shown
    base = tmp / 'card-window'
    env = store_card(base)
    (base / 'Apps/.store/apps-2.txt').write_text(window_list())
    env['ZYPEROS_ZYSTORE'] = standin(base, plan)
    d = Desk(base, env, 'card-window')
    if d.up:
        open_store(d)
        to_tab(d, 'Tools')
        check(to_row(d, 'File Desk'), 'Tools reaches File Desk')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'app file-desk', WAIT)
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'Install App', WAIT)
        check(st.get('focus') == 'Cancel', f'rows that do not all fit: the cursor still starts on Cancel ({st.get("focus")})')
        d.tap('right')
        st = until(d.state, lambda s: s.get('focus') in ('Next', 'Install'), WAIT)
        check(st.get('focus') == 'Next', f'with rows hidden under the window the right answer reads Next ({st.get("focus")})')
        # B is Cancel wherever the window is
        d.tap('a')
        d.tap('b')
        st = until(d.state, lambda s: s.get('screen') == 'app file-desk', WAIT)
        d.frames()
        check(not started(d, 'install') and st.get('focus') == 'Install', 'B after one A on Next is Cancel: nothing is installed')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'Install App', WAIT)
        d.tap('right')
        until(d.state, lambda s: s.get('focus') == 'Next', WAIT)

        presses = read_on(d)
        st = d.state()
        check(st.get('screen') == 'Install App' and st.get('focus') == 'Install' and presses >= 2 and
              not started(d, 'install'),
              f'A on Next reads on, a row a press, and installs nothing: the answer reads Install once the '
              f'window\'s end is shown ({presses} presses, {st.get("screen")}, {st.get("focus")})')
        d.tap('up')
        st = d.state()
        check(st.get('focus') == 'Next' and not started(d, 'install'),
              f'Up from the end hides a row again, and the answer reads Next again ({st.get("focus")})')
        again = read_on(d)
        check(again == 1 and d.state().get('focus') == 'Install', f'one A reads it back to the end ({again})')
        d.tap('a')
        got = until(lambda: calls(base), lambda c: any(x.startswith('install') for x in c), WAIT)
        got = [c for c in got if c.startswith('install')]
        check(got == ['install file-desk --allow rumble lights internet card folder --build 6 --folder Inbox'],
              f'and A on Install grants every row that was shown, the folder with the card ({got})')
    d.end()

    # An update that adds the whole card to an app that has its folder
    base = tmp / 'card-more'
    env = store_card(base, on_card=(('file-desk', dict(version='0.9.0', build=5, asks=(('rumble', 'When a long copy ends'),))),),
                     state='file-desk update 1.0.0\n')
    plan = {'refresh': [{'state': 'nothing'}], 'art': [{'state': 'nothing'}],
            # first zystore names more than the record's rows
            'update:file-desk:': [{'state': 'asks', 'build': 6, 'version': '1.0.0', 'more': 'internet card',
                                   'message': 'build 6 asks for more: internet card'}]}
    env['ZYPEROS_ZYSTORE'] = standin(base, plan)
    d = Desk(base, env, 'card-more')
    if d.up:
        open_store(d)
        to_tab(d, 'Installed')
        check(to_row(d, 'File Desk'), 'Installed reaches File Desk')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'app file-desk', WAIT)
        check(st.get('focus') == 'Update', f'an older File Desk on the card: Update ({st.get("focus")})')
        d.tap('a')
        log = until(d.text, lambda t: 'file-desk: zystore\'s answer is not about the record the list has; nothing granted' in t, WAIT)
        ups = [c for c in calls(base) if c.startswith('update file-desk')]
        # The line is written before the page is drawn without its progress
        st = until(d.state, lambda s: s.get('screen') == 'app file-desk' and s.get('focus') == 'Update', WAIT)
        check('nothing granted' in log and st.get('screen') == 'app file-desk' and st.get('focus') == 'Update',
              f'a status wider than the record (the internet beside the card): no question is put '
              f'({st.get("screen")}, {st.get("focus")})')
        check(ups == ['update file-desk --allow  --build 6 --folder Inbox'] * 3,
              f'and the card is never passed without its row having been seen ({ups})')
        # now zystore names what the record adds
        replan(base, dict(plan, **{
            'update:file-desk:': [{'state': 'asks', 'build': 6, 'version': '1.0.0', 'more': 'card',
                                   'message': 'build 6 asks for more: card'}],
            'update:file-desk:card': download(600000, f'copy {donor(tmp, "file-desk")} Apps/file-desk', state='')}))
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'Update App', WAIT)
        check(st.get('screen') == 'Update App' and st.get('focus') == 'Not Now',
              f'an update that adds the whole card: Update App, the cursor on Not Now ({st.get("screen")}, {st.get("focus")})')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'app file-desk', WAIT)
        d.frames()
        check(st.get('focus') == 'Update' and
              not any('card' in c.split('--build')[0] for c in started(d, 'update') + calls(base)),
              'Not Now keeps the version on the card, and no word is passed')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'Update App', WAIT)
        d.tap('right')
        d.tap('a')
        want = 'update file-desk --allow card --build 6 --folder Inbox'
        got = until(lambda: calls(base), lambda c: want in c, WAIT)
        check(want in got, f'Update passes the whole card alone: the folder it had is not asked again '
              f'({[c for c in got if c.startswith("update")][-2:]})')
        st = until(d.state, lambda s: s.get('focus') == 'Open', WAIT)
        check(st.get('focus') == 'Open', f'and the page follows it to Open ({st.get("focus")})')
    d.end()


def part_shelf(tmp):
    # 7. The shelf: X, a stopped app, Remove, state-2.txt
    base = tmp / 'shelf'
    env = store_card(base, on_card=('dice-tray', ('lap-timer', dict(from_card=True)),
                                    ('moss-quest', dict(version='0.9.3', build=9))),
                     state=f'moss-quest stopped {STOP_WHY}\n')
    plan = {'refresh': [{'state': 'nothing'}], 'art': [{'state': 'nothing'}],
            'state': [{'state': 'done', 'do': f'state moss-quest stopped {STOP_WHY}\\n'}],
            # the safe version in place, and state-2.txt with no stop for it any more
            'update:moss-quest': download(12000000, f'copy {donor(tmp, "moss-quest")} Apps/moss-quest', state='')}
    env['ZYPEROS_ZYSTORE'] = standin(base, plan)
    # state-2.txt older than the kept list
    old = time.time() - 3600
    os.utime(base / 'Apps/.store/state-2.txt', (old, old))
    # The real wait first: a launcher with no shorter wait named, looked at
    # as soon as its home is up, and ended
    d = Desk(base, A.real_wait(env), 'shelf')
    if d.up:
        early = calls(base)
        check('state' not in early,
              f'with the home just drawn, zystore was not started for the shelf: that waits for its moment ({early})')
    d.end()
    # Then one with the short wait every launcher of this check names
    # (A.card's ZYPEROS_LATE_WORK_MS), so that it stands no ten real seconds
    d = Desk(base, env, 'shelf')
    if d.up:
        d.to_system('APPS')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'games')
        got = until(lambda: calls(base), lambda c: 'state' in c, WAIT)
        check(got.count('state') == 1, f'state-2.txt older than the kept list: zystore state is asked, once ({got})')
        check(d.to_entry('Dice Tray'), 'the shelf reaches Dice Tray')
        d.tap('x')
        st = until(d.state, lambda s: s.get('screen') == 'Dice Tray', WAIT)
        check(st.get('screen') == 'Dice Tray' and st.get('focus') == 'Favorite',
              f'X on an app of the store opens Details, the cursor on Favorite ({st.get("screen")}, {st.get("focus")})')
        d.tap('y')
        d.frames()
        check(until(lambda: favorite(base, 'dice-tray'), lambda f: f, WAIT) and d.state().get('screen') == 'Dice Tray',
              'Y in it marks it a favorite, the panel still open')
        d.tap('x')
        until(d.state, lambda s: s.get('screen') == 'games', WAIT)
        d.tap('b')
        until(d.state, lambda s: s.get('screen') == 'systems', WAIT)
        check(d.to_system('FAV'), 'and Favorites is on the home')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'games', WAIT)
        check(d.to_entry('Dice Tray'), 'with Dice Tray in it')
        d.tap('x')
        until(d.state, lambda s: s.get('screen') == 'Dice Tray', WAIT)
        d.tap('y')
        check(until(lambda: not favorite(base, 'dice-tray'), lambda f: f, WAIT), 'Y in its Details there takes the mark off')
        d.tap('x')
        until(d.state, lambda s: s.get('screen') in ('games', 'systems'), WAIT)
        if d.state().get('screen') == 'games':
            d.tap('b')
        until(d.state, lambda s: s.get('screen') == 'systems', WAIT)
        check(d.to_system('APPS'), 'back to Apps')
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'games', WAIT)
        check(d.to_entry('Dice Tray'), 'and to Dice Tray')
        d.tap('x')
        until(d.state, lambda s: s.get('screen') == 'Dice Tray', WAIT)
        d.tap('down')
        st = until(d.state, lambda s: s.get('focus') == 'Store Page', WAIT)
        check(st.get('focus') == 'Store Page', f'its next row is Store Page ({st.get("focus")})')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'app dice-tray', WAIT)
        check(st.get('screen') == 'app dice-tray' and st.get('focus') == 'Open',
              f'Store Page opens its page ({st.get("screen")}, {st.get("focus")})')
        d.tap('b')
        until(d.state, lambda s: s.get('screen') == 'games', WAIT)
        check(d.to_entry('Lap Timer'), 'the shelf reaches Lap Timer')
        d.tap('x')
        st = until(d.state, lambda s: s.get('screen') == 'Lap Timer', WAIT)
        check(st.get('screen') == 'Lap Timer',
              f'X on a pack from the cable opens Details with its details in the rows ({st.get("screen")})')
        d.tap('x')
        until(d.state, lambda s: s.get('screen') == 'games', WAIT)
        # a stopped app
        check(d.to_entry('Moss Quest'), 'the shelf reaches Moss Quest')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'Stopped App', WAIT)
        check(st.get('screen') == 'Stopped App' and st.get('focus') == 'Back',
              f'A on a stopped app asks Stopped App, the cursor on Back ({st.get("screen")}, {st.get("focus")})')
        check(not (base / 'flags/zyperos_app').exists(), 'and nothing is started')
        d.tap('right')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'app moss-quest', WAIT)
        got = until(lambda: calls(base), lambda c: any(x.startswith('update moss-quest') for x in c), WAIT)
        check(st.get('screen') == 'app moss-quest' and any(x.startswith('update moss-quest') for x in got),
              f'Update leads to its page, the safe version asked for ({st.get("screen")}, {got})')
        st = until(d.state, lambda s: s.get('focus') == 'Open', WAIT)
        check(st.get('focus') == 'Open', 'and it ends on Open')
        d.tap('b')
        until(d.state, lambda s: s.get('screen') == 'games', WAIT)
        # the shelf was read again inside that question (the update came):
        # what the shelf says after it is from the id it kept, not the list's
        check('apps: moss-quest not started: stopped\n' in d.text(),
              'after the question, with the shelf read again under it, the log names the app by the id kept before it')
        # X on a page: Details, with Remove App in it. Y does nothing there.
        check(d.to_entry('Dice Tray'), 'the shelf reaches Dice Tray again')
        d.tap('x')
        until(d.state, lambda s: s.get('screen') == 'Dice Tray', WAIT)
        d.tap('down')
        until(d.state, lambda s: s.get('focus') == 'Store Page', WAIT)
        d.tap('a')
        until(d.state, lambda s: s.get('screen') == 'app dice-tray', WAIT)
        d.tap('y')
        d.frames()
        st = d.state()
        check(st.get('screen') == 'app dice-tray', f'Y on its page asks nothing ({st.get("screen")})')
        d.tap('x')
        st = until(d.state, lambda s: s.get('screen') == 'Dice Tray', WAIT)
        check(st.get('screen') == 'Dice Tray' and st.get('focus') == 'Favorite',
              f'X on its page opens Details, the cursor on Favorite ({st.get("screen")}, {st.get("focus")})')
        d.tap('down')
        st = until(d.state, lambda s: s.get('focus') == 'Remove App', WAIT)
        check(st.get('focus') == 'Remove App', f'its last row is Remove App ({st.get("focus")})')
        d.tap('a')
        st = until(d.state, lambda s: s.get('screen') == 'Remove App', WAIT)
        check(st.get('screen') == 'Remove App' and st.get('focus') == 'Cancel',
              f'Remove App in it asks, the cursor on Cancel ({st.get("screen")}, {st.get("focus")})')
        d.tap('right')
        d.tap('a')
        gone = until(lambda: not (base / 'Apps/dice-tray').exists(), lambda g: g, WAIT)
        check(gone, 'Remove takes it off the card')
    d.end()


def part_wiring(tmp):
    # 8. The wiring: by itself at the quiet clock, never a game's
    main = (ROOT / 'src/main.c').read_text()
    check('if (!in_game) stq_auto_tick();' in main and 'tick_update_daily(true);' in main,
          'zystore auto is started from the launcher\'s 2 s clock, and never from a game\'s tick')
    run = (ROOT / 'src/store_run.c').read_text()
    tick = run[run.index('void stq_auto_tick(void)'):]
    tick = tick[:tick.index('\n}\n')]
    check(tick.index('t_boot0 < 30000') < tick.index('apps_store_has()') < tick.index('stq_tick()'),
          'the 2 s clock asks the time since the start first: in the first 30 s it asks nothing of the system\'s '
          'file and nothing of the store')
    check(tick.index('if (!late_work_may()) return;') < tick.index('net_internet(') and
          tick.index('if (!late_work_may()) return;') < tick.index('stq_ask(STM_CMD_AUTO'),
          'an update by itself is work that can wait: the clock asks late_work_may() before it looks at the '
          'network or starts zystore auto')
    back = run[run.index('void stq_stand_back(void)'):]
    back = back[:back.index('\n}\n')]
    launch = (ROOT / 'src/launch_screen.c').read_text()
    check('STM_CMD_AUTO' in back and 'STM_CMD_ART' in back and 'SIGTERM' in back and
          launch.count('stq_stand_back();') == 4 and
          launch.index('stq_stand_back();\n\tlate_work_game_open();') > 0,
          'and what the store does by itself is told to stop where a game, a clip, a port or an app starts')
    apps = (ROOT / 'src/apps_screen.c').read_text()
    built = apps[apps.index('int apps_shelf_entries('):]
    built = built[:built.index('\n}\n')]
    atick = apps[apps.index('void apps_tick(app *a)'):]
    atick = atick[:atick.index('\n}\n')]
    check('extract_ask(' not in built and 'stq_shelf_built(' not in built and 'g_late_ask = true;' in built and
          'if (late_work_start_over()) apps_tick_store(a);' in atick and 'stq_tick(' not in atick,
          'the read of the Apps shelf starts no process, and the home\'s pass asks nothing of the store before the '
          'start is over: a pack\'s files and the store\'s state are asked for at late work\'s moment')
    check(tick.count('stq_status(') == 1 and 'if (!looked)' in tick and
          tick.index('if (g_other)') < tick.index('if (!looked)') < tick.index('stq_status('),
          'and it reads the store\'s status from the card once, for a copy from before this launcher; after '
          'that only while such a copy is followed, never every two seconds for a store at rest')
    front = (ROOT / 'src/store_screen.c').read_text()
    check('page_hint(r, "A", T(S_GAMES_OPEN)' in front and 'page_hint(r, "A", T(S_GAMES_DETAILS)' not in front and
          '(key_hint){ "X", T(S_GAMES_DETAILS) }' in front,
          'in the store\'s list A is named Open on the box and X is named Details with the keys at the foot: '
          'the word Details is X\'s everywhere')
    check('a->in.pressed[IN_X] || a->in.pressed[IN_Y] || a->in.pressed[IN_L1] || a->in.pressed[IN_R1]' in front,
          'and with no list to show, X, Y, L1 and R1 say that they do nothing there (the deny sound), never silence')
    check('getenv("ZYPEROS_ZYSTORE")' in run and '"/usr/lib/zyperos/zystore"' in run,
          'the launcher starts the image\'s zystore, and a check\'s stand-in by ZYPEROS_ZYSTORE')


# Each part by its name, in the check's order
PARTS = {'front': part_front, 'pictures': part_pictures, 'tabs': part_tabs, 'network': part_network, 'sticks': part_sticks, 'get': part_get, 'more': part_more, 'offline': part_offline, 'states': part_states, 'space': part_space, 'yes': part_yes, 'card': part_card, 'shelf': part_shelf, 'wiring': part_wiring}


def run_checks(tmp, only=()):
    """Every part, or the ones named"""
    for name, part in PARTS.items():
        if not only or name in only:
            part(tmp)


# ---- the pictures -------------------------------------------------------------

def status(state, cmd='install', aid='', **kw):
    lines = [f'state {state}', f'cmd {cmd}']
    if aid:
        lines.append(f'id {aid}')
    for k in ('build', 'version', 'seq', 'apps', 'done', 'total', 'files', 'need', 'more', 'message'):
        if k in kw:
            lines.append(f'{k} {kw[k]}')
    lines.append(f'time {int(time.time())}')
    return '\n'.join(lines) + '\n'


ON_CARD = ('dice-tray', ('lap-timer', dict(version='1.1.0', build=11, asks=(('rumble', 'At each lap'),))),
           ('moss-quest', dict(version='0.9.3', build=9)), 'tuner',
           ('page-turner', dict(news='Covers for the books on your card.\nA darker page for the night.\n')),
           ('test-app', dict(from_card=True)), 'old-game')
STATE = (f'lap-timer update 1.2.0\nmoss-quest stopped {STOP_WHY}\nold-game left\n'
         'tuner stopped It kept the handheld awake.\n')
# The list the pictures stand on: Moss Quest stopped with a safe version in
# the store, Tuner stopped with none yet
STOPS = (('moss-quest', 9, STOP_WHY), ('tuner', 4, 'It kept the handheld awake.'))

# What the shots add to the catalog's apps: one from the cable, one that left
EXTRA = {
    'test-app': ('test-app', 'My First App', 'me', 'tools', 'Test pack', 'A pack pushed over the cable.', '0.1.0', 1,
                 (), '', (), 200000, 'MIT', 0, ((111, 125, 60), (40, 50, 20), (230, 240, 200), A.blocks)),
    'old-game': ('old-game', 'Old Game', 'rui', 'games', 'Arcade game', 'It was here once.', '1.0.0', 1, (), '', (),
                 500000, 'MIT', 0, ((70, 60, 120), (30, 24, 60), (200, 190, 250), A.die)),
}
BY_ID.update(EXTRA)

# name: (what the status file says, the launcher's flags)
SHOTS = {
    'front-games': ('', ['--store', 'games', '0']),
    'front-games-last': ('', ['--store', 'games', '7']),
    'front-apps': ('', ['--store', 'apps', '0']),
    'front-tools': ('', ['--store', 'tools', '0']),
    'front-installed': ('', ['--store', 'installed', '1']),
    'front-installed-stopped': ('', ['--store', 'installed', '2']),
    'front-busy': (status('downloading', aid='block-drop', done=738000, total=1800000), ['--store', 'games', '0']),
    'page-get': ('', ['--app-page', 'block-drop']),
    'page-get-plain': ('', ['--app-page', 'hop-frog']),
    'page-get-plain-end': ('', ['--app-page', 'hop-frog', '9']),
    'page-get-one-thing': ('', ['--app-page', 'gem-cave']),
    'page-get-others': ('', ['--app-page', 'star-map']),
    'page-get-sticks-end': ('', ['--app-page', 'night-drive', '9']),
    'page-ask': ('', ['--app-page', 'block-drop', 'ask']),
    'page-get-card': ('', ['--app-page', 'file-desk']),
    'page-get-card-end': ('', ['--app-page', 'file-desk', '9']),
    'page-ask-card': ('', ['--app-page', 'file-desk', 'ask']),
    'page-busy': (status('downloading', aid='block-drop', done=738000, total=1800000), ['--app-page', 'block-drop']),
    'page-check': (status('verifying', aid='block-drop', done=1800000, total=1800000), ['--app-page', 'block-drop']),
    'page-installing': (status('installing', aid='block-drop', done=1800000, total=1800000),
                        ['--app-page', 'block-drop']),
    'page-paused': (status('offline', aid='block-drop', done=900000, total=1800000, message='no network'),
                    ['--app-page', 'block-drop', '--store-net', '0']),
    'page-open': ('', ['--app-page', 'page-turner']),
    'page-more': ('', ['--app-page', 'page-turner', 'x']),
    'page-update-x': ('', ['--app-page', 'lap-timer', 'x']),
    'page-open-down': ('', ['--app-page', 'page-turner', '1']),
    'page-open-end': ('', ['--app-page', 'page-turner', '9']),
    'page-open-one-other': ('', ['--app-page', 'dice-tray']),
    'page-update': ('', ['--app-page', 'lap-timer']),
    'page-update-end': ('', ['--app-page', 'lap-timer', '9']),
    'page-update-more': (status('asks', cmd='update', aid='lap-timer', more='lights'), ['--app-page', 'lap-timer', 'more']),
    'page-space': (status('space', aid='block-drop', need=200900000), ['--app-page', 'block-drop']),
    'page-refused': (status('refused', aid='block-drop', message='its SHA-256 is another'), ['--app-page', 'block-drop']),
    'page-needs-system': (status('needs-system', aid='block-drop'), ['--app-page', 'block-drop']),
    'page-failed': (status('failed', aid='block-drop', message='the server answered 503'), ['--app-page', 'block-drop']),
    'page-stopped': ('', ['--app-page', 'moss-quest']),
    'page-stopped-none': ('', ['--app-page', 'tuner']),
    'page-left': ('', ['--app-page', 'old-game']),
    'page-card': ('', ['--app-page', 'test-app']),
    'front-offline': (status('offline', cmd='refresh'), ['--store', 'offline', '1280', '--store-net', '0']),
    'front-loading': (status('refreshing', cmd='refresh'), ['--store', 'loading', '1000']),
    'front-nostore': (status('nostore', cmd='refresh'), ['--store', 'nostore']),
    'front-needs-system': (status('needs-system', cmd='refresh'), ['--store', 'needs-system']),
    'front-refused': (status('refused', cmd='refresh'), ['--store', 'refused']),
    'front-failed': (status('failed', cmd='refresh'), ['--store', 'failed']),
    'front-none-yet': (status('none-yet', cmd='refresh'), ['--store', 'none-yet']),
    'front-closed': ('', ['--store', 'closed', '720']),
}
# The status corner the pictures stand under
CORNER = ('--status', '10:08 24h wifi=3 batt=82')
# The shots that stand on a card with nothing installed, whose list has no
# tool: Installed and Tools with nothing to list
BARE = {'front-installed-none': ['--store', 'installed', '1000'], 'front-tools-none': ['--store', 'tools']}
# The shots of a question whose rows stand in a window, on a card whose list
# has File Desk asking for four things (window_list): as it opens, the
# cursor on Cancel and the right answer reading Next; the cursor on Next;
# and the window's end shown, the same slab reading Install
WINDOW = {'page-ask-more': ['--app-page', 'file-desk', 'ask'],
          'page-ask-more-on': ['--app-page', 'file-desk', 'ask-on'],
          'page-ask-end': ['--app-page', 'file-desk', 'ask-end']}


def bare_files(base):
    store_files(base, only=[c[0] for c in CATALOG if c[3] != 'tools'], pictures=False)


# The shelf's own, with the store there: Details on an app of the store's
# (Favorite, Store Page, Remove App), and Stopped App's question over the
# shelf, on an app with a safe version in the store and on one with none
SHELF_SHOTS = {
    'shelf-more': ('dice-tray', ['--info']),
    'shelf-stopped-ask': ('moss-quest', ['--apps-said', 'stopped-ask']),
    'shelf-stopped-ask-none': ('tuner', ['--apps-said', 'stopped-ask']),
}


def shot_files(base):
    """The pictures' card, onto a card that is there (tools/i18n-shots.py)"""
    store_files(base, on_card=ON_CARD, state=STATE, stops=STOPS)


def shot_card(base):
    return store_card(base, on_card=ON_CARD, state=STATE, stops=STOPS)


def shot(env, out, *args):
    r = subprocess.run([str(BINARY), '--shot', str(out), *args], env=dict(env, ZYPEROS_HEADLESS='1'),
                       capture_output=True, text=True)
    ok = r.returncode == 0 and out.exists()
    if not ok:
        print(f'  FAIL shot {out.name}: {r.stderr[-400:]}')
        fails.append(f'shot {out.name}')
    return ok


def run_shots(tmp, outdir, only=None):
    outdir.mkdir(parents=True, exist_ok=True)
    base = tmp / 'shots'
    env = shot_card(base)
    bare = tmp / 'bare'
    envb = A.card(bare, 'apps store')
    bare_files(bare)
    win = tmp / 'window'
    envw = shot_card(win)
    (win / 'Apps/.store/apps-2.txt').write_text(window_list(stops=STOPS))
    for card in (base, bare, win):
        (card / 'ZyperOS/.last').write_text('APPS\n.store\n')
    n = 0
    for dev in ('pixel2', 'smartpro', 'r36splus'):
        for theme in ('light', 'dark'):
            for name, (aid, flags) in SHELF_SHOTS.items():
                if only and name not in only:
                    continue
                (base / 'ZyperOS/.last').write_text(f'APPS\n{aid}\n')
                n += shot(env, outdir / f'{name}-{dev}-{theme}.png', '--screen', 'games', *flags, *CORNER,
                          '--device', dev, '--theme', theme)
            (base / 'ZyperOS/.last').write_text('APPS\n.store\n')
            for name, (st, flags) in SHOTS.items():
                if only and name not in only:
                    continue
                f = base / 'Apps/.store/status'
                if st:
                    f.write_text(st)
                elif f.exists():
                    f.unlink()
                n += shot(env, outdir / f'{name}-{dev}-{theme}.png', '--screen', 'games', *flags, *CORNER,
                          '--device', dev, '--theme', theme)
            for cards, cenv in ((BARE, envb), (WINDOW, envw)):
                for name, flags in cards.items():
                    if only and name not in only:
                        continue
                    n += shot(cenv, outdir / f'{name}-{dev}-{theme}.png', '--screen', 'games', *flags, *CORNER,
                              '--device', dev, '--theme', theme)
    print(f'store-ui: {n} pictures in {outdir}')


def main():
    if not BINARY.exists():
        print(f'store-ui: {BINARY} is not built (make native)')
        return 1
    tmp = Path(scratch.folder('zyperos-store-ui-'))
    try:
        if len(sys.argv) > 2 and sys.argv[1] == '--shots':
            run_shots(tmp, Path(sys.argv[2]), set(sys.argv[3:]) or None)
        else:
            run_checks(tmp, [a for a in sys.argv[1:] if a in PARTS])
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
        shutil.rmtree(Path(tempfile.gettempdir()) / f'zyperos-store-art-{os.getpid()}', ignore_errors=True)
    if fails:
        print(f'store-ui: {len(fails)} FAILED')
        return 1
    print('store-ui: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
