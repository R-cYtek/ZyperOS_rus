#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-mesa-vulkan: the parts of the ports' second Mesa (plastron's
package/mesa3d-vulkan) that need no Mesa to be tried: the two headers its
patches add, compiled and run on this computer, and the package's own look at
the programs it is built with (its make rule, on a folder made here). A build
that took another Mesa's shader compilers goes through, and the driver then
fails at its first indexed draw."""
import os
import re
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PKG = ROOT / "plastron/buildroot/package/mesa3d-vulkan"
CC = shlex.split(os.environ.get("CC", "cc"))
fails = 0


def check(ok, what):
    global fails
    print(f"  {'ok  ' if ok else 'FAIL'} {what}")
    fails += not ok


def header(tmp, patch, path, fixture, *args):
    """`path`, a new file of `patch`, with `fixture` compiled against it and run"""
    subprocess.run(["git", "apply", f"--include={path}", str(PKG / patch)], cwd=tmp, check=True)
    exe = tmp / fixture
    built = subprocess.run([*CC, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(tmp / path).rpartition("/")[0],
                            "-I", str(tmp / "stub"), str(ROOT / f"tools/fixtures/panvk/{fixture}.c"), "-o", str(exe)],
                           text=True, capture_output=True)
    if built.returncode:
        return built.stderr
    ran = subprocess.run([str(exe), *args], text=True, capture_output=True)
    return ran.stderr or (f"it ended with {ran.returncode}" if ran.returncode else "")


def main():
    print("check-mesa-vulkan: the second Mesa's own parts")
    mk = (PKG / "mesa3d-vulkan.mk").read_text()
    version = re.search(r"^MESA3D_VULKAN_VERSION = (\S+)$", mk, re.M).group(1)
    check(f"mesa-{version}.tar.xz" in (PKG / "mesa3d-vulkan.hash").read_text(), f"Mesa {version}: its archive has its sum")
    # A package's name with one of these ends is Buildroot's to set: what the
    # package says there is lost, and its files go into the wrong folder
    own = re.findall(r"^MESA3D_VULKAN_((?:SRC|BUILD|PKG|DL_)?DIR|NAME|RAWNAME|TYPE|STAMP_\w+|TARGET_\w+)\s*[:?]?=", mk, re.M)
    check(not own, f"none of its variables has a name that Buildroot sets itself {own or ''}")
    place = re.search(r"^MESA3D_VULKAN_PLACE = (\S+)$", mk, re.M).group(1)
    named = {"launch.sh": re.search(r"^PORT_VK_SET=(\S+)$", (ROOT / "sd/zyperos/launch.sh").read_text(), re.M),
             "src/portvk.c": re.search(r'^#define VULKAN_SYSTEM "([^"]+)"$', (ROOT / "src/portvk.c").read_text(), re.M)}
    for who, m in named.items():
        check(m and m.group(1) == place, f"{who} looks for it where the package puts it, {place}")
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        (tmp / "stub/util").mkdir(parents=True)
        (tmp / "stub/util/u_process.h").write_text("const char *util_get_process_name(void);\n")
        wrong = header(tmp, "0003-display-rotate-native-ports.patch", "src/vulkan/wsi/rotate.h", "rotate")
        check(not wrong, f"a picture turned for a panel mounted turned, each pixel in its place {wrong}")
        wrong = header(tmp, "0006-first-picture-file.patch", "src/util/zy_first_picture.h", "first-picture",
                       str(tmp / "shown"))
        check(not wrong, f"the first picture's note: made once, and not by a port's splash program, but by a game called Splashdown {wrong}")

        # The hook that a build runs before it compiles, on a folder made here
        tools = ("mesa_clc", "vtn_bindgen2", "panfrost_compile")
        ninja = tmp / "t/buildroot-build/build.ninja"
        ninja.parent.mkdir(parents=True)

        def hook(own=tools, others=()):
            ninja.write_text("\n".join([f"{tmp}/host/lib/mesa3d-vulkan/bin/{t}" for t in own] +
                                       [f"{tmp}/host/bin/{t}" for t in others]))
            r = subprocess.run(["make", "-s", "-f", "-", "-I", str(PKG), f"HOST_DIR={tmp}/host", "t/check"], cwd=tmp,
                               input="include mesa3d-vulkan.mk\nt/check:\n\t$(MESA3D_VULKAN_CHECK_TOOLS)\n",
                               text=True, capture_output=True)
            return r.returncode, r.stderr
        check(hook()[0] == 0, "a build with this Mesa's own three compilers goes on")
        for t in tools:
            rc, said = hook([x for x in tools if x != t], [t])
            check(rc and f"not its own {t}" in said, f"one with another Mesa's {t} stops, and says so")
    print(f"check-mesa-vulkan: {f'{fails} failure(s)' if fails else 'ok'}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
