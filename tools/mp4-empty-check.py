#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The MP4 card with no playable files. Use temporary cards and the real launcher."""
from contextlib import closing
from pathlib import Path
import importlib.util
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile

import deskwalk as dw
import scratch

BIN = Path("build-native/zyperos").resolve()
PAGE = "MP4 / Library"


def fixture(base, games=True):
    for folder in ("ZyperOS", "Roms", "shared", "userdata", "web", "flags", "ctl"):
        (base / folder).mkdir(parents=True)
    line = next(row for row in Path("config/systems.cfg").read_text().splitlines()
                if row.startswith("sys|") and row.split("|")[4] == "NES")
    (base / "ZyperOS/systems.cfg").write_text(line + "\n")
    (base / "ZyperOS/system-icons").symlink_to(Path("design/systems/system-icons").resolve(), target_is_directory=True)
    if games:
        folder = base / "Roms" / line.split("|")[2]
        folder.mkdir()
        (folder / "Test.nes").touch()
    env = dict(os.environ, ZYPEROS_ROOT=str(base / "ZyperOS"), ZYPEROS_CARD=str(base),
               ZYPEROS_ROMS=str(base / "Roms"), ZYPEROS_USERDATA=str(base / "userdata"),
               ZYPEROS_SHARED=str(base / "shared"), ZYPEROS_WEB=str(base / "web"),
               ZYPEROS_FONT=str(Path("design/fonts/menu.ttf").resolve()), ZYPEROS_HEADLESS="1",
               SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software", SDL_AUDIODRIVER="dummy",
               ZYPEROS_FLAG_DIR=str(base / "flags"), ZYPEROS_CTL_DIR=str(base / "ctl"),
               ZYPEROS_CARD2=str(base / "second"), ZYPEROS_CARDSLOT_STATE=str(base / "slot-state"))
    with closing(sqlite3.connect(base / "userdata/zyperos.db")) as db, db:
        db.execute("CREATE TABLE settings(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL)")
        db.executemany("INSERT INTO settings VALUES(?,?)",
                       [("tour.done","1"), ("home","spotlight"),
                        ("mp4.show","videos"), ("mp4.show_all_once","1")])
    (base / "ZyperOS/.last").write_text("MP4\n\n")
    return env


def walk(base, env, first=False):
    with tempfile.TemporaryDirectory(dir="/tmp") as sockets:
        sock = Path(sockets) / "d"
        live = dict(env, ZYPEROS_DESK_FORCE="1", ZYPEROS_DESK_SOCK=str(sock),
                    ZYPEROS_MP4_SOCKET=str(Path(sockets) / "m"))
        live.pop("ZYPEROS_HEADLESS", None)  # desk uses SDL's dummy drivers and its own input socket
        log = base / "walk.log"
        with log.open("w") as output:
            proc = subprocess.Popen([BIN, "--device", "pixel2" if first else "r36s"], env=live, stdout=output, stderr=output)
            w = dw.Walk(sock, proc, log)
            try:
                assert w.up("systems"), w.text()[-600:]
                if first:
                    assert w.to("right", "MP4", "systems"), w.state()
                assert w.at("systems","MP4"), ("MP4 absent on a card with no media", w.state().get("focus"))
                assert w.step("a", PAGE, ""), w.state()
                assert dw.until(lambda: all(x in w.text() for x in ("Music", "Audiobooks", "Videos", "No media yet")), 8), w.text()[-800:]
                for key in ("a","x","y","down","right"):
                    assert w.press(key)
                    assert w.at(PAGE, ""), w.state()
                assert w.step("b", "systems", "MP4"), w.state()
                print("ok MP4 opens without rows, ignores media actions and returns to Home", flush=True)
                if first:
                    assert w.to("right", "ADD", "systems"), w.state()
                    assert w.step("a", "add"), w.state()
                    assert dw.until(lambda: "USB File Transfer" in w.text() and "Wi-Fi File Transfer" in w.text(), 5), w.text()[-900:]
                    assert w.step("b", "systems", "ADD"), w.state()
                    print("ok first Home with no games keeps both transfer routes", flush=True)
                    return

                def rescan(expected):
                    assert w.leaves("menu"), w.state()
                    assert w.to("down", "Rescan Folder"), w.state()
                    assert w.step("a", PAGE, expected), (expected, w.state(), w.text()[-700:])
                    assert "Scanning..." in w.text()
                    assert w.step("b", "systems", "MP4"), w.state()
                    assert w.step("a", PAGE, expected), w.state()

                assert w.step("a", PAGE, ""), w.state()
                for path, title in [("Music/Test/Set/01 First Light.mp3", "First Light"),
                                    ("Videos/Harbor.mp4", "Harbor"),
                                    ("Audiobooks/Test/Story/01 Start.mp3", "Story")]:
                    file = base / path
                    file.parent.mkdir(parents=True, exist_ok=True)
                    file.write_bytes(b"fixture")
                    rescan(title)
                    file.unlink()
                    rescan("")
                    print("ok add and remove", path, flush=True)
                assert w.step("b", "systems", "MP4"), w.state()
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                proc.wait()


