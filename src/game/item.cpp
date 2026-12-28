// item:: subsystem overrides (readable C++ for generated item functions).
#include "halogen_grind.h"

namespace
{

using halogen::grind::Guest;

constexpr uint32_t kItemDescTable = 0x32b320; // description pointer table (lui 0x33 + addiu -0x4CE0)

// float item::getDamageMultiplier(item::description *): constant 1.0f in this
// build; charge 4; the float result rides $f0 via retf.
void itemGetDamageMultiplier(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    g.retf(1.0f);
}

// void item::unpack(description *d): rewrites d's first word from an index into
// a pointer: table base + index * 64 (sll 6). The sw runs in the jr $ra delay
// slot and the pointer rides $v0 on return.
void itemUnpack(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    const uint32_t d = g.arg(0);
    const uint32_t idx = g.ld32(d);                    // lw $v0,0($a0)
    const uint32_t ptr = kItemDescTable + (idx << 6); // sll $v0,$v0,6; addu $v0,$at,$v0
    g.st32(d, ptr);                                    // delay slot: sw $v0,0($a0)
    g.ret(ptr);
}

// int item::getProxyMeshId(item::description *d): both exits end in lh([d]+0x34).
// When bit 36 of the 64-bit word at d+8 is clear (or on direct entry at
// 0x1084d0) that halfword alone is returned; otherwise bits 11-15 of the word
// (dsra 11; andi $a0,$a0,0x1F in the beqz delay slot) are added to it (addu in
// the jr $ra delay slot). The dsll32/dsra32 pair sign-extends the field but is
// the identity for 0..31.
void itemGetProxyMeshId(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc == 0x1084d0u) // direct entry: lw $v0,0($a1); jr $ra + lh $v0,0x34($v0) delay
    {
        g.ret(g.lds16(g.ld32(g.arg(1)) + 0x34));
        return;
    }
    g.charge(17);
    const uint32_t self = g.arg(0);               // daddu $a1,$a0,$zero
    const uint64_t word = READ64(ADD32(self, 8)); // ld $v1,0x8($a1)
    const bool clear = (word & 0x1000000000ULL) == 0; // and $v1,$v1,0x8000<<21; beqz -> label_1084d0
    uint32_t field = 0;
    if (!clear)
    {
        field = static_cast<uint32_t>(static_cast<int64_t>(word) >> 11) & 0x1F; // dsra; andi delay
    }
    const uint32_t p = g.ld32(self);              // lw $v0,0($a1) (both paths)
    const int32_t hw = g.lds16(p + 0x34);         // lh ...0x34($v0) (label_1084d0 delay or 0x1084c4)
    g.ret(clear ? static_cast<uint32_t>(hw)
                : static_cast<uint32_t>(static_cast<uint32_t>(hw) + field));
}

// int item::description::compareToItem(item::description *other): 1 only when
// other's +0 word is nonzero, the 64-bit words at +8 match, the +0 words match
// and the zero-extended +0x20 words match; every mismatch (and a null +0 word)
// returns 0 through the daddu delay slot or fall-through.
void itemDescriptionCompareToItem(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(17);
    const uint32_t a = g.arg(0);
    const uint32_t b = g.arg(1);
    const uint32_t w0 = g.ld32(b);              // lw $a2,0($a1)
    if (w0 == 0)                                // beqz $a2 -> 0 (daddu delay slot)
    {
        g.ret(0);
        return;
    }
    if (READ64(ADD32(a, 8)) != READ64(ADD32(b, 8))) // ld $v1/$v0,0x8; bne -> 0
    {
        g.ret(0);
        return;
    }
    if (g.ld32(a) != w0)                       // lw $v0,0($a0); bne $v0,$a2 -> 0
    {
        g.ret(0);
        return;
    }
    const bool same = g.ld32(a + 0x20) == g.ld32(b + 0x20); // lwu pair; beq -> 1
    g.ret(same ? 1u : 0u);                     // addiu 1 delay slot, or daddu fall-through
}

// void inventoryReset(): zeroes two words (+0x18, +0x24) per player entry with stride
// 0x74 from 0x427288; the player count is nmPlayers at gp-0x34b8 (0x484538).
void inventoryReset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    int32_t count;
    uint32_t addr;
    if (ctx->pc == 0x1b1808u)
    {
        g.charge(15);
        count = static_cast<int32_t>(g.ld32(0x484538)); // lw $v1,-0x34b8($gp): nmPlayers
        if (count <= 0)                                 // blez $v1: nothing to reset
        {
            g.ret();
            return;
        }
        addr = 0x427288; // lui 0x42 + addiu 0x7288
    }
    else                 // checkpoint resume at the loop head: state is already in ctx
    {
        count = GPR_S32(ctx, 3);
        addr = GPR_U32(ctx, 2);
    }
    for (;;)
    {
        count -= 1;            // addiu $v1,$v1,-1
        g.st32(addr + 0x18, 0); // sw $zero,0x18($v0)
        g.st32(addr + 0x24, 0); // sw $zero,0x24($v0)
        const bool taken = count != 0; // bnez $v1
        addr += 0x74;          // bnez delay slot: addiu $v0,$v0,0x74 (generated: runs always)
        SET_GPR_S32(ctx, 3, count);
        SET_GPR_U32(ctx, 2, addr);
        if (!taken)
            break;
        if (g.backedge(0x1b1820, 11))
            return;            // checkpoint may yield at the loop head
    }
    g.ret();
}

