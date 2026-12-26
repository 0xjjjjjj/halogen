// Character-creation screens: preview positions and slider-style setting changes.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kP1 = 0x8d5938;        // Point3 p1 (preview position, player slot copy)
constexpr uint32_t kP2 = 0x8d5948;        // Point3 p2
constexpr uint32_t kV1 = 0x8d5958;        // Point3 v1 (preview vertex)
constexpr uint32_t kV2 = 0x8d5968;        // Point3 v2
constexpr uint32_t kHvecs = 0x8d5978;     // Point3 hvecs[] (12-byte records)
constexpr uint32_t kHpos = 0x8d5a08;      // Point3 hpos[] (12-byte records)
constexpr uint32_t kSrc = 0x486d00;       // int src (gp - 0xCF0)
constexpr uint32_t kDst = 0x486d04;       // int dst (gp - 0xCEC)
constexpr uint32_t kPitch1 = 0x486d80;    // short pitch1 (gp - 0xC70)
constexpr uint32_t kPitch2 = 0x486d82;    // short pitch2 (gp - 0xC6E)
constexpr float kScale15 = 15.0f;         // mtc1 from 0x41700000
constexpr float kAddZ = 61.0f;            // mtc1 from 0x42740000 (= 61.0, not 60)

constexpr uint32_t kRangeTable = 0x437048;   // per-slot range bytes (in `targets` data)
constexpr uint32_t kHairStyleSetting = 0x8d5b38; // uchar hairStyleSetting[]
constexpr uint32_t kHairColorSetting = 0x8d5b48; // uchar hairColorSetting[]
constexpr uint32_t kBeardSetting = 0x8d5b58;     // uchar beardSetting[]

// ldl/ldr + sdl/sdr pairs onto an 8-aligned dest copy the point verbatim (12 bytes).
void copyPoint(Guest &g, uint32_t src, uint32_t dst)
{
    g.st32(dst, g.ld32(src));
    g.st32(dst + 4, g.ld32(src + 4));
    g.st32(dst + 8, g.ld32(src + 8));
}

// uint32 range-table index: (((a0 << 2) + a0) << 5) - a0) << 2, as the game computes it.
uint32_t rangeIndex(uint32_t a0)
{
    return ((((a0 << 2) + a0) << 5) - a0) << 2;
}

// void initPosition(int a0, int a1): copies preview vectors/positions for the two slots,
// scales v1/v2 by 15 and raises p1/p2 z by 61, and records a0/a1/pitch.
void initPosition(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(80);
    const uint32_t a0 = g.arg(0);
    const uint32_t a1 = g.arg(1);
    copyPoint(g, kHvecs + 12 * a0, kV1);   // hvecs[a0] -> v1
    copyPoint(g, kHvecs + 12 * a1, kV2);   // hvecs[a1] -> v2
    copyPoint(g, kHpos + 12 * a0, kP1);    // hpos[a0] -> p1
    copyPoint(g, kHpos + 12 * a1, kP2);    // hpos[a1] -> p2
    const float z1 = g.ldf(kP1 + 8);       // lwc1 $f3,0x8($t2)
    const float z2 = g.ldf(kP2 + 8);       // lwc1 $f1,0x8($t3)
    const float vx = g.ldf(kV1);           // lwc1 $f6,0x0($a2)
    const float vy = g.ldf(kV1 + 4);       // lwc1 $f8,0x4($a2)
    const float vz = g.ldf(kV1 + 8);       // lwc1 $f5,0x8($a2)
    const float wx = g.ldf(kV2);           // lwc1 $f9,0x0($t0)
    const float wy = g.ldf(kV2 + 4);       // lwc1 $f7,0x4($t0)
    const float wz = g.ldf(kV2 + 8);       // lwc1 $f2,0x8($t0)
    const float nz1 = FPU_ADD_S(z1, kAddZ); // add.s $f3,$f3,$f4
    const float nz2 = FPU_ADD_S(z2, kAddZ); // add.s $f1,$f1,$f4
    g.stf(kV1, FPU_MUL_S(vx, kScale15));      // mul.s $f6; swc1 0x0($a2)
    g.stf(kV1 + 8, FPU_MUL_S(vz, kScale15)); // mul.s $f5; swc1 0x8($a2)
    g.stf(kV2 + 8, FPU_MUL_S(wz, kScale15)); // mul.s $f2; swc1 0x8($t0)
    g.stf(kV1 + 4, FPU_MUL_S(vy, kScale15)); // mul.s $f8; swc1 0x4($a2)
    g.stf(kP1 + 8, nz1);                    // swc1 $f3,0x8($t2)
    g.stf(kP2 + 8, nz2);                    // swc1 $f1,0x8($t3)
    g.stf(kV2, FPU_MUL_S(wx, kScale15));    // mul.s $f9; swc1 0x0($t0)
    g.stf(kV2 + 4, FPU_MUL_S(wy, kScale15));// mul.s $f7; swc1 0x4($t0)
    g.st16(kPitch2, 0x714);                 // sh $t1,-0xC6E($gp)
    g.st32(kSrc, a0);                       // sw $a0,-0xCF0($gp)
    g.st32(kDst, a1);                       // sw $a1,-0xCEC($gp)
    g.st16(kPitch1, 0x714);                 // jr delay slot: sh $t1,-0xC70($gp)
    g.ret();
}

