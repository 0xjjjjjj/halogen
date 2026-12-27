// HUD info messages (hud module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kInfoMessage = 0x484b18; // u16 hud info message state (gp - 0x2ED8)
constexpr uint32_t kFadeValue = 0x484afc; // int screen-fade value (gp - 0x2EF4)

// void hudClearInfoMessage(): clears the on-screen info message.
void hudClearInfoMessage(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st16(kInfoMessage, 0);
    g.ret();
}

// void hudResetFadeScreen(int on): stores 0x80 when on, else 0, in the fade global.
void hudResetFadeScreen(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(6);
    if (g.arg(0) != 0)
    {
        g.st32(kFadeValue, 0x80);
        SET_GPR_S32(g.ctx, 2, 0x80); // delay slot: addiu $v0,$zero,0x80
        g.ret();
        return;
    }
    g.st32(kFadeValue, 0); // jr delay slot: sw $zero,-0x2EF4($gp)
    g.ret();
}

// void playerPrintPaperDoll(int): no-op in this build; charge 2.
void playerPrintPaperDoll(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

// int playerGetMarkerColor(int which, int alpha): marker RGB for `which` with
// the caller's byte in the alpha position; unknown indices give grey.
void playerGetMarkerColor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(34);
    const uint64_t which = GPR_U64(ctx, 4); // the bnez/bnel chain compares 64 bits
    uint32_t rgb;
    if (which == 0)
        rgb = 0x3A2FB6u;
    else if (which == 1)
        rgb = 0x1ED918u;
    else if (which == 2)
        rgb = 0x21DBD8u;
    else if (which == 3)
        rgb = 0xD13D47u;
    else
        rgb = 0x808080u;
    g.ret(rgb | (g.arg(1) << 24)); // or $v0,$v1,$v0 in the jr delay slot
}

// int gameButtonToIcon(int button): icon index for a controller button, or
// -1 / 0x86 for unknown buttons (movn on button^2 picks between them).
void gameButtonToIcon(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(39);
    const uint64_t b = GPR_U64(ctx, 4);
    uint32_t icon;
    switch (b)
    {
        case 0x80:   icon = 0x7D; break;
        case 0x20:   icon = 0x7B; break;
        case 0x10:   icon = 0x7C; break;
        case 0x40:   icon = 0x7E; break;
        case 0x8000: icon = 0x7F; break;
        case 0x2000: icon = 0x80; break;
        case 0x1000: icon = 0x81; break;
        case 0x4000: icon = 0x82; break;
        case 0x4:    icon = 0x83; break;
        case 0x1:    icon = 0x84; break;
        case 0x8:    icon = 0x85; break;
        default:
            g.ret((b ^ 2) ? 0xFFFFFFFFu : 0x86u); // xori/movn at 0x1d067c
            return;
    }
    g.ret(icon);
}


// void playerClearSpellEffect(): zeroes the per-player spell-effect display state
// (spellAlpha, lightIntensity, lightInc; spellAlphaInc for all but the last player),
// nmPlayers entries of 4 bytes each.
void playerClearSpellEffect(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kNmPlayers = 0x484538;      // lw $t0,-0x34B8($gp): player count
    constexpr uint32_t kLightIntensity = 0x4085C0; // addiu $t4: per-player light intensity
    constexpr uint32_t kLightInc = 0x4085B0;       // addiu $t3: per-player light increment
    constexpr uint32_t kSpellAlpha = 0x408560;     // addiu $t2: per-player spell alpha
    constexpr uint32_t kSpellAlphaInc = 0x4085D0;  // addiu $t1: per-player alpha increment
    if (ctx->pc == 0x1ab878u)
    {
        g.charge(26);
        const int32_t n = g.ld32(kNmPlayers); // lw $t0: nmPlayers
        SET_GPR_S32(ctx, 7, 0);               // blez delay: daddu $a3 (always)
        if (n <= 0)                           // blez $t0: no players
        {
            g.ret();
            return;
        }
        SET_GPR_S32(ctx, 8, n);               // player count for the slt
        SET_GPR_S32(ctx, 12, static_cast<int32_t>(kLightIntensity));
        SET_GPR_S32(ctx, 11, static_cast<int32_t>(kLightInc));
        SET_GPR_S32(ctx, 10, static_cast<int32_t>(kSpellAlpha));
        SET_GPR_S32(ctx, 9, static_cast<int32_t>(kSpellAlphaInc));
    }
    else               // checkpoint resume at the loop head: state is already in ctx
    {
        // $a3/$t0-t4 live in ctx
    }
    for (;;)
    {
        const uint32_t off = GPR_U32(ctx, 7) << 2; // sll $v0,$a3,2
        SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) + 1);  // addiu $a3,$a3,1
        const bool taken = GPR_S32(ctx, 7) < GPR_S32(ctx, 8); // slt $t1,$a3,$t0 + bnez
        g.st32(off + GPR_U32(ctx, 12), 0);         // sw $zero,lightIntensity[i]
        g.st32(off + GPR_U32(ctx, 10), 0);         // sw $zero,spellAlpha[i]
        g.st32(off + GPR_U32(ctx, 11), 0);         // sw $zero,lightInc[i]
        if (!taken)
            break;                                 // last player: no alpha-inc store
        g.st32(off + GPR_U32(ctx, 9), 0);         // bnez delay: sw $zero,spellAlphaInc[i]
        if (g.backedge(0x1ab8a8, 22))
            return;      // checkpoint may yield at the loop head
    }
    g.ret();
}


