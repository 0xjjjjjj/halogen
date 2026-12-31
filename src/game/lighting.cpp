// Global lighting toggles and scales (lighting module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kCharLightScale = 0x483ab4; // float globalCharLightScale (gp - 0x3F3C)
constexpr uint32_t kInterfaceMode = 0x483aac;      // int interfaceMode (gp - 0x3F44)
constexpr uint32_t kAmbientOnly = 0x483ab0;        // int ambientOnly (gp - 0x3F40)
constexpr uint32_t kDisableVolumetric = 0x483aa8;  // int disableVolumetricLighting (gp - 0x3F48)
constexpr uint32_t kScene = 0x4f4060;              // BSS `scene`
constexpr uint32_t kCharAmbient = 0x486850;        // 4 shorts (gp - 0x11A0)
constexpr uint32_t kCharDirect = 0x486858;         // 4 shorts (gp - 0x1198)
constexpr uint32_t kCharDirect2 = 0x486860;        // 4 shorts (gp - 0x1190)
constexpr uint32_t kCharScaleR = 0x486868;         // float charScaleR (gp - 0x1188)
constexpr uint32_t kCharScaleG = 0x48686c;         // float charScaleG (gp - 0x1184)
constexpr uint32_t kCharScaleB = 0x486870;         // float charScaleB (gp - 0x1180)
constexpr uint32_t kLightResetScale = 0x47fcb8;    // float multiplier (gp - 0x7D38)
constexpr uint32_t kLightGrid = 0x4f40f0;    // BSS lightGrid: 90x90 word bucket heads
constexpr uint32_t kOffTheGrid = 0x486848;   // BSS offTheGrid bucket (gp - 0x11A8)

// void lightGlobalCharLightScale(float scale): sets the global character light scale.
void lightGlobalCharLightScale(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.stf(kCharLightScale, g.farg(0));
    g.ret();
}

// void lightDisableLocalLights(): bumps interfaceMode by 10.
void lightDisableLocalLights(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    g.st32(kInterfaceMode, g.ld32(kInterfaceMode) + 10);
    g.ret();
}

// void lightSetAmbientColor(short *rgb): copies 4 ambient shorts into the global ambient color.
void lightSetAmbientColor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(10);
    const uint32_t src = g.arg(0);
    const uint32_t dst = 0x486850; // gp - 0x11A0
    g.st16(dst + 0, g.ld16(src + 0));
    g.st16(dst + 2, g.ld16(src + 2));
    g.st16(dst + 4, g.ld16(src + 4));
    g.st16(dst + 6, g.ld16(src + 6));
    g.ret();
}

// void lightSetAmbientOnly(): zeroes both ambient colors and turns on the ambient-only flag.
void lightSetAmbientOnly(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(13);
    const uint32_t v0 = 0x486858; // gp - 0x1198
    const uint32_t v1 = 0x486860; // gp - 0x1190
    g.st16(v0 + 0, 0);
    g.st16(v1 + 0, 0);
    g.st32(kAmbientOnly, 1); // gp - 0x3F40
    g.st16(v0 + 6, 0);
    g.st16(v0 + 4, 0);
    g.st16(v0 + 2, 0);
    g.st16(v1 + 6, 0);
    g.st16(v1 + 4, 0);
    g.st16(v1 + 2, 0);
    g.ret();
}

// void lightDeactivate(Light *light): unlinks the light from its list and zeroes it.
void lightDeactivate(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(13);
    const uint32_t light = g.arg(0);
    uint32_t next = g.ld32(light + 4); // lw $v1,4($a0)
    if (next == 0)
        next = g.ld32(light + 0); // beql delay slot: lw $v1,0($a0)
    else
    {
        g.st32(next, g.ld32(light + 0)); // sw $v0,0($v1)
        next = g.ld32(light + 0);        // lw $v1,0($a0)
    }
    if (next == 0)
        g.st32(light + 0, 0); // beql delay slot: sw $zero,0($a0)
    else
    {
        g.st32(next + 4, g.ld32(light + 4)); // sw $v0,4($v1)
        g.st32(light + 0, 0);                // sw $zero,0($a0)
    }
    g.st32(light + 4, 0); // jr delay slot: sw $zero,4($a0)
    g.ret();
}

// void lightAdd(Light *light): unlinks a light from its old list, quantizes its
// two float coords at 0x30/0x34 into a lightGrid cell, and pushes it front.
void lightAdd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(50);
    const uint32_t light = g.arg(0);
    // Unlink: +0 is next, +4 is prev (or the bucket slot when at the list head).
    uint32_t v1 = g.ld32(light + 4); // lw $v1,0x4($a0)
    if (v1 == 0)
        v1 = g.ld32(light + 0); // beql delay slot: lw $v1,0($a0)
    else
    {
        g.st32(v1, g.ld32(light + 0)); // sw $v0,0($v1): prev->next = next
        v1 = g.ld32(light + 0);        // lw $v1,0($a0)
    }
    float f0;
    if (v1 == 0)
        f0 = g.ldf(light + 0x30); // beql delay slot: lwc1 $f0,0x30($a0)
    else
    {
        g.st32(v1 + 4, g.ld32(light + 4)); // sw $v0,0x4($v1): next->prev = prev
        f0 = g.ldf(light + 0x30);          // lwc1 $f0,0x30($a0)
    }
    const float f1 = g.ldf(light + 0x34); // lwc1 $f1,0x34($a0)
    const int32_t cx = FPU_CVT_W_S(f0);   // cvt.w.s $f2,$f0; mfc1 $v0
    g.st32(light + 4, 0);                // sw $zero,0x4($a0)
    const int32_t cy = FPU_CVT_W_S(f1);  // cvt.w.s $f0,$f1; mfc1 $v1
    g.st32(light + 0, 0);                // sw $zero,0($a0)
    // Grid cell: ((int)coord + 11520) >> 8 per axis; 90x90 cells of 256 units.
    const int32_t ax = static_cast<int32_t>(static_cast<uint32_t>(cx) + 0x2d00u) >> 8;
    const int32_t ay = static_cast<int32_t>(static_cast<uint32_t>(cy) + 0x2d00u) >> 8;
    uint32_t bucket;
    if (static_cast<uint32_t>(ax) < 90 && ay >= 0 && ay < 90) // sltiu/bltz/slti chain
    {
        uint32_t t = static_cast<uint32_t>(ay);
        t = (t << 1) + t; // sll $v1,$a1,1 + addu: *3
        t = (t << 4) - t; // sll/subu: 16t - t
        t <<= 1;          // sll: *2
        t += static_cast<uint32_t>(ax); // addu $v0,$v0,$a2
        t <<= 2;          // sll $v0: word offset
        bucket = kLightGrid + t;        // lui 0x4F + addiu 0x40F0 + addu
    }
    else
        bucket = kOffTheGrid; // addiu $v1,$gp,-0x11A8
    const uint32_t head = g.ld32(bucket); // lw $v0,0($v1) (both paths)
    g.st32(light + 4, bucket); // sw $v1,0x4($a0)
    g.st32(light + 0, head);   // sw $v0,0($a0)
    g.st32(bucket, light);     // sw $a0,0($v1)
    if (head != 0)
        g.st32(head + 4, light); // bnel delay slot: sw $a0,0x4($v0)
    g.ret();
}

// Front-insert `light` into its lightGrid bucket: cell = ((int)coord + 11520) >> 8
// per axis, in range when both axes are 0..89, else the offTheGrid bucket. Shared
// by lightUpdatePosition and lightActivate (same tail as lightAdd).
static void lightGridPush(Guest &g, uint32_t light, int32_t cx, int32_t cy)
{
    const int32_t ax = static_cast<int32_t>(static_cast<uint32_t>(cx) + 0x2d00u) >> 8;
    const int32_t ay = static_cast<int32_t>(static_cast<uint32_t>(cy) + 0x2d00u) >> 8;
    uint32_t bucket;
    if (static_cast<uint32_t>(ax) < 90 && ay >= 0 && ay < 90) // sltiu/bltz/slti chain
    {
        uint32_t t = static_cast<uint32_t>(ay);
        t = (t << 1) + t; // sll $v1,$a1,1 + addu: *3
        t = (t << 4) - t; // sll/subu: 16t - t
        t <<= 1;          // sll: *2
        t += static_cast<uint32_t>(ax); // addu $v0,$v0,$a2
        t <<= 2;          // sll $v0: word offset
        bucket = kLightGrid + t;        // lui 0x4F + addiu 0x40F0 + addu
    }
    else
        bucket = kOffTheGrid; // addiu $v1,$gp,-0x11A8
    const uint32_t head = g.ld32(bucket); // lw $v0,0($v1) (both paths)
    g.st32(light + 4, bucket); // sw $v1,0x4($a0)
    g.st32(light + 0, head);   // sw $v0,0($a0)
    g.st32(bucket, light);     // sw $a0,0($v1)
    if (head != 0)
        g.st32(head + 4, light); // bnel delay slot: sw $a0,0x4($v0)
}

// void lightUpdatePosition(Light *light): re-bucket a light after it moved. When
// the light is not on any list (next == 0) the beqz at 0x13eb64 jumps straight
// to jr $ra and the grid is left alone.
void lightUpdatePosition(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(48);
    const uint32_t light = g.arg(0);
    const uint32_t next = g.ld32(light + 4); // lw $v1,0x4($a0)
    if (next == 0)
    {
        g.ret();
        return;
    }
    g.st32(next, g.ld32(light + 0));            // sw $v0,0($v1): next->prev = prev
    const uint32_t prev = g.ld32(light + 0);    // lw $v1,0($a0)
    if (prev != 0)
        g.st32(prev + 4, g.ld32(light + 4));    // beql not taken: prev->next = next
    lightGridPush(g, light, FPU_CVT_W_S(g.ldf(light + 0x30)), FPU_CVT_W_S(g.ldf(light + 0x34)));
    g.ret();
}

// void lightActivate(Light *light): same unlink/re-bucket as lightAdd -- detach
// from the old list, clear the two link words, front-insert into the grid cell.
void lightActivate(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(50);
    const uint32_t light = g.arg(0);
    uint32_t v1 = g.ld32(light + 4); // lw $v1,0x4($a0)
    if (v1 == 0)
        v1 = g.ld32(light + 0); // beql delay slot: lw $v1,0($a0)
    else
    {
        g.st32(v1, g.ld32(light + 0)); // sw $v0,0($v1): prev->next = next
        v1 = g.ld32(light + 0);        // lw $v1,0($a0)
    }
    if (v1 != 0)
        g.st32(v1 + 4, g.ld32(light + 4)); // beql not taken: next->prev = prev
    const int32_t cx = FPU_CVT_W_S(g.ldf(light + 0x30)); // cvt.w.s $f2,$f0; mfc1 $v0
    g.st32(light + 4, 0);                                 // sw $zero,0x4($a0)
    const int32_t cy = FPU_CVT_W_S(g.ldf(light + 0x34)); // cvt.w.s $f0,$f1; mfc1 $v1
    g.st32(light + 0, 0);                                 // sw $zero,0($a0)
    lightGridPush(g, light, cx, cy);
    g.ret();
}

