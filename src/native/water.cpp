// HALOGEN_NATIVE_WATER (item 50): smoothPatch in C++; FPLOG water: patch draws and buffer misses
#include "water.h"
#include "profile.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace nativewater
{
namespace
{
uint32_t g_smoothAddr = 0;   // smoothPatch__FP12_worldHeaderP16WaterPolysetData (profile)
uint32_t g_drawAddr = 0;     // drawWaterPatch__FP12_worldHeaderP13PolysetHeaderi (profile)
uint32_t g_bufBytes = 0;      // one sim buffer (worldAllocateWaterPatches stride, profile)
uint32_t g_scaleAddr = 0;    // smoothPatch's ramp scale (float, profile)
uint32_t g_poolAddr = 0;     // worldRunWater's buffer count (profile)
uint32_t g_frameAddr = 0;    // the engine frame counter (profile)
constexpr uint32_t kCharge = 2000u;             // guest cycles per native call (the original: ~134K)

PS2Runtime::RecompiledFunction g_smoothOrig = nullptr, g_drawOrig = nullptr;
bool g_native = false, g_check = false, g_log = false;
uint64_t g_calls = 0, g_checked = 0, g_mismatch = 0, g_yielded = 0;

float asFloat(uint32_t v)
{
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

// smoothPatch 0x178840: a fresh 32x32 height grid ramped from the four neighbours' edge rows
void smoothNative(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    const uint32_t world = GPR_U32(ctx, 4), data = GPR_U32(ctx, 5);
    uint32_t nb[4];
    for (uint32_t k = 0; k < 4; ++k)
    {
        const int16_t idx = int16_t(READ16(data + 2u * k));
        nb[k] = 0;
        if (idx != -1) nb[k] = READ32(READ32(READ32(world + 0x24u) + uint32_t(int32_t(idx) * 60)) + 8u);
    }
    const uint32_t left = nb[0], right = nb[1], top = nb[2], bottom = nb[3], own = READ32(data + 8u);
    const float scale = asFloat(READ32(g_scaleAddr)), one = 1.0f;
    const auto cvt = [](int32_t v) { return FPU_CVT_S_W(v); };
    for (uint32_t j = 0; j < 32; ++j)
        for (uint32_t i = 0; i < 32; ++i)
        {
            float sum = 0.0f, w = 0.0f;
            if (i < 10 && left)
            {
                w = FPU_MUL_S(cvt(int32_t(10 - i)), scale);
                sum = FPU_MUL_S(cvt(int16_t(READ16(left + 0x8eu + 80u * j))), w);
            }
            if (j < 10 && top)
            {
                const float f0 = FPU_MUL_S(cvt(int32_t(10 - j)), scale);
                const float f1 = FPU_MUL_S(cvt(int16_t(READ16(top + 0xa00u + 2u * i))), f0);
                w = FPU_ADD_S(w, f0), sum = FPU_ADD_S(sum, f1);
            }
            if (i >= 22 && right)
            {
                const float f0 = FPU_MUL_S(cvt(int32_t(i - 21)), scale);
                const float f1 = FPU_MUL_S(cvt(int16_t(READ16(right + 0x50u + 80u * j))), f0);
                w = FPU_ADD_S(w, f0), sum = FPU_ADD_S(sum, f1);
            }
            if (j >= 22 && bottom)
            {
                const float f0 = FPU_MUL_S(cvt(int32_t(j - 21)), scale);
                const float f1 = FPU_MUL_S(cvt(int16_t(READ16(bottom + 0x50u + 2u * i))), f0);
                w = FPU_ADD_S(w, f0), sum = FPU_ADD_S(sum, f1);
            }
            if (FPU_C_OLT_S(w, one)) w = one;
            const float h = FPU_DIV_S(sum, w);
            WRITE16(own + 0xa90u + 64u * j + 2u * i, uint16_t(0));
            WRITE16(own + 0x50u + 80u * j + 2u * i, uint16_t(FPU_CVT_W_S(h)));
        }
    runtime->eeCharge(kCharge);
    ctx->pc = GPR_U32(ctx, 31);
}

void smoothHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    const uint32_t own = ctx->pc == g_smoothAddr ? READ32(GPR_U32(ctx, 5) + 8u) & 0x1FFFFFFu : 0u;
    if (!own || own + g_bufBytes > 0x2000000u)
    { // a resume inside the original (or no buffer): the game's own code
        g_smoothOrig(rdram, ctx, runtime);
        return;
    }
    ++g_calls;
    if (!g_check)
    {
        smoothNative(rdram, ctx, runtime);
        return;
    }
    // check mode: the original on a copy of the context, then the native one on the same input
    std::vector<uint8_t> snap(rdram + own, rdram + own + g_bufBytes), ref;
    R5900Context tmp = *ctx;
    g_smoothOrig(rdram, &tmp, runtime);
    const bool done = tmp.pc == GPR_U32(ctx, 31);
    if (done) ref.assign(rdram + own, rdram + own + g_bufBytes);
    std::memcpy(rdram + own, snap.data(), g_bufBytes);
    smoothNative(rdram, ctx, runtime);
    if (!done)
    {
        ++g_yielded;
        return;
    }
    ++g_checked;
    if (std::memcmp(ref.data(), rdram + own, g_bufBytes) != 0 && g_mismatch++ < 4)
        for (uint32_t b = 0; b < g_bufBytes; b += 2)
            if (std::memcmp(ref.data() + b, rdram + own + b, 2) != 0)
            {
                std::fprintf(stderr, "[water] check mismatch buf=0x%x off=0x%x ref=%02x%02x native=%02x%02x\n", own,
                             b, ref[b + 1], ref[b], rdram[own + b + 1], rdram[own + b]);
                break;
            }
}

struct Stats
{
    uint64_t frames = 0, draws = 0, misses = 0, t0 = 0;
    uint32_t maxDraws = 0, maxMiss = 0, maxUniq = 0;
} g_st;
uint32_t g_frame = ~0u, g_draws = 0, g_miss = 0;
std::vector<uint32_t> g_seen;

void frameDone(const uint8_t *rdram)
{
    Stats &s = g_st;
    std::sort(g_seen.begin(), g_seen.end());
    const uint32_t uniq = uint32_t(std::unique(g_seen.begin(), g_seen.end()) - g_seen.begin());
    ++s.frames, s.draws += g_draws, s.misses += g_miss;
    s.maxDraws = std::max(s.maxDraws, g_draws), s.maxMiss = std::max(s.maxMiss, g_miss);
    s.maxUniq = std::max(s.maxUniq, uniq);
    g_draws = g_miss = 0, g_seen.clear();
    const uint64_t ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                     std::chrono::steady_clock::now().time_since_epoch()).count());
    if (!s.t0) s.t0 = ns;
    if (ns - s.t0 < 5000000000ull) return;
    uint32_t pool;
    std::memcpy(&pool, rdram + (g_poolAddr & 0x1FFFFFFu), 4);
    std::fprintf(stderr, "[water] 5s frames=%llu draws/frame mean=%.1f max=%u uniq max=%u misses/frame mean=%.1f"
                 " max=%u pool=%u | native calls=%llu checked=%llu mismatch=%llu yielded=%llu\n",
                 (unsigned long long)s.frames, double(s.draws) / double(s.frames), s.maxDraws, s.maxUniq,
                 double(s.misses) / double(s.frames), s.maxMiss, pool, (unsigned long long)g_calls,
                 (unsigned long long)g_checked, (unsigned long long)g_mismatch, (unsigned long long)g_yielded);
    s = Stats{};
    s.t0 = ns;
}

void drawHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    if (ctx->pc == g_drawAddr)
    {
        const uint32_t ph = GPR_U32(ctx, 5) & 0x1FFFFFFu;
        uint32_t frame, data = 0, buf = 1;
        std::memcpy(&frame, rdram + (g_frameAddr & 0x1FFFFFFu), 4);
        if (frame != g_frame && g_frame != ~0u) frameDone(rdram);
        g_frame = frame;
        if (ph + 4u <= 0x2000000u) std::memcpy(&data, rdram + ph, 4);
        if (data && (data & 0x1FFFFFFu) + 12u <= 0x2000000u) std::memcpy(&buf, rdram + (data & 0x1FFFFFFu) + 8, 4);
        ++g_draws, g_miss += buf == 0, g_seen.push_back(data);
    }
    g_drawOrig(rdram, ctx, runtime);
}
// HALOGEN_WATER_POOL=N (test): cap the level's sim buffers so patches miss (the heavy-view case)
uint32_t g_allocAddr = 0; // worldAllocateWaterPatches__Fi (profile)
PS2Runtime::RecompiledFunction g_allocOrig = nullptr;
uint32_t g_poolCap = 0;
void allocHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    if (ctx->pc == g_allocAddr && GPR_U32(ctx, 4) > g_poolCap) SET_GPR_U32(ctx, 4, g_poolCap);
    g_allocOrig(rdram, ctx, runtime);
}
} // namespace

