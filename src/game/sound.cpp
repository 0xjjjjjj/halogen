// Sound volume controls (sound module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kSoundDisableValue = 0x486bd0; // int scaled disable level (gp - 0xE20)
constexpr float kSoundDisableScale = 60.0f;       // 0x42700000
constexpr uint32_t kSoundRamUsed = 0x48599c;    // int sound RAM in use (gp - 0x2054)
constexpr uint32_t kSoundEntryIndex = 0x48594c; // int selected sound entry index (gp - 0x20A4)
constexpr uint32_t kSoundEntrySizes = 0x7d9278; // entry sizes at 0x7E0000 - 0x6D88
constexpr uint32_t kStreamTable = 0x7dd290;   // BSS `stream`: 452-byte channel records
constexpr uint32_t kSfxVolume = 0x485930;      // float soundSfxVolume (gp - 0x20C0)
constexpr uint32_t kStereoEnable = 0x485938;   // int soundStereoEnable (gp - 0x20B8)
constexpr uint32_t kMasterVol = 0x482028;      // float master volume (gp - 0x59C8, unnamed)
constexpr uint32_t kChannelVoiceInfo = 0x42ddb8; // uchar channelVoiceInfo[] (2-byte records)
constexpr uint32_t kNmBatchCommands = 0x485954;  // int at gp - 0x209C; SFX slot index here
constexpr uint32_t kVoiceTable = 0x7dc280;     // BSS: 8-byte SFX voice records (unnamed); lui 0x7E + addiu -0x3D80
constexpr float kMonoHalf = 0.5f;               // 0x3F000000

// void soundDisable(float volume): stores (int)(volume * 60) at the disable level.
void soundDisable(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    const int32_t scaled = FPU_CVT_W_S(FPU_MUL_S(g.farg(0), kSoundDisableScale));
    g.st32(kSoundDisableValue, static_cast<uint32_t>(scaled));
    g.ret();
}

// int soundGetFreeRam(): free sound RAM = 2 MB minus what is used, minus the entry size.
void soundGetFreeRam(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    uint32_t freeRam = 0x200000u - g.ld32(kSoundRamUsed); // subu $v1,$v1,$v0
    const uint32_t index = g.ld32(kSoundEntryIndex);      // lw $a0,-0x20A4($gp)
    if (index == 0)
    {
        g.ret(freeRam); // beqz taken: jr, delay slot moves $v1 to $v0
        return;
    }
    const uint32_t sizeAddr = kSoundEntrySizes + (index << 4); // sll; lw -0x6D88($at)
    freeRam -= g.ld32(sizeAddr);
    g.ret(freeRam);
}

} // namespace

// int soundFadeStream(int stream): clears one stream channel's fade record and bumps
// its fade counter; does nothing once the counter reaches 8.
void soundFadeStream(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(36);
    const uint32_t s = g.arg(0);
    uint32_t x = s << 3; // sll $v0,$a0,3
    x -= s;              // subu $v0,$v0,$a0: *7
    x <<= 4;             // sll $v0: *112
    x += s;              // addu $v0: *113
    x <<= 2;             // sll $a1: record offset, stride 452
    const uint32_t countPtr = kStreamTable + 0x1c0 + x; // addu $t1,$v1,$t2
    const int32_t count = static_cast<int32_t>(g.ld32(countPtr)); // lw $v0,0($t1)
    uint32_t slot = (static_cast<uint32_t>(count) << 1) + static_cast<uint32_t>(count);
    if (count >= 8) // slti $a0,$v0,8 + beqz: counters >= 8 have no fade slots
    {
        g.ret(slot); // delay slot left 3*count in $v0
        return;
    }
    slot <<= 4;      // sll $v0: *16
    slot += x;       // addu $v0,$v0,$a1
    const uint32_t y = kStreamTable + slot + 0x50; // addu chain, daddu $v1,$t0,$zero
    g.st8(y - 0x10, 0);    // sb $zero,0x40($a1)
    g.st32(y + 0x1c, 2);   // sw $a3,0x60($v0)
    g.st32(y, 0);          // sw $zero,0x0($a0)
    g.st32(y + 4, 0);      // sw $zero,0x4($t0)
    g.st32(y + 8, 0);      // sw $zero,0x8($v1)
    g.st32(y + 0xc, 0);    // sw $zero,0x0($a2)
    const uint32_t next = static_cast<uint32_t>(count) + 1; // lw/addiu/sw on $t1
    g.st32(countPtr, next);
    g.ret(next);
}


