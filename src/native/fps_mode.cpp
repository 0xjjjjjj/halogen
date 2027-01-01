// HALOGEN_FPS_MODE (item 30): pin the engine's frame mode. engineFrameEnd 0x190a48 picks it each
// frame; engineSetVideoMode 0x1913a0 is its only writer and does nothing while engineDisable30fps
// is set, so the hook sets the gate and the three mode words, as engineSetVideoMode would.
#include "fps_mode.h"

#include "profile.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <vector>

extern std::atomic<bool> g_eeHostTimerSaturate; // vendor ps2_memory.cpp (HALOGEN_HOSTCLOCK=1 only)
extern uint64_t g_eeGtGen, g_eeGtIdle, g_eeGtCatch, g_eeGtPaceN, g_eeGtPaceNs; // EeScheduler.cpp
extern uint32_t *g_eeGtPc, *g_eeGtPacePc;

namespace fpsmode
{
namespace
{

PS2Runtime::RecompiledFunction g_orig = nullptr;
uint32_t g_frameEndAddr = 0; // engineFrameEnd__Fb; every address below comes from the profile
uint32_t g_disable30 = 0;     // engineDisable30fps; init/allDone set it
uint32_t g_fullFrameMode = 0; // fullFrameMode: 1 = 30 fps mode
uint32_t g_tripleBuffer = 0;  // trippleBufferMode = mode ^ 1
uint32_t g_modeMirror = 0;    // second copy engineSetVideoMode stores
uint32_t g_switchToHalf = 0;  // switchToHalfCounter (T0 slack in 30 mode)
uint32_t g_switchTo30 = 0;    // switchTo30Counter (missed flips in 60 mode)
uint32_t g_lfvb = 0;          // lastFrameVBlankCount: (T0 + 0x1314) / 0x2626 at frame end
uint32_t g_field = 0;         // vblankField (byte)
uint32_t g_player1 = 0;       // player 1 GameObject * (docs/game-knowledge.md section 4)
const uint8_t *g_ram = nullptr;
uint32_t g_mode = ~0u; // fullFrameMode to hold; ~0 = auto (the game's own logic)

void st32(uint8_t *ram, uint32_t a, uint32_t v) { std::memcpy(ram + a, &v, 4); }

uint32_t ld32(const uint8_t *ram, uint32_t a) { uint32_t v; std::memcpy(&v, ram + a, 4); return v; }

// FPLOG token tstep (item 42): per engine frame the AI steps the game ran, its mode, fields, T0
namespace tstep
{
bool g_on = false, g_inEnd = false;
PS2Runtime::RecompiledFunction g_aiOrig = nullptr, g_packOrig = nullptr;
uint32_t g_steps = 0, g_t0busy = 0;
uint64_t g_ticks = 0; // cumulative AI steps
FILE *g_csv = nullptr;
struct Win
{
    uint64_t t0 = 0, n = 0, sum = 0, sq = 0, eSum = 0, eSq = 0, mode30 = 0, to30 = 0, to60 = 0;
    uint64_t steps[4] = {}, vb[5] = {}, lf[4] = {}, eHist[5] = {}; // e = steps - fields, -2..2
} g_w, g_run;
struct Prev
{
    bool have = false;
    uint64_t ns = 0, vb = 0, flipVb = 0; // vb at the frame end; the vblank its flip lands on
    uint32_t mode = 0;
    uint32_t busyHist[32] = {}; // T0 busy of the last 32 frames, for the cause of a flip
    uint32_t at = 0;
} g_p;

void addWin(Win &w, uint32_t steps, uint32_t vb, uint32_t lfvb, uint32_t mode, int e)
{
    ++w.n, w.sum += steps, w.sq += uint64_t(steps) * steps, w.mode30 += mode;
    ++w.steps[std::min<uint32_t>(steps, 3)], ++w.vb[std::min<uint32_t>(vb, 4)], ++w.lf[std::min<uint32_t>(lfvb, 3)];
    ++w.eHist[std::clamp(e, -2, 2) + 2];
    w.eSum += uint64_t(int64_t(e) + 8), w.eSq += uint64_t(e * e);
}
void printWin(const char *tag, const Win &w)
{
    if (!w.n) return;
    const double n = double(w.n), m = double(w.sum) / n, sd = std::sqrt(std::max(0.0, double(w.sq) / n - m * m));
    const double em = double(w.eSum) / n - 8.0, esd = std::sqrt(std::max(0.0, double(w.eSq) / n - em * em));
    std::fprintf(stderr,
                 "[tstep] %s frames=%llu steps 1:%llu 2:%llu 3+:%llu mean=%.3f sd=%.3f | fields/frame 0:%llu 1:%llu "
                 "2:%llu 3:%llu 4+:%llu | lfvb 0:%llu 1:%llu 2:%llu 3+:%llu | steps-fields -1:%llu 0:%llu +1:%llu "
                 "other:%llu sd=%.3f | mode30=%.1f%% to30=%llu to60=%llu\n",
                 tag, (unsigned long long)w.n, (unsigned long long)w.steps[1], (unsigned long long)w.steps[2],
                 (unsigned long long)w.steps[3], m, sd, (unsigned long long)w.vb[0], (unsigned long long)w.vb[1],
                 (unsigned long long)w.vb[2], (unsigned long long)w.vb[3], (unsigned long long)w.vb[4],
                 (unsigned long long)w.lf[0], (unsigned long long)w.lf[1], (unsigned long long)w.lf[2],
                 (unsigned long long)w.lf[3], (unsigned long long)w.eHist[1], (unsigned long long)w.eHist[2],
                 (unsigned long long)w.eHist[3], (unsigned long long)(w.eHist[0] + w.eHist[4]), esd,
                 100.0 * double(w.mode30) / n, (unsigned long long)w.to30, (unsigned long long)w.to60);
}

void aiSteps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    g_aiOrig(rdram, ctx, rt);
    const uint32_t v = GPR_U32(ctx, 2);
    g_steps = v >= 3u ? 2u : v; // gameLoop clamps to 2 (0x2cf840)
}
void packDown(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    g_packOrig(rdram, ctx, rt);
    if (g_inEnd) g_t0busy = rt->memory().readIORegister(0x10000000u) & 0xFFFFu; // what 0x190aec reads
}

// At engineFrameEnd entry: the previous frame's end is settled (mode, counters, lastFrameVBlankCount)
void onFrameEnd(const uint8_t *rdram, PS2Runtime *rt)
{
    const uint64_t ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                     std::chrono::steady_clock::now().time_since_epoch()).count());
    const uint64_t vb = rt->memory().gs().vsyncTick.load(std::memory_order_relaxed);
    const uint32_t mode = ld32(rdram, g_fullFrameMode), lfvb = ld32(rdram, g_lfvb);
    const uint32_t s30 = ld32(rdram, g_switchTo30), sHalf = ld32(rdram, g_switchToHalf);
    g_ticks += g_steps;
    g_p.busyHist[g_p.at++ & 31u] = g_t0busy; // the previous frame's, read inside its engineFrameEnd
    if (g_p.have)
    {
        // this frame: steps it ran, fields its picture follows the last; lfvb, T0 are the previous frame's
        // flip at the first vblank after the frame end, one field (30 mode: two) after the previous flip
        const uint64_t flip = std::max<uint64_t>(g_p.flipVb + (mode ? 2u : 1u), vb + 1u);
        const uint32_t fields = uint32_t(flip - g_p.flipVb);
        g_p.flipVb = flip;
        const int e = int(g_steps) - int(fields);
        addWin(g_w, g_steps, fields, lfvb, mode, e);
        addWin(g_run, g_steps, fields, lfvb, mode, e);
        if (mode != g_p.mode)
        {
            uint32_t s[32];
            std::memcpy(s, g_p.busyHist, sizeof(s));
            std::sort(s, s + 32);
            (mode ? g_w.to30 : g_w.to60)++, (mode ? g_run.to30 : g_run.to60)++;
            std::fprintf(stderr, "[tstep] flip %s at vb=%llu: T0 busy %u (%.2f ms) lfvb %u; last 32 busy "
                         "min/p50/max %.2f/%.2f/%.2f ms; %s\n", mode ? "60->30" : "30->60",
                         (unsigned long long)vb, g_t0busy, g_t0busy / 576.0, lfvb, s[0] / 576.0, s[16] / 576.0,
                         s[31] / 576.0, mode ? "31 frames in a row found the flip queue free (no vblank wait)"
                                             : "T0 slack under one field summed past 0x7273");
        }
        if (g_csv)
            std::fprintf(g_csv, "%llu,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%llu\n", (unsigned long long)ns,
                         (unsigned long long)vb, fields, g_steps, mode, g_t0busy, lfvb, s30, sHalf,
                         unsigned(rdram[g_field]), (unsigned long long)g_ticks);
    }
    if (!g_w.t0) g_w.t0 = ns;
    if (ns - g_w.t0 >= 5000000000ull)
    {
        printWin("5s", g_w);
        if (g_csv) std::fflush(g_csv);
        g_w = Win{};
        g_w.t0 = ns;
    }
    if (!g_p.have) g_p.flipVb = vb + 1u;
    g_p.have = true, g_p.ns = ns, g_p.vb = vb, g_p.mode = mode;
    g_steps = 0;
}

