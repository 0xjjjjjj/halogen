// Texture cache bookkeeping (tex module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;
using halogen::grind::generatedFunction;

// struct _texture fields used here.
constexpr uint32_t kTexCached = 0x18;     // s16: nonzero when the texture lives in the page cache
constexpr uint32_t kTexCacheIndex = 0x1a; // s16: slot in cache[]

// static struct { ...; u16 lockCount at +8; } cache[] (12-byte entries) at 0x6e5d80.
constexpr uint32_t kCache = 0x6e5d80;
constexpr uint32_t kCacheEntrySize = 12;
constexpr uint32_t kCacheLockCount = 8;

constexpr uint32_t kTexturesAreLoading = 0x4840a0;       // char
constexpr uint32_t kTexturesAreDecompressing = 0x4840a1; // char
constexpr uint32_t kTexWidth = 0x0;                      // s16 normalized width
constexpr uint32_t kTexHeight = 0x2;                     // s16 normalized height

uint32_t lockCountAddr(Guest &g, uint32_t tex)
{
    const int32_t slot = g.lds16(tex + kTexCacheIndex);
    return kCache + static_cast<uint32_t>(slot) * kCacheEntrySize + kCacheLockCount;
}

// void textureLock(_texture *tex)
void textureLock(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(15);
    const uint32_t tex = g.arg(0);
    if (g.lds16(tex + kTexCached) != 0)
    {
        const uint32_t count = lockCountAddr(g, tex);
        g.st16(count, static_cast<uint16_t>(g.ld16(count) + 1));
    }
    g.ret();
}

// void textureUnlock(_texture *tex)
void textureUnlock(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    const uint32_t count = lockCountAddr(g, g.arg(0));
    g.st16(count, static_cast<uint16_t>(g.ld16(count) - 1));
    g.ret();
}

// int texIsLoading(): textures are being decompressed or loaded.
void texIsLoading(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(9);
    const bool busy = g.lds8(kTexturesAreDecompressing) != 0 || g.lds8(kTexturesAreLoading) != 0;
    g.ret(busy ? 1u : 0u);
}

// char texIsDecompressing()
void texIsDecompressing(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(static_cast<uint32_t>(static_cast<int32_t>(g.lds8(kTexturesAreDecompressing))));
}

// int texNormalizedWidth(_texture *tex)
void texNormalizedWidth(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(static_cast<uint32_t>(static_cast<int32_t>(g.lds16(g.arg(0) + kTexWidth))));
}

// int texNormalizedHeight(_texture *tex)
void texNormalizedHeight(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(static_cast<uint32_t>(static_cast<int32_t>(g.lds16(g.arg(0) + kTexHeight))));
}

constexpr uint32_t kAlwaysLoadedPageCount = 0x486984; // int (sw -0x106c($gp)); texAddAlwaysLoadedPage indexes by it

// void texClearAlwaysLoadedPages(): reset the always-loaded page count to 0.
void texClearAlwaysLoadedPages(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st32(kAlwaysLoadedPageCount, 0); // sw $zero in the jr delay slot
    g.ret();
}

constexpr uint32_t kAlwaysLoadedTable = 0x6E9390; // {void *tex; int data;} ring (lui 0x6F + addiu -0x6C70)

// void texAddAlwaysLoadedPage(int p): append {p, 0} to the always-loaded page
// ring at kAlwaysLoadedTable; the index counter bumps in the jr $ra delay slot.
void texAddAlwaysLoadedPage(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    const uint32_t idx = g.ld32(kAlwaysLoadedPageCount);   // lw $a1,-0x106C($gp)
    const uint32_t entry = kAlwaysLoadedTable + idx * 8;   // sll 3; addu $v0/$a2,$v1
    g.st32(entry, g.arg(0));                               // sw $a0,0x0($v0)
    g.st32(entry + 4, 0);                                  // sw $zero,0x4($a2), $a2 == entry
    g.st32(kAlwaysLoadedPageCount, idx + 1);              // jr delay slot: sw $a1,-0x106C($gp)
    g.ret();
}

constexpr uint32_t kTexCacheWriteIdx = 0x486978; // int write index (lw -0x1078($gp))
constexpr uint32_t kTexUncompBufferLocked = 0x4840a2; // byte textureUncompBufferLocked (gp - 0x394E)
constexpr uint32_t kNeedToClearCacheBuffer = 0x484108; // byte needToClearCacheBuffer (gp - 0x38E8)
constexpr uint32_t kTexCacheReadIdx = 0x48697C;  // int read index (lw -0x1074($gp))
constexpr uint32_t kTexCacheTable = 0x6E9180;    // {void *tex; int data;}[64] ring (lui 0x6F + addiu -0x6E80)

