#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Fetch for the Super Nintendo: its art, from the same source as the website's.

design/tools/genfetch.py draws the game: Zyper from the launcher's own drawing,
Shurastey from his definition, the pack's toys and the meadow over the clouds.
This file imports it and writes what the console wants. It holds no drawing of
its own but the title's five letters, the ten digits and the small capitals.

- the meadow in its layers: the hills and the grass (BG1), the mountains and
  the sea of clouds (BG2), the drifting clouds (BG3), the sky as a gradient
- 64 palettes from morning to night, and the sky's gradient for each
- the dogs' frames as 16 x 16 cells, packed so that one or two DMAs a dog
  bring a whole frame to VRAM in the blank
- the toys, bubbles and small things as sprites that stay in VRAM

    art.py OUT [--sheet FILE.png]

FETCH_ART is the tree that has design/tools/genfetch.py, this one by default.
"""
import importlib.util
import math
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve()
ROOT = Path(os.environ.get("FETCH_ART", HERE.parents[2]))
spec = importlib.util.spec_from_file_location("genfetch", ROOT / "design/tools/genfetch.py")
gf = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gf)

CREDIT_ROW = 25       # the title's foot, in rows of 8
CREDIT_AT = 0x4800    # its tiles in VRAM, behind BG2's
STEPS = 64            # palettes from morning (0) to night (63)
DUSK0, DUSK, DARK = 34, 48, 60
CELLS_MAX = 16        # a dog's cells: two rows of VRAM pairs
SKY_LINES = 136       # the gradient's height; the clouds' sea covers what is under it


# ---- the meadow in layers --------------------------------------------------------

def layers(ix):
    """valley() as it is, 224 lines high, caught cell by cell: what stands in
    front of the sea of clouds, and what is behind, without the sky"""
    names = {i: n for n, i in ix.items()}
    front_names = {"hill", "hill2", "pine", "pine2", "trunk", "wood", "wood2", "roof", "roof2", "window",
                   "grasstop", "grass", "grass2", "grass3", "petal", "petal2", "petal3"}
    sky_names = {"sky1", "sky2", "sky3", "sky4", "sky5", "sun", "glow"}
    made = []

    class Layers(gf.Grid):
        def __init__(self, w, h, fill=0):
            super().__init__(w, h, fill)
            self.front = [[0] * w for _ in range(h)]
            self.back = [[0] * w for _ in range(h)]
            made.append(self)

        def px(self, x, y, v):
            super().px(x, y, v)
            if 0 <= x < self.w and 0 <= y < self.h:
                name = names[v]
                if name in front_names:
                    self.front[y][x] = v
                else:
                    self.back[y][x] = 0 if name in sky_names else v

    keep, gf.H, gf.Grid = (gf.H, gf.Grid), 224, Layers
    try:
        gf.valley(ix)
    finally:
        gf.H, gf.Grid = keep
    return made[0].front, made[0].back


# ---- colors ----------------------------------------------------------------------

def bgr(rgb):
    r, g, b = rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255
    f = lambda v: min(31, (v * 31 + 127) // 255)
    return f(r) | f(g) << 5 | f(b) << 10


def dusk(name, day, night, by):
    """A color at sunset: the day's own, warmed by the game's own reds and golds"""
    warm = {"sky1": ("bow6", 0.55), "sky2": ("bow6", 0.45), "sky3": ("heart", 0.42), "sky4": ("bow2", 0.6), "sky5": ("bow2", 0.72),
            "glow": ("bow2", 0.6), "sun": ("bow2", 0.45), "cloud": ("petal2", 0.55), "cloud2": ("bow6", 0.5),
            "snow": ("petal2", 0.5), "snow2": ("bow6", 0.45), "far": ("bow6", 0.4), "far2": ("bow6", 0.35),
            "bank": ("petal2", 0.45), "bank2": ("petal2", 0.55), "bank3": ("bow6", 0.5), "window": ("window!", 1.0)}
    if name not in warm:
        return gf.mix(day, night, 0.35)
    other, t = warm[name]
    return night if other == "window!" else gf.mix(day, by[other], t)


def shades(table):
    """[step][index] as rrggbb"""
    by = {n: d for n, d, _ in table}
    out = []
    for s in range(STEPS):
        row = []
        for name, day, night in table:
            if day == night:
                row.append(day)
                continue
            mid = dusk(name, day, night, by)
            if s <= DUSK0:
                c = day
            elif s <= DUSK:
                c = gf.mix(day, mid, (s - DUSK0) / (DUSK - DUSK0))
            elif s <= DARK:
                c = gf.mix(mid, night, (s - DUSK) / (DARK - DUSK))
            else:
                c = night
            row.append(c)
        out.append(row)
    return out


def gradient(row, ix):
    """The sky as an HDMA table to CGADD and CGDATA: four lines a color"""
    stops = ((0, "sky1"), (26, "sky2"), (54, "sky3"), (84, "sky4"), (112, "sky5"), (SKY_LINES, "sky5"))
    out = bytearray()
    for y in range(0, SKY_LINES, 4):
        for (y0, a), (y1, b) in zip(stops, stops[1:]):
            if y0 <= y < y1:
                c = bgr(gf.mix(row[ix[a]], row[ix[b]], (y - y0) / (y1 - y0)))
        out += bytes((4, 0, 0, c & 255, c >> 8))
    return bytes(out + b"\0")


# ---- tiles -----------------------------------------------------------------------

def planes(rows, bpp):
    """An 8 x 8 tile of values as the PPU's bit planes"""
    out = bytearray()
    for pair in range(0, bpp, 2):
        for r in rows:
            for p in (pair, pair + 1):
                out.append(sum((v >> p & 1) << (7 - i) for i, v in enumerate(r)))
    return bytes(out)


