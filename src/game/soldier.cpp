// WoodElfSoldier helpers.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

// int WoodElfSoldier::commanderValid(): checks the commander pointer at +0x3C0
// and its target's flag word: returns 0 when there is no commander, 1 when the
// target exists and bit 3 of its flags at +0xC is clear, 0 otherwise (the
// fall-through daddu $v0,$zero,$zero).
void woodElfCommanderValid(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    const uint32_t cmdr = g.ld32(g.arg(0) + 0x3c0); // lw $v0,0x3C0($a0)
    if (cmdr == 0)                                  // beql $v0,$zero; delay daddu $v0,$zero,$zero
    {
        SET_GPR_U64(ctx, 2, 0);
        g.ret();
        return;
    }
    const uint32_t target = g.ld32(cmdr + 0xc);    // lw $a0,0xC($v0)
    const uint32_t flags = g.ld32(target + 0xc);   // lw $v1,0xC($a0)
    if ((flags & 8) == 0)                          // andi $v1,$v1,8; beqz taken -> $v0 = 1
    {
        g.ret(1);                                  // delay slot: addiu $v0,$zero,1
        return;
    }
    SET_GPR_U64(ctx, 2, 0);                       // fall-through: daddu $v0,$zero,$zero
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x249e60, woodElfCommanderValid, Int);
