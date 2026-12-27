// Function grind: overrides register with HALOGEN_GAME_FUNC; HALOGEN_GENERATED_ONLY=1 skips them.
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

namespace halogen::grind {

using GameFn = PS2Runtime::RecompiledFunction;

// What the replay test compares on return besides memory, $pc and callee-saved registers.
enum class Abi { Void, Int, Int64, Float };

struct Override {
    uint32_t address;
    GameFn fn;
    const char *name;
    Abi abi;
};

std::vector<Override> &overrides();
const Override *findOverride(uint32_t address);

struct Registrar {
    Registrar(uint32_t address, GameFn fn, const char *name, Abi abi)
    {
        overrides().push_back({address, fn, name, abi});
    }
};

// Installs overrides (unless HALOGEN_GENERATED_ONLY=1) and the trace recorder (HALOGEN_TRACE_FUNCS).
void install(PS2Runtime &runtime);

// Generated function for an address, captured before any override or trace wrapper.
GameFn generatedFunction(uint32_t address);

// EE cycles charged so far (used by the recorder and the replay test to compare cycle charges).
uint64_t eeCycles(PS2Runtime &runtime);

// Typed view of the guest state for readable overrides.
struct Guest {
    uint8_t *rdram;
    R5900Context *ctx;
    PS2Runtime *runtime;

    // Integer argument i: a0-a3 then t0-t3 (EE EABI passes 8 integer args in $4-$11).
    uint32_t arg(int i) const { return GPR_U32(ctx, 4 + i); }
    int32_t sarg(int i) const { return static_cast<int32_t>(GPR_U32(ctx, 4 + i)); }
    // Float argument i: $f12-$f19.
    float farg(int i) const { return ctx->f[12 + i]; }

    uint8_t ld8(uint32_t a) { return READ8(a); }
    uint16_t ld16(uint32_t a) { return READ16(a); }
    uint32_t ld32(uint32_t a) { return READ32(a); }
    int8_t lds8(uint32_t a) { return static_cast<int8_t>(READ8(a)); }
    int16_t lds16(uint32_t a) { return static_cast<int16_t>(READ16(a)); }
    float ldf(uint32_t a) { uint32_t w = READ32(a); float f; std::memcpy(&f, &w, 4); return f; }
    void st8(uint32_t a, uint8_t v) { WRITE8(a, v); }
    void st16(uint32_t a, uint16_t v) { WRITE16(a, v); }
    void st32(uint32_t a, uint32_t v) { WRITE32(a, v); }
    void stf(uint32_t a, float f) { uint32_t w; std::memcpy(&w, &f, 4); WRITE32(a, w); }

    // Cycle charge: an override must charge exactly what the generated code charged (det mode).
    void charge(uint32_t cycles) { runtime->eeCharge(cycles); }

    // Loop back-edge as generated: `if (g.backedge(0x2cb438, 7)) return;` with live state in ctx.
    bool backedge(uint32_t pc, uint32_t cycles) { ctx->pc = pc; return runtime->eeCheckpointDue(cycles); }

    // Return to the caller ($ra) with nothing, an int in $v0 (sign-extended), or a float in $f0.
    void ret() { ctx->pc = GPR_U32(ctx, 31); }
    void ret(uint32_t v) { SET_GPR_S32(ctx, 2, v); ret(); }
    void retf(float v) { ctx->f[0] = v; ret(); }
};

} // namespace halogen::grind

#define HALOGEN_GAME_FUNC(address, fn, abi) \
    static const ::halogen::grind::Registrar s_grindRegistrar_##fn(address, fn, #fn, ::halogen::grind::Abi::abi)
