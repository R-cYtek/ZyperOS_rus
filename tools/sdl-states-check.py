#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""SDL2's part of a port's save states does nothing in a program nobody saves.

    python3 tools/sdl-states-check.py

plastron's package/sdl2-states/0008 has SDL let go of the display, GL
and the pads when the helper outside a port (tools/portstate.c) asks, and take
them back. SDL is in every port, in the launcher and in Diatom, and only a
port with save states is started by that helper. From the patch alone, no SDL
source and no build of it:
  - no board's patches of the system's SDL2, which the launcher, Diatom and
    every other port load, have any of it, and launch.sh names the second
    SDL2's folder once, in the lines of a port with save states;
  - each hunk holds as many lines as its header says;
  - SDL's own files keep every line but one, a context's cast, written with
    and without a helper; what is added to them is includes, one call at the
    video's start and blocks behind `zy_state_on` or `zy_state_r >= 0`; what
    KMSDRM's two files get is new functions that only the new files call;
  - the new files are compiled only with KMSDRM and EGL, and without them
    every name SDL's files use is an empty macro;
  - ZY_StateInit, cut out and run: with no ZY_STATE_FDS, an empty one, one
    that is no pair, or one whose pipes are closed, both flags stay off and no
    part is registered; with two open pipes they are on, once. With the helper
    gone (`zy_state_r` -1 again) `zy_state_on` stays, as the port may hold a
    context that was made anew;
  - numbers in ZY_STATE_FDS that are files of the program's, or a pipe's other
    end, are not taken for the helper's pipes;
  - what a program holds as its GL context: two made at one address of the
    driver's are two, one deleted that was never made changes nothing, and the
    one behind it can be another after a take back;
  - the panel's own turning, which an event thread runs, stands behind the lock
    that is held from let go to take back;
  - SDL_zyglstate.c, taken out and built over a stand-in for a GLES driver
    (tools/sdl-states-gl.c): a save that is refused leaves the program's GL
    state as it was; every name is found, above a large hole of freed ones too,
    and one that was given and never used; every kind of uniform goes back;
    a texture of each format comes back, plain, fixed, cube and compressed, or
    is refused at the save, where the port can still go on; what a load would
    refuse, whatever it is, is refused at the save, which tries it in a second
    context;
  - the check of the blocks is tried on a patch with one call outside one,
    and has to find it.