void atExit() { printWin("run", g_run); if (g_csv) std::fclose(g_csv), g_csv = nullptr; }
} // namespace tstep

// FPLOG token gtime (item 52): guest cycles per engine frame by source, top charged guest pcs
namespace gtime
{
bool g_on = false, g_prof = false, g_pos = false;
struct Frame
{
    uint64_t gen, idle, catchUp, paceN, paceNs, vb;
};
std::vector<Frame> g_win;
uint64_t g_t0 = 0, g_lastDump = 0, g_prev[6] = {};
bool g_have = false;
constexpr uint32_t kSlots = 0x2000000u >> 2;

uint64_t nowNs()
{
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
}

void dumpTop(const char *tag, uint32_t *a, int n)
{
    std::vector<std::pair<uint32_t, uint32_t>> v; // (count, index)
    uint64_t total = 0;
    for (uint32_t i = 0; i < kSlots; ++i)
        if (a[i]) v.emplace_back(a[i], i), total += a[i];
    const int k = std::min<int>(n, int(v.size()));
    std::partial_sort(v.begin(), v.begin() + k, v.end(), std::greater<>());
    std::fprintf(stderr, "[gtime] top %s total=%llu:", tag, (unsigned long long)total);
    for (int i = 0; i < k; ++i)
        std::fprintf(stderr, " %x=%u", v[i].second << 2, v[i].first);
    std::fprintf(stderr, "\n");
    std::memset(a, 0, size_t(kSlots) * 4u);
}

void printWin()
{
    if (g_win.empty()) return;
    std::vector<uint64_t> gen;
    double idle = 0, cu = 0, pn = 0, pns = 0, vb = 0, over = 0, gsum = 0;
    uint64_t vbh[4] = {};
    for (const Frame &f : g_win)
    {
        gen.push_back(f.gen), gsum += double(f.gen), idle += double(f.idle), cu += double(f.catchUp);
        pn += double(f.paceN), pns += double(f.paceNs), vb += double(f.vb), ++vbh[std::min<uint64_t>(f.vb, 3)];
        over += f.gen > 4915200u ? 1 : 0;
    }
    std::sort(gen.begin(), gen.end());
    const double n = double(g_win.size());
    const auto pct = [&](double p) { return double(gen[size_t(p * double(gen.size() - 1))]) / 1e6; };
    std::fprintf(stderr, "[gtime] 5s frames=%zu Mcyc/frame gen mean/p50/p95/max=%.2f/%.2f/%.2f/%.2f idle=%.2f "
                 "catch=%.2f over4.9M=%.0f%% pace/frame=%.2f (%.2f ms) vb/frame=%.2f vb0/1/2/3+=%llu/%llu/%llu/%llu\n",
                 g_win.size(), gsum / n / 1e6, pct(0.5), pct(0.95), double(gen.back()) / 1e6, idle / n / 1e6,
                 cu / n / 1e6, 100.0 * over / n, pn / n, pns / n / 1e6, vb / n, (unsigned long long)vbh[0],
                 (unsigned long long)vbh[1], (unsigned long long)vbh[2], (unsigned long long)vbh[3]);
    g_win.clear();
}

// FPLOG ppos: player 1 position once a second of wall time, for game-speed checks
void logPos(const uint8_t *rdram, uint64_t ns, uint64_t vb)
{
    static uint64_t t0 = 0, next = 0, frames = 0;
    ++frames;
    if (!t0) t0 = ns;
    if (ns < next) return;
    next = (next ? next : ns) + 1000000000ull;
    uint32_t obj;
    std::memcpy(&obj, rdram + g_player1, 4);
    float p[3] = {};
    if (obj && obj < 0x2000000u - 0x20u) std::memcpy(p, rdram + obj + 0x10u, sizeof(p));
    std::fprintf(stderr, "[ppos] t=%.2f vb=%llu frames=%llu pos=%.1f,%.1f,%.1f\n", double(ns - t0) / 1e9,
                 (unsigned long long)vb, (unsigned long long)frames, p[0], p[1], p[2]);
}

void onFrameEnd(const uint8_t *rdram, PS2Runtime *rt)
{
    const uint64_t ns = nowNs(), vb = rt->memory().gs().vsyncTick.load(std::memory_order_relaxed);
    if (g_pos) logPos(rdram, ns, vb);
    if (!g_prof) return;
    const uint64_t cur[6] = {g_eeGtGen, g_eeGtIdle, g_eeGtCatch, g_eeGtPaceN, g_eeGtPaceNs, vb};
    if (g_have)
        g_win.push_back({cur[0] - g_prev[0], cur[1] - g_prev[1], cur[2] - g_prev[2], cur[3] - g_prev[3],
                         cur[4] - g_prev[4], cur[5] - g_prev[5]});
    std::memcpy(g_prev, cur, sizeof(cur));
    g_have = true;
    if (!g_t0) g_t0 = g_lastDump = ns;
    if (ns - g_t0 >= 5000000000ull) printWin(), g_t0 = ns;
    if (ns - g_lastDump >= 10000000000ull)
    {
        std::fprintf(stderr, "[gtime] window ending vb=%llu\n", (unsigned long long)vb);
        dumpTop("cyc", g_eeGtPc, 40), dumpTop("pace", g_eeGtPacePc, 12), g_lastDump = ns;
    }
}

void install()
{
    const char *f = std::getenv("HALOGEN_FPLOG");
    g_player1 = f && std::strstr(f, "ppos") ? profile::addr("player1Object") : 0u;
    g_pos = g_player1 != 0;
    if (f && std::strstr(f, "gtime"))
    {
        g_eeGtPacePc = static_cast<uint32_t *>(std::calloc(kSlots, 4));
        g_eeGtPc = static_cast<uint32_t *>(std::calloc(kSlots, 4)); // last: the scheduler checks this one
        g_prof = g_eeGtPc && g_eeGtPacePc;
    }
    g_on = g_pos || g_prof;
}
} // namespace gtime
namespace tstep
{

void install(PS2Runtime &runtime)
{
    const char *f = std::getenv("HALOGEN_FPLOG");
    if (!f || !std::strstr(f, "tstep")) return;
    // engineGetAIStepCount: 1, or lastFrameVBlankCount in 30; texturePackDown precedes the T0 read
    const uint32_t aiSteps_ = profile::addr("engineGetAIStepCount"), packDown_ = profile::addr("texturePackDown");
    if (!g_lfvb || !g_switchTo30 || !g_field || !g_fullFrameMode || !g_switchToHalf) return;
    if (!aiSteps_ || !packDown_ || !runtime.hasFunction(aiSteps_) || !runtime.hasFunction(packDown_)) return;
    g_on = true;
    g_aiOrig = runtime.lookupFunction(aiSteps_);
    runtime.registerFunction(aiSteps_, aiSteps);
    g_packOrig = runtime.lookupFunction(packDown_);
    runtime.registerFunction(packDown_, packDown);
    if (const char *p = std::getenv("HALOGEN_TSTEP_CSV"))
    {
        g_csv = std::fopen(p, "w");
        if (g_csv) std::fprintf(g_csv, "ns,vb,fields,steps,mode30,t0busy,lfvb,s30,shalf,field,ticks\n");
    }
    std::atexit(atExit);
}
} // namespace tstep

