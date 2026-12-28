// Model draw options (model module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

// 64-bit guest load as two 32-bit reads (little-endian), matching the recompiler's ld.
static uint64_t ld64(halogen::grind::Guest &g, uint32_t a)
{
    return static_cast<uint64_t>(g.ld32(a)) | (static_cast<uint64_t>(g.ld32(a + 4)) << 32);
}

constexpr uint32_t kModelOption = 0x48408c; // int modelOption bit flags
constexpr uint32_t kModelNoZWrite = 0x1;
constexpr uint32_t kModelDrawFade = 0x48407d;          // char modelDrawFade
constexpr uint32_t kModelShadowScale = 0x484080;       // float modelShadowScale
constexpr uint32_t kHalos = 0x484084;                  // Halo *halos
constexpr uint32_t kNmHalos = 0x484088;                // int nmHalos
constexpr uint32_t kGlobalShadowBrightness = 0x484090; // float
constexpr uint32_t kShadowBrightness = 0x484094;       // float
constexpr uint32_t kDefaultHalos = 0x34c018;           // Halo defaultHalos[]

// void modelSetNoZWrite()
void modelSetNoZWrite(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    g.st32(kModelOption, g.ld32(kModelOption) | kModelNoZWrite);
    g.ret();
}

// void modelResetOptionalParams(): per-draw options back to their defaults.
void modelResetOptionalParams(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st32(kHalos, kDefaultHalos);
    g.stf(kModelShadowScale, 1.0f);
    g.stf(kShadowBrightness, g.ldf(kGlobalShadowBrightness));
    g.st8(kModelDrawFade, 0);
    g.st32(kNmHalos, 0);
    g.st32(kModelOption, 0);
    g.ret();
}

// void modelSetShadowScale(float scale): stored verbatim (swc1 in the jr delay slot).
void modelSetShadowScale(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.stf(kModelShadowScale, g.farg(0));
    g.ret();
}

// void modelSetGlobalShadowBrightness(float b): b * 0.25 (mul.s with 0x3E800000)
// lands in both shadow-brightness floats; the global copy is the jr delay slot.
void modelSetGlobalShadowBrightness(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(6);
    const float scaled = FPU_MUL_S(g.farg(0), 0.25f);
    g.stf(kShadowBrightness, scaled);
    g.stf(kGlobalShadowBrightness, scaled);
    g.ret();
}

// int modelGetNmShadowPoints(modelHeader *m): pointer word 4 past the per-model
// shadow block selected by byte m[0x24] * 16; charge 5.
void modelGetNmShadowPoints(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    const uint32_t m = g.arg(0);
    const uint32_t block = m + (g.ld8(m + 0x24) << 4); // sll 4; addu into $a0
    g.ret(static_cast<uint32_t>(static_cast<int32_t>(g.ld32(block + 4)))); // delay slot lw 0x4
}

// void modelSetHalo(HaloDef *def, int nm): stores the halo pointer at kHalos and
// the count at kNmHalos (the count sw runs in the jr $ra delay slot).
void modelSetHalo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(3);
    g.st32(kHalos, g.arg(0));  // sw $a0,-0x396C($gp)
    g.st32(kNmHalos, g.arg(1)); // delay slot: sw $a1,-0x3968($gp)
    g.ret();
}

// void modelSetAttachmentFlip(): sets bit 0x80 of the model option flags word
// (kModelOption); the sw runs in the jr $ra delay slot.
void modelSetAttachmentFlip(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    const uint32_t opts = g.ld32(kModelOption); // lw $v0,-0x3964($gp)
    g.st32(kModelOption, opts | 0x80);          // ori $v0,$v0,0x80; delay slot: sw
    g.ret();
}


