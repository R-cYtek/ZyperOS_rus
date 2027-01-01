# SPDX-License-Identifier: GPL-3.0-only
"""Use the installer's drawings, timelines and canvas code in the design guide."""
from base64 import b64encode
from collections import defaultdict
from html import escape
import json
import re
import xml.etree.ElementTree as ET

from PIL import Image, ImageColor

import extras


SCENES = {
    "super": "Install ZyperOS", "tinker": "Update ZyperOS", "bones": "Add or manage games",
    "clone": "Migration and image files", "show": "Latest release",
}
GUIDE = {
    "device": "Choose a handheld", "insert": "Insert a card", "card": "Choose a card",
    "update": "Update the system", "fresh": "New installation", "adds": "Add games now",
    "later": "Add games later", "latest": "Choose the latest release", "folders": "Sort files",
    "select": "Select files", "squeeze": "Compress files", "erase": "Erase confirmation",
    "keep": "Keep the card in place", "out": "Move the card to the handheld", "migrate": "Copy to a new card",
}
POSES = {
    "scene-g-wag": "Ghost wag", "scene-g-tilt": "Ghost tilt", "scene-puff": "Dust cloud",
    "scene-card": "Card sizes", "pose-runcarry": "Run with a load", "pose-caping": "Put on a cape",
    "pose-thrill": "Excitement", "pose-takeoff": "Take off",
    "walk": "Walk and wag", "run": "Fast run", "jump": "Standing jump", "fly": "Cape flight",
    "pose-show": "Show", "pose-skid": "Skid", "pose-grin": "Grin",
}


def section(text, start, end):
    """Read a named part of the existing renderer. Fail if its boundaries change."""
    a = text.index(start)
    return text[a:text.index(end, a + len(start))]


def atlas(zyper, dest):
    # tools/installer-zyper.py emits a horizontal SVG path for each run of cells.
    # Pack at native resolution to avoid hundreds of SVG documents in the browser.
    pictures = {}
    strokes = re.compile(r"M(\d+) (\d+)h(\d+)v1h-\3z")
    width = 1024
    left = top = row = 0
    for src in sorted(zyper.glob("*.svg")):
        if src.stem in ("mark-blink", "head-worried"):
            continue
        svg = ET.parse(src).getroot()
        _, _, w, h = map(int, svg.attrib["viewBox"].split())
        pic = Image.new("RGBA", (w, h))
        for path in svg:
            d = path.attrib["d"]
            if strokes.sub("", d):
                raise ValueError(f"{src}: expected horizontal runs of pixel cells")
            color = ImageColor.getcolor(path.attrib["fill"], "RGBA")
            for x, y, n in strokes.findall(d):
                x, y, n = int(x), int(y), int(n)
                pic.paste(color, (x, y, x + n, y + 1))
        if left + w > width:
            left, top, row = 0, top + row, 0
        pictures["zyper/" + src.name] = (pic, [left, top, w, h])
        left += w
        row = max(row, h)
    sheet = Image.new("RGBA", (width, top + row))
    for image, box in pictures.values():
        sheet.paste(image, tuple(box[:2]))
    sheet.save(dest / "sprites.png")
    return {src: box for src, (_, box) in pictures.items()}


def pose_loop(key, poses, sets, ms):
    """A slice of a scene is not always a cycle. Restore the action on either
    side of a one-way pose, without changing timing inside the actual scene."""
    cells = [poses[i] for i in sorted(poses)]
    times = [ms] * len(cells)
    extra = {}
    if key == "pose-skid":
        # The run enters the skid at 45 ms, brakes in six
        # 60 ms beats (the final position holds for three), then wags.
        def sequence(name, n):
            return [sets[name][i % len(sets[name])] for i in range(n)]
        cells = sequence("run", 8) + cells + sequence("wag", 8)
        times = [45] * 8 + [60, 60, 60, 180] + [100] * 8
        cells *= 2  # Turn around and return to the first position.
        times *= 2
        extra.update(stillFrame=8, skid=True, dust=sequence("scene-puff", 3),
                     description="The running start and recovery show how the four brake poses work together.")
    elif key in ("pose-nod", "pose-caping", "pose-takeoff", "tired", "scene-card"):
        cells += cells[-2:0:-1]
        times = [ms] * len(cells)
        times[0] += 240
        times[len(poses)-1] += 420
        extra["stillFrame"] = len(poses)-1
        extra["description"] = "The preview holds each end pose and reverses the sequence for the return."
    elif key in ("pose-hop", "pose-boing", "jump"):
        times[-1] += 380
        extra["stillFrame"] = len(cells) // 2
    elif key in ("pose-show", "pose-proud", "pose-flop", "pose-grin", "pose-tilt", "scene-g-tilt"):
        times = [120] * len(cells)
    elif key == "scene-puff":
        times = [95, 105, 140]
    if any(t != ms for t in times):
        extra["times"] = times
    return cells, extra


