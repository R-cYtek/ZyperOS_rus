# SPDX-License-Identifier: GPL-3.0-only
"""Collect one preview per drawing. Keep design exports and app icon sizes out."""
import importlib.util
import json
import os
import re
import shlex
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

from PIL import Image, ImageColor


GROUPS = {
    "glyphs": "Glyphs", "marks": "Control marks", "color": "Quick Settings",
    "things": "Objects", "toys": "Toys", "ranks": "Ranks", "asks": "App permissions",
    "store": "Store", "parts": "Store parts", "stations": "Stations", "files": "Files",
    "pad": "Player 2", "zyper": "Zyper frames",
}
WORDS = {
    "bios": "BIOS", "wifi": "Wi-Fi", "tv": "TV", "sd": "SD", "sdcard": "SD card", "usb": "USB",
    "dpad": "D-pad", "ssh": "SSH", "led": "LED", "coll": "Collections",
    "fav": "Favorites", "cant": "Cannot", "img": "image", "conf": "confetti",
    "zyper": "Zyper", "immich": "Immich", "pico8": "PICO-8", "esc": "Esc",
    "mp4": "MP4", "brick": "Brick", "bluetooth": "Bluetooth", "youtube": "YouTube",
    "boxart": "box art", "block2": "block 2", "santa": "Santa",
    "enter": "Enter", "shift": "Shift", "select": "SELECT", "start": "START",
}


def label(stem):
    angle = re.fullmatch(r"scene-(bone|wrench-)([+-]\d+)", stem)
    if angle:
        return angle[1].strip("-").capitalize() + " " + angle[2] + "°"
    parts = stem.removeprefix("scene-").replace("g-look-0", "ghost-look").split("-")
    text = " ".join(WORDS.get(p, p.upper() if len(p) == 1 else p) for p in parts)
    return text[0].upper() + text[1:]


def sprites(root, add):
    spec = importlib.util.spec_from_file_location("pixelart", root / "design/tools/pixelart.py")
    px = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(px)
    ink = px.palette()["s"]
    for folder, group in GROUPS.items():
        # Files has an independent palette. The other sprites use the shared one.
        colors = px.palette(folder)
        for path in sorted((px.PIXEL / folder).glob("*.txt")):
            if path.name == "palette.txt":
                continue
            name = path.stem
            original = rows = px.load(f"{folder}/{name}")
            clock = folder == "things" and name.startswith("clock-")
            # Match genpad.page: no border on overlays or the dog's own cells.
            pad = folder == "pad" and not name.startswith(("arm-", "glow-"))
            if pad or (folder in px.OUTLINED and not clock):
                rows = px.outlined(rows)
            mask = set("".join(rows)) <= set(".Xx")
            category = "Clock" if clock else group
            if folder == "parts" and name.startswith("mp4-"):
                category = "MP4"
            title = None
            if folder == "zyper":
                action, step = name.split("-")
                titles = {"down":"Lie down", "doze":"Doze", "nap":"Breathing", "zee":"Sleep mark"}
                title = "Eyes closed" if step == "shut" else f"{titles[action]} · {int(step)+1}"
            target = add(path, category, (len(rows[0]), len(rows)), ".png", name=title, mask=mask,
                         drawing=original, palette={c: colors[c] for c in sorted(set("".join(original)))})
            if (path.parent / "palette.txt").is_file():
                rgba = {c: ImageColor.getcolor(v, "RGBA") if v else (0, 0, 0, 0) for c, v in colors.items()}
                image = Image.new("RGBA", (len(rows[0]), len(rows)))
                image.putdata([rgba[c] for row in rows for c in row])
                image.save(target)
            else:
                # Player 2 also uses X for the letters on its lime buttons.
                target.write_bytes(px.png(rows, 1, ink=ink))


