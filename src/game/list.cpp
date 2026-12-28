// Free-node chain and list helpers (__listNode) used by the game's object lists.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kFreeNodes = 0x486A6C; // gp-0xF84: head of the free-node chain

// __listNode fields (roles inferred from listOnewayLink's use):
constexpr uint32_t kLnLink = 0x0;  // next in the list / free chain
constexpr uint32_t kLnBack = 0x4;  // previous node / owning list head / chain slot
constexpr uint32_t kLnPair = 0x8;  // paired node, handed back by listRemove
constexpr uint32_t kLnData = 0xC;  // payload word
constexpr uint32_t kLnFlag = 0x10; // halfword flag, cleared when a node is popped

// void listOnewayLink(ListHead *listA, ListHead *listB, void *data): pop up to two nodes
// off the freeNodes chain (clearing their +0x10 flag), head-insert the first into list A
// and the second into list B, cross-link the pair through +8 and store data in the first.
void listOnewayLink(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(35);
    uint32_t cur = g.ld32(kFreeNodes); // lw $v0, freeNodes
    uint32_t first = 0;                // $t0: node for list A (stays 0 on an empty chain)
    uint32_t second = 0;               // $a3: node for list B
    if (cur != 0)                      // beqz $v0 at entry
    {
        first = cur;                   // the delay-slot copy of the old head is $t0
        const uint32_t next = g.ld32(cur + kLnLink);
        g.st32(kFreeNodes, next);      // freeNodes = cur->link
        g.st16(cur + kLnFlag, 0);      // sh $zero, 0x10($v1) on the popped node
        cur = next;
    }
    if (cur != 0)                      // beqz $v1 at label_1943b0
    {
        second = cur;
        const uint32_t next = g.ld32(cur + kLnLink);
        g.st32(kFreeNodes, next);
        g.st16(cur + kLnFlag, 0);
    }
    // Head-insert 'first' into list A ($a0), then 'second' into list B ($a1).
    const uint32_t headA = g.arg(0);
    const uint32_t firstNode = g.ld32(headA + kLnLink);
    g.st32(first + kLnLink, firstNode);
    if (firstNode != 0)                // bnel $v0, $zero (delay slot)
        g.st32(firstNode + kLnBack, first);
    g.st32(first + kLnBack, headA);
    g.st32(headA + kLnLink, first);
    const uint32_t headB = g.arg(1);
    const uint32_t secondNode = g.ld32(headB + kLnLink);
    g.st32(second + kLnLink, secondNode);
    if (secondNode != 0)               // bnel $v0, $zero (delay slot)
        g.st32(secondNode + kLnBack, second);
    g.st32(second + kLnBack, headB);
    g.st32(headB + kLnLink, second);
    // Cross-link the pair and store the payload.
    g.st32(first + kLnData, g.arg(2)); // sw $a2, 0xC($t0)
    g.st32(first + kLnPair, second);   // sw $a3, 0x8($t0)
    g.st32(second + kLnData, 0);       // sw $zero, 0xC($a3)
    g.st32(second + kLnPair, first);   // delay slot before jr $ra
    g.ret();
}

// void listRemove(__listNode *node): unlink node from its list through the +4 back-pointer,
// hand the +8 structure back onto the freeNodes chain, then relink node->link and push node.
void listRemove(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(31);
    const uint32_t node = g.arg(0);
    const uint32_t back = g.ld32(node + kLnBack);      // lw $v1, 0x4($a0)
    if (back != 0)                                     // beqz $v1
        g.st32(back + kLnLink, g.ld32(node + kLnLink)); // sw $v0, 0($v1)
    // label_1944b4: beql is a likely branch here - the delay slot (pair load) runs only on
    // the taken path; the fall-through unlinks next->prev = prev instead.
    uint32_t v1;
    if (g.ld32(node + kLnLink) == 0)                  // beql $v1, $zero -> label_1944cc
        v1 = g.ld32(node + kLnPair);                 // delay slot: lw $v1, 0x8($a0)
    else
    {
        g.st32(g.ld32(node + kLnLink) + kLnBack, g.ld32(node + kLnBack)); // sw $v0, 0x4($v1)
        v1 = g.ld32(node + kLnPair);                 // lw $v1, 0x8($a0)
    }
    // label_1944cc: a null pair falls back to the freeNodes head.
    if (v1 == 0)
    {
        v1 = g.ld32(kFreeNodes);                      // delay slot lw $v1, freeNodes
    }
    else
    {
        // Splice v1's chain slot: rewrite a1's links when present; the pushed value
        // (v0) is the old freeNodes head on both paths.
        uint32_t a1 = g.ld32(v1 + kLnBack);          // lw $a1, 0x4($v1)
        if (a1 == 0)                                  // beql $a1, $zero (delay slot)
            a1 = g.ld32(v1 + kLnLink);               // lw $a1, 0($v1)
        else
        {
            g.st32(a1 + kLnLink, g.ld32(v1 + kLnLink)); // sw $v0, 0($a1)
            a1 = g.ld32(v1 + kLnLink);
        }
        if (a1 != 0)                                 // beql $a1, $zero (delay slot)
            g.st32(a1 + kLnBack, g.ld32(v1 + kLnBack)); // sw $v0, 0x4($a1)
        g.st32(v1 + kLnLink, g.ld32(kFreeNodes));  // sw $v0, 0($v1): link to the old head
        g.st32(kFreeNodes, v1);                    // sw $v1, freeNodes
        // the lw $v1, freeNodes that follows reads back v1 itself, so v1 stays the pushed node
    }
    g.st32(node + kLnLink, v1);                     // sw $v1, 0($a0)
    g.st32(kFreeNodes, node);                      // delay slot before jr $ra
    g.ret();
}

