# SPDX-License-Identifier: GPL-3.0-only
"""Export one SVG unit per visible cell, including partially covered edges."""
from pathlib import Path

from PIL import Image


def _rectangles(image):
    """Extend a horizontal run downward only while both ends and RGBA match."""
    pixels = image.load()
    active = {}
    for y in range(image.height):
        row = {}
        x = 0
        while x < image.width:
            left = x
            color = pixels[x, y]
            x += 1
            while x < image.width and pixels[x, y] == color:
                x += 1
            if color[3]:
                run = (color, left, x - left)
                row[run] = active.pop(run, y)
        for (color, left, width), top in active.items():
            yield color, left, top, width, y - top
        active = row
    for (color, left, width), top in active.items():
        yield color, left, top, width, image.height - top


def svg(image: Image.Image) -> bytes:
    """Return a self-contained, path-only SVG without resampling the source.

    The rectangles do not overlap. A single path can therefore hold every
    rectangle of one RGBA value, even when an edge has fractional opacity.
    Pixels at zero opacity need no geometry.
    """
    w, h = image.size
    if not w or not h:
        raise ValueError("Expected positive SVG dimensions")
    paths = {}
    for color, x, y, width, height in _rectangles(image.convert("RGBA")):
        paths.setdefault(color, []).append(f"M{x} {y}h{width}v{height}h-{width}z")
    lines = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" '
             f'viewBox="0 0 {w} {h}" shape-rendering="crispEdges">']
    for (r, g, b, a), commands in paths.items():
        opacity = "" if a == 255 else f' fill-opacity="{a / 255:.8f}"'
        lines.append(f'<path fill="#{r:02x}{g:02x}{b:02x}"{opacity} d="{"".join(commands)}"/>')
    lines.append("</svg>")
    return ("\n".join(lines) + "\n").encode("ascii")


def write(image: Image.Image, path: Path) -> None:
    """Write the SVG, creating its destination directory if necessary."""
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(svg(image))
