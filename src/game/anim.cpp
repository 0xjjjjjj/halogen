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


// int animFindComponentWithFlags(AnimationState *state, int flags): index of the first
// component whose 16-bit flag word (state+0x24, stride 0x20) intersects flags, or
// 0xC4653600 when none does; component count is the signed byte at state+4.
void animFindComponentWithFlags(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kNotFound = 0xC4653600; // lui $v0,0xC465; ori $v0,0x3600
    if (ctx->pc == 0x164130u)
    {
        g.charge(19);
        const int32_t count = static_cast<int8_t>(g.ld8(g.arg(0) + 4)); // lb $v0,4($a0)
        if (count <= 0) // blez $v0: no components
        {
            SET_GPR_S32(ctx, 7, 0); // blez delay slot: daddu $a3,$zero,$zero (always)
            g.ret(kNotFound);
            return;
        }
        SET_GPR_S32(ctx, 7, 0);              // daddu $a3,$zero,$zero (blez delay slot)
        SET_GPR_S32(ctx, 8, count);          // daddu $t0,$v0,$zero: component count
        const uint32_t st = g.arg(0) + 0x10; // addiu $a0,$a0,0x10
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(st));
        SET_GPR_S32(ctx, 3, static_cast<int16_t>(g.ld16(st + 0x14))); // lh $v1,0x14($a0)
    }
    else               // checkpoint resume at the loop head: $v1/$a0/$a3/$t0 already in ctx
    {
        // live state is in ctx
    }
    for (;;)
    {
        SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 0x20);      // head: addiu $a0,$a0,0x20
        const int32_t index = GPR_S32(ctx, 7);            // daddu $v0,$a3,$zero
        SET_GPR_S32(ctx, 7, index + 1);                   // addiu $a3,$a3,1
        const uint64_t word = GPR_U64(ctx, 3) & GPR_U64(ctx, 5); // and $v1,$v1,$a1
        if (word != 0) // bnez $v1: found; slt delay runs always but is dead on this path
        {
            g.ret(static_cast<uint32_t>(index));
            return;
        }
        const bool more = index < GPR_S32(ctx, 8); // slt $a2 (bnez delay) + bnel $a2 test
        if (!more)
        {
            g.ret(kNotFound); // lui/ori $v0; jr $ra
            return;
        }
        SET_GPR_S32(ctx, 3, static_cast<int16_t>(g.ld16(GPR_U32(ctx, 4) + 0x14))); // bnel delay: lh $v1
        if (g.backedge(0x164148, 12))
            return;           // checkpoint may yield at the loop head
    }
}

// void ~AnimationState(AnimationState *st, bool dealloc): clears st->head (zeroing the pointee's
// +0x610 word first), then walks st->frames (count = sign-extended byte at st+5, stride 0x20 from
// st+0xC) clearing each non-null slot's +0x14 word and the slot itself; tail-jumps operator delete
// when arg1 & 1. The generated frame (sp -0x10, sd/ld $ra) is net zero on both exits - operator
// delete is entered with the original $sp either way - so it is skipped (as in listSafeIteratorRemove).
void animStateDtor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc != 0x164080u) // fresh call (the generated switch resumes only at the loop head)
    {
        g.charge(32);
        const uint32_t st = g.arg(0);
        const uint32_t head = g.ld32(st);            // lw $v0,0($a0)
        if (head != 0)                              // beqz $v0 not taken
        {
            g.st32(head + 0x610, 0);                // sw $zero,0x610($v0)
            g.st32(st, 0);                          // sw $zero,0($a0)
        }
        SET_GPR_S32(ctx, 2, (int8_t)g.ld8(st + 5)); // lb $v0,5($a0): frame count
        SET_GPR_U64(ctx, 7, 0);                     // daddu $a3,$zero,$zero: slot index
        SET_GPR_ZE32(ctx, 6, g.ld8(st + 5));        // 0x164074 delay (plain blez: always): lbu $a2
        if (GPR_S64(ctx, 2) > 0)                    // blez not taken: walk the slots
        {
            SET_GPR_S32(ctx, 3, st + 0xC);          // addiu $v1,$a0,0xC: first slot
            goto loop;
        }
        goto tail;                                  // blez taken: nothing to clear
    }
