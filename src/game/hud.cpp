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

// int playerGetMarkerColor(int which, int alpha): marker RGB for `which` with
// the caller's byte in the alpha position; unknown indices give grey.
void playerGetMarkerColor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(34);
    const uint64_t which = GPR_U64(ctx, 4); // the bnez/bnel chain compares 64 bits
    uint32_t rgb;
    if (which == 0)
        rgb = 0x3A2FB6u;
    else if (which == 1)
        rgb = 0x1ED918u;
    else if (which == 2)
        rgb = 0x21DBD8u;
    else if (which == 3)
        rgb = 0xD13D47u;
    else
        rgb = 0x808080u;
    g.ret(rgb | (g.arg(1) << 24)); // or $v0,$v1,$v0 in the jr delay slot
}

// int gameButtonToIcon(int button): icon index for a controller button, or
// -1 / 0x86 for unknown buttons (movn on button^2 picks between them).
void gameButtonToIcon(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(39);
    const uint64_t b = GPR_U64(ctx, 4);
    uint32_t icon;
    switch (b)
    {
        case 0x80:   icon = 0x7D; break;
        case 0x20:   icon = 0x7B; break;
        case 0x10:   icon = 0x7C; break;
        case 0x40:   icon = 0x7E; break;
        case 0x8000: icon = 0x7F; break;
        case 0x2000: icon = 0x80; break;
        case 0x1000: icon = 0x81; break;
        case 0x4000: icon = 0x82; break;
        case 0x4:    icon = 0x83; break;
        case 0x1:    icon = 0x84; break;
        case 0x8:    icon = 0x85; break;
        default:
            g.ret((b ^ 2) ? 0xFFFFFFFFu : 0x86u); // xori/movn at 0x1d067c
            return;
    }
    g.ret(icon);
}

} // namespace

HALOGEN_GAME_FUNC(0x1c7688, hudClearInfoMessage, Void);
HALOGEN_GAME_FUNC(0x1c7da0, hudResetFadeScreen, Void);
HALOGEN_GAME_FUNC(0x1ac258, playerPrintPaperDoll, Void);
HALOGEN_GAME_FUNC(0x1ac1d0, playerGetMarkerColor, Int);
HALOGEN_GAME_FUNC(0x1d05f8, gameButtonToIcon, Int);
