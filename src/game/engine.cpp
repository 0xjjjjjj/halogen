// Engine globals (engine and world modules).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kDraw = 0x790ff0;                 // static draw state; +8 is the current field
constexpr uint32_t kDrawField = kDraw + 8;
constexpr uint32_t kEngineDisplayDisable = 0x48440c; // int engineDisplayDisable
constexpr uint32_t kFarClip = 0x4869d8;              // float farClip
constexpr float kMaxFarClip = 1800.0f;
constexpr uint32_t kCompositeAlpha = 0x484428;       // int compositeAlpha, then compositeR/G/B
constexpr uint32_t kVideoModeGate = 0x48441c;   // int video-mode gate word (gp - 0x35D4)
constexpr uint32_t kVideoMode = 0x4843e4;       // int current video mode (gp - 0x360C)
constexpr uint32_t kVideoModePrev = 0x484474;   // int video-mode mirror (gp - 0x357C)
constexpr uint32_t kVideoModeFlip = 0x4843e0;   // int mode^1 written on change (gp - 0x3610)
constexpr uint32_t kCompositeR = 0x48442c;
constexpr uint32_t kCompositeG = 0x484430;
constexpr uint32_t kCompositeB = 0x484434;
constexpr int32_t kCompositeBase = 0x80;

// int engineGetField()
void engineGetField(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    g.ret(g.ld32(kDrawField));
}

// void engineSetDisplayDisable(int disable)
void engineSetDisplayDisable(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st32(kEngineDisplayDisable, g.arg(0));
    g.ret();
}

// void worldSetFarClip(float clip): clamps to 1800.
void worldSetFarClip(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    float clip = g.farg(0);
    if (FPU_C_OLT_S(kMaxFarClip, clip))
        clip = kMaxFarClip;
    g.stf(kFarClip, clip);
    g.ret();
}

constexpr uint32_t kWorldViewCenter = 0x37ee90; // float view center x,y,z (sdl/sdr/sw target)
constexpr uint32_t kWorldViewBase = 0x37ee80;   // float base the center is built from (+0/+4/+8)
constexpr uint32_t kWorldViewOffset = 0x37ef00; // source struct; floats at +0x08/+0x14/+0x20

// void worldSetViewCenter(): viewCenter[i] = base[i] + 600 * src[i].
void worldSetViewCenter(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(40);
    constexpr float kScale = 600.0f; // mtc1 $at = 0x44160000
    g.stf(kWorldViewCenter + 0,
          FPU_ADD_S(g.ldf(kWorldViewBase + 0), FPU_MUL_S(g.ldf(kWorldViewOffset + 0x08), kScale)));
    g.stf(kWorldViewCenter + 4,
          FPU_ADD_S(g.ldf(kWorldViewBase + 4), FPU_MUL_S(g.ldf(kWorldViewOffset + 0x14), kScale)));
    g.stf(kWorldViewCenter + 8,
          FPU_ADD_S(g.ldf(kWorldViewBase + 8), FPU_MUL_S(g.ldf(kWorldViewOffset + 0x20), kScale)));
    g.ret();
}

// void engineSetBlur(int blur): composite alpha only ever drops to 0x80 - blur.
void engineSetBlur(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    const int32_t alpha = static_cast<int32_t>(g.ld32(kCompositeAlpha));
    const int32_t wanted = static_cast<int32_t>(static_cast<uint32_t>(kCompositeBase) - g.arg(0));
    g.st32(kCompositeAlpha, static_cast<uint32_t>(wanted < alpha ? wanted : alpha));
    g.ret();
}

// void engineSetScreenColor(int r, int g, int b, int unused): stored as 0x80-biased values.
void engineSetScreenColor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    g.st32(kCompositeR, g.arg(0) + kCompositeBase);
    g.st32(kCompositeG, g.arg(1) + kCompositeBase);
    g.st32(kCompositeB, g.arg(2) + kCompositeBase);
    g.ret();
}

// void enginePushBorderColor(unsigned, int): empty stub in the retail build (jr $ra).
void enginePushBorderColor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

// void enginePopBorderColor(): empty stub in the retail build (jr $ra).
void enginePopBorderColor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

constexpr uint32_t kDrawFrameNm = 0x4844a8;    // int drawFrameNm
constexpr uint32_t kCoreLoading = 0x486680;   // int coreLoading
constexpr uint32_t kCoreLoadingStart = 0x486698; // int coreLoadingStart

// void coreStartLoading(): coreLoading = 10, coreLoadingStart = drawFrameNm.
void coreStartLoading(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    uint32_t frame = g.ld32(kDrawFrameNm);   // lw $v1, drawFrameNm
    g.st32(kCoreLoading, 10);               // sw $zero+10, coreLoading
    g.st32(kCoreLoadingStart, frame);       // delay slot: sw $v1, coreLoadingStart
    g.ret();
}

