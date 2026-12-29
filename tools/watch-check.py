#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Share Screen's page (res/web/watch) in a real browser, with nobody at it:
build-native/zystream with its test picture on the loopback, a headless Chrome
driven over its debugging port (the standard library alone), and the page's own
state read back.

  - an address typed by hand meets the PIN's boxes; a wrong PIN says so with the
    tries left; the right one shows the picture, with the handheld's name
  - the address a code gives (its key after the #) shows the picture at once
  - the sender gone: the page says the share ended, within its ten seconds
  - the sender back: the page shows the picture again by itself

    watch-check.py [ROOT]     ROOT holds watch/, play/ (the frame) and i18n/, as
                              the card's res/web does; the tree's own by default

Skips, saying so, without Chrome, without build-native/zystream, or without the
frame's files."""
import base64, importlib.util, json, os, shutil, signal, socket, struct, subprocess, sys, tempfile, time, urllib.request

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(HERE, "build-native", "zystream")
spec = importlib.util.spec_from_file_location("readme_shots", os.path.join(HERE, "tools", "readme-shots.py"))
rs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rs)
CHROME = rs.CHROME                      # the Mac's, or one on the PATH
KEY, PIN = "Zr8kQ2mXv7Lp4TnB", "4071"
fails = 0

def check(ok, what):
    global fails
    print(("  ok   " if ok else "  FAIL ") + what)
    if not ok: fails += 1

def free_port():
    s = socket.socket(); s.bind(("127.0.0.1", 0)); p = s.getsockname()[1]; s.close(); return p

class Page:
    """One tab, by the DevTools protocol over a WebSocket made by hand"""
    def __init__(self, port):
        for _ in range(300):            # a minute, as portal-check gives it
            try:
                tabs = json.load(urllib.request.urlopen("http://127.0.0.1:%d/json" % port, timeout=1))
                page = [t for t in tabs if t.get("type") == "page"]
                if page: break
            except OSError:
                pass
            time.sleep(0.2)
        else:
            raise RuntimeError("no browser")
        url = page[0]["webSocketDebuggerUrl"]
        path = url.split("%d" % port, 1)[1]
        self.s = socket.create_connection(("127.0.0.1", port))
        key = base64.b64encode(os.urandom(16)).decode()
        self.s.sendall(("GET %s HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n" % (path, port, key)).encode())
        buf = b""
        while b"\r\n\r\n" not in buf: buf += self.s.recv(4096)
        self.buf = buf.split(b"\r\n\r\n", 1)[1]
        self.n = 0

    def _read(self, n):
        while len(self.buf) < n:
            d = self.s.recv(65536)
            if not d: raise RuntimeError("the browser closed")
            self.buf += d
        out, self.buf = self.buf[:n], self.buf[n:]
        return out

    def _frame(self):
        text = b""
        while True:
            h = self._read(2)
            n = h[1] & 127
            if n == 126: n = struct.unpack(">H", self._read(2))[0]
            elif n == 127: n = struct.unpack(">Q", self._read(8))[0]
            text += self._read(n)
            if h[0] & 0x80: return text

    def call(self, method, **params):
        self.n += 1
        d = json.dumps({"id": self.n, "method": method, "params": params}).encode()
        mask = os.urandom(4)
        head = bytes([0x81]) + (bytes([0x80 | len(d)]) if len(d) < 126 else bytes([0x80 | 126]) + struct.pack(">H", len(d)) if len(d) < 65536 else bytes([0x80 | 127]) + struct.pack(">Q", len(d)))
        self.s.sendall(head + mask + bytes(b ^ mask[i & 3] for i, b in enumerate(d)))
        while True:
            m = json.loads(self._frame())
            if m.get("id") == self.n: return m.get("result", {})

    def js(self, expr):
        r = self.call("Runtime.evaluate", expression=expr, returnByValue=True, awaitPromise=True)
        return r.get("result", {}).get("value")

    def go(self, url):
        self.call("Page.navigate", url=url)

    def until(self, expr, secs, what):
        end = time.time() + secs
        while time.time() < end:
            if self.js(expr): check(True, what); return True
            time.sleep(0.25)
        check(False, what + " (the page: %s)" % self.js("JSON.stringify({state: document.getElementById('watch').dataset.state, dot: document.getElementById('watch').dataset.dot, words: document.getElementById('state').textContent, gate: !document.querySelector('.gate').hidden, msg: document.querySelector('.gate .msg').textContent, full: !document.querySelector('.full').hidden})"))
        return False

STATE = "document.getElementById('watch').dataset.state"
def type_pin(page, pin):
    page.js("(() => { const b = [...document.querySelectorAll('.gate .boxes input')]; '%s'.split('').forEach((d, i) => { b[i].focus(); b[i].value = d; b[i].dispatchEvent(new Event('input', { bubbles: true })); }); })()" % pin)

