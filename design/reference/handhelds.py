# SPDX-License-Identifier: GPL-3.0-only
"""Make the handheld gallery from the shipping renderers and model assets."""
from base64 import b64encode
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import json
import os
import re
import runpy
import shlex
import shutil
import subprocess
import sys
import tempfile

from PIL import Image


import glyphs


# Render the launcher and desk drawings on an in-memory surface. Keep the
# toolbar geometry, colors, labels and fonts in their native implementations.
DRAW = r"""
#include <stdio.h>
#include <math.h>
#include <SDL_ttf.h>
#include "device/deskface.h"
#include "device/handhelds.h"
#include "tourdevice.h"
#include "theme.h"

const char *P_FONT = "design/fonts/menu.ttf";
static int look;
int theme_index(void) { return look; }
const ds_theme *theme(void) { return &DS_THEME[look]; }

static void save(SDL_Renderer *r, SDL_Surface *s, const char *id, const char *part) {
    SDL_RenderPresent(r);
    printf("%s %s %d %d\n", id, part, s->w, s->h);
    if (fwrite(s->pixels, s->pitch, s->h, stdout) != (size_t)s->h) exit(1);
    SDL_DestroyRenderer(r);
    SDL_FreeSurface(s);
}
static SDL_Renderer *begin(SDL_Surface **s, int w, int h) {
    *s = SDL_CreateRGBSurfaceWithFormat(0,w,h,32,SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer *r = *s ? SDL_CreateSoftwareRenderer(*s) : NULL;
    if (!r || SDL_SetRenderDrawColor(r,0,0,0,0) || SDL_RenderClear(r)) {
        fprintf(stderr, "%s\n", SDL_GetError()); exit(1);
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    return r;
}

static void draw(const char *id, const td_model *m) {
    SDL_Surface *s;
    printf("%s size %.2f %.2f %s\n",id,m->body_w,m->body_h,m->name);
    static const char *labels[TD_KEYS] = {
        [TD_DPAD]="D-pad", [TD_A]="A", [TD_B]="B", [TD_X]="X", [TD_Y]="Y",
        [TD_SELECT]="SELECT", [TD_START]="START", [TD_MENU]="MENU", [TD_POWER]="POWER",
        [TD_VOLUP]="Volume up", [TD_VOLDN]="Volume down", [TD_L1]="L1", [TD_R1]="R1",
        [TD_L2]="L2", [TD_R2]="R2", [TD_F1]="F1", [TD_F2]="F2", [TD_L3]="L3",
        [TD_R3]="R3", [TD_HOME]="HOME"
    };
    printf("%s angles %g %g %g %g\n",id,m->front.deg,m->left.deg,
           fmaxf(m->right.deg,m->back.deg),fmaxf(m->top.pitch,m->back.pitch));
    for (int k=0;k<TD_KEYS;k++) if (td_part_of(m,k)) {
        td_view v=td_view_for(m,1u<<k);
        if (!labels[k]) exit(1);
        printf("%s control %d %g %g %s\n",id,k,v.deg,v.pitch,labels[k]);
    }
    if (face_init(m)) {
        float w,h;
        SDL_FRect screen;
        face_size(1,&w,&h,&screen);
        float scale = 860.0f / fmaxf(w,h);
        face_size(scale,&w,&h,&screen);
        printf("%s display %.2f %.2f %.2f %.2f\n",id,screen.x,screen.y,screen.w,screen.h);
        SDL_Renderer *r = begin(&s,ceilf(w),ceilf(h));
        face_draw(r,scale,1,0);
        face_forget();
        save(r,s,id,"desk");
    }
    td_key menu = td_part_of(m,TD_MENU) ? TD_MENU : TD_R3;
    td_view views[] = {m->front,td_view_for(m,1u << menu),td_view_for(m,1u << TD_L1)};
    const char *names[][2] = {{"front-light","front-dark"},{"menu-light","menu-dark"},
                              {"shoulder-light","shoulder-dark"}};
    for (int i=0;i<3;i++) for (look=0; look<2; look++) {
        if (i && !td_part_of(m, i==1?menu:TD_L1)) continue;
        td_pose p = {.model=m, .cx=350, .cy=350, .scale=540.0f/fmaxf(m->body_w,m->body_h),
                     .deg=views[i].deg, .pitch=views[i].pitch, .op=1};
        if (i) p.on[i==1?menu:TD_L1]=1;
        td_keep k = {.can=-1};
        SDL_FRect b;
        td_bounds(&p,&b);
        p.cx += 350-b.x-b.w/2;
        p.cy += 350-b.y-b.h/2;
        SDL_Renderer *r = begin(&s,700,700);
        td_draw(r,&k,&p);
        save(r,s,id,names[i][look]);
    }
}
int main(void) {
    if (TTF_Init()) return 1;
#define DRAW(id) draw(#id, &td_model_##id);
    ZY_HANDHELDS(DRAW)
    TTF_Quit();
    return 0;
}
"""


