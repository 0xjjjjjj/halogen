// Headless render main — runs the PS2 game with real GS rendering.
// Uses the Platform API for display (EGL surfaceless on Linux, Raylib on Windows/macOS).
//
// Usage: halogen-render [--max-calls N] <elf_file> [--cd-root DIR] [--mc-root DIR] [--dump-frames DIR]

#include "runtime/ps2_vu1_thread.h"
#include "halogen_grind.h"
#include "load_save.h"
#include "savestate.h"  // item 39n: --save-state/--load-state
#include "native/engine_draw.h"
#include "ps2_runtime.h"
#include "native_raster.h"
#include "runtime/ee_scheduler.h"
#include "ps2_syscalls.h"
#include "main_headless_stubs.cpp"  // non-render stubs (audio, CD, IOP, engine)
#include "platform.h"
#include "Stubs/Pad.h"  // ps2_stubs::setPadOverrideState for --pad-script
#include "halogen_padscript.h"
#include "runtime/gs/ps2_gs_psmct32.h"  // block-interleaved display-buffer decode (Method 2)
#include "runtime/gs/ps2_gs_psmct16.h"
#include "runtime/gs/gs_cpu_backend.h"

#include <iostream>
#include <iomanip>
#include <string>
#include <csignal>
#include <cstdlib>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <atomic>
#include <condition_variable>
#include "native/cave_prof.h"
#include "native/profile.h"
#include "native/fps_mode.h"
#include "native/test_godmode.h"
#include "native/draw_distance.h"
#include "native/tex_stream.h"
#include "native/water.h"
#include "native/ee_sampler.h"  // [tmp] item 39d: HALOGEN_FPLOG=samp EE sampler
#include "halogen_gs_dump.h"    // r6.39h: shared PCSX2-format GS dump writer
#include <algorithm>
#include <chrono>
#include <thread>
#include <fstream>
#include <filesystem>
#include <unistd.h>
#include <sstream>

// ---------------------------------------------------------------------------
// Globals for signal handler access
// ---------------------------------------------------------------------------
void installNativeIop(PS2Runtime &runtime);
#include "native/snd/native_sound.h"
#include "runtime/ps2_fpenv.h"
#include "runtime/ps2_prefault.h"
#include "halogen_game_module.h"
static PS2Runtime* g_runtime = nullptr;
static uint64_t g_callCount = 0;
static uint64_t g_maxCalls = 0;
static bool g_dumpFrames = false;
static std::filesystem::path g_frameDir;
static std::vector<std::pair<int, int>> g_dumpRanges;  // [tmp]
static int g_frameCount = 0;
// HALOGEN_FPLOG=1: engine frames counted at drawWaitFinished entry (0x15faa0), logged every 5 s
static std::atomic<uint64_t> g_engineFrames{0};
static PS2Runtime::RecompiledFunction g_drawWaitFinishedGen = nullptr;
static uint32_t g_fplogPc = 0; // drawWaitFinished address the hook was installed at (item 31f)
// Item 39n: savestates (--save-state FILE@EF / --load-state FILE) and the
// per-engine-frame VRAM hash used to compare a loaded run with a straight one.
static std::string g_saveStatePath;
static uint64_t g_saveStateEf = 0;
static bool g_saveStateContinue = false;
static std::string g_loadStatePath;
static halogen::savestate::LoadedFile g_loadState;
static bool g_haveLoadState = false;
static bool g_frameHashMode = false;
static uint64_t g_frameHashFrom = 0;
static uint64_t g_frameHashTo = 0;
static std::atomic<bool> g_savestateStop{false};
static int g_savestateExitCode = 0;
// Item 38: creature model draws per engine frame (Creature::draw calls), avg and max per log.
static std::atomic<uint32_t> g_creatureDraws{0};
static std::atomic<uint32_t> g_creatureMax{0};
static std::atomic<uint64_t> g_creatureSum{0};
static PS2Runtime::RecompiledFunction g_creatureDrawGen = nullptr;
static uint32_t g_creatureDrawPc = 0; // draw__8CreatureP12_modelHeaderP8_textureT1 (profile)
static void fplogCreatureDraw(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (ctx->pc == g_creatureDrawPc)
        g_creatureDraws.fetch_add(1, std::memory_order_relaxed);
    g_creatureDrawGen(rdram, ctx, rt);
}
static void fplogDrawWaitFinished(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (ctx->pc == g_fplogPc) {
        const uint64_t ef = g_engineFrames.fetch_add(1, std::memory_order_relaxed) + 1;
        const uint32_t n = g_creatureDraws.exchange(0, std::memory_order_relaxed);
        g_creatureSum.fetch_add(n, std::memory_order_relaxed);
        if (n > g_creatureMax.load(std::memory_order_relaxed))
            g_creatureMax.store(n, std::memory_order_relaxed);
        // Item 39n: hash GS VRAM once per engine frame inside the gate window;
        // stop the run after the window so both sides of a comparison end alike.
        if (g_frameHashMode) {
            if (ef >= g_frameHashFrom && ef <= g_frameHashTo) {
                if (const uint8_t *vram = rt->memory().getGSVRAM())
                    std::cerr << "[framehash] ef=" << ef << " hash=0x" << std::hex
                              << halogen::savestate::hashVram(vram, PS2_GS_VRAM_SIZE)
                              << std::dec << std::endl;
            } else if (ef > g_frameHashTo) {
                g_savestateStop.store(true, std::memory_order_relaxed);
                rt->requestStop();
            }
        }
    }
    g_drawWaitFinishedGen(rdram, ctx, rt);
}

// [tmp] Task 1 (3D pipeline): display frame number readable from vendor VIF/VU
// instrumentation; the vendor-side weak definitions are overridden by this one.
int g_vifLogFrame = 0;

// [tmp] round-2 item 4 (2026-12-21): strong side of the vendor's weak
// observe-only GS hook; see src/native_raster.cpp.
void gsNativeRasterObserve(const uint8_t *data, uint32_t sizeBytes,
                           uint32_t frame, uint32_t ofx, uint32_t ofy)
{
    halogen::native_raster::observeTransfer(data, sizeBytes, frame, ofx, ofy);
}

// [tmp] item 4 (2026-12-23): PCSX2-format GS dump writer, opt-in via
// HALOGEN_GSDUMP=path. Strong side of the vendor's weak gsGifTransferObserve
// (gs_frontend.cpp); fires once per GIF transfer from any origin. Within
// frames [kGsDumpF0,kGsDumpF1) it writes a v9 dump: magic, header, zeroed
// register state / VRAM / gif paths / internal_q / priv state prefix, then
// one Transfer packet per observed transfer and a Vsync packet on each frame
// advance that has traffic. Layout mirrors the replayer's parser
// (/mnt/c/parallel-gs/dump/gs_dump_parser.cpp): all context registers 8 B,
// register-state block 425 B at v9, priv state 8192 B. Observe-only: it
// writes no control flow back into the runtime.
namespace {
// [tmp] r5s14 (item 14): dump window from env so play-mode runs can capture a
// Kelethin stretch; defaults keep the item-4 charcreate window.
uint32_t gsDumpF0()
{
    static const uint32_t v = [] {
        const char *s = std::getenv("HALOGEN_GSDUMP_F0");
        return s ? static_cast<uint32_t>(std::strtoul(s, nullptr, 10)) : 4900u;
    }();
    return v;
}
uint32_t gsDumpF1()
{
    static const uint32_t v = [] {
        const char *s = std::getenv("HALOGEN_GSDUMP_F1");
        return s ? static_cast<uint32_t>(std::strtoul(s, nullptr, 10)) : 5600u;
    }();
    return v;
}
// r6.39h (kept tooling): sparse frame list for the GS dump writer, env
// HALOGEN_GSDUMP_FRAMES="a,b,c". When set, only transfers of the listed frames are
// written and the window [F0,F1) is ignored; a Vsync closing each listed frame is
// emitted at the first transfer of a later frame (and one closes the last listed
// frame), so a paraLLEl replay yields exactly one PNG per listed frame, in list
// order. The regress gvh stage pairs those PNGs with GPF dumps of the same stamps.
const std::vector<uint64_t> &gsDumpFrameList()
{
    static const std::vector<uint64_t> v = [] {
        std::vector<uint64_t> out;
        const char *s = std::getenv("HALOGEN_GSDUMP_FRAMES");
        if (s && *s)
        {
            const char *p = s;
            while (*p)
            {
                out.push_back(static_cast<uint32_t>(std::strtoul(p, const_cast<char **>(&p), 10)));
                if (*p == ',') ++p;
            }
            std::sort(out.begin(), out.end());
        }
        return out;
    }();
    return v;
}
halogen::host::GsDumpWriter g_sharedGsDump;
bool g_sharedGsOpen = false;

// r6.39h: the dump writer is the shared one (hosts/shared/halogen_gs_dump.cpp,
// the format the Windows host proved against paraLLEl): header + 4 MB VRAM +
// gif paths + internal_q + priv state at open, priv updates on frame change.
halogen_gs_regs gsRegsNow()
{
    halogen_gs_regs r{};
    const GSRegisters &g = g_runtime->memory().gs();
    r.pmode = g.pmode;
    r.smode1 = g.smode1;
    r.smode2 = g.smode2;
    r.srfsh = g.srfsh;
    r.synch1 = g.synch1;
    r.synch2 = g.synch2;
    r.syncv = g.syncv;
    r.dispfb1 = g.dispfb1;
    r.display1 = g.display1;
    r.dispfb2 = g.dispfb2;
    r.display2 = g.display2;
    r.extbuf = g.extbuf;
    r.extdata = g.extdata;
    r.extwrite = g.extwrite;
    r.bgcolor = g.bgcolor;
    return r;
}
} // namespace

