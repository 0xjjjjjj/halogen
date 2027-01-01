// Stubs for Champions of Norrath headless mode.
// These replace recompiled functions with no-op or minimal implementations
// to skip rendering, audio, CD, and network subsystems.

#include "ps2_runtime.h"
#include "runtime/ps2_memory.h"
#include "native/profile.h" // item 56: every guest address here comes from the profile
#include <cstdio>
#include <cstdlib>
#include <cstring>

// ---------------------------------------------------------------------------
// Stub: drawObjectsTask internal label 0x13fa64 (indirect call target)
// ---------------------------------------------------------------------------
static void drawObjectsTask_internal_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->pc = getRegU32(ctx, 31);
}

// ---------------------------------------------------------------------------
// Stub: worldClipCubeToFrustum internal label 0x177ef8
// ---------------------------------------------------------------------------
static void worldClipCubeToFrustum_internal_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->pc = getRegU32(ctx, 31);
}

// ---------------------------------------------------------------------------
// Stub: sceSifCallRpc — IOP RPC communication
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Stub: lgAudInit — audio initialization
// ---------------------------------------------------------------------------
// Stubs return to $ra: run by the scheduler (checkpoint at the jal), pc left at entry loops forever
static void lgAudInit_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    // [tmp] r5s20: count calls to see when the game tries the LGAUD backend.
    static int n = 0;
    if (n < 8)
    {
        std::fprintf(stderr, "[tmp][r5s20] lgAudInit_noop call #%d\n", ++n);
    }
    else
    {
        ++n;
    }
    ctx->pc = getRegU32(ctx, 31);
}

// ---------------------------------------------------------------------------
// Stub: sceSdTransToIOP — SD/IOP transfer
// ---------------------------------------------------------------------------
static void sceSdTransToIOP_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    // [tmp] r5s20: log args of the (noop'd) DMA-based streaming call so a
    // Kelethin play-mode run shows whether BGM goes through here.
    static int n = 0;
    ++n;
    if (n <= 32 || n % 1000 == 0)
    {
        std::fprintf(stderr, "[tmp][r5s20] sceSdTransToIOP_noop #%d a0=0x%08x a1=0x%08x a2=0x%08x a3=0x%08x\n",
                     n, getRegU32(ctx, 4), getRegU32(ctx, 5), getRegU32(ctx, 6), getRegU32(ctx, 7));
    }
    // HALOGEN_SND_DUMP=file: append each upload (EE a0, a2 bytes) for an offline ADPCM decode.
    static FILE *dump = []() -> FILE * {
        const char *p = std::getenv("HALOGEN_SND_DUMP");
        return p ? std::fopen(p, "wb") : nullptr;
    }();
    if (dump)
    {
        const uint32_t src = getRegU32(ctx, 4), size = getRegU32(ctx, 6);
        if (size != 0u && size <= 0x100000u && (src & 0x1FFFFFFu) + size <= PS2_RAM_SIZE)
        {
            const uint32_t hdr[3] = {getRegU32(ctx, 5), size, getRegU32(ctx, 7)};
            std::fwrite(hdr, sizeof(hdr), 1, dump);
            std::fwrite(rdram + (src & 0x1FFFFFFu), 1, size, dump);
            std::fflush(dump);
        }
    }
    ctx->r[2] = _mm_setzero_si128();
    ctx->pc = getRegU32(ctx, 31);
}

// ---------------------------------------------------------------------------
// Stub: _engineCheckStack — stack integrity check
// ---------------------------------------------------------------------------
static void _engineCheckStack_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->pc = getRegU32(ctx, 31);
}

// ---------------------------------------------------------------------------
// Stub: _listCheckAllIntegrity — list integrity check
// ---------------------------------------------------------------------------
static void _listCheckAllIntegrity_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->pc = getRegU32(ctx, 31);
}

// ---------------------------------------------------------------------------
// Stub: engineFrameEnd — frame end callback
// ---------------------------------------------------------------------------
static void engineFrameEnd_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->pc = getRegU32(ctx, 31);
}

