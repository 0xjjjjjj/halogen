// Heap memory management (mem* functions).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

// void memInit(void *heap, int size): fills the heap with 0xA5 and writes the free-list
// header (magic 0xABCD, size-28 capacity, self-pointers).
void memInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kMovingNode = 0x4868B0;   // sw -0x1140($gp): movingNode
    constexpr uint32_t kStartNode = 0x4868B4;    // sw -0x113C($gp): startNode
    constexpr uint32_t kRawMin = 0x4868AC;       // sw -0x1144($gp): rawMin block size
    constexpr uint32_t kFreeHeap = 0x483B28;     // sw -0x3EC8($gp): MEM_FreeHeap
    constexpr uint32_t kHeapCapacity = 0x483B2C; // sw -0x3EC4($gp): MEM_HeapCapacity
    constexpr uint32_t kDumpCount = 0x483B30;    // sw -0x3EC0($gp): MEM_DumpCount
    auto fillHeap = [&]() -> bool { // fill head 0x1448f8; state ($t2/$a0/$t1/$a3) in ctx
        for (;;)
        {
            const uint32_t at = GPR_U32(ctx, 6) + GPR_U32(ctx, 4); // addu $v1,$t2,$a0
            SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 1);              // addiu $a0,$a0,1
            const bool taken = GPR_S32(ctx, 4) < GPR_S32(ctx, 5);  // slt $v0,$a0,$t1 + bnez
            g.st8(at, static_cast<uint8_t>(GPR_U32(ctx, 7)));      // delay: sb $a3,0($v1) (always)
            if (!taken)
                break;
            if (g.backedge(0x1448f8, 9))
                return true; // checkpoint may yield at the fill head
        }
        return false;
    };
    if (ctx->pc == 0x1448e8u)
    {
        g.charge(27);
        SET_GPR_S32(ctx, 6, static_cast<int32_t>(g.arg(0))); // move $t2,$a0: heap
        SET_GPR_S32(ctx, 4, 0);                              // blez delay: daddu $a0 (always)
        if (g.sarg(1) > 0)                                   // blez $t1: skip the fill
        {
            SET_GPR_S32(ctx, 7, static_cast<int32_t>(0xFFFFFFA5)); // addiu $a3,-0x5B: 0xA5
            if (fillHeap())
                return;     // yielded mid-fill: the scheduler re-dispatches the fill head; do NOT finish here
        }
    }
    else               // checkpoint resume at the fill head: state is already in ctx
    {
        if (fillHeap())
            return;
    }
    const uint32_t heap = GPR_U32(ctx, 6);
    const int32_t size = GPR_S32(ctx, 5);
    const int32_t capacity = size - 28; // addiu $v0,$a1,-0x1C
    g.st32(kMovingNode, heap);          // sw $t2,movingNode
    g.st32(kStartNode, heap);           // sw $t2,startNode
    g.st16(heap, 0xABCD);               // sh $v1,0($t2): free-block magic
    g.st32(heap + 0xc, heap);           // sw $t2,0xC($t2)
    g.st32(heap + 8, 0);                // sw $zero,8($t2)
    g.st16(heap + 2, 0);                // sh $zero,2($t2)
    g.st32(heap + 4, static_cast<uint32_t>(capacity)); // sw $v0,4($t2)
    g.st32(heap + 0x10, heap);          // sw $t2,0x10($t2)
    g.st32(kFreeHeap, static_cast<uint32_t>(capacity)); // sw $v0,MEM_FreeHeap
    g.st32(kHeapCapacity, static_cast<uint32_t>(size)); // sw $t1,MEM_HeapCapacity
    g.st32(kRawMin, 36);                // sw $a0,rawMin (addiu $a0,$zero,0x24)
    g.st32(kDumpCount, 0);              // jr delay: sw $zero,MEM_DumpCount
    g.ret();
}

// int blockGetNmFree(): counts the nodes on two free lists (heads at 0x333d64, 16-byte stride)
// and returns the sum in $v0. The node counter $a0 is zeroed by the 0x144798 delay slot on every
// outer iteration, so each list is counted independently; $a0 is only uninitialized on a fresh entry.
void blockGetNmFree(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    auto walk = [&]() -> bool // 0x1447a0 node-walk head; returns true if the checkpoint yielded
    {
        for (;;)
        {
            const uint32_t node = g.ld32(GPR_U32(ctx, 3)); // lw $v1,0($v1)
            SET_GPR_S32(ctx, 3, static_cast<int32_t>(node));
            SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 1);      // 0x1447b8 delay: addiu $a0,$a0,1 (always)
            if (node == 0)                                 // bnez $v1 not taken: list done
                return false;
            if (g.backedge(0x1447a0, 15))
                return true;                               // checkpoint may yield at the walk head
        }
    };
    if (ctx->pc == 0x1447a0u) // checkpoint resume inside the walk: continue it, then the tail
    {
        if (walk())
            return;
        goto tail;
    }
    if (ctx->pc == 0x144778u) // fresh call
    {
        g.charge(24);                       // eeCharge(24) at the function top
        SET_GPR_S32(ctx, 2, 0x333d64);     // lui/addiu/addiu $v0: list-array base
        SET_GPR_U64(ctx, 6, 0);            // move $a2,$zero: sum of node counts
        SET_GPR_S32(ctx, 5, 2);            // addiu $a1,$zero,2: two lists
        // $a0 (node counter) is deliberately left alone: the generated code never sets it here.
    }
    for (;;)
    {
        const uint32_t head = g.ld32(GPR_U32(ctx, 2));              // 0x144790: lw $v1,0($v0)
        SET_GPR_S32(ctx, 3, static_cast<int32_t>(head));
        SET_GPR_U64(ctx, 4, 0);               // 0x144798 delay: move $a0,$zero (both paths)
        if (head != 0 && walk())
            return;                           // checkpoint may yield inside the walk
        SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) - 1);                   // 0x1447bc: addiu $a1,$a1,-1
        SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) + GPR_S32(ctx, 4));     // 0x1447c0: addu $a2,$a2,$a0
        const bool again = GPR_S32(ctx, 5) >= 0;                    // bgez $a1: more lists
        SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) + 16);                  // 0x1447cc delay: addiu (always)
        if (!again)
            break;
        if (g.backedge(0x144790, 4))
            return;                           // checkpoint may yield at the list head
    }
