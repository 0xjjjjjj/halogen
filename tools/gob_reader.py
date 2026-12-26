#!/usr/bin/env python3
"""Read Snowblind GOB/LMP containers, level objects.ob tables and AMX script strings.

Formats are described in docs/game-knowledge.md. Reads disc files only; writes nothing.
"""
import argparse
import re
import struct
import sys


def gob_entries(data):
    """GOB directory: {name[32], offset u32, size u32} records until an empty name."""
    out, i = [], 0
    while i + 40 <= len(data):
        name = data[i:i + 32].split(b"\0")[0]
        if not name:
            break
        off, size = struct.unpack_from("<II", data, i + 32)
        out.append((name.decode("latin1"), off, size))
        i += 40
    return out


def lmp_entries(data):
    """LMP: u32 count, then {name_off, data_off, size} u32 triples, offsets from LMP start."""
    (count,) = struct.unpack_from("<I", data, 0)
    out = []
    for k in range(count):
        noff, doff, size = struct.unpack_from("<III", data, 4 + 12 * k)
        name = data[noff:noff + 64].split(b"\0")[0].decode("latin1")
        out.append((name, doff, size))
    return out


def lmp_member(data, name):
    for n, off, size in lmp_entries(data):
        if n.lower() == name.lower():
            return data[off:off + size]
    raise KeyError(name)


def level_lmp(gob, path):
    """The level LMP is the GOB member named after the GOB (kelethin.lmp in KELETHIN.GOB)."""
    stem = path.replace("\\", "/").rsplit("/", 1)[-1].rsplit(".", 1)[0].lower()
    for n, off, size in gob_entries(gob):
        if n.lower() == stem + ".lmp":
            return gob[off:off + size]
    raise KeyError(stem + ".lmp")


def objects(ob):
    """objects.ob: u32 count, u32 strtab_off, then records [type_stroff u32][len u16][yaw u16]
    [x y z f32][nprops u32][prop_stroff u32 * nprops]; len includes the 8-byte header."""
    count, st = struct.unpack_from("<II", ob, 0)

    def s(o):
        return ob[st + o:st + o + 128].split(b"\0")[0].decode("latin1").strip()

    i, out = 8, []
    for k in range(count):
        t, ln, yaw = struct.unpack_from("<IHH", ob, i)
        x, y, z = struct.unpack_from("<3f", ob, i + 8)
        props = []
        if ln >= 24:
            (n,) = struct.unpack_from("<I", ob, i + 20)
            for j in range(n):
                if 24 + 4 * j + 4 <= ln:
                    (so,) = struct.unpack_from("<I", ob, i + 24 + 4 * j)
                    if so:  # 0 terminates the list (it points at the first type name)
                        props.append(s(so))
        out.append({"idx": k, "type": s(t), "yaw": yaw * 360.0 / 65536, "pos": (x, y, z),
                    "props": props})
        i += ln
    return out


def amx_strings(scr, minlen=5):
    """AMX packed strings store 4 chars per big-endian cell; byte-swap each cell to read them."""
    sw = b"".join(scr[i:i + 4][::-1] for i in range(0, len(scr) - 3, 4))
    return [(m.start(), m.group().decode()) for m in re.finditer(rb"[ -~]{%d,}" % minlen, sw)]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("cmd", choices=["gob", "lmp", "objects", "script"])
    ap.add_argument("file", help="a .GOB or .LMP from bin/disc/BG/DATA")
    ap.add_argument("--type", help="objects: only this object type (e.g. Savepoint)")
    args = ap.parse_args()
    data = open(args.file, "rb").read()
    is_gob = args.file.upper().endswith(".GOB")
    if args.cmd == "gob":
        for n, off, size in gob_entries(data):
            print(f"{n:24s} off=0x{off:08x} size={size}")
        return
    lmp = level_lmp(data, args.file) if is_gob else data
    if args.cmd == "lmp":
        for n, off, size in lmp_entries(lmp):
            print(f"{n:24s} off=0x{off:08x} size={size}")
    elif args.cmd == "objects":
        for o in objects(lmp_member(lmp, "objects.ob")):
            if args.type and o["type"] != args.type:
                continue
            x, y, z = o["pos"]
            print(f"{o['idx']:4d} {o['type']:18s} pos=({x:8.1f},{y:8.1f},{z:7.1f}) "
                  f"yaw={o['yaw']:5.1f} {' '.join(o['props'])}")
    elif args.cmd == "script":
        for off, s in amx_strings(lmp_member(lmp, "script.scr")):
            print(f"0x{off:05x} {s}")


if __name__ == "__main__":
    sys.exit(main())
