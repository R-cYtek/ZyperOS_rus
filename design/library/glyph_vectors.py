# SPDX-License-Identifier: GPL-3.0-only
"""Export the launcher's glyph geometry before SDL rasterizes it."""
import os
import re
import shlex
import subprocess
import tempfile
from pathlib import Path


# Include the implementation here, not in the launcher API. g_build is private
# and its segments and triangles are the authoritative shapes used by g_inside.
GEOMETRY = r"""
#include "ds/glyph.c"
#include <stdio.h>

int main(void) {
    for (int g = 0; g < UI_GLYPH_COUNT; ++g) {
        g_shape s;
        g_build(g, &s);
        if (s.nseg != s.want_seg || s.ntri != s.want_tri || !(s.nseg + s.ntri)) return 1;
        for (int i = 0; i < s.nseg; ++i) {
            g_seg p = s.seg[i];
            printf("%.9g %.9g %.9g %.9g %.9g\n", p.x0, p.y0, p.x1, p.y1, s.w[i]);
        }
        for (int i = 0; i < s.ntri; ++i) {
            g_tri t = s.tri[i];
            printf("%.9g %.9g %.9g %.9g %.9g %.9g\n", t.ax, t.ay, t.bx, t.by, t.cx, t.cy);
        }
        putchar('\n');
    }
    return ferror(stdout) ? 1 : 0;
}
"""


def svg(key, geometry):
    # Match the renderer's unit square and round-ended lines. A point stroke
    # is a disc. Explicit circles also work in tools that drop empty paths.
    result = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1 1" width="96" height="96"'
              ' fill="currentColor" stroke-linecap="round">',
              f'  <title>UI_GLYPH_{key}</title>']
    lines = {}
    for row in geometry.splitlines():
        values = row.split()
        if len(values) == 6:
            x, y, u, v, a, b = values
            result.append(f'  <path d="M{x} {y}L{u} {v}L{a} {b}Z"/>')
        else:
            x, y, u, v, r = values
            if x == u and y == v:
                result.append(f'  <circle cx="{x}" cy="{y}" r="{r}"/>')
            else:
                lines.setdefault(r, []).append(f'M{x} {y}L{u} {v}')
    for radius, segments in lines.items():
        result.append(f'  <path fill="none" stroke="currentColor" stroke-width="{2 * float(radius):.9g}"'
                      f' d="{"".join(segments)}"/>')
    return "\n".join([*result, "</svg>", ""])


def build(root, out):
    """Write scalable, tintable counterparts to the generated launcher masks."""
    header = (root / "src/ds/glyph.h").read_text().split("UI_GLYPH_COUNT")[0]
    names = re.findall(r"\bUI_GLYPH_(\w+)", header)
    flags = subprocess.check_output(["sdl2-config", "--cflags", "--libs"], text=True)
    with tempfile.TemporaryDirectory() as folder:
        exe = Path(folder) / "glyph-vectors"
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-O2", "-Isrc",
                        "-o", exe, "-x", "c", "-", "-lm", *shlex.split(flags)],
                       cwd=root, input=GEOMETRY, text=True, check=True)
        shapes = subprocess.check_output([exe], text=True).strip().split("\n\n")
    if len(shapes) != len(names):
        raise ValueError("Launcher glyph names and shapes differ")
    dest = out / "vectors/launcher"
    dest.mkdir(parents=True, exist_ok=True)
    for name, shape in zip(names, shapes):
        (dest / (name.lower() + ".svg")).write_text(svg(name, shape))
