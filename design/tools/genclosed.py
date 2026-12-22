#!/usr/bin/env python3
"""The TrimUI handhelds' missing-files screen, and the letters of the line
the Brick's start says.

    make genclosed                           the splash's pictures, in plastron,
                                             with the Pillow they are drawn with
    python3 design/tools/genclosed.py --check       whether they are what this draws
                                             (make check-genclosed)
    python3 design/tools/genclosed.py --preview F [CODE [DEVICE]]   one as a PNG
    python3 design/tools/genclosed.py --urls        each language's help page, a line each

The TrimUI handhelds' graphics (and the Brick's and the Smart Pro's Wi-Fi)
need closed files that ZyperOS does not pass on: ZyperOS Installer puts them on
the card, in the boot partition's closed/ (the player's own copy,
docs/building.md, Devices). A card without them all, most often one written
from the image by another tool, can't start the launcher, and the start says
so instead: plastron's init.d/brick (the Brick, the Smart Pro) and
init.d/smartpros find one missing, and the splash shows this until POWER turns
the handheld off. The words are res/strings' boot.closed_*: the heading and
what the card lacks, centered; a QR code to the help page (zyperos.com/fix/,
in the boot screen's language) with its address under it, beside the three
steps of ZyperOS Installer's Update card; what POWER does at the foot. The
code is src/qr.c's, as build-native/qrtext prints it ($QRTEXT), so it is the
launcher's own encoder.

Each handheld's picture, one a language, in "TSPZ" (one frame, every row,
each byte less the same byte of the pixel to its left, zlib'd, as plastron's
scripts/make-splash-frames.py writes the Brick's frames):

- brick: the Brick's 1024x768 panel, on Salt & Pepper's ground, into
  plastron/buildroot/package/splash
- smartpro: drawn on the launcher's 16:9 canvas, 1368x768 (src/canvas.h),
  scaled to its 1280x720 framebuffer as the launcher's are, into smartpro/
- smartpros: the same canvas on Beard's ground (a card that never started
  has Beard's boot animation, the default), scaled to 1280x720 and turned to
  its panel's 720x1280 as make-splash-frames.py --smartpros turns its frames
  (ffmpeg's transpose=2, a quarter turn counter-clockwise), into smartpros/

English's is closed-missing.bin, every other language's
closed-missing-CODE.bin. Chinese, Japanese and Korean in their own faces
(i18n.FONTS), the rest in Lexend.

The start's line (glyphs.bin): which panel the kernel found, said under the
boot animation as the start reads it from the kernel's log (plastron's
init.d/brick, /tmp/splash-say), so a tester sees it without a computer. The
printable ASCII letters in Lexend at 22 px, each an 8-bit coverage block the
splash lays over its frames: "TSPG", u16 height, u16 baseline, u16 first
letter, u16 count, then each letter's u8 advance and its advance x height
bytes.
"""
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(1, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "tools"))
import designdef as D   # noqa: E402
import i18n             # noqa: E402
import zyperdef as Z    # noqa: E402
import drawnwith        # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "plastron", "buildroot", "package", "splash")

# The Pillow these files are drawn with (design/tools/drawnwith.py): another
# refuses to write them or compare them, and says which it needs; make
# genclosed runs this with PYIMG
DRAWN_WITH = "Pillow 9.0.1, Raqm 0.7.2, HarfBuzz 3.2.0, FreeType 2.11.1"
# Each handheld: its canvas, its framebuffer or panel, its theme, and its
# picture folder in the package (smartpros' turned to its portrait panel)
DEVICES = {
    "brick": {"canvas": (1024, 768), "out": (1024, 768), "light": False, "turn": False, "dir": ""},
    "smartpro": {"canvas": (1368, 768), "out": (1280, 720), "light": False, "turn": False, "dir": "smartpro"},
    "smartpros": {"canvas": (1368, 768), "out": (1280, 720), "light": True, "turn": True, "dir": "smartpros"},
}
WIDTH = 900                      # the widest the heading and the lacks line may be
HEADING, BODY = 40, 30           # DESIGN.md 5's title and body, at the Brick's 1:1
# The layout, in canvas units (the design lab's): the heading's and the lacks
# line's tops, the QR box and the steps' column on a 4:3 and a 16:9 canvas,
# and the foot's distance from the bottom
HEADING_TOP, LACKS_TOP = 104, 164
QR_BOX = 264
QR_AT = {1024: (92, 292), 1368: (250, 262)}
STEPS_AT = {1024: (400, 312), 1368: (590, 282)}
STEP_EDGE = 60                   # the steps' column ends this far from the edge
MARK, MARK_GAP, STEP_GAP = 40, 12, 18
FOOT = 64
QRTEXT = os.environ.get("QRTEXT") or os.path.join(ROOT, "build-native", "qrtext")
LANGUAGES = os.path.join(ROOT, "site", "i18n", "languages.json")