def cut(rows, x, y, w=8, h=8):
    return tuple(tuple(rows[yy][xx] if 0 <= yy < len(rows) and 0 <= xx < len(rows[0]) else 0 for xx in range(x, x + w)) for yy in range(y, y + h))


class Tiles:
    """A layer's tiles, each once, a mirrored one as its mirror"""
    def __init__(self, bpp):
        self.bpp, self.data, self.at = bpp, [], {}
        self.add(tuple((0,) * 8 for _ in range(8)))

    def add(self, t):
        if t in self.at:
            return self.at[t]
        n = len(self.data)
        self.data.append(planes(t, self.bpp))
        h = tuple(r[::-1] for r in t)
        for form, bits in ((t, 0), (h, 0x4000), (t[::-1], 0x8000), (h[::-1], 0xC000)):
            self.at.setdefault(form, n | bits)
        return n


class Palettes:
    """Colors into palettes of 15 (or 3): each tile's colors in one of them"""
    def __init__(self, first, size, count):
        self.first, self.size, self.count, self.sets = first, size, count, []

    def plan(self, tiles):
        for colors in sorted({frozenset(v for r in t for v in r if v) for t in tiles}, key=lambda s: (-len(s), sorted(s))):
            fits = [s for s in self.sets if len(s | colors) <= self.size]
            if fits:
                max(fits, key=lambda s: len(s & colors)).update(colors)
            elif len(self.sets) < self.count:
                self.sets.append(set(colors))
            else:
                raise SystemExit(f"art: a tile's {len(colors)} colors fit in no palette")
        self.order = [sorted(s) for s in self.sets]

    def of(self, t):
        colors = {v for r in t for v in r if v}
        for i, order in enumerate(self.order):
            if colors <= set(order):
                return self.first + i, tuple(tuple(order.index(v) + 1 if v else 0 for v in r) for r in t)
        raise SystemExit("art: a tile with a color outside every palette")


def words(ws):
    return b"".join(bytes((w & 255, w >> 8)) for w in ws)


