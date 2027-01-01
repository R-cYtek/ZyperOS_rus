#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Fetch's box art, from the game's own drawings (art.py): an upright
cover, 120 x 168 dots of four pixels each.

    cover.py OUT.png
"""
import importlib.util
import struct
import sys
import zlib
from pathlib import Path

spec = importlib.util.spec_from_file_location("art", Path(__file__).resolve().parent / "art.py")
art = importlib.util.module_from_spec(spec)
spec.loader.exec_module(art)
gf = art.gf

W, H, DOT = 120, 168, 4
SKY = ((0, "sky1"), (24, "sky2"), (48, "sky3"), (72, "sky4"), (94, "sky5"), (H, "sky5"))


def main():
    table, ix, spr = gf.build()
    front, back = art.layers(ix)
    rgb = [day for _, day, _ in table]
    pic = [[0] * W for _ in range(H)]
    for y in range(H):
        for (y0, a), (y1, b) in zip(SKY, SKY[1:]):
            if y0 <= y < y1:
                pic[y] = [gf.mix(rgb[ix[a]], rgb[ix[b]], ((y & ~1) - y0) / (y1 - y0) if y & ~1 > y0 else 0)] * W

    def put(rows, x, y, flip=False, recolor=None):
        """A drawing with its top left at x, y; recolor: the bubble's green as another color"""
        for j, r in enumerate(rows):
            for i, v in enumerate(r[::-1] if flip else r):
                if v and 0 <= x + i < W and 0 <= y + j < H:
                    pic[y + j][x + i] = recolor if recolor is not None and v == ix["cape"] else rgb[v]

    def middle(rows, x, y, **how):
        put(rows, x - len(rows[0]) // 2, y - len(rows) // 2, **how)

    put(spr["cloud2"], 4, 50)
    put(spr["cloud1"], 92, 56)
    put(back, -98, 16)
    put(front, -46, -20)
    # The two of them, after the same bone, and it is the gold one
    gold = rgb[ix["halo"]]
    middle(gf.bubble(ix), 40, 74, recolor=gold)
    middle(spr["toy-bone"], 40, 74)
    for x, y in ((20, 62), (60, 66), (52, 94)):
        middle(spr["spark0"], x, y)
    put(spr["sh-jump0"], 44, 78, flip=True)
    put(spr["zy-flyu0"], 2, 112)
    middle(spr["heart"], 36, 104)
    # The name, as on the title; a little of the night in its bubbles, to stand out by day
    deep = table[ix["sky3"]][2]
    for k, (ch, y) in enumerate(zip("FETCH", (30, 21, 29, 20, 30))):
        x = 16 + k * 22
        ring = gf.bubble(ix, 15)
        for j in range(31):
            for i in range(31):
                if (i - 15) ** 2 + (j - 15) ** 2 < 14.2 ** 2 and 0 <= y - 15 + j < H and 0 <= x - 15 + i < W:
                    pic[y - 15 + j][x - 15 + i] = gf.mix(pic[y - 15 + j][x - 15 + i], deep, 0.30)
        middle(ring, x, y, recolor=gf.BLUE if k & 1 else gf.ACCENT)
    for k, (ch, y) in enumerate(zip("FETCH", (30, 21, 29, 20, 30))):
        middle(art.letter(ix, art.LETTERS[ch], 3, "shine", "ivory"), 16 + k * 22, y)
    rows = b"".join(b"\0" + b"".join(bytes((c >> 16, c >> 8 & 255, c & 255)) * DOT for c in r) for r in pic for _ in range(DOT))
    part = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    Path(sys.argv[1]).write_bytes(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", W * DOT, H * DOT, 8, 2, 0, 0, 0))
                                  + part(b"IDAT", zlib.compress(rows, 9)) + part(b"IEND", b""))


if __name__ == "__main__":
    main()