// void modelInitModel(void *model): resolves a model's pointer table at model+0x28. Count =
// signed byte[model+0x26] (stored back as 1 when <= 0), element size = signed byte
// [model+0x12] + 1; each of count*size table entries becomes entry + model. Nothing happens
// when the product is <= 0.
void modelInitModel(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc != 0x16c590u) // checkpoint resume at the table loop: state is already in ctx
    {
        g.charge(27);
        const uint32_t model = g.arg(0);
        SET_GPR_S32(ctx, 2, static_cast<int8_t>(g.ld8(model + 0x26))); // lb $v0,0x26($a0)
        SET_GPR_S32(ctx, 7, static_cast<int32_t>(model + 0x28));      // addiu $a3: table
        SET_GPR_S32(ctx, 5, static_cast<int8_t>(g.ld8(model + 0x12))); // lb $a1,0x12($a0): elem size
        if (GPR_S64(ctx, 2) > 0)                                       // bgtz $v0: count > 0
        {
            SET_GPR_S32(ctx, 3, g.ld8(model + 0x26)); // delay: lbu $v1,0x26($a0) (always)
        }
        else
        {
            SET_GPR_S32(ctx, 2, 1);   // addiu $v0,$zero,1
            SET_GPR_S32(ctx, 3, 1);   // addiu $v1,$zero,1
            g.st8(model + 0x26, 1);   // sb $v0,0x26($a0): default count 1
        }
        // 0x16c570: sign-extend the low byte of $v1, then $v0 = sext8(count) * (size + 1)
        SET_GPR_S32(ctx, 2, SRA32(static_cast<int32_t>(static_cast<uint32_t>(GPR_U32(ctx, 3)) << 24), 24));
        SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) + 1); // addiu $a1,$a1,1
        {
            const int64_t prod = static_cast<int64_t>(GPR_S32(ctx, 2)) * static_cast<int64_t>(GPR_S32(ctx, 5));
            ctx->lo = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(prod)));
            ctx->hi = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(prod >> 32)));
            SET_GPR_S32(ctx, 2, static_cast<int32_t>(prod)); // mult: $v0 = low word
        }
        SET_GPR_U64(ctx, 6, 0); // blez delay: daddu $a2,$zero,$zero (always): index = 0
        if (GPR_S64(ctx, 2) <= 0)
        {
            g.ret(); // blez taken: nothing to resolve
            return;
        }
        SET_GPR_U64(ctx, 3, GPR_U64(ctx, 7)); // daddu $v1,$a3,$zero: table pointer
    }
    for (;;) // label_16c590
    {
        const uint32_t slot = GPR_U32(ctx, 3);
        SET_GPR_S32(ctx, 2, g.ld32(slot));                          // lw $v0,0($v1)
        SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) + 1);                   // addiu $a2,$a2,1
        SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 4))); // addu $v0,$v0,$a0
        g.st32(slot, GPR_U32(ctx, 2));                              // sw $v0,0($v1)
        SET_GPR_S32(ctx, 2, static_cast<int8_t>(g.ld8(GPR_U32(ctx, 4) + 0x26))); // lb $v0: count again
        {
            const int64_t prod = static_cast<int64_t>(GPR_S32(ctx, 2)) * static_cast<int64_t>(GPR_S32(ctx, 5));
            ctx->lo = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(prod)));
            ctx->hi = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(prod >> 32)));
            SET_GPR_S32(ctx, 2, static_cast<int32_t>(prod)); // mult $v0,$v0,$a1
        }
        SET_GPR_U64(ctx, 2, (GPR_S64(ctx, 6) < GPR_S64(ctx, 2)) ? 1 : 0); // slt $v0,$a2,$v0
        SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) + 4);       // bnez delay: addiu $v1,$v1,4 (always)
        if (GPR_U64(ctx, 2) == 0)
            break;                                     // bnez not taken: table resolved
        if (g.backedge(0x16c590, 22))
            return;          // checkpoint may yield at the loop head
    }
    g.ret();
}