// void P_ExtendTrail(int id, Point3 &p): append p (doubled, truncated to int16)
// to bolt `id`'s 128-slot trail ring; no-op when the id does not match the bolt
// entry at 0x780B00 or the ring already holds head+1/head+2 == tail.
void P_ExtendTrail(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(63);
    const uint32_t sp = GPR_U32(ctx, 29) - 0x10; // addiu $sp,$sp,-0x10
    SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp));
    const uint32_t p = g.arg(1);
    for (int i = 0; i < 3; ++i) // ldl/ldr + lw / sdl/sdr + sw: plain 12-byte copy
        g.st32(sp + 4 * static_cast<uint32_t>(i), g.ld32(p + 4 * static_cast<uint32_t>(i)));
    const uint64_t id = GPR_U64(ctx, 4); // daddu $a2,$a0,$zero
    if (id != 0)                         // beqz $a2 -> jr $ra
    {
        const uint32_t entry = 0x780B00u + static_cast<uint32_t>(id & 0xFF) * 1040u; // sll/addu chain
        const int64_t key = static_cast<int64_t>(static_cast<int16_t>(g.ld16(entry + 0x400))); // lh $a0,0x400($v0)
        if (static_cast<uint64_t>(key) == id) // bne $a0,$a2 -> jr $ra
        {
            const uint32_t head = g.ld8(entry + 0x405); // lbu $a0,0x405($a3)
            const uint32_t tail = g.ld8(entry + 0x404); // lbu $a1,0x404($a3)
            if (((head + 1) & 0x7F) != tail && ((head + 2) & 0x7F) != tail) // two beq -> jr $ra
            {
                const float dx = g.ldf(sp);        // lwc1 $f2,0($sp) (beq delay slot)
                const float dy = g.ldf(sp + 4);    // lwc1 $f1,0x4($sp)
                const float dz = g.ldf(sp + 8);    // lwc1 $f0,0x8($sp)
                const uint32_t xi = static_cast<uint32_t>(FPU_CVT_W_S(FPU_ADD_S(dx, dx))); // add.s+cvt.w.s+mfc1
                const uint32_t yi = static_cast<uint32_t>(FPU_CVT_W_S(FPU_ADD_S(dy, dy)));
                const uint32_t zi = static_cast<uint32_t>(FPU_CVT_W_S(FPU_ADD_S(dz, dz)));
                const uint32_t slot = entry + head * 8u; // sll $v1,$a0,3 + addu $v1,$a3,$v1
                g.st16(slot, static_cast<uint16_t>(xi));          // sh $a0,0($v1)
                g.st16(slot + 2, static_cast<uint16_t>(yi));      // sh $a1,0x2($v0)
                g.st16(slot + 4, static_cast<uint16_t>(zi));      // sh $a2,0x4($v1)
                g.st16(slot + 6, static_cast<uint16_t>(g.ld16(entry + 0x402) + 1)); // lhu/addiu/sh
                g.st8(entry + 0x405, static_cast<uint8_t>((head + 1) & 0x7F));      // lbu/addiu/andi/sb
            }
        }
    }
    SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp + 0x10)); // jr delay slot: addiu $sp,$sp,0x10
    g.ret();
}

// void P_MoveLightning(int id, Point3 &p1, Point3 &p2, int tag, int step): move
// bolt `id`'s two endpoint structs to p1/p2, stamp both with `tag`, and when
// `step` >= 0 set their shared step byte to step>>2. No-op unless the entry at
// 0x6F6E50 matches, is active, and both endpoints exist.
void P_MoveLightning(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(61);
    const uint32_t sp = GPR_U32(ctx, 29) - 0x20; // addiu $sp,$sp,-0x20
    SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp));
    const uint32_t p1 = g.arg(1);
    const uint32_t p2 = g.arg(2);
    for (int i = 0; i < 3; ++i) // both Point3 copies complete before any exit
    {
        g.st32(sp + 4 * static_cast<uint32_t>(i), g.ld32(p1 + 4 * static_cast<uint32_t>(i)));
        g.st32(sp + 0x10 + 4 * static_cast<uint32_t>(i), g.ld32(p2 + 4 * static_cast<uint32_t>(i)));
    }
    const uint64_t id = GPR_U64(ctx, 4);       // daddu $t1,$a0,$zero
    const int64_t step = GPR_S64(ctx, 8);      // $t0 stays the fifth argument
    if (id != 0)                               // beqz $t1 -> jr $ra
    {
        const uint32_t entry = 0x6F6E50u + static_cast<uint32_t>(id & 0xFF) * 0x734u; // andi/mult/addiu
        const int64_t key = static_cast<int64_t>(static_cast<int32_t>(g.ld32(entry + 0x730))); // lw $a0,0x730($v1)
        if (static_cast<uint64_t>(key) == id && g.ld8(entry + 0x72C) != 0) // bne / beqz lb -> jr $ra
        {
            const uint32_t q0 = g.ld32(entry + 0x720); // lw $v0,0x720($a1)
            const uint32_t q1 = g.ld32(entry + 0x724); // lw $v0,0x724($a1)
            if (q0 != 0 && q1 != 0)                    // two beqz -> jr $ra
            {
                // beqz delay slot lw runs even on fall-through: the frame word is
                // always the global at gp-0x354C, +2, stored to entry+0x728.
                g.st32(entry + 0x728, g.ld32(0x4844A4u) + 2);
                for (int i = 0; i < 3; ++i) // frame -> entry+0x700 / entry+0x70C
                {
                    g.st32(entry + 0x700 + 4 * static_cast<uint32_t>(i), g.ld32(sp + 4 * static_cast<uint32_t>(i)));
                    g.st32(entry + 0x70C + 4 * static_cast<uint32_t>(i), g.ld32(sp + 0x10 + 4 * static_cast<uint32_t>(i)));
                }
                const uint8_t tag = static_cast<uint8_t>(g.arg(3));
                g.st8(g.ld32(entry + 0x720) + 0x40D, tag); // sb $a3,0x40D($v0)
                g.st8(q1 + 0x40D, tag);                    // bltz delay slot: always runs
                if (step >= 0)                             // bltz $t0 -> jr $ra
                {
                    const uint8_t sh = static_cast<uint8_t>(SRA32(static_cast<uint32_t>(step), 2)); // sra $a0,$t0,2
                    g.st8(g.ld32(entry + 0x720) + 0x40F, sh); // sb $a0,0x40F($v0)
                    g.st8(g.ld32(entry + 0x724) + 0x40F, sh); // sb $a0,0x40F($v1)
                }
            }
        }
    }
    SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp + 0x20)); // jr delay slot: addiu $sp,$sp,0x20
    g.ret();
}

// void lightResetOptionalParams(): resets the light params kept in `scene`: copies
// scene bytes into charAmbient/charDirect/charDirect2, scales three of them, and
// clears ambientOnly / disableVolumetricLighting.
void lightResetOptionalParams(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(79);
    const float scale = g.ldf(kLightResetScale); // lwc1 $f3,-0x7D38($gp)
    // Scaled RGB: (float)byte * scale, truncated back to int for the shorts.
    const float fx = FPU_MUL_S(FPU_CVT_S_W(g.ld8(kScene + 0x30)), scale);
    const float fy = FPU_MUL_S(FPU_CVT_S_W(g.ld8(kScene + 0x31)), scale);
    const float fz = FPU_MUL_S(FPU_CVT_S_W(g.ld8(kScene + 0x32)), scale);
    const int32_t mode = g.ld32(kInterfaceMode); // lw $a2,-0x3F44($gp)
    g.st16(kCharAmbient + 6, g.ld8(kScene + 0x2b)); // sh $a0,0x6($a1)
    g.st16(kCharDirect2 + 6, g.ld8(kScene + 0x27)); // sh $t7,0x6($v0)
    g.st16(kCharAmbient + 0, g.ld8(kScene + 0x28)); // sh $s0,0($a1)
    g.st16(kCharAmbient + 2, g.ld8(kScene + 0x29)); // sh $t6,0x2($a1)
    g.st16(kCharAmbient + 4, g.ld8(kScene + 0x2a)); // sh $t4,0x4($a1)
    g.st16(kCharDirect + 0, g.ld8(kScene + 0x24));  // sh $t1,0($v1)
    g.st16(kCharDirect + 2, g.ld8(kScene + 0x25));  // sh $t0,0x2($v1)
    g.st16(kCharDirect + 4, g.ld8(kScene + 0x26));  // sh $a3,0x4($v1)
    g.st16(kCharDirect + 6, g.ld8(kScene + 0x27));  // sh $t7,0x6($v1)
    g.st16(kCharDirect2 + 0, static_cast<uint16_t>(FPU_CVT_W_S(fx))); // sh $t5,0($v0)
    g.st16(kCharDirect2 + 2, static_cast<uint16_t>(FPU_CVT_W_S(fy))); // sh $t3,0x2($v0)
    g.st16(kCharDirect2 + 4, static_cast<uint16_t>(FPU_CVT_W_S(fz))); // sh $t2,0x4($v0)
    g.stf(kCharScaleR, 1.0f); // swc1 $f4,-0x1188($gp)
    g.stf(kCharScaleB, 1.0f); // swc1 $f4,-0x1180($gp)
    if (mode < 10) // slti $a2,$a2,0xA + bnez $a2
        g.stf(kCharScaleG, 1.0f); // bnez delay slot: swc1 $f4,-0x1184($gp)
    else
        g.st32(kInterfaceMode, mode - 10); // sw $t9,-0x3F44($gp)
    // The ldl/ldr + sdl/sdr pairs collapse to plain word copies (aligned doubles).
    g.st32(0x4f40e0, g.ld32(kScene + 0x18)); // sdl $a0,0x7($a3): charDirectDir2
    g.st32(0x4f40e4, g.ld32(kScene + 0x1c)); // sdr $a0,0($a3): same doubleword
    g.st32(0x4f40e8, g.ld32(kScene + 0x20)); // sw $a1,0x8($a3)
    g.st32(0x4f40d0, g.ld32(kScene + 0x0c)); // sdl $s1,0x7($a1): charDirectDir
    g.st32(0x4f40d4, g.ld32(kScene + 0x10)); // sdr $s1,0($a1): same doubleword
    g.st32(0x4f40d8, g.ld32(kScene + 0x14)); // sw $v0,0x8($a1)
    g.st32(kAmbientOnly, 0);         // sw $zero,-0x3F40($gp)
    g.st32(kDisableVolumetric, 0);   // sw $zero,-0x3F48($gp)
    g.ret();
}

// void lightSetAmbientOffset(short *offsets): charAmbient[i] = the scene's
// ambient byte (kScene+0x30+i) plus offsets[i], clamped at zero -- the emitted
// movz moves when the slt (0 < v) is false, so non-positive sums store 0.
// Stores are shorts to kCharAmbient ($gp-0x11A0), i = 0..3.
void lightSetAmbientOffset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(29);
    const uint32_t offs = g.arg(0);
    for (int i = 0; i < 4; i++)
    {
        const int32_t base = g.ld8(kScene + 0x30 + i); // lbu ambient byte, zero-extended
        int32_t v = base + g.lds16(offs + 2 * i);      // lh offsets[i]; addu
        if (v <= 0)                                    // slt $a2=0 < v; movz moves on false
            v = 0;
        g.st16(kCharAmbient + 2 * i, static_cast<uint16_t>(v)); // sh $v1/$a1/$a3/$t1,0/2/4/6($t2)
    }
    g.ret();
}