extern int g_gsGifPath; // vendor gs_frontend.cpp: GIF path of the transfer being observed
void gsGifTransferObserve(const uint8_t *data, uint32_t sizeBytes, uint32_t frame)
{
    enginetex::feed(data, sizeBytes, 0, g_gsGifPath); // HALOGEN_GPU_DRAW textures and HUD; no-op otherwise
    static const char *path = std::getenv("HALOGEN_GSDUMP");
    if (!path)
        return;
    static std::mutex mu;
    std::lock_guard<std::mutex> lk(mu);
    const std::vector<uint64_t> &list = gsDumpFrameList();
    if (!list.empty())
    {
        if (!std::binary_search(list.begin(), list.end(), static_cast<uint64_t>(frame)))
            return; // sparse mode: the writer's own list gate is the second opinion
    }
    else if (frame < gsDumpF0() || frame >= gsDumpF1())
        return;
    halogen_gs_regs regs = gsRegsNow();
    if (!g_sharedGsOpen)
    {
        // open at the first listed transfer: priv state at open must be the
        // display registers of that frame, or paraLLEl replays it blind
        g_sharedGsDump.setFrameList(list);
        if (!g_sharedGsDump.open(path, &regs, false))
        {
            std::cerr << "[gvh] HALOGEN_GSDUMP open failed for " << path << std::dec << std::endl;
            return;
        }
        g_sharedGsOpen = true;
    }
    g_sharedGsDump.setRegs(&regs);
    int gpath = g_gsGifPath;
    if (gpath < 0 || gpath > 3)
        gpath = 0;
    g_sharedGsDump.packet(data, sizeBytes, frame, gsDumpF0(), gsDumpF1(), (uint8_t)gpath);
}
// [tmp] item 2 (2026-12-15): dispatcher-side .text draw call counters; state and
// hooks live in vendor ps2_runtime.cpp (PS2Runtime::dispatchGuestBranch).
// Counts at dispatch time keyed by target address - nothing in the function
// table is replaced, so (unlike the table wrappers) this cannot stall the run.
uint32_t Rcc2CountN();
const char *Rcc2Name(uint32_t i);
const uint32_t *Rcc2Frames();
uint32_t Rcc2FrameLo();
uint32_t Rcc2FrameSpan();
void Rcc2Dump(const char *tag);
void Rcc2ArgDump(const char *tag); // [tmp]


// Scripted pad input (--pad-script, grammar in hosts/shared/halogen_padscript.h). Button masks
// use the padman bit convention (bit set = pressed). An entry is held for its hold (default
// 40 frames), first visible at its frame number.
static std::vector<halogen::host::PadScriptEntry> g_padScript;
static uint16_t g_padHeld = 0;
static uint8_t g_padAxis[4] = {0x80, 0x80, 0x80, 0x80};

// --warp mirrors newLevel__FPc: levelName = zone, levelName[0x50] = entry (-1 default).
struct PokeEntry
{
    int frame;
    uint32_t addr;
    std::vector<uint8_t> bytes;
    bool done = false;
    bool deref = false;  // addr is "*PTR+OFF": write at (u32 at PTR) + OFF
    uint32_t off = 0;
    bool level = false;  // addr is an offset into levelName (resolved after the ELF loads)
};
static std::vector<PokeEntry> g_pokes;
static uint32_t g_levelNameAddr = 0; // levelName (profile)

static bool parsePoke(const std::string &s)
{
    const size_t c = s.find(':'), e = s.find('=');
    if (c == std::string::npos || e == std::string::npos || e < c) return false;
    PokeEntry p;
    p.frame = std::atoi(s.substr(0, c).c_str());
    std::string a = s.substr(c + 1, e - c - 1);
    if (!a.empty() && a[0] == '*') {
        p.deref = true;
        const size_t plus = a.find('+');
        if (plus != std::string::npos)
            p.off = static_cast<uint32_t>(std::strtoul(a.substr(plus + 1).c_str(), nullptr, 16));
        a = a.substr(1, plus == std::string::npos ? std::string::npos : plus - 1);
    }
    p.addr = static_cast<uint32_t>(std::strtoul(a.c_str(), nullptr, 16));
    const std::string hex = s.substr(e + 1);
    if (hex.empty() || hex.size() % 2) return false;
    for (size_t i = 0; i < hex.size(); i += 2)
        p.bytes.push_back(static_cast<uint8_t>(std::strtoul(hex.substr(i, 2).c_str(), nullptr, 16)));
    g_pokes.push_back(p);
    return true;
}

static bool parseWarp(const std::string &s)
{
    const size_t c = s.find(':');
    if (c == std::string::npos) return false;
    const int frame = std::atoi(s.substr(0, c).c_str());
    std::string zone = s.substr(c + 1);
    int entry = -1;
    const size_t c2 = zone.find(':');
    if (c2 != std::string::npos) {
        entry = std::atoi(zone.substr(c2 + 1).c_str());
        zone = zone.substr(0, c2);
    }
    if (zone.empty() || zone.size() > 0x4f) return false;
    // gameLoop polls levelName[0], so write that trigger byte last.
    g_pokes.push_back({frame, 0x50, {static_cast<uint8_t>(entry)}, false, false, 0, true});
    std::vector<uint8_t> tail(zone.begin() + 1, zone.end());
    tail.push_back(0);
    g_pokes.push_back({frame, 1, tail, false, false, 0, true});
    g_pokes.push_back({frame, 0, {static_cast<uint8_t>(zone[0])}, false, false, 0, true});
    return true;
}

// Round 5 item 5a decision (a): engine-frame mode keys the pad script to the
// GS vsyncTick (engine frames / vblanks) instead of present-loop stamps, so
// presses land at the same guest moment under any host pacing. Landmarks log
// wall time when vsyncTick crosses each requested value.
static bool g_padScriptEngine = false;
static std::vector<uint64_t> g_landmarkVblanks;
static std::vector<bool> g_landmarkFired;

// Deterministic mode (--deterministic / HALOGEN_DET): the EE thread stops at every Nth VBlankStart
// and the main loop runs exactly one present iteration (stamp, dump, pad) while the guest is frozen.
static bool g_det = false;
static uint64_t g_detEvery = 2;   // vblanks per present stamp (the free-running loop is ~30 Hz)
static std::mutex g_detMu;
static std::condition_variable g_detCv;
static uint64_t g_detPosted = 0;  // last vsyncTick the EE thread parked on
static uint64_t g_detDone = 0;    // last vsyncTick the main loop released
static bool g_detQuit = false;
static bool g_detDispatchDone = false;

void HalogenGifLogMark(unsigned long long tick); // [tmp] vendor packet-log marker
static void detVblankHook(uint64_t tick)
{
    if (tick % g_detEvery != 0)
        return;
    vu1thread::sync(vu1thread::SyncVblank); // the host reads the GS while the guest waits
    HalogenGifLogMark(tick);
    std::unique_lock<std::mutex> lock(g_detMu);
    g_detPosted = tick;
    g_detCv.notify_all();
    g_detCv.wait(lock, [tick]() { return g_detQuit || g_detDone >= tick; });
}

// ---------------------------------------------------------------------------
// CPU state dump
// ---------------------------------------------------------------------------
static const char* const kRegNames[32] = {
    "zero", "at", "v0", "v1", "a0", "a1", "a2", "a3",
    "t0",   "t1", "t2", "t3", "t4", "t5", "t6", "t7",
    "s0",   "s1", "s2", "s3", "s4", "s5", "s6", "s7",
    "t8",   "t9", "k0", "k1", "gp", "sp", "fp", "ra"
};

static void dumpCPUState(const R5900Context& ctx, const char* reason)
{
    std::cerr << "\n===== CPU STATE DUMP =====" << std::endl;
    std::cerr << "Reason: " << reason << std::endl;
    std::cerr << "PC:  0x" << std::hex << std::setfill('0') << std::setw(8) << ctx.pc << std::dec << std::endl;
    std::cerr << "Calls executed: " << std::dec << g_callCount << std::endl;
    std::cerr << "\n";
    for (int i = 0; i < 32; ++i)
    {
        uint32_t lo = static_cast<uint32_t>(_mm_extract_epi32(ctx.r[i], 0));
        uint32_t w1 = static_cast<uint32_t>(_mm_extract_epi32(ctx.r[i], 1));
        uint32_t w2 = static_cast<uint32_t>(_mm_extract_epi32(ctx.r[i], 2));
        uint32_t w3 = static_cast<uint32_t>(_mm_extract_epi32(ctx.r[i], 3));
        std::cerr << "$" << std::left << std::setfill(' ') << std::setw(5) << kRegNames[i]
                  << std::right << std::setfill('0');
        if (w1 == 0 && w2 == 0 && w3 == 0)
            std::cerr << " 0x" << std::hex << std::setw(8) << lo;
        else
            std::cerr << " 0x" << std::hex
                      << std::setw(8) << w3 << "_"
                      << std::setw(8) << w2 << "_"
                      << std::setw(8) << w1 << "_"
                      << std::setw(8) << lo;
        if (i == 29) std::cerr << "  (SP)";
        else if (i == 31) std::cerr << "  (RA)";
        else if (i == 28) std::cerr << "  (GP)";
        else if (i == 30) std::cerr << "  (FP)";
        std::cerr << std::dec << std::endl;
    }
    std::cerr << std::hex << std::setfill('0');
    std::cerr << "\nHI:  0x" << std::setw(16) << ctx.hi
              << "  LO: 0x" << std::setw(16) << ctx.lo << std::endl;
    std::cerr << "SA:  0x" << std::setw(8) << ctx.sa << std::endl;
    std::cerr << "\nCOP0 Status: 0x" << std::setw(8) << ctx.cop0_status
              << "  Cause: 0x" << std::setw(8) << ctx.cop0_cause
              << "  EPC: 0x" << std::setw(8) << ctx.cop0_epc << std::endl;
    std::cerr << "===== END CPU STATE =====" << std::dec << std::endl;
}

