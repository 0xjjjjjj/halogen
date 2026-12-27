// Memory card access (mc module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kMcAsyncMode = 0x486c34; // int MC async mode flag (gp - 0xDBC)
constexpr uint32_t kMcBusyFlag = 0x486c60;    // int MC busy state flag (gp - 0xD90)
constexpr uint32_t kMcPendingFlag = 0x486c54; // int MC pending flag (gp - 0xD9C)
constexpr uint32_t kCmdQueueHead = 0x486cd0; // int command queue head (gp - 0xD20)
constexpr uint32_t kCmdQueueTail = 0x486cd4; // int command queue tail (gp - 0xD1C)
constexpr uint32_t kCmdQueueSlot3 = 0x486cd8; // int command queue slot 3 (gp - 0xD18)
constexpr uint32_t kCmdQueueSlot4 = 0x486cdc; // int command queue slot 4 (gp - 0xD14)

// int MC_GetAsyncMode(): the MC async-mode state of the memory card driver.
void MC_GetAsyncMode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(g.ld32(kMcAsyncMode));
}

// int commandQueueEmpty(): head == tail means the async command queue is empty.
void commandQueueEmpty(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    const uint32_t diff = g.ld32(kCmdQueueHead) ^ g.ld32(kCmdQueueTail);
    g.ret(diff == 0 ? 1 : 0);
}

// void MCA_Reset(): resets the memory-card async command queue.
void MCA_Reset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(6);
    g.st32(kCmdQueueTail, 0);
    g.st32(kCmdQueueSlot4, 0xFFFFFFFF);
    g.st32(kCmdQueueHead, 0);
    g.st32(kCmdQueueSlot3, 0);
    g.ret();
}

// int MC_Busy(): busy while the driver reports work or the async mode is unset.
void MC_Busy(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    if (g.ld32(kMcBusyFlag) != 0)
    {
        g.ret(0);
        return;
    }
    if (static_cast<int32_t>(g.ld32(kMcAsyncMode)) != -1)
    {
        g.ret(1);
        return;
    }
    g.ret(g.ld32(kMcPendingFlag) != 0 ? 1 : 0);
}


// void MCA_ClearInfo(): for each of the two ports, zeroes 4 words of MCA_Present and sets
// 4 words of MCA_Formatted to -1 (unknown format).
void MCA_ClearInfo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kPresent = 0x42F420;   // lui/addiu $t2: MCA_Present
    constexpr uint32_t kFormatted = 0x42F400; // lui/addiu $t1: MCA_Formatted
    bool atOuterHead = true;
    if (ctx->pc == 0x25c688u)
    {
        g.charge(23);
        SET_GPR_S32(ctx, 10, static_cast<int32_t>(kPresent)); // addiu $t2
        SET_GPR_S32(ctx, 9, static_cast<int32_t>(kFormatted)); // addiu $t1
        SET_GPR_S32(ctx, 7, 0);            // daddu $a3,$zero,$zero: port counter
        SET_GPR_S32(ctx, 8, -1);           // addiu $t0,-1: the "unknown" value
        SET_GPR_S32(ctx, 6, 0);            // daddu $a2,$zero,$zero: word offset base
    }
    else if (ctx->pc == 0x25c6a8u)
    {
        // checkpoint resume at the outer head: state is already in ctx
    }
    else
    {
        atOuterHead = false;               // resume at the inner head 0x25c6b0
    }
    for (;;)
    {
        if (atOuterHead)
        {
            SET_GPR_S32(ctx, 4, GPR_S32(ctx, 6) << 2); // sll $a0,$a2,2
            SET_GPR_S32(ctx, 5, 3);                    // addiu $a1,$zero,3
        }
        for (;;) // inner head 0x25c6b0
        {
            const uint32_t addrA = GPR_U32(ctx, 4) + GPR_U32(ctx, 10); // addu $v0,$a0,$t2
            const uint32_t addrB = GPR_U32(ctx, 4) + GPR_U32(ctx, 9);  // addu $v1,$a0,$t1
            SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) - 1); // addiu $a1,$a1,-1
            g.st32(addrA, 0);                         // sw $zero,0($v0)
            SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 4); // addiu $a0,$a0,4
            const bool taken = GPR_S32(ctx, 5) >= 0; // bgez $a1
            g.st32(addrB, GPR_U32(ctx, 8));          // delay: sw $t0,0($v1) (always)
            if (!taken)
                break;
            if (g.backedge(0x25c6b0, 16))
                return;      // checkpoint may yield at the inner head
        }
        SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) + 1); // addiu $a3,$a3,1
        const bool outerTaken = GPR_S32(ctx, 7) < 2; // slti $v0,$a3,2 + bnez
        SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) + 4);   // delay: addiu $a2 (always)
        if (!outerTaken)
            break;
        if (g.backedge(0x25c6a8, 3))
            return;          // checkpoint may yield at the outer head
        atOuterHead = true;
    }
    g.ret();
}


