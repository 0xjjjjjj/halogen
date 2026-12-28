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

} // namespace

HALOGEN_GAME_FUNC(0x108230, itemGetDamageMultiplier, Float);
HALOGEN_GAME_FUNC(0x108408, itemUnpack, Int);
HALOGEN_GAME_FUNC(0x108498, itemGetProxyMeshId, Int);
HALOGEN_GAME_FUNC(0x1084e0, itemDescriptionCompareToItem, Int);
HALOGEN_GAME_FUNC(0x1b1808, inventoryReset, Void);
