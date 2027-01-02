// Windows host: paraLLEl-GS behind the halogen platform contract.
//
// Two modes:
//   window   - SDL2 + Vulkan swapchain; every core present drives one
//              GSInterface::vsync() and blits the scanout to the backbuffer.
//              A live SDL game controller drives the pad (first controller
//              wins); presents are paced at --fps (default 60 Hz).
//   --png-dir D - offscreen: headless Vulkan device, no window; scanouts of
//              presents in --png-frames A-B are written as D/frame_N_H.png
//              (same stamps as the reference host, so halogen-score works).
//   --gs-dump P - no GPU needed: the core's GS stream is written as a PCSX2
//              v9 dump for an external paraLLEl-GS renderer (the owner's
//              parallel-gs-replayer.exe on the 4090, driven by winbridge).
//              WSL's Vulkan drivers cannot run paraLLEl (Dozen has no 8-bit
//              storage, lavapipe reports subgroup size 8), so this is the mode
//              that produces pictures from a Linux sandbox.

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_vulkan.h>

#include "context.hpp"
#include "device.hpp"
#include "wsi.hpp"
#include "command_buffer.hpp"
#include "image.hpp"
#include "thread_id.hpp"

#include "gs_interface.hpp"

#include "draw_distance.h"
#include "vu_world.h"
#include "ee_sampler.h"
#include "frame_pacer.h"
#include "runtime/ps2_fpenv.h"
#include "runtime/ps2_prefault.h"
#include "vblank_clock.h"
#include "frame_stats.h"
#include "gpu_draw.h"
#include "halogen_gs_dump.h"
#include "halogen_padscript.h"
#include "halogen_platform.h"
#include "platform.h"  // item 39i: OS-specific bits (timers, mem, env, exe path)

#include <atomic>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif
#include "halogen_game_module.h"

using namespace Vulkan;
using namespace ParallelGS;

#ifdef HALOGEN_PGO_GEN
extern "C" void __gcov_dump(void); // libgcov (item 43 instrumented build)
#endif

extern std::atomic<int64_t> g_eeHostVblankPeriodNs; // vendor EeScheduler: host-clock vblank period
extern std::atomic<int64_t> g_eeVblankNextNs;       // vendor EeScheduler: next vblank deadline (steady ns)
extern std::atomic<uint64_t> g_eeVblankLateNs, g_eeVblankCount, g_eePaceOverNs, g_eePaceWaits;
extern std::atomic<uint64_t> g_ipuMacroblocks; // vendor ps2_ipu.cpp: PSS movie macroblocks decoded

namespace {

struct WinHost
{
    GSInterface *iface = nullptr;      // null in dump mode
    halogen::host::GsDumpWriter dump;  // used in --gs-dump mode
    std::string dumpPath;
    uint32_t dumpLo = 4900, dumpHi = 5600;
    std::vector<halogen::host::PadScriptEntry> padScript;
    bool padScriptEngine = false;              // key the script to engine frames, not presents
    halogen::host::PadScriptState padHeld;     // what the script holds now
    std::atomic<uint64_t> vsyncs{0};
    std::mutex scanoutMutex;
    ScanoutResult latestScanout;
    bool haveScanout = false;
    // Live controllers (SDL game controller API), opened at startup and
    // rescanned every 120 steps so hot-plug works without extra events.
    std::vector<SDL_GameController *> controllers;
    int joystickCount = -1;
    // gs_transfer arrives on the core's EE thread; vsync runs on the host thread.
    std::mutex gsMutex;
    // Default: the EE thread only appends to gsQueue (path, size, bytes) and the host thread feeds
    // paraLLEl, so a long vsync never stalls the guest. HALOGEN_WINHOST_GSLOCK=1: the old direct path.
    bool directGs = false;
    std::mutex queueMutex;
    std::vector<uint8_t> gsQueue;
    // Backpressure: the EE waits (bounded) while gsQueue holds more than queueCap bytes, so a GPU
    // slower than the guest slows the guest instead of growing an unbounded backlog (frozen picture).
    std::condition_variable queueDrained;
    size_t queueCap = 24u << 20;
    // Feed thread (HALOGEN_WINHOST_GSLOCK=3; default is the host thread at each step): drains gsQueue
    // into paraLLEl while the host thread steps, sleeps and presents. gsMutex orders it with vsync.
    std::thread feeder;
    std::atomic<bool> feedStop{false};
    std::atomic<bool> hostWants{false}; // std::mutex is unfair: the feeder steps aside for the host
    // Present stamps, as the reference host counts them (pad script keys on these).
    std::atomic<uint64_t> transfers{0};
    // HALOGEN_FPLOG profile, EE thread side: ns spent in gs_transfer (lock wait, then gif_transfer).
    bool profile = false;
    std::atomic<uint64_t> gsWaitNs{0}, gsWorkNs{0};
    // fplog feed split: packets fed, bytes, and packets over 0.5 ms (GPU waits inside paraLLEl)
    uint64_t feedPackets = 0, feedBytes = 0, feedSlow = 0, feedSlowNs = 0, feedImage = 0, feedImageNs = 0;
    uint64_t lastPresent = ~0ull;
    bool newPresent = false;
    // paraLLEl idle (the Vulkan picture is shown): fed with no drawing kicks (enginetex::forwardCompact),
    // so its state, VRAM uploads, CLUTs and transfers stay current but it draws nothing.
    std::atomic<bool> pgsIdle{false};
    // Over the cap the producer feeds paraLLEl itself (HALOGEN_WINHOST_SELFDRAIN=0: only waits, 200 ms)
    bool selfDrain = true;
    std::atomic<uint64_t> capWaits{0}, selfDrains{0};
    // GSLOCK 4 (default): the feeder alone feeds paraLLEl; vsyncs are queued in the stream
    bool queuedVsync = false;
    bool feedTiming = false; // FPLOG token feedtime: time each fed packet (slow= and image_ms=)
    Device *device = nullptr; // the feeder advances the frame context after each queued vsync
    std::mutex vsyncMutex;
    std::condition_variable vsyncCv;
    uint64_t vsyncDone = 0; // the newest present the feeder scanned out, plus one
    uint64_t feedYields = 0;
    // HALOGEN_FEEDREC=PATH,A,B: paraLLEl's state at present A, then the fed stream through B
    FILE *recFile = nullptr;
    uint64_t recFrom = 0, recTo = 0;
    int recState = 0; // 0 waiting, 1 recording, 2 done
};

constexpr uint32_t kFeedRecMagic = 0x52464748u; // "HGFR"
constexpr uint32_t kVramBytes = 4u << 20;

constexpr uint32_t kVsyncMark = 0xffffffffu; // gsQueue record path: a queued vsync (VsyncRec)
struct VsyncRec
{
    halogen_gs_regs regs;
    uint64_t frame;
};

WinHost *g_host = nullptr;
bool drainGsLocked(WinHost &host, std::unique_lock<std::mutex> *yieldLock = nullptr);
void doVsync(GSInterface &iface, const halogen_gs_regs &regs, WinHost &host);

void onGsTransfer(void *user, uint8_t path, const uint8_t *data, uint32_t size,
                  uint64_t frame)
{
    auto *host = static_cast<WinHost *>(user);
    if (!data || !size)
    { // the core's EE thread announces itself before its transfers move to the tap worker
        eesamp::attach(true);
        return;
    }
    if (host->transfers.fetch_add(1, std::memory_order_relaxed) == 0) eesamp::attach();
    if (host->iface && !host->directGs)
    {
        using clk = std::chrono::steady_clock;
        const auto t0 = clk::now();
        std::unique_lock<std::mutex> lk(host->queueMutex);
        const auto under = [host] { return host->gsQueue.size() <= host->queueCap; };
        if (host->queueCap && !under())
        {
            host->capWaits.fetch_add(1, std::memory_order_relaxed);
            if (!host->selfDrain) // old: 200 ms bound, the host thread drains
                host->queueDrained.wait_for(lk, std::chrono::milliseconds(200), under);
            // The host thread may be waiting on a GS lock this thread holds: after 20 ms, feed paraLLEl here
            while (host->selfDrain && !under() && !host->queueDrained.wait_for(lk, std::chrono::milliseconds(20), under))
            {
                lk.unlock();
                {
                    std::unique_lock<std::mutex> gl(host->gsMutex, std::try_to_lock);
                    if (gl.owns_lock())
                    {
                        static thread_local bool registered = false; // Granite: index 0, gsMutex serializes
                        if (!registered) Util::register_thread_index(0), registered = true;
                        drainGsLocked(*host);
                        host->selfDrains.fetch_add(1, std::memory_order_relaxed);
                    }
                }
                lk.lock();
            }
        }
        const auto t1 = clk::now();
        std::vector<uint8_t> &q = host->gsQueue;
        const uint32_t hdr[2] = {path, size};
        const auto *h = reinterpret_cast<const uint8_t *>(hdr);
        q.insert(q.end(), h, h + 8);
        q.insert(q.end(), data, data + size);
        if (host->profile)
        {
            const auto t2 = clk::now();
            host->gsWaitNs.fetch_add(uint64_t((t1 - t0).count()), std::memory_order_relaxed);
            host->gsWorkNs.fetch_add(uint64_t((t2 - t1).count()), std::memory_order_relaxed);
            ftstat::add(ftstat::GsQueueWaitNs, uint64_t((t1 - t0).count()));
            ftstat::add(ftstat::GsBytes, size);
        }
    }
    else if (host->iface && host->profile)
    {
        using clk = std::chrono::steady_clock;
        const auto t0 = clk::now();
        std::lock_guard<std::mutex> lk(host->gsMutex);
        const auto t1 = clk::now();
        host->iface->gif_transfer(path, data, size);
        const auto t2 = clk::now();
        host->gsWaitNs.fetch_add(uint64_t((t1 - t0).count()), std::memory_order_relaxed);
        host->gsWorkNs.fetch_add(uint64_t((t2 - t1).count()), std::memory_order_relaxed);
    }
    else if (host->iface)
    {
        std::lock_guard<std::mutex> lk(host->gsMutex);
        host->iface->gif_transfer(path, data, size);
    }
    else
        host->dump.packet(data, size, static_cast<uint32_t>(frame), host->dumpLo,
                          host->dumpHi);
}

// Feed what the EE queued so far, in order. Caller holds gsMutex; yieldLock lends it to the host
bool drainGsLocked(WinHost &host, std::unique_lock<std::mutex> *yieldLock)
{
    thread_local std::vector<uint8_t> d;
    {
        std::lock_guard<std::mutex> lk(host.queueMutex);
        d.swap(host.gsQueue);
    }
    host.queueDrained.notify_all();
    if (d.empty())
        return false;
    using clk = std::chrono::steady_clock;
    for (size_t off = 0; off + 8 <= d.size();)
    {
        uint32_t hdr[2];
        std::memcpy(hdr, d.data() + off, 8);
        if (yieldLock && host.hostWants.load(std::memory_order_acquire))
        {
            yieldLock->unlock();
            while (host.hostWants.load(std::memory_order_acquire))
                std::this_thread::yield();
            yieldLock->lock();
            ++host.feedYields;
        }
        if (host.recState == 1)
            std::fwrite(d.data() + off, 1, 8 + hdr[1], host.recFile);
        if (hdr[0] == kVsyncMark)
        {
            VsyncRec rec;
            std::memcpy(&rec, d.data() + off + 8, sizeof(rec));
            doVsync(*host.iface, rec.regs, host);
            {
                std::lock_guard<std::mutex> lk(host.vsyncMutex);
                host.vsyncDone = rec.frame + 1;
            }
            host.vsyncCv.notify_all();
            if (yieldLock && host.device) // paraLLEl just flushed: no command buffer of it is open
                host.device->next_frame_context();
            if (host.recFile && host.recState == 0 && rec.frame + 1 >= host.recFrom)
            { // snapshot: VRAM, registers, GIF paths, then the records that follow
                const uint32_t h[2] = {kFeedRecMagic, kVramBytes};
                std::fwrite(h, 4, 2, host.recFile);
                std::fwrite(host.iface->map_vram_read(0, kVramBytes), 1, kVramBytes, host.recFile);
                std::fwrite(&host.iface->get_register_state(), 1, sizeof(RegisterState), host.recFile);
                for (uint32_t i = 0; i < 4; ++i)
                    std::fwrite(&host.iface->get_gif_path(i), 1, sizeof(GIFPath), host.recFile);
                host.recState = 1;
                std::fprintf(stderr, "[feedrec] recording from present %llu\n", (unsigned long long)rec.frame + 1);
            }
            else if (host.recState == 1 && rec.frame >= host.recTo)
            {
                std::fclose(host.recFile);
                host.recFile = nullptr;
                host.recState = 2;
                std::fprintf(stderr, "[feedrec] done at present %llu\n", (unsigned long long)rec.frame);
            }
        }
        else if (host.profile && !host.feedTiming)
        { // counts only: two clock reads a packet cost the feeder ~1% (FPLOG token feedtime: timed)
            host.iface->gif_transfer(hdr[0], d.data() + off + 8, hdr[1]);
            ++host.feedPackets;
            host.feedBytes += hdr[1];
        }
        else if (host.profile)
        {
            const auto t0 = clk::now();
            host.iface->gif_transfer(hdr[0], d.data() + off + 8, hdr[1]);
            const uint64_t ns = uint64_t((clk::now() - t0).count());
            uint64_t tag = 0;
            if (hdr[1] >= 8) std::memcpy(&tag, d.data() + off + 8, 8);
            ++host.feedPackets;
            host.feedBytes += hdr[1];
            if (((tag >> 58) & 3u) == 2u) { ++host.feedImage; host.feedImageNs += ns; } // FLG = IMAGE
            if (ns > 500000)
            {
                ++host.feedSlow;
                host.feedSlowNs += ns;
                static int shown = 0;
                if (shown++ < 24) // what stalls: the packet's first qwords (GIF tag, first A+D)
                {
                    uint64_t q[4] = {};
                    std::memcpy(q, d.data() + off + 8, std::min<uint32_t>(hdr[1], 32));
                    std::fprintf(stderr, "[windows-host] slow packet path=%u size=%u ms=%.2f q0=%016llx %016llx"
                                 " q1=%016llx %016llx\n", hdr[0], hdr[1], ns / 1e6, (unsigned long long)q[1],
                                 (unsigned long long)q[0], (unsigned long long)q[3], (unsigned long long)q[2]);
                }
            }
        }
        else
            host.iface->gif_transfer(hdr[0], d.data() + off + 8, hdr[1]);
        off += 8 + hdr[1];
    }
    d.clear();
    return true;
}

void feedLoop(WinHost &host)
{
    Util::register_thread_index(0); // shares index 0 with the host thread; gsMutex serializes them
    eesamp::attachHost();
    while (!host.feedStop.load(std::memory_order_relaxed))
    {
        if (host.hostWants.load(std::memory_order_acquire))
        {
            std::this_thread::yield();
            continue;
        }
        bool fed;
        {
            std::unique_lock<std::mutex> gsLock(host.gsMutex);
            fed = drainGsLocked(host, host.queuedVsync ? &gsLock : nullptr);
        }
        if (!fed)
            std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
}

// The scanout needs the guest's current display registers; the core hands them
// over through halogen_core_gs_regs on the same core handle the steps use. Caller holds gsMutex.
void doVsync(GSInterface &iface, const halogen_gs_regs &regs, WinHost &host)
{
    uint8_t priv[8192];
    std::memset(priv, 0, sizeof(priv));
    const uint64_t slots[15] = {regs.pmode,   regs.smode1, regs.smode2, regs.srfsh,
                                regs.synch1,  regs.synch2, regs.syncv,  regs.dispfb1,
                                regs.display1, regs.dispfb2, regs.display2, regs.extbuf,
                                regs.extdata, regs.extwrite, regs.bgcolor};
    for (int i = 0; i < 15; ++i)
        std::memcpy(priv + 16 * i, &slots[i], 8);
    // Same presentation mapping as the dump writer: paraLLEl only knows a few
    // video formats, and CoN's SMODE1=0 decodes to none of them.
    const uint32_t cmod = static_cast<uint32_t>(regs.smode1 >> 13) & 3u;
    const uint32_t lc = static_cast<uint32_t>(regs.smode1 >> 3) & 0x7fu;
    const bool interlaced = (regs.smode2 & 1u) != 0u;
    const bool known = (lc == 32u && (cmod == 2u || cmod == 3u || (cmod == 0u && !interlaced))) ||
                       (lc == 22u && cmod == 0u);
    if (!known)
    {
        const uint64_t smode1 = (2ull << 13) | (32ull << 3);
        std::memcpy(priv + 16, &smode1, 8);
    }
    std::memcpy(&iface.get_priv_register_state(), priv, sizeof(PrivRegisterState));
    iface.flush();
    if (host.pgsIdle.load(std::memory_order_relaxed))
        return; // idle: no scanout (nothing shows it); the flush still submits the uploads

    VSyncInfo info = {};
    // The core's field hold (fps_mode.cpp, on unless HALOGEN_FIELD_HOLD=0) draws every frame as the
    // same field, so the phase stays 0; alternating it then bobs the picture half a line per scanout.
    // Without the hold it alternates so the deinterlacer weaves both fields; HALOGEN_PGS_PHASE=0: 0.
    static const bool alternate = [] {
        const char *e = std::getenv("HALOGEN_PGS_PHASE");
        const char *h = std::getenv("HALOGEN_FIELD_HOLD");
        return !(e && *e == '0') && (h && *h == '0');
    }();
    info.phase = alternate ? uint32_t(host.vsyncs.load() & 1u) : 0u;
    info.dst_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    info.dst_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    info.dst_access = VK_ACCESS_TRANSFER_READ_BIT;
    info.adapt_to_internal_horizontal_resolution = true;
    info.anti_blur = true;

    ScanoutResult sr = iface.vsync(info);
    {
        std::lock_guard<std::mutex> lk(host.scanoutMutex);
        host.latestScanout = std::move(sr);
        host.haveScanout = true;
    }
    host.vsyncs.fetch_add(1);
}

// Live-controller support (item 18): the first connected SDL game controller
// drives the pad. Buttons follow the standard gamecontroller layout; stick
// axes map to the 0x80-centred bytes halogen_pad_state wants, with a ~30%
// dead zone. Y is not inverted: SDL and the PS2 pad both put "up" at the low end (playtest 12-30).
void rescanControllers(WinHost &host)
{
    for (SDL_GameController *c : host.controllers)
        SDL_GameControllerClose(c);
    host.controllers.clear();
    host.joystickCount = SDL_NumJoysticks();
    for (int i = 0; i < host.joystickCount; ++i)
    {
        if (!SDL_IsGameController(i))
            continue;
        if (SDL_GameController *c = SDL_GameControllerOpen(i))
            host.controllers.push_back(c);
    }
    if (!host.controllers.empty())
        std::cerr << "[windows-host] gamepad: "
                  << SDL_GameControllerName(host.controllers.front()) << std::endl;
}

// Keyboard pad: WASD/IJKL sticks, arrows D-pad, Space X, F O, R square, T triangle, Enter start.
void pollKeyboard(halogen_pad_state &pad, int &lx, int &ly, int &rx, int &ry)
{
    const Uint8 *k = SDL_GetKeyboardState(nullptr);
    const auto key = [&](SDL_Scancode s, uint32_t bit) { if (k[s]) pad.buttons |= bit; };
    key(SDL_SCANCODE_RETURN, HALOGEN_PAD_START);
    key(SDL_SCANCODE_BACKSPACE, HALOGEN_PAD_SELECT);
    key(SDL_SCANCODE_UP, HALOGEN_PAD_DUP);
    key(SDL_SCANCODE_RIGHT, HALOGEN_PAD_DRIGHT);
    key(SDL_SCANCODE_DOWN, HALOGEN_PAD_DDOWN);
    key(SDL_SCANCODE_LEFT, HALOGEN_PAD_DLEFT);
    key(SDL_SCANCODE_SPACE, HALOGEN_PAD_CROSS);
    key(SDL_SCANCODE_KP_ENTER, HALOGEN_PAD_CROSS);
    key(SDL_SCANCODE_F, HALOGEN_PAD_CIRCLE);
    key(SDL_SCANCODE_R, HALOGEN_PAD_SQUARE);
    key(SDL_SCANCODE_T, HALOGEN_PAD_TRIANGLE);
    key(SDL_SCANCODE_Q, HALOGEN_PAD_L1);
    key(SDL_SCANCODE_E, HALOGEN_PAD_R1);
    key(SDL_SCANCODE_Z, HALOGEN_PAD_L2);
    key(SDL_SCANCODE_C, HALOGEN_PAD_R2);
    key(SDL_SCANCODE_LSHIFT, HALOGEN_PAD_L3);
    key(SDL_SCANCODE_RSHIFT, HALOGEN_PAD_R3);
    const auto axis = [&](SDL_Scancode neg, SDL_Scancode pos, int &v)
    {
        if (k[neg] != k[pos]) v = k[neg] ? -32767 : 32767; // SDL convention: -32767 is left/up
    };
    axis(SDL_SCANCODE_A, SDL_SCANCODE_D, lx);
    axis(SDL_SCANCODE_W, SDL_SCANCODE_S, ly);
    axis(SDL_SCANCODE_J, SDL_SCANCODE_L, rx);
    axis(SDL_SCANCODE_I, SDL_SCANCODE_K, ry);
}

void pollController(WinHost &host, halogen_pad_state &pad)
{
    int klx = 0, kly = 0, krx = 0, kry = 0;
    pollKeyboard(pad, klx, kly, krx, kry);
    const auto stickFrom = [](int raw) -> uint8_t
    {
        if (raw > -9830 && raw < 9830) return 0x80;
        const int v = 128 + (raw * 127) / 32767;
        return static_cast<uint8_t>(v < 1 ? 1 : (v > 255 ? 255 : v));
    };
    if (host.controllers.empty())
    {
        pad.lx = stickFrom(klx);
        pad.ly = stickFrom(kly); // SDL and the PS2 pad agree: low Y is up
        pad.rx = stickFrom(krx);
        pad.ry = stickFrom(kry);
        return;
    }
    SDL_GameController *c = host.controllers.front();
    uint32_t b = 0;
    const auto btn = [&](SDL_GameControllerButton gb, uint32_t bit)
    {
        if (SDL_GameControllerGetButton(c, gb))
            b |= bit;
    };
    btn(SDL_CONTROLLER_BUTTON_START, HALOGEN_PAD_START);
    btn(SDL_CONTROLLER_BUTTON_BACK, HALOGEN_PAD_SELECT);
    btn(SDL_CONTROLLER_BUTTON_LEFTSTICK, HALOGEN_PAD_L3);
    btn(SDL_CONTROLLER_BUTTON_RIGHTSTICK, HALOGEN_PAD_R3);
    btn(SDL_CONTROLLER_BUTTON_DPAD_UP, HALOGEN_PAD_DUP);
    btn(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, HALOGEN_PAD_DRIGHT);
    btn(SDL_CONTROLLER_BUTTON_DPAD_DOWN, HALOGEN_PAD_DDOWN);
    btn(SDL_CONTROLLER_BUTTON_DPAD_LEFT, HALOGEN_PAD_DLEFT);
    btn(SDL_CONTROLLER_BUTTON_Y, HALOGEN_PAD_TRIANGLE);
    btn(SDL_CONTROLLER_BUTTON_B, HALOGEN_PAD_CIRCLE);
    btn(SDL_CONTROLLER_BUTTON_A, HALOGEN_PAD_CROSS);
    btn(SDL_CONTROLLER_BUTTON_X, HALOGEN_PAD_SQUARE);
    btn(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, HALOGEN_PAD_L1);
    btn(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, HALOGEN_PAD_R1);
    // Triggers are axes on SDL's standard mapping; past-half pull counts.
    if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 8000)
        b |= HALOGEN_PAD_L2;
    if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 8000)
        b |= HALOGEN_PAD_R2;
    const auto stick = [](int raw) -> uint8_t
    {
        if (raw < -32767) raw = -32767;
        if (raw > 32767) raw = 32767;
        if (raw > -9830 && raw < 9830)
            return 0x80; // centred inside the dead zone
        int v = 128 + (raw * 127) / 32767;
        if (v < 1) v = 1; // the core maps a literal 0 back to centre anyway
        if (v > 255) v = 255;
        return static_cast<uint8_t>(v);
    };
    pad.buttons |= b;
    // A held movement key wins over the stick on that axis.
    const auto ax = [&](SDL_GameControllerAxis a, int kv) { return kv ? kv : SDL_GameControllerGetAxis(c, a); };
    pad.lx = stick(ax(SDL_CONTROLLER_AXIS_LEFTX, klx));
    pad.ly = stick(ax(SDL_CONTROLLER_AXIS_LEFTY, kly)); // SDL and the PS2 pad agree: low Y is up
    pad.rx = stick(ax(SDL_CONTROLLER_AXIS_RIGHTX, krx));
    pad.ry = stick(ax(SDL_CONTROLLER_AXIS_RIGHTY, kry));
}

