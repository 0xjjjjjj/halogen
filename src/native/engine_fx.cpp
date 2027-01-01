// HALOGEN_GPU_DRAW effects: the GIF output of the particle programs (0xc0/0xb8) as GpuFrame::fx.
#include "engine_draw.h"

#include "engine_tex.h"
#include "gpu_prof.h"
#include "ps2_runtime.h"

#include <algorithm>
#include <atomic>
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
    std::vector<GpuFrame::FxVertex> g_fxS; // strip vertices (kind | kFxStrip batches)
    std::vector<uint8_t> g_fxSA;           // their ADC bits
    uint64_t g_memoTex0 = ~0ull; // last TEX0 decoded this engine frame (EE thread) and its ticket
    GpuFrame::FxTex g_memo{};
    uint64_t g_fxKicks = 0, g_fxTris = 0;
    uint64_t g_fxFrame = 0; // gpuFxTake calls (engine frames), for HALOGEN_FX_HUGE
    uint64_t g_hugeDrawn = 0, g_hugeDropped = 0;
    uint64_t g_fxTrimmed = 0, g_fxTrimIn = 0; // bytes gpuFxTrim dropped from PATH1, bytes it saw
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

namespace
{
void gpuFxImpl(uint32_t kind, const uint8_t *gif, size_t bytes, bool fast)
{
    uint64_t alpha = 0, test = 0, prim = 0, tex0 = 0, tex1 = 0, clamp = 0;
    GpuFrame::FxVertex cur{};
    cur.q = 1.0f;
    if (const PS2Runtime *rt = gpuRuntime())
    { // ALPHA_1 / TEST_1 / TEX0_1 / RGBAQ as the EE's DIRECT left them before this kick
        GSContext c; // the full snapshot took two locks and a backend call per kick
        GSPrimReg pr;
        rt->gs().getContextRgbaq(0, c, pr, cur.rgba, cur.q); // water: UV + XYZF2 only, colour from the EE's A+D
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
    auto batch = [&](size_t first, size_t count, uint32_t k) {
        {
            b.push_back({static_cast<uint32_t>(first), static_cast<uint32_t>(count), k,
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
    };
    auto flush = [&]() {
        if (v.size() > start) batch(start, v.size() - start, kind);
        start = v.size();
    };
    static const bool strips = [] { const char *e = std::getenv("HALOGEN_FX_STRIPS"); return !e || std::atoi(e); }();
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
    size_t spriteTris = 0; // corners stored for the host (2 triangles per 2)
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
        const bool pre = (lo >> 46) & 1u;
        if (pre) setPrim((lo >> 47) & 0x7FFu);
        if (strips && pre && (prim & 7u) == 4u && flg == 0u && nreg == 2u && (hi & 0xFFu) == 0x43u && nloop >= 3u &&
            hugeMin <= 0.0f)
        { // a whole strip (the water): kept as strip vertices, gpuTake makes the triangles on the host
            const uint8_t *g = gif + pos;
            const size_t s0 = g_fxS.size();
            g_fxS.resize(s0 + nloop);
            g_fxSA.resize(s0 + nloop);
            GpuFrame::FxVertex *sv = g_fxS.data() + s0;
            uint8_t *sa = g_fxSA.data() + s0;
            bool any = false;
            for (uint32_t i = 0; i < nloop; ++i, g += 32)
            {
                uint32_t w[8];
                std::memcpy(w, g, 32);
                cur.u = (w[0] & 0x3FFFu) / 16.0f;
                cur.v = (w[1] & 0x3FFFu) / 16.0f;
                cur.x = (w[4] & 0xFFFFu) / 16.0f - 2048.0f;
                cur.y = (w[5] & 0xFFFFu) / 16.0f - 2048.0f;
                cur.z = static_cast<float>((w[6] >> 4) & 0xFFFFFFu);
                sv[i] = cur;
                sa[i] = uint8_t((w[7] >> 15) & 1u);
                any |= i >= 2u && !sa[i];
            }
            q[1] = sv[nloop - 2u], qa[1] = sa[nloop - 2u]; // a tag without PRIM continues the strip
            q[2] = sv[nloop - 1u], qa[2] = sa[nloop - 1u];
            qn = nloop;
            if (any) batch(s0, nloop, kind | GpuFrame::kFxStrip);
            else g_fxS.resize(s0), g_fxSA.resize(s0); // no triangle: no batch (as the list path)
            pos += qw * 16u;
            continue;
        }
        bool spriteTag = fast && strips && flg == 0u && (prim & 7u) == 6u && hugeMin <= 0.0f;
        for (uint32_t r = 0; r < nreg && spriteTag; ++r)
        { // registers the loop below reads without a state change (XYZ3 kicks nothing there either)
            const uint32_t reg = (hi >> (4 * r)) & 0xFu;
            spriteTag = (reg >= 1u && reg <= 5u) || reg == 0xAu || reg == 0xFu;
        }
        if (spriteTag)
        { // particles: the two corners of each drawn sprite; gpuFxExpand makes the triangles on the host
            flush();
            const size_t s0 = g_fxS.size();
            static std::vector<GpuFrame::FxVertex> corners; // never shrinks: no zero fill per kick
            if (corners.size() < size_t(nloop) * nreg) corners.resize(size_t(nloop) * nreg); // <= 1 per qword
            GpuFrame::FxVertex *sv = corners.data();
            size_t ns = 0;
            const uint8_t *g = gif + pos;
            for (uint32_t i = 0; i < nloop; ++i)
                for (uint32_t r = 0; r < nreg; ++r, g += 16)
                {
                    uint32_t w[4];
                    std::memcpy(w, g, 16);
                    const uint32_t reg = (hi >> (4 * r)) & 0xFu;
                    if (reg == 1u) { for (int c = 0; c < 4; ++c) cur.rgba[c] = static_cast<uint8_t>(w[c]); }
                    else if (reg == 2u)
                    {
                        std::memcpy(&cur.u, &w[0], 4);
                        std::memcpy(&cur.v, &w[1], 4);
                        std::memcpy(&cur.q, &w[2], 4);
                    }
                    else if (reg == 3u) { cur.u = (w[0] & 0x3FFFu) / 16.0f; cur.v = (w[1] & 0x3FFFu) / 16.0f; }
                    else if (reg == 4u || reg == 5u)
                    { // kick() for a sprite: the second corner without ADC draws it
                        cur.x = (w[0] & 0xFFFFu) / 16.0f - 2048.0f;
                        cur.y = (w[1] & 0xFFFFu) / 16.0f - 2048.0f;
                        cur.z = static_cast<float>(reg == 4u ? (w[2] >> 4) & 0xFFFFFFu : w[2]);
                        if (qn == 0u) { q[0] = cur; qn = 1u; }
                        else
                        {
                            if (!((w[3] >> 15) & 1u)) sv[ns] = q[0], sv[ns + 1] = cur, ns += 2;
                            qn = 0u;
                        }
                    }
                }
            g_fxS.insert(g_fxS.end(), corners.begin(), corners.begin() + static_cast<std::ptrdiff_t>(ns));
            g_fxSA.resize(s0 + ns);
            if (ns) batch(s0, ns, kind | GpuFrame::kFxSprite);
            spriteTris += ns;
            pos += qw * 16u;
            continue;
        }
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
    g_fxTris += (v.size() - base) / 3u + spriteTris;
}

// Checks: the fx vertices of batches [b0, end), each with its batch's prim/alpha/test/TEX0
struct FxOut { GpuFrame::FxVertex v; uint32_t prim; uint64_t alpha, test, tex0; };
void fxOut(size_t b0, std::vector<FxOut> &out)
{
    for (size_t i = b0; i < g_fxB.size(); ++i)
    {
        const GpuFrame::FxBatch &b = g_fxB[i];
        auto add = [&](const GpuFrame::FxVertex &x) { out.push_back({x, b.prim, b.alpha, b.test, g_fxT[i].tex0}); };
        if (!(b.kind & (GpuFrame::kFxSprite | GpuFrame::kFxStrip)))
            for (uint32_t k = 0; k < b.count; ++k) add(g_fxV[b.first + k]);
        else if (b.kind & GpuFrame::kFxSprite)
            for (uint32_t k = 0; k + 1u < b.count; k += 2u)
            {
                const GpuFrame::FxVertex &p = g_fxS[b.first + k], &e = g_fxS[b.first + k + 1u];
                GpuFrame::FxVertex a = e, c = e, d = e;
                a.x = p.x; a.y = p.y; a.u = p.u; a.v = p.v;
                c.x = p.x; c.u = p.u;
                d.y = p.y; d.v = p.v;
                const GpuFrame::FxVertex *six[6] = {&a, &d, &c, &d, &e, &c};
                for (const GpuFrame::FxVertex *x : six) add(*x);
            }
        else
            for (uint32_t k = 0; k < b.count; ++k) add(g_fxS[b.first + k]); // strips: same in both paths
    }
}
}

// HALOGEN_FX_SPRITES=0: sprites through the generic loop; =2: both ways per kick, compared
std::atomic<bool> g_fxLive{true};
void setFxLive(bool live) { g_fxLive.store(live, std::memory_order_relaxed); }
bool fxLive() { return g_fxLive.load(std::memory_order_relaxed); }

void gpuFx(uint32_t kind, const uint8_t *gif, size_t bytes)
{
    if (!fxLive()) return; // no capture this engine frame (F9 original, window without takes)
    static const int mode = [] { const char *e = std::getenv("HALOGEN_FX_SPRITES"); return e ? std::atoi(e) : 1; }();
    if (mode != 2) return gpuFxImpl(kind, gif, bytes, mode != 0);
    static uint64_t kicks = 0, bad = 0;
    size_t nv, nb, ns;
    {
        std::lock_guard<std::mutex> lk(g_fxMutex);
        nv = g_fxV.size(), nb = g_fxB.size(), ns = g_fxS.size();
    }
    gpuFxImpl(kind, gif, bytes, false);
    std::vector<FxOut> ref, got;
    std::unique_lock<std::mutex> lk(g_fxMutex);
    fxOut(nb, ref);
    g_fxV.resize(nv), g_fxB.resize(nb), g_fxT.resize(nb), g_fxS.resize(ns), g_fxSA.resize(ns);
    --g_fxKicks;
    lk.unlock();
    gpuFxImpl(kind, gif, bytes, true);
    lk.lock();
    fxOut(nb, got);
    bool same = ref.size() == got.size();
    for (size_t i = 0; same && i < ref.size(); ++i)
        same = std::memcmp(&ref[i].v, &got[i].v, sizeof(ref[i].v)) == 0 && ref[i].prim == got[i].prim &&
               ref[i].alpha == got[i].alpha && ref[i].test == got[i].test && ref[i].tex0 == got[i].tex0;
    bad += !same;
    if (++kicks % 65536u == 0u || (!same && bad <= 8u))
        std::fprintf(stderr, "[fxsprite] check kicks=%llu differ=%llu (verts %zu/%zu)\n", (unsigned long long)kicks,
                     (unsigned long long)bad, ref.size(), got.size());
}

// Geometry-only PACKED tags keep their last 4 loops (the GS state); no-Z-test (HUD) tags stay whole
void gpuFxTrim(std::vector<uint8_t> &gif)
{
    const PS2Runtime *rt = gpuRuntime();
    if (!rt || gif.size() < 32u) return;
    GSContext ctx[2];
    GSPrimReg pr;
    uint8_t rgba[4];
    float q;
    rt->gs().getContextRgbaq(1, ctx[1], pr, rgba, q);
    rt->gs().getContextRgbaq(0, ctx[0], pr, rgba, q);
    uint64_t test[2] = {ctx[0].test, ctx[1].test};
    uint32_t type = uint32_t(pr.type), ctxt = pr.ctxt ? 1u : 0u;
    bool known = true; // PRIM and TEST as the GS will see them at this tag
    static constexpr uint8_t kPer[8] = {1, 2, 1, 3, 1, 0, 2, 0}; // skip unit in vertices; 0: never (fan)
    uint8_t *d = gif.data();
    const size_t n = gif.size();
    size_t in = 0, out = 0;
    uint64_t dropped = 0;
    while (in + 16u <= n)
    {
        uint64_t lo, hi;
        std::memcpy(&lo, d + in, 8);
        std::memcpy(&hi, d + in + 8, 8);
        const uint32_t nloop = lo & 0x7FFFu, flg = (lo >> 58) & 3u;
        const uint32_t nreg = ((lo >> 60) & 0xFu) ? uint32_t((lo >> 60) & 0xFu) : 16u;
        const size_t qw = flg == 0u ? size_t(nloop) * nreg : flg == 1u ? (size_t(nloop) * nreg + 1u) / 2u : nloop;
        if (in + 16u + qw * 16u > n) break; // short: the rest goes as it is
        if ((lo >> 46) & 1u) type = uint32_t((lo >> 47) & 7u), ctxt = uint32_t((lo >> 56) & 1u);
        uint32_t kicks = 0;
        bool geom = flg == 0u;
        for (uint32_t r = 0; r < nreg; ++r)
        {
            const uint32_t desc = uint32_t((hi >> (4 * r)) & 0xFu);
            if (desc == 0x4u || desc == 0x5u || desc == 0xCu || desc == 0xDu) ++kicks;
            else if (desc != 0x1u && desc != 0x2u && desc != 0x3u && desc != 0xAu && desc != 0xFu) geom = false;
            if (desc == 0x0u) known = false; // PRIM by descriptor
        }
        uint32_t skip = 0;
        const bool zte = (test[ctxt] >> 16) & 1u, always = ((test[ctxt] >> 17) & 3u) == 1u;
        if (known && geom && kicks && nloop > 4u && zte && !always && kPer[type])
        {
            skip = nloop - 4u;
            while ((uint64_t(skip) * kicks) % kPer[type]) --skip;
        }
        if (!geom && flg == 0u)
            for (size_t i = 0; i < qw; ++i)
            { // A+D writes this transfer makes to PRIM / TEST / PRMODE
                if (((hi >> (4 * (i % nreg))) & 0xFu) != 0xEu) continue;
                uint64_t v;
                std::memcpy(&v, d + in + 16u + i * 16u, 8);
                const uint8_t a = d[in + 16u + i * 16u + 8u];
                if (a == 0x00u) type = uint32_t(v & 7u), ctxt = uint32_t((v >> 9) & 1u);
                else if (a == 0x47u || a == 0x48u) test[a - 0x47u] = v;
                else if (a == 0x1Au || a == 0x1Bu) known = false;
            }
        else if (!geom && flg == 1u)
            known = false; // REGLIST
        lo = (lo & ~uint64_t(0x7FFFu)) | uint64_t(nloop - skip);
        std::memcpy(d + out, &lo, 8);
        std::memmove(d + out + 8, d + in + 8, 8);
        const size_t cut = size_t(skip) * nreg * 16u, keep = qw * 16u - cut;
        std::memmove(d + out + 16, d + in + 16 + cut, keep);
        in += 16u + qw * 16u;
        out += 16u + keep;
        dropped += cut;
    }
    if (dropped && in < n) std::memmove(d + out, d + in, n - in), out += n - in;
    if (dropped) gif.resize(out);
    std::lock_guard<std::mutex> lk(g_fxMutex); // the VU1 worker may run this
    g_fxTrimIn += n;
    g_fxTrimmed += dropped;
}

void gpuFxTake(GpuFrame *f)
{
    std::lock_guard<std::mutex> lk(g_fxMutex);
    if (++g_fxFrame % 600u == 0u && hugePx() > 0.0f)
        std::fprintf(stderr, "[fxhuge] ef=%llu totals: drawn %llu, ADC-dropped %llu\n", (unsigned long long)g_fxFrame,
                     (unsigned long long)g_hugeDrawn, (unsigned long long)g_hugeDropped);
    static const bool fpl = std::getenv("HALOGEN_FPLOG") != nullptr;
    if (fpl && g_fxFrame % 600u == 0u && g_fxKicks)
    { // FPLOG: particle kicks and what the idle trim kept off PATH1, per 600 engine frames
        std::fprintf(stderr, "[enginedraw] fx 600 frames: kicks %llu tris %llu trim %.1f of %.1f MB\n",
                     (unsigned long long)g_fxKicks, (unsigned long long)g_fxTris, g_fxTrimmed / 1e6, g_fxTrimIn / 1e6);
        g_fxKicks = g_fxTris = g_fxTrimmed = g_fxTrimIn = 0;
    }
    const size_t nv = g_fxV.size(), nb = g_fxB.size(); // the next frame's lists start at this size
    if (f)
    {
        f->fx.swap(g_fxV);
        f->fxBatches.swap(g_fxB);
        f->fxTex.swap(g_fxT);
        f->fxStrip.swap(g_fxS);
        f->fxStripAdc.swap(g_fxSA);
        static const bool check = [] { const char *e = std::getenv("HALOGEN_FX_STRIPS"); return e && std::atoi(e) == 2; }();
        if (check && gpuprof::level() >= 2)
        { // halogen-render has no gpuTake: expand a copy
            GpuFrame c;
            c.fx = f->fx, c.fxBatches = f->fxBatches, c.fxStrip = f->fxStrip, c.fxStripAdc = f->fxStripAdc;
            gpuFxExpand(c);
        }
    }
    g_fxV.clear();
    g_fxB.clear();
    g_fxT.clear();
    g_fxS.clear();
    g_fxSA.clear();
    g_fxV.reserve(nv);
    g_fxB.reserve(nb);
    g_fxT.reserve(nb);
    g_memoTex0 = ~0ull; // tickets do not outlive the engine frame
}
}

namespace enginedraw
{
// In place from the last batch back: every batch's new first is at or after its old one
void gpuFxExpand(GpuFrame &f)
{
    if (f.fxStrip.empty()) return;
    static const bool check = [] { const char *e = std::getenv("HALOGEN_FX_STRIPS"); return e && std::atoi(e) == 2; }();
    std::vector<GpuFrame::FxVertex> ref; // HALOGEN_FX_STRIPS=2: the triangle list built the old way, compared
    if (check)
        for (const GpuFrame::FxBatch &b : f.fxBatches)
            if (b.kind & GpuFrame::kFxStrip)
            { // kick() for a strip from PRIM: q shifts, a triangle at every third-or-later kick without ADC
                GpuFrame::FxVertex q[3]{};
                for (uint32_t k = 0; k < b.count; ++k)
                {
                    q[0] = q[1], q[1] = q[2], q[2] = f.fxStrip[b.first + k];
                    if (k + 1u >= 3u && !f.fxStripAdc[b.first + k]) ref.insert(ref.end(), q, q + 3);
                }
            }
            else if (!(b.kind & GpuFrame::kFxSprite))
                ref.insert(ref.end(), f.fx.begin() + b.first, f.fx.begin() + b.first + b.count);
    std::vector<uint32_t> n(f.fxBatches.size());
    size_t total = 0;
    for (size_t i = 0; i < f.fxBatches.size(); ++i)
    {
        const GpuFrame::FxBatch &b = f.fxBatches[i];
        if (b.kind & GpuFrame::kFxStrip)
        {
            uint32_t c = 0;
            for (uint32_t k = 2; k < b.count; ++k) c += f.fxStripAdc[b.first + k] ? 0u : 3u;
            n[i] = c;
        }
        else if (b.kind & GpuFrame::kFxSprite) n[i] = b.count * 3u; // 6 vertices per corner pair
        else n[i] = b.count;
        total += n[i];
    }
    f.fx.resize(total);
    GpuFrame::FxVertex *fx = f.fx.data();
    for (size_t i = f.fxBatches.size(); i-- > 0;)
    {
        GpuFrame::FxBatch &b = f.fxBatches[i];
        total -= n[i];
        if (b.kind & GpuFrame::kFxStrip)
        { // the triangles kick() makes for a strip: vertex k >= 2 without ADC closes (k-2, k-1, k)
            const GpuFrame::FxVertex *sv = f.fxStrip.data() + b.first;
            const uint8_t *sa = f.fxStripAdc.data() + b.first;
            GpuFrame::FxVertex *o = fx + total;
            for (uint32_t k = 2; k < b.count; ++k)
                if (!sa[k]) o[0] = sv[k - 2u], o[1] = sv[k - 1u], o[2] = sv[k], o += 3;
            b.kind &= ~GpuFrame::kFxStrip;
        }
        else if (b.kind & GpuFrame::kFxSprite)
        { // kick()'s sprite: corners from the two kicks, colour and depth of the second
            const GpuFrame::FxVertex *sv = f.fxStrip.data() + b.first;
            GpuFrame::FxVertex *o = fx + total;
            for (uint32_t k = 0; k + 1u < b.count; k += 2u, o += 6)
            {
                const GpuFrame::FxVertex &p = sv[k], &e = sv[k + 1u];
                GpuFrame::FxVertex a = e, c = e, d = e;
                a.x = p.x; a.y = p.y; a.u = p.u; a.v = p.v;
                c.x = p.x; c.u = p.u;
                d.y = p.y; d.v = p.v;
                o[0] = a, o[1] = d, o[2] = c, o[3] = d, o[4] = e, o[5] = c;
            }
            b.kind &= ~GpuFrame::kFxSprite;
        }
        else if (total != b.first) std::memmove(fx + total, fx + b.first, size_t(b.count) * sizeof(*fx));
        b.first = uint32_t(total);
        b.count = n[i];
    }
    f.fxStrip.clear();
    f.fxStripAdc.clear();
    if (check)
    {
        static uint64_t frames = 0, bad = 0;
        bool same = ref.size() == f.fx.size();
        for (size_t i = 0; same && i < ref.size(); ++i) same = std::memcmp(&ref[i], &f.fx[i], sizeof(ref[i])) == 0;
        for (size_t i = 0; same && i + 1 < f.fxBatches.size(); ++i)
            same = f.fxBatches[i].first + f.fxBatches[i].count == f.fxBatches[i + 1].first;
        bad += !same;
        if (++frames % 300u == 0u || (!same && bad <= 5u))
            std::fprintf(stderr, "[fxstrip] check frames=%llu differ=%llu\n", (unsigned long long)frames,
                         (unsigned long long)bad);
    }
}
}
