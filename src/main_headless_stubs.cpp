// Stubs for Champions of Norrath headless mode.
// These replace recompiled functions with no-op or minimal implementations
// to skip rendering, audio, CD, and network subsystems.

#include "ps2_runtime.h"

// ---------------------------------------------------------------------------
// Stub: drawObjectsTask internal label 0x13fa64 (indirect call target)
// ---------------------------------------------------------------------------
static void drawObjectsTask_internal_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)ctx; (void)runtime;
}

// ---------------------------------------------------------------------------
// Stub: worldClipCubeToFrustum internal label 0x177ef8
// ---------------------------------------------------------------------------
static void worldClipCubeToFrustum_internal_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)ctx; (void)runtime;
}

// ---------------------------------------------------------------------------
// Stub: sceSifCallRpc — IOP RPC communication
// ---------------------------------------------------------------------------
static void sceSifCallRpc_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->r[2] = _mm_setzero_si128();
}

// ---------------------------------------------------------------------------
// Stub: lgAudInit — audio initialization
// ---------------------------------------------------------------------------
static void lgAudInit_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)ctx; (void)runtime;
}

// ---------------------------------------------------------------------------
// Stub: sceSdTransToIOP — SD/IOP transfer
// ---------------------------------------------------------------------------
static void sceSdTransToIOP_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->r[2] = _mm_setzero_si128();
}

// ---------------------------------------------------------------------------
// Stub: _engineCheckStack — stack integrity check
// ---------------------------------------------------------------------------
static void _engineCheckStack_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)ctx; (void)runtime;
}

// ---------------------------------------------------------------------------
// Stub: _listCheckAllIntegrity — list integrity check
// ---------------------------------------------------------------------------
static void _listCheckAllIntegrity_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)ctx; (void)runtime;
}

// ---------------------------------------------------------------------------
// Stub: engineFrameEnd — frame end callback
// ---------------------------------------------------------------------------
static void engineFrameEnd_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)ctx; (void)runtime;
}

// ---------------------------------------------------------------------------
// Stub: ReferThreadStatus — check IOP thread status
// Return 0x10 to simulate "IOP alive"
// ---------------------------------------------------------------------------
static void ReferThreadStatus_alive(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->r[2] = _mm_set_epi64x(0, 0x10);
}

// ---------------------------------------------------------------------------
// Stub: textureSmoothBorder — texture filtering
// ---------------------------------------------------------------------------
static void textureSmoothBorder_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)ctx; (void)runtime;
}

// ---------------------------------------------------------------------------
// Stub: sceSifQueryMaxFreeMemSize — IOP memory query
// Return 0 to simulate no IOP memory available
// ---------------------------------------------------------------------------
static void sceSifQueryMaxFreeMemSize_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->r[2] = _mm_setzero_si128();
}

// ---------------------------------------------------------------------------
// Stub: sceSifQueryTotalFreeMemSize — IOP memory query
// Return 0 to simulate no IOP memory available
// ---------------------------------------------------------------------------
static void sceSifQueryTotalFreeMemSize_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->r[2] = _mm_setzero_si128();
}

// Forward declarations
static void engineInit_stub(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
static void start_skip_init(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
static void ps2_main_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
static void textureClear_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
static void objectClear_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);

// ---------------------------------------------------------------------------
// Apply all stubs after ELF load
// ---------------------------------------------------------------------------
static void applyHeadlessStubs(PS2Runtime &runtime)
{
    auto &log = std::cerr;

    auto replace_range = [&](uint32_t startAddr, uint32_t endAddr,
                              PS2Runtime::RecompiledFunction func, const char *name) {
        if (!runtime.replaceFunctionRange(startAddr, endAddr, func))
            log << "[stubs] FAILED to replace " << name << " [0x" << std::hex << startAddr << "]" << std::dec << std::endl;
        else
            log << "[stubs] replaced " << name << " [0x" << std::hex << startAddr << "]" << std::dec << std::endl;
    };

    // Core render/task system — skip draw/clip internals
    replace_range(0x13fa64u, 0x13fa64u, drawObjectsTask_internal_noop, "drawObjectsTask@0x13fa64");
    replace_range(0x177ef8u, 0x177ef8u, worldClipCubeToFrustum_internal_noop, "worldClipCubeToFrustum@0x177ef8");

    // Rendering subsystem — skip texture ops
    replace_range(0x16efd8u, 0x16f594u, textureSmoothBorder_noop, "textureSmoothBorder@0x16efd8");

    // Engine internals
    replace_range(0x191310u, 0x19136cu, _engineCheckStack_noop, "_engineCheckStack@0x191310");
    replace_range(0x194158u, 0x1942b8u, _listCheckAllIntegrity_noop, "_listCheckAllIntegrity@0x194158");
    replace_range(0x190a48u, 0x190ce8u, engineFrameEnd_noop, "engineFrameEnd@0x190a48");

    // IOP/communication
    replace_range(0x2d8270u, 0x2d8430u, sceSifCallRpc_noop, "sceSifCallRpc@0x2d8270");
    replace_range(0x2e03d0u, 0x2e03d0u, sceSdTransToIOP_noop, "sceSdTransToIOP@0x2e03d0");

    // IOP memory queries
    replace_range(0x2dc420u, 0x2dc420u, sceSifQueryMaxFreeMemSize_noop, "sceSifQueryMaxFreeMemSize@0x2dc420");
    replace_range(0x2dc490u, 0x2dc490u, sceSifQueryTotalFreeMemSize_noop, "sceSifQueryTotalFreeMemSize@0x2dc490");

    // Audio
    replace_range(0x2e9098u, 0x2e9548u, lgAudInit_noop, "lgAudInit@0x2e9098");

    // Thread status — needs to return non-zero for IOP alive check
    replace_range(0x2d4fe0u, 0x2d4fe0u, ReferThreadStatus_alive, "ReferThreadStatus@0x2d4fe0");

    // _start — skip IPL init, jump to ps2_main
    replace_range(0x100008u, 0x100244u, start_skip_init, "_start@0x100008");

    // engineInit — do GS init then jump to gameInit (skip semaphore polling)
    replace_range(0x1902b0u, 0x190a48u, engineInit_stub, "engineInit@0x1902b0");

    // ps2_main — jump to engineInit for subsystem setup
    replace_range(0x2d0818u, 0x2d0c8cu, ps2_main_noop, "ps2_main@0x2d0818");

    // Buffer clearing — skip tight loops
    replace_range(0x170f88u, 0x171134u, textureClear_noop, "textureClear@0x170f88");
    replace_range(0x140b68u, 0x140e10u, objectClear_noop, "objectClear@0x140b68");

    log << "[stubs] All stubs applied." << std::endl;
}

// ---------------------------------------------------------------------------
// Stub: _start@0x100008 — skip IPL initialization
// ---------------------------------------------------------------------------
static void start_skip_init(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->pc = 0x2D0818u;  // jump to ps2_main
}

// ---------------------------------------------------------------------------
// Stub: ps2_main@0x2d0818 — jump to engineInit for subsystem setup
// engineInit calls sceGsResetGraph, CreateSema, etc.
// With no-block semas enabled, WaitSema returns immediately.
// ---------------------------------------------------------------------------
static void ps2_main_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram;
    if (runtime) {
        std::cerr << "[ps2_main:stub] headlessNoBlockSema=" << runtime->isHeadlessNoBlockSema() << std::endl;
    }
    ctx->pc = 0x1902B0u;  // jump to engineInit
}

