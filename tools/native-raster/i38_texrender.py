#!/usr/bin/env python3
"""Round-2 item 8 A1: render the packed world stream (prov != 0x210) with its
per-packet texture state, decoding PSMT8 texels + CT32 CLUT from the run's VRAM
dump (i7_tex.py arithmetic). UVs from packed reg-3 slots (U=w0&0x3FFF,
V=w1&0x3FFF, texel = value/16, item 2 A1), wrap at the storage extent.
Painter order, persistent buffer, mapping B, scissor clip from the record.
Non-T8 packets draw flat vertex colour (counted separately).

Usage: i38_texrender.py BIN VRAM --upto=F --out=PREFIX [--onlytb=LIST]
"""
import os
import struct
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from i0_world import read_packets, assemble  # noqa: E402
import i7_tex  # noqa: E402

W, H = 640, 448
MEM = 4 * 1024 * 1024


def provenance(path, hdr=60):
    data = open(path, "rb").read()
    off = 0
    out = []
    while off + hdr <= len(data):
        _, _, _, _, _, size = struct.unpack_from("<QQIIII", data, off)
        if off + hdr + size > len(data):
            break
        out.append(struct.unpack_from("<H", data, off + 38)[0])
        off += hdr + size
    return out


def decode_uv(p):
    """Like i0_world.decode but verts carry (u, v) texel coords too."""
    lo, hi, payload = p["lo"], p["hi"], p["payload"]
    nloop = lo & 0x7FFF
    nreg = (lo >> 60) & 0xF or 16
    regs = [(hi >> (i * 4)) & 0xF for i in range(nreg)]
    if nloop * nreg * 16 > len(payload):
        return None
    posr = next((r for r in range(nreg) if regs[r] in (0x4, 0x5, 0xC, 0xD)), None)
    rgbr = next((r for r in range(nreg) if regs[r] == 0x1), None)
    uvrr = next((r for r in range(nreg) if regs[r] == 0x3), None)
    if posr is None:
        return None
    tagprim = ((lo >> 47) & 0x7FF) & 7 if (lo >> 46) & 1 else None
    ptype = tagprim if tagprim is not None else (p["ptype_rec"] or 3)
    ofx, ofy = p["ofx"], p["ofy"]
    verts = []
    for i in range(nloop):
        base = i * nreg * 16
        l = struct.unpack_from("<Q", payload, base + posr * 16)[0]
        h = struct.unpack_from("<Q", payload, base + posr * 16 + 8)[0]
        x = (l & 0xFFFF) / 16.0 - (ofx >> 4)
        y = ((l >> 32) & 0xFFFF) / 16.0 - (ofy >> 4)
        if rgbr is not None:
            w = struct.unpack_from("<4I", payload, base + rgbr * 16)
            col = (w[0] & 0xFF, w[1] & 0xFF, w[2] & 0xFF, w[3] & 0xFF)
        else:
            col = (200, 200, 200, 255)
        if uvrr is not None:
            w = struct.unpack_from("<4I", payload, base + uvrr * 16)
            uv = ((w[0] & 0x3FFF) / 16.0, (w[1] & 0x3FFF) / 16.0)
        else:
            uv = (0.0, 0.0)
        verts.append((x, y, col, False, (h >> 4) & 0xFFFFFF, uv))
    return ptype, verts


class Tex:
    def __init__(self, vram, tbp0, tbw, cbp, csa=0):
        self.w = min(tbw * 64, 1024)
        self.h = 256
        pal = i7_tex.palette(vram, cbp, csa)
        base = (csa & 0xF) << 4
        palarr = np.zeros((256, 3), dtype=np.uint8)
        for e in range(256):
            c = pal[e]
            palarr[e] = (c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF)
        raw = np.frombuffer(vram, dtype=np.uint8)
        addrs = np.empty((self.h, self.w), dtype=np.int64)
        for y in range(self.h):
            for x in range(self.w):
                addrs[y, x] = i7_tex.addr_p8(vram, tbp0, tbw, x, y)
        idx = raw[addrs & (MEM - 1)]
        self.arr = palarr[(base + idx) & 0xFF]


