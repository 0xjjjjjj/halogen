// HUD primitives from the GIF stream on the enginetex worker; HALOGEN_GPU_2D=2: the GS submit tap.
#include "engine_2d.h"

#include "engine_tex.h"
#include "gpu_prof.h"
#include "runtime/gs/gs_frontend.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <mutex>

extern bool (*g_gsSubmitTapWants)(const GSContext &ctx); // vendor gs_frontend.cpp
extern int g_gsGifPath; // vendor gs_frontend.cpp, set by the GIF arbiter
extern void (*g_gsCopyTap)(const GSBitBltBuf &buf, const GSTrxPos &pos, const GSTrxReg &reg);

namespace engine2d
{
namespace
{
    bool g_on = false;
    bool g_gifMode = false; // capture from the GIF stream (enginetex worker) instead of the GS tap
    std::mutex g_mutex;
    std::vector<Prim> g_cur;   // since the last engine frame end (the capturing thread only)
    std::vector<Prim> g_last;  // the last closed frame (raw)
    std::vector<Prim> g_spare; // take()'s list back, cleared, for close to reuse (under g_mutex)
    uint64_t g_lastFrame = 0;
    bool g_ready = false;
    std::atomic<uint32_t> g_fbw3d{0}; // widest z-tested target seen this frame
    std::vector<uint32_t> g_copyDst;  // TRXDIR=2 destinations this frame (capturing thread)
    std::vector<uint32_t> g_rttDst;   // blocks of small targets (FBW <= 4: blob shadows) drawn this frame
    bool copyDst(uint32_t tbp0)
    {
        for (uint32_t d : g_copyDst)
            if (d == tbp0) return true;
        return false;
    }
    bool rttDst(uint32_t tbp0)
    {
        for (uint32_t d : g_rttDst)
            if (d == tbp0) return true;
        return false;
    }
    constexpr size_t kMaxPrims = 1u << 17;

    uint64_t packTex0(const GSTex0Reg &t)
    {
        return uint64_t(t.tbp0 & 0x3FFFu) | uint64_t(t.tbw & 0x3Fu) << 14 | uint64_t(t.psm & 0x3Fu) << 20 |
               uint64_t(t.tw & 0xFu) << 26 | uint64_t(t.th & 0xFu) << 30 | uint64_t(t.tcc & 1u) << 34 |
               uint64_t(t.tfx & 3u) << 35 | uint64_t(t.cbp & 0x3FFFu) << 37 | uint64_t(t.cpsm & 0xFu) << 51 |
               uint64_t(t.csm & 1u) << 55 | uint64_t(t.csa & 0x1Fu) << 56;
    }

