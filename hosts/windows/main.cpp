// Windows host: paraLLEl-GS behind the halogen platform contract.
//
// Two modes:
//   window   - SDL2 + Vulkan swapchain; every core present drives one
//              GSInterface::vsync() and blits the scanout to the backbuffer.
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

#include "gs_interface.hpp"

#include "halogen_gs_dump.h"
#include "halogen_padscript.h"
#include "halogen_platform.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace Vulkan;
using namespace ParallelGS;

namespace {

struct WinHost
{
    GSInterface *iface = nullptr;      // null in dump mode
    halogen::host::GsDumpWriter dump;  // used in --gs-dump mode
    std::string dumpPath;
    uint32_t dumpLo = 4900, dumpHi = 5600;
    std::vector<std::pair<uint64_t, uint32_t>> padScript;
    uint32_t heldButtons = 0;
    std::atomic<uint64_t> vsyncs{0};
    std::mutex scanoutMutex;
    ScanoutResult latestScanout;
    bool haveScanout = false;
};

WinHost *g_host = nullptr;

void onGsTransfer(void *user, uint8_t path, const uint8_t *data, uint32_t size,
                  uint64_t frame)
{
    auto *host = static_cast<WinHost *>(user);
    if (host->iface)
        host->iface->gif_transfer(path, data, size);
    else
        host->dump.packet(data, size, static_cast<uint32_t>(frame), host->dumpLo,
                          host->dumpHi);
}

// The scanout needs the guest's current display registers; the core hands them
// over through halogen_core_gs_regs on the same core handle the steps use.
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

    VSyncInfo info = {};
    info.phase = 0;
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
            if (ev.type == SDL_QUIT)
                running = false;
    }
    void poll_input_async(Granite::InputTrackerHandler *) override {}

private:
    SDL_Window *window;
    uint32_t width = 640;
    uint32_t height = 448;
    bool running = true;
};

void blit(CommandBuffer &cmd, const Image &dst, const Image &src, uint32_t srcW,
          uint32_t srcH)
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
    region.dstOffsets[1] = {int32_t(dc.width), int32_t(dc.height), 1};
    vkCmdBlitImage(cmd.get_command_buffer(), src.get_image(),
                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst.get_image(),
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region, VK_FILTER_LINEAR);
    cmd.image_barrier(dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                      VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT);
}

void usage(const char *prog)
{
    std::cerr << "Usage: " << prog << " ELF [--cd-root DIR] [--mc-root DIR]\n"
              << "           [--max-frames N] [--fps N] [--pad-script SPEC]\n"
              << "           [--gs-dump PATH] [--dump-range A-B]\n";
}

} // namespace

