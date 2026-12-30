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
  - full screen on a phone: its button upright and on the side, the page full
    where the browser has that for a page, the video alone where it has only
    that (an iPhone's, a stand-in here), no button with neither
  - an iPhone's sign-in sheet on the handheld's own network: the way to Safari
    at the top, and the PIN's boxes and the picture whole under it

    watch-check.py [ROOT]     ROOT holds watch/, play/ (the frame) and i18n/, as
                              the card's res/web does; the tree's own by default

Skips, saying so, without Chrome, without build-native/zystream, or without the
frame's files."""
import base64, importlib.util, json, os, shutil, signal, socket, struct, subprocess, sys, tempfile, time, urllib.request

import scratch

scratch.programs()             # those it starts end with it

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
    def __init__(self, port, target=None):
        for _ in range(300):            # a minute, as portal-check gives it
            try:
                tabs = json.load(urllib.request.urlopen("http://127.0.0.1:%d/json" % port, timeout=1))
                page = [t for t in tabs if t.get("type") == "page" and (target is None or target == t["id"])]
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

    def fresh(self, url):
        # A change of the key after # alone does not reload the page.
        self.go("about:blank")
        self.until("location.href === 'about:blank'", 5, "the previous page closed")
        self.go(url)

    def until(self, expr, secs, what):
        end = time.time() + secs
        while time.time() < end:
            if self.js(expr): check(True, what); return True
            time.sleep(0.25)
        check(False, what + " (the page: %s)" % self.js("JSON.stringify({state: document.getElementById('watch').dataset.state, dot: document.getElementById('watch').dataset.dot, words: document.getElementById('state').textContent, gate: !document.querySelector('.gate').hidden, msg: document.querySelector('.gate .msg').textContent, full: !document.querySelector('.full').hidden})"))
        return False

# Browsers with other ways to fill the screen than this Chrome's. An iPhone's
# has none for a page, and one for a video that stops it as it comes back
NO_PAGE = "delete Element.prototype.requestFullscreen; delete Element.prototype.webkitRequestFullscreen; delete Element.prototype.webkitRequestFullScreen;" \
          "for (const n of ['webkitEnterFullscreen', 'webkitExitFullscreen', 'webkitEnterFullScreen', 'webkitExitFullScreen', 'webkitSupportsFullscreen', 'webkitDisplayingFullscreen']) delete HTMLVideoElement.prototype[n];"
IPHONE = NO_PAGE + """
	window.native = 0;
	Object.defineProperty(HTMLVideoElement.prototype, 'webkitSupportsFullscreen', { get() { return this.readyState > 0 && !window.noVideoFull; } });
	Object.defineProperty(HTMLVideoElement.prototype, 'webkitDisplayingFullscreen', { get() { return this.full === true; } });
	HTMLVideoElement.prototype.webkitEnterFullscreen = function () { window.native++; this.full = true; this.dispatchEvent(new Event('webkitbeginfullscreen')); };
	HTMLVideoElement.prototype.webkitExitFullscreen = function () { this.full = false; this.pause(); this.dispatchEvent(new Event('webkitendfullscreen')); };"""
LOCK = "window.turned = []; ScreenOrientation.prototype.lock = function (how) { window.turned.push(how); return Promise.reject(new DOMException('no', 'NotSupportedError')); };"

FULL = "document.fullscreenElement === document.getElementById('watch')"
SEEN = "(() => { const b = document.getElementById('full'), r = b.getBoundingClientRect(); return !b.hidden && r.width >= 44 && r.height >= 44 && r.left >= 0 && r.right <= innerWidth && r.top >= 0 && r.bottom <= innerHeight" \
       " && document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2) === b; })()"
GROUPED = """(() => {
    const r = fullButton.getBoundingClientRect(), s = document.querySelector('.switch').getBoundingClientRect();
    return s.height >= 44 && r.left >= s.right && r.left - s.right <= 16 && r.width <= 56 &&
        Math.abs((r.top + r.bottom) - (s.top + s.bottom)) < 1 && r.bottom <= document.querySelector('.bar').getBoundingClientRect().bottom;
})()"""
LABELLED = """fullButton.title === FRAME.t('watch.full_screen') && fullButton.getAttribute('aria-label') === fullButton.title &&
              fullButton.title.length > 0 && fullButton.getAttribute('aria-pressed') === 'false'"""
ICON = """Array.from(fullButton.querySelectorAll('svg path')).filter(p => p.getBoundingClientRect().width > 0).map(p => p.getAttribute('d')).join('')"""
# The bar's words, the switch and the button, none over another nor over the picture
APART = "(() => { const r = ['.state', '#full', '.switch', '#screen'].map(q => document.querySelector(q).getBoundingClientRect());" \
        " return r.every((a, i) => r.every((b, j) => i >= j || a.right <= b.left + .5 || b.right <= a.left + .5 || a.bottom <= b.top + .5 || b.bottom <= a.top + .5)); })()"

def phone(page, w, h):
    page.call("Emulation.setDeviceMetricsOverride", width=w, height=h, deviceScaleFactor=2, mobile=True)
    page.call("Emulation.setTouchEmulationEnabled", enabled=True, maxTouchPoints=5)

def middle(page, where):
    return page.js("(() => { const r = document.querySelector('%s').getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; })()" % where)

def tap(page, where, times=1):
    """A finger's tap in the middle of an element, as the browser gives one"""
    x, y = middle(page, where)
    for _ in range(times):
        page.call("Input.dispatchTouchEvent", type="touchStart", touchPoints=[{"x": x, "y": y}])
        page.call("Input.dispatchTouchEvent", type="touchEnd", touchPoints=[])

def key(page, name, vk, mac):
    # Chrome needs native key codes for browser actions such as Escape.
    native = mac if sys.platform == "darwin" else 0
    if sys.platform.startswith("linux"):
        native = {"Tab": 23, "Escape": 9}[name]  # XKB
    for kind in ("rawKeyDown", "keyUp"):
        page.call("Input.dispatchKeyEvent", type=kind, key=name, code=name,
                  windowsVirtualKeyCode=vk, nativeVirtualKeyCode=native)

def opened(page, url, script=""):
    """The share's page fresh, `script` run before its own"""
    mark = page.call("Page.addScriptToEvaluateOnNewDocument", source=script).get("identifier") if script else None
    page.fresh(url)
    page.until(STATE + " === 'live'", 10, "the picture is there")
    if mark: page.call("Page.removeScriptToEvaluateOnNewDocument", identifier=mark)

def full_screen(page, url):
    print(" full screen, a phone whose browser has it for a page:")
    phone(page, 390, 844)
    opened(page, url, LOCK)
    check(page.js(SEEN), "upright, its button is there, a thumb tall")
    check(page.js(GROUPED) and page.js(LABELLED), "beside sound, with the handheld's words for its tooltip and accessible name")
    expand = page.js(ICON)
    check(expand, "the expand icon is visible")
    check(page.js(APART), "clear of the bar and the picture")
    phone(page, 1024, 768)
    page.until("innerWidth === 1024 && " + SEEN + " && " + APART, 2, "on a tablet, too")
    phone(page, 844, 390)
    page.until("innerWidth === 844 && " + SEEN, 2, "on the side, too")
    check(page.js(APART), "in the bar's row, over nothing")
    check(page.js(GROUPED), "the controls keep their order on the side")
    phone(page, 320, 568)
    page.js("$('soundword').textContent = 'サウンド オフ'")
    page.until("innerWidth === 320 && " + GROUPED + " && " + SEEN + " && " + APART, 2, "a long translation on a narrow phone")
    page.js("$('soundword').textContent = FRAME.t('watch.sound_off')")
    phone(page, 568, 320)
    page.js("document.getElementById('state').textContent = 'A handheld with a very long name of its own'")
    page.until("innerWidth === 568 && " + SEEN + " && " + APART, 2, "on a small phone's side with a long name, too")
    phone(page, 390, 844)
    page.until("innerWidth === 390 && " + SEEN, 2, "back upright")
    tap(page, "#full")
    page.until(FULL, 3, "a tap on it: the page has the screen")
    page.until("turned.join() === 'landscape'", 2, "and asks to turn, which this browser refuses with no harm")
    shown = "getComputedStyle(document.getElementById('full')).visibility === 'visible'"
    page.until("!(" + shown + ")", 6, "the picture alone, after a moment")
    check(page.js("(() => { const r = document.getElementById('screen').getBoundingClientRect(); return Math.abs(r.width - innerWidth) < 1 && Math.abs(r.top + r.height / 2 - innerHeight / 2) < 1; })()"), "as wide as the screen, in its middle")
    tap(page, "#screen")
    page.until(shown + " && " + SEEN, 2, "a tap shows the bar and the way out")
    collapse = page.js(ICON)
    check(collapse and collapse != expand and page.js(GROUPED), "the collapse icon replaces expand beside sound")
    check(page.js("document.querySelector('.switch').getBoundingClientRect().right <= innerWidth"),
          "the long name leaves the sound switch on screen")
    check(page.js(FULL), "and stays in full screen")
    phone(page, 844, 390)
    page.until("innerWidth === 844 && " + SEEN, 2, "the controls follow the phone's turn")
    check(page.js("document.querySelector('.switch').getBoundingClientRect().left >= video.getBoundingClientRect().right"),
          "the controls fit beside a 4:3 picture on a wide phone")
    page.until("!(" + shown + ")", 6, "for a moment")
    tap(page, "#screen")
    page.until(SEEN, 2, "the way out is ready for the next tap")
    tap(page, "#full")
    page.until("!document.fullscreenElement", 3, "the way out")
    page.until(LABELLED, 2, "back to the unpressed button")
    check(page.js(ICON) == expand and expand, "the expand icon returns")
    phone(page, 390, 844)
    tap(page, "#screen", 2)
    page.until(FULL, 3, "a double tap on the picture: the whole screen")
    tap(page, "#screen", 2)
    page.until("!document.fullscreenElement", 3, "and another: back")
    tap(page, "#full")
    page.until(FULL, 3, "page full screen before the connection breaks")

def native_full_screen(page, url):
    print(" an iPhone, whose browser has it for a video alone (a stand-in):")
    opened(page, url, IPHONE)
    check(page.js(SEEN), "its button is there")
    check(page.js("video.playsInline && video.muted && !video.controls && video.srcObject instanceof MediaStream"), "a muted inline live stream with no controls")
    tap(page, ".switch")
    page.until("!sound.paused && !sound.muted", 3, "sound on before full screen")
    tap(page, "#full")
    page.until("native === 1 && fullButton.getAttribute('aria-pressed') === 'true'", 2, "a tap on it: the video has the screen")
    page.js("(() => { sound.pause(); video.webkitExitFullscreen(); })()")
    page.until("!video.paused && !sound.paused && !sound.muted", 3, "back from it: the picture runs on, and the sound that was on")
    check(page.js("document.getElementById('sound').checked && video.muted && fullButton.getAttribute('aria-pressed') === 'false'"), "with its switch as it was")
    tap(page, ".switch")
    page.until("sound.muted", 2, "sound off again")
    tap(page, "#screen", 2)
    page.until("native === 2 && video.webkitDisplayingFullscreen", 2, "a double tap works there too")
    page.js("video.webkitExitFullscreen()")
    page.until("!video.paused && sound.muted && !$('sound').checked", 2, "back with the sound still off")
    page.js("video.pause()")
    tap(page, "#screen")
    page.until("!video.paused", 2, "a picture its browser stopped: a tap starts it")
    tap(page, "#full")
    page.until("video.webkitDisplayingFullscreen", 2, "the native player again")

def without_full_screen(page, url):
    print(" a browser with the methods but no full screen for this stream:")
    opened(page, url, IPHONE + "window.noVideoFull = true;")
    check(page.js("document.getElementById('full').hidden"), "no button for an unsupported stream")
    tap(page, "#screen", 2)
    check(page.js("!video.webkitDisplayingFullscreen"), "no native player on a double tap")
    print(" a browser with neither:")
    opened(page, url, NO_PAGE)
    check(page.js("document.getElementById('full').hidden"), "no button")
    tap(page, "#screen", 2)
    check(page.js(STATE + " === 'live' && !document.fullscreenElement"), "and a double tap does nothing")
    page.call("Emulation.clearDeviceMetricsOverride")
    page.call("Emulation.setTouchEmulationEnabled", enabled=False)
    print(" a TV with a remote, no finger and no pointer:")
    page.call("Emulation.setDeviceMetricsOverride", width=720, height=480, deviceScaleFactor=1, mobile=False)
    opened(page, url, "const mm = window.matchMedia; window.matchMedia = q => /hover|pointer/.test(q) ? { matches: /none/.test(q), addEventListener() {} } : mm.call(window, q);")
    check(page.js("document.getElementById('full').hidden"), "no button, as before")
    check(page.js("document.querySelector('.bar').offsetWidth === innerWidth && document.querySelector('.bar').offsetHeight === 40 && Math.abs(video.getBoundingClientRect().top - 52) < 1"),
          "the bar keeps the whole row on a small TV")
    page.call("Emulation.clearDeviceMetricsOverride")

# The iPhone's sheet says no Safari in its name, which is how captive.js knows it
SHEET = "Mozilla/5.0 (iPhone; CPU iPhone OS 18_5 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Mobile/15E148"
NOTE = "document.querySelector('body > [role=note]')"

def sign_in_sheet(page, root, url):
    """The page in the sheet an iPhone opens as it joins the handheld's own
    network. zystream gives captive.js there alone and is on the loopback here,
    so the file is put in by hand, with its tag's mark"""
    print(" an iPhone's sign-in sheet:")
    phone(page, 390, 700)
    page.call("Emulation.setUserAgentOverride", userAgent=SHEET)
    page.fresh(url)
    page.until(STATE + " === 'gate'", 8, "a phone that joined meets the PIN's boxes")
    check(page.js(NOTE + " === null && document.querySelector('script[src=\"captive.js\"]').hasAttribute('data-watch')"), "off the handheld's own network its page has no note")
    with open(os.path.join(root, "captive.js"), encoding="utf-8") as f: note = f.read()
    def noted(at, what):
        page.fresh(url + at)
        page.until(STATE + " === 'gate'", 8, what)
        page.js("(() => { const s = document.createElement('script'); s.setAttribute('data-watch', ''); s.textContent = %s; document.body.append(s); })()" % json.dumps(note))
        page.until(NOTE + " !== null", 3, "the note is there")
        return page.js(NOTE + ".textContent") or "", page.js(NOTE + ".querySelector('strong').textContent")
    # What to type is the name that the handheld's port 80 gave (src/sharefront.c), and nobody else's
    for name in ("zyperos.local", "zyperos-2.local"):
        check(noted("?" + name, "sent on with %s" % name)[1] == name, "the note says to open it")
    number = url.split("/")[2]
    for name in ("zyperos.local.example.com", "example.com", "xzyperos.local"):
        check(noted("?" + name, "sent on with %s" % name)[1] == number, "the note does not name it")
    said, at = noted("", "on the handheld's own network, with no name")
    check("Use Without Internet" in said and at == number and "Downloads" not in said, "the way to Safari alone, by the number")
    boxes = "(() => { const n = %s.getBoundingClientRect(), b = document.querySelector('.gate .panel').getBoundingClientRect(); return n.top === 0 && n.width === innerWidth && b.top >= n.bottom && b.bottom <= innerHeight; })()" % NOTE
    check(page.js(boxes), "over the PIN's boxes, which all fit under it")
    # A phone opens its keys for a finger's tap alone, so each box has to get it: nothing may lie over them
    for i in range(1, 5):
        page.js("document.activeElement.blur()")
        tap(page, ".gate .boxes input:nth-child(%d)" % i)
        page.until("document.activeElement === document.querySelector('.gate .boxes input:nth-child(%d)')" % i, 2, "a finger's tap is in box %d" % i)
    type_pin(page, PIN)
    page.until(STATE + " === 'live'", 10, "the PIN shows the picture there too")
    under = "(() => { const n = %s.getBoundingClientRect(), b = document.querySelector('.bar').getBoundingClientRect(), v = video.getBoundingClientRect(); return b.top >= n.bottom && v.top >= b.bottom - 1 && v.bottom <= innerHeight && v.width > 100; })()" % NOTE
    check(page.js(under), "the bar and the picture stand under the note")
    phone(page, 844, 390)
    page.until("innerWidth === 844 && " + under, 3, "on the side, too")
    page.call("Emulation.setUserAgentOverride", userAgent="")
    page.call("Emulation.clearDeviceMetricsOverride")
    page.call("Emulation.setTouchEmulationEnabled", enabled=False)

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
    # Model the laptop's mouse as play-check.py does. A headless Linux
    # runner can otherwise look like a TV with only a remote.
    inputs = ["--blink-settings=primaryPointerType=4,availablePointerTypes=4,primaryHoverType=2,availableHoverTypes=2"]
    if sys.platform.startswith("linux"):
        from pathlib import Path
        # The Chrome for Testing infobar otherwise takes the first Tab.
        inputs.append("--disable-infobars")
        # With only loopback up, ICE needs that interface and its numeric
        # address. An isolated runner can still list down tunnel devices.
        try:
            up = {f.parent.name for f in Path("/sys/class/net").glob("*/flags")
                  if int(f.read_text(), 16) & 1}  # IFF_UP
        except OSError:  # an interface disappeared, or sysfs is unavailable
            up = set()
        if up == {"lo"}:
            inputs += ["--allow-loopback-in-peer-connection", "--disable-features=WebRtcHideLocalIpsWithMdns"]
    z = sender()
    chrome = subprocess.Popen([CHROME, "--headless=new", *inputs, "--remote-debugging-port=%d" % dbg, "--user-data-dir=" + os.path.join(tmp, "chrome"), "--no-first-run",
                               "--autoplay-policy=no-user-gesture-required", "--window-size=1000,760", "about:blank"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    print("watch-check:")
    try:
        # Headless Chrome on macOS can report document.hasFocus() on the
        # startup tab without native view focus. Open a foreground tab so
        # Chrome can grant fullscreen to a real tap.
        start = Page(dbg)
        target = start.call("Target.createTarget", url="about:blank")["targetId"]
        page = Page(dbg, target)
        start.s.close()
        page.call("Page.enable")
        base = "http://127.0.0.1:%d/" % port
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
        page.call("Emulation.setDeviceMetricsOverride", width=1280, height=800, deviceScaleFactor=1, mobile=False)
        page.fresh(base + "#" + KEY)
        page.until(STATE + " === 'live'", 10, "a code's address shows the picture at once, with no boxes")
        check(page.js(SEEN) and page.js(GROUPED), "the computer has the same controls beside the name")
        check(page.js("video.getBoundingClientRect().height >= 720"), "the 800-pixel window gives the picture at least 720 pixels")
        x, y = middle(page, "#full")
        for kind in ("mousePressed", "mouseReleased"):
            page.call("Input.dispatchMouseEvent", type=kind, x=x, y=y, button="left", clickCount=1)
        page.until(FULL, 3, "a mouse click gives the page the screen")
        page.until("getComputedStyle(fullButton).visibility === 'hidden'", 6, "the mouse leaves the picture alone")
        key(page, "Tab", 9, 48)
        page.until("document.activeElement === $('sound') && " + SEEN, 2, "Tab shows the controls and reaches sound")
        page.until("!page.classList.contains('lit') && !document.querySelector('.bar').getAnimations().length", 6, "the timer and fade finished")
        check(page.js("document.activeElement === $('sound') && getComputedStyle($('sound')).visibility === 'visible'"),
              "keyboard focus keeps the switch visible")
        key(page, "Tab", 9, 48)
        page.until("document.activeElement === fullButton && " + SEEN, 2, "Tab reaches the exit button")
        key(page, "Escape", 27, 53)
        page.until("!document.fullscreenElement && fullButton.getAttribute('aria-pressed') === 'false'", 3, "Esc gives it back")
        # Stop the real sender once for each kind of full screen.
        full_screen(page, base + "#" + KEY)
        z.send_signal(signal.SIGTERM); z.wait(timeout=5)
        page.until(STATE + " === 'ended' && !document.querySelector('.full').hidden", 12, "the share ends in page full screen")
        page.until("!document.fullscreenElement && fullButton.getAttribute('aria-pressed') === 'false'", 3, "the page gives the screen back on its own")
        z = sender()
        page.until(STATE + " === 'live' && !document.fullscreenElement && " + SEEN, 12, "the share returns inline with its button")
        native_full_screen(page, base + "#" + KEY)
        z.send_signal(signal.SIGTERM); z.wait(timeout=5)
        page.until(STATE + " === 'ended' && !document.querySelector('.full').hidden", 12, "the sender gone: the page says the share ended")
        check(page.js("!video.webkitDisplayingFullscreen"), "a share that ends gives the page back, to say so")
        check(page.js("state === 'ended' && sound.muted && video.paused"), "the stopped stream stays stopped")
        check(page.js("document.querySelector('.full h1').textContent") == "The share ended" and page.js("getComputedStyle(document.querySelector('.bar')).visibility") == "visible", "with its words, under the bar")
        z = sender()
        page.until(STATE + " === 'live' && document.querySelector('.full').hidden", 12, "the sender back: the picture again, by itself")
        without_full_screen(page, base + "#" + KEY)
        sign_in_sheet(page, root, base)
        # An offer without H.264 reaches the sender but cannot play here.
        page.go(base + "?no-h264")
        page.until(STATE + " === 'gate'", 8, "a fresh page for a browser without H.264")
        page.js("const original = needed; needed = sdp => original(sdp).replaceAll('H264/', 'VP8/')")
        type_pin(page, PIN)
        page.until(STATE + " === 'unsupported' && !document.querySelector('.full').hidden && document.querySelector('.gate').hidden", 8, "an unsupported offer closes the PIN boxes and explains why")
        check(page.js("document.querySelector('.full p').textContent") == page.js("FRAME.t('watch.old_browser')"), "the browser cannot show the screen")
        # an old share's key
        page.fresh(base + "#" + "A" * 16)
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
