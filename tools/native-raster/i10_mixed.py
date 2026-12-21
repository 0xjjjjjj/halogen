#!/usr/bin/env python3
"""Round-2 item 3: the capture hook uses visitPackedGifPacket, which rejects a
whole transfer at the first non-packed tag or a chain that does not end exactly
at sizeBytes; GS::processGIFPacket's own tag loop handles mixed chains. This
tool re-parses /tmp/i8_nopack.bin with the processGIFPacket loop and renders the
geometry tags of one frame (packed-bin packets merged in), mapping B."""
import struct
import sys

from PIL import Image

import i7_world as W

W_, H_ = 640, 448
OFL = [1408.0, 1824.0]


def parse_mixed(buf):
    """Yield (lo, hi, payload) for flg==PACKED geometry tags, mirroring the
    vendor tag loop: skip REGLIST/IMAGE payloads without parsing them."""
    o = 0
    while o + 16 <= len(buf):
        lo, hi = struct.unpack_from('<QQ', buf, o)
        o += 16
        nloop = lo & 0x7FFF
        flg = (lo >> 58) & 3
        nreg = (lo >> 60) & 0xF or 16
        if flg == 0:
            nb = nloop * nreg * 16
            if o + nb > len(buf):
                return
            yield lo, hi, buf[o:o + nb]
            o += nb
        elif flg == 1:
            o += nloop * nreg * 8
            if (nloop * nreg) & 1:
                o += 8
        else:
            o += nloop * 16


def main():
    frame = int(sys.argv[1]) if len(sys.argv) > 1 else 5091
    np_bin = '/tmp/i8_nopack.bin'
    pk_bin = '/tmp/i6_gifpackets.bin'
    recs = [p for p in W.read_packets(pk_bin) if p[2] == frame]
    data = open(np_bin, 'rb').read()
    off = 0
    while off + 8 <= len(data):
        f, size = struct.unpack_from('<II', data, off)
        off += 8
        if off + size > len(data):
            break
        buf = data[off:off + size]
        off += size
        if f != frame:
            continue
        for lo, hi, pl in parse_mixed(buf):
            nloop = lo & 0x7FFF
            nreg = (lo >> 60) & 0xF or 16
            recs.append((lo, hi, f, 22528, 29192, pl))
    img = Image.new('RGBA', (W_, H_), (0, 0, 0, 255))
    px = img.load()
    npkt = ntri = ndraw = 0
    for lo, hi, f, ofx, ofy, pl in recs:
        dec = W.decode(lo, hi, ofx, ofy, pl)
        if not dec:
            continue
        pt, verts = dec
        tris = W.assemble(pt, verts)
        n = 0
        for t in tris:
            n += W.fill_tri(px, t, 'B')
        npkt += 1
        ntri += len(tris)
        ndraw += 1 if n else 0
    img.save('/tmp/i10_mixed_%d.png' % frame)
    print('frame %d: %d pkts, %d tris, %d drew -> /tmp/i10_mixed_%d.png'
          % (frame, npkt, ntri, ndraw, frame))


if __name__ == '__main__':
    main()