void frameEnd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (tstep::g_on && ctx->pc == g_frameEndAddr) tstep::onFrameEnd(rdram, rt);
    if (gtime::g_on && ctx->pc == g_frameEndAddr) gtime::onFrameEnd(rdram, rt);
    tstep::g_inEnd = true; // until texturePackDown; a yield inside would only blur one T0 sample
    if (g_mode != ~0u && ctx->pc == g_frameEndAddr)
    {
        st32(rdram, g_disable30, 1u);
        st32(rdram, g_fullFrameMode, g_mode);
        st32(rdram, g_tripleBuffer, g_mode ^ 1u);
        st32(rdram, g_modeMirror, g_mode);
        st32(rdram, g_switchToHalf, 0u);
        st32(rdram, g_switchTo30, 0u);
    }
    g_orig(rdram, ctx, rt);
    tstep::g_inEnd = false;
}

// Font weave: in the 60 fps (field) mode subfontPrintu draws one atlas half per field, crisp only
// on an interlaced TV. Holding the mode mirror at 1 inside the two font calls makes _fontPrintu
// draw both halves under SCANMSK, as in the 30 fps mode. HALOGEN_FONT_WEAVE=0: the game's own path.
PS2Runtime::RecompiledFunction g_fontPrintu = nullptr, g_subfontPrintu = nullptr, g_getField = nullptr;
// The mirror hold must survive a yield: when the guest function suspends at a call
// the hook's C++ frame unwinds while the function is still suspended, so the saved
// value cannot live in weaveCall's locals. Per-range state (not one shared flag)
// because _fontPrintu jals subfontPrintu at 0x173a9c/0x173b44: a shared flag would
// let the inner call restore the outer's saved value early. EE thread only.
struct MirrorHold { bool held = false; uint32_t saved = 0; };
MirrorHold g_holdFont, g_holdSubfont;
bool inFont() { return g_holdFont.held || g_holdSubfont.held; }
bool g_fieldHold = false;
uint32_t g_frameStartPacketAddr = 0; // frameStartPacket__FUibi
PS2Runtime::RecompiledFunction g_frameStartPacket = nullptr;

