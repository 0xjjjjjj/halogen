// Line geometry setup (Line::initializeMe).
#include "halogen_grind.h"

#include <algorithm>

namespace {

using halogen::grind::Guest;

// ldl/ldr/sdl/sdr with the exact semantics of the generated code's inline
// macros (ps2_runtime_macros.h expands to the same expressions); the point
// array copies straddle 8-byte boundaries, so the partial-word forms matter.
uint64_t ldl(const Guest &g, uint64_t oldv, uint32_t addr)
{
    uint8_t *rdram = g.rdram;          // READ64/WRITE64 capture these by name
    R5900Context *ctx = g.ctx;
    PS2Runtime *runtime = g.runtime;
    const uint32_t aligned = addr & ~7u;
    const uint32_t offset = addr & 7u;
    const uint32_t shift = (7u - offset) << 3;
    const uint64_t mem = READ64(aligned);
    const uint64_t keep = (shift == 0) ? 0ull : ((1ull << shift) - 1ull);
    return (oldv & keep) | (mem << shift);
}

uint64_t ldr(const Guest &g, uint64_t oldv, uint32_t addr)
{
    uint8_t *rdram = g.rdram;      // READ64/WRITE64 capture these by name
    R5900Context *ctx = g.ctx;
    PS2Runtime *runtime = g.runtime;
    const uint32_t aligned = addr & ~7u;
    const uint32_t offset = addr & 7u;
    const uint32_t shift = offset << 3;
    const uint64_t mem = READ64(aligned);
    const uint64_t keep = (offset == 0) ? 0ull : (0xFFFFFFFFFFFFFFFFull << ((8u - offset) << 3));
    return (oldv & keep) | (mem >> shift);
}

void sdl(const Guest &g, uint32_t addr, uint64_t val)
{
    uint8_t *rdram = g.rdram;      // READ64/WRITE64 capture these by name
    R5900Context *ctx = g.ctx;
    PS2Runtime *runtime = g.runtime;
    const uint32_t aligned = addr & ~7u;
    const uint32_t offset = addr & 7u;
    const uint32_t shift = (7u - offset) << 3;
    const uint64_t mask = 0xFFFFFFFFFFFFFFFFull >> shift;
    WRITE64(aligned, (READ64(aligned) & ~mask) | ((val >> shift) & mask));
}

void sdr(const Guest &g, uint32_t addr, uint64_t val)
{
    uint8_t *rdram = g.rdram;      // READ64/WRITE64 capture these by name
    R5900Context *ctx = g.ctx;
    PS2Runtime *runtime = g.runtime;
    const uint32_t aligned = addr & ~7u;
    const uint32_t offset = addr & 7u;
    const uint32_t shift = offset << 3;
    const uint64_t mask = 0xFFFFFFFFFFFFFFFFull << shift;
    WRITE64(aligned, (READ64(aligned) & ~mask) | ((val << shift) & mask));
}

// void lineInitializeMe(Line *line): per-point setup of a polyline. For each
// point i of [0, count) ([a2+4]; base [a2+0x14], stride 0x40): store the raw
// delta to the following point (wrapping to the first on the last) at +0xC,
// normalize it in place (sqrt then 1.0/len, DZ flag when len == 0), store the
// length at +0x30 and the running total at +0x34 while [a2+0x10] accumulates,
// build the perpendicular (delta x (0,0,1)) at +0x18 and renormalize it with
// rsqrt. With [a2+8] != 0 and i > 0 a crease pass runs: +0x38 = 1 - max(0,
// dot(prev point +0x18, this +0x18)), +0x18 is overwritten with the component
// sum of the two perpendiculars, and the vector at +0x24 is normalized; with
// [a2+8] == 0 the first/last points take copy-block shortcuts instead. The
// epilogue runs one more crease/normalize pass when [a2+8] != 0. Mirrors
// initializeMe__4Line_0x279470 instruction by instruction; resume pcs
// 0x2794b8/0x2796d8 skip the entry charge like the switch. Plain-branch
// (blez/bnez/bne/beqz/b) delay slots run on both paths; the bnel at 0x279674
// runs its delay only when taken. The two beqz delays that write the tested
// register (0x2796d8 daddu $t2, 0x2797d8 sll $v0) test before the delay runs,
// like the generated latch.
void lineInitializeMe(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    switch (ctx->pc)
    {
    case 0x2794b8u:
        goto label_2794b8;
    case 0x2796d8u:
        goto label_2796d8;
    default:
        break;
    }
    g.charge(281);
    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 4));                          // 0x279470 daddu $a2,$a0,$zero
    ctx->f[1] = 0.0f;                                              // 0x279474 mtc1 $zero,$f1
    SET_GPR_S32(ctx, 1, (int32_t)((uint32_t)16256 << 16));        // 0x279478 lui $at,0x3F80
    ctx->f[0] = 1.0f;                                              // 0x27947c mtc1 $at,$f0: bits 0x3F800000
    SET_GPR_S32(ctx, 29, ADD32(GPR_U32(ctx, 29), 4294967232));    // 0x279480 addiu $sp,$sp,-0x40
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 6), 4)));       // 0x279484 lw $v1,0x4($a2): count
    SET_GPR_U64(ctx, 10, 0);                                      // 0x279488 daddu $t2,$zero,$zero: i
    g.stf(ADD32(GPR_U32(ctx, 29), 0), ctx->f[1]);                 // 0x27948c swc1 $f1,0($sp)
    g.stf(ADD32(GPR_U32(ctx, 29), 4), ctx->f[1]);                 // 0x279490 swc1 $f1,4($sp)
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 3));                         // 0x279494 daddu $a0,$v1,$zero
    g.stf(ADD32(GPR_U32(ctx, 29), 8), ctx->f[0]);                 // 0x279498 swc1 $f0,8($sp)
    // 0x27949c blez $v1 -> 0x2797d4; delay swc1 $f1,0x10($a2) runs on both paths
    g.stf(ADD32(GPR_U32(ctx, 6), 0x10), ctx->f[1]);
    if (GPR_S64(ctx, 3) <= 0)
        goto label_2797d4;
    ctx->f[6] = FPU_MOV_S(ctx->f[0]);                             // 0x2794a4 mov.s $f6,$f0: 1.0
    ctx->f[7] = FPU_MOV_S(ctx->f[1]);                             // 0x2794a8 mov.s $f7,$f1: 0.0
    SET_GPR_S32(ctx, 13, ADD32(GPR_U32(ctx, 29), 16));           // 0x2794ac addiu $t5,$sp,0x10
    SET_GPR_S32(ctx, 12, ADD32(GPR_U32(ctx, 29), 32));           // 0x2794b0 addiu $t4,$sp,0x20
