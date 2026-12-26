// Animation state helpers (anim module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;
using halogen::grind::generatedFunction;

constexpr uint32_t kAnimSpecialSoundHandler = 0x48691c; // void *specialSoundHandler (gp - 0x10D4)
constexpr uint32_t kAnimTimeLimit = 0x47FF50;     // float at gp - 0x7AA0: transition time cap

// void animInitState(AnimationState *state): state->byte at +4 = 0 (sb in the jr delay slot).
void animInitState(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st8(g.arg(0) + 4, 0);
    g.ret();
}

// void animSetSpecialSoundHandler(void *handler): stored into the global handler.
void animSetSpecialSoundHandler(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st32(kAnimSpecialSoundHandler, g.arg(0)); // sw $a0 in the jr delay slot
    g.ret();
}

// void animAdvanceAnimation(AnimationState *, Point3 *, Point2 *, char *):
// tail thunk into animAdvanceAnimationTime (0x160830) with time = 1.0f in $f12;
// the sd/ld $ra prologue writes dead scratch below entry $sp, so it is left out.
void animAdvanceAnimation(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    g.ctx->f[12] = 1.0f; // mtc1 $at,$f12 (lui 0x3F80)
    generatedFunction(0x160830)(rdram, ctx, runtime);
}

constexpr uint32_t kAnimSlotStride = 32;

// void animAdd(AnimationState *as, AnimationHeader *hdr, int flags): while the signed
// byte as[4] is below the signed byte as[5], stores hdr into slot as[4] (32-byte
// stride, header at +8) and bumps as[4]. as[6..7] ORs in the low 16 bits of flags.
void animAdd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(33);
    const uint32_t hdr = g.arg(1);
    const uint32_t as = g.arg(0);
    if (hdr == 0) // beqz $t0 -> jr $ra
    {
        g.ret();
        return;
    }
    const int32_t idx = g.ld8(as + 4);  // lb, signed
    const int32_t limit = g.ld8(as + 5);
    if (idx >= limit) // slt + beqz: returns when idx >= limit
    {
        g.ret();
        return;
    }
    const uint32_t entry = as + (uint32_t)idx * kAnimSlotStride + 8; // sll 5, addu, delay-slot addiu 8
    g.st8(as + 4, (uint8_t)(idx + 1));                  // sb $a1 (lbu(idx)+1, low byte)
    const uint32_t next = g.ld32(entry + 4);            // lw before the slot link is cleared
    g.st16(as + 6, (uint16_t)(g.ld16(as + 6) | g.arg(2))); // or + sh: flags low 16 bits
    g.st32(entry + 0, hdr);                             // sw $t0
    g.st32(entry + 0x18, 0);                           // sw $zero (first word of the next slot)
    g.st16(entry + 0x1e, 0);                          // sh $zero: beqz delay slot, runs always
    if (next != 0) // beqz $v1: unlink only when the old link is non-null
        g.st32(next + 0x14, 0);                        // sw $zero, 0x14($v1)
    g.st32(entry + 4, 0);                             // sw $zero
    g.st16(entry + 0x1c, (uint16_t)g.arg(2));        // sh $a2: flags low 16 bits
    g.stf(entry + 8, 1.0f);                          // swc1 $f0 (a0+8)
    g.stf(entry + 0xc, 0.0f);                        // swc1 $f1 (a0+0xc)
    g.stf(entry + 0x10, 1.0f);                       // swc1 $f0 (a0+0x10)
    g.stf(entry + 0x14, 0.0f);                       // swc1 $f1 (a0+0x14)
    g.ret();
}

// void animAddToEnd(AnimationState *as, AnimationHeader *hdr, int flags): like
// animAdd, but slot +0x20 gets the float [E] - (float)[[E-0x18]+4], where E is
// the slot base. The prev-link loads happen before the bounds check, as in the
// generated code; they are dead when idx >= limit.
void animAddToEnd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(37);
    const uint32_t hdr = g.arg(1);
    const uint32_t as = g.arg(0);
    if (hdr == 0) // beqz $t2 -> jr $ra
    {
        g.ret();
        return;
    }
    const int32_t idx = g.ld8(as + 4); // lb, signed
    const int32_t limit = g.ld8(as + 5);
    const uint32_t E = as + (uint32_t)idx * kAnimSlotStride; // sll 5 + addu
    const uint32_t prev = g.ld32(E - 0x18);                  // lw $a1, 0($v1), $v1 = E-0x18
    const float startTime = FPU_CVT_S_W((int32_t)g.ld32(prev + 4)); // lwc1 + cvt.s.w
    if (idx >= limit) // slt + beqz $a0 -> jr $ra (delay-slot lwc1 is dead here)
    {
        g.ret();
        return;
    }
    const float delta = FPU_SUB_S(g.ldf(E), startTime); // sub.s $f0, $f1, $f0
    g.st8(as + 4, (uint8_t)(idx + 1));                  // sb $t1
    const uint32_t entry = E + 8;                       // addiu $a3, $v0, 8
    const uint32_t next = g.ld32(entry + 4);            // lw before the slot link is cleared
    g.st16(as + 6, (uint16_t)(g.ld16(as + 6) | g.arg(2))); // or + sh: flags low 16 bits
    g.st32(entry + 0, hdr);                             // sw $t2
    g.stf(entry + 0x18, delta);                         // swc1 in the beqz delay slot: always stored
    if (next != 0) // beqz $v1
        g.st32(next + 0x14, 0);                         // sw $zero, 0x14($v1)
    g.st32(entry + 4, 0);                              // sw $zero
    g.st16(entry + 0x1c, (uint16_t)g.arg(2));          // sh $a2: flags low 16 bits
    g.st32(entry + 0x14, 0);                           // sw $zero
    g.st32(entry + 0xc, 0);                            // sw $zero
    g.stf(entry + 0x10, 1.0f);                         // swc1 $f0
    g.stf(entry + 8, 1.0f);                            // swc1 $f0
    g.ret();
}