    // One kicked primitive; `here`: decode on this thread (the tap's own), else a worker ticket
    void record(const GSContext &c, const GSPrimReg &prim, const GSVertex *vs, uint32_t nv, int path, bool here,
                uint64_t scanmsk)
    {
        gpuprof::Scope sc(gpuprof::Tap2d);
        const bool zte = (c.test >> 16) & 1u, always = ((c.test >> 17) & 3u) == 1u;
        static const bool all = [] { const char *v = std::getenv("HALOGEN_GPU_2D_ALL"); return v && *v == '1'; }();
        const bool grab = zte && !always && prim.tme && copyDst(c.tex0.tbp0); // samples a copy
        const bool direct = zte && !always && path == 2; // EE-built 3D (face sprites); VU is PATH1
        const bool rtt = zte && !always && prim.tme && rttDst(c.tex0.tbp0); // samples a shadow target
        if (c.frame.fbw <= 4u && !rttDst(c.frame.fbp * 32u) && g_rttDst.size() < 64u)
            g_rttDst.push_back(c.frame.fbp * 32u);
        if (zte && !always && !all && !grab && !direct && !rtt)
        { // 3D: keep only the first z-tested prim per target width (classify's start marker)
            uint32_t seen = g_fbw3d.load(std::memory_order_relaxed);
            do
                if (c.frame.fbw <= seen) return;
            while (!g_fbw3d.compare_exchange_weak(seen, c.frame.fbw, std::memory_order_relaxed));
        }
        if (g_cur.size() >= kMaxPrims) return;
        Prim p;
        p.type = static_cast<uint8_t>(prim.type);
        p.tme = prim.tme;
        p.abe = prim.abe;
        p.fst = prim.fst;
        p.scanmsk = static_cast<uint8_t>(scanmsk & 3u);
        p.fbp = c.frame.fbp;
        p.fbw = c.frame.fbw;
        p.fpsm = c.frame.psm;
        p.fbmsk = c.frame.fbmsk;
        p.tbp0 = c.tex0.tbp0;
        p.tbw = c.tex0.tbw;
        p.psm = c.tex0.psm;
        p.tw = c.tex0.tw;
        p.th = c.tex0.th;
        p.tcc = c.tex0.tcc;
        p.tfx = c.tex0.tfx;
        p.cbp = c.tex0.cbp;
        p.cpsm = c.tex0.cpsm;
        p.csa = c.tex0.csa;
        p.alpha = c.alpha;
        p.test = c.test;
        p.clamp = c.clamp;
        p.tex1 = c.tex1;
        p.ofx = c.xyoffset.ofx / 16.0f;
        p.ofy = float(c.xyoffset.ofy >> 4); // drop the 60 fps half-line field offset
        p.scissor[0] = c.scissor.x0;
        p.scissor[1] = c.scissor.x1;
        p.scissor[2] = c.scissor.y0;
        p.scissor[3] = c.scissor.y1;
        p.nv = nv > 3 ? 3u : nv;
        for (uint32_t i = 0; i < p.nv; ++i)
        {
            const GSVertex &s = vs[i];
            p.v[i] = {s.x, s.y, s.s, s.t, s.q, s.u, s.v, {s.r, s.g, s.b, s.a}};
            if ((grab || direct) && p.fst) p.v[i].q = static_cast<float>(s.z); // Q is unused with FST
            else if (rtt && !p.fst)
            { // U/V are unused with STQ: they carry the GS Z
                const uint32_t z = static_cast<uint32_t>(std::clamp(s.z, 0.0, 4294967295.0));
                p.v[i].u = static_cast<uint16_t>(z);
                p.v[i].v = static_cast<uint16_t>(z >> 16);
            }
        }
        if (p.tme && enginetex::enabled() && !rtt) // drawn by the GS: nothing in RAM to decode
            p.texId = here ? enginetex::decodeHere(packTex0(c.tex0), p.texW, p.texH)
                           : enginetex::decodeTex0(packTex0(c.tex0), p.texW, p.texH);
        p.seq = static_cast<uint32_t>(g_cur.size());
        g_cur.push_back(p);
    }

    // TRXDIR=2 copy as a kCopy prim in the same list (heat shimmer: world target rects to a buffer)
    void copyTap(const GSBitBltBuf &b, const GSTrxPos &p, const GSTrxReg &r)
    {
        if (g_cur.size() >= kMaxPrims) return;
        Prim c;
        c.type = kCopy;
        c.tbp0 = b.sbp;
        c.tbw = b.sbw;
        c.psm = b.spsm;
        c.fbp = b.dbp; // block address (64 words), not a page, for copies
        c.fbw = b.dbw;
        c.fpsm = b.dpsm;
        c.scissor[0] = p.ssax;
        c.scissor[1] = p.ssay;
        c.scissor[2] = p.dsax;
        c.scissor[3] = p.dsay;
        c.tw = r.rrw;
        c.th = r.rrh;
        c.seq = static_cast<uint32_t>(g_cur.size());
        g_cur.push_back(c);
        if (!copyDst(b.dbp) && g_copyDst.size() < 64u) g_copyDst.push_back(b.dbp);
    }

