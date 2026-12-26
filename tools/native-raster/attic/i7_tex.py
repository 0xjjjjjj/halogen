#!/usr/bin/env python3
"""Round-2 item 2: decode PSMT8 textures (+ CT32 CLUT) out of a raw GS VRAM
dump, using the vendor's pixel-storage address arithmetic (ps2_gs_memory.h
PixelStorageTraits, gs_cpu_backend.cpp LoadClutUnlocked/LookupCLUT).

PSMT8: page extent 128x64 px, block 8x4, column 16x16; tbp0 in 256 B blocks.
PageId(base,bw,x,y) = base/32 + (y/64)*((bw*64)/128) + x/128.
table[block][y][x] = ((block + BlockId)*256) + ColumnId.
CLUT (cpsm CT32, csm 0): entry e read at C32 (cbp, bw=1) at the CSM1-swizzled
index; dest = e (loadCsm1Suffix), lookup index = (csa-base + e) & 0xFF.

Usage: i7_tex.py <vram.bin> <tbp0> <tbw> <cbp> [csa] [out.png]
"""
import struct
import sys

from PIL import Image

BLOCK_P8 = [
    [0, 1, 4, 5, 16, 17, 20, 21],
    [2, 3, 6, 7, 18, 19, 22, 23],
    [8, 9, 12, 13, 24, 25, 28, 29],
    [10, 11, 14, 15, 26, 27, 30, 31],
]
COL_P8 = [
    [0, 4, 16, 20, 32, 36, 48, 52, 2, 6, 18, 22, 34, 38, 50, 54],
    [8, 12, 24, 28, 40, 44, 56, 60, 10, 14, 26, 30, 42, 46, 58, 62],
    [33, 37, 49, 53, 1, 5, 17, 21, 35, 39, 51, 55, 3, 7, 19, 23],
    [41, 45, 57, 61, 9, 13, 25, 29, 43, 47, 59, 63, 11, 15, 27, 31],
    [96, 100, 112, 116, 64, 68, 80, 84, 98, 102, 114, 118, 66, 70, 82, 86],
    [104, 108, 120, 124, 72, 76, 88, 92, 106, 110, 122, 126, 74, 78, 90, 94],
    [65, 69, 81, 85, 97, 101, 113, 117, 67, 71, 83, 87, 99, 103, 115, 119],
    [73, 77, 89, 93, 105, 109, 121, 125, 75, 79, 91, 95, 107, 111, 123, 127],
    [128, 132, 144, 148, 160, 164, 176, 180, 130, 134, 146, 150, 162, 166, 178, 182],
    [136, 140, 152, 156, 168, 172, 184, 188, 138, 142, 154, 158, 170, 174, 186, 190],
    [161, 165, 177, 181, 129, 133, 145, 149, 163, 167, 179, 183, 131, 135, 147, 151],
    [169, 173, 185, 189, 137, 141, 153, 157, 171, 175, 187, 191, 139, 143, 155, 159],
    [224, 228, 240, 244, 192, 196, 208, 212, 226, 230, 242, 246, 194, 198, 210, 214],
    [232, 236, 248, 252, 200, 204, 216, 220, 234, 238, 250, 254, 202, 206, 218, 222],
    [193, 197, 209, 213, 225, 229, 241, 245, 195, 199, 211, 215, 227, 231, 243, 247],
    [201, 205, 217, 221, 233, 237, 249, 253, 203, 207, 219, 223, 235, 239, 251, 255],
]
BLOCK_C32 = [
    [0, 1, 4, 5, 16, 17, 20, 21],
    [2, 3, 6, 7, 18, 19, 22, 23],
    [8, 9, 12, 13, 24, 25, 28, 29],
    [10, 11, 14, 15, 26, 27, 30, 31],
]
COL_C32 = [
    [0, 1, 4, 5, 8, 9, 12, 13],
    [2, 3, 6, 7, 10, 11, 14, 15],
    [16, 17, 20, 21, 24, 25, 28, 29],
    [18, 19, 22, 23, 26, 27, 30, 31],
    [32, 33, 36, 37, 40, 41, 44, 45],
    [34, 35, 38, 39, 42, 43, 46, 47],
    [48, 49, 52, 53, 56, 57, 60, 61],
    [50, 51, 54, 55, 58, 59, 62, 63],
]


def build_p8_table():
    tab = []
    for b in range(32):
        rows = []
        for y in range(64):
            row = []
            for x in range(128):
                bid = BLOCK_P8[(y // 16) % 4][(x // 8) % 4]
                cid = COL_P8[y % 16][x % 16]
                row.append((b + bid) * 256 + cid)
            rows.append(row)
        tab.append(rows)
    return tab


def build_c32_table():
    tab = []
    for b in range(32):
        rows = []
        for y in range(32):
            row = []
            for x in range(64):
                bid = BLOCK_C32[(y // 8) % 4][(x // 8) % 4]
                cid = COL_C32[y % 8][x % 8]
                row.append((b + bid) * 64 + cid)
            rows.append(row)
        tab.append(rows)
    return tab


P8_TAB = build_p8_table()
C32_TAB = build_c32_table()
MEM = 4 * 1024 * 1024


def addr_p8(vram, tbp0, tbw, x, y):
    page = tbp0 // 32 + (y // 64) * ((tbw * 64) // 128) + x // 128
    blk = tbp0 % 32
    return page * 8192 + P8_TAB[blk][y % 64][x % 128]


def read_c32(vram, cbp, bw, x, y):
    page = cbp // 32 + (y // 32) * ((bw * 64) // 64) + x // 64
    blk = cbp % 32
    off = page * 8192 + C32_TAB[blk][y % 32][x % 64]
    off &= MEM - 4
    return struct.unpack_from("<I", vram, off)[0]


def swz_csm1(i):
    return (i & ~0x18) | ((i & 8) << 1) | ((i & 0x10) >> 1)


def palette(vram, cbp, csa=0):
    pal = [None] * 256
    for e in range(256):
        s = swz_csm1(e)
        pal[e] = read_c32(vram, cbp, 1, s & 0xF, s >> 4)
    return pal


def main():
    vram = open(sys.argv[1], "rb").read()
    tbp0, tbw, cbp = int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
    csa = int(sys.argv[5], 0) if len(sys.argv) > 5 else 0
    out = sys.argv[6] if len(sys.argv) > 6 else "/tmp/i7_tex.png"
    w = min(tbw * 64, 1024)
    h = 256
    pal = palette(vram, cbp, csa)
    img = Image.new("RGB", (w, h))
    px = img.load()
    base = (csa & 0xF) << 4
    for y in range(h):
        for x in range(w):
            idx = vram[addr_p8(vram, tbp0, tbw, x, y) & (MEM - 1)]
            c = pal[(base + idx) & 0xFF]
            px[x, y] = (c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF)
    img = img.resize((w * 2, h * 2), Image.NEAREST)
    img.save(out)
    print("wrote %s %dx%d texels (tbp0=%d tbw=%d cbp=0x%x csa=%d)"
          % (out, w, h, tbp0, tbw, cbp, csa))


if __name__ == "__main__":
    main()