# Native projection and hit IDs, with an in-memory output adapter. This
# bundles every profile into one module. The viewer loads it on demand.
DRAWING = r"""
#include <emscripten.h>
#include "tourdevice.c"
#include "device/handhelds.h"

static int look;
int theme_index(void) { return look; }
const ds_theme *theme(void) { return &DS_THEME[look]; }

#define REF(id) &td_model_##id,
static const td_model *models[] = { ZY_HANDHELDS(REF) };
#undef REF

/* tourdevice.c emits untextured SDL triangles in paint order. In the
 * browser, consume the batches in memory so drawings work without WebGL.
 * Use half-open spans and pixel centers to share edges across triangles.
 * Rings use the same ink at both edges, with a change of opacity. */
enum { SIDE = 1024 };
static SDL_Color pixels[SIDE*SIDE];
static int width, height;

int SDL_SetRenderDrawBlendMode(SDL_Renderer *r, SDL_BlendMode mode) {
    return mode == SDL_BLENDMODE_BLEND ? 0 : -1;
}

static void blend(SDL_Color *out, SDL_Color c, int alpha) {
    if (alpha <= 0) return;
    if (alpha >= 255 || !out->a) {
        *out = c;
        out->a = alpha;
        return;
    }
    int behind = (out->a * (255-alpha) + 127) / 255, sum = alpha + behind;
    out->r = (c.r*alpha + out->r*behind) / sum;
    out->g = (c.g*alpha + out->g*behind) / sum;
    out->b = (c.b*alpha + out->b*behind) / sum;
    out->a = sum;
}

static void triangle(const SDL_Vertex *a, const SDL_Vertex *b, const SDL_Vertex *c) {
    if (a->position.y > b->position.y) { const SDL_Vertex *t=a; a=b; b=t; }
    if (b->position.y > c->position.y) { const SDL_Vertex *t=b; b=c; c=t; }
    if (a->position.y > b->position.y) { const SDL_Vertex *t=a; a=b; b=t; }
    int y0 = fmaxf(0,ceilf(a->position.y-.5f)), y1 = fminf(height,ceilf(c->position.y-.5f));
    for (int y=y0; y<y1; y++) {
        const SDL_Vertex *u = y+.5f < b->position.y ? a : b, *v = u==a ? b : c;
        const float p = (y+.5f-a->position.y)/(c->position.y-a->position.y);
        const float q = (y+.5f-u->position.y)/(v->position.y-u->position.y);
        float left = a->position.x+p*(c->position.x-a->position.x);
        float right = u->position.x+q*(v->position.x-u->position.x);
        int x0 = fmaxf(0,ceilf(fminf(left,right)-.5f)), x1 = fminf(width,ceilf(fmaxf(left,right)-.5f));
        if (x0>=x1) continue;
        SDL_Color *dest=pixels+y*width;
        if (a->color.a==255 && b->color.a==255 && c->color.a==255) {
            for (int x=x0;x<x1;x++) dest[x]=a->color;
        } else {
            float start = a->color.a + p*(c->color.a-a->color.a);
            float end = u->color.a + q*(v->color.a-u->color.a);
            float delta = (end-start)/(right-left);
            for (int x=x0;x<x1;x++) blend(dest+x,a->color,(int)(start+(x+.5f-left)*delta+.5f));
        }
    }
}

int SDL_RenderGeometry(SDL_Renderer *r, SDL_Texture *tex, const SDL_Vertex *v,
                       int n, const int *idx, int count) {
    for (int i=0; i<count; i+=3) triangle(v+idx[i],v+idx[i+1],v+idx[i+2]);
    return 0;
}

EMSCRIPTEN_KEEPALIVE SDL_Color *drawing(int model, int w, int h, float yaw, float pitch,
                                        int dark, int key, float zoom, int ids) {
    if ((unsigned)model>=sizeof(models)/sizeof(*models) || w<1 || w>SIDE || h<1 || h>SIDE) return NULL;
    const td_model *m=models[model];
    width=w; height=h;
    look=dark ? DS_DARK : DS_LIGHT;
    memset(pixels,0,w*h*sizeof(*pixels));
    td_pose p={.model=m,.cx=w*.5f,.cy=h*.5f,.op=1};
    p.scale = .78f * zoom * fminf(w/m->body_w,h/m->body_h);
    p.deg = clampf(yaw,m->left.deg,fmaxf(m->right.deg,m->back.deg));
    p.pitch = clampf(pitch,0,fmaxf(m->top.pitch,m->back.pitch));
    if (key>=0 && key<TD_KEYS) p.on[key]=1;
    view v;
    td_ids(ids);
    view_of(&v,&p);
    draw_view(NULL,&v);
    return pixels;
}

EMSCRIPTEN_KEEPALIVE int pick(int x, int y) {
    if (x<0 || y<0 || x>=width || y>=height) return -1;
    const SDL_Color c = pixels[y*width+x];
    if (c.a==0) return -1;
    unsigned color=(c.r<<16)|(c.g<<8)|c.b;
    for (int i=0;i<TD_ID_REST;i++) if (td_id_color(i)==color) return i<TD_KEYS ? i : TD_MENU;
    return -1;
}
"""