// ---------------------------------------------------------------------------
// Stub: ReferThreadStatus — check IOP thread status
// Return 0x10 to simulate "IOP alive"
// ---------------------------------------------------------------------------
static void ReferThreadStatus_alive(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->r[2] = _mm_set_epi64x(0, 0x10);
    ctx->pc = getRegU32(ctx, 31);
}

// ---------------------------------------------------------------------------
// Stub: textureSmoothBorder — texture filtering
// ---------------------------------------------------------------------------
static void textureSmoothBorder_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->pc = getRegU32(ctx, 31);
}

// ---------------------------------------------------------------------------
// Stub: sceSifQueryMaxFreeMemSize — IOP memory query
// Return 0 to simulate no IOP memory available
// ---------------------------------------------------------------------------
static void sceSifQueryMaxFreeMemSize_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->r[2] = _mm_setzero_si128();
    ctx->pc = getRegU32(ctx, 31);
}

// ---------------------------------------------------------------------------
// Stub: sceSifQueryTotalFreeMemSize — IOP memory query
// Return 0 to simulate no IOP memory available
// ---------------------------------------------------------------------------
static void sceSifQueryTotalFreeMemSize_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->r[2] = _mm_setzero_si128();
    ctx->pc = getRegU32(ctx, 31);
}

static void engineInit_stub(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
static void start_skip_init(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);

// Replace [start, end] of two profile entries; no end entry means a one-instruction range.
static bool stubRange(PS2Runtime &rt, const char *start, const char *end, PS2Runtime::RecompiledFunction fn)
{
    const uint32_t a = profile::addr(start), b = end ? profile::addr(end) : a;
    return a && b && rt.replaceFunctionRange(a, b, fn);
}
static void ps2_main_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
static void textureClear_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
static void objectClear_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
static void preparePowerOff_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
static void unpreparePowerOff_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
static void initialiseIopDriver_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
static void lgKbMInit_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
static void sceCdReadDvdDualInfo_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);

// ---------------------------------------------------------------------------
// Apply all stubs after ELF load
// ---------------------------------------------------------------------------
static void applyHeadlessStubs(PS2Runtime &runtime)
{
    auto &log = std::cerr;

    auto replace_range = [&](const char *start, const char *end, PS2Runtime::RecompiledFunction func,
                             const char *name) {
        const uint32_t startAddr = profile::addr(start);
        if (!stubRange(runtime, start, end, func))
            log << "[stubs] FAILED to replace " << name << " [0x" << std::hex << startAddr << "]" << std::dec << std::endl;
        else
            log << "[stubs] replaced " << name << " [0x" << std::hex << startAddr << "]" << std::dec << std::endl;
    };

    // Core render/task system — skip draw/clip internals
    replace_range("drawObjectsTaskLabel", nullptr, drawObjectsTask_internal_noop, "drawObjectsTask label");
    replace_range("worldClipCubeLabel", nullptr, worldClipCubeToFrustum_internal_noop, "worldClipCubeToFrustum label");

    // Rendering subsystem — skip texture ops
    replace_range("textureSmoothBorder", "textureSmoothBorderEnd", textureSmoothBorder_noop, "textureSmoothBorder");

    // Engine internals
    replace_range("engineCheckStack", "engineCheckStackEnd", _engineCheckStack_noop, "_engineCheckStack");
    replace_range("listCheckAllIntegrity", "listCheckAllIntegrityEnd", _listCheckAllIntegrity_noop,
                  "_listCheckAllIntegrity");
    replace_range("engineFrameEnd", "engineFrameEndEnd", engineFrameEnd_noop, "engineFrameEnd");

    // IOP/communication
    replace_range("sceSdTransToIOP", nullptr, sceSdTransToIOP_noop, "sceSdTransToIOP");

    // IOP memory queries
    replace_range("sceSifQueryMaxFreeMemSize", nullptr, sceSifQueryMaxFreeMemSize_noop, "sceSifQueryMaxFreeMemSize");
    replace_range("sceSifQueryTotalFreeMemSize", nullptr, sceSifQueryTotalFreeMemSize_noop,
                  "sceSifQueryTotalFreeMemSize");

    // Audio
    replace_range("lgAudInit", "lgAudInitEnd", lgAudInit_noop, "lgAudInit");

    // Thread status — needs to return non-zero for IOP alive check
    replace_range("ReferThreadStatus", nullptr, ReferThreadStatus_alive, "ReferThreadStatus");

    // _start — skip IPL init, jump to ps2_main
    replace_range("_start", "_startEnd", start_skip_init, "_start");

    // engineInit — do GS init then jump to gameInit (skip semaphore polling)
    replace_range("engineInit", "engineInitEnd", engineInit_stub, "engineInit");

    // ps2_main — run C++ static ctors (__main), then jump to engineInit
    replace_range("main", "mainEnd", ps2_main_noop, "ps2_main");

    // Buffer clearing — skip tight loops; objectClear's end stops before removeTag's entry
    replace_range("textureClear", "textureClearEnd", textureClear_noop, "textureClear");
    replace_range("objectClear", "objectClearEnd", objectClear_noop, "objectClear");

    log << "[stubs] All stubs applied." << std::endl;
}