// long long modelGetActiveChunks(_modelHeader *hdr, int mask): for each set bit of mask
// (low to high), ORs the chunk's +0 quadword into the result and ANDs with the complement
// of its +8 quadword; chunks live at hdr + (byte[hdr+0x21] << 4), stride 0x10. Without
// bit 1 in flags[hdr+0x10], or with mask 0, returns ~ld[hdr+8].
void modelGetActiveChunks(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc == 0x16c970u)
    {
        g.charge(22);
        const uint32_t hdr = g.arg(0);
        const uint64_t flagsWord = g.ld32(hdr + 0x10) & 2u; // lhu $v0,0x10; andi 2
        const uint64_t baseMask = ld64(g, hdr + 8);         // ld $v1,8($a0)
        SET_GPR_U64(ctx, 3, baseMask);                      // $v1 keeps the header's mask quadword
        SET_GPR_S64(ctx, 6, ~baseMask);                     // beqz delay: nor $a2 (always)
        if (flagsWord == 0)                                 // beqz $v0: chunking disabled
        {
            SET_GPR_S64(ctx, 2, GPR_S64(ctx, 6)); // jr delay: daddu $v0,$a2,$zero
            g.ret();
            return;
        }
        if (g.arg(1) == 0)                                  // beqz $a1: empty mask
        {
            SET_GPR_S64(ctx, 2, GPR_S64(ctx, 6)); // jr delay: daddu $v0,$a2,$zero
            g.ret();
            return;
        }
        const uint32_t chunkBase = hdr + (static_cast<uint64_t>(g.ld8(hdr + 0x21)) << 4);
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(chunkBase)); // addu $a0,$a0,$v0
    }
    else               // checkpoint resume at the loop head: state is already in ctx
    {
        // $a0/$a1/$a2 live in ctx
    }
    for (;;)
    {
        const bool bitSet = (GPR_U64(ctx, 5) & 1u) != 0; // andi $v0,$a1,1 + beqz
        SET_GPR_S32(ctx, 5, static_cast<int32_t>(GPR_U32(ctx, 5) >> 1)); // delay: srl (always)
        if (bitSet)
        {
            const uint64_t present = ld64(g, GPR_U32(ctx, 4));     // ld $v1,0($a0)
            const uint64_t absent = ld64(g, GPR_U32(ctx, 4) + 8);  // ld $v0,8($a0)
            SET_GPR_U64(ctx, 3, present);                          // $v1 = chunk present mask
            SET_GPR_S64(ctx, 6, GPR_S64(ctx, 6) | static_cast<int64_t>(present)); // or $a2,$a2,$v1
            SET_GPR_S64(ctx, 6, GPR_S64(ctx, 6) & ~absent);        // nor $v0 + and $a2,$a2,$v0
        }
        if (GPR_U64(ctx, 5) == 0) // bnez $a1 not taken: mask exhausted
            break;
        SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 0x10); // bnez delay: addiu $a0 (taken only)
        if (g.backedge(0x16c998, 16))
            return;      // checkpoint may yield at the loop head
    }
    SET_GPR_S64(ctx, 2, GPR_S64(ctx, 6)); // jr delay: daddu $v0,$a2,$zero
    g.ret();
}