// void listInit(): rebuilds the free-node chain: 6095 nodes of 20 bytes grow down from
// 0x7CAC18, each node's link word pointing at the next one up; freeNodes is reset to the
// base and the top node's link cleared.
void listInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kNodeBase = 0x7CAC18; // addiu $v0: first (lowest) node address
    if (ctx->pc == 0x194420u)
    {
        g.charge(23);
        SET_GPR_S32(ctx, 4, 6094);        // addiu $a0,$zero,0x17CE: countdown
        SET_GPR_S32(ctx, 2, kNodeBase);  // addu $v0,$at,$v0: cursor
        SET_GPR_S32(ctx, 3, kNodeBase + 0x14); // addu $v1: value stored (next node up)
    }
    else               // checkpoint resume at the loop head: state is already in ctx
    {
        // $a0/$v0/$v1 live in ctx
    }
    for (;;)
    {
        int32_t count = GPR_S32(ctx, 4) - 1; // addiu $a0,$a0,-1
        SET_GPR_S32(ctx, 4, count);
        const uint32_t cursor = GPR_U32(ctx, 2);
        g.st32(cursor, GPR_U32(ctx, 3));    // sw $v1,0($v0)
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(cursor - 0x14)); // addiu $v0 (before branch)
        const bool taken = count >= 0;     // bgez $a0
        SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) - 0x14); // delay slot: addiu $v1 (runs always)
        if (!taken)
            break;
        if (g.backedge(0x194448, 16))
            return;         // checkpoint may yield at the loop head
    }
    g.st32(kFreeNodes, 0x7AD000);          // addiu $v0,$a1,-0x3000; sw $v0,freeNodes
    g.st32(0x7CAC2C, 0);                   // jr delay: sw $zero,-0x23D4($at): clear top link
    g.ret();
}

