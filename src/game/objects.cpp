// GameObject-class vtable stubs reached through message dispatch.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

// int GameObject::msg_hurt(float, GameObject *, int): the base class does nothing.
void objectMsgHurt(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

// void Critter::msg_load(char *): the base-class stub does nothing; the jr $ra
// delay slot zeroes $v0 (daddu $v0,$zero,$zero).
void msgLoadCritter(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(0);
}

// Critter::getModel(): the model pointer lives at 0x40C in the object.
void getModelCritter(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(g.ld32(g.arg(0) + 0x40C));
}

// NPC::getModel(): the model pointer lives at 0x420 in the object.
void getModelNpc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(g.ld32(g.arg(0) + 0x420));
}

constexpr uint32_t kObjectFilterFunction = 0x483b00; // void *(*)(char *, int) filter (gp - 0x3EF0)

// void objectSetFilterFunction(void *(*fn)(char *, int)): stored into the global filter.
void objectSetFilterFunction(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st32(kObjectFilterFunction, g.arg(0)); // sw $a0 in the jr delay slot
    g.ret();
}

constexpr uint32_t kObjectStringPool = 0x4868a4; // char *string pool base (gp - 0x114C)

// char *objectSaveGetFromStringPool(int off): returns pool + off, or null when
// off < 0 (bltz $a0 with a daddu $v0,$zero,$zero delay slot).
void objectSaveGetFromStringPool(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(6);
    const int32_t off = g.sarg(0);
    if (off < 0) // bltz $a0
    {
        g.ret(0); // delay slot: daddu $v0,$zero,$zero
        return;   // explicit return: the branch path must not fall through
    }
    g.ret(g.ld32(kObjectStringPool) + static_cast<uint32_t>(off)); // addu $v0,$v0,$a0
}

// int Gold::msg_load(char *p): stores the word at *p into the object's 0x80 slot
// (sw in the jr $ra delay slot) and returns 4 -- the subu $v0,$a1,$v0 computes
// (p+4) - p.
void goldMsgLoad(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(6);
    const uint32_t word = g.ld32(g.arg(1)); // lw $v1,-0x4($a1) after addiu $a1,4
    g.st32(g.arg(0) + 0x80, word);          // delay slot: sw $v1,0x80($a0)
    g.ret(4);                               // subu $v0,$a1,$v0 == 4; jr $ra
}

// int Torch::msg_load(char *p): stores the low byte of the word at *p into
// the torch's +0x8A slot and rewrites the +0xC flags word: masked with
// 0xFFFFFDFE, then OR'd with 1 (short string) or 0x200 when the word's top
// byte is set (the ori delay slot feeds the sw). Returns 4 -- the subu
// $v0,$a1,$v0 computes (p+4) - p. Re-entry at 0x231060 skips the charge and
// stores $a2 to 0xC($a3) only.
void torchMsgLoad(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc == 0x231060u) // re-entry: jr $ra with the sw $a2 delay slot
    {
        g.st32(g.arg(3) + 0xc, g.arg(2));
        g.ret();              // $v0 keeps its entry value, as generated
        return;
    }
    g.charge(18);
    const uint32_t self = g.arg(0);                           // daddu $a3,$a0,$zero
    const uint32_t word = g.ld32(g.arg(1));                  // lw $a0,-0x4($a1) after addiu $a1,4
    const uint32_t flags = g.ld32(self + 0xc) & 0xFFFFFDFEu; // lw $v1,0xC($a3); and $v1,$v1,-0x202
    g.st8(self + 0x8a, word & 0xFF);                         // sb $a0,0x8A($a3)
    g.st32(self + 0xc, flags);                               // sw $v1,0xC($a3)
    if ((word << 24) == 0)                                   // beqz $a1 taken; ori delay slot dead
        g.st32(self + 0xc, flags | 1);                      // sw $a2,0xC($a3) at 0x231064
    else
        g.st32(self + 0xc, flags | 0x200);                  // ori $a0,$v1,0x200; sw $a0,0xC($a3)
    g.ret(4);                                               // subu $v0,$a1,$v0 == 4; jr $ra
}

// void AddParticleG::run(Point3 const &p): copies the 12 bytes at a1 onto a new
// 16-byte stack frame (the ldl/ldr and sdl/sdr pairs are a plain copy), leaving
// $v0 = the first eight bytes and $v1 = the last four, then restores $sp in the
// jr $ra delay slot.
void addParticleRunPoint3(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(9);
    const uint32_t src = g.arg(1);
    const uint32_t sp = GPR_U32(ctx, 29) - 0x10; // addiu $sp,$sp,-0x10
    SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp));
    const uint32_t w0 = g.ld32(src);             // ldl/ldr pair = 64-bit load of src+0
    const uint32_t w1 = g.ld32(src + 4);
    const int32_t w2 = g.ld32(src + 8);          // lw $v1,0x8($a1)
    SET_GPR_U64(ctx, 2, static_cast<uint64_t>(w0) | (static_cast<uint64_t>(w1) << 32));
    SET_GPR_S32(ctx, 3, w2);
    g.st32(sp, w0);                              // sdl/sdr pair = copy onto the frame
    g.st32(sp + 4, w1);
    g.st32(sp + 8, static_cast<uint32_t>(w2));  // sw $v1,0x8($sp)
    SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp + 0x10)); // jr delay slot: addiu $sp,$sp,0x10
    g.ret();
}

