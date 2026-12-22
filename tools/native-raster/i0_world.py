#!/usr/bin/env python3
"""Round-2 item 0: per-packet draw context. Reads the capture written by the
[tmp] item 0 hook (vendor gs_frontend.cpp), which stamps every packed geometry
packet with the live state of the context its PRIM selected:

  header (60 B, little-endian): lo u64, hi u64, frame u32, ofx u32, ofy u32,
  payloadBytes u32, ctxt u8, primType u8, fbw u8, texPsm u8, texTbw u8,
  texCsa u8, pad u16, fbp u32, tbp0 u32, cbp u32, scissor x0/y0/x1/y1 u16*4.

Usage: i0_world.py [bin] [frame|--stats] [A|B] [--noclip] [--zsort]
Default frame = busiest. Prints per-(frame,ctxt) offset stats so the ctx mix
is visible, renders with each packet's OWN xyoffset (mapping B: x/2 by
default; A: x-640), clips to that packet's scissor in screen space, and saves
/tmp/i0_world_<frame>_<map>.png plus a side-by-side with the reference.
"""
import collections
import os
import struct
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REF = "/home/j/git/halogen/docs/reference/pcsx2-charcreate-640x448.png"
W, H = 640, 448


def read_packets(path, hdr=60):
    data = open(path, "rb").read()
    off = 0
    out = []
    while off + hdr <= len(data):
        lo, hi, f, ofx, ofy, size = struct.unpack_from("<QQIIII", data, off)
        (ctxt, ptype, fbw, tpsm, ttbw, tcsa, pad,
         fbp, tbp0, cbp, sx0, sy0, sx1, sy1) = struct.unpack_from(
            "<6BH3I4H", data, off + 32)
        rec = dict(lo=lo, hi=hi, frame=f, ofx=ofx, ofy=ofy, ctxt=ctxt,
                   ptype_rec=ptype, fbw=fbw, fbp=fbp, tbp0=tbp0, cbp=cbp,
                   texPsm=tpsm, texTbw=ttbw, texCsa=tcsa,
                   sc=(sx0, sy0, sx1, sy1))
        if hdr >= 92:
            # [tmp] item 8 A2: live TEX1/CLAMP/TEST/ALPHA of the draw context
            tex1, clamp, test, alpha = struct.unpack_from("<QQQQ", data, off + 60)
            rec.update(tex1=tex1, clamp=clamp, test=test, alpha=alpha,
                       cpsm=(tex1 >> 51) & 0xF)
        if off + hdr + size > len(data):
            break
        rec["payload"] = data[off + hdr:off + hdr + size]
        out.append(rec)
        off += hdr + size
    return out


def _read_packets_legacy(path):
    data = open(path, "rb").read()
    off = 0
    out = []
    while off + 60 <= len(data):
        lo, hi, f, ofx, ofy, size = struct.unpack_from("<QQIIII", data, off)
        (ctxt, ptype, fbw, tpsm, ttbw, tcsa, pad,
         fbp, tbp0, cbp, sx0, sy0, sx1, sy1) = struct.unpack_from(
            "<6BH3I4H", data, off + 32)
        if off + 60 + size > len(data):
            break
        payload = data[off + 60:off + 60 + size]
        off += 60 + size
        out.append(dict(lo=lo, hi=hi, frame=f, ofx=ofx, ofy=ofy, ctxt=ctxt,
                        ptype_rec=ptype, fbw=fbw, fbp=fbp, tbp0=tbp0, cbp=cbp,
                        texPsm=tpsm, texTbw=ttbw, texCsa=tcsa,
                        sc=(sx0, sy0, sx1, sy1), payload=payload))
    return out


def stats(pkts):
    by = collections.Counter()
    for p in pkts:
        by[(p["frame"], p["ctxt"], p["ofx"], p["ofy"], p["sc"])] += 1
    frames = collections.Counter(p["frame"] for p in pkts)
    print("frames:", dict(sorted(frames.items())))
    for key, n in sorted(by.items()):
        f, ctxt, ofx, ofy, sc = key
        print("f=%d ctx=%d xy=(%d,%d) scissor=%s pkts=%d" % (f, ctxt, ofx, ofy, sc, n))


