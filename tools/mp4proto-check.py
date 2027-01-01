#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""make check-mp4proto: each number of MP4's protocol means one thing.

mp4d's READY says a number, and a launcher sends a message only to a player
whose number has it. Two branches that each add one take the same next number,
and git joins them with no word of it: PLAY's play= and GAME_HOLD were both 10
for a day. So the numbers are held here, once, the same in every branch. A
number that has been given stays given, also where the message is not used."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# number, what src/mp4d/mp4d.c's list calls it, what mp4d reads for it. A new
# message takes the next number, here and in that list.
MEANS = [
    (3, 'CHANNELS', 'CHANNELS'),
    (4, 'VIDEO', 'VIDEO'),
    (5, 'EQ', 'EQ'),
    (6, 'BANDS', 'BANDS'),
    (7, 'PLAY paused=1', 'paused'),
    (8, "INDEX's run", 'run'),
    (9, 'SOUND and SUBS', 'SOUND'),
    (10, 'play=', 'play'),
    (11, 'GAME_HOLD', 'GAME_HOLD'),
    (12, 'WIND and STEP', 'WIND'),
]


def read(daemon, client):
    """Every fault of the two sources, as lines; none when they agree"""
    bad = []
    numbers = [n for n, _, _ in MEANS]
    if numbers != list(range(3, 3 + len(MEANS))):
        bad.append(f'the numbers here are {numbers}: each once, in order, with none left out')
    means = {n: (name, word) for n, name, word in MEANS}

    # The list in mp4d.c's head, READY's line and the lines that go on from it
    m = re.search(r'^ \*   out  READY +proto=(\d+) +(.*(?:\n \* {20,}\S.*)*)', daemon, re.M)
    if not m:
        return bad + ["src/mp4d/mp4d.c: READY's list of numbers is not in its head"]
    head = int(m[1])
    text = ' '.join(re.sub(r'^ \*', '', line).strip() for line in m[2].split('\n'))
    listed = [(int(n), what) for n, what in re.findall(r'(?:^|, )(\d+) (?:added )?(.+?)(?=, \d+ |$)', text)]
    for i, (n, what) in enumerate(listed):
        # One left out is a number given to a message that is not read here,
        # which the look at what is read, below, says of each
        if n < 3 + i or (i and n <= listed[i - 1][0]):
            bad.append(f'src/mp4d/mp4d.c: {n} is {what}, where {listed[i - 1][0] + 1 if i else 3} or a later one comes next')
        if n not in means:
            bad.append(f'src/mp4d/mp4d.c: {n} is {what}, and tools/mp4proto-check.py does not have it')
        elif means[n][0] not in what:
            bad.append(f'src/mp4d/mp4d.c: {n} is {what}, and {n} means {means[n][0]}')
    said = [int(n) for n in re.findall(r'"READY\\tproto=(\d+)', daemon)]
    if not listed or said != [head] or head != listed[-1][0]:
        bad.append(f'src/mp4d/mp4d.c: READY says {said}, its head {head}, and the list ends at {listed[-1:]}')

    # What it reads and what it lists are the same
    for n, (name, word) in means.items():
        reads = re.search(rf'(?:strncmp\(line, |arg\(line, )"{word}(?:\\t)?"', daemon) is not None
        if reads != (n in [i for i, _ in listed]):
            bad.append(f'src/mp4d/mp4d.c: {name} is {"read" if reads else "not read"}, '
                       f'and {n} is {"not " if reads else ""}in the list')

    # The launcher: each look at the number names a message of that number, and
    # the message goes out behind that look alone
    gates = re.findall(r'(\w+) = atoi\(v\) >= (\d+);', client) if '"proto"' in client else []
    for flag, n in gates:
        m = re.search(rf'static bool +{flag};\s*/\* this daemon supports (\w+) \(protocol (\d+)\)', client)
        if not m:
            bad.append(f'src/mp4c.c: {flag} does not say which message it is for')
            continue
        word, told = m[1], m[2]
        if told != n or means.get(int(n), ('', ''))[0] != word:
            have = [i for i, name, _ in MEANS if name == word]
            bad.append(f'src/mp4c.c: {word} goes to a player from {n} on (its note says {told}), and its number is {have}')
        for line in client.split('\n'):
            if f'sendf("{word}' in line and f'if ({flag})' not in line:
                bad.append(f'src/mp4c.c: {word} is sent with no look at {flag}: {line.strip()}')
    if '"proto"' in client and not gates:
        bad.append('src/mp4c.c: the look at the number is not in the form this check reads')
    return bad


def main():
    daemon = (ROOT / 'src/mp4d/mp4d.c').read_text()
    client = (ROOT / 'src/mp4c.c').read_text()
    bad = read(daemon, client)
    for line in bad:
        print(f'  FAIL {line}')

    # And it tells: a number taken twice, on each side, is found
    last = max(int(n) for n in re.findall(r'"READY\\tproto=(\d+)', daemon) or [0])
    twice = re.sub(rf'(\D){last} (?=\S)', rf'\g<1>{last - 1} ', daemon, count=0) if last else daemon
    if twice == daemon or not read(twice, client):
        bad.append('twice')
        print(f'  FAIL a list with {last - 1} in it twice passes')
    if '"proto"' in client:
        early = re.sub(r'atoi\(v\) >= (\d+);', lambda m: f'atoi(v) >= {int(m[1]) - 1};', client)
        if early == client or not read(daemon, early):
            bad.append('early')
            print('  FAIL a launcher that sends a message one number early passes')
    if bad:
        print('mp4proto: failed')
        return 1
    print(f'mp4proto: ok, {last - 2} numbers up to {last}, each with one meaning')
    return 0


if __name__ == '__main__':
    sys.exit(main())