def launcher_glyphs(root, out):
    """Use the real stroke renderer on an in-memory surface, as tools/glyph-check.c does."""
    renderer = r"""
#include <stdio.h>
#include "ds/glyph.h"

int main(void) {
    unsigned char pixels[SIDE * SIDE * 4];
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(pixels, SIDE, SIDE, 32, SIDE * 4, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer *r = s ? SDL_CreateSoftwareRenderer(s) : NULL;
    if (!r) { fprintf(stderr, "%s\n", SDL_GetError()); return 1; }
    for (int g = 0; g < UI_GLYPH_COUNT; ++g) {
        if (!ds_glyph_fits(g, NULL, NULL)) return 1;
        if (SDL_SetRenderDrawColor(r, 0, 0, 0, 0) || SDL_RenderClear(r)) return 1;
        ui_glyph_draw(r, g, SIDE / 2, SIDE / 2, SIDE, (SDL_Color){0, 0, 0, 255});
        SDL_RenderPresent(r);
        if (fwrite(pixels, sizeof pixels, 1, stdout) != 1) return 1;
    }
    ds_glyphs_free();
    SDL_DestroyRenderer(r);
    SDL_FreeSurface(s);
    return 0;
}
"""
    source = "src/ds/glyph.c"
    header = (root / "src/ds/glyph.h").read_text()
    ids = re.findall(r"\bUI_GLYPH_(\w+)", header.split("UI_GLYPH_COUNT")[0])
    side = 96
    stride = side * side * 4
    flags = subprocess.check_output(["sdl2-config", "--cflags", "--libs"], text=True)
    with tempfile.TemporaryDirectory() as folder:
        exe = Path(folder) / "glyphs"
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-O2", "-Isrc",
                        "-o", exe, f"-DSIDE={side}", source, "-x", "c", "-", "-lm", *shlex.split(flags)],
                       cwd=root, input=renderer, text=True, check=True)
        pixels = subprocess.check_output([exe])
    if len(pixels) != stride * len(ids):
        raise ValueError("Launcher glyph names and renderer output disagree")
    titles = {
        "CHARGE": "Charge only", "TRANSFER": "File transfer", "TERMINAL": "Terminal (SSH)",
        "ARROWS": "Continue transfer", "FINISH": "Finish this file", "CARD_OUT": "Card removed",
        "TO_CARD": "Copy to card", "FROM_CARD": "Copy from card", "BEACON": "Host a game",
        "CLOUD_UP": "Upload", "CLOUD_OFF": "Upload unavailable", "CLOUD_OK": "Upload complete",
        "SHIFT_ON": "Shift on", "SEND": "Send game", "RECEIVE": "Receive game",
    }
    (out / "assets/launcher").mkdir(parents=True, exist_ok=True)
    for i, key in enumerate(ids):
        src = f"assets/launcher/{key.lower()}.png"
        image = Image.frombytes("RGBA", (side, side), pixels[i * stride:(i + 1) * stride])
        if not image.getchannel("A").getbbox():
            raise ValueError(f"Empty launcher glyph: {key}")
        image.save(out / src)
        yield dict(name=titles.get(key, label(key.lower().replace("_", "-"))),
                   group="Launcher glyphs", path=source, description="UI_GLYPH_" + key,
                   width=side, height=side, mask=True, src=src)


