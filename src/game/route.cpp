// Route table housekeeping: routeClear wipes the per-room route slots and the
// flush table before a new route walk.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kRouteBase = 0x438F08;  // lui $v0,0x44 + addiu -0x70F8: $a2, room slot base
constexpr uint32_t kRouteTail = 0x440EF8; // $a2 + 0x7FF0: $t2, tail slot (halfword at +8)
constexpr uint32_t kFlushBase = 0x441000; // lui 0x44 + 0xF08 + 0xF8: flush word table

// routeClear(): for each of the 512 room slots: word -1 at the slot head link
// (the last slot writes a halfword -1 at kRouteTail+8 instead), halfword -2 at
// +0x3A, then 8 halfword -1 entries walking down from +0x32; afterwards 8 words
// of -2 in the flush table. Mirrors routeClear__Fv_0x2bfbd8 instruction by
// instruction, including every delay slot.
void routeClear(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    const bool atInner = ctx->pc == 0x2bfc50u; // resume inside the inner clear loop
    const bool atEpi = ctx->pc == 0x2bfc90u;   // resume in the flush-table loop
    if (ctx->pc == 0x2bfbd8u)
    {
        g.charge(55);
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(0x440000));          // lui $v0
        g.st32(GPR_U32(ctx, 28) + 0xFFFFEB6Cu, 0);                    // sw $zero,-0x1494($gp)
        SET_GPR_S32(ctx, 6, static_cast<int32_t>(kRouteBase));        // addiu $a2,$v0,-0x70F8
        g.st32(GPR_U32(ctx, 28) + 0xFFFFEB70u, 0);                    // sw $zero,-0x1490($gp)
        SET_GPR_S32(ctx, 5, 0);                                       // daddu $a1,$zero,$zero
        SET_GPR_S32(ctx, 12, static_cast<int32_t>(kRouteBase + 12));  // addiu $t4,$a2,0xC
        SET_GPR_S32(ctx, 7, -1);                                      // addiu $a3,$zero,-1
        SET_GPR_S32(ctx, 11, 0x1FF);                                  // addiu $t3,$zero,0x1FF
        SET_GPR_S32(ctx, 10, static_cast<int32_t>(kRouteTail));       // addiu $t2,$a2,0x7FF0
        SET_GPR_S32(ctx, 9, -2);                                      // addiu $t1,$zero,-2
        SET_GPR_S32(ctx, 8, static_cast<int32_t>(kRouteBase));        // daddu $t0,$a2,$zero
        SET_GPR_S32(ctx, 3, 0);                                       // sll $v1,$a1,6
    }
    if (!atEpi)
    {
        bool skipSetup = atInner; // resumed at the inner head: state already in ctx
        for (;;)                  // outer room loop, head 0x2bfc08
        {
            if (!skipSetup)
            {
                SET_GPR_S32(ctx, 4, GPR_S32(ctx, 3) + 0x30);          // addiu $a0,$v1,0x30
                const uint32_t head = GPR_U32(ctx, 4) + GPR_U32(ctx, 12); // addu $v0,$a0,$t4
                g.st32(head, 0xFFFFFFFF);                             // bne delay slot: sw $a3,0($v0), both paths
                if (GPR_S32(ctx, 5) != GPR_S32(ctx, 11))              // bne $a1,$t3
                {
                    SET_GPR_S32(ctx, 2, GPR_S32(ctx, 4) + GPR_S32(ctx, 6)); // addu $v0,$a0,$a2
                    SET_GPR_S32(ctx, 4, GPR_S32(ctx, 5) + 1);         // addiu $a0,$a1,1
                    g.st16(GPR_U32(ctx, 2) + 8, (uint16_t)GPR_U32(ctx, 4)); // sh $a0,0x8($v0)
                }
                else
                {
                    g.st16(GPR_U32(ctx, 10) + 8, 0xFFFF);             // sh $a3,0x8($t2)
                    SET_GPR_S32(ctx, 4, GPR_S32(ctx, 5) + 1);         // delay of b: addiu $a0
                }
                // 0x2bfc34: next slot's pointers and the -2 sentinel
                SET_GPR_S32(ctx, 2, GPR_S32(ctx, 3) + GPR_S32(ctx, 6)); // addu $v0,$v1,$a2
                SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) + GPR_S32(ctx, 8)); // addu $v1,$v1,$t0
                g.st16(GPR_U32(ctx, 2) + 0x3A, 0xFFFE);               // sh $t1,0x3A($v0)
                SET_GPR_S32(ctx, 2, GPR_S32(ctx, 3) + 0x32);          // addiu $v0,$v1,0x32
                SET_GPR_S32(ctx, 5, -1);                              // addiu $a1,$zero,-1
                SET_GPR_S32(ctx, 3, 7);                               // addiu $v1,$zero,7
            }
            skipSetup = false;
            for (;;)                     // inner clear loop, head 0x2bfc50
            {
                SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) - 1);             // addiu $v1,$v1,-1
                g.st16(GPR_U32(ctx, 2), (uint16_t)GPR_U32(ctx, 5));   // sh $a1,0($v0)
                const bool taken = GPR_S32(ctx, 3) >= 0;              // bgez $v1
                SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) - 2);             // delay: addiu $v0,-2
                if (!taken)
                    break;
                if (g.backedge(0x2bfc50, 34))
                    return;
            }
            SET_GPR_S32(ctx, 5, GPR_S32(ctx, 4));                     // daddu $a1,$a0,$zero
            const bool outerTaken = GPR_S32(ctx, 5) < 0x200;          // slti $v0,$a1,0x200 + bnez
            SET_GPR_S32(ctx, 3, GPR_S32(ctx, 5) << 6);                // delay: sll $v1,$a1,6
            if (!outerTaken)
                break;
            if (g.backedge(0x2bfc08, 3))
                return;
        }
    }
    if (!atEpi)
    {
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(kFlushBase));       // lui/addiu/addiu $v0
        SET_GPR_S32(ctx, 4, -2);                                     // addiu $a0,$zero,-2
        SET_GPR_S32(ctx, 3, 7);                                      // addiu $v1,$zero,7
    }
    for (;;)                     // flush-table loop, head 0x2bfc90
    {
        SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) - 1);                    // addiu $v1,$v1,-1
        g.st32(GPR_U32(ctx, 2), 0xFFFFFFFE);                         // sw $a0,0($v0)
        const bool taken = GPR_S32(ctx, 3) >= 0;                     // bgez $v1
        SET_GPR_S32(ctx, 2, GPR_U32(ctx, 2) - 0x20);                 // delay: addiu $v0,-0x20
        if (!taken)
            break;
        if (g.backedge(0x2bfc90, 11))
            return;
    }
    g.st32(GPR_U32(ctx, 28) + 0xFFFFEB74u, 0);                       // delay of jr: sw $zero,-0x148C($gp)
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x2bfbd8, routeClear, Void);