// void objectRemoveFromGrid(GameObject *go): unlinks the object's grid node from
// its doubly-linked list and pushes it onto the removed list headed by the global
// word at gp - 0x1160. Node n = *(*(go+8)+8); n->next->prev = n->prev runs
// unconditionally, n->prev->next = n->next only when n->prev is non-null. Then
// the old head becomes n->prev, the global becomes n and n->next points back at
// the global; the old head's +4 slot is set to n when it exists (bnel delay slot).
void objectRemoveFromGrid(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(20);
    const uint32_t wrap = g.ld32(g.arg(0) + 8); // lw $v0,0x8($a0)
    const uint32_t n = g.ld32(wrap + 8);        // lw $a0,0x8($v0)
    const uint32_t next = g.ld32(n + 4);        // lw $v1,0x4($a0)
    const uint32_t prev = g.ld32(n);            // lw $v0,0x0($a0)
    g.st32(next, prev);                         // sw $v0,0x0($v1), unconditional
    if (prev != 0)                             // beqz $v1: null prev skips the fixup
        g.st32(prev + 4, next);                // lw $v0,0x4($a0); sw $v0,0x4($v1)
    const uint32_t head = 0x486890;            // addiu $v0,$gp,-0x1160
    const uint32_t oldHead = g.ld32(head);     // lw $v1,0x0($v0)
    g.st32(n + 4, head);                       // sw $v0,0x4($a0)
    g.st32(n, oldHead);                        // sw $v1,0x0($a0)
    g.st32(head, n);                           // sw $a0,0x0($v0)
    const uint32_t oldFirst = g.ld32(n);       // lw $v0,0x0($a0) (== oldHead)
    if (oldFirst != 0)                         // bnel $v0,$zero
        g.st32(oldFirst + 4, n);               // delay slot: sw $a0,0x4($v0)
    g.ret();
}

// void runGold(): collects the 8 pending gold pickups at 0x7D05A8 (36-byte slots: type byte @0,
// amount word @-4, id word @-8) into per-type piles at 0x7D0900 + type*4, then for the 3 player
// slots based at 0x4086E0 (stride 0x5DB0) takes (pile+7)>>3 from each pile into the player's +8 word.
void runGold(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    constexpr uint32_t kPickups = 0x7d05a8;     // lui 0x7D + addiu 0x588 + addiu 0x20: pickup cursor
    constexpr uint32_t kPiles = 0x7d0900;       // lui 0x7D + addiu 0x900: gold piles, one word per type
    constexpr uint32_t kPlayerBase = 0x4086e0;  // 0x408600 + 0xE0: player gold word, stride 0x5DB0
    constexpr uint32_t kTick = 0x4844a4;        // lw at gp - 0x354C: current tick used for ids
    Guest g{rdram, ctx, runtime};
    g.charge(49);
    SET_GPR_S32(ctx, 4, static_cast<int32_t>(kPickups));       // addiu $a0: pickup cursor
    SET_GPR_S32(ctx, 7, static_cast<int32_t>(g.ld32(kTick)));  // lw $a3,-0x354C($gp)
    SET_GPR_S32(ctx, 8, static_cast<int32_t>(kPiles));         // addiu $t0: pile array
    SET_GPR_S32(ctx, 6, 7);                                    // addiu $a2,$zero,7: pickup countdown
    for (;;) // Pickup loop at label_1c4a70.
    {
        const uint32_t a0 = GPR_U32(ctx, 4);
        SET_GPR_S32(ctx, 5, static_cast<int32_t>(g.ld32(a0 - 4))); // lw $a1,-4($a0): amount
        SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) - 1);                  // beqz delay: addiu $a2 (always)
        if (GPR_U32(ctx, 5) != 0)                                  // beqz not taken: amount present
        {
            uint32_t v1 = g.ld32(a0 - 8);                          // lw $v1,-8($a0): id
            v1 = GPR_U32(ctx, 7) - v1;                             // subu $v1,$a3,$v1: tick - id
            const uint32_t x3 = (v1 << 1) + v1;                    // sll $v0,$v1,1; addu $v0,$v0,$v1
            if (static_cast<int32_t>(x3) >= 128)                   // slti $v0,$v0,0x80; bnez skips when < 128
            {
                const int32_t type = g.lds8(a0);                   // lb $v1,0($a0)
                g.st32(a0 - 4, 0);                                 // sw $zero,-4($a0): consume the pickup
                const uint32_t pile = GPR_U32(ctx, 8) + (static_cast<uint32_t>(type) << 2); // sll 2; addu $t0
                g.st32(pile, g.ld32(pile) + GPR_U32(ctx, 5));      // lw/addu/sw: pile[type] += amount
            }
        }
        SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 0x24);              // label_1c4ab4 bgez delay: addiu $a0 (always)
        if (GPR_S32(ctx, 6) < 0)
            break;                                                 // bgez not taken -> player loop
        if (g.backedge(0x1c4a70u, 24))
            return;                                                // checkpoint may yield at the loop head
    }
    SET_GPR_S32(ctx, 6, static_cast<int32_t>(kPiles));            // addiu $a2: pile cursor
    SET_GPR_S32(ctx, 5, static_cast<int32_t>(kPlayerBase));       // addiu $a1: player slot cursor
    SET_GPR_S32(ctx, 7, 3);                                       // addiu $a3,$zero,3: player countdown
    for (;;) // Player loop at label_1c4ad8.
    {
        const uint32_t a2 = GPR_U32(ctx, 6);
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(g.ld32(a2)));    // lw $a0,0($a2): pile amount
        SET_GPR_S32(ctx, 3, GPR_U32(ctx, 4) + 7);                 // blez delay: addiu $v1,$a0,7 (always)
        if (GPR_S32(ctx, 4) > 0)                                  // blez not taken: something to take
        {
            const uint32_t v0 = g.ld32(GPR_U32(ctx, 5) + 8);      // lw $v0,8($a1)
            const int32_t take = GPR_S32(ctx, 3) >> 3;            // sra $v1,$v1,3
            SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) - take);          // subu $a0,$a0,$v1
            g.st32(GPR_U32(ctx, 5) + 8, v0 + static_cast<uint32_t>(take)); // addu/sw: player gold += take
            g.st32(a2, GPR_U32(ctx, 4));                          // sw $a0,0($a2): pile -= take
        }
        SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) - 1);                 // label_1c4afc: addiu $a3,$a3,-1
        SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) + 0x5db0);            // addiu $a1,$a1,0x5DB0
        SET_GPR_S32(ctx, 6, GPR_U32(ctx, 6) + 4);                 // bgez delay: addiu $a2 (always)
        if (GPR_S32(ctx, 7) < 0)
            break;                                                // bgez not taken -> return
        if (g.backedge(0x1c4ad8u, 18))
            return;                                               // checkpoint may yield at the loop head
    }
    g.ret();                                                      // jr $ra (no delay slot)
}

