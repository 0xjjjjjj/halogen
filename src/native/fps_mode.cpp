// HALOGEN_FPS_MODE (item 30): pin the engine's frame mode. engineFrameEnd 0x190a48 picks it each
// frame; engineSetVideoMode 0x1913a0 is its only writer and does nothing while engineDisable30fps
// is set, so the hook sets the gate and the three mode words, as engineSetVideoMode would.
#include "fps_mode.h"

#include "profile.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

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

// Font weave: in the 60 fps (field) mode subfontPrintu draws one atlas half per field, crisp only
// on an interlaced TV. Holding the mode mirror at 1 inside the two font calls makes _fontPrintu
// draw both halves under SCANMSK, as in the 30 fps mode. HALOGEN_FONT_WEAVE=0: the game's own path.
constexpr uint32_t kFontPrintu = 0x173958u, kFontPrintuEnd = 0x173c04u;       // reads the mirror at 0x1739b4
constexpr uint32_t kSubfontPrintu = 0x173408u, kSubfontPrintuEnd = 0x173954u; // and at 0x17370c/0x173728
constexpr uint32_t kGetField = 0x191300u, kGetFieldEnd = 0x19130cu; // engineGetField__Fv
PS2Runtime::RecompiledFunction g_fontPrintu = nullptr, g_subfontPrintu = nullptr, g_getField = nullptr;
int g_inFont = 0; // EE thread only
bool g_fieldHold = false;
constexpr uint32_t kFrameStartPacket = 0x18fac0u, kFrameStartPacketEnd = 0x18fdfcu; // frameStartPacket__FUibi
PS2Runtime::RecompiledFunction g_frameStartPacket = nullptr;

// Inside the woven font calls the field reads 1, the value the 30 fps mode sees there: field 0
// adds a half-atlas v offset on top of the weave's own and samples the neighbouring glyph row.
void getField(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    g_getField(rdram, ctx, rt);
    if (g_inFont || g_fieldHold) SET_GPR_S32(ctx, 2, 1);
}

// Field hold (HALOGEN_FIELD_HOLD=0: off): a progressive picture shows every line of each frame, so
// the per-field placement the 60 fps mode does for an interlaced TV only makes it shake. The HUD
// drawers (textureDrawSuperColor, drawTexture, the halo, subfontPrintu: engineGetField's only
// callers) snap y to the field's row parity, and frameStartPacket adds half a line of XYOFFSET on
// field 1. Hold both at what the 30 fps mode draws: field 1 for the HUD, no half line for the 3D.
void frameStartPacket(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    if (g_fieldHold && ctx->pc == kFrameStartPacket) SET_GPR_S32(ctx, 6, 0); // $a2: the field
    g_frameStartPacket(rdram, ctx, rt);
}

void weaveCall(PS2Runtime::RecompiledFunction fn, uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    uint32_t saved;
    std::memcpy(&saved, rdram + g_modeMirror, 4);
    st32(rdram, g_modeMirror, 1u);
    ++g_inFont;
    fn(rdram, ctx, rt); // a yield returns here too; the resume pc is in the hooked range
    --g_inFont;
    st32(rdram, g_modeMirror, saved);
}
void fontPrintu(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt) { weaveCall(g_fontPrintu, rdram, ctx, rt); }
void subfontPrintu(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
{
    weaveCall(g_subfontPrintu, rdram, ctx, rt);
}

void installFontWeave(PS2Runtime &runtime)
{
    const char *h = std::getenv("HALOGEN_FIELD_HOLD");
    g_fieldHold = !(h && *h == '0');
    if (!runtime.hasFunction(kGetField) || !runtime.hasFunction(kFrameStartPacket)) return;
    g_getField = runtime.lookupFunction(kGetField);
    runtime.replaceFunctionRange(kGetField, kGetFieldEnd, getField);
    g_frameStartPacket = runtime.lookupFunction(kFrameStartPacket);
    runtime.replaceFunctionRange(kFrameStartPacket, kFrameStartPacketEnd, frameStartPacket); // inclusive
    const char *e = std::getenv("HALOGEN_FONT_WEAVE");
    if (e && *e == '0') return;
    if (!runtime.hasFunction(kFontPrintu) || !runtime.hasFunction(kSubfontPrintu)) return;
    g_fontPrintu = runtime.lookupFunction(kFontPrintu);
    g_subfontPrintu = runtime.lookupFunction(kSubfontPrintu);
    runtime.replaceFunctionRange(kFontPrintu, kFontPrintuEnd, fontPrintu); // inclusive ends
    runtime.replaceFunctionRange(kSubfontPrintu, kSubfontPrintuEnd, subfontPrintu);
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
    installFontWeave(runtime);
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
