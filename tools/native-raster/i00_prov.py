#!/usr/bin/env python3
"""Round-2 item 00: provenance split of the capture bin.

The vendor [tmp] hook stamps each captured packet's header pad u16 with the
VU1 microprogram startPC executing when its XGKICK pushed the GIF transfer
(0xFFFF = DMA origin / unknown). Cross-tab provenance vs RGBAQ colour family
to confirm the character/world split, then render any subset:

  i00_prov.py BIN SPEC [--fams black,a22] [--prov 0x230] [--exclude-prov 0x210]
      [--map B] [--out PREFIX]
"""
import collections
import os
import struct
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from i0_world import read_packets, decode, assemble, fill_tri  # noqa: E402
from i00_groups import family, FAMCOL  # noqa: E402

W, H = 640, 448


def main():
    args = sys.argv[1:]
    path = "/tmp/i0_gifpackets.bin"
    if args and args[0].endswith(".bin"):
        path = args[0]
        args = args[1:]
    spec = args[0] if args and not args[0].startswith("-") else None
    out = "/tmp/i00_prov"
    fams = prov_keep = prov_drop = None
    mapping = "B"
    keepcol = "--keepcol" in args
    for a in args:
        if a.startswith("--out="):
            out = a.split("=", 1)[1]
        if a.startswith("--fams="):
            fams = set(a.split("=", 1)[1].split(","))
        if a.startswith("--prov="):
            prov_keep = [int(x, 0) for x in a.split("=", 1)[1].split(",")]
        if a.startswith("--exclude-prov="):
            prov_drop = int(a.split("=", 1)[1], 0)
        if a in ("A", "B"):
            mapping = a
    pkts = read_packets(path)
    # pad lives at header offset 38 (after 6 ctx bytes + before fbp u32)
    data = open(path, "rb").read()
    off = 0
    prov = {}
    idx = 0
    while off + 60 <= len(data):
        lo, hi, f, ofx, ofy, size = struct.unpack_from("<QQIIII", data, off)
        pad = struct.unpack_from("<H", data, off + 38)[0]
        if off + 60 + size > len(data):
            break
        prov[idx] = pad
        off += 60 + size
        idx += 1

    if spec:
        lo, hi = (int(x) for x in spec.split("-"))
        pkts = [(i, p) for i, p in enumerate(pkts) if lo <= p["frame"] <= hi]
    else:
        pkts = list(enumerate(pkts))
    tab = collections.defaultdict(collections.Counter)
    for i, p in pkts:
        l = p["lo"]
        nreg = (l >> 60) & 0xF or 16
        regs = [(p["hi"] >> (j * 4)) & 0xF for j in range(nreg)]
        rgbr = next((r for r in range(nreg) if regs[r] == 0x1), None)
        if rgbr is None:
            fam = "noreg"
        else:
            w = struct.unpack_from("<4I", p["payload"], rgbr * 16)
            fam = family((w[0] & 0xFF, w[1] & 0xFF, w[2] & 0xFF, w[3] & 0xFF))
        tab[prov.get(i, 0xFFFF)][fam] += 1
    print("provenance x family (packets):")
    for pv in sorted(tab):
        print("  startPC=0x%04X: %s" % (pv, dict(tab[pv].most_common(8))))

    img = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    px = img.load()
    cnt = collections.Counter()
    for i, p in pkts:
        pv = prov.get(i, 0xFFFF)
        if prov_keep is not None and pv not in prov_keep:
            continue
        if prov_drop is not None and pv == prov_drop:
            continue
        dec = decode(p)
        if not dec:
            continue
        ptype, verts = dec
        l = p["lo"]
        nreg = (l >> 60) & 0xF or 16
        regs = [(p["hi"] >> (j * 4)) & 0xF for j in range(nreg)]
        rgbr = next((r for r in range(nreg) if regs[r] == 0x1), None)
        fc = None
        if rgbr is not None:
            w = struct.unpack_from("<4I", p["payload"], rgbr * 16)
            fc = (w[0] & 0xFF, w[1] & 0xFF, w[2] & 0xFF, w[3] & 0xFF)
        fam = family(fc) if fc else "other"
        if fams and fam not in fams:
            continue
        if keepcol:
            pass  # render with the packets' own RGBAQ
        else:
            col = FAMCOL.get(fam, (200, 200, 200))
            for v in range(len(verts)):
                x, y, _, adk, z = verts[v]
                verts[v] = (x, y, col + (255,), adk, z)
        n = 0
        for t in assemble(ptype, verts):
            n += fill_tri(px, t, mapping, clip=p["sc"])
        cnt[fam] += n
    img.save(out + ".png")
    print("rendered", dict(cnt), "->", out + ".png")


if __name__ == "__main__":
    main()