tail:
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 6));    // 0x1447d4 delay: move $v0,$a2
    g.ret();                                 // jr $ra
}

// void cacheClear(): clears a 16-entry ring cache. Globals gp-0x1080 (head) and gp-0x1084
// (tail) index the ring; each element of the stride-12 array at 0x6E5D80 holds an object
// pointer whose +0x18 halfword is cleared while walking head..tail. Then both globals are
// reset to 0 and every ring element is re-initialised: word0 := 0x6E5E40, halfwords +4/+6/+8
// := 0. Two loops, each with its own checkpoint resume point (0x16ceb8, 0x16cef8).
void cacheClear(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kRing = 0x6E5D80u;     // lui 0x6E + addiu 0x5D80: stride-12 element array
    constexpr uint32_t kInitWord = 0x6E5E40u; // lui 0x6E + addiu 0x5E40: value written to word0
    const uint32_t gp = GPR_U32(ctx, 28);
    const uint32_t kHead = ADD32(gp, 0xFFFFEF80u); // gp - 0x1080: head index
    const uint32_t kTail = ADD32(gp, 0xFFFFEF7Cu); // gp - 0x1084: tail index

    if (ctx->pc == 0x16ceb8u)
        goto loop1; // checkpoint resume at the first-loop head
    if (ctx->pc == 0x16cef8u)
        goto loop2; // checkpoint resume at the re-init loop head (globals already reset)
    {
        g.charge(37);
        const uint32_t head = g.ld32(kHead);   // lw $a0,-0x1080($gp)
        const uint32_t tail = g.ld32(kTail);   // lw $a1,-0x1084($gp)
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(head)); // $a0 = head
        SET_GPR_S32(ctx, 5, static_cast<int32_t>(tail)); // $a1 = tail
        SET_GPR_S32(ctx, 6, static_cast<int32_t>(kRing)); // $a2 = ring base
        const uint32_t obj = g.ld32(kRing + head * 12u);  // lw $v1: ((head<<1)+head)<<2 + base
        g.st16(obj + 0x18, 0);                 // beq delay: sh $zero,0x18($v1) (always)
        if (head == tail)                      // beq $a0,$a1 taken: ring already empty at head
            goto phase2;
    }
loop1:
    for (;;) // 0x16ceb8: clear obj->+0x18 for each slot, head wraps mod 16
    {
        const uint32_t h = (GPR_U32(ctx, 4) + 1u) & 0xFu; // addiu $v0,$a0,1; andi $a0,$v0,0xF
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(h));
        const uint32_t obj = g.ld32(kRing + h * 12u);     // lw $v0,0($v1)
        g.st16(obj + 0x18, 0);                            // bne delay: sh $zero,0x18($v0) (always)
        if (h == GPR_U32(ctx, 5))                         // bne $a0,$a1 not taken: reached tail
            break;
        if (g.backedge(0x16ceb8, 19))
            return;          // checkpoint may yield at the loop head
    }
phase2:
    g.st32(kHead, 0);        // sw $zero,-0x1080($gp)
    g.st32(kTail, 0);        // sw $zero,-0x1084($gp)
    SET_GPR_S32(ctx, 2, static_cast<int32_t>(kInitWord)); // $v0 = 0x6E5E40
    SET_GPR_S32(ctx, 3, static_cast<int32_t>(kRing));     // $v1 = ring base
    SET_GPR_S32(ctx, 4, 15);                              // addiu $a0,$zero,0xF
loop2:
    for (;;) // 0x16cef8: re-init each of the 16 ring elements
    {
        const int32_t a0 = GPR_S32(ctx, 4) - 1;           // addiu $a0,$a0,-1
        SET_GPR_S32(ctx, 4, a0);
        const uint32_t e = GPR_U32(ctx, 3);
        g.st32(e, kInitWord);                             // sw $v0,0($v1)
        g.st16(e + 4, 0);                                // sh $zero,0x4($v1)
        g.st16(e + 6, 0);                                // sh $zero,0x6($v1)
        g.st16(e + 8, 0);                                // sh $zero,0x8($v1)
        SET_GPR_S32(ctx, 3, static_cast<int32_t>(e + 12u)); // bgez delay: addiu $v1,$v1,0xC (always)
        if (a0 < 0)                                      // bgez $a0 not taken: all 16 done
            break;
        if (g.backedge(0x16cef8, 13))
            return;          // checkpoint may yield at the loop head
    }
    g.ret(); // jr $ra
}

} // namespace

HALOGEN_GAME_FUNC(0x1448e8, memInit, Void);
HALOGEN_GAME_FUNC(0x144778, blockGetNmFree, Int);
HALOGEN_GAME_FUNC(0x16ce88, cacheClear, Void);
