#!/usr/bin/env python3
"""Round-2 item 2: rasterise the 82-vertex walkway TRISTRIP with per-vertex UVs
sampled from a decoded PSMT8 texture, under mapping B (screen x = buffer x / 2),
over a crop of the reference. FST => UV affine in screen space.

Usage: i7_walk_tex.py <vram.bin> <tbp0> <tbw> <cbp> <out.png> [mapping]
"""
import json
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from i5_raster import triangles_from_verts
from i7_tex import addr_p8, palette, MEM, read_c32

HERE = os.path.dirname(os.path.abspath(__file__))
REF = "/home/j/git/halogen/docs/reference/pcsx2-charcreate-640x448.png"
W, H = 640, 448


def texel_rgb(vram, pal, csa, tbp0, tbw, x, y):
    idx = vram[addr_p8(vram, tbp0, tbw, x, y) & (MEM - 1)]
    c = pal[(csa + idx) & 0xFF]
    return (c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF)


def main():
    vram = open(sys.argv[1], "rb").read()
    tbp0, tbw, cbp = (int(a) for a in sys.argv[2:5])
    out = sys.argv[5]
    mapping = sys.argv[6] if len(sys.argv) > 6 else "B"
    verts = json.load(open(os.path.join(HERE, "i5_walk_verts.json")))
    pal = palette(vram, cbp, 0)
    img = Image.open(REF).convert("RGBA")
    px = img.load()
    n = 0
    for tri in triangles_from_verts(verts):
        pts = []
        for v in tri:
            bx, by = v["bx"], v["by"]
            sx = bx - 640.0 if mapping == "A" else bx / 2.0
            pts.append((sx, by, v["u"] / 16.0, v["v"] / 16.0))
        (x0, y0, u0, v0), (x1, y1, u1, v1), (x2, y2, u2, v2) = pts
        den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(den) < 1e-9:
            continue
        minx = max(0, int(min(x0, x1, x2)))
        maxx = min(W - 1, int(max(x0, x1, x2)) + 1)
        miny = max(0, int(min(y0, y1, y2)))
        maxy = min(H - 1, int(max(y0, y1, y2)) + 1)
        for y in range(miny, maxy + 1):
            cy = y + 0.5
            for x in range(minx, maxx + 1):
                cx = x + 0.5
                w0 = ((y1 - y2) * (cx - x2) + (x2 - x1) * (cy - y2)) / den
                w1 = ((y2 - y0) * (cx - x2) + (x0 - x2) * (cy - y2)) / den
                w2 = 1.0 - w0 - w1
                if w0 < 0 or w1 < 0 or w2 < 0:
                    continue
                u = w0 * u0 + w1 * u1 + w2 * u2
                v = w0 * v0 + w1 * v1 + w2 * v2
                tx = int(u) % (tbw * 64)
                ty = int(v) % 256
                px[x, y] = texel_rgb(vram, pal, 0, tbp0, tbw, tx, ty) + (255,)
                n += 1
    img.save(out)
    print("%s: %d px -> %s" % (mapping, n, out))


if __name__ == "__main__":
    main()