    // Whether a kick in context `c` can reach the list (record's 3D early-out, before any work)
    bool wants(const GSContext &c, int path)
    {
        const bool zte = (c.test >> 16) & 1u, always = ((c.test >> 17) & 3u) == 1u;
        return !(zte && !always) || c.frame.fbw > g_fbw3d.load(std::memory_order_relaxed) || copyDst(c.tex0.tbp0) ||
               path == 2 || rttDst(c.tex0.tbp0);
    }

    // HALOGEN_GPU_2D=2: the GS frontend's submit tap (EE thread)
    void tap(const GSPrimitiveBatch &b)
    {
        record(b.state.context, b.state.prim, b.vertices.data(), b.vertexCount, g_gsGifPath, false, b.state.scanmsk);
    }
    bool tapWants(const GSContext &c) { return wants(c, g_gsGifPath); }

    // The GS frontend's register and vertex semantics (gs_frontend.cpp), for what the HUD reads
    struct Asm
    {
        GSContext ctx[2];
        GSPrimReg prim{}, primReg{}, prmodeReg{};
        bool prmodecont = true;
        uint8_t r = 0x80, g = 0x80, b = 0x80, a = 0x80, fog = 0;
        float s = 0.0f, t = 0.0f, q = 1.0f;
        uint16_t u = 0, v = 0;
        GSVertex vq[6];
        int count = 0;
        GSBitBltBuf bitblt{};
        GSTrxPos trxpos{};
        GSTrxReg trxreg{};
        int path = 0;
        uint64_t scanmsk = 0;
        Asm()
        {
            for (GSContext &c : ctx)
            {
                c.frame.fbw = 10;
                c.scissor = {0, 639, 0, 447};
            }
        }

        void vertex(float x, float y, double z, uint8_t f, bool kick)
        {
            GSVertex &vt = vq[count % 6];
            vt.x = x;
            vt.y = y;
            vt.z = z;
            vt.r = r, vt.g = g, vt.b = b, vt.a = a;
            vt.q = q, vt.s = s, vt.t = t, vt.u = u, vt.v = v;
            vt.fog = f;
            ++count;
            int needed = 0;
            switch (prim.type)
            {
            case GS_PRIM_POINT: needed = 1; break;
            case GS_PRIM_LINE: case GS_PRIM_LINESTRIP: case GS_PRIM_SPRITE: needed = 2; break;
            case GS_PRIM_TRIANGLE: case GS_PRIM_TRISTRIP: case GS_PRIM_TRIFAN: needed = 3; break;
            default: return;
            }
            if (count < needed) return;
            const GSContext &c = ctx[prim.ctxt ? 1 : 0];
            if (kick && wants(c, path)) record(c, prim, vq, uint32_t(std::min(needed, 3)), path, true, scanmsk);
            switch (prim.type)
            {
            case GS_PRIM_LINESTRIP: vq[0] = vq[1]; count = 1; break;
            case GS_PRIM_TRISTRIP: vq[0] = vq[1]; vq[1] = vq[2]; count = 2; break;
            case GS_PRIM_TRIFAN: vq[1] = vq[2]; count = 2; break;
            default: count = 0; break;
            }
        }

        static GSPrimReg decodePrim(uint64_t value)
        {
            GSPrimReg p{};
            p.type = static_cast<GSPrimType>(value & 0x7u);
            p.iip = (value >> 3) & 1u;
            p.tme = (value >> 4) & 1u;
            p.fge = (value >> 5) & 1u;
            p.abe = (value >> 6) & 1u;
            p.aa1 = (value >> 7) & 1u;
            p.fst = (value >> 8) & 1u;
            p.ctxt = (value >> 9) & 1u;
            p.fix = (value >> 10) & 1u;
            return p;
        }

