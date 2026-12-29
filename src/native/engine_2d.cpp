// HALOGEN_GPU_DRAW 2D layer: HUD primitives taken from the GS submit tap (docs/native-render.md 5).
#include "engine_2d.h"

#include "engine_tex.h"
#include "gpu_prof.h"
#include "runtime/gs/gs_frontend.h"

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
    std::mutex g_mutex;
    std::vector<Prim> g_cur;   // since the last engine frame end (EE thread only)
    std::vector<Prim> g_last;  // the last closed frame (raw)
    uint64_t g_lastFrame = 0;
    bool g_ready = false;
    std::atomic<uint32_t> g_fbw3d{0}; // widest z-tested target seen this frame
    std::vector<uint32_t> g_copyDst;  // TRXDIR=2 destinations this frame (EE thread, like the tap)
    bool copyDst(uint32_t tbp0)
    {
        for (uint32_t d : g_copyDst)
            if (d == tbp0) return true;
        return false;
    }
    constexpr size_t kMaxPrims = 1u << 17;

    void tap(const GSPrimitiveBatch &b)
    {
        gpuprof::Scope sc(gpuprof::Tap2d);
        const GSContext &c = b.state.context;
        const bool zte = (c.test >> 16) & 1u, always = ((c.test >> 17) & 3u) == 1u;
        static const bool all = [] { const char *v = std::getenv("HALOGEN_GPU_2D_ALL"); return v && *v == '1'; }();
        const bool grab = zte && !always && b.state.prim.tme && copyDst(c.tex0.tbp0); // samples a copy
        const bool direct = zte && !always && g_gsGifPath == 2; // EE-built 3D (face sprites); VU is PATH1
        if (zte && !always && !all && !grab && !direct)
        { // 3D: keep only the first z-tested prim per target width (classify's start marker)
            uint32_t seen = g_fbw3d.load(std::memory_order_relaxed);
            do
                if (c.frame.fbw <= seen) return;
            while (!g_fbw3d.compare_exchange_weak(seen, c.frame.fbw, std::memory_order_relaxed));
        }
        Prim p;
        p.type = static_cast<uint8_t>(b.state.prim.type);
        p.tme = b.state.prim.tme;
        p.abe = b.state.prim.abe;
        p.fst = b.state.prim.fst;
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
        p.ofx = c.xyoffset.ofx / 16.0f;
        p.ofy = c.xyoffset.ofy / 16.0f;
        p.scissor[0] = c.scissor.x0;
        p.scissor[1] = c.scissor.x1;
        p.scissor[2] = c.scissor.y0;
        p.scissor[3] = c.scissor.y1;
        p.nv = b.vertexCount > 3 ? 3u : b.vertexCount;
        for (uint32_t i = 0; i < p.nv; ++i)
        {
            const GSVertex &s = b.vertices[i];
            p.v[i] = {s.x, s.y, s.s, s.t, s.q, s.u, s.v, {s.r, s.g, s.b, s.a}};
            if ((grab || direct) && p.fst) p.v[i].q = static_cast<float>(s.z); // Q is unused with FST
        }
        if (p.tme && enginetex::enabled())
        {
            const GSTex0Reg &t = c.tex0;
            const uint64_t tex0 = uint64_t(t.tbp0 & 0x3FFFu) | uint64_t(t.tbw & 0x3Fu) << 14 |
                                  uint64_t(t.psm & 0x3Fu) << 20 | uint64_t(t.tw & 0xFu) << 26 |
                                  uint64_t(t.th & 0xFu) << 30 | uint64_t(t.tcc & 1u) << 34 |
                                  uint64_t(t.tfx & 3u) << 35 | uint64_t(t.cbp & 0x3FFFu) << 37 |
                                  uint64_t(t.cpsm & 0xFu) << 51 | uint64_t(t.csm & 1u) << 55 |
                                  uint64_t(t.csa & 0x1Fu) << 56;
            p.texId = enginetex::decodeTex0(tex0, p.texW, p.texH);
        }
        if (g_cur.size() >= kMaxPrims) return; // no lock: tap and frameEnd both run on the EE thread
        p.seq = static_cast<uint32_t>(g_cur.size());
        g_cur.push_back(p);
    }
}

namespace
{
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

    // The tap's 3D early-out without building a batch (vendor gs_frontend.cpp, CPU raster off)
    bool wants(const GSContext &c)
    {
        const bool zte = (c.test >> 16) & 1u, always = ((c.test >> 17) & 3u) == 1u;
        return !(zte && !always) || c.frame.fbw > g_fbw3d.load(std::memory_order_relaxed) || copyDst(c.tex0.tbp0) ||
               g_gsGifPath == 2;
    }
}

void install(PS2Runtime &)
{
    const char *gpu = std::getenv("HALOGEN_GPU_DRAW");
    const char *off = std::getenv("HALOGEN_GPU_2D");
    g_on = gpu && std::atoi(gpu) != 0 && !(off && std::atoi(off) == 0);
    if (!g_on) return;
    g_gsSubmitTap = tap;
    const char *all = std::getenv("HALOGEN_GPU_2D_ALL"); // debug: every prim in the raw list
    if (!(all && *all == '1')) g_gsSubmitTapWants = wants;
    g_gsCopyTap = copyTap;
    std::fprintf(stderr, "[engine2d] HUD capture on (GS submit tap)\n");
}

bool enabled() { return g_on; }

void frameEnd(uint64_t frame, const std::string &dumpDir)
{
    if (!g_on) return;
    std::vector<Prim> all;
    all.swap(g_cur);
    g_cur.reserve(all.size());
    g_fbw3d = 0;
    g_copyDst.clear();
    if (!dumpDir.empty())
    {
        enginetex::sync();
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
    std::lock_guard<std::mutex> lk(g_mutex);
    g_last.swap(all);
    g_lastFrame = frame;
    g_ready = true;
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
    out.frame = frame;
    return true;
}
}