"""
import os
import re
import subprocess
import sys
import tempfile

import scratch

scratch.programs()             # those it starts end with it

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PATCH = os.path.join(ROOT, "plastron", "buildroot", "package", "sdl2-states",
                     "0008-video-let-go-of-the-display-for-a-save-state.patch")
FOLDER = "/usr/lib/zyperos/states"
OWN = ("src/events/SDL_events.c", "src/video/SDL_egl.c", "src/video/SDL_video.c")
KMS = ("src/video/kmsdrm/SDL_kmsdrmrotate.c", "src/video/kmsdrm/SDL_kmsdrmvideo.c")
NEW = ("src/video/SDL_zyglstate.c", "src/video/SDL_zystate.c")
HEAD = "src/video/SDL_zystate.h"
WITH = "#if SDL_VIDEO_DRIVER_KMSDRM && SDL_VIDEO_OPENGL_EGL"
CAST = "    EGLContext egl_context = (EGLContext)context;"
CAST_NEW = "    EGLContext egl_context = (EGLContext)(zy_state_on ? ZY_StateReal(context) : context);"

HARNESS = r"""
#include <fcntl.h>
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
typedef struct { const char *name; int order; void *ctx; void *can, *let_go, *take_back; } ZY_StatePart;
int zy_state_on = 0, zy_state_r = -1;
static int wfd = -1, inited, nparts;
static int ZY_StateAdd(const ZY_StatePart *p) { (void)p; nparts++; return 0; }
#define gl_can NULL
#define gl_letgo NULL
#define gl_back NULL
#define kms_can NULL
#define kms_letgo NULL
#define kms_back NULL
#define in_can NULL
#define in_letgo NULL
#define in_back NULL
%s
int main(int argc, char **argv)
{
    int a[2], b[2]; char l[32];
    if (argc > 1) setenv("ZY_STATE_FDS", argv[1], 1); else unsetenv("ZY_STATE_FDS");
    if (argc > 2) {
        if (pipe(a) || pipe(b)) return 9;
        if (*argv[1] == 'f') a[0] = open("/dev/null", O_RDONLY), b[1] = open("/dev/null", O_WRONLY);
        if (*argv[1] == 'e') a[0] = b[1], b[1] = b[0];
        snprintf(l, sizeof l, "%%d,%%d", a[0], b[1]);
        setenv("ZY_STATE_FDS", l, 1);
    }
    ZY_StateInit();
    ZY_StateInit();
    printf("%%d %%d %%d %%d\n", zy_state_on, zy_state_r >= 0, wfd >= 0, nparts);
    return 0;
}
"""

CONTEXTS = r"""
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
%s
static ZyContext *asked_ctx;
int main(void)
{
    int one, two, three; void *a, *b;
    ZY_StateGone(&one);
    if (the_ctx()) return puts("one is counted that was never made"), 1;
    a = ZY_StateMade(&one);
    if (the_ctx() != a || ZY_StateReal(a) != &one) return puts("the one context is not found"), 1;
    ZY_StateGone(&three);
    if (the_ctx() != a) return puts("one deleted that was never made counts"), 1;
    asked_ctx = the_ctx(); asked_ctx->real = &two;     /* let go and taken back */
    if (ZY_StateReal(a) != &two) return puts("the program's context is not the new one"), 1;
    b = ZY_StateMade(&one);                            /* the driver gives the first address again */
    if (b == a || ZY_StateReal(b) != &one || ZY_StateReal(a) != &two || the_ctx()) return puts("a second context is taken for the first"), 1;
    ZY_StateGone(b);
    if (the_ctx() != a) return puts("the first is lost with the second"), 1;
    return 0;
}
"""

# Names whose number counts, as the code adds to them; the rest get one each
NUMBERS = {"GL_NO_ERROR": 0, "GL_FRAMEBUFFER_COMPLETE": 2}
AFTER = {"GL_DEPTH_ATTACHMENT": ("GL_COLOR_ATTACHMENT0", 4), "GL_STENCIL_ATTACHMENT": ("GL_COLOR_ATTACHMENT0", 5),
         "GL_TEXTURE1": ("GL_TEXTURE0", 1), "GL_GREEN": ("GL_RED", 1), "GL_BLUE": ("GL_RED", 2)}
AFTER.update({"GL_COLOR_ATTACHMENT%d" % i: ("GL_COLOR_ATTACHMENT0", i) for i in (1, 2, 3)})
TYPES = """#include <stddef.h>
#include <stdint.h>
typedef unsigned GLenum, GLuint, GLbitfield; typedef int GLint, GLsizei; typedef unsigned char GLboolean, GLubyte;
typedef float GLfloat; typedef char GLchar; typedef int64_t GLint64; typedef ptrdiff_t GLintptr, GLsizeiptr;
"""

failures = []


def fail(msg):
    failures.append(msg)
    print("  FAIL: " + msg)


def files(patch):
    """{path: [(sign, line), ...]}, each hunk's counts held to its header"""
    out, path, lines, i = {}, None, patch.split("\n"), 0
    while i < len(lines):
        if lines[i].startswith("+++ b/"):
            path = lines[i][6:].split("\t")[0]
            out[path] = []
        m = re.match(r"@@ -\d+(?:,(\d+))? \+\d+(?:,(\d+))? @@", lines[i])
        i += 1
        if not m:
            continue
        old, new = (int(n) if n else 1 for n in m.groups())
        while old > 0 or new > 0:
            line = lines[i] if i < len(lines) else "?"
            if line[:1] not in (" ", "+", "-"):
                fail("%s: a hunk shorter than its header says; the patch would not apply" % path)
                break
            old -= line[0] != "+"
            new -= line[0] != "-"
            out[path].append((line[0], line[1:]))
            i += 1
        out[path].append((" ", ""))
    return out


