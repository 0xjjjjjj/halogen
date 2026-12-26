#!/usr/bin/env python3
"""Read draw-list records: dlrec.py file [n]."""
import struct, sys, collections

def records(path):
    with open(path, 'rb') as f:
        while True:
            h = f.read(32)
            if len(h) < 32: return
            magic, pc, top, itop, frame, outn, ssz, cyc = struct.unpack('<8I', h)
            pre = f.read(ssz); pd = f.read(16384); post = f.read(ssz); qd = f.read(16384); out = f.read(outn)
            code = f.read(16384) if magic == 0x32524c44 else None
            yield dict(code=code, pc=pc, top=top, itop=itop, frame=frame, cyc=cyc, pre=pre, pd=pd, post=post, qd=qd, out=out)

def vf(st, r): return struct.unpack_from('<4f', st, r * 16)
def vi(st): return struct.unpack_from('<16i', st, 512)

if __name__ == '__main__':
    n = int(sys.argv[2]) if len(sys.argv) > 2 else 3
    stat = collections.Counter(); k = 0
    for r in records(sys.argv[1]):
        lit = any(vf(r['pre'], 5))
        stat[(hex(r['pc']), r['frame'] // 1000 * 1000, lit)] += 1
        if k < n and r['pc'] == 0x230:
            k += 1
            print(hex(r['pc']), 'f', r['frame'], 'top', hex(r['top']), 'itop', r['itop'], 'cyc', r['cyc'], 'out', len(r['out']))
            for i in range(1, 19): print('  vf%d' % i, ['%.6g' % x for x in vf(r['pre'], i)])
            print('  vi', [hex(x) for x in vi(r['pre'])])
            t = r['out'][:16]; lo, hi = struct.unpack('<QQ', t)
            print('  tag nloop', lo & 0x7fff, 'eop', lo >> 15 & 1, 'pre', lo >> 46 & 1, 'prim', hex(lo >> 47 & 0x7ff), 'flg', lo >> 58 & 3, 'nreg', lo >> 60, 'regs', hex(hi))
            print('  d1020', struct.unpack_from('<4f', r['pd'], 1020 * 16))
    for k2, v in sorted(stat.items()): print(k2, v)
