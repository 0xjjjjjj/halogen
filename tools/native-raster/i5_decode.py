#!/usr/bin/env python3
"""Item 5: decode the 82-vertex XGKICK packet from i4f_data.bin (item 4 replay).

Layout settled against vendor gs_frontend.cpp writeRegisterPacked (packed GIF,
tag at 0x2FB0, payload 82 x 48 B at 0x2FC0; registers in tag order UV/RGBAQ/
XYZF2, 16 B per register per vertex):
  UV    : u = w0 & 0x3FFF, v = w1 & 0x3FFF   (lo&0x3FFF, (lo>>32)&0x3FFF)
  RGBAQ : R,G,B,A = low byte of w4..w7       (bytes 0,4,8,12 of the register)
  XYZF2 : x = w8 & 0xFFFF, y = w9 & 0xFFFF,
          hi = (w11<<32)|w10, z = (hi>>4)&0xFFFFFF,
          fog = (hi>>36)&0xFF, adk = (hi>>47)&1
XYOFFSET (22528, 29184) from i4z_gsview.txt -> buffer coords
bx = x/16 - (22528>>4), by = y/16 - (29184>>4). Writes i5_walk_verts.json.
"""
import json
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
TAG_OFF = 0x2FB0
PAY_OFF = 0x2FC0
XYOF_X, XYOF_Y = 22528, 29184


def main():
    data = open(os.path.join(HERE, "i4f_data.bin"), "rb").read()
    lo, hi = struct.unpack_from("<QQ", data, TAG_OFF)
    nloop = lo & 0x7FFF
    nreg = (lo >> 60) & 0xF or 16
    regs = [(hi >> (i * 4)) & 0xF for i in range(nreg)]
    assert regs == [0x3, 0x1, 0x4], regs
    verts = []
    for i in range(nloop):
        w = struct.unpack_from("<12I", data, PAY_OFF + 48 * i)
        h = (w[11] << 32) | w[10]
        verts.append(dict(
            i=i, u=w[0] & 0x3FFF, v=w[1] & 0x3FFF,
            r=w[4] & 0xFF, g=w[5] & 0xFF, b=w[6] & 0xFF, a=w[7] & 0xFF,
            x=w[8] & 0xFFFF, y=w[9] & 0xFFFF,
            z=(h >> 4) & 0xFFFFFF, fog=(h >> 36) & 0xFF, adk=(h >> 47) & 1,
            bx=round((w[8] & 0xFFFF) / 16.0 - (XYOF_X >> 4), 4),
            by=round((w[9] & 0xFFFF) / 16.0 - (XYOF_Y >> 4), 4)))
    json.dump(verts, open(os.path.join(HERE, "i5_walk_verts.json"), "w"))
    xs = [v["bx"] for v in verts]
    ys = [v["by"] for v in verts]
    print("nloop", nloop, "regs", [hex(r) for r in regs])
    print("buffer x [%.1f, %.1f] y [%.1f, %.1f]"
          % (min(xs), max(xs), min(ys), max(ys)))
    print("adk set", [v["i"] for v in verts if v["adk"]])
    print("distinct rgba", sorted({(v["r"], v["g"], v["b"], v["a"])
                                   for v in verts}))


if __name__ == "__main__":
    main()
