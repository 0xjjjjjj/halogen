// AMX actor/animation state (amx module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kAmxHidePlayers = 0x484f28; // u8 players-hidden flag (gp - 0x2AC8)

// int amxHidePlayers(__amx *amx, int *player): copies the player's hide byte to the global.
void amxHidePlayers(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    g.st8(kAmxHidePlayers, g.ld8(g.arg(1) + 4));
    g.ret(0);
}

// int amx_GetAddr(__amx *amx, int index, int *out): *out = data + field 0x10 + index, else 5.
void amx_GetAddr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(19);
    const uint32_t amx = g.arg(0);
    const int32_t index = g.sarg(1);
    const uint32_t data = g.ld32(amx + 0x00); // lw $a3,0($a0): bnez delay slot, always runs
    const bool inRange = index < static_cast<int32_t>(g.ld32(amx + 0x14));
    if (!inRange && index < static_cast<int32_t>(g.ld32(amx + 0x18)))
    {
        g.ret(5); // AMX_ERR_NOTFOUND
        return;
    }
    if (index < static_cast<int32_t>(g.ld32(amx + 0x1c)))
    {
        const uint32_t offset = g.ld32(data + 0x10); // lw $v1,0x10($a3)
        g.st32(g.arg(2), data + offset + static_cast<uint32_t>(index));
        g.ret(0);
        return;
    }
    g.ret(5); // jr delay slot: addiu $v0,$zero,5
}

// int amxGetString(int *dst, int *src): copies source words into dst as bytes.
// If the first source word is < 256 (signed) the source is per-word chars and each
// word is stored one byte at a time until a zero word; otherwise the source is packed
// 4 bytes per word and gets unpacked low byte first. Returns 0 on every path.
void amxGetString(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(32); // eeCharge(32) before the first guest instruction
    SET_GPR_S32(ctx, 3, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 5)))); // lw $v1,0($a1)
    if (GPR_S32(ctx, 3) < 256) // slti $v0,$v1,0x100; bnez -> label_138950
    {
        SET_GPR_S32(ctx, 7, 0); // bnez delay: daddu $a3,$zero,$zero, always runs
        if (GPR_U32(ctx, 3) != 0)
            goto byteLoop;      // beql $v1,$zero not taken: no delay slot, fall through
        g.st8(GPR_U32(ctx, 4), 0); // beql taken: delay sb $zero,0($a0) -> label_138978
        g.ret(0);               // jr $ra; delay daddu $v0,$zero,$zero
        return;                 // g.ret only sets $pc: C++ execution must stop here
    }
    {
        SET_GPR_S32(ctx, 6, 3); // addiu $a2,$zero,3
        SET_GPR_S32(ctx, 8, 3); // addiu $t0,$zero,3
        // Word loop at label_138918.
        for (;;)
        {
            SET_GPR_S32(ctx, 2, GPR_U32(ctx, 6) << 3); // bne delay: sll $v0,$a2,3, always
            if (GPR_U32(ctx, 6) != GPR_U32(ctx, 8))
                goto wordEmit; // bne taken -> label_138928
            SET_GPR_S32(ctx, 7, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 5)))); // lw $a3,0($a1)
            SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) + 4); // addiu $a1,$a1,4
        wordEmit:
            SET_GPR_S32(ctx, 3, GPR_S32(ctx, 6) + 3);               // addiu $v1,$a2,3
            SET_GPR_S32(ctx, 2, GPR_S32(ctx, 7) >> (GPR_U32(ctx, 2) & 0x1f)); // srav $v0,$a3,$v0
            SET_GPR_U64(ctx, 6, GPR_U64(ctx, 3) & 3);              // andi $a2,$v1,3
            SET_GPR_S32(ctx, 3, static_cast<int32_t>(GPR_U32(ctx, 2) << 24)); // sll $v1,$v0,24
            g.st8(GPR_U32(ctx, 4), static_cast<uint8_t>(GPR_U32(ctx, 2)));    // sb $v0,0($a0)
            SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 1); // bnez delay: addiu $a0,$a0,1, always
            if (GPR_U32(ctx, 3) == 0)
                break;                     // bnez not taken -> jr $ra (no NUL on this path)
            if (g.backedge(0x138918u, 14))
                return;                   // checkpoint may yield at the word-loop head
        }
        g.ret(0); // jr $ra; delay daddu $v0,$zero,$zero
        return;               // g.ret only sets $pc: C++ execution must stop here
    }
byteLoop:
    // Byte loop at label_138958.
    for (;;)
    {
        SET_GPR_S32(ctx, 2, g.ld8(GPR_U32(ctx, 5)));              // lbu $v0,0($a1) zero-ext
        SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) + 4);                 // addiu $a1,$a1,4
        g.st8(GPR_U32(ctx, 4), static_cast<uint8_t>(GPR_U32(ctx, 2))); // sb $v0,0($a0)
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 5)))); // lw $v0,0($a1)
        if (GPR_U32(ctx, 2) == 0)
            break;                             // bnez not taken -> NUL at 0x138974
        SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 1); // bnez delay: addiu $a0,$a0,1, always
        if (g.backedge(0x138958u, 9))
            return;                        // checkpoint may yield at the byte-loop head
    }
    g.st8(GPR_U32(ctx, 4), 0); // 0x138974: sb $zero,0($a0): NUL-terminate
    g.ret(0);                  // jr $ra; delay daddu $v0,$zero,$zero
}

} // namespace

HALOGEN_GAME_FUNC(0x13c2e0, amxHidePlayers, Int);
HALOGEN_GAME_FUNC(0x138758, amx_GetAddr, Int);
HALOGEN_GAME_FUNC(0x138900, amxGetString, Int);