// int P_LightningIsLive(int id) (0x184b78): hashes id&0xFF through the lightning
// table at 0x6F6E50 (entry stride 0x734-ish via mult by 1844), then requires the
// entry's key word (0x730) to equal id, its state byte (0x72C) to be non-zero,
// and words 0x720/0x724 to be non-zero. Caller-saved $a0/$a1/$v1, $lo/$hi and the
// recompiler's extra $v1=lo write from mult are not observable, so they stay local.
void P_LightningIsLive(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(25);
    const uint64_t id64 = GPR_U64(ctx, 4);                          // daddu $a2,$a0,$zero
    const uint32_t id = static_cast<uint32_t>(id64) & 0xFF;         // andi delay slot: always runs
    if (id64 == 0)
    {
        g.ret(0);                                                    // beqz $a2 -> jr delay v0=0
        return;
    }
    const int32_t prod = static_cast<int32_t>(id * 1844u);          // mult $v1,$a0,$v1 (lo only matters)
    const uint32_t entry = static_cast<uint32_t>(prod) + 0x6F6E50u; // addu $a1,$v1,$v0
    const int32_t key = static_cast<int32_t>(g.ld32(entry + 0x730)); // lw $a0,0x730($v1)
    if (static_cast<uint64_t>(key) != id64)                          // beql $a0,$a2 (u64 compare)
    {
        g.ret(0);
        return;
    }
    const int32_t state = g.lds8(entry + 0x72C);                     // lb delay slot: v0 = byte
    if (state == 0)
    {
        g.ret(0);                                                    // beqz $v0 -> v0=0
        return;
    }
    if (static_cast<int32_t>(g.ld32(entry + 0x720)) == 0)
    {
        g.ret(0);                                                    // beqz $v0 -> v0=0
        return;
    }
    if (static_cast<int32_t>(g.ld32(entry + 0x724)) != 0)
    {
        g.ret(1);                                                    // bnez $v1 -> v0=1
        return;
    }
    g.ret(0);
}

// void initTrails(): zeroes two global effect arrays walking down from high addresses:
// 64 halfwords with stride -0x410 starting at 0x790EF0, then 20 bytes with stride -0x734
// starting at 0x6FFE58; finally stores 1 into gp-0x36E0 (trails-enabled flag).
void initTrails(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc != 0x184260u && ctx->pc != 0x184290u) // fresh call (switch default)
    {
        g.charge(28);
        SET_GPR_S32(ctx, 2, 0x790ef0); // lui/addiu/addu $v0: halfword-array head
        SET_GPR_S32(ctx, 3, 63);       // addiu $v1,$zero,0x3F: 64 entries
    }
    if (ctx->pc != 0x184290u)          // first loop (fresh or resume at its head)
    {
        for (;;)
        {
            SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) - 1);        // 0x184260: addiu $v1,$v1,-1
            g.st16(GPR_U32(ctx, 2), 0);                      // 0x184264: sh $zero,0($v0)
            const bool again = GPR_S32(ctx, 3) >= 0;         // bgez $v1
            SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) - 0x410);    // 0x184278 delay: addiu $v0 (always)
            if (!again)
                break;
            if (g.backedge(0x184260, 12))
                return;                                      // checkpoint may yield at the loop head
        }
        SET_GPR_S32(ctx, 2, 0x6ffe58); // lui/addiu/addu $v0: byte-array head
        SET_GPR_S32(ctx, 3, 19);       // addiu $v1,$zero,0x13: 20 entries
    }
    for (;;)
    {
        SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) - 1);        // 0x184290: addiu $v1,$v1,-1
        g.st8(GPR_U32(ctx, 2), 0);                       // 0x184294: sb $zero,0($v0)
        const bool again = GPR_S32(ctx, 3) >= 0;         // bgez $v1
        SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) - 0x734);    // 0x1842a8 delay: addiu $v0 (always)
        if (!again)
            break;
        if (g.backedge(0x184290, 11))
            return;                                      // checkpoint may yield at the loop head
    }
    SET_GPR_S32(ctx, 2, 1);                             // addiu $v0,$zero,1
    g.st32(ADD32(GPR_U32(ctx, 28), 0xffffc920u), 1);   // jr delay: sw $v0,-0x36E0($gp)
    g.ret();                                           // jr $ra
}


HALOGEN_GAME_FUNC(0x13eac0, lightGlobalCharLightScale, Void);
HALOGEN_GAME_FUNC(0x13e808, lightDisableLocalLights, Void);
HALOGEN_GAME_FUNC(0x13e7a8, lightSetAmbientColor, Void);
HALOGEN_GAME_FUNC(0x13e7d0, lightSetAmbientOnly, Void);
HALOGEN_GAME_FUNC(0x13eb28, lightDeactivate, Void);
HALOGEN_GAME_FUNC(0x13d230, lightAdd, Void);
HALOGEN_GAME_FUNC(0x13cb88, lightResetOptionalParams, Void);
HALOGEN_GAME_FUNC(0x13e730, lightSetAmbientOffset, Void);
HALOGEN_GAME_FUNC(0x184b78, P_LightningIsLive, Int);
HALOGEN_GAME_FUNC(0x13eb60, lightUpdatePosition, Void);
HALOGEN_GAME_FUNC(0x13d2f8, lightActivate, Void);
HALOGEN_GAME_FUNC(0x183dd0, P_ExtendTrail, Void);
HALOGEN_GAME_FUNC(0x184be0, P_MoveLightning, Void);
// void lightSetupAmbientOnly(Packet *pkt): fills the packet's ambient-light header from the
// ambient globals at gp-0x11A0 (four int16s at +0,+2,+4,+6), then runs four iterations zeroing
// four halfwords at $a0 (stride 8) and three words at $t0 (offsets 0/0x10/0x20, stride 4).
void lightSetupAmbientOnly(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc != 0x13deb8u) // fresh call (the generated switch treats any other pc as default)
    {
        g.charge(41);
        const uint32_t amb = ADD32(GPR_U32(ctx, 28), 0xffffee60u); // addiu $t1,$gp,-0x11A0
        uint32_t v1 = g.ld32(g.arg(0));            // lw $v1,0($a0): packet data pointer
        g.st32(v1, 0x6c03c000);                    // sw $v0,0($v1): lui/ori header word
        v1 += 4;                                   // addiu $v1,$v1,4
        g.st16(v1 + 0x58, g.lds16(amb));           // lh $a2,0($t1); sh $a2,0x58($v1)
        const uint32_t w1 = 0x6d058000;            // lui/ori $a2
        const uint32_t cursor2 = v1 + 0x64;        // addiu $v0,$v1,0x64
        g.st32(g.arg(0), cursor2);                 // sw $v0,0($a0): advance the packet pointer
        g.st16(v1 + 0x5a, g.lds16(amb + 2));       // lh $t0,0x2($t1); sh $t0,0x5A($v1)
        const uint32_t t0 = v1;                    // daddu $t0,$v1,$zero: zero-walk cursor
        g.st32(v1 + 0x34, w1);                     // sw $a2,0x34($v1)
        g.st32(v1 + 0x60, 0x14000024u);            // sw $a3,0x60($v1): lui/ori
        g.st16(v1 + 0x5c, g.lds16(amb + 4));       // lh $v0,0x4($t1); sh $v0,0x5C($v1)
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(t0 + 0x38)); // addiu $a0,$t0,0x38: halfword cursor
        g.st32(v1 + 0x30, 0x14000010u);            // sw $a1,0x30($v1): lui/ori
        SET_GPR_S32(ctx, 5, 3);                    // addiu $a1,$zero,3: iteration countdown
        g.st16(v1 + 0x5e, g.lds16(amb + 6));       // lh $v0,0x6($t1); sh $v0,0x5E($v1)
        SET_GPR_U64(ctx, 8, t0);                   // daddu $t0 (loop cursor in ctx)
    }
    for (;;)
    {
        SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) - 1); // 0x13deb8: addiu $a1,$a1,-1
        const uint32_t a0v = GPR_U32(ctx, 4);
        g.st16(a0v, 0);                            // sh $zero,0($a0)
        g.st16(a0v + 2, 0);                        // sh $zero,2($a0)
        g.st16(a0v + 4, 0);                        // sh $zero,4($a0)
        g.st16(a0v + 6, 0);                        // sh $zero,6($a0)
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(a0v + 8)); // addiu $a0,$a0,8
        const uint32_t t0v = GPR_U32(ctx, 8);
        g.st32(t0v, 0);                            // sw $zero,0($t0)
        g.st32(t0v + 0x10, 0);                     // sw $zero,0x10($t0)
        g.st32(t0v + 0x20, 0);                     // sw $zero,0x20($t0)
        const bool again = GPR_S32(ctx, 5) >= 0;   // bgez $a1
        SET_GPR_S32(ctx, 8, GPR_S32(ctx, 8) + 4);  // 0x13dee0 delay: addiu $t0 (always)
        if (!again)
            break;
        if (g.backedge(0x13deb8, 38))
            return;                                // checkpoint may yield at the loop head
    }
    g.ret();                                      // jr $ra
}

constexpr uint32_t kLightStructs = 0x476618;  // lui $v1,0x47 + addiu 0x6618: 12 light structs
constexpr uint32_t kLightFloatDst = 0x8D5E40; // lui $v0,0x8D + addiu 0x5E40: 80-float table