constexpr uint32_t kLightHaloTexture = 0x4869dc; // _texture *lightHaloTexture (sw -0x1014($gp))

// void worldSetLightHaloTexture(_texture *tex)
void worldSetLightHaloTexture(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st32(kLightHaloTexture, g.arg(0)); // sw $a0 in the jr delay slot
    g.ret();
}

constexpr uint32_t kAiStepFlag = 0x4843e0;  // int (lw -0x3610($gp))
constexpr uint32_t kAiStepBias = 0x4843f0; // char (lb -0x3600($gp), the bnez delay slot)
constexpr uint32_t kAiStepCount = 0x486a38; // int (lw -0xfb8($gp))

// int engineGetAIStepCount(): the slt/movz pair yields max(x, 1) and the movn
// pair caps at 2, so both paths are clamp(x, 1, 2) with x = bias byte + 1 when
// the flag is set, else the stored count. The loaded byte is dead on the
// flag==0 path (addiu $a1... overwrites it before any use).
void engineGetAIStepCount(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(21);
    const int32_t x = (g.ld32(kAiStepFlag) != 0)
                          ? static_cast<int32_t>(g.lds8(kAiStepBias)) + 1
                          : static_cast<int32_t>(g.ld32(kAiStepCount));
    g.ret(static_cast<uint32_t>(x < 1 ? 1 : (x > 2 ? 2 : x)));
}

// float worldQueryLightMap(_worldHeader *, Point3 *): retail stub - always
// reports fully lit. The generated code copies the Point3 argument onto dead
// stack below entry $sp (not compared by replay) and returns f0 = 1.0f.
void worldQueryLightMap(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.retf(1.0f);
}

constexpr uint32_t kWorldDoors = 0x54;       // _worldHeader *doors at +0x54
constexpr uint32_t kMapRevealed = 0x4868bc; // int _3map$revealed (gp - 0x1134)
constexpr uint32_t kWorldToMapScale = 0x47ff40;   // float world->map scale (gp - 0x7AB0)
constexpr uint32_t kWorldToMapOffsets = 0x483e80; // float pair: map offsets x,y (gp - 0x3B70)
constexpr uint32_t kWorldDoorStride = 28;   // bytes per door (index * 7 * 4)
constexpr uint32_t kWorldDoorFlag = 0x6;    // u16 flags inside a door
constexpr uint32_t kWorldCollList = 0x20;     // _worldHeader *collision list at +0x20
constexpr uint32_t kCollDoorIndex = 0x18;     // s16 collision index inside a door entry
constexpr uint32_t kCollElemStride = 36;      // bytes per collision element (index * 9 * 4)
constexpr uint32_t kCollFlags = 0x10;         // u16 flags inside a collision element

// void worldReleaseDoor(_worldHeader *, int index): clears bit 0 of the door's
// flag u16; a negative index is a no-op (bltz in the generated code).
void worldReleaseDoor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    const int32_t index = g.sarg(1);
    if (index >= 0)
    {
        const uint32_t doors = g.ld32(g.arg(0) + kWorldDoors);
        const uint32_t door = doors + static_cast<uint32_t>(index) * kWorldDoorStride;
        g.st16(door + kWorldDoorFlag,
               static_cast<uint16_t>(g.ld16(door + kWorldDoorFlag) & 0xFFFE));
    }
    g.ret();
}

// void worldSetDoorCollision(_worldHeader *, int index, int value): sets bit 1 of the
// collision element's flags when value == 0, otherwise clears it; negative index no-op.
void worldSetDoorCollision(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(33);
    const int32_t index = g.sarg(1);
    if (index >= 0) // bltz $a1 -> return
    {
        const uint32_t idx8 = static_cast<uint32_t>(index) << 3;          // sll $v1, $a1, 3
        const uint32_t doorOff = ((idx8 - static_cast<uint32_t>(index)) << 2); // (v1 - a1) * 4 = index * 28
        const uint32_t doors = g.ld32(g.arg(0) + kWorldDoors);            // lw $v0, 0x54($a0)
        const uint32_t door = doors + doorOff;
        const uint32_t elemIdx = static_cast<uint32_t>(g.lds16(door + kCollDoorIndex));
        const uint32_t list = g.ld32(g.arg(0) + kWorldCollList);          // lw $a1, 0x20($a0)
        const uint32_t elem = list + (elemIdx * kCollElemStride);
        const uint32_t flags = g.ld16(elem + kCollFlags);                 // lhu $v1, 0x10($v0)
        if (g.sarg(2) == 0)                                               // beqz $a2 -> set
            g.st16(elem + kCollFlags, static_cast<uint16_t>(flags | 0x2));      // ori 0x2
        else
            g.st16(elem + kCollFlags, static_cast<uint16_t>(flags & 0xFFFD));   // andi 0xFFFD
    }
    g.ret();
}

