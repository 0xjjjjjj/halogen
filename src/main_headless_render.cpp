// Headless render main — runs the PS2 game with real GS rendering.
// Uses the Platform API for display (EGL surfaceless on Linux, Raylib on Windows/macOS).
//
// Usage: halogen-render [--max-calls N] <elf_file> [--cd-root DIR] [--mc-root DIR] [--dump-frames DIR]

#include "ps2_runtime.h"
#include "native_raster.h"
#include "runtime/ee_scheduler.h"
#include "ps2_syscalls.h"
#include "main_headless_stubs.cpp"  // non-render stubs (audio, CD, IOP, engine)
#include "platform.h"
#include "Stubs/Pad.h"  // ps2_stubs::setPadOverrideState for --pad-script
#include "runtime/gs/ps2_gs_psmct32.h"  // block-interleaved display-buffer decode (Method 2)
#include "runtime/gs/ps2_gs_psmct16.h"

#include <iostream>
#include <iomanip>
#include <string>
#include <csignal>
#include <cstdlib>
#include <cctype>
#include <chrono>
#include <thread>
#include <fstream>
#include <filesystem>
#include <unistd.h>
#include <sstream>

// ---------------------------------------------------------------------------
// Globals for signal handler access
// ---------------------------------------------------------------------------
static PS2Runtime* g_runtime = nullptr;
static uint64_t g_callCount = 0;
static uint64_t g_maxCalls = 0;
static bool g_dumpFrames = false;
static std::filesystem::path g_frameDir;
static std::vector<std::pair<int, int>> g_dumpRanges;  // [tmp]
static int g_frameCount = 0;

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


// Scripted pad input (--pad-script "FRAME:BUTTONS,..."). Button masks use the
// padman bit convention (bit set = pressed). A press is held for
// kPadScriptHoldFrames frames, first visible at its frame number.
struct PadScriptEntry
{
    int frame;
    uint16_t mask;
};
static std::vector<PadScriptEntry> g_padScript;
static uint16_t g_padHeld = 0;
static const int kPadScriptHoldFrames = 40;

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
    signal(sig, SIG_DFL);
    raise(sig);
}

// ---------------------------------------------------------------------------
// Frame extraction helpers
// ---------------------------------------------------------------------------
// In interlaced (field) display mode the GS reads two fields out of one
// display window: the shown FBP holds only the current field (224 rows at
// 640x448i) and the lower half of the window spills into the adjacent
// double buffer, i.e. the previous field. Reading the full display height
// therefore shows the screen twice (bottom half one frame stale). Capture
// must read just the field rows from the displayed FBP and line-double.
struct FieldCollapse
{
    bool active = false;
    uint32_t fieldRows = 0u;
};

static FieldCollapse fieldCollapseFor(const GSRegisters& r)
{
    FieldCollapse fc;
    const bool crt1 = (r.pmode & 0x1ull) != 0ull;
    const bool crt2 = (r.pmode & 0x2ull) != 0ull;
    if (!crt1 && !crt2) return fc;
    if ((r.smode2 & 0x1ull) == 0ull) return fc;  // not interlaced

    const uint64_t a = crt2 ? r.dispfb2 : r.dispfb1;  // shown buffer
    const uint32_t fbw = static_cast<uint32_t>((a >> 9u) & 0x3Fu);
    const uint8_t psm  = static_cast<uint8_t>((a >> 15u) & 0x1Fu);
    if (fbw == 0u || psm != GS_PSM_CT32) return fc;

    // Each interlaced field is half the display: DH/2 + 1 (224 rows for
    // dh 446). Derived from the partner FBP instead, the rule breaks the
    // moment the game moves the partner buffer (it does, to FBP 29, a few
    // minutes into the menu screens).
    const uint64_t disp = crt2 ? r.display2 : r.display1;
    const uint32_t dh = static_cast<uint32_t>((disp >> 44u) & 0x7FFu) + 1u;
    fc.fieldRows = (dh >> 1u) + 1u;
    if (fc.fieldRows == 0u) return fc;
    fc.active = true;
    return fc;
}