// initLightInfo(): copy 12 32-byte light structs from kLightStructs into a stack
// temp, then scatter 80 floats (10 groups of 8) from the temp into kLightFloatDst.
// Mirrors initLightInfo__Fv_0x280510 instruction by instruction, delay slots incl.
void initLightInfo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    const uint32_t pc = ctx->pc;
    const bool atEntry = pc == 0x280510u;
    const bool inScatter = pc == 0x2805d0u || pc == 0x2805d8u;
    if (atEntry)
    {
        g.charge(63);
        SET_GPR_S32(ctx, 3, static_cast<int32_t>(kLightStructs)); // lui $v1,0x47 + addiu 0x6618
        SET_GPR_S32(ctx, 29, GPR_S32(ctx, 29) - 0x180);           // addiu $sp,-0x180
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) & 7u);                // andi $v0,$v1,7
        SET_GPR_S32(ctx, 4, GPR_S32(ctx, 29));                    // beqz delay: daddu $a0,$sp,$zero
    }
    // The source is constant and 8-byte aligned, so the aligned copy is the live path.
    const bool alignedCopy = atEntry ? GPR_U64(ctx, 2) == 0 : pc != 0x28052cu;
    if (!inScatter)
    {
        if (atEntry || pc == 0x280588u)
            SET_GPR_S32(ctx, 2, GPR_S32(ctx, 3) + 0x180);         // addiu $v0,$v1,0x180 (end)
        if (alignedCopy)
        {
            for (;;)                  // aligned copy loop, head 0x28058c
            {
                const uint32_t src = GPR_U32(ctx, 3);
                const uint32_t dst = GPR_U32(ctx, 4);
                uint64_t w[4];
                for (int i = 0; i < 4; ++i)   // ld $a1..$t0, 0/8/0x10/0x18($v1)
                    w[i] = (uint64_t)g.ld32(src + 8u * i) | ((uint64_t)g.ld32(src + 8u * i + 4) << 32);
                for (int i = 0; i < 4; ++i)   // sd $a1..$t0, 0/8/0x10/0x18($a0)
                {
                    g.st32(dst + 8u * i, (uint32_t)w[i]);
                    g.st32(dst + 8u * i + 4, (uint32_t)(w[i] >> 32));
                }
                SET_GPR_S32(ctx, 3, src + 0x20);                  // addiu $v1,$v1,0x20
                const bool taken = (src + 0x20) != GPR_U32(ctx, 2); // bne $v1,$v0
                SET_GPR_S32(ctx, 4, dst + 0x20);                  // delay: addiu $a0,$a0,0x20
                if (!taken)
                    break;
                if (g.backedge(0x2805b8, 14))
                    return;
            }
        }
        else
        {
            for (;;)                  // unaligned copy loop, head 0x28052c (dead: src aligned)
            {
                const uint32_t src = GPR_U32(ctx, 3);
                const uint32_t dst = GPR_U32(ctx, 4);
                uint64_t chunk[4] = {0, 0, 0, 0};
                for (int c = 0; c < 4; ++c)   // ldl/ldr pairs load, sdl/sdr pairs store 8-byte chunks
                {
                    uint64_t v = 0;
                    for (int k = 0; k < 8; ++k)
                        v |= (uint64_t)g.ld8(src + 8u * c + k) << (8 * k);
                    chunk[c] = v;
                    for (int k = 0; k < 8; ++k)
                        g.st8(dst + 8u * c + k, (uint8_t)(v >> (8 * k)));
                }
                SET_GPR_U64(ctx, 5, chunk[0]);                    // $a1 = ldl/ldr result
                SET_GPR_U64(ctx, 6, chunk[1]);                    // $a2
                SET_GPR_U64(ctx, 7, chunk[2]);                    // $a3
                SET_GPR_U64(ctx, 8, chunk[3]);                    // $t0
                SET_GPR_S32(ctx, 3, src + 0x20);                  // addiu $v1,$v1,0x20
                const bool taken = (src + 0x20) != GPR_U32(ctx, 2); // bne $v1,$v0
                SET_GPR_S32(ctx, 4, dst + 0x20);                  // delay: addiu $a0,$a0,0x20
                if (!taken)
                    break;
                if (g.backedge(0x280578, 26))
                    return;
            }
        }
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(0x8D0000));      // lui $v0,0x8D (0x2805c0 / b delay)
        SET_GPR_S32(ctx, 7, 0);                                   // daddu $a3,$zero,$zero
        SET_GPR_S32(ctx, 8, static_cast<int32_t>(kLightFloatDst)); // addiu $t0,$v0,0x5E40
        SET_GPR_S32(ctx, 6, 0);                                   // daddu $a2,$zero,$zero
    }
    bool skipOuter = pc == 0x2805d8u;   // resumed inside the inner float loop
    for (;;)                  // outer group loop, head 0x2805d0
    {
        if (!skipOuter)
        {
            SET_GPR_S32(ctx, 4, (int32_t)SLL32(GPR_U32(ctx, 6), 2)); // sll $a0,$a2,2
            SET_GPR_S32(ctx, 5, 7);                             // addiu $a1,$zero,7
        }
        skipOuter = false;
        for (;;)                  // inner float loop, head 0x2805d8
        {
            SET_GPR_S32(ctx, 2, GPR_S32(ctx, 29) + GPR_S32(ctx, 4)); // addu $v0,$sp,$a0
            SET_GPR_S32(ctx, 3, GPR_S32(ctx, 4) + GPR_S32(ctx, 8));  // addu $v1,$a0,$t0
            ctx->f[0] = g.ldf(GPR_U32(ctx, 2));                 // lwc1 $f0,0($v0)
            SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) - 1);           // addiu $a1,$a1,-1
            SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 4);           // addiu $a0,$a0,4
            const bool taken = GPR_S32(ctx, 5) >= 0;            // bgez $a1
            g.stf(GPR_U32(ctx, 3), ctx->f[0]);                  // delay: swc1 $f0,0($v1), always
            if (!taken)
                break;
            if (g.backedge(0x2805ec, 12))
                return;
        }
        SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) + 1);               // addiu $a3,$a3,1
        const bool outerTaken = GPR_S32(ctx, 7) < 10;           // slti $v0,$a3,0xA
        SET_GPR_U64(ctx, 2, outerTaken ? 1 : 0);                // slti result in $v0
        SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) + 8);               // delay: addiu $a2,$a2,8, always
        if (!outerTaken)
            break;
        if (g.backedge(0x2805d0, 3))
            return;
    }
    SET_GPR_S32(ctx, 29, GPR_S32(ctx, 29) + 0x180);             // jr delay: addiu $sp,$sp,0x180
    g.ret();                                                    // jr $ra
}
// updateTrails(): per-frame sweep of the 63 trail slots at 0x780B00 (stride 0x410). Each slot:
// clear when the active halfword at +0x400 is zero or flag bit0 at +0x407 is set; bit1 of +0x407
// picks the walk direction -- set walks forward from the index at +0x404 (loop A), clear walks the
// alternate chain (loop B) -- until the wrapped index meets the head byte, then clears +0x400.
// The ring entries live at t6 = slot+6 (8-byte stride, halfword payload) compared against the
// limit halfword at +0x408. Mirrors updateTrails__Fv_0x1840c0 instruction by instruction; the
// resume pcs 0x1840d8/0x184158/0x1841a0/0x1841e8 skip the entry charge like the generated switch.
// Plain-branch delay slots run on both paths; beql/bnel delays only when taken.
void updateTrails(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    switch (ctx->pc)
    {
    case 0x1840d8u:
        goto label_1840d8;
    case 0x184158u:
        goto label_184158;
    case 0x1841a0u:
        goto label_1841a0;
    case 0x1841e8u:
        goto label_1841e8;
    default:
        break;
    }
    g.charge(97);
    SET_GPR_S32(ctx, 2, (int32_t)((uint32_t)120 << 16));        // lui $v0,0x78
    SET_GPR_S32(ctx, 15, 63);                                   // addiu $t7,$zero,0x3F: slot counter
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 0xB00)); // addiu $v0,$v0,0xB00: base 0x780B00
    SET_GPR_U64(ctx, 8, GPR_U64(ctx, 2));                       // daddu $t0,$v0,$zero: slot cursor
    SET_GPR_S32(ctx, 14, (int32_t)ADD32(GPR_U32(ctx, 2), 6));   // addiu $t6,$v0,0x6: ring cursor
label_1840d8:
    SET_GPR_S32(ctx, 2, (int32_t)(int16_t)g.ld16(GPR_U32(ctx, 8) + 0x400)); // lh $v0,0x400($t0): active flag
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 0))                     // beql $v0 -> next slot, no clear
    {
        SET_GPR_S32(ctx, 15, (int32_t)ADD32(GPR_U32(ctx, 15), -1)); // delay: t7 -= 1, taken only
        goto label_184230;
    }
    SET_GPR_ZE32(ctx, 3, g.ld8(GPR_U32(ctx, 8) + 0x407));       // lbu $v1,0x407($t0): flags
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) & 1);                   // andi $v0,$v1,0x1
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 0))                     // bnel $v0 -> next slot, no clear
    {
        SET_GPR_S32(ctx, 15, (int32_t)ADD32(GPR_U32(ctx, 15), -1)); // delay: t7 -= 1, taken only
        goto label_184230;
    }
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) & 0x10);                // andi $v0,$v1,0x10
    {
        const bool bnez1840f8 = GPR_U64(ctx, 2) != GPR_U64(ctx, 0); // bnez decision: read pre-delay
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) & 2);               // delay: andi $v0,$v1,0x2, both paths
        if (bnez1840f8)                                         // bnez $v0 -> label_184110
            goto label_184110;
    }
    SET_GPR_ZE32(ctx, 2, g.ld16(GPR_U32(ctx, 8) + 0x402));      // lhu $v0,0x402($t0)
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 1));    // addiu $v0,$v0,0x1
    g.st16(GPR_U32(ctx, 8) + 0x402, (uint16_t)GPR_U32(ctx, 2)); // sh $v0,0x402($t0)
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) & 2);                   // andi $v0,$v1,0x2
label_184110:
    SET_GPR_ZE32(ctx, 10, g.ld8(GPR_U32(ctx, 8) + 0x405));      // delay: lbu $t2, both paths: head index
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 0))                     // beqz $v0 -> label_1841a0 (loop B)
        goto label_1841a0;
    SET_GPR_ZE32(ctx, 7, g.ld8(GPR_U32(ctx, 8) + 0x404));       // lbu $a3,0x404($t0): current index
    SET_GPR_U64(ctx, 13, GPR_U64(ctx, 10));                     // delay: move $t5,$t2, both paths
    if (GPR_U64(ctx, 7) == GPR_U64(ctx, 10))                    // beq $a3,$t2 -> clear slot
        goto label_184228;
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 7) & 0xFF);                // andi $v0,$a3,0xFF
    SET_GPR_S32(ctx, 3, (int32_t)(int16_t)g.ld16(GPR_U32(ctx, 8) + 0x402)); // lh $v1,0x402($t0)
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 3));             // sll $v0,$v0,3
    SET_GPR_S32(ctx, 5, (int32_t)(int16_t)g.ld16(GPR_U32(ctx, 8) + 0x408)); // lh $a1,0x408($t0): limit
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 14), GPR_U32(ctx, 2))); // addu $v0,$t6,$v0: ring entry
    SET_GPR_U64(ctx, 12, GPR_U64(ctx, 14));                     // daddu $t4,$t6,$zero
    SET_GPR_S32(ctx, 4, (int32_t)(int16_t)g.ld16(GPR_U32(ctx, 2))); // lh $a0,0($v0): ring payload
    SET_GPR_ZE32(ctx, 11, g.ld16(GPR_U32(ctx, 8) + 0x402));     // lhu $t3,0x402($t0)
    SET_GPR_S32(ctx, 3, (int32_t)SUB32(GPR_U32(ctx, 3), GPR_U32(ctx, 4))); // subu $v1,$v1,$a0
    SET_GPR_U64(ctx, 3, ((int64_t)GPR_S64(ctx, 3) < (int64_t)GPR_S64(ctx, 5)) ? 1 : 0); // slt $v1,$v1,$a1
    SET_GPR_ZE32(ctx, 9, g.ld16(GPR_U32(ctx, 8) + 0x408));      // delay: lhu $t1, both paths
    if (GPR_U64(ctx, 3) != GPR_U64(ctx, 0))                     // bnez $v1 -> label_18421c
        goto label_18421c;
