#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""MENU > Downloads online through a phone's USB tethering (src/dl_screen.c's
phone_data_ok, DESIGN.md 11.36): what a press is about to get asks first.

    python3 tools/dl-phone-check.py        (make check-dl-phone, after make native)
    python3 tools/dl-phone-check.py --binary PATH    another launcher's look

The real launcher headless, with ZYPEROS_DOWNLOADS_TEST's steps, as each
handheld a phone's internet reaches (docs/feature-matrix.json: every one its
row does not call unbuilt), online through a phone (--phone-online), on
dl-music-check's card of two songs with no lyrics, whose server is this
check's own. `yes` and `no` after a press answer its question.

It fails unless:
  - A on Download asks once, about the phone's data; Not Now starts nothing,
    asks the server nothing, and leaves the page on its rows;
  - Download after it asks again, and the run goes to its end with that one
    question, each song asked about once;
  - with no phone the same press asks nothing and the run goes;
  - A on a game's Get What's Missing, and on its Cheats row alone, asks once:
    Not Now starts nothing, Download starts it, and with no phone nothing is
    asked;
  - pressed on the last run's end while the count goes on, with a song still
    to get (its request failed), it asks, and Not Now leaves that page as it
    was;
  - pressed there with nothing left, the one song without words remembered as
    one LRCLIB does not have, it asks nothing.