def loose(lines):
    """What SDL's own file does in a program with no helper: added lines that are not behind a flag"""
    out, depth = [], 0
    for sign, line in lines:
        if sign == "-":
            if line != CAST:
                out.append("takes out: " + line.strip())
            continue
        if sign != "+" or not line.strip():
            continue
        if depth:
            depth += line.count("{") - line.count("}")
        elif re.match(r"\s*if \(zy_state_(on|r >= 0)\) \{$", line):
            depth = 1
        elif not (re.match(r'#include "(\.\./video/)?SDL_zystate\.h"$', line)
                  or line in (CAST_NEW, "    ZY_StateInit();")):
            out.append(line.strip())
    if depth:
        out.append("a block that does not end")
    return out


def added(got, path):
    return "\n".join(line for s, line in got[path] if s == "+") + "\n"


def build(d, exe, src, *more):
    cc = subprocess.run(["cc", "-std=gnu11", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unknown-pragmas",
                         "-Wno-sign-compare", "-Wno-unused-parameter", "-Wno-unused-label",
                         "-Wno-misleading-indentation", "-Wno-format-truncation", "-o", exe, src] + list(more), capture_output=True, text=True, cwd=d)
    return cc.stderr if cc.returncode else ""


def contexts(got, d):
    text = added(got, "src/video/SDL_zystate.c")
    a, b = text.find("typedef struct ZyContext"), text.find("bool ZY_StateDisplayTry(void)")
    if a < 0 or b < a:
        return fail("no list of contexts in SDL_zystate.c")
    part = re.sub(r"static (int ctx_major|pthread_mutex_t dlock|ZyContext \*asked_ctx).*\n", "", text[a:b])
    part = re.sub(r"^int ZY_StateAdd.*?^\}\n", "", part, flags=re.M | re.S)
    src, exe = os.path.join(d, "c.c"), os.path.join(d, "c")
    with open(src, "w") as f:
        f.write(CONTEXTS % part)
    bad = build(d, exe, src, "-lpthread")
    if bad:
        return fail("the contexts do not build: " + bad)
    said = subprocess.run([exe], capture_output=True, text=True)
    if said.returncode:
        return fail("a program's contexts: " + (said.stdout.strip() or "crashed"))
    print("  ok: a program's contexts are told apart, whatever addresses the driver gives")


def turning(got):
    """KMSDRM_RotatorPump is behind the lock, and the lock is around the time the display is away"""
    rot = added(got, KMS[0])
    if not re.search(r"if \(zy_state_on\) \{\s*if \(!ZY_StateDisplayTry\(\)\) \{\s*return;.*"
                     r"if \(zy_state_on\) \{\s*ZY_StateDisplayDone\(\);", rot, re.S):
        return fail("an event thread can turn a picture while the display is let go")
    text = added(got, "src/video/SDL_zystate.c")
    go = re.search(r"^static bool kms_letgo.*?^\}", text, re.M | re.S)
    back = re.search(r"^static bool kms_back.*?^\}", text, re.M | re.S)
    if not (go and back and "lock(&dlock)" in go.group(0).split("ZY_KmsLetGo")[0]
            and "unlock(&dlock)" in back.group(0).split("GL_MakeCurrent")[-1]):
        return fail("the display's lock is not held from let go to take back")
    print("  ok: no picture is turned while the display is let go")