def decode(p):
    lo, hi, payload = p["lo"], p["hi"], p["payload"]
    nloop = lo & 0x7FFF
    nreg = (lo >> 60) & 0xF or 16
    regs = [(hi >> (i * 4)) & 0xF for i in range(nreg)]
    if nloop * nreg * 16 > len(payload):
        return None
    posr = next((r for r in range(nreg) if regs[r] in (0x4, 0x5, 0xC, 0xD)), None)
    rgbr = next((r for r in range(nreg) if regs[r] == 0x1), None)
    if posr is None:
        return None
    prim = p["ptype_rec"] if (lo >> 46) & 1 else None
    tagprim = ((lo >> 47) & 0x7FF) & 7 if (lo >> 46) & 1 else None
    ptype = tagprim if tagprim is not None else (prim or 3)
    ofx, ofy = p["ofx"], p["ofy"]
    verts = []
    for i in range(nloop):
        base = i * nreg * 16
        l = struct.unpack_from("<Q", payload, base + posr * 16)[0]
        h = struct.unpack_from("<Q", payload, base + posr * 16 + 8)[0]
        x = (l & 0xFFFF) / 16.0 - (ofx >> 4)
        y = ((l >> 32) & 0xFFFF) / 16.0 - (ofy >> 4)
        # [tmp] item 6 (2026-12-21): corrected packed-XYZF2 z read - vendor
        # writeRegisterPacked case 0x04 puts z at (h>>4)&0xFFFFFF with fog at
        # bits 36-43; the old (h>>32) read sampled fog+adk bytes (PARKING item 4).
        z = (h >> 4) & 0xFFFFFF
        adk = bool((h >> 47) & 1)
        if rgbr is not None:
            w = struct.unpack_from("<4I", payload, base + rgbr * 16)
            col = (w[0] & 0xFF, w[1] & 0xFF, w[2] & 0xFF, w[3] & 0xFF)
        else:
            col = (200, 200, 200, 255)
        verts.append((x, y, col, adk, z))
    return ptype, verts


def assemble(ptype, verts):
    tris = []
    if ptype == 4:  # TRISTRIP
        q = []
        for v in verts:
            q.append(v)
            if len(q) >= 3:
                if not v[3]:
                    tris.append(q[-3:])
                q = q[-2:]
        return tris
    if ptype == 3:  # TRIANGLE list
        q = []
        for v in verts:
            q.append(v)
            if len(q) == 3:
                tris.append(tuple(q))
                q = []
        return tris
    if ptype == 5:  # TRIFAN
        q = [verts[0]] if verts else []
        for v in verts[1:]:
            q.append(v)
            if len(q) == 3:
                tris.append((q[0], q[1], q[2]))
            if v[3]:
                q = [v]
        return tris
    return tris


def fill_tri(px, tri, mapping, clip=None):
    pts = []
    for x, y, col, _, z in tri:
        sx = x - 640.0 if mapping == "A" else x / 2.0
        pts.append((sx, y))
    (x0, y0), (x1, y1), (x2, y2) = pts
    minx = max(0, int(min(x0, x1, x2)))
    maxx = min(W - 1, int(max(x0, x1, x2)) + 1)
    miny = max(0, int(min(y0, y1, y2)))
    maxy = min(H - 1, int(max(y0, y1, y2)) + 1)
    if clip:
        cx0, cy0, cx1, cy1 = clip
        minx, maxx = max(minx, cx0), min(maxx, cx1)
        miny, maxy = max(miny, cy0), min(maxy, cy1)
    if maxx < minx or maxy < miny:
        return 0
    col = tri[0][2][:3]
    n = 0
    den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
    if abs(den) < 1e-9:
        return 0
    for y in range(miny, maxy + 1):
        cy = y + 0.5
        for x in range(minx, maxx + 1):
            cx = x + 0.5
            w0 = ((y1 - y2) * (cx - x2) + (x2 - x1) * (cy - y2)) / den
            w1 = ((y2 - y0) * (cx - x2) + (x0 - x2) * (cy - y2)) / den
            if w0 < 0 or w1 < 0 or (1.0 - w0 - w1) < 0:
                continue
            px[x, y] = col + (255,)
            n += 1
    return n