void install(PS2Runtime &runtime)
{
    if (const char *p = std::getenv("HALOGEN_WATER_POOL"); p && std::atoi(p) > 0)
        g_allocAddr = profile::addr("worldAllocateWaterPatches");
    if (g_allocAddr && runtime.hasFunction(g_allocAddr))
    {
        g_poolCap = uint32_t(std::atoi(std::getenv("HALOGEN_WATER_POOL")));
        g_allocOrig = runtime.lookupFunction(g_allocAddr);
        runtime.registerFunction(g_allocAddr, allocHook);
        std::fprintf(stderr, "[water] test: sim buffer pool capped at %u\n", g_poolCap);
    }
    const char *fpl = std::getenv("HALOGEN_FPLOG");
    g_log = fpl && std::strstr(fpl, "water");
    const char *e = std::getenv("HALOGEN_NATIVE_WATER");
    const char *hc = std::getenv("HALOGEN_HOSTCLOCK");
    const bool byDefault = hc && std::atoi(hc) != 0 && !std::getenv("HALOGEN_DET");
    g_check = e && std::strcmp(e, "check") == 0;
    g_native = e ? (g_check || std::strcmp(e, "1") == 0) : byDefault;
    if (!g_native && !g_log) return;
    g_smoothAddr = profile::addr("smoothPatch");
    g_drawAddr = profile::addr("drawWaterPatch");
    g_bufBytes = profile::addr("waterBufBytes");
    g_scaleAddr = profile::addr("waterScale");
    g_poolAddr = profile::addr("waterBufferCount");
    g_frameAddr = profile::addr("waterFrameCount");
    if (!g_smoothAddr || !g_drawAddr || !g_bufBytes || !g_scaleAddr || !g_poolAddr || !g_frameAddr ||
        !runtime.hasFunction(g_smoothAddr) || !runtime.hasFunction(g_drawAddr))
    {
        if (g_native || g_log) std::fprintf(stderr, "[water] smoothPatch/drawWaterPatch not found; off\n");
        return;
    }
    if (g_native)
    {
        g_smoothOrig = runtime.lookupFunction(g_smoothAddr);
        runtime.registerFunction(g_smoothAddr, smoothHook);
        std::fprintf(stderr, "[water] native smoothPatch%s\n", g_check ? " (check against the original)" : "");
    }
    if (g_log)
    {
        g_drawOrig = runtime.lookupFunction(g_drawAddr);
        runtime.registerFunction(g_drawAddr, drawHook);
    }
}
} // namespace nativewater
