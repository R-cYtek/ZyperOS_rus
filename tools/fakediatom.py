#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A stand-in Diatom, for the checks that ask what a start handed over.

    fakediatom.install(root)      # root/diatom: the launcher starts it itself

It listens on --socket as Diatom does (READY to a connection), writes every
line it is sent, and answers a RUN with RUNNING and, once the lines sent with
the game have come (SETIDLE is the last), EXIT reason=user. Beside itself, in
the root it is installed in:

- diatom-lines.txt: the lines, as they came, "START <pid>" before each
  process's own;
- diatom-args.txt: each RUN's keys as arguments, one a line ("--rom" and its
  value), and a line "--" after them;
- diatom-dies: a number, how many games it dies with as they load, before
  RUNNING; each takes one away;
- diatom-refuses: a line, its answer to the next RUN in RUNNING's place, as
  Diatom refuses a game or its core; it stays up, and the file is gone;
- diatom-ends: how the games end instead of EXIT reason=user: "crash" (EXIT
  reason=crash, then gone, as a signal in a core), "gone" (no word at all, as
  a kill), "quit" (played until STOP comes, then as "crash"), "vulkan" (as
  "crash", in the core's first Vulkan frame: only a game that was not sent
  novulkan=1), "held" (played until STOP comes, then EXIT reason=user, with
  PAUSED to a PAUSE and RUNNING to a RESUME: a game whose menu a check opens),
  or "stuck" (it stands still: no word to STOP and no end at a TERM, until the
  launcher kills it);
- diatom-plays: a shell command, run as each game is played, before it ends: a
  play that takes its time, or something done to the card meanwhile;
- diatom-menu: answer the first SETIDLE during play with a normal MENU pause;
- diatom-idle: nobody plays the game: IDLE, as MENU > Auto Off says it, and
  diatom-plays is run at the STOP that comes of it;
- diatom-badpop: while it is there, SETPOP is answered with ERROR code=bad_pop,
  as when the menu sound's file is missing or damaged;
- diatom-leaves: while it is there, a Diatom says READY and is gone;
- diatom-core-refuses: while it is there, the core refuses every game: ERROR
  code=rom_unreadable in RUNNING's place, a new process's too;
- diatom-err.txt: what it says itself, a fault of its own among it.

It rejoins its check through a private socket before it says READY. The
launcher closed the original writer when it started this stand-in."""
import os
import shutil
import signal
import socket
import subprocess
import struct
import sys
import time
from pathlib import Path


def install(root):
    import scratch
    to = Path(root) / 'diatom'
    to.with_name('.diatom-check').write_text(scratch.detached_writer())
    shutil.copy(__file__, to)
    to.chmod(0o755)
    return to


def games(root):
    """The starts so far: each RUN's keys, a dict, "--rom" to its value"""
    f, out, cur = Path(root) / 'diatom-args.txt', [], []
    for line in f.read_text().splitlines() if f.exists() else []:
        if line == '--':
            out.append({cur[i]: cur[i + 1] for i in range(0, len(cur) - 1, 2)})
            cur = []
        else:
            cur.append(line)
    return out


def peer(c):
    """The number of the process at the other end of the socket"""
    if sys.platform == 'darwin':
        return struct.unpack('i', c.getsockopt(0, 2, 4))[0]        # SOL_LOCAL, LOCAL_PEERPID
    return struct.unpack('3i', c.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))[0]


def held(root):
    """Whether the games stay up until STOP, paused and gone on as asked"""
    how = root / 'diatom-ends'
    return how.exists() and how.read_text() == 'held'