// Line-double the top fieldRows of a w x (>= fieldRows) RGBA32 buffer into a
// w x (fieldRows * 2) buffer, replacing px and reporting the new height.
static void lineDoubleField(std::vector<uint8_t>& px, uint32_t w, uint32_t fieldRows,
                            uint32_t& outH)
{
    const size_t rowBytes = static_cast<size_t>(w) * 4u;
    std::vector<uint8_t> out(static_cast<size_t>(fieldRows) * 2u * rowBytes, 0u);
    for (uint32_t y = 0u; y < fieldRows; ++y)
    {
        const uint8_t* src = px.data() + static_cast<size_t>(y) * rowBytes;
        std::memcpy(out.data() + static_cast<size_t>(2u * y) * rowBytes, src, rowBytes);
        std::memcpy(out.data() + static_cast<size_t>(2u * y + 1u) * rowBytes, src, rowBytes);
    }
    px.swap(out);
    outH = fieldRows * 2u;
}

// Decode the on-screen region named by the GS DISPFB/DISPLAY registers from a
// raw (block-interleaved) VRAM snapshot into linear RGBA32. The CPU backend
// presents from this same buffer (Method 1), so a Method-2 fallback decodes it
// the same way instead of dumping the raw linear snapshot, which reads the
// block-interleaved local memory as if it were a framebuffer.
static bool decodeDisplayBuffer(PS2Runtime& runtime, const uint8_t* vram, uint32_t vramSize,
                                std::vector<uint8_t>& outPixels, uint32_t& outW, uint32_t& outH)
{
    if (!vram || vramSize == 0) return false;

    const GSRegisters& gsRegs = runtime.memory().gs();
    const bool crt1Enabled = (gsRegs.pmode & 0x1ull) != 0ull;
    const bool crt2Enabled = (gsRegs.pmode & 0x2ull) != 0ull;
    const bool useCrt2 = !crt1Enabled && crt2Enabled;
    const uint64_t dispfb  = useCrt2 ? gsRegs.dispfb2  : gsRegs.dispfb1;
    const uint64_t display = useCrt2 ? gsRegs.display2 : gsRegs.display1;

    const uint32_t fbp = static_cast<uint32_t>(dispfb & 0x1FFu);
    uint32_t fbw = static_cast<uint32_t>((dispfb >> 9) & 0x3Fu);
    const uint8_t psm = static_cast<uint8_t>((dispfb >> 15) & 0x1Fu);
    const uint32_t originX = static_cast<uint32_t>((dispfb >> 32) & 0x7FFu);
    const uint32_t originY = static_cast<uint32_t>((dispfb >> 43) & 0x7FFu);

    const uint32_t magh = static_cast<uint32_t>((display >> 23) & 0x0Fu);
    uint32_t width  = (static_cast<uint32_t>((display >> 32) & 0x0FFFu) + 1u) / (magh + 1u);
    uint32_t height = static_cast<uint32_t>((display >> 44) & 0x07FFu) + 1u;
    static uint32_t s_lastW = 640u, s_lastH = 447u;
    if (width < 64u || height < 64u) { width = s_lastW; height = s_lastH; }
    width  = std::min<uint32_t>(width, 640u);
    height = std::min<uint32_t>(height, 448u);

    const FieldCollapse fc = fieldCollapseFor(gsRegs);
    const uint32_t decodeH = fc.active ? fc.fieldRows : height;

    outW = width; outH = height;
    outPixels.assign(width * decodeH * 4u, 0u);
    if (psm != GS_PSM_CT32 && psm != GS_PSM_CT16)
        return true;  // unsupported PSM: black frame, not garbage

    if (fbw == 0u) fbw = (width + 63u) / 64u;
    const uint32_t baseBlock = fbp << 5u;  // DISPFB page -> local-memory block

    for (uint32_t y = 0; y < decodeH; ++y)
    {
        uint8_t* row = outPixels.data() + y * width * 4u;
        for (uint32_t x = 0; x < width; ++x)
        {
            uint8_t* dst = row + x * 4u;
            const uint32_t sx = originX + x;
            const uint32_t sy = originY + y;
            if (psm == GS_PSM_CT32)
            {
                const uint32_t off = GSPSMCT32::addrPSMCT32(baseBlock, fbw, sx, sy);
                if (off + 3u >= vramSize) { dst[3] = 255u; continue; }
                dst[0] = vram[off];
                dst[1] = vram[off + 1u];
                dst[2] = vram[off + 2u];
                dst[3] = vram[off + 3u];
            }
            else  // GS_PSM_CT16 (5-5-5-1)
            {
                const uint32_t off = GSPSMCT16::addrPSMCT16(baseBlock, fbw, sx, sy);
                if (off + 1u >= vramSize) { dst[3] = 255u; continue; }
                const uint32_t color = static_cast<uint32_t>(vram[off]) |
                                       (static_cast<uint32_t>(vram[off + 1u]) << 8u);
                const uint32_t r = color & 31u;
                const uint32_t g = (color >> 5u) & 31u;
                const uint32_t b = (color >> 10u) & 31u;
                dst[0] = static_cast<uint8_t>((r << 3u) | (r >> 2u));
                dst[1] = static_cast<uint8_t>((g << 3u) | (g >> 2u));
                dst[2] = static_cast<uint8_t>((b << 3u) | (b >> 2u));
                dst[3] = 255u;
            }
        }
    }
    if (fc.active)
        lineDoubleField(outPixels, width, fc.fieldRows, outH);
    s_lastW = width; s_lastH = height;
    return true;
}