// Sound (default on, HALOGEN_AUDIO=0 off): the core's 48 kHz mix into an SDL queue.
struct HostAudio
{
    SDL_AudioDeviceID dev = 0;
    std::atomic<uint64_t> frames{0}, underruns{0}, dropped{0}, calls{0};
};
static HostAudio g_audio;

static void onAudio(void *, const int16_t *samples, uint32_t frames)
{
    if (!g_audio.dev)
        return;
    const Uint32 queued = SDL_GetQueuedAudioSize(g_audio.dev);
    if (queued == 0 && g_audio.calls.load() > 0)
        g_audio.underruns.fetch_add(1);
    g_audio.calls.fetch_add(1);
    if (queued > 48000u * 4u / 4u) // over 250 ms queued: the game runs ahead, drop to keep sync
    {
        g_audio.dropped.fetch_add(frames);
        return;
    }
    SDL_QueueAudio(g_audio.dev, samples, frames * 4u);
    g_audio.frames.fetch_add(frames);
}

static bool openHostAudio()
{
    const char *fpl = std::getenv("HALOGEN_FPLOG");
    if (fpl && std::strstr(fpl, "audio"))
        halogen::host::setEnv("HALOGEN_AUDIO", "1"); // winbridge passes FPLOG only; the core reads HALOGEN_AUDIO
    if (!std::getenv("HALOGEN_AUDIO") && !std::getenv("HALOGEN_DET"))
        halogen::host::setEnv("HALOGEN_AUDIO", "1"); // on by default; =0 off; det runs stay silent
    const char *a = std::getenv("HALOGEN_AUDIO");
    if (!a || std::atoi(a) <= 0)
        return false;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0)
    {
        std::cerr << "[windows-host] audio: SDL_INIT_AUDIO failed: " << SDL_GetError() << std::endl;
        return false;
    }
    SDL_AudioSpec want{}, have{};
    want.freq = 48000;
    want.format = AUDIO_S16LSB;
    want.channels = 2;
    want.samples = 1024;
    g_audio.dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (!g_audio.dev)
    {
        std::cerr << "[windows-host] audio: open failed: " << SDL_GetError() << std::endl;
        return false;
    }
    SDL_PauseAudioDevice(g_audio.dev, 0);
    std::cerr << "[windows-host] audio: " << have.freq << " Hz " << int(have.channels) << " ch, device "
              << (SDL_GetAudioDeviceName(0, 0) ? SDL_GetAudioDeviceName(0, 0) : "?") << std::endl;
    return true;
}

static void logHostAudio(const char *when)
{
    if (!g_audio.dev)
        return;
    std::fprintf(stderr, "[windows-host] audio %s frames=%llu (%.1f s) queued_ms=%.0f underruns=%llu dropped=%llu\n",
                 when, (unsigned long long)g_audio.frames.load(), g_audio.frames.load() / 48000.0,
                 SDL_GetQueuedAudioSize(g_audio.dev) / 192.0, (unsigned long long)g_audio.underruns.load(),
                 (unsigned long long)g_audio.dropped.load());
}

// Live window: with HALOGEN_GPU_DRAW=1 the Vulkan image by default; F9 / HALOGEN_GPU_PRESENT=0: scanout
static bool g_enhanced = false;
static std::atomic<bool> g_toggleReq{false}; // F9 or a held SELECT: switch pictures at the next step

// HALOGEN_PGS_WIDESCREEN (item 58, docs/native-render.md): fixed aspect, -1 = the window's, 0 = off
float pgsWideConfig(bool windowed)
{
    const char *e = std::getenv("HALOGEN_PGS_WIDESCREEN");
    const char *f = std::getenv("HALOGEN_FPLOG");
    if (e && *e == '0') return 0.0f;
    float a = 0.0f, b = 0.0f;
    if (e && std::sscanf(e, "%f:%f", &a, &b) == 2 && a > 0.0f && b > 0.0f) return a / b;
    if (windowed) return -1.0f;
    return (e && *e == '1') || (f && std::strstr(f, "pgswide")) ? 16.0f / 9.0f : 0.0f;
}

// The squeeze for a display aspect: 4:3 / aspect while the original picture is shown wider than 4:3
float pgsSqueeze(float cfg, float windowAspect, bool original, float &aspect)
{
    aspect = cfg < 0.0f ? windowAspect : cfg;
    aspect = std::min(aspect, 3.0f);
    return original && cfg != 0.0f && aspect > 4.0f / 3.0f + 0.01f ? (4.0f / 3.0f) / aspect : 1.0f;
}

// CoN reads SELECT in play (map): holding it holdMs switches pictures, a tap reaches the game on release
struct SelectGate
{
    bool down = false, fired = false;
    std::chrono::steady_clock::time_point t0, pulseEnd;
};
void gateSelect(SelectGate &g, halogen_pad_state &pad, uint32_t scripted, int holdMs)
{
    if (holdMs <= 0) return;
    const auto now = std::chrono::steady_clock::now();
    const bool live = (pad.buttons & ~scripted & HALOGEN_PAD_SELECT) != 0;
    if (!(scripted & HALOGEN_PAD_SELECT)) pad.buttons &= ~uint32_t(HALOGEN_PAD_SELECT);
    if (live && !g.down)
    {
        g.down = true;
        g.fired = false;
        g.t0 = now;
    }
    else if (live && !g.fired && now - g.t0 >= std::chrono::milliseconds(holdMs))
    {
        g.fired = true;
        g_toggleReq = true;
    }
    else if (!live && g.down)
    {
        g.down = false;
        if (!g.fired) g.pulseEnd = now + std::chrono::milliseconds(150);
    }
    if (now < g.pulseEnd) pad.buttons |= HALOGEN_PAD_SELECT;
}

void showMode(SDL_Window *window)
{
    const bool gpu = enginedraw::gpuEnabled();
    const char *mode = !g_enhanced ? "paraLLEl-GS (F9: Vulkan renderer)"
                       : gpu       ? "Vulkan renderer (F9: paraLLEl-GS)"
                                   : "paraLLEl-GS (Vulkan renderer needs HALOGEN_GPU_DRAW=1)";
    const std::string title = std::string("halogen - Champions of Norrath - ") + mode;
    SDL_SetWindowTitle(window, title.c_str());
    std::cerr << "[windows-host] picture: " << mode << std::endl;
}

class SdlPlatform : public WSIPlatform
{
public:
    explicit SdlPlatform(SDL_Window *win) : window(win)
    {
        int w = 0, h = 0;
        SDL_Vulkan_GetDrawableSize(window, &w, &h);
        width = uint32_t(w);
        height = uint32_t(h);
    }
    VkSurfaceKHR create_surface(VkInstance instance, VkPhysicalDevice) override
    {
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        if (!SDL_Vulkan_CreateSurface(window, instance, &surface))
            return VK_NULL_HANDLE;
        return surface;
    }
    std::vector<const char *> get_instance_extensions() override
    {
        unsigned count = 0;
        SDL_Vulkan_GetInstanceExtensions(window, &count, nullptr);
        std::vector<const char *> exts(count);
        SDL_Vulkan_GetInstanceExtensions(window, &count, exts.data());
        return exts;
    }
    uint32_t get_surface_width() override { return width; }
    uint32_t get_surface_height() override { return height; }
    bool alive(WSI &) override { return running; }
    void poll_input() override
    {
        SDL_Event ev;
        while (SDL_PollEvent(&ev))
        {
            if (ev.type == SDL_QUIT)
                running = false;
            else if (ev.type == SDL_KEYDOWN && !ev.key.repeat && ev.key.keysym.sym == SDLK_F9)
                g_toggleReq = true; // F9: original (paraLLEl-GS) / enhanced (HALOGEN_GPU_DRAW)
        }
    }
    void poll_input_async(Granite::InputTrackerHandler *) override {}

private:
    SDL_Window *window;
    uint32_t width = 640;
    uint32_t height = 448;
    bool running = true;
};

// Destination rect of a picture of display aspect `aspect` fitted in w x h (0: the whole target)
VkOffset3D fitRect(uint32_t w, uint32_t h, float aspect, VkOffset3D &hi)
{
    hi = {int32_t(w), int32_t(h), 1};
    if (!(aspect > 0.0f) || !w || !h) return {0, 0, 0};
    const float ta = float(w) / float(h);
    if (std::fabs(ta - aspect) < 0.005f) return {0, 0, 0};
    if (ta > aspect)
    { // pillarbox
        const int32_t pw = int32_t(std::lround(float(h) * aspect)), x0 = (int32_t(w) - pw) / 2;
        hi.x = x0 + pw;
        return {x0, 0, 0};
    }
    const int32_t ph = int32_t(std::lround(float(w) / aspect)), y0 = (int32_t(h) - ph) / 2;
    hi.y = y0 + ph;
    return {0, y0, 0};
}

