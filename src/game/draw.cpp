// GS draw-list bookkeeping (draw module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kDrawCount = 0x4868E4;     // $gp-0x110C: draw-record count, capped at 0x800
constexpr uint32_t kSlotLimit = 0x483EF4;     // $gp-0x3AFC: slot-table limit/count word
constexpr uint32_t kTexPageLimit = 0x4840B0;  // $gp-0x3940: texture page count limit
constexpr uint32_t kGenWord = 0x4844A8;       // $gp-0x3548: generation word stamped into textures
constexpr uint32_t kSlotBase = 0x604200;      // lui 0x60 + addiu 0x4200: draw-record slot base
constexpr uint32_t kTableBase = 0x614200;     // lui 0x61 + 0x4200: per-slot head table base

// drawAddToList(void* rec, int index, _texture* tex, _drawRecord* chain, int flags): carves the
// next draw-record slot at kSlotBase + (((limit<<11 + count) << 4)), stamps count/flags/tex into
// it, links it into the texture's record array (zero-filling 8 words at tex+0x3C and stamping the
// generation word when tex[0x1C] differs), then splices it into `chain` when given (setting bit1 of
// chain[4] or of the slot's own +4), else walks the old link rec[0x20] when flags bit0 is clear and
// inserts after the first node without bit1, else inserts at the head of kTableBase[index].
// Mirrors drawAddToList__FPviP8_textureP11_drawRecordi_0x15eb80 instruction by instruction; the
// resume pcs 0x15ec10/0x15ec18/0x15ec98/0x15ecb8/0x15ece8 skip the entry charge like the switch.
// Plain-branch delay slots run on both paths; beql/bnel delays only when taken.
void drawAddToList(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    const uint32_t countAddr = kDrawCount;                          // addiu $v0,$gp,-0x110C
    const uint32_t mask = 0x0FFFFFFFu;                             // lui 0x0FFF + ori 0xFFFF (28-bit mask)
    switch (ctx->pc)
    {
    case 0x15ec10u:
        goto label_15ec10;
    case 0x15ec18u:
        goto label_15ec18;
    case 0x15ec98u:
        goto label_15ec98;
    case 0x15ecb8u:
        goto label_15ecb8;
    case 0x15ece8u:
        goto label_15ece8;
    default:
        break;
    }
    g.charge(102);
    SET_GPR_S32(ctx, 3, (int32_t)g.ld32(kDrawCount));               // lw $v1,-0x110C($gp): count
    SET_GPR_U64(ctx, 10, GPR_U64(ctx, 4));                          // daddu $t2,$a0,$zero: rec copy
    SET_GPR_U64(ctx, 3, ((int64_t)GPR_S64(ctx, 3) < 2048) ? 1 : 0); // slti $v1,$v1,0x800
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 0));                           // beqz delay: daddu $v0,$zero, always
    if (GPR_U64(ctx, 3) == GPR_U64(ctx, 0))                         // beqz $v1 taken -> jr $ra
    {
        g.ret();
        return;
    }
    SET_GPR_S32(ctx, 3, (int32_t)g.ld32(kSlotLimit));               // lw $v1,-0x3AFC($gp)
    SET_GPR_S32(ctx, 4, (int32_t)g.ld32(countAddr));                // lw $a0,0($v0): count value
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 3), 11));                // sll $v1,$v1,11
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 4))); // addu $v1,$v1,$a0
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 4), 1));        // addiu $a0,$a0,0x1
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 3), 4));                 // sll $v1,$v1,4
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(kSlotBase, GPR_U32(ctx, 3))); // addu $t1,$t1,$v1: slot addr
    g.st32(countAddr, GPR_U32(ctx, 4));                             // beqz delay: sw $a0,0($v0), always
    if (g.arg(2) != 0)                                              // beqz $a2 not taken: texture path
    {
        SET_GPR_ZE32(ctx, 2, g.ld16(g.arg(2) + 4));                 // lhu $v0,0x4($a2): page count
        SET_GPR_S32(ctx, 3, (int32_t)g.ld32(kTexPageLimit));        // lw $v1,-0x3940($gp)
        SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 2) < (int64_t)GPR_S64(ctx, 3)) ? 1 : 0); // slt $v0,$v0,$v1
        if (GPR_U64(ctx, 2) == GPR_U64(ctx, 0))                     // movz $a2,$zero,$v0
            SET_GPR_U64(ctx, 6, GPR_U64(ctx, 0));
    }
label_15ebd4:
    g.st32(GPR_U32(ctx, 9) + 4, g.arg(4));                          // sw $t0,0x4($t1): flags word
    g.st32(GPR_U32(ctx, 9) + 8, g.arg(2));                          // sw $a2,0x8($t1): texture (maybe NULL)
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 10) & mask);                   // and $v0,$t2,$v0: rec low word
    g.st32(GPR_U32(ctx, 9), GPR_U32(ctx, 2));                       // beqz delay: sw $v0,0($t1), always
    if (g.arg(2) == 0)                                              // beqz $a2 taken -> label_15ec50
        goto label_15ec50;
    SET_GPR_S32(ctx, 3, (int32_t)g.ld32(g.arg(2) + 0x1C));          // lw $v1,0x1C($a2): texture generation
    SET_GPR_S32(ctx, 2, (int32_t)g.ld32(kGenWord));                 // lw $v0,-0x3548($gp)
    if (GPR_U64(ctx, 3) != GPR_U64(ctx, 2))                         // bnel $v1,$v0 -> zero-fill path
    {
        SET_GPR_U64(ctx, 4, GPR_U64(ctx, 0));                       // delay: daddu $a0,$zero, taken only
        goto label_15ec10;
    }
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 5), 2));                 // sll $v1,$a1,2
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 6))); // addu $v0,$v1,$a2
    SET_GPR_S32(ctx, 4, (int32_t)g.ld32(GPR_U32(ctx, 2) + 0x20));   // b delay: lw $a0,0x20($v0), always
    goto label_15ec44;
label_15ec10:
    SET_GPR_S32(ctx, 3, 7);                                         // addiu $v1,$zero,0x7
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 6), 0x3C));     // addiu $v0,$a2,0x3C
label_15ec18:
    for (;;)                                                        // zero-fill loop
    {
        SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), -1));   // addiu $v1,$v1,-0x1
        g.st32(GPR_U32(ctx, 2), 0);                                 // sw $zero,0($v0)
        const bool cont = (int64_t)GPR_S64(ctx, 3) >= 0;            // bgez $v1
        SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), -4));   // delay: addiu $v0,$v0,-4, always
        if (!cont)                                                  // bgez not taken -> stamp generation
            break;
        if (g.backedge(0x15ec18, 39))
            return;
    }
    SET_GPR_S32(ctx, 2, (int32_t)g.ld32(kGenWord));                 // lw $v0,-0x3548($gp)
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 5), 2));                 // sll $v1,$a1,2
    g.st32(g.arg(2) + 0x1C, GPR_U32(ctx, 2));                       // sw $v0,0x1C($a2): stamp generation
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 6))); // addu $v0,$v1,$a2
label_15ec44:
    g.st32(GPR_U32(ctx, 2) + 0x20, GPR_U32(ctx, 9));                // b delay: sw $t1,0x20($v0), always
    goto label_15ec54;
label_15ec50:
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 0));                           // daddu $a0,$zero,$zero: no old link
label_15ec54:
    if (g.arg(3) == 0)                                              // beqz $a3 taken -> label_15ec98
        goto label_15ec98;
    SET_GPR_S32(ctx, 3, (int32_t)g.ld32(g.arg(3) + 4));             // lw $v1,0x4($a3)
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) & 2);                       // andi $v0,$v1,0x2
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 0))                         // beql $v0 taken -> set chain bit
    {
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) | 2);                   // delay: ori $v0,$v1,0x2, taken only
        goto label_15ec80;
    }
    SET_GPR_S32(ctx, 2, (int32_t)(g.ld32(GPR_U32(ctx, 9) + 4) | 2)); // ori $v0,$v0,0x2 (slot word)
    g.st32(GPR_U32(ctx, 9) + 4, GPR_U32(ctx, 2));                   // b delay: sw $v0,0x4($t1), always
    goto label_15ec84;
