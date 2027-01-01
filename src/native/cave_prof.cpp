// HALOGEN_CAVELOG=1 (queue item 28): see cave_prof.h. Observe-only: every hook calls through.
#include "cave_prof.h"
#include "profile.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

// Vendor GS frontend (gs_frontend.cpp): register writes, and reg 0x100 for each drawing kick
extern void (*g_gsEventObserver)(uint32_t reg, uint64_t value);

namespace caveprof
{
namespace
{
using Fn = PS2Runtime::RecompiledFunction;
using Clock = std::chrono::steady_clock;

// Guest data from the profile; engineFrameEnd decides the mode
uint32_t g_fullFrameModeAddr = 0; // 1 = 30 fps mode (engineSetVideoMode a0)
uint32_t g_lastFrameVbAddr = 0;   // lastFrameVBlankCount: (T0 + 0x1314) / 0x2626
uint32_t g_vblankCountAddr = 0;   // vblankCount, bumped by vblankHandler
uint32_t g_switchTo30Addr = 0;    // switchTo30Counter: 31 missed vblanks -> mode 1
uint32_t g_switchToHalfAddr = 0;  // switchToHalfCounter: T0 slack -> mode 0

enum : int
{
    kFrameEnd, kSetMode, kSyncVb, kWaitFin, kSyncPath, kSuperSample, kDistort, kPartTask, kDrawPS,
    kDynLight, kLightAdd, kPolyset, kAddToList, kWave, kWater, kVq, kPlRaster, kCbLock, kHookCount
};
struct Hook
{
    const char *entry; // profile entry name; addr is resolved at install
    const char *name;
    bool timed;
    uint32_t addr = 0;
    Fn orig = nullptr;
    std::atomic<uint64_t> calls{0}, ns{0};
};
Hook g_hooks[kHookCount] = {
    {"engineFrameEnd", "frameEnd", true}, {"engineSetVideoMode", "setMode", false},
    {"engineSyncVBlank", "syncVb", true}, {"drawWaitFinished", "waitFin", true},
    {"sceGsSyncPath", "syncPath", true}, {"doSuperSample", "superSample", true},
    {"drawDistortionParticles", "distort", true}, {"drawParticlesTask", "partTask", true},
    {"drawPS", "drawPS", false}, {"drawWorldDynamicLight", "dynLight", false}, {"lightAdd", "lightAdd", false},
    {"drawWorldPolyset", "polyset", false}, {"drawAddToList", "addToList", false},
    {"waveMakerRun", "wave", true}, {"drawWaterPatch", "waterPatch", false}, {"vqDecompress", "vqDecomp", false},
    {"viPointLight", "VIPointLight", false}, {"viColorBufLock", "VIColorBufLock", false},
};

PS2Runtime *g_rt = nullptr;
uint8_t *g_ram = nullptr;
std::atomic<uint64_t> g_mode30{0}, g_sw30{0}, g_sw60{0}, g_lfvb[4], g_vbpf[4];
std::atomic<uint64_t> g_trx[4], g_trx0px{0}, g_finish{0}, g_signal{0}, g_kick{0}, g_fbsw{0};
uint32_t g_lastVb = 0, g_rrw = 0, g_rrh = 0, g_fbp[2] = {~0u, ~0u};
uint64_t g_bitblt = 0;
std::mutex g_pcMu;
std::map<uint64_t, uint64_t> g_pcs[3]; // TRXDIR 1 (pc << 32 | ra), TRXDIR 2 (w << 16 | h), FINISH

bool g_on = false;
std::map<uint32_t, uint64_t> g_vu; // (startPC << 4 | reason) -> kicks, under g_pcMu

uint32_t rd32(uint32_t a) { uint32_t v; std::memcpy(&v, g_ram + a, 4); return v; }

uint64_t g_warpEf = 0; // HALOGEN_CAVE_WARP=EF:ZONE: at engine frame EF, the newLevel writes
char g_warpZone[64] = {};
uint32_t g_levelNameAddr = 0; // gameLoop polls levelName[0] (docs/game-knowledge.md 1); profile

void frameEnd()
{
    if (g_warpEf && g_hooks[kFrameEnd].calls.load(std::memory_order_relaxed) == g_warpEf)
    {
        const size_t n = std::strlen(g_warpZone);
        g_ram[g_levelNameAddr + 0x50] = 0xff;
        std::memcpy(g_ram + g_levelNameAddr + 1, g_warpZone + 1, n); // copies the NUL too
        g_ram[g_levelNameAddr] = static_cast<uint8_t>(g_warpZone[0]); // the trigger, written last
        std::fprintf(stderr, "[cave] warp ef=%llu to %s\n", (unsigned long long)g_warpEf, g_warpZone);
    }
    const uint32_t mode = rd32(g_fullFrameModeAddr), lf = rd32(g_lastFrameVbAddr), vb = rd32(g_vblankCountAddr);
    if (mode) g_mode30.fetch_add(1, std::memory_order_relaxed);
    g_lfvb[std::min<uint32_t>(lf, 3u)].fetch_add(1, std::memory_order_relaxed);
    if (g_lastVb) g_vbpf[std::min<uint32_t>(vb - g_lastVb, 3u)].fetch_add(1, std::memory_order_relaxed);
    g_lastVb = vb;
}

template <int I>
void hook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    Hook &h = g_hooks[I];
    if (ctx->pc != h.addr) { h.orig(rdram, ctx, rt); return; } // resumed mid-function
    h.calls.fetch_add(1, std::memory_order_relaxed);
    if constexpr (I == kFrameEnd) frameEnd();
    const uint32_t before = I == kSetMode ? rd32(g_fullFrameModeAddr) : 0u;
    const uint32_t arg = I == kSetMode ? GPR_U32(ctx, 4) : 0u;
    const auto t0 = h.timed ? Clock::now() : Clock::time_point{};
    h.orig(rdram, ctx, rt);
    if (h.timed)
        h.ns.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t0).count(),
                       std::memory_order_relaxed);
    if (I == kSetMode && rd32(g_fullFrameModeAddr) != before) (arg ? g_sw30 : g_sw60).fetch_add(1);
}