static bool extractFrame(PS2Runtime& runtime, std::vector<uint8_t>& outPixels,
                         uint32_t& outW, uint32_t& outH,
                         std::vector<uint8_t>* outRight = nullptr,
                         uint32_t* outRightW = nullptr, uint32_t* outRightH = nullptr)
{
    // Method 1: Use host presentation frame (handles CRT1/CRT2 merging, field deinterlace)
    runtime.gs().latchHostPresentationFrame();
    if (runtime.gs().copyLatchedHostPresentationFrame(outPixels, outW, outH)) {
        // [tmp] round-2 item 7 A12: FBP columns [640,1280) probe window.
        if (outRight && outRightW && outRightH)
        {
            runtime.gs().copyLatchedHostPresentationRightFrame(*outRight, *outRightW, *outRightH);
            static bool a12Logged = false;
            if (!a12Logged)
            {
                a12Logged = true;
                std::cerr << "[tmp] A12 right window: " << *outRightW << "x" << *outRightH
                          << " size=" << outRight->size() << std::endl;
            }
        }
        {
            const FieldCollapse fc = fieldCollapseFor(runtime.memory().gs());
            if (fc.active && outH >= fc.fieldRows)
                lineDoubleField(outPixels, outW, fc.fieldRows, outH);
        }
        std::cerr << "[debug] copyLatched returned true: " << outW << "x" << outH << " size=" << outPixels.size() << std::endl;
        // Debug: check if the frame has any non-zero content
        static int debugCount = 0;
        if (debugCount++ < 10) {
            uint32_t nz = 0;
            for (size_t i = 0; i < outPixels.size(); i += 4) {
                if (outPixels[i] != 0 || outPixels[i+1] != 0 || outPixels[i+2] != 0) nz++;
            }
            const auto snap = runtime.gs().getDebugSnapshot();
            std::cerr << "[debug] FRAME " << debugCount << ": " << outW << "x" << outH 
                      << " nonZeroPixels=" << nz << "/" << (outPixels.size()/4)
                      << " hasHostFrame=" << snap.hasHostPresentationFrame
                      << " displayFbp=" << snap.hostPresentationDisplayFbp
                      << " sourceFbp=" << snap.hostPresentationSourceFbp
                      << " preferred=" << snap.hasPreferredDisplaySource
                      << " ctx0.fbp=" << snap.ctx[0].frame.fbp
                      << " ctx1.fbp=" << snap.ctx[1].frame.fbp
                      << " ctx0.psm=" << (int)snap.ctx[0].frame.psm
                      << " ctx1.psm=" << (int)snap.ctx[1].frame.psm
                      << " ctx0.fbw=" << snap.ctx[0].frame.fbw
                      << " ctx1.fbw=" << snap.ctx[1].frame.fbw
                      << std::endl;
        }
        return true;
    }

    // Method 2: the CRT is off (or the presentation was empty), so Method 1
    // has nothing to hand back. Decode the buffer the GS DISPFB/DISPLAY
    // registers still name, block-interleaved, so the dump shows the actual
    // frame content instead of a raw linear VRAM copy.
    runtime.gs().refreshDisplaySnapshot();
    uint32_t snapSize = 0;
    const uint8_t* snap = runtime.gs().lockDisplaySnapshot(snapSize);
    if (snap && snapSize > 0) {
        std::cerr << "[debug] Method2: decoding display buffer, snapSize=" << snapSize << std::endl;
        const bool ok = decodeDisplayBuffer(runtime, snap, snapSize, outPixels, outW, outH);
        runtime.gs().unlockDisplaySnapshot();
        return ok;
    }
    runtime.gs().unlockDisplaySnapshot();

    return false;
}