label_2794b8:                                                     // loop head / backedge target
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 4), 4294967295));     // 0x2794b8 addiu $v0,$a0,-1
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 6), 8)));      // 0x2794bc lw $a0,0x8($a2)
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 10) ^ GPR_U64(ctx, 2));     // 0x2794c0 xor $v0,$t2,$v0
    SET_GPR_S32(ctx, 11, ADD32(GPR_U32(ctx, 10), 1));            // 0x2794c4 addiu $t3,$t2,1
    SET_GPR_U64(ctx, 8, 0);                                      // 0x2794c8 daddu $t0,$zero,$zero
    SET_GPR_S32(ctx, 7, g.ld32(ADD32(GPR_U32(ctx, 6), 0x14)));   // 0x2794cc lw $a3,0x14($a2): base
    if (GPR_U64(ctx, 2) != 0)                                    // 0x2794d0 movn $t0,$t3,$v0
        SET_GPR_U64(ctx, 8, GPR_U64(ctx, 11));
    SET_GPR_S32(ctx, 9, SLL32(GPR_U32(ctx, 10), 6));             // 0x2794d4 sll $t1,$t2,6
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 8), 6));              // 0x2794d8 sll $v0,$t0,6
    SET_GPR_S32(ctx, 5, ADD32(GPR_U32(ctx, 7), GPR_U32(ctx, 9)));    // 0x2794dc addu $a1,$a3,$t1: cur
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 7), GPR_U32(ctx, 2)));    // 0x2794e0 addu $v0,$a3,$v0: next
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 5), 0));                // 0x2794e4 lwc1 $f0,0($a1)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));                // 0x2794e8 lwc1 $f1,0($v0)
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 5), 12));             // 0x2794ec addiu $v1,$a1,0xC
    ctx->f[1] = FPU_SUB_S(ctx->f[1], ctx->f[0]);                 // 0x2794f0 sub.s $f1,$f1,$f0
    g.stf(ADD32(GPR_U32(ctx, 3), 0), ctx->f[1]);                 // 0x2794f4 swc1 $f1,0($v1)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 5), 4));                // 0x2794f8 lwc1 $f1,4($a1)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));                // 0x2794fc lwc1 $f0,4($v0)
    ctx->f[0] = FPU_SUB_S(ctx->f[0], ctx->f[1]);                 // 0x279500 sub.s $f0,$f0,$f1
    g.stf(ADD32(GPR_U32(ctx, 3), 4), ctx->f[0]);                 // 0x279504 swc1 $f0,4($v1)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));                // 0x279508 lwc1 $f1,8($v0)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 5), 8));                // 0x27950c lwc1 $f0,8($a1)
    ctx->f[1] = FPU_SUB_S(ctx->f[1], ctx->f[0]);                 // 0x279510 sub.s $f1,$f1,$f0
    // 0x279514 bnez $a0 -> 0x279538; delay swc1 $f1,8($v1) runs on both paths
    g.stf(ADD32(GPR_U32(ctx, 3), 8), ctx->f[1]);
    if (GPR_U64(ctx, 4) != 0)
        goto label_279538;
    // 0x27951c bnez $t0 -> 0x27953c; delay addu $v1,$t1,$a3 runs on both paths
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 9), GPR_U32(ctx, 7)));
    if (GPR_U64(ctx, 8) != 0)
        goto label_27953c;
    g.st32(ADD32(GPR_U32(ctx, 5), 0x30), 0);                     // 0x279524 sw $zero,0x30($a1)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 6), 0x10));             // 0x279528 lwc1 $f0,0x10($a2)
    // 0x27952c b -> 0x2795a8; delay swc1 $f0,0x34($a1)
    g.stf(ADD32(GPR_U32(ctx, 5), 0x34), ctx->f[0]);
    goto label_2795a8;
