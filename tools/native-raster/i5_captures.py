#!/usr/bin/env python3
"""Item 5: parse the [tmp] GSCAP capture (/tmp/i5_gifpackets.bin) from run i5a.

Record layout (vendor gs_frontend.cpp [tmp] hook): lo u64, hi u64, frame u32,
ofx u32, ofy u32, payloadBytes u32, payload bytes. Each record is one packed-GIF
tag. Vertices decode with the same register semantics as i5_decode.py (write-
RegisterPacked cases 0x1/0x3/0x4). PRIM: PRE bit (lo>>46) -> type = (lo>>47)&7.
Projects each unique packet under mapping A (sx = bx - 640) and B (sx = bx / 2)
and writes flat-fill overlays on the reference. Usage: i5_captures.py [only_idx]
"""
import json
import os
import struct
import sys

from PIL import Image

from i5_raster import FILL, OVERLAY, REF, W, H, fill_tri, map_point, triangles_from_verts

HERE = os.path.dirname(os.path.abspath(__file__))
BIN = sys.argv[1] if len(sys.argv) > 1 else "/tmp/i5_gifpackets.bin"


def decode_packet(lo, hi, payload):
    nloop = lo & 0x7FFF
    nreg = (lo >> 60) & 0xF or 16
    regs = [(hi >> (i * 4)) & 0xF for i in range(nreg)]
    pre = (lo >> 46) & 1
    ptype = ((lo >> 47) & 0x7FF) & 7 if pre else None
    verts = []
    cur = {}
    off = 0
    for _ in range(nloop):
        for r in regs:
            l, h = struct.unpack_from("<QQ", payload, off)
            off += 16
            if r == 0x4 or r == 0x5:
                cur = dict(
                    x=l & 0xFFFF, y=(l >> 32) & 0xFFFF,
                    z=((h >> 4) & 0xFFFFFF) if r == 0x4 else (h & 0xFFFFFF),
                    fog=(h >> 36) & 0xFF if r == 0x4 else cur.get("fog", 0),
                    adk=(h >> 47) & 1,
                    u=cur.get("u", 0), v=cur.get("v", 0),
                    r=cur.get("r", 0), g=cur.get("g", 0),
                    b=cur.get("b", 0), a=cur.get("a", 0))
                verts.append(cur)
            elif r == 0x1:
                cur.update(r=l & 0xFF, g=(l >> 32) & 0xFF,
                           b=h & 0xFF, a=(h >> 32) & 0xFF)
            elif r == 0x3:
                cur.update(u=l & 0x3FFF, v=(l >> 32) & 0x3FFF)
    return nloop, regs, pre, ptype, verts


def main():
    data = open(BIN, "rb").read()
    off = 0
    seen = {}
    order = []
    while off + 32 <= len(data):
        lo, hi, frame, ofx, ofy, size = struct.unpack_from("<QQIIII", data, off)
        if off + 32 + size > len(data):
            break  # run was killed mid-write; drop the truncated tail record
        payload = data[off + 32:off + 32 + size]
        off += 32 + size
        key = (lo, hi, size, hash(payload[:64]))
        if key in seen:
            seen[key]["frames"].append(frame)
            continue
        rec = dict(lo=lo, hi=hi, frame=frame, frames=[frame], ofx=ofx,
                   ofy=ofy, size=size, payload=payload)
        nloop, regs, pre, ptype, verts = decode_packet(lo, hi, payload)
        rec.update(nloop=nloop, regs=regs, pre=pre, ptype=ptype)
        for v in verts:
            v["bx"] = v["x"] / 16.0 - (ofx >> 4)
            v["by"] = v["y"] / 16.0 - (ofy >> 4)
        rec["verts"] = verts
        seen[key] = rec
        order.append(key)
    print("records=%d unique=%d" % (len(order) + sum(
        len(seen[k]["frames"]) - 1 for k in order), len(order)))
    for idx, key in enumerate(order):
        rec = seen[key]
        vs = rec["verts"]
        if not vs:
            continue
        xs = [v["bx"] for v in vs]
        ys = [v["by"] for v in vs]
        print("[%02d] f=%s..%s n=%d lo=0x%016x v0=(%d,%d) nloop=%d ptype=%s "
              "xy=(%d,%d) bx[%.0f,%.0f] by[%.0f,%.0f]"
              % (idx, rec["frames"][0], rec["frames"][-1], len(rec["frames"]),
                 rec["lo"], vs[0]["x"], vs[0]["y"], rec["nloop"], rec["ptype"],
                 rec["ofx"], rec["ofy"], min(xs), max(xs), min(ys), max(ys)))
        if len(sys.argv) > 2:
            continue
        for mapping in ("A", "B"):
            img = Image.open(REF).convert("RGBA")
            px = img.load()
            for tri in triangles_from_verts(vs):
                fill_tri(px, [map_point(v, mapping) for v in tri],
                         OVERLAY[:3])
            out = os.path.join(HERE, "i5_cap_%02d_%s.png" % (idx, mapping))
            img.save(out)
    print("overlays written under", HERE)


if __name__ == "__main__":
    main()
