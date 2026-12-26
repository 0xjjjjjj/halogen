// Small game-side helpers: object RNG, list copy hook, param state.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kGameObjectRandSeed = 0x44; // u32 per-object LCG state
constexpr uint32_t kRandMul = 0x19660d;        // Numerical Recipes LCG
constexpr uint32_t kRandAdd = 0x3c6ef35f;
constexpr uint32_t kCopyObject = 0x48451c;     // void *copyObject

// unsigned GameObject::eRand(): steps the object's LCG and returns the high 16 bits.
void GameObject_eRand(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(10);
    const uint32_t seedAddr = g.arg(0) + kGameObjectRandSeed;
    const uint32_t seed = g.ld32(seedAddr) * kRandMul + kRandAdd;
    g.st32(seedAddr, seed);
    g.ret(seed >> 16);
}

// void listSetCopyObject(void *object)
void listSetCopyObject(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st32(kCopyObject, g.arg(0));
    g.ret();
}

// int paramRunning(): the param tweak menu is compiled out of the retail build.
void paramRunning(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(0);
}

// void creatureGetParams(): compiles to a bare jr $ra; the result is never used.
void creatureGetParams(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x153fa8, GameObject_eRand, Int);
HALOGEN_GAME_FUNC(0x194490, listSetCopyObject, Void);
HALOGEN_GAME_FUNC(0x194150, paramRunning, Int);
HALOGEN_GAME_FUNC(0x1129e8, creatureGetParams, Void);
