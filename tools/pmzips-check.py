#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-pmzips: a port's zip in Roms/Ports goes to PortMaster's autoinstall
as PortMaster starts (res/portmaster/pm-zips.py, launch.sh's pm_zips), and
every other zip stays where it is, whole.

launch.sh's own function, run in sh, over a scratch card.
"""
import os
import re
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # python3 -I leaves it out
import scratch  # noqa: E402

scratch.programs()             # those it starts end with it

ROOT = Path(__file__).resolve().parent.parent
fails = 0


def check(what, good, note=""):
    global fails
    print("  %s %s%s" % ("ok  " if good else "FAIL", what, "" if good or not note else ": %s" % note))
    fails += not good


class Card:
    def __init__(self, tmp, name):
        self.top = tmp / name
        self.ports = self.top / "Roms/Ports"
        self.auto = self.ports / "PortMaster/autoinstall"
        (self.ports / "PortMaster").mkdir(parents=True)
        (self.top / "ZyperOS").mkdir()
        (self.top / "ZyperOS/portmaster").symlink_to(ROOT / "res/portmaster")
        (self.top / "bin").mkdir()
        self.calls, self.log = self.top / "calls", self.top / "log"
        stub = self.top / "bin/python3"
        stub.write_text('#!/bin/sh\nprintf x >> "%s"\nexec "%s" "$@"\n' % (self.calls, sys.executable))
        stub.chmod(0o755)

    def zip(self, name, *files):
        with zipfile.ZipFile(self.ports / name, "w") as z:
            for f in files:
                z.writestr(f, "x")
        return (self.ports / name).read_bytes()

    def run(self, second=""):
        text = (ROOT / "sd/zyperos/launch.sh").read_text()
        fn = re.search(r"^pm_zips\(\) \{\n.*?^\}\n", text, re.M | re.S).group(0)
        env = dict(os.environ, ROMS_PATH=str(self.top / "Roms"), ZYPEROS_DIR=str(self.top / "ZyperOS"),
                   LOG=str(self.log), SECOND=str(second), PATH="%s:%s" % (self.top / "bin", os.environ["PATH"]))
        r = subprocess.run(["sh", "-eu", "-c", fn + 'pm_zips "$SECOND"'], env=env, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT)
        check("it ends well and says nothing on the screen", r.returncode == 0 and not r.stdout, r)

    def said(self):
        return self.log.read_text() if self.log.exists() else ""


def moves(tmp):
    c = Card(tmp, "moves")
    port = ("Star Farm.sh", "starfarm/port.json", "starfarm/x.png")
    whole = c.zip("star farm (v2).zip", *port)
    c.zip("BIG.ZIP", "Big.sh", "big/", "big/a")
    c.run()
    check("a port's zip is in autoinstall, whole, its name kept",
          (c.auto / "star farm (v2).zip").read_bytes() == whole and not (c.ports / "star farm (v2).zip").exists())
    check("one with .ZIP too, as .zip, the one PortMaster looks for", os.listdir(c.auto).count("BIG.zip") == 1)
    check("the log has both", c.said().count("to PortMaster's autoinstall") == 2, c.said())
    n = c.calls.read_text()
    c.run()
    check("with no zip left, Python is not started", c.calls.read_text() == n)


def stays(tmp):
    c = Card(tmp, "stays")
    good = ("Star Farm.sh", "starfarm/a")
    (c.ports / "Here.sh").write_text("the player's")
    c.auto.mkdir()
    (c.auto / "taken.zip").write_text("the one waiting")
    second = c.top / "second"
    second.mkdir()
    (second / "Other.sh").write_text("")
    c.zip("deep.zip", "ports/Star Farm.sh", "ports/starfarm/a")
    c.zip("data.zip", "music/a.ogg")
    c.zip("json.zip", "starfarm/port.json", "starfarm/a")
    c.zip("alone.zip", "Star Farm.sh")
    c.zip("out.zip", *good, "../x")
    c.zip("out2.zip", *good, "starfarm/../../x")
    c.zip("root.zip", *good, "/etc/x")
    c.zip("PortMaster.zip", *good)
    c.zip("pm.zip", "Install.sh", "PortMaster/a")
    c.zip("runtimes.full.aarch64.zip", *good)
    c.zip("here.zip", "HERE.sh", "here/a")
    c.zip("other.zip", "Other.sh", "other/a")
    c.zip("taken.zip", *good)
    whole = c.zip("cut.zip", *good)
    (c.ports / "cut.zip").write_bytes(whole[:-30])
    (c.ports / "page.zip").write_text("<html>")
    (c.ports / "empty.zip").write_bytes(b"")
    (c.ports / "folder.zip").mkdir()
    before = {p.name: p.read_bytes() for p in c.ports.glob("*") if p.is_file()}
    c.run(second)
    after = {p.name: p.read_bytes() for p in c.ports.glob("*") if p.is_file()}
    check("every other zip stays as it was", before == after, sorted(set(before) ^ set(after)))
    check("autoinstall has only what waited, unchanged",
          os.listdir(c.auto) == ["taken.zip"] and (c.auto / "taken.zip").read_text() == "the one waiting")
    check("and the log says nothing", c.said() == "", c.said())


def over(tmp):
    c = Card(tmp, "over")
    (c.ports / "starfarm").mkdir()
    (c.ports / "starfarm/a").write_text("the player's")
    c.zip("s.zip", "Star Farm.sh", "starfarm/a")
    c.zip("m.zip", "Moon.sh", "moon/a")
    c.run()
    check("one with a file that is there stays, its port's script gone or not",
          (c.ports / "s.zip").exists() and os.listdir(c.auto) == ["m.zip"])
    c.zip("n.zip", "N.sh", "n/a")
    (c.ports / ".zyperos-port-install").write_text("{}")
    c.run()
    check("none goes while an install that was cut off waits", (c.ports / "n.zip").exists())


def cannot(tmp):
    c = Card(tmp, "cannot")
    whole = c.zip("a.zip", "A.sh", "a/a")
    c.auto.write_text("a file in its place")
    c.run()
    check("with no folder to be made, the zip stays, with no word",
          (c.ports / "a.zip").read_bytes() == whole and c.said() == "", c.said())


def main():
    print("check-pmzips:")
    with tempfile.TemporaryDirectory(prefix="zyperos-pmzips-") as t:
        for part in (moves, stays, over, cannot):
            part(Path(t))
    launch = (ROOT / "sd/zyperos/launch.sh").read_text()
    check("launch.sh runs it for PortMaster alone", launch.count('\t\tpm_zips "$pm_ports"\n') == 1
          and launch.index("\t\tpm_fix\n") < launch.index('\t\tpm_zips "$pm_ports"\n'))
    check("the card gets it", "res/portmaster/pm-zips.py" in (ROOT / "mk/payload.sh").read_text())
    print("check-pmzips: %s" % ("%d failure(s)" % fails if fails else "ok"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