label_184158:
    for (;;)                                                    // loop A: forward walk
    {
        SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 7), 2)); // addiu $v0,$a3,0x2
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) & 0x7F);            // andi $v0,$v0,0x7F
        g.st8(GPR_U32(ctx, 8) + 0x404, (uint8_t)GPR_U32(ctx, 2)); // beq delay: sb $v0, always
        if (GPR_U64(ctx, 2) == GPR_U64(ctx, 13))                // beq $v0,$t5 -> clear slot
            goto label_184228;
        SET_GPR_U64(ctx, 6, GPR_U64(ctx, 2) & 0xFF);            // andi $a2,$v0,0xFF
        SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 11), 16));       // sll $v1,$t3,16
        SET_GPR_S32(ctx, 4, SLL32(GPR_U32(ctx, 6), 3));         // sll $a0,$a2,3
        SET_GPR_S32(ctx, 3, SRA32(GPR_S32(ctx, 3), 16));        // sra $v1,$v1,16: signext(t3)
        SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 12), GPR_U32(ctx, 4))); // addu $a0,$t4,$a0
        SET_GPR_S32(ctx, 5, SLL32(GPR_U32(ctx, 9), 16));        // sll $a1,$t1,16
        SET_GPR_S32(ctx, 2, (int32_t)(int16_t)g.ld16(GPR_U32(ctx, 4))); // lh $v0,0($a0): ring payload
        SET_GPR_S32(ctx, 5, SRA32(GPR_S32(ctx, 5), 16));        // sra $a1,$a1,16: signext(t1)
        SET_GPR_S32(ctx, 3, (int32_t)SUB32(GPR_U32(ctx, 3), GPR_U32(ctx, 2))); // subu $v1,$v1,$v0
        SET_GPR_U64(ctx, 3, ((int64_t)GPR_S64(ctx, 3) < (int64_t)GPR_S64(ctx, 5)) ? 1 : 0); // slt $v1,$v1,$a1
        SET_GPR_U64(ctx, 7, GPR_U64(ctx, 6));                   // beqz delay: daddu $a3,$a2, always
        if (GPR_U64(ctx, 3) != GPR_U64(ctx, 0))                 // beqz $v1 not taken -> b to label_184220
            break;
        if (g.backedge(0x184158, 46))
            return;
    }
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 7) & 0xFF);                // b delay: andi $v0,$a3,0xFF, always
    goto label_184220;
label_1841a0:
    SET_GPR_ZE32(ctx, 7, g.ld8(GPR_U32(ctx, 8) + 0x404));       // lbu $a3,0x404($t0)
    SET_GPR_U64(ctx, 9, GPR_U64(ctx, 10) & 0xFF);               // andi $t1,$t2,0xFF: head
    SET_GPR_U64(ctx, 5, GPR_U64(ctx, 7));                       // delay: move $a1,$a3, both paths
    if (GPR_U64(ctx, 7) == GPR_U64(ctx, 9))                     // beq $a3,$t1 -> clear slot
        goto label_184228;
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 5) & 0xFF);                // andi $v1,$a1,0xFF
    SET_GPR_S32(ctx, 6, (int32_t)(int16_t)g.ld16(GPR_U32(ctx, 8) + 0x402)); // lh $a2,0x402($t0)
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 3), 3));             // sll $v1,$v1,3
    SET_GPR_S32(ctx, 4, (int32_t)(int16_t)g.ld16(GPR_U32(ctx, 8) + 0x408)); // lh $a0,0x408($t0): limit
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 14), GPR_U32(ctx, 3))); // addu $v1,$t6,$v1: ring entry
    SET_GPR_S32(ctx, 2, (int32_t)(int16_t)g.ld16(GPR_U32(ctx, 3))); // lh $v0,0($v1): ring payload
    SET_GPR_S32(ctx, 2, (int32_t)SUB32(GPR_U32(ctx, 6), GPR_U32(ctx, 2))); // subu $v0,$a2,$v0
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 2) < (int64_t)GPR_S64(ctx, 4)) ? 1 : 0); // slt $v0,$v0,$a0
    SET_GPR_U64(ctx, 11, GPR_U64(ctx, 14));                     // bnez delay: daddu $t3,$t6, always
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 0))                     // bnez $v0 -> label_18421c
        goto label_18421c;
    SET_GPR_U64(ctx, 7, GPR_U64(ctx, 6));                       // daddu $a3,$a2,$zero
    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 4));                       // daddu $a2,$a0,$zero
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 5), 1));    // addiu $v0,$a1,0x1
label_1841e8:
    for (;;)                                                    // loop B: alternate walk
    {
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) & 0x7F);            // andi $v0,$v0,0x7F
        SET_GPR_U64(ctx, 5, GPR_U64(ctx, 2));                   // daddu $a1,$v0,$zero
        g.st8(GPR_U32(ctx, 8) + 0x404, (uint8_t)GPR_U32(ctx, 2)); // beq delay: sb $v0, always
        if (GPR_U64(ctx, 5) == GPR_U64(ctx, 9))                 // beq $a1,$t1 -> clear slot
            goto label_184228;
        SET_GPR_U64(ctx, 4, GPR_U64(ctx, 2) & 0xFF);            // andi $a0,$v0,0xFF
        SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 4), 3));         // sll $v1,$a0,3
        SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 11), GPR_U32(ctx, 3))); // addu $v1,$t3,$v1
        SET_GPR_S32(ctx, 2, (int32_t)(int16_t)g.ld16(GPR_U32(ctx, 3))); // lh $v0,0($v1): ring payload
        SET_GPR_S32(ctx, 2, (int32_t)SUB32(GPR_U32(ctx, 7), GPR_U32(ctx, 2))); // subu $v0,$a3,$v0
        SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 2) < (int64_t)GPR_S64(ctx, 6)) ? 1 : 0); // slt $v0,$v0,$a2
        const bool cont = GPR_U64(ctx, 2) == GPR_U64(ctx, 0);   // beqz taken -> keep walking; read pre-delay
        SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 5), 1)); // delay: addiu $v0,$a1,0x1, always
        if (!cont)                                              // beqz not taken -> daddu $a3,$a0
            break;
        if (g.backedge(0x1841e8, 27))
            return;
    }
    SET_GPR_U64(ctx, 7, GPR_U64(ctx, 4));                       // daddu $a3,$a0,$zero
label_18421c:
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 7) & 0xFF);                // andi $v0,$a3,0xFF
label_184220:
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 10))                    // bnel $v0,$t2 -> next slot, no clear
    {
        SET_GPR_S32(ctx, 15, (int32_t)ADD32(GPR_U32(ctx, 15), -1)); // delay: t7 -= 1, taken only
        goto label_184230;
    }
label_184228:
    g.st16(GPR_U32(ctx, 8) + 0x400, 0);                         // sh $zero,0x400($t0): clear active flag
    SET_GPR_S32(ctx, 15, (int32_t)ADD32(GPR_U32(ctx, 15), -1)); // addiu $t7,$t7,-0x1
label_184230:
    SET_GPR_S32(ctx, 14, (int32_t)ADD32(GPR_U32(ctx, 14), 0x410)); // addiu $t6,$t6,0x410
    SET_GPR_S32(ctx, 8, (int32_t)ADD32(GPR_U32(ctx, 8), 0x410));   // delay: addiu $t0,$t0,0x410, both paths
    if ((int64_t)GPR_S64(ctx, 15) >= 0)                         // bgez $t7 -> next slot
    {
        if (g.backedge(0x1840d8, 7))
            return;
        goto label_1840d8;
    }
    g.ret();                                                    // jr $ra, no delay slot
}


// void findLightsAtPoint(Point3 &pt, Light **out, int max): quantizes pt's float coords into
// lightGrid cell indices like lightAdd ((int)c + 11520) >> 8, clamped into 0..89 (off-grid
// axes collapse to the bucket edge via movz/movn), walks the x-cell rectangle of the scene
// light table at 0x4F40F0, and for each cell head follows the node chain testing the point
// against the node's box floats (+0x1C center, +0x30/+0x34/+0x38 half extents); passing nodes
// whose type byte (+0x8) equals the word at $gp-0x3F44 are copied into out until max-1 of them,
// then out is NULL-terminated. The Point3 is first copied to the stack frame via the ldl/ldr/
// sdl/sdr dance and read back with lwc1. Mirrors the generated CFG instruction by instruction;
// resume pcs 0x13c5d8/0x13c5f8/0x13c618 skip the entry charge like the switch. Likely branches
// (bnezl/beqzl/bneql/bc1tl) run their delay slot only when taken; plain beqz/bnez always do.
static inline void cOltS(R5900Context *ctx, float a, float b)
{
    ctx->fcr31 = FPU_C_OLT_S(a, b) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000); // c.olt.s
}