Passed over, and said so, on a machine with no network to ask on."""
import http.server
import importlib.util
import json
import re
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def load(name, file):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools" / file)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


M = load("dlmusic", "dl-music-check.py")
R = M.R
GAME = "Spyro the Dragon (USA)"
ASKED = re.compile(r"downloads-test: asked (\w+)\|(.*)$", re.M)
STEP = re.compile(r"downloads-test: (\S+) view=(\d+) .* live=(\d)$", re.M)
GET = re.compile(r"downloads-test: get PlayStation\|.* taken=(\d) started=(\d) left=(\d+)$", re.M)

END = re.compile(r"downloads-test: end shown=(\d)$", re.M)
LEFT = re.compile(r"downloads-test: music .* known=1 covers=(\d+) lyrics=(\d+) ", re.M)


class Lyrics(M.Lyrics):
    """dl-music-check's LRCLIB, and out of order for one song while `down` is set (a 500: a 503 is
    a full server, asked again until it answers): that song is still to get after the run, where
    one LRCLIB does not have is not asked about for a month (src/music_screen.c's
    LYR_ASK_AGAIN_S)."""
    down = False

    def do_GET(self):
        if Lyrics.down and "track_name=Open" in self.path:
            self.send_error(500)
            return
        super().do_GET()


def devices():
    rows = json.loads((ROOT / "docs/feature-matrix.json").read_text())
    out = []

    def walk(o):
        if isinstance(o, dict):
            if o.get("id") == "a-phones-internet-over-usb":
                out.extend(d for c in o["cells"] if c["state"] != "unbuilt" for d in c["on"])
            for v in o.values():
                walk(v)
        elif isinstance(o, list):
            for v in o:
                walk(v)

    walk(rows)
    return out


def walk(binary, card, device, script, url, phone=True):
    env = dict(R.env_for(card), ZYPEROS_DOWNLOADS_TEST=script, ZYPEROS_LRCLIB_URL=url)
    p = M.launch([str(binary), "--lang", "en", "--device", device] + (["--phone-online"] if phone else []),
                 cwd=ROOT, env=env, text=True, errors="replace", stdout=subprocess.PIPE,
                 stderr=subprocess.STDOUT, timeout=120)
    return p.returncode, p.stdout


def main():
    binary = ROOT / "build-native" / "zyperos"
    if len(sys.argv) == 3 and sys.argv[1] == "--binary":
        binary = Path(sys.argv[2]).resolve()
    if subprocess.call(["pkg-config", "--exists", "sdl2", "SDL2_image", "SDL2_ttf"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0:
        print("skipped: no SDL2 here to build the launcher with")
        return 0
    if not binary.is_file():
        print("FAIL no build-native/zyperos: make native first")
        return 1
    handhelds = devices()
    if not handhelds:
        print("FAIL no handheld with a phone's internet found in docs/feature-matrix.json")
        return 1
    fails, logs = [], []

    def need(cond, what):
        if not cond:
            fails.append(what)
        return cond

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Lyrics)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = "http://127.0.0.1:%d/api/get" % server.server_address[1]
    asked = M.Lyrics.asked
    try:
        for d in handhelds:
            with tempfile.TemporaryDirectory(prefix="zyperos-dl-phone-") as tmp:
                card = Path(tmp) / "card"
                M.make_card(card)
                head = "counted,music-counted,"

                # Not Now
                del asked[:]
                code, log = walk(binary, card, d, head + "hub,A,no,hub,run,hub", url)
                logs.append(log)
                if "sub=Needs Wi-Fi" in log:
                    print("skipped: this machine has no network to ask on (the page says Needs Wi-Fi)")
                    return 0
                q = ASKED.findall(log)
                need(code == 0, "%s: Not Now: the launcher ended with %d" % (d, code))
                need([a for a, _ in q] == ["no"], "%s: Download over a phone asked %s, not once" % (d, q))
                need(all("mobile data" in t for _, t in q), "%s: the question is not about the phone's data: %s" % (d, q))
                need(not asked, "%s: Not Now, and the server was asked about %d songs" % (d, len(asked)))
                last = STEP.findall(log)[-1:]
                need(last == [("hub", "0", "0")], "%s: after Not Now the page is %s, not its rows at rest" % (d, last))

                # Download, after a Not Now
                del asked[:]
                code, log = walk(binary, card, d, head + "A,no,A,yes,run,hub", url)
                logs.append(log)
                q = [a for a, _ in ASKED.findall(log)]
                need(code == 0 and q == ["no", "yes"], "%s: Not Now, then Download: asked %s (ended with %d)" % (d, q, code))
                need(sorted(a[0] for a in asked) == ["First Light", "Open Road"],
                     "%s: after Download the server was asked %s" % (d, asked))

            # No phone: as it always was
            with tempfile.TemporaryDirectory(prefix="zyperos-dl-phone-") as tmp:
                card = Path(tmp) / "card"
                M.make_card(card)
                del asked[:]
                code, log = walk(binary, card, d, head + "A,run,hub", url, phone=False)
                logs.append(log)
                need(code == 0 and not ASKED.findall(log) and len(asked) == 2,
                     "%s: with no phone: asked %s, %d songs got (ended with %d)" % (d, ASKED.findall(log), len(asked), code))

            # A game's Get What's Missing
            with tempfile.TemporaryDirectory(prefix="zyperos-dl-phone-") as tmp:
                card = Path(tmp) / "card"
                R.demo_card(card, None, {"artwork": {}})
                R.set_settings(card, {"tour.done": "1"}, True)
                for row, name in (("get", "Get What's Missing"), ("cheats", "the Cheats row")):
                    for answer, phone in (("no", True), ("yes", True), (None, False)):
                        script = "counted,%s=PlayStation|%s%s" % (row, GAME, "," + answer if answer else "")
                        code, log = walk(binary, card, d, script, url, phone)
                        logs.append(log)
                        q, got = [a for a, _ in ASKED.findall(log)], GET.findall(log)
                        who = "%s: %s, %s" % (d, name, "asked, %s" % answer if phone else "no phone")
                        need(code == 0 and q == ([answer] if phone else []), "%s: asked %s (ended with %d)" % (who, q, code))
                        need(len(got) == 1 and got[0][:2] == ("1", "0" if answer == "no" else "1") and
                             (answer != "no" or got[0][2] == "0"), "%s: taken, started, left: %s" % (who, got))

            # The last run's end, Download pressed again while it counts. The music's count is whole
            # first, so what it asks for is the song left, never a count nobody has yet
            for down, left, answers, shown in ((True, ("0", "1"), ["yes", "no"], ["1", "1"]),
                                               (False, ("0", "0"), ["yes"], ["1", "0"])):
                what = "%s: again on the last run's end, %s" % (d, "a song left" if down else "nothing left")
                with tempfile.TemporaryDirectory(prefix="zyperos-dl-phone-") as tmp:
                    card = Path(tmp) / "card"
                    M.make_card(card)
                    Lyrics.down = down
                    code, log = walk(binary, card, d, head + "A,yes,run,music-counted,music,end,again,%scounted,end"
                                     % ("no," if down else ""), url)
                    Lyrics.down = False
                    logs.append(log)
                    q, ends = [a for a, _ in ASKED.findall(log)], END.findall(log)
                    need(LEFT.findall(log) == [left], "%s: covers and lyrics left to get: %s" % (what, LEFT.findall(log)))
                    need(code == 0 and q == answers, "%s: asked %s (ended with %d)" % (what, q, code))
                    need(ends == shown, "%s: the last run's end is shown %s, before and after" % (what, ends))
    finally:
        server.shutdown()
        server.server_close()
        (ROOT / "build-native" / "dl-phone-check.log").write_text("\n----\n".join(logs))
    if fails:
        for f in fails:
            print("FAIL", f)
        print("(the launcher's output: build-native/dl-phone-check.log)")
        return 1
    print("ok: over a phone's data Download, Get What's Missing and a game's one row ask once, and Not Now gets nothing and keeps the page, on %s"
          % ", ".join(handhelds))
    return 0


if __name__ == "__main__":
    sys.exit(main())
