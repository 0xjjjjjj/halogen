// Texture cache bookkeeping (tex module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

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

} // namespace

HALOGEN_GAME_FUNC(0x172650, textureLock, Void);
HALOGEN_GAME_FUNC(0x172620, textureUnlock, Void);
HALOGEN_GAME_FUNC(0x1729a0, texIsLoading, Int);
HALOGEN_GAME_FUNC(0x172aa8, texNormalizedWidth, Int);
HALOGEN_GAME_FUNC(0x172ab0, texNormalizedHeight, Int);
HALOGEN_GAME_FUNC(0x172998, texIsDecompressing, Int);