def shortcut(base, case, player):
    hidden = case.startswith("hidden")
    late = case == "video"
    env = fixture(base, case != "hidden-blank")
    (base / "ZyperOS/.last").write_text("MP4\n\n" if late else "NES\n\n")
    if not late:
        song = base / "Music/Test/Set/01 First Light.mp3"
        song.parent.mkdir(parents=True)
        song.write_bytes(b"fixture")
    if hidden:
        with closing(sqlite3.connect(base / "userdata/zyperos.db")) as db, db:
            db.execute("INSERT INTO settings VALUES ('home.hidden','MP4')")
    if case == "insert":
        gb = next(r for r in Path("config/systems.cfg").read_text().splitlines() if "|GB|" in r)
        with (base / "ZyperOS/systems.cfg").open("a") as f:
            f.write(gb + "\n")
        (base / "Roms/Game Boy").mkdir()
    with tempfile.TemporaryDirectory(dir="/tmp") as sockets:
        sock = Path(sockets) / "d"
        msock = str(Path(sockets) / "m")
        daemon = player(msock, str(base / "Videos/none.mp4"))
        daemon.state = "stopped"
        env.update(ZYPEROS_DESK_FORCE="1", ZYPEROS_DESK_SOCK=str(sock), ZYPEROS_MP4_SOCKET=msock)
        env.pop("ZYPEROS_HEADLESS", None)
        gate = base / "gate"
        os.mkfifo(gate)
        if not hidden:
            env["ZYPEROS_LIBRARY_READ_GATE"] = str(gate)
        log = base / "walk.log"
        with log.open("w") as output, open(gate, "r+b", buffering=0) as release:
            proc = subprocess.Popen([BIN, "--device", "pixel2"], env=env, stdout=output, stderr=output)
            w = dw.Walk(sock, proc, log)
            try:
                assert w.up(), w.text()[-600:]
                if not hidden:
                    assert dw.until(lambda: "library: waiting for the walk" in w.text(), 8), w.text()[-500:]
                if late:
                    assert w.step("a", PAGE, ""), w.state()
                    assert dw.until(lambda: "Scanning..." in w.text(), 5)
                    (base / "Videos").mkdir()
                    (base / "Videos/Harbor.mp4").write_bytes(b"fixture")
                    release.write(b"x")
                    assert dw.until(lambda: w.at(PAGE, "Harbor"), 10), (w.state(), w.text()[-500:])
                    assert w.step("b", "systems", "MP4"), w.state()
                else:
                    if not hidden:
                        assert w.at("systems", "NES") and w.step("a", "games"), w.state()
                    previous = w.state()
                    assert w.step("select", dw.SHEET) and w.step("a", PAGE, "First Light"), w.state()
                    if not hidden:
                        if case == "remove":
                            next((base / "Roms").glob("*/Test.nes")).unlink()
                        else:
                            (base / "Roms/Game Boy/New.gb").touch()
                        release.write(b"x")
                        assert dw.until(lambda: "the card changed" in w.text(), 10), w.text()[-500:]
                    assert w.leaves("menu") and w.state()["screen"] == "MP4", w.state()
                    assert w.to("down", "Rescan Folder", "MP4"), w.state()
                    assert w.step("a" if hidden else "b", PAGE, "First Light"), w.state()
                    if case == "hidden-blank":
                        assert w.afresh()
                    assert w.press("b")
                    if case == "hidden-blank":
                        # With no visible shelf, desk has no focus tag. Check the new frame.
                        assert dw.until(lambda: "No games yet" in w.drawn_afresh(), 8), w.text()[-600:]
                    elif case == "remove":
                        assert dw.until(lambda: w.at("systems", "MP4"), 5), w.state()
                    else:
                        assert dw.until(lambda: w.at(previous["screen"], previous["focus"]), 5), (previous, w.state())
                    if case == "insert":
                        assert w.step("b", "systems", "NES"), w.state()
                    if case == "hidden":
                        assert w.press("right") and w.at("systems", "NES"), w.state()
                assert proc.poll() is None and not any(r.startswith("PLAY\t") for r in daemon.got)
            finally:
                proc.terminate()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
                daemon.close()


