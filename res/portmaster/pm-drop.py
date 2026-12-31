#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""pm-drop: a port's zip put into Roms/Ports is installed, by PortMaster's own
installer and with no screen of PortMaster's.

    python3 -I pm-drop.py --ports /mnt/SDCARD/Roms/Ports [--into FOLDER]
                          [--run /tmp/zyperos-pm] [--said FILE]

The launcher starts this after it read the shelves (src/portzip.h) when there
is a zip in Roms/Ports, or a note of an install that was cut off. Each zip
PortMaster accepts (pm-zips.py's scripts()) goes to its `harbourmaster
--offline install`, which its stable release and those since have alike. What
is around it is here, since PortMaster does none of it for a zip given by
name:

  - A port that is there stays as it is: PortMaster would write over it. One
    whose folder alone is there (a player's game data, put in first) is
    installed when no file of the zip is in it.
  - A port packed one folder too deep, all of it in `ports/` or `roms/ports/`
    as a card's own folders are, is refused by PortMaster. A copy of its zip
    without that folder goes in, made beside the ports and removed after.
  - Room for the whole port is asked of the card before the first file.
  - PortMaster keeps no note of an install cut off by the power. NOTE, beside
    the ports, has the files that were new, written before the first of them:
    the next run removes those and no other, and starts again from the zip.
  - PortMaster's command says 0 after some errors of its own too, so a port is
    installed when its files are there. The zip goes only after they are on
    the card (sync).

--into is the second card's Ports folder, where the player keeps PortMaster's
ports there. PortMaster itself and the zips are in --ports.

--run is a folder in memory: `lock`, which pm-install.py takes too, so the two
never run at once; `zip-lock`, by which the launcher tells this run from that
one; and `zips`, what happened, for the launcher to say: a line for each,
NUMBER, KIND, BYTES and NAME with tabs between, the number never used twice.
The kinds: installing, installed, no-room (BYTES it needs), not-port, there,
need-pm. The last four are said once for a zip: --said, on the card, has
which. A port that needs a runtime gets it as it first starts
(port-runtimes.py).
"""
import argparse
import ctypes
import errno
import fcntl
import importlib.util
import json
import os
import shutil
import signal
import subprocess
import sys
import threading
import time
import zipfile
import zlib

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("pm_zips", os.path.join(HERE, "pm-zips.py"))
pm_zips = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(pm_zips)

NOTE = ".zyperos-port-install"
# Left free for the card's own tables, the port's port.json and PortMaster's
# lists
MARGIN = 32 << 20
# A port of several GB on a slow card takes minutes; a run longer than this
# hangs
LONGEST = 3600
# What PortMaster takes at the top of a zip beside scripts, into the port's
# folder (its harbourmaster/config.py)
LOOSE = ("cover.jpg", "cover.png", "gameinfo.xml", "port.json", "readme.md", "screenshot.jpg", "screenshot.png")
KEPT_LINES = 16
# The folders of a card a port's zip may have around it, and where the copy
# without them is made, beside the ports
AROUND = ("ports", "roms/ports")
COPY = ".zyperos-port-zip"

child = None


def log(msg):
    print("port zip: " + msg, file=sys.stderr, flush=True)


def write_whole(path, text):
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8", errors="surrogateescape") as f:
        f.write(text)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, path)


def settle(folder):
    """All of `folder`'s card written to it, an OSError where that failed.
    The card alone: not the wait for every other one's writes too"""
    try:
        syncfs = ctypes.CDLL(None, use_errno=True).syncfs
    except (AttributeError, OSError):
        return os.sync()                           # not Linux
    fd = os.open(folder, os.O_RDONLY)
    try:
        if syncfs(fd):
            e = ctypes.get_errno()
            raise OSError(e, os.strerror(e), folder)
        os.fsync(fd)                   # and out of the card's own write cache
    finally:
        os.close(fd)


class Zip:
    """A zip as it is to be installed: `scripts` empty for one PortMaster
    would refuse"""

    def __init__(self, path):
        self.path, self.name = path, os.path.basename(path)
        self.around, self.scripts = "", pm_zips.scripts(path)
        if not self.scripts:
            self.around, self.scripts = inside(path)
        if not self.scripts:
            return
        self.title = self.scripts[0][:-3]
        with zipfile.ZipFile(path) as z:
            infos = [i for i in z.infolist() if i.filename.startswith(self.around) and i.filename != self.around]
        self.files = [(i.filename[len(self.around):], i) for i in infos if not i.is_dir()]
        self.first = next(n.split("/")[0] for n in (i.filename[len(self.around):] for i in infos) if "/" in n)
        if any(i.flag_bits & 1 for _, i in self.files):
            self.scripts = []                      # with a password

    def places(self):
        """Each file's place under the Ports folder, and its size: None
        where the installer writes in it, -1 where its releases differ on
        the place"""
        for name, i in self.files:
            parts = name.split("/")
            if len(parts) == 1 and parts[0].lower() in LOOSE:
                yield self.first + "/" + parts[0], -1
            elif len(parts) == 2 and parts[1].lower().endswith(".port.json"):
                yield name, -1
            elif name in self.scripts or parts[-1] == "port.json":
                yield name, None                   # signed, or written anew
            else:
                yield name, i.file_size

    def there(self, into, ports):
        """Whether a port of it is on a card, so nothing of it is touched"""
        if any(os.path.lexists(os.path.join(d, s)) for d in {into, ports} for s in self.scripts):
            return True
        return any("/" in p and os.path.lexists(os.path.join(into, p)) for p, _ in self.places())

    def needs(self, cluster):
        need = sum((i.file_size + cluster - 1) // cluster * cluster for _, i in self.files) + MARGIN
        # The copy packs quicker and a little larger
        return need + (sum(min(i.file_size, i.compress_size * 2) for _, i in self.files) if self.around else 0)

    def copy(self, to):
        """The zip without the folder around the port; what was beside that
        folder, a licence or a readme, is not the port's"""
        os.makedirs(os.path.dirname(to), exist_ok=True)
        with zipfile.ZipFile(self.path) as z, zipfile.ZipFile(to, "w") as out:
            for name, i in self.files:
                new = zipfile.ZipInfo(name, i.date_time)
                new.external_attr, new.file_size = i.external_attr, i.file_size
                new.compress_type = i.compress_type if i.compress_type == zipfile.ZIP_STORED else zipfile.ZIP_DEFLATED
                with z.open(i) as src, out.open(new, "w") as dst:
                    shutil.copyfileobj(src, dst, 1 << 20)


def inside(path):
    """The folder around a port packed one too deep, with its slash, and the
    port's scripts; ("", []) for any other zip. It holds all of the zip but
    loose files beside it (a script there makes it PortMaster's own kind)."""
    try:
        with zipfile.ZipFile(path) as z:
            names = z.namelist()
    except (OSError, ValueError, NotImplementedError, zipfile.BadZipFile):
        return "", []
    if any(n.startswith("/") or ".." in n.split("/") or "\\" in n for n in names):
        return "", []
    deep = [n for n in names if "/" in n]
    for around in AROUND:
        k = len(around) + 1
        # "roms/" alone is an entry of its own in some
        if not deep or any(n[:k].lower() != around + "/" and n.lower() != "roms/" for n in deep):
            continue
        inner = [n[k:] for n in deep if len(n) > k]
        tops = {n.split("/")[0].lower() for n in inner if "/" in n}
        found = [n for n in inner if "/" not in n and n.lower().endswith(".sh")]
        # One spelling of it: the folder is cut off by its name
        spelled = {n[:k] for n in deep if len(n) >= k}
        if tops and found and "portmaster" not in tops and len(spelled) == 1:
            return spelled.pop(), found
    return "", []


def remove_new(into, files):
    """The files an install added, and the folders that leaves empty; what
    else is in one, the player's, keeps its folder"""
    folders = set()
    for p in files:
        parts = p.split("/")
        if p.startswith("/") or ".." in parts or parts[0].lower() in ("", "portmaster"):
            continue
        try:
            os.unlink(os.path.join(into, p))
        except OSError:
            pass
        while len(parts) > 1:
            parts.pop()
            folders.add("/".join(parts))
    for d in sorted(folders, key=len, reverse=True):
        try:
            os.rmdir(os.path.join(into, d))
        except OSError:
            pass


def stamp(path):
    st = os.stat(path)
    return [st.st_size, int(st.st_mtime)]


def drop_zip(path, was):
    """The zip that was installed, and no other that has its name since"""
    try:
        if stamp(path) == was:
            os.unlink(path)
    except OSError:
        pass


def mend(into, ports):
    """An install the power, or the card taken out, cut off"""
    path = os.path.join(into, NOTE)
    try:
        with open(path, encoding="utf-8", errors="surrogateescape") as f:
            note = json.load(f)
        name, was = os.path.basename(note["zip"]), note["stamp"]
        files, done = [str(p) for p in note["files"]], note["done"]
    except FileNotFoundError:
        return
    except (OSError, ValueError, KeyError, TypeError):
        # Half a note is from before the first file
        log("a note that cannot be read, removed")
    else:
        if done:
            drop_zip(os.path.join(ports, name), was)
            settle(ports)
        else:
            log("%s was cut off: its files go, and it starts again" % name)
            remove_new(into, files)
    settle(into)
    try:
        os.unlink(path)
    except OSError:
        pass
    settle(into)


class Run:
    def __init__(self, args):
        self.ports, self.into, self.run = args.ports, args.into or args.ports, args.run
        self.pm = os.path.join(self.ports, "PortMaster")
        self.said_path, self.said, self.tail = args.said, {}, []
        try:
            with open(self.said_path, encoding="utf-8", errors="surrogateescape") as f:
                for line in f:
                    key, _, why = line.rstrip("\n").rpartition("\t")
                    self.said[key] = why
        except (OSError, TypeError):
            pass

    def say(self, kind, name, size=0):
        path = os.path.join(self.run, "zips")
        try:
            with open(path, encoding="utf-8", errors="surrogateescape") as f:
                lines = f.read().splitlines()
        except OSError:
            lines = []
        n = int(lines[-1].split("\t")[0]) + 1 if lines else 1
        name = "".join(" " if c in "\t\r\n" else c for c in name)
        lines.append("%d\t%s\t%d\t%s" % (n, kind, size, name))
        write_whole(path, "\n".join(lines[-KEPT_LINES:]) + "\n")
        log("%s: %s" % (kind, name))

    def key(self, z):
        return "\t".join([z.name] + [str(n) for n in stamp(z.path)])

    def once(self, z, kind, name, size=0, started=False):
        """Said once for this zip: not at every reading of the shelves. One
        that was said to start is always said to end"""
        key = self.key(z)
        if self.said.get(key) == kind and not started:
            return
        self.said[key] = kind
        if not kind.startswith("broke"):
            self.say(kind, name, size)

    def keep_said(self):
        """Only of the zips still there"""
        there = {self.key(Zip0(p)) for p in self.zips()}
        text = "".join("%s\t%s\n" % kv for kv in self.said.items() if kv[0] in there)
        try:
            with open(self.said_path, encoding="utf-8", errors="surrogateescape") as f:
                if f.read() == text:
                    return
        except OSError:
            if not text:
                return
        write_whole(self.said_path, text)

    def zips(self):
        for name in sorted(os.listdir(self.ports)):
            low, path = name.lower(), os.path.join(self.ports, name)
            if (low.endswith(".zip") and not low.endswith(".theme.zip") and not low.startswith((".", "runtimes"))
                    and low != "portmaster.zip" and os.path.isfile(path) and not os.path.islink(path)):
                yield path

    def installer(self, path):
        """PortMaster's own, with nothing asked of the network"""
        global child
        env = dict(os.environ, HM_TOOLS_DIR=self.ports, HM_PORTS_DIR=self.into, HM_SCRIPTS_DIR=self.into)
        child = subprocess.Popen(
            [sys.executable, os.path.join(self.pm, "harbourmaster"), "--quiet", "--offline", "--no-check",
             "--no-colour", "--no-log", "install", path],
            cwd=self.pm, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        done = threading.Event()
        watch = threading.Thread(target=self.watch_room, args=(done,), daemon=True)
        watch.start()
        tail = []
        stop = signal.signal(signal.SIGALRM, lambda *_: child.kill())
        signal.alarm(LONGEST)
        for line in child.stdout:
            # A line for each file: only the last ones are of use in the log
            tail = (tail + [line.decode("utf-8", "replace").rstrip()])[-12:]
        code = child.wait()
        signal.alarm(0)
        signal.signal(signal.SIGALRM, stop)
        child = None
        done.set()
        watch.join()
        self.tail = tail
        return code

    def watch_room(self, done):
        """The least room there was meanwhile. PortMaster answers a full card
        as it answers a zip that is no port, its own files gone again: then
        there is room, and nothing left to see"""
        while not done.wait(0.05):
            try:
                self.least = min(self.least, self.room()[0])
            except OSError:
                pass

    def version(self):
        try:
            with open(os.path.join(self.pm, "version")) as f:
                return f.read(40).strip()
        except (OSError, ValueError):
            return ""

    def fix(self):
        """launch.sh's pm_fix, of the one release that needs it"""
        if self.version() == "2026.06.23-0015":
            subprocess.run([sys.executable, "-I", os.path.join(HERE, "pm-fix.py"), self.pm],
                           stdin=subprocess.DEVNULL)

    def room(self):
        v = os.statvfs(self.into)
        return v.f_bavail * v.f_frsize, v.f_frsize

    def install(self, z):
        free, cluster = self.room()
        need = z.needs(cluster)
        if free < need:
            return self.once(z, "no-room", z.title, need)
        places = list(z.places())
        new = [p for p, _ in places] + [z.first + "/port.json"]
        new = [p for p in dict.fromkeys(new) if not os.path.lexists(os.path.join(self.into, p))]
        note = {"zip": z.name, "stamp": stamp(z.path), "files": new, "done": False}
        self.tail, self.least = [], free
        path, given = os.path.join(self.into, NOTE), z.path
        if z.around:
            new.append(COPY + "/" + z.name)
            given = os.path.join(self.into, new[-1])
        write_whole(path, json.dumps(note))
        settle(self.into)
        self.say("installing", z.title)
        self.fix()
        try:
            if z.around:
                z.copy(given)
            code = self.installer(given)
        except (zipfile.BadZipFile, zlib.error, EOFError, NotImplementedError, OSError) as e:
            log("%s: %s" % (z.name, e))
            code = None if isinstance(e, OSError) else 255
        if z.around:
            remove_new(self.into, new[-1:])
        if code == 0 and self.whole(z, places):
            settle(self.into)
            note.update(files=[], done=True)
            write_whole(path, json.dumps(note))
            settle(self.into)
            drop_zip(z.path, note["stamp"])
            settle(self.ports)
            os.unlink(path)
            return self.say("installed", z.title)
        for line in self.tail:
            log("| " + line[:200])
        remove_new(self.into, new)
        settle(self.into)
        os.unlink(path)
        # MARGIN was free over all of it: under it, something else took room
        if min(self.least, self.room()[0]) < MARGIN or self.room()[0] < need:
            self.once(z, "no-room", z.title, need, started=True)
        elif code == 255:
            self.once(z, "not-port", z.name, started=True)       # it looked, and refused
        elif code is None:
            # The card's error, not PortMaster's: tried again next time
            log("PortMaster's installer did not run: %s is NOT installed, the zip is still there" % z.name)
        else:
            # PortMaster itself ended in an error. Not the zip's fault, so
            # nothing is said of it; it is not tried again at every reading
            log("PortMaster itself CRASHED (status %s), its last lines above. %s is NOT installed, nothing of it "
                "is left, the zip is still there, and no toast says so" % (code, z.name))
            self.once(z, "broke " + self.version(), z.name)

    def whole(self, z, places):
        for p, size in places + [(z.first + "/", None)]:
            if size == -1:
                continue
            try:
                st = os.stat(os.path.join(self.into, p))
            except OSError:
                log("%s is not there after the install" % p)
                return False
            if size is not None and st.st_size != size:
                log("%s has %d bytes, not %d" % (p, st.st_size, size))
                return False
        return True

    def all(self):
        mend(self.into, self.ports)
        if self.into != self.ports:
            mend(self.ports, self.ports)
        for path in list(self.zips()):
            try:
                before = stamp(path)
                z = Zip(path)
                if not z.scripts:
                    # One still being copied is not a bad one
                    time.sleep(1)
                    if stamp(path) == before:
                        self.once(z, "not-port", z.name)
                elif self.said.get(self.key(z)) in ("not-port", "broke " + self.version()):
                    pass
                elif z.there(self.into, self.ports):
                    self.once(z, "there", z.title)
                elif not os.path.isfile(os.path.join(self.pm, "harbourmaster")):
                    self.once(z, "need-pm", z.title)
                else:
                    self.install(z)
            except OSError as e:
                log("%s: %s" % (os.path.basename(path), e))
                if e.errno in (errno.EROFS, errno.EIO):
                    break
        self.keep_said()


class Zip0:
    """A zip by its name alone, for its key"""

    def __init__(self, path):
        self.path, self.name = path, os.path.basename(path)


def ended(*_):
    if child:
        child.kill()
    os._exit(2)


def held(path):
    f = open(path, "w")
    # The launcher looks at both for a moment, as pm-install.py says
    for _ in range(40):
        try:
            fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
            return f
        except OSError:
            time.sleep(0.05)
    return None


def main():
    ap = argparse.ArgumentParser(description="Install the port zips in Roms/Ports.")
    ap.add_argument("--ports", required=True)
    ap.add_argument("--into", default="")
    ap.add_argument("--run", default="/tmp/zyperos-pm")
    ap.add_argument("--said", required=True)
    args = ap.parse_args()
    os.makedirs(args.run, exist_ok=True)
    mine = held(os.path.join(args.run, "zip-lock"))
    one = mine and held(os.path.join(args.run, "lock"))
    if not one:
        log("another install is running")
        return 3
    signal.signal(signal.SIGTERM, ended)
    os.nice(5)
    Run(args).all()
    return 0


if __name__ == "__main__":
    sys.exit(main())