def pose_sequences(boxes, ui, scene_ms):
    timing = {}
    animated = section((ui / "app.js").read_text(), "const ZYPER = {", "};")
    for name, count, ms in re.findall(r'"?([a-z-]+)"?: \[(\d+), (\d+)\]', animated):
        timing[name] = int(count), int(ms)
    marquee = section((ui / "marquee.js").read_text(), "const ZY = ", ";")
    for name, count, ms, *_ in json.loads(marquee.split(" = ")[1]):
        timing[name] = count, ms
    sets = defaultdict(dict)
    for src, box in boxes.items():
        # A signed angle on a prop is not a frame index.
        match = re.fullmatch(r"zyper/([a-z-]+)-(\d+)\.svg", src)
        if match and not src.startswith(("zyper/scene-bone", "zyper/scene-wrench")):
            sets[match[1]][int(match[2])] = box
    for key, poses in sets.items():
        if len(poses) < 2:
            continue
        count, ms = timing.get(key, (len(poses), scene_ms))
        # The scene generator keeps only the prance frames it actually draws.
        if key in timing and sorted(poses) != list(range(count)):
            raise ValueError(f"{key}: incomplete pose sequence")
        w, h = (max(p[i] for p in poses.values()) for i in (2, 3))
        title = POSES.get(key, key.removeprefix("pose-").replace("-", " ").capitalize())
        cells, extra = pose_loop(key, poses, sets, ms)
        if extra.get("skid"):
            w = 100  # show distance travelled, as in the original zoomies
        group = "Effects" if key in ("scene-puff", "scene-card") else "Zyper"
        yield dict(name=title, group=group, path=f"installer/ui/zyper/{key}-0.svg",
                   width=w, height=h, frames=len(cells), ms=ms, kind="installer", pose=key,
                   cells=cells, **extra)


def animations(root, out):
    ui = root / "installer/ui"
    dest = out / "installer"
    dest.mkdir(exist_ok=True, parents=True)
    zyper = ui / "zyper"
    boxes = atlas(zyper, dest)
    app = (ui / "app.js").read_text()
    play = (ui / "play.js").read_text()
    intro = (ui / "intro.js").read_text()
    devices = json.loads(section(app, "/* devices */", "/* /devices */").split("*/")[1])
    models = dest / "3d/models"
    models.mkdir(exist_ok=True, parents=True)
    for device in devices:
        poster = device["id"] + "-poster.webp"
        with Image.open(root / "design/handhelds/models" / poster) as image:
            image.thumbnail((360, 360), Image.Resampling.LANCZOS)
            image.save(models / poster, quality=93)

    # The installer controls the clock continuously. Sample every 40 ms for the
    # guide. The opening excerpt ends just before the desktop UI takes over.
    start = section(intro, "const CONF = ", "function parts(doc)")
    seconds = float(re.search(r'\bout: ([.\d]+)', start)[1])
    records = [dict(name="Sunrise", group="Startup", path="installer/ui/intro.js",
                    width=960, height=540, frames=round(seconds * 50), ms=20,
                    kind="installer", intro=True, stillFrame=265)]
    clips = json.loads((zyper / "scenes.json").read_text())
    for key, scene in clips.items():
        for frame in scene["frames"]:
            for layer in frame:
                x, y, w, h = boxes[layer[0]]
                if [w, h] != layer[3:5]:
                    raise ValueError(f"{layer[0]} changed size. Regenerate the installer scenes.")
                layer[:1] = [x, y]
    # Final frames often contain an empty stage after Zyper has left.
    posters = {"super": 125, "tinker": 100, "bones": 275, "clone": 38, "show": 85}
    for name, title in SCENES.items():
        s = clips[name]
        records.append(dict(name=title, group="Stories", path="installer/ui/zyper/scenes.json",
                            width=s["w"], height=s["h"], frames=len(s["frames"]), ms=s["ms"],
                            scene=name, kind="installer", stillFrame=posters[name]))

    records.extend(pose_sequences(boxes, ui, clips["super"]["ms"]))
    guide = section(play, "const GW = ", "const Q = (s) =>")
    width, height = map(int, re.search(r"GW = (\d+), GH = (\d+)", guide).groups())
    for name, seconds in re.findall(r"\s(\w+): \[([\d.]+), \(g, t\)", guide):
        records.append(dict(name=GUIDE[name], group="Step guides", path="installer/ui/play.js",
                            width=width, height=height, frames=round(float(seconds) * 25), ms=40,
                            guide=name, kind="installer", stillFrame=round((float(seconds) - .3) * 25)))

    theater = make_stage(ui, dest, devices, play)
    theater.update(extras.build(ui, dest))
    data = dict(layers={k: v["frames"] for k, v in clips.items()},
                posters=[d["id"] for d in devices], theater=theater)
    # Isolate only drawing routines from intro.js and play.js. No timers, UI
    # events or installer runtime in the documentation page.
    code = """// Generated from installer/ui. See installer.py.
window.installerArt = (() => {
""" + (zyper / "guide-data.js").read_text() + (zyper / "intro-data.js").read_text() + """
const D = ZYPER_INTRO, LIGHT = false, GROUND = "#111310", CREAM = "#e4e2d8";
const Z_LIME = "#bef23c", INK = CREAM, Z_INK = Z_LIME, pic = img => img;
""" + start + """
const guide = (() => {
const PI = Math.PI, sin = Math.sin, cos = Math.cos;
""" + section(play, "const F3 = ", "const digit = ") + guide + """
return P1;
})();
return { draw, guide, ...""" + json.dumps(data, separators=(",", ":")) + """ };
})();
"""
    (dest / "data.js").write_text(code)
    return records