loop:
    for (;;)
    {
        const uint32_t slot = g.ld32(GPR_U32(ctx, 3)); // 0x164080: lw $v0,0($v1)
        if (slot != 0)                             // beql $v0,$zero (likely) not taken
        {
            g.st32(slot + 0x14, 0);                // sw $zero,0x14($v0)
            g.st32(GPR_U32(ctx, 3), 0);            // sw $zero,0($v1)
            SET_GPR_ZE32(ctx, 6, g.ld8(g.arg(0) + 5)); // 0x164094: lbu $a2,5($a0): refresh count
        }
        // Taken path ran the likely delay slot (sll with the old $a2); the fall-through reloads
        // $a2 above - one unconditional sll below is exact for both.
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(SLL32(GPR_U32(ctx, 6), 24))); // sll $v0,$a2,24
        SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) + 1);  // 0x16409c: addiu $a3,$a3,1
        SET_GPR_S32(ctx, 2, SRA32(GPR_S32(ctx, 2), 24)); // sra $v0,$v0,24: signed count
        const bool again = GPR_S64(ctx, 7) < GPR_S64(ctx, 2); // slt $v0,$a3,$v0 + bnez
        SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) + 32); // 0x1640ac delay (plain bnez: always): addiu $v1
        if (!again)
            break;
        if (g.backedge(0x164080, 20))
            return;                                // checkpoint may yield at the loop head
    }
tail:
    if ((g.arg(1) & 1u) != 0)                      // andi $v0,$a1,1 + beqz over the dealloc
        generatedFunction(0x2FEDF0)(rdram, ctx, runtime); // tail j operator delete
    else
        g.ret();                                   // jr $ra (frame was net zero)
}

// void animResetFramestates(AnimationState *st): clears the current framestate pointer and every
// framestate slot in st->frames (count = sign-extended byte at st+4, stride 0x20 from st+0xC);
// each cleared slot gets word 0x14 zeroed first. beqzl nullifies its delay slot when not taken.
void animResetFramestates(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc != 0x1640f8u) // fresh call (the generated switch treats any other pc as default)
    {
        g.charge(24);
        const uint32_t st = g.arg(0);
        const uint32_t cur = g.ld32(st);            // lw $v0,0($a0): current framestate
        if (cur != 0)                               // beqzl $v0,$zero not taken: clear it
        {
            g.st32(cur + 0x610, 0);                // sw $zero,0x610($v0)
            g.st32(st, 0);                         // sw $zero,0($a0)
        }
        SET_GPR_S32(ctx, 2, (int8_t)g.ld8(st + 4)); // lb $v0,4($a0): frame count
        SET_GPR_U64(ctx, 6, 0);                    // 0x1640e8: move $a2,$zero
        SET_GPR_ZE32(ctx, 5, g.ld8(st + 4));       // 0x1640f0 delay (plain blez: always): lbu $a1,4($a0)
        if (GPR_S32(ctx, 2) <= 0)                  // blez $v0 taken: no frames to clear
        {
            g.ret();                               // jr $ra
            return;
        }
        SET_GPR_S32(ctx, 3, GPR_S32(ctx, 4) + 12); // addiu $v1,$a0,0xC: first slot
    }
    for (;;)
    {
        const uint32_t fs = g.ld32(GPR_U32(ctx, 3)); // 0x1640f8: lw $v0,0($v1)
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(fs));
        if (fs != 0)                                 // beqzl $v0,$zero not taken: clear the slot
        {
            g.st32(fs + 0x14, 0);                   // sw $zero,0x14($v0)
            g.st32(GPR_U32(ctx, 3), 0);            // sw $zero,0($v1)
            SET_GPR_ZE32(ctx, 5, g.ld8(g.arg(0) + 4)); // 0x16410c: lbu $a1,4($a0): refresh count
        }
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(SLL32(GPR_U32(ctx, 5), 24))); // sll $v0,$a1,24
        SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) + 1);  // 0x164114: addiu $a2,$a2,1
        SET_GPR_S32(ctx, 2, SRA32(GPR_S32(ctx, 2), 24)); // sra $v0,$v0,24: signed count
        const bool again = GPR_S64(ctx, 6) < GPR_S64(ctx, 2); // slt $v0,$a2,$v0 + bnez
        SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) + 32); // 0x164124 delay: addiu $v1,$v1,0x20 (always)
        if (!again)
            break;
        if (g.backedge(0x1640f8, 18))
            return;                                 // checkpoint may yield at the loop head
    }
    g.ret();                                       // jr $ra
}

