#!/usr/bin/env python3
"""Round-2 item 6, attempt A6: does depth-sorted accumulation reproduce the
emulator's clean monochrome village silhouette?

Painter-order accumulation of the world packets overdraws into fragments; the
GS display shows a crisp single-colour silhouette. With the corrected packed
z bits ((hi>>4)&0xFFFFFF, vendor writeRegisterPacked case 0x04), rasterise the
world-program packets of a window into a persistent signed-24 z-buffer (larger
z = nearer) with flat colour per packet family, and save the state at every
game-frame boundary.

Usage: i06_zbuf.py BIN LOG --out PREFIX [--frames LO-HI] [--near hi|lo]
"""
import collections
import os
import re
import struct
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from i0_world import read_packets, assemble  # noqa: E402
from i00_groups import family, FAMCOL  # noqa: E402

W, H = 640, 448


def game_starts(log):
    starts = []
    for line in open(log, errors="replace"):
        if "[tmp] RCC2 " not in line:
            continue
        m = re.search(r"f=(\d+)", line)
        fs = re.search(r"FrameStart=(\d+)", line)
        if m and fs and int(fs.group(1)) > 0:
            starts.append(int(m.group(1)))
    return sorted(starts)


def provenance(path):
    data = open(path, "rb").read()
    off = 0
    out = []
    while off + 60 <= len(data):
        _, _, _, _, _, size = struct.unpack_from("<QQIIII", data, off)
        if off + 60 + size > len(data):
            break
        out.append(struct.unpack_from("<H", data, off + 38)[0])
        off += 60 + size
    return out


def zbuf_test(path, log, out, lo, hi, near_hi):
    starts = game_starts(log)
    pkts = read_packets(path)
    prov = provenance(path)
    import bisect
    groups = collections.defaultdict(list)
    for i, p in enumerate(pkts):
        if not (lo <= p["frame"] <= hi):
            continue
        if prov[i] == 0x210:
            continue
        g = bisect.bisect_right(starts, p["frame"]) - 1
        groups[g].append(p)
    buf = [None] * (W * H)
    zb = [None] * (W * H)
    for g in sorted(groups):
        tris = []
        for p in groups[g]:
            # decode with corrected z inline (i0_world.decode already fixed)
            l = p["lo"]
            nloop = l & 0x7FFF
            nreg = (l >> 60) & 0xF or 16
            regs = [(p["hi"] >> (i * 4)) & 0xF for i in range(nreg)]
            posr = next((r for r in range(nreg) if regs[r] in (4, 5, 0xC, 0xD)), None)
            rgbr = next((r for r in range(nreg) if regs[r] == 0x1), None)
            if posr is None:
                continue
            ofx, ofy = p["ofx"], p["ofy"]
            verts = []
            for i in range(nloop):
                base = i * nreg * 16
                lw = struct.unpack_from("<Q", p["payload"], base + posr * 16)[0]
                hw = struct.unpack_from("<Q", p["payload"], base + posr * 16 + 8)[0]
                x = (lw & 0xFFFF) / 16.0 - (ofx >> 4)
                y = ((lw >> 32) & 0xFFFF) / 16.0 - (ofy >> 4)
                z = (hw >> 4) & 0xFFFFFF
                if z & 0x800000:
                    z -= 0x1000000
                adk = bool((hw >> 47) & 1)
                col = (200, 200, 200)
                if rgbr is not None:
                    w = struct.unpack_from("<4I", p["payload"], base + rgbr * 16)
                    c = (w[0] & 0xFF, w[1] & 0xFF, w[2] & 0xFF, w[3] & 0xFF)
                    col = FAMCOL.get(family(c), (200, 200, 200))
                verts.append((x, y, col + (255,), adk, z))
            ptype = ((l >> 47) & 0x7FF) & 7 if (l >> 46) & 1 else 3
            for t in assemble(ptype, verts):
                tris.append(t)
        for t in tris:
            pts = []
            for v in t:
                pts.append((v[0] / 2.0, v[1], v[4]))
            (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = pts
            minx = max(0, int(min(x0, x1, x2)))
            maxx = min(W - 1, int(max(x0, x1, x2)) + 1)
            miny = max(0, int(min(y0, y1, y2)))
            maxy = min(H - 1, int(max(y0, y1, y2)) + 1)
            if maxx < minx or maxy < miny:
                continue
            den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
            if abs(den) < 1e-9:
                continue
            for y in range(miny, maxy + 1):
                cy = y + 0.5
                for x in range(minx, maxx + 1):
                    cx = x + 0.5
                    w0 = ((y1 - y2) * (cx - x2) + (x2 - x1) * (cy - y2)) / den
                    w1 = ((y2 - y0) * (cx - x2) + (x0 - x2) * (cy - y2)) / den
                    if w0 < 0 or w1 < 0 or (1.0 - w0 - w1) < 0:
                        continue
                    # barycentric z, flat fallback: use first vertex z
                    zz = z0 + (z1 - z0) * w1 + (z2 - z0) * w0
                    idx = y * W + x
                    cur = zb[idx]
                    if cur is None or ((zz > cur) == near_hi):
                        zb[idx] = zz
                        buf[idx] = t[0][2][:3]
        img = Image.new("RGB", (W, H), (0, 0, 0))
        px = img.load()
        for idx in range(W * H):
            if buf[idx] is not None:
                px[idx % W, idx // W] = buf[idx]
        img.save("%s_g%d.png" % (out, g))
        print("g%d(f%d): %d tris -> %s_g%d.png" % (g, starts[g] if g >= 0 else -1, len(tris), out, g))


def main():
    args = sys.argv[1:]
    binp = logp = None
    out = "/tmp/i06_z"
    lo, hi = 5240, 5620
    near_hi = True
    for a in args:
        if a.endswith(".bin"):
            binp = a
        elif a.endswith(".log"):
            logp = a
        elif a.startswith("--out="):
            out = a.split("=", 1)[1]
        elif a.startswith("--frames="):
            lo, hi = (int(x) for x in a.split("=", 1)[1].split("-"))
        elif a == "--near=lo":
            near_hi = False
    zbuf_test(binp, logp, out, lo, hi, near_hi)


if __name__ == "__main__":
    main()