// void hudFinishGold(): drains the gold state at end of level. Eight pickup slots at
// kPickups (36-byte stride; amount word @-4, type byte @0): each amount goes into the
// +8 gold word of the player named by the type byte (kPlayerTable + type*0x5DB0 + 0xE0)
// and the slot is cleared. Then the four piles at kPiles are given wholesale to the
// four player slots based at kPlayerBase (stride 0x5DB0) and cleared. Finally the word
// pairs at 0x7D08E0/0x7D08F0 (four each) are zeroed.
void hudFinishGold(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    constexpr uint32_t kPickups = 0x7d05a8;     // lui 0x7D + addiu 0x588 + 0x20: pickup cursor
    constexpr uint32_t kPiles = 0x7d0900;       // lui 0x7D + addiu 0x900: gold piles
    constexpr uint32_t kPlayerTable = 0x408600; // addiu $t0,-0x7A00(0x41): player table base
    constexpr uint32_t kPlayerBase = 0x4086e0;  // 0x408600 + 0xE0: player gold word, stride 0x5DB0
    Guest g{rdram, ctx, runtime};
    g.charge(54);

    uint32_t rec = kPickups;                    // $a1: pickup cursor
    int32_t cnt = 7;                            // $a2: pickup countdown
    for (;;)                                    // loop head 0x1c4518
    {
        const uint32_t amount = g.ld32(rec - 4); // lw $a0,-0x4($a1): pending amount
        --cnt;                                  // beqz delay: addiu $a2 (always runs)
        if (amount != 0)                        // beqz not taken: drain this slot
        {
            const int32_t type = g.lds8(rec);   // lb $v1,0($a1): player index byte
            g.st32(rec - 4, 0);                 // sw $zero,-0x4($a1): consume the pickup
            const int64_t prod = (int64_t)type * (int64_t)0x5db0; // mult $v1,$v1,$a3
            ctx->lo = (uint64_t)(int64_t)(int32_t)prod;
            ctx->hi = (uint64_t)(int64_t)(int32_t)(prod >> 32);
            const uint32_t player = static_cast<uint32_t>(static_cast<int32_t>(prod)) + 0xe0u + kPlayerTable;
            g.st32(player + 8, g.ld32(player + 8) + amount); // lw/addu/sw: player gold += amount
        }
        rec += 0x24;                            // 0x1c4544 bgez delay: addiu $a1 (always runs)
        if (cnt < 0)
            break;                              // bgez not taken -> pile loop
        if (g.backedge(0x1c4518u, 19))
            return;                             // checkpoint may yield at the loop head
    }

    uint32_t pile = kPiles;                     // $v1: pile cursor
    uint32_t player = kPlayerBase;              // $a1: player slot cursor
    cnt = 3;                                    // $a2: player countdown
    for (;;)                                    // loop head 0x1c4568
    {
        const int32_t amount = static_cast<int32_t>(g.ld32(pile)); // lw $a0,0($v1)
        --cnt;                                  // blez delay: addiu $a2 (always runs)
        if (amount > 0)                         // blez not taken: something to give
        {
            g.st32(pile, 0);                    // sw $zero,0($v1): clear the pile
            g.st32(player + 8, g.ld32(player + 8) + static_cast<uint32_t>(amount)); // lw/addu/sw at +8
        }
        player += 0x5db0;                       // 0x1c4584: addiu $a1,$a1,0x5DB0
        pile += 4;                              // 0x1c4588 bgez delay: addiu $v1 (always runs)
        if (cnt < 0)
            break;                              // bgez not taken -> array-clear loop
        if (g.backedge(0x1c4568u, 15))
            return;                             // checkpoint may yield at the loop head
    }

    for (uint32_t i = 0;; ++i)                  // loop head 0x1c45a8
    {
        const uint32_t v0 = i << 2;             // sll $v0,$a1,2
        g.st32(0x7d08f0 + v0, 0);               // sw $zero,0($v0)
        g.st32(0x7d08e0 + v0, 0);               // 0x1c45c0 bnez delay: sw $zero,0($a0) (always)
        if (i + 1 >= 4)
            break;                              // slti/bnez not taken -> return
        if (g.backedge(0x1c45a8u, 13))
            return;                             // checkpoint may yield at the loop head
    }
    g.ret();                                    // 0x1c45c8 jr $ra (no delay slot)
}

