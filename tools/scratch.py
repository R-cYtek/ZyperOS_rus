# SPDX-License-Identifier: GPL-3.0-only
"""A check's scratch folder, which goes when the check passes, and its
programs, which go however it ends.

    import scratch
    tmp = scratch.folder('zyperos-something-')      # a path, as mkdtemp's

What happens to it is decided once, at the end, by how the script ends:

  - it passes (sys.exit(0), or its last line): the folder goes
  - it is stopped (SIGTERM, a closed terminal, Ctrl-C): the folder goes
  - it fails (any other sys.exit, an exception nobody caught): the folder
    stays, for its logs, and its path is printed

One that stays does not stay for ever. Of each prefix the newest KEEP stay,
none longer than DAYS days; the next check that asks for a folder, whichever
it is, takes the others away, and with them those of a run that was killed
(SIGKILL ends Python before anything here can run). It knows them by a list
of its own, a small file each in zy-scratch-list beside them, so a folder
that did not come from here is never touched, nor one whose script still runs.

The check gives its subprocesses the writer of a private pipe. A keeper
waits for the check to finish and stops only processes that still hold
that writer. Shell checks use the same keeper via --shell. A command,
environment, process group or scratch folder never confers ownership.
Call programs() before starting children when no folder is needed.
Detached programs must preserve inherited descriptors.

A script that uses this ends by sys.exit or its last line, never by raise
SystemExit or os._exit, which Python tells nobody about. make check-scratch
holds that, and that no check makes a folder any other way and leaves it.
"""
import atexit
import ctypes
import errno
import fcntl
import os
import shutil
import signal
import stat
import struct
import subprocess
import sys
import tempfile
import threading
import time

KEEP = 3
DAYS = 2
_made = {}                      # each folder of this process: its list entry
_end = {'failed': False, 'stopped': False}
_keeper = _writer = _control = _address = None
_popen = subprocess.Popen
_offer_lock = threading.Lock()
_tag = os.urandom(16).hex()
if sys.platform == 'darwin':
    libc = ctypes.CDLL(None, use_errno=True)
_real_exit, _real_hook = sys.exit, sys.excepthook


def _exit(code=None):
    _end['failed'] = code is not None and code != 0
    _real_exit(code)


def _hook(kind, value, trace):
    _end['stopped' if issubclass(kind, KeyboardInterrupt) else 'failed'] = True
    _real_hook(kind, value, trace)


# In place from the import on, not from the first folder: in sys.exit(main())
# Python takes sys.exit before main() runs and makes one, and a failure ended
# by the real one took the folder with its logs. Without a folder they only
# note how the script ends
sys.exit, sys.excepthook = _exit, _hook


def _stop(sig, _frame):
    """SIGTERM and SIGHUP end Python past every finally: an exit instead. A
    second one does not cut the cleaning short"""
    for s in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(s, signal.SIG_IGN)
    _end['stopped'] = True
    _real_exit(128 + sig)


def _list():
    """The folder of the list, this user's own, or None"""
    d = os.path.join(tempfile.gettempdir(), 'zy-scratch-list')
    try:
        os.mkdir(d, 0o700)
    except FileExistsError:
        pass
    except OSError:
        return None
    s = os.lstat(d)
    return d if stat.S_ISDIR(s.st_mode) and s.st_uid == os.getuid() else None


def _runs(pid):
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except OSError:
        pass
    return True


def _reference(pid, read, write):
    """Pin the process before looking for the write end of our pipe. A
    recycled PID between the two operations can only yield a dead reference.
    The keeper holds the read end, so the pipe identity cannot be reused."""
    if sys.platform == 'darwin':
        # XNU proc_info_private.h: PROC_PIDUNIQIDENTIFIERINFO, p_idversion.
        # libproc signals by audit token (PID and version) in one kernel call.
        info = ctypes.create_string_buffer(56)
        if libc.proc_pidinfo(pid, 17, 0, info, len(info)) != len(info):
            return None
        token = (ctypes.c_uint32 * 8)()
        token[5], token[7] = pid, struct.unpack_from('=I', info, 32)[0]
        # sys/proc_info.h: PROC_PIDFDPIPEINFO, pipe_peerhandle. Verify the
        # *peer* against our live reader, never a saved writer address.
        pipe = ctypes.create_string_buffer(184)
        if libc.proc_pidfdinfo(pid, write, 6, pipe, len(pipe)) != len(pipe):
            return None
        peer = struct.unpack_from('=Q', pipe, 168)[0]
        return token if peer and peer == os.fstat(read).st_ino else None
    try:
        handle = os.pidfd_open(pid)
    except ProcessLookupError:
        return None
    try:
        if os.path.samestat(os.fstat(read), os.stat(f'/proc/{pid}/fd/{write}')):
            return handle
    except (FileNotFoundError, PermissionError, ProcessLookupError):
        pass                    # unrelated or already gone
    except BaseException:
        os.close(handle)
        raise
    os.close(handle)
    return None