template <int... Is>
void installAll(PS2Runtime &rt, std::integer_sequence<int, Is...>)
{
    ((g_hooks[Is].addr = profile::addr(g_hooks[Is].entry),
      g_hooks[Is].orig = g_hooks[Is].addr ? rt.lookupFunction(g_hooks[Is].addr) : nullptr,
      g_hooks[Is].orig ? (void)rt.registerFunction(g_hooks[Is].addr, hook<Is>) : (void)0), ...);
}

void notePc(int k)
{
    const R5900Context &c = g_rt->cpu();
    uint64_t key = (uint64_t(c.pc) << 32) | GPR_U32(const_cast<R5900Context *>(&c), 31);
    if (k == 1) key = (uint64_t(g_rrw) << 16) | g_rrh; // GIF runs at the EE's next wait: pc is useless
    std::lock_guard<std::mutex> lk(g_pcMu);
    ++g_pcs[k][key];
}

void gsEvent(uint32_t reg, uint64_t v)
{
    switch (reg)
    {
    case 0x100: g_kick.fetch_add(1, std::memory_order_relaxed); break;
    case 0x4c: case 0x4d:
        if (g_fbp[reg - 0x4c] != (v & 0x1ffu)) g_fbsw.fetch_add(1, std::memory_order_relaxed);
        g_fbp[reg - 0x4c] = static_cast<uint32_t>(v & 0x1ffu);
        break;
    case 0x50: g_bitblt = v; break;
    case 0x52: g_rrw = v & 0xfffu; g_rrh = (v >> 32) & 0xfffu; break;
    case 0x53:
        g_trx[v & 3u].fetch_add(1, std::memory_order_relaxed);
        if ((v & 3u) == 0u) g_trx0px.fetch_add(uint64_t(g_rrw) * g_rrh, std::memory_order_relaxed);
        if ((v & 3u) == 1u || (v & 3u) == 2u) notePc(int(v & 3u) - 1);
        break;
    case 0x60: g_signal.fetch_add(1, std::memory_order_relaxed); break;
    case 0x61: g_finish.fetch_add(1, std::memory_order_relaxed); notePc(2); break;
    default: break;
    }
}

