#!/usr/bin/env python3
"""Round-2 item 00: which packet families draw what, on screen.

Reads the item-0 capture bin (same 60-byte-header format as i0_world.py) and
renders one or more present frames with EVERY packet forced to a flat colour
by its first-vertex RGBAQ family, so families can be told apart by eye:

  black   (000,αany=0 dominant) -> grey     slate silhouette candidate
  a22     alpha==22 slivers     -> dark red
  water   blue-dominant         -> cyan
  skin    pink/salmon           -> magenta
  green   green-dominant        -> lime
  wood    brown ramp family     -> orange
  other                        -> yellow

Usage: i00_groups.py [bin] FRAMESPEC [--map A|B] [--out PREFIX]
FRAMESPEC = single frame (5394) or range (5439-5443). Default 5439-5443.
"""
import collections
import struct
import sys

from PIL import Image

sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
from i0_world import read_packets, decode, assemble, fill_tri  # noqa: E402

W, H = 640, 448


def family(col):
    r, g, b, a = col
    if (r, g, b) == (0, 0, 0):
        return "black"
    if a == 22:
        return "a22"
    if b > 140 and b > r + 40 and g > 60:
        return "water"
    if r > 150 and r > g + 40 and b < 120:
        return "skin"
    if g > 100 and g > r + 30 and g > b + 30:
        return "green"
    if r > 80 and r > b + 30 and g > b:  # wood ramp 6B2E0D..A4C026-ish browns
        return "wood"
    return "other"


FAMCOL = {
    "black": (128, 128, 128),
    "a22": (120, 20, 20),
    "water": (0, 200, 220),
    "skin": (230, 60, 200),
    "green": (120, 230, 60),
    "wood": (230, 140, 30),
    "other": (230, 230, 60),
}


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
    if args and not args[0].startswith("-") and args[0].endswith(".bin"):
        path = args[0]
        args = args[1:]
    spec = args[0] if args else "5439-5443"
    mapping = "B"
    out = "/tmp/i00_groups"
    for a in args:
        if a in ("A", "B"):
            mapping = a
        if a.startswith("--out="):
            out = a.split("=", 1)[1]
    if "-" in spec:
        lo, hi = (int(x) for x in spec.split("-"))
        frames = set(range(lo, hi + 1))
    else:
        frames = {int(spec)}
    pkts = read_packets(path)
    sel = [p for p in pkts if p["frame"] in frames]
    print("selected packets:", len(sel), "frames:", sorted(frames))

    img = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    px = img.load()
    counts = collections.Counter()
    for p in sel:
        dec = decode(p)
        if not dec:
            continue
        ptype, verts = dec
        fc = first_color(p)
        fam = family(fc) if fc else "other"
        col = FAMCOL[fam]
        # force every vertex to the family colour
        for v in range(len(verts)):
            x, y, _, adk, z = verts[v]
            verts[v] = (x, y, col + (255,), adk, z)
        n = 0
        for t in assemble(ptype, verts):
            n += fill_tri(px, t, mapping, clip=p["sc"])
        counts[fam] += n
    img.save(out + ".png")
    print("pixels per family:", dict(counts.most_common()))


if __name__ == "__main__":
    main()