// ---------------------------------------------------------------------------
// Stub: _start@0x100008 — skip IPL initialization
// ---------------------------------------------------------------------------
static void start_skip_init(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    // Replicate the gp setup the real _start performs at 0x100198-0x1001c0
    // (lui $4, 0x48; addiu $4, $4, 0x79f0; move $gp, $4): the game links its
    // gp-relative globals against _gp = 0x4879f0 (see `nm | grep " _gp$"`),
    // not against the ELF header value. $sp is set by the real SetupThread
    // syscall below (matching `_start`), not by the EE scheduler.
    // Item 56: _gp, _args, the re-entry pcs and the call targets are decoded from _start's code.
    const uint32_t gpVal = profile::addr("_gp"), args = profile::addr("_args");
    ctx->r[28] = _mm_set_epi64x(0, static_cast<int64_t>(gpVal)); // $gp

    if (ctx->pc == profile::addr("startAfterInitSys"))
    {
        // The PS2 kernel places the boot argument block at _args/_argv
        // (bss 0x5192C0/0x5192C4; `nm`: _args @ 0x5192c0) before _start runs:
        // for a disc boot that is argc=1, argv[0]="cdrom0:\SLUS_205.65;1".
        // PS2Recomp zero-fills bss and never writes the block (measured:
        // argc=0), so install what the kernel would have. The string goes in
        // unowned bss just past the argv array (next symbol: dataBlock @ 0x519440).
        if (uint8_t *argBlock = getMemPtr(rdram, args))
        {
            static const char kDiscArgv0[] = "cdrom0:\\SLUS_205.65;1";
            const uint32_t strAddr = args + 0x10u;
            if (uint8_t *dst = getMemPtr(rdram, strAddr))
                std::memcpy(dst, kDiscArgv0, sizeof(kDiscArgv0));
            uint32_t block[2] = {1u, strAddr};
            std::memcpy(argBlock, block, sizeof(block));
        }

        // _InitSys returned into this replaced range ($ra = the real
        // `jal _InitSys` at 0x1001e8). In the shipping ELF everything
        // between here and main is dead code: both "constructor" branches
        // guard their calls with a beqz over a register that was just
        // loaded with zero (the word at 0x100200 skips the jalr at
        // 0x100208, and the word at 0x100218 skips the jal at 0x100220;
        // verified against the raw instruction words), so _start itself
        // never executes them. The real C++ static constructors run later
        // through main -> __main -> __do_global_ctors.
        // Continue the live path exactly as _start does (0x10022c-0x10023c):
        //   lui $2, 0x52; addiu $2, $2, -0x6d40   ($2 = 0x5192C0)
        //   lw  $4, 0($2)                         (a0 = *0x5192C0)
        //   jal main (0x2d0818)                   ($ra = 0x10023c)
        //   addiu $5, $2, 4                       (a1 = 0x5192C4, delay slot)
        // ...and let the REAL main run in full.
        if (const uint8_t *src = getMemPtr(rdram, args))
            ctx->r[4] = _mm_set_epi64x(0, static_cast<int64_t>(
                *reinterpret_cast<const uint32_t *>(src)));            // a0
        ctx->r[5] = _mm_set_epi64x(0, static_cast<int64_t>(args + 4u)); // a1
        ctx->r[31] = _mm_set_epi64x(0, static_cast<int64_t>(profile::addr("startAfterMain"))); // $ra
        ctx->pc = profile::addr("main");  // real main
        return;
    }

    if (ctx->pc >= profile::addr("startAfterMain"))
    {
        // main returned into this replaced range ($ra = 0x10023c, the
        // `jal main` delay slot). The real _start tail would execute that
        // addiu (its a1 clobber is dead after main) and then
        // `j 0x2ffb08` (crt0 exit path: global destructors, then _exit).
        // Skip the dead addiu and follow the jump.
        ctx->pc = profile::addr("crt0Exit");
        return;
    }

    // First entry (0x100008). The real _start reaches `jal _InitSys`
    // (0x1001e8) after the gp setup and two syscalls (SetupThread 0x3C, then
    // SetupHeap 0x3D); replicate both, in order, exactly as _start issues
    // them. a0-a3/t0 are the syscall argument registers; _InitSys takes no
    // arguments, but keeping them faithful costs nothing.
    //
    // Phase 1: SetupThread (0x100198-0x1001cc). _start loads
    //   a0 = _gp (0x4879f0), a1 = stack (0x1FC0000), a2 = stack_size (0x40000),
    //   a3 = args (0x5192c0), t0 = root_func (0x100250), v1 = 0x3C, syscall,
    //   then `move $sp, $2`. Running the real syscall reproduces
    //   excludeAsyncCallbackStackRange(0x1FC0000, 0x2000000), which keeps the
    //   async callback pool out of the game's main stack -- something the EE
    //   scheduler's bare `$sp` setup never did.
    ctx->r[4] = _mm_set_epi64x(0, static_cast<int64_t>(gpVal));         // a0 = gp
    ctx->r[5] = _mm_set_epi64x(0, static_cast<int64_t>(profile::addr("_stack")));      // a1 = stack
    ctx->r[6] = _mm_set_epi64x(0, static_cast<int64_t>(profile::addr("_stack_size"))); // a2 = stack_size
    ctx->r[7] = _mm_set_epi64x(0, static_cast<int64_t>(args));                         // a3 = args
    ctx->r[8] = _mm_set_epi64x(0, static_cast<int64_t>(profile::addr("rootFunc")));    // t0 = root_func
    ctx->r[3] = _mm_set_epi64x(0, static_cast<int64_t>(0x3cu));         // v1 = 0x3C
    runtime->handleSyscall(rdram, ctx, 0x0u);
    ctx->r[29] = ctx->r[2];  // $sp = $v0 (the `move $sp, $2` at 0x1001cc)

    // Phase 2: SetupHeap (0x1001d0-0x1001e4).
    //   a0 = 0x8EC91C (_end), a1 = -1 ("rest of RAM"), v1 = 0x3D, syscall.
    // Configures the runtime's guest heap (the newlib sbrk region); the
    // returned heap base is not consumed by the real _start either.
    ctx->r[4] = _mm_set_epi64x(0, static_cast<int64_t>(profile::addr("_end"))); // a0
    ctx->r[5] = _mm_set_epi64x(0, static_cast<int64_t>(0xffffffffu));   // a1
    ctx->r[3] = _mm_set_epi64x(0, static_cast<int64_t>(0x3du));         // v1 = 0x3D
    runtime->handleSyscall(rdram, ctx, 0x0u);
    ctx->r[31] = _mm_set_epi64x(0, static_cast<int64_t>(profile::addr("startAfterInitSys"))); // $ra
    ctx->pc = profile::addr("_InitSys");
}

