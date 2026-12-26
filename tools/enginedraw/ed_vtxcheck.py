# Check recorded draws against VU1 0x230 output: ed_vtxcheck.py DL_REC.bin ENGINE_DRAW_DIR
import struct, sys, glob
import numpy as np
dl = open(sys.argv[1], 'rb').read(); dirn = sys.argv[2]
mb = open(dirn + '/meshes.bin', 'rb').read(); meshes = {}; o = 0
while o + 32 <= len(mb):
    h = struct.unpack_from('<8I', mb, o); o += 32
    npos, nv, nt = h[5], h[6], h[7]
    pos = np.frombuffer(mb, '<i2', npos * 3, o).reshape(-1, 3); o += npos * 6 + npos * 3
    vt = np.frombuffer(mb, dtype=np.dtype([('p', '<u4'), ('u', '<u2'), ('v', '<u2')]), count=nv, offset=o); o += nv * 8 + nt * 12
    meshes[h[1]] = (h[4], pos, vt)
e = open(sorted(glob.glob(dirn + '/frame_*.edf'))[0], 'rb').read()
_, fr, n, sz = struct.unpack_from('<4I', e, 0)
pts = set()
for i in range(n):
    b = 16 + i * sz
    kind, packet = struct.unpack_from('<2I', e, b)
    if kind != 1 or packet not in meshes: continue
    row = np.array(struct.unpack_from('<4i', e, b + 48)[:3], dtype=np.float32)
    m = np.array(struct.unpack_from('<16f', e, b + 64), dtype=np.float32).reshape(4, 4)
    mode, pos, vt = meshes[packet]
    p = pos[vt['p']].astype(np.float32) + (row if mode == 1 else 0)
    p = p / np.float32(16)
    c = p @ m[:3] + m[3]
    ok = c[:, 3] > 0
    sx = c[ok, 0] / c[ok, 3]; sy = c[ok, 1] / c[ok, 3]
    for x, y in zip(np.round((sx + 2048) * 16).astype(np.int64) & 0xffff, np.round((sy + 2048) * 16).astype(np.int64) & 0xffff):
        pts.add((int(x), int(y)))
o = 0; tot = hit = near = 0
while o + 32 <= len(dl):
    h = struct.unpack_from('<8I', dl, o)
    if h[0] != 0x31524c44: break
    ss = h[6]; outo = o + 32 + 2 * ss + 2 * 16384; outn = h[5]
    q = outo
    tag = struct.unpack_from('<Q', dl, q)[0]; nloop = tag & 0x7fff; q += 16
    for k in range(nloop):
        xyz = dl[q + 32:q + 48]
        x, y = struct.unpack_from('<I', xyz, 0)[0] & 0xffff, struct.unpack_from('<I', xyz, 4)[0] & 0xffff
        tot += 1
        if (x, y) in pts: hit += 1
        elif any((x + dx, y + dy) in pts for dx in (-1, 0, 1) for dy in (-1, 0, 1)): near += 1
        q += 48
    o += 32 + 2 * ss + 2 * 16384 + outn
print('frame', fr, 'kick vertices', tot, 'exact 12.4 match', hit, 'within 1/16 px', near, 'recorded points', len(pts))