// float item::getWeight(item *it, ...): f2 = the float at [it]+8; when 15.0f
// is below it, f2 -= (f2 - 15.0f) * k1 (k1 = [gp-0x7EAC]). Scales f2 by the
// halfword at it+4, then scans up to four halfwords from it+0x24 in 8-byte
// steps for the marker 0x24 (bnel is branch-likely: its delay slot, the
// mismatch counter, runs only when taken; the bnez delay a1 += 8 runs on both
// paths). On a match the halfword at it+6+a1 rides $v0 out (the `b` delay
// slot); four mismatches ride 0. Result = (float)v0 * k2 ([gp-0x7EA8]) + f2,
// the add.s riding the jr $ra delay slot. Loop head 0x108128, back-edge charge
// 28; live registers go back to ctx (and $f2 to the context) before each
// back-edge so a yield resumes correctly.
void itemGetWeight(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(40);
    const uint32_t it = g.arg(0);                          // $a0
    constexpr uint32_t kWeightClipScale = 0x47fb44;       // lwc1 $f1,-0x7EAC($gp)
    constexpr uint32_t kWeightResultScale = 0x47fb48;     // lwc1 $f1,-0x7EA8($gp)
    const uint32_t p = g.ld32(it);                        // lw $v0,0($a0)
    float f0 = 15.0f;                                     // lui $at,0x4170; mtc1 $at,$f0
    float f2 = g.ldf(p + 8);                             // lwc1 $f2,8($v0)
    ctx->fcr31 = FPU_C_OLT_S(f0, f2) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    const bool clip = ctx->fcr31 & 0x800000;             // c.lt.s true: 15.0f < f2; bc1f skips the block then
    int32_t v0 = g.lds16(it + 4);                        // bc1f delay: lh $v0,4($a0) (always)
    if (clip)
    {
        f0 = FPU_SUB_S(f2, f0);                          // sub.s $f0,$f2,$f0
        f0 = FPU_MUL_S(f0, g.ldf(kWeightClipScale));    // lwc1 $f1; mul.s $f0,$f0,$f1
        f2 = FPU_SUB_S(f2, f0);                         // sub.s $f2,$f2,$f0
    }
    const uint32_t a3 = ADD32(it, 6);                   // label_108104: addiu $a3,$a0,6
    const int32_t t0 = 0x24;                           // addiu $t0,$zero,0x24
    const uint32_t a0p4 = ADD32(it, 4);               // addiu $a0,$a0,4
    int32_t a1 = 0x20;                                // addiu $a1,$zero,0x20
    int32_t a2 = 0;                                   // daddu $a2,$zero,$zero
    f2 = FPU_MUL_S(f2, FPU_CVT_S_W(v0));              // mtc1/cvt.s.w; mul.s $f2,$f2,$f0
    SET_GPR_S32(ctx, 7, static_cast<int32_t>(a3));    // keep the yield-live registers current
    SET_GPR_S32(ctx, 8, t0);
    SET_GPR_S32(ctx, 4, static_cast<int32_t>(a0p4));
    int32_t v0ret = 0;
    for (;;)                                           // label_108128
    {
        const int32_t v1 = g.lds16(ADD32(static_cast<uint32_t>(a0p4), static_cast<uint32_t>(a1))); // addu $v0,$a0,$a1; lh $v1,0($v0)
        if (v1 != t0)                                 // bnel $v1,$t0 (likely): mismatch
        {
            ++a2;                                     // delay slot: addiu $a2,$a2,1 (taken only)
            const bool cont = a2 < 4;                // label_108148: slti $v0,$a2,4; bnez $v0
            a1 += 8;                                 // delay slot: addiu $a1,$a1,8 (always)
            if (!cont)
            {
                v0ret = 0;                           // 0x108158: daddu $v0,$zero,$zero
                break;
            }
            SET_GPR_S32(ctx, 5, a1);
            SET_GPR_S32(ctx, 6, a2);
            ctx->f[2] = f2;
            if (g.backedge(0x108128u, 28u))
                return;          // checkpoint may yield at the loop head
            continue;
        }
        v0ret = g.lds16(ADD32(a3, static_cast<uint32_t>(a1))); // addu $v0,$a3,$a1; b delay: lh $v0,0($v0)
        break;                                       // label_10815c
    }
    float r0 = FPU_CVT_S_W(v0ret);                  // mtc1 $v0,$f0; cvt.s.w $f0,$f0
    r0 = FPU_MUL_S(r0, g.ldf(kWeightResultScale));  // lwc1 $f1,-0x7EA8($gp); mul.s $f0,$f0,$f1
    r0 = FPU_ADD_S(r0, f2);                         // jr $ra delay: add.s $f0,$f0,$f2
    g.retf(r0);
}

} // namespace

HALOGEN_GAME_FUNC(0x108230, itemGetDamageMultiplier, Float);
HALOGEN_GAME_FUNC(0x108408, itemUnpack, Int);
HALOGEN_GAME_FUNC(0x108498, itemGetProxyMeshId, Int);
HALOGEN_GAME_FUNC(0x1084e0, itemDescriptionCompareToItem, Int);
HALOGEN_GAME_FUNC(0x1b1808, inventoryReset, Void);
HALOGEN_GAME_FUNC(0x1080d8, itemGetWeight, Float);
