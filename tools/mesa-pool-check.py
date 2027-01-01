#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The places Panfrost's memory pools hand out lie in their own buffers.

    python3 tools/mesa-pool-check.py [PATCH_DIRECTORY]

A batch's vertices, uniforms and descriptors come from a pool: one large
buffer, cut from the front. package/mesa3d-px2/0007 lets its size grow. Its
first form asked the pool's size, not the buffer's, if a request fits. The two
differ after a larger buffer could not be made, and the next small request got
a place behind the end of the old one. No game showed it, and none would say
why its picture is wrong.

Mesa's own pan_mempool.c (tools/fixtures/panfrost, unchanged, MIT), with the
patches that touch it, is built over a stand-in for the buffers
(tools/mesa-pool-check.c) that has no memory for one request in ten:
  - each place is in a buffer, aligned, and on no other place, in pools that
    keep their buffers and in those that do not;
  - large requests take little more memory than unpatched, and those that fit
    share buffers;
  - a pool of the screen gives two contexts at once different places, and a
    submit can name each of its buffers (0011);
  - with PAN_MESA_DEBUG=overflow a pool still has a buffer to name.
The fixture is of one Mesa version. With another in the .mk this fails: put
that version's file there, and read the patch against it.
"""
import os
import re
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
PACKAGE = TOOLS.parent / "plastron/buildroot/package/mesa3d-px2"
VERSION = "26.2.6"
SOURCE = "src/gallium/drivers/panfrost/pan_mempool.c"


def main():
    patches = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else PACKAGE
    mk = (PACKAGE / "mesa3d-px2.mk").read_text()
    version = re.search(r"^MESA3D_PX2_VERSION = (\S+)$", mk, re.M).group(1)
    if version != VERSION:
        sys.exit(f"mesa-pool: Mesa is {version}, tools/fixtures/panfrost/pan_mempool.c is {VERSION}'s: "
                 "renew it, and read the patch against it")
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        source = root / SOURCE
        source.parent.mkdir(parents=True)
        source.write_bytes((TOOLS / "fixtures/panfrost/pan_mempool.c").read_bytes())
        used = [p for p in sorted(patches.glob("*.patch")) if f"+++ b/{SOURCE}\n" in p.read_text()]
        for patch in used:
            subprocess.run(["git", "apply", f"--include={SOURCE}", patch], cwd=root, check=True)
        for header in ("pan_device.h", "pan_mempool.h", "pan_trace.h"):
            (root / header).write_text("")
        for name, flags in (("pool", []), ("overflow", ["-DPAN_DBG_OVERFLOW=1"])):
            subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-Wall", "-Wextra", "-O1",
                            "-Wno-unused-parameter", "-Wno-unused-function", "-Wno-sign-compare", "-pthread", *flags,
                            f"-I{root}", f'-DMEMPOOL="{source}"', "-o", root / name,
                            TOOLS / "mesa-pool-check.c"], check=True)
            if subprocess.run([root / name]).returncode:
                sys.exit("mesa-pool: FAILED (" + (", ".join(p.name for p in used) or "no patch") + ")")


if __name__ == "__main__":
    main()