def drawing_module(root, folder):
    # ui.h declares the launcher color blend. Link its small definition only,
    # keeping unrelated text, font and window machinery out of the web app.
    ui = (root / "src/ui.c").read_text()
    start = ui.index("unsigned ui_mix(unsigned a, unsigned b, float t)\n{")
    blend = ui[start:ui.index("\n}", start) + 2]
    output = folder / "drawing.js"
    flags = subprocess.check_output(["sdl2-config", "--cflags"], text=True)
    with tempfile.TemporaryDirectory() as temp:
        bridge = Path(temp) / "drawing.c"
        bridge.write_text(DRAWING + blend + "\n")
        subprocess.run(["emcc", "-std=gnu11", "-O3", "-Isrc", *shlex.split(flags), bridge,
                        *sorted((root / "src/device").glob("*_model.c")),
                        "-sSINGLE_FILE", "-sMODULARIZE", "-sEXPORT_NAME=DrawingModule",
                        "-sENVIRONMENT=web", "-sEXPORTED_RUNTIME_METHODS=HEAPU8",
                        "-o", output], check=True, cwd=root)
    with output.open("a") as code:
        code.write("\ndocument.currentScript.parts = DrawingModule;\n")


def native_art(root, folder):
    """The launcher draws the available views. It omits missing key bindings."""
    flags = subprocess.check_output(["pkg-config", "--cflags", "--libs", "sdl2", "SDL2_ttf"], text=True)
    linker = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    sources = sorted((root / "src/device").glob("*_model.c"))
    data = {}
    with tempfile.TemporaryDirectory() as temp:
        exe = Path(temp) / "handhelds"
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-O1",
                        "-ffunction-sections", "-fdata-sections", "-Isrc", "-o", exe,
                        *sources, "src/device/deskface.c", "src/tourdevice.c", "src/ui.c",
                        "-x", "c", "-", "-lm", *shlex.split(flags), linker],
                       input=DRAW, cwd=root, text=True, check=True)
        with subprocess.Popen([exe], cwd=root, stdout=subprocess.PIPE) as proc:
            for line in iter(proc.stdout.readline, b""):
                key, role, *values = line.decode().strip().split()
                if role == "size":
                    data[key] = dict(size=list(map(float, values[:2])), name=" ".join(values[2:]), drawings={})
                    continue
                device = data[key]
                if role == "angles":
                    front, left, right, pitch = map(float, values)
                    device["drawing"] = dict(index=len(data)-1, front=front, left=left,
                                             right=right, pitch=pitch, controls=[])
                    continue
                if role == "control":
                    code, yaw, pitch, *name = values
                    device["drawing"]["controls"].append(dict(code=int(code), label=" ".join(name),
                                                              yaw=float(yaw), pitch=float(pitch)))
                    continue
                if role == "display":
                    device["display"] = list(map(float, values))
                    continue
                w, h = map(int, values)
                img = Image.frombytes("RGBA", (w, h), proc.stdout.read(w * h * 4))
                bounds = img.getbbox()
                if not bounds:
                    raise ValueError(f"No drawing for {key} {role}")
                if role != "desk":
                    img = img.crop(bounds)
                dest = folder / f"{key}-{role}.png"
                img.save(dest, compress_level=2)
                device["drawings"][role] = "handhelds/" + dest.name
            if proc.wait():
                raise RuntimeError("The handheld renderer failed")
    return data


