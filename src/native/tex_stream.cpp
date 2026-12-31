// World texture streaming and its T0 budget; docs/native-render.md "World pop-in"
#include "tex_stream.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/ee_scheduler.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace texstream
{
namespace
{
constexpr uint32_t kGp = 0x4879f0u;
constexpr uint32_t kCacheData = 0x1727e0u;   // texCacheData__FP8_texturei: push (tex, idx) on the ring
constexpr uint32_t kVq = 0x1712f8u;          // vqDecompress__FP8_texturei
constexpr uint32_t kWake = 0x172838u;        // texProcessDecompress__Fv: wakes the thread, once a frame
constexpr uint32_t kSleep = 0x2d5000u;       // SleepThread
constexpr uint32_t kPolyset = 0x179b40u;     // drawWorldPolyset__FP12_worldHeaderP13PolysetHeaderi
constexpr uint32_t kMissRa = 0x179c48u;      // texCacheData from drawWorldPolyset: polyset not drawn
constexpr uint32_t kRingW = kGp - 0x1078u, kRingR = kGp - 0x1074u;
constexpr uint32_t kDrawFlag = kGp - 0x38c4u; // 0 while a load loop precaches, 1 in play
constexpr uint32_t kPutBlock = 0x16f5e8u;     // putBlock: one block of an uncompressed texture
constexpr uint32_t kThreadId = kGp - 0x1088u; // texDecompressThread's id
constexpr uint32_t kT0 = 0x10000000u;
constexpr uint32_t kMode30 = kGp - 0x357cu;   // nonzero in the 30 fps mode: the thread's T0 limit 0x44f6
constexpr uint32_t kCutscene = kGp - 0x36d8u; // byte: gameLoop runs cutRunFrame while set
constexpr uint32_t kPages = 0x6e5e80u;        // texture cache pages: 0x500 x {texture, next}
constexpr uint32_t kFrame = kGp - 0x3548u;    // frame counter; pages used in the last 3 frames stay

PS2Runtime::RecompiledFunction g_cacheOrig, g_vqOrig, g_wakeOrig, g_sleepOrig, g_polyOrig, g_putOrig;
bool g_log = false;
using Clock = std::chrono::steady_clock;

// The slice: the thread runs above the main thread with T0 rewound, then T0 gets its own value back
struct Slice
{
    bool on = false;
    int tid = 0, prio = 0;
    uint32_t t0 = 0, base = 0;
    Clock::time_point start, end;
};
Slice g_slice;
uint32_t g_sliceUs = 0;
struct SliceStats { uint64_t slices = 0, ns = 0, timedOut = 0, noBoost = 0, puts = 0, putNs = 0; };
SliceStats g_ss;

uint32_t ld32(const uint8_t *ram, uint32_t a) { uint32_t v; std::memcpy(&v, ram + a, 4); return v; }

struct Win
{
    uint64_t frames = 0, polys = 0, misses = 0, missFrames = 0, drops = 0, vq = 0, vqNs = 0;
    uint64_t sleeps = 0, idleSleeps = 0, starved = 0, starvedFrames = 0;
    uint32_t maxRun = 0, maxDepth = 0, t0Min = ~0u, t0Max = 0, wakeT0Min = ~0u, wakeT0Max = 0;
    uint64_t wakeT0Sum = 0, stalls = 0, pinnedSum = 0, taken = 0;
    uint32_t pinnedMax = 0;
};
Win g_w;
uint64_t g_hist[8] = {}, g_missHist[6] = {}, g_totalFrames = 0;
uint32_t g_framePolys = 0, g_frameMisses = 0, g_run = 0, g_lastRead = 0;
bool g_frameStarved = false;

int depth(const uint8_t *ram) { return int((ld32(ram, kRingW) - ld32(ram, kRingR)) & 63u); }

void endSlice(PS2Runtime *rt, bool timedOut, bool restoreT0 = true)
{
    if (!g_slice.on) return;
    g_slice.on = false;
    auto &mem = rt->memory();
    const uint32_t now = mem.readIORegister(kT0) & 0xFFFFu;
    const uint32_t used = now > g_slice.base ? now - g_slice.base : 0u;
    if (restoreT0) mem.writeIORegister(kT0, std::min<uint32_t>(0xFFFFu, g_slice.t0 + used));
    int old = 0;
    rt->eeScheduler().changePriority(g_slice.tid, g_slice.prio, false, old);
    ++g_ss.slices;
    g_ss.timedOut += timedOut;
    g_ss.ns += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - g_slice.start).count());
}

void checkSlice(PS2Runtime *rt)
{
    if (g_slice.on && Clock::now() >= g_slice.end) endSlice(rt, true);
}