def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "res", "web")
    for need, why in ((BIN, "no build-native/zystream"), (CHROME, "no Chrome"), (os.path.join(root, "play", "frame.js"), "no frame in %s/play" % root), (os.path.join(root, "watch", "watch.js"), "no page in %s/watch" % root)):
        if not os.path.exists(need):
            print("watch-check: skipped (%s)" % why); return 0
    tmp = tempfile.mkdtemp()
    door, port, dbg = os.path.join(tmp, "door"), free_port(), free_port()
    with open(door, "w") as f: f.write("key %s\npin %s\n" % (KEY, PIN))
    def sender():
        p = subprocess.Popen([BIN, "--root", root, "--addr", "127.0.0.1", "--port", str(port), "--door", door, "--test", "--fps", "30", "--name", "Pixel 2", "--lang", "en"],
                             stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        p.stdout.readline()
        return p
    z = sender()
    chrome = subprocess.Popen([CHROME, "--headless=new", "--remote-debugging-port=%d" % dbg, "--user-data-dir=" + os.path.join(tmp, "chrome"), "--no-first-run",
                               "--autoplay-policy=no-user-gesture-required", "--window-size=1000,760", "about:blank"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    print("watch-check:")
    try:
        page = Page(dbg)
        page.call("Page.enable")
        base = "http://127.0.0.1:%d/w/" % port
        # an address typed by hand
        page.go(base)
        page.until("!document.querySelector('.gate').hidden && " + STATE + " === 'gate'", 8, "an address typed by hand meets the PIN's boxes")
        check(page.js("document.querySelector('.gate h1').textContent") == "Share Screen" and page.js("document.title") == "Share Screen", "with the page's name over them, and in the tab")
        type_pin(page, "0000")
        page.until("/4 tries left/.test(document.querySelector('.gate .msg').textContent)", 6, "a wrong PIN says so, with the tries left")
        type_pin(page, PIN)
        page.until(STATE + " === 'live' && document.querySelector('.gate').hidden", 10, "the right PIN shows the picture")
        check(page.js("document.getElementById('state').textContent") == "Pixel 2" and page.js("document.getElementById('watch').dataset.dot") == "on", "with the handheld's name and the dot on")
        check(page.js("document.getElementById('screen').videoWidth") == 640, "the picture is the handheld's, 640 wide")
        check(page.js("document.getElementById('soundword').textContent") == "Sound off" and page.js("document.getElementById('sound').checked") is False, "the sound starts off")
        # a code's address
        page.go("about:blank"); time.sleep(0.3)
        page.go(base + "#" + KEY)
        page.until(STATE + " === 'live'", 10, "a code's address shows the picture at once, with no boxes")
        # the sender gone, and back
        z.send_signal(signal.SIGTERM); z.wait(timeout=5)
        page.until(STATE + " === 'ended' && !document.querySelector('.full').hidden", 12, "the sender gone: the page says the share ended")
        check(page.js("document.querySelector('.full h1').textContent") == "The share ended" and page.js("getComputedStyle(document.querySelector('.bar')).visibility") == "visible", "with its words, under the bar")
        z = sender()
        page.until(STATE + " === 'live' && document.querySelector('.full').hidden", 12, "the sender back: the picture again, by itself")
        # An offer without H.264 reaches the sender but cannot play here.
        page.go(base + "?no-h264")
        page.until(STATE + " === 'gate'", 8, "a fresh page for a browser without H.264")
        page.js("const original = needed; needed = sdp => original(sdp).replaceAll('H264/', 'VP8/')")
        type_pin(page, PIN)
        page.until(STATE + " === 'unsupported' && !document.querySelector('.full').hidden && document.querySelector('.gate').hidden", 8, "an unsupported offer closes the PIN boxes and explains why")
        check(page.js("document.querySelector('.full p').textContent") == page.js("FRAME.t('watch.old_browser')"), "the browser cannot show the screen")
        # an old share's key
        page.go("about:blank"); time.sleep(0.3)
        page.go(base + "#" + "A" * 16)
        page.until(STATE + " === 'ended'", 8, "a key that is not this share's shows no picture")
    finally:
        chrome.terminate()
        try: chrome.wait(timeout=5)
        except subprocess.TimeoutExpired: chrome.kill()
        z.send_signal(signal.SIGTERM)
        try: z.wait(timeout=5)
        except subprocess.TimeoutExpired: z.kill()
        shutil.rmtree(tmp, ignore_errors=True)
    print("watch-check: %s" % ("%d failed" % fails if fails else "ok"))
    return 1 if fails else 0

sys.exit(main())
