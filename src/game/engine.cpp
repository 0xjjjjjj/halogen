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

} // namespace

HALOGEN_GAME_FUNC(0x191300, engineGetField, Int);
HALOGEN_GAME_FUNC(0x1911f8, engineSetDisplayDisable, Void);
HALOGEN_GAME_FUNC(0x17da20, worldSetFarClip, Void);
HALOGEN_GAME_FUNC(0x1910a0, engineSetBlur, Void);
HALOGEN_GAME_FUNC(0x1910c0, engineSetScreenColor, Void);