def objects(got, d):
    """The save and the load of a context's objects, over the stand-in"""
    with open(os.path.join(ROOT, "tools", "sdl-states-gl.c")) as f:
        stand = f.read()
    code = added(got, "src/video/SDL_zyglstate.c") + added(got, "src/video/SDL_zygl.h")
    names = {n for n in re.findall(r"\bGL_[A-Z]\w*", stand + code)} - {"GL_LAST_"}
    names = sorted(names, key=lambda n: (n in AFTER, n))
    number, at = dict(NUMBERS), 64
    lines = [TYPES]
    for name in names:
        if name in AFTER:
            number[name] = number[AFTER[name][0]] + AFTER[name][1]
        elif name not in number:
            number[name], at = at, at + 40
        lines.append("#define %s %d" % (name, number[name]))
    lines.append("#define GL_LAST_ %d" % at)
    protos = re.findall(r"^GL (.*?\)) \{", stand, re.M)
    m = re.search(r"GLNAMES (.*) \*/", stand)
    for kind in m.group(1).split():
        protos += ["void glGen%s(GLsizei n, GLuint *o)" % kind, "void glDelete%s(GLsizei n, const GLuint *o)" % kind]
    lines += [p + ";" for p in protos]
    top = os.path.join(d, "gl")
    for sub in ("video", "GLES3", "GLES2"):
        os.makedirs(os.path.join(top, sub))
    for path, text in (("GLES3/gl31.h", "#pragma once\n" + "\n".join(lines) + "\n"), ("GLES2/gl2ext.h", ""),
                       ("SDL_internal.h", "#define SDL_VIDEO_DRIVER_KMSDRM 1\n#define SDL_VIDEO_OPENGL_EGL 1\n"),
                       ("video/SDL_video.h", "#define SDL_arraysize(a) (sizeof(a) / sizeof *(a))\n"
                                             "void *SDL_GL_GetProcAddress(const char *n);\n"),
                       ("video/SDL_zyglstate.c", added(got, "src/video/SDL_zyglstate.c")),
                       ("video/SDL_zyglstate.h", added(got, "src/video/SDL_zyglstate.h")),
                       ("video/SDL_zygl.h", added(got, "src/video/SDL_zygl.h")), ("video/stand.c", stand)):
        with open(os.path.join(top, path), "w") as f:
            f.write(text)
    exe = os.path.join(top, "t")
    bad = build(top, exe, "video/stand.c", "-I.", "-Ivideo", *(["-rdynamic", "-ldl"] if sys.platform == "linux" else []))
    if bad:
        return fail("the GL state does not build over the stand-in: " + bad[:3000])
    said = subprocess.run([exe], capture_output=True, text=True)
    print(said.stdout + said.stderr, end="")
    if said.returncode:
        failures.append("GL state")
        if "FAIL" not in said.stdout:
            print("  FAIL: the stand-in ended with %d" % said.returncode)


def alone():
    """No program but a port with save states is given that SDL2."""
    board = os.path.join(ROOT, "plastron", "buildroot", "board")
    for at, _, names in os.walk(board):
        for name in names if os.path.basename(at) == "sdl2" else ():
            with open(os.path.join(at, name), encoding="utf-8", errors="replace") as f:
                if re.search("zy_state|ZY_State", f.read()):
                    fail("the system's SDL2 gets the states: " + os.path.relpath(os.path.join(at, name), ROOT))
    with open(os.path.join(ROOT, "sd", "zyperos", "launch.sh"), encoding="utf-8") as f:
        text = f.read()
    m = re.search(r'^\t\t  if \[ -n "\$PORT_STATES" \]; then\n(.*?)^\t\t  fi', text, re.M | re.S)
    line = "export LD_LIBRARY_PATH=%s${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}\n" % FOLDER
    if not m or line not in m.group(1) or m.group(1).index(line) > m.group(1).index("exec setsid"):
        fail("launch.sh gives a port with save states no %s" % FOLDER)
    if text.count(FOLDER) != 1:
        fail("launch.sh names %s %d times, not once" % (FOLDER, text.count(FOLDER)))
    with open(os.path.join(os.path.dirname(PATCH), "sdl2-states.mk"), encoding="utf-8") as f:
        if "$(TARGET_DIR)%s/libSDL2-2.0.so.0\n" % FOLDER not in f.read():
            fail("sdl2-states does not install in " + FOLDER)
    if not failures:
        print("  ok: the SDL2 with the states is in %s, for a port with save states alone" % FOLDER)