        void reg(uint8_t addr, uint64_t value)
        {
            switch (addr)
            {
            case 0x00: // PRIM
                primReg = decodePrim(value);
                if (prmodecont) prim = primReg;
                else prim.type = primReg.type;
                count = 0;
                break;
            case 0x01: // RGBAQ
            {
                r = uint8_t(value), g = uint8_t(value >> 8), b = uint8_t(value >> 16), a = uint8_t(value >> 24);
                const uint32_t qb = uint32_t(value >> 32);
                std::memcpy(&q, &qb, 4);
                if (q == 0.0f) q = 1.0f;
                break;
            }
            case 0x02: // ST
            {
                const uint32_t sb = uint32_t(value), tb = uint32_t(value >> 32);
                std::memcpy(&s, &sb, 4);
                std::memcpy(&t, &tb, 4);
                break;
            }
            case 0x03: u = uint16_t(value & 0x3FFFu); v = uint16_t((value >> 16) & 0x3FFFu); break;
            case 0x04: case 0x0C: // XYZF2 / XYZF3
                vertex(float(value & 0xFFFFu) / 16.0f, float((value >> 16) & 0xFFFFu) / 16.0f,
                       double((value >> 32) & 0xFFFFFFu), uint8_t(value >> 56), addr == 0x04);
                break;
            case 0x05: case 0x0D: // XYZ2 / XYZ3
                vertex(float(value & 0xFFFFu) / 16.0f, float((value >> 16) & 0xFFFFu) / 16.0f,
                       double((value >> 32) & 0xFFFFFFFFu), fog, addr == 0x05);
                break;
            case 0x06: case 0x07: // TEX0
            {
                GSTex0Reg &t0 = ctx[addr - 0x06].tex0;
                t0.tbp0 = uint32_t(value & 0x3FFFu);
                t0.tbw = uint8_t((value >> 14) & 0x3Fu);
                t0.psm = uint8_t((value >> 20) & 0x3Fu);
                t0.tw = uint8_t((value >> 26) & 0xFu);
                t0.th = uint8_t((value >> 30) & 0xFu);
                t0.tcc = uint8_t((value >> 34) & 1u);
                t0.tfx = uint8_t((value >> 35) & 3u);
                t0.cbp = uint32_t((value >> 37) & 0x3FFFu);
                t0.cpsm = uint8_t((value >> 51) & 0xFu);
                t0.csm = uint8_t((value >> 55) & 1u);
                t0.csa = uint8_t((value >> 56) & 0x1Fu);
                t0.cld = uint8_t((value >> 61) & 7u);
                break;
            }
            case 0x08: case 0x09: ctx[addr - 0x08].clamp = value; break;
            case 0x0A: fog = uint8_t(value >> 56); break;
            case 0x14: case 0x15: ctx[addr - 0x14].tex1 = value; break;
            case 0x16: case 0x17: // TEX2
            {
                GSTex0Reg &t0 = ctx[addr - 0x16].tex0;
                t0.psm = uint8_t((value >> 20) & 0x3Fu);
                t0.cbp = uint32_t((value >> 37) & 0x3FFFu);
                t0.cpsm = uint8_t((value >> 51) & 0xFu);
                t0.csm = uint8_t((value >> 55) & 1u);
                t0.csa = uint8_t((value >> 56) & 0x1Fu);
                t0.cld = uint8_t((value >> 61) & 7u);
                break;
            }
            case 0x18: case 0x19: // XYOFFSET
                ctx[addr - 0x18].xyoffset.ofx = uint16_t(value & 0xFFFFu);
                ctx[addr - 0x18].xyoffset.ofy = uint16_t((value >> 32) & 0xFFFFu);
                break;
            case 0x1A: // PRMODECONT
            {
                prmodecont = (value & 1u) != 0;
                const GSPrimType type = primReg.type;
                prim = prmodecont ? primReg : prmodeReg;
                prim.type = type;
                break;
            }
            case 0x22: scanmsk = value; break; // SCANMSK: the font draws each string twice, one per row parity
            case 0x1B: // PRMODE
                prmodeReg = decodePrim(value);
                if (!prmodecont)
                {
                    const GSPrimType type = primReg.type;
                    prim = prmodeReg;
                    prim.type = type;
                }
                break;
            case 0x40: case 0x41: // SCISSOR
            {
                GSScissorReg &sc = ctx[addr - 0x40].scissor;
                sc.x0 = uint16_t(value & 0x7FFu);
                sc.x1 = uint16_t((value >> 16) & 0x7FFu);
                sc.y0 = uint16_t((value >> 32) & 0x7FFu);
                sc.y1 = uint16_t((value >> 48) & 0x7FFu);
                break;
            }
            case 0x42: case 0x43: ctx[addr - 0x42].alpha = value; break;
            case 0x47: case 0x48: ctx[addr - 0x47].test = value; break;
            case 0x4C: case 0x4D: // FRAME
            {
                GSFrameReg &f = ctx[addr - 0x4C].frame;
                f.fbp = uint32_t(value & 0x1FFu);
                f.fbw = uint32_t((value >> 16) & 0x3Fu);
                f.psm = uint8_t((value >> 24) & 0x3Fu);
                f.fbmsk = uint32_t(value >> 32);
                break;
            }
            case 0x50: // BITBLTBUF
                bitblt.sbp = uint32_t(value & 0x3FFFu);
                bitblt.sbw = uint8_t((value >> 16) & 0x3Fu);
                bitblt.spsm = uint8_t((value >> 24) & 0x3Fu);
                bitblt.dbp = uint32_t((value >> 32) & 0x3FFFu);
                bitblt.dbw = uint8_t((value >> 48) & 0x3Fu);
                bitblt.dpsm = uint8_t((value >> 56) & 0x3Fu);
                break;
            case 0x51: // TRXPOS
                trxpos.ssax = uint16_t(value & 0x7FFu);
                trxpos.ssay = uint16_t((value >> 16) & 0x7FFu);
                trxpos.dsax = uint16_t((value >> 32) & 0x7FFu);
                trxpos.dsay = uint16_t((value >> 48) & 0x7FFu);
                trxpos.dir = uint8_t((value >> 59) & 3u);
                break;
            case 0x52: trxreg.rrw = uint16_t(value & 0xFFFu); trxreg.rrh = uint16_t((value >> 32) & 0xFFFu); break;
            case 0x53:
                if ((value & 3u) == 2u) copyTap(bitblt, trxpos, trxreg);
                break;
            default: break;
            }
        }