def fill_tri(pxarr, tri, tex, clip=None):
    """painter fill; verts are (x, y, col, adk, z, uv). Vectorised."""
    xs = np.array([v[0] / 2.0 for v in tri])  # mapping B
    ys = np.array([v[1] for v in tri])
    x0, y0 = xs[0], ys[0]
    x1, y1 = xs[1], ys[1]
    x2, y2 = xs[2], ys[2]
    minx = max(0, int(min(xs)))
    maxx = min(W - 1, int(max(xs)) + 1)
    miny = max(0, int(min(ys)))
    maxy = min(H - 1, int(max(ys)) + 1)
    if clip:
        cx0, cy0, cx1, cy1 = clip
        minx, maxx = max(minx, cx0), min(maxx, cx1)
        miny, maxy = max(miny, cy0), min(maxy, cy1)
    if maxx < minx or maxy < miny:
        return 0
    den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
    if abs(den) < 1e-9:
        return 0
    gx, gy = np.meshgrid(np.arange(minx, maxx + 1) + 0.5,
                         np.arange(miny, maxy + 1) + 0.5)
    w0 = ((y1 - y2) * (gx - x2) + (x2 - x1) * (gy - y2)) / den
    w1 = ((y2 - y0) * (gx - x2) + (x0 - x2) * (gy - y2)) / den
    w2 = 1.0 - w0 - w1
    inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
    if not inside.any():
        return 0
    if tex is None:
        col = tri[0][2]
        sub = pxarr[miny:maxy + 1, minx:maxx + 1]
        sub[inside] = (col[0], col[1], col[2])
    else:
        u = w0 * tri[0][5][0] + w1 * tri[1][5][0] + w2 * tri[2][5][0]
        v = w0 * tri[0][5][1] + w1 * tri[1][5][1] + w2 * tri[2][5][1]
        ui = (u.astype(np.int64) % tex.w)
        vi = (v.astype(np.int64) % tex.h)
        cols = tex.arr[vi, ui]
        sub = pxarr[miny:maxy + 1, minx:maxx + 1]
        sub[inside] = cols[inside]
    return int(inside.sum())


def main():
    args = sys.argv[1:]
    binp = next(a for a in args if a.endswith(".bin"))
    vram_path = next(a for a in args if "vram" in a)
    upto = 10**9
    out = "/tmp/i38_tex"
    onlytb = None
    for a in args:
        if a.startswith("--upto="):
            upto = int(a.split("=", 1)[1])
        if a.startswith("--out="):
            out = a.split("=", 1)[1]
        if a.startswith("--onlytb="):
            onlytb = {int(x) for x in a.split("=", 1)[1].split(",")}
    hdr = 60
    for a in args:
        if a.startswith("--hdr="):
            hdr = int(a.split("=", 1)[1])
    vram = open(vram_path, "rb").read()
    pkts = read_packets(binp, hdr=hdr)
    prov = provenance(binp, hdr=hdr)
    pxarr = np.zeros((H, W, 3), dtype=np.uint8)
    tcache = {}
    ntex = nflat = nskip = 0
    for i, p in enumerate(pkts):
        if p["frame"] > upto:
            continue
        if prov[i] == 0x210:
            continue
        if onlytb is not None and p["tbp0"] not in onlytb:
            continue
        dec = decode_uv(p)
        if not dec:
            continue
        ptype, verts = dec
        tex = None
        if p["texPsm"] == 0x13:
            key = (p["tbp0"], p["texTbw"], p["cbp"])
            if key not in tcache:
                tcache[key] = Tex(vram, *key)
            tex = tcache[key]
        else:
            nskip += 1
        for t in assemble(ptype, verts):
            if tex is None:
                nflat += fill_tri(pxarr, t, None, clip=p["sc"])
            else:
                ntex += fill_tri(pxarr, t, tex, clip=p["sc"])
    Image.fromarray(pxarr).save(out + ".png")
    print("textured px=%d flat px=%d non-T8 pkts=%d -> %s.png" % (ntex, nflat, nskip, out))


if __name__ == "__main__":
    main()
