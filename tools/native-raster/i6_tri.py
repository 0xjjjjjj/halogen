#!/usr/bin/env python3
"""Render one captured packet as a TRIANGLE LIST (every 3 vertices in order)
under both mappings; the TRISTRIP assembly gives slivers for these packets.
Usage: i6_tri.py <frame> <lo_suffix_hex> [bin]"""
import os
import struct
import sys

from PIL import Image

from i5_captures import decode_packet
from i5_raster import OVERLAY, REF, W, H, fill_tri, map_point

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    frame = int(sys.argv[1])
    want = int(sys.argv[2], 16)
    binp = sys.argv[3] if len(sys.argv) > 3 else "/tmp/i6_gifpackets.bin"
    data = open(binp, "rb").read()
    off = 0
    while off + 32 <= len(data):
        lo, hi, f, ofx, ofy, size = struct.unpack_from("<QQIIII", data, off)
        if off + 32 + size > len(data):
            break
        if f == frame and (lo & 0xFFFFFFFF) == want:
            nloop, regs, pre, ptype, verts = decode_packet(
                lo, hi, data[off + 32:off + 32 + size])
            for v in verts:
                v["bx"] = v["x"] / 16.0 - (ofx >> 4)
                v["by"] = v["y"] / 16.0 - (ofy >> 4)
            for mapping in ("A", "B"):
                img = Image.open(REF).convert("RGBA")
                px = img.load()
                n = 0
                for i in range(0, len(verts) - 2, 3):
                    n += fill_tri(px, [map_point(v, mapping)
                                       for v in verts[i:i + 3]], OVERLAY[:3])
                img.save(os.path.join(HERE, "i6_tri_%d_%04x_%s.png"
                                      % (frame, want, mapping)))
                print("lo=0x%016x n=%d ptype=%s mapping %s: tris=%d px=%d"
                      % (lo, len(verts), ptype, mapping,
                         len(verts) // 3, n))
            return
        off += 32 + size
    print("not found")


if __name__ == "__main__":
    main()