// void animInitAnimation(AnimationHeader *hdr): relocates the header's embedded relative pointers
// (+8, +0xC, +0x10) to absolute, then walks the +0x34 node chain (8-byte nodes), relocating each
// next pointer. The +0x38 tail: the delay-slot addu runs on BOTH paths, so a nonzero word is
// stored back as word+base (the zero word stores nothing) -- mirrored from the generated code.
void animInitAnimation(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    bool runLoop = ctx->pc == 0x1637f8u; // checkpoint resume at the loop head: state is in ctx
    if (!runLoop)                        // fresh call (the switch treats any other pc as default)
    {
        g.charge(31);
        const uint32_t base = g.arg(0);
        SET_GPR_U64(ctx, 5, base);                   // daddu $a1,$a0,$zero: header base
        uint32_t v0 = g.ld32(base + 8);              // lw $v0,0x8($a1)
        uint32_t v1 = g.ld32(base + 0x10);           // lw $v1,0x10($a1)
        uint32_t a0 = g.ld32(base + 0xc);            // lw $a0,0xC($a1)
        v0 += base;                                  // addu $v0,$v0,$a1
        const uint32_t chain = g.ld32(base + 0x34);  // lw $a2,0x34($a1)
        v1 += base;                                  // addu $v1,$v1,$a1
        a0 += base;                                  // addu $a0,$a0,$a1
        g.st32(base + 8, v0);                        // sw $v0,0x8($a1)
        g.st32(base + 0x10, v1);                     // sw $v1,0x10($a1)
        g.st32(base + 0xc, a0);                      // 0x1637dc delay (plain beqz: both paths): sw $a0,0xC($a1)
        if (chain != 0)                              // beqz $a2 not taken: walk the chain
        {
            const uint32_t node = chain + base;      // addu $v1,$a2,$a1
            const uint32_t first = g.ld32(node);     // lw $v0,0($v1) at 0x1637e4
            g.st32(base + 0x34, node);               // 0x1637ec delay (plain beqz: both paths): sw $v1,0x34($a1)
            if (first != 0)                          // beqz $v0 not taken: relocate and loop
            {
                SET_GPR_S32(ctx, 3, static_cast<int32_t>(node));          // $v1: current node
                // 0x1637f0 RELOADS *$v1 after the store (differs only if node == base+0x34)
                SET_GPR_S32(ctx, 2, static_cast<int32_t>(g.ld32(node) + base));
                runLoop = true;
            }
        }
    }
    if (runLoop)
    {
        for (;;)
        {
            g.st32(GPR_U32(ctx, 3), GPR_U32(ctx, 2)); // 0x1637f8: sw $v0,0($v1)
            SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) + 8); // addiu $v1,$v1,8
            const uint32_t next = g.ld32(GPR_U32(ctx, 3)); // lw $v0,0($v1)
            SET_GPR_S32(ctx, 2, static_cast<int32_t>(next));
            if (next == 0)                           // bnez $v0 not taken: end of chain
                break;
            SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) + GPR_S32(ctx, 5)); // 0x163810 delay: addu $v0,$v0,$a1
            if (g.backedge(0x1637f8, 22))
                return;                              // checkpoint may yield at the loop head
        }
    }
    const uint32_t base = GPR_U32(ctx, 5);          // 0x163814: lw $v0,0x38($a1) + beqz
    const uint32_t w = g.ld32(base + 0x38);
    SET_GPR_S32(ctx, 2, static_cast<int32_t>(w + base)); // 0x16381c delay addu: runs on BOTH paths
    if (w != 0)                                     // beqz not taken: store the ADDED value
        g.st32(base + 0x38, w + base);             // 0x163820: sw $v0,0x38($a1)
    g.ret();                                       // jr $ra
}

} // namespace