def programs(play, visits):
    """Use play.js's menu titles. Separate the TV and movie keys it builds."""
    def entries(name):
        raw = play.split(name + " = [[", 1)[1]
        if name == "ADD3":
            raw = raw.split(", ...FILM2", 1)[0] + "]"
        return json.JSONDecoder().raw_decode("[[" + raw)[0]

    shows = entries("SHOWS") + entries("ADD2") + entries("NEW3") + entries("ADD3")
    movies = [(key, title.removeprefix("Movie: ")) for key, title in shows if key.startswith("f_")]
    movies.extend(("f_" + key, title) for key, title in entries("FILM2"))
    names = re.findall(r"^\s*\*(\w+)\(", visits, re.M)
    groups = {
        "Shows": [(key, title) for key, title in shows if not key.startswith("f_")],
        "Visits": [("visit/" + key, "TV" if key == "tv" else key.capitalize()) for key in sorted(names) if key != "beesuit"],
        "Tricks": entries("TRICKS") + entries("ALIVE"),
        "Discoveries": [item for item in entries("FINDS") if item[0] != "bees"],
        "Games": entries("PLAY"),
        "Movies": movies,
        "TV": [("tv_" + key, title) for key, title, *_ in entries("TVS")],
        "Progress": [("work/paper", "Newspaper"), ("work/bone", "Bury a bone"),
                     ("work/hydrant", "Fire hydrant"), ("work/sock", "Steal a sock")],
    }
    return groups


# This fixture supplies the geometry the original actors need. It never loads
# app.js, the installer shell, a card reader, any saved settings or an audio bus.
HEADER = """<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; img-src data:; font-src data:; style-src 'unsafe-inline'; script-src 'unsafe-inline'">
<title>Animation stage</title>
<meta name="description" content="Play a ZyperOS animation with sample controls in the design reference.">
<meta name="robots" content="noindex">
"""

