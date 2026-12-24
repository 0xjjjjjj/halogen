// Halogen core: the game side of include/halogen_platform.h.
//
// Rules for this file and everything under src/core/ and include/:
//   - no OS header, no graphics-API header (tests/test_platform_contract.py)
//   - no windowing, no GPU API, no filesystem access of its own beyond the
//     memory-card fixture copy the config asks for
// Everything a host needs crosses the contract as plain C.

#include "halogen_platform.h"

#include "halogen_display.h"
#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h"
#include "Stubs/Pad.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// The stub functions the boot table below installs. Included as a translation
// unit (the same way src/main_headless_render.cpp uses them) because they are
// file-static; the table itself lives here so hosts and halogen-render share it.
#include "../main_headless_stubs.cpp"

namespace {

struct CoreState
{
    PS2Runtime runtime;
    halogen_host_ops ops{};
    void *user = nullptr;
    std::thread dispatch;
    uint8_t *rdram = nullptr;
    std::atomic<uint64_t> presents{0};
    std::atomic<bool> stopping{false};
    std::string error;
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

void installStubTable(PS2Runtime &runtime, CoreState &st)
{
    auto replace = [&](uint32_t start, uint32_t end, PS2Runtime::RecompiledFunction fn,
                       const char *name) {
        if (!runtime.replaceFunctionRange(start, end, fn))
            st.log(std::string("[stubs] FAILED to replace ") + name);
    };
    // Same set as the boot path halogen-render has always used: see
    // docs/QUEUE.md item 2 notes on stub ranges (inclusive ends, no range may
    // end where another function starts).
    replace(0x191310u, 0x19136cu, _engineCheckStack_noop, "_engineCheckStack");
    replace(0x194158u, 0x1942b8u, _listCheckAllIntegrity_noop, "_listCheckAllIntegrity");
    replace(0x2e03d0u, 0x2e03d0u, sceSdTransToIOP_noop, "sceSdTransToIOP");
    replace(0x2e9098u, 0x2e9548u, lgAudInit_noop, "lgAudInit");
    replace(0x2d4fe0u, 0x2d4fe0u, ReferThreadStatus_alive, "ReferThreadStatus");
    replace(0x2cc230u, 0x2cc230u, preparePowerOff_noop, "PreparePowerOff");
    replace(0x2cc2c0u, 0x2cc2c0u, unpreparePowerOff_noop, "UnpreparePowerOff");
    replace(0x2e8898u, 0x2e8898u, initialiseIopDriver_noop, "InitialiseIopDriver");
    replace(0x2e6ed0u, 0x2e6ed0u, lgKbMInit_noop, "lgKbMInit");
    replace(0x2e3d90u, 0x2e3d90u, sceCdReadDvdDualInfo_noop, "sceCdReadDvdDualInfo");
    replace(0x100008u, 0x100244u, start_skip_init, "_start");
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
void gsGifTransferObserve(const uint8_t *data, uint32_t sizeBytes, uint32_t frame)
{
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
    g_vifLogFrame = 0; // vendor's frame stamp for observed transfers

    { // io paths: disc root and memory card
        PS2Runtime::IoPaths paths = PS2Runtime::getIoPaths();
        if (config->cd_root && *config->cd_root)
            paths.cdRoot = config->cd_root;
        if (config->mc_root && *config->mc_root)
            paths.mcRoot = config->mc_root;
        else
        {
            const std::string mc = freshMcRoot();
            if (!mc.empty())
                paths.mcRoot = mc;
        }
        PS2Runtime::setIoPaths(paths);
    }

    if (!runtime.loadELF(config->elf_path))
    {
        st.error = "loadELF failed: ";
        st.error += config->elf_path;
        g_observeCore = nullptr;
        delete core;
        return nullptr;
    }
    st.log("ELF loaded, entry=0x" + std::to_string(runtime.cpu().pc));

    R5900Context &ctx = runtime.cpu();
    ctx.r[4] = _mm_setzero_si128();
    ctx.r[5] = _mm_setzero_si128();
    ctx.r[29] = _mm_set_epi64x(0, static_cast<int64_t>(PS2_RAM_SIZE - 0x10u));

    installStubTable(runtime, st);
    runtime.setMissingFunctionPolicy(PS2Runtime::MissingFunctionPolicy::Stop);

    st.rdram = runtime.memory().getRDRAM();
    st.dispatch = std::thread([&st]() {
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
    });
    return core;
}

extern "C" void halogen_core_destroy(halogen_core *core)
{
    if (!core)
        return;
    g_observeCore = nullptr;
    core->st.stopping = true;
    core->st.runtime.requestStop();
    if (core->st.dispatch.joinable())
        core->st.dispatch.join();
    delete core;
}

extern "C" int halogen_core_step(halogen_core *core, const halogen_pad_state *pad,
                                 uint64_t /*now_ns*/)
{
    CoreState &st = core->st;
    if (st.stopping)
        return 1;

    if (pad)
    {
        // Guest pad stub wants the active-low button word; sticks centred.
        const uint16_t activeLow = static_cast<uint16_t>(~pad->buttons & 0xFFFFu);
        ps2_stubs::setPadOverrideState(
            activeLow,
            pad->lx ? pad->lx : 0x80, pad->ly ? pad->ly : 0x80,
            pad->rx ? pad->rx : 0x80, pad->ry ? pad->ry : 0x80);
    }

    std::vector<uint8_t> pixels;
    uint32_t w = 0, h = 0;
    if (halogen::display::extractFrame(st.runtime, pixels, w, h) && !pixels.empty())
    {
        const uint64_t frame = st.presents.fetch_add(1);
        g_vifLogFrame = static_cast<int>(frame);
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