        void packed(uint8_t d, uint64_t lo, uint64_t hi)
        {
            switch (d)
            {
            case 0x00: reg(0x00, lo & 0x7FFu); break;
            case 0x01: r = uint8_t(lo), g = uint8_t(lo >> 32), b = uint8_t(hi), a = uint8_t(hi >> 32); break;
            case 0x02:
            {
                const uint32_t sb = uint32_t(lo), tb = uint32_t(lo >> 32), qb = uint32_t(hi);
                std::memcpy(&s, &sb, 4);
                std::memcpy(&t, &tb, 4);
                std::memcpy(&q, &qb, 4);
                if (q == 0.0f) q = 1.0f;
                break;
            }
            case 0x03: u = uint16_t(lo & 0x3FFFu); v = uint16_t((lo >> 32) & 0x3FFFu); break;
            case 0x04: // XYZF2 (ADC: no kick)
                vertex(float(lo & 0xFFFFu) / 16.0f, float((lo >> 32) & 0xFFFFu) / 16.0f,
                       double(float(uint32_t((hi >> 4) & 0xFFFFFFu))), uint8_t(hi >> 36), !((hi >> 47) & 1u));
                break;
            case 0x05: // XYZ2
                vertex(float(lo & 0xFFFFu) / 16.0f, float((lo >> 32) & 0xFFFFu) / 16.0f,
                       double(float(uint32_t(hi))), fog, !((hi >> 47) & 1u));
                break;
            case 0x0A: fog = uint8_t(hi >> 36); break;
            case 0x0C: // XYZF3
                vertex(float(lo & 0xFFFFu) / 16.0f, float((lo >> 32) & 0xFFFFu) / 16.0f,
                       double(float(uint32_t((hi >> 4) & 0xFFFFFFu))), uint8_t(hi >> 36), false);
                break;
            case 0x0D: // XYZ3
                vertex(float(lo & 0xFFFFu) / 16.0f, float((lo >> 32) & 0xFFFFu) / 16.0f,
                       double(float(uint32_t(hi))), fog, false);
                break;
            case 0x0E: reg(uint8_t(hi & 0xFFu), lo); break;
            case 0x0F: break;
            default: reg(d, lo); break;
            }
        }