# Use the site's GLB loader, lighting, camera, materials and display image.
# The docs own the turn, zoom, screen and lifetime of each individual viewer.
STUDIO = """
    visible = true;
    fit();
    showShot();
    return {
        fit, screen:showShot,
        pose(yaw,pitch,zoom) {
            device.rotation.set(pitch,yaw,0,"YXZ");
            camera.zoom=zoom;
            camera.updateProjectionMatrix();
            draw();
        },
        dispose() {
            current.model.traverse(obj => {
                if (obj.isMesh) {
                    obj.geometry.dispose();
                    for (const m of [obj.material].flat()) m.dispose();
                }
            });
            current.texture.dispose();
            disposeStudio();
            renderer.forceContextLoss();
        }
    };
}
"""


def engine(root, folder):
    """Load the exact vendored modules offline, without npm or external URLs."""
    vendor = root / "installer/ui/vendor/three"
    shutil.copyfile(vendor / "LICENSE", folder / "THREE-LICENSE.txt")
    modules = {}
    for name, path in [
        ("./three.core.js", "build/three.core.js"),
        ("three", "build/three.module.js"),
        ("../utils/BufferGeometryUtils.js", "examples/jsm/utils/BufferGeometryUtils.js"),
        ("../utils/SkeletonUtils.js", "examples/jsm/utils/SkeletonUtils.js"),
        ("three/addons/loaders/GLTFLoader.js", "examples/jsm/loaders/GLTFLoader.js"),
        ("three/addons/environments/RoomEnvironment.js", "examples/jsm/environments/RoomEnvironment.js"),
    ]:
        modules[name] = (vendor / path).read_text()
    studio = (root / "site/pixel2.js").read_text()
    load = "new GLTFLoader().loadAsync(new URL(glb, import.meta.url).href)"
    if load not in studio or "let drag = null" not in studio:
        raise ValueError("Review the design viewer adapter for site/pixel2.js")
    modules["studio"] = studio[:studio.index("let drag = null")].replace(
        load, 'new GLTFLoader().parseAsync(glb, "")') + STUDIO
    (folder / "engine.js").write_text("document.currentScript.parts = " + json.dumps(modules) + ";\n")


def payload(src, out):
    # file:// forbids fetch of a local GLB and WebGL textures from local
    # pictures. A classic script delivers only the requested file as bytes.
    encoded = b64encode(src.read_bytes())
    (out / (src.name + ".js")).write_bytes(b'document.currentScript.parts="' + encoded + b'";\n')


