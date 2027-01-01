// Halogen core: the game side of include/halogen_platform.h.
//
// Rules for this file and everything under src/core/ and include/:
//   - no OS header, no graphics-API header (tests/test_platform_contract.py)
//   - no windowing, no GPU API, no filesystem access of its own beyond the
//     memory-card fixture copy the config asks for
// Everything a host needs crosses the contract as plain C.

#include "halogen_platform.h"

#include "halogen_display.h"
#include "../load_save.h"
#include "../native/cave_prof.h"
#include "../native/fps_mode.h"
#include "../native/test_godmode.h"
#include "../native/frame_stats.h"
#include "../native/draw_distance.h"
#include "../native/tex_stream.h"
#include "../native/water.h"
#include "../native/engine_draw.h"
#include "../native/profile.h"
#include "../native/snd/native_sound.h"
void installNativeIop(PS2Runtime &runtime); // src/native/native_iop.cpp
#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h"
#include "runtime/ps2_vu1_thread.h"
#include "runtime/gs/gs_cpu_backend.h"
#include "Stubs/Pad.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include "runtime/ps2_fpenv.h"
#include "runtime/ps2_prefault.h"
#include <vector>

// The stub functions the boot table below installs. Included as a translation
// unit (the same way src/main_headless_render.cpp uses them) because they are
// file-static; the table itself lives here so hosts and halogen-render share it.
#include "../main_headless_stubs.cpp"

extern std::atomic<uint64_t> g_eeVblankCount, g_eeVblankLateMaxNs, g_eePaceOverMaxNs;

namespace {

struct CoreState
{
    PS2Runtime runtime;
    halogen_host_ops ops{};
    void *user = nullptr;
    std::thread dispatch;
    uint8_t *rdram = nullptr;
    std::atomic<uint64_t> presents{0};
    std::vector<uint8_t> presentPixels; // halogen_core_step's frame, kept: no fresh pages per present
    std::atomic<bool> stopping{false};
    std::atomic<bool> dispatchDone{false};
    std::string error;
    std::string loadSaveCopy; // temp card copy for load_save_card, removed on destroy
    std::string loadSaveCard; // the source card loadSaveCopy was copied from (item 39f: saves sync back)
    std::chrono::steady_clock::time_point lastSaveSync{};
    std::string freshMcDir;   // temp empty-card copy, removed on destroy
    // GS traffic observed by the vendor's weak observe hook (any origin).
    std::mutex gsMutex;
    std::vector<std::pair<uint8_t *, uint32_t>> pendingGs; // owned until flushed