label_279538:
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 9), GPR_U32(ctx, 7)));    // 0x279538 addu $v1,$t1,$a3
label_27953c:                                                 // normalize the delta at cur+0xC
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 3), 12));             // 0x27953c addiu $v0,$v1,0xC
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));                // 0x279540 lwc1 $f4,0($v0)
    ctx->f[5] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));                // 0x279544 lwc1 $f5,4($v0)
    ctx->f[2] = FPU_MUL_S(ctx->f[4], ctx->f[4]);                 // 0x279548 mul.s $f2,$f4,$f4
    ctx->f[3] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));                // 0x27954c lwc1 $f3,8($v0)
    ctx->f[0] = FPU_MUL_S(ctx->f[5], ctx->f[5]);                 // 0x279550 mul.s $f0,$f5,$f5
    ctx->f[1] = FPU_MUL_S(ctx->f[3], ctx->f[3]);                 // 0x279554 mul.s $f1,$f3,$f3
    ctx->f[2] = FPU_ADD_S(ctx->f[2], ctx->f[0]);                 // 0x279558 add.s $f2,$f2,$f0
    ctx->f[2] = FPU_ADD_S(ctx->f[2], ctx->f[1]);                 // 0x27955c add.s $f2,$f2,$f1
    ctx->f[2] = FPU_SQRT_S(ctx->f[2]);                           // 0x279568 sqrt.s $f2 (0x279560/4 nop)
    {                                                           // 0x279574 div.s $f0,$f6,$f2
        if (ctx->f[2] == 0.0f)
            ctx->fcr31 |= 0x100000;                             // DZ flag
        ctx->f[0] = FPU_DIV_S(ctx->f[6], ctx->f[2]);
    }
    ctx->f[3] = FPU_MUL_S(ctx->f[3], ctx->f[0]);                 // 0x279578 mul.s $f3,$f3,$f0
    ctx->f[4] = FPU_MUL_S(ctx->f[4], ctx->f[0]);                 // 0x27957c mul.s $f4,$f4,$f0
    ctx->f[5] = FPU_MUL_S(ctx->f[5], ctx->f[0]);                 // 0x279580 mul.s $f5,$f5,$f0
    g.stf(ADD32(GPR_U32(ctx, 2), 8), ctx->f[3]);                 // 0x279584 swc1 $f3,8($v0)
    g.stf(ADD32(GPR_U32(ctx, 2), 0), ctx->f[4]);                 // 0x279588 swc1 $f4,0($v0)
    g.stf(ADD32(GPR_U32(ctx, 2), 4), ctx->f[5]);                 // 0x27958c swc1 $f5,4($v0)
    g.stf(ADD32(GPR_U32(ctx, 3), 0x30), ctx->f[2]);              // 0x279590 swc1 $f2,0x30($v1): length
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 6), 0x10));             // 0x279594 lwc1 $f1,0x10($a2)
    g.stf(ADD32(GPR_U32(ctx, 3), 0x34), ctx->f[1]);              // 0x279598 swc1 $f1,0x34($v1)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 6), 0x10));             // 0x27959c lwc1 $f0,0x10($a2)
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[2]);                 // 0x2795a0 add.s $f0,$f0,$f2
    g.stf(ADD32(GPR_U32(ctx, 6), 0x10), ctx->f[0]);              // 0x2795a4 swc1 $f0,0x10($a2)
