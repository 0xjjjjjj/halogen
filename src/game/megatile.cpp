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

// void MGGlobals::deactivate(MGInst *inst): clears the instance's active flag byte
// when set and decrements the active count at this + 0xE34DC. The flag address is
// this + (low 32 bits of ((inst - this - 0x181C) >> 2) * 0x241B1209) + 0xE34BC;
// the mult low word acts as a multiplier here, not a division quotient.
void mgGlobalsDeactivate(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(23);
    const uint32_t self = g.arg(0);
    const uint32_t off = ADD32(SUB32(g.arg(1), self), 4294961124); // subu $a1,$a1,$a0; addiu -0x181C
    const int32_t idx = SRA32(static_cast<int32_t>(off), 2);       // sra $a1,$a1,2
    const uint32_t flagAddr = ADD32(ADD32(static_cast<uint32_t>(idx) * 0x241B1209u, self), 0xE34BCu);
    if (g.ld8(flagAddr) != 0) // lb $v0,0($a1); beqz skips the clear when already inactive
    {
        g.st8(flagAddr, 0);                   // sb $zero,0($a1)
        const uint32_t cnt = ADD32(self, 0xE34DCu); // lui 0xE + addu $a0
        g.st32(cnt, g.ld32(cnt) - 1);        // lw; addiu -1; sw $v0,0x34DC($at)
    }
    g.ret();
}

// void MGGlobals::activate(MGInst *inst): mirror of deactivate. The bnez delay
// slot sets $v1 = 1 on both paths; an already-active flag returns unchanged,
// otherwise the flag byte is set to 1 and the count at this + 0xE34DC is bumped.
void mgGlobalsActivate(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(23);
    const uint32_t self = g.arg(0);
    const uint32_t off = ADD32(SUB32(g.arg(1), self), 4294961124); // subu; addiu -0x181C
    const int32_t idx = SRA32(static_cast<int32_t>(off), 2);       // sra 2
    const uint32_t flagAddr = ADD32(ADD32(static_cast<uint32_t>(idx) * 0x241B1209u, self), 0xE34BCu);
    if (g.ld8(flagAddr) == 0) // lb $v0; bnez taken when already active -> jr $ra
    {
        g.st8(flagAddr, 1);                   // sb $v1,0($a1) ($v1 = 1 from the bnez delay slot)
        const uint32_t cnt = ADD32(self, 0xE34DCu);
        g.st32(cnt, g.ld32(cnt) + 1);        // lw; addiu 1; sw $v0,0x34DC($at)
    }
    g.ret();
}

// int MegatileInst::getExitXpos(int i) / getExitYpos(int i): exit position from
// the inst's exit table (word at +4). Shared head: entry base is table + 5*i +
// 0x50; the flag byte at +0x12, the type byte at +0x11 and the direction byte
// at +0x61 pick one of four formulas keyed by the inst flag byte at +8. The two
// axes differ in charge, gate values and table offsets only. Every tail reads
// through five+table: the tail block's beq delay slot (addu $v1,$t0,$a3) sets
// $v1 = 5*i on all paths into it, including the fall-throughs.
struct ExitPosState
{
    uint32_t base; // exit table (word at +4)
    uint32_t five; // 5*i entry stride offset
    uint32_t dir;  // inst flag byte at +8 (reloaded in the tail, never stored)
    uint32_t a2;   // $a2 when the tail block is entered
};

ExitPosState megatileExitPosHead(Guest &g, uint32_t gateDir, uint32_t midDir)
{
    const uint32_t self = g.arg(0);
    const uint32_t idx = g.arg(1);                          // daddu $a3,$a1,$zero
    const uint32_t base = g.ld32(self + 4);                // lw $a1,0x4($a0)
    const uint32_t five = ADD32(SLL32(idx, 2), idx);       // sll $t0,2; addu $v0,$t0,$a3
    const uint32_t entry = ADD32(base, ADD32(five, 0x50)); // addiu $a2,0x50; addu $v1,$a1,$a2
    const uint32_t flag = g.ld8(entry + 0x12);             // lbu $v0,0x12($v1)
    const uint32_t dir = g.ld8(self + 8);                  // lbu 0x8($a0)

    if (flag == 0) // beqz -> $a2=0
        return {base, five, dir, 0};

    // $v0 = entry here even when the branch was not taken: the beqz delay slot
    // (daddu $v0,$v1,$zero) runs unconditionally.
    const uint32_t type = g.ld8(entry + 0x11);             // lbu $v0,0x11($v0)
    if ((type == 2 || type == 0) && dir == gateDir)        // T==2: beql; T==0: bnez fall-through
        return {base, five, dir, 1};                       // -> the b block: $a2=1

    // Mid block: every path into it has $v0 = five, so the direction byte is
    // read at five+table+0x61.
    const uint32_t exitDir = g.ld8(ADD32(five, base) + 0x61); // addu $v0,$v0,$a1; lbu $a2,0x61($v0)
    if (exitDir == 1 || exitDir == 3) // beq $a2,1 / bne $a2,3 fall-through -> the $v1=dir block
        return {base, five, dir, dir == midDir ? 1u : 0u}; // bnel: $a2=0 when dir!=midDir; else b delay $a2=1
    return {base, five, dir, 0};      // bne taken: delay $a2=0
}

