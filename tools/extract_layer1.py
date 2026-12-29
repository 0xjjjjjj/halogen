#!/usr/bin/env python3
"""Extract the second layer of a PS2 DVD-9 ISO into a folder.

Tools like 7z read only layer 0's ISO9660 tree; on CoN that drops 103 files,
among them most act 2-4 level GOBs (cloudt, desert, ...). Layer 1 has its own
volume descriptor at (layer-0 volume size - 16) + 16 and LSNs relative to that
start. The runtime's virtual disc merges <cd root>-layer1 (or $PS2X_CD_LAYER1)
over the cd root, so the usual target is bin/disc-layer1.

usage: extract_layer1.py ISO OUTDIR [--list]
"""
import os
import struct
import sys

SECTOR = 2048


def walk(f, base, lba, size, path, out):
    f.seek((base + lba) * SECTOR)
    data = f.read(size)
    o = 0
    while o < len(data):
        n = data[o]
        if n == 0:
            o = (o // SECTOR + 1) * SECTOR
            continue
        elba = struct.unpack_from("<I", data, o + 2)[0]
        esz = struct.unpack_from("<I", data, o + 10)[0]
        flags = data[o + 25]
        name = data[o + 33:o + 33 + data[o + 32]]
        o += n
        if name in (b"\0", b"\1"):
            continue
        name = name.decode("latin1").split(";")[0]
        if flags & 2:
            walk(f, base, elba, esz, path + name + "/", out)
        else:
            out.append((path + name, base + elba, esz))


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    iso, outdir = sys.argv[1], sys.argv[2]
    with open(iso, "rb") as f:
        f.seek(16 * SECTOR)
        pvd0 = f.read(SECTOR)
        base = struct.unpack_from("<I", pvd0, 80)[0] - 16
        f.seek((base + 16) * SECTOR)
        pvd = f.read(SECTOR)
        if pvd[1:6] != b"CD001":
            sys.exit("no layer-1 volume descriptor at sector %d (single-layer image?)" % (base + 16))
        files = []
        root = pvd[156:190]
        walk(f, base, struct.unpack_from("<I", root, 2)[0], struct.unpack_from("<I", root, 10)[0], "", files)
        for rel, lsn, size in files:
            if "--list" in sys.argv:
                print("%d\t%d\t%s" % (lsn, size, rel))
                continue
            dst = os.path.join(outdir, *rel.split("/"))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            f.seek(lsn * SECTOR)
            left = size
            with open(dst, "wb") as w:
                while left:
                    chunk = f.read(min(left, 1 << 22))
                    if not chunk:
                        sys.exit("short read in " + rel)
                    w.write(chunk)
                    left -= len(chunk)
        if "--list" not in sys.argv:
            print("layer 1 at sector %d: %d files -> %s" % (base, len(files), outdir))


if __name__ == "__main__":
    main()
