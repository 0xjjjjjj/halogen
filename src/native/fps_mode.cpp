// HALOGEN_FPS_MODE (item 30): pin the engine's frame mode. engineFrameEnd 0x190a48 picks it each
// frame; engineSetVideoMode 0x1913a0 is its only writer and does nothing while engineDisable30fps
// is set, so the hook sets the gate and the three mode words, as engineSetVideoMode would.
#include "fps_mode.h"

#include "profile.h"
#include "ps2_runtime.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern std::atomic<bool> g_eeHostTimerSaturate; // vendor ps2_memory.cpp (HALOGEN_HOSTCLOCK=1 only)

namespace fpsmode
{
namespace
{
constexpr uint32_t kFrameEnd = 0x190a48u;      // engineFrameEnd__Fb
constexpr uint32_t kDisable30 = 0x48441cu;     // engineDisable30fps (gp-0x35D4); init/allDone set it
constexpr uint32_t kFullFrameMode = 0x4843e4u; // fullFrameMode: 1 = 30 fps mode
constexpr uint32_t kTripleBuffer = 0x4843e0u;  // trippleBufferMode = mode ^ 1
constexpr uint32_t kModeMirror = 0x484474u;    // second copy engineSetVideoMode stores
constexpr uint32_t kSwitchToHalf = 0x48446cu;  // switchToHalfCounter (T0 slack in 30 mode)
constexpr uint32_t kSwitchTo30 = 0x484470u;    // switchTo30Counter (missed flips in 60 mode)

PS2Runtime::RecompiledFunction g_orig = nullptr;
uint32_t g_frameEndAddr = kFrameEnd; // item 31e: profile-resolved
// Item 31f: data addresses resolved from the profile (anchor instructions in
// engineFrameEnd / engineSetVideoMode); constants kept as fallback. kSwitchTo30
// has no code reference in CoN and stays a constant (docs/engine-signatures.md).
uint32_t g_disable30 = kDisable30;
uint32_t g_fullFrameMode = kFullFrameMode;
uint32_t g_tripleBuffer = kTripleBuffer;
uint32_t g_modeMirror = kModeMirror;
uint32_t g_switchToHalf = kSwitchToHalf;
const uint8_t *g_ram = nullptr;
uint32_t g_mode = 0; // fullFrameMode to hold

void st32(uint8_t *ram, uint32_t a, uint32_t v) { std::memcpy(ram + a, &v, 4); }

void frameEnd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (ctx->pc == g_frameEndAddr)
    {
        st32(rdram, g_disable30, 1u);
        st32(rdram, g_fullFrameMode, g_mode);
        st32(rdram, g_tripleBuffer, g_mode ^ 1u);
        st32(rdram, g_modeMirror, g_mode);
        st32(rdram, g_switchToHalf, 0u);
        st32(rdram, kSwitchTo30, 0u);
    }
    g_orig(rdram, ctx, rt);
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
    if (!g_ram) return 2;
    uint32_t v;
    std::memcpy(&v, g_ram + g_fullFrameMode, 4);
    return v ? 2 : 1;
}

void install(PS2Runtime &runtime)
{
    g_ram = runtime.memory().getRDRAM();
    g_disable30 = profile::addrOr("engineDisable30fps", kDisable30);
    g_fullFrameMode = profile::addrOr("fullFrameMode", kFullFrameMode);
    g_tripleBuffer = profile::addrOr("trippleBufferMode", kTripleBuffer);
    g_modeMirror = profile::addrOr("videoModeMirror", kModeMirror);
    g_switchToHalf = profile::addrOr("switchToHalfCounter", kSwitchToHalf);
    // T0 is reset every frame (0x190ca0); a 113+ ms frame must not wrap to "slack" and pick 60 fps
    g_eeHostTimerSaturate.store(true);
    const int want = requested();
    if (want == 0) return;
    g_mode = want == 30 ? 1u : 0u;
    const uint32_t frameEndAddr = profile::addr("engineFrameEnd", kFrameEnd);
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
    std::fprintf(stderr, "[fpsmode] HALOGEN_FPS_MODE=%d: fullFrameMode held at %u\n", want, g_mode);
}
} // namespace fpsmode