STAGE = HEADER + """
<style>/*PLAY*/</style>
<style>
@font-face {font-family:Lexend;src:url("../lexend-v26-latin.woff2")}
:root {--accent:#bef23c;--on-accent:#18200a;--ground:#111310;--raised:#232621;--edge:#45493f;--text-dim:#b8bdb2}
* {box-sizing:border-box}
body {background:var(--ground);color:#f5f4ee;margin:0;overflow:hidden;font:16px Lexend,sans-serif}
header,footer,.two,.wf-step,.status-row,.pick,.pic {display:flex;align-items:center;gap:14px}
header,footer {padding:0 36px;height:72px}
header {border-bottom:1px solid var(--edge);margin-bottom:16px}
.lockup,.logo {height:40px;width:145px}
.zv-face,.zv-ck,.zv-ring,.fun-hint,.fun-num {display:none}
button {color:inherit;font:inherit;border:1px solid var(--edge);border-radius:10px;padding:10px 22px;background:var(--raised)}
#help-btn,.two {margin-left:auto}
main {margin:0 36px}
.wf-n {border-radius:50%;width:34px;height:34px;display:grid;place-items:center;background:var(--accent);color:var(--on-accent)}
.wf-t {font-size:24px;margin:0}
.picks[hidden] {display:none}
.picks {display:grid;grid-template-columns:repeat(3,1fr);gap:12px;margin:20px 0}
.pick {padding:5px 12px;height:94px;background:var(--raised);border-radius:14px}
.pic,.pick img {width:96px;height:84px;object-fit:contain}
.pick-name {font-size:16px}
.status-row {margin:18px 0;color:var(--text-dim)}
.bar {width:65%;height:10px;border-radius:5px;background:var(--edge)}
.bar i {display:block;width:65%;height:100%;background:var(--accent);border-radius:5px}
#bottom {position:fixed;bottom:0;width:100%;height:102px;border-top:1px solid var(--edge);isolation:isolate}
.sdp {border:2px solid var(--edge);border-radius:6px 6px 16px 6px;display:grid;place-items:center;width:60px;height:72px;background:#292d26;font-size:14px}
.next {background:var(--accent);color:var(--on-accent);margin-left:auto}
.zv {position:fixed;left:0;bottom:0;width:100vw;height:100vh;pointer-events:none;image-rendering:pixelated}
.zv-front {z-index:45} .zv-back {z-index:-1}
.zv-bits {position:fixed;inset:0;z-index:44;pointer-events:none} .zv-bits span {position:absolute;white-space:pre;display:block}
#scene-lane {margin-top:60px}
</style>
<body>
<header class="top"><span class="lockup"><img class="logo" alt="ZyperOS" src="mark.svg"></span>
<span class="product">Installer</span><button id="help-btn">Help</button></header>
<main class="body" id="main">
<div id="rn"><div class="wf-step on"><b class="wf-n">1</b><h1 class="wf-t">Handhelds</h1></div></div>
<div class="picks"><!--HANDHELDS--></div>
<div id="scene-lane" class="scene-lane" hidden></div>
<div class="status-row" id="status-line">
<svg class="st-ring" width="28" height="28"><circle cx="14" cy="14" r="11" stroke="#bef23c" stroke-width="4" fill="none" stroke-dasharray="52 18"/></svg>
<span id="phase">Sample data</span><div class="bar"><i id="zy-bar"></i></div><span id="detail">65%</span><i id="bar-fill" hidden></i>
</div>
</main>
<footer id="bottom" class="bottom">
<button>Back</button><div class="two"><div class="end-b"><span class="plc sdp">A</span></div>
<span class="imp-ft-arrow">→</span><div class="end-b"><span class="plc sdp">B</span></div></div>
<button class="next">Next</button>
</footer>
<img id="preview" style="position:fixed;right:190px;bottom:12px;width:96px;image-rendering:pixelated" alt="" src="wag.svg">
<script>/*STAGE*/</script>
</body>
</html>
"""

# Each replay starts a new sandbox. The renderer uses transient settings only.
# A request for a specific act skips the idle countdown in the generated stage.
FIXTURE = """
(() => {
if (!new URLSearchParams(location.search).has("clip")) return;
document.getElementById("preview").remove();
const settings = {sfx:false}, scenes = {}, state = {screen:"preview", step:"preview"};
const storage = new Map(), localStorage = {
  getItem:key=>storage.get(key) ?? null,
  setItem:(key,value)=>storage.set(key,String(value)),
  removeItem:key=>storage.delete(key)
};
const pageKeep = {n:0}, logPage = message => console.error(message);
let show = () => {};
"""
START = """
addEventListener("load", () => {
    const key = new URLSearchParams(location.search).get("clip");
    if (!key) return;
    if (key.startsWith("visit/")) {
        const name = key.slice(6);
        if (zVisits.names.includes(name)) zVisits.play(name);
    } else if (key.startsWith("work/")) {
        const name = key.slice(5);
        if (!Object.hasOwn(LIVE, name)) return;
        document.querySelector(".picks").hidden = true;
        document.querySelector(".wf-t").textContent = "Progress";
        scenes.start(name);
        J.mach.kind = BY[name];
        scenes.progress(.65, 65000000, .65);
    } else if (zPlay.kinds.includes(key)) {
        zPlay.act(key);
        stillAt = -Infinity;
    }
});
})();
})();
"""