// void listDestroy(ListHead *head): unlinks every node of the head's chain, starting at
// [head], and pushes the collected nodes onto the global free list at gp-0xF84.
void listDestroy(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    constexpr uint32_t kFreeListHead = 0x486a6c; // lw/sw at gp - 0xF84 (global free-list head)
    Guest g{rdram, ctx, runtime};
    g.charge(36);
    SET_GPR_S32(ctx, 4, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 4)))); // lw $a0,0($a0): first node
    SET_GPR_S32(ctx, 6, static_cast<int32_t>(g.ld32(kFreeListHead)));   // bnez/beqz delay: lw $a2 (always)
    if (GPR_U32(ctx, 4) == 0) // beqz $a0: empty -> skip straight to the return
    {
        g.ret(); // label_194388 jr $ra (no delay slot)
        return;
    }
    SET_GPR_S32(ctx, 7, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 4)))); // lw $a3,0($a0): next-node cursor
    for (;;) // Unlink loop at label_194310.
    {
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 4) + 4))); // lw $v0,4($a0): next
        if (GPR_U32(ctx, 2) == 0) // beqz $v0: no next node
        {
            SET_GPR_U64(ctx, 3, GPR_U64(ctx, 7)); // delay: daddu $v1,$a3,$zero (always): v1 = cursor
            SET_GPR_U64(ctx, 6, GPR_U64(ctx, 2)); // label_194324: beql taken: lw $v1,8($a0) delay runs
        }
        else
        {
            g.st32(GPR_U32(ctx, 2), GPR_U32(ctx, 7)); // sw $a3,0($v0): patch the next node's prev
            SET_GPR_S32(ctx, 3, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 4)))); // lw $v1,0($a0): prev
        }
        if (GPR_U32(ctx, 3) == 0) // beql $v1,$zero at label_194324: no prev node
        {
            SET_GPR_S32(ctx, 3, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 4) + 8))); // delay: lw $v1,8($a0)
            if (GPR_U32(ctx, 3) == 0) // beql $v1,$zero at label_194338: no next either
            {
                g.st32(GPR_U32(ctx, 4), GPR_U32(ctx, 6)); // delay: sw $a2,0($a0): node's slot = free head
                SET_GPR_U64(ctx, 6, GPR_U64(ctx, 4));     // label_194374: daddu $a2,$a0,$zero
            }
            else
            {
                SET_GPR_S32(ctx, 5, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 3) + 4))); // lw $a1,4($v1)
                if (GPR_U32(ctx, 5) == 0) // beql $a1,$zero at label_194344
                {
                    SET_GPR_S32(ctx, 5, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 3)))); // delay: lw $a1,0($v1)
                    if (GPR_U32(ctx, 5) == 0) // beql $a1,$zero at label_194358
                    {
                        g.st32(GPR_U32(ctx, 3), GPR_U32(ctx, 6)); // delay: sw $a2,0($v1)
                        SET_GPR_U64(ctx, 6, GPR_U64(ctx, 3));     // label_19436c: daddu $a2,$v1,$zero
                    }
                    else
                    {
                        g.st32(GPR_U32(ctx, 5) + 4, GPR_U32(ctx, 2)); // sw $v0,4($a1)
                        g.st32(GPR_U32(ctx, 3), GPR_U32(ctx, 6));     // sw $a2,0($v1)
                        SET_GPR_U64(ctx, 6, GPR_U64(ctx, 3));         // label_19436c: daddu $a2,$v1,$zero
                    }
                }
                else
                {
                    g.st32(GPR_U32(ctx, 5), GPR_U32(ctx, 2));  // sw $v0,0($a1)
                    SET_GPR_S32(ctx, 5, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 3)))); // lw $a1,0($v1)
                    if (GPR_U32(ctx, 5) == 0) // beql $a1,$zero at label_194358
                    {
                        g.st32(GPR_U32(ctx, 3), GPR_U32(ctx, 6)); // delay: sw $a2,0($v1)
                        SET_GPR_U64(ctx, 6, GPR_U64(ctx, 3));     // label_19436c: daddu $a2,$v1,$zero
                    }
                    else
                    {
                        g.st32(GPR_U32(ctx, 5) + 4, GPR_U32(ctx, 2)); // sw $v0,4($a1)
                        g.st32(GPR_U32(ctx, 3), GPR_U32(ctx, 6));     // sw $a2,0($v1)
                        SET_GPR_U64(ctx, 6, GPR_U64(ctx, 3));         // label_19436c: daddu $a2,$v1,$zero
                    }
                }
                g.st32(GPR_U32(ctx, 4), GPR_U64(ctx, 6)); // label_194370: sw $a2,0($a0)
                SET_GPR_U64(ctx, 6, GPR_U64(ctx, 4));     // label_194374: daddu $a2,$a0,$zero
            }
        }
        SET_GPR_U64(ctx, 4, GPR_U64(ctx, 7));             // label_194378: daddu $a0,$a3,$zero: node = cursor
        const bool more = GPR_U32(ctx, 4) != 0;           // bnel $a0,$zero at label_19437c
        if (!more)
            break;                                        // chain done
        SET_GPR_S32(ctx, 7, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 4)))); // bnel taken delay: lw $a3,0($a0)
        if (g.backedge(0x194310u, 26))
            return;                                      // checkpoint may yield at the loop head
    }
    g.st32(kFreeListHead, GPR_U32(ctx, 6)); // 0x194384: sw $a2,-0xF84($gp): push collected nodes
    g.ret();                                // label_194388 jr $ra (no delay slot)
}

// 0x1946e0: link the safe iterator in front of `node` (node->link is non-null on
// every path that reaches here). this+4 = node; node->link == 0 -> this+0 = 0, else
// node->link->back = this; node->link = this; then the shared exit zeroes this+0xC.
void listSafeIteratorLink(Guest &g, uint32_t it, uint32_t node)
{
    g.st32(it + 4, node);                        // sw $a1,0x4($a0)
    const uint32_t next = g.ld32(node);          // $v0 = lw[a1] (0x1946cc delay slot)
    if (next == 0)                               // beqz $v0 taken
        g.st32(it, 0);                           //   delay: sw $v0,0($a0)
    else
        g.st32(next + 4, it);                    // 0x1946ec: sw $a0,0x4($v0)
    g.st32(node, it);                            // 0x1946f0/f4: v0 = this+4; sw $a0,0($v0)
    g.st32(it + 0xC, 0);                         // 0x1946f8 jr delay: sw $zero,0xC($a0)
    g.ret();
}