label_2795a8:                                                 // perpendicular (delta x (0,0,1)) at cur+0x18
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 7), GPR_U32(ctx, 9)));    // 0x2795a8 addu $v1,$a3,$t1: cur
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 29), 8));               // 0x2795ac lwc1 $f2,8($sp): 1.0
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 3), 12));             // 0x2795b0 addiu $v0,$v1,0xC
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 29), 4));               // 0x2795b4 lwc1 $f4,4($sp): 0.0
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));                // 0x2795b8 lwc1 $f0,4($v0)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));                // 0x2795bc lwc1 $f1,8($v0)
    ctx->f[0] = FPU_MUL_S(ctx->f[0], ctx->f[2]);                 // 0x2795c0 mul.s $f0,$f0,$f2
    ctx->f[3] = g.ldf(ADD32(GPR_U32(ctx, 29), 0));               // 0x2795c4 lwc1 $f3,0($sp): 0.0
    ctx->f[1] = FPU_MUL_S(ctx->f[1], ctx->f[4]);                 // 0x2795c8 mul.s $f1,$f1,$f4
    ctx->f[0] = FPU_SUB_S(ctx->f[0], ctx->f[1]);                 // 0x2795cc sub.s $f0,$f0,$f1
    g.stf(ADD32(GPR_U32(ctx, 29), 0x10), ctx->f[0]);             // 0x2795d0 swc1 $f0,0x10($sp)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));                // 0x2795d4 lwc1 $f1,8($v0)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));                // 0x2795d8 lwc1 $f0,0($v0)
    ctx->f[1] = FPU_MUL_S(ctx->f[1], ctx->f[3]);                 // 0x2795dc mul.s $f1,$f1,$f3
    ctx->f[0] = FPU_MUL_S(ctx->f[0], ctx->f[2]);                 // 0x2795e0 mul.s $f0,$f0,$f2
    ctx->f[1] = FPU_SUB_S(ctx->f[1], ctx->f[0]);                 // 0x2795e4 sub.s $f1,$f1,$f0
    g.stf(ADD32(GPR_U32(ctx, 29), 0x14), ctx->f[1]);             // 0x2795e8 swc1 $f1,0x14($sp)
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));                // 0x2795ec lwc1 $f2,4($v0)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));                // 0x2795f0 lwc1 $f0,0($v0)
    ctx->f[2] = FPU_MUL_S(ctx->f[2], ctx->f[3]);                 // 0x2795f4 mul.s $f2,$f2,$f3
    ctx->f[0] = FPU_MUL_S(ctx->f[0], ctx->f[4]);                 // 0x2795f8 mul.s $f0,$f0,$f4
    ctx->f[0] = FPU_SUB_S(ctx->f[0], ctx->f[2]);                 // 0x2795fc sub.s $f0,$f0,$f2
    g.stf(ADD32(GPR_U32(ctx, 29), 0x18), ctx->f[0]);             // 0x279600 swc1 $f0,0x18($sp)
    SET_GPR_U64(ctx, 2, ldl(g, GPR_U64(ctx, 2), ADD32(GPR_U32(ctx, 13), 7)));   // 0x279604 ldl $v0,7($t5)
    SET_GPR_U64(ctx, 2, ldr(g, GPR_U64(ctx, 2), ADD32(GPR_U32(ctx, 13), 0)));   // 0x279608 ldr $v0,0($t5)
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 13), 8)));     // 0x27960c lw $a0,8($t5)
    sdl(g, ADD32(GPR_U32(ctx, 3), 0x1F), GPR_U64(ctx, 2));          // 0x279610 sdl $v0,0x1F($v1)
    sdr(g, ADD32(GPR_U32(ctx, 3), 0x18), GPR_U64(ctx, 2));          // 0x279614 sdr $v0,0x18($v1)
    g.st32(ADD32(GPR_U32(ctx, 3), 0x20), GPR_U32(ctx, 4));       // 0x279618 sw $a0,0x20($v1)
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 6), 0x14)));   // 0x27961c lw $v1,0x14($a2)
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 9)));    // 0x279620 addu $v0,$v1,$t1
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), 24));             // 0x279624 addiu $v0,$v0,0x18
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));                // 0x279628 lwc1 $f4,0($v0)
    ctx->f[5] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));                // 0x27962c lwc1 $f5,4($v0)
    ctx->f[0] = FPU_MUL_S(ctx->f[4], ctx->f[4]);                 // 0x279630 mul.s $f0,$f4,$f4
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));                // 0x279634 lwc1 $f1,8($v0)
    ctx->f[2] = FPU_MUL_S(ctx->f[5], ctx->f[5]);                 // 0x279638 mul.s $f2,$f5,$f5
    ctx->f[3] = FPU_MUL_S(ctx->f[1], ctx->f[1]);                 // 0x27963c mul.s $f3,$f1,$f1
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[2]);                 // 0x279640 add.s $f0,$f0,$f2
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[3]);                 // 0x279644 add.s $f0,$f0,$f3
    ctx->f[0] = FPU_RSQRT_S(ctx->f[6], ctx->f[0]);               // 0x279650 rsqrt.s $f0,$f6,$f0 (0x279648/4c nop)
    ctx->f[1] = FPU_MUL_S(ctx->f[1], ctx->f[0]);                 // 0x279654 mul.s $f1,$f1,$f0
    ctx->f[4] = FPU_MUL_S(ctx->f[4], ctx->f[0]);                 // 0x279658 mul.s $f4,$f4,$f0
    ctx->f[5] = FPU_MUL_S(ctx->f[5], ctx->f[0]);                 // 0x27965c mul.s $f5,$f5,$f0
    g.stf(ADD32(GPR_U32(ctx, 2), 8), ctx->f[1]);                 // 0x279660 swc1 $f1,8($v0)
    g.stf(ADD32(GPR_U32(ctx, 2), 0), ctx->f[4]);                 // 0x279664 swc1 $f4,0($v0)
    // 0x279668 bnez $t2 -> 0x279694; delay swc1 $f5,4($v0) runs on both paths
    g.stf(ADD32(GPR_U32(ctx, 2), 4), ctx->f[5]);
    if (GPR_U64(ctx, 10) != 0)
        goto label_279694;
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 6), 8)));      // 0x279670 lw $v0,8($a2)
    // 0x279674 bnel $v0,$zero -> 0x279698 (likely: delay lw $v1,4($a2) only when taken)
    if (GPR_U64(ctx, 2) != 0)
    {
        SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 6), 4)));
        goto label_279698;
    }
    // i == 0 and [a2+8] == 0: copy the base point's +0x18 vector to +0x24
    SET_GPR_U64(ctx, 8, ldl(g, GPR_U64(ctx, 8), ADD32(GPR_U32(ctx, 3), 0x1F)));   // 0x27967c ldl $t0,0x1F($v1)
    SET_GPR_U64(ctx, 8, ldr(g, GPR_U64(ctx, 8), ADD32(GPR_U32(ctx, 3), 0x18)));   // 0x279680 ldr $t0,0x18($v1)
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 3), 0x20)));   // 0x279684 lw $v0,0x20($v1)
    sdl(g, ADD32(GPR_U32(ctx, 3), 0x2B), GPR_U64(ctx, 8));          // 0x279688 sdl $t0,0x2B($v1)
    sdr(g, ADD32(GPR_U32(ctx, 3), 0x24), GPR_U64(ctx, 8));          // 0x27968c sdr $t0,0x24($v1)
    g.st32(ADD32(GPR_U32(ctx, 3), 0x2C), GPR_U32(ctx, 2));       // 0x279690 sw $v0,0x2C($v1)