label_15ec80:
    g.st32(g.arg(3) + 4, GPR_U32(ctx, 2));                          // sw $v0,0x4($a3)
label_15ec84:
    SET_GPR_S32(ctx, 3, (int32_t)g.ld32(g.arg(3) + 0xC));           // lw $v1,0xC($a3): old head
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 9));                           // daddu $v0,$t1,$zero
    g.st32(GPR_U32(ctx, 9) + 0xC, GPR_U32(ctx, 3));                 // sw $v1,0xC($t1)
    g.st32(g.arg(3) + 0xC, GPR_U32(ctx, 9));                        // jr delay: sw $t1,0xC($a3), always
    g.ret();                                                        // jr $ra (0x15ec90)
    return;
label_15ec98:
    SET_GPR_S32(ctx, 3, (int32_t)g.ld32(kSlotLimit));               // beqz delay: lw $v1,-0x3AFC($gp), always
    if (GPR_U64(ctx, 4) == GPR_U64(ctx, 0))                         // beqz $a0 taken -> table head
        goto label_15ece8;
    SET_GPR_U64(ctx, 2, (GPR_U64(ctx, 8) ^ 1) & 1);                 // xori/andi: flags bit0 inverted
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 0))                         // beql $v0 taken -> table head
    {
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 9));                       // delay: daddu $v0,$t1, taken only
        goto label_15ecec;
    }
    SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 4) + 4));      // b delay: lw $v0,0x4($a0), always
    goto label_15ecbc;
label_15ecb8:
    SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 4) + 4));      // lw $v0,0x4($a0): walk head / resume
label_15ecbc:
    for (;;)                                                        // old-chain walk
    {
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) & 2);                   // andi $v0,$v0,0x2
        const bool cont = GPR_U64(ctx, 2) != GPR_U64(ctx, 0);       // bnel $v0 taken -> advance
        if (!cont)                                                  // not taken -> insert after $a0
            break;
        SET_GPR_S32(ctx, 4, (int32_t)g.ld32(GPR_U32(ctx, 4) + 0xC)); // delay: lw $a0,0xC($a0), taken only
        if (g.backedge(0x15ecb8, 31))
            return;
    }
    SET_GPR_S32(ctx, 3, (int32_t)g.ld32(GPR_U32(ctx, 4) + 0xC));    // lw $v1,0xC($a0)
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 9));                           // daddu $v0,$t1,$zero
    g.st32(GPR_U32(ctx, 9) + 0xC, GPR_U32(ctx, 3));                 // sw $v1,0xC($t1)
    g.st32(g.arg(4) + 0xC, GPR_U32(ctx, 9));                        // jr delay: sw $t1,0xC($a0), always
    g.ret();                                                        // jr $ra (0x15ece0)
    return;
label_15ece8:
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 9));                           // daddu $v0,$t1,$zero
label_15ecec:
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 3), 3));                 // sll $v1,$v1,3
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 5))); // addu $v1,$v1,$a1
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 3), 2));                 // sll $v1,$v1,2
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(kTableBase - 0x4200, GPR_U32(ctx, 3))); // lui 0x61: 0x610000 base
    SET_GPR_S32(ctx, 5, (int32_t)g.ld32(GPR_U32(ctx, 5) + 0x4200)); // lw $a1,0x4200($a1): slot head
    SET_GPR_S32(ctx, 4, (int32_t)g.ld32(GPR_U32(ctx, 5) + 0xC));    // lw $a0,0xC($a1)
    g.st32(GPR_U32(ctx, 9) + 0xC, GPR_U32(ctx, 4));                 // sw $a0,0xC($t1)
    g.st32(GPR_U32(ctx, 5) + 0xC, GPR_U32(ctx, 9));                 // sw $t1,0xC($a1)
label_15ed10:
    g.ret();                                                        // jr $ra, no delay slot
}

// drawPS(Packet &p, ParticleSystem *ps): 0x185c38-0x18606c. Mechanical conversion of the
// generated code (replay-verified); game-level semantics not independently verified.
// Entry charge 269. Seven loop backedges, target / charge:
//   0x185cf0/45, 0x185d80/33, 0x185eb8/92, 0x185f98/33,
//   0x185fe8/18, 0x185e88/10, 0x185c90/3 (outer: slti $v0,$s1,3).
// Integer-only body; saves/restores $s0-$s7,$fp on the stack frame.
// Returns via jr $ra at 0x186064 (delay: addiu $sp,$sp,0x60); $v0 = ($s1 < 3).
void drawPS(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};

    switch (ctx->pc) {
        case 0x185c90u: goto label_185c90;
        case 0x185cb0u: goto label_185cb0;
        case 0x185cc0u: goto label_185cc0;
        case 0x185cf0u: goto label_185cf0;
        case 0x185d50u: goto label_185d50;
        case 0x185d80u: goto label_185d80;
        case 0x185e88u: goto label_185e88;
        case 0x185eb8u: goto label_185eb8;
        case 0x185ed8u: goto label_185ed8;
        case 0x185f98u: goto label_185f98;
        case 0x185fe8u: goto label_185fe8;
        default: break;
    }

    g.charge(269);

    // 0x185c38: 0x3c025000  lui         $v0, 0x5000
    SET_GPR_S32(ctx, 2, (int32_t)((uint32_t)20480 << 16));
    // 0x185c3c: 0x3c031400  lui         $v1, 0x1400
    SET_GPR_S32(ctx, 3, (int32_t)((uint32_t)5120 << 16));
    // 0x185c40: 0x27bdffa0  addiu       $sp, $sp, -0x60
    SET_GPR_S32(ctx, 29, (int32_t)ADD32(GPR_U32(ctx, 29), 4294967200));
    // 0x185c44: 0x34420002  ori         $v0, $v0, 0x2
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) | (uint64_t)(uint16_t)2);
    // 0x185c48: 0x34630022  ori         $v1, $v1, 0x22
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) | (uint64_t)(uint16_t)34);
    // 0x185c4c: 0xffb00010  sd          $s0, 0x10($sp)
    WRITE64(ADD32(GPR_U32(ctx, 29), 16), GPR_U64(ctx, 16));
    // 0x185c50: 0xffb20020  sd          $s2, 0x20($sp)
    WRITE64(ADD32(GPR_U32(ctx, 29), 32), GPR_U64(ctx, 18));
    // 0x185c54: 0x80502d  daddu       $t2, $a0, $zero
    SET_GPR_U64(ctx, 10, (uint64_t)GPR_U64(ctx, 4) + (uint64_t)GPR_U64(ctx, 0));
    // 0x185c58: 0xffb40030  sd          $s4, 0x30($sp)
    WRITE64(ADD32(GPR_U32(ctx, 29), 48), GPR_U64(ctx, 20));
    // 0x185c5c: 0xffb50038  sd          $s5, 0x38($sp)
    WRITE64(ADD32(GPR_U32(ctx, 29), 56), GPR_U64(ctx, 21));
    // 0x185c60: 0xffb60040  sd          $s6, 0x40($sp)
    WRITE64(ADD32(GPR_U32(ctx, 29), 64), GPR_U64(ctx, 22));
    // 0x185c64: 0xffb70048  sd          $s7, 0x48($sp)
    WRITE64(ADD32(GPR_U32(ctx, 29), 72), GPR_U64(ctx, 23));
    // 0x185c68: 0xffbe0050  sd          $fp, 0x50($sp)
    WRITE64(ADD32(GPR_U32(ctx, 29), 80), GPR_U64(ctx, 30));
    // 0x185c6c: 0xafa50000  sw          $a1, 0x0($sp)
    WRITE32(ADD32(GPR_U32(ctx, 29), 0), GPR_U32(ctx, 5));
    // 0x185c70: 0xafa20004  sw          $v0, 0x4($sp)
    WRITE32(ADD32(GPR_U32(ctx, 29), 4), GPR_U32(ctx, 2));
    // 0x185c74: 0xafa30008  sw          $v1, 0x8($sp)
    WRITE32(ADD32(GPR_U32(ctx, 29), 8), GPR_U32(ctx, 3));
    // 0x185c78: 0xffb10018  sd          $s1, 0x18($sp)
    WRITE64(ADD32(GPR_U32(ctx, 29), 24), GPR_U64(ctx, 17));
    // 0x185c7c: 0x882d  daddu       $s1, $zero, $zero
    SET_GPR_U64(ctx, 17, (uint64_t)GPR_U64(ctx, 0) + (uint64_t)GPR_U64(ctx, 0));
    // 0x185c80: 0xffb30028  sd          $s3, 0x28($sp)
    WRITE64(ADD32(GPR_U32(ctx, 29), 40), GPR_U64(ctx, 19));
    // 0x185c84: 0x3c131000  lui         $s3, 0x1000
    SET_GPR_S32(ctx, 19, (int32_t)((uint32_t)4096 << 16));
    // 0x185c88: 0x24020001  addiu       $v0, $zero, 0x1
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 0), 1));
    // 0x185c8c: 0x0  nop
    // NOP
