// Trigger volumes (Trigger class): message loading and point-inside tests.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

// int Trigger::msg_load(char *s): copies the first string word to +0x64 and its
// fifth byte (sign-extended) to +0x60; always leaves 5 in $v0 ((s+5) - s).
void triggerMsgLoad(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(9);
    const uint32_t self = g.arg(0);
    const uint32_t s = g.arg(1); // daddu $v0,$a1,$zero keeps the string pointer
    g.st32(self + 0x64, g.ld32(s));        // lw $a2,-0x4($a1) after a1 += 4; sw $a2,0x64($a0)
    g.st8(self + 0x60, g.lds8(s + 4));    // lb $v1,-0x1($a1) after a1 += 5; sb in jr delay slot
    g.ret(5);                              // subu $v0,$a1,$v0 = 5
}

// int Trigger::objectInside(GameObject *obj): tests the point at a1+0x10/+0x14
// against the box at a0+0x4C..0x58 with four c.le.s compares. The delay slot of
// the first bc1f zeroes $v0 on every path, so a failing compare returns 0; only
// all-four-pass (py <= box+0x58) returns 1. The
// fcr31 updates are mirrored because the guest may rely on the flags afterwards.
void triggerObjectInside(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(20);
    const uint32_t box = g.arg(0);
    const uint32_t pt = g.arg(1);
    const float px = g.ldf(pt + 0x10);      // lwc1 $f2,0x10($a1)
    const float bxmin = g.ldf(box + 0x4c);  // lwc1 $f0,0x4C($a0)
    ctx->fcr31 = FPU_C_OLE_S(bxmin, px) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    SET_GPR_U64(ctx, 2, 0);                 // bc1f delay slot: daddu $v0,$zero,$zero, every path
    if (!(ctx->fcr31 & 0x800000))           // bc1f -> end, $v0 = 0
    {
        g.ret();
        return;
    }
    const float py = g.ldf(pt + 0x14);      // lwc1 $f1,0x14($a1)
    const float b50 = g.ldf(box + 0x50);
    ctx->fcr31 = FPU_C_OLE_S(b50, py) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    if (!(ctx->fcr31 & 0x800000))           // bc1f -> end, $v0 = 0 (first delay slot)
    {
        g.ret();
        return;
    }
    const float b54 = g.ldf(box + 0x54);
    ctx->fcr31 = FPU_C_OLE_S(px, b54) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    if (!(ctx->fcr31 & 0x800000))           // c.le.s $f2,$f0; bc1f -> end, $v0 = 0
    {
        g.ret();
        return;
    }
    const float b58 = g.ldf(box + 0x58);
    ctx->fcr31 = FPU_C_OLE_S(py, b58) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    if (ctx->fcr31 & 0x800000)              // bc1tl -> $v0 = 1 in the delay slot
        SET_GPR_S32(ctx, 2, 1);             // addiu $v0,$zero,1
    g.ret();                                // fall-through keeps $v0 as generated
}

} // namespace

HALOGEN_GAME_FUNC(0x1d1a90, triggerMsgLoad, Int);
HALOGEN_GAME_FUNC(0x1d1ae0, triggerObjectInside, Int);