// ---------------------------------------------------------------------------
// Signal handler
// ---------------------------------------------------------------------------
static volatile sig_atomic_t g_signalReceived = 0;

static void signalHandler(int sig)
{
    if (g_signalReceived) _exit(128 + sig);
    g_signalReceived = 1;
    const char* sigName = "UNKNOWN";
    switch (sig) {
        case SIGINT:  sigName = "SIGINT"; break;
        case SIGTERM: sigName = "SIGTERM"; break;
        case SIGSEGV: sigName = "SIGSEGV"; break;
        case SIGABRT: sigName = "SIGABRT"; break;
        case SIGFPE:  sigName = "SIGFPE"; break;
#ifdef SIGBUS
        case SIGBUS:  sigName = "SIGBUS"; break;
#endif
    }
    std::cerr << "\n[render] FATAL: caught " << sigName << std::endl;
    if (g_runtime) {
        g_runtime->requestStop();
    }
    if (sig == SIGTERM || sig == SIGINT)
    {
        // timeout(1) / Ctrl-C: the main loop watches g_signalReceived, so the
        // clean exit runs ~GsDumpWriter and closes an open GS dump with its
        // final vsync (r6.39h). Crash signals still re-raise after the report.
        return;
    }
    eesamp::report(); // [tmp] item 39d: the report must survive a fatal-signal exit too
    signal(sig, SIG_DFL);
    raise(sig);
}

// Frame extraction helpers now live in src/core/halogen_display.cpp (shared
// with the platform-contract core, round 5 item 5) - one implementation of the
// DISPFB/DISPLAY + interlace rules for every host.
#include "halogen_display.h"
using namespace halogen::display;

// ---------------------------------------------------------------------------
// Usage
// ---------------------------------------------------------------------------
static void printUsage(const char* prog)
{
    std::cerr << "Usage: " << prog << " [options] <elf_file>\n"
              << "\nOptions:\n"
              << "  --max-calls N    Stop after N function dispatches\n"
              << "  --cd-root DIR    Set CD filesystem root directory\n"
              << "  --mc-root DIR    Directory holding mc0/ and mc1/ memory-card folders\n"
              << "  --pad-script STR Scripted pad input: FRAME:TOKENS[/HOLD][,...]; tokens\n"
              << "                         joined with '+', e.g. 600:CROSS,900:START,1000:LY=0/120.\n"
              << "                         Buttons: UP DOWN LEFT RIGHT START SELECT L1 L2 R1 R2\n"
              << "                         L3 R3 SQUARE CROSS CIRCLE TRIANGLE. Sticks: LX=v LY=v\n"
              << "                         RX=v RY=v (0-255, 0x80 centre), SUP SDOWN SLEFT SRIGHT.\n"
              << "                         Held HOLD frames (default 40), first visible at FRAME.\n"
              << "  --pad-script-engine Key --pad-script numbers to engine frames\n"
              << "                         (GS vsyncTick) instead of present-loop stamps.\n"
              << "  --landmark-vblank A,B,C Log wall time when vsyncTick reaches each A.\n"
              << "  --deterministic   Guest-cycle clock only; one stamp per 2 vblanks (env HALOGEN_DET=N).\n"
              << "  --det-every N     Deterministic mode with one stamp per N vblanks.\n"
              << "  --poke F:ADDR=HEX Write hex bytes to EE RAM at present-loop frame F;\n"
              << "                         ADDR may be *PTR+OFF (write at [PTR] + OFF).\n"
              << "  --warp F:ZONE[:ENTRY] At frame F request level ZONE (e.g. faydark1),\n"
              << "                         as the debug warp menu does (newLevel).\n"
              << "  --load-save CARD:SLOT Boot into save SLOT (0-3) of folder card CARD\n"
              << "                         (holds mc0/), run on a fresh temp copy of it;\n"
              << "                         writes sync to CARD-saved/ every 2 s and at exit.\n"
              << "  --sync-saves SRC TMP   Copy files the game wrote in TMP into SRC-saved/\n"
              << "                         (SRC is never modified) and exit.\n"
              << "  --dump-frames DIR Write each frame to PPM in this directory\n"
              << "  --save-state FILE@EF\n"
              << "                         Write the full machine state to FILE at EF engine\n"
              << "                         frames (drawWaitFinished entries); stops after the\n"
              << "                         save unless --save-continue is given.\n"
              << "  --save-continue       Keep running after --save-state wrote its file\n"
              << "  --load-state FILE     Boot directly from a --save-state file instead of\n"
              << "                         playing from the ELF entry point\n"
              << "  --frame-hash-from EF  Start of the per-engine-frame VRAM hash window\n"
              << "  --frame-hash-to EF    End (inclusive); the run stops after it\n"
              << "  --help           Show this message\n"
              << std::endl;
}

