// Model draw options (model module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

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

} // namespace

HALOGEN_GAME_FUNC(0x16cc68, modelSetNoZWrite, Void);
HALOGEN_GAME_FUNC(0x16cd20, modelResetOptionalParams, Void);
HALOGEN_GAME_FUNC(0x16cbe0, modelSetShadowScale, Void);
HALOGEN_GAME_FUNC(0x16ccf8, modelSetGlobalShadowBrightness, Void);
HALOGEN_GAME_FUNC(0x16cd50, modelGetNmShadowPoints, Int);
