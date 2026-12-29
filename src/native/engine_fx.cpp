// HALOGEN_GPU_DRAW effects: the GIF output of the particle programs (0xc0/0xb8) as GpuFrame::fx.
#include "engine_draw.h"

#include "engine_tex.h"
#include "ps2_runtime.h"

#include <cstdio>
#include <cstring>
#include <mutex>

namespace enginedraw
{
namespace
{
    std::mutex g_fxMutex;
    std::vector<GpuFrame::FxVertex> g_fxV; // since the last engine frame end
    std::vector<GpuFrame::FxBatch> g_fxB;
    std::vector<GpuFrame::FxTex> g_fxT;
    uint64_t g_memoTex0 = ~0ull; // last TEX0 decoded this engine frame (EE thread) and its ticket
    GpuFrame::FxTex g_memo{};
    uint64_t g_fxKicks = 0, g_fxTris = 0;

    uint64_t tex0Bits(const GSTex0Reg &t)
    {
        return uint64_t(t.tbp0 & 0x3FFFu) | uint64_t(t.tbw & 0x3Fu) << 14 | uint64_t(t.psm & 0x3Fu) << 20 |
               uint64_t(t.tw & 0xFu) << 26 | uint64_t(t.th & 0xFu) << 30 | uint64_t(t.tcc & 1u) << 34 |
               uint64_t(t.tfx & 3u) << 35 | uint64_t(t.cbp & 0x3FFFu) << 37 | uint64_t(t.cpsm & 0xFu) << 51 |
               uint64_t(t.csm & 1u) << 55 | uint64_t(t.csa & 0x1Fu) << 56;
    }
}

void gpuFx(uint32_t kind, const uint8_t *gif, size_t bytes)
{
    uint64_t alpha = 0, test = 0, prim = 0, tex0 = 0, tex1 = 0, clamp = 0;
    GpuFrame::FxVertex cur{};
    cur.q = 1.0f;
    if (const PS2Runtime *rt = gpuRuntime())
    { // ALPHA_1 / TEST_1 / TEX0_1 / RGBAQ as the EE's DIRECT left them before this kick
        const GSDebugSnapshot snap = rt->gs().getDebugSnapshot();
        const GSContext &c = snap.ctx[0];
        alpha = c.alpha;
        test = c.test;
        tex0 = tex0Bits(c.tex0);
        tex1 = c.tex1;
        clamp = c.clamp;
        std::memcpy(cur.rgba, snap.rgba, 4); // water: UV + XYZF2 only, colour from the EE's A+D
        cur.q = snap.q;
    }
    std::vector<GpuFrame::FxVertex> v, q;
    std::vector<GpuFrame::FxBatch> b;
    std::vector<GpuFrame::FxTex> t;
    size_t pos = 0, start = 0;
    uint64_t &lastTex0 = g_memoTex0;
    GpuFrame::FxTex &lastTex = g_memo;
    auto flush = [&]() {
        if (v.size() > start)
        {
            b.push_back({static_cast<uint32_t>(start), static_cast<uint32_t>(v.size() - start), kind,
                         static_cast<uint32_t>(prim), alpha, test});
            GpuFrame::FxTex ft{};
            if (((prim >> 4) & 1u) && enginetex::enabled())
            { // one decode (a worker ticket) per TEX0 in this kick
                if (tex0 != lastTex0)
                {
                    lastTex0 = tex0;
                    lastTex = {};
                    lastTex.texId = enginetex::decodeTex0(tex0, lastTex.w, lastTex.h);
                }
                ft = lastTex;
                ft.tex0 = tex0;
                ft.tex1 = tex1;
                ft.clamp = clamp;
            }
            t.push_back(ft);
        }
        start = v.size();
    };
    auto kick = [&](bool adc) {
        q.push_back(cur);
        const uint32_t type = prim & 7u;
        if (type == 3u && q.size() == 3u) { v.insert(v.end(), q.begin(), q.end()); q.clear(); }
        else if ((type == 4u || type == 5u) && q.size() >= 3u)
        {
            const size_t n = q.size();
            if (!adc) { v.push_back(type == 5u ? q[0] : q[n - 3]); v.push_back(q[n - 2]); v.push_back(q[n - 1]); }
        }
        else if (type == 6u && q.size() == 2u)
        { // sprite: corners from the two kicks, colour and depth of the second
            GpuFrame::FxVertex a = q[1], c = q[1], d = q[1], e = q[1];
            a.x = q[0].x; a.y = q[0].y; a.u = q[0].u; a.v = q[0].v;
            c.x = q[0].x; c.u = q[0].u;
            d.y = q[0].y; d.v = q[0].v;
            const GpuFrame::FxVertex t[6] = {a, d, c, d, e, c};
            v.insert(v.end(), t, t + 6);
            q.clear();
        }
        else if (type < 3u || type > 6u) q.clear();
    };
    auto setPrim = [&](uint64_t p) { flush(); prim = p; q.clear(); };
    while (pos + 16u <= bytes)
    {
        uint64_t lo, hi;
        std::memcpy(&lo, gif + pos, 8);
        std::memcpy(&hi, gif + pos + 8, 8);
        const uint32_t nloop = lo & 0x7FFFu, flg = (lo >> 58) & 3u;
        const uint32_t nreg = ((lo >> 60) & 0xFu) ? static_cast<uint32_t>((lo >> 60) & 0xFu) : 16u;
        const size_t qw = flg == 0u ? size_t(nloop) * nreg : flg == 1u ? (size_t(nloop) * nreg + 1u) / 2u : nloop;
        pos += 16u;
        if (pos + qw * 16u > bytes) break;
        if ((lo >> 46) & 1u) setPrim((lo >> 47) & 0x7FFu);
        if (flg == 0u)
            for (uint32_t i = 0; i < nloop; ++i)
                for (uint32_t r = 0; r < nreg; ++r)
                {
                    uint32_t w[4];
                    std::memcpy(w, gif + pos + (size_t(i) * nreg + r) * 16u, 16);
                    const uint32_t reg = (hi >> (4 * r)) & 0xFu;
                    float f;
                    if (reg == 0u) setPrim(w[0] & 0x7FFu);
                    else if (reg == 1u) { for (int c = 0; c < 4; ++c) cur.rgba[c] = static_cast<uint8_t>(w[c]); }
                    else if (reg == 2u)
                    {
                        std::memcpy(&cur.u, &w[0], 4);
                        std::memcpy(&cur.v, &w[1], 4);
                        std::memcpy(&f, &w[2], 4);
                        cur.q = f;
                    }
                    else if (reg == 3u) { cur.u = (w[0] & 0x3FFFu) / 16.0f; cur.v = (w[1] & 0x3FFFu) / 16.0f; }
                    else if (reg == 4u || reg == 5u)
                    {
                        cur.x = (w[0] & 0xFFFFu) / 16.0f - 2048.0f;
                        cur.y = (w[1] & 0xFFFFu) / 16.0f - 2048.0f;
                        cur.z = static_cast<float>(reg == 4u ? (w[2] >> 4) & 0xFFFFFFu : w[2]);
                        kick(((w[3] >> 15) & 1u) != 0u);
                    }
                    else if (reg == 0xEu)
                    {
                        uint64_t val;
                        std::memcpy(&val, w, 8);
                        const uint32_t addr = w[2] & 0xFFu;
                        if (addr == 0x00u) setPrim(val & 0x7FFu);
                        else if (addr == 0x42u) { flush(); alpha = val; }
                        else if (addr == 0x47u) { flush(); test = val; }
                        else if (addr == 0x06u) { flush(); tex0 = val; }
                        else if (addr == 0x14u) { flush(); tex1 = val; }
                        else if (addr == 0x08u) { flush(); clamp = val; }
                    }
                }
        pos += qw * 16u;
    }
    flush();
    static int listed = 0;
    if (listed < 3 && !v.empty())
    {
        ++listed;
        std::fprintf(stderr, "[enginedraw] fx kind %u: %zu bytes, %zu batches, %zu verts, prim 0x%llx alpha 0x%llx "
                     "test 0x%llx q %g z %g\n", kind, bytes, b.size(), v.size(), static_cast<unsigned long long>(prim),
                     static_cast<unsigned long long>(alpha), static_cast<unsigned long long>(test), v[0].q, v[0].z);
    }
    std::lock_guard<std::mutex> lk(g_fxMutex);
    ++g_fxKicks;
    g_fxTris += v.size() / 3u;
    const uint32_t base = static_cast<uint32_t>(g_fxV.size());
    for (GpuFrame::FxBatch &x : b) x.first += base;
    g_fxV.insert(g_fxV.end(), v.begin(), v.end());
    g_fxB.insert(g_fxB.end(), b.begin(), b.end());
    g_fxT.insert(g_fxT.end(), t.begin(), t.end());
}

void gpuFxTake(GpuFrame *f)
{
    std::lock_guard<std::mutex> lk(g_fxMutex);
    if (f)
    {
        f->fx.swap(g_fxV);
        f->fxBatches.swap(g_fxB);
        f->fxTex.swap(g_fxT);
        for (GpuFrame::FxTex &x : f->fxTex) enginetex::resolveTex(x.texId, x.w, x.h); // after sync()
    }
    g_fxV.clear();
    g_fxB.clear();
    g_fxT.clear();
    g_memoTex0 = ~0ull; // tickets do not outlive the engine frame
}
}
