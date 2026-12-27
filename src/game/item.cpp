// item:: subsystem overrides (readable C++ for generated item functions).
#include "halogen_grind.h"

namespace
{

using halogen::grind::Guest;

constexpr uint32_t kItemDescTable = 0x32b320; // description pointer table (lui 0x33 + addiu -0x4CE0)

// float item::getDamageMultiplier(item::description *): constant 1.0f in this
// build; charge 4; the float result rides $f0 via retf.
void itemGetDamageMultiplier(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    g.retf(1.0f);
}

// void item::unpack(description *d): rewrites d's first word from an index into
// a pointer: table base + index * 64 (sll 6). The sw runs in the jr $ra delay
// slot and the pointer rides $v0 on return.
void itemUnpack(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    const uint32_t d = g.arg(0);
    const uint32_t idx = g.ld32(d);                    // lw $v0,0($a0)
    const uint32_t ptr = kItemDescTable + (idx << 6); // sll $v0,$v0,6; addu $v0,$at,$v0
    g.st32(d, ptr);                                    // delay slot: sw $v0,0($a0)
    g.ret(ptr);
}

} // namespace

HALOGEN_GAME_FUNC(0x108230, itemGetDamageMultiplier, Float);
HALOGEN_GAME_FUNC(0x108408, itemUnpack, Int);