// int changeHairStyle(int slot, int delta): nudges hairStyleSetting[slot] within the
// slot's range bytes; returns 1 when the byte changed, else 0.
void changeHairStyle(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(53);
    const uint32_t slot = g.arg(0);
    const int32_t delta = g.sarg(1);
    if (delta == 0) // bnel $a1,$zero
    {
        g.st8(kHairStyleSetting + slot, 0); // sb $zero,0x5B38($at)
        g.ret(0);
        return;
    }
    const uint32_t rec = kRangeTable + rangeIndex(slot);
    const int32_t b = g.lds8(rec + 2); // lb $v1,0x2($v0)
    const int32_t c = g.lds8(rec + 9); // lb $v0,0x9($v0)
    // beqz $v1 delay slot: addiu $a3,$v0,-1 always runs; upper bound / lower sentinel.
    const int32_t upper = (b == 0) ? c - 1 : c - 2;
    const int32_t t0 = (b == 0) ? 0 : -1;
    const uint32_t addr = kHairStyleSetting + slot;
    if (delta > 0) // blez $a1 not taken
    {
        const int32_t cur = g.lds8(addr); // lb $v0,0x0($a2)
        const uint32_t u = g.ld8(addr);   // beqz delay slot: lbu $v1,0x0($a2), always
        if (cur < upper)                  // slt $v0,$v0,$a3; beqz not taken
        {
            g.st8(addr, static_cast<uint8_t>(u + delta)); // sb $v1,0x0($a2) (jr delay slot)
            g.ret(1);
            return;
        }
        g.ret(0); // bgez taken -> daddu $v0,$zero,$zero
        return;
    }
    const int32_t cur = g.lds8(addr); // lb $v0,0x0($a0)
    const uint32_t u = g.ld8(addr);   // beqz delay slot: lbu $v1, always
    if (t0 < cur)                     // slt $v0,$t0,$v0; beqz not taken
    {
        g.st8(addr, static_cast<uint8_t>(u + delta)); // sb $v1,0x0($a0) (jr delay slot)
        g.ret(1);
        return;
    }
    g.ret(0); // label_27ed40: daddu $v0,$zero,$zero
}

// int changeHairColor(int slot, int delta): nudges hairColorSetting[slot] within the
// slot's range byte minus one; returns 1 when the byte changed, else 0.
void changeHairColor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(43);
    const uint32_t slot = g.arg(0);
    const int32_t delta = g.sarg(1);
    if (delta == 0) // bnez $a1
    {
        g.st8(kHairColorSetting + slot, 0); // sb $zero,0x5B48($at)
        g.ret(0);
        return;
    }
    const int32_t bound = g.lds8(kRangeTable + rangeIndex(slot) + 0xA) - 1; // lb 0x7052; addiu -1
    const uint32_t addr = kHairColorSetting + slot;
    if (delta > 0) // blez $a1 not taken
    {
        const int32_t cur = g.lds8(addr); // lb $v0,0x0($a2)
        const uint32_t u = g.ld8(addr);   // lbu $v1,0x0($a2)
        if (cur < bound)                  // slt $v0,$v0,$a3; beqz not taken
        {
            g.st8(addr, static_cast<uint8_t>(u + delta)); // delay-slot addu; sb $v1,0x0($a2)
            g.ret(1);
            return;
        }
        g.ret(0); // bgez taken -> daddu $v0,$zero,$zero
        return;
    }
    const int32_t cur = g.lds8(addr); // lb $v0,0x0($a0)
    if (cur > 0)                      // blez $v0 not taken
    {
        const uint32_t u = g.ld8(addr); // blez delay slot: lbu $v1,0x0($a0), always
        g.st8(addr, static_cast<uint8_t>(u + delta)); // addu $v1; sb (jr delay slot)
        g.ret(1);
        return;
    }
    g.ret(0); // label_280800: daddu $v0,$zero,$zero
}

// int changeBeard(int slot, int delta): nudges beardSetting[slot] within the slot's
// range byte minus two; returns 1 when the byte changed, else 0.
void changeBeard(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(47);
    const uint32_t slot = g.arg(0);
    const int32_t delta = g.sarg(1);
    if (delta == 0) // bnez $t0
    {
        g.st8(kBeardSetting + slot, 0xff); // sb $v0 (-1),0x5B58($at)
        g.ret(0);
        return;
    }
    const int32_t bound = g.lds8(kRangeTable + rangeIndex(slot) + 0xB) - 2; // lb 0x7053; addiu -2
    const uint32_t addr = kBeardSetting + slot;
    if (delta > 0) // blez $t0 not taken
    {
        const int32_t cur = g.lds8(addr); // lb $a0,0x0($a3)
        const uint32_t u = g.ld8(addr);   // lbu $a1,0x0($a3)
        if (cur < bound)                  // slt $a0,$a0,$v0; beqz not taken
        {
            g.st8(addr, static_cast<uint8_t>(u + delta)); // delay-slot addu; sb $a1,0x0($a3)
            g.ret(1);
            return;
        }
        g.ret(0); // bgez taken -> daddu $v0,$zero,$zero
        return;
    }
    const int32_t cur = g.lds8(addr); // lb $v0,0x0($a0)
    if (cur >= 0)                     // bltz $v0 not taken
    {
        const uint32_t u = g.ld8(addr); // bltz delay slot: lbu $v1, always
        g.st8(addr, static_cast<uint8_t>(u + delta)); // addu $v1; sb (jr delay slot)
        g.ret(1);
        return;
    }
    g.ret(0); // label_2808c0: daddu $v0,$zero,$zero
}

} // namespace

HALOGEN_GAME_FUNC(0x27df00, initPosition, Void);
HALOGEN_GAME_FUNC(0x27ec78, changeHairStyle, Int);
HALOGEN_GAME_FUNC(0x280760, changeHairColor, Int);
HALOGEN_GAME_FUNC(0x280810, changeBeard, Int);