// Inside the woven font calls the field reads 1, the value the 30 fps mode sees there: field 0
// adds a half-atlas v offset on top of the weave's own and samples the neighbouring glyph row.
void getField(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    g_getField(rdram, ctx, rt);
    if (inFont() || g_fieldHold) SET_GPR_S32(ctx, 2, 1);
}

// Field hold (HALOGEN_FIELD_HOLD=0: off): a progressive picture shows every line of each frame, so
// the per-field placement the 60 fps mode does for an interlaced TV only makes it shake. The HUD
// drawers (textureDrawSuperColor, drawTexture, the halo, subfontPrintu: engineGetField's only
// callers) snap y to the field's row parity, and frameStartPacket adds half a line of XYOFFSET on
// field 1. Hold both at what the 30 fps mode draws: field 1 for the HUD, no half line for the 3D.
void frameStartPacket(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (g_fieldHold && ctx->pc == g_frameStartPacketAddr) SET_GPR_S32(ctx, 6, 0); // $a2: the field
    g_frameStartPacket(rdram, ctx, rt);
}

// Arms the hold on entry (resume re-entry keeps the original saved value), runs
// the function, and releases only when $ra lands outside the hooked range: a jal
// from inside sets $ra to its fallthrough (inside), so that means the function
// suspended at a call and the hold must stay until it really returns. A backedge
// yield leaves $ra outside - a harmless misclassification: the resume pc is still
// in range and re-entry re-arms.
void weaveCall(PS2Runtime::RecompiledFunction fn, MirrorHold &hold, uint32_t lo, uint32_t hi,
               uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (!hold.held)
    {
        std::memcpy(&hold.saved, rdram + g_modeMirror, 4);
        st32(rdram, g_modeMirror, 1u);
        hold.held = true;
    }
    fn(rdram, ctx, rt); // a yield returns here too; the resume pc is in the hooked range
    const uint32_t ra = GPR_U32(ctx, 31);
    if (ra >= lo && ra <= hi) return; // suspended at a call: $ra is the fallthrough
    st32(rdram, g_modeMirror, hold.saved);
    hold.held = false;
}
uint32_t g_fontLo = 0, g_fontHi = 0, g_subLo = 0, g_subHi = 0; // profile ranges, set at install
void fontPrintu(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    weaveCall(g_fontPrintu, g_holdFont, g_fontLo, g_fontHi, rdram, ctx, rt);
}
void subfontPrintu(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    weaveCall(g_subfontPrintu, g_holdSubfont, g_subLo, g_subHi, rdram, ctx, rt);
}

