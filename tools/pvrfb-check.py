#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The Brick's and the Smart Pro's SDL2 video driver, pvrfb, answers
SDL_GetWindowWMInfo, and both handhelds get it.

    python3 tools/pvrfb-check.py

pvrfb is SDL2 code of our own: plastron's
board/brick/patches/sdl2/0001-pvrfb-video-driver.patch adds it whole, as
src/video/pvrfb/SDL_pvrfbvideo.c. A driver that leaves GetWindowWMInfo empty
makes SDL_GetWindowWMInfo fail (SDL_Unsupported) for every window. A program
that asks it before it makes its GL context, as Mina the Hollower's engine
does through its PortMaster port, takes that as no display and draws
nothing: on the Brick on 1.1.1 the port's log said "SDL_GetWindowWMInfo
failed", then "no render context" for every frame, over a black screen.

So, from the patch alone, no SDL source and no build:
  - the new file's hunk holds as many lines as its header says (a patch
    whose count is off does not apply);
  - PVRFB_Create sets device->GetWindowWMInfo to a function of the file;
  - that function, cut out and built against this computer's SDL 2 headers
    by tools/pvrfb-check.c, answers as SDL's drivers without a window system
    do: yes for SDL 2 programs, the subsystem SDL_SYSWM_UNKNOWN, nothing
    written into info->info; no, with an error, for a newer major version.
    Skipped where there is no SDL 2 to build against (the rest still runs);
  - every Buildroot defconfig with the GE8300's libraries
    (BR2_PACKAGE_PVR_GE8300, which turns on --enable-video-pvrfb in
    external.mk) takes board/brick/patches in BR2_GLOBAL_PATCH_DIR, so
    every handheld with pvrfb has this driver: the Brick and the Smart Pro.
"""
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BR = os.path.join(ROOT, "plastron", "buildroot")
PATCH = os.path.join(BR, "board", "brick", "patches", "sdl2", "0001-pvrfb-video-driver.patch")
SOURCE = "src/video/pvrfb/SDL_pvrfbvideo.c"
HARNESS = os.path.join(ROOT, "tools", "pvrfb-check.c")

failures = []


def fail(msg):
    failures.append(msg)
    print("  FAIL: " + msg)


def new_file(patch, path):
    """The whole of a file the patch adds: its one hunk's lines, unprefixed"""
    lines = patch.split("\n")
    for i, line in enumerate(lines):
        if line.startswith("+++ b/" + path):
            break
    else:
        fail("the patch adds no " + path)
        return None
    m = re.match(r"@@ -0,0 \+1,(\d+) @@", lines[i + 1])
    if not m:
        fail(path + " is not a new file in the patch")
        return None
    want = int(m.group(1))
    body = []
    for line in lines[i + 2:]:
        if not line.startswith("+"):
            break
        body.append(line[1:])
    if len(body) != want:
        fail("%s: the hunk says %d lines and holds %d; the patch would not apply"
             % (path, want, len(body)))
    return "\n".join(body) + "\n"


def wminfo(src):
    """The function PVRFB_Create gives SDL for GetWindowWMInfo, with its
    name, or (None, None)"""
    create = re.search(r"^static SDL_VideoDevice \*PVRFB_Create\(void\)\n\{\n(.*?)^\}",
                       src, re.M | re.S)
    if not create:
        fail("no PVRFB_Create in " + SOURCE)
        return None, None
    m = re.search(r"device->GetWindowWMInfo\s*=\s*(\w+)\s*;", create.group(1))
    if not m:
        fail("PVRFB_Create leaves GetWindowWMInfo empty: SDL_GetWindowWMInfo fails for "
             "every window on the Brick and the Smart Pro (SDL_Unsupported), and a program "
             "that asks it before its GL context (Mina the Hollower's engine) draws nothing")
        return None, None
    name = m.group(1)
    fn = re.search(r"^static SDL_bool %s\(_THIS,[^)]*\)\n\{\n.*?^\}\n" % re.escape(name),
                   src, re.M | re.S)
    if not fn:
        fail("GetWindowWMInfo is %s, which is no function of %s" % (name, SOURCE))
        return None, None
    return name, fn.group(0)