// int MegatileInst::getExitXpos(int i) const: dir 0/3 read a signed byte off
// five+table; dir 1/2 subtract the signed byte at five+table from an unsigned
// table byte, then $a2 and 1.
void megatileGetExitXpos(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(71);
    const ExitPosState s = megatileExitPosHead(g, 1, 2);
    const uint32_t ft = ADD32(s.five, s.base); // $v1=five (beq delay) then addu $v1,$v1,$a1
    switch (s.dir)
    {
    case 0: // lb 0x5E($v1); jr delay: subu $v0,$v0,$a2
        g.ret(SUB32(static_cast<uint32_t>(g.lds8(ft + 0x5e)), s.a2));
        return;
    case 1: // lbu 0x57($a1); lb 0x5F(five+table); v0-a0-a2-1
        g.ret(SUB32(SUB32(SUB32(g.ld8(s.base + 0x57),
                                static_cast<uint32_t>(g.lds8(ft + 0x5f))),
                          s.a2),
                     1));
        return;
    case 2: // lbu 0x56($a1); lb 0x5E(five+table); v0-a0-a2-1
        g.ret(SUB32(SUB32(SUB32(g.ld8(s.base + 0x56),
                                static_cast<uint32_t>(g.lds8(ft + 0x5e))),
                          s.a2),
                     1));
        return;
    case 3: // $v1=five+base; lb 0x5F($v1); jr delay: subu $a2
        g.ret(SUB32(static_cast<uint32_t>(g.lds8(ft + 0x5f)), s.a2));
        return;
    default: // jr $ra with $v0=0 in the delay slot
        g.ret(0);
        return;
    }
}

// int MegatileInst::getExitYpos(int i) const: same head as getExitXpos with the
// gate values swapped; dir 0/1 read signed bytes, dir 2/3 use the unsigned-byte
// minus-one form against $a2.
void megatileGetExitYpos(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(70);
    const ExitPosState s = megatileExitPosHead(g, 2, 3);
    const uint32_t ft = ADD32(s.five, s.base); // $v1=five on every tail path
    switch (s.dir)
    {
    case 0: // lb 0x5F($v1); jr delay: subu $v0,$v0,$a2
        g.ret(SUB32(static_cast<uint32_t>(g.lds8(ft + 0x5f)), s.a2));
        return;
    case 1: // lb 0x5E(five+table); jr delay: subu $a2
        g.ret(SUB32(static_cast<uint32_t>(g.lds8(ft + 0x5e)), s.a2));
        return;
    case 2: // lbu 0x57($a1); lb 0x5F(five+table); v0-a0-a2-1
        g.ret(SUB32(SUB32(SUB32(g.ld8(s.base + 0x57),
                                static_cast<uint32_t>(g.lds8(ft + 0x5f))),
                          s.a2),
                     1));
        return;
    case 3: // lbu 0x56($a1); lb 0x5E(five+table); v0-a0-a2-1
        g.ret(SUB32(SUB32(SUB32(g.ld8(s.base + 0x56),
                                static_cast<uint32_t>(g.lds8(ft + 0x5e))),
                          s.a2),
                     1));
        return;
    default: // jr $ra with $v0=0 in the delay slot
        g.ret(0);
        return;
    }
}

