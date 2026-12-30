#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-pmdrop: a port's zip in Roms/Ports installs by itself
(res/portmaster/pm-drop.py), over a scratch card and a stand-in for
PortMaster's installer that unpacks, refuses, ends in an error or is cut off
halfway as asked. No network, and nothing of PortMaster's.
"""
import fcntl
import json
import os
import signal
import subprocess
import sys
import tempfile
import time
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # python3 -I leaves it out
import scratch  # noqa: E402

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parent.parent
DROP = ROOT / "res/portmaster/pm-drop.py"
fails = 0

# PortMaster's `harbourmaster ... install ZIP`, as far as pm-drop.py leans on
# it: the files unpacked, port.json written last, 255 for a zip it refuses
FAKE = r'''
import json, os, sys, time, zipfile
top = os.path.dirname(os.path.abspath(__file__))
how = open(os.path.join(top, "how")).read()
open(os.path.join(top, "calls"), "a").write(json.dumps(sys.argv[1:]) + "\n")
assert sys.argv[1:-1] == ["--quiet", "--offline", "--no-check", "--no-colour", "--no-log", "install"]
into = os.environ["HM_PORTS_DIR"]
assert into == os.environ["HM_SCRIPTS_DIR"] and os.environ["HM_TOOLS_DIR"] == os.path.dirname(top)
if how == "crash":
    sys.exit(0)
if how == "slow-refuse":
    # As it does on a full card: what it added gone again, and 255
    half = os.path.join(top, "half")
    open(half, "w").close(); time.sleep(0.5); os.unlink(half); sys.exit(255)
if how == "refuse":
    print("Port has no scripts, aborting."); sys.exit(255)
with zipfile.ZipFile(sys.argv[-1]) as z:
    names = [i for i in z.infolist()]
    for k, i in enumerate(names):
        z.extract(i, into)
        if how in ("cut", "error") and k == 2:
            if how == "error":
                raise RuntimeError("no such luck")
            open(os.path.join(top, "half"), "w").close()
            time.sleep(60)
first = next(i.filename.split("/")[0] for i in names if "/" in i.filename)
with open(os.path.join(into, first, "port.json"), "w") as f:
    json.dump({"status": "Installed"}, f)
'''


def check(what, good, note=""):
    global fails
    print("  %s %s%s" % ("ok  " if good else "FAIL", what, "" if good or note == "" else ": %s" % (note,)))
    fails += not good


class Card:
    def __init__(self, tmp, name, pm=True):
        self.top, self.more = tmp / name, ""
        self.ports, self.mem = self.top / "Roms/Ports", self.top / "mem"
        self.pm = self.ports / "PortMaster"
        self.ports.mkdir(parents=True)
        if pm:
            self.add_pm()

    def add_pm(self):
        self.pm.mkdir()
        (self.pm / "harbourmaster").write_text(FAKE)
        (self.pm / "version").write_text("2026.12.16-1557\n")
        self.how("")

    def how(self, word):
        (self.pm / "how").write_text(word)

    def zip(self, name, *files, size=1000):
        with zipfile.ZipFile(self.ports / name, "w", zipfile.ZIP_DEFLATED) as z:
            for f in files:
                z.writestr(f, b"" if f.endswith("/") else b"x" * size)
        return (self.ports / name).read_bytes()

    def command(self, into=""):
        # Without syncfs (macOS) it waits for every disk of the computer
        code = ("import os,sys,runpy\nif sys.platform == 'darwin': os.sync = lambda: None\n"
                "%s\nsys.argv = sys.argv[1:]\nrunpy.run_path(sys.argv[0], run_name='__main__')\n" % self.more)
        return [sys.executable, "-I", "-c", code, str(DROP), "--ports", str(self.ports), "--into", str(into),
                "--run", str(self.mem), "--said", str(self.top / "said")]

    def run(self, into=""):
        r = subprocess.run(self.command(into), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        self.log = r.stdout
        return r.returncode

    def lines(self):
        try:
            return [tuple(x.split("\t")) for x in (self.mem / "zips").read_text().splitlines()]
        except OSError:
            return []

    def kinds(self):
        return [x[1] for x in self.lines()]

    def calls(self):
        try:
            return len((self.pm / "calls").read_text().splitlines())
        except OSError:
            return 0

    def tree(self, where=None):
        where = where or self.ports
        return {str(p.relative_to(where)): p.read_bytes() for p in where.rglob("*")
                if p.is_file() and self.pm not in p.parents}


STAR = ("Star Farm.sh", "starfarm/", "starfarm/game.bin", "starfarm/data/a.png")


def installs(tmp):
    c = Card(tmp, "installs")
    c.zip("star farm (v2).ZIP", *STAR)
    check("a port's zip is installed", c.run() == 0 and set(c.tree()) == {
        "Star Farm.sh", "starfarm/game.bin", "starfarm/data/a.png", "starfarm/port.json"}, sorted(c.tree()))
    check("it says it starts and that it is in, by the port's name",
          [x[1:] for x in c.lines()] == [("installing", "0", "Star Farm"), ("installed", "0", "Star Farm")], c.lines())
    c.run()
    check("nothing more with no zip left", len(c.lines()) == 2 and c.calls() == 1)
    c.zip("a.zip", "A.sh", "a/x")
    c.zip("b.zip", "B.sh", "b/x")
    c.run()
    check("two at once go one after the other, their numbers going on",
          [(x[0], x[1], x[3]) for x in c.lines()[2:]] == [
              ("3", "installing", "A"), ("4", "installed", "A"), ("5", "installing", "B"), ("6", "installed", "B")],
          c.lines())


def second_card(tmp):
    c = Card(tmp, "second")
    two = c.top / "second/roms/ports"
    two.mkdir(parents=True)
    c.zip("s.zip", *STAR)
    c.run(two)
    check("PortMaster's ports on the second card go there, the zip from the first",
          "Star Farm.sh" in c.tree(two) and c.tree() == {} and c.kinds() == ["installing", "installed"], c.log)
    (c.ports / "Moon.sh").write_text("the first card's")
    before = c.zip("m.zip", "Moon.sh", "moon/a")
    c.run(two)
    check("one that is on the first card is there already",
          c.kinds()[-1] == "there" and (c.ports / "m.zip").read_bytes() == before and not (two / "moon").exists())


def stays(tmp):
    c = Card(tmp, "stays")
    (c.ports / "Star Farm.sh").write_text("mine")
    (c.ports / "starfarm").mkdir()
    (c.ports / "starfarm/save.dat").write_text("a save")
    c.zip("again.zip", *STAR)
    before = c.tree()
    c.run()
    check("a port that is there stays as it is, its zip too", c.tree() == before and c.calls() == 0)
    check("said once", c.kinds() == ["there"] and (c.run(), c.kinds())[1] == ["there"], c.lines())
    (c.ports / "Star Farm.sh").unlink()
    (c.ports / "starfarm/game.bin").write_text("the player's own")
    before = c.tree()
    c.run()
    check("nor is a file of a folder left behind", c.tree() == before and c.calls() == 0, c.log)
    (c.ports / "starfarm/game.bin").unlink()
    c.run()
    check("a folder with none of its files is the player's game data: the port goes in, the data stays",
          c.kinds()[-2:] == ["installing", "installed"] and (c.ports / "starfarm/save.dat").read_text() == "a save")


def refused(tmp):
    c = Card(tmp, "refused")
    good = ("Star Farm.sh", "starfarm/a")
    c.zip("data.zip", "music/a.ogg")
    c.zip("alone.zip", "Star Farm.sh")
    c.zip("out.zip", *good, "../x")
    c.zip("pm.zip", "Install.sh", "PortMaster/a")
    whole = c.zip("cut.zip", *good)
    (c.ports / "cut.zip").write_bytes(whole[:-30])
    (c.ports / "page.zip").write_text("<html>")
    before = c.tree()
    c.run()
    names = ["alone.zip", "cut.zip", "data.zip", "out.zip", "page.zip", "pm.zip"]
    check("what is no port stays, and is named by its file",
          c.tree() == before and [x[1:] for x in c.lines()] == [("not-port", "0", n) for n in names], c.lines())
    c.run()
    check("said once for each", len(c.lines()) == len(names))
    c.zip("data.zip", "Data.sh", "data/a", size=2000)
    c.run()
    check("another zip under the same name is looked at anew", c.kinds()[-1] == "installed", c.lines())
    n = len(c.lines())
    for name in ("PortMaster.zip", "runtimes.full.aarch64.zip", "dark.theme.zip", "._star.zip"):
        c.zip(name, *good)
    (c.ports / "folder.zip").mkdir()
    c.run()
    check("PortMaster's own, its themes, a computer's leftover and a folder are passed over", len(c.lines()) == n)
    c.how("refuse")
    c.zip("odd.zip", "Odd.sh", "odd/a")
    before = c.tree()
    c.run()
    check("one PortMaster itself refuses is said the same", c.kinds()[-2:] == ["installing", "not-port"]
          and c.tree() == before, c.lines()[-2:])


def too_deep(tmp):
    """All of the port in the card's own folders, as some are packed"""
    for around in ("ports/", "Roms/ports/"):
        c = Card(tmp, "deep" + around.replace("/", "-"))
        c.zip("deep.zip", "LICENSE", "README.md", *([around[:5], around] if around[0] == "R" else [around]),
              *(around + f for f in STAR))
        c.run()
        check("a port in %s goes in where it belongs, what was beside it not" % around, set(c.tree()) == {
            "Star Farm.sh", "starfarm/game.bin", "starfarm/data/a.png", "starfarm/port.json"}
            and c.kinds() == ["installing", "installed"] and (c.ports / "starfarm/game.bin").read_bytes() == b"x" * 1000,
            (c.log, sorted(c.tree())))
        check("its zip and the copy of it are gone", c.calls() == 1 and not list(c.ports.glob("*.zip"))
              and not (c.ports / ".zyperos-port-zip").exists())
    c = Card(tmp, "deepno")
    inner = tuple("ports/" + f for f in STAR)
    c.zip("a-two.zip", *inner, "saves/x")
    c.zip("c-out.zip", *inner, "ports/../../x")
    c.zip("d-other.zip", *("game/" + f for f in STAR))
    c.zip("e-deeper.zip", *("x/ports/" + f for f in STAR))
    c.zip("f-pm.zip", *inner, "ports/PortMaster/version")
    c.zip("g-spelled.zip", *inner, "Ports/starfarm/b")
    before = c.tree()
    c.run()
    check("any other folder around it is refused", c.kinds() == ["not-port"] * 6 and c.tree() == before, c.lines())
    c = Card(tmp, "deepthere")
    (c.ports / "Star Farm.sh").write_text("mine")
    c.zip("deep.zip", *inner)
    before = c.tree()
    c.run()
    check("one that is there is not touched", c.kinds() == ["there"] and c.tree() == before)
    c = Card(tmp, "deepbad")
    whole = bytearray(c.zip("deep.zip", *inner))
    at = whole.index(b"ports/starfarm/game.bin") + len("ports/starfarm/game.bin")
    whole[at:at + 4] = b"\xff\xff\xff\xff"
    (c.ports / "deep.zip").write_bytes(whole)
    before = c.tree()
    c.run()
    check("a damaged one leaves nothing", c.kinds() == ["installing", "not-port"] and c.tree() == before
          and c.calls() == 0, (c.log, sorted(c.tree())))