    void log(const std::string &msg)
    {
        if (ops.log)
            ops.log(user, msg.c_str());
        else
            std::cerr << "[core] " << msg << std::endl;
    }
};

// Fresh copy of the empty memory-card fixture, so runs do not depend on save
// data left in the repo's own mc0/.
std::string freshMcRoot()
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    if (ec)
        return {};
    for (const fs::path &candidate : {cwd, cwd / "..", cwd / "../..", cwd / "../../.."})
    {
        const fs::path fixture = candidate / "tests" / "fixtures" / "mc-empty";
        if (!fs::is_directory(fixture / "mc0", ec) || ec)
            continue;
        // Unique-ish name without an OS mkdtemp call.
        static uint64_t counter = 0;
        const fs::path dir = fs::temp_directory_path() /
                             ("halogen-mc-" + std::to_string(++counter) + "-" +
                              std::to_string(reinterpret_cast<uintptr_t>(&counter) & 0xFFFF));
        fs::create_directories(dir, ec);
        if (ec)
            return {};
        fs::copy(fixture / "mc0", dir / "mc0",
                 fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
        for (fs::directory_iterator it(dir / "mc0", fs::directory_options::skip_permission_denied, ec),
                                 end; it != end && !ec; it.increment(ec))
            if (it->path().filename() == ".gitkeep")
                fs::remove(it->path(), ec);
        return (dir / "mc0").string();
    }
    return {};
}

// Engine frames: one per guest drawWaitFinished (0x15faa0), the game's frame boundary.
std::atomic<uint64_t> g_engineFrames{0};
std::atomic<uint64_t> g_engineFrameNs{0}; // steady_clock stamp of the latest one (frame pacing)
PS2Runtime::RecompiledFunction g_drawWaitFinished = nullptr;
// FPLOG ftdist: one record per engine frame (EE thread); the probes are vendor EeScheduler's
void recordEngineFrame(const uint8_t *rdram, uint64_t ns)
{
    static uint64_t lastNs = 0, lastIdle = 0, lastVb = 0, lastPf = 0;
    const uint64_t pf = ps2prefault::pageFaults();
    const uint64_t idle = g_eeIdleNs.load(std::memory_order_relaxed);
    const uint64_t vb = g_eeVblankCount.load(std::memory_order_relaxed);
    ftstat::Rec r;
    r.endNs = ns;
    r.dtNs = lastNs ? ns - lastNs : 0;
    r.idleNs = idle - lastIdle;
    r.vblanks = uint32_t(vb - lastVb);
    r.faults = lastPf ? pf - lastPf : 0;
    lastPf = pf;
    static const uint32_t modeAddr = profile::addr("fullFrameMode"), lfvbAddr = profile::addr("lastFrameVBlankCount");
    if (modeAddr) std::memcpy(&r.mode30, rdram + modeAddr, 4);
    if (lfvbAddr) std::memcpy(&r.lfvb, rdram + lfvbAddr, 4);
    r.vbLateMaxNs = g_eeVblankLateMaxNs.exchange(0, std::memory_order_relaxed);
    r.paceOverMaxNs = g_eePaceOverMaxNs.exchange(0, std::memory_order_relaxed);
    for (int i = 0; i < ftstat::Count; ++i)
        r.slot[i] = ftstat::g_acc[i].exchange(0, std::memory_order_relaxed);
    lastNs = ns;
    lastIdle = idle;
    lastVb = vb;
    const uint64_t seq = ftstat::g_seq.load(std::memory_order_relaxed);
    ftstat::g_busyRing[seq & 63u].store(r.dtNs - std::min(r.idleNs, r.dtNs), std::memory_order_relaxed);
    ftstat::g_seq.store(seq + 1u, std::memory_order_release);
    if (r.dtNs) ftstat::push(r);
}
uint32_t g_drawWaitPc = 0; // the address the counter hook was installed at (item 31f)
} // namespace
extern CoreState *g_observeCore;
namespace
{
void countDrawWaitFinished(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (ctx->pc == g_drawWaitPc)
    {
        static bool announced = !vu1thread::enabled(); // the EE thread for the host sampler
        if (!announced && g_observeCore && g_observeCore->ops.gs_transfer)
            g_observeCore->ops.gs_transfer(g_observeCore->user, 0, nullptr, 0, 0);
        announced = true;
        g_engineFrames.fetch_add(1, std::memory_order_relaxed);
        const uint64_t ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                         std::chrono::steady_clock::now().time_since_epoch()).count());
        g_engineFrameNs.store(ns, std::memory_order_relaxed);
        if (ftstat::on()) recordEngineFrame(rdram, ns);
    }
    g_drawWaitFinished(rdram, ctx, rt);
}

void coreAudioSink(void *user, const int16_t *samples, uint32_t frames)
{
    auto *st = static_cast<CoreState *>(user);
    if (st->ops.audio_samples)
        st->ops.audio_samples(st->user, samples, frames);
}

void installStubTable(PS2Runtime &runtime, CoreState &st)
{
    auto replace = [&](const char *start, const char *end, PS2Runtime::RecompiledFunction fn,
                       const char *name) {
        if (!stubRange(runtime, start, end, fn))
            st.log(std::string("[stubs] FAILED to replace ") + name);
    };
    // Same set as the boot path halogen-render has always used: see
    // docs/QUEUE.md item 2 notes on stub ranges (inclusive ends, no range may
    // end where another function starts).
    replace("engineCheckStack", "engineCheckStackEnd", _engineCheckStack_noop, "_engineCheckStack");
    replace("listCheckAllIntegrity", "listCheckAllIntegrityEnd", _listCheckAllIntegrity_noop, "_listCheckAllIntegrity");
    replace("sceSdTransToIOP", nullptr, sceSdTransToIOP_noop, "sceSdTransToIOP");
    replace("lgAudInit", "lgAudInitEnd", lgAudInit_noop, "lgAudInit");
    replace("ReferThreadStatus", nullptr, ReferThreadStatus_alive, "ReferThreadStatus");
    replace("PreparePowerOff", nullptr, preparePowerOff_noop, "PreparePowerOff");
    replace("UnpreparePowerOff", nullptr, unpreparePowerOff_noop, "UnpreparePowerOff");
    replace("InitialiseIopDriver", nullptr, initialiseIopDriver_noop, "InitialiseIopDriver");
    replace("lgKbMInit", nullptr, lgKbMInit_noop, "lgKbMInit");
    replace("sceCdReadDvdDualInfo", nullptr, sceCdReadDvdDualInfo_noop, "sceCdReadDvdDualInfo");
    replace("_start", "_startEnd", start_skip_init, "_start");
}

} // namespace