label_185c90:
    // 0x185c90: 0x1222000b  beq         $s1, $v0, . + 4 + (0xB << 2)
    {
        const bool branch_taken_0x185c90 = (GPR_U64(ctx, 17) == GPR_U64(ctx, 2));
        // 0x185c94: 0x2a220002  slti        $v0, $s1, 0x2 (Delay Slot)
        SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 17) < (int64_t)(int32_t)2) ? 1 : 0);
        if (branch_taken_0x185c90) {
            goto label_185cc0;
        }
    }
    // 0x185c98: 0x10400005  beqz        $v0, . + 4 + (0x5 << 2)
    {
        const bool branch_taken_0x185c98 = (GPR_U64(ctx, 2) == GPR_U64(ctx, 0));
        // 0x185c9c: 0x24020002  addiu       $v0, $zero, 0x2 (Delay Slot)
        SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 0), 2));
        if (branch_taken_0x185c98) {
            goto label_185cb0;
        }
    }
    // 0x185ca0: 0x1220002b  beqz        $s1, . + 4 + (0x2B << 2)
    {
        const bool branch_taken_0x185ca0 = (GPR_U64(ctx, 17) == GPR_U64(ctx, 0));
        // 0x185ca4: 0x8fa30000  lw          $v1, 0x0($sp) (Delay Slot)
        SET_GPR_S32(ctx, 3, (int32_t)READ32(ADD32(GPR_U32(ctx, 29), 0)));
        if (branch_taken_0x185ca0) {
            goto label_185d50;
        }
    }
    // 0x185ca8: 0x1000006d  b           . + 4 + (0x6D << 2)
    {
        const bool branch_taken_0x185ca8 = (GPR_U64(ctx, 0) == GPR_U64(ctx, 0));
        // 0x185cac: 0x3c121400  lui         $s2, 0x1400 (Delay Slot)
        SET_GPR_S32(ctx, 18, (int32_t)((uint32_t)5120 << 16));
        if (branch_taken_0x185ca8) {
            goto label_185e60;
        }
    }
label_185cb0:
    // 0x185cb0: 0x1222005b  beq         $s1, $v0, . + 4 + (0x5B << 2)
    {
        const bool branch_taken_0x185cb0 = (GPR_U64(ctx, 17) == GPR_U64(ctx, 2));
        // 0x185cb4: 0x8fa30000  lw          $v1, 0x0($sp) (Delay Slot)
        SET_GPR_S32(ctx, 3, (int32_t)READ32(ADD32(GPR_U32(ctx, 29), 0)));
        if (branch_taken_0x185cb0) {
            goto label_185e20;
        }
    }
    // 0x185cb8: 0x10000069  b           . + 4 + (0x69 << 2)
    {
        const bool branch_taken_0x185cb8 = (GPR_U64(ctx, 0) == GPR_U64(ctx, 0));
        // 0x185cbc: 0x3c121400  lui         $s2, 0x1400 (Delay Slot)
        SET_GPR_S32(ctx, 18, (int32_t)((uint32_t)5120 << 16));
        if (branch_taken_0x185cb8) {
            goto label_185e60;
        }
    }
label_185cc0:
    // 0x185cc0: 0x8d420000  lw          $v0, 0x0($t2)
    SET_GPR_S32(ctx, 2, (int32_t)READ32(ADD32(GPR_U32(ctx, 10), 0)));
    // 0x185cc4: 0x3c051100  lui         $a1, 0x1100
    SET_GPR_S32(ctx, 5, (int32_t)((uint32_t)4352 << 16));
    // 0x185cc8: 0x2444000c  addiu       $a0, $v0, 0xC
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 2), 12));
    // 0x185ccc: 0xad420004  sw          $v0, 0x4($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 4), GPR_U32(ctx, 2));
    // 0x185cd0: 0x80482d  daddu       $t1, $a0, $zero
    SET_GPR_U64(ctx, 9, (uint64_t)GPR_U64(ctx, 4) + (uint64_t)GPR_U64(ctx, 0));
    // 0x185cd4: 0xac450008  sw          $a1, 0x8($v0)
    WRITE32(ADD32(GPR_U32(ctx, 2), 8), GPR_U32(ctx, 5));
    // 0x185cd8: 0x3123000f  andi        $v1, $t1, 0xF
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 9) & (uint64_t)(uint16_t)15);
    // 0x185cdc: 0x2402000c  addiu       $v0, $zero, 0xC
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 0), 12));
    // 0x185ce0: 0x1062000a  beq         $v1, $v0, . + 4 + (0xA << 2)
    {
        const bool branch_taken_0x185ce0 = (GPR_U64(ctx, 3) == GPR_U64(ctx, 2));
        // 0x185ce4: 0xad440000  sw          $a0, 0x0($t2) (Delay Slot)
        WRITE32(ADD32(GPR_U32(ctx, 10), 0), GPR_U32(ctx, 4));
        if (branch_taken_0x185ce0) {
            goto label_185d0c;
        }
    }
    // 0x185ce8: 0x2403000c  addiu       $v1, $zero, 0xC
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 0), 12));
    // 0x185cec: 0xa1200000  sb          $zero, 0x0($t1)
    WRITE8(ADD32(GPR_U32(ctx, 9), 0), (uint8_t)GPR_U32(ctx, 0));
label_185cf0:
    // 0x185cf0: 0x25290001  addiu       $t1, $t1, 0x1
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 9), 1));
    // 0x185cf4: 0x3122000f  andi        $v0, $t1, 0xF
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 9) & (uint64_t)(uint16_t)15);
    // 0x185cf8: 0x0  nop
    // NOP
    // 0x185cfc: 0x0  nop
    // NOP
    // 0x185d00: 0x0  nop
    // NOP
    // 0x185d04: 0x5443fffa  bnel        $v0, $v1, . + 4 + (-0x6 << 2)
    {
        const bool branch_taken_0x185d04 = (GPR_U64(ctx, 2) != GPR_U64(ctx, 3));
        if (branch_taken_0x185d04) {
            // 0x185d08: 0xa1200000  sb          $zero, 0x0($t1) (Delay Slot)
            WRITE8(ADD32(GPR_U32(ctx, 9), 0), (uint8_t)GPR_U32(ctx, 0));
            if (g.backedge(0x185CF0u, 45u))
                return;
            goto label_185cf0;
        }
    }
