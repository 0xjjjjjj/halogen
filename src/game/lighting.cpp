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

} // namespace

HALOGEN_GAME_FUNC(0x184248, initTrails, Void);
HALOGEN_GAME_FUNC(0x13de48, lightSetupAmbientOnly, Void);
