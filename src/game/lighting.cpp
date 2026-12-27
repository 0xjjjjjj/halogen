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

} // namespace

HALOGEN_GAME_FUNC(0x13eac0, lightGlobalCharLightScale, Void);
HALOGEN_GAME_FUNC(0x13e808, lightDisableLocalLights, Void);
HALOGEN_GAME_FUNC(0x13e7a8, lightSetAmbientColor, Void);
HALOGEN_GAME_FUNC(0x13e7d0, lightSetAmbientOnly, Void);
HALOGEN_GAME_FUNC(0x13eb28, lightDeactivate, Void);
HALOGEN_GAME_FUNC(0x13d230, lightAdd, Void);
HALOGEN_GAME_FUNC(0x13cb88, lightResetOptionalParams, Void);
HALOGEN_GAME_FUNC(0x13e730, lightSetAmbientOffset, Void);