label_185d0c:
    // 0x185d0c: 0x25250004  addiu       $a1, $t1, 0x4
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 9), 4));
    // 0x185d10: 0x8d480004  lw          $t0, 0x4($t2)
    SET_GPR_S32(ctx, 8, (int32_t)READ32(ADD32(GPR_U32(ctx, 10), 4)));
    // 0x185d14: 0x25260014  addiu       $a2, $t1, 0x14
    SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 9), 20));
    // 0x185d18: 0x24040048  addiu       $a0, $zero, 0x48
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 0), 72));
    // 0x185d1c: 0x3c031000  lui         $v1, 0x1000
    SET_GPR_S32(ctx, 3, (int32_t)((uint32_t)4096 << 16));
    // 0x185d20: 0x3183c  dsll32      $v1, $v1, 0
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) << (32 + 0));
    // 0x185d24: 0x34638000  ori         $v1, $v1, 0x8000
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) | (uint64_t)(uint16_t)32768);
    // 0x185d28: 0x2402000e  addiu       $v0, $zero, 0xE
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 0), 14));
    // 0x185d2c: 0xfca30000  sd          $v1, 0x0($a1)
    WRITE64(ADD32(GPR_U32(ctx, 5), 0), GPR_U64(ctx, 3));
    // 0x185d30: 0x25270024  addiu       $a3, $t1, 0x24
    SET_GPR_S32(ctx, 7, (int32_t)ADD32(GPR_U32(ctx, 9), 36));
    // 0x185d34: 0xfca20008  sd          $v0, 0x8($a1)
    WRITE64(ADD32(GPR_U32(ctx, 5), 8), GPR_U64(ctx, 2));
    // 0x185d38: 0xe51023  subu        $v0, $a3, $a1
    SET_GPR_S32(ctx, 2, (int32_t)SUB32(GPR_U32(ctx, 7), GPR_U32(ctx, 5)));
    // 0x185d3c: 0xfcc40000  sd          $a0, 0x0($a2)
    WRITE64(ADD32(GPR_U32(ctx, 6), 0), GPR_U64(ctx, 4));
    // 0x185d40: 0x24040042  addiu       $a0, $zero, 0x42
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 0), 66));
    // 0x185d44: 0xfcc40008  sd          $a0, 0x8($a2)
    WRITE64(ADD32(GPR_U32(ctx, 6), 8), GPR_U64(ctx, 4));
    // 0x185d48: 0x10000024  b           . + 4 + (0x24 << 2)
    {
        const bool branch_taken_0x185d48 = (GPR_U64(ctx, 0) == GPR_U64(ctx, 0));
        // 0x185d4c: 0xe81823  subu        $v1, $a3, $t0 (Delay Slot)
        SET_GPR_S32(ctx, 3, (int32_t)SUB32(GPR_U32(ctx, 7), GPR_U32(ctx, 8)));
        if (branch_taken_0x185d48) {
            goto label_185ddc;
        }
    }
label_185d50:
    // 0x185d50: 0x8d420000  lw          $v0, 0x0($t2)
    SET_GPR_S32(ctx, 2, (int32_t)READ32(ADD32(GPR_U32(ctx, 10), 0)));
    // 0x185d54: 0x3c031100  lui         $v1, 0x1100
    SET_GPR_S32(ctx, 3, (int32_t)((uint32_t)4352 << 16));
    // 0x185d58: 0x2444000c  addiu       $a0, $v0, 0xC
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 2), 12));
    // 0x185d5c: 0xac430008  sw          $v1, 0x8($v0)
    WRITE32(ADD32(GPR_U32(ctx, 2), 8), GPR_U32(ctx, 3));
    // 0x185d60: 0x80482d  daddu       $t1, $a0, $zero
    SET_GPR_U64(ctx, 9, (uint64_t)GPR_U64(ctx, 4) + (uint64_t)GPR_U64(ctx, 0));
    // 0x185d64: 0xad440000  sw          $a0, 0x0($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 0), GPR_U32(ctx, 4));
    // 0x185d68: 0x3123000f  andi        $v1, $t1, 0xF
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 9) & (uint64_t)(uint16_t)15);
    // 0x185d6c: 0x2404000c  addiu       $a0, $zero, 0xC
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 0), 12));
    // 0x185d70: 0x1064000a  beq         $v1, $a0, . + 4 + (0xA << 2)
    {
        const bool branch_taken_0x185d70 = (GPR_U64(ctx, 3) == GPR_U64(ctx, 4));
        // 0x185d74: 0xad420004  sw          $v0, 0x4($t2) (Delay Slot)
        WRITE32(ADD32(GPR_U32(ctx, 10), 4), GPR_U32(ctx, 2));
        if (branch_taken_0x185d70) {
            goto label_185d9c;
        }
    }
    // 0x185d78: 0x2403000c  addiu       $v1, $zero, 0xC
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 0), 12));
    // 0x185d7c: 0xa1200000  sb          $zero, 0x0($t1)
    WRITE8(ADD32(GPR_U32(ctx, 9), 0), (uint8_t)GPR_U32(ctx, 0));
label_185d80:
    // 0x185d80: 0x25290001  addiu       $t1, $t1, 0x1
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 9), 1));
    // 0x185d84: 0x3122000f  andi        $v0, $t1, 0xF
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 9) & (uint64_t)(uint16_t)15);
    // 0x185d88: 0x0  nop
    // NOP
    // 0x185d8c: 0x0  nop
    // NOP
    // 0x185d90: 0x0  nop
    // NOP
    // 0x185d94: 0x5443fffa  bnel        $v0, $v1, . + 4 + (-0x6 << 2)
    {
        const bool branch_taken_0x185d94 = (GPR_U64(ctx, 2) != GPR_U64(ctx, 3));
        if (branch_taken_0x185d94) {
            // 0x185d98: 0xa1200000  sb          $zero, 0x0($t1) (Delay Slot)
            WRITE8(ADD32(GPR_U32(ctx, 9), 0), (uint8_t)GPR_U32(ctx, 0));
            if (g.backedge(0x185D80u, 33u))
                return;
            goto label_185d80;
        }
    }
label_185d9c:
    // 0x185d9c: 0x25250004  addiu       $a1, $t1, 0x4
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 9), 4));
    // 0x185da0: 0x8d480004  lw          $t0, 0x4($t2)
    SET_GPR_S32(ctx, 8, (int32_t)READ32(ADD32(GPR_U32(ctx, 10), 4)));
    // 0x185da4: 0x25260014  addiu       $a2, $t1, 0x14
    SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 9), 20));
    // 0x185da8: 0x24040044  addiu       $a0, $zero, 0x44
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 0), 68));
    // 0x185dac: 0x3c021000  lui         $v0, 0x1000
    SET_GPR_S32(ctx, 2, (int32_t)((uint32_t)4096 << 16));
    // 0x185db0: 0x2103c  dsll32      $v0, $v0, 0
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) << (32 + 0));
    // 0x185db4: 0x34428000  ori         $v0, $v0, 0x8000
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) | (uint64_t)(uint16_t)32768);
    // 0x185db8: 0x2403000e  addiu       $v1, $zero, 0xE
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 0), 14));
    // 0x185dbc: 0xfca20000  sd          $v0, 0x0($a1)
    WRITE64(ADD32(GPR_U32(ctx, 5), 0), GPR_U64(ctx, 2));
    // 0x185dc0: 0x25270024  addiu       $a3, $t1, 0x24
    SET_GPR_S32(ctx, 7, (int32_t)ADD32(GPR_U32(ctx, 9), 36));
    // 0x185dc4: 0xfca30008  sd          $v1, 0x8($a1)
    WRITE64(ADD32(GPR_U32(ctx, 5), 8), GPR_U64(ctx, 3));
    // 0x185dc8: 0xe81823  subu        $v1, $a3, $t0
    SET_GPR_S32(ctx, 3, (int32_t)SUB32(GPR_U32(ctx, 7), GPR_U32(ctx, 8)));
    // 0x185dcc: 0xfcc40000  sd          $a0, 0x0($a2)
    WRITE64(ADD32(GPR_U32(ctx, 6), 0), GPR_U64(ctx, 4));
    // 0x185dd0: 0x24040042  addiu       $a0, $zero, 0x42
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 0), 66));
    // 0x185dd4: 0xfcc40008  sd          $a0, 0x8($a2)
    WRITE64(ADD32(GPR_U32(ctx, 6), 8), GPR_U64(ctx, 4));
    // 0x185dd8: 0xe51023  subu        $v0, $a3, $a1
    SET_GPR_S32(ctx, 2, (int32_t)SUB32(GPR_U32(ctx, 7), GPR_U32(ctx, 5)));
