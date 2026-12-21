#!/usr/bin/env python3
"""Round-2 item 1: analyse the signature-triggered capture /tmp/i6_gifpackets.bin.

Lists every frame's packets (bbox in buffer coords under each packet's own
xyoffset), flags walkway-signature packets, and for a chosen frame renders
flat-fill overlays of its top-of-frame tristrip packets over the reference
under mapping A (sx = bx - 640) and B (sx = bx / 2), counting overlay pixels
in the hut box. Usage: i6_hut.py [frame] [--all]
"""
import os
import struct
import sys

from PIL import Image

from i5_captures import decode_packet
from i5_raster import OVERLAY, REF, W, H, fill_tri, map_point, triangles_from_verts

HERE = os.path.dirname(os.path.abspath(__file__))
BIN = "/tmp/i6_gifpackets.bin"
HUT = (180, 0, 460, 230)        # round-1 box, kept for comparability
HUT2 = (170, 0, 470, 260)       # thatch + wall down to the fence line


def load():
    data = open(BIN, "rb").read()
    off = 0
    recs = []
    while off + 32 <= len(data):
        lo, hi, frame, ofx, ofy, size = struct.unpack_from("<QQIIII", data, off)
        if off + 32 + size > len(data):
            break
        payload = data[off + 32:off + 32 + size]
        off += 32 + size
        nloop, regs, pre, ptype, verts = decode_packet(lo, hi, payload)
        sig = any(39000 <= v["x"] <= 45000 and 34000 <= v["y"] <= 35500
                  for v in verts)
        for v in verts:
            v["bx"] = v["x"] / 16.0 - (ofx >> 4)
            v["by"] = v["y"] / 16.0 - (ofy >> 4)
        recs.append(dict(lo=lo, frame=frame, ofx=ofx, ofy=ofy, nloop=nloop,
                         regs=regs, ptype=ptype, verts=verts, sig=sig))
    return recs


def main():
    recs = load()
    frames = sorted({r["frame"] for r in recs})
    print("records=%d frames=%s" % (len(recs), frames))
    per = {}
    for r in recs:
        per.setdefault(r["frame"], []).append(r)
    for f in frames:
        rs = per[f]
        nsig = sum(1 for r in rs if r["sig"])
        print("f=%d pkts=%d sig=%d" % (f, len(rs), nsig))
    want = None
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if args:
        want = int(args[0])
    for f in frames:
        if want is not None and f != want:
            continue
        rs = per[f]
        print("== frame %d ==" % f)
        for idx, r in enumerate(rs):
            vs = r["verts"]
            if not vs:
                continue
            xs = [v["bx"] for v in vs]
            ys = [v["by"] for v in vs]
            print("[%02d]%s f=%d lo=0x%016x n=%d ptype=%s xy=(%d,%d) "
                  "bx[%.0f,%.0f] by[%.0f,%.0f]"
                  % (idx, "*" if r["sig"] else " ", f, r["lo"], len(vs),
                     r["ptype"], r["ofx"], r["ofy"],
                     min(xs), max(xs), min(ys), max(ys)))
        # hut candidates: top-of-frame tristrip packets
        cands = [r for r in rs if r["verts"] and r["ptype"] == 4
                 and max(v["by"] for v in r["verts"]) <= 300
                 and (max(v["bx"] for v in r["verts"])
                      - min(v["bx"] for v in r["verts"])) >= 40]
        cands.sort(key=lambda r: -((max(v["bx"] for v in r["verts"])
                                    - min(v["bx"] for v in r["verts"]))
                                   * (max(v["by"] for v in r["verts"])
                                      - min(v["by"] for v in r["verts"]))))
        ref = Image.open(REF).convert("RGBA")
        for idx, r in enumerate(cands[:8]):
            row = "[%02d] lo=0x%016x n=%d" % (idx, r["lo"], len(r["verts"]))
            for mapping in ("A", "B"):
                img = ref.copy()
                px = img.load()
                for tri in triangles_from_verts(r["verts"]):
                    fill_tri(px, [map_point(v, mapping) for v in tri],
                             OVERLAY[:3])
                h1 = h2 = 0
                for y in range(H):
                    for x in range(W):
                        if px[x, y][:3] != OVERLAY[:3]:
                            continue
                        if HUT[0] <= x < HUT[2] and HUT[1] <= y < HUT[3]:
                            h1 += 1
                        if HUT2[0] <= x < HUT2[2] and HUT2[1] <= y < HUT2[3]:
                            h2 += 1
                row += " | %s hut=%d hut2=%d" % (mapping, h1, h2)
                img.save(os.path.join(HERE, "i6_hut_%d_%02d_%s.png"
                                      % (f, idx, mapping)))
            print(row)


if __name__ == "__main__":
    main()
