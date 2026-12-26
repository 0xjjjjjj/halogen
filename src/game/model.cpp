// Model draw options (model module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kModelOption = 0x48408c; // int modelOption bit flags
constexpr uint32_t kModelNoZWrite = 0x1;

// void modelSetNoZWrite()
void modelSetNoZWrite(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    g.st32(kModelOption, g.ld32(kModelOption) | kModelNoZWrite);
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x16cc68, modelSetNoZWrite, Void);