void installFontWeave(PS2Runtime &runtime)
{
    const char *h = std::getenv("HALOGEN_FIELD_HOLD");
    g_fieldHold = !(h && *h == '0');
    const uint32_t getField_ = profile::addr("engineGetField"), getFieldEnd = profile::addr("engineGetFieldEnd");
    const uint32_t fsp = profile::addr("frameStartPacket"), fspEnd = profile::addr("frameStartPacketEnd");
    if (!getField_ || !getFieldEnd || !fsp || !fspEnd) return;
    if (!runtime.hasFunction(getField_) || !runtime.hasFunction(fsp)) return;
    g_getField = runtime.lookupFunction(getField_);
    runtime.replaceFunctionRange(getField_, getFieldEnd, getField);
    g_frameStartPacketAddr = fsp;
    g_frameStartPacket = runtime.lookupFunction(fsp);
    runtime.replaceFunctionRange(fsp, fspEnd, frameStartPacket); // inclusive
    const char *e = std::getenv("HALOGEN_FONT_WEAVE");
    if (e && *e == '0') return;
    // _fontPrintu reads the mode mirror once, subfontPrintu twice; inclusive range ends
    const uint32_t font = profile::addr("fontPrintu"), fontEnd = profile::addr("fontPrintuEnd");
    const uint32_t sub = profile::addr("subfontPrintu"), subEnd = profile::addr("subfontPrintuEnd");
    if (!font || !fontEnd || !sub || !subEnd || !g_modeMirror) return;
    if (!runtime.hasFunction(font) || !runtime.hasFunction(sub)) return;
    g_fontPrintu = runtime.lookupFunction(font);
    g_subfontPrintu = runtime.lookupFunction(sub);
    g_fontLo = font, g_fontHi = fontEnd, g_subLo = sub, g_subHi = subEnd;
    runtime.replaceFunctionRange(font, fontEnd, fontPrintu);
    runtime.replaceFunctionRange(sub, subEnd, subfontPrintu);
}
} // namespace

