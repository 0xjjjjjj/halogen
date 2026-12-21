#!/usr/bin/env python3
"""Item 5: composite ALL geometry packets of one capture frame over the
reference, one colour per packet (palette by index), under mapping A or B.
The correct display mapping makes sane meshes land on the reference objects;
the wrong one scatters them. Usage: i5_composite.py <frame> <mapping> [bin]
"""
import colorsys
import os
import struct
import sys

from PIL import Image

from i5_captures import decode_packet
from i5_raster import HERE, REF, W, H, fill_tri, map_point, triangles_from_verts


def main():
    frame = int(sys.argv[1])
    mapping = sys.argv[2]
    binp = sys.argv[3] if len(sys.argv) > 3 else os.path.join(HERE, "i5b_gifpackets.bin")
    data = open(binp, "rb").read()
    off = 0
    pkts = []
    while off + 32 <= len(data):
        lo, hi, f, ofx, ofy, size = struct.unpack_from("<QQIIII", data, off)
        if off + 32 + size > len(data):
            break
        payload = data[off + 32:off + 32 + size]
        off += 32 + size
        if f != frame:
            continue
        nloop, regs, pre, ptype, verts = decode_packet(lo, hi, payload)
        if not verts:
            continue
        for v in verts:
            v["bx"] = v["x"] / 16.0 - (ofx >> 4)
            v["by"] = v["y"] / 16.0 - (ofy >> 4)
        pkts.append((lo, ptype, verts))
    img = Image.open(REF).convert("RGBA")
    px = img.load()
    drawn = 0
    for idx, (lo, ptype, verts) in enumerate(pkts):
        hue = (idx * 137.508) % 360.0 / 360.0   # golden-angle spread
        r, g, b = colorsys.hsv_to_rgb(hue, 0.9, 1.0)
        col = (int(r * 255), int(g * 255), int(b * 255))
        n = 0
        for tri in triangles_from_verts(verts):
            n += fill_tri(px, [map_point(v, mapping) for v in tri], col)
        if n:
            drawn += 1
    out = os.path.join(HERE, "i5_comp_%d_%s.png" % (frame, mapping))
    img.save(out)
    print("frame %d mapping %s: %d/%d packets drew pixels -> %s"
          % (frame, mapping, drawn, len(pkts), out))


if __name__ == "__main__":
    main()