// ---------------------------------------------------------------------------
// Scripted pad input
// ---------------------------------------------------------------------------
static bool parsePadButton(const std::string &name, uint16_t &mask)
{
    static const std::pair<std::string, uint16_t> kButtons[] = {
        {"SELECT", 0x0001u}, {"L3", 0x0002u}, {"R3", 0x0004u}, {"START", 0x0008u},
        {"UP", 0x0010u}, {"RIGHT", 0x0020u}, {"DOWN", 0x0040u}, {"LEFT", 0x0080u},
        {"L2", 0x0100u}, {"R2", 0x0200u}, {"L1", 0x0400u}, {"R1", 0x0800u},
        {"TRIANGLE", 0x1000u}, {"CIRCLE", 0x2000u}, {"CROSS", 0x4000u}, {"SQUARE", 0x8000u},
    };
    std::string upper = name;
    for (char &c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    for (const auto &b : kButtons) {
        if (b.first == upper) {
            mask = b.second;
            return true;
        }
    }
    return false;
}

static bool lookupPadmanButton(const std::string &name, uint32_t &mask)
{
    uint16_t m = 0;
    if (!parsePadButton(name, m)) return false;
    mask = m;
    return true;
}

// FRAME:TOKEN[+TOKEN...][/HOLD] entries, comma-separated (hosts/shared/halogen_padscript.h).
static bool parsePadScript(const std::string &spec)
{
    std::string why;
    if (halogen::host::parsePadScript(spec, g_padScript, lookupPadmanButton, &why)) return true;
    std::cerr << "pad-script: " << (why.empty() ? "empty script" : why) << "\n";
    return false;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
int main(int argc, char* argv[])
{
#if defined(PS2X_GAME_MODULE_HOST)
    if (!halogenLoadGameModule(argv[0]))
        return 1;
#endif
    ps2fpenv::threadStart("main");
    ps2prefault::runIfEnabled();
    std::string elfPath, cdRoot, mcRootArg, frameDirStr, loadSaveCard;
    int loadSaveSlot = -1;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--sync-saves" && i + 2 < argc) {
            // Item 39f: standalone copy-back (also used by tests/test_save_sync.py):
            // mirror the temp card folder into <SRC>-saved/ and exit.
            const std::string src = argv[++i], tmp = argv[++i];
            const std::string dest = halogen::load_save::syncSaved(src, tmp);
            std::cout << "[render] sync-saves: " << (dest.empty() ? "FAILED" : dest) << std::endl;
            return dest.empty() ? 1 : 0;
        } else if (arg == "--max-calls" && i + 1 < argc) {
            g_maxCalls = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--cd-root" && i + 1 < argc) {
            cdRoot = argv[++i];
        } else if (arg == "--mc-root" && i + 1 < argc) {
            mcRootArg = argv[++i];
        } else if (arg == "--pad-script" && i + 1 < argc) {
            if (!parsePadScript(argv[++i])) {
                return 1;
            }
            std::cout << "[render] pad-script: " << g_padScript.size()
                      << " entry(ies), presses held " << halogen::host::kPadScriptDefaultHold
                      << " frames unless /HOLD is given"
                      << std::endl;
        } else if (arg == "--deterministic") {
            g_det = true;
            setenv("HALOGEN_DET", "2", 0);
        } else if (arg == "--det-every" && i + 1 < argc) {
            g_det = true;
            g_detEvery = std::max<uint64_t>(1, std::strtoull(argv[++i], nullptr, 10));
            setenv("HALOGEN_DET", std::to_string(g_detEvery).c_str(), 1);
        } else if (arg == "--poke" && i + 1 < argc) {
            if (!parsePoke(argv[++i])) {
                std::cerr << "poke: expected FRAME:ADDR=HEXBYTES" << std::endl;
                return 1;
            }
        } else if (arg == "--warp" && i + 1 < argc) {
            if (!parseWarp(argv[++i])) {
                std::cerr << "warp: expected FRAME:ZONE[:ENTRY]" << std::endl;
                return 1;
            }
            std::cout << "[render] warp: " << argv[i] << std::endl;
        } else if (arg == "--load-save" && i + 1 < argc) {
            if (!halogen::load_save::parse(argv[++i], loadSaveCard, loadSaveSlot)) {
                std::cerr << "load-save: expected CARD:SLOT with SLOT 0-3" << std::endl;
                return 1;
            }
        } else if (arg == "--pad-script-engine") {
            g_padScriptEngine = true;
            std::cout << "[render] pad-script: engine-frame mode (vsyncTick)" << std::endl;
        } else if (arg == "--landmark-vblank" && i + 1 < argc) {
            const std::string list = argv[++i];
            size_t p0 = 0;
            while (p0 <= list.size()) {
                size_t p1 = list.find(',', p0);
                const std::string tok = list.substr(p0, p1 == std::string::npos ? std::string::npos : p1 - p0);
                p0 = p1 == std::string::npos ? list.size() + 1 : p1 + 1;
                if (tok.empty()) continue;
                g_landmarkVblanks.push_back(std::strtoull(tok.c_str(), nullptr, 10));
            }
            g_landmarkFired.assign(g_landmarkVblanks.size(), false);
            std::cout << "[render] landmarks: " << g_landmarkVblanks.size() << " vblank point(s)" << std::endl;
        } else if (arg == "--dump-frames-ranges" && i + 1 < argc) {
            // [tmp] "A-B,A-B" — only write frames inside these inclusive ranges
            const std::string ranges = argv[++i];
            size_t p0 = 0;
            while (p0 <= ranges.size()) {
                size_t p1 = ranges.find(',', p0);
                std::string tok = ranges.substr(p0, p1 == std::string::npos ? std::string::npos : p1 - p0);
                p0 = p1 == std::string::npos ? ranges.size() + 1 : p1 + 1;
                auto dash = tok.find('-');
                if (dash == std::string::npos) continue;
                int a = std::atoi(tok.substr(0, dash).c_str());
                int b = std::atoi(tok.substr(dash + 1).c_str());
                g_dumpRanges.emplace_back(a, b);
            }
        } else if (arg == "--dump-frames" && i + 1 < argc) {
            g_dumpFrames = true;
            frameDirStr = argv[++i];
            g_frameDir = frameDirStr;
            std::filesystem::create_directories(g_frameDir);
        } else if (arg == "--save-state" && i + 1 < argc) {
            const std::string spec = argv[++i];
            const size_t at = spec.rfind('@');
            if (at == std::string::npos || at == 0 || at + 1 >= spec.size()) {
                std::cerr << "save-state: expected FILE@ENGINE_FRAMES" << std::endl;
                return 1;
            }
            g_saveStatePath = spec.substr(0, at);
            g_saveStateEf = std::strtoull(spec.c_str() + at + 1, nullptr, 10);
            if (g_saveStateEf == 0) {
                std::cerr << "save-state: bad engine-frame number in " << spec << std::endl;
                return 1;
            }
            std::cout << "[render] save-state: " << g_saveStatePath << " at ef " << g_saveStateEf
                      << std::endl;
        } else if (arg == "--save-continue") {
            g_saveStateContinue = true;
            std::cout << "[render] save-state: continuing after save" << std::endl;
        } else if (arg == "--load-state" && i + 1 < argc) {
            g_loadStatePath = argv[++i];
        } else if (arg == "--frame-hash-from" && i + 1 < argc) {
            g_frameHashMode = true;
            g_frameHashFrom = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--frame-hash-to" && i + 1 < argc) {
            g_frameHashMode = true;
            g_frameHashTo = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else if (arg[0] == '-') {
            std::cerr << "Unknown option: " << arg << std::endl;
            printUsage(argv[0]);
            return 1;
        } else {
            elfPath = arg;
        }
    }

    if (elfPath.empty()) {
        std::cerr << "Error: no ELF file specified" << std::endl;
        printUsage(argv[0]);
        return 1;
    }

    // Item 39n: read the savestate file up front so a bad path fails fast.
    if (!g_loadStatePath.empty()) {
        if (!halogen::savestate::loadFile(g_loadStatePath, g_loadState))
            return 1;
        g_haveLoadState = true;
        std::cout << "[render] load-state: " << g_loadStatePath << " (vsyncTick="
                  << g_loadState.saveVsyncTick << ", ef=" << g_loadState.saveEngineFrames << ")"
                  << std::endl;
    }

    // Signal handlers
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    signal(SIGSEGV, signalHandler);
    signal(SIGABRT, signalHandler);
    signal(SIGFPE, signalHandler);
#ifdef SIGBUS
    signal(SIGBUS, signalHandler);
#endif

    // Create platform
    std::cout << "[render] Initializing platform..." << std::endl;
    auto platform = createPlatform();

    // Create runtime
    PS2Runtime runtime;
    g_runtime = &runtime;

    std::cout << "[render] Initializing PS2 memory..." << std::endl;
    if (!runtime.memory().initialize()) {
        std::cerr << "[render] FATAL: failed to initialize PS2 memory" << std::endl;
        return 1;
    }

    // Item 39n: PS2Runtime::initialize() binds the core subsystems (GS, GIF arbiter,
    // vu1thread callbacks) right after memory init. Headless skipped that call, so the
    // GIF arbiter was only bound lazily by boot stubs; a --load-state run skips boot and
    // the first direct GIF_CHCR store then orphaned its chain (autoProcessTransfers false
    // -> no DMAC cause 2 -> the frame-end sema never signalled). Bind here like
    // initialize(), but only for --load-state runs: normal boots keep the lazy bind path
    // they have always used.
    if (g_haveLoadState) {
        if (!runtime.syncCoreSubsystems()) {
            std::cerr << "[render] FATAL: failed to bind core subsystems" << std::endl;
            return 1;
        }
    }

    std::cout << "[render] Loading ELF: " << elfPath << std::endl;
    if (!runtime.loadELF(elfPath)) {
        std::cerr << "[render] FATAL: failed to load ELF" << std::endl;
        return 1;
    }

    std::cout << "[render] ELF loaded. Entry: 0x" << std::hex << runtime.cpu().pc << std::dec << std::endl;
    profile::loadAndReport(elfPath.c_str()); // item 56: before any hook or override installs
    halogen::grind::install(runtime);
    g_levelNameAddr = profile::addr("levelName");
    if (loadSaveSlot >= 0) {
        halogen::load_save::install(runtime, loadSaveSlot);
        mcRootArg = halogen::load_save::copyCard(loadSaveCard);
        if (mcRootArg.empty()) return 1;
    }
    static const bool fplog = std::getenv("HALOGEN_FPLOG") != nullptr;
    // Item 39n: --save-state/--frame-hash need the engine-frame counter too.
    const bool needEngineFrames = fplog || !g_saveStatePath.empty() || g_frameHashMode;
    if (needEngineFrames) {
        const uint32_t wfAddr = profile::addr("drawWaitFinished");
        if (wfAddr && runtime.hasFunction(wfAddr))
        {
            g_drawWaitFinishedGen = runtime.lookupFunction(wfAddr);
            g_fplogPc = wfAddr;
            runtime.registerFunction(wfAddr, fplogDrawWaitFinished);
        }
    }
    if (fplog) {
        g_creatureDrawPc = profile::addr("creatureDraw");
        if (g_creatureDrawPc && runtime.hasFunction(g_creatureDrawPc)) {
            g_creatureDrawGen = runtime.lookupFunction(g_creatureDrawPc);
            runtime.registerFunction(g_creatureDrawPc, fplogCreatureDraw);
        }
    }
    enginedraw::install(runtime); // HALOGEN_ENGINE_DRAW=record; after fplog so both hooks chain
    fpsmode::install(runtime); // HALOGEN_FPS_MODE=60|30; nothing when unset
    godmode::install(runtime); // HALOGEN_TEST_GODMODE=1 / FPLOG health (item 39g)
    drawdist::install(runtime); // HALOGEN_DRAW_DISTANCE; wide by default with HALOGEN_GPU_DRAW=1
    texstream::install(runtime); // world texture streaming budget; FPLOG texstream
    nativewater::install(runtime); // HALOGEN_NATIVE_WATER; FPLOG water
    caveprof::install(runtime); // HALOGEN_CAVELOG; last, it chains over the hooks above
    runtime.gs().setHostPresentationMode(true, g_dumpFrames); // [tmp] A12 _R window only for dumps

    if (!cdRoot.empty()) {
        auto paths = PS2Runtime::getIoPaths();
        paths.cdRoot = cdRoot;
        std::cout << "[render] CD root: " << cdRoot << std::endl;
        PS2Runtime::setIoPaths(paths);
    }

    // Wire the memory-card root. --mc-root is the directory that holds the
    // mc0/ (memory card slot 1) and mc1/ (memory card slot 2) folders.
    // Without --mc-root, default to a fresh temp copy of the empty-card
    // fixture tests/fixtures/mc-empty so runs are reproducible: the repo's
    // own mc0/ may hold save data written by previous runs.
    {
        std::filesystem::path mcContainer = mcRootArg;
        if (mcContainer.empty()) {
            const std::filesystem::path cwd = std::filesystem::current_path();
            const std::vector<std::filesystem::path> candidates = {
                cwd, cwd / "..", cwd / ".." / "..", cwd / ".." / ".." / ".." };
            for (const auto &candidate : candidates) {
                std::error_code ec;
                const std::filesystem::path fixture = candidate / "tests" / "fixtures" / "mc-empty";
                if (!std::filesystem::is_directory(fixture / "mc0", ec) || ec) continue;
                const std::string tmpl =
                    (std::filesystem::temp_directory_path() / "halogen-mc-XXXXXX").string();
                std::vector<char> buf(tmpl.begin(), tmpl.end());
                    buf.push_back('\0');
                if (const char *dir = ::mkdtemp(buf.data())) {
                    std::error_code cec;
                    std::filesystem::copy(fixture, dir,
                                          std::filesystem::copy_options::recursive |
                                          std::filesystem::copy_options::skip_existing, cec);
                    // Drop .gitkeep placeholders so slot 1 is a truly empty card.
                    std::error_code rec;
                    for (auto it = std::filesystem::recursive_directory_iterator(
                             dir, std::filesystem::directory_options::skip_permission_denied, rec);
                         it != std::filesystem::recursive_directory_iterator(); it.increment(rec)) {
                        if (!rec && it->path().filename() == ".gitkeep")
                            std::filesystem::remove(it->path(), rec);
                    }
                    mcContainer = dir;
                    std::cout << "[render] MC fixture: fresh copy of " << fixture.string()
                              << " -> " << dir << std::endl;
                }
                break;
            }
            if (mcContainer.empty()) {
                std::cerr << "[render] WARNING: MC fixture tests/fixtures/mc-empty not found; "
                          << "running with no memory card" << std::endl;
            }
        }
        if (!mcContainer.empty()) {
            // getMcRootPath() uses mcRoot as the port-0 (mc0) directory and derives
            // port 1 (mc1) as a sibling, so point it at the mc0 folder itself.
            std::filesystem::path mc0 = (mcContainer / "mc0").lexically_normal();
            if (!std::filesystem::is_directory(mc0) &&
                mcContainer.filename().string() == "mc0") {
                mc0 = mcContainer.lexically_normal();
            }
            auto paths = PS2Runtime::getIoPaths();
            paths.mcRoot = mc0;
            std::cout << "[render] MC root: " << paths.mcRoot.string() << std::endl;
            PS2Runtime::setIoPaths(paths);
        }
    }

    // Set initial CPU state
    R5900Context& ctx = runtime.cpu();
    ctx.r[4] = _mm_setzero_si128();  // a0 = 0
    ctx.r[5] = _mm_setzero_si128();  // a1 = 0
    ctx.r[29] = _mm_set_epi64x(0, static_cast<int64_t>(PS2_RAM_SIZE - 0x10u));

    if (!runtime.hasFunction(ctx.pc)) {
        std::cerr << "[render] WARNING: no registered function at entry PC 0x"
                  << std::hex << ctx.pc << std::dec << std::endl;
    }

    // Apply stubs — non-render stubs only
    installNativeIop(runtime);
    std::cout << "[render] Applying non-render stubs..." << std::endl;
    auto replace_range = [&](const char *start, const char *end, PS2Runtime::RecompiledFunction func,
                             const char *name) {
        const uint32_t startAddr = profile::addr(start);
        if (!stubRange(runtime, start, end, func))
            std::cerr << "[stubs] FAILED to replace " << name
                      << " [0x" << std::hex << startAddr << "]" << std::dec << std::endl;
        else
            std::cerr << "[stubs] replaced " << name << " [0x" << std::hex << startAddr << "]" << std::dec << std::endl;
    };

    replace_range("engineCheckStack", "engineCheckStackEnd", _engineCheckStack_noop, "_engineCheckStack");
    replace_range("listCheckAllIntegrity", "listCheckAllIntegrityEnd", _listCheckAllIntegrity_noop,
                  "_listCheckAllIntegrity");
    // [r5s20-A2] audio experiment: commenting these out let real lgAudInit run
    // (bind 0x50494C42 fails, VoiceTrans drops to 0). Restored for baseline; see
    // docs/QUEUE.md item 20. The noops now log their calls ([tmp] r5s20).
    replace_range("sceSdTransToIOP", nullptr, sceSdTransToIOP_noop, "sceSdTransToIOP");
    replace_range("lgAudInit", "lgAudInitEnd", lgAudInit_noop, "lgAudInit");
    replace_range("ReferThreadStatus", nullptr, ReferThreadStatus_alive, "ReferThreadStatus");
    // No power-off thread in headless: its busy loop would starve the
    // main thread before cdInit (see main_headless_stubs.cpp).
    replace_range("PreparePowerOff", nullptr, preparePowerOff_noop, "PreparePowerOff");
    replace_range("UnpreparePowerOff", nullptr, unpreparePowerOff_noop, "UnpreparePowerOff");
    replace_range("InitialiseIopDriver", nullptr, initialiseIopDriver_noop, "InitialiseIopDriver"); // [r5s20-A2]; item 20
    replace_range("lgKbMInit", nullptr, lgKbMInit_noop, "lgKbMInit");
    replace_range("sceCdReadDvdDualInfo", nullptr, sceCdReadDvdDualInfo_noop, "sceCdReadDvdDualInfo");
    replace_range("_start", "_startEnd", start_skip_init, "_start");
    profile::reportUse();

    // main (0x2d0818) is NOT stubbed: start_skip_init hands off to the real
    // main the way _start does (a0/a1 from 0x5192C0/0x5192C4, $ra = 0x10023c),
    // so the full boot (net inits, splash screens, front end, gameLoop) runs.
    // engineInit's heap needs the CoN game override (progress.md 2026-12-10),
    // applied via game_overrides in loadElf.


    // Semaphores block normally (PS2Recomp scheduler): the game drops main to
    // priority 10 in engineInit and runs the loading bar at priority 5, so the
    // bar must WaitSema to let main run. The old headless no-block hack
    // starved main and deadlocked the loading screen.
    runtime.setMissingFunctionPolicy(PS2Runtime::MissingFunctionPolicy::Stop);

    // Initialize platform
    PlatformContext pctx;
    pctx.width = 640;
    pctx.height = 448;
    pctx.title = "Champions of Norrath [Render]";
    pctx.target_fps = 30;

    if (!platform->init(pctx)) {
        std::cerr << "[render] FATAL: platform initialization failed: " << platform->error() << std::endl;
        return 1;
    }

    // Create texture for rendering
    auto tex = platform->createTexture(640, 448);
    if (!tex) {
        std::cerr << "[render] FATAL: failed to create render texture" << std::endl;
        return 1;
    }
    platform->setTexture(tex.get());

    std::cout << "[render] Entering render loop..." << std::endl;

    auto startTime = std::chrono::steady_clock::now();

    if (eeDeterministicMode())
        g_det = true;
    if (g_det) {
        if (const char *e = std::getenv("HALOGEN_DET"); e && std::atoi(e) > 0)
            g_detEvery = static_cast<uint64_t>(std::atoi(e));
        g_eeVblankHostHook = detVblankHook;
        std::cout << "[render] deterministic mode: one stamp per " << g_detEvery
                  << " vblank(s), EE-cycle clock only" << std::endl;
    }
    // after the det hook: the sound clock chains onto it. HALOGEN_AUDIO / HALOGEN_AUDIO_WAV; off by default
    nativesound::install(runtime, nullptr, nullptr);
    // HALOGEN_GS_ASYNC=1: rasterize on a GS thread (upstream queue); never in deterministic mode
    if (!g_det && std::getenv("HALOGEN_GS_ASYNC") != nullptr) {
        auto backend = std::make_unique<GSCpuBackend>();
        backend->SetAsync(true);
        backend->SetDisplayRegisters(&runtime.memory().gs());
        runtime.gs().setRasterBackend(std::move(backend));
        std::cout << "[render] GS raster on its own thread (HALOGEN_GS_ASYNC)" << std::endl;
    }
    int detLastDumpFrame = -1;
    for (const auto &r : g_dumpRanges)
        detLastDumpFrame = std::max(detLastDumpFrame, r.second);

    uint8_t* rdram = runtime.memory().getRDRAM();
    int exitCode = 0;

    try {
        // Item 39n: --save-state FILE@EF captures the full machine state at the
        // first quiescent point after EF engine frames. The callback re-arms
        // itself until the counter reaches the target, then writes the file;
        // without --save-continue it stops the run there.
        std::function<void()> savestateArm;
        if (!g_saveStatePath.empty()) {
            savestateArm = [&runtime, &savestateArm]() {
                if (g_engineFrames.load(std::memory_order_relaxed) < g_saveStateEf) {
                    runtime.eeScheduler().requestQuiescentCallback(savestateArm);
                    return;
                }
                const uint64_t ef = g_engineFrames.load(std::memory_order_relaxed);
                const bool ok = halogen::savestate::save(runtime, g_saveStatePath, ef);
                std::cerr << "[savestate] " << (ok ? "saved" : "SAVE FAILED") << " ef=" << ef
                          << " vsyncTick="
                          << runtime.memory().gs().vsyncTick.load(std::memory_order_relaxed)
                          << " -> " << g_saveStatePath << std::endl;
                if (!ok)
                    g_savestateExitCode = 1;
                if (!g_saveStateContinue) {
                    g_savestateStop.store(true, std::memory_order_relaxed);
                    runtime.requestStop();
                }
            };
        }

        // Run EE scheduler in a thread so we can extract frames on the main thread
        std::thread dispatchThread([&]() {
            ps2fpenv::threadStart("ee");
            eesamp::attach(); // [tmp] item 39d: this thread is the EE; HALOGEN_FPLOG=samp arms it
            try {
                runtime.eeScheduler().reset(rdram, ctx);
                bool stateOk = true;
                if (g_haveLoadState) {
                    // Item 39n: replace the boot state with the saved machine
                    // state (memory, VUs, GS, kernel). This runs after reset()
                    // and before run() because EeScheduler::readState must be
                    // on the executor thread. The engine-frame counter is
                    // restored too so hash keys line up with the saving run.
                    stateOk = halogen::savestate::apply(runtime, g_loadState);
                    if (stateOk) {
                        g_engineFrames.store(g_loadState.saveEngineFrames,
                                             std::memory_order_relaxed);
                        std::cerr << "[savestate] applied " << g_loadStatePath << ": ef="
                                  << g_loadState.saveEngineFrames << " vsyncTick="
                                  << g_loadState.saveVsyncTick << std::endl;
                    }
                }
                if (!stateOk) {
                    std::cerr << "[render] FATAL: savestate apply failed; not running" << std::endl;
                    g_savestateExitCode = 1;
                    g_savestateStop.store(true, std::memory_order_relaxed);
                } else {
                    if (!g_saveStatePath.empty())
                        runtime.eeScheduler().requestQuiescentCallback(savestateArm);
                    runtime.eeScheduler().run();
                }
            } catch (const std::exception& e) {
                std::cerr << "[render] EXCEPTION in dispatch: " << e.what() << std::endl;
                dumpCPUState(ctx, e.what());
            } catch (...) {
                std::cerr << "[render] UNKNOWN EXCEPTION in dispatch" << std::endl;
                dumpCPUState(ctx, "unknown exception");
            }
            std::lock_guard<std::mutex> lock(g_detMu);
            g_detDispatchDone = true;
            g_detCv.notify_all();
        });

        // Main thread: pump frames and handle display
        bool hasFrame = false;
        uint32_t winW = 640, winH = 448;

        while (!platform->shouldClose() && !g_signalReceived) {
            // Check call limit
            if (g_maxCalls && g_callCount >= g_maxCalls) break;
            // Item 39n: save-and-stop or the frame-hash window finished.
            if (g_savestateStop.load(std::memory_order_relaxed)) break;

            // det mode: release the vblank handled last iteration, then wait for the next one.
            if (g_det) {
                std::unique_lock<std::mutex> lock(g_detMu);
                g_detDone = g_detPosted;
                g_detCv.notify_all();
                if (detLastDumpFrame >= 0 && g_frameCount > detLastDumpFrame) {
                    std::cout << "[render] deterministic mode: last dump frame written, stopping" << std::endl;
                    break;
                }
                while (!g_detDispatchDone && !g_signalReceived && g_detPosted <= g_detDone)
                    g_detCv.wait_for(lock, std::chrono::milliseconds(200));
                if (g_detDispatchDone || g_signalReceived) break;
            }

            // Round 5 item 5a decision (a): engine-frame landmarks and a pacing
            // log (t, stamp, ef) so wall-time measurements are not stamp-coupled.
            if (!g_landmarkVblanks.empty() || g_padScriptEngine) {
                const uint64_t efNow =
                    runtime.memory().gs().vsyncTick.load(std::memory_order_acquire);
                for (size_t li = 0; li < g_landmarkVblanks.size(); ++li) {
                    if (!g_landmarkFired[li] && efNow >= g_landmarkVblanks[li]) {
                        const double tSec = std::chrono::duration<double>(
                            std::chrono::steady_clock::now() - startTime).count();
                        std::cerr << "[render] landmark vblank=" << g_landmarkVblanks[li]
                                  << " ef=" << efNow << " stamp=" << g_frameCount
                                  << " t=" << tSec << " s" << std::endl;
                        g_landmarkFired[li] = true;
                    }
                }
                static uint64_t lastEfBucket = 0;
                const uint64_t bucket = efNow / 250;
                if (bucket != lastEfBucket) {
                    lastEfBucket = bucket;
                    const double tSec = std::chrono::duration<double>(
                        std::chrono::steady_clock::now() - startTime).count();
                    std::cerr << "[render] eflog ef=" << efNow << " stamp=" << g_frameCount
                              << " t=" << tSec << " s" << std::endl;
                }
            }

            if (!loadSaveCard.empty()) {
                halogen::load_save::poll(rdram, &runtime);
                // Item 39f: mirror card writes to <card>-saved/ every 2 s (final sync at exit).
                static auto lastSync = startTime;
                const auto nowSync = std::chrono::steady_clock::now();
                if (nowSync - lastSync >= std::chrono::seconds(2)) {
                    lastSync = nowSync;
                    halogen::load_save::syncSaved(loadSaveCard, mcRootArg);
                }
            }

            if (fplog) {
                static auto lastT = startTime;
                static uint64_t lastEf = 0, lastVb = 0, lastIdle = 0;
                const auto nowT = std::chrono::steady_clock::now();
                if (nowT - lastT >= std::chrono::seconds(5)) {
                    const uint64_t ef = g_engineFrames.load(std::memory_order_relaxed);
                    const uint64_t vb = runtime.memory().gs().vsyncTick.load(std::memory_order_acquire);
                    const uint64_t idle = g_eeIdleNs.load(std::memory_order_relaxed);
                    const double dt = std::chrono::duration<double>(nowT - lastT).count();
                    // busy: EE wall ms per engine frame outside scheduler waits (headroom at the cap)
                    const double busyMs = ef > lastEf ? (dt * 1e3 - (idle - lastIdle) / 1e6) / double(ef - lastEf) : 0.0;
                    std::cerr << std::dec << "[render] fplog t=" << std::chrono::duration<double>(nowT - startTime).count()
                              << " vb=" << vb << " ef=" << ef << " efps=" << (ef - lastEf) / dt
                              << " vbps=" << (vb - lastVb) / dt << " busy_ms=" << busyMs;
                    static uint64_t pfLast = 0;
                    uint64_t major = 0;
                    const uint64_t pf = ps2prefault::pageFaults(&major);
                    std::cerr << " pagefaults=+" << pf - pfLast << " major=" << major;
                    pfLast = pf;
                    if (g_creatureDrawGen) {
                        const uint64_t cs = g_creatureSum.exchange(0, std::memory_order_relaxed);
                        std::cerr << " creatures=" << (ef > lastEf ? double(cs) / double(ef - lastEf) : 0.0)
                                  << "/" << g_creatureMax.exchange(0, std::memory_order_relaxed);
                    }
                    std::cerr << std::endl;
                    lastT = nowT; lastEf = ef; lastVb = vb; lastIdle = idle;
                    ps2fpenv::report("5s", 0);
                }
            }

            // Poll dispatch progress via runtime debug state
            static int pollCounter = 0;
            if (++pollCounter % 30 == 0) {
                uint32_t dp = runtime.m_debugPc.load(std::memory_order_relaxed);
                uint32_t dr = runtime.m_debugRa.load(std::memory_order_relaxed);
                uint32_t ds = runtime.m_debugSp.load(std::memory_order_relaxed);
                if (dp != 0xFFFFFFFF) {
                    std::cerr << "[render] dispatch: PC=0x" << std::hex << std::setfill('0') << std::setw(8) << dp 
                              << " RA=0x" << dr << " SP=0x" << ds << std::dec << std::endl;
                }
            }

            // Extract and display frame
            std::vector<uint8_t> pixels;
            uint32_t fw = 0, fh = 0;
            std::vector<uint8_t> rpixels; // [tmp] item 7 A12 right-window probe
            uint32_t rw = 0, rh = 0;

            if (extractFrame(runtime, pixels, fw, fh, &rpixels, &rw, &rh)) {
                static int frameCount = 0;
                std::cerr << "[render] FRAME " << ++frameCount << " extracted: " << fw << "x" << fh 
                          << " (" << pixels.size() << " bytes)" << std::endl;
                // Debug: check pixel content
                { int nz=0, tot=pixels.size()/4; for(int i=0;i<tot;++i){uint8_t r=pixels[i*4],g=pixels[i*4+1],b=pixels[i*4+2];if(r||g||b)nz++;} std::cerr<<"[render]   non-black pixels: "<<nz<<"/"<<tot<<std::endl;}
                hasFrame = true;

                // Resize texture if resolution changed
                if ((int)fw != platform->getWidth() || (int)fh != platform->getHeight()) {
                    platform->destroyTexture(tex.get());
                    tex = platform->createTexture((int)fw, (int)fh);
                    if (!tex) break;
                    platform->setTexture(tex.get());
                    winW = fw; winH = fh;
                }

                // Convert VRAM snapshot to image if needed
                if (pixels.size() > 0 && pixels.size() != fw * fh * 4) {
                    const auto& ctxFrame = runtime.gs().getContextFrame(0);
                    uint32_t fbw = ctxFrame.fbw ? ctxFrame.fbw : (fw + 63) / 64;
                    uint8_t psm = ctxFrame.psm;
                    uint32_t fbp = ctxFrame.fbp;

                    runtime.gs().refreshDisplaySnapshot();
                    uint32_t snapSize = 0;
                    const uint8_t* snap = runtime.gs().lockDisplaySnapshot(snapSize);
                    if (snap && snapSize > 0) {
                        std::cerr << "[debug] Method2: snapSize=" << snapSize << " outW=" << 640 << " outH=" << 448 << std::endl;
                        std::vector<uint8_t> rgba;
                        if (convertVramSnapshotToRgba32(snap, snapSize, fbp, fbw, psm, fw, fh, rgba)) {
                            pixels = std::move(rgba);
                        }
                    }
                    runtime.gs().unlockDisplaySnapshot();
                }

                // Upload to texture and draw
                if (pixels.size() == fw * fh * 4) {
                    platform->uploadTexture(tex.get(), pixels.data(), (int)fw, (int)fh);

                    // Scale to fit window
                    int dstW = (int)fw * 2;
                    int dstH = (int)fh * 2;
                    int dstX = (platform->getWidth()  - dstW) / 2;
                    int dstY = (platform->getHeight() - dstH) / 2;

                    platform->beginFrame();
                    platform->clearBackground(0, 0, 0, 255);
                    platform->drawTexture(tex.get(), (int)fw, (int)fh, dstX, dstY, dstW, dstH);

                    // Status text
                    std::ostringstream oss;
                    oss << "Calls: " << g_callCount;
                    platform->drawText(oss.str().c_str(), 10, 10, 16, 255, 255, 255, 255);

                    platform->endFrame();

                    // Number the rendered frame (frame N == frame_NNNNNN.ppm).
                    const int frameNum = g_frameCount++;
                    g_vifLogFrame = frameNum;  // [tmp] Task 1
                    // [tmp] round-2 item 4: native rasteriser PNG for the stamp
                    // that just completed, next to the GS output.
                    {
                        std::string nrDir = g_frameDir.empty() ? std::string("/tmp/nr") : g_frameDir.string();
                        if (g_frameDir.empty())
                            std::filesystem::create_directories(nrDir);
                        // [tmp] item 4: the GS DMA thread lags Present by up
                        // to ~2 frames, so flush the stamp two back; its record
                        // set is then complete, matching the capture hook's.
                        halogen::native_raster::endFrame(
                            frameNum > 2 ? (uint32_t)(frameNum - 2) : 0,
                            nrDir.c_str());
                    }
                    // [tmp] round-2 item 2 (2026-12-21): one raw 4 MiB GS VRAM
                    // dump during charcreate, so the walkway texture (located
                    // offline from the GSCAPTEX log) can be decoded without a
                    // second run. Assets are uploaded at level load and stay.
                    // [tmp] round 5 item 2 (clean tree): VRAM snapshots are opt-in (HALOGEN_VRAMSNAP=1);
                    // they wrote 4 MiB to /tmp on every run by default.
                    static const bool vramSnapOn = std::getenv("HALOGEN_VRAMSNAP") != nullptr;
                    if (vramSnapOn && frameNum >= 4950 && frameNum <= 6200)
                    {
                        // [tmp] item 8 A2: two dumps - f4950 (early) and f6150
                        // (late), so texels/CLUTs can be matched to the packet
                        // window instead of one frozen snapshot.
                        static bool i7VramDone = false;
                        static bool i38VramLateDone = false;
                        const uint8_t *vramDump = runtime.memory().getGSVRAM();
                        bool want = (!i7VramDone && frameNum >= 4950) ||
                                    (!i38VramLateDone && frameNum >= 6150);
                        if (want && vramDump != nullptr)
                        {
                            const char *path = frameNum < 6100
                                ? "/tmp/i7_vram.bin" : "/tmp/i38_vram_late.bin";
                            if (frameNum < 6100)
                                i7VramDone = true;
                            else
                                i38VramLateDone = true;
                            if (FILE *vf = fopen(path, "wb"))
                            {
                                fwrite(vramDump, 1,
                                       4u * 1024u * 1024u, vf);
                                fclose(vf);
                                std::cerr << "[tmp] I7VRAM f=" << frameNum
                                          << " dumped 4MiB -> " << path
                                          << std::endl;
                            }
                        }
                    }
                    // [tmp] r5s14 A4 (item 14): one 4 MiB VRAM snapshot at a chosen
                    // play-mode frame (HALOGEN_R5S14_VRAMF=<frame>), so the Kelethin
                    // texture pages the flat-grey fills sample (tbp0 13440-15492) can be
                    // decoded against a dumped frame. Writes once per process.
                    static const int r5s14VramF = [] {
                        const char *f = std::getenv("HALOGEN_R5S14_VRAMF");
                        return f ? std::atoi(f) : -1;
                    }();
                    static bool r5s14VramDone = false;
                    if (vramSnapOn && !r5s14VramDone && r5s14VramF >= 0 &&
                        frameNum == r5s14VramF)
                    {
                        const uint8_t *r5s14Snap = runtime.memory().getGSVRAM();
                        if (r5s14Snap != nullptr)
                        {
                            std::ostringstream vp;
                            vp << "/tmp/r5s14_vram_f" << frameNum << ".bin";
                            if (FILE *vf = fopen(vp.str().c_str(), "wb"))
                            {
                                fwrite(r5s14Snap, 1, 4u * 1024u * 1024u, vf);
                                fclose(vf);
                                r5s14VramDone = true;
                                std::cerr << "[tmp] r5s14 VRAM f=" << frameNum
                                          << " dumped 4MiB -> " << vp.str()
                                          << std::endl;
                            }
                        }
                    }
                    // [tmp] round-2 item 8 A3: periodic 4 MiB VRAM snapshots so
                    // offline decoders can use the VRAM state AT each packet's
                    // frame (texture/CLUT streaming churns pages between frames;
                    // item 8 A2). Every 15 host frames in 4900-6200.
                    // [tmp] round-3 item 2 A15: window moved pre-fade (3600-5000,
                    // every 30) to observe pages 280/350 during live charcreate.
                    // [tmp] r6a item 3 (2026-12-23): window moved to just after
                    // the charcreate fade, every 5 frames, so pages 280/350 can be
                    // decoded across a compositor burst frame (i3a2: bursts at
                    // f5212/f5495 left the displayed page essentially unchanged).
                    if (vramSnapOn && frameNum >= 5180 && frameNum <= 5560 &&
                        (frameNum % 5) == 0)
                    {
                        std::filesystem::create_directories("/tmp/i39_vram_r6a");
                        std::ostringstream vp;
                        vp << "/tmp/i39_vram_r6a/f_" << std::setfill('0')
                           << std::setw(6) << frameNum << ".bin";
                        const uint8_t *snap = runtime.memory().getGSVRAM();
                        if (snap != nullptr)
                            if (FILE *vf = fopen(vp.str().c_str(), "wb"))
                            {
                                fwrite(snap, 1, 4u * 1024u * 1024u, vf);
                                fclose(vf);
                            }
                    }
                    // [tmp] item 2 (2026-12-15): per-frame .text draw counts from the
                    // dispatcher counters (ps2_runtime.cpp). Row N fills during frame
                    // N's guest execution, so the line for f=N is printed one late.
                    const int emitF = frameNum - 1;
#if AGRESSIVE_LOGS
                    ps2_log::set_trace_current_frame(emitF); // [tmp] r3z42: frame-gated function trace
#endif
                    // [tmp] r3j (round 3 item 3): host heartbeat + timestamps on
                    // RCC2 rows, HALOGEN_R3J=1, so IRQ/sema/engine-frame events
                    // share one steady_clock timeline.
                    const bool r3jOn = []() { static const bool b = std::getenv("HALOGEN_R3J") != nullptr; return b; }();
                    const long long r3jUs = []() {
                        return std::chrono::duration_cast<std::chrono::microseconds>(
                                   std::chrono::steady_clock::now().time_since_epoch()).count();
                    }();
                    if (r3jOn && frameNum >= 4700 && frameNum <= 5750 && (frameNum % 8) == 0)
                        std::cerr << "[tmp] r3j HB f=" << frameNum << " us=" << r3jUs << std::endl;
                    const uint32_t r2n = Rcc2CountN();
                    const uint32_t r2lo = Rcc2FrameLo();
                    const uint32_t r2span = Rcc2FrameSpan();
                    if (static_cast<uint32_t>(emitF) >= r2lo &&
                        static_cast<uint32_t>(emitF) < r2lo + r2span)
                    {
                        std::ostringstream rcc;
                        if (r3jOn)
                            rcc << "[tmp] RCC2 us=" << r3jUs;
                        rcc << " f=" << emitF;
                        const uint32_t *row =
                            &Rcc2Frames()[(emitF - (int)r2lo) * (int)r2n];
                        for (uint32_t i = 0; i < r2n; ++i)
                            rcc << ' ' << Rcc2Name(i) << '=' << row[i];
                        std::cerr << rcc.str() << std::endl;
                    }
                    // [tmp] r3x (round 3 item 3): sample the vblank gate byte and
                    // sema ids the engine waits/signals on, once per 128 host frames.
                    if (frameNum >= 4800 && frameNum <= 5700 && (frameNum % 16) == 0)
                    {
                        const uint8_t *rd = runtime.memory().getRDRAM();
                        uint32_t semA = 0, semB = 0;
                        static const uint32_t aA = profile::addr("vblankSemaA"), aB = profile::addr("vblankSemaB");
                        static const uint32_t aG = profile::addr("vblankGate");
                        std::memcpy(&semA, rd + aA, 4);
                        std::memcpy(&semB, rd + aB, 4);
                        std::cerr << "[tmp] r3x f=" << frameNum
                                  << " vblankGate=" << (int)rd[aG]
                                  << " semaA=" << semA << " semaB=" << semB;
                        for (int t = 0; t < 3; ++t)
                        {
                            const GuestThread *th = runtime.eeScheduler().thread(t);
                            if (th != nullptr)
                                std::cerr << " thr" << t << "=st" << (int)th->status
                                          << ",pc0x" << std::hex << th->context.pc;
                        }
                        std::cerr << std::dec << std::endl;
                    }
                    if (frameNum == 5200 || frameNum == 5800)
                    {
                        Rcc2Dump(frameNum == 5200 ? "snap5200" : "snap5800");
                        Rcc2ArgDump(frameNum == 5200 ? "a5200" : "a5800"); // [tmp]
                    }
                    // [tmp] Task1: log what the guest's pad reads see, per frame.
                    if (!g_padScript.empty()) {
                        static uint32_t prevRc0 = 0, prevRc1 = 0;
                        static uint16_t prevHeld = 0xFFFF;
                        ps2_stubs::PadDebugSnapshot ps = ps2_stubs::getPadDebugSnapshot();
                        const uint32_t rc0 = ps.ports[0][0].readCount;
                        const uint32_t rc1 = ps.ports[1][0].readCount;
                        const bool newRead0 = rc0 != prevRc0;
                        const bool newRead1 = rc1 != prevRc1;
                        const bool heldChanged = g_padHeld != prevHeld;
                        if (newRead0 || newRead1 || heldChanged || frameNum % 100 == 0) {
                            const uint16_t btn0 = static_cast<uint16_t>(ps.ports[0][0].lastData[2] | (ps.ports[0][0].lastData[3] << 8));
                            const uint16_t btn1 = static_cast<uint16_t>(ps.ports[1][0].lastData[2] | (ps.ports[1][0].lastData[3] << 8));
                            std::cerr << "[tmp] pad f=" << frameNum
                                      << " held=0x" << std::hex << std::setw(4) << std::setfill('0') << g_padHeld << std::dec
                                      << " lx=" << (int)ps.overrideLx << " ly=" << (int)ps.overrideLy
                                      << " rc0=" << rc0 << (newRead0 ? " new" : "")
                                      << " btn0=0x" << std::hex << std::setw(4) << std::setfill('0') << btn0 << std::dec
                                      << " rc1=" << rc1 << (newRead1 ? " new" : "")
                                      << " btn1=0x" << std::hex << std::setw(4) << std::setfill('0') << btn1 << std::dec
                                      << std::endl;
                        }
                        prevRc0 = rc0;
                        prevRc1 = rc1;
                        prevHeld = g_padHeld;
                    }

                    // Dump frames if requested
                    bool inRange = true;  // [tmp]
                    if (!g_dumpRanges.empty()) {
                        inRange = false;
                        for (const auto &r : g_dumpRanges)
                            if (frameNum >= r.first && frameNum <= r.second) { inRange = true; break; }
                    }
                    // HALOGEN_GPU_DRAW_DUMP_AT: scanouts of the presents around the GPU dumps
                    const int gpuWin = enginedraw::gpuDumpWindow();
                    if (gpuWin == 1) {
                        inRange = true;
                        std::cerr << "[gpudump] scan present=" << frameNum << std::endl;
                    }
                    if (gpuWin == 2) {
                        std::cout << "[render] GPU dump window done, stopping" << std::endl;
                        break;
                    }
                    if (g_dumpFrames && inRange) {
                        std::string dirStr = g_frameDir.string();
                        while (dirStr.size() > 1 && dirStr.back() == '/') dirStr.pop_back();
                        std::ostringstream fpath;
                        fpath << dirStr << "/frame_" << std::setfill('0') << std::setw(6)
                              << frameNum << ".ppm";
                        // Null platform GL readback is empty headless; write the extracted frame.
                        if (FILE* ppm = std::fopen(fpath.str().c_str(), "wb")) {
                            std::fprintf(ppm, "P6\n%u %u\n255\n", fw, fh);
                            for (size_t i = 0; i + 3 < pixels.size(); i += 4)
                                std::fwrite(&pixels[i], 1, 3, ppm);
                            std::fclose(ppm);
                        }
                        if (g_padScriptEngine) // map present stamps to the script's vsyncTick
                            std::cerr << "[render] dump f=" << frameNum << " vb="
                                      << runtime.memory().gs().vsyncTick.load(std::memory_order_acquire)
                                      << " ef=" << g_engineFrames.load(std::memory_order_relaxed) << std::endl;
                        // [tmp] round-2 item 7 A12: the FBP columns right of the
                        // 640 clamp, same frame; does the village live out there?
                        // CopyFrameToHostRgba fills full 640x512 rows; use the first rh.
                        if (rw != 0 && rh != 0 && rpixels.size() >= (size_t)rw * rh * 4) {
                            // [tmp] item 5a: a 1280-wide right buffer is the full
                            // scene dump (frame_N_S.ppm), not the window probe.
                            const char *sfx = (rw == 1280u) ? "_S.ppm" : "_R.ppm";
                            std::ostringstream rpath;
                            rpath << dirStr << "/frame_" << std::setfill('0') << std::setw(6)
                                  << frameNum << sfx;
                            if (FILE* rpm = std::fopen(rpath.str().c_str(), "wb")) {
                                std::fprintf(rpm, "P6\n%u %u\n255\n", rw, rh);
                                for (size_t i = 0; i + 3 < rpixels.size(); i += 4)
                                    std::fwrite(&rpixels[i], 1, 3, rpm);
                                std::fclose(rpm);
                            }
                        }
                    }

                    if (g_levelNameAddr) {
                        static std::string lastLevel = "?";
                        const char *ln = reinterpret_cast<const char *>(
                            runtime.memory().getRDRAM() + g_levelNameAddr);
                        const std::string cur(ln, strnlen(ln, 0x50));
                        if (cur != lastLevel) {
                            std::cerr << "[render] levelName f=" << frameNum << " '" << cur
                                      << "'" << std::endl;
                            lastLevel = cur;
                        }
                    }
                    for (PokeEntry &p : g_pokes) {
                        if (p.done || frameNum < p.frame) continue;
                        p.done = true;
                        uint8_t *ram = runtime.memory().getRDRAM();
                        uint32_t dst = p.level ? g_levelNameAddr + p.addr : p.addr;
                        if (p.level && !g_levelNameAddr) continue;
                        if (p.deref) {
                            uint32_t ptr = 0;
                            std::memcpy(&ptr, ram + (p.addr & 0x1FFFFFCu), 4);
                            dst = ptr + p.off;
                        }
                        for (size_t k = 0; k < p.bytes.size(); ++k)
                            ram[(dst + k) & 0x1FFFFFFu] = p.bytes[k];
                        std::cerr << "[render] poke f=" << frameNum << " addr=0x" << std::hex
                                  << dst << std::dec << " n=" << p.bytes.size() << std::endl;
                    }

                    // Apply scripted pad input for the next frame: an entry is first visible at
                    // its frame and held for its hold. Engine-frame mode keys to vsyncTick and
                    // survives ef jumps between pump iterations (turbo pacing).
                    if (!g_padScript.empty()) {
                        const uint64_t now = g_padScriptEngine
                            ? runtime.memory().gs().vsyncTick.load(std::memory_order_acquire)
                            : static_cast<uint64_t>(frameNum) + 1;
                        const char *tag = g_padScriptEngine ? "pad-script(ef): vblank " : "pad-script: frame ";
                        const halogen::host::PadScriptState st = halogen::host::padScriptAdvance(
                            g_padScript, now, [&](const halogen::host::PadScriptEntry &e, bool pressed) {
                                if (!pressed) return;
                                std::cerr << "[render] " << tag << e.frame << " press mask=0x" << std::hex
                                          << std::setw(4) << std::setfill('0') << e.mask << std::dec;
                                if (e.axisSet) {
                                    static const char *kAx[] = {"LX", "LY", "RX", "RY"};
                                    for (int i = 0; i < 4; ++i)
                                        if (e.axisSet & (1u << i)) std::cerr << " " << kAx[i] << "=" << int(e.axis[i]);
                                }
                                std::cerr << " now=" << now << " (held " << e.hold << ")" << std::endl;
                            });
                        g_padHeld = static_cast<uint16_t>(st.buttons);
                        for (int i = 0; i < 4; ++i) g_padAxis[i] = st.axis[i];
                        // Active-low mask: pressed bits are cleared.
                        ps2_stubs::setPadOverrideState(static_cast<uint16_t>(0xFFFFu & ~g_padHeld),
                                                       g_padAxis[0], g_padAxis[1], g_padAxis[2], g_padAxis[3]);
                    }
                }
            } else {
                // No frame yet — show black with status text
                platform->beginFrame();
                platform->clearBackground(0, 0, 0, 255);
                platform->drawText("No frame yet...", 200, 200, 20, 128, 128, 128, 255);
                std::ostringstream oss;
                oss << "Calls: " << g_callCount;
                platform->drawText(oss.str().c_str(), 10, 10, 16, 255, 255, 255, 255);
                platform->endFrame();
            }

            if (!g_det)
                platform->waitForFrame();
        }

        {
            std::lock_guard<std::mutex> lock(g_detMu);
            g_detQuit = true;
            g_detCv.notify_all();
        }
        runtime.requestStop();
        dispatchThread.join();
        ps2fpenv::report("end", 25);

        // Item 39f: authoritative save copy-back once the game has stopped writing.
        if (!loadSaveCard.empty()) halogen::load_save::syncSaved(loadSaveCard, mcRootArg);

        // [tmp] item 2 (2026-12-15): final dispatcher-counter dump (only reached
        // if the run ends before the timeout).
        eesamp::report(); // [tmp] item 39d: stop the sampler and print the top functions
        Rcc2Dump("join");
        Rcc2ArgDump("join"); // [tmp]

    } catch (const std::exception& e) {
        std::cerr << "[render] EXCEPTION: " << e.what() << std::endl;
        dumpCPUState(ctx, e.what());
        exitCode = 1;
    } catch (...) {
        std::cerr << "[render] UNKNOWN EXCEPTION" << std::endl;
        dumpCPUState(ctx, "unknown exception");
        exitCode = 1;
    }

    // Cleanup
    platform->destroyTexture(tex.get());
    platform->shutdown();

    // Summary
    auto endTime = std::chrono::steady_clock::now();
    auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count();

    std::cout << "\n[render] === Summary ===" << std::endl;
    std::cout << "[render] Total calls:  " << g_callCount << std::endl;
    std::cout << "[render] Elapsed:      " << elapsedMs << " ms" << std::endl;
    if (elapsedMs > 0) {
        double cps = static_cast<double>(g_callCount) / (static_cast<double>(elapsedMs) / 1000.0);
        std::cout << "[render] Throughput:   " << std::fixed << std::setprecision(0) << cps << " calls/sec" << std::endl;
    }
    std::cout << "[render] Final PC:     0x" << std::hex << std::setfill('0') << std::setw(8)
              << ctx.pc << std::dec << std::endl;

    g_runtime = nullptr;
    return exitCode != 0 ? exitCode : g_savestateExitCode;
}