// void StaticFire::updateSmokelets(): advances the smokelet ring: for each index from [this+0x7A]
// while it differs from [this+0x78], takes the 10-byte particle at array[this+0x4A4] + 10*i, adds
// the paired halfwords back into it, and keeps the head index wrapping around [this+0x76].
void updateSmokelets(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(52);
    SET_GPR_U64(ctx, 9, GPR_U64(ctx, 4));                           // daddu $t1,$a0,$zero: this
    const uint32_t self = GPR_U32(ctx, 9);
    SET_GPR_S32(ctx, 10, g.lds16(self + 0x7a));                     // lh $t2,0x7A($t1): head index
    SET_GPR_S32(ctx, 2, g.lds16(self + 0x78));                      // lh $v0,0x78($t1): end index
    if (GPR_U32(ctx, 10) == GPR_U32(ctx, 2))                        // beq (no delay slot): nothing to do
    {
        g.ret();                                                     // label_28f5e0: jr $ra
        return;
    }
    ctx->f[0] = g.ldf(self + 0x58);                                 // lwc1 $f0,0x58($t1)
    SET_GPR_S32(ctx, 12, static_cast<int32_t>(g.ld32(self + 0x4a4))); // lw $t4,0x4A4: particle array
    const int32_t w = FPU_CVT_W_S(ctx->f[0]);                       // cvt.w.s $f1,$f0
    SET_GPR_S32(ctx, 2, w);                                         // mfc1 $v0,$f1 (same bit pattern)
    SET_GPR_S32(ctx, 11, static_cast<int32_t>(GPR_U32(ctx, 2) << 16) >> 16); // sll/sra 16: threshold $t3
    SET_GPR_S32(ctx, 2, GPR_U32(ctx, 10) << 2);                     // sll $v0,$t2,2
    for (;;) // Loop at label_28f548.
    {
        const uint32_t vsum = GPR_U32(ctx, 2) + GPR_U32(ctx, 10);   // addu $v0,$v0,$t2
        SET_GPR_S32(ctx, 10, GPR_S32(ctx, 10) + 1);                  // addiu $t2,$t2,1
        const uint32_t p = GPR_U32(ctx, 12) + (vsum << 1);           // sll 1; addu $t4: 10-byte particle
        const uint32_t h4 = g.ld16(p + 4);                           // lhu $a3,4($v0)
        const uint32_t h0 = g.ld16(p);                               // lhu $a2,0($v0)
        const uint32_t a3 = h4 + 7;                                  // addiu $a3,$a3,7
        const uint32_t h2 = g.ld16(p + 2);                           // lhu $a0,2($v0)
        const int32_t v1 = static_cast<int32_t>(a3 << 16) >> 16;     // sll/sra 16: sign-extended $a3
        const uint32_t h6 = g.ld16(p + 6);                           // lhu $a1,6($v0)
        const uint32_t h8 = g.ld16(p + 8);                           // lhu $t0,8($v0)
        const uint32_t a2 = h0 + h6;                                 // addu $a2,$a2,$a1
        const bool wrap = v1 < GPR_S32(ctx, 11);                     // slt $v1,$v1,$t3
        const uint32_t a0 = h2 + h8;                                 // addu $a0,$a0,$t0
        g.st16(p, a2);                                               // sh $a2,0($v0)
        g.st16(p + 2, a0);                                           // sh $a0,2($v0)
        g.st16(p + 4, a3);                                           // bnez delay: sh $a3,4($v0) (always)
        if (!wrap)                                                   // bnez not taken: wrap the head index
        {
            const uint32_t head = g.ld16(self + 0x7a);               // lhu $v0,0x7A($t1)
            const int32_t lim = g.lds16(self + 0x76);                // lh $a0,0x76($t1)
            const uint32_t nxt = head + 1;                           // addiu $v0,$v0,1
            const int32_t ns = static_cast<int32_t>(nxt << 16) >> 16; // sll/sra 16
            if (ns != lim)                                           // bne taken: keep the incremented head
                g.st16(self + 0x7a, nxt);                           // delay: sh $v0,0x7A($t1)
            else
                g.st16(self + 0x7a, 0);                             // b delay: sh $zero,0x7A($t1)
        }
        // label_28f5c0/c4: $a1 is [this+0x76] on both paths (loaded at 0x28f5a0 or 0x28f5c0).
        const uint32_t wrapAt = g.ld16(self + 0x76);                 // lhu $a1,0x76($t1)
        const int32_t wrapS = static_cast<int32_t>(wrapAt << 16) >> 16; // sll/sra 16
        SET_GPR_S32(ctx, 3, g.lds16(self + 0x78));                   // lh $v1,0x78($t1)
        const uint32_t z = GPR_U32(ctx, 10) ^ static_cast<uint32_t>(wrapS); // xor $v0,$t2,$v0
        if (z == 0)
            SET_GPR_U64(ctx, 10, 0);                                // movz $t2,$zero,$v0: head hit wrap point
        const bool more = GPR_U32(ctx, 10) != GPR_U32(ctx, 3);       // bne $t2,$v1
        if (!more)
            break;                                                   // label_28f5e0: jr $ra
        SET_GPR_S32(ctx, 2, GPR_U32(ctx, 10) << 2);                  // bne taken delay: sll $v0,$t2,2
        if (g.backedge(0x28f548u, 45))
            return;                                                  // checkpoint may yield at the loop head
    }
    g.ret();                                                         // jr $ra (no delay slot)
}


