#!/usr/bin/env python3
"""Round-2 item 8 A3: render the packed world stream with per-packet texture
state decoded from the VRAM snapshot nearest at-or-before each packet's frame
(/tmp/i39_vram/f_*.bin, every 15 host frames). Vectorised P8/CT32 addressing.

Usage: i39_timematch.py BIN SNAPDIR --upto=F [--fromf=F] [--hdr=92]
       [--out=PREFIX] [--tb=LIST] [--prov=LIST]
"""
import bisect
import glob
import os
import re
import struct
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from i0_world import read_packets, assemble  # noqa: E402
import i7_tex  # noqa: E402

W, H = 640, 448
MEM = 4 * 1024 * 1024
P8 = np.array(i7_tex.P8_TAB, dtype=np.int64)     # [32][64][128]
C32 = np.array(i7_tex.C32_TAB, dtype=np.int64)   # [32][32][64]


def provenance(path, hdr):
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


def palette_arr(vram_raw, cbp, csa=0):
    es = np.arange(256, dtype=np.int64)
    sw = (es & ~0x18) | ((es & 8) << 1) | ((es & 0x10) >> 1)
    x = sw & 0xF
    y = sw >> 4
    page = cbp // 32 + (y // 32) * ((1 * 64) // 64) + x // 64
    blk = cbp % 32
    off = (page * 8192 + C32[blk, y % 32, x % 64]) & (MEM - 4)
    b = vram_raw[off[:, None] + np.arange(4, dtype=np.int64)]
    u32 = (b[:, 0].astype(np.int64) | (b[:, 1].astype(np.int64) << 8) |
           (b[:, 2].astype(np.int64) << 16) | (b[:, 3].astype(np.int64) << 24))
    pal = np.zeros((256, 3), dtype=np.uint8)
    pal[:, 0] = (u32 & 0xFF).astype(np.uint8)
    pal[:, 1] = ((u32 >> 8) & 0xFF).astype(np.uint8)
    pal[:, 2] = ((u32 >> 16) & 0xFF).astype(np.uint8)
    return pal


class Tex:
    def __init__(self, vram_raw, tbp0, tbw, cbp, csa=0):
        self.w = min(tbw * 64, 1024)
        self.h = 256
        xs = np.arange(self.w, dtype=np.int64)
        ys = np.arange(self.h, dtype=np.int64)
        X = np.broadcast_to(xs, (self.h, self.w))
        Y = np.broadcast_to(ys[:, None], (self.h, self.w))
        page = tbp0 // 32 + (Y // 64) * ((tbw * 64) // 128) + X // 128
        blk = tbp0 % 32
        addrs = (page * 8192 + P8[blk, Y % 64, X % 128]) & (MEM - 1)
        idx = vram_raw[addrs]
        pal = palette_arr(vram_raw, cbp, csa)
        base = (csa & 0xF) << 4
        self.arr = pal[(base + idx) & 0xFF]


def fill_tri(pxarr, tri, tex, clip=None):
    xs = np.array([v[0] / 2.0 for v in tri])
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
        pxarr[miny:maxy + 1, minx:maxx + 1][inside] = (col[0], col[1], col[2])
    else:
        u = w0 * tri[0][5][0] + w1 * tri[1][5][0] + w2 * tri[2][5][0]
        v = w0 * tri[0][5][1] + w1 * tri[1][5][1] + w2 * tri[2][5][1]
        ui = u.astype(np.int64) % tex.w
        vi = v.astype(np.int64) % tex.h
        cols = tex.arr[vi, ui]
        pxarr[miny:maxy + 1, minx:maxx + 1][inside] = cols[inside]
    return int(inside.sum())


def main():
    args = sys.argv[1:]
    binp = next(a for a in args if a.endswith(".bin"))
    snapdir = next(a for a in args if not a.startswith("--") and not a.endswith(".bin"))
    upto, fromf, out, hdr = 10**9, 0, "/tmp/i39_tm", 92
    tbs = provs = None
    for a in args:
        if a.startswith("--upto="):
            upto = int(a.split("=", 1)[1])
        if a.startswith("--fromf="):
            fromf = int(a.split("=", 1)[1])
        if a.startswith("--out="):
            out = a.split("=", 1)[1]
        if a.startswith("--hdr="):
            hdr = int(a.split("=", 1)[1])
        if a.startswith("--tb="):
            tbs = {int(x) for x in a.split("=", 1)[1].split(",")}
        if a.startswith("--prov="):
            provs = {int(x, 0) for x in a.split("=", 1)[1].split(",")}
    snaps = {}
    for c in sorted(glob.glob(os.path.join(snapdir, "f_*.bin"))):
        fr = int(re.search(r"f_(\d+)\.bin", c).group(1))
        snaps[fr] = np.frombuffer(open(c, "rb").read(), dtype=np.uint8)
    frames = sorted(snaps)
    print("snapshots:", len(frames), frames[0] if frames else None,
          frames[-1] if frames else None)
    pkts = read_packets(binp, hdr=hdr)
    prov = provenance(binp, hdr)
    pxarr = np.zeros((H, W, 3), dtype=np.uint8)
    tcache = {}
    used = {}
    ntex = nflat = nskip = 0
    for i, p in enumerate(pkts):
        if not (fromf <= p["frame"] <= upto):
            continue
        if provs is not None and prov[i] not in provs:
            continue
        if tbs is not None and p["tbp0"] not in tbs:
            continue
        dec = decode_uv(p)
        if not dec:
            continue
        ptype, verts = dec
        tex = None
        if p["texPsm"] == 0x13:
            j = bisect.bisect_right(frames, p["frame"]) - 1
            sf = frames[j] if j >= 0 else (frames[0] if frames else None)
            key = (p["tbp0"], p["texTbw"], p["cbp"], sf)
            if key not in tcache:
                if sf is None:
                    nskip += 1
                    continue
                tcache[key] = Tex(snaps[sf], *key[:3])
                used[key[:3]] = sf
            tex = tcache[key]
        else:
            nskip += 1
        for t in assemble(ptype, verts):
            if tex is None:
                nflat += fill_tri(pxarr, t, None, clip=p["sc"])
            else:
                ntex += fill_tri(pxarr, t, tex, clip=p["sc"])
    Image.fromarray(pxarr).save(out + ".png")
    print("textured px=%d flat px=%d skipped=%d tex-builds=%d -> %s.png"
          % (ntex, nflat, nskip, len(tcache), out))
    cfgsnap = {}
    for (tb, tbw, cbp), sf in used.items():
        cfgsnap.setdefault(tb, set()).add(sf)
    for tb in sorted(cfgsnap):
        s = sorted(cfgsnap[tb])
        print("tbp0=%d snapshots used: %s" % (tb, [x for x in s][:6]))


if __name__ == "__main__":
    main()
