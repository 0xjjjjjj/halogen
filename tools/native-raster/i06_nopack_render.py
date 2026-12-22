#!/usr/bin/env python3
"""Round-2 item 6, attempt A5: draw the non-packed REGLIST position streams.

Vendor writeRegisterUnlocked queues GS_REG_XYZF2/XYZ2 writes as vertices and
vertexKicks per write, so REGLIST transfers draw real geometry; item 3's A5
dismissed them on shape heuristics and a walkway-signature test only. This
walks /tmp/i8_nopack.bin records (u32 frame, u32 size, buffer), assembles the
position vertices between PRIM writes, and rasterises them flat grey under
mapping B.

Usage: i06_nopack_render.py BIN --out PREFIX [--frames LO-HI] [--cum]
"""
import collections
import os
import struct
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from i0_world import assemble  # noqa: E402

W, H = 640, 448


# item 0: every charcreate packet draws under ctx0 xy=(22528, 29184)
OFX, OFY = 22528, 29184


def fill_tri(px, tri):
    pts = [((x / 16.0 - OFX / 16.0) / 2.0, y / 16.0 - OFY / 16.0)
           for (x, y) in tri]
    (x0, y0), (x1, y1), (x2, y2) = pts
    minx = max(0, int(min(x0, x1, x2)))
    maxx = min(W - 1, int(max(x0, x1, x2)) + 1)
    miny = max(0, int(min(y0, y1, y2)))
    maxy = min(H - 1, int(max(y0, y1, y2)) + 1)
    if maxx < minx or maxy < miny:
        return 0
    n = 0
    den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
    if abs(den) < 1e-9:
        return 0
    for y in range(miny, maxy + 1):
        cy = y + 0.5
        for x in range(minx, maxx + 1):
            cx = x + 0.5
            w0 = ((y1 - y2) * (cx - x2) + (x2 - x1) * (cy - y2)) / den
            w1 = ((y2 - y0) * (cx - x2) + (x0 - x2) * (cy - y2)) / den
            if w0 < 0 or w1 < 0 or (1.0 - w0 - w1) < 0:
                continue
            px[x, y] = (150, 140, 130, 255)
            n += 1
    return n


def transfer_verts(buf):
    """Yield (prim_type, [verts]) groups for REGLIST position streams."""
    o = 0
    prim = 3
    verts = []
    out = []
    while o + 16 <= len(buf):
        lo, hi = struct.unpack_from("<QQ", buf, o)
        o += 16
        nloop = lo & 0x7FFF
        flg = (lo >> 58) & 3
        nreg = (lo >> 60) & 0xF or 16
        regs = [(hi >> (i * 4)) & 0xF for i in range(nreg)]
        pre = (lo >> 46) & 1
        if pre:
            prim = (lo >> 47) & 0x7FF
        if flg == 1:
            for _ in range(nloop):
                for r in range(nreg):
                    if o + 8 > len(buf):
                        return out
                    v = struct.unpack_from("<Q", buf, o)[0]
                    o += 8
                    reg = regs[r]
                    if reg in (4, 5, 0xC, 0xD):
                        x = v & 0xFFFF
                        y = (v >> 16) & 0xFFFF
                        verts.append((x, y, (150, 140, 130, 255), False, 0))
            if (nloop * nreg) & 1:
                o += 8
        elif flg == 0:
            o += nloop * nreg * 16
        elif flg in (2, 3):
            o += nloop * 16
        if verts and len(verts) >= 3:
            out.append((prim, list(verts)))
            verts = []
    return out


def main():
    args = sys.argv[1:]
    binp = "/tmp/i8_nopack.bin"
    out = "/tmp/i06_np"
    lo = hi = None
    cum = False
    for a in args:
        if a.endswith(".bin"):
            binp = a
        elif a.startswith("--out="):
            out = a.split("=", 1)[1]
        elif a.startswith("--frames="):
            lo, hi = (int(x) for x in a.split("=", 1)[1].split("-"))
        elif a == "--cum":
            cum = True
    data = open(binp, "rb").read()
    off = 0
    img = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    px = img.load()
    ntr = 0
    while off + 8 <= len(data):
        f, size = struct.unpack_from("<II", data, off)
        off += 8
        if off + size > len(data):
            break
        buf = data[off:off + size]
        off += size
        if lo is not None and not (lo <= f <= hi):
            continue
        groups = transfer_verts(buf)
        if not groups:
            continue
        ntr += 1
        for prim, verts in groups:
            for t in assemble(prim, verts):
                fill_tri(px, [(v[0], v[1]) for v in t])
        if not cum and ntr <= 4:
            img.save("%s_t%d_f%d.png" % (out, ntr, f))
            print("transfer f=%d groups=%d -> %s_t%d_f%d.png" % (f, len(groups), out, ntr, f))
            img = Image.new("RGBA", (W, H), (0, 0, 0, 255))
            px = img.load()
    img.save(out + ("_cum.png" if cum else "_last.png"))
    print("transfers with geometry streams:", ntr)


if __name__ == "__main__":
    main()
