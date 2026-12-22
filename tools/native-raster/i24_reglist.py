#!/usr/bin/env python3
"""Round-2 item 3, attempt A5: the non-packed transfers in /tmp/i8_nopack.bin
were classified as upload chains, but their flg==1 REGLIST payloads were never
examined. Walk every transfer with the vendor tag loop; for REGLIST entries
whose register id is a position register (0x4/0x5/0xC/0xD) decode the 8-byte
vertex per GS::writeRegisterUnlocked (x=v&0xFFFF, y=(v>>16)&0xFFFF, both /16)
and count walkway-signature hits (raw x [39000,45000], y [34000,35500])."""
import struct
import sys
from collections import Counter

GEOM = {0x4, 0x5, 0xC, 0xD}

def sig(x, y):
    return 39000 <= x <= 45000 and 34000 <= y <= 35500

def main():
    path = sys.argv[1] if len(sys.argv) > 1 else '/tmp/i8_nopack.bin'
    data = open(path, 'rb').read()
    off = 0
    frames = Counter()
    tot = Counter()          # tag flg totals
    regid = Counter()        # REGLIST register ids
    geom_by_frame = Counter()
    sig_by_frame = Counter()
    geom_by_transfer = []    # (frame, transfer offset, nelem, nsig)
    samples = []
    nrec = 0
    while off + 8 <= len(data):
        f, size = struct.unpack_from('<II', data, off)
        rec_off = off
        off += 8
        if off + size > len(data):
            break
        buf = data[off:off + size]
        off += size
        nrec += 1
        frames[f] += 1
        o = 0
        tgeom = tsig = 0
        while o + 16 <= len(buf):
            lo, hi = struct.unpack_from('<QQ', buf, o)
            o += 16
            nloop = lo & 0x7FFF
            flg = (lo >> 58) & 3
            nreg = (lo >> 60) & 0xF or 16
            tot[flg] += 1
            regs = [(hi >> (i * 4)) & 0xF for i in range(nreg)]
            if flg == 0:
                nb = nloop * nreg * 16
                if o + nb > len(buf):
                    break
                for r in sorted(set(regs) & GEOM):
                    for i in range(nloop):
                        l = struct.unpack_from('<Q', buf, o + i * nreg * 16 + r * 16)[0]
                        if sig(l & 0xFFFF, (l >> 32) & 0xFFFF):
                            tsig += 1
                o += nb
            elif flg == 1:
                ne = nloop * nreg
                if o + ne * 8 > len(buf):
                    break
                for i in range(ne):
                    v = struct.unpack_from('<Q', buf, o + i * 8)[0]
                    r = regs[i % nreg]
                    regid[r] += 1
                    if r in GEOM:
                        tgeom += 1
                        x = v & 0xFFFF
                        y = (v >> 16) & 0xFFFF
                        if sig(x, y):
                            tsig += 1
                            if len(samples) < 12:
                                samples.append((f, rec_off, r, hex(v), x, y))
                o += ne * 8 + (8 if (ne & 1) else 0)
            else:
                o += nloop * 16
                if o > len(buf):
                    break
        if tgeom:
            geom_by_transfer.append((f, rec_off, tgeom, tsig))
            geom_by_frame[f] += tgeom
            sig_by_frame[f] += tsig
    print('records=%d frames=%d..%d bytes=%d' % (nrec, min(frames), max(frames), len(data)))
    print('tag flg totals: packed=%d reglist=%d image/dis=%d' % (tot[0], tot[1], tot[2] + tot[3]))
    print('REGLIST register ids:', dict(regid.most_common(12)))
    ng = sum(t[2] for t in geom_by_transfer)
    ns = sum(t[3] for t in geom_by_transfer)
    print('transfers with geometry REGLIST entries: %d, geom entries=%d, sig hits=%d'
          % (len(geom_by_transfer), ng, ns))
    if geom_by_transfer:
        for f, o, g, s in sorted(geom_by_transfer, key=lambda t: -t[2])[:10]:
            print('  f=%d @%d geom=%d sig=%d' % (f, o, g, s))
        print('sig hits by frame:', dict(sorted(sig_by_frame.items())))
    for s in samples:
        print('sample', s)

if __name__ == '__main__':
    main()