// int map::isRevealed(): the 3map revealed flag word; charge 2.
void mapIsRevealed(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(static_cast<uint32_t>(static_cast<int32_t>(g.ld32(kMapRevealed))));
}

// void map::worldToMap(Point2 *world, float *outX, float *outY): world -> map
// coords: out = offset + (coord * 0.25f * scale), with the two muls kept in that
// order (mul.s chain). The final swc1 for y runs in the jr $ra delay slot.
void mapWorldToMap(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(17);
    const uint32_t world = g.arg(0);
    const float scale = g.ldf(kWorldToMapScale);   // lwc1 $f2,-0x7AB0($gp)
    const float offsX = g.ldf(kWorldToMapOffsets); // lwc1 $f1,0($v0)
    const float offsY = g.ldf(kWorldToMapOffsets + 4);
    float t = g.ldf(world) * 0.25f;               // mul.s $f0,$f0,$f3 (0x3E800000)
    t *= scale;                                   // mul.s $f0,$f0,$f2
    g.stf(g.arg(1), offsX + t);                  // add.s $f1; swc1 $f1,0($a1)
    t = g.ldf(world + 4) * 0.25f;                // lwc1 $f0,0x4($a0)
    t *= scale;
    g.stf(g.arg(2), offsY + t);                  // delay slot: swc1 $f1,0($a2)
    g.ret();
}

// void engineSetVideoMode(bool mode): applies a video-mode change only when the
// gate word (gp-0x35D4) is zero, compositeAlpha (gp-0x35C8) is >= 128 and the
// current mode (gp-0x360C) differs from `mode`; then stores mode at gp-0x357C
// and gp-0x360C and mode^1 at gp-0x3610. Every path leaves $v0 as the generated
// code does (delay-slot loads still run on taken branches).
void engineSetVideoMode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(13);
    const uint32_t gate = g.ld32(kVideoModeGate);   // lw $v0,-0x35D4($gp)
    const uint32_t alpha = g.ld32(kCompositeAlpha); // delay slot: lw $v0,-0x35C8($gp)
    if (gate != 0)                                  // bnez $v0
    {
        g.ret(alpha);
        return;
    }
    if (alpha < 128)                               // slti $v0,$v0,0x80 + bnez
    {
        g.ret(g.ld32(kVideoMode));                 // delay slot: lw $v0,-0x360C($gp)
        return;
    }
    const uint32_t cur = g.ld32(kVideoMode);       // second bnez delay slot
    const uint32_t mode = g.arg(0);
    if (cur == mode)                               // beq $v0,$a0
    {
        g.ret(mode ^ 1u);                          // delay slot: xori $v0,$a0,1
        return;
    }
    g.st32(kVideoModePrev, mode);                 // sw $a0,-0x357C($gp)
    g.st32(kVideoMode, mode);                     // sw $a0,-0x360C($gp)
    g.st32(kVideoModeFlip, mode ^ 1u);            // sw $v0,-0x3610($gp), $v0 = mode^1
    g.ret(mode ^ 1u);
}

} // namespace

HALOGEN_GAME_FUNC(0x191300, engineGetField, Int);
HALOGEN_GAME_FUNC(0x1911f8, engineSetDisplayDisable, Void);
HALOGEN_GAME_FUNC(0x17da20, worldSetFarClip, Void);
HALOGEN_GAME_FUNC(0x1910a0, engineSetBlur, Void);
HALOGEN_GAME_FUNC(0x1910c0, engineSetScreenColor, Void);
HALOGEN_GAME_FUNC(0x191ba8, enginePushBorderColor, Void);
HALOGEN_GAME_FUNC(0x191bb0, enginePopBorderColor, Void);
HALOGEN_GAME_FUNC(0x2d0d98, coreStartLoading, Void);
HALOGEN_GAME_FUNC(0x17dd68, worldSetLightHaloTexture, Void);
HALOGEN_GAME_FUNC(0x1913d8, engineGetAIStepCount, Int);
HALOGEN_GAME_FUNC(0x17c368, worldQueryLightMap, Float);
HALOGEN_GAME_FUNC(0x17d318, worldReleaseDoor, Void);
HALOGEN_GAME_FUNC(0x17d348, worldSetDoorCollision, Void);
HALOGEN_GAME_FUNC(0x17b740, worldSetViewCenter, Void);
HALOGEN_GAME_FUNC(0x15e138, mapIsRevealed, Int);
HALOGEN_GAME_FUNC(0x15e0f0, mapWorldToMap, Void);
HALOGEN_GAME_FUNC(0x1913a0, engineSetVideoMode, Void);