label_185ddc:
    // 0x185ddc: 0x210c3  sra         $v0, $v0, 3
    SET_GPR_S32(ctx, 2, SRA32(GPR_S32(ctx, 2), 3));
    // 0x185de0: 0x318c3  sra         $v1, $v1, 3
    SET_GPR_S32(ctx, 3, SRA32(GPR_S32(ctx, 3), 3));
    // 0x185de4: 0xdca40000  ld          $a0, 0x0($a1)
    SET_GPR_U64(ctx, 4, READ64(ADD32(GPR_U32(ctx, 5), 0)));
    // 0x185de8: 0x2442fffe  addiu       $v0, $v0, -0x2
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 4294967294));
    // 0x185dec: 0x2463fffe  addiu       $v1, $v1, -0x2
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), 4294967294));
    // 0x185df0: 0x21043  sra         $v0, $v0, 1
    SET_GPR_S32(ctx, 2, SRA32(GPR_S32(ctx, 2), 1));
    // 0x185df4: 0x31843  sra         $v1, $v1, 1
    SET_GPR_S32(ctx, 3, SRA32(GPR_S32(ctx, 3), 1));
    // 0x185df8: 0x442025  or          $a0, $v0, $a0
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 2) | GPR_U64(ctx, 4));
    // 0x185dfc: 0x731825  or          $v1, $v1, $s3
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) | GPR_U64(ctx, 19));
    // 0x185e00: 0xfca40000  sd          $a0, 0x0($a1)
    WRITE64(ADD32(GPR_U32(ctx, 5), 0), GPR_U64(ctx, 4));
    // 0x185e04: 0xfd030000  sd          $v1, 0x0($t0)
    WRITE64(ADD32(GPR_U32(ctx, 8), 0), GPR_U64(ctx, 3));
    // 0x185e08: 0x8fa20004  lw          $v0, 0x4($sp)
    SET_GPR_S32(ctx, 2, (int32_t)READ32(ADD32(GPR_U32(ctx, 29), 4)));
    // 0x185e0c: 0xad450008  sw          $a1, 0x8($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 8), GPR_U32(ctx, 5));
    // 0x185e10: 0xad220000  sw          $v0, 0x0($t1)
    WRITE32(ADD32(GPR_U32(ctx, 9), 0), GPR_U32(ctx, 2));
    // 0x185e14: 0x10000010  b           . + 4 + (0x10 << 2)
    {
        const bool branch_taken_0x185e14 = (GPR_U64(ctx, 0) == GPR_U64(ctx, 0));
        // 0x185e18: 0xad470000  sw          $a3, 0x0($t2) (Delay Slot)
        WRITE32(ADD32(GPR_U32(ctx, 10), 0), GPR_U32(ctx, 7));
        if (branch_taken_0x185e14) {
            goto label_185e58;
        }
    }
    // 0x185e1c: 0x0  nop
    // NOP
label_185e20:
    // 0x185e20: 0x8d420000  lw          $v0, 0x0($t2)
    SET_GPR_S32(ctx, 2, (int32_t)READ32(ADD32(GPR_U32(ctx, 10), 0)));
    // 0x185e24: 0x24440010  addiu       $a0, $v0, 0x10
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 2), 16));
    // 0x185e28: 0xad420004  sw          $v0, 0x4($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 4), GPR_U32(ctx, 2));
    // 0x185e2c: 0x821823  subu        $v1, $a0, $v0
    SET_GPR_S32(ctx, 3, (int32_t)SUB32(GPR_U32(ctx, 4), GPR_U32(ctx, 2)));
    // 0x185e30: 0x318c3  sra         $v1, $v1, 3
    SET_GPR_S32(ctx, 3, SRA32(GPR_S32(ctx, 3), 3));
    // 0x185e34: 0x8fa50008  lw          $a1, 0x8($sp)
    SET_GPR_S32(ctx, 5, (int32_t)READ32(ADD32(GPR_U32(ctx, 29), 8)));
    // 0x185e38: 0x2463fffe  addiu       $v1, $v1, -0x2
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), 4294967294));
    // 0x185e3c: 0xad440000  sw          $a0, 0x0($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 0), GPR_U32(ctx, 4));
    // 0x185e40: 0x31843  sra         $v1, $v1, 1
    SET_GPR_S32(ctx, 3, SRA32(GPR_S32(ctx, 3), 1));
    // 0x185e44: 0xac450008  sw          $a1, 0x8($v0)
    WRITE32(ADD32(GPR_U32(ctx, 2), 8), GPR_U32(ctx, 5));
    // 0x185e48: 0x731825  or          $v1, $v1, $s3
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) | GPR_U64(ctx, 19));
    // 0x185e4c: 0x3c051100  lui         $a1, 0x1100
    SET_GPR_S32(ctx, 5, (int32_t)((uint32_t)4352 << 16));
    // 0x185e50: 0xac45000c  sw          $a1, 0xC($v0)
    WRITE32(ADD32(GPR_U32(ctx, 2), 12), GPR_U32(ctx, 5));
    // 0x185e54: 0xfc430000  sd          $v1, 0x0($v0)
    WRITE64(ADD32(GPR_U32(ctx, 2), 0), GPR_U64(ctx, 3));
label_185e58:
    // 0x185e58: 0x8fa30000  lw          $v1, 0x0($sp)
    SET_GPR_S32(ctx, 3, (int32_t)READ32(ADD32(GPR_U32(ctx, 29), 0)));
    // 0x185e5c: 0x3c121400  lui         $s2, 0x1400
    SET_GPR_S32(ctx, 18, (int32_t)((uint32_t)5120 << 16));
label_185e60:
    // 0x185e60: 0x111180  sll         $v0, $s1, 6
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 17), 6));
    // 0x185e64: 0x36520017  ori         $s2, $s2, 0x17
    SET_GPR_U64(ctx, 18, GPR_U64(ctx, 18) | (uint64_t)(uint16_t)23);
    // 0x185e68: 0x435821  addu        $t3, $v0, $v1
    SET_GPR_S32(ctx, 11, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 3)));
    // 0x185e6c: 0x3c1e0078  lui         $fp, 0x78
    SET_GPR_S32(ctx, 30, (int32_t)((uint32_t)120 << 16));
    // 0x185e70: 0x3c170070  lui         $s7, 0x70
    SET_GPR_S32(ctx, 23, (int32_t)((uint32_t)112 << 16));
    // 0x185e74: 0x2416001f  addiu       $s6, $zero, 0x1F
    SET_GPR_S32(ctx, 22, (int32_t)ADD32(GPR_U32(ctx, 0), 31));
    // 0x185e78: 0x2415001e  addiu       $s5, $zero, 0x1E
    SET_GPR_S32(ctx, 21, (int32_t)ADD32(GPR_U32(ctx, 0), 30));
    // 0x185e7c: 0x3c146000  lui         $s4, 0x6000
    SET_GPR_S32(ctx, 20, (int32_t)((uint32_t)24576 << 16));
    // 0x185e80: 0x24100003  addiu       $s0, $zero, 0x3
    SET_GPR_S32(ctx, 16, (int32_t)ADD32(GPR_U32(ctx, 0), 3));
    // 0x185e84: 0x0  nop
    // NOP
