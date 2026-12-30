// HALOGEN_DRAW_DISTANCE (item 34): widen the world cull's side planes; docs/native-render.md 5
#include "draw_distance.h"
#include "profile.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace drawdist
{
namespace
{
constexpr uint32_t kTransform = 0x177a48u; // worldTransformFrustum__FP8Matrix34
constexpr uint32_t kPlanes = 0x6eb9b0u;    // worldSetFrustum's camera-space planes; 0/1 the sides

PS2Runtime::RecompiledFunction g_orig = nullptr;
uint32_t g_transformAddr = kTransform; // item 31e: profile-resolved
uint32_t g_planes = kPlanes;           // item 31f: profile-resolved (worldSetFrustum+0x88)
std::atomic<float> g_aspect{0.0f};
bool g_wide = false;

void transform(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    const float w = g_aspect.load(std::memory_order_relaxed) * 0.75f;
    if (ctx->pc != g_transformAddr || !(w > 1.001f && w < 8.0f))
    {
        g_orig(rdram, ctx, rt);
        return;
    }
    float saved[6], p[6];
    std::memcpy(saved, rdram + g_planes, sizeof(saved));
    for (int i = 0; i < 2; ++i)
    {
        float *n = p + 3 * i;
        n[0] = saved[3 * i];
        n[1] = saved[3 * i + 1];
        n[2] = saved[3 * i + 2] * w; // side x = -t z becomes x = -t w z
        const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len > 0.0f)
            for (int k = 0; k < 3; ++k) n[k] /= len;
    }
    std::memcpy(rdram + g_planes, p, sizeof(p));
    g_orig(rdram, ctx, rt);
    std::memcpy(rdram + g_planes, saved, sizeof(saved)); // the game's own planes stay the base
}

// FPLOG token dmabudget: DMA list left at worldDrawWorld, and its early stops (< 3000 left, +0x4dc)
constexpr uint32_t kDrawWorld = 0x17ab38u; // worldDrawWorld__FP12_worldHeader
PS2Runtime::RecompiledFunction g_drawWorldOrig = nullptr, g_polysetOrig = nullptr;
constexpr uint32_t kPolyset = 0x179b40u; // drawWorldPolyset__FP12_worldHeaderP13PolysetHeaderi
uint32_t g_polyCalls = 0;
void polyset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt) { ++g_polyCalls; g_polysetOrig(rdram, ctx, rt); }
struct Budget { uint64_t calls = 0, stops = 0, polys = 0, thin = 0; int32_t minIn = 1 << 30, minOut = 1 << 30, cap = 0;
                uint32_t minPoly = ~0u; };
Budget g_budget;

int32_t listLeft(const uint8_t *rdram, uint32_t gp, int32_t *cap)
{ // the game's own test: cap - (cur - base) / 8 (gp-0x3588 cap, gp-0x352c base, gp-0x3528 cur)
    auto word = [&](int32_t off) { uint32_t v; std::memcpy(&v, rdram + ((gp + off) & 0x1FFFFFFu), 4); return v; };
    const int32_t c = int32_t(word(-0x3588)), base = int32_t(word(-0x352c)), cur = int32_t(word(-0x3528));
    if (cap) *cap = c;
    return c - ((cur - base) >> 3);
}

void drawWorld(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    const uint32_t gp = GPR_U32(ctx, 28);
    Budget &b = g_budget;
    const int32_t in = listLeft(rdram, gp, &b.cap);
    const uint32_t p0 = g_polyCalls;
    g_drawWorldOrig(rdram, ctx, rt);
    const int32_t out = listLeft(rdram, gp, nullptr);
    const uint32_t np = g_polyCalls - p0;
    ++b.calls;
    b.stops += out < 3000;
    b.minIn = std::min(b.minIn, in);
    b.minOut = std::min(b.minOut, out);
    b.polys += np;
    b.thin += np < 30u;
    b.minPoly = std::min(b.minPoly, np);
    if (b.calls % 300u == 0u)
    {
        std::fprintf(stderr, "[drawdist] dmabudget calls=300 stopped=%llu cap=%d left at entry min=%d, at exit min=%d"
                     " polysets=%llu min=%u under30=%llu\n", (unsigned long long)b.stops, b.cap, b.minIn, b.minOut,
                     (unsigned long long)b.polys, b.minPoly, (unsigned long long)b.thin);
        b = Budget{};
        b.calls = 0;
    }
}

float aspectFromEnv()
{ // the host's offscreen GPU view: HALOGEN_GPU_DRAW_ASPECT, else HALOGEN_GPU_DRAW_SIZE WxH[,A,B]
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_ASPECT"))
    {
        float a = 0.0f, b = 0.0f;
        const int n = std::sscanf(s, "%f:%f", &a, &b);
        if (n == 2 && b > 0.0f) return a / b;
        if (n == 1) return a;
    }
    unsigned w = 1920, h = 1080;
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_SIZE"))
    {
        float a = 0.0f, b = 0.0f;
        if (const char *at = std::strchr(s, ','); at && std::sscanf(at + 1, "%f,%f", &a, &b) == 2 && a > 0 && b > 0)
            return a / b;
        unsigned x = 0, y = 0;
        if (std::sscanf(s, "%ux%u", &x, &y) == 2 && x >= 16 && y >= 16) w = x, h = y;
    }
    return float(w) / float(h);
}
} // namespace

void setViewAspect(float aspect) { g_aspect.store(aspect, std::memory_order_relaxed); }

bool wide() { return g_wide; }

void install(PS2Runtime &runtime)
{
    const char *gpu = std::getenv("HALOGEN_GPU_DRAW");
    const bool gpuOn = gpu && std::atoi(gpu) != 0;
    const char *e = std::getenv("HALOGEN_DRAW_DISTANCE");
    const bool want = e ? std::strcmp(e, "wide") == 0 : gpuOn;
    const char *fpl = std::getenv("HALOGEN_FPLOG");
    if (fpl && std::strstr(fpl, "dmabudget") && runtime.hasFunction(kDrawWorld))
    {
        g_drawWorldOrig = runtime.lookupFunction(kDrawWorld);
        runtime.registerFunction(kDrawWorld, drawWorld);
        g_polysetOrig = runtime.lookupFunction(kPolyset);
        runtime.registerFunction(kPolyset, polyset);
        std::fprintf(stderr, "[drawdist] dmabudget: worldDrawWorld hooked\n");
    }
    if (e && !want && std::strcmp(e, "ps2") != 0)
        std::fprintf(stderr, "[drawdist] HALOGEN_DRAW_DISTANCE=%s unknown (ps2|wide); ps2\n", e);
    if (!want) return;
    const uint32_t transformAddr = profile::addr("worldTransformFrustum", kTransform);
    if (!transformAddr)
        return; // profile entry missing (addr() logged it); ps2 cull kept
    if (!runtime.hasFunction(transformAddr))
    {
        std::fprintf(stderr, "[drawdist] worldTransformFrustum 0x%x not found; ps2 cull kept\n", transformAddr);
        return;
    }
    g_transformAddr = transformAddr;
    g_orig = runtime.lookupFunction(transformAddr);
    g_planes = profile::addrOr("frustumPlanes", kPlanes);
    g_aspect.store(aspectFromEnv());
    runtime.registerFunction(transformAddr, transform);
    g_wide = true;
    std::fprintf(stderr, "[drawdist] wide: side planes x%.3f (view aspect %.4f)\n",
                 std::fmax(1.0f, g_aspect.load() * 0.75f), g_aspect.load());
}
} // namespace drawdist