// ---------------------------------------------------------------------------
// Stub: textureClear__Fv@0x170f88 — texture buffer clearing
// ---------------------------------------------------------------------------
static void textureClear_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)ctx; (void)runtime;
    uint32_t ra = getRegU32(ctx, 31);
    ctx->pc = ra;
}

// ---------------------------------------------------------------------------
// Stub: objectClear__Fv@0x140b68 — object buffer clearing
// ---------------------------------------------------------------------------
static void objectClear_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)ctx; (void)runtime;
    uint32_t ra = getRegU32(ctx, 31);
    ctx->pc = ra;
}

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Stub: engineInit@0x1902b0 — GS init then jump to gameInit
// Does minimal GS setup (reset graph, set display environment) then jumps
// directly to gameInit, skipping all semaphore polling loops.
// ---------------------------------------------------------------------------
static void engineInit_stub(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram;
    if (!runtime) { ctx->pc = 0x1CCF08u; return; }

    // Call sceGsResetGraph(0, interlace=2, omode=2, ffmode=0)
    ctx->r[4]  = _mm_setzero_si128();      // a0 = 0 (flags)
    ctx->r[5]  = _mm_set_epi64x(0, 2);     // a1 = 2 (interlace)
    ctx->r[6]  = _mm_set_epi64x(0, 2);     // a2 = 2 (omode)
    ctx->r[7]  = _mm_setzero_si128();      // a3 = 0 (ffmode)
    runtime->dispatchGuestBranch(rdram, ctx, 0x2D16E8u, 0x0u, 0x0u,
                                  PS2Runtime::GuestBranchKind::DirectCall, "sceGsResetGraph");

    // Call sceGsSetDefDispEnv(0, 0, 640, 448)
    ctx->r[4]  = _mm_setzero_si128();      // a0 = 0
    ctx->r[5]  = _mm_set_epi64x(0, 0);     // a1 = x
    ctx->r[6]  = _mm_set_epi64x(0, 0);     // a2 = y
    ctx->r[7]  = _mm_set_epi64x(0, 640);   // a3 = width
    runtime->dispatchGuestBranch(rdram, ctx, 0x2D19A0u, 0x0u, 0x0u,
                                  PS2Runtime::GuestBranchKind::DirectCall, "sceGsSetDefDispEnv");

    // Call sceGsPutDispEnv(0)
    ctx->r[4]  = _mm_setzero_si128();      // a0 = 0
    runtime->dispatchGuestBranch(rdram, ctx, 0x2D1D18u, 0x0u, 0x0u,
                                  PS2Runtime::GuestBranchKind::DirectCall, "sceGsPutDispEnv");

    // Set up proper call chain: jal gameInit, RA = gameLoop
    // After gameInit returns, we want to go to gameLoop (0x2CF048)
    ctx->r[31] = _mm_set_epi64x(0, 0x2CF048u);  // $ra = gameLoop
    ctx->pc = 0x1CCF08u;  // PC = gameInit entry
}

// Forward declaration reference for main_headless_render.cpp linkage
// ---------------------------------------------------------------------------
// engineInit replaced by engineInit_stub