// int MegatileInst::getSolidity(int x, int y) const (0x266ce0): switch on the type byte at +8;
// each case loads a tile pointer from +4 and indexes its sub-arrays with x/y.
// beql/beqzl delay slots run only when taken (PS2Recomp LIKELY semantics).
void megatileGetSolidity(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(48);
    const uint32_t self = g.arg(0), x = g.arg(1), y = g.arg(2);
    const uint32_t t = g.ld8(self + 8); // lbu $v1,8($a0)
    if (t == 1) // beql -> 0x266d80; delay lw $v1,4($a0) runs
    {
        const uint32_t p = g.ld32(self + 4);
        // 0x266d80: v0 = byte(p+0x57) - x - 1 + y*4; 0x266d94: return byte(p + v0 + 0xc)
        const uint32_t v0 = ADD32(SUB32(SUB32(g.ld8(p + 0x57), x), 1), SLL32(y, 2));
        g.ret(g.ld8(ADD32(ADD32(p, v0), 0xc)));
        return;
    }
    if (t < 2) // only t == 0: beqzl -> 0x266d30; delay lw $v1,4($a0) runs
    {
        const uint32_t p = g.ld32(self + 4);
        // 0x266d30: v0 = x*4; b delay: v0 = y + v0; return byte(p + v0 + 0xc)
        g.ret(g.ld8(ADD32(ADD32(p, ADD32(y, SLL32(x, 2))), 0xc)));
        return;
    }
    // t >= 2: beqzl -> 0x266d10 with delay addiu $v0,2; switch on t vs 2/3 there
    if (t == 2) // beql -> 0x266d58; delay lw $a0,4($a0) runs (p replaces self)
    {
        const uint32_t p = g.ld32(self + 4);
        const uint32_t v0 = SLL32(SUB32(g.ld8(p + 0x56), x), 2); // d58: v0 = (byte-x)*4
        const uint32_t v1 = ADD32(ADD32(SUB32(g.ld8(p + 0x57), y), v0), p);
        g.ret(g.ld8(v1 + 7)); // jr delay lbu $v0,7($v1)
        return;
    }
    if (t == 3) // beql -> 0x266d40; delay lw $v1,4($a0) runs
    {
        const uint32_t p = g.ld32(self + 4);
        const uint32_t v0 = ADD32(SUB32(SLL32(SUB32(g.ld8(p + 0x56), y), 2), 4), x); // d40-d50
        g.ret(g.ld8(ADD32(ADD32(p, v0), 0xc))); // 0x266d94: v1 += v0; lbu $v0,0xc($v1)
        return;
    }
    g.ret(0); // jr $ra at 0x266d24 with $v0=0 delay (unreachable for a byte t)
    return;
}

float fbits(uint32_t b)
{
    float f;
    std::memcpy(&f, &b, 4);
    return f;
}