label_279694:
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 6), 4)));      // 0x279694 lw $v1,4($a2): count
label_279698:
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 3), 4294967295));     // 0x279698 addiu $v0,$v1,-1
    // 0x27969c bne $t2,$v0 -> 0x2796d8; delay slot is a nop
    if (GPR_U64(ctx, 10) != GPR_U64(ctx, 2))
        goto label_2796d8;
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 6), 8)));      // 0x2796a4 lw $v0,8($a2)
    // 0x2796a8 bnez $v0 -> 0x2796d8; delay slot is a nop
    if (GPR_U64(ctx, 2) != 0)
        goto label_2796d8;
    // last point, [a2+8] == 0: copy the previous point's +0x18 vector forward
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 6), 0x14)));   // 0x2796b0 lw $v0,0x14($a2)
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 9), GPR_U32(ctx, 2)));    // 0x2796b4 addu $v0,$t1,$v0: cur
    SET_GPR_U64(ctx, 7, ldl(g, GPR_U64(ctx, 7), ADD32(GPR_U32(ctx, 2), 4294967263)));  // 0x2796b8 ldl $a3,-0x21($v0)
    SET_GPR_U64(ctx, 7, ldr(g, GPR_U64(ctx, 7), ADD32(GPR_U32(ctx, 2), 4294967256)));  // 0x2796bc ldr $a3,-0x28($v0)
    SET_GPR_S32(ctx, 8, g.ld32(ADD32(GPR_U32(ctx, 2), 4294967264)));  // 0x2796c0 lw $t0,-0x20($v0)
    sdl(g, ADD32(GPR_U32(ctx, 2), 43), GPR_U64(ctx, 7));            // 0x2796c4 sdl $a3,0x2B($v0)
    sdr(g, ADD32(GPR_U32(ctx, 2), 36), GPR_U64(ctx, 7));            // 0x2796c8 sdr $a3,0x24($v0)
    g.st32(ADD32(GPR_U32(ctx, 2), 44), GPR_U32(ctx, 8));         // 0x2796cc sw $t0,0x2C($v0)
    // 0x2796d0 b -> 0x2797c4; delay lw $v1,4($a2) runs on both paths
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 6), 4)));
    goto label_2797c4;
