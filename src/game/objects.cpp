// GameObject-class vtable stubs reached through message dispatch.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

// int GameObject::msg_hurt(float, GameObject *, int): the base class does nothing.
void objectMsgHurt(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

// Critter::getModel(): the model pointer lives at 0x40C in the object.
void getModelCritter(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(g.ld32(g.arg(0) + 0x40C));
}

// NPC::getModel(): the model pointer lives at 0x420 in the object.
void getModelNpc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(g.ld32(g.arg(0) + 0x420));
}

constexpr uint32_t kObjectFilterFunction = 0x483b00; // void *(*)(char *, int) filter (gp - 0x3EF0)

// void objectSetFilterFunction(void *(*fn)(char *, int)): stored into the global filter.
void objectSetFilterFunction(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st32(kObjectFilterFunction, g.arg(0)); // sw $a0 in the jr delay slot
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x312e48, objectMsgHurt, Int);
HALOGEN_GAME_FUNC(0x30eca0, getModelCritter, Int);
HALOGEN_GAME_FUNC(0x30fba0, getModelNpc, Int);
HALOGEN_GAME_FUNC(0x143d30, objectSetFilterFunction, Void);
