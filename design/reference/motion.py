# SPDX-License-Identifier: GPL-3.0-only
"""Make the reference player's frame tables from the same art as the launcher."""
import json
import math
import os
from pathlib import Path
import runpy
import shlex
import shutil
import subprocess
import tempfile

from PIL import Image


def _item(name, group, source, atlas, width, height, frames, ms, **details):
    return dict(kind="motion", name=name, group=group, path=str(source),
                atlas="motion/" + atlas, width=width, height=height, frames=frames,
                ms=ms, still=frames == 1, **details)


def _systems(root, dest):
    # These are whole cells. The launcher's smaller system-icons atlases only
    # hold the part of each pose that changes. Both use the same frame times.
    source = Path("design/systems/original/animations")
    catalogue = json.loads((root / source / "catalogue.json").read_text())
    for asset in catalogue["assets"]:
        name, atlas = asset["name"], asset["atlas"]
        frames, cell = asset["frames"], asset["cell"]
        # As in design/tools/systemart.py, enter the loop at the still.
        start = asset["still_time_ms"]
        for first, frame in enumerate(frames):
            if start < frame["ms"]:
                break
            start -= frame["ms"]
        else:
            raise ValueError(f"{name}: still time falls outside the clip")
        frames = frames[first:] + frames[:first]
        group = "Systems" if asset["kind"] == "system" else "Folders"
        item = _item(name, group, source / atlas, atlas, cell, cell, len(frames),
                     frames[0]["ms"], cols=asset["cols"], key=asset["key"],
                     times=[f["ms"] for f in frames], tiles=[f["tile"] for f in frames])
        if sum(item["times"]) != asset["duration_ms"] or item["still"] != asset["static"]:
            raise ValueError(f"{name}: frame count or duration disagrees with the catalogue")
        shutil.copyfile(root / source / atlas, dest / atlas)
        if item["still"]:
            item["src"] = item["atlas"]
        yield item