def inline(path):
    mime = {".svg": "image/svg+xml", ".webp": "image/webp", ".png": "image/png", ".woff2": "font/woff2"}[path.suffix]
    return f"data:{mime};base64," + b64encode(path.read_bytes()).decode()


def stage_words(ui):
    """Use the installer's English fallback without starting its locale loader."""
    source = (ui / "i18n.js").read_text()
    # play.js, howto.js and sizes.js call tr, trn and trHas. The installer
    # also reads saved settings and loads a language script. Keep only the
    # formatters in the inert, offline example shared by all editions.
    return (section(source, "const I18N = ", "// The languages there are")
            + section(source, "const trHas = ", "\n"))


def make_stage(ui, dest, devices, play):
    visits = (ui / "visits.js").read_text()
    # Attach the demo to the renderer scope, where the job and idle clock live.
    if not play.rstrip().endswith("})();"):
        raise ValueError("The installer changed its play.js scope. Check the preview fixture.")
    parts = [FIXTURE, stage_words(ui), (ui / "zyper/guide-data.js").read_text(),
             (ui / "ending.js").read_text(), (ui / "zybody.js").read_text(),
             visits, play.rstrip()[:-5], START]
    # The sandbox has an opaque origin. Embed resources so that the offline
    # file preview needs neither network access nor origin permissions.
    page = STAGE.replace("/*PLAY*/", (ui / "play.css").read_text())
    page = page.replace("../lexend-v26-latin.woff2", inline(ui.parents[1] / "design/fonts/web/lexend-v26-latin.woff2"))
    page = page.replace("mark.svg", inline(ui.parents[1] / "res/web/mark.svg"))
    page = page.replace("wag.svg", inline(ui / "zyper/wag-1.svg"))
    sources = "\n".join(parts).replace("zyper/mark-blink.svg", inline(ui / "zyper/mark-blink.svg"))
    sources = sources.replace('crewPics[k].src = "3d/models/" + k + "-poster.webp"',
                              'crewPics[k].src = document.getElementById("sample-" + k).src')
    tiles = []
    for d in devices:
        # bodyOf() measures the opaque part by the name in the URL.
        img = "3d/models/" + d["id"] + "-poster.webp"
        url = inline(dest / img) + "#" + img
        tiles.append(f'<div class="pick"><span class="pic"><img alt="" id="sample-{d["id"]}" src="{url}"></span>'
                     f'<span class="pick-name">{escape(d["name"])}</span></div>')
    page = page.replace("<!--HANDHELDS-->", "".join(tiles))
    (dest / "stage.html").write_text(page.replace("/*STAGE*/", sources))
    return {**programs(play, visits), **transitions(ui, dest, page)}


# A plain HTML fixture keeps the two canvas transitions independent of the
# page controller. The marquee observes its sample messages as in the app.
TURN_PREVIEW = """
const choices = document.querySelector(".picks");
function stage(n, title) {
  document.querySelector(".wf-n").textContent = n;
  document.querySelector(".wf-t").textContent = title;
}
function files() {
  stage(2, "Files");
  [...choices.children].forEach((tile, i) => {
    tile.querySelector(".pic").replaceChildren(pictures[i]);
    tile.querySelector(".pick-name").textContent = filesData[i][0];
  });
}
function finishPage() {
  stage(3, "Finish");
  choices.replaceChildren();
  for (const text of ["9 folders", "64 GB card", "Ready to copy"]) {
    const box = document.createElement("div");
    box.className = "pick";
    box.textContent = text;
    choices.append(box);
  }
  document.getElementById("phase").textContent = "Sample copy";
}
const pictures = filesData.map(([, src]) => {
  const img = new Image();
  img.alt = "";
  img.style.cssText = "max-width:56px;max-height:56px;image-rendering:pixelated;margin:auto";
  img.src = src;
  return img;
});
stage(1, "Setup");
addEventListener("load", async () => {
  await document.fonts.ready;
  await Promise.all(pictures.map(img => img.decode()));
  if (action === "spin") Turn.spin(files);
  if (action === "eat") {
    files();
    Turn.eatTo(finishPage);
  }
});
"""