void findLightsAtPoint(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    switch (ctx->pc)
    {
    case 0x13c5d8u:
        goto label_13c5d8;
    case 0x13c5f8u:
        goto label_13c5f8;
    case 0x13c618u:
        goto label_13c618;
    default:
        break;
    }
    g.charge(116);
    SET_GPR_S32(ctx, 29, (int32_t)ADD32(GPR_U32(ctx, 29), -0x20));      // addiu $sp,$sp,-0x20
    SET_GPR_U64(ctx, 25, GPR_U64(ctx, 5));                              // daddu $t9,$a1: out base
    WRITE64(ADD32(GPR_U32(ctx, 29), 16), GPR_U64(ctx, 16));             // sd $s0,0x10($sp)
    SET_GPR_U64(ctx, 16, GPR_U64(ctx, 6));                              // daddu $s0,$a2: max
    SET_GPR_U64(ctx, 10, 0);                                            // daddu $t2,$zero: x cell
    SET_GPR_U64(ctx, 14, GPR_U64(ctx, 29));                             // daddu $t6,$sp: pt copy
    { // ldl $v0,0x7($a0)
        uint32_t addr = ADD32(GPR_U32(ctx, 4), 7);
        uint32_t aligned_addr = addr & ~7u;
        uint32_t offset = addr & 7u;
        uint64_t mem = READ64(aligned_addr);
        uint32_t shift = (7u - offset) << 3;
        uint64_t keepMask = (shift == 0) ? 0ull : ((1ull << shift) - 1ull);
        SET_GPR_U64(ctx, 2, (GPR_U64(ctx, 2) & keepMask) | (mem << shift));
    }
    { // ldr $v0,0x0($a0)
        uint32_t addr = ADD32(GPR_U32(ctx, 4), 0);
        uint32_t aligned_addr = addr & ~7u;
        uint32_t offset = addr & 7u;
        uint64_t mem = READ64(aligned_addr);
        uint32_t shift = offset << 3;
        uint64_t keepMask = (offset == 0) ? 0ull : (0xFFFFFFFFFFFFFFFFull << ((8u - offset) << 3));
        SET_GPR_U64(ctx, 2, (GPR_U64(ctx, 2) & keepMask) | (mem >> shift));
    }
    SET_GPR_S32(ctx, 3, (int32_t)READ32(ADD32(GPR_U32(ctx, 4), 8)));    // lw $v1,0x8($a0): z
    { // sdl $v0,0x7($sp)
        uint32_t addr = ADD32(GPR_U32(ctx, 29), 7);
        uint32_t aligned_addr = addr & ~7u;
        uint32_t offset = addr & 7u;
        uint32_t shift = (7u - offset) << 3;
        uint64_t mask = 0xFFFFFFFFFFFFFFFFull >> shift;
        uint64_t old_data = READ64(aligned_addr);
        uint64_t val = GPR_U64(ctx, 2);
        uint64_t new_data = (old_data & ~mask) | ((val >> shift) & mask);
        WRITE64(aligned_addr, new_data);
    }
    { // sdr $v0,0x0($sp)
        uint32_t addr = ADD32(GPR_U32(ctx, 29), 0);
        uint32_t aligned_addr = addr & ~7u;
        uint32_t offset = addr & 7u;
        uint32_t shift = offset << 3;
        uint64_t mask = 0xFFFFFFFFFFFFFFFFull << shift;
        uint64_t old_data = READ64(aligned_addr);
        uint64_t val = GPR_U64(ctx, 2);
        uint64_t new_data = (old_data & ~mask) | ((val << shift) & mask);
        WRITE64(aligned_addr, new_data);
    }
    SET_GPR_U64(ctx, 11, 0);                                            // daddu $t3,$zero: found count
    WRITE32(ADD32(GPR_U32(ctx, 29), 8), GPR_U32(ctx, 3));              // sw $v1,0x8($sp): z slot
    SET_GPR_S32(ctx, 7, 89);                                           // addiu $a3,$zero,0x59: clamp
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 29), 4));                     // lwc1 $f1,0x4($sp): y
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 29), 0));                     // lwc1 $f0,0x0($sp): x
    { int32_t tmp = FPU_CVT_W_S(ctx->f[1]); std::memcpy(&ctx->f[2], &tmp, sizeof(tmp)); } // cvt.w.s $f2,$f1
    { uint32_t bits; std::memcpy(&bits, &ctx->f[2], sizeof(bits)); SET_GPR_U32(ctx, 2, bits); } // mfc1 $v0,$f2
    { int32_t tmp = FPU_CVT_W_S(ctx->f[0]); std::memcpy(&ctx->f[1], &tmp, sizeof(tmp)); } // cvt.w.s $f1,$f0
    { uint32_t bits; std::memcpy(&bits, &ctx->f[1], sizeof(bits)); SET_GPR_U32(ctx, 4, bits); } // mfc1 $a0,$f1
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 2), 11820));       // addiu $v1,$v0,0x2E2C
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 11220));       // addiu $v0,$v0,0x2BD4
    SET_GPR_S32(ctx, 2, SRA32(GPR_S32(ctx, 2), 8));                    // sra $v0,$v0,8
    SET_GPR_S32(ctx, 15, SRA32(GPR_S32(ctx, 3), 8));                   // sra $t7,$v1,8
    SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 4), 11820));       // addiu $a2,$a0,0x2E2C
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 4), 11220));       // addiu $a0,$a0,0x2BD4
    SET_GPR_U64(ctx, 5, ((int64_t)GPR_S64(ctx, 2) < 0) ? 1 : 0);       // slti $a1,$v0,0
    SET_GPR_U64(ctx, 3, ((int64_t)GPR_S64(ctx, 15) < 90) ? 1 : 0);     // slti $v1,$t7,0x5A
    SET_GPR_S32(ctx, 24, SRA32(GPR_S32(ctx, 4), 8));                   // sra $t8,$a0,8
    if (GPR_U64(ctx, 3) == 0) SET_GPR_U64(ctx, 15, GPR_U64(ctx, 7));   // movz $t7,$a3,$v1: clamp >=90
    if (GPR_U64(ctx, 5) == 0) SET_GPR_U64(ctx, 10, GPR_U64(ctx, 2));   // movz $t2,$v0,$a1: clamp <0
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 24) < 0) ? 1 : 0);      // slti $v0,$t8,0
    SET_GPR_S32(ctx, 6, SRA32(GPR_S32(ctx, 6), 8));                    // sra $a2,$a2,8
    SET_GPR_U64(ctx, 4, ((int64_t)GPR_S64(ctx, 15) < (int64_t)GPR_S64(ctx, 10)) ? 1 : 0); // slt $a0,$t7,$t2
    SET_GPR_U64(ctx, 3, ((int64_t)GPR_S64(ctx, 6) < 90) ? 1 : 0);      // slti $v1,$a2,0x5A
    if (GPR_U64(ctx, 2) != 0) SET_GPR_U64(ctx, 24, 0);                 // movn $t8,$zero,$v0: clamp <0
    if (GPR_U64(ctx, 3) == 0) SET_GPR_U64(ctx, 6, GPR_U64(ctx, 7));    // bnez delay: movz $a2,$a3,$v1, always
    if (GPR_U64(ctx, 4) != 0)                                          // bnez $a0 -> exit
        goto label_13c6e0;
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 10), 1));                   // sll $v0,$t2,1
    SET_GPR_S32(ctx, 4, (int32_t)((uint32_t)79 << 16));                // lui $a0,0x4F
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 10))); // addu $v0,$v0,$t2: x*3
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 4), 16624));       // addiu $a0,$a0,0x40F0: table base
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 2), 4));                    // sll $v1,$v0,4
    SET_GPR_S32(ctx, 13, (int32_t)SUB32(GPR_U32(ctx, 3), GPR_U32(ctx, 2))); // subu $t5,$v1,$v0: x*15 stride
label_13c5d8:
    SET_GPR_U64(ctx, 8, GPR_U64(ctx, 24));                             // daddu $t0,$t8: y cell? (mirror)
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 6) < (int64_t)GPR_S64(ctx, 8)) ? 1 : 0); // slt $v0,$a2,$t0
    if (GPR_U64(ctx, 2) != 0)                                         // bnezl -> 13c6d4, delay taken only
    {
        SET_GPR_S32(ctx, 10, (int32_t)ADD32(GPR_U32(ctx, 10), 1));     // delay: addiu $t2,$t2,1
        goto label_13c6d4;
    }
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 13), 1));                   // sll $v0,$t5,1
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 8))); // addu $v0,$v0,$t0
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                    // sll $v0,$v0,2
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 4))); // addu $t1,$v0,$a0: cell slot
label_13c5f8:
    SET_GPR_S32(ctx, 5, (int32_t)READ32(ADD32(GPR_U32(ctx, 9), 0)));   // lw $a1,0($t1): cell chain head
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 11), 2));                   // beqz delay: sll $v0,$t3,2, always
    if (GPR_U64(ctx, 5) == 0)                                          // empty cell -> next y row
        goto label_13c6c0;
    ctx->f[4] = g.ldf(GPR_U32(ctx, 14));                               // lwc1 $f4,0x0($t6): pt x
    SET_GPR_S32(ctx, 7, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 25))); // addu $a3,$v0,$t9: out cursor
    SET_GPR_S32(ctx, 12, (int32_t)ADD32(GPR_U32(ctx, 16), -1));        // addiu $t4,$s0,-1: count limit
    ctx->f[5] = FPU_MOV_S(ctx->f[4]);                                 // mov.s $f5,$f4
    ctx->f[3] = g.ldf(GPR_U32(ctx, 5) + 0x1C);                         // lwc1 $f3,0x1C($a1): node center
label_13c618:
    // Six box tests per node; each failure advances $a1 to the next node (delay lw $a1,0($a1))
    // and jumps to the chain backedge. f1 = node extent, f3 = center, f4/f5 = pt x, f2 = pt y/z.
    ctx->f[1] = g.ldf(GPR_U32(ctx, 5) + 0x30);                         // lwc1 $f1,0x30($a1)
    ctx->f[0] = FPU_ADD_S(ctx->f[1], ctx->f[3]);                       // add.s $f0,$f1,$f3
    cOltS(ctx, ctx->f[0], ctx->f[5]);                                 // c.olt.s $f0,$f5
    if (ctx->fcr31 & 0x800000)                                         // bc1tl taken only
    {
        SET_GPR_S32(ctx, 5, (int32_t)READ32(GPR_U32(ctx, 5)));         // delay: lw $a1,0($a1)
        goto label_13c6b8;
    }
    ctx->f[0] = FPU_SUB_S(ctx->f[1], ctx->f[3]);                       // sub.s $f0,$f1,$f3
    cOltS(ctx, ctx->f[4], ctx->f[0]);                                 // c.olt.s $f4,$f0
    if (ctx->fcr31 & 0x800000)                                         // bc1tl taken only
    {
        SET_GPR_S32(ctx, 5, (int32_t)READ32(GPR_U32(ctx, 5)));         // delay: lw $a1,0($a1)
        goto label_13c6b8;
    }
    ctx->f[1] = g.ldf(GPR_U32(ctx, 5) + 0x34);                         // lwc1 $f1,0x34($a1)
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 14), 4));                     // lwc1 $f2,0x4($t6): pt y
    ctx->f[0] = FPU_ADD_S(ctx->f[1], ctx->f[3]);                       // add.s $f0,$f1,$f3
    cOltS(ctx, ctx->f[0], ctx->f[2]);                                 // c.olt.s $f0,$f2
    if (ctx->fcr31 & 0x800000)                                         // bc1tl taken only
    {
        SET_GPR_S32(ctx, 5, (int32_t)READ32(GPR_U32(ctx, 5)));         // delay: lw $a1,0($a1)
        goto label_13c6b8;
    }
    ctx->f[0] = FPU_SUB_S(ctx->f[1], ctx->f[3]);                       // sub.s $f0,$f1,$f3
    cOltS(ctx, ctx->f[2], ctx->f[0]);                                 // c.olt.s $f2,$f0
    if (ctx->fcr31 & 0x800000)                                         // bc1tl taken only
    {
        SET_GPR_S32(ctx, 5, (int32_t)READ32(GPR_U32(ctx, 5)));         // delay: lw $a1,0($a1)
        goto label_13c6b8;
    }
    ctx->f[1] = g.ldf(GPR_U32(ctx, 5) + 0x38);                         // lwc1 $f1,0x38($a1)
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 14), 8));                     // lwc1 $f2,0x8($t6): pt z
    ctx->f[0] = FPU_ADD_S(ctx->f[1], ctx->f[3]);                       // add.s $f0,$f1,$f3
    cOltS(ctx, ctx->f[0], ctx->f[2]);                                 // c.olt.s $f0,$f2
    if (ctx->fcr31 & 0x800000)                                         // bc1tl taken only
    {
        SET_GPR_S32(ctx, 5, (int32_t)READ32(GPR_U32(ctx, 5)));         // delay: lw $a1,0($a1)
        goto label_13c6b8;
    }
    ctx->f[0] = FPU_SUB_S(ctx->f[1], ctx->f[3]);                       // sub.s $f0,$f1,$f3
    cOltS(ctx, ctx->f[2], ctx->f[0]);                                 // c.olt.s $f2,$f0
    if (ctx->fcr31 & 0x800000)                                         // bc1tl taken only
    {
        SET_GPR_S32(ctx, 5, (int32_t)READ32(GPR_U32(ctx, 5)));         // delay: lw $a1,0($a1)
        goto label_13c6b8;
    }
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 11) < (int64_t)GPR_S64(ctx, 12)) ? 1 : 0); // slt $v0,$t3,$t4
    if (GPR_U64(ctx, 2) == 0)                                         // beql: full -> next node, delay taken only
    {
        SET_GPR_S32(ctx, 5, (int32_t)READ32(GPR_U32(ctx, 5)));         // delay: lw $a1,0($a1)
        goto label_13c6b8;
    }
    SET_GPR_S32(ctx, 3, (int8_t)READ8(ADD32(GPR_U32(ctx, 5), 8)));     // lb $v1,0x8($a1): type byte
    SET_GPR_S32(ctx, 2, (int32_t)READ32(ADD32(GPR_U32(ctx, 28), 4294951100))); // lw $v0,-0x3F44($gp)
    if (GPR_U64(ctx, 3) != GPR_U64(ctx, 2))                          // bnel: wrong type -> next node
    {
        SET_GPR_S32(ctx, 5, (int32_t)READ32(GPR_U32(ctx, 5)));         // delay: lw $a1,0($a1), taken only
        goto label_13c6b8;
    }
    WRITE32(GPR_U32(ctx, 7), GPR_U32(ctx, 5));                        // sw $a1,0($a3): record node
    SET_GPR_S32(ctx, 7, (int32_t)ADD32(GPR_U32(ctx, 7), 4));          // addiu $a3,$a3,4
    SET_GPR_S32(ctx, 11, (int32_t)ADD32(GPR_U32(ctx, 11), 1));        // addiu $t3,$t3,1
    SET_GPR_S32(ctx, 5, (int32_t)READ32(GPR_U32(ctx, 5)));            // lw $a1,0($a1): next node
