#!/usr/bin/env python3
"""Item 5 step 1 (hut test): find hut-mesh packets in the i5a capture and check
which display mapping puts them on the hut in docs/reference/pcsx2-charcreate-640x448.png.

Hut box in the reference: x[180,460] y[0,230] (thatch + wall). Character box
x[370,590] y[20,430] is used as a wrong-placement detector. For each candidate
packet (frame f, top-of-frame bbox) we count filled pixels of its flat-fill
overlay inside each box under mapping A (sx = bx - 640) and B (sx = bx / 2),
and write per-packet overlay PNGs for viewing. Usage: i5_hut.py [frame] [maxpk]
"""
import os
import struct
import sys

from PIL import Image

from i5_captures import decode_packet
from i5_raster import OVERLAY, REF, W, H, fill_tri, map_point, triangles_from_verts

HERE = os.path.dirname(os.path.abspath(__file__))
FRAME = int(sys.argv[1]) if len(sys.argv) > 1 else 5001
MAXPK = int(sys.argv[2]) if len(sys.argv) > 2 else 8
HUT = (180, 0, 460, 230)
CHAR = (370, 20, 590, 430)


def boxes(img):
    return img.load()


def main():
    binp = (sys.argv[3] if len(sys.argv) > 3
            else os.path.join(HERE, "i5_gifpackets.bin"))
    data = open(binp, "rb").read()
    off = 0
    cands = []
    while off + 32 <= len(data):
        lo, hi, frame, ofx, ofy, size = struct.unpack_from("<QQIIII", data, off)
        if off + 32 + size > len(data):
            break
        payload = data[off + 32:off + 32 + size]
        off += 32 + size
        if frame != FRAME:
            continue
        nloop, regs, pre, ptype, verts = decode_packet(lo, hi, payload)
        if not verts or ptype != 4:
            continue
        for v in verts:
            v["bx"] = v["x"] / 16.0 - (ofx >> 4)
            v["by"] = v["y"] / 16.0 - (ofy >> 4)
        xs = [v["bx"] for v in verts]
        ys = [v["by"] for v in verts]
        # top-of-frame packet: mostly above y=260 buffer, meaningful width
        if max(ys) > 260 or (max(xs) - min(xs)) < 60:
            continue
        cands.append((lo, verts, min(xs), max(xs), min(ys), max(ys)))
    # rank by bbox area descending
    cands.sort(key=lambda c: -(c[3] - c[2]) * (c[5] - c[4]))
    print("frame %d: %d top-of-frame tristrip candidates" % (FRAME, len(cands)))
    ref = Image.open(REF).convert("RGBA")
    for idx, (lo, verts, x0, x1, y0, y1) in enumerate(cands[:MAXPK]):
        row = "[%02d] lo=0x%016x n=%d bx[%.0f,%.0f] by[%.0f,%.0f]" % (
            idx, lo, len(verts), x0, x1, y0, y1)
        for mapping in ("A", "B"):
            img = ref.copy()
            px = img.load()
            for tri in triangles_from_verts(verts):
                fill_tri(px, [map_point(v, mapping) for v in tri], OVERLAY[:3])
            # count overlay-colored pixels in each box
            hcount = ccount = 0
            for y in range(H):
                for x in range(W):
                    r, g, b, a = px[x, y]
                    if (r, g, b) != OVERLAY[:3]:
                        continue
                    if HUT[0] <= x < HUT[2] and HUT[1] <= y < HUT[3]:
                        hcount += 1
                    if CHAR[0] <= x < CHAR[2] and CHAR[1] <= y < CHAR[3]:
                        ccount += 1
            row += " | %s hut=%d char=%d" % (mapping, hcount, ccount)
            img.save(os.path.join(HERE, "i5_hut_%02d_%s.png" % (idx, mapping)))
        print(row)


if __name__ == "__main__":
    main()