def _signal(handle):
    """Only a reference. Never fall back to a numeric PID."""
    if sys.platform == 'darwin':
        err = libc.proc_signal_with_audittoken(ctypes.byref(handle), signal.SIGKILL)
        if err not in (0, errno.ESRCH):
            raise OSError(err, os.strerror(err))
    else:
        try:
            signal.pidfd_send_signal(handle, signal.SIGKILL)
        except ProcessLookupError:
            pass
        finally:
            os.close(handle)


def _drained(read):
    """EOF is proof that every inherited writer has closed."""
    try:
        data = os.read(read, 1)
    except BlockingIOError:
        return False
    if data:
        raise RuntimeError('unexpected data on the scratch ownership pipe')
    return True


def _keep(read, write):
    os.set_blocking(read, False)
    # This POSIX record lock belongs to the owner process. Unlike a pipe
    # writer or flock, a fork cannot keep it locked after the owner exits.
    os.write(1, b'+')
    fcntl.lockf(0, fcntl.LOCK_EX)
    until = time.monotonic() + 20
    while not _drained(read):
        # A writer may fork as it exits. Keep collecting live references
        # until the kernel confirms EOF. No commands or environments.
        rows = subprocess.check_output(['ps', '-U', str(os.getuid()), '-o', 'pid='])
        for pid in map(int, rows.split()):
            handle = _reference(pid, read, write)
            if handle is not None:
                _signal(handle)
        # Zero matches is not EOF. A parent may have left between the
        # snapshot and inspection after passing its writer to a new child.
        if time.monotonic() >= until and not _drained(read):
            raise RuntimeError('scratch pipe still open after cleanup')


def _begin():
    """Start one keeper per check. Give its children a private pipe writer
    across exec, including subprocess.run and a child that calls setsid."""
    global _keeper, _writer, _control
    if _keeper is not None:
        return
    read, write = os.pipe()
    try:
        # Leave the low numbers for the device scripts' own redirections.
        _writer = fcntl.fcntl(write, fcntl.F_DUPFD_CLOEXEC, 32)
        _control = tempfile.TemporaryFile()
        fcntl.lockf(_control, fcntl.LOCK_EX)
        os.register_at_fork(after_in_child=_control.close)
        _keeper = subprocess.Popen([sys.executable, '-I', '-S', os.path.abspath(__file__),
                                   '--keep', str(read), str(_writer)], cwd='/', pass_fds=(read,),
                                   stdin=_control, stdout=subprocess.PIPE, start_new_session=True)
    finally:
        os.close(read)
        os.close(write)
    if _keeper.stdout.read(1) != b'+':
        raise RuntimeError(f'scratch keeper did not start (status {_keeper.wait()})')
    _keeper.stdout.close()

    class Owned(_popen):
        def __init__(self, *args, pass_fds=(), **kwargs):
            super().__init__(*args, pass_fds=(*pass_fds, _writer), **kwargs)

    subprocess.Popen = Owned
    _end['failed'] = False
    atexit.register(_finish, os.getpid())
    if threading.current_thread() is threading.main_thread():
        for s in (signal.SIGTERM, signal.SIGHUP):
            if signal.getsignal(s) == signal.SIG_DFL:
                signal.signal(s, _stop)


def detached_writer():
    """A test stand-in launched through spawn_away needs a fresh copy of
    the writer. The launcher deliberately closes all other descriptors.
    Hand it the same pipe over a private socket before it announces READY."""
    global _address
    with _offer_lock:            # game-start installs several cards in parallel
        if _address is None:
            _begin()
            _address = _offer()
        return _address


