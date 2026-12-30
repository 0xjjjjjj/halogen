// HALOGEN_GPU_DRAW effects: the GIF output of the particle programs (0xc0/0xb8) as GpuFrame::fx.
#include "engine_draw.h"

#include "engine_tex.h"
#include "ps2_runtime.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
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
    uint64_t g_fxFrame = 0; // gpuFxTake calls (engine frames), for HALOGEN_FX_HUGE
    uint64_t g_hugeDrawn = 0, g_hugeDropped = 0;
    float hugePx() // HALOGEN_FX_HUGE=px: report fx prims at least this wide or tall (GS pixels)
    {
        static const float px = [] { const char *e = std::getenv("HALOGEN_FX_HUGE"); return e ? float(std::atof(e)) : 0.0f; }();
        return px;
    }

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
        std::memcpy(cur.rgba, snap.rgba, 4); // water: UV + XYZF2 only, colour from the EE's A+D
        cur.q = snap.q;
        alpha = c.alpha;
        test = c.test;
        tex0 = tex0Bits(c.tex0);
        tex1 = c.tex1;
        clamp = c.clamp;
    }
    // Straight into the frame lists (gpuFxTake runs on this thread too); q is reused scratch
    std::lock_guard<std::mutex> lk(g_fxMutex);
    std::vector<GpuFrame::FxVertex> &v = g_fxV;
    std::vector<GpuFrame::FxBatch> &b = g_fxB;
    std::vector<GpuFrame::FxTex> &t = g_fxT;
    GpuFrame::FxVertex q[3]; // kicks since PRIM: list/sprite in order; strip the last 3; fan the first + last 2
    bool qa[3] = {}; // ADC of each queued vertex (HALOGEN_FX_HUGE report)
    size_t qn = 0;
    const float hugeMin = hugePx();
    auto huge = [&](const GpuFrame::FxVertex *p, size_t n, const char *what, bool dropped) {
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (size_t i = 0; i < n; ++i)
            x0 = std::min(x0, p[i].x), y0 = std::min(y0, p[i].y), x1 = std::max(x1, p[i].x), y1 = std::max(y1, p[i].y);
        if (x1 - x0 < hugeMin && y1 - y0 < hugeMin) return;
        if ((dropped ? ++g_hugeDropped : ++g_hugeDrawn) > (dropped ? 20u : 400u)) return;
        std::fprintf(stderr, "[fxhuge] ef=%llu kind=%u %s prim=0x%llx adc=%d%d%d bb=%.0fx%.0f", (unsigned long long)g_fxFrame,
                     kind, what, (unsigned long long)prim, qa[0], qa[1], qa[2], x1 - x0, y1 - y0);
        for (size_t i = 0; i < n && i < 3; ++i)
            std::fprintf(stderr, " (%.1f,%.1f z%.0f q%g rgba%02x%02x%02x%02x uv%.2f,%.2f)", p[i].x, p[i].y, p[i].z, p[i].q,
                         p[i].rgba[0], p[i].rgba[1], p[i].rgba[2], p[i].rgba[3], p[i].u, p[i].v);
        std::fprintf(stderr, "\n");
    };
    const size_t base = v.size(), b0 = b.size();
    if (const size_t need = base + bytes / 16u * 3u; need > v.capacity()) // <= 3 vertices per GIF qword
        v.reserve(std::max(need, v.capacity() * 2u));
    auto put = [&v](const GpuFrame::FxVertex *p, size_t n) { for (size_t i = 0; i < n; ++i) v.push_back(p[i]); };
    size_t pos = 0, start = base;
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
        const uint32_t type = prim & 7u;
        if (type == 3u)
        {
            qa[qn] = adc;
            q[qn++] = cur;
            if (qn == 3u && hugeMin > 0.0f) huge(q, 3, adc ? "list-adc-dropped" : "list", adc);
            if (qn == 3u && !adc) put(q, 3);
            if (qn == 3u) qn = 0;
        }
        else if (type == 4u || type == 5u)
        {
            if (type == 5u && qn == 0u) q[0] = cur, qa[0] = adc;
            else
            {
                if (type == 4u) q[0] = q[1], qa[0] = qa[1];
                q[1] = q[2], qa[1] = qa[2];
                q[2] = cur, qa[2] = adc;
            }
            if (++qn >= 3u && !adc)
            {
                if (hugeMin > 0.0f) huge(q, 3, type == 4u ? "strip" : "fan", false);
                put(q, 3);
            }
        }
        else if (type == 6u)
        {
            qa[qn] = adc;
            q[qn++] = cur;
            if (qn == 2u && adc)
            { // XYZ3: no drawing kick (the VU culls sprites so: their corners wrap across the screen)
                if (hugeMin > 0.0f) huge(q, 2, "sprite-adc-dropped", true);
                qn = 0;
            }
            if (qn == 2u)
            { // sprite: corners from the two kicks, colour and depth of the second
                GpuFrame::FxVertex a = q[1], c = q[1], d = q[1], e = q[1];
                a.x = q[0].x; a.y = q[0].y; a.u = q[0].u; a.v = q[0].v;
                c.x = q[0].x; c.u = q[0].u;
                d.y = q[0].y; d.v = q[0].v;
                const GpuFrame::FxVertex t[6] = {a, d, c, d, e, c};
                if (hugeMin > 0.0f) huge(q, 2, "sprite", false);
                put(t, 6);
                qn = 0;
            }
        }
        else qn = 0;
    };
    auto setPrim = [&](uint64_t p) { flush(); prim = p; qn = 0; };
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
        if (flg == 0u && nreg == 2u && (hi & 0xFFu) == 0x43u)
        { // UV then XYZF2 per vertex (the water strips): the loop below without the register dispatch
            const uint8_t *g = gif + pos;
            for (uint32_t i = 0; i < nloop; ++i, g += 32)
            {
                uint32_t w[8];
                std::memcpy(w, g, 32);
                cur.u = (w[0] & 0x3FFFu) / 16.0f;
                cur.v = (w[1] & 0x3FFFu) / 16.0f;
                cur.x = (w[4] & 0xFFFFu) / 16.0f - 2048.0f;
                cur.y = (w[5] & 0xFFFFu) / 16.0f - 2048.0f;
                cur.z = static_cast<float>((w[6] >> 4) & 0xFFFFFFu);
                kick(((w[7] >> 15) & 1u) != 0u);
            }
            pos += qw * 16u;
            continue;
        }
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
    if (listed < 3 && v.size() > base)
    {
        ++listed;
        std::fprintf(stderr, "[enginedraw] fx kind %u: %zu bytes, %zu batches, %zu verts, prim 0x%llx alpha 0x%llx "
                     "test 0x%llx q %g z %g\n", kind, bytes, b.size() - b0, v.size() - base,
                     static_cast<unsigned long long>(prim), static_cast<unsigned long long>(alpha),
                     static_cast<unsigned long long>(test), v[base].q, v[base].z);
    }
    ++g_fxKicks;
    g_fxTris += (v.size() - base) / 3u;
}

void gpuFxTake(GpuFrame *f)
{
    std::lock_guard<std::mutex> lk(g_fxMutex);
    if (++g_fxFrame % 600u == 0u && hugePx() > 0.0f)
        std::fprintf(stderr, "[fxhuge] ef=%llu totals: drawn %llu, ADC-dropped %llu\n", (unsigned long long)g_fxFrame,
                     (unsigned long long)g_hugeDrawn, (unsigned long long)g_hugeDropped);
    const size_t nv = g_fxV.size(), nb = g_fxB.size(); // the next frame's lists start at this size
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
    g_fxV.reserve(nv);
    g_fxB.reserve(nb);
    g_fxT.reserve(nb);
    g_memoTex0 = ~0ull; // tickets do not outlive the engine frame
}
}