def _rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


# DESIGN.md 3.1's roles in Salt & Pepper (dark) and Beard (light)
DARK = {name: _rgb(dark) for name, _, dark in D.COLORS}
LIGHT = {name: _rgb(light) for name, light, _ in D.COLORS}
COLORS = DARK


def words(code, device="brick"):
    """The missing-files screen's words in a language, for a handheld
    (brick, smartpro, smartpros): the heading, what the card lacks, the
    three steps and what POWER does (res/strings, boot.closed_*)"""
    errors = []
    by_id = {x.id: x for x in i18n.parse(errors)}

    def say(key):
        return i18n.get(by_id[key], code)
    return {
        "heading": say("boot.closed_needs"),
        "lacks": say("boot.closed_lacks_" + device),
        "steps": [say("boot.closed_step%d" % n) for n in (1, 2, 3)],
        "power": say("boot.closed_power_" + device),
    }


def qr_url(code):
    """The help page in a language, as zyperos.com serves it: /fix/ for
    English, /<dir>/fix/ for the others (site/i18n/languages.json's dir)"""
    with open(LANGUAGES, encoding="utf-8") as f:
        dirs = {x["code"]: x["dir"] for x in json.load(f)["languages"]}
    d = dirs[code]
    return "https://zyperos.com/" + (d + "/" if d else "") + "fix/"


def qr_modules(text):
    """text's QR code from src/qr.c (build-native/qrtext): rows of 0 and 1"""
    if not os.access(QRTEXT, os.X_OK):
        sys.exit("genclosed: no %s: run make build-native/qrtext first" % os.path.relpath(QRTEXT, ROOT))
    out = subprocess.run([QRTEXT, text], check=True, capture_output=True, text=True).stdout.split()
    size, rows = int(out[0]), out[1:]
    if len(rows) != size or any(len(r) != size for r in rows):
        sys.exit("genclosed: qrtext gave %d rows for a %d-module code" % (len(rows), size))
    return rows


def font_for(code, size, title=False):
    name = i18n.FONTS.get(code, i18n.LATIN_FONTS)[1 if title else 0]
    return ImageFont.truetype(os.path.join(ROOT, "design", "fonts", name), size)


# Chinese and Japanese break between any two characters, but never before a
# closing mark or after an opening one (kinsoku), and never inside a run of
# Latin letters (ZyperOS, Installer)
NO_START = set("、。，．：；！？」』）】〕》〉”’ーぁぃぅぇぉっゃゅょァィゥェォッャュョ")
NO_END = set("「『（【〔《〈“‘")


def _pieces(text):
    """Chinese and Japanese text in the pieces a line may break between"""
    return re.findall(r"[A-Za-z0-9][A-Za-z0-9'\-./]*\s?|.", text)


def wrap(text, font, cjk, width):
    """text in lines no wider than width: at spaces, or between the pieces of
    Chinese and Japanese (_pieces), keeping NO_START off a line's start and
    NO_END off its end"""
    pieces = _pieces(text) if cjk else text.split(" ")
    glue = "" if cjk else " "
    lines, line = [], ""
    for p in pieces:
        trial = (line + glue + p) if line else p
        if font.getlength(trial.rstrip()) <= width or not line:
            line = trial
            continue
        carry = ""
        if cjk:
            # A closing mark takes the line's last piece down with it; an
            # opening mark at the line's end goes down too
            while line and (p[0] in NO_START or line[-1] in NO_END):
                carry = line[-1] + carry
                line = line[:-1]
                if not (carry[0] in NO_START or line[-1:] in NO_END):
                    break
        lines.append(line.rstrip())
        line = (carry + p).lstrip() if cjk else p
    if line:
        lines.append(line.rstrip())
    if len(lines) == 2 and not cjk:
        # Two lines as even as the words allow, so no word sits alone
        words = text.split(" ")
        best = min((max(font.getlength(" ".join(words[:i])), font.getlength(" ".join(words[i:]))), i)
                   for i in range(1, len(words)))
        lines = [" ".join(words[:best[1]]), " ".join(words[best[1]:])]
    return lines


def _lines(d, code, text, font, width, x, y, color, center=None):
    """text wrapped to width, from y down, 1.4 lines; each line centered on
    center or started at x. Stops the run on a line past width (a word too
    long for it). Returns the y under the last line"""
    lh = int(font.size * 1.4)
    for line in wrap(text, font, code in ("zh-Hans", "ja"), width):
        if font.getlength(line) > width:
            sys.exit("genclosed: %s's line is %d wide, past %d: %s" % (code, font.getlength(line), width, line))
        d.text((center if center is not None else x, y + lh * 0.75), line, font=font, fill=color + (255,),
               anchor="ms" if center is not None else "ls")
        y += lh
    return y