label_185e88:
    // 0x185e88: 0x8d680000  lw          $t0, 0x0($t3)
    SET_GPR_S32(ctx, 8, (int32_t)READ32(ADD32(GPR_U32(ctx, 11), 0)));
    // 0x185e8c: 0x11000065  beqz        $t0, . + 4 + (0x65 << 2)
    {
        const bool branch_taken_0x185e8c = (GPR_U64(ctx, 8) == GPR_U64(ctx, 0));
        // 0x185e90: 0x100302d  daddu       $a2, $t0, $zero (Delay Slot)
        SET_GPR_U64(ctx, 6, (uint64_t)GPR_U64(ctx, 8) + (uint64_t)GPR_U64(ctx, 0));
        if (branch_taken_0x185e8c) {
            goto label_186024;
        }
    }
    // 0x185e94: 0x8d64000c  lw          $a0, 0xC($t3)
    SET_GPR_S32(ctx, 4, (int32_t)READ32(ADD32(GPR_U32(ctx, 11), 12)));
    // 0x185e98: 0x8d690004  lw          $t1, 0x4($t3)
    SET_GPR_S32(ctx, 9, (int32_t)READ32(ADD32(GPR_U32(ctx, 11), 4)));
    // 0x185e9c: 0x240cffe0  addiu       $t4, $zero, -0x20
    SET_GPR_S32(ctx, 12, (int32_t)ADD32(GPR_U32(ctx, 0), 4294967264));
    // 0x185ea0: 0x8d6e0008  lw          $t6, 0x8($t3)
    SET_GPR_S32(ctx, 14, (int32_t)READ32(ADD32(GPR_U32(ctx, 11), 8)));
    // 0x185ea4: 0x248d001e  addiu       $t5, $a0, 0x1E
    SET_GPR_S32(ctx, 13, (int32_t)ADD32(GPR_U32(ctx, 4), 30));
    // 0x185ea8: 0x27d90080  addiu       $t9, $fp, 0x80
    SET_GPR_S32(ctx, 25, (int32_t)ADD32(GPR_U32(ctx, 30), 128));
    // 0x185eac: 0x26f80080  addiu       $t8, $s7, 0x80
    SET_GPR_S32(ctx, 24, (int32_t)ADD32(GPR_U32(ctx, 23), 128));
    // 0x185eb0: 0x3c0f3000  lui         $t7, 0x3000
    SET_GPR_S32(ctx, 15, (int32_t)((uint32_t)12288 << 16));
    // 0x185eb4: 0x0  nop
    // NOP
label_185eb8:
    // 0x185eb8: 0xc81026  xor         $v0, $a2, $t0
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 6) ^ GPR_U64(ctx, 8));
    // 0x185ebc: 0x282d  daddu       $a1, $zero, $zero
    SET_GPR_U64(ctx, 5, (uint64_t)GPR_U64(ctx, 0) + (uint64_t)GPR_U64(ctx, 0));
    // 0x185ec0: 0x1c2280a  movz        $a1, $t6, $v0
    if (GPR_U64(ctx, 2) == 0) SET_GPR_U64(ctx, 5, GPR_U64(ctx, 14));
    // 0x185ec4: 0x14c90004  bne         $a2, $t1, . + 4 + (0x4 << 2)
    {
        const bool branch_taken_0x185ec4 = (GPR_U64(ctx, 6) != GPR_U64(ctx, 9));
        // 0x185ec8: 0xac2824  and         $a1, $a1, $t4 (Delay Slot)
        SET_GPR_U64(ctx, 5, GPR_U64(ctx, 5) & GPR_U64(ctx, 12));
        if (branch_taken_0x185ec4) {
            goto label_185ed8;
        }
    }
    // 0x185ecc: 0x1ac1824  and         $v1, $t5, $t4
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 13) & GPR_U64(ctx, 12));
    // 0x185ed0: 0x10000002  b           . + 4 + (0x2 << 2)
    {
        const bool branch_taken_0x185ed0 = (GPR_U64(ctx, 0) == GPR_U64(ctx, 0));
        // 0x185ed4: 0x2463ffff  addiu       $v1, $v1, -0x1 (Delay Slot)
        SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), 4294967295));
        if (branch_taken_0x185ed0) {
            goto label_185edc;
        }
    }
label_185ed8:
    // 0x185ed8: 0x24030100  addiu       $v1, $zero, 0x100
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 0), 256));
label_185edc:
    // 0x185edc: 0xd91023  subu        $v0, $a2, $t9
    SET_GPR_S32(ctx, 2, (int32_t)SUB32(GPR_U32(ctx, 6), GPR_U32(ctx, 25)));
    // 0x185ee0: 0x8d470000  lw          $a3, 0x0($t2)
    SET_GPR_S32(ctx, 7, (int32_t)READ32(ADD32(GPR_U32(ctx, 10), 0)));
    // 0x185ee4: 0x21180  sll         $v0, $v0, 6
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 2), 6));
    // 0x185ee8: 0x651823  subu        $v1, $v1, $a1
    SET_GPR_S32(ctx, 3, (int32_t)SUB32(GPR_U32(ctx, 3), GPR_U32(ctx, 5)));
    // 0x185eec: 0x451021  addu        $v0, $v0, $a1
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 5)));
    // 0x185ef0: 0x24e50010  addiu       $a1, $a3, 0x10
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 7), 16));
    // 0x185ef4: 0x21100  sll         $v0, $v0, 4
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 2), 4));
    // 0x185ef8: 0xfce00008  sd          $zero, 0x8($a3)
    WRITE64(ADD32(GPR_U32(ctx, 7), 8), GPR_U64(ctx, 0));
    // 0x185efc: 0x581021  addu        $v0, $v0, $t8
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 24)));
    // 0x185f00: 0xad470004  sw          $a3, 0x4($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 4), GPR_U32(ctx, 7));
    // 0x185f04: 0x2103c  dsll32      $v0, $v0, 0
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) << (32 + 0));
    // 0x185f08: 0xad450000  sw          $a1, 0x0($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 0), GPR_U32(ctx, 5));
    // 0x185f0c: 0x431025  or          $v0, $v0, $v1
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) | GPR_U64(ctx, 3));
    // 0x185f10: 0x4f1025  or          $v0, $v0, $t7
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) | GPR_U64(ctx, 15));
    // 0x185f14: 0x10c90004  beq         $a2, $t1, . + 4 + (0x4 << 2)
    {
        const bool branch_taken_0x185f14 = (GPR_U64(ctx, 6) == GPR_U64(ctx, 9));
        // 0x185f18: 0xfce20000  sd          $v0, 0x0($a3) (Delay Slot)
        WRITE64(ADD32(GPR_U32(ctx, 7), 0), GPR_U64(ctx, 2));
        if (branch_taken_0x185f14) {
            goto label_185f28;
        }
    }
    // 0x185f1c: 0x1000ffe6  b           . + 4 + (-0x1A << 2)
    {
        const bool branch_taken_0x185f1c = (GPR_U64(ctx, 0) == GPR_U64(ctx, 0));
        // 0x185f20: 0x8cc60000  lw          $a2, 0x0($a2) (Delay Slot)
        SET_GPR_S32(ctx, 6, (int32_t)READ32(ADD32(GPR_U32(ctx, 6), 0)));
        if (branch_taken_0x185f1c) {
            if (g.backedge(0x185EB8u, 92u))
                return;
            goto label_185eb8;
        }
    }
    // 0x185f24: 0x0  nop
    // NOP
