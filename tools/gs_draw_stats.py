#!/usr/bin/env python3
"""Decode GIF packets of a PCSX2-format GS dump into draws and summarise texture/coordinate use.

Usage: gs_draw_stats.py <dump.gs> [first_vsync] [n_vsyncs]
Prints, per (TEX0 tw/th/tbw/psm, FST, prim, path) group: vertex count, S/Q and T/Q ranges in
texture repeats (or U/V in texels / 2^tw), and the GIF tag layouts that fed it.
"""
import collections
import importlib.util
import mmap
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("pgd", os.path.join(HERE, "parse-gs-dump.py"))
pgd = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pgd)


def f32(bits):
    return struct.unpack("<f", struct.pack("<I", bits & 0xFFFFFFFF))[0]


class State:
    def __init__(self):
        self.prim = 0
        self.prmode = 0
        self.prmodecont = 1
        self.tex0 = [0, 0]
        self.tex0src = ["never", "never"]
        self.clamp = [0, 0]
        self.s = self.t = 0.0
        self.q = 1.0
        self.u = self.v = 0
        self.tag = ""
        self.path = 0


class Stats:
    def __init__(self):
        self.groups = collections.defaultdict(lambda: {"n": 0, "sq": [], "tq": [], "tags": collections.Counter(),
                                                       "tbp": collections.Counter(), "clamp": collections.Counter(),
                                                       "q": [], "src": collections.Counter()})

    def vertex(self, st):
        prim = st.prim if st.prmodecont else (st.prim & 7) | (st.prmode & ~7)
        if not (prim >> 4) & 1:
            return
        ctx = (prim >> 9) & 1
        fst = (prim >> 8) & 1
        t0 = st.tex0[ctx]
        tw = (t0 >> 26) & 0xF
        th = (t0 >> 30) & 0xF
        tbw = (t0 >> 14) & 0x3F
        psm = (t0 >> 20) & 0x3F
        key = (st.path, prim & 7, fst, tw, th, tbw, psm)
        g = self.groups[key]
        g["n"] += 1
        g["tags"][st.tag] += 1
        g["tbp"][t0 & 0x3FFF] += 1
        g["src"]["ctx%d<-%s" % (ctx, st.tex0src[ctx])] += 1
        g["clamp"][st.clamp[ctx] & 0xF] += 1
        if len(g["sq"]) < 200000:
            if fst:
                g["sq"].append(st.u / 16.0 / (1 << tw))
                g["tq"].append(st.v / 16.0 / (1 << th))
            else:
                q = st.q if st.q != 0 else 1.0
                g["sq"].append(st.s / q)
                g["tq"].append(st.t / q)
                g["q"].append(st.q)


def write_reg(st, stats, reg, lo, hi=None, packed=False):
    if reg == 0x00:
        st.prim = lo & 0x7FF
    elif reg == 0x01:
        if packed:
            st.q = f32(hi & 0xFFFFFFFF) if hi is not None else st.q
        else:
            st.q = f32(lo >> 32)
    elif reg == 0x02:
        st.s = f32(lo & 0xFFFFFFFF)
        st.t = f32(lo >> 32)
        if packed and hi is not None:
            st.q = f32(hi & 0xFFFFFFFF)
    elif reg == 0x03:
        st.u = lo & 0x3FFF
        st.v = (lo >> 32 if packed else lo >> 16) & 0x3FFF
    elif reg in (0x04, 0x05, 0x0C, 0x0D):
        kick = True
        if packed and hi is not None and (hi >> 47) & 1:
            kick = False
        if reg in (0x04, 0x05) and kick:
            stats.vertex(st)
    elif reg in (0x06, 0x07):
        st.tex0[reg - 6] = lo
        st.tex0src[reg - 6] = st.tag
    elif reg in (0x08, 0x09):
        st.clamp[reg - 8] = lo
    elif reg == 0x1A:
        st.prmodecont = lo & 1
    elif reg == 0x1B:
        st.prmode = lo & 0x7FF


