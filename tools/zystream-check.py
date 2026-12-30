#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""zystream over real sockets on the loopback (build-native/zystream --test):
what a stranger on the network gets, and what a viewer who was let in gets.

  - the page is served, and nothing outside its folder
  - no offer is taken without the key or the PIN (a file's, never the command
    line's); five wrong PINs end the PIN, the launcher is told, and a new PIN
    in the file with a SIGHUP opens it again while the key goes on
  - the UDP port says nothing to junk, to a STUN request with no password, or
    to one signed for a viewer that does not exist
  - two viewers are let in at once, each with a name and password of its own,
    and each one's signed request is answered with the address it came from
  - a viewer that goes silent is dropped after the time the program names
  - the launcher that started it goes away (the pipe it holds ends): the share
    ends within three seconds, and its state's file with it

The handshake and the pictures need a browser: tools/zystream-test/."""
import hashlib, hmac, os, re, select, signal, socket, struct, subprocess, sys, tempfile, time, urllib.error, urllib.request, zlib
from http import client

import scratch

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "build-native", "zystream")
KEY, PIN = "Zr8kQ2mXv7Lp4TnB", "4071"
OFFER = "\r\n".join([
    "m=video 9 UDP/TLS/RTP/SAVPF 104", "a=mid:0",
    "a=fingerprint:sha-256 " + ":".join("%02X" % i for i in range(32)),
    "a=rtpmap:104 H264/90000", "a=fmtp:104 level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42e01f",
    "m=audio 9 UDP/TLS/RTP/SAVPF 111", "a=mid:1", "a=rtpmap:111 opus/48000/2", ""])
fails = 0

def check(ok, what):
    global fails
    if not ok:
        fails += 1
        print("FAIL", what)

def http(port, method, path, body=None):
    req = urllib.request.Request("http://127.0.0.1:%d%s" % (port, path), data=body, method=method)
    try:
        with urllib.request.urlopen(req, timeout=3) as r:
            return r.status, r.read().decode("utf-8", "replace")
    except urllib.error.HTTPError as e:
        return e.code, e.read().decode("utf-8", "replace")

def by_name(port, method, path, name):
    c = client.HTTPConnection("127.0.0.1", port, timeout=3)
    c.request(method, path, headers={"Host": "%s:%d" % (name, port)})
    r = c.getresponse()
    c.close()
    return r.status, r.getheader("Location")

def attr(t, v):
    return struct.pack(">HH", t, len(v)) + v + b"\0" * (-len(v) % 4)

def binding(ufrag, pwd, tid=b"zystreamtest"):
    body = attr(6, (ufrag + ":peer").encode()) + attr(0x25, b"")
    m = struct.pack(">HHI", 1, len(body) + 24, 0x2112A442) + tid + body
    body += attr(8, hmac.new(pwd.encode(), m, hashlib.sha1).digest())
    m = struct.pack(">HHI", 1, len(body) + 8, 0x2112A442) + tid + body
    return m + attr(0x8028, struct.pack(">I", (zlib.crc32(m) ^ 0x5354554E) & 0xFFFFFFFF))

def ask(sock, port, data, wait=0.4):
    sock.settimeout(wait)
    sock.sendto(data, ("127.0.0.1", port))
    try:
        return sock.recvfrom(2048)[0]
    except socket.timeout:
        return None

def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]

def started(what, args, **kw):
    """The sender on a port of its own, once it says READY: (it, the port; its .media is the UDP one, as it says). A free port can be taken by another program
    before the sender has it: then on the next one. When it does not start, its own words are said."""
    for _ in range(5):
        port = free_port()
        p = subprocess.Popen([BIN, "--root", os.path.join(ROOT, "tools", "zystream-test"), "--addr", "127.0.0.1", "--port", str(port), *args],
                             stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, **kw)
        said = p.stdout.readline().strip()
        if said == "READY %d" % port:
            words = p.stderr.readline().split() if select.select([p.stderr], [], [], 2)[0] else []
            p.media = int(words[-1]) if words and words[-1].isdigit() else port     # none said: the page's own
            check(True, what)
            return p, port
        p.kill()
        why = p.communicate()[1].strip()
        if "is not free" not in why: break
    check(False, "%s: it said %r and %r, and ended with %s" % (what, said, why, p.returncode))
    sys.exit("zystream-check.py: nothing to ask")

def state_there(p, path):
    """Its state is in its file: a moment after READY, and what the launcher waits for (src/screenshare.c)."""
    for _ in range(150):
        if os.path.exists(path): return True
        if p.poll() is not None: break
        time.sleep(0.02)
    return False

def poll_says_gone():
    """Whether poll says that a named pipe's last writer is gone. Linux does, and src/sharetie.h goes by it; macOS says
    nothing, and only a read finds it out. Asked on a Mac alone: a Linux that says nothing is a fault to see."""
    if sys.platform != "darwin": return True
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "pipe")
        os.mkfifo(path)
        r = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
        os.close(os.open(path, os.O_WRONLY | os.O_NONBLOCK))
        look = select.poll(); look.register(r, select.POLLIN)
        said = look.poll(0)
        os.close(r)
        return bool(said)

def main():
    if not os.access(BIN, os.X_OK):
        print("zystream-check.py: skipped (no build-native/zystream)")
        return 0
    s = socket.socket(); s.bind(("127.0.0.1", 0)); port = s.getsockname()[1]; s.close()
    tmp = scratch.folder("zystream-check-")
    door, state = os.path.join(tmp, "door"), os.path.join(tmp, "state")
    def door_write(pin):
        with open(door + ".part", "w") as f: f.write("key %s\npin %s\n" % (KEY, pin))
        os.replace(door + ".part", door)
    # no door, and a door that is not whole: it does not start
    for text in (None, "key short\npin 4071\n", "key %s\n" % KEY, "key %s\npin 40a1\n" % KEY, "key %s\npin 4071\n" % ("Zr8k" * 20), "key %s\npin 407140714071407140\n" % KEY):
        if text is not None:
            with open(door, "w") as f: f.write(text)
        r = subprocess.run([BIN, "--root", tmp, "--addr", "127.0.0.1", "--port", str(port), "--door", door, "--test"], stdin=subprocess.DEVNULL, capture_output=True, timeout=5)
        check(r.returncode == 1 and b"READY" not in r.stdout, "no start with a door that is not whole")
    door_write(PIN)
    p, port = started("READY", ["--door", door, "--state", state, "--pin-wait", "1", "--test", "--fps", "30"])
    try:
        check(p.stdout.readline().strip() == "VIEWERS 0", "nobody watches at the start")
        # the page, and nothing else
        st, body = http(port, "GET", "/")
        check(st == 200 and "<video" in body, "the page")
        # by the handheld's name, as the screen gives it while port 80 is somebody else's: led to the address, and nothing else is had by it
        for name in ("zyperos.local", "zyperos-2.local", "ZyperOS.local"):
            check(by_name(port, "GET", "/", name) == (302, "http://127.0.0.1:%d/" % port), "%s is led to the address" % name)
        check(by_name(port, "POST", "/offer?k=" + KEY, "zyperos.local")[0] == 403, "no offer by the name")
        for name in ("zyperos.local.example.com", "zyperos.example.com", "zyperos-2x.local", "nas.local", "xzyperos.local"):
            check(by_name(port, "GET", "/", name)[0] == 403, "%s is not the handheld's name" % name)
        # where the page stood before: an address that somebody kept leads to it, and nothing of the page is there
        for path in ("/w", "/w/"):
            check(by_name(port, "GET", path, "127.0.0.1") == (302, "/"), "%s leads to the page" % path)
        # the page's folder is the root now: nothing beside it or above it is read
        for path in ["/w/index.html", "/w/offer", "/watch/index.html", "/watch/", "/i18n/en.js", "/play/frame.js", "/door", "/index.html/", "//index.html", "/./index.html", "/index.html%00", "/%2e%2e/door", "/..%2fdoor", "/../door"]:
            check(http(port, "GET", path)[0] in (403, 404), "GET %s is refused" % path)
        for path in ["/../main.c", "/.hidden", "/%2e%2e/x", "/etc/passwd", "/offer", "/sub/x.html", "/play/index.html"]:
            check(http(port, "GET", path)[0] in (403, 404, 405), "GET %s is refused" % path)
        check(http(port, "PUT", "/index.html", b"x")[0] in (403, 404, 405), "PUT is refused")
        # the door
        check(http(port, "POST", "/offer", OFFER.encode())[0] == 403, "an offer with no code")
        check(http(port, "POST", "/offer?k=" + KEY[:-1] + "x", OFFER.encode())[0] == 403, "a wrong key")
        check(http(port, "POST", "/offer?k=" + KEY[:-1], OFFER.encode())[0] == 403, "a short key")
        check(http(port, "POST", "/offer?k=" + KEY, b"m=application 9 X\r\n") == (400, "offer"), "a right key with no offer")
        u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        # nobody is let in yet: the UDP port is silent
        check(ask(u, p.media, b"\x00" * 20) is None, "silence to zeros")
        check(ask(u, p.media, os.urandom(300)) is None, "silence to junk")
        check(ask(u, p.media, binding("nobody12", "p" * 24)) is None, "silence to a request with no viewer")
        check(ask(u, p.media, b"\x16\xfe\xfd" + os.urandom(100)) is None, "silence to a DTLS hello from a stranger")
        # two viewers, each its own name and password
        seen = []
        for who in range(2):
            st, ans = http(port, "POST", "/offer?" + ("k=" + KEY if who == 0 else "pin=" + PIN), OFFER.encode())
            m = re.search(r"a=ice-ufrag:(\w+)\r\na=ice-pwd:(\w+)\r\n", ans)
            check(st == 200 and m is not None, "viewer %d is let in" % who)
            if not m:
                continue
            seen.append(m.groups())
            check("a=candidate:1 1 udp 2130706431 127.0.0.1 %d typ host" % p.media in ans, "the answer names our address")
            # The page is on 81 on a handheld, and a browser keeps no peer below 1024 (WebRTC): the two are never one port
            check(p.media != port and p.media >= 1024, "the picture's port is one that a browser takes")
            check("H264/90000" in ans and "opus/48000/2" in ans and "a=ice-lite" in ans, "the answer's parts")
        check(len(seen) == 2 and seen[0] != seen[1], "two viewers, two passwords")
        for ufrag, pwd in seen:
            v = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); v.bind(("127.0.0.1", 0))
            r = ask(v, p.media, binding(ufrag, pwd))
            check(r is not None and len(r) == 64 and r[:2] == b"\x01\x01", "a signed request is answered")
            if r:
                check(struct.unpack(">H", r[26:28])[0] ^ 0x2112 == v.getsockname()[1], "the answer tells the viewer's port")
                check(r[36:56] == hmac.new(pwd.encode(), r[:2] + struct.pack(">H", 36) + r[4:32], hashlib.sha1).digest(), "the answer is signed")
            # the other viewer's password, and a changed byte, get silence
            other = seen[1] if (ufrag, pwd) == seen[0] else seen[0]
            check(ask(v, p.media, binding(ufrag, other[1])) is None, "silence to the other viewer's password")
            bad = bytearray(binding(ufrag, pwd)); bad[30] ^= 1
            check(ask(v, p.media, bytes(bad)) is None, "silence to a changed request")
            v.close()
        # wrong PINs: the fifth ends the PIN, and the right one is then refused
        for i in range(5):
            check(http(port, "POST", "/offer?pin=%04d" % i, OFFER.encode())[0] == 403, "a wrong PIN")
        for path in ["/frame.css", "/i18n.js"]:
            check(http(port, "GET", path)[0] == 404, "%s is not there in the test's folder" % path)
        check(http(port, "GET", "/theme.css") == (200, ""), "no look is an empty sheet")
        check(http(port, "GET", "/captive.js") == (200, ""), "off the handheld's own network there is no sign-in sheet to say anything in")
        check(http(port, "POST", "/offer?pin=" + PIN, OFFER.encode())[0] == 403, "the PIN is closed after five wrong ones")
        check(http(port, "POST", "/offer?k=" + KEY, OFFER.encode())[0] == 200, "the key still opens")
        check("pin closed" in open(state).read(), "the state's file says the PIN is closed")
        # a new PIN in the door's file, and the word to read it: the new one opens, the old one does not
        door_write("9263"); p.send_signal(signal.SIGHUP); time.sleep(0.3)
        check("pin open" in open(state).read(), "the state's file says the PIN is open again")
        # the new PIN is not taken at once: a guesser waits, and a guess in the wait is not looked at
        check(http(port, "POST", "/offer?pin=9263", OFFER.encode())[0] == 403, "the new PIN waits")
        time.sleep(1.2)
        check(http(port, "POST", "/offer?pin=" + PIN, OFFER.encode())[0] == 403, "the old PIN is no PIN now")
        check(http(port, "POST", "/offer?pin=9263", OFFER.encode())[0] == 200, "the new PIN opens after its wait")
        # the second time the wait is twice as long, and after the third no PIN is taken in this run
        for i in range(4):
            http(port, "POST", "/offer?pin=%04d" % i, OFFER.encode())
        check("pin closed" in open(state).read(), "closed a second time")
        door_write("1357"); p.send_signal(signal.SIGHUP); time.sleep(1.3)
        check(http(port, "POST", "/offer?pin=1357", OFFER.encode())[0] == 403, "the second wait is longer than the first")
        time.sleep(1.0)
        for i in range(5):
            http(port, "POST", "/offer?pin=%04d" % i, OFFER.encode())
        check("pin off" in open(state).read(), "the third time: no PIN for the run")
        door_write("2468"); p.send_signal(signal.SIGHUP); time.sleep(0.3)
        check("pin off" in open(state).read() and http(port, "POST", "/offer?pin=2468", OFFER.encode())[0] == 403, "a new PIN does not open it again")
        check(http(port, "POST", "/offer?k=" + KEY, OFFER.encode())[0] == 503, "the key goes on, and four viewers are the most")
        check(("pid %d\n" % p.pid) in open(state).read(), "the state's file has the pid")
        # a door's file that is not whole leaves the door as it was
        with open(door, "w") as f: f.write("key x\n")
        p.send_signal(signal.SIGHUP); time.sleep(0.3)
        check(http(port, "POST", "/offer?k=" + KEY, b"x")[0] == 400, "a broken door file changes nothing")
        # silent viewers are dropped: after that, a request signed for one gets nothing
        time.sleep(9.5)
        check(ask(u, p.media, binding(*seen[0])) is None, "a viewer that went silent is gone")
        # the door's file gone: the share ends by itself within a second, and its state's file with it
        with open(door + "2", "w") as f: f.write("key %s\npin 1111\n" % KEY)
        q, _ = started("a second one starts", ["--door", door + "2", "--state", state + "2", "--test"])
        if q:
            os.remove(door + "2")
            try:
                q.wait(timeout=3)
                check(not os.path.exists(state + "2"), "its state's file went with it")
            except subprocess.TimeoutExpired:
                q.kill(); check(False, "it ends when its door is gone")
        # the launcher's end of the pipe is held here: while it is open the share goes on, and it ends when it is closed
        with open(door + "3", "w") as f: f.write("key %s\npin 1111\n" % KEY)
        ours, held = os.pipe()
        q, _ = started("one with a launcher's pipe starts", ["--door", door + "3", "--state", state + "3", "--launcher-fd", str(ours), "--test"], pass_fds=(ours,))
        os.close(ours)
        time.sleep(1.5)
        check(q.poll() is None and os.path.exists(state + "3"), "it goes on while the launcher lives")
        os.close(held)
        try:
            q.wait(timeout=3)
            check(q.returncode == 0 and not os.path.exists(state + "3"), "the launcher is gone: it ends as when told to, and its state's file with it")
        except subprocess.TimeoutExpired:
            q.kill(); check(False, "it ends when the launcher is gone")
        # handed over: portkeys holds it over the port, and the launcher after it (src/sharetie.h)
        def lives(what, s=0.6):
            time.sleep(s)
            check(q.poll() is None and os.path.exists(state + "4"), what)
        with open(door + "4", "w") as f: f.write("key %s\npin 1111\n" % KEY)
        tie = state + ".tie"
        ours, held = os.pipe()
        q, _ = started("one that can be handed over starts", ["--door", door + "4", "--state", state + "4", "--launcher-fd", str(ours), "--tie", tie, "--test"], pass_fds=(ours,))
        os.close(ours)
        check(state_there(q, state + "4") and "addr 127.0.0.1" in open(state + "4").read(), "its state says its address")
        os.write(held, b"H"); os.close(held)
        lives("the launcher handed it over and is gone: it goes on")
        port_end = os.open(tie, os.O_WRONLY | os.O_NONBLOCK); os.write(port_end, b"P")
        lives("portkeys holds it")
        os.close(port_end)
        lives("the port is over: it waits for the launcher")
        home = os.open(tie, os.O_WRONLY | os.O_NONBLOCK); os.write(home, b"L")
        lives("and is the launcher's again")
        os.close(home)
        if poll_says_gone():
            print("zystream-check.py: a share handed to a port and back, and its end with that launcher: asked")
        else:
            print("zystream-check.py: NOT CHECKED here: that a share handed back ends with its launcher. Linux checks it")
            q.terminate()
        try:
            q.wait(timeout=3)
            check(q.returncode == 0 and not os.path.exists(state + "4") and not os.path.exists(tie), "that one gone with no word: it ends, and leaves nothing")
        except subprocess.TimeoutExpired:
            q.kill(); check(False, "it ends when the launcher after a port is gone")
    finally:
        p.send_signal(signal.SIGTERM)
        try:
            out, err = p.communicate(timeout=5)
        except subprocess.TimeoutExpired:
            p.kill(); out, err = p.communicate()
            check(False, "it ends on SIGTERM")
    check("cannot answer the browser's offer" in err, "the sender reports an unsupported offer")
    check("PIN-CLOSED" in out, "the launcher is told that the PIN closed")
    check("VIEWERS" not in out, "nobody watches without a handshake: %r" % out)
    check(err.count("leaves: silent") >= 3, "three silent viewers left")
    check(not os.path.exists(state), "the state's file is gone with the program")
    check(KEY not in " ".join(p.args) and PIN not in " ".join(p.args), "the key and the PIN are not on the command line")
    check("the encoder starts" not in err, "no encoder with nobody watching")
    if fails:
        print("zystream-check.py: %d failed" % fails); print(err[-800:])
        return 1
    print("zystream-check.py: ok")
    return 0

sys.exit(main())