def _offer():
    import select
    import socket
    # The ordinary scratch policy also covers a killed owner's socket.
    address = os.path.join(folder('zy-pipe-'), 'w')
    listener = socket.socket(socket.AF_UNIX)
    listener.bind(address)
    listener.listen()
    stop, done = socket.socketpair()

    def serve():
        with listener, done:
            while True:
                ready = select.select([listener, done], [], [])[0]
                if done in ready:
                    return
                with listener.accept()[0] as client:
                    try:
                        socket.send_fds(client, [str(_writer).encode()], [_writer])
                    except (BrokenPipeError, ConnectionResetError):
                        continue        # stand-in died before receiving it

    thread = threading.Thread(target=serve, daemon=True)
    thread.start()

    owner = os.getpid()

    def finish():
        if os.getpid() != owner:
            return
        stop.sendall(b'x')       # no wait for EOF on copies held by forks
        stop.close()
        thread.join()

    atexit.register(finish)
    return address


def programs():
    """Every program this script starts from here on ends with it"""
    _begin()


def _drop(path, entry):
    shutil.rmtree(path, ignore_errors=True)
    if entry and not os.path.lexists(path):
        try:
            os.unlink(entry)
        except OSError:
            pass


def _sweep(d):
    """The folders that stayed: past KEEP of their prefix, or DAYS old, go"""
    old = {}
    for name in os.listdir(d):
        entry, path = os.path.join(d, name), os.path.join(os.path.dirname(d), name)
        try:
            with open(entry) as f:
                pid, prefix = f.read().split('\n')[:2]
            made = os.stat(entry).st_mtime
            if _runs(int(pid)):
                continue
        except (OSError, ValueError):
            continue            # another check took it away, or writes it now
        old.setdefault(prefix, []).append((made, path, entry))
    for of_one in old.values():
        for i, (made, path, entry) in enumerate(sorted(of_one, reverse=True)):
            if i >= KEEP or time.time() - made > DAYS * 86400 or not os.path.lexists(path):
                _drop(path, entry)


def _finish(pid):
    if os.getpid() != pid:      # a fork of the script: not its folders
        return
    # atexit ignores exceptions. A cleanup failure must change the status.
    try:
        _close()
    except BaseException:
        import traceback
        traceback.print_exc()
        os._exit(1)


def _close():
    subprocess.Popen = _popen
    os.close(_writer)
    _control.close()
    status = _keeper.wait()
    if status:
        _end['failed'] = True
        print(f'FAIL scratch keeper exited with status {status}', file=sys.stderr, flush=True)
    for path, entry in _made.items():
        if entry:
            with open(entry) as f:
                fields = f.read().splitlines()
            if len(fields) != 3 or fields[0] != str(os.getpid()) or fields[2] != _tag:
                raise RuntimeError(f'scratch registry changed for {path}')
        if _end['failed'] and not _end['stopped'] and os.path.isdir(path):
            print(f'  scratch folder kept: {path}', flush=True)
        else:
            _drop(path, entry)
    if status:
        sys.stdout.flush()
        sys.stderr.flush()
        os._exit(1)


def folder(prefix):
    """A new scratch folder's path"""
    d = _list()
    if d:
        _sweep(d)
    _begin()
    path = tempfile.mkdtemp(prefix=prefix)
    entry = os.path.join(d, os.path.basename(path)) if d else None
    if entry:
        with open(entry, 'x') as f:
            f.write(f'{os.getpid()}\n{prefix}\n{_tag}\n')
    _made[path] = entry
    return path


if __name__ == '__main__':
    if len(sys.argv) == 4 and sys.argv[1] == '--keep':
        _keep(int(sys.argv[2]), int(sys.argv[3]))
    elif len(sys.argv) >= 3 and sys.argv[1] == '--shell':
        programs()
        result = subprocess.call(['sh', sys.argv[2], '--scratch-child', *sys.argv[3:]])
        sys.exit(result if result >= 0 else 128 - result)
    else:
        sys.exit('usage: scratch.py --shell SCRIPT [ARGS...]')