// Strong side of the vendor's observe-only GS hook (gs_frontend.cpp): fires for
// every GIF transfer whatever path it arrives on, without altering control flow,
// so an in-process CPU GS backend keeps rendering (unlike
// gifArbiter().setProcessPacketFn, which replaces it). External linkage is
// required - inside the anonymous namespace it would not override the vendor's
// weak definitions.
CoreState *g_observeCore = nullptr;
// The vendor GS frontend stamps observed transfers with this global.
int g_vifLogFrame = 0;
bool g_gsForward = false; // transfers reach ops.gs_transfer from the tap worker
extern int g_gsGifPath;   // vendor gs_frontend.cpp: GIF path of the transfer being observed
void gsForwardFromWorker(const uint8_t *data, uint32_t size, uint32_t frame)
{
    CoreState *st = g_observeCore;
    if (st && st->ops.gs_transfer)
        st->ops.gs_transfer(st->user, 0, data, size, frame);
}
void gsGifTransferObserve(const uint8_t *data, uint32_t sizeBytes, uint32_t frame)
{
    frame -= uint32_t(g_vifLogBias); // the vendor stamps g_vifLogFrame
    if (g_gsForward)
    {
        static bool first = true; // one empty call on the EE thread (host sampler)
        if (vu1thread::onWorker()) first = false; // the EE announces itself at its first frame end
        if (first && g_observeCore && g_observeCore->ops.gs_transfer)
            g_observeCore->ops.gs_transfer(g_observeCore->user, 0, nullptr, 0, frame);
        first = false;
        enginetex::feed(data, sizeBytes, frame, g_gsGifPath); // the worker forwards it after the tap
        return;
    }
    enginetex::feed(data, sizeBytes, 0, g_gsGifPath); // HALOGEN_GPU_DRAW textures; no-op otherwise
    CoreState *st = g_observeCore;
    if (!st || !st->ops.gs_transfer)
        return;
    st->ops.gs_transfer(st->user, 0, data, sizeBytes, frame);
}

struct halogen_core
{
    CoreState st;
    halogen_core_config cfg{};
};

