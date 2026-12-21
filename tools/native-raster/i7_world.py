#!/usr/bin/env python3
"""Round-2 item 3: every packed geometry packet of one charcreate frame, drawn
with our rasteriser flat-shaded from RGBAQ vertex colour under mapping B
(screen x = buffer x / 2), into one PNG; side-by-side with the reference.

Packet record layout in the capture bin: lo,hi (8+8), frame,ofx,ofy (4*3),
payloadBytes (4), payload = nloop*nreg*16 bytes of vertex slots.
Vertex slot r at (i*nreg + r)*16; RGBAQ slot gives R,G,B,A as the first byte
of its four 32-bit words (vendor writeRegisterPacked case 0x01); XYZF2/XYZ3
give x,y in the low/high 16 bits of the first qword, z/fog/adk above.
"""
import os
import struct
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REF = "/home/j/git/halogen/docs/reference/pcsx2-charcreate-640x448.png"
W, H = 640, 448


def read_packets(path):
    data = open(path, "rb").read()
    off = 0
    out = []
    while off + 32 <= len(data):
        lo, hi, f, ofx, ofy, size = struct.unpack_from("<QQIIII", data, off)
        if off + 32 + size > len(data):
            break
        payload = data[off + 32:off + 32 + size]
        off += 32 + size
        out.append((lo, hi, f, ofx, ofy, payload))
    return out


def decode(lo, hi, ofx, ofy, payload):
    prim = (lo >> 47) & 0x7FF
    nloop = lo & 0x7FFF
    nreg = (lo >> 60) & 0xF or 16
    regs = [(hi >> (i * 4)) & 0xF for i in range(nreg)]
    if nloop * nreg * 16 > len(payload):
        return None
    posr = next((r for r in range(nreg) if regs[r] in (0x4, 0x5)), None)
    rgbr = next((r for r in range(nreg) if regs[r] == 0x1), None)
    if posr is None:
        return None
    verts = []
    for i in range(nloop):
        base = i * nreg * 16
        l = struct.unpack_from("<Q", payload, base + posr * 16)[0]
        h = struct.unpack_from("<Q", payload, base + posr * 16 + 8)[0]
        x = (l & 0xFFFF) / 16.0 - (ofx >> 4)
        y = ((l >> 32) & 0xFFFF) / 16.0 - (ofy >> 4)
        adk = bool((h >> 47) & 1)
        if rgbr is not None:
            w = struct.unpack_from("<4I", payload, base + rgbr * 16)
            col = (w[0] & 0xFF, w[1] & 0xFF, w[2] & 0xFF, w[3] & 0xFF)
        else:
            col = (200, 200, 200, 255)
        verts.append((x, y, col, adk))
    return prim & 7, verts


def assemble(ptype, verts):
    """Follow GS::vertexKick: triangles submit when >=3 queued and ADK==0;
    strips carry the last two vertices; list/fan consume as they go."""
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
        out = []
        q = [verts[0]] if verts else []
        for v in verts[1:]:
            q.append(v)
            if len(q) == 3:
                out.append((q[0], q[1], q[2]))
            if v[3]:
                q = [v]
        return out
    return tris


def fill_tri(px, tri, mapping):
    pts = []
    for x, y, col, _ in tri:
        sx = x - 640.0 if mapping == "A" else x / 2.0
        pts.append((sx, y))
    (x0, y0), (x1, y1), (x2, y2) = pts
    minx = max(0, int(min(x0, x1, x2)))
    maxx = min(W - 1, int(max(x0, x1, x2)) + 1)
    miny = max(0, int(min(y0, y1, y2)))
    maxy = min(H - 1, int(max(y0, y1, y2)) + 1)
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
            w2 = 1.0 - w0 - w1
            if w0 < 0 or w1 < 0 or w2 < 0:
                continue
            px[x, y] = col + (255,)
            n += 1
    return n


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "/tmp/i6_gifpackets.bin"
    frame = int(sys.argv[2]) if len(sys.argv) > 2 else None
    mapping = sys.argv[3] if len(sys.argv) > 3 else "B"
    pkts = read_packets(path)
    if frame is None:
        import collections
        cnt = collections.Counter(p[2] for p in pkts)
        frame = max(cnt, key=cnt.get)
        print("busiest frame:", frame, cnt[frame])
    img = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    px = img.load()
    ntr = ndraw = npkt = 0
    for lo, hi, f, ofx, ofy, payload in pkts:
        if f != frame:
            continue
        dec = decode(lo, hi, ofx, ofy, payload)
        if not dec:
            continue
        ptype, verts = dec
        tris = assemble(ptype, verts)
        n = 0
        for t in tris:
            n += fill_tri(px, t, mapping)
        npkt += 1
        ntr += len(tris)
        ndraw += 1 if n else 0
    img.save("/tmp/i7_world_%d_%s.png" % (frame, mapping))
    print("frame %d mapping %s: %d pkts, %d tris, %d drew pixels -> /tmp/i7_world_%d_%s.png"
          % (frame, mapping, npkt, ntr, ndraw, frame, mapping))
    ref = Image.open(REF).convert("RGBA")
    side = Image.new("RGBA", (W * 2 + 8, H), (0, 0, 0, 255))
    side.paste(img, (0, 0))
    side.paste(ref, (W + 8, 0))
    side.save("/tmp/i7_world_side_%d_%s.png" % (frame, mapping))


if __name__ == "__main__":
    main()
