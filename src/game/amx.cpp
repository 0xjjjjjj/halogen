// AMX actor/animation state (amx module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kAmxHidePlayers = 0x484f28; // u8 players-hidden flag (gp - 0x2AC8)

// int amxHidePlayers(__amx *amx, int *player): copies the player's hide byte to the global.
void amxHidePlayers(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    g.st8(kAmxHidePlayers, g.ld8(g.arg(1) + 4));
    g.ret(0);
}

// int amx_GetAddr(__amx *amx, int index, int *out): *out = data + field 0x10 + index, else 5.
void amx_GetAddr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(19);
    const uint32_t amx = g.arg(0);
    const int32_t index = g.sarg(1);
    const uint32_t data = g.ld32(amx + 0x00); // lw $a3,0($a0): bnez delay slot, always runs
    const bool inRange = index < static_cast<int32_t>(g.ld32(amx + 0x14));
    if (!inRange && index < static_cast<int32_t>(g.ld32(amx + 0x18)))
    {
        g.ret(5); // AMX_ERR_NOTFOUND
        return;
    }
    if (index < static_cast<int32_t>(g.ld32(amx + 0x1c)))
    {
        const uint32_t offset = g.ld32(data + 0x10); // lw $v1,0x10($a3)
        g.st32(g.arg(2), data + offset + static_cast<uint32_t>(index));
        g.ret(0);
        return;
    }
    g.ret(5); // jr delay slot: addiu $v0,$zero,5
}

} // namespace

HALOGEN_GAME_FUNC(0x13c2e0, amxHidePlayers, Int);
HALOGEN_GAME_FUNC(0x138758, amx_GetAddr, Int);