def assets(root, out):
    """Write preview images under out/assets. Dimensions describe the original."""
    root = root.resolve()
    records = []

    def add(path, group, size, extension, name=None, **extra):
        rel = path.relative_to(root)
        src = Path("assets") / rel.with_suffix(extension)
        # The album samples include spaces and apostrophes in their source names.
        src = src.with_name(re.sub(r"[^a-zA-Z0-9.+_-]", "-", src.name))
        dest = out / src
        dest.parent.mkdir(parents=True, exist_ok=True)
        records.append(dict(name=name or label(path.stem), group=group, src=src.as_posix(),
                            path=rel.as_posix(), width=size[0], height=size[1], **extra))
        return dest

    def picture(path, group, name=None, **extra):
        if group == "Brand" and path.stem.startswith(("lockup", "mark", "wordmark")):
            extra["ground"] = "light" if path.stem.endswith("-light") else "dark"
        if path.suffix == ".svg":
            box = ET.parse(path).getroot().attrib["viewBox"].split()
            size = tuple(int(v) for v in box[2:])
        else:
            with Image.open(path) as image:
                size = image.size
                if group == "Now Playing":
                    # Large studio renders. Keep the source dimensions and GLB link.
                    image.thumbnail((800, 800), Image.Resampling.LANCZOS)
                    image.save(add(path, group, size, ".webp", name, **extra), quality=90)
                    return
        shutil.copyfile(path, add(path, group, size, path.suffix, name, **extra))

    for path in sorted((root / "design/brand").glob("*")):
        if path.suffix in {".png", ".svg", ".webp"}:
            picture(path, "Brand")
    for path in sorted((root / "res/web").glob("*.svg")):
        picture(path, "Brand", "Web " + label(path.stem))
    for path in sorted((root / "design/platforms").glob("*.svg")):
        picture(path, "Platforms", mask=True)

    for path in sorted((root / "installer/icons").glob("*.png")):
        picture(path, "Installer")
    picture(root / "installer/src-tauri/icons/source.svg", "Installer", "Windows and Linux")
    picture(root / "installer/src-tauri/icons/source-macos.svg", "Installer", "macOS")
    # Keep every frame, including sparse pose sequences. The suffix of a
    # rotating prop is an angle, not a frame number.
    zyper = root / "installer/ui/zyper"
    layers = json.loads((zyper / "scenes.json").read_text())
    used_by = {}
    for scene, data in layers.items():
        for frame in data["frames"]:
            for src, *_ in frame:
                used_by.setdefault(Path(src).name, set()).add("scene/" + scene)
    def order(file):
        match = re.fullmatch(r"(.+)-(\d+)", file.stem)
        return (match[1], int(match[2])) if match else (file.stem, 0)
    for path in sorted(zyper.glob("*.svg"), key=order):
        seq, frame = order(path)
        programs = set(used_by.get(path.name, ()))
        if seq != path.stem and not seq.startswith(("scene-bone", "scene-wrench", "scene-g-look")):
            programs.add("pose/" + seq)
            title = {"pose-thrill": "Excitement", "pose-runcarry": "Run with a load"}.get(
                seq, label(seq.removeprefix("pose-")))
            group = "Effects" if seq in ("scene-card", "scene-puff") else "Zyper frames"
            picture(path, group, f"{title} · {frame + 1}", programs=sorted(programs), part=True)
        else:
            picture(path, "Scene props" if path.stem.startswith("scene-") else "Zyper frames",
                    programs=sorted(programs), part=True)

    for path in sorted((root / "site/pixel/icons").glob("*.png")):
        picture(path, "Site icons")
    for path in sorted((root / "site/pixel").glob("*.png")):
        if path.stem != "zyper-run":  # strip of the loading loop
            picture(path, "Illustrations")
    sprites(root, add)
    records.extend(launcher_glyphs(root, out))

    devices = json.loads((root / "site/devices.json").read_text())["devices"]
    names = {"r36pro": "R36 Pro", "r36ultra": "R36 Ultra"}
    names.update({device["id"]: device["name"] for device in devices})
    # The design library also has models not on the site's device list.
    for model in sorted((root / "design/handhelds/models").glob("*.glb")):
        name = names.get(model.stem, model.stem.upper())
        for suffix, group in (("-poster.webp", "Handhelds"), ("-music.png", "Now Playing")):
            picture(model.with_name(model.stem + suffix), group, name, model=model.relative_to(root).as_posix())

    art = root / "design/illustrations"
    for path in sorted(art.rglob("*")):
        folder = path.relative_to(art).parts[0]
        if folder in {"boot", "loading"} or path.suffix not in {".png", ".jpg", ".webp", ".svg"}:
            continue
        name = label(path.stem)
        if folder == "zyper-side":
            name = "Zyper " + name.lower() + " strip"
        if folder == "pico8":
            name = "PICO-8 " + name.lower()
        group = {"mp4": path.parent.name.capitalize(), "tour": "Tour"}.get(folder, "Illustrations")
        picture(path, group, name)
    return records
