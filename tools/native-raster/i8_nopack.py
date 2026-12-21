#!/usr/bin/env python3
"""Round-2 item 3: reader for the [tmp] non-packed GIF transfer dump
(/tmp/i8_nopack.bin, {u32 frame, u32 size, bytes} records). Reports per-frame
transfer counts/sizes and a VIF/GIF opcode histogram for one frame's transfers.
"""
import collections
import struct
import sys


def read_records(path):
    data = open(path, "rb").read()
    off = 0
    out = []
    while off + 8 <= len(data):
        f, size = struct.unpack_from("<II", data, off)
        if off + 8 + size > len(data):
            break
        out.append((f, data[off + 8:off + 8 + size]))
        off += 8 + size
    return out


def gif_opcodes(buf, limit=200000):
    """Unpacked GIF: 16 B header per loop group? Actually a transfer may hold
    many GIF packets; walk them: header lo/hi then payloads of nloop*16 bytes
    when flg==PACKED, or raw DFW words when flg==UNPACKED (16 B each)."""
    hist = collections.Counter()
    off = 0
    n = 0
    while off + 16 <= len(buf) and n < limit:
        lo, hi = struct.unpack_from("<QQ", buf, off)
        flg = (lo >> 58) & 3
        nloop = lo & 0x7FFF
        if flg == 0:  # unpacked: 16-byte data flow words follow
            payload = min(nloop * 16, len(buf) - off - 16)
            for i in range(0, payload - 15, 16):
                w0, w1 = struct.unpack_from("<II", buf, off + 16 + i)
                hist[("dw", (w0 >> 24) & 0xFF)] += 1
            off += 16 + payload
        elif flg == 1:  # packed
            nreg = (lo >> 60) & 0xF or 16
            payload = min(nloop * nreg * 16, len(buf) - off - 16)
            hist[("packed", nreg)] += 1
            off += 16 + payload
        else:
            break
        n += 1
    return hist


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "/tmp/i8_nopack.bin"
    recs = read_records(path)
    cnt = collections.Counter()
    sizes = collections.defaultdict(list)
    for f, b in recs:
        cnt[f] += 1
        sizes[f].append(len(b))
    print("transfers:", len(recs), "frames:", len(cnt))
    for f in sorted(cnt)[:20]:
        ss = sizes[f]
        print("f=%d n=%d sizes[min,max]=%d,%d sum=%d" % (f, cnt[f], min(ss), max(ss), sum(ss)))
    if len(sys.argv) > 2:
        f = int(sys.argv[2])
        for fr, b in recs:
            if fr == f:
                h = gif_opcodes(b)
                print("f=%d size=%d top opcodes:" % (f, len(b)))
                for k, c in h.most_common(12):
                    print("   ", k, c)
                break


if __name__ == "__main__":
    main()