MARQUEE_PREVIEW = """
document.querySelector(".two").hidden = true;
document.querySelector(".next").id = "next";
document.querySelector("#bottom button").id = "back";
const messages = document.createElement("div");
messages.hidden = true;
document.body.append(messages);
function addMessage(text) {
  const msg = document.createElement("span");
  msg.textContent = text;
  if (!messages.firstChild) msg.id = "note";
  else msg.className = "mq-sample";
  messages.append(msg);
}
addMessage("GKD Pixel 2");
const lines = ["64 GB card", "9 folders", "12 albums", "38 saves", "8 videos",
               "5 audiobooks", "1 collection", "7 systems", "25 favorites"];
if (action === "join") {
  lines.slice(0, 4).forEach((text, i) => setTimeout(() => addMessage(text), 850 + i * 1800));
} else lines.forEach(addMessage);
// Show a populated line in the scrolling and hold demos. The Add a message
// demo plays the entrance all the way from the edge at its native speed.
if (action === "scroll" || action === "hold") {
  addEventListener("load", () => requestAnimationFrame(() => {
    for (const a of document.querySelector(".mq").getAnimations({subtree:true})) {
      if (a.effect.getComputedTiming().endTime !== Infinity) a.finish();
    }
  }));
}
if (action === "hold") {
  const send = type => document.querySelector(".mq").dispatchEvent(new Event(type));
  setTimeout(() => send("pointerenter"), 2000);
  setTimeout(() => send("pointerleave"), 4200);
}
"""


def transitions(ui, dest, page):
    """Run turn.js and marquee.js with in-memory art and sample page changes."""
    css = (ui / "style.css").read_text()
    stages = (ui / "stages.css").read_text()
    styles = [section(stages, ".sw-cv {", "/* why the card"),
              section(css, "#bottom.mq-on {", "/* Back on the first step"),
              section(stages, ".mq {", "\n"), section(stages, ".mq-view {", "\n"),
              ":root {--text:#f5f4ee;--meta:13px} .two[hidden]{display:none}"]
    page = page.replace("</style>", "\n".join(styles) + "</style>", 1)

    # Keep the renderer and its public API. Exclude the installer's hooks for
    # Next, card changes, sounds and writes. Both themes use local SVG paths.
    source = (ui / "turn.js").read_text()
    turn = section(source, "const Turn = ", "// ---- when:") + source[source.index("return { spin, eatTo"):]
    marks = {name: (ui.parents[1] / "res/web" / name).read_text() for name in ("mark.svg", "mark-light.svg")}
    turn = turn.replace("fetch(f).then((r) => r.text())", "Promise.resolve(marks[f])")
    icons = [("Games", "library"), ("Saves", "saves"), ("Albums", "album"), ("Music", "songs"),
             ("Videos", "video"), ("Audiobooks", "audiobook"), ("Collections", "coll"),
             ("Favorites", "fav"), ("BIOS", "bios")]
    art = [(name, inline(ui.parent / "icons" / (key + ".png"))) for name, key in icons]
    mq = (ui / "marquee.js").read_text()
    row = section(mq, "const ZY = ", ";")
    frames = {pose: [inline(ui / "zyper" / f"{pose}-{i}.svg") for i in range(n)]
              for pose, n, *_ in json.loads(row.split(" = ")[1])}
    mq = mq.replace('"zyper/" + n + "-0.svg"', 'images[n][0]')
    mq = mq.replace('"zyper/" + n + "-" + i + ".svg"', 'images[n][i]')
    mq = mq.replace("const still = () => matchMedia", 'const still = () => action === "fade" || matchMedia')
    if "fetch(" in turn or '"zyper/"' in mq:
        raise ValueError("Check the installer transition media paths.")
    scripts = [FIXTURE, 'const [kind, action] = new URLSearchParams(location.search).get("clip").split("/");',
               'if (kind === "turn") {', "let finish = () => {};",
               "const marks = " + json.dumps(marks) + ", filesData = " + json.dumps(art) + ";", turn, TURN_PREVIEW,
               '} else if (kind === "marquee") {', "const images = " + json.dumps(frames) + ";",
               (ui / "motion.js").read_text(), section((ui / "app.js").read_text(), "const REF_SPRING = ", "\n"),
               MARQUEE_PREVIEW, mq, "}", "})();"]
    (dest / "flow.html").write_text(page.replace("/*STAGE*/", "\n".join(scripts)))
    return {
        "Transitions": [("turn/spin", "Setup to Files"), ("turn/eat", "Files to Finish")],
        "Marquee": [("marquee/scroll", "Scroll messages"), ("marquee/join", "Add a message"),
                    ("marquee/hold", "Pause and resume"), ("marquee/fade", "Reduce Motion fades")],
    }