HALOGEN_GAME_FUNC(0x1637a8, animInitState, Void);
HALOGEN_GAME_FUNC(0x164020, animSetSpecialSoundHandler, Void);
HALOGEN_GAME_FUNC(0x1639c8, animAdvanceAnimation, Void);
HALOGEN_GAME_FUNC(0x163830, animAdd, Void);
HALOGEN_GAME_FUNC(0x163930, animAddToEnd, Void);
HALOGEN_GAME_FUNC(0x160128, animAddTransitionTo, Void);
HALOGEN_GAME_FUNC(0x164130, animFindComponentWithFlags, Int);
HALOGEN_GAME_FUNC(0x1640d0, animResetFramestates, Void);
HALOGEN_GAME_FUNC(0x164050, animStateDtor, Void);
HALOGEN_GAME_FUNC(0x1637b0, animInitAnimation, Void);

// getFreeFrameState(): unlink one frame-state node from the free chain and re-link
// it onto the active list, then reinitialize its fields. Mirrors
// getFreeFrameState__Fv_0x161450 instruction by instruction; plain beqz/bnez delay
// slots always run, likely-branch (beql/bnel) delays only when taken.
void getFreeFrameState(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kGpFreeList = 0xFFFFEF20u; // gp-0x10E0: free-chain head ($a2)
    constexpr uint32_t kGpActive = 0xFFFFEF1Cu;   // gp-0x10E4: active-list tail ($a1)
    const bool atScan = ctx->pc == 0x161478u;     // resume point of the scan loop
    if (!atScan)
    {
        g.charge(53);
        SET_GPR_S32(ctx, 6, (int32_t)g.ld32(GPR_U32(ctx, 28) + kGpFreeList));      // lw $a2,-0x10E0($gp)
        SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 6) + 0x14));              // lw $v0,0x14($a2)
        if (GPR_S32(ctx, 2) == 0)                                                   // beqz $v0
        {
            SET_GPR_S32(ctx, 4, GPR_S32(ctx, 6));                                  // delay: daddu $a0,$a2,$zero
            goto tail;
        }
        SET_GPR_ZE32(ctx, 2, g.ld16(GPR_U32(ctx, 2) + 0x1C));                     // lhu $v0,0x1C($v0)
        SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) & 0x4800);                            // andi $v0,$v0,0x4800
        if (GPR_S32(ctx, 2) == 0)                                                  // beqz $v0
        {
            SET_GPR_S32(ctx, 5, (int32_t)g.ld32(GPR_U32(ctx, 28) + kGpActive));   // delay: lw $a1,-0x10E4($gp)
            goto tail;
        }
        SET_GPR_S32(ctx, 7, GPR_S32(ctx, 6));                                     // daddu $a3,$a2,$zero
        SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 4) + 0x10));             // lw $v0,0x10($a0)
    }
    for (;;)                                                                      // scan head 0x161478
    {
        if (GPR_S32(ctx, 2) == 0)                                                // beql $v0,$zero
        {
            SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 6) + 0x14));       // delay: lw $v0,0x14($a2)
            goto scanTail;
        }
        SET_GPR_S32(ctx, 3, (int32_t)g.ld32(GPR_U32(ctx, 4) + 0xC));             // lw $v1,0xC($a0)
        if (GPR_S32(ctx, 3) == 0)                                               // beql $v1,$zero
        {
            SET_GPR_S32(ctx, 7, GPR_S32(ctx, 2));                               // delay: daddu $a3,$v0,$zero
            goto unlink;
        }
        g.st32(GPR_U32(ctx, 3) + 0x10, GPR_U32(ctx, 2));                        // sw $v0,0x10($v1)
        SET_GPR_S32(ctx, 3, (int32_t)g.ld32(GPR_U32(ctx, 4) + 0xC));             // lw $v1,0xC($a0)
    unlink:
        SET_GPR_S32(ctx, 6, GPR_S32(ctx, 7));                                   // daddu $a2,$a3,$zero
        SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 4) + 0x10));             // lw $v0,0x10($a0)
        g.st32(GPR_U32(ctx, 2) + 0xC, GPR_U32(ctx, 3));                         // sw $v1,0xC($v0)
        g.st32(GPR_U32(ctx, 4) + 0xC, GPR_U32(ctx, 5));                         // sw $a1,0xC($a0)
        g.st32(GPR_U32(ctx, 5) + 0x10, GPR_U32(ctx, 4));                        // sw $a0,0x10($a1)
        SET_GPR_S32(ctx, 5, GPR_S32(ctx, 4));                                   // daddu $a1,$a0,$zero
        g.st32(GPR_U32(ctx, 5) + 0x10, 0);                                      // sw $zero,0x10($a1)
        SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 6) + 0x14));             // lw $v0,0x14($a2)
    scanTail:
        SET_GPR_S32(ctx, 4, GPR_S32(ctx, 6));                                   // beqz delay: daddu $a0,$a2 (always)
        if (GPR_S32(ctx, 2) == 0)                                              // beqz $v0
            break;                                                             // -> 0x1614cc
        SET_GPR_ZE32(ctx, 2, g.ld16(GPR_U32(ctx, 2) + 0x1C));                   // lhu $v0,0x1C($v0)
        SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) & 0x4800);                          // andi $v0,$v0,0x4800
        if (GPR_S32(ctx, 2) != 0)                                             // bnel $v0,$zero
        {
            SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 4) + 0x10));       // delay: lw $v0,0x10($a0)
            if (g.backedge(0x161478, 25))
                return;
        }
    }
    g.st32(GPR_U32(ctx, 28) + kGpActive, GPR_U32(ctx, 5));                     // 0x1614cc: sw $a1,-0x10E4($gp)
    g.st32(GPR_U32(ctx, 28) + kGpFreeList, GPR_U32(ctx, 7));                   // sw $a3,-0x10E0($gp)