def draw_canvas(code, device="brick"):
    """The screen in a language on a handheld's canvas, before it is scaled
    to the framebuffer or turned to the panel"""
    spec = DEVICES[device]
    w, h = spec["canvas"]
    c = LIGHT if spec["light"] else DARK
    say = words(code, device)
    im = Image.new("RGBA", (w, h), c["ground"] + (255,))
    d = ImageDraw.Draw(im)
    head = font_for(code, HEADING, True)
    if len(wrap(say["heading"], head, code in ("zh-Hans", "ja"), WIDTH)) > 1:
        sys.exit("genclosed: %s's heading takes more than one line of %d: %s" % (code, WIDTH, say["heading"]))
    if len(wrap(say["lacks"], font_for(code, BODY), code in ("zh-Hans", "ja"), WIDTH)) > 2:
        sys.exit("genclosed: %s's lacks line takes more than two lines of %d: %s" % (code, WIDTH, say["lacks"]))
    _lines(d, code, say["heading"], head, WIDTH, 0, HEADING_TOP, c["text"], center=w / 2)
    _lines(d, code, say["lacks"], font_for(code, BODY), WIDTH, 0, LACKS_TOP, c["text-soft"], center=w / 2)
    # The QR code on a light box with its quiet zone of four modules (on
    # Beard the box is its ground), whole units a module, and its address
    rows = qr_modules(qr_url(code))
    n = len(rows) + 8
    unit = QR_BOX // n
    qx, qy = QR_AT[w]
    box = unit * n
    d.rounded_rectangle((qx, qy, qx + box - 1, qy + box - 1), 14, fill=LIGHT["ground"] + (255,))
    for y, row in enumerate(rows):
        for x, m in enumerate(row):
            if m == "1":
                d.rectangle((qx + (x + 4) * unit, qy + (y + 4) * unit,
                             qx + (x + 5) * unit - 1, qy + (y + 5) * unit - 1), fill=DARK["ground"] + (255,))
    link = qr_url(code).replace("https://", "").rstrip("/")
    body = font_for(code, BODY)
    d.text((qx + box / 2, qy + box + 14 + BODY * 1.05), link, font=body, fill=c["text"] + (255,), anchor="ms")
    # The three steps, each with its number in a disc of the accent
    sx, sy = STEPS_AT[w]
    col = w - sx - STEP_EDGE - MARK - MARK_GAP
    mark = font_for(code, 24, True)
    ink, on = (c["accent-ink"], c["ground"]) if spec["light"] else (c["accent"], c["on-accent"])
    for i, step in enumerate(say["steps"]):
        d.ellipse((sx, sy, sx + MARK - 1, sy + MARK - 1), fill=ink + (255,))
        d.text((sx + MARK / 2, sy + MARK / 2), str(i + 1), font=mark, fill=on + (255,), anchor="mm")
        lines = wrap(step, body, code in ("zh-Hans", "ja"), col)
        if len(lines) > 2:
            sys.exit("genclosed: %s's step %d takes %d lines of %d: %s" % (code, i + 1, len(lines), col, step))
        sy = _lines(d, code, step, body, col, sx + MARK + MARK_GAP, sy - 4, c["text-soft"]) + STEP_GAP
    _lines(d, code, say["power"], body, WIDTH, 0, h - FOOT - int(BODY * 1.4), c["text-dim"], center=w / 2)
    return im


def draw(code, device="brick"):
    """The picture as the handheld's splash shows it: its framebuffer's size,
    or its panel's, turned"""
    spec = DEVICES[device]
    im = draw_canvas(code, device)
    if spec["out"] != spec["canvas"]:
        im = im.resize(spec["out"], Image.LANCZOS)
    if spec["turn"]:
        im = im.transpose(Image.ROTATE_90)
    return im


def sub_filter(band, stride):
    """Each byte less the same byte one pixel to the left (row starts kept),
    as plastron's make-splash-frames.py does"""
    out = bytearray(band)
    for start in range(0, len(band), stride):
        row = band[start:start + stride]
        for i in range(4, stride):
            out[start + i] = (row[i] - row[i - 4]) & 0xff
    return bytes(out)


def encode(im):
    """One "TSPZ" frame, every row: the Brick's splash's own format"""
    w, h = im.size
    px = im.convert("RGBA").tobytes("raw", "BGRA")
    data = zlib.compress(sub_filter(px, w * 4), 9)
    band = struct.pack("<HHI", 0, h, len(data)) + data
    header = struct.pack("<4sHHHH", b"TSPZ", w, h, 1, 1)
    return header + struct.pack("<I", len(header) + 4) + band