def tilemap(rows, tiles, pals, prio=0, cols=64, lines=32):
    """A 64 x 32 map, its two screens one after the other"""
    m = [[0] * cols for _ in range(lines)]
    for y in range(min(lines, (len(rows) + 7) // 8)):
        for x in range(min(cols, (len(rows[0]) + 7) // 8)):
            t = cut(rows, x * 8, y * 8)
            if any(any(r) for r in t):
                p, local = pals.of(t)
                m[y][x] = tiles.add(local) | p << 10 | prio << 13
    return m


def screens(m):
    return words([v for s in range(0, len(m[0]), 32) for r in m for v in r[s:s + 32]])


# ---- sprites ---------------------------------------------------------------------

def empty(t):
    return not any(any(r) for r in t)


def cells16(rows):
    """The fewest 16 x 16 cells that hold a drawing: [(x, y)]"""
    w, h = len(rows[0]), len(rows)
    bits = [sum(1 << x for x, v in enumerate(r) if v) for r in rows]
    best = None
    for oy in range(16):
        bands = []
        for y in range(-oy, h, 16):
            m = 0
            for r in bits[max(0, y):y + 16]:
                m |= r
            bands.append((y, m))
        for ox in range(16):
            got = [(x, y) for y, m in bands for x in range(-ox, w, 16) if (m << ox) >> (x + ox) & 0xFFFF]
            if best is None or len(got) < len(best):
                best = got
    return best


def quad(rows, x, y, order):
    """A 16 x 16 cell's four tiles: its two upper, its two lower"""
    t = cut(rows, x, y, 16, 16)
    t = [[order.index(v) + 1 if v else 0 for v in r] for r in t]
    part = lambda px, py: planes([r[px:px + 8] for r in t[py:py + 8]], 4)
    return part(0, 0) + part(8, 0), part(0, 8) + part(8, 8)


class Sheet:
    """The sprites that stay in VRAM: names `first` up to 511, 16 a row"""
    def __init__(self, first):
        self.mem = bytearray(512 * 32)
        self.used = [i < first for i in range(512)]
        self.seen = {}

    def put16(self, upper, lower):
        if (upper, lower) in self.seen:
            return self.seen[upper, lower]
        for n in range(0, 512, 2):
            if n % 32 < 16 and not any(self.used[k] for k in (n, n + 1, n + 16, n + 17)):
                self.mem[n * 32:n * 32 + 64] = upper
                self.mem[(n + 16) * 32:(n + 16) * 32 + 64] = lower
                for k in (n, n + 1, n + 16, n + 17):
                    self.used[k] = True
                self.seen[upper, lower] = n
                return n
        raise SystemExit("art: the sprites do not fit in VRAM")

    def put8(self, data):
        if data in self.seen:
            return self.seen[data]
        # small ones from the end, so they never break a place for a large one
        for n in range(511, -1, -1):
            if not self.used[n]:
                self.used[n] = True
                self.mem[n * 32:n * 32 + 32] = data
                self.seen[data] = n
                return n
        raise SystemExit("art: the sprites do not fit in VRAM")


def pieces(rows, full=4):
    """A drawing as cells of 8 and 16: the fewest tiles, as a line shows only
    34. A cell of 16 has `full` of its tiles in use at the least"""
    w, h = len(rows[0]), len(rows)
    best = None
    for oy in range(8):
        for ox in range(8):
            got = {(x, y) for y in range(-oy, h, 8) for x in range(-ox, w, 8) if not empty(cut(rows, x, y))}
            if best is None or len(got) < len(best):
                best = got
    out, left = [], set(best)
    for y, x in sorted((y, x) for x, y in best):
        four = {(x, y), (x + 8, y), (x, y + 8), (x + 8, y + 8)}
        if len(four & left) >= full:
            out.append((x, y, 16))
            left -= four
    return out + [(x, y, 8) for y, x in sorted((y, x) for x, y in left)]


def metasprite(entries):
    """count, then dx, dy, name with its attributes, and the size's bit, a word each (src/engine.asm)"""
    out = [len(entries)]
    for dx, dy, name, attr, size in entries:
        out += [dx & 0xFFFF, dy & 0xFFFF, attr << 8 | name, 2 if size == 16 else 0]
    return words(out)


# ---- what is only here: the title's letters and the digits -----------------------

LETTERS = {
    "F": "#####,##...,##...,####.,##...,##...,##...",
    "E": "#####,##...,##...,####.,##...,##...,#####",
    "T": "######,######,..##..,..##..,..##..,..##..,..##..",
    "C": ".####,##..#,##...,##...,##...,##..#,.####",
    "H": "##..##,##..##,##..##,######,##..##,##..##,##..##",
}
DIGITS = ("###,#.#,#.#,#.#,###", ".#.,##.,.#.,.#.,###", "###,..#,###,#..,###", "###,..#,.##,..#,###", "#.#,#.#,###,..#,..#",
          "###,#..,###,..#,###", "###,#..,###,#.#,###", "###,..#,.#.,.#.,.#.", "###,#.#,###,#.#,###", "###,#.#,###,..#,###")


def letter(ix, text, zoom, main, shade):
    """A letter in blocks, its foot shaded, in the outline all the pack's things have"""
    rows = [r for r in text.split(",") for _ in range(zoom)]
    g = [[(ix[shade] if y >= len(rows) - zoom else ix[main]) if ch == "#" else 0 for ch in r for _ in range(zoom)] for y, r in enumerate(rows)]
    return gf.outline(g, ix["out"])


# With the song only: a ROM made without it names nobody
CREDIT = "MUSIC BY SEAN B. MOORE" if os.environ.get("FETCH_MUSIC") else ""
CAPITALS = {
    "A": ".###.,#...#,#...#,#####,#...#,#...#,#...#", "B": "####.,#...#,#...#,####.,#...#,#...#,####.",
    "C": ".###.,#...#,#....,#....,#....,#...#,.###.", "E": "#####,#....,#....,####.,#....,#....,#####",
    "I": "###,.#.,.#.,.#.,.#.,.#.,###", "M": "#...#,##.##,#.#.#,#.#.#,#...#,#...#,#...#",
    "N": "#...#,##..#,##..#,#.#.#,#..##,#..##,#...#", "O": ".###.,#...#,#...#,#...#,#...#,#...#,.###.",
    "R": "####.,#...#,#...#,####.,#.#..,#..#.,#...#", "S": ".####,#....,#....,.###.,....#,....#,####.",
    "U": "#...#,#...#,#...#,#...#,#...#,#...#,.###.", "Y": "#...#,#...#,.#.#.,..#..,..#..,..#..,..#..",
    ".": ".,.,.,.,.,.,#", " ": "..,..,..,..,..,..,..",
}


def small_print(ix, text, main):
    """Small capitals with the outline all the pack's things have"""
    g = [[] for _ in range(7)]
    for ch in text:
        for y, r in enumerate(CAPITALS[ch].split(",")):
            g[y] += [ix[main] if c == "#" else 0 for c in r + "."]
    return gf.outline([[0] + r for r in g], ix["out"])


# ---- everything ------------------------------------------------------------------

def swap(rows, a, b):
    return [[b if v == a else v for v in r] for r in rows]


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    table, ix, spr = gf.build()
    table = list(table)
    # A bubble's own color, apart from the toys', so that one drawing is both
    # players' and the shared one: three palettes with another ring
    ring = len(table)
    table.append(("ring", gf.ACCENT, gf.ACCENT))
    ix["ring"] = ring
    front, back = layers(ix)
    row = shades(table)
    names = [n for n, _, _ in table]

    # --- the backgrounds
    big1, big2, big3 = Tiles(4), Tiles(4), Tiles(2)
    tiles_of = lambda rows: [cut(rows, x, y) for y in range(0, len(rows), 8) for x in range(0, len(rows[0]), 8)]
    # The title's foot is the grass with the song's credit on it: tiles of its
    # own, in the middle of the title's picture (its camera comes to rest at 20)
    foot = [list(r) for r in front]
    said = small_print(ix, CREDIT, "shine") if CREDIT else [[]]
    x0 = 20 + (256 - len(said[0])) // 2
    for j, r in enumerate(said):
        for i, v in enumerate(r):
            if v:
                foot[CREDIT_ROW * 8 + 3 + j][x0 + i] = v
    p1 = Palettes(3, 15, 2)
    p1.plan(tiles_of(front) + tiles_of(foot))
    map1 = tilemap(front, big1, p1)
    bigf = Tiles(4)
    mapf = tilemap(foot, bigf, p1)[CREDIT_ROW:CREDIT_ROW + 2]
    used = sorted({v & 0x3FF for r in mapf for v in r[:32]})
    credit = b"".join(bigf.data[n] for n in used)
    credit_map = words([v & 0xFC00 | (CREDIT_AT - 0x2000) // 16 + used.index(v & 0x3FF) for r in mapf for v in r[:32]])
    # The end's rainbow stands behind the mountains: BG2 once more, with it
    arch = [list(r) for r in back]
    bow = spr["rainbow"]
    x0, y0 = (gf.W - len(bow[0])) >> 1, gf.MEADOW - 12 - len(bow)
    for j, r in enumerate(bow):
        for i, v in enumerate(r):
            if v and not back[y0 + j][x0 + i]:
                arch[y0 + j][x0 + i] = v
    p2 = Palettes(2, 15, 1)
    p2.plan(tiles_of(arch))
    map2, map2b = tilemap(back, big2, p2), tilemap(arch, big2, p2)
    # Four clouds, each in rows of its own, so that each has its own speed
    sky = [[0] * 256 for _ in range(256)]
    for name, x, y in (("cloud1", 190, 27), ("cloud0", 30, 41), ("cloud2", 96, 58), ("cloud1", 150, 69)):
        for j, r in enumerate(spr[name]):
            for i, v in enumerate(r):
                if v:
                    sky[y + j][x + i] = v
    p3 = Palettes(1, 3, 1)
    p3.plan(tiles_of(sky))
    map3 = tilemap(sky, big3, p3, prio=1, cols=32)
    # The toys' places at the top: 3 x 2 tiles each, fetched and not yet
    hud = []
    toy_names = [n for n in spr if n.startswith("toy-")]
    p5 = Palettes(5, 15, 1)
    grids = []
    for kind in ("ghost-", "toy-"):
        for t in toy_names:
            r = spr[kind + t[4:]]
            g = [[0] * 24 for _ in range(16)]
            ox, oy = (24 - len(r[0])) // 2, (16 - len(r)) // 2
            for j, line in enumerate(r):
                for i, v in enumerate(line):
                    g[oy + j][ox + i] = v
            grids.append(g)
    p5.plan([t for g in grids for t in tiles_of(g)])
    for g in grids:
        for t in tiles_of(g):
            p, local = p5.of(t)
            hud.append(big1.add(local) | p << 10 | 1 << 13)

    # --- the sprites' palettes
    order = {0: [], 1: [], 2: [], 5: [], 6: []}
    use = lambda rows: {v for r in rows for v in r if v}
    order[0] = sorted(set().union(*(use(r) for n, r in spr.items() if n.startswith("zy-"))))
    order[1] = sorted(set().union(*(use(r) for n, r in spr.items() if n.startswith("sh-"))))
    order[2] = sorted(set().union(*(use(spr[t]) for t in toy_names)) | {ring, ix["shine"]})

    # --- the small sprites
    cape, cape1 = ix["cape"], ix["cape1"]
    small = {}
    def bubble_with(toy):
        g = [list(r) for r in swap(spr["bubble"], cape, ring)]
        if toy:
            r = spr[toy]
            ox, oy = (27 - len(r[0])) // 2, (27 - len(r)) // 2 + 1
            for j, line in enumerate(r):
                for i, v in enumerate(line):
                    if v and not g[oy + j][ox + i]:
                        g[oy + j][ox + i] = v
        return g
    for i, t in enumerate(toy_names):
        small[f"bubble{i}"] = (bubble_with(t), 2)
    for i, t in enumerate(toy_names):
        small[f"toy{i}"] = (spr[t], 2)
    for i in range(3):
        small[f"pop{i}"] = (swap(spr[f"pop{i}"], cape, ring), 2)
    small["ring"] = (swap(gf.bubble(ix, 19), cape, ring), 2)
    for ch, text in LETTERS.items():
        small["letter" + ch] = (letter(ix, text, 3, "shine", "ivory"), 5)
    for i, text in enumerate(DIGITS):
        small[f"digit{i}"] = (letter(ix, text, 1, "shine", "shine"), 5)
    for n in ("heart", "spark0", "spark1", "spark2", "woof0", "woof1", "halo"):
        small[n] = (spr[n], 5)
    small["you0"] = (spr["you"], 5)
    small["you1"] = (swap(spr["you"], cape, cape1), 5)
    for i in range(3):
        small[f"zee{i}"] = (spr[f"zee{i}"], 5)
    for n in ("smoke0", "smoke1", "fly0", "fly1"):
        small[n] = (spr[n], 6)
    small["glow0"], small["glow1"] = (spr["glow0"], 5), (spr["glow1"], 5)
    small["play"] = (spr["play"], 5)
    # The best so far wears the Pack Leader's crown
    small["crown"] = (gf.outline(gf.lettered(gf.pixelart.load("ranks/leader"), ix), ix["out"]), 5)
    small["star"] = ([[ix["star"]]], 6)
    # The sun, in its glow, as valley() draws it
    g = [[0] * 39 for _ in range(39)]
    for y in range(39):
        for x in range(39):
            d = math.hypot(x - 19, y - 19)
            if d <= 10.4:
                g[y][x] = ix["sun"]
            elif d <= 19 and gf.dither(x, y, (19 - d) / 14):
                g[y][x] = ix["glow"]
    small["sun"] = (g, 6)
    # The dogs' shadows, smaller the higher they are, thin off the ground
    for i, wide in enumerate((18, 15, 12, 9, 6)):
        for thin in (0, 1):
            r = [[0] * (2 * wide + 1) for _ in range(3)]
            for k in range(3):
                half = wide - (3 if wide > 6 else 2) if k != 1 else wide
                for x in range(-half, half + 1):
                    if not (thin and (x + k) & 1):
                        r[k][wide + x] = ix["shadow"]
            small[f"shadow{i}{'t' if thin else ''}"] = (r, 6)
    for p in (5, 6):
        order[p] = sorted(set().union(*(use(r) for r, q in small.values() if q == p)))
    for p, o in order.items():
        if len(o) > 15:
            raise SystemExit(f"art: sprite palette {p} has {len(o)} colors")
    sheet = Sheet(128)
    metas, listing = {}, []
    for name, (rows, p) in sorted(small.items(), key=lambda kv: (-len(kv[1][0]) * len(kv[1][0][0]), kv[0])):
        w, h = len(rows[0]), len(rows)
        both = []
        for x, y, size in pieces(rows, 3 if name == "ring" else 4):
            if size == 16:
                n = sheet.put16(*quad(rows, x, y, order[p]))
            else:
                t = [[order[p].index(v) + 1 if v else 0 for v in r] for r in cut(rows, x, y)]
                n = sheet.put8(planes(t, 4))
            both.append((x - w // 2, y - h // 2, n, size))
        metas[name] = (metasprite([(x, y, n, p << 1, s) for x, y, n, s in both]),
                       metasprite([(-x - s, y, n, p << 1 | 0x40, s) for x, y, n, s in both]))
    static_used = sum(sheet.used)

    # --- the dogs' frames
    dogs = []
    worst = {}
    for who, pre, dog_names, first in (("zy", "zy-", gf.FRAMES, 0), ("sh", "sh-", sorted((n[3:] for n in spr if n.startswith("sh-")), key=lambda n: (gf.FRAMES + ["doze"]).index(n)), 64)):
        pal = 0 if who == "zy" else 1
        frames = []
        for name in dog_names:
            rows = spr[pre + name]
            w, h = len(rows[0]), len(rows)
            got = cells16(rows)
            if len(got) > CELLS_MAX:
                raise SystemExit(f"art: {pre}{name} needs {len(got)} cells")
            data = bytearray()
            for k in range(0, len(got), 8):
                qs = [quad(rows, x, y, order[pal]) for x, y in got[k:k + 8]]
                data += b"".join(q[0] for q in qs) + b"".join(q[1] for q in qs)
            # from his middle and his paws: genfetch's grids keep both in place
            entry = lambda flip: metasprite([((-(x - w // 2) - 16) if flip else x - w // 2, y - (h - 1),
                                              first + k // 8 * 32 + k % 8 * 2, pal << 1 | (0x40 if flip else 0), 16)
                                             for k, (x, y) in enumerate(got)])
            frames.append((name, bytes(data), entry(False), entry(True), len(got)))
        worst[who] = max(f[4] for f in frames)
        dogs.append((who, frames))

    # --- write it
    blobs = {}                      # name -> bytes, each in one bank
    blobs["bg1_tiles"], blobs["bg2_tiles"], blobs["bg3_tiles"] = (b"".join(b.data) for b in (big1, big2, big3))
    blobs["bg1_map"], blobs["bg3_map"] = screens(map1), screens(map3)
    # BG2's maps by column: the rainbow comes a column at a time
    column = lambda m: words([m[y][x] for x in range(36) for y in range(32)])
    blobs["bg2_map"], blobs["bg2_cols"], blobs["bg2_arch"] = screens(map2), column(map2), column(map2b)
    blobs["hud_map"] = words(hud)
    blobs["credit_tiles"], blobs["credit_map"] = credit, credit_map
    blobs["obj_tiles"] = bytes(sheet.mem[128 * 32:])
    cg = bytearray()
    for s in range(STEPS):
        c = [0] * 256
        c[0] = bgr(row[s][ix["sky5"]])
        def put(at, colors):
            for i, v in enumerate(colors):
                c[at + 1 + i] = bgr(row[s][v])
        put(p3.first * 4, p3.order[0])
        for pals in (p1, p2, p5):
            for i, o in enumerate(pals.order):
                put((pals.first + i) * 16, o)
        for p, o in order.items():
            put(128 + p * 16, o)
        for p, color in ((3, cape1), (4, ix["halo"])):
            put(128 + p * 16, [color if v == ring else v for v in order[2]])
        cg += words(c)
    blobs["palettes"] = bytes(cg)
    blobs["skies"] = b"".join(gradient(row[s], ix) for s in range(STEPS))
    sky_len = len(gradient(row[0], ix))

    asm = ["; GENERATED by games/fetch/art.py: edit that, never this.", '.include "hdr.asm"', ".BASE $80", ""]
    def section(name, data):
        (out / f"{name}.bin").write_bytes(data)
        asm.extend([f'.SECTION ".art_{name}" SUPERFREE', f"{name}:", f'.incbin "gen/{name}.bin"', ".ENDS", ""])
    for name, data in blobs.items():
        if len(data) > 32768:
            raise SystemExit(f"art: {name} is larger than a bank")
        section(name, data)
    # The metasprites, in one bank, two forms each: as drawn and turned
    where, heap = {}, bytearray()
    def lay(key, data):
        where[key] = len(heap)
        heap.extend(data)
    for name, (a, b) in metas.items():
        lay(name, a)
        lay(name + "_f", b)
    for who, frames in dogs:
        for name, _, a, b, _ in frames:
            lay(f"{who}-{name}", a)
            lay(f"{who}-{name}_f", b)
    if len(heap) > 32768:
        raise SystemExit("art: the metasprites are larger than a bank")
    section("metas", bytes(heap))
    # The frames' cells, bank after bank, and each dog's table of them
    banks, table_of = [bytearray()], {}
    for who, frames in dogs:
        rows_ = []
        for name, data, _, _, n in frames:
            if len(banks[-1]) + len(data) > 32768:
                banks.append(bytearray())
            rows_.append((len(banks) - 1, len(banks[-1]), n, where[f"{who}-{name}"], where[f"{who}-{name}_f"]))
            banks[-1] += data
        table_of[who] = rows_
    for i, b in enumerate(banks):
        section(f"cells{i}", bytes(b))
    asm.append('.SECTION ".art_frames" SUPERFREE')
    # 816-tcc cannot shift an address's bank out: here they are
    for name in ("hud_map", "bg1_map", "bg2_cols", "bg2_arch"):
        asm.append(f"{name}_bank:\n\t.dw :{name}")
    for who, rows_ in table_of.items():
        asm.append(f"{who}_frames:          ; its cells, their bank and count, and its two metasprites")
        for bank, at, n, a, b in rows_:
            asm.append(f"\t.dw cells{bank}+{at}, :cells{bank}, {n}, {a}, {b}, 0, 0, 0")
    asm += [".ENDS", ""]
    (out.parent / "art_data.asm").write_text("\n".join(asm))

    toys = [t[4:] for t in toy_names]
    h = ["/* GENERATED by games/fetch/art.py: edit that, never this. */", "#ifndef FETCH_ART_H", "#define FETCH_ART_H",
         f"#define WORLD_W {gf.W}", f"#define MEADOW {gf.MEADOW}", f"#define GROUND {gf.GROUND}",
         f"#define CHIMNEY_X {gf.CABIN[0] + 16}", f"#define CHIMNEY_Y {gf.CABIN[1] - 23}",
         f"#define STEPS {STEPS}", f"#define STEP_DUSK {DUSK}", f"#define STEP_DARK {DARK}", f"#define SKY_BYTES {sky_len}", f"#define CREDIT_ROW {CREDIT_ROW}", f"#define CREDIT_AT {CREDIT_AT}", f"#define TOYS {len(toys)}"]
    h += [f"#define TOY_{t.upper()} {i}" for i, t in enumerate(toys)]
    h += [f"#define {n.upper()}_BYTES {len(d)}" for n, d in blobs.items()]
    for who, frames in dogs:
        for i, f in enumerate(frames):
            base = f[0].rstrip("0123456789")
            if not i or frames[i - 1][0].rstrip("0123456789") != base:       # a move's first frame
                h.append(f"#define {who.upper()}_{base.upper()} {i}")
    h += [f"#define M_{n.upper()} {where[n]}" for n in metas] + [f"#define M_{n.upper()}_F {where[n + '_f']}" for n in ("woof0", "woof1")]
    h += [f"extern const char {n};" for n in ("bg1_tiles", "bg2_tiles", "bg3_tiles", "bg1_map", "bg2_map", "bg2_cols", "bg2_arch", "bg3_map", "hud_map", "credit_tiles", "credit_map", "obj_tiles", "palettes", "skies", "metas")] + ["extern const u16 zy_frames[];", "extern const u16 sh_frames[];"]
    h += [f"extern const u16 {n}_bank;" for n in ("hud_map", "bg1_map", "bg2_cols", "bg2_arch")]
    h += ["#endif", ""]
    (out.parent / "art.h").write_text("\n".join(h))
    print(f"art: BG1 {len(big1.data)} tiles, BG2 {len(big2.data)}, BG3 {len(big3.data)}; sprites {static_used} of 512 names; "
          f"cells a frame up to {worst}; frames {sum(map(len, banks)) // 1024} KB in {len(banks)} banks")
    if "--sheet" in sys.argv:
        from PIL import Image
        im = Image.new("RGB", (288 * 2, 224 * 4))
        for k, s in enumerate((0, 42, DUSK, 63)):
            for y in range(224):
                for x in range(288):
                    v = front[y][x] or arch[y][x] or 0
                    c = row[s][v] if v else row[s][ix["sky3"]]
                    im.putpixel((x, y + 224 * k), (c >> 16, c >> 8 & 255, c & 255))
                    im.putpixel((x + 288, y + 224 * k), tuple([(row[s][front[y][x]] >> q & 255) for q in (16, 8, 0)]) if front[y][x] else (255, 0, 255))
        im.save(sys.argv[sys.argv.index("--sheet") + 1])


if __name__ == "__main__":
    main()
