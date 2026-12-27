// Pad input processing (processAnalogInput and friends).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kAnalogThreshold = 0x47FFB0; // float: dead-zone magnitude (0.32)
constexpr uint32_t kAnalogGain = 0x47FFB4;      // float: gain after the dead zone (1.4705882)

float fbits(uint32_t b)
{
    float f;
    std::memcpy(&f, &b, 4);
    return f;
}

// void processAnalogInput(int x, int y, float *outX, float *outY): stick position biased by -128,
// scaled by 2^-23; magnitude below the dead-zone threshold zeroes both outputs, otherwise the
// vector is shortened toward the rim by (1 - threshold/mag) * gain.
void processAnalogInput(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(37);
    const float scale = fbits(0x3C000000); // lui $at, 0x3C00
    const float xs = FPU_MUL_S(FPU_CVT_S_W(g.sarg(0) - 0x80), scale);
    const float ys = FPU_MUL_S(FPU_CVT_S_W(g.sarg(1) - 0x80), scale);
    const float mag = FPU_SQRT_S(FPU_ADD_S(FPU_MUL_S(xs, xs), FPU_MUL_S(ys, ys)));
    const float thresh = g.ldf(kAnalogThreshold); // lwc1 $f5
    if (mag < thresh)                             // c.lt.s + bc1f: inside dead zone
    {
        g.st32(g.arg(2), 0);
        g.st32(g.arg(3), 0);
        g.ret();
        return;
    }
    const float k = FPU_MUL_S(FPU_SUB_S(1.0f, FPU_DIV_S(thresh, mag)), g.ldf(kAnalogGain));
    g.stf(g.arg(2), FPU_MUL_S(xs, k)); // swc1 $f0 -> *outX
    g.stf(g.arg(3), FPU_MUL_S(ys, k)); // swc1 $f2 (delay slot) -> *outY
    g.ret();
}

// void padInitPadIndexMap(): stores 3,2,1,0 into the four pad-index bytes at 0x48407b
// (gp-0x3975); a nop-filled countdown whose only effect is those stores.
void padInitPadIndexMap(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    int32_t v0, v1;
    if (ctx->pc == 0x168228u)
    {
        g.charge(11);
        v0 = 3;        // addiu $v0,$zero,3
        v1 = 0x48407b; // addiu $v1,$gp,-0x3975
    }
    else               // checkpoint resume at the loop head: state is already in ctx
    {
        v0 = GPR_S32(ctx, 2);
        v1 = GPR_S32(ctx, 3);
    }
    for (;;)
    {
        g.st8(static_cast<uint32_t>(v1), static_cast<uint8_t>(v0)); // sb $v0,0($v1)
        v0 -= 1;            // addiu $v0,$v0,-1
        const bool taken = v0 >= 0; // bgez $v0
        v1 -= 1;            // bgez delay slot: addiu $v1,$v1,-1 (generated: runs always)
        SET_GPR_S32(ctx, 2, v0);
        SET_GPR_S32(ctx, 3, v1);
        if (!taken)
            break;
        if (g.backedge(0x168230, 8))
            return;         // checkpoint may yield at the loop head
    }
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x168378, processAnalogInput, Void);
HALOGEN_GAME_FUNC(0x168228, padInitPadIndexMap, Void);