label_13c6b8:
    if (GPR_U64(ctx, 5) != 0)                                         // bnel $a1,$zero likely -> walk again
    {
        ctx->f[3] = g.ldf(GPR_U32(ctx, 5) + 0x1C);                    // delay: lwc1 $f3,0x1C($a1)
        if (g.backedge(0x13c618, 90))
            return;
        goto label_13c618;
    }
label_13c6c0:
    SET_GPR_S32(ctx, 8, (int32_t)ADD32(GPR_U32(ctx, 8), 1));          // addiu $t0,$t0,1
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 6) < (int64_t)GPR_S64(ctx, 8)) ? 1 : 0); // slt $v0,$a2,$t0
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 9), 4));          // beqz delay: addiu $t1,$t1,4, always
    if (GPR_U64(ctx, 2) == 0)                                         // more rows -> next cell slot
    {
        if (g.backedge(0x13c5f8, 3))
            return;
        goto label_13c5f8;
    }
    SET_GPR_S32(ctx, 10, (int32_t)ADD32(GPR_U32(ctx, 10), 1));        // addiu $t2,$t2,1: next x cell
label_13c6d4:
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 15) < (int64_t)GPR_S64(ctx, 10)) ? 1 : 0); // slt $v0,$t7,$t2
    SET_GPR_S32(ctx, 13, (int32_t)ADD32(GPR_U32(ctx, 13), 45));       // beqz delay: addiu $t5,$t5,0x2D, always
    if (GPR_U64(ctx, 2) == 0)                                         // more x cells -> next row
    {
        if (g.backedge(0x13c5d8, 3))
            return;
        goto label_13c5d8;
    }
label_13c6e0:
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 11), 2));                  // sll $v0,$t3,2
    SET_GPR_U64(ctx, 16, READ64(ADD32(GPR_U32(ctx, 29), 16)));        // ld $s0,0x10($sp)
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 25))); // addu $v0,$v0,$t9
    WRITE32(ADD32(GPR_U32(ctx, 2), 0), 0);                            // sw $zero,0($v0): NULL-terminate
    SET_GPR_S32(ctx, 29, (int32_t)ADD32(GPR_U32(ctx, 29), 32));       // jr delay: addiu $sp,$sp,0x20
    g.ret();                                                          // jr $ra
}



// void findLightsInBox_forWorld(G3Box *box, Light **out, int max): quantizes the box's six
// float coords into lightGrid cell indices ((int)c + 11220/11820) >> 8 -- axis-1 min/max land
// in $t4/$t8 (outer loop, clamped >=0 / <=89), axis-0 min/max in $a1/$a2 (row loop, clamped
// >=0 via movn / <=89 via the bnez delay movz); an empty axis-1 range (t8 < t4) exits at once.
// For each axis-1 cell row it walks the contiguous axis-0 cells of the 90x90 word bucket grid
// at 0x4F40F0 (cell = table + (2*$t7 + $t1)*4, $t7 = 45*$t4 growing by 45 per row), and for
// each cell head follows the node chain: a node with zero extent (+0x24, c.eq.s against $f4=0)
// is skipped; otherwise its center +0x30/+0x34/+0x38 +- extent must overlap the box floats on
// the stack (min sp+0/4/8, max sp+0xC/0x10/0x14); a node that passes and whose type byte (+0x8)
// equals the word at $gp-0x3F44 is copied into out until max-1 of them; out is NULL-terminated
// and the terminator address returned. The box is copied to the stack frame via the ldl/ldr/
// sdl/sdr dance and read back with lwc1; the six cvt.w.s/mfc1 pairs quantize straight from it.
// Mirrors the generated CFG instruction by instruction; resume pcs 0x13c7d8/0x13c7f8/0x13c818
// skip the entry charge like the switch. Plain branches (beqz/bnez) run their delay slot on both
// paths; likely branches (bnel/beql/bc1tl) only when taken.
static inline void cEqS(R5900Context *ctx, float a, float b)
{
    ctx->fcr31 = FPU_C_EQ_S(a, b) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000); // c.eq.s
}

void findLightsInBox_forWorld(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    switch (ctx->pc)
    {
    case 0x13c7d8u:
        goto label_13c7d8;
    case 0x13c7f8u:
        goto label_13c7f8;
    case 0x13c818u:
        goto label_13c818;
    default:
        break;
    }
    g.charge(135);
    SET_GPR_S32(ctx, 29, (int32_t)ADD32(GPR_U32(ctx, 29), -0x30));                 // addiu $sp,$sp,-0x30
    SET_GPR_U64(ctx, 25, GPR_U64(ctx, 5));                                         // daddu $t9,$a1: out base
    WRITE64(ADD32(GPR_U32(ctx, 29), 32), GPR_U64(ctx, 16));                        // sd $s0,0x20($sp)
    SET_GPR_U64(ctx, 16, GPR_U64(ctx, 6));                                         // daddu $s0,$a2: max
    SET_GPR_U64(ctx, 12, 0);                                                       // daddu $t4,$zero: axis-1 min cell
    SET_GPR_U64(ctx, 11, GPR_U64(ctx, 29));                                        // daddu $t3,$sp: box copy
    { // box copy: ldl/ldr pairs read 8 bytes each from $a0+0/8/0x10 into $v0/$v1/$a3 ...
        uint64_t v0 = 0, v1 = 0, v3 = 0;
        const uint32_t a0 = GPR_U32(ctx, 4);
        auto pair = [&](uint32_t base, int loff, int roff, uint64_t &out) {
            uint32_t la = ADD32(base, (uint32_t)loff), ra = ADD32(base, (uint32_t)roff);
            uint64_t lm = READ64(la & ~7u), rm = READ64(ra & ~7u);
            uint32_t lo = la & 7u, ro = ra & 7u;
            uint32_t lsh = (7u - lo) << 3, rsh = ro << 3;
            uint64_t lkeep = (lsh == 0) ? 0ull : ((1ull << lsh) - 1ull);
            uint64_t rkeep = (ro == 0) ? 0ull : (0xFFFFFFFFFFFFFFFFull << ((8u - ro) << 3));
            out = ((out & lkeep) | (lm << lsh));
            out = (out & rkeep) | (rm >> rsh);
        };
        pair(a0, 7, 0, v0);
        pair(a0, 15, 8, v1);
        pair(a0, 23, 16, v3);
        const uint32_t sp = GPR_U32(ctx, 29);
        auto store = [&](uint32_t base, int loff, int roff, uint64_t val) {
            uint32_t la = ADD32(base, (uint32_t)loff), ra = ADD32(base, (uint32_t)roff);
            uint32_t lo = la & 7u, ro = ra & 7u;
            uint32_t lsh = (7u - lo) << 3, rsh = ro << 3;
            uint64_t lmask = 0xFFFFFFFFFFFFFFFFull >> lsh;
            uint64_t rmask = 0xFFFFFFFFFFFFFFFFull << rsh;
            WRITE64(la & ~7u, (READ64(la & ~7u) & ~lmask) | ((val >> lsh) & lmask));
            WRITE64(ra & ~7u, (READ64(ra & ~7u) & ~rmask) | ((val << rsh) & rmask));
        };
        store(sp, 7, 0, v0);
        store(sp, 15, 8, v1);
        store(sp, 23, 16, v3);
    }
    SET_GPR_U64(ctx, 13, 0);                                                       // daddu $t5,$zero: found count
    SET_GPR_S32(ctx, 7, 89);                                                      // addiu $a3,$zero,0x59: clamp
    { // six lwc1/cvt.w.s/mfc1 pairs quantize the box floats into cell indices
        const uint32_t sp = GPR_U32(ctx, 29);
        const float f4 = g.ldf(sp + 4);                                           // lwc1 $f0,0x4($sp)
        const float f10 = g.ldf(sp + 0x10);                                       // lwc1 $f2,0x10($sp)
        SET_GPR_S32(ctx, 3, FPU_CVT_W_S(f4));                                     // cvt.w.s $f1,$f0; mfc1 $v1
        const float f0 = g.ldf(sp + 0);                                           // lwc1 $f1,0x0($sp)
        SET_GPR_S32(ctx, 2, FPU_CVT_W_S(f10));                                    // cvt.w.s $f0,$f2; mfc1 $v0
        const float fc = g.ldf(sp + 0xC);                                         // lwc1 $f0,0xC($sp)
        SET_GPR_S32(ctx, 5, FPU_CVT_W_S(f0));                                     // cvt.w.s $f2,$f1; mfc1 $a1
        SET_GPR_S32(ctx, 6, FPU_CVT_W_S(fc));                                     // cvt.w.s $f1,$f0; mfc1 $a2
    }
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), 11220));                 // addiu $v1,$v1,0x2BD4
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 11820));                 // addiu $v0,$v0,0x2E2C
    SET_GPR_S32(ctx, 3, SRA32(GPR_S32(ctx, 3), 8));                              // sra $v1,$v1,8
    SET_GPR_S32(ctx, 24, SRA32(GPR_S32(ctx, 2), 8));                             // sra $t8,$v0,8
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 3) < 0) ? 1 : 0);                 // slti $v0,$v1,0
    SET_GPR_U64(ctx, 4, ((int64_t)GPR_S64(ctx, 24) < 90) ? 1 : 0);               // slti $a0,$t8,0x5A
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 5), 11220));                 // addiu $a1,$a1,0x2BD4
    SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 6), 11820));                 // addiu $a2,$a2,0x2E2C
    if (GPR_U64(ctx, 2) == 0) SET_GPR_U64(ctx, 12, GPR_U64(ctx, 3));             // movz $t4,$v1,$v0: clamp >=0
    SET_GPR_S32(ctx, 5, SRA32(GPR_S32(ctx, 5), 8));                              // sra $a1,$a1,8
    SET_GPR_S32(ctx, 6, SRA32(GPR_S32(ctx, 6), 8));                              // sra $a2,$a2,8
    if (GPR_U64(ctx, 4) == 0) SET_GPR_U64(ctx, 24, GPR_U64(ctx, 7));             // movz $t8,$a3,$a0: clamp <=89
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 5) < 0) ? 1 : 0);                 // slti $v0,$a1,0
    SET_GPR_U64(ctx, 3, ((int64_t)GPR_S64(ctx, 6) < 90) ? 1 : 0);                // slti $v1,$a2,0x5A
    SET_GPR_U64(ctx, 4, ((int64_t)GPR_S64(ctx, 24) < (int64_t)GPR_S64(ctx, 12)) ? 1 : 0); // slt $a0,$t8,$t4
    if (GPR_U64(ctx, 2) != 0) SET_GPR_U64(ctx, 5, 0);                            // movn $a1,$zero,$v0: clamp >=0
    if (GPR_U64(ctx, 3) == 0) SET_GPR_U64(ctx, 6, GPR_U64(ctx, 7));              // bnez delay: movz $a2,$a3,$v1, always
    if (GPR_U64(ctx, 4) != 0)                                                     // bnez $a0: empty -> exit
        goto label_13c8fc;
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 12), 1));                             // sll $v0,$t4,1
    SET_GPR_S32(ctx, 4, (int32_t)((uint32_t)79 << 16));                          // lui $a0,0x4F
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 12)));      // addu $v0,$v0,$t4: 3*t4
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 4), 16624));                 // addiu $a0,$a0,0x40F0: grid base
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 2), 4));                              // sll $v1,$v0,4: 48*t4
    SET_GPR_S32(ctx, 15, (int32_t)SUB32(GPR_U32(ctx, 3), GPR_U32(ctx, 2)));      // subu $t7,$v1,$v0: 45*t4