// void animAddTransitionTo(AnimationState *as, AnimationHeader *hdr, int flags, float time):
// adds a transition in the 32-byte slot ring counted by as+4 (cap as+5), evicting the
// oldest as+0xC slot when full. With count 0 the time argument is replaced by 0.0f; the
// stored rate is 1.0 below the kAnimTimeLimit cap, else 1/(time*60). $v0 (the byte stored
// at as+4) is the slt result on the roomy path and the evicted slot pointer when the count
// lands on 0 there, so it is tracked literally.
void animAddTransitionTo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(52);
    const uint32_t as = g.arg(0);
    const uint32_t hdr = g.arg(1);
    if (hdr == 0) // beqz $a1 -> jr $ra
    {
        g.ret();
        return;
    }
    int32_t count = g.lds8(as + 4); // lb $v1
    const int32_t cap = g.lds8(as + 5);
    uint32_t v0; // the stored count byte's source register
    uint32_t t0;
    if (count < cap) // slt $v0 + bnez $v0
    {
        v0 = 1;                      // the slt result on this path
        t0 = static_cast<uint32_t>(count) << 5;
    }
    else
    {
        count -= 1;
        t0 = static_cast<uint32_t>(count) << 5;
        const uint32_t slot = as + 0xC + t0; // addiu $v0,$a0,0xC + addu
        const uint32_t old = g.ld32(slot);   // lw $a3, 0($v0)
        if (old != 0)                // beqz $a3
        {
            g.st32(old + 0x14, 0);
            g.st32(slot, 0);
        }
        v0 = slot;                   // $v0 keeps the slot pointer here
    }
    float time = g.farg(0);          // $f12: the float argument
    int32_t newCount;
    if (count != 0)                  // bnez $v1 at label_160168
        newCount = count + 1;       // delay-slot addiu $v0, $v1, 1
    else
    {
        time = 0.0f;                 // mtc1 $zero, $f12
        newCount = static_cast<int32_t>(v0);
    }
    const uint32_t entry = as + t0 + 8; // addu $v1,$a0,$t0 + addiu 8
    g.st8(as + 4, static_cast<uint8_t>(newCount)); // sb $v0, 4($a0)
    const uint32_t next = g.ld32(entry + 4);       // lw $a3, 4($v1) before the link clears
    g.st16(as + 6, static_cast<uint16_t>(g.ld16(as + 6) | static_cast<uint16_t>(g.arg(2))));
    g.st32(entry, hdr);                            // sw $a1, 0($v1)
    g.st32(entry + 0x18, 0);                       // sw $zero, 0x18($v1)
    g.st16(entry + 0x1e, 0);                      // sh $zero: beqz delay slot, runs always
    if (next != 0)                                 // beqz $a3 at label_160198
    {
        g.st32(next + 0x14, 0);
        g.st32(entry + 4, 0);
    }
    const float timeLimit = g.ldf(kAnimTimeLimit); // lwc1 $f0, gp-0x7AA0
    g.st16(entry + 0x1c, static_cast<uint16_t>(g.arg(2))); // sh $a2, 0x1C($v1)
    float rate = 1.0f;                             // mtc1 $at(0x3F80), $f1
    if (time < timeLimit)                          // c.lt.s + bc1t
        g.st32(entry + 8, 0);                     // delay-slot sw $zero, 8($v1)
    else
        rate = FPU_DIV_S(1.0f, FPU_MUL_S(time, 60.0f)); // 0x42700000 = 60.0f; div.s $f1,$f1,$f0
    g.stf(entry + 0xc, rate);                     // swc1 $f1, 0xC($v1)
    g.stf(entry + 0x10, 1.0f);                    // swc1 $f0, 0x10($v1)
    g.st32(entry + 0x14, 0);                      // sw $zero, 0x14($v1)
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x1637a8, animInitState, Void);
HALOGEN_GAME_FUNC(0x164020, animSetSpecialSoundHandler, Void);
HALOGEN_GAME_FUNC(0x1639c8, animAdvanceAnimation, Void);
HALOGEN_GAME_FUNC(0x163830, animAdd, Void);
HALOGEN_GAME_FUNC(0x163930, animAddToEnd, Void);
HALOGEN_GAME_FUNC(0x160128, animAddTransitionTo, Void);