// ---------------------------------------------------------------------------
// Stub: ps2_main@0x2d0818 — run the C++ static constructors, then engineInit
// The real main (0x2d0818) begins with `jal __main` (0x2f9fa8) at 0x2d0854.
// __main runs __do_global_ctors (0x2f9ee8) once (flag at 0x8ea998), which
// jalrs each of the 101 pointers in __CTOR_LIST__ (0x31f250..__CTOR_END__
// 0x31f3e8): the C++ static constructors (vtable registrations etc.).
// We skip the rest of main's body (cutInitNet/commInitNet/... InitNet calls)
// and jump straight to engineInit afterwards. Same entry and (zero)
// arguments as the real `jal __main`; only the return address differs:
// the real one returns into main at 0x2d085c, ours into engineInit.
// ---------------------------------------------------------------------------
static void ps2_main_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)runtime;
    // main is fully replaced, so any PC inside 0x2d0818-0x2d0c8c re-enters
    // this stub. The phases mirror the real main's live path
    // (disassembled 0x2d0818-0x2d0908):
    //   0x2d0854: jal __main            (C++ static ctors via __do_global_ctors)
    //   0x2d085c: lwc1 $f12, -0x4858($gp)   (engineInit's float arg, 0x483198)
    //   0x2d0860: jal engineInit__Ff    (the REAL engineInit now runs)
    //   0x2d0868+: _engineCheckStack, net inits, gameBoot, gameInit ...
    // We run __main and the real engineInit for real, then resume at the
    // same gameInit handoff the previous engineInit_stub used (jal gameInit,
    // RA=0x2CF048), skipping only main's network-init middle.
    if (ctx->pc == profile::addr("main"))
    {
        // _start's live tail calls main with a0 = *_args and a1 = _args + 4; replicate before anything
        // runs, matching `jal __main`'s argument state (a0/a1 are not
        // consumed by __main, but the registers then flow into engineInit).
        const uint32_t args = profile::addr("_args");
        ctx->r[5] = _mm_set_epi64x(0, static_cast<int64_t>(args + 4u)); // $a1
        if (const uint8_t *src = getMemPtr(rdram, args))
            ctx->r[4] = _mm_set_epi64x(0, static_cast<int64_t>(
                *reinterpret_cast<const uint32_t *>(src)));            // $a0
        ctx->r[31] = _mm_set_epi64x(0, static_cast<int64_t>(profile::addr("mainAfterCtors"))); // re-entry
        ctx->pc = profile::addr("__main"); // __main -> __do_global_ctors
        return;
    }
    if (ctx->pc == profile::addr("mainAfterCtors"))
    {
        // Real main does `lwc1 $f12, engineInitArg($gp)` here; do the same load, then call the REAL
        // engineInit with $ra pointing back into the replaced range.
        if (const uint8_t *src = getMemPtr(rdram, profile::addr("engineInitArg")))
            ctx->f[12] = *reinterpret_cast<const float *>(src); // $f12
        ctx->r[31] = _mm_set_epi64x(0, static_cast<int64_t>(profile::addr("mainAfterEngineInit"))); // re-entry
        ctx->pc = profile::addr("engineInit"); // real engineInit__Ff
        return;
    }
    // engineInit returned. Real main would continue with
    // _engineCheckStack/net-init/gameBoot; the headless path resumes at
    // the same gameInit handoff the old engineInit_stub used.
    ctx->r[31] = _mm_set_epi64x(0, static_cast<int64_t>(profile::addr("gameBootGameInitRa"))); // RA
    ctx->pc = profile::addr("gameInit"); // gameInit__Fv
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
// Stub: PreparePowerOff__Fv@0x2cc230 / UnpreparePowerOff__Fv@0x2cc2c0
// The real PreparePowerOff spawns PowerOffThread, which busy-loops calling
// sceCdPowerOff in a tight while-loop with no yields. On this host the EE
// scheduler has no preemption, so that thread starves the main thread before
// cdInit can run. A real PS2 timeslices threads, so this never deadlocks
// on hardware; headless does not need power-off at all.
// ---------------------------------------------------------------------------
static void preparePowerOff_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    uint32_t ra = getRegU32(ctx, 31);
    ctx->pc = ra;
}