def main():
    root = Path(__file__).resolve().parent
    if '--socket' not in sys.argv:
        with open(root / 'diatom-lines.txt', 'a') as f:
            f.write('NO SOCKET\t' + '\t'.join(sys.argv[1:]) + '\n')
        return 0
    # spawn_away closes the check's writer along with the launcher's own
    # descriptors. Get this run's pipe back, even after a double fork.
    with socket.socket(socket.AF_UNIX) as client:
        client.connect((root / '.diatom-check').read_text())
        number, (writer,), _, _ = socket.recv_fds(client, 32, 1)
        if writer != int(number):
            os.dup2(writer, int(number))
            os.close(writer)
    # Not the launcher's own output: it stays up after the launcher, and a check
    # that reads that output to its end would wait for this one's end too
    with open(root / 'diatom-err.txt', 'a') as f:
        os.dup2(f.fileno(), 1)
        os.dup2(f.fileno(), 2)
    path = sys.argv[sys.argv.index('--socket') + 1]
    s = socket.socket(socket.AF_UNIX)
    s.bind(path + '.new')
    s.listen(1)
    os.rename(path + '.new', path)
    s.settimeout(20)
    with open(root / 'diatom-lines.txt', 'a') as f:
        f.write(f'START {os.getpid()}\n')
    while True:
        try:
            c, _ = s.accept()
        except socket.timeout:
            return 0
        c.settimeout(20)
        if (root / 'diatom-leaves').exists():
            # The launcher stands still from before READY until the link is
            # closed, or it would send a fast game into a link still open
            who = peer(c)
            os.kill(who, signal.SIGSTOP)
            try:
                c.sendall(b'READY\tproto=14\tstate=idle\n')
                c.close()
            finally:
                os.kill(who, signal.SIGCONT)
            return 0
        c.sendall(b'READY\tproto=14\tstate=idle\n')
        buf, playing, vulkan = b'', False, True
        while True:
            try:
                got = c.recv(65536)
            except (socket.timeout, ConnectionError):
                break
            if not got:
                break
            buf += got
            while b'\n' in buf:
                line, buf = buf.split(b'\n', 1)
                line = line.decode()
                with open(root / 'diatom-lines.txt', 'a') as f:
                    f.write(line + '\n')
                verb = line.split('\t')[0]
                if verb == 'SETPOP' and (root / 'diatom-badpop').exists():
                    c.sendall(b'ERROR\tcode=bad_pop\tmsg=move.wav\n')
                if verb == 'RUN' and (root / 'diatom-core-refuses').exists():
                    c.sendall(b'ERROR\tcode=rom_unreadable\tmsg=core refused the rom\n')
                elif verb == 'RUN':
                    dies = root / 'diatom-dies'
                    left = int(dies.read_text()) if dies.exists() else 0
                    if left > 0:
                        dies.write_text(str(left - 1))
                        c.sendall(b'ERROR\tcode=crash\tmsg=SIGSEGV\n')
                        os._exit(139)
                    refuses = root / 'diatom-refuses'
                    if refuses.exists():
                        c.sendall(refuses.read_bytes() + b'\n')
                        refuses.unlink()
                        continue
                    with open(root / 'diatom-args.txt', 'a') as f:
                        for kv in line.split('\t')[1:]:
                            k, _, v = kv.partition('=')
                            f.write(f'--{k}\n{v}\n')
                        f.write('--\n')
                    playing, vulkan = True, 'novulkan=1' not in line.split('\t')
                    c.sendall(b'RUNNING\n')
                    if held(root):
                        # Its menu open, the launcher says nothing for as long
                        # as the check takes; its end ends the wait
                        c.settimeout(None)
                elif verb in ('PAUSE', 'RESUME') and playing and held(root):
                    c.sendall(b'PAUSED\n' if verb == 'PAUSE' else b'RUNNING\n')
                elif verb == 'SETIDLE' and playing and (root / 'diatom-menu').exists():
                    (root / 'diatom-menu').unlink()
                    c.sendall(b'PAUSED\n')
                elif verb == 'SETIDLE' and playing and (root / 'diatom-idle').exists():
                    c.sendall(b'IDLE\n')
                elif verb == 'SETIDLE' and playing or verb == 'STOP':
                    how = root / 'diatom-ends'
                    how = how.read_text() if how.exists() else ''
                    if how in ('quit', 'held') and verb == 'SETIDLE':
                        continue
                    if how == 'stuck':
                        signal.signal(signal.SIGTERM, signal.SIG_IGN)
                        time.sleep(60)          # far past the launcher's kill
                        os._exit(1)
                    if how == 'vulkan' and vulkan:
                        c.sendall(b'EXIT\treason=crash\tsignal=SIGSEGV\tdraw=vulkan\n')
                        os._exit(139)
                    if how and how not in ('vulkan', 'held'):
                        if how != 'gone':
                            c.sendall(b'EXIT\treason=crash\tsignal=SIGSEGV\n')
                        os._exit(139)
                    plays = root / 'diatom-plays'
                    if plays.exists() and (verb == 'SETIDLE' or (root / 'diatom-idle').exists()):
                        subprocess.run(['sh', str(plays)], pass_fds=(int(number),))
                    playing = False
                    c.sendall(b'EXIT\treason=user\n')
        c.close()


if __name__ == '__main__':
    sys.exit(main())