int main(int argc, char **argv)
{
    std::string elf, cdRoot, mcRoot, padSpec, framesSpec;
    std::string dumpPath;
    uint64_t maxFrames = 0;
    int fps = 30;
    uint32_t dumpLo = 4900, dumpHi = 5600;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&]() -> const char * { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--cd-root") cdRoot = next();
        else if (a == "--mc-root") mcRoot = next();
        else if (a == "--pad-script") padSpec = next();
        else if (a == "--gs-dump") dumpPath = next();
        else if (a == "--dump-range")
        {
            const std::string r = next();
            const auto dash = r.find('-');
            if (dash != std::string::npos)
            {
                dumpLo = static_cast<uint32_t>(std::strtoul(r.substr(0, dash).c_str(), nullptr, 10));
                dumpHi = static_cast<uint32_t>(std::strtoul(r.substr(dash + 1).c_str(), nullptr, 10));
            }
        }
        else if (a == "--max-frames") maxFrames = std::strtoull(next(), nullptr, 10);
        else if (a == "--fps") fps = std::atoi(next());
        else if (a == "--help" || a == "-h") { usage(argv[0]); return 0; }
        else if (!a.empty() && a[0] == '-') { usage(argv[0]); return 1; }
        else elf = a;
    }
    if (elf.empty())
    {
        usage(argv[0]);
        return 1;
    }

    WinHost host;
    host.dumpPath = dumpPath;
    host.dumpLo = dumpLo;
    host.dumpHi = dumpHi;
    if (!padSpec.empty() && !halogen::host::parsePadScript(padSpec, host.padScript))
    {
        std::cerr << "bad --pad-script" << std::endl;
        return 1;
    }
    g_host = &host;

    // Window mode needs a Vulkan surface; dump mode does not touch the GPU.
    SDL_Window *window = nullptr;
    WSI wsi;
    Device *device = nullptr;
    GSInterface iface;
    if (dumpPath.empty())
    {
        if (SDL_Init(SDL_INIT_VIDEO) < 0)
        {
            std::cerr << "[windows-host] SDL_Init failed: " << SDL_GetError() << std::endl;
            return 1;
        }
        window = SDL_CreateWindow("halogen [windows host]", SDL_WINDOWPOS_CENTERED,
                                  SDL_WINDOWPOS_CENTERED, 1280, 896,
                                  SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
        if (!window || Context::init_loader(nullptr))
        {
            std::cerr << "[windows-host] no Vulkan window available; use --gs-dump" << std::endl;
            return 1;
        }
        SdlPlatform platform(window);
        wsi.set_platform(&platform);
        wsi.set_backbuffer_format(BackbufferFormat::UNORM);
        wsi.set_present_mode(PresentMode::SyncToVBlank);
        if (!wsi.init_simple(2, {}))
        {
            std::cerr << "[windows-host] WSI init failed" << std::endl;
            return 1;
        }
        device = &wsi.get_device();
        if (!iface.init(device, GSOptions{}))
        {
            std::cerr << "[windows-host] GSInterface::init failed" << std::endl;
            return 1;
        }
        host.iface = &iface;
    }
    else if (!host.dump.open(dumpPath.c_str(), nullptr))
    {
        std::cerr << "[windows-host] cannot open " << dumpPath << std::endl;
        return 1;
    }

    halogen_core_config cfg{};
    cfg.elf_path = elf.c_str();
    cfg.cd_root = cdRoot.empty() ? nullptr : cdRoot.c_str();
    cfg.mc_root = mcRoot.empty() ? nullptr : mcRoot.c_str();
    cfg.max_frames = maxFrames;

    halogen_host_ops ops{};
    ops.gs_transfer = &onGsTransfer;
    halogen_core *core = halogen_core_create(&cfg, &ops, &host);
    if (!core)
    {
        std::cerr << "[windows-host] core create failed" << std::endl;
        return 1;
    }

    const uint64_t frameNs = fps > 0 ? 1000000000ull / fps : 0;
    auto frameStart = std::chrono::steady_clock::now();
    halogen_pad_state pad{};
    uint64_t steps = 0;
    while (halogen_core_step(core, &pad, steps * frameNs) == 0)
    {
        // Scripted input, then one scanout per presented frame when we have a GPU.
        const uint64_t next = steps + 1;
        for (const auto &e : host.padScript)
        {
            if (e.first == next) host.heldButtons |= e.second;
            else if (e.first + 40 == next) host.heldButtons &= ~e.second;
        }
        pad.buttons = host.heldButtons;
        halogen_gs_regs regs{};
        halogen_core_gs_regs(core, &regs);
        host.dump.setRegs(&regs);
        if (host.iface && device)
            doVsync(*host.iface, regs, host);

        ++steps;
        if (maxFrames && halogen_core_frame_count(core) >= maxFrames)
            break;
        if (frameNs)
        {
            frameStart += std::chrono::nanoseconds(frameNs);
            const auto now = std::chrono::steady_clock::now();
            if (now < frameStart) std::this_thread::sleep_until(frameStart);
            else frameStart = now;
        }
    }

    std::cerr << "[windows-host] presents=" << halogen_core_frame_count(core)
              << " vsyncs=" << host.vsyncs.load()
              << (host.iface ? "" : (" transfers=" + std::to_string(host.dump.transfers()) +
                                     " vsyncs(gs)=" + std::to_string(host.dump.vsyncs())))
              << std::endl;
    halogen_core_destroy(core);
    if (!dumpPath.empty())
        host.dump.close();
    return 0;
}
