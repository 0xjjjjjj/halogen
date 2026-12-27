// HUD info messages (hud module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kInfoMessage = 0x484b18; // u16 hud info message state (gp - 0x2ED8)
constexpr uint32_t kFadeValue = 0x484afc; // int screen-fade value (gp - 0x2EF4)

// void hudClearInfoMessage(): clears the on-screen info message.
void hudClearInfoMessage(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st16(kInfoMessage, 0);
    g.ret();
}

// void hudResetFadeScreen(int on): stores 0x80 when on, else 0, in the fade global.
void hudResetFadeScreen(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(6);
    if (g.arg(0) != 0)
    {
        g.st32(kFadeValue, 0x80);
        SET_GPR_S32(g.ctx, 2, 0x80); // delay slot: addiu $v0,$zero,0x80
        g.ret();
        return;
    }
    g.st32(kFadeValue, 0); // jr delay slot: sw $zero,-0x2EF4($gp)
    g.ret();
}

// void playerPrintPaperDoll(int): no-op in this build; charge 2.
void playerPrintPaperDoll(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x1c7688, hudClearInfoMessage, Void);
HALOGEN_GAME_FUNC(0x1c7da0, hudResetFadeScreen, Void);
HALOGEN_GAME_FUNC(0x1ac258, playerPrintPaperDoll, Void);