// void texCacheData(_texture *tex, int data): push onto the 64-entry cache ring;
// the entry is dropped when write+1 catches up with the read index.
void texCacheData(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(21);
    const uint32_t write = g.ld32(kTexCacheWriteIdx);
    const uint32_t next = (write + 1) & 0x3F; // andi $a2, $v0, 0x3F
    if (next != g.ld32(kTexCacheReadIdx))     // beq $a2, $v1 -> jr $ra
    {
        const uint32_t slot = kTexCacheTable + write * 8; // sll 3; index kept unmasked
        g.st32(slot, static_cast<uint32_t>(g.arg(0)));     // sw $a3 (tex)
        g.st32(slot + 4, static_cast<uint32_t>(g.arg(1))); // sw $a1 (data)
        g.st32(kTexCacheWriteIdx, next);                   // sw $a2
    }
    g.ret();
}

// void texturePrepareToLockCacheBuffer(): flag the uncomp buffer as locked;
// charge 3; $v0 carries 1 into the store.
void texPrepareToLockCacheBuffer(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(3);
    g.st8(kTexUncompBufferLocked, 1); // sb $v0 (addiu $v0, $zero, 1)
    g.ret();
}

// void textureReleaseCacheBuffer(): clear the locked flag and ask the cache
// refill to run; charge 4; $v0 = 1 stored into needToClearCacheBuffer.
void texReleaseCacheBuffer(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    g.st8(kTexUncompBufferLocked, 0);       // sb $zero
    g.st8(kNeedToClearCacheBuffer, 1);      // delay slot: sb $v0
    g.ret();
}

// void textureLockCacheBufferImmediate(): marks the uncomp buffer locked with
// count 100, then tail-jumps into the real textureLockCacheBuffer at 0x171138
// (sd/ld $ra prologue and the addiu $sp delay slot are dead scratch).
void texLockCacheBufferImmediate(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    g.st8(kTexUncompBufferLocked, 100); // sb $v0,-0x394E($gp), $v0 = 0x64
    generatedFunction(0x171138)(rdram, ctx, runtime);
}


// void textureFreeTexture(_texture *tex): detaches tex from its 4 KB cache bucket list and
// clears tex->slot: bucket = 0x6E5E80 + ((tex->slot - uncompCache) >> 12) * 8, then every
// node reached through +4 gets its +0 word zeroed.
void textureFreeTexture(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kTexSlot = 0x14;          // lw $v1,0x14($a0): cache slot pointer
    constexpr uint32_t kUncompCache = 0x486974; // lw $v0,-0x107C($gp): uncompCache base
    constexpr uint32_t kBucketTable = 0x6E5E80; // lui $at,0x6E; addiu $at,0x5E80
    if (ctx->pc == 0x1729c8u)
    {
        g.charge(23);
        const uint32_t slot = g.ld32(g.arg(0) + kTexSlot); // lw $v1,0x14($a0)
        if (slot == 0) // beqz $v1: nothing attached
        {
            g.ret();
            return;
        }
        const int32_t page = (static_cast<int32_t>(slot - g.ld32(kUncompCache)) >> 12) << 3;
        uint32_t node = kBucketTable + static_cast<uint32_t>(page); // addu $v0,$at,$v0
        if (node == 0) // beqz $v0: bucket outside RAM
        {
            g.st32(g.arg(0) + kTexSlot, 0); // delay slot: sw $zero,0x14($a0) (always)
            g.ret();
            return;
        }
        g.st32(g.arg(0) + kTexSlot, 0);    // delay slot: sw $zero,0x14($a0) (always)
        g.st32(node, 0);                   // sw $zero,0($v0)
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(node));
    }
    else               // checkpoint resume at the loop head: $v0 already in ctx
    {
        // live state is in ctx
    }
    for (;;)
    {
        const uint32_t next = g.ld32(GPR_U32(ctx, 2) + 4); // lw $v0,4($v0)
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(next));
        if (next == 0) // bnezl $v0 not taken: end of the list
            break;
        g.st32(next, 0); // bnezl delay slot: sw $zero,0($v0) (taken only)
        if (g.backedge(0x172a00, 18))
            return;      // checkpoint may yield at the loop head
    }
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x172650, textureLock, Void);
HALOGEN_GAME_FUNC(0x172620, textureUnlock, Void);
HALOGEN_GAME_FUNC(0x1729a0, texIsLoading, Int);
HALOGEN_GAME_FUNC(0x172aa8, texNormalizedWidth, Int);
HALOGEN_GAME_FUNC(0x172ab0, texNormalizedHeight, Int);
HALOGEN_GAME_FUNC(0x172998, texIsDecompressing, Int);
HALOGEN_GAME_FUNC(0x172940, texClearAlwaysLoadedPages, Void);
HALOGEN_GAME_FUNC(0x1727e0, texCacheData, Void);
HALOGEN_GAME_FUNC(0x172a28, texPrepareToLockCacheBuffer, Void);
HALOGEN_GAME_FUNC(0x172a58, texReleaseCacheBuffer, Void);
HALOGEN_GAME_FUNC(0x172a38, texLockCacheBufferImmediate, Void);
HALOGEN_GAME_FUNC(0x172948, texAddAlwaysLoadedPage, Void);
HALOGEN_GAME_FUNC(0x1729c8, textureFreeTexture, Void);