// void objectFindInBox(Point3 *pt, Point3 *boxCenter, GameObject **out, int max): quantizes
// pt's y/z and the box center's x/z into objectGrid cell indices ((int)c + 15264/15456) >> 8 on
// a 120-cell axis (clamped >=0 / <=119 via movz/movn; an empty row range exits at once), walks
// the x rows of the word bucket grid at 0x4FC0C0 (cell = base + (15*$t8 + $t2)*4, $t8 = 15*$t4
// growing by 15 per row), and for each cell head follows the GameObject chain: node n = *$t0,
// object a0 = n+0xC; a null object or one whose flags (a0+0xC) & *(gp-0x3F30) is zero is skipped.
// Passing objects are point-in-box tested against the box center's floats (+0x10/+0x14 x,
// +0x14/+0x18 y, +0x18/+0x20 z with the shared half extent +0x1C) vs the pt copy on the stack;
// matches are copied into out until max-1 of them, then out is NULL-terminated and the
// terminator address returned. Both Point3s are copied to the frame via ldl/ldr/lw + sdl/sdr/sw
// and read back with lwc1. Mirrors the generated CFG instruction by instruction; resume pcs
// 0x13f018/0x13f038/0x13f050 skip the entry charge like the switch. Plain branches (beqz/bnez)
// run their delay slot on both paths; likely branches (bnel/beql/bc1tl) only when taken.
static inline void objColtS(R5900Context *ctx, float a, float b)
{
    ctx->fcr31 = FPU_C_OLT_S(a, b) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000); // c.lt.s
}

