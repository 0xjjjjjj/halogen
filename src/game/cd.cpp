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

// char cdIsBusyStreamingNonwithstanding(): only a read counts, an active stream does not.
void cdIsBusyStreamingNonwithstanding(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(static_cast<uint32_t>(static_cast<int32_t>(g.lds8(kCdBusy))));
}

} // namespace

HALOGEN_GAME_FUNC(0x166d20, cdIsBusy, Int);
HALOGEN_GAME_FUNC(0x166d48, cdIsBusyStreamingNonwithstanding, Int);