def no_portmaster(tmp):
    c = Card(tmp, "nopm", pm=False)
    c.zip("s.zip", *STAR)
    c.run()
    c.run()
    check("with no PortMaster the zip waits, said once", c.kinds() == ["need-pm"] and "s.zip" in c.tree())
    c.add_pm()
    c.run()
    check("and goes in once it is there", c.kinds() == ["need-pm", "installing", "installed"], c.lines())


def errors(tmp):
    for how, what in (("crash", "PortMaster ends with 0 and no port"), ("error", "PortMaster ends in an error")):
        c = Card(tmp, how)
        c.how(how)
        c.zip("s.zip", *STAR)
        before = c.tree()
        c.run()
        check("%s: not called installed, no file left, the zip there" % what,
              c.tree() == before and c.kinds() == ["installing"], (c.lines(), sorted(c.tree())))
        check("the log says that PortMaster crashed, and of which zip",
              "PortMaster itself CRASHED" in c.log and "s.zip is NOT installed" in c.log, c.log)
        c.run()
        check("not tried again at every reading", c.calls() == 1)
        c.how("")
        (c.pm / "version").write_text("2027.01.01-0000\n")
        c.run()
        check("but with another PortMaster", c.kinds()[-1] == "installed", c.lines())


def power_cut(tmp):
    c = Card(tmp, "cut")
    (c.ports / "starfarm").mkdir()
    (c.ports / "starfarm/mine.dat").write_text("mine")
    c.zip("s.zip", *STAR)
    c.how("cut")
    p = subprocess.Popen(c.command(), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
    t = time.monotonic()
    while not (c.pm / "half").exists() and time.monotonic() - t < 30:
        time.sleep(0.02)
    with open(c.mem / "zip-lock") as a, open(c.mem / "lock") as b:
        held = 0
        for f in (a, b):
            try:
                fcntl.flock(f, fcntl.LOCK_SH | fcntl.LOCK_NB)
            except OSError:
                held += 1
    check("both locks are held while it runs", held == 2)
    check("a second run is turned away", c.run() == 3)
    os.killpg(p.pid, signal.SIGKILL)
    p.wait()
    note = json.loads((c.ports / ".zyperos-port-install").read_text())
    check("cut off halfway, the note has what was new and no file of the player's",
          "Star Farm.sh" in note["files"] and "starfarm/mine.dat" not in note["files"], note)
    # The player's own file came into the half port since
    (c.ports / "starfarm/late.dat").write_text("late")
    c.how("")
    c.run()
    left = c.tree()
    check("the next run starts again and it is whole, the player's files kept",
          c.kinds()[-1] == "installed" and left["starfarm/mine.dat"] == b"mine" and left["starfarm/late.dat"] == b"late"
          and left["starfarm/game.bin"] == b"x" * 1000 and "s.zip" not in left, c.log)
    check("no note left", ".zyperos-port-install" not in left)

    # The zip gone meanwhile: the half port goes, and nothing else
    c = Card(tmp, "gone")
    (c.ports / "starfarm/data").mkdir(parents=True)
    (c.ports / "Star Farm.sh").write_text("half")
    (c.ports / "starfarm/data/a.png").write_text("half")
    (c.ports / "Other.sh").write_text("other")
    (c.ports / ".zyperos-port-install").write_text(json.dumps(
        {"zip": "s.zip", "stamp": [1, 1], "files": ["Star Farm.sh", "starfarm/data/a.png", "../../out", "/etc/x",
                                                     "PortMaster/version"], "done": False}))
    (c.top / "out").write_text("out")
    c.run()
    check("a half port whose zip is gone goes, and no file outside it",
          c.tree() == {"Other.sh": b"other"} and not (c.ports / "starfarm").exists()
          and (c.top / "out").exists() and (c.pm / "version").exists(), sorted(c.tree()))

    # Cut off after the port was on the card, before its zip was removed
    c = Card(tmp, "done")
    c.zip("s.zip", *STAR)
    st = (c.ports / "s.zip").stat()
    (c.ports / "Star Farm.sh").write_text("in")
    (c.ports / ".zyperos-port-install").write_text(json.dumps(
        {"zip": "s.zip", "stamp": [st.st_size, int(st.st_mtime)], "files": [], "done": True}))
    c.run()
    check("one that was in already keeps its files, its zip goes, nothing said",
          c.tree() == {"Star Farm.sh": b"in"} and c.lines() == [], (c.lines(), sorted(c.tree())))
    (c.ports / ".zyperos-port-install").write_text('{"zip": "s.z')
    c.zip("n.zip", "N.sh", "n/a")
    c.run()
    check("half a note stops nothing", c.kinds() == ["installing", "installed"]
          and ".zyperos-port-install" not in c.tree(), c.log)


def full_card(tmp):
    """The room is asked of the card: a zip that says it holds more than any
    card has"""
    c = Card(tmp, "full")
    c.zip("s.zip", *STAR)
    data = bytearray((c.ports / "s.zip").read_bytes())
    at = data.rindex(b"PK\x01\x02")
    data[at + 24:at + 28] = (0xFFFFFFF0).to_bytes(4, "little")
    (c.ports / "s.zip").write_bytes(data)
    c.more = ("class V: f_bavail, f_frsize = 1000, 32768\n"
              "os.statvfs = lambda p: V")
    c.run()
    c.run()
    check("no room: nothing starts, what it needs is said, once",
          c.kinds() == ["no-room"] and int(c.lines()[0][2]) > 0xFFFFFFF0 and c.lines()[0][3] == "Star Farm"
          and c.calls() == 0 and list(c.tree()) == ["s.zip"], (c.lines(), sorted(c.tree())))
    c.zip("s.zip", *STAR)
    c.how("slow-refuse")
    c.more = ("class V: f_bavail, f_frsize = 1 << 20, 4096\n"
              "class W: f_bavail, f_frsize = 10, 4096\n"
              "half = %r\nos.statvfs = lambda p: W if os.path.exists(half) else V") % str(c.pm / "half")
    c.run()
    check("room taken by something else meanwhile is no room, and not a zip that is no port",
          c.kinds()[-2:] == ["installing", "no-room"] and list(c.tree()) == ["s.zip"], c.lines())
    c.how("")
    c.more = ""
    c.run()
    check("with room it goes in", c.kinds()[-1] == "installed", c.lines())


def main():
    print("check-pmdrop:")
    with tempfile.TemporaryDirectory(prefix="zyperos-pmdrop-") as t:
        for part in (installs, second_card, stays, refused, too_deep, no_portmaster, errors, power_cut, full_card):
            part(Path(t))
    check("the card gets it", "res/portmaster/pm-drop.py" in (ROOT / "mk/payload.sh").read_text())
    head = (ROOT / "src/portzip.h").read_text()
    text = DROP.read_text()
    check("the launcher looks for its own names", all(
        '"%s"' % n in head and '"%s"' % n in text for n in ("zip-lock", "zips", ".zyperos-port-install")))
    print("check-pmdrop: %s" % ("%d failure(s)" % fails if fails else "ok"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