extern "C" halogen_core *halogen_core_create(const halogen_core_config *config,
                                             const halogen_host_ops *ops, void *user)
{
    if (!config || !config->elf_path)
        return nullptr;
    auto *core = new halogen_core();
    core->cfg = *config;
    core->st.ops = ops ? *ops : halogen_host_ops{};
    core->st.user = user;
    CoreState &st = core->st;
    PS2Runtime &runtime = st.runtime;

    if (!runtime.memory().initialize())
    {
        st.error = "PS2 memory initialization failed";
        delete core;
        return nullptr;
    }
    g_observeCore = &st;
    g_vifLogBias = config->load_save_card && *config->load_save_card ? -(1 << 30) : 0; // engine_draw.h
    g_vifLogFrame = g_vifLogBias; // vendor's frame stamp for observed transfers
    if (st.ops.gs_transfer) // GPU host: queue fills on the tap worker
        g_gsForward = enginetex::setForward(gsForwardFromWorker);

    if (!runtime.loadELF(config->elf_path))
    {
        st.error = "loadELF failed: ";
        st.error += config->elf_path;
        g_observeCore = nullptr;
        delete core;
        return nullptr;
    }
    st.log("ELF loaded, entry=0x" + std::to_string(runtime.cpu().pc));

    // items 31d/31e: load profiles/<ELF name>.json by default (HALOGEN_PROFILE
    // overrides or disables) before any hook module installs.
    profile::loadAndReport(config->elf_path);

    // io paths after loadELF: it resets cdRoot/mcRoot to the ELF's folder
    {
        PS2Runtime::IoPaths paths = PS2Runtime::getIoPaths();
        if (config->cd_root && *config->cd_root)
            paths.cdRoot = config->cd_root;
        if (config->load_save_card && *config->load_save_card)
        {
            if (config->load_save_slot < 0 || config->load_save_slot > 3 ||
                (st.loadSaveCopy = halogen::load_save::copyCard(config->load_save_card)).empty())
            {
                st.error = std::string("load_save: cannot use card ") + config->load_save_card;
                g_observeCore = nullptr;
                delete core;
                return nullptr;
            }
            st.loadSaveCard = config->load_save_card;
            paths.mcRoot = (std::filesystem::path(st.loadSaveCopy) / "mc0").string();
        }
        else if (config->mc_root && *config->mc_root)
        { // a container holding mc0/ (as halogen-render takes it) or the mc0 folder itself
            std::error_code ec;
            const std::filesystem::path mc = config->mc_root;
            paths.mcRoot = std::filesystem::is_directory(mc / "mc0", ec) ? mc / "mc0" : mc;
        }
        else
        {
            const std::string mc = freshMcRoot();
            if (!mc.empty())
            {
                paths.mcRoot = mc;
                st.freshMcDir = std::filesystem::path(mc).parent_path().string();
            }
        }
        PS2Runtime::setIoPaths(paths);
    }

    R5900Context &ctx = runtime.cpu();
    ctx.r[4] = _mm_setzero_si128();
    ctx.r[5] = _mm_setzero_si128();
    ctx.r[29] = _mm_set_epi64x(0, static_cast<int64_t>(PS2_RAM_SIZE - 0x10u));

    installStubTable(runtime, st);
    if (nativesound::enabled())
    {
        installNativeIop(runtime); // sound RPCs need the native HELLO service
        nativesound::install(runtime, coreAudioSink, &st);
    }
    if (!st.loadSaveCopy.empty())
        halogen::load_save::install(runtime, config->load_save_slot);
    g_engineFrames = 0;
    const uint32_t wfAddr = profile::addr("drawWaitFinished");
    if (wfAddr && runtime.hasFunction(wfAddr))
    {
        g_drawWaitFinished = runtime.lookupFunction(wfAddr);
        g_drawWaitPc = wfAddr;
        runtime.registerFunction(wfAddr, countDrawWaitFinished);
    }
    enginedraw::install(runtime); // HALOGEN_ENGINE_DRAW / HALOGEN_GPU_DRAW; nothing without them
    fpsmode::install(runtime); // HALOGEN_FPS_MODE=60|30; nothing when unset
    godmode::install(runtime); // HALOGEN_TEST_GODMODE=1 / FPLOG health (item 39g); off by default
    drawdist::install(runtime, true); // HALOGEN_DRAW_DISTANCE (wide with GPU_DRAW); PGS_WIDESCREEN
    texstream::install(runtime); // world texture streaming budget; FPLOG texstream
    nativewater::install(runtime); // HALOGEN_NATIVE_WATER; FPLOG water
    caveprof::install(runtime); // HALOGEN_CAVELOG; last, it chains over the hooks above
    profile::reportUse();
    runtime.gs().setHostPresentationMode(config->present_no_pixels == 0, false);
    GSCpuBackend::SetHostRasterOff(config->present_no_pixels != 0); // the host draws the picture
    runtime.setMissingFunctionPolicy(PS2Runtime::MissingFunctionPolicy::Stop);

    st.rdram = runtime.memory().getRDRAM();
    st.dispatch = std::thread([&st]() {
        ps2fpenv::threadStart("ee");
        try
        {
            st.runtime.eeScheduler().reset(st.rdram, st.runtime.cpu());
            st.runtime.eeScheduler().run();
        }
        catch (const std::exception &e)
        {
            st.error = std::string("dispatch exception: ") + e.what();
            st.stopping = true;
        }
        catch (...)
        {
            st.error = "dispatch unknown exception";
            st.stopping = true;
        }
        st.dispatchDone = true;
    });
    return core;
}