def main():
    print("check-sdl-states: a port's save states in SDL2, for a program nobody saves")
    with open(PATCH) as f:
        got = files(f.read())
    for path in OWN + KMS + NEW + (HEAD,):
        if path not in got:
            fail("the patch does not change " + path)
    alone()
    if failures:
        return 1
    for path in OWN:
        bad = loose(got[path])
        for line in bad:
            fail("%s, without a helper: %s" % (path, line))
        if not bad:
            print("  ok: %s is as SDL has it without a helper" % path[4:])
    if not loose(got[OWN[0]] + [("+", "    ZY_StatePump();")]):
        fail("a call behind no flag is not found")
    if sum(line == "    ZY_StateInit();" for p in OWN for _, line in got[p]) != 1:
        fail("ZY_StateInit is not called once")
    for path in KMS:
        if any(s == "-" for s, _ in got[path]):
            fail("%s loses a line" % path)
        text = "\n".join(line for s, line in got[path] if s == "+")
        for name in re.findall(r"^\w[^\n;(]*?\*?(\w+)\([^;]*?\)\n\{", text, re.M):
            if not re.match(r"ZY_(Kms|Rotator)", name):
                fail("%s gets a function that is not the states': %s" % (path, name))
    for path in NEW:
        code = [line for s, line in got[path] if s == "+"]
        if code[:2] != ['#include "../SDL_internal.h"', WITH] or not code[-1].startswith("#endif"):
            fail("%s is compiled without KMSDRM too" % path)
    head = "\n".join(line for s, line in got[HEAD] if s == "+")
    if WITH not in head or "#else" not in head:
        fail("SDL_zystate.h has nothing for an SDL without KMSDRM")
    else:
        used = {n for p in OWN for s, line in got[p] if s == "+" for n in re.findall(r"\b(?:ZY_\w+|zy_\w+)", line)}
        for name in sorted(used):
            if not re.search(r"^#define %s\b" % name, head.split("#else")[1], re.M):
                fail("an SDL without KMSDRM has no %s" % name)
    turning(got)
    m = re.search(r"^static bool pipe_end\(int fd, int mode\)\n\{.*?^\}\nvoid ZY_StateInit\(void\)\n\{.*?^\}\n",
                  "\n".join(line for s, line in got["src/video/SDL_zystate.c"] if s == "+"), re.M | re.S)
    if not m:
        fail("no ZY_StateInit in SDL_zystate.c")
        return 1
    with tempfile.TemporaryDirectory() as d:
        src, exe = os.path.join(d, "t.c"), os.path.join(d, "t")
        with open(src, "w") as f:
            f.write(HARNESS % m.group(0))
        cc = subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-o", exe, src],
                            capture_output=True, text=True)
        if cc.returncode:
            fail("ZY_StateInit does not build: " + cc.stderr)
        else:
            for what, args, want in (("no ZY_STATE_FDS", [], "0 0 0 0"), ("an empty one", [""], "0 0 0 0"),
                                     ("no pair", ["7"], "0 0 0 0"), ("closed pipes", ["207,208"], "0 0 0 0"),
                                     ("the program's own files", ["f", "y"], "0 0 0 0"),
                                     ("the pipes' other ends", ["e", "y"], "0 0 0 0"),
                                     ("a helper's pipes", ["x", "y"], "1 1 1 3")):
                said = subprocess.run([exe] + args, capture_output=True, text=True).stdout.strip()
                if said != want:
                    fail("%s: on, asks, answers, parts are %s, not %s" % (what, said, want))
                else:
                    print("  ok: %s: %s" % (what, "off, nothing registered" if want[0] == "0" else "on, once"))
        contexts(got, d)
        objects(got, d)
    if failures:
        print("check-sdl-states: %d failed" % len(failures))
        return 1
    print("check-sdl-states: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
