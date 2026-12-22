#!/usr/bin/env python3
"""Round-2 item 6: group captured packets by GAME frame and render.

Game frames come from the [tmp] RCC2 rows in a run log (host frames whose
FrameStart count > 0); a packet at host frame f belongs to the game frame that
started last at or before f. World-only filtering is either provenance-based
(capture header pad u16 != 0x210, needs a stamped bin) or colour-family-based
(families black/a22, for bins from before the stamp existed).

Usage: i06_gameframe.py BIN LOG --out PREFIX [--filter prov|fam]
       [--frames LO-HI] [--groups N] [--cum] [--zsort] [--map B]
With --cum, groups are rendered in order into one persistent image (GS-like:
the scene buffer is never cleared) and a PNG is written at every group boundary
named <out>_g<idx>.png; without it, each selected group is rendered alone into
a fresh image named <out>_alone_g<idx>.png.
"""
import collections
import os
import re
import struct
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from i0_world import read_packets, decode, assemble, fill_tri  # noqa: E402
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


def first_fam(p):
    l = p["lo"]
    nreg = (l >> 60) & 0xF or 16
    regs = [(p["hi"] >> (i * 4)) & 0xF for i in range(nreg)]
    rgbr = next((r for r in range(nreg) if regs[r] == 0x1), None)
    if rgbr is None:
        return None
    w = struct.unpack_from("<4I", p["payload"], rgbr * 16)
    return family((w[0] & 0xFF, w[1] & 0xFF, w[2] & 0xFF, w[3] & 0xFF))


def draw_pkts(px, pkts, mapping, zsort, skipa0=False):
    tris = []
    for p in pkts:
        dec = decode(p)
        if not dec:
            continue
        ptype, verts = dec
        for t in assemble(ptype, verts):
            if skipa0 and all(v[2][3] == 0 for v in t):
                continue
            tris.append((t, p))
    if zsort:
        tris.sort(key=lambda tp: sum(v[4] for v in tp[0]) / 3.0)
    n = 0
    for t, p in tris:
        n += fill_tri(px, t, mapping, clip=p["sc"])
    return n


def main():
    args = sys.argv[1:]
    binp = logp = None
    out = "/tmp/i06"
    filt = "prov"
    lo = hi = None
    cum = zsort = skipa0 = False
    drop = set()
    mapping = "B"
    for a in args:
        if a.endswith(".bin"):
            binp = a
        elif a.endswith(".log"):
            logp = a
        elif a.startswith("--out="):
            out = a.split("=", 1)[1]
        elif a.startswith("--filter="):
            filt = a.split("=", 1)[1]
        elif a.startswith("--frames="):
            lo, hi = (int(x) for x in a.split("=", 1)[1].split("-"))
        elif a == "--cum":
            cum = True
        elif a == "--zsort":
            zsort = True
        elif a == "--skipa0":
            skipa0 = True
        elif a.startswith("--drop="):
            drop = {int(x, 16) for x in a.split("=", 1)[1].split(",")}
        elif a in ("A", "B"):
            mapping = a
    hdr = 60
    for a in args:
        if a.startswith("--hdr="):
            hdr = int(a.split("=", 1)[1])
    starts = game_starts(logp)
    pkts = read_packets(binp, hdr=hdr)
    prov = provenance(binp, hdr) if filt in ("prov", "char") else None
    keep = []
    for i, p in enumerate(pkts):
        if lo is not None and not (lo <= p["frame"] <= hi):
            continue
        if filt == "prov":
            if prov[i] == 0x210:
                continue
        if drop and (prov[i] & 0xFFFF) in drop:
            continue
        elif filt == "char":
            if prov[i] != 0x210:
                continue
        elif filt != "all":
            f = first_fam(p)
            if f not in ("black", "a22"):
                continue
        keep.append((i, p))
    # game-frame group per packet
    import bisect
    groups = collections.defaultdict(list)
    for i, p in keep:
        g = bisect.bisect_right(starts, p["frame"]) - 1
        groups[g].append(p)
    sel = sorted(g for g in groups if lo is None or (g >= 0 and starts[g] >= (lo or 0)))
    print("starts in window:", len(starts), "groups with packets:", len(groups))
    for g in sorted(groups):
        if lo is not None and not (lo <= starts[g] <= hi):
            continue
        pk = groups[g]
        tag = "g%d(f%d)" % (g, starts[g])
        if cum:
            img = Image.new("RGBA", (W, H), (0, 0, 0, 255)) if g == sel[0] else img
            px = img.load()
            n = draw_pkts(px, pk, mapping, zsort, skipa0)
            img.save("%s_g%d.png" % (out, g))
            print("cum %s: +%d pkts -> %d px this frame; saved %s_g%d.png"
                  % (tag, len(pk), n, out, g))
        else:
            img = Image.new("RGBA", (W, H), (0, 0, 0, 255))
            px = img.load()
            n = draw_pkts(px, pk, mapping, zsort, skipa0)
            img.save("%s_alone_g%d.png" % (out, g))
            print("alone %s: %d pkts, %d px -> %s_alone_g%d.png"
                  % (tag, len(pk), n, out, g))


if __name__ == "__main__":
    main()