int requested()
{
    static const int v = []
    {
        const char *e = std::getenv("HALOGEN_FPS_MODE");
        if (!e) return 0;
        const int n = std::atoi(e);
        return n == 60 || n == 30 ? n : 0;
    }();
    return v;
}

int vblanksPerFrame()
{
    if (!g_ram || !g_fullFrameMode) return 2;
    uint32_t v;
    std::memcpy(&v, g_ram + g_fullFrameMode, 4);
    return v ? 2 : 1;
}

void install(PS2Runtime &runtime)
{
    g_ram = runtime.memory().getRDRAM();
    g_disable30 = profile::addr("engineDisable30fps");
    g_fullFrameMode = profile::addr("fullFrameMode");
    g_tripleBuffer = profile::addr("trippleBufferMode");
    g_modeMirror = profile::addr("videoModeMirror");
    g_switchToHalf = profile::addr("switchToHalfCounter");
    g_switchTo30 = profile::addr("switchTo30Counter");
    g_lfvb = profile::addr("lastFrameVBlankCount");
    g_field = profile::addr("vblankField");
    // T0 is reset every frame (0x190ca0); a 113+ ms frame must not wrap to "slack" and pick 60 fps
    g_eeHostTimerSaturate.store(true);
    installFontWeave(runtime);
    tstep::install(runtime);
    gtime::install();
    const int want = requested();
    if (want == 0 && !tstep::g_on && !gtime::g_on) return;
    g_mode = want == 0 ? ~0u : want == 30 ? 1u : 0u;
    if (g_mode != ~0u && !(g_disable30 && g_fullFrameMode && g_tripleBuffer && g_modeMirror && g_switchToHalf &&
                           g_switchTo30))
    {
        std::fprintf(stderr, "[fpsmode] video mode words unresolved; HALOGEN_FPS_MODE ignored\n");
        g_mode = ~0u;
    }
    const uint32_t frameEndAddr = profile::addr("engineFrameEnd");
    if (!frameEndAddr)
        return; // profile entry missing (addr() logged it); HALOGEN_FPS_MODE ignored
    if (!runtime.hasFunction(frameEndAddr))
    {
        std::fprintf(stderr, "[fpsmode] engineFrameEnd 0x%x not found; HALOGEN_FPS_MODE ignored\n", frameEndAddr);
        return;
    }
    g_frameEndAddr = frameEndAddr;
    g_orig = runtime.lookupFunction(frameEndAddr);
    runtime.registerFunction(frameEndAddr, frameEnd);
    if (want) std::fprintf(stderr, "[fpsmode] HALOGEN_FPS_MODE=%d: fullFrameMode held at %u\n", want, g_mode);
}
} // namespace fpsmode
