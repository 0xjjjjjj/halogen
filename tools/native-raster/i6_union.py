#!/usr/bin/env python3
"""Union overlay: all packets of one frame whose bbox (under the mapping's own
projection) overlaps the hut box get flat-filled; the correct mapping should
make the union trace the hut silhouette. Usage: i6_union.py <frame>"""
import os
import struct
import sys

from PIL import Image

from i5_captures import decode_packet
from i5_raster import OVERLAY, REF, W, H, fill_tri, map_point, triangles_from_verts

HERE = os.path.dirname(os.path.abspath(__file__))
HUT = (170, 0, 470, 250)


def main():
    frame = int(sys.argv[1])
    binp = sys.argv[3] if len(sys.argv) > 3 else "/tmp/i6_gifpackets.bin"
    data = open(binp, "rb").read()
    off = 0
    pkts = []
    while off + 32 <= len(data):
        lo, hi, f, ofx, ofy, size = struct.unpack_from("<QQIIII", data, off)
        if off + 32 + size > len(data):
            break
        if f == frame:
            nloop, regs, pre, ptype, verts = decode_packet(
                lo, hi, data[off + 32:off + 32 + size])
            for v in verts:
                v["bx"] = v["x"] / 16.0 - (ofx >> 4)
                v["by"] = v["y"] / 16.0 - (ofy >> 4)
            if verts:
                pkts.append((lo, verts))
        off += 32 + size
    for mapping in ("A", "B"):
        img = Image.open(REF).convert("RGBA")
        px = img.load()
        used = []
        for lo, verts in pkts:
            pts = [map_point(v, mapping) for v in verts]
            x0 = min(p[0] for p in pts)
            x1 = max(p[0] for p in pts)
            y0 = min(p[1] for p in pts)
            y1 = max(p[1] for p in pts)
            if x1 < HUT[0] or x0 > HUT[2] or y1 < HUT[1] or y0 > HUT[3]:
                continue
            if (x1 - x0) < 20 or (y1 - y0) < 20:
                continue
            used.append(lo)
            for tri in triangles_from_verts(verts):
                fill_tri(px, [map_point(v, mapping) for v in tri], OVERLAY[:3])
        img.save(os.path.join(HERE, "i6_union_%d_%s.png" % (frame, mapping)))
        print("frame %d mapping %s: %d packets in hut zone -> i6_union_%d_%s.png"
              % (frame, mapping, len(used), frame, mapping))


if __name__ == "__main__":
    main()