label_2796d8:
    // 0x2796d8 beqz $t2 -> 0x2797c8; delay daddu $t2,$t3,$zero runs on both
    // paths and writes the tested register, so test before the delay runs.
    if (GPR_U64(ctx, 10) == 0)
    {
        SET_GPR_U64(ctx, 10, GPR_U64(ctx, 11));
        goto label_2797c8;
    }
    SET_GPR_U64(ctx, 10, GPR_U64(ctx, 11));
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 6), 0x14)));   // 0x2796e0 lw $a0,0x14($a2)
    SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 9), GPR_U32(ctx, 4)));    // 0x2796e4 addu $a0,$t1,$a0: cur
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 4), 24));             // 0x2796e8 addiu $v0,$a0,0x18
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 4), 4294967256));     // 0x2796ec addiu $v1,$a0,-0x28
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 3), 0));                // 0x2796f0 lwc1 $f1,0($v1)
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 3), 4));                // 0x2796f4 lwc1 $f4,4($v1)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));                // 0x2796f8 lwc1 $f0,0($v0)
    ctx->f[3] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));                // 0x2796fc lwc1 $f3,4($v0)
    ctx->f[0] = FPU_MUL_S(ctx->f[0], ctx->f[1]);                 // 0x279700 mul.s $f0,$f0,$f1
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 3), 8));                // 0x279704 lwc1 $f1,8($v1)
    ctx->f[3] = FPU_MUL_S(ctx->f[3], ctx->f[4]);                 // 0x279708 mul.s $f3,$f3,$f4
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));                // 0x27970c lwc1 $f2,8($v0)
    ctx->f[2] = FPU_MUL_S(ctx->f[2], ctx->f[1]);                 // 0x279710 mul.s $f2,$f2,$f1
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[3]);                 // 0x279714 add.s $f0,$f0,$f3
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[2]);                 // 0x279718 add.s $f0,$f0,$f2
    ctx->f[0] = std::max(ctx->f[7], ctx->f[0]);                  // 0x27971c max.s $f0,$f7,$f0
    ctx->f[0] = FPU_SUB_S(ctx->f[6], ctx->f[0]);                 // 0x279720 sub.s $f0,$f6,$f0
    g.stf(ADD32(GPR_U32(ctx, 4), 0x38), ctx->f[0]);              // 0x279724 swc1 $f0,0x38($a0)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 3), 8));                // 0x279728 lwc1 $f1,8($v1)
    ctx->f[3] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));                // 0x27972c lwc1 $f3,8($v0)
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 3), 0));                // 0x279730 lwc1 $f4,0($v1)
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));                // 0x279734 lwc1 $f2,0($v0)
    ctx->f[3] = FPU_ADD_S(ctx->f[3], ctx->f[1]);                 // 0x279738 add.s $f3,$f3,$f1
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));                // 0x27973c lwc1 $f0,4($v0)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 3), 4));                // 0x279740 lwc1 $f1,4($v1)
    ctx->f[2] = FPU_ADD_S(ctx->f[2], ctx->f[4]);                 // 0x279744 add.s $f2,$f2,$f4
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[1]);                 // 0x279748 add.s $f0,$f0,$f1
    g.stf(ADD32(GPR_U32(ctx, 12), 0), ctx->f[2]);                // 0x27974c swc1 $f2,0($t4)
    g.stf(ADD32(GPR_U32(ctx, 29), 0x28), ctx->f[3]);             // 0x279750 swc1 $f3,0x28($sp)
    g.stf(ADD32(GPR_U32(ctx, 29), 0x24), ctx->f[0]);             // 0x279754 swc1 $f0,0x24($sp)
    SET_GPR_U64(ctx, 5, ldl(g, GPR_U64(ctx, 5), ADD32(GPR_U32(ctx, 12), 7)));   // 0x279758 ldl $a1,7($t4)
    SET_GPR_U64(ctx, 5, ldr(g, GPR_U64(ctx, 5), ADD32(GPR_U32(ctx, 12), 0)));   // 0x27975c ldr $a1,0($t4)
    SET_GPR_S32(ctx, 7, g.ld32(ADD32(GPR_U32(ctx, 12), 8)));     // 0x279760 lw $a3,8($t4)
    sdl(g, ADD32(GPR_U32(ctx, 4), 0x2B), GPR_U64(ctx, 5));          // 0x279764 sdl $a1,0x2B($a0)
    sdr(g, ADD32(GPR_U32(ctx, 4), 0x24), GPR_U64(ctx, 5));          // 0x279768 sdr $a1,0x24($a0)
    g.st32(ADD32(GPR_U32(ctx, 4), 0x2C), GPR_U32(ctx, 7));       // 0x27976c sw $a3,0x2C($a0)
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 6), 0x14)));   // 0x279770 lw $v0,0x14($a2)
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 6), 4)));      // 0x279774 lw $v1,4($a2): count
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 9)));    // 0x279778 addu $v0,$v0,$t1
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), 36));             // 0x27977c addiu $v0,$v0,0x24
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));                // 0x279780 lwc1 $f4,0($v0)
    ctx->f[5] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));                // 0x279784 lwc1 $f5,4($v0)
    ctx->f[0] = FPU_MUL_S(ctx->f[4], ctx->f[4]);                 // 0x279788 mul.s $f0,$f4,$f4
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));                // 0x27978c lwc1 $f1,8($v0)
    ctx->f[2] = FPU_MUL_S(ctx->f[5], ctx->f[5]);                 // 0x279790 mul.s $f2,$f5,$f5
    ctx->f[3] = FPU_MUL_S(ctx->f[1], ctx->f[1]);                 // 0x279794 mul.s $f3,$f1,$f1
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[2]);                 // 0x279798 add.s $f0,$f0,$f2
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[3]);                 // 0x27979c add.s $f0,$f0,$f3
    ctx->f[0] = FPU_RSQRT_S(ctx->f[6], ctx->f[0]);               // 0x2797a8 rsqrt.s $f0,$f6,$f0 (0x2797a0/4 nop)
    ctx->f[1] = FPU_MUL_S(ctx->f[1], ctx->f[0]);                 // 0x2797ac mul.s $f1,$f1,$f0
    ctx->f[4] = FPU_MUL_S(ctx->f[4], ctx->f[0]);                 // 0x2797b0 mul.s $f4,$f4,$f0
    ctx->f[5] = FPU_MUL_S(ctx->f[5], ctx->f[0]);                 // 0x2797b4 mul.s $f5,$f5,$f0
    g.stf(ADD32(GPR_U32(ctx, 2), 8), ctx->f[1]);                 // 0x2797b8 swc1 $f1,8($v0)
    g.stf(ADD32(GPR_U32(ctx, 2), 0), ctx->f[4]);                 // 0x2797bc swc1 $f4,0($v0)
    g.stf(ADD32(GPR_U32(ctx, 2), 4), ctx->f[5]);                 // 0x2797c0 swc1 $f5,4($v0)
