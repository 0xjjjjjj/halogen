// Megatile (MTC) helpers: exit tables and curve weights for megatile instancing.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;
using halogen::grind::generatedFunction;

constexpr uint32_t kMtcState = 0x485c54; // void *MTC state pointer (gp - 0x1D9C)

// float mtcGetweight(int, float, const char *, const char *): tail thunk into the
// real mtcGetweight2 at 0x267028 (sd/ld $ra prologue is dead scratch, omitted;
// the addiu $sp delay slot only undoes the prologue's -0x10).
void mtcGetweight(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    generatedFunction(0x267028)(rdram, ctx, runtime);
}

// int MegatileInst::getExitCount() const: the word at +4 is the exit-table
// pointer; its byte at +0x58 is the count (lbu in the jr $ra delay slot).
void megatileGetExitCount(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(3);
    const uint32_t exits = g.ld32(g.arg(0) + 4); // lw $v1,0x4($a0)
    g.ret(g.ld8(exits + 0x58));                 // delay slot: lbu $v0,0x58($v1)
}

// float mtcGetCurvi(int, float, const char *): returns the float at +0x40 of the
// global MTC state word (lwc1 in the jr $ra delay slot); args unused.
void mtcGetCurvi(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(3);
    const uint32_t state = g.ld32(kMtcState); // lw $v0,-0x1D9C($gp)
    g.retf(g.ldf(state + 0x40));              // delay slot: lwc1 $f0,0x40($v0)
}

// float mtcGetBranchi(int, float, const char *): same shape as mtcGetCurvi but
// reads the float at +0x3C of the MTC state word.
void mtcGetBranchi(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(3);
    const uint32_t state = g.ld32(kMtcState); // lw $v0,-0x1D9C($gp)
    g.retf(g.ldf(state + 0x3c));              // delay slot: lwc1 $f0,0x3C($v0)
}

// int MegatileInst::getExitZpos(int i) const: exit entries are 5 bytes apart
// (sll 2 + addu); the z byte sits 0x60 past the entry base in the table at +4
// (lb sign-extended in the jr $ra delay slot).
void megatileGetExitZpos(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(6);
    const uint32_t table = g.ld32(g.arg(0) + 4);        // lw $v0,0x4($a0)
    const uint32_t i = g.arg(1);
    const uint32_t entry = table + i * 5 + 0x60;       // sll 2; addu; addu $v1,$v1,$v0
    g.ret(static_cast<uint32_t>(g.lds8(entry)));       // delay slot: lb $v0,0x60($v1)
}

// int MegatileInst::getWidth() const: bit 0 of the byte at +8 selects which byte
// of the exit table (the word at +4) holds the width; the lbu runs in a jr $ra
// delay slot on both paths.
void megatileGetWidth(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(10);
    const uint32_t exits = g.ld32(g.arg(0) + 4);       // lw $v1,0x4($a0) (beqz delay slot)
    if ((g.ld8(g.arg(0) + 8) & 1) == 0)               // beqz $v0 -> label_266cb0
    {
        g.ret(g.ld8(exits + 0x56));                   // delay slot: lbu $v0,0x56($v1)
        return;
    }
    g.ret(g.ld8(exits + 0x57));                       // jr $ra delay slot: lbu $v0,0x57($v1)
}

// int MegatileInst::getHeight() const: same shape as getWidth but the select bit
// picks the other byte (+0x57 when clear, +0x56 when set).
void megatileGetHeight(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(10);
    const uint32_t exits = g.ld32(g.arg(0) + 4);       // lw $v1,0x4($a0) (beqz delay slot)
    if ((g.ld8(g.arg(0) + 8) & 1) == 0)               // beqz $v0 -> label_266cd8
    {
        g.ret(g.ld8(exits + 0x57));                   // delay slot: lbu $v0,0x57($v1)
        return;
    }
    g.ret(g.ld8(exits + 0x56));                       // jr $ra delay slot: lbu $v0,0x56($v1)
}

// int MegatileInst::getExitDir(int i) const: the exit entry (5 bytes apart) byte
// at +0x61 plus the inst flag byte at +8, masked to 2 bits (andi in the jr $ra
// delay slot).
void megatileGetExitDir(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(9);
    const uint32_t table = g.ld32(g.arg(0) + 4);        // lw $v0,0x4($a0)
    const uint32_t entry = table + g.arg(1) * 5 + 0x61; // sll 2; addu; addu $v1,$v1,$v0
    const uint32_t flags = g.ld8(g.arg(0) + 8);         // lbu $a1,0x8($a0)
    g.ret((g.ld8(entry) + flags) & 3);                  // addu $v0,$v0,$a1; andi $v0,$v0,3
}

// void MegatileInst::itemInit(void *delta): adds the raw delta word to the
// three int fields at +0, +8 and +0xC8; all three fields are read before any
// store, and the +0xC8 sw is in the jr $ra delay slot.
void megatileItemInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(10);
    const uint32_t self = g.arg(0);
    const uint32_t delta = g.arg(1);                    // addu uses the raw word
    const uint32_t f0 = g.ld32(self);                  // lw $v0,0x0($a0)
    const uint32_t f8 = g.ld32(self + 0x8);            // lw $v1,0x8($a0)
    const uint32_t fc8 = g.ld32(self + 0xc8);          // lw $a2,0xC8($a0)
    g.st32(self, f0 + delta);                          // sw $v0,0x0($a0)
    g.st32(self + 0x8, f8 + delta);                    // sw $v1,0x8($a0)
    g.st32(self + 0xc8, fc8 + delta);                  // jr delay slot: sw $a2,0xC8($a0)
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x267678, mtcGetweight, Float);
HALOGEN_GAME_FUNC(0x266da0, megatileGetExitCount, Int);
HALOGEN_GAME_FUNC(0x267690, mtcGetCurvi, Float);
HALOGEN_GAME_FUNC(0x2676a0, mtcGetBranchi, Float);
HALOGEN_GAME_FUNC(0x266db0, megatileGetExitZpos, Int);
HALOGEN_GAME_FUNC(0x266c90, megatileGetWidth, Int);
HALOGEN_GAME_FUNC(0x266cb8, megatileGetHeight, Int);
HALOGEN_GAME_FUNC(0x266dc8, megatileGetExitDir, Int);
HALOGEN_GAME_FUNC(0x266100, megatileItemInit, Void);