static void unpreparePowerOff_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    uint32_t ra = getRegU32(ctx, 31);
    ctx->pc = ra;
}

// ---------------------------------------------------------------------------
// Stub: InitialiseIopDriver@0x2e8898 — LgKbM IOP keyboard/mouse driver init
// The real function does an RPC to the IOP kbmman driver and, on a status
// mismatch (our IOP response has no valid status), enters a yield-less
// infinite error loop that starves every other guest thread. Headless does
// not need keyboard/mouse; the caller (KbmReaderThread) ignores the return
// value, so returning success is safe.
// ---------------------------------------------------------------------------
static void initialiseIopDriver_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    // [tmp] r5s20: count calls.
    static int n = 0;
    if (n < 8)
    {
        std::fprintf(stderr, "[tmp][r5s20] initialiseIopDriver_noop call #%d\n", ++n);
    }
    else
    {
        ++n;
    }
    ctx->r[2] = _mm_setzero_si128(); // $v0 = 0 (success)
    uint32_t ra = getRegU32(ctx, 31);
    ctx->pc = ra;
}

// ---------------------------------------------------------------------------
// Stub: lgKbMInit@0x2e6ed0 — LgKbM keyboard/mouse driver init
// Real lgKbMInit connects to the IOP kbmman server and spawns
// KbmReaderThread (priority 15) which polls sceSifCallRpc/WaitSema in a
// tight loop. In headless mode WaitSema never blocks, so that higher-priority
// always-ready thread preempts and starves the priority-0 main thread before
// cdInit can run. Headless does not need keyboard/mouse; uninit'd lgKbd*
// calls just fail their internal state checks. Called via function pointer;
// the entry-point stub still intercepts the dispatch.
// ---------------------------------------------------------------------------
static void lgKbMInit_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram; (void)runtime;
    ctx->r[2] = _mm_setzero_si128(); // $v0 = 0 (success)
    uint32_t ra = getRegU32(ctx, 31);
    ctx->pc = ra;
}