def sdl2_flags():
    """This computer's SDL 2 compile and link flags, or None"""
    for cmd in (["sdl2-config", "--cflags", "--libs"],
                ["pkg-config", "--cflags", "--libs", "sdl2"]):
        if shutil.which(cmd[0]):
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode == 0:
                return shlex.split(r.stdout)
    return None


def run_harness(name, fn):
    flags = sdl2_flags()
    if flags is None:
        print("  skip: no SDL 2 here (sdl2-config or pkg-config sdl2): the answer itself "
              "is not run")
        return
    cc = os.environ.get("CC", "cc")
    with tempfile.TemporaryDirectory() as tmp:
        with open(os.path.join(tmp, "pvrfb-wminfo.inc"), "w") as f:
            f.write("/* cut out of %s */\n#define PVRFB_WMINFO %s\n%s"
                    % (os.path.relpath(PATCH, ROOT), name, fn))
        exe = os.path.join(tmp, "pvrfb-check")
        # The driver's own parameters (_this, window) go unused, as in SDL's
        # other drivers of the kind; SDL is not built with -Wextra
        r = subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter",
                            "-Werror", "-O1", "-I" + tmp, "-o", exe, HARNESS] + flags,
                           capture_output=True, text=True)
        if r.returncode:
            fail("the driver's GetWindowWMInfo does not build on its own:\n" + r.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        sys.stdout.write("  " + r.stdout.replace("\n", "\n  ").rstrip(" "))
        if r.returncode:
            fail("the driver's answer to SDL_GetWindowWMInfo is wrong (above)")


def pvrfb_devices():
    """The defconfigs with the GE8300's libraries, and whether each takes
    board/brick/patches"""
    with open(os.path.join(BR, "external.mk")) as f:
        ext = f.read()
    if not re.search(r"ifeq \(\$\(BR2_PACKAGE_PVR_GE8300\),y\)\nSDL2_CONF_OPTS \+= --enable-video-pvrfb\n",
                     ext):
        fail("external.mk no longer turns on --enable-video-pvrfb with BR2_PACKAGE_PVR_GE8300; "
             "this check's list of pvrfb handhelds follows that line")
    found = []
    configs = os.path.join(BR, "configs")
    for name in sorted(os.listdir(configs)):
        if not name.endswith("_defconfig"):
            continue
        with open(os.path.join(configs, name)) as f:
            text = f.read()
        if not re.search(r"^BR2_PACKAGE_PVR_GE8300=y$", text, re.M):
            continue
        dev = name[:-len("_defconfig")]
        found.append(dev)
        m = re.search(r'^BR2_GLOBAL_PATCH_DIR="([^"]*)"$', text, re.M)
        dirs = m.group(1).split() if m else []
        if "$(BR2_EXTERNAL_PX2_PATH)/board/brick/patches" not in dirs:
            fail("%s builds SDL2 with pvrfb but its BR2_GLOBAL_PATCH_DIR has no "
                 "board/brick/patches, where the driver is" % name)
    if not found:
        fail("no defconfig with BR2_PACKAGE_PVR_GE8300=y")
    return found


def main():
    with open(PATCH) as f:
        patch = f.read()
    src = new_file(patch, SOURCE)
    if src is not None:
        name, fn = wminfo(src)
        if name:
            print("  PVRFB_Create: device->GetWindowWMInfo = %s" % name)
            run_harness(name, fn)
    devices = pvrfb_devices()
    print("  pvrfb, with this driver, on: " + ", ".join(devices))
    if failures:
        print("check-pvrfb: %d failed" % len(failures))
        return 1
    print("check-pvrfb: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
