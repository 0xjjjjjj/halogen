// Memory card access (mc module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kMcAsyncMode = 0x486c34; // int MC async mode flag (gp - 0xDBC)
constexpr uint32_t kMcBusyFlag = 0x486c60;    // int MC busy state flag (gp - 0xD90)
constexpr uint32_t kMcPendingFlag = 0x486c54; // int MC pending flag (gp - 0xD9C)
constexpr uint32_t kCmdQueueHead = 0x486cd0; // int command queue head (gp - 0xD20)
constexpr uint32_t kCmdQueueTail = 0x486cd4; // int command queue tail (gp - 0xD1C)
constexpr uint32_t kCmdQueueSlot3 = 0x486cd8; // int command queue slot 3 (gp - 0xD18)
constexpr uint32_t kCmdQueueSlot4 = 0x486cdc; // int command queue slot 4 (gp - 0xD14)

// int MC_GetAsyncMode(): the MC async-mode state of the memory card driver.
void MC_GetAsyncMode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(g.ld32(kMcAsyncMode));
}

// int commandQueueEmpty(): head == tail means the async command queue is empty.
void commandQueueEmpty(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    const uint32_t diff = g.ld32(kCmdQueueHead) ^ g.ld32(kCmdQueueTail);
    g.ret(diff == 0 ? 1 : 0);
}

// void MCA_Reset(): resets the memory-card async command queue.
void MCA_Reset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(6);
    g.st32(kCmdQueueTail, 0);
    g.st32(kCmdQueueSlot4, 0xFFFFFFFF);
    g.st32(kCmdQueueHead, 0);
    g.st32(kCmdQueueSlot3, 0);
    g.ret();
}

// int MC_Busy(): busy while the driver reports work or the async mode is unset.
void MC_Busy(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    if (g.ld32(kMcBusyFlag) != 0)
    {
        g.ret(0);
        return;
    }
    if (static_cast<int32_t>(g.ld32(kMcAsyncMode)) != -1)
    {
        g.ret(1);
        return;
    }
    g.ret(g.ld32(kMcPendingFlag) != 0 ? 1 : 0);
}

} // namespace

HALOGEN_GAME_FUNC(0x25ad08, MC_GetAsyncMode, Int);
HALOGEN_GAME_FUNC(0x25c8d0, commandQueueEmpty, Int);
HALOGEN_GAME_FUNC(0x25c6e8, MCA_Reset, Void);
HALOGEN_GAME_FUNC(0x25acd8, MC_Busy, Int);