// void modelDrawCharacter(Packet *pkt, _modelHeader *hdr, long flags, int count):
// pushes one 64-bit draw descriptor per set bit of `flags` (masked with
// ~((1 << hdr->byte@0x12) ... dsllv of 1), walked through hdr+0x28 in 4-byte
// steps) into the packet FIFO at pkt[0]/pkt[4]; each descriptor is
// 0x30000000 | (index+1)<<32 | low bits, and the FIFO tail advances by 0x10.
// hdr->byte@0x26 - 1 clamps `count` (movn pair); a negative byte@0x12 returns
// straight away. Loop head 0x16c6d8, back-edge charge 42.
void modelDrawCharacter(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(48);
    SET_GPR_S32(ctx, 8, g.lds8(g.arg(1) + 0x26));             // lb $t0,0x26($a1)
    SET_GPR_U64(ctx, 2, GPR_S64(ctx, 7) < 0 ? 1u : 0u);       // slti $v0,$a3,0
    SET_GPR_S32(ctx, 10, g.lds8(g.arg(1) + 0x12));            // lb $t2,0x12($a1)
    if (GPR_U64(ctx, 2) != 0u)
        SET_GPR_U64(ctx, 7, GPR_U64(ctx, 0));                 // movn $a3,$zero,$v0
    SET_GPR_S32(ctx, 8, ADD32(GPR_U32(ctx, 8), 0xFFFFFFFF));  // addiu $t0,$t0,-1
    SET_GPR_S32(ctx, 3, 1);                                   // addiu $v1,$zero,1
    SET_GPR_U64(ctx, 9, GPR_S64(ctx, 8) < GPR_S64(ctx, 7) ? 1u : 0u); // slt $t1,$t0,$a3
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 10), 2));          // sll $v0,$t2,2
    if (GPR_U64(ctx, 9) != 0u)
        SET_GPR_U64(ctx, 7, GPR_U64(ctx, 8));                 // movn $a3,$t0,$t1
    SET_GPR_U64(ctx, 8, GPR_U64(ctx, 4));                     // daddu $t0,$a0,$zero
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), 4));           // addiu $v0,$v0,4
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) << (GPR_U32(ctx, 10) & 0x3F)); // dsllv $v1,$v1,$t2
    {   // mult $a3,$v0: product in $a3, lo/hi side effects as generated
        const int64_t r = static_cast<int64_t>(GPR_S32(ctx, 7)) * static_cast<int64_t>(GPR_S32(ctx, 2));
        ctx->lo = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(r)));
        ctx->hi = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(r >> 32)));
        SET_GPR_S32(ctx, 7, static_cast<int32_t>(r));
    }
    SET_GPR_S32(ctx, 2, ADD32(g.arg(1), 0x28));               // addiu $v0,$a1,0x28
    SET_GPR_U64(ctx, 3, ~(GPR_U64(ctx, 0) | GPR_U64(ctx, 3))); // nor $v1,$zero,$v1
    SET_GPR_U64(ctx, 9, GPR_U64(ctx, 0));                     // daddu $t1,$zero,$zero
    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 6) & GPR_U64(ctx, 3));   // and $a2,$a2,$v1
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 7))); // addu $v0,$v0,$a3
    SET_GPR_S32(ctx, 3, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 2)))); // 0x16c6cc delay: lw $v1,0($v0)
    if (GPR_S64(ctx, 10) < 0)                                 // bltz $t2: nothing to draw
    {
        g.ret();
        return;
    }
    SET_GPR_U64(ctx, 5, GPR_U64(ctx, 2));                     // daddu $a1,$v0,$zero
    SET_GPR_S32(ctx, 7, 0x30000000);                          // lui $a3,0x3000
    for (;;)                                                  // label_16c6d8
    {
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 6) << 32);           // dsll32 $v0,$a2,0
        SET_GPR_S64(ctx, 2, GPR_S64(ctx, 2) >> 32);           // dsra32 $v0,$v0,0
        SET_GPR_U64(ctx, 2, (GPR_U64(ctx, 2) ^ 1u) & 1u);     // xori + andi: bit0 of $a2
        SET_GPR_S64(ctx, 6, GPR_S64(ctx, 6) >> 1);            // 0x16c6ec delay: dsra $a2,$a2,1 (always)
        if ((GPR_U64(ctx, 2) & 1u) != 0u)                     // beqz $v0 not taken: bit set
        {
            SET_GPR_S32(ctx, 2, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 5)))); // lw $v0,0($a1)
            SET_GPR_S32(ctx, 4, SUB32(GPR_U32(ctx, 2), GPR_U32(ctx, 3)));       // delay: subu $a0,$v0,$v1
            if (GPR_U64(ctx, 3) != GPR_U64(ctx, 2))           // beq $v1,$v0 not taken: push it
            {
                SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) << 32);   // dsll32 $v0,$v1,0
                SET_GPR_S32(ctx, 3, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 8)))); // lw $v1,0($t0)
                SET_GPR_S32(ctx, 4, SRA32(GPR_S32(ctx, 4), 4)); // sra $a0,$a0,4
                SET_GPR_U64(ctx, 2, GPR_U64(ctx, 4) | GPR_U64(ctx, 2)); // or $v0,$a0,$v0
                SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 3), 0x10)); // addiu $a0,$v1,0x10
                SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) | GPR_U64(ctx, 7)); // or $v0,$v0,$a3
                g.st32(GPR_U32(ctx, 8), GPR_U32(ctx, 4));     // sw $a0,0($t0)
                WRITE64(GPR_U32(ctx, 3), GPR_U64(ctx, 2));    // sd $v0,0($v1)
                WRITE64(ADD32(GPR_U32(ctx, 3), 8), GPR_U64(ctx, 0)); // sd $zero,8($v1)
                g.st32(ADD32(GPR_U32(ctx, 8), 4), GPR_U32(ctx, 3)); // sw $v1,4($t0)
            }
            // label_16c724 runs on both beq paths; a taken beqz skips it.
            SET_GPR_S32(ctx, 3, static_cast<int32_t>(g.ld32(ADD32(GPR_U32(ctx, 5), 4)))); // lw $v1,4($a1)
        }
        SET_GPR_S32(ctx, 9, ADD32(GPR_U32(ctx, 9), 1));       // 0x16c728 addiu $t1,$t1,1
        SET_GPR_S32(ctx, 5, ADD32(GPR_U32(ctx, 5), 4));       // 0x16c734 delay: addiu $a1,$a1,4 (always)
        if (GPR_S64(ctx, 10) < GPR_S64(ctx, 9))               // slt set -> beqz not taken: done
            break;
        if (g.backedge(0x16C6D8u, 42u))
            return;      // checkpoint may yield at the loop head
    }
    g.ret();
}

