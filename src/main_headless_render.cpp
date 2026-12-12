// Headless render main — runs the PS2 game with real GS rendering.
// Uses the Platform API for display (EGL surfaceless on Linux, Raylib on Windows/macOS).
//
// Usage: halogen-render [--max-calls N] <elf_file> [--cd-root DIR] [--dump-frames DIR]

#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h"
#include "ps2_syscalls.h"
#include "main_headless_stubs.cpp"  // non-render stubs (audio, CD, IOP, engine)
#include "platform.h"
#include <iostream>
#include <iomanip>
#include <string>
#include <csignal>
#include <cstdlib>
#include <chrono>
#include <thread>
#include <fstream>
#include <filesystem>
#include <sstream>

// ---------------------------------------------------------------------------
// Globals for signal handler access
// ---------------------------------------------------------------------------
static PS2Runtime* g_runtime = nullptr;
static uint64_t g_callCount = 0;
static uint64_t g_maxCalls = 0;
static bool g_dumpFrames = false;
static std::filesystem::path g_frameDir;
static int g_frameCount = 0;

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
static bool extractFrame(PS2Runtime& runtime, std::vector<uint8_t>& outPixels,
                         uint32_t& outW, uint32_t& outH)
{
    // Method 1: Use host presentation frame (handles CRT1/CRT2 merging, field deinterlace)
    runtime.gs().latchHostPresentationFrame();
    if (runtime.gs().copyLatchedHostPresentationFrame(outPixels, outW, outH)) {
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

    // Method 2: Fall back to context frame + VRAM copy.
    runtime.gs().refreshDisplaySnapshot();
    uint32_t snapSize = 0;
    const uint8_t* snap = runtime.gs().lockDisplaySnapshot(snapSize);
    if (snap && snapSize > 0) {
        std::cerr << "[debug] Method2: snapSize=" << snapSize << " outW=" << 640 << " outH=" << 448 << std::endl;
        outW = 640; outH = 448;
        outPixels.assign(snap, snap + snapSize);
        runtime.gs().unlockDisplaySnapshot();
        return true;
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
              << "  --dump-frames DIR Write each frame to PPM in this directory\n"
              << "  --help           Show this message\n"
              << std::endl;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
int main(int argc, char* argv[])
{
    std::string elfPath, cdRoot, frameDirStr;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--max-calls" && i + 1 < argc) {
            g_maxCalls = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--cd-root" && i + 1 < argc) {
            cdRoot = argv[++i];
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


    // Enable non-blocking semaphores for headless mode.
    // This lets engineInit run without blocking on VSync semaphores.
    runtime.setHeadlessNoBlockSema(true);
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

            if (extractFrame(runtime, pixels, fw, fh)) {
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

                    // Dump frames if requested
                    if (g_dumpFrames) {
                        std::string dirStr = g_frameDir.string();
                        while (dirStr.size() > 1 && dirStr.back() == '/') dirStr.pop_back();
                        std::ostringstream fpath;
                        fpath << dirStr << "/frame_" << std::setfill('0') << std::setw(6)
                              << g_frameCount++ << ".ppm";
                        // Null platform GL readback is empty headless; write the extracted frame.
                        if (FILE* ppm = std::fopen(fpath.str().c_str(), "wb")) {
                            std::fprintf(ppm, "P6\n%u %u\n255\n", fw, fh);
                            for (size_t i = 0; i + 3 < pixels.size(); i += 4)
                                std::fwrite(&pixels[i], 1, 3, ppm);
                            std::fclose(ppm);
                        }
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