// void ListSafeIterator::ListSafeIterator(ListHead *head, int mask): scans the node
// chain for the first node the filter rejects and links the iterator in front of it.
// Entry: head's +0 word is the first node. Empty list: this+0x14 = mask (the only
// place $a2 is stored), this+0/+4/+0xC = 0, return. The first node is prechecked with
// $a2 as the mask: node->data (+0xC) double-dereferenced (+0xC again) and ANDed --
// bits set -> skip to node->link; no bits -> link at the first node; data == 0 ->
// skip. The main loop (head 0x194690) reads the mask from this+0x14 instead (this
// path never stores $a2): same rules, 16 cycles per data==0 step, 5 per bits-set
// step. Chain exhausted: this+0/+4/+0xC = 0. Every path ends with this+0xC = 0.
void listSafeIteratorCtor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(40);
    const uint32_t it = g.arg(0);               // $a0: this
    uint32_t node = g.ld32(g.arg(1));           // lw $a1,0($a1): first node

    if (node == 0)                              // beqz $a1: empty list
    {
        g.st32(it + 0x14, g.arg(2));            // beqz delay: sw $a2,0x14($a0): keep the mask
        g.st32(it, 0);                          // 0x1946d4: sw $zero,0($a0)
        g.st32(it + 4, 0);                      // 0x1946d8 delay: sw $zero,4($a0)
        g.st32(it + 0xC, 0);                    // 0x1946f8 jr delay: sw $zero,0xC($a0)
        g.ret();
        return;
    }

    uint32_t sub = g.ld32(node + kLnData);      // 0x19466c: lw $v0,0xC($a1)
    if (sub == 0)                               // beql taken: delay reloads the node
        node = g.ld32(node);                    // 0x194674: lw $a1,0($a1)
    else
    {
        sub = g.ld32(sub + kLnData);            // 0x194678: lw $v0,0xC($v0)
        if ((sub & g.arg(2)) == 0)              // and $v0,$v0,$a2; beqz taken: no bits
        {
            listSafeIteratorLink(g, it, node);  // 0x1946cc -> link at the first node
            return;
        }
        node = g.ld32(node);                    // 0x194688: bits set -> skip to node->link
    }

    for (;;)                                    // loop head 0x194690
    {
        if (node == 0)                          // beql taken: chain exhausted
        {
            g.st32(it, 0);                      // 0x194694 delay: sw $zero,0($a0)
            g.st32(it + 4, 0);                  // 0x1946d8 delay: sw $zero,4($a0)
            g.st32(it + 0xC, 0);                // 0x1946f8 jr delay: sw $zero,0xC($a0)
            g.ret();
            return;
        }
        sub = g.ld32(node + kLnData);           // lw $v0,0xC($a1)
        if (sub == 0)                           // beql taken: no data -> skip ahead
        {
            node = g.ld32(node);                // 0x1946b0 delay: lw $a1,0($a1)
            if (g.backedge(0x194690u, 16u))
                return;                         // checkpoint may yield at the loop head
            continue;
        }
        sub = g.ld32(sub + kLnData);            // 0x1946b4: lw $v0,0xC($v0)
        const uint32_t mask = g.ld32(it + 0x14); // lw $v1,0x14($a0): the mask from this
        if ((sub & mask) != 0)                  // bnel taken: bits set -> skip ahead
        {
            node = g.ld32(node);                // 0x1946c8 delay: lw $a1,0($a1)
            if (g.backedge(0x194690u, 5u))
                return;                         // checkpoint may yield at the loop head
            continue;
        }
        listSafeIteratorLink(g, it, node);      // fall through -> 0x1946cc: link here
        return;
    }
}

} // namespace

HALOGEN_GAME_FUNC(0x194390, listOnewayLink, Void);
HALOGEN_GAME_FUNC(0x1944a0, listRemove, Void);
HALOGEN_GAME_FUNC(0x194420, listInit, Void);
HALOGEN_GAME_FUNC(0x194300, listDestroy, Void);
HALOGEN_GAME_FUNC(0x194660, listSafeIteratorCtor, Void);