def captures(root, out, devices, language="en"):
    """Use the component examples on Pixel 2. Draw other profiles with their own layout and keys."""
    launcher = root / "build-native/zyperos"
    shots = runpy.run_path(str(root / "tools/readme-shots.py"))
    flags = {"systems": shots["SHOTS"]["systems"][2], "menu": shots["SHOTS"]["menu"][2],
             "quick": ["--quick", "0", "net=Home", "headset=Headphones"],
             "step": ["--tour", "menu", "2000"],
             "controls-tab": shots["SHOTS"]["controls-tab"][2]}
    with tempfile.TemporaryDirectory(prefix="handheld-screens-") as tmp:
        def render(key):
            dest = out / "handhelds" / key
            dest.mkdir(exist_ok=True, parents=True)
            card = Path(tmp) / key
            shots["systems_card"](card)
            paths = []
            for name, args in flags.items():
                for theme in ("light", "dark"):
                    file = f"{name}-{theme}.png"
                    target = out / "screens" / file
                    if key != "pixel2" or not target.is_file():
                        target = dest / file
                        (card / "ZyperOS/.last").write_text("PS1\n" + shots["FOCUS"] + ".chd\n")
                        command = [launcher, "--shot", target, "--theme", theme, "--device", key, "--lang", language,
                                   "--screen", "systems", "--phase", "3200"]
                        if name not in ("step", "controls-tab"):
                            command.extend(["--status", "10:08 24h wifi=3 bt batt=82 date=2026-03-04"])
                        command.extend(args)
                        result = subprocess.run(command, cwd=root, env=shots["env_for"](card),
                                                text=True, capture_output=True)
                        if result.returncode:
                            raise RuntimeError(f"{key}/{file}: {result.stdout}{result.stderr}")
                    paths.append(target)
            if key == "pixel2":
                paths.extend(path for path in sorted((out / "screens").glob("*.png"))
                             if path not in paths and path.stem.endswith(("-light", "-dark")))
            if language == "en":
                # Only the standalone English edition needs file:// payloads.
                for path in paths:
                    payload(path, dest)
            return [p.relative_to(out).as_posix() for p in paths]

        # Each profile has a separate scratch card. Keep the two themes in
        # sequence on that card and overlap independent profiles only.
        with ThreadPoolExecutor(max_workers=4 if language == "en" else 1) as pool:
            for device, paths in zip(devices.values(), pool.map(render, devices)):
                device["shots"] = paths


def build(root, out):
    """Generate lazy assets and return metadata for library.devices."""
    root, out = root.resolve(), out.resolve()
    folder = out / "handhelds"
    folder.mkdir(exist_ok=True, parents=True)
    models = root / "design/handhelds/models"
    site = {x["id"]: x for x in json.loads((root / "site/devices.json").read_text())["devices"]}
    devices = native_art(root, folder)
    glyphs.build(root, out, devices)
    for key, device in devices.items():
        profile = (root / f"src/device/{key}_profile.c").read_text()
        if not re.search(rf"\.model\s*=\s*&td_model_{key}\b", profile):
            raise ValueError(f"Check the tutorial and controls model for {key}")
        w, h, turn = [int(re.search(rf"\.{field}\s*=\s*(\d+)", profile)[1])
                      for field in ("panel_w", "panel_h", "turn")]
        device["panel"] = [h, w] if turn in (90, 270) else [w, h]
    captures(root, out, devices)
    for key, device in devices.items():
        if not device["drawing"]["controls"] or not {"front-light","front-dark"} <= device["drawings"].keys():
            raise ValueError(f"Missing drawing or controls for {key}")
    if set(devices) != {p.stem for p in models.glob("*.glb")}:
        raise ValueError("Check the device list against design/handhelds/models")
    engine(root, folder)
    drawing_module(root, folder)
    for key, device in devices.items():
        glb = models / (key + ".glb")
        payload(glb, folder)
        profile = site.get(key, {})
        packed = root / "design/handhelds/packed" / glb.name
        device.update(id=key, studio=profile.get("model", {}).get("studio", {}),
                      model=glb.relative_to(root).as_posix(), bytes=glb.stat().st_size,
                      packed=packed.stat().st_size if packed.exists() else 0)
        for label, suffix in (("thumb", "-thumb.png"), ("poster", "-poster.webp"), ("music", "-music.png")):
            src = models / (key + suffix)
            copies = out / "assets/design/handhelds/models" / src.name
            dest = copies if copies.exists() else folder / src.name
            if dest != copies:
                shutil.copyfile(src, dest)
            device[label] = dest.relative_to(out).as_posix()
    return list(devices.values())