void objectFindInBox(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    switch (ctx->pc)
    {
    case 0x13f018u:
        goto label_13f018;
    case 0x13f038u:
        goto label_13f038;
    case 0x13f050u:
        goto label_13f050;
    default:
        break;
    }
    g.charge(137);
    SET_GPR_S32(ctx, 29, (int32_t)ADD32(GPR_U32(ctx, 29), -0x40));                 // addiu $sp,$sp,-0x40
    SET_GPR_U64(ctx, 12, 0);                                                       // daddu $t4,$zero: row min cell
    WRITE64(ADD32(GPR_U32(ctx, 29), 32), GPR_U64(ctx, 16));                        // sd $s0,0x20($sp)
    SET_GPR_U64(ctx, 16, GPR_U64(ctx, 6));                                         // daddu $s0,$a2: out base
    WRITE64(ADD32(GPR_U32(ctx, 29), 40), GPR_U64(ctx, 17));                        // sd $s1,0x28($sp)
    SET_GPR_U64(ctx, 17, GPR_U64(ctx, 7));                                         // daddu $s1,$a3: max
    WRITE64(ADD32(GPR_U32(ctx, 29), 48), GPR_U64(ctx, 18));                        // sd $s2,0x30($sp)
    SET_GPR_S32(ctx, 15, (int32_t)ADD32(GPR_U32(ctx, 29), 16));                    // addiu $t7,$sp,0x10: box copy
    SET_GPR_U64(ctx, 25, GPR_U64(ctx, 29));                                        // daddu $t9,$sp: pt copy
    SET_GPR_U64(ctx, 13, 0);                                                       // daddu $t5,$zero: found count
    { // copy the two Point3 args onto the frame (ldl/ldr pair + lw, then sdl/sdr + sw)
        auto copyP3 = [&](uint32_t src, uint32_t dst) {
            uint64_t v = 0;
            { // ldl $v0,0x7(src)
                uint32_t addr = ADD32(src, 7), aligned = addr & ~7u, off = addr & 7u;
                uint64_t mem = READ64(aligned);
                uint32_t shift = (7u - off) << 3;
                uint64_t keep = (shift == 0) ? 0ull : ((1ull << shift) - 1ull);
                v = (v & keep) | (mem << shift);
            }
            { // ldr $v0,0x0(src)
                uint32_t addr = ADD32(src, 0), aligned = addr & ~7u, off = addr & 7u;
                uint64_t mem = READ64(aligned);
                uint32_t shift = off << 3;
                uint64_t keep = (off == 0) ? 0ull : (0xFFFFFFFFFFFFFFFFull << ((8u - off) << 3));
                v = (v & keep) | (mem >> shift);
            }
            const uint32_t w = g.ld32(src + 8);                                    // lw $v1,0x8(src): z
            { // sdl $v0,0x7(dst)
                uint32_t addr = ADD32(dst, 7), aligned = addr & ~7u, off = addr & 7u;
                uint32_t shift = (7u - off) << 3;
                uint64_t mask = 0xFFFFFFFFFFFFFFFFull >> shift;
                WRITE64(aligned, (READ64(aligned) & ~mask) | ((v >> shift) & mask));
            }
            { // sdr $v0,0x0(dst)
                uint32_t addr = ADD32(dst, 0), aligned = addr & ~7u, off = addr & 7u;
                uint32_t shift = off << 3;
                uint64_t mask = 0xFFFFFFFFFFFFFFFFull << shift;
                WRITE64(aligned, (READ64(aligned) & ~mask) | ((v << shift) & mask));
            }
            g.st32(dst + 8, w);                                                    // sw $v1,0x8(dst)
        };
        copyP3(GPR_U32(ctx, 4), GPR_U32(ctx, 29));                                 // pt -> sp+0
        copyP3(GPR_U32(ctx, 5), GPR_U32(ctx, 15));                                 // box center -> sp+0x10
    }
    SET_GPR_S32(ctx, 8, 119);                                                      // addiu $t0,$zero,0x77: clamp
    { // six lwc1/cvt.w.s/mfc1 pairs quantize the box floats into cell indices
        const uint32_t sp = GPR_U32(ctx, 29);
        const float fy = g.ldf(sp + 4);                                            // lwc1 $f0,0x4($sp): pt y
        const float bz = g.ldf(sp + 0x14);                                         // lwc1 $f2,0x14($sp): box z
        SET_GPR_S32(ctx, 3, FPU_CVT_W_S(fy));                                      // cvt.w.s $f1,$f0; mfc1 $v1
        const float px = g.ldf(sp + 0);                                            // lwc1 $f1,0x0($sp): pt x
        SET_GPR_S32(ctx, 2, FPU_CVT_W_S(bz));                                      // cvt.w.s $f0,$f2; mfc1 $v0
        const float bx = g.ldf(sp + 0x10);                                         // lwc1 $f0,0x0($t7): box x
        SET_GPR_S32(ctx, 5, FPU_CVT_W_S(px));                                      // cvt.w.s $f2,$f1; mfc1 $a1
        SET_GPR_S32(ctx, 6, FPU_CVT_W_S(bx));                                      // cvt.w.s $f1,$f0; mfc1 $a2
    }
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), 15264));                  // addiu $v1,$v1,0x3BA0
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 15456));                  // addiu $v0,$v0,0x3C60
    SET_GPR_S32(ctx, 3, SRA32(GPR_S32(ctx, 3), 8));                               // sra $v1,$v1,8
    SET_GPR_S32(ctx, 7, SRA32(GPR_S32(ctx, 2), 8));                               // sra $a3,$v0,8
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 3) < 0) ? 1 : 0);                  // slti $v0,$v1,0
    SET_GPR_U64(ctx, 4, ((int64_t)GPR_S64(ctx, 7) < 120) ? 1 : 0);                // slti $a0,$a3,0x78
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 5), 15264));                  // addiu $a1,$a1,0x3BA0
    SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 6), 15456));                  // addiu $a2,$a2,0x3C60
    if (GPR_U64(ctx, 2) == 0) SET_GPR_U64(ctx, 12, GPR_U64(ctx, 3));              // movz $t4,$v1,$v0: clamp >=0
    SET_GPR_S32(ctx, 5, SRA32(GPR_S32(ctx, 5), 8));                               // sra $a1,$a1,8
    SET_GPR_S32(ctx, 6, SRA32(GPR_S32(ctx, 6), 8));                               // sra $a2,$a2,8
    if (GPR_U64(ctx, 4) == 0) SET_GPR_U64(ctx, 7, GPR_U64(ctx, 8));               // movz $a3,$t0,$a0: clamp <=119
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 5) < 0) ? 1 : 0);                  // slti $v0,$a1,0
    SET_GPR_U64(ctx, 3, ((int64_t)GPR_S64(ctx, 6) < 120) ? 1 : 0);                // slti $v1,$a2,0x78
    SET_GPR_U64(ctx, 4, ((int64_t)GPR_S64(ctx, 7) < (int64_t)GPR_S64(ctx, 12)) ? 1 : 0); // slt $a0,$a3,$t4
    if (GPR_U64(ctx, 2) != 0) SET_GPR_U64(ctx, 5, 0);                             // movn $a1,$zero,$v0: clamp >=0
    if (GPR_U64(ctx, 3) == 0) SET_GPR_U64(ctx, 6, GPR_U64(ctx, 8));               // bnez delay: movz $a2,$t0,$v1, always
    if (GPR_U64(ctx, 4) != 0)                                                      // bnez $a0: empty -> exit
        goto label_13f134;
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 12), 4));                              // sll $v0,$t4,4
    SET_GPR_S32(ctx, 3, (int32_t)((uint32_t)80 << 16));                           // lui $v1,0x50
    SET_GPR_S32(ctx, 24, (int32_t)SUB32(GPR_U32(ctx, 2), GPR_U32(ctx, 12)));      // subu $t8,$v0,$t4: 15*t4 row stride
    SET_GPR_S32(ctx, 18, (int32_t)ADD32(GPR_U32(ctx, 3), 4294951104));            // addiu $s2,$v1,-0x3F40: grid base
label_13f018:                                                                     // x-row head
    SET_GPR_U64(ctx, 10, GPR_U64(ctx, 5));                                        // daddu $t2,$a1: cell min
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 6) < (int64_t)GPR_S64(ctx, 10)) ? 1 : 0); // slt $v0,$a2,$t2
    if (GPR_U64(ctx, 2) != 0)                                                     // bnel: empty row -> row end
    {
        SET_GPR_S32(ctx, 12, (int32_t)ADD32(GPR_U32(ctx, 12), 1));               // delay: addiu $t4,$t4,1
        goto label_13f128;
    }
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 24), 3));                              // sll $v0,$t8,3
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 10)));       // addu $v0,$v0,$t2
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                               // sll $v0,$v0,2
    SET_GPR_S32(ctx, 11, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 18)));      // addu $t3,$v0,$s2: cell slot
