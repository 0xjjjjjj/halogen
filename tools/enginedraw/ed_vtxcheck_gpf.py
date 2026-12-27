# GPF draws projected the VU's way (clip / w + 2048, 12.4) vs kick XYZF2: ed_vtxcheck_gpf.py DL f.gpf..
import struct
import sys

import numpy as np


def read_gpf(path, pts):
    b = open(path, 'rb').read()
    magic, dsz, fsz, _ = struct.unpack_from('<4I', b, 0)
    if magic != 0x31465047:
        raise SystemExit('bad gpf ' + path)
    o = 16 + 8 + 8 + 8 + 8
    nm = struct.unpack_from('<I', b, o)[0]
    o += 4
    meshes = {}
    for _ in range(nm):
        key, gen, stride = struct.unpack_from('<QII', b, o)
        o += 16
        nv = struct.unpack_from('<I', b, o)[0]
        o += 4
        vtx = np.frombuffer(b, '<f4', nv, o).reshape(-1, stride)
        o += nv * 4
        ni = struct.unpack_from('<I', b, o)[0]
        o += 4 + ni * 4
        meshes[key] = vtx
    nd = struct.unpack_from('<I', b, o)[0]
    o += 4
    for i in range(nd):
        d = o + i * dsz
        m = np.array(struct.unpack_from('<16f', b, d), dtype=np.float32).reshape(4, 4)
        row = np.array(struct.unpack_from('<3f', b, d + 64), dtype=np.float32)
        key = struct.unpack_from('<Q', b, d + 80)[0]
        skinned = struct.unpack_from('<I', b, d + 96)[0]
        if skinned or key not in meshes:
            continue
        p = (meshes[key][:, :3].astype(np.float32) + row) / np.float32(16)
        c = p @ m[:3] + m[3]
        ok = c[:, 3] > 0
        sx = c[ok, 0] / c[ok, 3]
        sy = c[ok, 1] / c[ok, 3]
        xs = np.round((sx + 2048) * 16).astype(np.int64) & 0xffff
        ys = np.round((sy + 2048) * 16).astype(np.int64) & 0xffff
        pts.update(zip(xs.tolist(), ys.tolist()))


def main():
    dl = open(sys.argv[1], 'rb').read()
    pts = set()
    for g in sys.argv[2:]:
        read_gpf(g, pts)
    o = tot = hit = near = kicks = 0
    while o + 32 <= len(dl):
        h = struct.unpack_from('<8I', dl, o)
        if h[0] not in (0x31524c44, 0x32524c44):
            break
        ss, outn, size = h[6], h[5], 16384
        q = o + 32 + 2 * ss + 2 * size
        tag = struct.unpack_from('<Q', dl, q)[0]
        nloop, nreg = tag & 0x7fff, (tag >> 60) or 16
        q += 16
        kicks += 1
        for _ in range(nloop):
            x, y = struct.unpack_from('<2I', dl, q + (nreg - 1) * 16)
            x &= 0xffff
            y &= 0xffff
            tot += 1
            if (x, y) in pts:
                hit += 1
            elif any((x + dx, y + dy) in pts for dx in (-1, 0, 1) for dy in (-1, 0, 1)):
                near += 1
            q += nreg * 16
        o += 32 + 2 * ss + 2 * size + outn + (16384 if h[0] == 0x32524c44 else 0)
    print('kicks', kicks, 'kick vertices', tot, 'exact 12.4 match', hit, 'within 1/16 px', near,
          'projected points', len(pts))


main()