void beginSlice(uint8_t *rdram, PS2Runtime *rt)
{
    EeScheduler &ee = rt->eeScheduler();
    const GuestThread *self = ee.currentThread();
    const int tid = int(ld32(rdram, kThreadId));
    if (!self || tid <= 0 || tid == self->id || self->currentPriority <= 1)
    {
        ++g_ss.noBoost;
        return;
    }
    int old = 0;
    if (ee.changePriority(tid, self->currentPriority - 1, false, old) != 0)
    {
        ++g_ss.noBoost;
        return;
    }
    auto &mem = rt->memory();
    g_slice.t0 = mem.readIORegister(kT0) & 0xFFFFu;
    // T0 set so the thread's own budget test (0x16f964) runs out after the slice: 576 ticks per ms
    const uint32_t limit = ld32(rdram, kMode30) ? 0x44f6u : 0x2048u;
    const uint32_t ticks = std::min<uint32_t>(limit, g_sliceUs * 576u / 1000u);
    g_slice.base = std::min(g_slice.t0, limit - ticks);
    mem.writeIORegister(kT0, g_slice.base);
    g_slice.on = true;
    g_slice.tid = tid;
    g_slice.prio = old;
    g_slice.start = Clock::now();
    g_slice.end = g_slice.start + std::chrono::microseconds(g_sliceUs);
}

void putBlock(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    const auto t = Clock::now();
    g_putOrig(rdram, ctx, rt);
    ++g_ss.puts;
    g_ss.putNs += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t).count());
    checkSlice(rt);
}

void cacheData(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (GPR_U32(ctx, 31) == kMissRa) ++g_frameMisses;
    if (((ld32(rdram, kRingW) + 1u) & 63u) == ld32(rdram, kRingR)) ++g_w.drops;
    g_cacheOrig(rdram, ctx, rt);
}

void vq(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    const auto t = std::chrono::steady_clock::now();
    g_vqOrig(rdram, ctx, rt);
    const auto d = std::chrono::steady_clock::now() - t;
    g_w.vqNs += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(d).count());
    ++g_w.vq;
    checkSlice(rt);
}

void sleep(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (g_slice.on && rt->eeScheduler().currentThreadId() == g_slice.tid) endSlice(rt, false);
    if (g_log && GPR_U32(ctx, 31) == 0x16f940u)
    { // the decompress thread's loop going back to sleep
        ++g_w.sleeps;
        if (depth(rdram) == 0) ++g_w.idleSleeps;
        else
        {
            ++g_w.starved;
            g_frameStarved = true;
            const uint32_t t0 = rt->memory().readIORegister(0x10000000u) & 0xFFFFu;
            g_w.t0Min = std::min(g_w.t0Min, t0);
            g_w.t0Max = std::max(g_w.t0Max, t0);
        }
    }
    g_sleepOrig(rdram, ctx, rt);
}

void polyset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    ++g_framePolys;
    g_polyOrig(rdram, ctx, rt);
}

int bucket(uint32_t n)
{
    static const uint32_t edges[7] = {1, 10, 30, 60, 90, 120, 160};
    int b = 0;
    while (b < 7 && n >= edges[b]) ++b;
    return b;
}

unsigned long long u(uint64_t v) { return (unsigned long long)v; }

void report()
{
    const Win &w = g_w;
    std::fprintf(stderr, "[texstream] 300 frames: polysets drawn %.1f/f, skipped (texture not resident) %llu"
                 " in %llu frames (longest run %u), ring max %u drops %llu; taken %llu, vq %llu (%.2f ms); thread sleeps"
                 " %llu idle %llu with work left %llu (in %llu frames, T0 %u-%u); stalled wakes %llu,"
                 " T0 at wake %u/%.0f/%u; cache pages pinned %.0f max %u of 1280\n",
                 double(w.polys) / double(w.frames), u(w.misses), u(w.missFrames), w.maxRun, w.maxDepth,
                 u(w.drops), u(w.taken), u(w.vq), double(w.vqNs) / 1e6, u(w.sleeps), u(w.idleSleeps), u(w.starved),
                 u(w.starvedFrames), w.t0Min == ~0u ? 0u : w.t0Min, w.t0Max, u(w.stalls), w.wakeT0Min,
                 double(w.wakeT0Sum) / double(w.frames), w.wakeT0Max, double(w.pinnedSum) / double(w.frames),
                 w.pinnedMax);
    std::fprintf(stderr, "[texstream] hist frames=%llu drawn 0:%llu 1-9:%llu 10-29:%llu 30-59:%llu 60-89:%llu"
                 " 90-119:%llu 120-159:%llu 160+:%llu; skipped 0:%llu 1-9:%llu 10-29:%llu 30-59:%llu"
                 " 60+:%llu\n", u(g_totalFrames), u(g_hist[0]), u(g_hist[1]), u(g_hist[2]), u(g_hist[3]),
                 u(g_hist[4]), u(g_hist[5]), u(g_hist[6]), u(g_hist[7]), u(g_missHist[0]), u(g_missHist[1]),
                 u(g_missHist[2]), u(g_missHist[3]), u(g_missHist[4] + g_missHist[5]));
    std::fprintf(stderr, "[texstream] slices %llu (%.2f ms, %llu at the deadline), not boosted %llu;"
                 " putBlock %llu (%.2f ms)\n", u(g_ss.slices), double(g_ss.ns) / 1e6, u(g_ss.timedOut),
                 u(g_ss.noBoost), u(g_ss.puts), double(g_ss.putNs) / 1e6);
    g_ss = SliceStats{};
}