label_13f038:                                                                     // bucket head
    SET_GPR_S32(ctx, 8, (int32_t)READ32(GPR_U32(ctx, 11)));                       // lw $t0,0($t3): node
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 13), 2));                              // beqz delay: sll $v0,$t5,2, always
    if (GPR_U64(ctx, 8) == 0)                                                     // empty bucket -> row end
        goto label_13f114;
    SET_GPR_S32(ctx, 14, (int32_t)ADD32(GPR_U32(ctx, 17), -1));                   // addiu $t6,$s1,-1: count limit
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 16)));       // addu $t1,$v0,$s0: out cursor
    SET_GPR_S32(ctx, 4, (int32_t)READ32(GPR_U32(ctx, 8) + 12));                   // lw $a0,0xC($t0): first object
label_13f050:                                                                     // object head
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 28), 4294951120)));             // beqz delay: lw $v0,-0x3F30($gp), always
    if (GPR_U64(ctx, 4) == 0)                                                     // beqz $a0: null object -> skip
        goto label_13f108;
    SET_GPR_S32(ctx, 3, (int32_t)READ32(GPR_U32(ctx, 4) + 12));                   // lw $v1,0xC($a0): flags
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) & GPR_U64(ctx, 2));                       // and $v1,$v1,$v0: filter mask
    if (GPR_U64(ctx, 3) != 0)                                                     // bnel: filtered out -> next node
    {
        SET_GPR_S32(ctx, 8, (int32_t)READ32(GPR_U32(ctx, 8)));                    // delay: lw $t0,0($t0)
        goto label_13f10c;
    }
    ctx->f[2] = g.ldf(GPR_U32(ctx, 4) + 0x10);                                    // lwc1 $f2,0x10($a0): box cx
    ctx->f[3] = g.ldf(GPR_U32(ctx, 4) + 0x1C);                                    // lwc1 $f3,0x1C($a0): half extent
    ctx->f[1] = g.ldf(GPR_U32(ctx, 25));                                          // lwc1 $f1,0x0($t9): pt x
    ctx->f[0] = FPU_ADD_S(ctx->f[2], ctx->f[3]);                                  // add.s $f0,$f2,$f3
    objColtS(ctx, ctx->f[0], ctx->f[1]);                                          // c.lt.s $f0,$f1
    if (ctx->fcr31 & 0x800000)                                                    // x below pt -> next node
    {
        SET_GPR_S32(ctx, 8, (int32_t)READ32(GPR_U32(ctx, 8)));                    // delay: lw $t0,0($t0)
        goto label_13f10c;
    }
    ctx->f[1] = FPU_SUB_S(ctx->f[2], ctx->f[3]);                                  // sub.s $f1,$f2,$f3
    ctx->f[0] = g.ldf(GPR_U32(ctx, 15));                                          // lwc1 $f0,0x0($t7): box copy x
    objColtS(ctx, ctx->f[0], ctx->f[1]);                                          // c.lt.s $f0,$f1
    if (ctx->fcr31 & 0x800000)
    {
        SET_GPR_S32(ctx, 8, (int32_t)READ32(GPR_U32(ctx, 8)));                    // delay: lw $t0,0($t0)
        goto label_13f10c;
    }
    ctx->f[2] = g.ldf(GPR_U32(ctx, 4) + 0x14);                                    // lwc1 $f2,0x14($a0): box cy
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 25), 4));                                // lwc1 $f1,0x4($t9): pt y
    ctx->f[0] = FPU_ADD_S(ctx->f[2], ctx->f[3]);                                  // add.s $f0,$f2,$f3
    objColtS(ctx, ctx->f[0], ctx->f[1]);                                          // c.lt.s $f0,$f1
    if (ctx->fcr31 & 0x800000)
    {
        SET_GPR_S32(ctx, 8, (int32_t)READ32(GPR_U32(ctx, 8)));                    // delay: lw $t0,0($t0)
        goto label_13f10c;
    }
    ctx->f[1] = FPU_SUB_S(ctx->f[2], ctx->f[3]);                                  // sub.s $f1,$f2,$f3
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 15), 4));                                // lwc1 $f0,0x4($t7)
    objColtS(ctx, ctx->f[0], ctx->f[1]);                                          // c.lt.s $f0,$f1
    if (ctx->fcr31 & 0x800000)
    {
        SET_GPR_S32(ctx, 8, (int32_t)READ32(GPR_U32(ctx, 8)));                    // delay: lw $t0,0($t0)
        goto label_13f10c;
    }
    ctx->f[2] = g.ldf(GPR_U32(ctx, 4) + 0x18);                                    // lwc1 $f2,0x18($a0): box cz
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 15), 8));                                // lwc1 $f0,0x8($t7): box copy z
    objColtS(ctx, ctx->f[0], ctx->f[2]);                                          // c.lt.s $f0,$f2: pt below?
    if (ctx->fcr31 & 0x800000)
    {
        SET_GPR_S32(ctx, 8, (int32_t)READ32(GPR_U32(ctx, 8)));                    // delay: lw $t0,0($t0)
        goto label_13f10c;
    }
    ctx->f[0] = g.ldf(GPR_U32(ctx, 4) + 0x20);                                    // lwc1 $f0,0x20($a0): box z max
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 25), 8));                                // lwc1 $f1,0x8($t9): pt z
    ctx->f[0] = FPU_ADD_S(ctx->f[2], ctx->f[0]);                                  // add.s $f0,$f2,$f0
    objColtS(ctx, ctx->f[0], ctx->f[1]);                                          // c.lt.s $f0,$f1
    if (ctx->fcr31 & 0x800000)
    {
        SET_GPR_S32(ctx, 8, (int32_t)READ32(GPR_U32(ctx, 8)));                    // delay: lw $t0,0($t0)
        goto label_13f10c;
    }
    { // beqz $v0 tests the slt result; the delay slot sll $v0,$t5,2 then clobbers it on both paths
        SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 13) < (int64_t)GPR_S64(ctx, 14)) ? 1 : 0); // slt $v0,$t5,$t6
        const bool outFull = GPR_U64(ctx, 2) == 0;
        SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 13), 2));                              // beqz delay: sll $v0,$t5,2, always
        if (outFull)                                                                 // out full -> stop the whole search
            goto label_13f138;
    }
    WRITE32(GPR_U32(ctx, 9), GPR_U32(ctx, 4));                                    // sw $a0,0($t1): record object
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 9), 4));                      // addiu $t1,$t1,4
    SET_GPR_S32(ctx, 13, (int32_t)ADD32(GPR_U32(ctx, 13), 1));                    // addiu $t5,$t5,1: found++