def _sheet(dest, filename, frames, size, mode="RGBA"):
    """One full cell per distinct pose. Keep a tile index for each frame."""
    indices = {}
    tiles = [indices.setdefault(frame, len(indices)) for frame in frames]
    w, h = size
    cols = min(4096 // w, math.ceil(math.sqrt(len(indices))))
    sheet = Image.new("RGB" if mode == "BGRX" else mode, (cols * w, math.ceil(len(indices) / cols) * h))
    for frame, tile in indices.items():
        image = Image.frombytes(sheet.mode, size, frame, "raw", mode)
        sheet.paste(image, (tile % cols * w, tile // cols * h))
    sheet.save(dest / filename)
    return dict(cols=cols, tiles=tiles)


def _strips(root, dest):
    # Movement follows the ground. Sample walk and run at 16 and 50 cells
    # per second (site/tip.js). Stand and fly use site/tip.css's fixed pace.
    side = runpy.run_path(str(root / "design/tools/genzyperside.py"))
    pace = {"stand": 720, "fly": 480}
    for key, n in side["STRIPS"]:
        path = Path("design/illustrations/zyper-side") / (key + ".png")
        with Image.open(root / path) as image:
            w, h = image.size
        if w % n:
            raise ValueError(f"{path}: strip does not divide into {n} frames")
        shutil.copyfile(root / path, dest / path.name)
        ms = pace[key] / n if key in pace else 1000 / {"walk": 16, "run": 50}[key]
        yield _item(key.title(), "Zyper", path, path.name, w // n, h, n, ms, cols=n)

    loading = Path("design/illustrations/loading")
    settings = _settings(root / loading / "loading.txt")
    n, fps = int(settings["frames"]), int(settings["fps"])
    for theme, label in THEMES:
        path = loading / settings["dir." + theme]
        atlas = "loading-" + theme + ".png"
        size = tuple(map(int, settings["size"].split("x")))
        images = []
        for i in range(n):
            with Image.open(root / path / f"zyper-{i:02}.png") as image:
                if image.size != size:
                    raise ValueError(f"{path}: loading frame {i} has the wrong size")
                images.append(image.convert("RGBA").tobytes())
        yield _item("Loading · " + label, "Zyper", path / "zyper-00.png", atlas,
                    *size, n, 1000 / fps, ground=theme, **_sheet(dest, atlas, images, size))


THEMES = (("dark", "Dark"), ("light", "Light"))


def _settings(path):
    return dict(line.split(maxsplit=1) for line in path.read_text().splitlines()
                if line and not line.startswith("#"))


def _startup(root, dest):
    # The R36S art is the Pixel 2's in landscape, at the line and bar's own
    # 640 × 480 size. Read the actual frames without a video decoder or a
    # lossy transcode. This also gives us the light version and loop point.
    read = runpy.run_path(str(root / "plastron/scripts/make-splash-frames.py"))["read_frames"]
    first = Path("design/illustrations/boot/first-start")
    bar = list(map(int, _settings(root / first / "first-start.txt")["bar"].split()))
    for theme, label in THEMES:
        suffix = "-light" if theme == "light" else ""
        source = Path("plastron/buildroot/package/splash/r36s") / f"frames{suffix}.bin"
        w, h, fps, loop, frames = read(root / source)
        atlas = "boot-" + theme + ".png"
        sheet = _sheet(dest, atlas, frames, (w, h), "BGRX")
        del frames
        yield _item("Boot · " + label, "Startup", source, atlas, w, h, len(sheet["tiles"]),
                    1000 / fps, **sheet, stillFrame=loop, description="The handheld plays the introduction once. It then repeats the idle loop.")

        # Reuse the idle frames. A real boot advances the bar by bytes copied.
        path = first / ("light" if theme == "light" else "")
        tiles = sheet["tiles"][loop:] * 2
        shutil.copyfile(root / path / "bar.png", dest / f"bar{suffix}.png")
        for key in ("setup", "update"):
            overlay = f"{key}{suffix}.png"
            shutil.copyfile(root / path / (key + ".png"), dest / overlay)
            yield _item(key.title() + " · " + label, "Startup", path / (key + ".png"),
                        atlas, w, h, len(tiles), 1000 / fps, tiles=tiles, cols=sheet["cols"],
                        overlay="motion/" + overlay, bar="motion/bar" + suffix + ".png", rect=bar,
                        description="The demo fills the bar in two loops. The handheld tracks the bytes it copies.")


# Sample the launcher's own poses, not a second set of keyframes. The plain C
# modules require neither SDL nor a display. Each output pixel is one cell.
RIG = r"""
#include "stickhero.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int width, height;
static unsigned char *pixels;
static uint32_t colors[ZY_COLORS];

static void put(int x, int y, int k, float alpha) {
    if (!k) return;
    if (x < 0 || y < 0 || x >= width || y >= height) return;  /* flies past the edge */
    unsigned rgb = colors[k];
    unsigned char *p = pixels + 4 * (y * width + x);
    p[0] = rgb >> 16; p[1] = rgb >> 8; p[2] = rgb; p[3] = lroundf(alpha * 255);
}

static void head(zr_rig *rig, unsigned t) {
    int n, cell;
    zr_tick(rig, t);
    zr_pose p = zr_pose_at(rig, t);
    zy_look look = zy_look_at(&p);
    zy_frame f;
    zy_grid(64, .625f, &n, &cell);  /* MENU_ZYPER_H on a Pixel 2 */
    if (!zy_head(n, &look, &f)) abort();
    int top = (height - n) / 2 + f.j0 + 4 + (int)floorf(p.dy * .625f / cell + .5f);
    for (int y = 0; y < f.h; y++)
        for (int x = 0; x < f.w; x++)
            put((width - n) / 2 + f.i0 + x, top + y, f.c[y][x], 1);
}

static void body(sh_hero *hero, unsigned t) {
    if (!sh_seen(hero)) return;
    uint8_t c[ZY_BODY_ROWS][ZY_BODY_COLS];
    int left = (width - ZY_BODY_COLS) / 2 + lroundf(hero->sx / ZY_BODY_CELL);
    int top = height - ZY_BODY_ROWS - lroundf(hero->fy / ZY_BODY_CELL);
    sh_cells(hero, t, c);
    zy_outline(&c[0][0], ZY_BODY_COLS, ZY_BODY_ROWS, ZY_BODY_COLS);
    for (int y = 0; y < ZY_BODY_ROWS; y++)
        for (int x = 0; x < ZY_BODY_COLS; x++)
            put(left + x, top + y, c[y][x], 1);
    float visible = sh_zees(hero, t);
    if (!visible) return;
    int ax, ay;
    zy_body_zee_cell(&ax, &ay);
    for (int i = 0; i < ZY_ZEES; i++) {
        uint8_t z[ZY_ZEE_MAX][ZY_ZEE_MAX];
        int w, h, dx, dy;
        float a = visible * zy_zee_at(i, hero->zees_ms, &dx, &dy);
        zy_zee(i, z, &w, &h);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                put(left + ax + dx + x, top + ay - dy - h + 1 + y, z[y][x], a);
    }
}

int main(int argc, char **argv) {
    if (argc != 6) return 1;
    const char *key = argv[1];
    unsigned end = atoi(argv[2]);
    int menu = !strcmp(argv[3], "menu");
    width = atoi(argv[4]);
    height = atoi(argv[5]);
    size_t size = width * height * 4;
    pixels = malloc(size);
    if (!pixels) return 1;
    memcpy(colors, zy_rgb, sizeof colors);
    ds_rgb lime = DS_THEME[DS_DARK].accent;
    colors[ZY_CAPE] = lime.r << 16 | lime.g << 8 | lime.b;
    for (int shift = 0; shift < 24; shift += 8) {
        unsigned a = colors[ZY_CAPE] >> shift & 255, edge = colors[ZY_OUT] >> shift & 255;
        colors[ZY_CAPE_IN] |= (a * 11 + edge * 9) / 20 << shift;
    }
    zr_rig rig;
    sh_hero hero;
    sh_begin(&hero);
    zr_init(&rig, 0, 0);
    if (!strcmp(key, "open")) zr_open(&rig, 0);
    if (!strcmp(key, "success")) zr_works(&rig, 0);
    if (!strcmp(key, "failure")) zr_fails(&rig, 0);
    for (unsigned t = 0; t < end; t += STEP) {
        memset(pixels, 0, size);
        if (menu) head(&rig, t);
        else {
            float x = 0, y = 0;
            if (!strcmp(key, "jump") && t >= 160 && t < 300) y = -1;
            if (!strcmp(key, "look") && t < 1200) y = t < 600 ? -.8f : .8f;
            if (!strcmp(key, "crawl") && t < 1600) { x = .4f; y = .91f; }
            if (!strcmp(key, "flight") && hero.mode == SH_PLAY && t < DS_MS_HOLD_EGG + 500) y = -1;
            if (!strcmp(key, "sleep")) {
                if (t < DS_MS_HOLD_EGG) y = 1;
                if (t == DS_MS_HOLD_EGG + DS_MS_ZYPER_DOZE + DS_MS_ZYPER_SLEEP) y = -.5f;
            }
            sh_step(&hero, 0, x, y, STEP, t);
            // Sample the response after a long hold. Keep the actual timing of the pose.
            if ((!strcmp(key, "sleep") || !strcmp(key, "flight")) && t + STEP < DS_MS_HOLD_EGG) continue;
            body(&hero, t);
        }
        if (fwrite(pixels, size, 1, stdout) != 1) return 1;
    }
    free(pixels);
    return 0;
}
"""


def _rigs(root, dest):
    step = 20
    menu = [("idle", "Breathe and blink", 2400), ("open", "Menu hop", 1200),
            ("success", "Success", 1500), ("failure", "Failure", 1600)]
    stick = [("jump", "Jump", 1000), ("look", "Look up and down", 1600),
             ("crawl", "Crawl", 2000), ("sleep", "Sleep and stretch", 11000),
             ("flight", "Takeoff and return", 10000)]
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "poses"
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-O2",
                        "-ffp-contract=off", "-Isrc", "-o", str(exe), f"-DSTEP={step}",
                        "src/zyperhead.c", "src/zyperrig.c", "src/zyperbody.c",
                        "src/stickhero.c", "-x", "c", "-", "-lm"],
                       input=RIG, text=True, cwd=root, check=True)
        for area, source, clips in [("menu", "src/zyperrig.c", menu), ("stick", "src/stickhero.c", stick)]:
            for key, name, duration in clips:
                w, h = (36, 36) if area == "menu" else (48, 42)
                if key == "sleep":
                    w = 64  # room for the last Z
                if key == "flight":
                    w, h = 100, 64
                data = subprocess.check_output([str(exe), key, str(duration), area, str(w), str(h)])
                size = w * h * 4
                if not data or len(data) % size:
                    raise ValueError(f"{name}: incomplete rig output")
                frames = (data[i:i + size] for i in range(0, len(data), size))
                atlas = f"rig-{key}.png"
                yield _item(name, "Zyper", source, atlas, w, h, len(data) // size, step,
                            **_sheet(dest, atlas, frames, (w, h)))


def animations(root, out):
    dest = out / "motion"
    dest.mkdir(parents=True, exist_ok=True)
    return [*_strips(root, dest), *_rigs(root, dest), *_startup(root, dest), *_systems(root, dest)]
