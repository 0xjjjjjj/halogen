#!/usr/bin/env python3
"""Round-2 item 00: render family subsets of one capture burst.

Families as in i00_groups.py (by first-vertex RGBAQ): black, a22, water,
skin, green, wood, other. Usage:
  i00_subsets.py BIN SPEC --out PREFIX [--fams black,a22] [--map B]
SPEC = frame range. Writes one PNG per requested subset; default subsets:
  black | a22 | world (black+a22+wood) | char (water+skin+green) | nospike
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


def first_color(p):
    l = p["lo"]
    nreg = (l >> 60) & 0xF or 16
    regs = [(p["hi"] >> (i * 4)) & 0xF for i in range(nreg)]
    rgbr = next((r for r in range(nreg) if regs[r] == 0x1), None)
    if rgbr is None:
        return None
    w = struct.unpack_from("<4I", p["payload"], rgbr * 16)
    return (w[0] & 0xFF, w[1] & 0xFF, w[2] & 0xFF, w[3] & 0xFF)


def main():
    args = sys.argv[1:]
    path = "/tmp/i0_gifpackets.bin"
    if args and args[0].endswith(".bin"):
        path = args[0]
        args = args[1:]
    spec = args[0]
    out = "/tmp/i00_sub"
    fams_arg = None
    mapping = "B"
    for a in args:
        if a.startswith("--out="):
            out = a.split("=", 1)[1]
        if a.startswith("--fams="):
            fams_arg = a.split("=", 1)[1].split(",")
        if a in ("A", "B"):
            mapping = a
    lo, hi = (int(x) for x in spec.split("-"))
    frames = set(range(lo, hi + 1))
    pkts = read_packets(path)
    sel = [p for p in pkts if p["frame"] in frames]

    subsets = {"black": {"black"}, "a22": {"a22"},
               "world": {"black", "a22", "wood"},
               "char": {"water", "skin", "green"},
               "nospike": {"black", "a22", "wood"}}
    if fams_arg:
        subsets = {"sel": set(fams_arg)}
    for name, keep in subsets.items():
        img = Image.new("RGBA", (W, H), (0, 0, 0, 255))
        px = img.load()
        cnt = collections.Counter()
        for p in sel:
            fc = first_color(p)
            fam = family(fc) if fc else "other"
            if fam not in keep:
                continue
            dec = decode(p)
            if not dec:
                continue
            ptype, verts = dec
            col = FAMCOL.get(fam, (200, 200, 200))
            for v in range(len(verts)):
                x, y, _, adk, z = verts[v]
                verts[v] = (x, y, col + (255,), adk, z)
            n = 0
            for t in assemble(ptype, verts):
                n += fill_tri(px, t, mapping, clip=p["sc"])
            cnt[fam] += n
        img.save("%s_%s.png" % (out, name))
        print(name, dict(cnt), "->", "%s_%s.png" % (out, name))


if __name__ == "__main__":
    main()