uint64_t take(std::atomic<uint64_t> &a, uint64_t &last)
{
    const uint64_t v = a.load(std::memory_order_relaxed), d = v - last;
    last = v;
    return d;
}

void logger()
{
    const auto start = Clock::now();
    uint64_t lc[kHookCount] = {}, lns[kHookCount] = {}, lm30 = 0, ls30 = 0, ls60 = 0, llf[4] = {},
             lvb[4] = {}, ltrx[4] = {}, lpx = 0, lfin = 0, lsig = 0, lkick = 0, lfb = 0;
    for (;;)
    {
        std::this_thread::sleep_for(std::chrono::seconds(5));
        const uint64_t ef = take(g_hooks[kFrameEnd].calls, lc[kFrameEnd]);
        const double n = ef ? double(ef) : 1.0;
        const double t = std::chrono::duration<double>(Clock::now() - start).count();
        char buf[1536];
        int o = std::snprintf(buf, sizeof buf, "[cave] t=%.0f ef=%llu efps=%.2f mode30=%.0f%% sw30=%llu "
                              "sw60=%llu", t, (unsigned long long)ef, ef / 5.0,
                              100.0 * take(g_mode30, lm30) / n, (unsigned long long)take(g_sw30, ls30),
                              (unsigned long long)take(g_sw60, ls60));
        o += std::snprintf(buf + o, sizeof buf - o, " lfvb0-3=");
        for (int i = 0; i < 4; ++i)
            o += std::snprintf(buf + o, sizeof buf - o, "%s%llu", i ? "/" : "",
                               (unsigned long long)take(g_lfvb[i], llf[i]));
        o += std::snprintf(buf + o, sizeof buf - o, " vbpf0-3=");
        for (int i = 0; i < 4; ++i)
            o += std::snprintf(buf + o, sizeof buf - o, "%s%llu", i ? "/" : "",
                               (unsigned long long)take(g_vbpf[i], lvb[i]));
        o += std::snprintf(buf + o, sizeof buf - o, " c30=%u chalf=%u | per frame:", rd32(g_switchTo30Addr),
                           rd32(g_switchToHalfAddr));
        for (int i = 0; i < kHookCount; ++i)
        {
            if (i == kFrameEnd || i == kSetMode) continue;
            o += std::snprintf(buf + o, sizeof buf - o, " %s=%.1f", g_hooks[i].name,
                               take(g_hooks[i].calls, lc[i]) / n);
            if (g_hooks[i].timed)
                o += std::snprintf(buf + o, sizeof buf - o, "/%.2fms",
                                   take(g_hooks[i].ns, lns[i]) / 1e6 / n);
        }
        o += std::snprintf(buf + o, sizeof buf - o, " frameEnd_ms=%.2f",
                           take(g_hooks[kFrameEnd].ns, lns[kFrameEnd]) / 1e6 / n);
        std::snprintf(buf + o, sizeof buf - o, " | kick=%.0f trx0=%.1f trx0px=%.0f trx1=%.2f trx2=%.2f "
                      "finish=%.2f signal=%.2f fbsw=%.1f", take(g_kick, lkick) / n,
                      take(g_trx[0], ltrx[0]) / n, take(g_trx0px, lpx) / n, take(g_trx[1], ltrx[1]) / n,
                      take(g_trx[2], ltrx[2]) / n, take(g_finish, lfin) / n, take(g_signal, lsig) / n,
                      take(g_fbsw, lfb) / n);
        std::fprintf(stderr, "%s\n", buf);
        if (!g_vu.empty())
        {
            std::lock_guard<std::mutex> vl(g_pcMu);
            std::fprintf(stderr, "[cave] vu1 kicks/frame pc:reason(0 native,1 lit,2 cull,3 other,4 unverified):");
            for (auto &kv : g_vu)
                std::fprintf(stderr, " %x:%u=%.1f", kv.first >> 4, kv.first & 15u, kv.second / n);
            std::fprintf(stderr, "\n");
            g_vu.clear();
        }
        static const char *const kPcName[3] = {"trx1 pc/ra", "trx2 w/h", "finish pc/ra"};
        std::lock_guard<std::mutex> lk(g_pcMu);
        for (int k = 0; k < 3; ++k)
        {
            if (g_pcs[k].empty()) continue;
            std::vector<std::pair<uint64_t, uint64_t>> v(g_pcs[k].begin(), g_pcs[k].end());
            std::sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.second > b.second; });
            std::fprintf(stderr, "[cave] %s (cumulative):", kPcName[k]);
            for (size_t i = 0; i < v.size() && i < 6; ++i)
                std::fprintf(stderr, k == 1 ? " %ux%u:%llu" : " %x/%x:%llu",
                             unsigned(k == 1 ? (v[i].first >> 16) & 0xfff : v[i].first >> 32),
                             unsigned(k == 1 ? v[i].first & 0xfff : v[i].first),
                             (unsigned long long)v[i].second);
            std::fprintf(stderr, "\n");
        }
        std::fflush(stderr);
    }
}
} // namespace