extern "C" void halogen_core_destroy(halogen_core *core)
{
    if (!core)
        return;
    g_observeCore = nullptr;
    CoreState &st = core->st;
    st.stopping = true;
    st.runtime.requestStop();
    // The guest does not always honour requestStop: wait 3 s, then leak the core (the EE thread
    // still uses it) rather than hang the host. The temp cards go either way.
    for (int i = 0; i < 300 && !st.dispatchDone; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    const bool joined = st.dispatchDone && st.dispatch.joinable();
    if (joined)
        st.dispatch.join();
    else if (st.dispatch.joinable())
        st.dispatch.detach();
    if (!st.loadSaveCopy.empty())
    {
        // Item 39f: with --load-save, sync the game's writes into <card>-saved/ before
        // deleting the temp copy; if the sync fails, keep the temp folder (path printed)
        // instead of losing the saves.
        const bool synced = st.loadSaveCard.empty() ||
                            !halogen::load_save::syncSaved(st.loadSaveCard, st.loadSaveCopy).empty();
        if (synced)
            halogen::load_save::removeCard(st.loadSaveCopy);
        else
            st.log("load_save: sync failed; temp copy kept at " + st.loadSaveCopy);
    }
    if (!st.freshMcDir.empty())
    {
        std::error_code ec;
        std::filesystem::remove_all(st.freshMcDir, ec);
    }
    if (joined)
        delete core;
}

extern "C" int halogen_core_step(halogen_core *core, const halogen_pad_state *pad,
                                 uint64_t /*now_ns*/)
{
    CoreState &st = core->st;
    if (st.stopping)
        return 1;

    // Item 39f: mirror card files the game writes to the temp copy into <card>-saved/
    // every 2 s, so an in-game save survives even if the host is killed. The final,
    // authoritative sync runs in destroy() before the temp copy is removed.
    if (!st.loadSaveCard.empty() && !st.loadSaveCopy.empty())
    {
        const auto nowSync = std::chrono::steady_clock::now();
        if (nowSync - st.lastSaveSync >= std::chrono::seconds(2))
        {
            st.lastSaveSync = nowSync;
            halogen::load_save::syncSaved(st.loadSaveCard, st.loadSaveCopy);
        }
    }

    if (pad)
    {
        // Guest pad stub wants the active-low button word; sticks centred.
        const uint16_t activeLow = static_cast<uint16_t>(~pad->buttons & 0xFFFFu);
        ps2_stubs::setPadOverrideState(
            activeLow,
            pad->lx ? pad->lx : 0x80, pad->ly ? pad->ly : 0x80,
            pad->rx ? pad->rx : 0x80, pad->ry ? pad->ry : 0x80);
    }

    std::vector<uint8_t> &pixels = st.presentPixels;
    uint32_t w = 0, h = 0;
    if (halogen::display::extractFrame(st.runtime, pixels, w, h) && !pixels.empty())
    {
        const uint64_t frame = st.presents.fetch_add(1);
        g_vifLogFrame = static_cast<int>(frame) + g_vifLogBias;
        if (st.ops.present)
            st.ops.present(st.user, pixels.data(), w, h, frame);
        if (core->cfg.max_frames && frame + 1 >= core->cfg.max_frames)
        {
            st.stopping = true;
            return 1;
        }
    }
    return 0;
}

extern "C" uint64_t halogen_core_frame_count(const halogen_core *core)
{
    return core->st.presents.load();
}

extern "C" uint64_t halogen_core_engine_frames(const halogen_core *)
{
    return g_engineFrames.load(std::memory_order_relaxed);
}

extern "C" uint64_t halogen_core_engine_frame_ns(const halogen_core *)
{
    return g_engineFrameNs.load(std::memory_order_relaxed);
}

extern "C" uint64_t halogen_core_ee_idle_ns(const halogen_core *)
{
    return g_eeIdleNs.load(std::memory_order_relaxed);
}

extern "C" const char *halogen_core_error(const halogen_core *core)
{
    return core->st.error.c_str();
}

extern "C" void halogen_core_gs_regs(const halogen_core *core, halogen_gs_regs *out)
{
    if (!core || !out)
        return;
    const GSRegisters &g = core->st.runtime.memory().gs();
    out->pmode = g.pmode;
    out->smode1 = g.smode1;
    out->smode2 = g.smode2;
    out->srfsh = g.srfsh;
    out->synch1 = g.synch1;
    out->synch2 = g.synch2;
    out->syncv = g.syncv;
    out->dispfb1 = g.dispfb1;
    out->display1 = g.display1;
    out->dispfb2 = g.dispfb2;
    out->display2 = g.display2;
    out->extbuf = g.extbuf;
    out->extdata = g.extdata;
    out->extwrite = g.extwrite;
    out->bgcolor = g.bgcolor;
}