label_13c7d8:                                                                    // axis-1 row head
    SET_GPR_U64(ctx, 9, GPR_U64(ctx, 5));                                        // daddu $t1,$a1: axis-0 cell
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 6) < (int64_t)GPR_S64(ctx, 9)) ? 1 : 0); // slt $v0,$a2,$t1
    if (GPR_U64(ctx, 2) != 0)                                                    // bnel: empty row -> row end
    {
        SET_GPR_S32(ctx, 12, (int32_t)ADD32(GPR_U32(ctx, 12), 1));              // delay: addiu $t4,$t4,1
        goto label_13c8f0;
    }
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 15), 1));                             // sll $v0,$t7,1
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 9)));      // addu $v0,$v0,$t1
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                              // sll $v0,$v0,2
    SET_GPR_S32(ctx, 10, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 4)));      // addu $t2,$v0,$a0: cell slot
label_13c7f8:                                                                    // cell head
    SET_GPR_S32(ctx, 7, (int32_t)READ32(GPR_U32(ctx, 10)));                      // lw $a3,0($t2): chain head
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 13), 2));                             // beqz delay: sll $v0,$t5,2, always
    if (GPR_U64(ctx, 7) == 0)                                                    // empty cell -> row end
        goto label_13c8dc;
    ctx->f[4] = 0.0f;                                                            // mtc1 $zero,$f4: zero extent
    SET_GPR_S32(ctx, 8, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 25)));      // addu $t0,$v0,$t9: out cursor
    SET_GPR_S32(ctx, 14, (int32_t)ADD32(GPR_U32(ctx, 16), -1));                  // addiu $t6,$s0,-1: count limit
    ctx->f[3] = g.ldf(GPR_U32(ctx, 7) + 0x24);                                   // lwc1 $f3,0x24($a3): extent
label_13c818:                                                                    // node head
    cEqS(ctx, ctx->f[3], ctx->f[4]);                                             // c.eq.s $f3,$f4
    if (ctx->fcr31 & 0x800000)                                                   // bc1tl taken only: zero extent
    {
        SET_GPR_S32(ctx, 7, (int32_t)READ32(GPR_U32(ctx, 7)));                  // delay: lw $a3,0($a3)
        goto label_13c8d4;
    }
    ctx->f[2] = g.ldf(GPR_U32(ctx, 7) + 0x30);                                   // lwc1 $f2,0x30($a3): center x
    ctx->f[1] = g.ldf(GPR_U32(ctx, 11));                                                       // lwc1 $f1,0($t3): box min
    ctx->f[0] = FPU_ADD_S(ctx->f[2], ctx->f[3]);                                 // add.s $f0,$f2,$f3
    cOltS(ctx, ctx->f[0], ctx->f[1]);                                            // c.lt.s $f0,$f1
    if (ctx->fcr31 & 0x800000)                                                   // below min -> next node
    {
        SET_GPR_S32(ctx, 7, (int32_t)READ32(GPR_U32(ctx, 7)));                  // delay: lw $a3,0($a3)
        goto label_13c8d4;
    }
    ctx->f[1] = FPU_SUB_S(ctx->f[2], ctx->f[3]);                                 // sub.s $f1,$f2,$f3
    ctx->f[0] = g.ldf(GPR_U32(ctx, 11) + 0xC);                                                 // lwc1 $f0,0xC($t3): box max
    cOltS(ctx, ctx->f[0], ctx->f[1]);                                            // c.lt.s $f0,$f1
    if (ctx->fcr31 & 0x800000)                                                   // above max -> next node
    {
        SET_GPR_S32(ctx, 7, (int32_t)READ32(GPR_U32(ctx, 7)));                  // delay: lw $a3,0($a3)
        goto label_13c8d4;
    }
    ctx->f[2] = g.ldf(GPR_U32(ctx, 7) + 0x34);                                   // lwc1 $f2,0x34($a3): center y
    ctx->f[1] = g.ldf(GPR_U32(ctx, 11) + 4);                                                   // lwc1 $f1,0x4($t3)
    ctx->f[0] = FPU_ADD_S(ctx->f[2], ctx->f[3]);                                 // add.s $f0,$f2,$f3
    cOltS(ctx, ctx->f[0], ctx->f[1]);                                            // c.lt.s $f0,$f1
    if (ctx->fcr31 & 0x800000)
    {
        SET_GPR_S32(ctx, 7, (int32_t)READ32(GPR_U32(ctx, 7)));                  // delay: lw $a3,0($a3)
        goto label_13c8d4;
    }
    ctx->f[1] = FPU_SUB_S(ctx->f[2], ctx->f[3]);                            // sub.s $f1,$f2,$f3
    ctx->f[0] = g.ldf(GPR_U32(ctx, 11) + 0x10);                                                // lwc1 $f0,0x10($t3)
    cOltS(ctx, ctx->f[0], ctx->f[1]);                                            // c.lt.s $f0,$f1
    if (ctx->fcr31 & 0x800000)
    {
        SET_GPR_S32(ctx, 7, (int32_t)READ32(GPR_U32(ctx, 7)));                  // delay: lw $a3,0($a3)
        goto label_13c8d4;
    }
    ctx->f[2] = g.ldf(GPR_U32(ctx, 7) + 0x38);                                   // lwc1 $f2,0x38($a3): center z
    ctx->f[1] = g.ldf(GPR_U32(ctx, 11) + 8);                                                   // lwc1 $f1,0x8($t3)
    ctx->f[0] = FPU_ADD_S(ctx->f[2], ctx->f[3]);                            // add.s $f0,$f2,$f3
    cOltS(ctx, ctx->f[0], ctx->f[1]);                                            // c.lt.s $f0,$f1
    if (ctx->fcr31 & 0x800000)
    {
        SET_GPR_S32(ctx, 7, (int32_t)READ32(GPR_U32(ctx, 7)));                  // delay: lw $a3,0($a3)
        goto label_13c8d4;
    }
    ctx->f[1] = FPU_SUB_S(ctx->f[2], ctx->f[3]);                            // sub.s $f1,$f2,$f3
    ctx->f[0] = g.ldf(GPR_U32(ctx, 11) + 0x14);                                                // lwc1 $f0,0x14($t3)
    cOltS(ctx, ctx->f[0], ctx->f[1]);                                            // c.lt.s $f0,$f1
    if (ctx->fcr31 & 0x800000)
    {
        SET_GPR_S32(ctx, 7, (int32_t)READ32(GPR_U32(ctx, 7)));                  // delay: lw $a3,0($a3)
        goto label_13c8d4;
    }
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 13) < (int64_t)GPR_S64(ctx, 14)) ? 1 : 0); // slt $v0,$t5,$t6
    if (GPR_U64(ctx, 2) == 0)                                                    // beql: full -> next node
    {
        SET_GPR_S32(ctx, 7, (int32_t)READ32(GPR_U32(ctx, 7)));                  // delay: lw $a3,0($a3)
        goto label_13c8d4;
    }
    SET_GPR_S32(ctx, 3, (int8_t)READ8(GPR_U32(ctx, 7) + 8));                    // lb $v1,0x8($a3): type byte
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 28), 4294951100)));            // lw $v0,-0x3F44($gp)
    if (GPR_U64(ctx, 3) != GPR_U64(ctx, 2))                                     // bnel: other world -> next node
    {
        SET_GPR_S32(ctx, 7, (int32_t)READ32(GPR_U32(ctx, 7)));                  // delay: lw $a3,0($a3)
        goto label_13c8d4;
    }
    WRITE32(GPR_U32(ctx, 8), GPR_U32(ctx, 7));                                   // sw $a3,0($t0): record node
    SET_GPR_S32(ctx, 8, (int32_t)ADD32(GPR_U32(ctx, 8), 4));                     // addiu $t0,$t0,4
    SET_GPR_S32(ctx, 13, (int32_t)ADD32(GPR_U32(ctx, 13), 1));                   // addiu $t5,$t5,1: found++
    SET_GPR_S32(ctx, 7, (int32_t)READ32(GPR_U32(ctx, 7)));                       // lw $a3,0($a3): next node
label_13c8d4:                                                                    // node tail
    if (GPR_U64(ctx, 7) != 0)                                                    // bnel $a3,$zero likely -> walk again
    {
        ctx->f[3] = g.ldf(GPR_U32(ctx, 7) + 0x24);                               // delay: lwc1 $f3,0x24($a3)
        if (g.backedge(0x13c818, 108))
            return;                                                              // checkpoint may yield at the node head
        goto label_13c818;
    }
label_13c8dc:                                                                    // row tail
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 9), 1));                     // addiu $t1,$t1,1
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 6) < (int64_t)GPR_S64(ctx, 9)) ? 1 : 0); // slt $v0,$a2,$t1
    SET_GPR_S32(ctx, 10, (int32_t)ADD32(GPR_U32(ctx, 10), 4));                   // beqz delay: addiu $t2,$t2,4, always
    if (GPR_U64(ctx, 2) == 0)                                                    // more axis-0 cells -> next cell
    {
        if (g.backedge(0x13c7f8, 3))
            return;                                                              // checkpoint may yield at the cell head
        goto label_13c7f8;
    }
    SET_GPR_S32(ctx, 12, (int32_t)ADD32(GPR_U32(ctx, 12), 1));                   // addiu $t4,$t4,1: next axis-1 row
label_13c8f0:                                                                    // axis-1 tail
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 24) < (int64_t)GPR_S64(ctx, 12)) ? 1 : 0); // slt $v0,$t8,$t4
    SET_GPR_S32(ctx, 15, (int32_t)ADD32(GPR_U32(ctx, 15), 45));                  // beqz delay: addiu $t7,$t7,0x2D, always
    if (GPR_U64(ctx, 2) == 0)                                                    // more rows -> next row
    {
        if (g.backedge(0x13c7d8, 3))
            return;                                                              // checkpoint may yield at the row head
        goto label_13c7d8;
    }
label_13c8fc:                                                                    // exit: NULL-terminate out
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 13), 2));                             // sll $v0,$t5,2
    SET_GPR_U64(ctx, 16, READ64(ADD32(GPR_U32(ctx, 29), 32)));                   // ld $s0,0x20($sp)
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 25)));      // addu $v0,$v0,$t9
    WRITE32(ADD32(GPR_U32(ctx, 2), 0), 0);                                       // sw $zero,0($v0)
    SET_GPR_S32(ctx, 29, (int32_t)ADD32(GPR_U32(ctx, 29), 48));                  // jr delay: addiu $sp,$sp,0x30
    g.ret();                                                                     // jr $ra
}


} // namespace

HALOGEN_GAME_FUNC(0x184248, initTrails, Void);
HALOGEN_GAME_FUNC(0x1840c0, updateTrails, Void);
HALOGEN_GAME_FUNC(0x13de48, lightSetupAmbientOnly, Void);
HALOGEN_GAME_FUNC(0x280510, initLightInfo, Void);
HALOGEN_GAME_FUNC(0x13c528, findLightsAtPoint, Void);
HALOGEN_GAME_FUNC(0x13c6f8, findLightsInBox_forWorld, Int);
