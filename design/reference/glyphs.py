# SPDX-License-Identifier: GPL-3.0-only
"""Render each launcher profile's button hints on a software surface."""
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

from PIL import Image


DRAW = r"""
#include <stdio.h>
#include "ds/button.h"
#include "inmodel.h"
#include "menubutton.h"
#include "theme.h"
#include "ui.h"

static int look;
int theme_index(void) { return look; }
const ds_theme *theme(void) { return &DS_THEME[look]; }

static void draw(SDL_Renderer *r, SDL_Surface *s, const device_profile *p)
{
    static const in_button order[] = {
        IN_MENU, IN_SELECT, IN_START, IN_ACCEPT, IN_BACK, IN_X, IN_Y, IN_UP,
        IN_L1, IN_R1, IN_L2, IN_R2, IN_L3, IN_R3, IN_BRIGHTDN, IN_BRIGHTUP,
        IN_VOLUP, IN_VOLDN, IN_POWER, IN_HOME
    };
    const mb_choice menu = mb_default(p);
    ds_keys_set(p->buttons, p->n_buttons);
    ds_keys_menu_as(mb_stand_in(menu));
    for (size_t i = 0; i < sizeof order / sizeof *order; i++) {
        const in_button b = order[i];
        const in_button physical = b == IN_MENU ? mb_button(menu) : b;
        if (!dev_button_of(p, physical)) continue;
        /* One cross represents all four directions on the drawing. */
        const char *id = b == IN_UP ? "DPAD" : in_info_of(b)->name;
        const ds_key key = ds_key_of(id);
        const int size = key.shape == DS_KEY_PILL ? 64 : 96;
        const int w = ui_button_width(id, size) + 8;
        const int h = (key.shape == DS_KEY_DPAD ? w : size + 8);
        if (w > s->w || h > s->h) exit(1);
        printf("%s\t%s\t%s\t%d\t%d\t%d\n", p->id, id, key.text, in_info_of(physical)->key, w, h);
        for (int variant = 0; variant < 3; variant++) {
            look = variant == 1 ? DS_DARK : DS_LIGHT;
            if (SDL_SetRenderDrawColor(r, 0, 0, 0, 0) || SDL_RenderClear(r)) exit(1);
            ui_button(r, id, w / 2, h / 2, size, variant == 2 ? UI_BUTTON_ON_ACCENT : UI_BUTTON_PLAIN);
            SDL_RenderPresent(r);
            for (int y = 0; y < h; y++)
                if (fwrite((Uint8 *)s->pixels + y * s->pitch, 4, w, stdout) != (size_t)w) exit(1);
        }
    }
}

int main(void)
{
    if (SDL_Init(0)) return 1;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 512, 144, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer *r = s ? SDL_CreateSoftwareRenderer(s) : NULL;
    if (!r || SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND) || !ui_init(r, "design/fonts/menu.ttf"))
        return 1;
#define PROFILE(id) draw(r, s, &device_profile_##id);
    ZY_HANDHELDS(PROFILE)
    ui_quit();
    SDL_DestroyRenderer(r);
    SDL_FreeSurface(s);
    SDL_Quit();
    return 0;
}
"""


def build(root, out, devices):
    """Add references to light, dark and on-accent PNGs to native_art's dict."""
    root, out = Path(root).resolve(), Path(out)
    folder = out / "handhelds" / "glyphs"
    folder.mkdir(parents=True, exist_ok=True)
    flags = subprocess.check_output(["pkg-config", "--cflags", "--libs", "sdl2", "SDL2_ttf"], text=True)
    linker = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    sources = [path for suffix in ("profile", "model", "coreopts")
               for path in sorted((root / "src/device").glob(f"*_{suffix}.c"))]
    shared = {}
    for device in devices.values():
        device["glyphs"] = []
    with tempfile.TemporaryDirectory() as temp:
        exe = Path(temp) / "glyphs"
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-O1", "-D_GNU_SOURCE",
                        "-ffunction-sections", "-fdata-sections", "-Isrc", "-o", exe,
                        "-DZYPEROS_PROFILE=device_profile_desktop", "-DZYPEROS_PROFILES_ALL",
                        *sources, "src/profile.c", "src/menubutton.c", "src/ds/button.c", "src/ui.c",
                        "src/roundrect.c", "src/blur.c", "src/private.c", "src/capsay.c", "src/ds/glyph.c",
                        "src/i18n.c", "src/i18n_tables.c", "src/look.c", "tools/nosysart.c",
                        "-x", "c", "-", "-lm", *shlex.split(flags), linker],
                       input=DRAW, cwd=root, text=True, check=True)
        with subprocess.Popen([exe], cwd=root, stdout=subprocess.PIPE) as proc:
            for line in iter(proc.stdout.readline, b""):
                key, button, label, code, w, h = line.decode().strip().split("\t")
                code, w, h = int(code), int(w), int(h)
                device = devices[key]
                part = next(c["label"] for c in device["drawing"]["controls"] if c["code"] == code)
                glyph = dict(id=button, label=label, code=code, part=part)
                for variant in ("light", "dark", "focus"):
                    pixels = proc.stdout.read(4 * w * h)
                    # The SDL software renderer blends onto transparent black.
                    # PNG stores straight, not premultiplied, alpha.
                    image = Image.frombytes("RGBa", (w, h), pixels).convert("RGBA")
                    box = image.getbbox()
                    if not box or min(box[0], box[1], w - box[2], h - box[3]) <= 0:
                        raise ValueError(f"Empty or clipped glyph for {key} {button} {variant}")
                    token = (w, h, pixels)
                    if token not in shared:
                        name = {"VOL+": "vol-up", "VOL-": "vol-down"}.get(button, button.lower())
                        dest = folder / f"{key}-{name}-{variant}.png"
                        image.crop(box).save(dest)
                        shared[token] = dest.relative_to(out).as_posix()
                    glyph[variant] = shared[token]
                device["glyphs"].append(glyph)
            if proc.wait():
                raise RuntimeError("The native button renderer failed")
    if any(not device["glyphs"] for device in devices.values()):
        raise ValueError("A handheld has no button glyphs")