// void MGInst::Exits::addPossible(MegatileInst *inst, int p2, int p3, int p4, int p5, int p6,
// float f) (0x266340): appends an exit entry and bumps the count at +0xe00. Clamps f to 1.0
// when f <= 0. With count >= 128 it first re-keys eRandState (gp-0x3b98) through a multiply
// chain and blends the float accumulator at +0xe0c. EABI passes p5/p6 in $t1/$t2 (arg 5/6).
void mgExitsAddPossible(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(84);
    constexpr uint32_t kRand = 0x483e58;   // eRandState (gp - 0x3b98)
    constexpr uint32_t kMul = 0x19660d;   // mult constant (lui $v1,0x19; ori 0x660d)
    constexpr uint32_t kAdd = 0x3c6ef35f; // added to the hash before >>16 (lui/ori)
    const uint32_t self = g.arg(0);       // $t3: Exits object
    const uint32_t inst = g.arg(1);       // $t9: MegatileInst* (saved before $a1 is reused)
    const uint32_t p2 = g.arg(2), p3 = g.arg(3), p4 = g.arg(4);
    const uint32_t p5 = g.arg(5), p6 = g.arg(6); // $t1/$t2: the 5th and 6th int args
    float f = g.farg(0);                  // $f12
    const uint32_t t4 = self + 4;        // bc1f delay slot always runs
    if (FPU_C_OLE_S(f, 0.0f))
        f = 1.0f;                        // c.ole.s $f12,$f0(0): clamp when <= 0
    const uint32_t count = g.ld32(self + 0xe00);
    g.st32(self + 0xe00, count + 1);    // bnez delay slot always runs
    const float m16 = fbits(0x37800000); // $f3 = 2^-16 (lui 0x3780)
    uint32_t idx;                       // append-block index X (a0 = X*8, v1 = X at 0x266434)
    if ((int32_t)count < 128)          // slti $v0,$v1,0x80; bnez -> 0x266434
    {
        idx = count;
    }
    else
    {
        // middle section (0x266388): hash eRandState, re-key it, blend +0xe0c
        const uint32_t w = g.ld32(kRand);
        const int64_t m1 = (int64_t)(int32_t)w * (int64_t)(int32_t)kMul; // mult $v0,$v1
        ctx->lo = (uint64_t)(int64_t)(int32_t)m1;
        ctx->hi = (uint64_t)(int64_t)(int32_t)(m1 >> 32);
        const uint32_t h1 = (uint32_t)(int32_t)m1;          // mflo-style low
        float f1 = FPU_CVT_S_W(count + 1);                  // mtc1 $a1(=count+1) + cvt.s.w
        const uint32_t k1 = ADD32(kAdd, h1);                // $a0 = 0x3c6ef35f + h1
        const uint32_t h2 = k1 >> 16;                       // srl $v0,$a0,16
        const int64_t m2 = (int64_t)(int32_t)k1 * (int64_t)(int32_t)kMul; // mult $a0,$v1
        ctx->lo = (uint64_t)(int64_t)(int32_t)m2;
        ctx->hi = (uint64_t)(int64_t)(int32_t)(m2 >> 32);
        const uint32_t v1n = ADD32(kAdd, (uint32_t)(int32_t)m2); // $v1 at 0x2663cc
        float f0 = FPU_MUL_S(FPU_MUL_S(FPU_CVT_S_W(h2), m16), f1); // 0x2663d0-d4
        if ((int32_t)(uint32_t)FPU_CVT_W_S(f0) >= 128)     // slti; beqz -> 0x266488
        {
            g.st32(kRand, k1);                             // jr delay: sw $a0 (= k1)
            g.ret();                                       // jr $ra at 0x266488
            return;
        }
        const uint32_t sh = v1n >> 16;                     // beqz delay: srl $a1,$v1,16
        float f0b = FPU_MUL_S(FPU_CVT_S_W(sh), m16);       // 0x2663ec-f0, 0x266408
        const float e0c = g.ldf(self + 0xe0c);             // 0x2663fc lwc1 $f1
        g.st32(kRand, v1n);                                // 0x266404 sw $v1
        f0b = FPU_MUL_S(f0b, fbits(0x43000000));           // 0x26640c: $f2 = 128.0f
        const uint32_t u = (uint32_t)FPU_CVT_W_S(f0b);     // 0x266410-414 cvt.w.s + mfc1
        const uint32_t slot = ADD32(ADD32(SLL32(SUB32(SLL32(u, 3), u), 2), t4), 0x10);
        g.stf(self + 0xe0c, FPU_SUB_S(e0c, g.ldf(slot)));  // 0x266428-430
        idx = u;                                           // $a0 = u*8, $v1 = u at 0x266434
    }
    // append block (0x266434): X = idx; v0 = (X*8 - X)*4 = X*28
    const uint32_t v0 = SLL32(SUB32(SLL32(idx, 3), idx), 2);
    const uint32_t v1p = ADD32(v0, 16);
    const uint32_t ea0 = ADD32(self, v0);        // $4
    const uint32_t ev0 = ADD32(t4, v0);          // $2
    const uint32_t ea1 = ADD32(self + 8, v1p);   // $5
    const uint32_t et0 = ADD32(self, v1p);       // $8
    const uint32_t ev1 = ADD32(t4, v1p);         // $3
    const uint32_t ea2 = ADD32(self + 8, v0);    // $6
    g.stf(ev1, f);                               // 0x266454 swc1 $f12
    g.st32(ea0, p2);                             // 0x266460 sw $t6
    float acc = g.ldf(self + 0xe0c);             // 0x266464 lwc1 $f0
    g.st32(ev0, p3);                             // 0x266468 sw $t7
    acc = FPU_ADD_S(acc, f);                     // 0x26646c add.s $f0,$f0,$f12
    g.st32(ea1, inst);                           // 0x266470 sw $t9
    g.st32(ea2, p4);                             // 0x266474 sw $t8
    g.st32(ea0 + 0xc, p5);                       // 0x266478 sw $t1
    g.st32(et0, p6);                             // 0x26647c sw $t2
    g.stf(self + 0xe0c, acc);                   // 0x266484 jr delay swc1 $f0
    g.ret();                                     // jr $ra at 0x266480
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
HALOGEN_GAME_FUNC(0x266a20, mgGlobalsDeactivate, Void);
HALOGEN_GAME_FUNC(0x2669c0, mgGlobalsActivate, Void);
HALOGEN_GAME_FUNC(0x2650c0, megatileGetExitXpos, Int);
HALOGEN_GAME_FUNC(0x2651e0, megatileGetExitYpos, Int);
HALOGEN_GAME_FUNC(0x266ce0, megatileGetSolidity, Int);
HALOGEN_GAME_FUNC(0x266340, mgExitsAddPossible, Void);