// int playerGetSkillRank(int player, int skillId): walks the player's skill list (paired
// halfwords, stride 4, -1 terminated) at 0x408600 + player*0x5DB0 + 0x5CA0; returns the
// rank halfword (+2) of the matching entry, or 0 when the list is empty or lacks the id.
void playerGetSkillRank(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kPlayerBase = 0x408600; // lui $at,0x41; addiu $at,-0x7A00
    constexpr uint32_t kListOff = 0x5CA0;      // lh offsets: list head inside the player block
    if (ctx->pc == 0x1ac260u)
    {
        g.charge(23);
        SET_GPR_S32(ctx, 2, 0x5DB0);           // addiu $v0,$zero,0x5DB0
        SET_GPR_S32(ctx, 3, -1);               // addiu $v1,$zero,-1: end sentinel
        const int64_t result = static_cast<int64_t>(GPR_S32(ctx, 4)) * 0x5DB0; // mult $a0,$a0,$v0
        ctx->lo = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(result)));
        ctx->hi = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(result >> 32)));
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(result)); // the recompiler keeps the low word
        const uint32_t base = kPlayerBase + GPR_U32(ctx, 4); // addu $a0,$at,$a0
        const int32_t head = static_cast<int16_t>(g.ld16(base + kListOff)); // lh $v0,0x5CA0($a0)
        if (head == -1) // beq $v0,$v1: empty list
        {
            SET_GPR_S32(ctx, 2, 0);            // jr delay: daddu $v0,$zero,$zero
            g.ret();
            return;
        }
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(base + kListOff)); // addiu $a0,$a0,0x5CA0
        SET_GPR_S32(ctx, 2, head);             // lh $v0,0($a0)
    }
    else if (ctx->pc == 0x1ac2a0u)
    {
        // checkpoint resume at the reload: re-read the entry, then the sentinel check runs
        SET_GPR_S32(ctx, 2, static_cast<int16_t>(g.ld16(GPR_U32(ctx, 4)))); // lh $v0,0($a0)
        if (GPR_S32(ctx, 2) == -1)             // bne $v0,$v1 not taken: end of list
        {
            SET_GPR_S32(ctx, 2, 0);            // jr delay: daddu $v0,$zero,$zero
            g.ret();
            return;
        }
    }
    else               // checkpoint resume at label_1ac290: state is already in ctx
    {
        // $a0/$v0/$v1 live in ctx
    }
    for (;;)           // label_1ac290
    {
        if (GPR_S32(ctx, 2) == g.sarg(1)) // bnel $v0,$a1 not taken: found
        {
            SET_GPR_S32(ctx, 2, static_cast<int16_t>(g.ld16(GPR_U32(ctx, 4) + 2))); // jr delay: lh 2($a0)
            g.ret();
            return;
        }
        SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 4); // bnel delay: addiu $a0 (taken only)
        SET_GPR_S32(ctx, 2, static_cast<int16_t>(g.ld16(GPR_U32(ctx, 4)))); // lh $v0,0($a0)
        if (GPR_S32(ctx, 2) == -1) // bne $v0,$v1 not taken: ran off the end
            break;
        if (g.backedge(0x1ac290, 17))
            return;      // checkpoint may yield at label_1ac290
    }
    SET_GPR_S32(ctx, 2, 0);            // jr delay at 0x1ac2b4: daddu $v0,$zero,$zero
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x1c7688, hudClearInfoMessage, Void);
HALOGEN_GAME_FUNC(0x1c7da0, hudResetFadeScreen, Void);
HALOGEN_GAME_FUNC(0x1ac258, playerPrintPaperDoll, Void);
HALOGEN_GAME_FUNC(0x1ac1d0, playerGetMarkerColor, Int);
HALOGEN_GAME_FUNC(0x1d05f8, gameButtonToIcon, Int);
HALOGEN_GAME_FUNC(0x1ab878, playerClearSpellEffect, Void);
HALOGEN_GAME_FUNC(0x1ac260, playerGetSkillRank, Int);