        // A geometry-only tag whose kicks the HUD drops: only its last 4 loops (the GS queue state)
        uint32_t idleLoops(const uint8_t *regs, uint32_t nreg, uint32_t nloop)
        {
            const uint32_t type = uint32_t(prim.type);
            if (type > GS_PRIM_TRISTRIP || nloop <= 4u) return 0;
            uint32_t kicks = 0;
            for (uint32_t i = 0; i < nreg; ++i)
            {
                const uint8_t d = regs[i];
                if (d == 0x4 || d == 0x5 || d == 0xC || d == 0xD) ++kicks;
                else if (d != 0x1 && d != 0x2 && d != 0x3 && d != 0xA && d != 0xF) return 0;
            }
            if (wants(ctx[prim.ctxt ? 1 : 0], path)) return 0;
            static constexpr uint8_t kNeed[5] = {1, 2, 2, 3, 3}, kKeep[5] = {0, 0, 1, 0, 2};
            const int need = kNeed[type], keep = kKeep[type];
            const uint32_t skip = nloop - 4u;
            uint64_t n = uint64_t(skip) * kicks;
            int cnt = count;
            for (; n && cnt != keep; --n) cnt = cnt + 1 >= need ? keep : cnt + 1;
            for (n %= uint64_t(need - keep); n; --n) cnt = cnt + 1 >= need ? keep : cnt + 1;
            count = cnt;
            return skip;
        }

        // One transfer, walked like GS::processGIFPacket (no IMAGE carry-over, as the frontend)
        void transfer(const uint8_t *d, size_t n)
        {
            size_t o = 0;
            while (o + 16 <= n)
            {
                uint64_t lo, hi;
                std::memcpy(&lo, d + o, 8);
                std::memcpy(&hi, d + o + 8, 8);
                o += 16;
                q = 1.0f;
                const uint32_t nloop = uint32_t(lo & 0x7FFFu), flg = uint32_t((lo >> 58) & 3u);
                uint32_t nreg = uint32_t((lo >> 60) & 0xFu);
                if (!nreg) nreg = 16;
                if ((lo >> 46) & 1u) reg(0x00, (lo >> 47) & 0x7FFu);
                uint8_t regs[16];
                for (uint32_t i = 0; i < nreg; ++i) regs[i] = uint8_t((hi >> (i * 4)) & 0xFu);
                if (flg == 0)
                {
                    const size_t bytes = size_t(nloop) * nreg * 16u;
                    const uint32_t loop0 = bytes <= n - o ? idleLoops(regs, nreg, nloop) : 0u;
                    o += size_t(loop0) * nreg * 16u;
                    for (uint32_t l = loop0; l < nloop; ++l)
                        for (uint32_t k = 0; k < nreg; ++k, o += 16)
                        {
                            if (o + 16 > n) return;
                            uint64_t a0, a1;
                            std::memcpy(&a0, d + o, 8);
                            std::memcpy(&a1, d + o + 8, 8);
                            packed(regs[k], a0, a1);
                        }
                }
                else if (flg == 1)
                {
                    for (uint32_t l = 0; l < nloop; ++l)
                        for (uint32_t k = 0; k < nreg; ++k, o += 8)
                        {
                            if (o + 8 > n) return;
                            uint64_t a0;
                            std::memcpy(&a0, d + o, 8);
                            reg(regs[k], a0);
                        }
                    if ((nloop * nreg) & 1u) o += 8;
                }
                else
                    o += std::min(size_t(nloop) * 16u, n - o);
            }
        }
    };
    Asm *g_asm = nullptr;