label_2797c4:
    SET_GPR_U64(ctx, 10, GPR_U64(ctx, 11));                      // 0x2797c4 daddu $t2,$t3,$zero
label_2797c8:
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 10) < (int64_t)GPR_S64(ctx, 3)) ? 1 : 0); // 0x2797c8 slt $v0,$t2,$v1
    // 0x2797cc bnez $v0 -> 0x2794b8 (backedge); delay daddu $a0,$v1,$zero both paths
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 3));
    if (GPR_U64(ctx, 2) != 0)
    {
        if (g.backedge(0x2794b8u, 206u))
            return;
        goto label_2794b8;
    }
label_2797d4:
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 6), 8)));      // 0x2797d4 lw $v0,8($a2)
    // 0x2797d8 beqz $v0 -> 0x2798cc; delay sll $v0,$v1,6 runs on both paths
    // and writes the tested register, so test before the delay runs.
    if (GPR_U64(ctx, 2) == 0)
    {
        SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 3), 6));
        goto label_2798cc;
    }
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 3), 6));
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 6), 0x14)));   // 0x2797e0 lw $a0,0x14($a2)
    SET_GPR_S32(ctx, 1, (int32_t)((uint32_t)16256 << 16));        // 0x2797e4 lui $at,0x3F80
    ctx->f[6] = 1.0f;                                              // 0x2797e8 mtc1 $at,$f6: bits 0x3F800000
    SET_GPR_S32(ctx, 5, ADD32(GPR_U32(ctx, 29), 0x30));           // 0x2797ec addiu $a1,$sp,0x30
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 4), GPR_U32(ctx, 2))); // 0x2797f0 addu $v0,$a0,$v0
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 4), 24));             // 0x2797f4 addiu $v1,$a0,0x18
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), 4294967256));     // 0x2797f8 addiu $v0,$v0,-0x28
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 3), 0));                // 0x2797fc lwc1 $f4,0($v1)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 3), 4));                // 0x279800 lwc1 $f1,4($v1)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));                // 0x279804 lwc1 $f0,0($v0)
    ctx->f[3] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));                // 0x279808 lwc1 $f3,4($v0)
    ctx->f[0] = FPU_MUL_S(ctx->f[0], ctx->f[4]);                 // 0x27980c mul.s $f0,$f0,$f4
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 3), 8));                // 0x279810 lwc1 $f4,8($v1)
    ctx->f[3] = FPU_MUL_S(ctx->f[3], ctx->f[1]);                 // 0x279814 mul.s $f3,$f3,$f1
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));                // 0x279818 lwc1 $f2,8($v0)
    ctx->f[1] = 0.0f;                                            // 0x27981c mtc1 $zero,$f1
    ctx->f[2] = FPU_MUL_S(ctx->f[2], ctx->f[4]);                 // 0x279820 mul.s $f2,$f2,$f4
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[3]);                 // 0x279824 add.s $f0,$f0,$f3
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[2]);                 // 0x279828 add.s $f0,$f0,$f2
    ctx->f[1] = std::max(ctx->f[1], ctx->f[0]);                  // 0x27982c max.s $f1,$f1,$f0
    ctx->f[1] = FPU_SUB_S(ctx->f[6], ctx->f[1]);                 // 0x279830 sub.s $f1,$f6,$f1
    ctx->f[2] = FPU_MOV_S(ctx->f[4]);                            // 0x279834 mov.s $f2,$f4
    g.stf(ADD32(GPR_U32(ctx, 4), 0x38), ctx->f[1]);              // 0x279838 swc1 $f1,0x38($a0)
    ctx->f[3] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));                // 0x27983c lwc1 $f3,8($v0)
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 3), 0));                // 0x279840 lwc1 $f4,0($v1)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));                // 0x279844 lwc1 $f1,0($v0)
    ctx->f[3] = FPU_ADD_S(ctx->f[3], ctx->f[2]);                 // 0x279848 add.s $f3,$f3,$f2
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));                // 0x27984c lwc1 $f0,4($v0)
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 3), 4));                // 0x279850 lwc1 $f2,4($v1)
    ctx->f[1] = FPU_ADD_S(ctx->f[1], ctx->f[4]);                 // 0x279854 add.s $f1,$f1,$f4
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[2]);                 // 0x279858 add.s $f0,$f0,$f2
    g.stf(ADD32(GPR_U32(ctx, 5), 0), ctx->f[1]);                 // 0x27985c swc1 $f1,0($a1)
    g.stf(ADD32(GPR_U32(ctx, 29), 0x38), ctx->f[3]);             // 0x279860 swc1 $f3,0x38($sp)
    g.stf(ADD32(GPR_U32(ctx, 29), 0x34), ctx->f[0]);             // 0x279864 swc1 $f0,0x34($sp)
    SET_GPR_U64(ctx, 3, ldl(g, GPR_U64(ctx, 3), ADD32(GPR_U32(ctx, 5), 7)));   // 0x279868 ldl $v1,7($a1)
    SET_GPR_U64(ctx, 3, ldr(g, GPR_U64(ctx, 3), ADD32(GPR_U32(ctx, 5), 0)));   // 0x27986c ldr $v1,0($a1)
    SET_GPR_S32(ctx, 7, g.ld32(ADD32(GPR_U32(ctx, 5), 8)));      // 0x279870 lw $a3,8($a1)
    sdl(g, ADD32(GPR_U32(ctx, 4), 0x2B), GPR_U64(ctx, 3));          // 0x279874 sdl $v1,0x2B($a0)
    sdr(g, ADD32(GPR_U32(ctx, 4), 0x24), GPR_U64(ctx, 3));          // 0x279878 sdr $v1,0x24($a0)
    g.st32(ADD32(GPR_U32(ctx, 4), 0x2C), GPR_U32(ctx, 7));       // 0x27987c sw $a3,0x2C($a0)
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 6), 0x14)));   // 0x279880 lw $v0,0x14($a2)
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), 36));             // 0x279884 addiu $v0,$v0,0x24
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));                // 0x279888 lwc1 $f4,0($v0)
    ctx->f[5] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));                // 0x27988c lwc1 $f5,4($v0)
    ctx->f[0] = FPU_MUL_S(ctx->f[4], ctx->f[4]);                 // 0x279890 mul.s $f0,$f4,$f4
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));                // 0x279894 lwc1 $f1,8($v0)
    ctx->f[2] = FPU_MUL_S(ctx->f[5], ctx->f[5]);                 // 0x279898 mul.s $f2,$f5,$f5
    ctx->f[3] = FPU_MUL_S(ctx->f[1], ctx->f[1]);                 // 0x27989c mul.s $f3,$f1,$f1
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[2]);                 // 0x2798a0 add.s $f0,$f0,$f2
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[3]);                 // 0x2798a4 add.s $f0,$f0,$f3
    ctx->f[6] = FPU_RSQRT_S(ctx->f[6], ctx->f[0]);               // 0x2798b0 rsqrt.s $f6,$f6,$f0 (0x2798a8/ac nop)
    ctx->f[1] = FPU_MUL_S(ctx->f[1], ctx->f[6]);                 // 0x2798b4 mul.s $f1,$f1,$f6
    ctx->f[4] = FPU_MUL_S(ctx->f[4], ctx->f[6]);                 // 0x2798b8 mul.s $f4,$f4,$f6
    ctx->f[5] = FPU_MUL_S(ctx->f[5], ctx->f[6]);                 // 0x2798bc mul.s $f5,$f5,$f6
    g.stf(ADD32(GPR_U32(ctx, 2), 8), ctx->f[1]);                 // 0x2798c0 swc1 $f1,8($v0)
    g.stf(ADD32(GPR_U32(ctx, 2), 0), ctx->f[4]);                 // 0x2798c4 swc1 $f4,0($v0)
    g.stf(ADD32(GPR_U32(ctx, 2), 4), ctx->f[5]);                 // 0x2798c8 swc1 $f5,4($v0)
label_2798cc:
    SET_GPR_S32(ctx, 29, ADD32(GPR_U32(ctx, 29), 64));           // 0x2798d0 jr $ra delay: addiu $sp,$sp,0x40
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x279470, lineInitializeMe, Void);