// void soundChangeVolume(int chan, float left, float right): scales both channels by
// soundSfxVolume (mono-averaged when stereo is off) and by the master volume, clamps
// to [0, 0x3FFF], and updates the SFX channel slot when there is one.
void soundChangeVolume(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(73);
    const int32_t chan = g.sarg(0);
    const uint32_t slot = static_cast<uint32_t>(chan << 1); // delay-slot sll $a2,$a0,1, always
    if (chan == -1)                                         // beq $a0,$v0 -> jr $ra
    {
        g.ret();
        return;
    }
    float l = g.farg(0), r = g.farg(1);                    // $f12, $f13
    const float sfx = g.ldf(kSfxVolume);                   // lwc1 $f0,-0x20C0($gp)
    l = FPU_MUL_S(l, sfx);                                 // mul.s $f12,$f12,$f0
    r = FPU_MUL_S(r, sfx);                                 // bnez delay slot: mul.s $f13, always
    if (g.ld32(kStereoEnable) == 0)                        // bnez $v0 not taken: mono mix
    {
        const float sum = FPU_ADD_S(l, r);                 // add.s $f1,$f12,$f13
        l = FPU_MUL_S(sum, kMonoHalf);                     // mul.s $f12,$f1,$f0 (0x3F000000)
        r = l;                                             // mov.s $f13,$f12
    }
    const float master = g.ldf(kMasterVol);                // lwc1 $f1,-0x59C8($gp)
    const uint32_t info = kChannelVoiceInfo + slot;        // channelVoiceInfo + 2*chan
    const int8_t b1 = g.lds8(info + 1);                    // lb $v1,0x1($a0)
    const int8_t b0 = g.lds8(info);                        // lb $a0,0x0($v0)
    l = FPU_MUL_S(l, master);                              // mul.s $f0,$f12,$f1
    r = FPU_MUL_S(r, master);                              // mul.s $f1,$f13,$f1
    int32_t li = FPU_CVT_W_S(l);                           // cvt.w.s $f2; mfc1 $a0
    int32_t ri = FPU_CVT_W_S(r);                           // cvt.w.s $f0; mfc1 $a3
    const int32_t flags = b0 | (b1 << 1);                  // sll $v1; or $t3
    const int32_t flagsSet = flags | 0x100;                // ori $t4,$t3,0x100
    int32_t left = 0x3fff;                                 // addiu $t1; movn keeps li when < 0x4000
    if (li < 0x4000)
        left = li;                                         // movn $t1,$a0,$v0 (slti $v0)
    if (ri >= 0x4000)
        ri = 0x3fff;                                       // movz $a3,$a1,$v1 (slti $v1)
    const int32_t idx0 = g.ld32(kNmBatchCommands);         // lw $t0,-0x209C($gp)
    if (left < 0)
        left = 0;                                          // movn $t1,$zero,$v0 (slti)
    if (ri < 0)
        ri = 0;                                            // beqz delay slot: movn $a3,$zero,$v1, always
    int32_t idx = idx0;
    if (idx0 < 0x200)                                      // slti $a2,$t0,0x200; beqz not taken
    {
        const uint32_t rec = kVoiceTable + 8u * static_cast<uint32_t>(idx0); // lui/addiu + sll 3
        g.st32(rec + 4, left);                            // sw $t1,0x4($a0)
        g.st16(rec, 1);                                   // sh $a1,0x0($v0)
        g.st32(kNmBatchCommands, static_cast<uint32_t>(idx0) + 1); // sw $v1,0x0($a2): t0+1
        g.st16(rec + 2, static_cast<uint16_t>(flags));     // sh $t3,0x2($v0): no 0x100 bit here
        idx = static_cast<int32_t>(g.ld32(kNmBatchCommands)); // lw $t0,-0x209C($gp) reload
    }
    if (idx < 0x200)                                      // label_24ccf0: slti; beqz not taken
    {
        const uint32_t rec = kVoiceTable + 8u * static_cast<uint32_t>(idx);
        g.st32(rec + 4, static_cast<uint32_t>(ri));       // sw $a3,0x4($a0)
        g.st16(rec + 2, static_cast<uint16_t>(flagsSet)); // sh $t4,0x2($v1)
        const int32_t count = static_cast<int32_t>(g.ld32(kNmBatchCommands)); // lw $v0,0x0($a2)
        g.st16(rec, 1);                                   // sh $a1,0x0($v1)
        g.st32(kNmBatchCommands, static_cast<uint32_t>(count) + 1); // addiu; sw $v0,0x0($a2)
    }
    g.ret();                                              // label_24cd2c: jr $ra
}

