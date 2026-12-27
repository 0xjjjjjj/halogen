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