    // Engine frame end, on the capturing thread: the list becomes the frame take() hands out
    void close(uint64_t frame)
    {
        g_fbw3d = 0;
        g_copyDst.clear();
        g_rttDst.clear();
        std::lock_guard<std::mutex> lk(g_mutex);
        g_last.swap(g_cur); // three lists rotate (g_cur, g_last, g_spare): no fresh pages per frame
        if (g_cur.capacity() < g_spare.capacity()) g_cur.swap(g_spare);
        g_cur.clear();
        g_cur.reserve(g_last.size());
        g_lastFrame = frame;
        g_ready = true;
    }

    void gifFeed(const uint8_t *d, size_t n, int path)
    {
        g_asm->path = path;
        g_asm->transfer(d, n);
    }
}

void install(PS2Runtime &)
{
    const char *gpu = std::getenv("HALOGEN_GPU_DRAW");
    const char *mode = std::getenv("HALOGEN_GPU_2D");
    g_on = gpu && std::atoi(gpu) != 0 && !(mode && std::atoi(mode) == 0);
    if (!g_on) return;
    g_gifMode = !(mode && std::atoi(mode) == 2) && enginetex::enabled();
    if (g_gifMode)
    {
        g_asm = new Asm();
        enginetex::setGifObserver(gifFeed);
        std::fprintf(stderr, "[engine2d] HUD capture on (GIF stream; HALOGEN_GPU_2D=2: GS submit tap)\n");
        return;
    }
    g_gsSubmitTap = tap;
    const char *all = std::getenv("HALOGEN_GPU_2D_ALL"); // debug: every prim in the raw list
    if (!(all && *all == '1')) g_gsSubmitTapWants = tapWants;
    g_gsCopyTap = copyTap;
    std::fprintf(stderr, "[engine2d] HUD capture on (GS submit tap)\n");
}

bool enabled() { return g_on; }

void frameEnd(uint64_t frame, const std::string &dumpDir)
{
    if (!g_on) return;
    if (g_gifMode) enginetex::post(close, frame); // in stream order, after this frame's transfers
    else close(frame);
    if (dumpDir.empty()) return;
    enginetex::sync();
    std::vector<Prim> all;
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        all = g_last;
    }
    for (Prim &p : all) enginetex::resolveTex(p.texId, p.texW, p.texH);
    char name[64];
    std::snprintf(name, sizeof(name), "/hud_%06llu.bin", static_cast<unsigned long long>(frame));
    if (FILE *f = std::fopen((dumpDir + name).c_str(), "wb"))
    {
        const uint32_t hdr[4] = {0x31445548u, static_cast<uint32_t>(frame), static_cast<uint32_t>(all.size()),
                                 static_cast<uint32_t>(sizeof(Prim))};
        std::fwrite(hdr, sizeof(hdr), 1, f);
        std::fwrite(all.data(), sizeof(Prim), all.size(), f);
        std::fclose(f);
    }
}

bool take(Frame &out)
{
    std::vector<Prim> all;
    uint64_t frame = 0;
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        if (!g_ready) return false;
        all.swap(g_last); // one take per closed frame: frameEnd runs before every capture
        g_ready = false;
        frame = g_lastFrame;
    }
    gpuprof::Scope sc(gpuprof::Take2d);
    classify(all, out);
    for (Prim &p : out.prims) enginetex::resolveTex(p.texId, p.texW, p.texH); // after sync()
    for (Prim &p : out.sprites3d) enginetex::resolveTex(p.texId, p.texW, p.texH);
    for (Prim &p : out.scratchPrims) enginetex::resolveTex(p.texId, p.texW, p.texH);
    out.frame = frame;
    all.clear();
    std::lock_guard<std::mutex> lk(g_mutex);
    if (all.capacity() > g_spare.capacity()) g_spare.swap(all);
    return true;
}
}