// modelGetBoundingBox(_modelHeader *hdr, long count, int *outMinX, int *outMinY,
// int *outMinZ, int *outMaxX, int *outMaxY, ...): walks `count` 10-byte vertices
// at hdr + stride (stride = hdr[0x26] * ((hdr[0x12] << 2) + 4)), keeping running
// byte min/max in $s4/$s3/$s2 and $s1/$t9/$s0. Mirrors
// modelGetBoundingBox__FP12_modelHeaderlPiN52_0x16c820 instruction by instruction.
void modelGetBoundingBox(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    const uint32_t pc = ctx->pc;
    const bool atEntry = pc == 0x16c820u;
    auto st64 = [&](uint32_t a, uint64_t v) { g.st32(a, (uint32_t)v); g.st32(a + 4, (uint32_t)(v >> 32)); };
    auto ld64 = [&](uint32_t a) { return (uint64_t)g.ld32(a) | ((uint64_t)g.ld32(a + 4) << 32); };
    bool skipLoop = pc == 0x16c8b0u;        // resumed at the vertex-loop head
    bool firstStoreDone = false;           // beql delay slot already stored $s4
    if (atEntry)
    {
        g.charge(84);
        SET_GPR_S32(ctx, 29, GPR_S32(ctx, 29) - 0x60);            // addiu $sp,-0x60
        const uint32_t sp = GPR_U32(ctx, 29);
        SET_GPR_U64(ctx, 15, GPR_U64(ctx, 5));                    // daddu $t7,$a1,$zero
        for (int i = 0; i < 8; ++i)                               // sd $s0..$s7
            st64(sp + 0x10 + 8u * i, GPR_U64(ctx, 16 + i));
        st64(sp + 0x50, GPR_U64(ctx, 30));                        // sd $fp
        SET_GPR_S32(ctx, 17, static_cast<int32_t>(0xFFFE7960));   // lui/ori $s1 (max seed)
        SET_GPR_U64(ctx, 25, GPR_U64(ctx, 17));                   // daddu $t9,$s1,$zero
        SET_GPR_S32(ctx, 20, static_cast<int32_t>(0x100086A0));   // lui/ori $s4 (min seed)
        SET_GPR_U64(ctx, 21, GPR_U64(ctx, 6));                    // daddu $s5,$a2,$zero
        SET_GPR_U64(ctx, 22, GPR_U64(ctx, 7));                    // daddu $s6,$a3,$zero
        SET_GPR_U64(ctx, 23, GPR_U64(ctx, 8));                    // daddu $s7,$t0,$zero
        SET_GPR_U64(ctx, 30, GPR_U64(ctx, 9));                    // daddu $fp,$t1,$zero
        SET_GPR_U64(ctx, 16, GPR_U64(ctx, 25));                   // daddu $s0,$t9,$zero
        SET_GPR_S32(ctx, 3, (int8_t)g.ld8(GPR_U32(ctx, 4) + 0x12));   // lb $v1,0x12($a0)
        SET_GPR_U64(ctx, 19, GPR_U64(ctx, 20));                   // daddu $s3,$s4,$zero
        SET_GPR_S32(ctx, 12, (int8_t)g.ld8(GPR_U32(ctx, 4) + 0x26));   // lb $t4,0x26($a0)
        SET_GPR_U64(ctx, 18, GPR_U64(ctx, 19));                   // daddu $s2,$s3,$zero
        SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 3), 2));  // sll $v0,$v1,2
        SET_GPR_S32(ctx, 24, GPR_S32(ctx, 3) - 1);                // addiu $t8,$v1,-1
        SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) + 4);                 // addiu $v0,$v0,4
        g.st32(sp, GPR_U32(ctx, 10));                             // sw $t2,0($sp)
        {   // mult $v1,$t4,$v0
            const int64_t r = (int64_t)GPR_S32(ctx, 12) * (int64_t)GPR_S32(ctx, 2);
            ctx->lo = (uint64_t)(int64_t)(int32_t)r;
            ctx->hi = (uint64_t)(int64_t)(int32_t)(r >> 32);
            SET_GPR_S32(ctx, 3, (int32_t)r);
        }
        g.st32(sp + 4, GPR_U32(ctx, 11));                         // sw $t3,4($sp)
        SET_GPR_S32(ctx, 12, GPR_U32(ctx, 3) + GPR_U32(ctx, 4));  // addu $t4,$v1,$a0
        SET_GPR_S32(ctx, 14, GPR_S32(ctx, 12) + 0x28);            // bltz delay: addiu $t6,$t4,0x28, always
        if (GPR_S32(ctx, 24) < 0)                                 // bltz $t8: no vertices -> stores
            skipLoop = true;
        else if (GPR_U64(ctx, 15) == 0)                          // beql $t7,$zero (likely)
        {
            g.st32(GPR_U32(ctx, 21), GPR_U32(ctx, 20));          // delay: sw $s4,0($s5), taken only
            firstStoreDone = true;
            skipLoop = true;
        }
    }
    if (!skipLoop)
    {
        for (;;)                  // vertex loop, head 0x16c8b0
        {
            SET_GPR_U64(ctx, 2, GPR_U64(ctx, 15) << 32);         // dsll32 $v0,$t7,0
            SET_GPR_S64(ctx, 2, GPR_S64(ctx, 2) >> 32);           // dsra32 $v0,$v0,0
            SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) ^ 1u);            // xori $v0,$v0,1
            SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) & 1u);            // andi $v0,$v0,1
            const bool skipBytes = GPR_U64(ctx, 2) != 0;          // bnez $v0
            SET_GPR_S64(ctx, 15, GPR_S64(ctx, 15) >> 1);          // delay: dsra $t7,$t7,1, always
            if (!skipBytes)
            {
                const uint32_t t6 = GPR_U32(ctx, 14);
                SET_GPR_S32(ctx, 8, (int8_t)g.ld8(t6));           // lb $t0,0($t6)
                SET_GPR_S32(ctx, 10, (int8_t)g.ld8(t6 + 1));      // lb $t2,1($t6)
                SET_GPR_S32(ctx, 11, (int8_t)g.ld8(t6 + 2));      // lb $t3,2($t6)
                SET_GPR_U64(ctx, 12, GPR_S64(ctx, 8) < GPR_S64(ctx, 20) ? 1 : 0);  // slt $t4,$t0,$s4
                SET_GPR_S32(ctx, 9, (int8_t)g.ld8(t6 + 3));       // lb $t1,3($t6)
                SET_GPR_U64(ctx, 13, GPR_S64(ctx, 10) < GPR_S64(ctx, 19) ? 1 : 0); // slt $t5,$t2,$s3
                SET_GPR_S32(ctx, 6, (int8_t)g.ld8(t6 + 4));       // lb $a2,4($t6)
                SET_GPR_U64(ctx, 7, GPR_S64(ctx, 11) < GPR_S64(ctx, 18) ? 1 : 0);  // slt $a3,$t3,$s2
                SET_GPR_S32(ctx, 3, (int8_t)g.ld8(t6 + 5));       // lb $v1,5($t6)
                SET_GPR_U64(ctx, 4, GPR_S64(ctx, 17) < GPR_S64(ctx, 9) ? 1 : 0);   // slt $a0,$s1,$t1
                SET_GPR_U64(ctx, 5, GPR_S64(ctx, 25) < GPR_S64(ctx, 6) ? 1 : 0);   // slt $a1,$t9,$a2
                if (GPR_U64(ctx, 12) != 0) SET_GPR_U64(ctx, 20, GPR_U64(ctx, 8));  // movn $s4,$t0,$t4
                SET_GPR_U64(ctx, 2, GPR_S64(ctx, 16) < GPR_S64(ctx, 3) ? 1 : 0);   // slt $v0,$s0,$v1
                if (GPR_U64(ctx, 13) != 0) SET_GPR_U64(ctx, 19, GPR_U64(ctx, 10)); // movn $s3,$t2,$t5
                if (GPR_U64(ctx, 7) != 0) SET_GPR_U64(ctx, 18, GPR_U64(ctx, 11));  // movn $s2,$t3,$a3
                if (GPR_U64(ctx, 4) != 0) SET_GPR_U64(ctx, 17, GPR_U64(ctx, 9));   // movn $s1,$t1,$a0
                if (GPR_U64(ctx, 5) != 0) SET_GPR_U64(ctx, 25, GPR_U64(ctx, 6));   // movn $t9,$a2,$a1
                if (GPR_U64(ctx, 2) != 0) SET_GPR_U64(ctx, 16, GPR_U64(ctx, 3));   // movn $s0,$v1,$v0
            }
            SET_GPR_S32(ctx, 24, GPR_S32(ctx, 24) - 1);           // addiu $t8,$t8,-1
            const bool done = GPR_S32(ctx, 24) < 0;               // bltz $t8
            SET_GPR_S32(ctx, 14, GPR_S32(ctx, 14) + 10);          // delay: addiu $t6,$t6,0xA, always
            if (done || GPR_U64(ctx, 15) == 0)                    // bltz taken, or bnez $t7 not taken
                break;
            if (g.backedge(0x16c8b0, 60))
                return;
        }
    }
    if (!firstStoreDone)
        g.st32(GPR_U32(ctx, 21), GPR_U32(ctx, 20));               // sw $s4,0($s5) at 0x16c924
    g.st32(GPR_U32(ctx, 22), GPR_U32(ctx, 19));                   // sw $s3,0($s6)
    g.st32(GPR_U32(ctx, 23), GPR_U32(ctx, 18));                   // sw $s2,0($s7)
    g.st32(GPR_U32(ctx, 30), GPR_U32(ctx, 17));                   // sw $s1,0($fp)
    const uint32_t sp = GPR_U32(ctx, 29);
    SET_GPR_U64(ctx, 18, ld64(sp + 0x20));                        // ld $s2
    SET_GPR_S32(ctx, 2, (int32_t)g.ld32(sp));                     // lw $v0,0($sp)
    SET_GPR_U64(ctx, 17, ld64(sp + 0x18));                        // ld $s1
    g.st32(GPR_U32(ctx, 2), GPR_U32(ctx, 25));                    // sw $t9,0($v0)
    SET_GPR_U64(ctx, 19, ld64(sp + 0x28));                        // ld $s3
    SET_GPR_S32(ctx, 3, (int32_t)g.ld32(sp + 4));                 // lw $v1,4($sp)
    SET_GPR_U64(ctx, 20, ld64(sp + 0x30));                        // ld $s4
    g.st32(GPR_U32(ctx, 3), GPR_U32(ctx, 16));                    // sw $s0,0($v1)
    SET_GPR_U64(ctx, 21, ld64(sp + 0x38));                        // ld $s5
    SET_GPR_U64(ctx, 16, ld64(sp + 0x10));                        // ld $s0
    SET_GPR_U64(ctx, 22, ld64(sp + 0x40));                        // ld $s6
    SET_GPR_U64(ctx, 23, ld64(sp + 0x48));                        // ld $s7
    SET_GPR_U64(ctx, 30, ld64(sp + 0x50));                        // ld $fp
    SET_GPR_S32(ctx, 29, GPR_S32(ctx, 29) + 0x60);                // jr delay: addiu $sp,$sp,0x60
    g.ret();                                                      // jr $ra
}

} // namespace

HALOGEN_GAME_FUNC(0x16cc68, modelSetNoZWrite, Void);
HALOGEN_GAME_FUNC(0x16cd20, modelResetOptionalParams, Void);
HALOGEN_GAME_FUNC(0x16cbe0, modelSetShadowScale, Void);
HALOGEN_GAME_FUNC(0x16ccf8, modelSetGlobalShadowBrightness, Void);
HALOGEN_GAME_FUNC(0x16cd50, modelGetNmShadowPoints, Int);
HALOGEN_GAME_FUNC(0x16c550, modelInitModel, Void);
HALOGEN_GAME_FUNC(0x16cbe8, modelSetHalo, Void);
HALOGEN_GAME_FUNC(0x16cc58, modelSetAttachmentFlip, Void);
HALOGEN_GAME_FUNC(0x16c970, modelGetActiveChunks, Int64);
HALOGEN_GAME_FUNC(0x16c680, modelDrawCharacter, Void);
HALOGEN_GAME_FUNC(0x16c820, modelGetBoundingBox, Void);