tail:
    SET_GPR_S32(ctx, 5, GPR_S32(ctx, 6));                                      // daddu $a1,$a2,$zero
    SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 5) + 0x10));               // lw $v0,0x10($a1)
    SET_GPR_S32(ctx, 3, (int32_t)g.ld32(GPR_U32(ctx, 5) + 0x14));               // lw $v1,0x14($a1)
    g.st32(GPR_U32(ctx, 28) + kGpFreeList, GPR_U32(ctx, 2));                   // sw $v0,-0x10E0($gp)
    g.st32(GPR_U32(ctx, 2) + 0xC, 0);                                          // beqz delay: sw $zero,0xC($v0) (always)
    if (GPR_S32(ctx, 3) != 0)
        g.st32(GPR_U32(ctx, 3) + 4, 0);                                        // sw $zero,0x4($v1)
    SET_GPR_S32(ctx, 4, (int32_t)g.ld32(GPR_U32(ctx, 28) + kGpActive));         // lw $a0,-0x10E4($gp)
    g.st32(GPR_U32(ctx, 5) + 0xC, GPR_U32(ctx, 4));                            // sw $a0,0xC($a1)
    g.st32(GPR_U32(ctx, 4) + 0x10, GPR_U32(ctx, 5));                           // sw $a1,0x10($a0)
    g.st32(GPR_U32(ctx, 28) + kGpActive, GPR_U32(ctx, 5));                     // sw $a1,-0x10E4($gp)
    g.st32(GPR_U32(ctx, 5) + 8, 0xF4240);                                      // sw $v1,0x8($a1): lui/ori constant
    g.st32(GPR_U32(ctx, 5) + 0x10, 0);                                         // sw $zero,0x10($a1)
    g.st32(GPR_U32(ctx, 5) + 0x20, 0);                                         // sw $zero,0x20($a1)
    g.st32(GPR_U32(ctx, 5) + 0x24, 0);                                         // sw $zero,0x24($a1)
    g.st32(GPR_U32(ctx, 5) + 0x14, 0);                                         // jr delay: sw $zero,0x14($a1)
    g.ret();
}

// Skipped 2026-12-28 "det timing": the det check diverges at f1674 while this override
// is active; with HALOGEN_GRIND_SKIP=0x161450 the frames are identical to generated
// (runs/grind/quick3). Replay passed all 16 recorded calls, but none exercised the
// scan loop's bnel-not-taken fall-through: the override re-enters the loop head there
// while the generated code falls through to 0x1614cc (writeback exit). Body kept.
// HALOGEN_GAME_FUNC(0x161450, getFreeFrameState, Void);