def walk_transfer(buf, off, size, st, stats):
    end = min(off + size, len(buf))
    pos = off
    while pos + 16 <= end:
        lo, hi = struct.unpack_from("<QQ", buf, pos)
        pos += 16
        nloop = lo & 0x7FFF
        pre = (lo >> 46) & 1
        prim = (lo >> 47) & 0x7FF
        flg = (lo >> 58) & 3
        nreg = ((lo >> 60) & 0xF) or 16
        regs = [(hi >> (4 * i)) & 0xF for i in range(nreg)]
        st.tag = "%s:%s" % ("PRE" if pre else "-", "".join("%x" % r for r in regs)) if flg == 0 else ("REGLIST" if flg == 1 else "IMG")
        if pre and flg != 2:
            st.prim = prim
        if flg == 0:
            for _ in range(nloop):
                for r in regs:
                    if pos + 16 > end:
                        return
                    a, b = struct.unpack_from("<QQ", buf, pos)
                    pos += 16
                    if r == 0xE:
                        write_reg(st, stats, b & 0xFF, a)
                    elif r == 0x01:
                        st.q = f32(b & 0xFFFFFFFF)
                    elif r == 0x02:
                        st.s = f32(a & 0xFFFFFFFF)
                        st.t = f32(a >> 32)
                        st.q = f32(b & 0xFFFFFFFF)
                    elif r == 0x03:
                        st.u = a & 0x3FFF
                        st.v = (a >> 32) & 0x3FFF
                    elif r in (0x04, 0x05):
                        if not (b >> 47) & 1:
                            stats.vertex(st)
                    elif r in (0x0C, 0x0D):
                        pass
                    elif r != 0xF:
                        write_reg(st, stats, r, a)
        elif flg == 1:
            words = nloop * nreg
            for i in range(words):
                if pos + 8 > end:
                    return
                v = struct.unpack_from("<Q", buf, pos)[0]
                pos += 8
                r = regs[i % nreg]
                if r != 0xE and r != 0xF:
                    write_reg(st, stats, r, v)
            if words & 1:
                pos += 8
        else:
            pos += nloop * 16


def pct(vals, p):
    if not vals:
        return float("nan")
    s = sorted(vals)
    return s[min(len(s) - 1, int(p * len(s)))]


def main():
    path = sys.argv[1]
    first = int(sys.argv[2]) if len(sys.argv) > 2 else 0
    count = int(sys.argv[3]) if len(sys.argv) > 3 else 3
    with open(path, "rb") as fh:
        buf = mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ)
    hdr = pgd.parse_header(buf)
    off = hdr["packet_offset"]
    if hdr.get("state_size") == 425:
        off += 4194304 + 84  # halogen writer: VRAM + gif paths + internal_q follow the 425 B block
    st = State()
    stats = Stats()
    vs = 0
    while off < len(buf) and vs < first + count:
        pkt = pgd.parse_packet(buf, off)
        if pkt is None:
            break
        if pkt["name"] == "Transfer" and vs >= first:
            st.path = pkt["path"]
            walk_transfer(buf, pkt["data_offset"], pkt["size"], st, stats)
        elif pkt["name"] == "VSync":
            vs += 1
        off += pkt["total_size"]
    print("vsyncs %d..%d" % (first, vs))
    print("path prim fst tw th tbw psm | verts | S/Q p1 p50 p99 | T/Q p1 p50 p99 | clamp | top tags | top tbp")
    for key, g in sorted(stats.groups.items(), key=lambda kv: -kv[1]["n"]):
        print("%s | %d | %.2f %.2f %.2f | %.2f %.2f %.2f | %s | %s | %s" % (
            key, g["n"], pct(g["sq"], .01), pct(g["sq"], .5), pct(g["sq"], .99),
            pct(g["tq"], .01), pct(g["tq"], .5), pct(g["tq"], .99),
            dict(g["clamp"].most_common(3)), g["tags"].most_common(2), g["tbp"].most_common(3)) + "  src=%s" % g["src"].most_common(3))


if __name__ == "__main__":
    main()
