// Dialog system state (dlg module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kDlgState = 0x486b80; // int dialog state counter (gp - 0xE70)
constexpr uint32_t kDlgCreature = 0x485008; // void *dialog creature (gp - 0x29E8)

// int DLG_Active(): nonzero while a dialog is running.
void DLG_Active(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(3);
    g.ret(g.ld32(kDlgState) != 0 ? 1 : 0);
}

// void *DLG_GetDialogCreature(): the talking creature, or null when no dialog is active.
void DLG_GetDialogCreature(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    uint32_t creature = g.ld32(kDlgCreature);
    if (g.ld32(kDlgState) == 0) creature = 0;
    g.ret(creature);
}

} // namespace

HALOGEN_GAME_FUNC(0x1d38b0, DLG_Active, Int);
HALOGEN_GAME_FUNC(0x1d39a8, DLG_GetDialogCreature, Int);
