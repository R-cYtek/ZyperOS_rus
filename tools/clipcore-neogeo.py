#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A Neo Geo program of our own, for FBNeo's row in diatom/src/clipcores.h: no
free game comes with that machine's system ROM, so that is made here too, and no
file of anybody else is needed.

    python3 tools/clipcore-neogeo.py DIR
    sh mk/clipcores-check.sh fbneo_libretro.so DIR/fbneo/patched/nam1975.zip DIR

The 68000 moves 380 sprites each picture by the buttons and a count, counts as
fast as it can, and adds up what the Z80 sends at a pace of its own. Both sums
are on the screen, so a picture is the same only where both processors and the
picture chip stand as they stood. The files have the names of a set that FBNeo
knows, in the folder where it takes a set by its names alone."""
import os
import random, struct, sys, zipfile
R = random.Random(5)
w = lambda *a: b''.join(struct.pack('>H', x) for x in a)
code = bytearray(); at = {}
def put(*a): code.extend(w(*a))
def back(op, label): d = at[label] - (len(code) + 2); put(op, d & 0xFFFF)          # dbra
def bra(label): d = at[label] - (len(code) + 2); put(0x6000, d & 0xFFFF)
def here(n): at[n] = len(code)
RND = (0xEB5A, 0x0642, 0x3619)                                   # rol.w #5,d2; addi.w #$3619,d2
put(0x46FC, 0x2700, 0x13C0, 0x0030, 0x0001)                      # no interrupt; the watchdog
put(0x41F9, 0x0010, 0x0000, 0x323C, 0x07FF); here('a'); put(0x4258); back(0x51C9, 'a')                       # its memory is empty
put(0x41F9, 0x0040, 0x0000, 0x323C, 0x0FFF, 0x343C, 0x1234); here('b'); put(*RND, 0x30C2); back(0x51C9, 'b')   # the colours
put(0x43F9, 0x003C, 0x0000, 0x337C, 0x0001, 0x0004)              # the picture chip, one word on with each write
def fill(frm, n, *each): put(0x32BC, frm, 0x323C, n - 1); here('f'); put(*each, 0x13C0, 0x0030, 0x0001); back(0x51C9, 'f')
fill(0x0000, 0x5F40, *RND, 0x3342, 0x0002)                       # the sprites' tiles
fill(0x7000, 0x0500, *RND, 0x3342, 0x0002)                       # the page over them
fill(0x8000, 380, 0x337C, 0x0FFF, 0x0002)                        # full size
put(0x46FC, 0x2000)
here('main'); put(0x52B9, 0x0010, 0x0000, 0x7600, 0x1639, 0x0032, 0x0000, 0xD779, 0x0010, 0x0004); bra('main')
here('vbl'); put(0x13C0, 0x0030, 0x0001, 0x33FC, 0x0004, 0x003C, 0x000C, 0x1839, 0x0030, 0x0000, 0x4604, 0x0244, 0x00FF)
put(0xD979, 0x0010, 0x0006, 0x5279, 0x0010, 0x0008, 0x13C4, 0x0032, 0x0000)
put(0x3E39, 0x0010, 0x0008, 0xDE79, 0x0010, 0x0006, 0xEF4F)       # where they stand: the count and the buttons
put(0x32BC, 0x8200, 0x3C3C, 379); here('y'); put(0x3A07, 0x0245, 0xFF80, 0x0045, 0x0008, 0x3345, 0x0002, 0x0647, 0x2513); back(0x51CE, 'y')
put(0x32BC, 0x8400, 0x3C3C, 379); here('x'); put(0x3347, 0x0002, 0x0647, 0x5A81); back(0x51CE, 'x')
put(0x32BC, 0x7105)
for a in (2, 4, 6, 8): put(0x3A39, 0x0010, a, 0x3345, 0x0002)
put(0x4E73)
BASE = 0xC00400
bios = bytearray(0x20000); vec = [BASE + at['main']] * 64; vec[0] = 0x10F300; vec[1] = BASE; vec[25] = BASE + at['vbl']
bios[:256] = b''.join(struct.pack('>I', v) for v in vec); bios[0x400:0x400 + len(code)] = code
def swap(b): b = bytearray(b); b[::2], b[1::2] = b[1::2], b[::2]; return bytes(b)
z = bytearray(0x20000); z[:10] = bytes.fromhex('f331ffff2100f8c31000'); z[0x10:0x19] = bytes.fromhex('db00863c77d30c18f7'); z[0x66:0x68] = b'\xed\x45'
rnd = lambda n: R.randbytes(n)
if len(sys.argv) != 2:
    sys.exit(__doc__)
D = f'{sys.argv[1]}/fbneo/patched'
os.makedirs(D, exist_ok=True)
def pack(name, files):
    with zipfile.ZipFile(f'{D}/{name}.zip', 'w', zipfile.ZIP_DEFLATED) as f:
        for k, v in files.items(): f.writestr(k, v)
pack('neogeo', {'sp-s3.sp1': swap(bios), 'sm1.sm1': bytes(z), 'sfix.sfix': rnd(0x20000), '000-lo.lo': rnd(0x20000)})
pack('nam1975', {'001-p1.p1': swap(bios) * 4, '001-s1.s1': rnd(0x20000), **{f'001-c{i}.c{i}': rnd(0x80000) for i in range(1, 7)}, '001-m1.m1': bytes(z) * 2,
                 **{f'001-v{i}.v{i}': rnd(0x80000) for i in (11, 21, 22, 23)}})