label_185f28:
    // 0x185f28: 0x3082001f  andi        $v0, $a0, 0x1F
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 4) & (uint64_t)(uint16_t)31);
    // 0x185f2c: 0x24e90018  addiu       $t1, $a3, 0x18
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 7), 24));
    // 0x185f30: 0x2c24023  subu        $t0, $s6, $v0
    SET_GPR_S32(ctx, 8, (int32_t)SUB32(GPR_U32(ctx, 22), GPR_U32(ctx, 2)));
    // 0x185f34: 0xad450004  sw          $a1, 0x4($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 4), GPR_U32(ctx, 5));
    // 0x185f38: 0x2902001e  slti        $v0, $t0, 0x1E
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 8) < (int64_t)(int32_t)30) ? 1 : 0);
    // 0x185f3c: 0x1040001e  beqz        $v0, . + 4 + (0x1E << 2)
    {
        const bool branch_taken_0x185f3c = (GPR_U64(ctx, 2) == GPR_U64(ctx, 0));
        // 0x185f40: 0xad490000  sw          $t1, 0x0($t2) (Delay Slot)
        WRITE32(ADD32(GPR_U32(ctx, 10), 0), GPR_U32(ctx, 9));
        if (branch_taken_0x185f3c) {
            goto label_185fb8;
        }
    }
    // 0x185f44: 0x2484fffe  addiu       $a0, $a0, -0x2
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 4), 4294967294));
    // 0x185f48: 0x2a81023  subu        $v0, $s5, $t0
    SET_GPR_S32(ctx, 2, (int32_t)SUB32(GPR_U32(ctx, 21), GPR_U32(ctx, 8)));
    // 0x185f4c: 0x21040  sll         $v0, $v0, 1
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 2), 1));
    // 0x185f50: 0x42143  sra         $a0, $a0, 5
    SET_GPR_S32(ctx, 4, SRA32(GPR_S32(ctx, 4), 5));
    // 0x185f54: 0x24460240  addiu       $a2, $v0, 0x240
    SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 2), 576));
    // 0x185f58: 0x24420080  addiu       $v0, $v0, 0x80
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 128));
    // 0x185f5c: 0x30840001  andi        $a0, $a0, 0x1
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 4) & (uint64_t)(uint16_t)1);
    // 0x185f60: 0x3c030200  lui         $v1, 0x200
    SET_GPR_S32(ctx, 3, (int32_t)((uint32_t)512 << 16));
    // 0x185f64: 0x82c40  sll         $a1, $t0, 17
    SET_GPR_S32(ctx, 5, (int32_t)SLL32(GPR_U32(ctx, 8), 17));
    // 0x185f68: 0xc4100a  movz        $v0, $a2, $a0
    if (GPR_U64(ctx, 4) == 0) SET_GPR_U64(ctx, 2, GPR_U64(ctx, 6));
    // 0x185f6c: 0xa32825  or          $a1, $a1, $v1
    SET_GPR_U64(ctx, 5, GPR_U64(ctx, 5) | GPR_U64(ctx, 3));
    // 0x185f70: 0x3c030c00  lui         $v1, 0xC00
    SET_GPR_S32(ctx, 3, (int32_t)((uint32_t)3072 << 16));
    // 0x185f74: 0x541025  or          $v0, $v0, $s4
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) | GPR_U64(ctx, 20));
    // 0x185f78: 0x451025  or          $v0, $v0, $a1
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) | GPR_U64(ctx, 5));
    // 0x185f7c: 0x82840  sll         $a1, $t0, 1
    SET_GPR_S32(ctx, 5, (int32_t)SLL32(GPR_U32(ctx, 8), 1));
    // 0x185f80: 0x431025  or          $v0, $v0, $v1
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) | GPR_U64(ctx, 3));
    // 0x185f84: 0x24e3001c  addiu       $v1, $a3, 0x1C
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 7), 28));
    // 0x185f88: 0xad220000  sw          $v0, 0x0($t1)
    WRITE32(ADD32(GPR_U32(ctx, 9), 0), GPR_U32(ctx, 2));
    // 0x185f8c: 0x18a0000a  blez        $a1, . + 4 + (0xA << 2)
    {
        const bool branch_taken_0x185f8c = (GPR_S64(ctx, 5) <= 0);
        // 0x185f90: 0xad430000  sw          $v1, 0x0($t2) (Delay Slot)
        WRITE32(ADD32(GPR_U32(ctx, 10), 0), GPR_U32(ctx, 3));
        if (branch_taken_0x185f8c) {
            goto label_185fb8;
        }
    }
    // 0x185f94: 0xa0102d  daddu       $v0, $a1, $zero
    SET_GPR_U64(ctx, 2, (uint64_t)GPR_U64(ctx, 5) + (uint64_t)GPR_U64(ctx, 0));
label_185f98:
    // 0x185f98: 0x2442ffff  addiu       $v0, $v0, -0x1
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 4294967295));
    // 0x185f9c: 0xac600000  sw          $zero, 0x0($v1)
    WRITE32(ADD32(GPR_U32(ctx, 3), 0), GPR_U32(ctx, 0));
    // 0x185fa0: 0x0  nop
    // NOP
    // 0x185fa4: 0x0  nop
    // NOP
    // 0x185fa8: 0x0  nop
    // NOP
    // 0x185fac: 0x1440fffa  bnez        $v0, . + 4 + (-0x6 << 2)
    {
        const bool branch_taken_0x185fac = (GPR_U64(ctx, 2) != GPR_U64(ctx, 0));
        // 0x185fb0: 0x24630004  addiu       $v1, $v1, 0x4 (Delay Slot)
        SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), 4));
        if (branch_taken_0x185fac) {
            if (g.backedge(0x185F98u, 33u))
                return;
            goto label_185f98;
        }
    }
    // 0x185fb4: 0xad430000  sw          $v1, 0x0($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 0), GPR_U32(ctx, 3));
label_185fb8:
    // 0x185fb8: 0x8d420000  lw          $v0, 0x0($t2)
    SET_GPR_S32(ctx, 2, (int32_t)READ32(ADD32(GPR_U32(ctx, 10), 0)));
    // 0x185fbc: 0x3c041100  lui         $a0, 0x1100
    SET_GPR_S32(ctx, 4, (int32_t)((uint32_t)4352 << 16));
    // 0x185fc0: 0xac520000  sw          $s2, 0x0($v0)
    WRITE32(ADD32(GPR_U32(ctx, 2), 0), GPR_U32(ctx, 18));
    // 0x185fc4: 0x24420004  addiu       $v0, $v0, 0x4
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 4));
    // 0x185fc8: 0x24430004  addiu       $v1, $v0, 0x4
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 2), 4));
    // 0x185fcc: 0xac440000  sw          $a0, 0x0($v0)
    WRITE32(ADD32(GPR_U32(ctx, 2), 0), GPR_U32(ctx, 4));
    // 0x185fd0: 0x60202d  daddu       $a0, $v1, $zero
    SET_GPR_U64(ctx, 4, (uint64_t)GPR_U64(ctx, 3) + (uint64_t)GPR_U64(ctx, 0));
    // 0x185fd4: 0x3082000f  andi        $v0, $a0, 0xF
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 4) & (uint64_t)(uint16_t)15);
    // 0x185fd8: 0x1040000a  beqz        $v0, . + 4 + (0xA << 2)
    {
        const bool branch_taken_0x185fd8 = (GPR_U64(ctx, 2) == GPR_U64(ctx, 0));
        // 0x185fdc: 0xad430000  sw          $v1, 0x0($t2) (Delay Slot)
        WRITE32(ADD32(GPR_U32(ctx, 10), 0), GPR_U32(ctx, 3));
        if (branch_taken_0x185fd8) {
            goto label_186004;
        }
    }
    // 0x185fe0: 0xa0800000  sb          $zero, 0x0($a0)
    WRITE8(ADD32(GPR_U32(ctx, 4), 0), (uint8_t)GPR_U32(ctx, 0));
    // 0x185fe4: 0x0  nop
    // NOP