void noteVu1(uint32_t startPC, uint32_t reason)
{
    if (!g_on) return;
    std::lock_guard<std::mutex> lk(g_pcMu);
    ++g_vu[(startPC << 4) | (reason & 15u)];
}

void install(PS2Runtime &runtime)
{
    const char *e = std::getenv("HALOGEN_CAVELOG");
    const char *fp = std::getenv("HALOGEN_FPLOG"); // FPLOG=cave[,EF,ZONE]: winbridge passes only FPLOG
    const bool viaFp = fp && std::strncmp(fp, "cave", 4) == 0;
    if (!viaFp && (!e || std::atoi(e) == 0)) return;
    g_rt = &runtime;
    g_ram = runtime.memory().getRDRAM();
    const char *w = std::getenv("HALOGEN_CAVE_WARP");
    if (viaFp && (fp[4] == ':' || fp[4] == ',')) w = fp + 5; // the bridge allows no ':' in values
    if (w)
        if (std::sscanf(w, "%llu%*[:,]%63s", reinterpret_cast<unsigned long long *>(&g_warpEf), g_warpZone) != 2)
            g_warpEf = 0;
    g_fullFrameModeAddr = profile::addr("fullFrameMode");
    g_lastFrameVbAddr = profile::addr("lastFrameVBlankCount");
    g_vblankCountAddr = profile::addr("vblankCount");
    g_switchTo30Addr = profile::addr("switchTo30Counter");
    g_switchToHalfAddr = profile::addr("switchToHalfCounter");
    g_levelNameAddr = profile::addr("levelName");
    if (!g_fullFrameModeAddr || !g_lastFrameVbAddr || !g_vblankCountAddr || !g_switchTo30Addr || !g_switchToHalfAddr || !g_levelNameAddr)
    {
        std::fprintf(stderr, "[cave] a data address is unresolved; HALOGEN_CAVELOG off\n");
        return;
    }
    installAll(runtime, std::make_integer_sequence<int, kHookCount>{});
    g_gsEventObserver = gsEvent;
    g_on = true;
    std::thread(logger).detach();
    std::fprintf(stderr, "[cave] HALOGEN_CAVELOG on: %d hooks\n", int(kHookCount));
}
} // namespace caveprof
