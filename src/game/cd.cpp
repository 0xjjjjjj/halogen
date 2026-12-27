// CD streaming state (cd module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kCdBusy = 0x483ffc;    // char cdBusy
constexpr uint32_t kStreaming = 0x483ffd; // char streaming

// int cdIsBusy(): a read or a stream is in flight.
void cdIsBusy(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(9);
    g.ret((g.lds8(kCdBusy) != 0 || g.lds8(kStreaming) != 0) ? 1u : 0u);
}

// char cdIsBusyStreamingNonwithstanding(): only a read counts, an active stream does not.
void cdIsBusyStreamingNonwithstanding(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(static_cast<uint32_t>(static_cast<int32_t>(g.lds8(kCdBusy))));
}

// void lumpCheck(): busy-wait countdown on the global at gp-0x3a64 (0x483f8c); it only
// burns EE cycles (9 per iteration) and writes nothing.
void lumpCheck(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    int32_t v0;
    if (ctx->pc == 0x1663b8u)
    {
        g.charge(13);
        v0 = static_cast<int32_t>(g.ld32(0x483f8c)); // lw $v0,-0x3a64($gp)
        if (v0 <= 0)                                 // blez $v0: nothing to wait for
        {
            g.ret();
            return;
        }
        v0 -= 1; // addiu $v0,$v0,-1: first step before the loop
    }
    else         // checkpoint resume at the loop head: state is already in ctx
    {
        v0 = GPR_S32(ctx, 2);
    }
    for (;;)
    {
        if (v0 == 0) // bnel $v0,$zero not taken: done
            break;
        v0 -= 1;     // bnel delay slot: addiu $v0,$v0,-1 (only when taken)
        SET_GPR_S32(ctx, 2, v0);
        if (g.backedge(0x1663c8, 9))
            return;  // checkpoint may yield at the loop head
    }
    g.ret();
}

// void lumpInitNames(void *table) (0x166548): table = {u16 count, s32 offsets...};
// rewrites each offset slot in place to base + offset; returns base+4 or the last slot.
void lumpInitNames(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    uint32_t base, cursor, count, value;
    if (ctx->pc == 0x166548u)
    {
        g.charge(13);
        base = g.arg(0);
        count = g.ld16(base); // lhu $a1,0($a0): entry count
        if (count == 0)       // beqz $a1 (delay slot sets $v0 = base+4): done
        {
            g.ret(base + 4u);
            return;
        }
        cursor = base + 4u;   // beqz delay addiu $v0,$a0,4 + daddu $v1,$v0,$zero
    }
    else                      // checkpoint resume at the loop head: state is already in ctx
    {
        base = g.arg(0);
        cursor = GPR_U32(ctx, 3);
        count = GPR_U32(ctx, 5);
    }
    for (;;)
    {
        value = g.ld32(cursor); // lw $v0,0($v1)
        count -= 1;             // addiu $a1,$a1,-1
        value += base;          // addu $v0,$v0,$a0: offset -> pointer
        g.st32(cursor, value);  // sw $v0,0($v1)
        const bool taken = count != 0; // bnez $a1
        cursor += 12u;          // bnez delay slot: addiu $v1,$v1,0xc (generated: runs always)
        SET_GPR_S32(ctx, 5, static_cast<int32_t>(count));
        SET_GPR_U32(ctx, 3, cursor);
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(value));
        if (!taken)
            break;
        if (g.backedge(0x166558, 9))
            return;             // checkpoint may yield at the loop head
    }
    g.ret(value);               // $v0 = last rewritten slot
}

} // namespace

HALOGEN_GAME_FUNC(0x166d20, cdIsBusy, Int);
HALOGEN_GAME_FUNC(0x166d48, cdIsBusyStreamingNonwithstanding, Int);
HALOGEN_GAME_FUNC(0x1663b8, lumpCheck, Void);
HALOGEN_GAME_FUNC(0x166548, lumpInitNames, Int);