label_185fe8:
    // 0x185fe8: 0x24840001  addiu       $a0, $a0, 0x1
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 4), 1));
    // 0x185fec: 0x3082000f  andi        $v0, $a0, 0xF
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 4) & (uint64_t)(uint16_t)15);
    // 0x185ff0: 0x0  nop
    // NOP
    // 0x185ff4: 0x0  nop
    // NOP
    // 0x185ff8: 0x0  nop
    // NOP
    // 0x185ffc: 0x5440fffa  bnel        $v0, $zero, . + 4 + (-0x6 << 2)
    {
        const bool branch_taken_0x185ffc = (GPR_U64(ctx, 2) != GPR_U64(ctx, 0));
        if (branch_taken_0x185ffc) {
            // 0x186000: 0xa0800000  sb          $zero, 0x0($a0) (Delay Slot)
            WRITE8(ADD32(GPR_U32(ctx, 4), 0), (uint8_t)GPR_U32(ctx, 0));
            if (g.backedge(0x185FE8u, 18u))
                return;
            goto label_185fe8;
        }
    }
label_186004:
    // 0x186004: 0x8d430004  lw          $v1, 0x4($t2)
    SET_GPR_S32(ctx, 3, (int32_t)READ32(ADD32(GPR_U32(ctx, 10), 4)));
    // 0x186008: 0xad440000  sw          $a0, 0x0($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 0), GPR_U32(ctx, 4));
    // 0x18600c: 0x831023  subu        $v0, $a0, $v1
    SET_GPR_S32(ctx, 2, (int32_t)SUB32(GPR_U32(ctx, 4), GPR_U32(ctx, 3)));
    // 0x186010: 0x210c3  sra         $v0, $v0, 3
    SET_GPR_S32(ctx, 2, SRA32(GPR_S32(ctx, 2), 3));
    // 0x186014: 0x2442fffe  addiu       $v0, $v0, -0x2
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 4294967294));
    // 0x186018: 0x21043  sra         $v0, $v0, 1
    SET_GPR_S32(ctx, 2, SRA32(GPR_S32(ctx, 2), 1));
    // 0x18601c: 0x531025  or          $v0, $v0, $s3
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) | GPR_U64(ctx, 19));
    // 0x186020: 0xfc620000  sd          $v0, 0x0($v1)
    WRITE64(ADD32(GPR_U32(ctx, 3), 0), GPR_U64(ctx, 2));
label_186024:
    // 0x186024: 0x2610ffff  addiu       $s0, $s0, -0x1
    SET_GPR_S32(ctx, 16, (int32_t)ADD32(GPR_U32(ctx, 16), 4294967295));
    // 0x186028: 0x601ff97  bgez        $s0, . + 4 + (-0x69 << 2)
    {
        const bool branch_taken_0x186028 = (GPR_S64(ctx, 16) >= 0);
        // 0x18602c: 0x256b0010  addiu       $t3, $t3, 0x10 (Delay Slot)
        SET_GPR_S32(ctx, 11, (int32_t)ADD32(GPR_U32(ctx, 11), 16));
        if (branch_taken_0x186028) {
            if (g.backedge(0x185E88u, 10u))
                return;
            goto label_185e88;
        }
    }
    // 0x186030: 0x26310001  addiu       $s1, $s1, 0x1
    SET_GPR_S32(ctx, 17, (int32_t)ADD32(GPR_U32(ctx, 17), 1));
    // 0x186034: 0x2a220003  slti        $v0, $s1, 0x3
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 17) < (int64_t)(int32_t)3) ? 1 : 0);
    // 0x186038: 0x5440ff15  bnel        $v0, $zero, . + 4 + (-0xEB << 2)
    {
        const bool branch_taken_0x186038 = (GPR_U64(ctx, 2) != GPR_U64(ctx, 0));
        if (branch_taken_0x186038) {
            // 0x18603c: 0x24020001  addiu       $v0, $zero, 0x1 (Delay Slot)
            SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 0), 1));
            if (g.backedge(0x185C90u, 3u))
                return;
            goto label_185c90;
        }
    }
    // 0x186040: 0xdfb00010  ld          $s0, 0x10($sp)
    SET_GPR_U64(ctx, 16, READ64(ADD32(GPR_U32(ctx, 29), 16)));
    // 0x186044: 0xdfb10018  ld          $s1, 0x18($sp)
    SET_GPR_U64(ctx, 17, READ64(ADD32(GPR_U32(ctx, 29), 24)));
    // 0x186048: 0xdfb20020  ld          $s2, 0x20($sp)
    SET_GPR_U64(ctx, 18, READ64(ADD32(GPR_U32(ctx, 29), 32)));
    // 0x18604c: 0xdfb30028  ld          $s3, 0x28($sp)
    SET_GPR_U64(ctx, 19, READ64(ADD32(GPR_U32(ctx, 29), 40)));
    // 0x186050: 0xdfb40030  ld          $s4, 0x30($sp)
    SET_GPR_U64(ctx, 20, READ64(ADD32(GPR_U32(ctx, 29), 48)));
    // 0x186054: 0xdfb50038  ld          $s5, 0x38($sp)
    SET_GPR_U64(ctx, 21, READ64(ADD32(GPR_U32(ctx, 29), 56)));
    // 0x186058: 0xdfb60040  ld          $s6, 0x40($sp)
    SET_GPR_U64(ctx, 22, READ64(ADD32(GPR_U32(ctx, 29), 64)));
    // 0x18605c: 0xdfb70048  ld          $s7, 0x48($sp)
    SET_GPR_U64(ctx, 23, READ64(ADD32(GPR_U32(ctx, 29), 72)));
    // 0x186060: 0xdfbe0050  ld          $fp, 0x50($sp)
    SET_GPR_U64(ctx, 30, READ64(ADD32(GPR_U32(ctx, 29), 80)));
    // 0x186064: 0x3e00008  jr          $ra
    {
        // 0x186068: 0x27bd0060  addiu       $sp, $sp, 0x60 (Delay Slot)
        SET_GPR_S32(ctx, 29, (int32_t)ADD32(GPR_U32(ctx, 29), 96));
        g.ret();     // 0x186064: jr $ra
        return;
    }
}

} // namespace

// Skipped 2026-12-28 "det timing": the det check (grind-r5-loop8) diverges from f2150 on
// while this override is active. HALOGEN_GRIND_SKIP bisect: skipping it (with the other two
// new suspects) gives 336/336 frames identical to generated (runs/grind/bisect1_ov); with it
// enabled and the others skipped, the frames match the full-override run byte-exact
// (bisect2_ov), so it is the sole culprit and _fontStringSizeu/objectFindInBox/findLights* are
// cleared. Replay passed all 32 recorded calls; the divergence is on an untraced path or a
// charge difference. Body kept.
// HALOGEN_GAME_FUNC(0x15eb80, drawAddToList, Void);
HALOGEN_GAME_FUNC(0x185c38, drawPS, Int);