def contexts(root):
    spec = importlib.util.spec_from_file_location("mp4home", Path("tools/mp4home-walk.py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    failures = []
    for case in ("hidden", "hidden-blank", "remove", "insert", "video"):
        try:
            shortcut(root / case, case, m.Player)
            print("ok context", case, flush=True)
        except AssertionError as e:
            print("FAIL context", case, e, flush=True)
            failures.append(case)
    assert not failures, failures


def main():
    root = Path(scratch.folder("zyperos-mp4-empty-"))
    contexts(root)
    env = fixture(root)
    second = root / "second/Videos/Only on SD2.mp4"
    second.parent.mkdir(parents=True)
    second.touch()
    (root / "system").write_text("has cardslot\n")
    (root / "slot-state").write_text("seq 1\nstate mounted\nslot TF2\ndisk mmcblk1\ndev /dev/mmcblk1p1\n"
                                     "fs exfat\nkind exFAT\nlabel GAMES\nserial 1234-5678\nsize 255870000000\n")
    env.update(ZYPEROS_SYSTEM_FILE=str(root / "system"), ZYPEROS_CARDSLOT_CTL=str(root / "slot-ctl"),
               ZYPEROS_CARD2_KEEP=str(root / "kept"))
    with closing(sqlite3.connect(root / "userdata/zyperos.db")) as db, db:
        db.execute("INSERT INTO settings VALUES ('card2.1234-5678','1')")
    walk(root, env)
    assert "card2: 0 games read" in (root / "walk.log").read_text()
    print("ok R36S reads the second card and excludes its Videos folder", flush=True)
    with closing(sqlite3.connect(root / "userdata/zyperos.db")) as db, db:
        assert db.execute("SELECT value FROM settings WHERE key='mp4.show'").fetchone()[0] == "videos"
        db.execute("INSERT OR REPLACE INTO settings VALUES ('home.hidden','MP4')")
    for media in (False, True):
        if media:
            (root / "Videos/Hidden.mp4").touch()
        shot = subprocess.run([BIN,"--shot",root / "hidden.png","--screen","systems"],env=env,
                              check=True,capture_output=True,text=True,timeout=20)
        assert "[systems] NES" in shot.stderr, shot.stderr[-600:]
    print("ok explicit hidden choice with or without media", flush=True)
    fresh = root / "fresh"
    blank = fixture(fresh, False)
    (fresh / "ZyperOS/.last").unlink()
    walk(fresh, blank, first=True)
    for args, expected in [
            (["--music", "home-scanning"], "Scanning..."),
            (["--ways", "card2-check:0/0@2600", "--card2", "busy"], "Checking the second card"),
            (["--ways", "card2-read:4310/15007@2600", "--card2", "busy"], "Reading the second card")]:
        shot = subprocess.run([BIN, "--device", "r36s", "--shot", fresh / "pending.png", *args],
                              env=blank, check=True, capture_output=True, text=True, timeout=20)
        assert expected in shot.stderr and "Copy files to" not in shot.stderr, shot.stderr[-900:]
        print("ok pending", expected, flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