// void MCA_Cmd(int cmd, int a, int b, int c): pushes one 16-byte record (cmd,a,b,c) at
// commandQueue[queueEnd], advancing queueEnd (wrapping past 255); when the new end equals
// queueStart it burns an empty countdown instead of returning straight away.
void MCA_Cmd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kQueueEnd = 0x486CD4;      // lw/sw -0xD1C($gp): queueEnd index
    constexpr uint32_t kQueueStart = 0x486CD0;    // lw -0xD20($gp): queueStart index
    constexpr uint32_t kCommandQueue = 0x42F440;  // lui/addiu $v1: 16-byte records
    if (ctx->pc == 0x25c790u)
    {
        g.charge(29);
        const int32_t end = g.ld32(kQueueEnd);    // lw $v0,queueEnd
        int32_t next = end + 1;                   // addiu $t1,$v0,1
        if (((next ^ 0x100) & 0xFFFFFFFFu) == 0) // xori + movz: wrap past index 255
            next = 0;
        SET_GPR_S32(ctx, 9, next);
        const uint32_t rec = kCommandQueue + (static_cast<uint32_t>(end) << 4); // sll+addu
        g.st32(rec + 0x0, g.arg(0));              // sw $a0
        g.st32(rec + 0x4, g.arg(1));              // sw $a1
        g.st32(rec + 0x8, g.arg(2));              // sw $a2
        g.st32(rec + 0xC, g.arg(3));              // sw $a3
        g.st32(kQueueEnd, static_cast<uint32_t>(next)); // bne delay: sw $t1 (always)
        if (static_cast<uint32_t>(next) != g.ld32(kQueueStart)) // bne $t1,$t4 taken: done
        {
            g.ret();
            return;
        }
        SET_GPR_S32(ctx, 2, 0xFF - 0x20);         // addiu $v0,$zero,0xFF; addiu $v0,-0x20
    }
    else               // checkpoint resume at the countdown head: state is already in ctx
    {
        // $v0 lives in ctx
    }
    for (;;)           // countdown head 0x25c7e0: an empty wait loop
    {
        if (GPR_S32(ctx, 2) < 0) // bgezl $v0 not taken: countdown done
            break;
        SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) - 0x20); // delay slot (taken only)
        if (g.backedge(0x25c7e0, 25))
            return;      // checkpoint may yield at the countdown head
    }
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x25ad08, MC_GetAsyncMode, Int);
HALOGEN_GAME_FUNC(0x25c8d0, commandQueueEmpty, Int);
HALOGEN_GAME_FUNC(0x25c6e8, MCA_Reset, Void);
HALOGEN_GAME_FUNC(0x25acd8, MC_Busy, Int);
HALOGEN_GAME_FUNC(0x25c688, MCA_ClearInfo, Void);
HALOGEN_GAME_FUNC(0x25c790, MCA_Cmd, Void);
