// CD streaming state (cd module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kCdBusy = 0x483ffc;    // char cdBusy
constexpr uint32_t kStreaming = 0x483ffd; // char streaming

// int cdIsBusy(): a read or a stream is in flight.
void cdIsBusy(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(9);
    g.ret((g.lds8(kCdBusy) != 0 || g.lds8(kStreaming) != 0) ? 1u : 0u);
}

} // namespace

HALOGEN_GAME_FUNC(0x166d20, cdIsBusy, Int);