// void pan(Point3 const& pos, float nearDist, float farDist, float* outA, float* outB):
// camera-distance ramp for audio panning. dist = |pos - worldCameraPos|; the ramp is 1.0 at or
// below 360 and falls to 0 at farDist (clamped >= 0). val is pos projected onto rows of
// worldCameraMatrix, scaled by 1/farDist and clamped to [-1, 1]. Outputs: outA = ramp*(1-val),
// outB = ramp*(val+1). The original's stack frame is dead scratch; locals mirror it 1:1.
void pan(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(99);
    const uint32_t p = g.arg(0);                        // Point3& input ($a0; scratch later)
    const uint32_t outA = g.arg(1), outB = g.arg(2);   // float* outputs ($a1/$a2)
    const float nearD = g.farg(0), farD = g.farg(1);   // $f12/$f13 (360/840 in recorded runs)
    constexpr uint32_t kPanCenter = 0x37ee80;          // worldCameraPos (lui 0x38 + addiu -0x1180)
    constexpr uint32_t kPanMatrix = 0x37ef00;          // worldCameraMatrix (addiu -0x1100)
    const float dx = FPU_SUB_S(g.ldf(p + 0x0), g.ldf(kPanCenter + 0x0));
    const float dy = FPU_SUB_S(g.ldf(p + 0x4), g.ldf(kPanCenter + 0x4));
    const float dz = FPU_SUB_S(g.ldf(p + 0x8), g.ldf(kPanCenter + 0x8));
    const float d2 = FPU_ADD_S(FPU_ADD_S(FPU_MUL_S(dx, dx), FPU_MUL_S(dy, dy)), FPU_MUL_S(dz, dz));
    const float dist = FPU_SQRT_S(d2);                 // c1 0x44: sqrt.s
    float ramp = 1.0f;                                 // $f12 on return
    if (FPU_C_OLT_S(360.0f, dist))                     // c.lt.s $f4,$f1; bc1f: dist <= 360 keeps 1.0
    {
        const float inv = FPU_DIV_S(1.0f, FPU_SUB_S(farD, nearD)); // div.s (DZ -> inf)
        ramp = FPU_SUB_S(1.0f, FPU_MUL_S(FPU_SUB_S(dist, nearD), inv));
        if (FPU_C_OLT_S(ramp, 0.0f))                  // bc1tl taken: mov.s delay clamps to 0
            ramp = 0.0f;
    }
    const float m0 = g.ldf(kPanMatrix + 0x00);
    const float mC = g.ldf(kPanMatrix + 0x0c);
    const float m18 = g.ldf(kPanMatrix + 0x18);
    const float invFar = FPU_DIV_S(1.0f, farD);       // div.s $f5,$f8,$f13 (DZ -> inf)
    float val = FPU_MUL_S(FPU_ADD_S(FPU_ADD_S(FPU_MUL_S(dx, m0), FPU_MUL_S(dy, mC)),
                                   FPU_MUL_S(dz, m18)), invFar);
    if (FPU_C_OLT_S(val, -1.0f))                      // bc1tl: mov.s $f0,$f9 delay clamps low
        val = -1.0f;
    if (FPU_C_OLT_S(1.0f, val))                       // bc1tl: mov.s $f0,$f8 delay clamps high
        val = 1.0f;
    const float up = FPU_MUL_S(ramp, FPU_ADD_S(val, 1.0f));   // f1 -> outB
    const float down = FPU_MUL_S(ramp, FPU_SUB_S(1.0f, val)); // f0 -> outA
    g.stf(outA, down);                                // swc1 $f0, 0x0($a1)
    g.stf(outB, up);                                 // swc1 $f1, 0x0($a2)
    g.ret();                                         // jr $ra (delay restores $sp; no net change)
}

HALOGEN_GAME_FUNC(0x24f4b8, soundDisable, Void);
HALOGEN_GAME_FUNC(0x24f588, soundGetFreeRam, Int);
HALOGEN_GAME_FUNC(0x24a5d0, soundFadeStream, Int);
HALOGEN_GAME_FUNC(0x24cc10, soundChangeVolume, Void);
HALOGEN_GAME_FUNC(0x24cd38, pan, Void);