// ---------------------------------------------------------------------------
// Stub: sceCdReadDvdDualInfo@0x2e3d90 - DVD dual-layer info query
// The real function issues a SIF RPC to the IOP cdvdman for dual-layer info
// and spins while it never completes, so cdInit (0x164e58) never reaches its
// "\BG\DATA" search and the disc directory is never loaded. Headless serves
// the disc from the single-layer virtual disc built from the host tree, so
// report "no dual-layer info": zero the output slot ($a0 = gp-0x39fc) and
// return 0. cdInit branches on that slot being zero and proceeds either way.
// ---------------------------------------------------------------------------
static void sceCdReadDvdDualInfo_noop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)runtime;
    const uint32_t outAddr = getRegU32(ctx, 4); // gp-0x39fc: dual-layer info output slot
    if (uint8_t *out = getMemPtr(rdram, outAddr))
        *reinterpret_cast<uint32_t *>(out) = 0;
    ctx->r[2] = _mm_setzero_si128(); // $v0 = 0
    ctx->pc = getRegU32(ctx, 31);    // return to $ra
}


// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Stub: engineInit@0x1902b0 — GS init then jump to gameInit
// Does minimal GS setup (reset graph, set display environment) then jumps
// directly to gameInit, skipping all semaphore polling loops.
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Stub: engineInit@0x1902b0 - GS init, initSif, cdInit, then gameInit
//
// The real engineInit runs the GS setup, initSif (0x18E6A0) and cdInit
// (0x164E58) before jumping to gameInit. This stub replaces the whole
// function range, so it re-dispatches each phase from re-entry points inside
// the replaced range (0x1902b4..0x1902c4 all map back to this stub).
//
// dispatchGuestBranch() returns false when the EE scheduler needs a
// checkpoint: ctx->pc is left at the next guest instruction, the scheduler
// loop re-dispatches it, and when that call chain finally does `jr $ra` it
// lands on the re-entry point, which re-runs this stub at the next phase.
// Ignoring the return value (the old behavior) lost every phase that hit a
// checkpoint: initSif/cdInit never ran, the disc directory was never loaded,
// and every lump lookup failed.
// ---------------------------------------------------------------------------
static void engineInit_stub(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    (void)rdram;
    if (!runtime) { ctx->pc = profile::addr("gameInit"); return; }
    const uint32_t base = profile::addr("engineInit"); // the re-entry points are base + 4 * phase

    // Dispatch one phase with $ra pointed at the next re-entry point.
    // false => checkpoint pending: stop and let the scheduler resume; the
    // stub re-enters at the re-entry point when the chain completes.
    auto dispatchPhase = [&](uint32_t target, uint32_t nextPc, const char *name) -> bool
    {
        ctx->r[31] = _mm_set_epi64x(0, nextPc); // $ra = re-entry point
        const bool ok = runtime->dispatchGuestBranch(rdram, ctx, target, base, nextPc,
                                                     PS2Runtime::GuestBranchKind::DirectCall, name);
        return ok;
    };

    switch ((ctx->pc - base) / 4u)
    {
    case 0:
    {
        // sceGsResetGraph(0, interlace=2, omode=2, ffmode=0)
        ctx->r[4] = _mm_setzero_si128();
        ctx->r[5] = _mm_set_epi64x(0, 2);
        ctx->r[6] = _mm_set_epi64x(0, 2);
        ctx->r[7] = _mm_setzero_si128();
        if (!dispatchPhase(profile::addr("sceGsResetGraph"), base + 4u, "sceGsResetGraph"))
            return;
        [[fallthrough]];
    }
    case 1:
    {
        // sceGsSetDefDispEnv(0, 0, 0, 640)
        ctx->r[4] = _mm_setzero_si128();
        ctx->r[5] = _mm_setzero_si128();
        ctx->r[6] = _mm_setzero_si128();
        ctx->r[7] = _mm_set_epi64x(0, 640);
        if (!dispatchPhase(profile::addr("sceGsSetDefDispEnv"), base + 8u, "sceGsSetDefDispEnv"))
            return;
        [[fallthrough]];
    }
    case 2:
    {
        // sceGsPutDispEnv(0)
        ctx->r[4] = _mm_setzero_si128();
        if (!dispatchPhase(profile::addr("sceGsPutDispEnv"), base + 12u, "sceGsPutDispEnv"))
            return;
        [[fallthrough]];
    }
    case 3:
        // initSif: SIF/RPC + CD subsystem setup (the real engineInit calls it
        // before cdInit; without it the CD client state stays uninitialized).
        if (!dispatchPhase(profile::addr("initSif"), base + 16u, "initSif"))
            return;
        [[fallthrough]];
    case 4:
        // cdInit: reads DVD info, searches "\BG\DATA", loads the directory
        // pages via sceCdRead, and inits the CD stream state.
        if (!dispatchPhase(profile::addr("cdInit"), base + 20u, "cdInit"))
            return;
        [[fallthrough]];
    case 5:
    {
        // Custom heap init (memInit). The shipped engineInit heap block
        // (0x1906ec-0x190748) computes its size as (v1 - 0x8EC91C) +
        // 0xFFFB1000 with v1 compiler-folded to 0x5A0000: s3 is set at
        // 0x1902ec-0x1902f0 to sltiu(sltu(0x1FFFFFFF, 0x1FC00000), 1), a
        // constant 0, so the 0x200000 branch at 0x1906f8 is dead. The
        // resulting size 0xFFC646E4 is negative: the __wrap_malloc
        // request, the memset destination and the memInit size are all
        // garbage, the header list memAlloc walks never gets a usable
        // block, and every allocation fails (Total=0, Free=0). Dispatch
        // memInit directly on a valid region instead: the low megabyte
        // of RDRAM (0x0-0x100000). Nothing else uses it -- the image
        // loads at 0x100000+, the EE scheduler keeps stacks at the top
        // of RAM, and on the console this is EE-kernel territory the
        // engine never touches.
        ctx->r[4] = _mm_set_epi64x(0, static_cast<int64_t>(0x000F0000u)); // $a0 = ptr
        ctx->r[5] = _mm_set_epi64x(0, static_cast<int64_t>(0x000F0000u)); // $a1 = size
        if (!dispatchPhase(profile::addr("memInit"), base + 24u, "memInit"))
            return;
        [[fallthrough]];
    }
    case 6:
    default:
        // jal gameInit, RA = gameLoop
        ctx->r[31] = _mm_set_epi64x(0, profile::addr("gameBootGameInitRa"));
        ctx->pc = profile::addr("gameInit");
        return;
    }
}

// Forward declaration reference for main_headless_render.cpp linkage
// ---------------------------------------------------------------------------
// engineInit replaced by engineInit_stub