label_13f108:                                                                     // advance node, no test reload
    SET_GPR_S32(ctx, 8, (int32_t)READ32(GPR_U32(ctx, 8)));                        // lw $t0,0($t0)
label_13f10c:                                                                    // node tail
    if (GPR_U64(ctx, 8) != 0)                                                     // bnel $t0,$zero likely -> walk again
    {
        SET_GPR_S32(ctx, 4, (int32_t)READ32(GPR_U32(ctx, 8) + 12));               // delay: lw $a0,0xC($t0)
        if (g.backedge(0x13f050, 108))
            return;                                                               // checkpoint may yield at the object head
        goto label_13f050;
    }
label_13f114:                                                                    // row tail
    SET_GPR_S32(ctx, 10, (int32_t)ADD32(GPR_U32(ctx, 10), 1));                    // addiu $t2,$t2,1
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 6) < (int64_t)GPR_S64(ctx, 10)) ? 1 : 0); // slt $v0,$a2,$t2
    SET_GPR_S32(ctx, 11, (int32_t)ADD32(GPR_U32(ctx, 11), 4));                    // beqz delay: addiu $t3,$t3,4, always
    if (GPR_U64(ctx, 2) == 0)                                                     // more cells -> next bucket
    {
        if (g.backedge(0x13f038, 3))
            return;                                                               // checkpoint may yield at the bucket head
        goto label_13f038;
    }
    SET_GPR_S32(ctx, 12, (int32_t)ADD32(GPR_U32(ctx, 12), 1));                    // addiu $t4,$t4,1: next row
label_13f128:                                                                    // x-row tail
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 7) < (int64_t)GPR_S64(ctx, 12)) ? 1 : 0); // slt $v0,$a3,$t4
    SET_GPR_S32(ctx, 24, (int32_t)ADD32(GPR_U32(ctx, 24), 15));                   // beqz delay: addiu $t8,$t8,0xF, always
    if (GPR_U64(ctx, 2) == 0)                                                     // more rows -> next row
    {
        if (g.backedge(0x13f018, 3))
            return;                                                               // checkpoint may yield at the row head
        goto label_13f018;
    }
label_13f134:                                                                    // exit: NULL-terminate out
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 13), 2));                              // sll $v0,$t5,2
label_13f138:
    SET_GPR_U64(ctx, 17, READ64(ADD32(GPR_U32(ctx, 29), 40)));                    // ld $s1,0x28($sp)
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 16)));       // addu $v0,$v0,$s0
    SET_GPR_U64(ctx, 16, READ64(ADD32(GPR_U32(ctx, 29), 32)));                    // ld $s0,0x20($sp)
    SET_GPR_U64(ctx, 18, READ64(ADD32(GPR_U32(ctx, 29), 48)));                    // ld $s2,0x30($sp)
    WRITE32(ADD32(GPR_U32(ctx, 2), 0), 0);                                        // sw $zero,0($v0)
    SET_GPR_S32(ctx, 29, (int32_t)ADD32(GPR_U32(ctx, 29), 64));                   // jr delay: addiu $sp,$sp,0x40
    g.ret();                                                                      // jr $ra
}


} // namespace

HALOGEN_GAME_FUNC(0x312e48, objectMsgHurt, Int);
HALOGEN_GAME_FUNC(0x1f18f8, msgLoadCritter, Void);
HALOGEN_GAME_FUNC(0x154d98, goldMsgLoad, Int);
HALOGEN_GAME_FUNC(0x30eca0, getModelCritter, Int);
HALOGEN_GAME_FUNC(0x30fba0, getModelNpc, Int);
HALOGEN_GAME_FUNC(0x143d30, objectSetFilterFunction, Void);
HALOGEN_GAME_FUNC(0x143d10, objectSaveGetFromStringPool, Int);
HALOGEN_GAME_FUNC(0x231020, torchMsgLoad, Int);
HALOGEN_GAME_FUNC(0x225150, addParticleRunPoint3, Void);
HALOGEN_GAME_FUNC(0x143558, objectRemoveFromGrid, Void);
HALOGEN_GAME_FUNC(0x13ef30, objectFindInBox, Int);
HALOGEN_GAME_FUNC(0x1c4a50, runGold, Void);
HALOGEN_GAME_FUNC(0x1c44f8, hudFinishGold, Void);
HALOGEN_GAME_FUNC(0x28f518, updateSmokelets, Void);