def main():
    args = [a for a in sys.argv[1:]]
    path = args[0] if args and not args[0].startswith("-") else "/tmp/i0_gifpackets.bin"
    args = args[1:] if args and args[0] == path else args
    pkts = read_packets(path)
    print("packets:", len(pkts))
    if not args or args[0] in ("--stats",):
        stats(pkts)
        if len(args) < 2:
            return
    rest = args[1:] if args and args[0] == "--stats" else args
    frame = None
    for i, a in enumerate(args):
        if a.isdigit() and not (i > 0 and args[i - 1] in ("--dx", "--dy")):
            frame = int(a)
    mapping = "B"
    for a in args:
        if a in ("A", "B"):
            mapping = a
    noclip = "--noclip" in args
    zsort = "--zsort" in args
    # [tmp] item 0 A6: constant screen shift (round-2 finding: the captured
    # world sits ~140 px left of the PCSX2 reference under mapping B).
    dxs, dys = 0, 0
    for a_ in args:
        if a_.startswith("--dx"):
            dxs = int(a_.split("=")[1]) if "=" in a_ else int(args[args.index(a_) + 1])
        if a_.startswith("--dy"):
            dys = int(a_.split("=")[1]) if "=" in a_ else int(args[args.index(a_) + 1])
    if frame is None:
        cnt = collections.Counter(p["frame"] for p in pkts)
        frame = max(cnt, key=cnt.get)
        print("busiest frame:", frame, cnt[frame])
    img = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    px = img.load()
    tris_all = []
    for p in pkts:
        if p["frame"] != frame:
            continue
        dec = decode(p)
        if not dec:
            continue
        ptype, verts = dec
        for t in assemble(ptype, verts):
            tris_all.append((t, p))
    if zsort:
        tris_all.sort(key=lambda tp: -sum(v[4] for v in tp[0]) / 3.0)
    ndraw = ntr = 0
    for t, p in tris_all:
        clip = None
        if not noclip:
            sx0, sy0, sx1, sy1 = p["sc"]
            if (sx0, sy0, sx1, sy1) != (0, 0, 0, 0):
                cx0 = 0 if mapping == "A" else (sx0 // 2)
                cx1 = (sx1 - 640) // 2 if mapping == "A" else (sx1 // 2)
                clip = (cx0, sy0, cx1, sy1)
        n = fill_tri(px, t, mapping, clip)
        ntr += 1
        ndraw += 1 if n else 0
    if dxs or dys:
        import numpy as np
        arr = np.roll(np.roll(np.array(img), dys, axis=0), dxs, axis=1)
        img = Image.fromarray(arr)
    out = "/tmp/i0_world_%d_%s.png" % (frame, mapping)
    img.save(out)
    print("frame %d mapping %s: %d tris, %d drew -> %s" % (frame, mapping, ntr, ndraw, out))
    ref = Image.open(REF).convert("RGBA")
    side = Image.new("RGBA", (W * 3 + 16, H), (0, 0, 0, 255))
    side.paste(img, (0, 0))
    side.paste(ref, (W + 8, 0))
    # emulator frame for the same stamp, if dumped
    emu = "/tmp/frames_i0a/frame_%06d.ppm" % frame
    if os.path.exists(emu):
        e = Image.open(emu).convert("RGBA")
        side.paste(e, (2 * W + 16, 0))
    side.save("/tmp/i0_side_%d_%s.png" % (frame, mapping))


if __name__ == "__main__":
    main()