uint32_t pinnedPages(const uint8_t *ram)
{ // the allocator skips a page whose texture was used in the last 3 frames (0x16fa54)
    const int32_t keep = int32_t(ld32(ram, kFrame)) - 3;
    uint32_t n = 0;
    for (uint32_t i = 0; i < 0x500u; ++i)
    {
        const uint32_t tex = ld32(ram, kPages + 8u * i) & 0x1FFFFFFu;
        n += tex != 0 && keep < int32_t(ld32(ram, tex + 0x1cu));
    }
    return n;
}

uint64_t g_wakes = 0;
bool g_cut = false;

void wake(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    Win &w = g_w;
    ++g_wakes;
    if (g_log && (rdram[kCutscene] != 0) != g_cut)
    {
        g_cut = !g_cut;
        std::fprintf(stderr, "[texstream] cutscene %s at wake %llu\n", g_cut ? "on" : "off", u(g_wakes));
    }
    if (g_log && rdram[kDrawFlag] != 0)
    {
        const uint32_t drawn = g_framePolys - std::min(g_framePolys, g_frameMisses);
        ++g_hist[bucket(drawn)];
        ++g_missHist[std::min(5, bucket(g_frameMisses))];
        ++g_totalFrames;
        ++w.frames;
        w.polys += drawn;
        w.misses += g_frameMisses;
        if (g_frameMisses) { ++w.missFrames; w.maxRun = std::max(w.maxRun, ++g_run); }
        else g_run = 0;
        w.starvedFrames += g_frameStarved;
        w.maxDepth = std::max<uint32_t>(w.maxDepth, uint32_t(depth(rdram)));
        const uint32_t t0 = rt->memory().readIORegister(0x10000000u) & 0xFFFFu;
        w.wakeT0Min = std::min(w.wakeT0Min, t0);
        w.wakeT0Max = std::max(w.wakeT0Max, t0);
        w.wakeT0Sum += t0;
        const uint32_t r = ld32(rdram, kRingR);
        w.stalls += depth(rdram) != 0 && r == g_lastRead; // work queued, none taken since the last wake
        w.taken += (r - g_lastRead) & 63u;
        g_lastRead = r;
        const uint32_t pinned = pinnedPages(rdram);
        w.pinnedSum += pinned;
        w.pinnedMax = std::max(w.pinnedMax, pinned);
    }
    g_framePolys = g_frameMisses = 0;
    g_frameStarved = false;
    if (g_log && w.frames >= 300)
    {
        report();
        w = Win{};
    }
    if (g_slice.on) endSlice(rt, true, false); // never reached a sleep or a check; T0 was reset since
    if (g_sliceUs && rdram[kDrawFlag] != 0 && depth(rdram) != 0) beginSlice(rdram, rt);
    g_wakeOrig(rdram, ctx, rt); // may switch to the woken thread (no return here)
}

void hook(PS2Runtime &rt, uint32_t addr, PS2Runtime::RecompiledFunction &orig, PS2Runtime::RecompiledFunction fn)
{
    orig = rt.lookupFunction(addr);
    rt.registerFunction(addr, fn);
}
} // namespace

void install(PS2Runtime &runtime)
{
    const char *fpl = std::getenv("HALOGEN_FPLOG");
    g_log = fpl && std::strstr(fpl, "texstream");
    const char *hc = std::getenv("HALOGEN_HOSTCLOCK");
    const char *e = std::getenv("HALOGEN_TEX_SLICE");
    const bool hostClock = hc && std::atoi(hc) != 0; // T0 is wall time: the host's own cost starves the thread
    g_sliceUs = e ? uint32_t(std::strtoul(e, nullptr, 10)) : hostClock ? 2000u : 0u;
    if (!g_log && !g_sliceUs) return;
    for (uint32_t a : {kCacheData, kVq, kWake, kSleep, kPolyset, kPutBlock})
        if (!runtime.hasFunction(a))
        {
            std::fprintf(stderr, "[texstream] 0x%x not found; off\n", a);
            return;
        }
    hook(runtime, kVq, g_vqOrig, vq);
    hook(runtime, kWake, g_wakeOrig, wake);
    hook(runtime, kSleep, g_sleepOrig, sleep);
    hook(runtime, kPutBlock, g_putOrig, putBlock);
    if (g_log)
    {
        hook(runtime, kCacheData, g_cacheOrig, cacheData);
        hook(runtime, kPolyset, g_polyOrig, polyset);
    }
    std::fprintf(stderr, "[texstream] on: slice %u us%s\n", g_sliceUs, g_log ? ", log" : "");
}
} // namespace texstream
