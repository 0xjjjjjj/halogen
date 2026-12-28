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
HALOGEN_GAME_FUNC(0x1c4a50, runGold, Void);
HALOGEN_GAME_FUNC(0x1c44f8, hudFinishGold, Void);
HALOGEN_GAME_FUNC(0x28f518, updateSmokelets, Void);