// Convert a block-interleaved PS2 VRAM snapshot to linear RGBA32.
static bool convertVramSnapshotToRgba32(const uint8_t* vram, uint32_t vramSize,
                                         uint32_t fbp, uint32_t fbw, uint8_t psm,
                                         uint32_t width, uint32_t height,
                                         std::vector<uint8_t>& outRgba)
{
    if (!vram || vramSize == 0) return false;
    outRgba.resize(width * height * 4);

    const uint32_t baseBytes = fbp * 8192u;
    const uint32_t strideBytes = fbw * 64u * 2u;

    if (psm == 2 /* GS_PSM_CT16 */) {
        for (uint32_t y = 0; y < height && y * 2 * fbw * 64 < vramSize; ++y) {
            uint8_t* dstRow = outRgba.data() + y * width * 4;
            for (uint32_t x = 0; x < width; ++x) {
                const uint32_t srcOff = baseBytes + (y * strideBytes) + (x * 2);
                if (srcOff + 1 >= vramSize) break;
                uint16_t pixel = 0;
                std::memcpy(&pixel, vram + srcOff, sizeof(pixel));
                uint32_t r = pixel & 31u;
                uint32_t g = (pixel >> 5) & 31u;
                uint32_t b = (pixel >> 10) & 31u;
                dstRow[x * 4 + 0] = static_cast<uint8_t>((r << 3) | (r >> 2));
                dstRow[x * 4 + 1] = static_cast<uint8_t>((g << 3) | (g >> 2));
                dstRow[x * 4 + 2] = static_cast<uint8_t>((b << 3) | (b >> 2));
                dstRow[x * 4 + 3] = 255;
            }
        }
        return true;
    }

    if (psm == 0 /* GS_PSM_CT32 */) {
        for (uint32_t y = 0; y < height && y * 4 * fbw * 64 < vramSize; ++y) {
            uint8_t* dstRow = outRgba.data() + y * width * 4;
            for (uint32_t x = 0; x < width; ++x) {
                const uint32_t srcOff = baseBytes + (y * strideBytes / 2) + (x * 4);
                if (srcOff + 3 >= vramSize) break;
                dstRow[x * 4 + 0] = vram[srcOff + 0];
                dstRow[x * 4 + 1] = vram[srcOff + 1];
                dstRow[x * 4 + 2] = vram[srcOff + 2];
                dstRow[x * 4 + 3] = vram[srcOff + 3];
            }
        }
        return true;
    }

    std::fill(outRgba.begin(), outRgba.end(), 0);
    return false;
}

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
              << "  --pad-script STR Scripted pad presses: FRAME:BUTTONS[,FRAME:BUTTONS...];\n"
              << "                         buttons joined with '+', e.g. 600:CROSS,900:START.\n"
              << "                         Buttons: UP DOWN LEFT RIGHT START SELECT L1 L2 R1 R2\n"
              << "                         L3 R3 SQUARE CROSS CIRCLE TRIANGLE. Each press is\n"
              << "                         held 10 frames, first visible at its frame number.\n"
              << "  --dump-frames DIR Write each frame to PPM in this directory\n"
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