// aspect > 0: fitted at that display aspect (the target is cleared before); 0: stretched
void blit(CommandBuffer &cmd, const Image &dst, const Image &src, uint32_t srcW,
          uint32_t srcH, float aspect = 0.0f)
{
    const auto &dc = dst.get_create_info();
    const auto &sc = src.get_create_info();
    if (srcW == 0 || srcW > sc.width) srcW = sc.width;
    if (srcH == 0 || srcH > sc.height) srcH = sc.height;
    cmd.full_barrier();
    cmd.image_barrier(dst, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_ACCESS_TRANSFER_WRITE_BIT);
    VkImageBlit region = {};
    region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.srcSubresource.layerCount = 1;
    region.srcOffsets[1] = {int32_t(srcW), int32_t(srcH), 1};
    region.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.dstSubresource.layerCount = 1;
    region.dstOffsets[0] = fitRect(dc.width, dc.height, aspect, region.dstOffsets[1]);
    vkCmdBlitImage(cmd.get_command_buffer(), src.get_image(),
                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst.get_image(),
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region, VK_FILTER_LINEAR);
    cmd.image_barrier(dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                      VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT);
}

// Crossfade on target (null: swapchain): both stretched as blit() does, `mix` of the original on top
void composite(Device &device, CommandBuffer &cmd, const Image &vk, const Image &scan, float mix,
               ImageHandle (&tmp)[2], const Image *target = nullptr, float scanAspect = 0.0f)
{
    const Image &sw = target ? *target : device.get_swapchain_view().get_image();
    const uint32_t w = sw.get_width(), h = sw.get_height();
    const Image *src[2] = {&vk, &scan};
    cmd.full_barrier();
    for (int i = 0; i < 2; ++i)
    {
        if (!tmp[i] || tmp[i]->get_width() != w || tmp[i]->get_height() != h)
        {
            ImageCreateInfo ci = ImageCreateInfo::render_target(w, h, VK_FORMAT_R8G8B8A8_UNORM);
            ci.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            ci.initial_layout = VK_IMAGE_LAYOUT_UNDEFINED;
            tmp[i] = device.create_image(ci);
        }
        cmd.image_barrier(*tmp[i], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT,
                          VK_ACCESS_TRANSFER_WRITE_BIT);
        const float fit = i == 1 ? scanAspect : 0.0f;
        if (fit > 0.0f)
        { // the original picture at its display aspect, black around it
            const VkClearColorValue black = {{0.0f, 0.0f, 0.0f, 1.0f}};
            const VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(cmd.get_command_buffer(), tmp[i]->get_image(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                 &black, 1, &all);
            cmd.barrier(VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_BLIT_BIT,
                        VK_ACCESS_TRANSFER_WRITE_BIT);
        }
        const auto &sc = src[i]->get_create_info();
        VkImageBlit region = {};
        region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.srcSubresource.layerCount = 1;
        region.srcOffsets[1] = {int32_t(sc.width), int32_t(sc.height), 1};
        region.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.dstSubresource.layerCount = 1;
        region.dstOffsets[0] = fitRect(w, h, fit, region.dstOffsets[1]);
        vkCmdBlitImage(cmd.get_command_buffer(), src[i]->get_image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       tmp[i]->get_image(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region, VK_FILTER_LINEAR);
        cmd.image_barrier(*tmp[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    }
    RenderPassInfo rp = target ? RenderPassInfo{} : device.get_swapchain_render_pass(SwapchainRenderPass::ColorOnly);
    if (target)
    {
        rp.num_color_attachments = 1;
        rp.color_attachments[0] = &target->get_view();
        rp.store_attachments = 1;
    }
    cmd.begin_render_pass(rp);
    gpudraw::drawFade(device, cmd, tmp[0]->get_view(), tmp[1]->get_view(), mix);
    cmd.end_render_pass();
}

// Uncompressed PNG (stored deflate blocks): no zlib on the mingw build, frames are few.
uint32_t pngCrc(const uint8_t *p, size_t n, uint32_t c = 0xffffffffu)
{
    for (size_t i = 0; i < n; ++i)
    {
        c ^= p[i];
        for (int k = 0; k < 8; ++k)
            c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return c;
}

bool writePngStored(const std::string &path, const uint8_t *rgba, uint32_t w, uint32_t h)
{
    std::vector<uint8_t> raw;
    raw.reserve(size_t(h) * (w * 4 + 1));
    for (uint32_t y = 0; y < h; ++y)
    {
        raw.push_back(0);
        const uint8_t *row = rgba + size_t(y) * w * 4;
        for (uint32_t x = 0; x < w; ++x)
        {
            raw.insert(raw.end(), row + x * 4, row + x * 4 + 3);
            raw.push_back(255); // scanout alpha is GS alpha, not coverage
        }
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    uint32_t a = 1, b = 0;
    for (uint8_t v : raw) { a = (a + v) % 65521u; b = (b + a) % 65521u; }
    for (size_t off = 0; off < raw.size() || off == 0;)
    {
        const size_t len = std::min<size_t>(65535, raw.size() - off);
        const bool last = off + len >= raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back(uint8_t(len)); z.push_back(uint8_t(len >> 8));
        z.push_back(uint8_t(~len)); z.push_back(uint8_t(~len >> 8));
        z.insert(z.end(), raw.begin() + off, raw.begin() + off + len);
        off += len;
        if (last) break;
    }
    const uint32_t adler = (b << 16) | a;
    for (int s = 24; s >= 0; s -= 8) z.push_back(uint8_t(adler >> s));

    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    std::fwrite(sig, 1, 8, f);
    auto chunk = [&](const char *type, const std::vector<uint8_t> &d)
    {
        uint8_t hdr[8] = {uint8_t(d.size() >> 24), uint8_t(d.size() >> 16), uint8_t(d.size() >> 8),
                          uint8_t(d.size())};
        std::memcpy(hdr + 4, type, 4);
        std::fwrite(hdr, 1, 8, f);
        if (!d.empty()) std::fwrite(d.data(), 1, d.size(), f);
        uint32_t c = pngCrc(hdr + 4, 4);
        c = pngCrc(d.data(), d.size(), c) ^ 0xffffffffu;
        const uint8_t cb[4] = {uint8_t(c >> 24), uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)};
        std::fwrite(cb, 1, 4, f);
    };
    std::vector<uint8_t> ihdr = {uint8_t(w >> 24), uint8_t(w >> 16), uint8_t(w >> 8), uint8_t(w),
                                 uint8_t(h >> 24), uint8_t(h >> 16), uint8_t(h >> 8), uint8_t(h),
                                 8, 6, 0, 0, 0};
    chunk("IHDR", ihdr);
    chunk("IDAT", z);
    chunk("IEND", {});
    return std::fclose(f) == 0;
}

// Copy the scanout image back to the CPU and write it (RGBA8 scanout assumed).
bool saveScanout(Device &device, const Image &img, const std::string &path)
{
    const auto &ci = img.get_create_info();
    BufferCreateInfo bi = {};
    bi.size = VkDeviceSize(ci.width) * ci.height * 4;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bi.domain = BufferDomain::CachedHost;
    auto buf = device.create_buffer(bi, nullptr);
    auto cmd = device.request_command_buffer();
    cmd->copy_image_to_buffer(*buf, img, 0, {0, 0, 0}, {ci.width, ci.height, 1}, 0, 0,
                              {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1});
    cmd->barrier(VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
    Fence fence;
    device.submit(cmd, &fence);
    fence->wait();
    auto *ptr = static_cast<const uint8_t *>(device.map_host_buffer(*buf, MEMORY_ACCESS_READ_BIT));
    const bool ok = ptr && writePngStored(path, ptr, ci.width, ci.height);
    device.unmap_host_buffer(*buf, MEMORY_ACCESS_READ_BIT);
    return ok;
}

void onPresent(void *user, const uint8_t *, uint32_t, uint32_t, uint64_t frame)
{
    // Pad timing follows the reference host: a press is first visible at its present.
    auto *host = static_cast<WinHost *>(user);
    if (!host->padScriptEngine && !host->padScript.empty())
        host->padHeld = halogen::host::padScriptAdvance(host->padScript, frame + 1);
    host->lastPresent = frame;
    host->newPresent = true;
}

void usage(const char *prog)
{
    std::cerr << "Usage: " << prog << " ELF [--cd-root DIR] [--mc-root DIR]\n"
              << "           [--max-frames N] [--max-seconds S] [--fps N] [--pad-script SPEC]\n"
              << "           [--png-dir DIR [--png-frames SPEC]] [--gs-dump PATH] [--dump-range A-B]\n"
              << "           [--load-save CARD:SLOT]  boot into slot 0-3 of folder card CARD (holds mc0/)\n"
              << "--png-frames SPEC: A-B, or comma list of stamps/ranges (3300,3900-3903,7500)\n"
              << "--pad-script: FRAME:TOKENS[/HOLD],... e.g. 900:START,1000:LY=0/120 (sticks LX LY RX RY\n"
              << "  0-255, 0x80 centre; hold default 40); --pad-script-engine keys FRAME to engine frames.\n"
              << "HALOGEN_FPLOG=1: every 5 s, engine fps and where the host and EE threads spent it,\n"
              << "and a mem line (process, VRAM, cache sizes); token gpulive: offscreen draws every frame.\n"
              << "Window mode (default): a live SDL game controller drives the pad (first\n"
              << "controller wins); --fps sets present pacing (default 60).\n"
              << "--png-dir: offscreen, no window; use --fps 30 to match reference-host stamps.\n"
              << "HALOGEN_PACE=0: window presents at --fps with the newest frame (no vsync loop, no hold).\n"
              << "HALOGEN_VBLANK_CLOCK=0: the window loop paces on FIFO presents, not DXGI vblank waits.\n"
              << "HALOGEN_FPS_MODE=auto|60|30: the engine's frame mode (auto: the game's own logic).\n";
}


bool parseRange(const std::string &r, uint64_t &lo, uint64_t &hi)
{
    const auto dash = r.find('-');
    if (dash == std::string::npos) return false;
    lo = std::strtoull(r.substr(0, dash).c_str(), nullptr, 10);
    hi = std::strtoull(r.substr(dash + 1).c_str(), nullptr, 10);
    return lo <= hi;
}

// r6.39h: --png-frames also takes a comma-separated list of stamps and/or A-B
// ranges ("3300,3900-3903,7500") so one run captures scattered presents; the
// capture/take loop below still runs over the whole envelope, only the writes
// narrow to the listed frames. Empty set = every present (old behaviour).
struct PngStampSet
{
    std::vector<uint64_t> stamps;
    std::vector<std::pair<uint64_t, uint64_t>> ranges;
    bool contains(uint64_t f) const
    {
        if (stamps.empty() && ranges.empty()) return true;
        if (!stamps.empty() && std::binary_search(stamps.begin(), stamps.end(), f)) return true;
        for (const auto &r : ranges)
            if (f >= r.first && f <= r.second) return true;
        return false;
    }
};

bool parsePngSpec(const std::string &s, PngStampSet &out)
{
    size_t i = 0;
    while (i <= s.size())
    {
        const size_t comma = s.find(',', i);
        const std::string tok =
            s.substr(i, comma == std::string::npos ? std::string::npos : comma - i);
        if (!tok.empty())
        {
            if (tok.find('-') == std::string::npos)
                out.stamps.push_back(std::strtoull(tok.c_str(), nullptr, 10));
            else
            {
                uint64_t lo = 0, hi = 0;
                if (!parseRange(tok, lo, hi)) return false;
                out.ranges.emplace_back(lo, hi);
            }
        }
        if (comma == std::string::npos) break;
        i = comma + 1;
    }
    std::sort(out.stamps.begin(), out.stamps.end());
    out.stamps.erase(std::unique(out.stamps.begin(), out.stamps.end()), out.stamps.end());
    return true;
}

// Every handed-over frame: upload, evict, and tell the engine what to resend (evicted or failed)
void handOver(Device &device, gpudraw::MeshCache &c, const enginedraw::GpuFrame &gf, uint64_t maxAge)
{
    c.upload(device, gf);
    std::vector<uint64_t> gone = c.evict(maxAge);
    gone.insert(gone.end(), c.failedMeshes.begin(), c.failedMeshes.end());
    c.failedMeshes.clear();
    enginedraw::gpuForget(gone);
    enginedraw::gpuForgetTex(c.failedTex);
    c.failedTex.clear();
}

// halogen item 39m: on-disk VkPipelineCache. HALOGEN_PIPELINE_CACHE=0 turns it off.
// The blob validates the driver UUID inside (Granite); the build id keys the filename
// so a new build never loads a stale one.
#ifndef HALOGEN_BUILD_ID
#define HALOGEN_BUILD_ID "dev"
#endif
static std::string g_psoCachePath; // empty: the cache is off

static std::string psoCacheDir()
{
#ifdef _WIN32
    const char *base = std::getenv("LOCALAPPDATA");
    if (!base || !*base)
        base = std::getenv("APPDATA");
    return base && *base ? std::string(base) + "\\halogen" : std::string();
#else
#ifdef __APPLE__
    const char *home = std::getenv("HOME");
    return home && *home ? std::string(home) + "/Library/Caches/halogen" : std::string();
#else
    const char *xdg = std::getenv("XDG_CACHE_HOME");
    if (xdg && *xdg)
        return std::string(xdg) + "/halogen";
    const char *home = std::getenv("HOME");
    return home && *home ? std::string(home) + "/.cache/halogen" : std::string();
#endif
#endif
}

// halogen item 39m: driver pipeline creates and their wall time, counted at the device table
struct PsoStats { uint64_t creates; double ms; };
static std::atomic<uint64_t> g_psoCreates{0}, g_psoNs{0};
static PFN_vkCreateGraphicsPipelines g_psoRealGraphics = nullptr;
static PFN_vkCreateComputePipelines g_psoRealCompute = nullptr;

static PsoStats psoStats()
{
    return {g_psoCreates.load(), double(g_psoNs.load()) / 1e6};
}

static void psoCount(std::chrono::steady_clock::time_point t0, uint32_t n)
{
    g_psoCreates += n;
    g_psoNs += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now() - t0).count());
}

static VKAPI_ATTR VkResult VKAPI_CALL psoCreateGraphics(VkDevice dev, VkPipelineCache cache,
    uint32_t n, const VkGraphicsPipelineCreateInfo *info, const VkAllocationCallbacks *alloc,
    VkPipeline *out)
{
    const auto t0 = std::chrono::steady_clock::now();
    const VkResult r = g_psoRealGraphics(dev, cache, n, info, alloc, out);
    psoCount(t0, n);
    return r;
}

static VKAPI_ATTR VkResult VKAPI_CALL psoCreateCompute(VkDevice dev, VkPipelineCache cache,
    uint32_t n, const VkComputePipelineCreateInfo *info, const VkAllocationCallbacks *alloc,
    VkPipeline *out)
{
    const auto t0 = std::chrono::steady_clock::now();
    const VkResult r = g_psoRealCompute(dev, cache, n, info, alloc, out);
    psoCount(t0, n);
    return r;
}

// Granite calls through the Context's table at each create, so patching it counts every one.
static void psoHookTable(Device &device)
{
    auto &table = const_cast<VolkDeviceTable &>(device.get_device_table());
    if (g_psoRealGraphics || !table.vkCreateGraphicsPipelines || !table.vkCreateComputePipelines)
        return;
    g_psoRealGraphics = table.vkCreateGraphicsPipelines;
    g_psoRealCompute = table.vkCreateComputePipelines;
    table.vkCreateGraphicsPipelines = psoCreateGraphics;
    table.vkCreateComputePipelines = psoCreateCompute;
}

static bool psoReadFile(const std::string &path, std::vector<uint8_t> &data)
{
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f)
        return false;
    uint8_t buf[1 << 16];
    size_t got;
    while ((got = std::fread(buf, 1, sizeof(buf), f)) > 0)
        data.insert(data.end(), buf, buf + got);
    const bool ok = !std::ferror(f);
    std::fclose(f);
    return ok && !data.empty();
}

static void psoCacheInit(Device &device)
{
    psoHookTable(device);
    const char *off = std::getenv("HALOGEN_PIPELINE_CACHE");
    if (off && std::atoi(off) == 0)
        return;
    const std::string dir = psoCacheDir();
    if (dir.empty())
    {
        std::fprintf(stderr, "[windows-host] pso cache off: no cache dir in the environment\n");
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    g_psoCachePath = dir + "/pipeline_cache_" HALOGEN_BUILD_ID ".bin";
    std::vector<uint8_t> data;
    const bool have = psoReadFile(g_psoCachePath, data);
    // a missing file still needs a fresh VkPipelineCache: without one the save has nothing to read
    const bool ok = have ? device.init_pipeline_cache(data.data(), data.size())
                         : device.init_pipeline_cache(nullptr, 0);
    if (!ok && have)
        device.init_pipeline_cache(nullptr, 0); // unreadable blob: start fresh
    const bool binaries = device.get_device_features().pipeline_binary_features.pipelineBinaries;
    std::fprintf(stderr, "[windows-host] pso cache %s: %s (%zu bytes, %s)\n",
                 g_psoCachePath.c_str(), have && ok ? "loaded" : "fresh", data.size(),
                 binaries ? "binaries" : "legacy");
}

static void psoCacheSave(Device &device, const char *why)
{
    if (g_psoCachePath.empty())
        return;
    const size_t size = device.get_pipeline_cache_size();
    std::vector<uint8_t> data(size);
    bool ok = size && device.get_pipeline_cache_data(data.data(), size);
    if (ok)
    { // write a temp file, then rename: a crash mid-save never leaves a torn cache
        const std::string tmp = g_psoCachePath + ".tmp";
        FILE *f = std::fopen(tmp.c_str(), "wb");
        ok = f && std::fwrite(data.data(), 1, size, f) == size;
        if (f)
            ok = (std::fclose(f) == 0) && ok;
        std::error_code ec;
        if (ok)
            std::filesystem::rename(tmp, g_psoCachePath, ec);
        if (ok && ec)
        { // some runtimes refuse to rename over an existing file
            std::filesystem::remove(g_psoCachePath, ec);
            ec.clear();
            std::filesystem::rename(tmp, g_psoCachePath, ec);
        }
        ok = ok && !ec;
    }
    std::fprintf(stderr, "[windows-host] pso cache %s (%s, %zu bytes)\n",
                 ok ? "saved" : "save failed", why, size);
}

// halogen item 60: paraLLEl-GS primes only the ubershader variants this game used before (a list
// in the cache dir, key stable across builds), not its ~10k set that the laptop never finished.
static std::string g_pgsVariantPath; // empty: no list file
static std::vector<UbershaderVariant> g_pgsVariantList; // loaded list plus the variants seen since
static size_t g_pgsVariantSaved = 0;

static bool pgsVariantParse(const char *line, UbershaderVariant &v)
{
    unsigned u[10];
    if (std::sscanf(line, "%x %x %x %x %x %x %x %x %x %x", &u[0], &u[1], &u[2], &u[3], &u[4], &u[5],
                    &u[6], &u[7], &u[8], &u[9]) != 10)
        return false;
    v.program = u[0];
    v.subgroup = u[1];
    for (int i = 0; i < 8; ++i)
        v.spec[i] = u[2 + i];
    return true;
}

static GSOptions pgsPrimeOptions()
{
    GSOptions o{};
    const char *m = std::getenv("HALOGEN_PGS_PRIME"); // list (default), all (upstream), 0 (none)
    const std::string mode = m && *m ? m : "list";
    o.prime = mode == "all" ? GSOptions::Prime::All : mode == "0" || mode == "none" ? GSOptions::Prime::Off
                                                                                     : GSOptions::Prime::List;
    const char *off = std::getenv("HALOGEN_PIPELINE_CACHE");
    const std::string dir = off && std::atoi(off) == 0 ? std::string() : psoCacheDir();
    size_t fromFile = 0;
    if (!dir.empty())
    {
        g_pgsVariantPath = dir + "/pgs_variants.txt";
        if (FILE *f = std::fopen(g_pgsVariantPath.c_str(), "r"))
        {
            char line[256];
            UbershaderVariant v;
            while (std::fgets(line, sizeof(line), f))
                if (line[0] != '#' && pgsVariantParse(line, v) &&
                    std::find(g_pgsVariantList.begin(), g_pgsVariantList.end(), v) == g_pgsVariantList.end())
                    g_pgsVariantList.push_back(v);
            std::fclose(f);
        }
        fromFile = g_pgsVariantList.size();
        g_pgsVariantSaved = fromFile;
        o.record_variants = true;
    }
    // seed: the s14 fight and camera sweeps, both renderers and F9, on NVIDIA (laptop, 2027-01-01)
    static const char *const seed[] = {
        "0 c3 0 0 0 ffffffff 3fffff 0 0 0", "0 c3 0 0 2 32 3fffff 0 0 0", "0 c3 0 0 2 32 3fffff 4 0 0",
        "0 c3 0 0 0 ffffffff 3fffff 4 0 0", "0 c3 0 0 2 ffffffff 3fffff 0 0 0", "0 c3 0 0 2 ffffffff 3fffff 4 0 0",
    };
    if (o.prime == GSOptions::Prime::List)
    {
        o.prime_list = g_pgsVariantList;
        UbershaderVariant v;
        for (const char *line : seed)
            if (pgsVariantParse(line, v) &&
                std::find(o.prime_list.begin(), o.prime_list.end(), v) == o.prime_list.end())
                o.prime_list.push_back(v);
    }
    std::fprintf(stderr, "[windows-host] pgs prime: %s, list %zu variants (%zu from %s)\n",
                 o.prime == GSOptions::Prime::All ? "all" : o.prime == GSOptions::Prime::Off ? "none" : "list",
                 o.prime_list.size(), fromFile, g_pgsVariantPath.empty() ? "no file" : g_pgsVariantPath.c_str());
    return o;
}

// Adds the variants paraLLEl used to the list; writes the file (temp + rename) when it grew.
static void pgsVariantSave(GSInterface &iface, const char *why)
{
    if (g_pgsVariantPath.empty())
        return;
    for (const UbershaderVariant &v : iface.get_used_ubershader_variants())
        if (std::find(g_pgsVariantList.begin(), g_pgsVariantList.end(), v) == g_pgsVariantList.end())
            g_pgsVariantList.push_back(v);
    if (g_pgsVariantList.size() == g_pgsVariantSaved)
        return;
    const std::string tmp = g_pgsVariantPath + ".tmp";
    FILE *f = std::fopen(tmp.c_str(), "w");
    bool ok = f != nullptr;
    if (f)
    {
        std::fprintf(f, "# halogen paraLLEl-GS ubershader variants: program subgroup spec0-7 (hex)\n");
        for (const UbershaderVariant &v : g_pgsVariantList)
            std::fprintf(f, "%x %x %x %x %x %x %x %x %x %x\n", v.program, v.subgroup, v.spec[0], v.spec[1],
                         v.spec[2], v.spec[3], v.spec[4], v.spec[5], v.spec[6], v.spec[7]);
        ok = (std::fclose(f) == 0) && ok;
    }
    std::error_code ec;
    if (ok)
    {
        std::filesystem::rename(tmp, g_pgsVariantPath, ec);
        if (ec)
        { // some runtimes refuse to rename over an existing file
            std::filesystem::remove(g_pgsVariantPath, ec);
            ec.clear();
            std::filesystem::rename(tmp, g_pgsVariantPath, ec);
        }
    }
    ok = ok && !ec;
    if (ok)
        g_pgsVariantSaved = g_pgsVariantList.size();
    std::fprintf(stderr, "[windows-host] pgs variants %s (%s, %zu)\n", ok ? "saved" : "save failed", why,
                 g_pgsVariantList.size());
}

// FPLOG mem line: process memory, device-local VRAM, and the sizes of the renderer's caches
void logMem(Device &device, const gpudraw::MeshCache &c, double t)
{
    double priv = 0, ws = 0;
    halogen::host::processMem(priv, ws); // false where unsupported: the line prints 0
    HeapBudget b[VK_MAX_MEMORY_HEAPS] = {};
    device.get_memory_budget(b);
    const auto &mp = device.get_memory_properties();
    double vram = 0, vbudget = 0, tracked = 0;
    for (uint32_t i = 0; i < mp.memoryHeapCount; ++i)
        if (mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
            vram += b[i].device_usage / 1048576.0, vbudget += b[i].budget_size / 1048576.0,
                tracked += b[i].tracked_usage / 1048576.0;
    const enginetex::MemStats et = enginetex::memStats();
    const enginedraw::MemStats ed = enginedraw::memStats();
    const auto mb = [](uint64_t v) { return double(v) / 1048576.0; };
    static uint64_t pfLast = 0;
    const uint64_t pfNow = ps2prefault::pageFaults();
    std::fprintf(stderr, "[windows-host] mem t=%.1f pagefaults=%llu (+%llu)", t, (unsigned long long)pfNow,
                 (unsigned long long)(pfNow - pfLast));
    pfLast = pfNow;
    std::fprintf(stderr,
                 " private=%.0fMB ws=%.0fMB vram=%.0f/%.0fMB granite=%.0fMB"
                 " | gpu meshes=%zu %.0fMB tex=%zu %.0fMB up=%zu %.0fMB dropped=%llu failed=%llu/%llu"
                 " | tap images=%llu held=%.0fMB host=%.0fMB handed=%llu cache=%llu content=%llu swept=%llu capped=%llu/%llu"
                 " queued=%.1fMB | ee meshes=%llu %.0fMB sent=%llu\n",
                 priv, ws, vram, vbudget, tracked, c.entries.size(), mb(c.meshBytes), c.textures.size(),
                 mb(c.texBytes), c.hudUp.size(), mb(c.upBytes), (unsigned long long)c.texDropped,
                 (unsigned long long)c.meshFailed, (unsigned long long)c.texFailed, (unsigned long long)et.images,
                 mb(et.heldBytes), mb(et.hostBytes), (unsigned long long)et.handed, (unsigned long long)et.cache,
                 (unsigned long long)et.content, (unsigned long long)et.dropped, (unsigned long long)et.capped,
                 (unsigned long long)et.capAge, mb(et.queuedBytes),
                 (unsigned long long)ed.meshes, mb(ed.meshBytes), (unsigned long long)ed.sent);
    // renderer draws in the last 5 s and those skipped: mesh not on the GPU, old build, no texture
    static gpudraw::Stats last;
    const gpudraw::Stats &s = gpudraw::stats();
    std::fprintf(stderr,
                 "[windows-host] skips t=%.1f frames=%llu draws=%llu nomesh=%llu oldgen=%llu notex=%llu"
                 " fx batches=%llu notex=%llu drawn=%llu white=%llu untex=%llu\n",
                 t, (unsigned long long)(s.frames - last.frames), (unsigned long long)(s.draws - last.draws),
                 (unsigned long long)(s.noMesh - last.noMesh), (unsigned long long)(s.oldGen - last.oldGen),
                 (unsigned long long)(s.noTex - last.noTex), (unsigned long long)(s.fxBatches - last.fxBatches),
                 (unsigned long long)(s.fxNoTex - last.fxNoTex), (unsigned long long)(s.fxDraws - last.fxDraws),
                 (unsigned long long)(s.white - last.white), (unsigned long long)(s.untex - last.untex));
    last = s;
}

// FPLOG ftdist: engine frame interval and EE busy distribution, then the slowest frames in full
void printFtdist(const char *label, const std::vector<ftstat::Rec> &recs, size_t worst)
{
    if (recs.empty()) return;
    std::vector<double> dt, busy;
    uint32_t over16 = 0, over33 = 0, busy16 = 0, mode30 = 0, vb[4] = {};
    for (const ftstat::Rec &r : recs)
    {
        const double d = double(r.dtNs) / 1e6, b = double(r.dtNs - std::min(r.idleNs, r.dtNs)) / 1e6;
        dt.push_back(d);
        busy.push_back(b);
        over16 += d > 1000.0 / 60.0;
        over33 += d > 2000.0 / 60.0;
        busy16 += b > 1000.0 / 60.0;
        mode30 += r.mode30 != 0;
        ++vb[std::min<uint32_t>(r.vblanks, 3u)];
    }
    const auto pct = [](std::vector<double> v, double p)
    {
        std::sort(v.begin(), v.end());
        return v[std::min(v.size() - 1, size_t(p * double(v.size() - 1) + 0.5))];
    };
    std::fprintf(stderr,
                 "[windows-host] ftdist %s n=%zu dt p50/p95/p99/max=%.2f/%.2f/%.2f/%.2f busy=%.2f/%.2f/%.2f/%.2f"
                 " dt>16.7=%u dt>33=%u busy>16.7=%u vb0/1/2/3+=%u/%u/%u/%u mode30=%u\n",
                 label, recs.size(), pct(dt, 0.5), pct(dt, 0.95), pct(dt, 0.99), pct(dt, 1.0), pct(busy, 0.5),
                 pct(busy, 0.95), pct(busy, 0.99), pct(busy, 1.0), over16, over33, busy16, vb[0], vb[1], vb[2],
                 vb[3], mode30);
    // item 45: do slow frames (dt > 20 ms) carry the page fault bursts (>= 64 faults)?
    uint64_t pfAll = 0, pfDip = 0, nDip = 0, burst = 0, burstDip = 0;
    std::vector<double> pf;
    for (const ftstat::Rec &r : recs)
    {
        const bool dip = r.dtNs > 20000000u, b = r.faults >= 64u;
        pfAll += r.faults, pf.push_back(double(r.faults));
        nDip += dip, pfDip += dip ? r.faults : 0, burst += b, burstDip += b && dip;
    }
    std::fprintf(stderr,
                 "[windows-host] ftpf %s faults=%llu per frame p50/p99/max=%.0f/%.0f/%.0f dips=%llu"
                 " faults/dip=%.1f faults/other=%.1f bursts=%llu bursts_in_dips=%llu\n",
                 label, (unsigned long long)pfAll, pct(pf, 0.5), pct(pf, 0.99), pct(pf, 1.0),
                 (unsigned long long)nDip, nDip ? double(pfDip) / double(nDip) : 0.0,
                 recs.size() > nDip ? double(pfAll - pfDip) / double(recs.size() - nDip) : 0.0,
                 (unsigned long long)burst, (unsigned long long)burstDip);
    std::vector<size_t> idx(recs.size());
    for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
    worst = std::min(worst, idx.size());
    std::partial_sort(idx.begin(), idx.begin() + worst, idx.end(),
                      [&recs](size_t a, size_t b) { return recs[a].dtNs > recs[b].dtNs; });
    for (size_t k = 0; k < worst; ++k)
    {
        const ftstat::Rec &r = recs[idx[k]];
        std::string line;
        char b[96];
        for (int i = 0; i < ftstat::Count; ++i)
        {
            const bool ns = i != ftstat::GsBytes && i != ftstat::Decodes;
            std::snprintf(b, sizeof(b), " %s=%.2f", ftstat::kNames[i],
                          ns ? r.slot[i] / 1e6 : i == ftstat::GsBytes ? r.slot[i] / 1e6 : double(r.slot[i]));
            line += b;
        }
        std::fprintf(stderr, "[windows-host] ftslow %s #%zu dt=%.2f busy=%.2f vb=%u lfvb=%u mode30=%u"
                     " vblate=%.2f paceover=%.2f pf=%llu%s\n",
                     label, idx[k], r.dtNs / 1e6, (r.dtNs - std::min(r.idleNs, r.dtNs)) / 1e6, r.vblanks, r.lfvb,
                     r.mode30, r.vbLateMaxNs / 1e6, r.paceOverMaxNs / 1e6, (unsigned long long)r.faults,
                     line.c_str());
    }
}

} // namespace

// --feed-replay PATH --png-dir D: a FEEDREC stream, HALOGEN_REPLAY_PASSES times (PNGs: first pass)
int feedReplay(Device &device, GSInterface &iface, WinHost &host, const std::string &path,
               const std::string &pngDir, const PngStampSet &pngSet)
{
    const int passes = std::max(1, std::getenv("HALOGEN_REPLAY_PASSES") ? std::atoi(std::getenv("HALOGEN_REPLAY_PASSES")) : 2);
    using clk = std::chrono::steady_clock;
    std::vector<uint8_t> buf;
    for (int pass = 0; pass < passes; ++pass)
    {
        FILE *f = std::fopen(path.c_str(), "rb");
        if (f) std::setvbuf(f, nullptr, _IOFBF, 8u << 20); // before the first read
        uint32_t h[2] = {};
        if (!f || std::fread(h, 4, 2, f) != 2 || h[0] != kFeedRecMagic || h[1] != kVramBytes)
        {
            std::fprintf(stderr, "[replay] cannot read %s\n", path.c_str());
            return 1;
        }
        void *vram = iface.map_vram_write(0, kVramBytes);
        bool ok = std::fread(vram, 1, kVramBytes, f) == kVramBytes;
        iface.end_vram_write(0, kVramBytes);
        iface.write_register(RegisterAddr::TEXFLUSH, uint64_t(0)); // as paraLLEl's dump parser
        ok = ok && std::fread(&iface.get_register_state(), 1, sizeof(RegisterState), f) == sizeof(RegisterState);
        for (uint32_t i = 0; i < 4; ++i)
            ok = ok && std::fread(&iface.get_gif_path(i), 1, sizeof(GIFPath), f) == sizeof(GIFPath);
        iface.clobber_register_state();
        if (pass == std::min(1, passes - 1))
            eesamp::attachHost(); // FPLOG samp,samphost (HALOGEN_SAMP_DELAY=0): the timed pass
        (void)iface.consume_stall_stats();
        std::vector<double> perPresent;
        uint64_t packets = 0, bytes = 0, feedNs = 0, frameNs = 0, pngs = 0;
        const auto t0 = clk::now();
        uint32_t hdr[2];
        while (ok && std::fread(hdr, 4, 2, f) == 2)
        {
            buf.resize(hdr[1]);
            if (std::fread(buf.data(), 1, hdr[1], f) != hdr[1])
                break;
            if (hdr[0] == kVsyncMark)
            {
                VsyncRec rec;
                std::memcpy(&rec, buf.data(), sizeof(rec));
                const auto v0 = clk::now();
                doVsync(iface, rec.regs, host);
                frameNs += uint64_t((clk::now() - v0).count());
                perPresent.push_back(frameNs / 1e6);
                frameNs = 0;
                if (pass == 0 && pngSet.contains(rec.frame) && host.latestScanout.image)
                {
                    char name[32];
                    std::snprintf(name, sizeof(name), "frame_%06llu_H.png", (unsigned long long)rec.frame);
                    pngs += saveScanout(device, *host.latestScanout.image, (std::filesystem::path(pngDir) / name).string());
                    if (host.latestScanout.anamorphic)
                        std::fprintf(stderr, "[pgswide] present %llu anamorphic=1\n", (unsigned long long)rec.frame);
                }
                device.next_frame_context();
                continue;
            }
            const auto p0 = clk::now();
            iface.gif_transfer(hdr[0], buf.data(), hdr[1]);
            const uint64_t ns = uint64_t((clk::now() - p0).count());
            feedNs += ns;
            frameNs += ns;
            ++packets;
            bytes += hdr[1];
        }
        std::fclose(f);
        iface.flush();
        device.wait_idle();
        const double wall = std::chrono::duration<double>(clk::now() - t0).count();
        std::vector<double> sorted = perPresent;
        std::sort(sorted.begin(), sorted.end());
        const auto pct = [&](double q) { return sorted.empty() ? 0.0 : sorted[size_t(q * double(sorted.size() - 1))]; };
        double sum = 0.0;
        for (double v : perPresent) sum += v;
        std::fprintf(stderr, "[replay] pass=%d presents=%zu packets=%llu MB=%.1f feed_ms=%.1f wall_s=%.2f MB/s=%.1f"
                     " per present ms mean/p50/p90/max=%.2f/%.2f/%.2f/%.2f pngs=%llu\n", pass, perPresent.size(),
                     (unsigned long long)packets, bytes / 1e6, feedNs / 1e6, wall, bytes / 1e6 / wall,
                     perPresent.empty() ? 0.0 : sum / double(perPresent.size()), pct(0.5), pct(0.9), pct(1.0),
                     (unsigned long long)pngs);
        const StallStats st = iface.consume_stall_stats();
        static const char *names[STALL_COUNT] = {"wait_tl", "submit", "nextfc", "render", "mkimage", "cacheup",
                                                 "transfer", "pressure"};
        std::string line = "[replay] stall";
        for (int i = 0; i < STALL_COUNT; ++i)
        {
            char b[64];
            std::snprintf(b, sizeof(b), " %s=%llu/%.1f", names[i], (unsigned long long)st.count[i], st.ns[i] / 1e6);
            line += b;
        }
        std::fprintf(stderr, "%s\n", line.c_str());
    }
    eesamp::report();
    return 0;
}

int main(int argc, char **argv)
{
#if defined(PS2X_GAME_MODULE_HOST)
    if (!halogenLoadGameModule(argv[0]))
        return 1;
#endif
    ps2fpenv::threadStart("host");
    ps2prefault::runIfEnabled();
    std::string elf, cdRoot, mcRoot, padSpec;
    bool padEngine = false;
    std::string dumpPath, pngDir, loadSave, replayPath;
    uint64_t maxFrames = 0;
    uint64_t pngLo = 0, pngHi = ~0ull;
    PngStampSet pngSet;
    int fps = 60;
    bool fpsGiven = false;
    int maxSeconds = 0; // wall-clock stop, so a slow scene still ends with its log
    uint64_t dumpLo = 4900, dumpHi = 5600;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&]() -> const char * { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--cd-root") cdRoot = next();
        else if (a == "--mc-root") mcRoot = next();
        else if (a == "--pad-script") padSpec = next();
        else if (a == "--pad-script-engine") padEngine = true;
        else if (a == "--gs-dump") dumpPath = next();
        else if (a == "--feed-replay") replayPath = next();
        else if (a == "--png-dir") pngDir = next();
        else if (a == "--load-save") loadSave = next();
        else if (a == "--png-frames")
        {
            if (!parsePngSpec(next(), pngSet)) { usage(argv[0]); return 1; }
            // envelope for the pgsOrig / window-mode logic: min..max of the spec
            uint64_t lo = ~0ull, hi = 0;
            if (!pngSet.stamps.empty())
            {
                lo = std::min(lo, pngSet.stamps.front());
                hi = std::max(hi, pngSet.stamps.back());
            }
            for (const auto &r : pngSet.ranges)
            {
                lo = std::min(lo, r.first);
                hi = std::max(hi, r.second);
            }
            if (lo <= hi) { pngLo = lo; pngHi = hi; }
        }
        else if (a == "--dump-range")
        {
            if (!parseRange(next(), dumpLo, dumpHi)) { usage(argv[0]); return 1; }
        }
        else if (a == "--max-frames") maxFrames = std::strtoull(next(), nullptr, 10);
        else if (a == "--max-seconds") maxSeconds = std::atoi(next());
        else if (a == "--fps") fps = std::atoi(next()), fpsGiven = true;
        else if (a == "--help" || a == "-h") { usage(argv[0]); return 0; }
        else if (!a.empty() && a[0] == '-') { usage(argv[0]); return 1; }
        else elf = a;
    }
    if (elf.empty())
    {
        usage(argv[0]);
        return 1;
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0); // runtime logs go to stdout; keep them on a crash
    const bool offscreen = !pngDir.empty();
    const bool windowed = dumpPath.empty() && !offscreen;

    WinHost host;
    host.dumpPath = dumpPath;
    host.dumpLo = uint32_t(dumpLo);
    host.dumpHi = uint32_t(dumpHi);
    std::string padWhy;
    if (!padSpec.empty() &&
        !halogen::host::parsePadScript(padSpec, host.padScript, halogen::host::parsePadButton, &padWhy))
    {
        std::cerr << "bad --pad-script: " << padWhy << std::endl;
        return 1;
    }
    host.padScriptEngine = padEngine;
    g_host = &host;

    // Window mode: SDL + swapchain. Offscreen: bare Vulkan device. Dump: no GPU.
    SDL_Window *window = nullptr;
    std::unique_ptr<SdlPlatform> platform; // WSI keeps a pointer: must outlive the loop
    WSI wsi;
    Context ctx;
    Device offDevice;
    Device *device = nullptr;
    GSInterface iface;
    if (windowed)
    {
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0)
        {
            std::cerr << "[windows-host] SDL_Init failed: " << SDL_GetError() << std::endl;
            return 1;
        }
        Uint32 winFlags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE;
#ifdef __APPLE__
        // Retina: native-pixel swapchain and Vulkan renderer; HALOGEN_MAC_HIDPI=0: off
        if (!(std::getenv("HALOGEN_MAC_HIDPI") && std::atoi(std::getenv("HALOGEN_MAC_HIDPI")) == 0))
            winFlags |= SDL_WINDOW_ALLOW_HIGHDPI;
#endif
        window = SDL_CreateWindow("halogen - Champions of Norrath", SDL_WINDOWPOS_CENTERED,
                                  SDL_WINDOWPOS_CENTERED, 1280, 896, winFlags);
        if (!window || !Context::init_loader(nullptr))
        {
            std::cerr << "[windows-host] no Vulkan window available; use --png-dir or --gs-dump"
                      << std::endl;
            return 1;
        }
        platform = std::make_unique<SdlPlatform>(window);
        wsi.set_platform(platform.get());
        wsi.set_backbuffer_format(BackbufferFormat::UNORM);
        wsi.set_present_mode(PresentMode::SyncToVBlank);
        wsi.set_extra_usage_flags(VK_IMAGE_USAGE_TRANSFER_DST_BIT); // scanout is blitted in
        if (!wsi.init_simple(1, {}))
        {
            std::cerr << "[windows-host] WSI init failed" << std::endl;
            return 1;
        }
        device = &wsi.get_device();
        rescanControllers(host);
    }
    else if (offscreen)
    {
        std::filesystem::create_directories(pngDir);
        if (!Context::init_loader(nullptr))
        {
            std::cerr << "[windows-host] Vulkan loader not found" << std::endl;
            return 1;
        }
        ctx.set_num_thread_indices(1);
        if (!ctx.init_instance_and_device(nullptr, 0, nullptr, 0,
                                          CONTEXT_CREATION_ENABLE_PUSH_DESCRIPTOR_BIT |
                                              CONTEXT_CREATION_ENABLE_DESCRIPTOR_BUFFER_BIT))
        {
            std::cerr << "[windows-host] Vulkan device init failed" << std::endl;
            return 1;
        }
        offDevice.set_context(ctx);
        offDevice.init_frame_contexts(4);
        device = &offDevice;
    }
    else if (!host.dump.open(dumpPath.c_str(), nullptr))
    {
        std::cerr << "[windows-host] cannot open " << dumpPath << std::endl;
        return 1;
    }
    if (device)
    {
        psoCacheInit(*device); // halogen item 39m: warm VkPipelineCache from the last run
        if (!iface.init(device, pgsPrimeOptions()))
        {
            std::cerr << "[windows-host] GSInterface::init failed" << std::endl;
            return 1;
        }
        host.iface = &iface;
        if (offscreen) host.device = device; // a window's begin_frame advances it instead
        // The guest's local-to-host reads come from the core's VRAM, never paraLLEl's: skip its GPU wait.
        Hacks hacks;
        hacks.unsynced_readbacks = true;
        iface.set_hacks(hacks);
        const char *fpl = std::getenv("HALOGEN_FPLOG");
        // paraLLEl advances the Vulkan frame context (waits on old GPU work) every Nth submit, not each
        const char *fcp = std::getenv("HALOGEN_WINHOST_FCP");
        iface.set_frame_context_period(fcp ? uint32_t(std::atoi(fcp)) : 8u);
        if (const char *cap = std::getenv("HALOGEN_WINHOST_QUEUE_MB")) // 0: unbounded (old behavior)
            host.queueCap = size_t(std::atoi(cap)) << 20;
        if (const char *sd = std::getenv("HALOGEN_WINHOST_SELFDRAIN"))
            host.selfDrain = std::atoi(sd) != 0;
        if (fpl && std::atoi(fpl) >= 2) // FPLOG=2: GPU ms per paraLLEl stage in the fplog pgs line
        {
            DebugMode dm;
            dm.timestamps = true;
            iface.set_debug_mode(dm);
        }
        if (const char *fr = std::getenv("HALOGEN_FEEDREC"))
        { // PATH,A,B
            const std::string v = fr;
            const size_t c1 = v.find(','), c2 = c1 == std::string::npos ? c1 : v.find(',', c1 + 1);
            if (c2 != std::string::npos && (host.recFile = std::fopen(v.substr(0, c1).c_str(), "wb")))
            {
                std::setvbuf(host.recFile, nullptr, _IOFBF, 8u << 20);
                host.recFrom = std::strtoull(v.c_str() + c1 + 1, nullptr, 10);
                host.recTo = std::strtoull(v.c_str() + c2 + 1, nullptr, 10);
            }
            else
                std::fprintf(stderr, "[feedrec] bad HALOGEN_FEEDREC (PATH,A,B) or cannot open: %s\n", fr);
        }
    }
    if (!replayPath.empty())
    { // PGS_WIDESCREEN=1 / W:H: the HUD squeeze on a stream recorded with the projection squeezed
        float a = 0.0f;
        iface.set_hud_squeeze(pgsSqueeze(pgsWideConfig(false), 0.0f, true, a));
        return feedReplay(*device, iface, host, replayPath, pngDir, pngSet);
    }

    // Item 39f: a windowed run without --mc-root/--load-save keeps its card in a fixed
    // folder next to the exe (cards/mc0, seeded from the empty-card fixture when present)
    // instead of a fresh temp copy, so in-game saves persist across sessions.
    std::string fixedCards;
    if (mcRoot.empty() && loadSave.empty())
    {
        const std::string exe = halogen::host::executablePath();
        if (!exe.empty())
        {
            namespace fs = std::filesystem;
            const fs::path cards = fs::path(exe).parent_path() / "cards";
            std::error_code ec;
            if (!fs::is_directory(cards / "mc0", ec))
            {
                fs::create_directories(cards / "mc0", ec);
                for (const auto &candidate : {fs::path(), fs::path(".."), fs::path("../..")})
                {
                    const fs::path fixture = fs::current_path(ec) / candidate / "tests" / "fixtures" / "mc-empty" / "mc0";
                    if (fs::is_directory(fixture, ec))
                    {
                        fs::copy(fixture, cards / "mc0",
                                 fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
                        for (fs::directory_iterator it(cards / "mc0", fs::directory_options::skip_permission_denied, ec), end;
                                 it != end && !ec; it.increment(ec))
                            if (it->path().filename() == ".gitkeep")
                                fs::remove(it->path(), ec);
                        break;
                    }
                }
            }
            if (!ec)
            {
                fixedCards = cards.string();
                std::cerr << "[windows-host] card folder: " << fixedCards << std::endl;
            }
            else
                std::cerr << "[windows-host] cannot use " << cards.string() << ": " << ec.message()
                          << "; falling back to a fresh temp card" << std::endl;
        }
    }

    halogen_core_config cfg{};
    cfg.elf_path = elf.c_str();
    cfg.cd_root = cdRoot.empty() ? nullptr : cdRoot.c_str();
    cfg.mc_root = !mcRoot.empty() ? mcRoot.c_str()
                  : !fixedCards.empty() ? fixedCards.c_str() : nullptr;
    cfg.max_frames = 0; // the host stops itself, after the last present is scanned out
    cfg.present_no_pixels = 1; // paraLLEl-GS draws the GS stream; the CPU frame would go unused
    std::string loadSaveCard; // CARD:SLOT; rfind keeps a drive colon in CARD
    if (!loadSave.empty())
    {
        const size_t c = loadSave.rfind(':');
        if (c == std::string::npos || c == 0 || c + 2 != loadSave.size())
        {
            std::cerr << "[windows-host] bad --load-save: expected CARD:SLOT" << std::endl;
            return 1;
        }
        loadSaveCard = loadSave.substr(0, c);
        cfg.load_save_card = loadSaveCard.c_str();
        cfg.load_save_slot = loadSave[c + 1] - '0';
    }
    host.profile = std::getenv("HALOGEN_FPLOG") != nullptr;
    host.feedTiming = host.profile && std::strstr(std::getenv("HALOGEN_FPLOG"), "feedtime");
    if (host.profile && std::strstr(std::getenv("HALOGEN_FPLOG"), "sampvu")) vuworld::g_workerKickHook = eesamp::attachWorker;
    if (host.profile && std::strstr(std::getenv("HALOGEN_FPLOG"), "samptap")) enginetex::g_workerStartHook = eesamp::attachWorker;
    if (!(host.profile && std::strstr(std::getenv("HALOGEN_FPLOG"), "coarsetimer")))
        halogen::host::requestFineTimers(); // FPLOG token coarsetimer: the old default, for comparison
    const gpudraw::Options gpuOpt = gpudraw::optionsFromEnv(); // used with HALOGEN_GPU_DRAW=1 offscreen
    enginedraw::GpuFrame gf;
    gpudraw::MeshCache gpuMeshes;
    // HALOGEN_WINHOST_GSLOCK: 1 EE feeds, 2 host step feeds, 3 feed thread, 4 (default) queued vsyncs
    const int gsLockMode = std::getenv("HALOGEN_WINHOST_GSLOCK") ? std::atoi(std::getenv("HALOGEN_WINHOST_GSLOCK")) : 4;
    host.directGs = gsLockMode == 1;
    bool feedThread = host.iface && (gsLockMode == 3 || gsLockMode == 4);
    host.queuedVsync = host.iface && gsLockMode == 4;
    if (host.queuedVsync)
        host.selfDrain = false; // the feeder may hold a part-fed batch: no other thread feeds

    if (const char *e = std::getenv("HALOGEN_GPU_DRAW")) g_enhanced = std::atoi(e) != 0; // Vulkan picture default
    if (const char *e = std::getenv("HALOGEN_GPU_PRESENT")) g_enhanced = std::atoi(e) != 0;
    // paraLLEl idles while the Vulkan picture is shown (HALOGEN_WINHOST_PGS_IDLE=0 or FPLOG token pgsfull:
    // it draws everything, as before). Offscreen the G picture counts as shown, except from present
    // pgsorigN (FPLOG token; default 30 before --png-frames) to the last PNG: the F9 switch test.
    const char *fplTok = std::getenv("HALOGEN_FPLOG");
    const float pgsCfg = pgsWideConfig(windowed);
    float pgsAspect = 4.0f / 3.0f; // display aspect of an anamorphic scanout
    bool shownAna = false;         // the scanout shown holds a squeezed 3D view
    if (!windowed && pgsCfg > 0.0f && host.iface)
    { // offscreen: fixed for the run (H PNGs stay the raw scanout, squeezed)
        const float sq = pgsSqueeze(pgsCfg, 0.0f, true, pgsAspect);
        drawdist::setSqueeze(sq);
        host.iface->set_hud_squeeze(sq);
        drawdist::setViewAspect(pgsAspect); // before the core installs the hook: it keeps this value
        std::fprintf(stderr, "[pgswide] offscreen: aspect %.4f, x squeeze %.4f\n", pgsAspect, sq);
    }
    const char *idleEnv = std::getenv("HALOGEN_WINHOST_PGS_IDLE");
    const bool pgsIdleOn = host.iface && !host.directGs && !(idleEnv && std::atoi(idleEnv) == 0) &&
                           !(fplTok && std::strstr(fplTok, "pgsfull"));
    uint64_t pgsOrigAt = pngLo > 30 ? pngLo - 30 : 0;
    if (const char *t = fplTok ? std::strstr(fplTok, "pgsorig") : nullptr)
        pgsOrigAt = std::strtoull(t + 7, nullptr, 10);
    // HALOGEN_CLASSIC_WARM=1: paraLLEl draws while hidden (instant switch); unset: 0 on laptop GPUs
    bool classicWarm = true;
    if (const char *w = std::getenv("HALOGEN_CLASSIC_WARM"))
        classicWarm = std::atoi(w) != 0;
    else if (device)
    {
        const VkPhysicalDeviceProperties &gp = device->get_gpu_properties();
        const std::string n = gp.deviceName;
        classicWarm = gp.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU && n.find("Laptop") == std::string::npos &&
                      n.find("Max-Q") == std::string::npos && n.find("Mobile") == std::string::npos;
    }
    const bool gpuDrawEnv = std::getenv("HALOGEN_GPU_DRAW") && std::atoi(std::getenv("HALOGEN_GPU_DRAW"));
    const char *fadeEnv = std::getenv("HALOGEN_CLASSIC_FADE_MS"), *holdEnv = std::getenv("HALOGEN_CLASSIC_HOLD_MS");
    const double fadeMs = fadeEnv ? std::max(0.0, std::atof(fadeEnv)) : 200.0;
    const int selectHoldMs = holdEnv ? std::atoi(holdEnv) : 500; // 0: SELECT always reaches the game
    if (host.iface && gpuDrawEnv)
        std::fprintf(stderr, "[windows-host] classic switch: warm=%d feed thread=%d fade=%.0f ms select hold=%d ms\n",
                     int(classicWarm), int(feedThread), fadeMs, selectHoldMs);
    if (host.iface)
        std::fprintf(stderr, "[windows-host] paraLLEl feed: gslock=%d feed thread=%d queued vsync=%d\n", gsLockMode,
                     int(feedThread), int(host.queuedVsync));

    halogen_host_ops ops{};
    ops.gs_transfer = &onGsTransfer;
    ops.present = &onPresent;
    if (openHostAudio())
        ops.audio_samples = &onAudio;
    halogen_core *core = halogen_core_create(&cfg, &ops, &host);
    if (!core)
    {
        std::cerr << "[windows-host] core create failed" << std::endl;
        return 1;
    }
    if (window)
        showMode(window); // after core create: it installs enginedraw (gpuEnabled)

    if (feedThread)
        host.feeder = std::thread(feedLoop, std::ref(host));
    else
        eesamp::attachHost();
    // Pacing (item 30): window loop once per FIFO refresh; offscreen simulates it on the 60 Hz loop
    const char *paceEnv = std::getenv("HALOGEN_PACE");
    const bool pace = !(paceEnv && std::atoi(paceEnv) == 0);
    uint64_t frameNs = fps > 0 ? 1000000000ull / fps : 0;
    if (windowed && pace && !fpsGiven)
        frameNs = 0; // the swapchain's FIFO present paces the loop
    const bool hostClock = std::getenv("HALOGEN_HOSTCLOCK") && std::atoi(std::getenv("HALOGEN_HOSTCLOCK")) == 1;
    halogen::host::FramePacer pacer;
    halogen::host::PaceStats naiveRun, pacedRun;
    std::vector<double> tickMs, flipMs, flipMsRun; // loop period; wall ms between paced flips
    std::vector<double> passMs;                    // FPLOG ftdist: host loop pass work, sleep excluded
    std::vector<ftstat::Rec> ftRun;
    const auto pctOf = [](std::vector<double> v, double p)
    {
        if (v.empty()) return 0.0;
        std::sort(v.begin(), v.end());
        return v[std::min(v.size() - 1, size_t(p * double(v.size() - 1) + 0.5))];
    };
    const auto sdOf = [](const std::vector<double> &v)
    {
        if (v.size() < 2) return 0.0;
        double m = 0.0, q = 0.0;
        for (double x : v) m += x;
        m /= double(v.size());
        for (double x : v) q += (x - m) * (x - m);
        return std::sqrt(q / double(v.size() - 1));
    };
    double periodMs = 1000.0 / 60.0; // measured refresh (window) or loop period (offscreen)
    auto lastTick = std::chrono::steady_clock::now(), lastFlip = lastTick;
    uint64_t paceEf = 0;
    uint64_t shownStampNs = 0; // FPLOG tstep: core stamp of the newest engine frame taken
    FILE *flipCsv = nullptr;
    if (const char *p = std::getenv("HALOGEN_TSTEP_CSV"))
        if ((flipCsv = std::fopen((std::string(p) + ".flips.csv").c_str(), "w")))
            std::fprintf(flipCsv, "flip_ns,frame_ns\n");
    constexpr double kField = 1000.0 / 60.0;
    int64_t displayNs = 0; // guest vblank period locked to N measured refreshes (window)
    uint32_t vbRefreshes = 0; // N: refreshes per guest vblank when locked (1 at 60 Hz, 4 at 240 Hz)
    double vbPhaseMs = -1.0;  // EMA: guest vblank deadline to the next pass; the lock steers it to mid-refresh
    int64_t vbCorrNs = 0;     // the lock's period correction
    int64_t prevPassNs = 0;
    uint32_t arrPhase[10] = {}; // FPLOG: drawWaitFinished stamps by tenth of the guest vblank period
    uint32_t takePhase[10] = {}; // FPLOG: refreshes after the latest guest deadline at each take
    std::vector<double> presMs; // FPLOG: wall ms between loop passes (refresh clock: refreshes)
    halogen::host::VblankClock vclock;
    uint32_t refreshes = 1;   // refreshes since the previous pass (refresh clock)
    double refreshMs = 0.0;   // their mean length
    uint32_t swW = 0, swH = 0; // swapchain size at the last present: new engine frames render to it
    ImageHandle nextImg;      // the pending engine frame, drawn on arrival; shown at its flip
    std::vector<double> renderMs; // FPLOG: CPU ms to draw each arriving engine frame
    auto lastPresentAt = std::chrono::steady_clock::now();
    if (windowed && pace && frameNs == 0 && !(std::getenv("HALOGEN_VBLANK_CLOCK") &&
                                              std::atoi(std::getenv("HALOGEN_VBLANK_CLOCK")) == 0))
        std::fprintf(stderr, "[windows-host] pace: refresh clock %s\n",
                     vclock.open(window) ? "DXGI vblank" : "unavailable (FIFO present)");
    constexpr uint64_t kSimNs = 16666667; // offscreen simulated refresh
    uint64_t simT = 0;
    std::deque<std::pair<uint64_t, uint32_t>> simArrivals; // (engine frame stamp ns, frames)
    ImageHandle shownImg, shownScan;
    // F9 from an idle paraLLEl (window): the Vulkan frame stays up to this engine frame. The frame in
    // flight was fed without draws and the first full one lacks its previous frame (bloom): ~3 frames
    uint64_t pgsWarmEf = 0;
    bool pgsHidden = false;
    bool shownEnh = false;
    double mix = g_enhanced ? 0.0 : 1.0; // share of the original picture on screen (window)
    auto mixT = std::chrono::steady_clock::now();
    ImageHandle fadeTmp[2];
    SelectGate selGate;
    uint64_t f9Last = ~0ull;
    uint64_t ipuSeen = 0;
    auto ipuAt = std::chrono::steady_clock::now() - std::chrono::seconds(10);
    auto frameStart = std::chrono::steady_clock::now();
    halogen_pad_state pad{};
    uint64_t steps = 0, written = 0;
    // HALOGEN_FPLOG profile, host thread side: ns in core step, vsync+flush, PNG readback, sleep.
    using clk = std::chrono::steady_clock;
    const auto runStart = clk::now();
    auto lastLog = runStart, loopMark = runStart;
    uint64_t psoSavedCreates = 0; // halogen item 39m: periodic cache save state
    auto psoLastSave = runStart;
    uint64_t stepNs = 0, vsyncNs = 0, pngNs = 0, sleepNs = 0, gifNs = 0;
    uint64_t lastEf = 0, lastPr = 0, lastWait = 0, lastWork = 0, lastIdle = 0;
    while (halogen_core_step(core, &pad, steps * frameNs) == 0 && (!platform || platform->alive(wsi)))
    {
        const bool fifoPaced = windowed && pace && frameNs == 0 && vclock.active(); // a pass per refresh
        const auto passT0 = fifoPaced ? vclock.last() : clk::now(); // the refresh this pass belongs to
        if (host.profile)
        {
            const auto now = clk::now();
            stepNs += uint64_t((now - loopMark).count());
            if (now - lastLog >= std::chrono::seconds(5))
            {
                const double dt = std::chrono::duration<double>(now - lastLog).count();
                const uint64_t ef = halogen_core_engine_frames(core), pr = halogen_core_frame_count(core);
                const uint64_t wait = host.gsWaitNs.load(), work = host.gsWorkNs.load();
                const uint64_t idle = halogen_core_ee_idle_ns(core);
                const auto pct = [dt](uint64_t ns) { return 100.0 * double(ns) / (dt * 1e9); };
                // busy: EE wall ms per engine frame outside scheduler waits (headroom at the cap)
                const double busyMs = ef > lastEf ? (dt * 1e3 - double(idle - lastIdle) / 1e6) / double(ef - lastEf) : 0.0;
                static uint64_t gLast = 0; // gfps: Vulkan pictures drawn per second (the window's new frames)
                const uint64_t gNow = gpudraw::stats().frames;
                std::fprintf(stderr,
                             "[windows-host] fplog t=%.1f present=%llu ef=%llu efps=%.2f pps=%.2f"
                             " host%%: step=%.0f gif=%.0f vsync=%.0f png=%.0f sleep=%.0f"
                             " ee%%: gs_wait=%.1f gs_gif=%.1f busy_ms=%.2f gfps=%.2f tapq=%.1fMB\n",
                             std::chrono::duration<double>(now - runStart).count(),
                             (unsigned long long)pr, (unsigned long long)ef, (ef - lastEf) / dt,
                             (pr - lastPr) / dt, pct(stepNs), pct(gifNs), pct(vsyncNs), pct(pngNs), pct(sleepNs),
                             pct(wait - lastWait), pct(work - lastWork), busyMs, double(gNow - gLast) / dt,
                             double(enginetex::memStats().queuedBytes) / 1048576.0);
                gLast = gNow;
                static int stallDumps = 0; // [tmp] FPLOG token stalldump: thread stacks when ef stops (twice)
                if (ef == lastEf && ef > 0 && stallDumps < 2 && fplTok && std::strstr(fplTok, "stalldump"))
                    ++stallDumps, eesamp::dumpThreads("engine frames stopped");
                lastLog = now;
                lastEf = ef;
                lastPr = pr;
                lastWait = wait;
                lastWork = work;
                lastIdle = idle;
                if (device) logMem(*device, gpuMeshes, std::chrono::duration<double>(now - runStart).count());
                ps2fpenv::report("5s", 0);
                ps2prefault::reportBigNew("5s", 0);
                logHostAudio("t");
                { // halogen item 39m: driver pipeline creates and their wall time
                    const auto st = psoStats();
                    std::fprintf(stderr, "[windows-host] pso creates=%llu ms=%.1f pgsvar=%zu\n",
                                 (unsigned long long)st.creates, st.ms,
                                 host.iface ? host.iface->get_used_ubershader_variants().size() : size_t(0));
                }
                if (ftstat::on())
                { // per engine frame (EE side) and per host loop pass; the run line covers t >= 90 s
                    std::vector<ftstat::Rec> recs;
                    ftstat::take(recs);
                    printFtdist("5s", recs, 3);
                    const uint64_t from = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                                       (runStart + std::chrono::seconds(90)).time_since_epoch())
                                                       .count());
                    for (const ftstat::Rec &r : recs)
                        if (r.endNs >= from) ftRun.push_back(r);
                    static uint64_t lateL = 0, vbL = 0, overL = 0, waitsL = 0;
                    const uint64_t late = g_eeVblankLateNs.load(), vbs = g_eeVblankCount.load();
                    const uint64_t over = g_eePaceOverNs.load(), waits = g_eePaceWaits.load();
                    uint64_t lateMax = 0, overMax = 0;
                    for (const ftstat::Rec &r : recs)
                        lateMax = std::max(lateMax, r.vbLateMaxNs), overMax = std::max(overMax, r.paceOverMaxNs);
                    std::fprintf(stderr, "[windows-host] fthost vblanks=%llu late avg/max=%.3f/%.2fms pacewaits=%llu"
                                 " over avg/max=%.3f/%.2fms pass p50/p99/max=%.2f/%.2f/%.2fms passes=%zu\n",
                                 (unsigned long long)(vbs - vbL), vbs > vbL ? (late - lateL) / 1e6 / double(vbs - vbL) : 0.0,
                                 lateMax / 1e6, (unsigned long long)(waits - waitsL),
                                 waits > waitsL ? (over - overL) / 1e6 / double(waits - waitsL) : 0.0, overMax / 1e6,
                                 pctOf(passMs, 0.5), pctOf(passMs, 0.99), pctOf(passMs, 1.0), passMs.size());
                    lateL = late, vbL = vbs, overL = over, waitsL = waits;
                    passMs.clear();
                }
                std::fprintf(stderr, "[windows-host] feed pkts=%llu MB=%.1f image=%llu image_ms=%.1f slow=%llu slow_ms=%.1f"
                             " idle=%d capwaits=%llu selfdrains=%llu yields=%llu\n",
                             (unsigned long long)host.feedPackets, host.feedBytes / 1e6,
                             (unsigned long long)host.feedImage, host.feedImageNs / 1e6,
                             (unsigned long long)host.feedSlow, host.feedSlowNs / 1e6, int(host.pgsIdle.load()),
                             (unsigned long long)host.capWaits.exchange(0), (unsigned long long)host.selfDrains.exchange(0),
                             (unsigned long long)host.feedYields);
                host.feedYields = 0;
                host.feedPackets = host.feedBytes = host.feedSlow = host.feedSlowNs = 0;
                {
                    char nv[96], pc[96];
                    pacer.naive.format(nv, sizeof(nv), periodMs);
                    pacer.paced.format(pc, sizeof(pc), periodMs);
                    char hs[96];
                    pacer.paced.hist(hs, sizeof(hs));
                    std::fprintf(stderr, "[windows-host] pace %s period=%.2fms hold=%u ef_int=%.2f naive %s | paced %s"
                                 " %s p50/p99=%.1f/%.1fms sd=%.2fms drops=%llu holds[%s] present p50/p99=%.2f/%.2fms"
                                 " sd=%.2fms n=%zu vb=%u phase=%.2fms\n",
                                 !pace ? "off" : windowed ? "vsync" : "sim", periodMs, pacer.hold(),
                                 pacer.interval(), nv, pc, windowed ? "wall" : "loop", pctOf(flipMs, 0.5),
                                 pctOf(flipMs, 0.99), sdOf(flipMs), (unsigned long long)pacer.dropped(), hs,
                                 pctOf(presMs, 0.5), pctOf(presMs, 0.99), sdOf(presMs), presMs.size(), vbRefreshes,
                                 vbPhaseMs);
                    presMs.clear();
                    std::fprintf(stderr, "[windows-host] pace late passes=%llu (refresh run without a wait) render"
                                 " p50/p99=%.2f/%.2fms\n", (unsigned long long)vclock.takeLateRuns(),
                                 pctOf(renderMs, 0.5), pctOf(renderMs, 0.99));
                    renderMs.clear();
                    std::fprintf(stderr, "[windows-host] pace arrivals by tenth of a guest vblank after its deadline:");
                    for (uint32_t &a : arrPhase) std::fprintf(stderr, " %u", a), a = 0;
                    std::fprintf(stderr, " | takes by refresh after it:");
                    for (uint32_t &a : takePhase) std::fprintf(stderr, " %u", a), a = 0;
                    std::fprintf(stderr, "\n");
                    for (uint32_t h : pacer.naive.holds) naiveRun.add(h);
                    for (uint32_t h : pacer.paced.holds) pacedRun.add(h);
                    flipMsRun.insert(flipMsRun.end(), flipMs.begin(), flipMs.end());
                    pacer.naive.clear();
                    pacer.paced.clear();
                    flipMs.clear();
                }
                host.feedImage = host.feedImageNs = 0;
                if (host.iface)
                { // where paraLLEl blocks: count/ms per site (submit holds nextfc; pressure holds render+submit)
                    std::unique_lock<std::mutex> sl(host.gsMutex, std::defer_lock);
                    if (feedThread)
                    { // as lockGs: a feeder that always has data re-takes an unfair mutex at once
                        host.hostWants.store(true, std::memory_order_release);
                        sl.lock();
                        host.hostWants.store(false, std::memory_order_release);
                    }
                    const StallStats st = host.iface->consume_stall_stats();
                    const FlushStats fs = host.iface->consume_flush_stats();
                    static double gpuLast[int(TimestampType::Count)] = {};
                    double gpu[int(TimestampType::Count)];
                    for (int i = 0; i < int(TimestampType::Count); ++i)
                    {
                        const double t = host.iface->get_accumulated_timestamps(TimestampType(i));
                        gpu[i] = (t - gpuLast[i]) * 1e3;
                        gpuLast[i] = t;
                    }
                    if (sl.owns_lock()) sl.unlock();
                    std::fprintf(stderr, "[windows-host] pgs prims=%u passes=%u copies=%u palettes=%u scratchMB=%.0f"
                                 " imageMB=%.0f why=%llu/%llu/%llu/%llu/%llu/%llu gpu_ms sync=%.0f copy=%.0f pal=%.0f"
                                 " tex=%.0f setup=%.0f bin=%.0f shade=%.0f rb=%.0f vsync=%.0f\n",
                                 fs.num_primitives, fs.num_render_passes, fs.num_copies, fs.num_palette_updates,
                                 fs.allocated_scratch_memory / 1e6, fs.allocated_image_memory / 1e6,
                                 (unsigned long long)st.pressure_why[0], (unsigned long long)st.pressure_why[1],
                                 (unsigned long long)st.pressure_why[2], (unsigned long long)st.pressure_why[3],
                                 (unsigned long long)st.pressure_why[4], (unsigned long long)st.pressure_why[5],
                                 gpu[0], gpu[1], gpu[2], gpu[3], gpu[4], gpu[5], gpu[6], gpu[7], gpu[8]);
                    static const char *names[STALL_COUNT] = {"wait_tl", "submit", "nextfc", "render",
                                                             "mkimage", "cacheup", "transfer", "pressure"};
                    std::string line = "[windows-host] stall";
                    for (int i = 0; i < STALL_COUNT; ++i)
                    {
                        char b[64];
                        std::snprintf(b, sizeof(b), " %s=%llu/%.1f", names[i], (unsigned long long)st.count[i],
                                      st.ns[i] / 1e6);
                        line += b;
                    }
                    std::fprintf(stderr, "%s\n", line.c_str());
                }
                stepNs = vsyncNs = pngNs = sleepNs = gifNs = 0;
            }
        }
        // Scripted input first, then the live controller ORs onto it.
        if (host.padScriptEngine && !host.padScript.empty())
            host.padHeld = halogen::host::padScriptAdvance(host.padScript, halogen_core_engine_frames(core));
        pad.buttons = host.padHeld.buttons;
        pollController(host, pad); // keyboard always, plus the first controller if any
        if (windowed) gateSelect(selGate, pad, host.padHeld.buttons, selectHoldMs);
        if (const uint64_t mb = g_ipuMacroblocks.load(std::memory_order_relaxed); mb != ipuSeen)
            ipuSeen = mb, ipuAt = clk::now(); // a PSS movie decoded a frame
        static const uint64_t f9Every = [&] { // FPLOG token f9everyN: F9 every N presents (switch test)
            const char *t = fplTok ? std::strstr(fplTok, "f9every") : nullptr;
            return t ? std::strtoull(t + 7, nullptr, 10) : 0ull;
        }();
        if (f9Every && host.lastPresent != ~0ull && host.lastPresent > 0 && host.lastPresent % f9Every == 0 &&
            host.lastPresent != f9Last)
        {
            f9Last = host.lastPresent;
            g_toggleReq = true;
            std::fprintf(stderr, "[windows-host] f9 test: switch at present %llu to %s\n",
                         (unsigned long long)f9Last, g_enhanced ? "original" : "enhanced");
        }
        if (g_toggleReq.exchange(false))
        {
            if (clk::now() - ipuAt < std::chrono::seconds(1))
                std::fprintf(stderr, "[windows-host] picture switch ignored: movie playing\n");
            else
            {
                g_enhanced = !g_enhanced;
                if (window) showMode(window);
            }
        }
        // A scripted stick axis wins where the live input is centred (the core reads 0 as centre).
        uint8_t *axes[4] = {&pad.lx, &pad.ly, &pad.rx, &pad.ry};
        for (int i = 0; i < 4; ++i)
            if (*axes[i] == 0x80 && host.padHeld.axis[i] != 0x80)
                *axes[i] = host.padHeld.axis[i] ? host.padHeld.axis[i] : 1;
        halogen_gs_regs regs{};
        halogen_core_gs_regs(core, &regs);
        host.dump.setRegs(&regs);
        const bool presented = host.newPresent;
        host.newPresent = false;
        // Device work below (feed, vsync, present, frame context) is serialized by gsMutex.
        std::unique_lock<std::mutex> gsLock(host.gsMutex, std::defer_lock);
        const auto lockGs = [&]()
        {
            host.hostWants.store(true, std::memory_order_release);
            gsLock.lock();
            host.hostWants.store(false, std::memory_order_release);
        };
        if (pgsIdleOn)
        { // offscreen: lastPresent is the newest present, so the stream after present N is drawn
            const uint64_t f = host.lastPresent;
            const bool idle = enginedraw::gpuEnabled() && g_enhanced && !classicWarm &&
                              (windowed ? bool(shownImg) && mix <= 0.0 : !(f != ~0ull && f >= pgsOrigAt && f <= pngHi));
            if (idle != host.pgsIdle.load(std::memory_order_relaxed))
            {
                std::fprintf(stderr, "[windows-host] paraLLEl %s at present %llu\n", idle ? "idle" : "draws",
                             (unsigned long long)f);
                host.pgsIdle.store(idle, std::memory_order_relaxed);
                if (!idle) pgsWarmEf = halogen_core_engine_frames(core) + 4;
                enginetex::setForwardIdle(idle); // from the next engine frame end
            }
            const bool hidden = enginedraw::gpuEnabled() && g_enhanced && classicWarm && feedThread &&
                                (windowed ? bool(shownImg) && mix <= 0.0 : !(f != ~0ull && f >= pgsOrigAt && f <= pngHi));
            if (hidden != pgsHidden)
            { // warm and not shown: the EE does not wait each frame for paraLLEl to have the whole frame
                pgsHidden = hidden;
                enginetex::setForwardHidden(hidden);
            }
        }
        if (host.iface && !host.directGs && !host.queuedVsync && (!feedThread || presented))
        {
            const auto d0 = clk::now();
            lockGs();
            drainGsLocked(host); // with the feed thread: only the tail queued since its last pass
            gifNs += uint64_t((clk::now() - d0).count());
        }
        if (host.iface && (presented || fifoPaced))
        {
            const auto v0 = clk::now();
            if (host.queuedVsync)
            { // the feeder scans out at this point of the stream; a PNG present waits for it
                if (presented)
                {
                    const VsyncRec rec{regs, host.lastPresent};
                    const uint32_t hdr[2] = {kVsyncMark, uint32_t(sizeof(rec))};
                    std::lock_guard<std::mutex> lk(host.queueMutex);
                    const auto *h = reinterpret_cast<const uint8_t *>(hdr);
                    const auto *r = reinterpret_cast<const uint8_t *>(&rec);
                    host.gsQueue.insert(host.gsQueue.end(), h, h + 8);
                    host.gsQueue.insert(host.gsQueue.end(), r, r + sizeof(rec));
                }
                if (presented && offscreen && pngSet.contains(host.lastPresent))
                {
                    std::unique_lock<std::mutex> lk(host.vsyncMutex);
                    host.vsyncCv.wait_for(lk, std::chrono::seconds(10),
                                          [&] { return host.vsyncDone > host.lastPresent; });
                }
            }
            else
            {
                if (!gsLock.owns_lock() && (presented || !fifoPaced))
                    lockGs(); // refresh clock: device work only, never a wait, under the lock
                if (presented)
                    doVsync(*host.iface, regs, host);
            }
            vsyncNs += uint64_t((clk::now() - v0).count());
            ScanoutResult local;
            {
                std::lock_guard<std::mutex> lk(host.scanoutMutex);
                local = host.latestScanout;
            }
            // One display refresh (window: a FIFO present; offscreen: a loop pass, simulated vsync)
            const auto tnow = clk::now();
            const double passMsNow = fifoPaced && refreshMs > 0.0
                                         ? refreshMs : std::chrono::duration<double, std::milli>(tnow - lastTick).count();
            tickMs.push_back(passMsNow);
            if (host.profile)
                presMs.push_back(passMsNow);
            lastTick = tnow;
            if (tickMs.size() >= 240)
            {
                if (windowed)
                { // the mean when no pass stalled: FIFO return jitter (Optimus, DWM) averages out
                    const double med = pctOf(tickMs, 0.5);
                    double sum = 0.0;
                    for (double t : tickMs) sum += t;
                    periodMs = pctOf(tickMs, 1.0) < med * 3.0 ? sum / double(tickMs.size()) : med;
                }
                tickMs.clear();
                SDL_DisplayMode dm{};
                const double nominalMs = window && SDL_GetWindowDisplayMode(window, &dm) == 0 && dm.refresh_rate > 0
                                             ? 1000.0 / dm.refresh_rate : 0.0;
                if (windowed && frameNs == 0 && periodMs < (nominalMs > 0.0 ? nominalMs * 0.6 : 2.0))
                { // FIFO is not blocking (driver override): back to sleep pacing
                    frameNs = 1000000000ull / 60;
                    frameStart = tnow;
                    std::fprintf(stderr, "[windows-host] pace: present does not block (%.2f ms, display %.2f ms);"
                                 " 60 Hz sleep\n", periodMs, nominalMs);
                }
                if (windowed && frameNs == 0 && hostClock)
                { // guest vblanks every N refreshes when N of them make 59.94/60.0x Hz (60, 120, 240 Hz)
                    const double n = std::max(1.0, std::round(kField / periodMs)), f = periodMs * n;
                    vbRefreshes = std::abs(f - kField) < kField * 0.015 ? uint32_t(n) : 0u;
                    displayNs = vbRefreshes ? int64_t(f * 1e6) : 0;
                }
            }
            // Guest vblank deadlines (a regular grid) passed since the last pass: the flip refreshes
            bool guestVb = presented;
            const int64_t passNs = std::chrono::duration_cast<std::chrono::nanoseconds>(passT0.time_since_epoch()).count();
            if (const int64_t vbNext = g_eeVblankNextNs.load(); hostClock && fifoPaced && vbNext)
            {
                const int64_t per = g_eeHostVblankPeriodNs.load() > 0 ? g_eeHostVblankPeriodNs.load() : 16666667;
                const auto idx = [&](int64_t t) { return int64_t(std::floor(double(t - vbNext) / double(per))); };
                guestVb = prevPassNs && idx(passNs) > idx(prevPassNs);
                const double d = double(passNs - vbNext - idx(passNs) * per) / 1e6; // since the latest deadline
                if (guestVb && displayNs && d >= 0.0 && d < periodMs)
                { // phase lock: deadline at mid-refresh, so no jitter moves it across a pass
                    vbPhaseMs = vbPhaseMs < 0.0 ? d : vbPhaseMs * 0.9 + d * 0.1;
                    vbCorrNs = int64_t(std::clamp((vbPhaseMs - periodMs * 0.5) * 0.02, -0.002 * kField,
                                                  0.002 * kField) * 1e6); // d over half: deadline early, lengthen
                }
            }
            prevPassNs = passNs;
            if (hostClock && pace && windowed)
            {
                const int64_t want = displayNs ? displayNs + (fifoPaced ? vbCorrNs : 0) : 0;
                static int64_t told = -1;
                if (want != g_eeHostVblankPeriodNs.load())
                    g_eeHostVblankPeriodNs.store(want);
                if (std::abs(double(displayNs - told)) > 20000.0)
                {
                    told = displayNs;
                    std::fprintf(stderr, "[windows-host] pace: refresh %.3f ms, guest vblank %.3f ms (%u refreshes)\n",
                                 periodMs, displayNs ? double(displayNs) / 1e6 : kField, vbRefreshes);
                }
            }
            const uint64_t efNow = halogen_core_engine_frames(core);
            const uint32_t newEf = uint32_t(efNow - paceEf);
            paceEf = efNow;
            const bool gpuOn = windowed && enginedraw::gpuEnabled();
            const bool enh = gpuOn && g_enhanced; // the picture switched to; mix follows it
            bool arrived = newEf > 0;
            if (gpuOn && (enh || classicWarm || mix < 1.0)) // warm: Vulkan frames stay current while hidden
            {
                const bool took = enginedraw::gpuTake(gf);
                if (took && host.profile && g_eeVblankNextNs.load())
                { // where engine frames end within a guest vblank (the flip happens at its deadline)
                    const double per = g_eeHostVblankPeriodNs.load() > 0 ? double(g_eeHostVblankPeriodNs.load()) : 16666667.0;
                    const double ph = double(int64_t(halogen_core_engine_frame_ns(core)) - g_eeVblankNextNs.load()) / per;
                    ++arrPhase[std::clamp(int((ph - std::floor(ph)) * 10.0), 0, 9)];
                    const double tp = double(int64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          passT0.time_since_epoch()).count()) - g_eeVblankNextNs.load()) / per;
                    ++takePhase[std::clamp(int((tp - std::floor(tp)) * per / 1e6 / periodMs), 0, 9)];
                }
                if (enh) arrived = took;
                if (took) shownStampNs = halogen_core_engine_frame_ns(core);
                if (took)
                {
                    if (!gsLock.owns_lock())
                        lockGs();
                    handOver(*device, gpuMeshes, gf, gpuOpt.evictAge);
                    if (fifoPaced && enh && swW && !gf.draws.empty())
                    { // drawn now, so its flip is a blit: the present never waits on the render
                        gpudraw::Options opt = gpuOpt;
                        opt.width = swW;
                        opt.height = swH;
                        const auto r0 = clk::now();
                        nextImg = gpudraw::render(*device, gpuMeshes, gf, opt);
                        renderMs.push_back(std::chrono::duration<double, std::milli>(clk::now() - r0).count());
                    }
                }
            }
            bool pacedFlip = false;
            if (windowed && fifoPaced && hostClock)
                pacedFlip = pacer.tickVblank(arrived, newEf, guestVb, refreshes, vbRefreshes / 2u);
            else if (windowed)
                pacedFlip = pacer.tick(arrived, newEf);
            else
            { // simulated vsync: 60 Hz ticks of wall time, frames placed by the core's own stamps
                if (newEf)
                    simArrivals.emplace_back(halogen_core_engine_frame_ns(core), newEf);
                const uint64_t nowNs = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                                    tnow.time_since_epoch()).count());
                if (!simT)
                    simT = nowNs;
                for (; simT + kSimNs * 2 <= nowNs; simT += kSimNs) // lag: stamps up to the tick are in
                {
                    uint32_t n = 0;
                    while (!simArrivals.empty() && simArrivals.front().first <= simT + kSimNs)
                        n += simArrivals.front().second, simArrivals.pop_front();
                    pacer.tick(n > 0, n);
                }
                periodMs = kSimNs / 1e6;
            }
            if (windowed ? (pace ? pacedFlip : arrived) : newEf > 0)
            { // window: the flips shown; offscreen: new frames per loop pass (the unpaced window)
                flipMs.push_back(std::chrono::duration<double, std::milli>(tnow - lastFlip).count());
                lastFlip = tnow;
                if (flipCsv && windowed)
                    std::fprintf(flipCsv, "%lld,%llu\n", (long long)std::chrono::duration_cast<std::chrono::nanoseconds>(
                                     tnow.time_since_epoch()).count(),
                                 (unsigned long long)(enh ? shownStampNs : halogen_core_engine_frame_ns(core)));
            }
            if (!host.profile && pacer.naive.holds.size() > 4096)
                pacer.naive.clear(), pacer.paced.clear(), flipMs.clear(); // stats only print with FPLOG
            const bool show = !pace || pacedFlip || enh != shownEnh; // window: a new picture now
            shownEnh = enh;
            if (offscreen)
            {
                const uint64_t f = host.lastPresent;
                if (!gsLock.owns_lock())
                    lockGs(); // PNG readback and the frame context below are device work
                if (pngSet.contains(f) && local.image)
                {
                    const auto p0 = clk::now();
                    char name[32];
                    std::snprintf(name, sizeof(name), "frame_%06llu_H.png",
                                  static_cast<unsigned long long>(f));
                    if (saveScanout(*device, *local.image, (std::filesystem::path(pngDir) / name).string()))
                        ++written;
                    if (pgsCfg > 0.0f)
                        std::fprintf(stderr, "[pgswide] present %llu anamorphic=%d\n", (unsigned long long)f,
                                     int(local.anamorphic));
                    if (pgsCfg > 0.0f || (fplTok && std::strstr(fplTok, "pgsshown")))
                    { // the window's picture at 1280x720 (frame_N_S.png): pillarbox, or anamorphic at its aspect
                        auto x = device->create_image(
                            ImageCreateInfo::render_target(1280, 720, VK_FORMAT_R8G8B8A8_UNORM));
                        auto cmd = device->request_command_buffer();
                        RenderPassInfo rp;
                        rp.num_color_attachments = 1;
                        rp.color_attachments[0] = &x->get_view();
                        rp.clear_attachments = 1;
                        rp.store_attachments = 1;
                        rp.clear_color[0].float32[3] = 1.0f;
                        cmd->begin_render_pass(rp);
                        cmd->end_render_pass();
                        blit(*cmd, *x, *local.image, 0, 0, local.anamorphic ? pgsAspect : 4.0f / 3.0f);
                        cmd->image_barrier(*x, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                           VK_ACCESS_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                           VK_ACCESS_TRANSFER_READ_BIT);
                        device->submit(cmd);
                        std::snprintf(name, sizeof(name), "frame_%06llu_S.png", static_cast<unsigned long long>(f));
                        saveScanout(*device, *x, (std::filesystem::path(pngDir) / name).string());
                    }
                    pngNs += uint64_t((clk::now() - p0).count());
                }
                bool took = false;
                if (enginedraw::gpuEnabled() && f + 60 >= pngLo && f <= pngHi)
                { // the first capture hands over every mesh and texture and can outlast the 60 presents
                    took = enginedraw::gpuTake(gf);
                    const auto w0 = clk::now();
                    while (!took && f >= pngLo && gf.draws.empty() && clk::now() - w0 < std::chrono::seconds(20))
                    { // a G picture is due and none has come yet: wait for the capture, not the next present
                        std::this_thread::sleep_for(std::chrono::milliseconds(5));
                        took = enginedraw::gpuTake(gf);
                    }
                    if (!took && f >= pngLo && gf.draws.empty())
                        std::fprintf(stderr, "[gpudraw] present=%llu: no engine frame after 20 s\n",
                                     static_cast<unsigned long long>(f));
                }
                // FPLOG token gpulive: every engine frame handed over and drawn, as in the window
                static const bool gpuLive = fplTok && std::strstr(fplTok, "gpulive");
                const bool liveFrame = gpuLive && enginedraw::gpuEnabled() && !(f + 60 >= pngLo && f <= pngHi) &&
                                       (g_enhanced || !f9Every); // f9 test: no takes while the original shows
                if (liveFrame) took = enginedraw::gpuTake(gf);
                if (took)
                { // gf stays the newest: presents outpace engine frames
                    static int checks = 0;
                    if (gpuOpt.vtxCheck && !gf.meshes.empty() && checks++ < 3)
                    { // as configured, and with the other aspect rule (4:3 display / square pixels)
                        gpudraw::vertexCheck(gpuOpt, gf);
                        gpudraw::Options other = gpuOpt;
                        other.aspect = gpuOpt.aspect > 0.0f ? 0.0f : 4.0f / 3.0f;
                        gpudraw::vertexCheck(other, gf);
                    }
                    handOver(*device, gpuMeshes, gf, gpuOpt.evictAge);
                    if (liveFrame && !gf.draws.empty()) gpudraw::render(*device, gpuMeshes, gf, gpuOpt);
                    static const bool lcheck = [] { const char *v = std::getenv("HALOGEN_GPU_LIGHT_CHECK"); return v && std::atoi(v); }();
                    static uint64_t lchecks = 0;
                    if (lcheck && !gf.draws.empty() && lchecks++ % 120u == 0u)
                        gpudraw::lightCheck(*device, gpuMeshes, gf, gpuOpt);
                }
                if (enginedraw::gpuEnabled() && pngSet.contains(f) && !gf.draws.empty())
                { // the newest engine frame drawn before this present, next to the scanout
                    char name[32];
                    std::snprintf(name, sizeof(name), "frame_%06llu_G.png", static_cast<unsigned long long>(f));
                    const gpudraw::Options &opt = gpuOpt;
                    auto img = gpudraw::render(*device, gpuMeshes, gf, opt);
                    const bool ok = img && saveScanout(*device, *img, (std::filesystem::path(pngDir) / name).string());
                    if (const char *lc = std::getenv("HALOGEN_GPU_LIGHT_CHECK"); ok && lc && std::atoi(lc))
                    { // the EE's lighting of the same frame (frame_N_C.png)
                        gpudraw::Options cpu = opt;
                        cpu.cpuLight = true;
                        char cname[32];
                        std::snprintf(cname, sizeof(cname), "frame_%06llu_C.png", static_cast<unsigned long long>(f));
                        if (auto ci = gpudraw::render(*device, gpuMeshes, gf, cpu))
                            saveScanout(*device, *ci, (std::filesystem::path(pngDir) / cname).string());
                    }
                    if (img && local.image && fplTok && std::strstr(fplTok, "fadetest"))
                    { // the window's crossfade at its midpoint, offscreen (frame_N_X.png)
                        static ImageHandle tmp[2];
                        auto x = device->create_image(ImageCreateInfo::render_target(opt.width, opt.height,
                                                                                     VK_FORMAT_R8G8B8A8_UNORM));
                        auto cmd = device->request_command_buffer();
                        composite(*device, *cmd, *img, *local.image, 0.5f, tmp, x.get());
                        cmd->image_barrier(*x, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                           VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                           VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                           VK_ACCESS_TRANSFER_READ_BIT);
                        device->submit(cmd);
                        std::snprintf(name, sizeof(name), "frame_%06llu_X.png", static_cast<unsigned long long>(f));
                        saveScanout(*device, *x, (std::filesystem::path(pngDir) / name).string());
                    }
                    std::fprintf(stderr,
                                 "[gpudraw] present=%llu ef=%llu draws=%zu meshes=%zu uploads=%llu evicted=%llu %ux%u %s"
                                 " xyoff=%.1f,%.1f scissor=%u-%u,%u-%u fbp=%u fbw=%u smode2=%llx dispfb2=%llx display2=%llx"
                                 " clear=%08x fge=%zu\n",
                                 static_cast<unsigned long long>(f), static_cast<unsigned long long>(gf.frame),
                                 gf.draws.size(), gpuMeshes.entries.size(),
                                 static_cast<unsigned long long>(gpuMeshes.uploads),
                                 static_cast<unsigned long long>(gpuMeshes.evicted), opt.width, opt.height,
                                 ok ? name : "FAILED",
                                 gf.ofx, gf.ofy, gf.scissor[0], gf.scissor[1], gf.scissor[2], gf.scissor[3], gf.fbp,
                                 gf.fbw, static_cast<unsigned long long>(regs.smode2),
                                 static_cast<unsigned long long>(regs.dispfb2),
                                 static_cast<unsigned long long>(regs.display2), gf.hud.clear,
                                 size_t(std::count_if(gf.draws.begin(), gf.draws.end(),
                                                      [](const auto &d) { return (d.tex.prim & 0x20u) != 0; })));
                }
                if (!host.queuedVsync) // GSLOCK 4: the feeder does it after each vsync
                    device->next_frame_context();
            }
            else if (fifoPaced && !show && !(mix > 0.0 && mix < 1.0) && shownImg &&
                     clk::now() - lastPresentAt < std::chrono::milliseconds(250))
            { // the refresh clock: FIFO keeps the held picture up; no present, no wait
            }
            else if ((gsLock.owns_lock() || (lockGs(), true)) &&
                     (!host.queuedVsync || (host.iface->flush(), true)) && // begin_frame drains open cmds
                     wsi.begin_frame())
            {
                lastPresentAt = clk::now();
                { // the cull follows the picture shown: the window's aspect; original (F9): PGS_WIDESCREEN's
                    const auto &sc = device->get_swapchain_view().get_image();
                    const float sa = sc.get_height() ? float(sc.get_width()) / float(sc.get_height()) : 0.0f;
                    float pa = 0.0f;
                    const float sq = pgsSqueeze(pgsCfg, sa, !enh, pa);
                    static float lastSq = 1.0f;
                    if (sq != lastSq)
                        std::fprintf(stderr, "[pgswide] window aspect %.4f: x squeeze %.4f\n", pa, sq);
                    lastSq = sq;
                    drawdist::setSqueeze(sq);
                    if (host.iface) host.iface->set_hud_squeeze(sq);
                    pgsAspect = sq < 1.0f ? pa : 4.0f / 3.0f;
                    if (drawdist::wide())
                        drawdist::setViewAspect(!enh ? (sq < 1.0f ? pa : 0.0f)
                                                     : gpuOpt.aspect > 0.0f ? gpuOpt.aspect : sa);
                }
                ImageHandle gpuImg;
                { // mix moves toward the picture switched to once it can be shown: paraLLEl warm, a Vulkan frame
                    const auto now = clk::now();
                    const double step = fadeMs > 0.0 ? std::chrono::duration<double, std::milli>(now - mixT).count() / fadeMs
                                                     : 1.0;
                    mixT = now;
                    if (!gpuOn) mix = 1.0;
                    else if (!enh && mix < 1.0 && efNow >= pgsWarmEf && local.image) mix = std::min(1.0, mix + step);
                    else if (enh && mix > 0.0 && !gf.draws.empty()) mix = std::max(0.0, mix - step);
                }
                if (gpuOn && mix < 1.0)
                { // the newest engine frame drawn at the window size, held while paced
                    const uint32_t w = device->get_swapchain_view().get_image().get_width();
                    const uint32_t h = device->get_swapchain_view().get_image().get_height();
                    const bool resized = !shownImg || shownImg->get_width() != w || shownImg->get_height() != h;
                    swW = w, swH = h;
                    if (show && !(mix > 0.0) && nextImg && nextImg->get_width() == w && nextImg->get_height() == h)
                        shownImg = nextImg; // drawn when it arrived
                    else if ((show || resized || mix > 0.0) && !gf.draws.empty())
                    {
                        gpudraw::Options opt = gpuOpt;
                        opt.width = w;
                        opt.height = h;
                        shownImg = gpudraw::render(*device, gpuMeshes, gf, opt);
                    }
                    gpuImg = shownImg;
                }
                if (enh || show || !shownScan || (mix > 0.0 && mix < 1.0))
                {
                    shownScan = local.image; // enhanced: the fallback until the first engine frame
                    shownAna = local.anamorphic;
                }
                const float scanAspect = shownAna ? pgsAspect : 4.0f / 3.0f; // never stretched
                auto cmd = device->request_command_buffer();
                if (gpuImg && shownScan && mix > 0.0 && mix < 1.0)
                    composite(*device, *cmd, *gpuImg, *shownScan, float(mix), fadeTmp, nullptr, scanAspect);
                else
                {
                    auto rp = device->get_swapchain_render_pass(SwapchainRenderPass::ColorOnly);
                    rp.clear_color[0].float32[0] = 0.0f;
                    rp.clear_color[0].float32[1] = 0.0f;
                    rp.clear_color[0].float32[2] = 0.0f;
                    rp.clear_color[0].float32[3] = 1.0f;
                    cmd->begin_render_pass(rp);
                    cmd->end_render_pass();
                    if (gpuImg && mix < 1.0)
                        blit(*cmd, device->get_swapchain_view().get_image(), *gpuImg, 0, 0);
                    else if (shownScan)
                        blit(*cmd, device->get_swapchain_view().get_image(), *shownScan, 0, 0, scanAspect);
                }
                device->submit(cmd);
                wsi.end_frame();
            }
            else if (frameNs == 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(5)); // minimized: no FIFO wait
        }
        if (gsLock.owns_lock())
            gsLock.unlock(); // the feed thread runs while this one steps and sleeps
        if (windowed && frameNs == 0 && !presented && !(fifoPaced && host.iface))
            std::this_thread::sleep_for(std::chrono::milliseconds(2)); // nothing to present: no FIFO wait

        ++steps;
        if (device && !g_psoCachePath.empty() && (steps % 512) == 0)
        { // halogen item 39m: save the cache periodically while new pipelines keep appearing
            const auto st = psoStats();
            if (st.creates != psoSavedCreates && clk::now() - psoLastSave >= std::chrono::seconds(120))
            {
                std::lock_guard<std::mutex> lk(host.gsMutex); // gsMutex serializes device work
                psoCacheSave(*device, "periodic");
                psoSavedCreates = st.creates;
                psoLastSave = clk::now();
            }
        }
        if (host.iface && (steps % 512) == 0)
            pgsVariantSave(*host.iface, "periodic"); // halogen item 60: a new variant seen
        // Hot-plug: rescan whenever the joystick count changes (events are pumped by WSI).
        if (windowed && (steps % 60) == 0 && SDL_NumJoysticks() != host.joystickCount)
            rescanControllers(host);
        if (maxFrames && halogen_core_frame_count(core) >= maxFrames)
            break;
        if (maxSeconds && clk::now() - runStart >= std::chrono::seconds(maxSeconds))
            break;
        if (host.profile && ftstat::on())
            passMs.push_back(std::chrono::duration<double, std::milli>(clk::now() - loopMark).count());
        if (fifoPaced)
        { // the next refresh, no lock held
            const auto v0 = vclock.last();
            refreshes = vclock.wait(periodMs);
            refreshMs = refreshes ? std::chrono::duration<double, std::milli>(vclock.last() - v0).count() / refreshes : 0.0;
            refreshes = std::max(refreshes, 1u);
        }
        else if (frameNs)
        {
            frameStart += std::chrono::nanoseconds(frameNs);
            const auto now = std::chrono::steady_clock::now();
            if (now < frameStart)
            {
                std::this_thread::sleep_until(frameStart);
                sleepNs += uint64_t((clk::now() - now).count());
            }
            else frameStart = now;
        }
        loopMark = clk::now();
    }

    host.feedStop = true;
    if (host.feeder.joinable())
        host.feeder.join();
    {
        std::lock_guard<std::mutex> lk(host.queueMutex);
        host.queueCap = 0; // the EE may still transfer while it stops: never wait for a drain now
    }
    host.queueDrained.notify_all();
    if (flipCsv) std::fclose(flipCsv);
    if (host.profile)
    {
        for (uint32_t h : pacer.naive.holds) naiveRun.add(h);
        for (uint32_t h : pacer.paced.holds) pacedRun.add(h);
        flipMsRun.insert(flipMsRun.end(), flipMs.begin(), flipMs.end());
        char nv[96], pc[96];
        naiveRun.format(nv, sizeof(nv), periodMs);
        pacedRun.format(pc, sizeof(pc), periodMs);
        char hs[96];
        pacedRun.hist(hs, sizeof(hs));
        std::fprintf(stderr, "[windows-host] pace run %s period=%.2fms naive %s | paced %s %s p50/p99=%.1f/%.1fms"
                     " sd=%.2fms holds[%s]\n", !pace ? "off" : windowed ? "vsync" : "sim", periodMs, nv, pc,
                     windowed ? "wall" : "loop", pctOf(flipMsRun, 0.5), pctOf(flipMsRun, 0.99), sdOf(flipMsRun), hs);
    }
    if (host.profile && ftstat::on())
        printFtdist("run", ftRun, 12);
    eesamp::report();
    std::fprintf(stderr, "[gpudraw] totals frames=%llu shimmer copies=%llu resolved on the GPU=%llu 3d sprites=%llu shadow tris=%llu\n",
                 static_cast<unsigned long long>(gpudraw::stats().frames),
                 static_cast<unsigned long long>(gpudraw::stats().grabs),
                 static_cast<unsigned long long>(gpudraw::stats().gpuCopies),
                 static_cast<unsigned long long>(gpudraw::stats().sprites3d),
                 static_cast<unsigned long long>(gpudraw::stats().shadows));
    std::cerr << "[windows-host] presents=" << halogen_core_frame_count(core)
              << " vsyncs=" << host.vsyncs.load() << " gif=" << host.transfers.load()
              << " png=" << written
              << " error=" << halogen_core_error(core)
              << (dumpPath.empty() ? "" : (" transfers=" + std::to_string(host.dump.transfers()) +
                                          " vsyncs(gs)=" + std::to_string(host.dump.vsyncs())))
              << std::endl;
    { // halogen item 39m: run totals for pipeline compiles
        const auto st = psoStats();
        std::fprintf(stderr, "[windows-host] pso run creates=%llu ms=%.1f\n",
                     (unsigned long long)st.creates, st.ms);
    }
    // destroy removes the temp cards, then frees the runtime, which can hang: bound it at 5 s, then
    // leave without static destructors (they also race an EE thread that ignored requestStop).
#ifdef HALOGEN_PGO_GEN
    __gcov_dump(); // _Exit below skips atexit, where libgcov would write the profile
#endif
    g_host = nullptr;
    std::atomic<bool> stopped{false};
    logHostAudio("end");
    ps2fpenv::report("end", 25);
    ps2prefault::reportBigNew("end", 20);
    std::thread([core, &stopped] { halogen_core_destroy(core); stopped = true; }).detach();
    for (int i = 0; i < 50 && !stopped; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (device)
    { // paraLLEl keeps command buffers open between transfers; Granite's wait_idle waits for every
      // requested buffer to be submitted, so submit them first (the feed-thread shutdown hang)
        if (host.iface)
        {
            std::lock_guard<std::mutex> lk(host.gsMutex);
            host.iface->flush();
        }
        device->wait_idle();
        psoCacheSave(*device, "exit"); // halogen item 39m: clean exit writes the cache
        if (host.iface)
            pgsVariantSave(*host.iface, "exit");
    }
    for (SDL_GameController *c : host.controllers)
        SDL_GameControllerClose(c);
    if (windowed)
        SDL_Quit();
    std::fflush(nullptr);
    std::_Exit(0);
}