def name_of(code):
    return "closed-missing.bin" if code == "en" else "closed-missing-%s.bin" % code


GLYPH_SIZE = 22
GLYPH_FIRST, GLYPH_COUNT = 32, 95


def glyphs(size=GLYPH_SIZE):
    """The splash's letters: "TSPG" and each printable ASCII letter's
    coverage, its advance wide, at `size` pixels (the boot screen's tester's
    view draws them at each handheld's scale: design/tools/genbootslow.py)"""
    font = ImageFont.truetype(os.path.join(ROOT, "design", "fonts", "menu.ttf"), size)
    ascent, descent = font.getmetrics()
    height = ascent + descent
    out = bytearray(struct.pack("<4sHHHH", b"TSPG", height, ascent, GLYPH_FIRST, GLYPH_COUNT))
    for c in range(GLYPH_FIRST, GLYPH_FIRST + GLYPH_COUNT):
        adv = max(1, int(round(font.getlength(chr(c)))))
        im = Image.new("L", (adv, height), 0)
        ImageDraw.Draw(im).text((0, ascent), chr(c), font=font, fill=255, anchor="ls")
        out += struct.pack("<B", adv) + im.tobytes()
    return bytes(out)


def write(out):
    for device, spec in DEVICES.items():
        os.makedirs(os.path.join(out, spec["dir"]), exist_ok=True)
        for code in i18n.CODES:
            with open(os.path.join(out, spec["dir"], name_of(code)), "wb") as f:
                f.write(encode(draw(code, device)))
    with open(os.path.join(out, "glyphs.bin"), "wb") as f:
        f.write(glyphs())


def names():
    """Every file write() makes, relative to its folder"""
    return [os.path.join(spec["dir"], name_of(c)) for spec in DEVICES.values() for c in i18n.CODES] + ["glyphs.bin"]


def read_back(code, device):
    """What zbarimg reads off the picture as the panel shows it (turned back
    for the Smart Pro S), or None when the host has no zbarimg"""
    zbar = shutil.which("zbarimg")
    if not zbar:
        return None
    im = draw(code, device)
    if DEVICES[device]["turn"]:
        im = im.transpose(Image.ROTATE_270)
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "p.png")
        im.convert("L").save(path)
        got = subprocess.run([zbar, "--quiet", "--raw", "-Sdisable", "-Sqrcode.enable", path],
                             capture_output=True, text=True).stdout.strip()
    return got


def main():
    if len(sys.argv) > 2 and sys.argv[1] == "--preview":
        code = sys.argv[3] if len(sys.argv) > 3 else "en"
        device = sys.argv[4] if len(sys.argv) > 4 else "brick"
        draw(code, device).save(sys.argv[2])
        return 0
    if len(sys.argv) > 1 and sys.argv[1] == "--urls":
        for code in i18n.CODES:
            print(qr_url(code))
        return 0
    if len(sys.argv) > 1 and sys.argv[1] == "--check":
        why = drawnwith.other("genclosed", DRAWN_WITH, "not compared")
        if why:
            print("check-" + why)
            return 1
        with tempfile.TemporaryDirectory() as tmp:
            write(tmp)
            bad = [n for n in names()
                   if not os.path.isfile(os.path.join(OUT, n)) or
                   open(os.path.join(tmp, n), "rb").read() != open(os.path.join(OUT, n), "rb").read()]
        if bad:
            print("check-genclosed: not what design/tools/genclosed.py draws: %s (run it)" % ", ".join(bad))
            return 1
        # ZyperOS Installer's button as its desktop window prints it, in
        # English, in every language (as POWER is)
        unprinted = [c for c in i18n.CODES if "Update card" not in words(c)["steps"][1]]
        if unprinted:
            print("check-genclosed: boot.closed_step2 must say Update card as printed: %s" % ", ".join(unprinted))
            return 1
        # Each code says its language's help page, as a camera reads it
        unread = []
        for device in DEVICES:
            for code in i18n.CODES:
                got = read_back(code, device)
                if got is not None and got != qr_url(code):
                    unread.append("%s %s read %r" % (device, code, got))
        if unread:
            print("check-genclosed: a QR code does not read as its page: %s" % "; ".join(unread))
            return 1
        print("check-genclosed: the missing-files screen in %d languages on the Brick, the Smart Pro and the Smart Pro S%s, and its start's letters, as drawn"
              % (len(i18n.CODES), ", each code read back" if shutil.which("zbarimg") else " (no zbarimg: the codes were not read back)"))
        return 0
    why = drawnwith.other("genclosed", DRAWN_WITH, "nothing written")
    if why:
        print(why, file=sys.stderr)
        return 2
    write(OUT)
    print("genclosed: %d pictures a handheld and glyphs.bin in %s" % (len(i18n.CODES), os.path.relpath(OUT, ROOT)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