// "600:CROSS,900:START" — comma-separated FRAME:BUTTONS entries; BUTTONS may
// combine several names with '+'. Each press is held for kPadScriptHoldFrames
// frames and is first visible at its frame number (the PPM frame_NNNNNN.ppm
// of the same number shows it).
static bool parsePadScript(const std::string &spec)
{
    size_t pos = 0;
    bool any = false;
    while (pos < spec.size()) {
        size_t comma = spec.find(',', pos);
        std::string entry = spec.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
        pos = comma == std::string::npos ? spec.size() : comma + 1;
        // trim surrounding spaces
        while (!entry.empty() && entry.front() == ' ') entry.erase(entry.begin());
        while (!entry.empty() && entry.back() == ' ') entry.pop_back();
        if (entry.empty()) continue;
        const size_t colon = entry.find(':');
        if (colon == std::string::npos) {
            std::cerr << "pad-script: missing ':' in entry " << entry << "\n";
            return false;
        }
        const int frame = static_cast<int>(std::strtol(entry.substr(0, colon).c_str(), nullptr, 10));
        if (frame < 0) {
            std::cerr << "pad-script: negative frame in entry " << entry << "\n";
            return false;
        }
        uint16_t mask = 0;
        size_t bpos = colon + 1;
        while (bpos <= entry.size()) {
            size_t plus = entry.find('+', bpos);
            std::string btn = entry.substr(bpos, plus == std::string::npos ? std::string::npos : plus - bpos);
            bpos = plus == std::string::npos ? entry.size() + 1 : plus + 1;
            if (btn.empty()) continue;
            uint16_t bit = 0;
            if (!parsePadButton(btn, bit)) {
                std::cerr << "pad-script: unknown button " << btn << "\n";
                return false;
            }
            mask |= bit;
        }
        if (mask == 0) {
            std::cerr << "pad-script: no buttons in entry " << entry << "\n";
            return false;
        }
        g_padScript.push_back({frame, mask});
        any = true;
    }
    return any;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
int main(int argc, char* argv[])
{
    std::string elfPath, cdRoot, mcRootArg, frameDirStr;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--max-calls" && i + 1 < argc) {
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
                      << " entry(ies), presses held " << kPadScriptHoldFrames << " frames"
                      << std::endl;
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

    // Signal handlers
    signal(SIGINT, signalHandler);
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

    std::cout << "[render] Loading ELF: " << elfPath << std::endl;
    if (!runtime.loadELF(elfPath)) {
        std::cerr << "[render] FATAL: failed to load ELF" << std::endl;
        return 1;
    }

    std::cout << "[render] ELF loaded. Entry: 0x" << std::hex << runtime.cpu().pc << std::dec << std::endl;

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
    std::cout << "[render] Applying non-render stubs..." << std::endl;
    auto replace_range = [&](uint32_t startAddr, uint32_t endAddr,
                              PS2Runtime::RecompiledFunction func, const char* name) {
        if (!runtime.replaceFunctionRange(startAddr, endAddr, func))
            std::cerr << "[stubs] FAILED to replace " << name
                      << " [0x" << std::hex << startAddr << "]" << std::dec << std::endl;
        else
            std::cerr << "[stubs] replaced " << name << " [0x" << std::hex << startAddr << "]" << std::dec << std::endl;
    };

    replace_range(0x191310u, 0x19136cu, _engineCheckStack_noop, "_engineCheckStack");
    replace_range(0x194158u, 0x1942b8u, _listCheckAllIntegrity_noop, "_listCheckAllIntegrity");
    replace_range(0x2e03d0u, 0x2e03d0u, sceSdTransToIOP_noop, "sceSdTransToIOP");
    replace_range(0x2e9098u, 0x2e9548u, lgAudInit_noop, "lgAudInit");
    replace_range(0x2d4fe0u, 0x2d4fe0u, ReferThreadStatus_alive, "ReferThreadStatus");
    // No power-off thread in headless: its busy loop would starve the
    // main thread before cdInit (see main_headless_stubs.cpp).
    replace_range(0x2cc230u, 0x2cc230u, preparePowerOff_noop, "PreparePowerOff");
    replace_range(0x2cc2c0u, 0x2cc2c0u, unpreparePowerOff_noop, "UnpreparePowerOff");
    replace_range(0x2e8898u, 0x2e8898u, initialiseIopDriver_noop, "InitialiseIopDriver");
    replace_range(0x2e6ed0u, 0x2e6ed0u, lgKbMInit_noop, "lgKbMInit");
    replace_range(0x2e3d90u, 0x2e3d90u, sceCdReadDvdDualInfo_noop, "sceCdReadDvdDualInfo");
    replace_range(0x100008u, 0x100244u, start_skip_init, "_start");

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

    uint8_t* rdram = runtime.memory().getRDRAM();
    int exitCode = 0;

    try {
        // Run EE scheduler in a thread so we can extract frames on the main thread
        std::thread dispatchThread([&]() {
            try {
                runtime.eeScheduler().reset(rdram, ctx);
                runtime.eeScheduler().run();
            } catch (const std::exception& e) {
                std::cerr << "[render] EXCEPTION in dispatch: " << e.what() << std::endl;
                dumpCPUState(ctx, e.what());
            } catch (...) {
                std::cerr << "[render] UNKNOWN EXCEPTION in dispatch" << std::endl;
                dumpCPUState(ctx, "unknown exception");
            }
        });

        // Main thread: pump frames and handle display
        bool hasFrame = false;
        uint32_t winW = 640, winH = 448;

        while (!platform->shouldClose() && !g_signalReceived) {
            // Check call limit
            if (g_maxCalls && g_callCount >= g_maxCalls) break;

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
                        std::memcpy(&semA, rd + 0x486a5c, 4);
                        std::memcpy(&semB, rd + 0x486a60, 4);
                        std::cerr << "[tmp] r3x f=" << frameNum
                                  << " vblankGate=" << (int)rd[0x486a64]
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

                    // Apply scripted pad input for the next frame: entry F is
                    // held for kPadScriptHoldFrames frames, first visible at F.
                    if (!g_padScript.empty()) {
                        const int nextFrame = frameNum + 1;
                        for (const PadScriptEntry &e : g_padScript) {
                            if (e.frame == nextFrame) {
                                g_padHeld |= e.mask;
                                std::cerr << "[render] pad-script: frame " << e.frame
                                          << " press mask=0x" << std::hex << e.mask << std::dec
                                          << " (held " << kPadScriptHoldFrames << " frames)" << std::endl;
                            } else if (e.frame + kPadScriptHoldFrames == nextFrame) {
                                g_padHeld &= ~e.mask;
                            }
                        }
                        // Active-low mask: pressed bits are cleared; sticks centered.
                        ps2_stubs::setPadOverrideState(
                            static_cast<uint16_t>(0xFFFFu & ~g_padHeld), 0x80, 0x80, 0x80, 0x80);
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

            platform->waitForFrame();
        }

        runtime.requestStop();
        dispatchThread.join();

        // [tmp] item 2 (2026-12-15): final dispatcher-counter dump (only reached
        // if the run ends before the timeout).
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
    return exitCode;
}
