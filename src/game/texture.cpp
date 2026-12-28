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

// makeUnscrambleTable(): fills the 256-byte unscramble table in bss.
// Mirrors makeUnscrambleTable__Fv_0x16d410 instruction by instruction, including
// every delay slot. The two words spilled to the stack frame are written and read
// back through guest memory exactly as generated. Resume points are the three loop
// heads 0x16d430/0x16d448/0x16d468 (the generated switch); live state is in ctx.
constexpr uint32_t kUnscrambleTable = 0x6E9080; // lui $v0,0x6F + addiu -0x6F80
void makeUnscrambleTable(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    const uint32_t pc = ctx->pc;
    // Resume at a loop head: the code before that label already ran, so skip it
    // and take the live registers from ctx.
    bool skipOuter = (pc == 0x16d448u) || (pc == 0x16d468u);
    bool skipMid = (pc == 0x16d468u);
    if (pc == 0x16d410u)
    {
        g.charge(67);
        SET_GPR_S32(ctx, 29, GPR_S32(ctx, 29) - 0x10);                 // addiu $sp,$sp,-0x10
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(0x6Fu << 16));        // lui $v0,0x6F
        SET_GPR_U64(ctx, 12, 0);                                       // daddu $t4,$zero,$zero (write idx)
        SET_GPR_S32(ctx, 25, static_cast<int32_t>(kUnscrambleTable));  // addiu $t9,$v0,-0x6F80
        SET_GPR_U64(ctx, 13, 0);                                       // daddu $t5,$zero,$zero (outer idx)
        SET_GPR_S32(ctx, 24, GPR_S32(ctx, 29) + 4);                    // addiu $t8,$sp,4
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 13) & 1u);                    // andi $v0,$t5,1
    }
    for (;;) // outer loop, head 0x16d430
    {
        if (!skipOuter)
        {
            SET_GPR_S32(ctx, 3, static_cast<int32_t>(SLL32(GPR_U32(ctx, 13), 5))); // sll $v1,$t5,5
            SET_GPR_S32(ctx, 15, static_cast<int32_t>(SLL32(GPR_U32(ctx, 2), 1))); // sll $t7,$v0,1
            SET_GPR_U64(ctx, 14, GPR_U64(ctx, 3) & 0xC0u);                           // andi $t6,$v1,0xC0
            SET_GPR_U64(ctx, 10, 0);                                                 // daddu $t2,$zero,$zero (mid idx)
            SET_GPR_U64(ctx, 2, GPR_U64(ctx, 10) & 1u);                              // andi $v0,$t2,1
        }
        skipOuter = false;
        for (;;) // mid loop, head 0x16d448
        {
            if (!skipMid)
            {
                SET_GPR_U64(ctx, 3, GPR_U64(ctx, 10) & 6u);                           // andi $v1,$t2,6
                SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) | GPR_U64(ctx, 15));              // or $v0,$v0,$t7
                SET_GPR_S32(ctx, 3, static_cast<int32_t>(SLL32(GPR_U32(ctx, 3), 1))); // sll $v1,$v1,1
                SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) | GPR_U64(ctx, 3));               // or $v0,$v0,$v1
                SET_GPR_U64(ctx, 9, 0);                                               // daddu $t1,$zero,$zero (inner idx)
                SET_GPR_S32(ctx, 2, static_cast<int32_t>(SLL32(GPR_U32(ctx, 2), 2))); // sll $v0,$v0,2
                SET_GPR_S32(ctx, 11, ADD32(GPR_U32(ctx, 14), GPR_U32(ctx, 2)));       // addu $t3,$t6,$v0
            }
            skipMid = false;
            for (;;) // inner loop, head 0x16d468
            {
                SET_GPR_S32(ctx, 5, ADD32(GPR_U32(ctx, 11), GPR_U32(ctx, 9)));        // addu $a1,$t3,$t1 (src)
                SET_GPR_S32(ctx, 9, GPR_S32(ctx, 9) + 1);                             // addiu $t1,$t1,1
                SET_GPR_S32(ctx, 3, SRA32(GPR_S32(ctx, 5), 2));                       // sra $v1,$a1,2
                SET_GPR_U64(ctx, 2, GPR_U64(ctx, 5) & 1u);                            // andi $v0,$a1,1
                SET_GPR_U64(ctx, 8, GPR_U64(ctx, 3) & 2u);                            // andi $t0,$v1,2
                SET_GPR_S32(ctx, 2, static_cast<int32_t>(SLL32(GPR_U32(ctx, 2), 1))); // sll $v0,$v0,1
                SET_GPR_S32(ctx, 8, SRA32(GPR_S32(ctx, 8), 1));                       // sra $t0,$t0,1
                SET_GPR_S32(ctx, 6, SRA32(GPR_S32(ctx, 5), 6));                       // sra $a2,$a1,6
                SET_GPR_U64(ctx, 8, GPR_U64(ctx, 8) | GPR_U64(ctx, 2));               // or $t0,$t0,$v0
                SET_GPR_U64(ctx, 4, GPR_U64(ctx, 3) & 0xCu);                          // andi $a0,$v1,0xC
                SET_GPR_S32(ctx, 4, SRA32(GPR_S32(ctx, 4), 1));                       // sra $a0,$a0,1
                SET_GPR_U64(ctx, 7, GPR_U64(ctx, 6) & 1u);                            // andi $a3,$a2,1
                SET_GPR_S32(ctx, 2, static_cast<int32_t>(GPR_U32(ctx, 8) >> 1));      // srl $v0,$t0,1
                SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) & 1u);                            // andi $v1,$v1,1
                SET_GPR_U64(ctx, 5, GPR_U64(ctx, 5) & 2u);                            // andi $a1,$a1,2
                SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) | GPR_U64(ctx, 4));               // or $v1,$v1,$a0
                SET_GPR_U64(ctx, 7, GPR_U64(ctx, 7) ^ GPR_U64(ctx, 2));               // xor $a3,$a3,$v0
                SET_GPR_S32(ctx, 5, static_cast<int32_t>(SLL32(GPR_U32(ctx, 5), 2))); // sll $a1,$a1,2
                SET_GPR_U64(ctx, 6, GPR_U64(ctx, 6) & 3u);                            // andi $a2,$a2,3
                SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) | GPR_U64(ctx, 5));               // or $v1,$v1,$a1
                SET_GPR_S32(ctx, 7, static_cast<int32_t>(SLL32(GPR_U32(ctx, 7), 2))); // sll $a3,$a3,2
                SET_GPR_S32(ctx, 6, static_cast<int32_t>(SLL32(GPR_U32(ctx, 6), 2))); // sll $a2,$a2,2
                SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) ^ GPR_U64(ctx, 7));               // xor $v1,$v1,$a3
                SET_GPR_S32(ctx, 6, ADD32(GPR_U32(ctx, 6), GPR_U32(ctx, 8)));         // addu $a2,$a2,$t0
                g.st32(GPR_U32(ctx, 29), GPR_U32(ctx, 3));                            // sw $v1,0($sp)
                SET_GPR_S32(ctx, 5, ADD32(GPR_U32(ctx, 12), GPR_U32(ctx, 25)));       // addu $a1,$t4,$t9 (dst)
                g.st32(GPR_U32(ctx, 24), GPR_U32(ctx, 6));                            // sw $a2,0($t8)
                const bool cont = ((int64_t)GPR_S64(ctx, 9) < (int64_t)(int32_t)4);   // slti $a0,$t1,4
                SET_GPR_U64(ctx, 4, cont ? 1u : 0u);                                  // slti result
                SET_GPR_S32(ctx, 12, GPR_S32(ctx, 12) + 1);                           // addiu $t4,$t4,1
                SET_GPR_S32(ctx, 2, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 29) + 4))); // lw $v0,4($sp)
                SET_GPR_ZE32(ctx, 3, g.ld8(GPR_U32(ctx, 29)));                        // lbu $v1,0($sp)
                SET_GPR_S32(ctx, 2, static_cast<int32_t>(SLL32(GPR_U32(ctx, 2), 4))); // sll $v0,$v0,4
                SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 2)));         // addu $v1,$v1,$v0
                g.st8(GPR_U32(ctx, 5), (uint8_t)GPR_U32(ctx, 3));                     // delay: sb $v1,0($a1) (always)
                if (!cont)
                    break;
                if (g.backedge(0x16d468, 56))
                    return;
            }
            SET_GPR_S32(ctx, 10, GPR_S32(ctx, 10) + 1);                               // addiu $t2,$t2,1
            const bool midCont = ((int64_t)GPR_S64(ctx, 10) < (int64_t)(int32_t)8);  // slti $v0,$t2,8
            SET_GPR_U64(ctx, 2, GPR_U64(ctx, 10) & 1u);                               // delay: andi $v0,$t2,1 (always)
            if (!midCont)
                break;
            if (g.backedge(0x16d448, 3))
                return;
        }
        SET_GPR_S32(ctx, 13, GPR_S32(ctx, 13) + 1);                                  // addiu $t5,$t5,1
        const bool outCont = ((int64_t)GPR_S64(ctx, 13) < (int64_t)(int32_t)8);     // slti $v0,$t5,8
        SET_GPR_U64(ctx, 2, outCont ? 1u : 0u);                                      // slti result
        if (!outCont)
            break;
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 13) & 1u);                                  // bnel delay (taken only)
        if (g.backedge(0x16d430, 3))
            return;
    }
    SET_GPR_S32(ctx, 29, GPR_S32(ctx, 29) + 0x10); // jr delay: addiu $sp,$sp,0x10 (always)
    g.ret();
}

constexpr uint32_t kHuffCount = 0x37DD00; // lui $v1,0x38 + addiu -0x2300: counter word
constexpr uint32_t kHuffOut = 0x37DD80;  // lui $v0,0x38 + addiu -0x2280: output base

// processHuffman(uint *words, int term): unpacks 5-bit codes from the word array
// pointed at by $a0 into kHuffCount/kHuffOut scratch, stopping at a -1 word.
// Mirrors processHuffman__FPUi_0x1711d0 instruction by instruction, delay slots incl.
void processHuffman(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    const uint32_t pc = ctx->pc;
    const bool atEntry = pc == 0x1711d0u;
    const bool inPadLoop = pc == 0x171280u;
    const bool inOutLoop = pc == 0x1712b0u || pc == 0x1712b8u;
    bool extractDone = inPadLoop || inOutLoop; // extraction + its exit test already ran
    if (atEntry)
    {
        g.charge(73);
        SET_GPR_U64(ctx, 6, GPR_U64(ctx, 4));                     // daddu $a2,$a0,$zero
        SET_GPR_S32(ctx, 3, static_cast<int32_t>(kHuffCount));    // lui $v1,0x38 + addiu -0x2300
        SET_GPR_S32(ctx, 4, (int32_t)g.ld32(GPR_U32(ctx, 6)));    // lw $a0,0($a2)
        SET_GPR_S32(ctx, 2, 0x21);                                // addiu $v0,$zero,0x21
        SET_GPR_S32(ctx, 29, GPR_S32(ctx, 29) - 0x80);            // addiu $sp,-0x80
        SET_GPR_S32(ctx, 2, GPR_U32(ctx, 2) - GPR_U32(ctx, 4));   // subu $v0,$v0,$a0
        SET_GPR_S32(ctx, 5, -1);                                  // addiu $a1,$zero,-1
        g.st32(kHuffCount, GPR_U32(ctx, 2));                      // sw $v0,0($v1)
        SET_GPR_S32(ctx, 7, (int32_t)g.ld32(GPR_U32(ctx, 6)));    // lw $a3,0($a2)
        SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) + 4);                 // addiu $a2,$a2,4
        SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 6) + 4)); // lw $v0,4($a2)
        SET_GPR_U64(ctx, 8, GPR_U64(ctx, 29));                    // beq delay: daddu $t0,$sp,$zero
        extractDone = GPR_U64(ctx, 2) == GPR_U64(ctx, 5);         // beq $v0,$a1: skip extraction
        if (!extractDone)
        {
            SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 7), 2)); // sll $v0,$a3,2
            SET_GPR_S32(ctx, 9, 0x20);                             // addiu $t1,$zero,0x20
            SET_GPR_S32(ctx, 2, GPR_U32(ctx, 3) - GPR_U32(ctx, 2)); // subu $v0,$v1,$v0
            SET_GPR_S32(ctx, 4, GPR_S32(ctx, 2) + 0x80);           // addiu $a0,$v0,0x80
        }
    }
    if (!extractDone)
    {
        for (;;)                  // bit-extraction loop, head 0x171218
        {
            SET_GPR_S32(ctx, 3, (int32_t)g.ld32(GPR_U32(ctx, 6)));       // lw $v1,0($a2)
            SET_GPR_S32(ctx, 2, GPR_U32(ctx, 9) - GPR_U32(ctx, 7));      // subu $v0,$t1,$a3
            SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) + 1);                    // addiu $a3,$a3,1
            SET_GPR_S32(ctx, 3, (int32_t)SRL32(GPR_U32(ctx, 3), GPR_U32(ctx, 2) & 0x1F)); // srlv
            g.st32(GPR_U32(ctx, 4), GPR_U32(ctx, 3));                    // sw $v1,0($a0)
            SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 6)));       // lw $v0,0($a2)
            SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) + 4);                    // addiu $a2,$a2,4
            SET_GPR_S32(ctx, 2, (int32_t)SRL32(GPR_U32(ctx, 2), 2));     // srl $v0,$v0,2
            g.st32(GPR_U32(ctx, 8), GPR_U32(ctx, 2));                    // sw $v0,0($t0)
            SET_GPR_S32(ctx, 8, GPR_S32(ctx, 8) + 4);                    // addiu $t0,$t0,4
            SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 4)));       // lw $v0,0($a0)
            SET_GPR_S32(ctx, 3, (int32_t)g.ld32(GPR_U32(ctx, 6)));       // lw $v1,0($a2)
            SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) + 4);                    // addiu $a2,$a2,4
            SET_GPR_S32(ctx, 2, GPR_U32(ctx, 2) - GPR_U32(ctx, 3));      // subu $v0,$v0,$v1
            g.st32(GPR_U32(ctx, 4), GPR_U32(ctx, 2));                    // sw $v0,0($a0)
            SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 6) + 4));   // lw $v0,4($a2)
            const bool taken = GPR_U64(ctx, 2) != GPR_U64(ctx, 5);       // bne $v0,$a1
            SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) - 4);                    // delay: addiu $a0,-4, always
            if (!taken)
                break;
            if (g.backedge(0x171218, 34))
                return;
        }
    }
    bool outPhase = inOutLoop;   // output-loop setup already ran on those resumes
    if (!outPhase && !inPadLoop)
    {
        SET_GPR_S32(ctx, 2, GPR_U32(ctx, 8) - GPR_U32(ctx, 29));         // subu $v0,$t0,$sp
        SET_GPR_S32(ctx, 3, 0x20);                                       // addiu $v1,$zero,0x20
        SET_GPR_S32(ctx, 2, SRA32(GPR_S32(ctx, 2), 2));                  // sra $v0,$v0,2
        const bool toSetup = GPR_U64(ctx, 2) == GPR_U64(ctx, 3);         // beq $v0,$v1 -> 0x17129c
        SET_GPR_S32(ctx, 3, static_cast<int32_t>(0x7FFF0000));           // delay: lui $v1,0x7FFF, always
        outPhase = toSetup;
        if (!toSetup)
        {
            SET_GPR_S32(ctx, 4, 0x20);                                   // addiu $a0,$zero,0x20
            SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) | 0xFFFFu);             // ori $v1,$v1,0xFFFF
            g.st32(GPR_U32(ctx, 8), GPR_U32(ctx, 3));                   // sw $v1,0($t0)
        }
    }
    if (!outPhase)
    {
        for (;;)                  // pad loop, head 0x171280
        {
            SET_GPR_S32(ctx, 8, GPR_S32(ctx, 8) + 4);                   // addiu $t0,$t0,4
            SET_GPR_S32(ctx, 2, GPR_U32(ctx, 8) - GPR_U32(ctx, 29));    // subu $v0,$t0,$sp
            SET_GPR_S32(ctx, 2, SRA32(GPR_S32(ctx, 2), 2));             // sra $v0,$v0,2
            if (GPR_U64(ctx, 2) == GPR_U64(ctx, 4))                     // bnel $v0,$a0 (likely)
                break;
            g.st32(GPR_U32(ctx, 8), GPR_U32(ctx, 3));                   // delay: sw $v1,0($t0), taken only
            if (g.backedge(0x171280, 13))
                return;
        }
    }
    if (pc != 0x1712b0u && pc != 0x1712b8u)
    {
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(0x380000));            // lui $v0,0x38
        SET_GPR_U64(ctx, 8, GPR_U64(ctx, 29));                          // daddu $t0,$sp,$zero
        SET_GPR_S32(ctx, 7, static_cast<int32_t>(kHuffOut));            // addiu $a3,$v0,-0x2280
        SET_GPR_U64(ctx, 9, 0);                                         // daddu $t1,$zero,$zero
    }
    bool skipOuter = pc == 0x1712b8u;   // resumed inside the inner loop
    for (;;)                  // outer group loop, head 0x1712b0
    {
        if (!skipOuter)
            SET_GPR_U64(ctx, 6, 0);                                     // daddu $a2,$zero,$zero
        skipOuter = false;
        for (;;)                  // inner copy loop, head 0x1712b8
        {
            SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 6), 2));    // sll $v0,$a2,2
            SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) + 1);                   // addiu $a2,$a2,1
            SET_GPR_S32(ctx, 3, GPR_U32(ctx, 2) + GPR_U32(ctx, 8));     // addu $v1,$v0,$t0
            SET_GPR_S32(ctx, 2, GPR_U32(ctx, 7) - GPR_U32(ctx, 2));     // subu $v0,$a3,$v0
            SET_GPR_S32(ctx, 4, (int32_t)g.ld32(GPR_U32(ctx, 3)));      // lw $a0,0($v1)
            const bool taken = GPR_S64(ctx, 6) < 4;                     // slti $a1,$a2,4 + bnez
            SET_GPR_U64(ctx, 5, taken ? 1 : 0);                         // slti result in $a1
            g.st32(GPR_U32(ctx, 2) + 12, GPR_U32(ctx, 4));              // delay: sw $a0,0xC($v0), always
            if (!taken)
                break;
            if (g.backedge(0x1712b8, 14))
                return;
        }
        SET_GPR_S32(ctx, 9, GPR_S32(ctx, 9) + 1);                       // addiu $t1,$t1,1
        SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) + 0x10);                    // addiu $a3,$a3,0x10
        const bool outerTaken = GPR_S32(ctx, 9) < 8;                    // slti $v0,$t1,8
        SET_GPR_U64(ctx, 2, outerTaken ? 1 : 0);                        // slti result in $v0
        SET_GPR_S32(ctx, 8, GPR_S32(ctx, 8) + 0x10);                    // delay: addiu $t0,$t0,0x10, always
        if (!outerTaken)
            break;
        if (g.backedge(0x1712b0, 4))
            return;
    }
    SET_GPR_S32(ctx, 29, GPR_S32(ctx, 29) + 0x80);                      // jr delay: addiu $sp,$sp,0x80
    g.ret();                                                            // jr $ra
}

// textureInitTexture(_texture*): clear the loaded word at +0x1C, store the descriptor
// halfword at +0xA, relocate embedded pointer words by the texture base, and fold the
// 4-byte texel groups into the size halfword at +6 until the -1 terminator byte.
// Mirrors textureInitTexture__FP8_texture_0x16d160 instruction by instruction; the
// resume pcs 0x16d1c8/0x16d220/0x16d230 skip the entry charge like the generated
// switch. Plain-branch delay slots run on both paths; bnel's delay only when taken.
void textureInitTexture(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    switch (ctx->pc)
    {
    case 0x16d1c8u:
        goto label_16d1c8;
    case 0x16d220u:
        goto label_16d220;
    case 0x16d230u:
        goto label_16d230;
    default:
        break;
    }
    g.charge(69);
    SET_GPR_U64(ctx, 10, GPR_U64(ctx, 4) + GPR_U64(ctx, 0));            // daddu $t2,$a0,$zero
    SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 10) + 0x1C));      // lw $v0,0x1C($t2)
    SET_GPR_S32(ctx, 3, -0x5805);                                       // bnez delay: addiu $v1, always
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 0))                             // bnez $v0 -> jr $ra
    {
        g.ret();
        return;
    }
    SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 10) + 0x10));      // lw $v0,0x10($t2)
    SET_GPR_S32(ctx, 7, -1);                                            // addiu $a3,$zero,-1
    SET_GPR_ZE32(ctx, 5, g.ld16(GPR_U32(ctx, 10) + 0x8));               // lhu $a1,0x8($t2)
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 10))); // addu $a0,$v0,$t2
    g.st16(GPR_U32(ctx, 10) + 0xA, (uint16_t)GPR_U32(ctx, 3));          // sh $v1,0xA($t2)
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 5) & 1);                           // andi $v0,$a1,0x1
    g.st32(GPR_U32(ctx, 10) + 0x1C, GPR_U32(ctx, 7));                   // sw $a3,0x1C($t2)
    g.st32(GPR_U32(ctx, 10) + 0x10, GPR_U32(ctx, 4));                   // bnez delay: sw $a0, always
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 0))                             // bnez $v0 -> jr $ra
    {
        g.ret();
        return;
    }
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 5) & 0x100);                       // andi $v0,$a1,0x100
    SET_GPR_S32(ctx, 12, 0x48);                                         // beqz delay: addiu $t4, always
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 0))                             // beqz $v0 -> jr $ra
    {
        g.ret();
        return;
    }
    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 4));                               // daddu $a2,$a0,$zero
    SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 6)));              // lw $v0,0($a2)
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_S32(ctx, 2), GPR_U32(ctx, 10))); // addu $v0,$v0,$t2
    g.st32(GPR_U32(ctx, 6), GPR_U32(ctx, 2));                           // sw $v0,0($a2)
    SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 6), 4));            // addiu $a2,$a2,0x4
    SET_GPR_S32(ctx, 2, (int32_t)(int8_t)g.ld8(GPR_U32(ctx, 6)));       // lb $v0,0($a2)
    SET_GPR_ZE32(ctx, 4, g.ld8(GPR_U32(ctx, 6)));                       // beq delay: lbu $a0, always
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 7))                             // beq $v0,$a3 -> 0x16d268
        goto label_16d268;
    SET_GPR_S32(ctx, 13, -1);                                           // addiu $t5,$zero,-1
label_16d1c8:
    SET_GPR_S32(ctx, 3, (int32_t)(int8_t)g.ld8(GPR_U32(ctx, 6) + 1));   // lb $v1,0x1($a2)
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 4), 24));           // sll $v0,$a0,24
    SET_GPR_S32(ctx, 9, (int32_t)(int8_t)g.ld8(GPR_U32(ctx, 6) + 3));   // lb $t1,0x3($a2)
    SET_GPR_S32(ctx, 11, SRA32(GPR_S32(ctx, 2), 24));                   // sra $t3,$v0,24
    SET_GPR_S32(ctx, 8, (int32_t)(int8_t)g.ld8(GPR_U32(ctx, 6) + 2));   // lb $t0,0x2($a2)
    SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 6), 4));            // addiu $a2,$a2,0x4
    SET_GPR_S32(ctx, 2, (int32_t)SUB32(GPR_U32(ctx, 9), GPR_U32(ctx, 3))); // subu $v0,$t1,$v1
    SET_GPR_U64(ctx, 7, GPR_U64(ctx, 3));                               // daddu $a3,$v1,$zero
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 2), 11));           // sll $v0,$v0,11
    SET_GPR_S32(ctx, 3, (int32_t)SUB32(GPR_U32(ctx, 8), GPR_U32(ctx, 11))); // subu $v1,$t0,$t3
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), 1));            // addiu $v1,$v1,0x1
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 0x800));        // addiu $v0,$v0,0x800
    {   // mult $v0,$v0,$v1: signed 32x32 -> lo/hi, $v0 = low word
        const int64_t r = (int64_t)GPR_S32(ctx, 2) * (int64_t)GPR_S32(ctx, 3);
        ctx->lo = (uint64_t)(int64_t)(int32_t)r;
        ctx->hi = (uint64_t)(int64_t)(int32_t)(r >> 32);
        SET_GPR_S32(ctx, 2, (int32_t)r);
    }
    SET_GPR_U64(ctx, 5, ((int64_t)GPR_S64(ctx, 9) < (int64_t)GPR_S64(ctx, 7)) ? 1 : 0); // slt $a1,$t1,$a3
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 2), 0x7F));         // addiu $a0,$v0,0x7F
    SET_GPR_U64(ctx, 3, ((int64_t)GPR_S64(ctx, 2) < 0) ? 1 : 0);        // slti $v1,$v0,0x0
    if (GPR_U64(ctx, 3) != 0)
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 4));                           // movn $v0,$a0,$v1
    SET_GPR_S32(ctx, 2, SRA32(GPR_S32(ctx, 2), 7));                     // sra $v0,$v0,7
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 12), GPR_S32(ctx, 2))); // addu $v0,$t4,$v0
    SET_GPR_S32(ctx, 12, (int32_t)ADD32(GPR_U32(ctx, 2), 6));           // bnez delay: addiu $t4, always
    if (GPR_U64(ctx, 5) != GPR_U64(ctx, 0))                             // bnez $a1 -> 0x16d25c
        goto label_16d25c;
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 11));                              // daddu $a0,$t3,$zero
label_16d220:
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 8) < (int64_t)GPR_S64(ctx, 4)) ? 1 : 0); // slt $v0,$t0,$a0
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 0))                             // bnel $v0 -> 0x16d250 (likely)
    {
        SET_GPR_S32(ctx, 7, (int32_t)ADD32(GPR_U32(ctx, 7), 1));        // delay: addiu $a3, taken only
        goto label_16d250;
    }
label_16d230:
    for (;;)                                                            // pointer-relocate loop
    {
        SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 6)));          // lw $v0,0($a2)
        SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 4), 1));        // addiu $a0,$a0,0x1
        const bool done = GPR_S64(ctx, 8) < GPR_S64(ctx, 4);            // slt $v1,$t0,$a0
        SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_S32(ctx, 2), GPR_U32(ctx, 10))); // addu $v0,$v0,$t2
        g.st32(GPR_U32(ctx, 6), GPR_U32(ctx, 2));                       // sw $v0,0($a2)
        SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 6), 4));        // beqz delay: addiu $a2, always
        if (done)                                                       // beqz $v1 not taken -> exit
            break;
        if (g.backedge(0x16d230, 52))
            return;
    }
    SET_GPR_S32(ctx, 7, (int32_t)ADD32(GPR_U32(ctx, 7), 1));            // addiu $a3,$a3,0x1
label_16d250:
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 9) < (int64_t)GPR_S64(ctx, 7)) ? 1 : 0); // slt $v0,$t1,$a3
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 11));                              // beqz delay: daddu $a0,$t3 always
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 0))                             // beqz $v0 -> 0x16d220
    {
        if (g.backedge(0x16d220, 3))
            return;
        goto label_16d220;
    }
label_16d25c:
    SET_GPR_S32(ctx, 2, (int32_t)(int8_t)g.ld8(GPR_U32(ctx, 6)));       // lb $v0,0($a2)
    SET_GPR_ZE32(ctx, 4, g.ld8(GPR_U32(ctx, 6)));                       // bne delay: lbu $a0, always
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 13))                            // bne $v0,$t5 -> 0x16d1c8
    {
        if (g.backedge(0x16d1c8, 2))
            return;
        goto label_16d1c8;
    }
label_16d268:
    g.st16(GPR_U32(ctx, 10) + 6, (uint16_t)GPR_U32(ctx, 12));           // sh $t4,0x6($t2)
label_16d26c:
    g.ret();                                                            // jr $ra, no delay slot
}

// textureInitTexture(_worldHeader*, _texture*, uchar* palette, char* data): the packed-block sibling
// of 0x16d160. With tex[8] bit0 set it expands the single word at tex[0x10] through the palette and
// returns; with bit8 clear it returns without storing; otherwise it expands the first word at Q=tex[0x10],
// walks -1-terminated 8-byte blocks (4 header bytes then column words), expanding every word as
// D + (P[w>>17]<<17) + (w&0xFFFF), and folds a rounded size product into $t8 stored at tex[6].
// Mirrors textureInitTexture__FP12_worldHeaderP8_texturePUcPc_0x16d278 instruction by instruction;
// the resume pcs 0x16d340/0x16d398/0x16d3b0 skip the entry charge like the generated switch.
// Plain-branch delay slots run on both paths; bnel/beql delays only when taken. $a2 = palette base,
// $a3 = data base; all loop state lives in ctx so a backedge yield resumes exactly.
void textureInitTextureBlock(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    switch (ctx->pc)
    {
    case 0x16d340u:
        goto label_16d340;
    case 0x16d398u:
        goto label_16d398;
    case 0x16d3b0u:
        goto label_16d3b0;
    default:
        break;
    }
    g.charge(101);
    SET_GPR_U64(ctx, 15, GPR_U64(ctx, 5) + GPR_U64(ctx, 0));            // daddu $t7,$a1,$zero: tex
    SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 15) + 0x1C));      // lw $v0,0x1C($t7)
    SET_GPR_S32(ctx, 3, -0x5805);                                       // bnez delay: addiu $v1, always
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 0))                             // bnez $v0 -> jr $ra
    {
        g.ret();
        return;
    }
    SET_GPR_S32(ctx, 5, (int32_t)g.ld32(GPR_U32(ctx, 15) + 0x10));      // lw $a1,0x10($t7): B
    SET_GPR_S32(ctx, 11, -1);                                           // addiu $t3,$zero,-1
    g.st16(GPR_U32(ctx, 15) + 0xA, (uint16_t)GPR_U32(ctx, 3));          // sh $v1,0xA($t7)
    SET_GPR_S32(ctx, 2, SRA32(GPR_S32(ctx, 5), 17));                    // sra $v0,$a1,17
    g.st32(GPR_U32(ctx, 15) + 0x1C, GPR_U32(ctx, 11));                  // sw $t3,0x1C($t7): clear loaded flag
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 6), GPR_U32(ctx, 2))); // addu $v0,$a2,$v0: P+(B>>17)
    SET_GPR_S32(ctx, 10, 1 << 16);                                      // lui $t2,1
    SET_GPR_ZE32(ctx, 3, g.ld8(GPR_U32(ctx, 2)));                       // lbu $v1,0($v0): palette[B>>17]
    SET_GPR_U64(ctx, 10, GPR_U64(ctx, 10) | 0xFFFF);                    // ori $t2,$t2,0xFFFF: word mask
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 5) & GPR_U64(ctx, 10));            // and $v0,$a1,$t2: B&0xFFFF
    SET_GPR_ZE32(ctx, 8, g.ld16(GPR_U32(ctx, 15) + 8));                 // lhu $t0,0x8($t7): flags
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 3), 17));                    // sll $v1,$v1,17
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 2))); // addu $a1,$v1,$v0
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 8) & 1);                           // andi $a0,$t0,0x1
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 7), GPR_U32(ctx, 5))); // addu $a1,$a3,$a1: Q
    g.st32(GPR_U32(ctx, 15) + 0x10, GPR_U32(ctx, 5));                   // beqz delay: sw $a1,0x10($t7), always
    if (GPR_U64(ctx, 4) == GPR_U64(ctx, 0))                             // beqz $a0 -> label_16d2f8
        goto label_16d2f8;
    SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 5)));              // lw $v0,0($a1): word at Q
    SET_GPR_S32(ctx, 3, SRA32(GPR_S32(ctx, 2), 17));                    // sra $v1,$v0,17
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 2) & GPR_U64(ctx, 10));            // and $a0,$v0,$t2
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 6), GPR_U32(ctx, 3))); // addu $v1,$a2,$v1
    SET_GPR_ZE32(ctx, 2, g.ld8(GPR_U32(ctx, 3)));                       // lbu $v0,0($v1)
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 17));                    // sll $v0,$v0,17
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 4))); // addu $v0,$v0,$a0
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 7), GPR_U32(ctx, 2))); // addu $v1,$a3,$v0
    g.st32(GPR_U32(ctx, 5), GPR_U32(ctx, 3));                           // jr delay: sw $v1,0($a1)
    g.ret();                                                            // jr $ra
    return;
label_16d2f8:
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 8) & 0x100);                       // andi $v0,$t0,0x100
    SET_GPR_S32(ctx, 24, 0x48);                                         // beqz delay: addiu $t8,$zero,0x48, always
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 0))                             // beqz $v0 -> jr $ra (no sh)
    {
        g.ret();
        return;
    }
    SET_GPR_U64(ctx, 9, GPR_U64(ctx, 5) + GPR_U64(ctx, 0));            // daddu $t1,$a1,$zero: Q
    SET_GPR_S32(ctx, 2, (int32_t)g.ld32(GPR_U32(ctx, 9)));              // lw $v0,0($t1)
    SET_GPR_S32(ctx, 3, SRA32(GPR_S32(ctx, 2), 17));                    // sra $v1,$v0,17
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 2) & GPR_U64(ctx, 10));            // and $a0,$v0,$t2
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 6), GPR_U32(ctx, 3))); // addu $v1,$a2,$v1
    SET_GPR_ZE32(ctx, 2, g.ld8(GPR_U32(ctx, 3)));                       // lbu $v0,0($v1)
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 17));                    // sll $v0,$v0,17
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 4))); // addu $v0,$v0,$a0
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 7), GPR_U32(ctx, 2))); // addu $v1,$a3,$v0
    g.st32(GPR_U32(ctx, 9), GPR_U32(ctx, 3));                           // sw $v1,0($t1)
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 9), 4));            // addiu $t1,$t1,0x4
    SET_GPR_S32(ctx, 2, (int32_t)(int8_t)g.ld8(GPR_U32(ctx, 9)));       // lb $v0,0($t1)
    SET_GPR_ZE32(ctx, 4, g.ld8(GPR_U32(ctx, 9)));                       // beq delay: lbu $a0, always
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 11))                            // beq $v0,$t3 -> label_16d400
        goto label_16d400;
    SET_GPR_S32(ctx, 25, -1);                                           // addiu $t9,$zero,-1
label_16d340:
    SET_GPR_S32(ctx, 3, (int32_t)(int8_t)g.ld8(GPR_U32(ctx, 9) + 1));   // lb $v1,0x1($t1)
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 4), 24));           // sll $v0,$a0,24
    SET_GPR_S32(ctx, 13, (int32_t)(int8_t)g.ld8(GPR_U32(ctx, 9) + 3));  // lb $t5,0x3($t1)
    SET_GPR_S32(ctx, 14, SRA32(GPR_S32(ctx, 2), 24));                   // sra $t6,$v0,24: signext($a0)
    SET_GPR_S32(ctx, 12, (int32_t)(int8_t)g.ld8(GPR_U32(ctx, 9) + 2));  // lb $t4,0x2($t1)
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 9), 4));            // addiu $t1,$t1,0x4
    SET_GPR_S32(ctx, 2, (int32_t)SUB32(GPR_U32(ctx, 13), GPR_U32(ctx, 3))); // subu $v0,$t5,$v1
    SET_GPR_U64(ctx, 11, GPR_U64(ctx, 3));                              // daddu $t3,$v1,$zero: row counter
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 2), 11));           // sll $v0,$v0,11
    SET_GPR_S32(ctx, 3, (int32_t)SUB32(GPR_U32(ctx, 12), GPR_U32(ctx, 14))); // subu $v1,$t4,$t6
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), 1));            // addiu $v1,$v1,0x1
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 0x800));        // addiu $v0,$v0,0x800
    {   // mult $v0,$v0,$v1: signed 32x32 -> lo/hi, $v0 = low word
        const int64_t r = (int64_t)GPR_S32(ctx, 2) * (int64_t)GPR_S32(ctx, 3);
        ctx->lo = (uint64_t)(int64_t)(int32_t)r;
        ctx->hi = (uint64_t)(int64_t)(int32_t)(r >> 32);
        SET_GPR_S32(ctx, 2, (int32_t)r);
    }
    SET_GPR_U64(ctx, 5, ((int64_t)GPR_S64(ctx, 13) < (int64_t)GPR_S64(ctx, 11)) ? 1 : 0); // slt $a1,$t5,$t3
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 2), 0x7F));         // addiu $a0,$v0,0x7F
    SET_GPR_U64(ctx, 3, ((int64_t)GPR_S64(ctx, 2) < 0) ? 1 : 0);        // slti $v1,$v0,0x0
    if (GPR_U64(ctx, 3) != 0)
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 4));                           // movn $v0,$a0,$v1
    SET_GPR_S32(ctx, 2, SRA32(GPR_S32(ctx, 2), 7));                     // sra $v0,$v0,7
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 24), GPR_S32(ctx, 2))); // addu $v0,$t8,$v0
    SET_GPR_S32(ctx, 24, (int32_t)ADD32(GPR_U32(ctx, 2), 6));           // bnez delay: addiu $t8,$v0,6, always
    if (GPR_U64(ctx, 5) != GPR_U64(ctx, 0))                             // bnez $a1 -> label_16d3f4
        goto label_16d3f4;
    SET_GPR_U64(ctx, 8, GPR_U64(ctx, 14));                              // daddu $t0,$t6,$zero: col counter
label_16d398:
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 12) < (int64_t)GPR_S64(ctx, 8)) ? 1 : 0); // slt $v0,$t4,$t0
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 0))                             // bnel $v0 -> label_16d3e8 (skip block)
    {
        SET_GPR_S32(ctx, 11, (int32_t)ADD32(GPR_U32(ctx, 11), 1));      // delay: addiu $t3, taken only
        goto label_16d3e8;
    }
    SET_GPR_S32(ctx, 10, 1 << 16);                                      // lui $t2,1
    SET_GPR_U64(ctx, 10, GPR_U64(ctx, 10) | 0xFFFF);                    // ori $t2,$t2,0xFFFF (nop after)
label_16d3b0:
    for (;;)                                                            // column-word expansion loop
    {
        SET_GPR_S32(ctx, 4, (int32_t)g.ld32(GPR_U32(ctx, 9)));          // lw $a0,0($t1)
        SET_GPR_S32(ctx, 8, (int32_t)ADD32(GPR_U32(ctx, 8), 1));        // addiu $t0,$t0,0x1
        const bool more = GPR_S64(ctx, 12) < GPR_S64(ctx, 8);           // slt $a1,$t4,$t0
        SET_GPR_S32(ctx, 3, SRA32(GPR_S32(ctx, 4), 17));                // sra $v1,$a0,17
        SET_GPR_U64(ctx, 4, GPR_U64(ctx, 4) & GPR_U64(ctx, 10));        // and $a0,$a0,$t2
        SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 6), GPR_U32(ctx, 3))); // addu $v1,$a2,$v1
        SET_GPR_ZE32(ctx, 2, g.ld8(GPR_U32(ctx, 3)));                   // lbu $v0,0($v1)
        SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 17));                // sll $v0,$v0,17
        SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 4))); // addu $v0,$v0,$a0
        SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 7), GPR_U32(ctx, 2))); // addu $v0,$a3,$v0
        g.st32(GPR_U32(ctx, 9), GPR_U32(ctx, 2));                       // sw $v0,0($t1)
        SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 9), 4));        // beqz delay: addiu $t1, always
        if (!more)                                                      // beqz $a1 not taken -> exit
            break;
        if (g.backedge(0x16d3b0, 83))
            return;
    }
    SET_GPR_S32(ctx, 11, (int32_t)ADD32(GPR_U32(ctx, 11), 1));          // addiu $t3,$t3,0x1
label_16d3e8:
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 13) < (int64_t)GPR_S64(ctx, 11)) ? 1 : 0); // slt $v0,$t5,$t3
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 0))                             // beql $v0 -> label_16d398
    {
        SET_GPR_U64(ctx, 8, GPR_U64(ctx, 14));                          // delay: daddu $t0,$t6, taken only
        if (g.backedge(0x16d398, 3))
            return;
        goto label_16d398;
    }
label_16d3f4:
    SET_GPR_S32(ctx, 2, (int32_t)(int8_t)g.ld8(GPR_U32(ctx, 9)));       // lb $v0,0($t1)
    SET_GPR_ZE32(ctx, 4, g.ld8(GPR_U32(ctx, 9)));                       // bne delay: lbu $a0, always
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 25))                            // bne $v0,$t9 -> label_16d340
    {
        if (g.backedge(0x16d340, 2))
            return;
        goto label_16d340;
    }
label_16d400:
    g.st16(GPR_U32(ctx, 15) + 6, (uint16_t)GPR_U32(ctx, 24));           // sh $t8,0x6($t7)
label_16d404:
    g.ret();                                                            // jr $ra, no delay slot
}


// void textureCacheIn(_texture *tex): cache-in bookkeeping over the 16-entry texture cache at
// 0x6E5D80 (12-byte entries: u32 tex/next @0, s16 stamp @4, s16 len? @6, s16 lock/used flag @8).
// Globals: gp-0x1084 = current slot, gp-0x1080 = probe index, gp-0x1090 = clock word,
// gp-0x1094 = u16 counter; the lh table at 0x6E5D86 is each entry's +4 stamp. Mirrors the
// generated CFG instruction by instruction; resume pcs 0x16cf80/0x16cfd0/0x16d060/0x16d0c8/
// 0x16d0d0 skip the entry charge like the switch. Plain branches (beq/bne/beqz/bnez/b) run
// their delay slot on both paths; beql only when taken; where a delay slot clobbers the branch
// register ($v0 at 0x16d080/0x16d0b8) the condition is latched in a nested block first.
void textureCacheIn(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    switch (ctx->pc)
    {
    case 0x16cf80u:
        goto label_16cf80;
    case 0x16cfd0u:
        goto label_16cfd0;
    case 0x16d060u:
        goto label_16d060;
    case 0x16d0c8u:
        goto label_16d0c8;
    case 0x16d0d0u:
        goto label_16d0d0;
    default:
        break;
    }
    g.charge(144);
    SET_GPR_U64(ctx, 12, GPR_U64(ctx, 4));                            // daddu $t4,$a0,$zero: tex
    SET_GPR_S32(ctx, 7, g.ld32(ADD32(GPR_U32(ctx, 28), 4294963068))); // lw $a3,-0x1084($gp): cur slot
    SET_GPR_ZE32(ctx, 11, g.ld16(ADD32(GPR_U32(ctx, 12), 4)));        // lhu $t3,0x4($t4)
    SET_GPR_S32(ctx, 2, 1);                                           // addiu $v0,$zero,1
    SET_GPR_S32(ctx, 5, g.ld32(ADD32(GPR_U32(ctx, 28), 4294963072))); // lw $a1,-0x1080($gp): probe
    SET_GPR_U64(ctx, 8, GPR_U64(ctx, 7));                            // daddu $t0,$a3,$zero
    if (GPR_U64(ctx, 11) == 0)                                       // movz $t3,$v0,$t3
        SET_GPR_U64(ctx, 11, GPR_U64(ctx, 2));
    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 5));                            // beq delay: daddu $a2,$a1,$zero, both paths
    if (GPR_U64(ctx, 7) == GPR_U64(ctx, 5))                         // beq $a3,$a1: cur == probe
        goto label_16cf80;
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 7), -1));                 // addiu $v0,$a3,-1
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 28), 4294963056))); // lw $a0,-0x1090($gp): clock
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) & 15);                       // andi $v0,$v0,0xF
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 2), 1));                  // sll $v1,$v0,1
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 2)));    // addu $v1,$v1,$v0: 3*i
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 3), 2));                  // sll $v1,$v1,2: 12*i
    SET_GPR_S32(ctx, 1, (int32_t)(110u << 16));                      // lui $at,0x6E
    SET_GPR_S32(ctx, 1, ADD32(GPR_U32(ctx, 1), GPR_U32(ctx, 3)));    // addu $at,$at,$v1
    SET_GPR_S32(ctx, 3, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 1), 0x5D86))); // lh $v1,0x5D86($at): prev stamp
    SET_GPR_S32(ctx, 4, SUB32(GPR_U32(ctx, 4), GPR_U32(ctx, 3)));    // subu $a0,$a0,$v1: clock - stamp
    SET_GPR_U64(ctx, 4, ((int64_t)GPR_S64(ctx, 4) < (int64_t)GPR_S64(ctx, 11)) ? 1 : 0); // slt $a0,$a0,$t3
    SET_GPR_S32(ctx, 13, (int32_t)(110u << 16));                     // bnez delay: lui $t5,0x6E, both paths
    if (GPR_U64(ctx, 4) != 0)                                       // bnez $a0: evict walk
        goto label_16cf84;
    SET_GPR_U64(ctx, 9, GPR_U64(ctx, 3));                            // b delay: daddu $t1,$v1,$zero (always taken)
    goto label_16d024;                                               // reuse path
label_16cf80:
    SET_GPR_S32(ctx, 13, (int32_t)(110u << 16));                     // lui $t5,0x6E
label_16cf84:
    SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 8), -1));                 // addiu $a0,$t0,-1
    SET_GPR_S32(ctx, 8, ADD32(GPR_U32(ctx, 13), 0x5D80));            // addiu $t0,$t5,0x5D80: cache base
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 4) & 15);                       // andi $a0,$a0,0xF: prev slot
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 6), 1));                  // sll $v0,$a2,1
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 4), 1));                  // sll $v1,$a0,1
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 6)));    // addu $v0,$v0,$a2: 3*a2
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 4)));    // addu $v1,$v1,$a0: 3*prev
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                  // sll $v0,$v0,2: 12*a2
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 3), 2));                  // sll $v1,$v1,2: 12*prev
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 8)));    // addu $v0,$v0,$t0: entry(a2)
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 8)));    // addu $v1,$v1,$t0: entry(prev)
    SET_GPR_S32(ctx, 4, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 2), 4))); // lh $a0,0x4($v0): entry(a2).stamp
    SET_GPR_S32(ctx, 2, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 3), 4))); // lh $v0,0x4($v1): entry(prev).stamp
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 2) < (int64_t)GPR_S64(ctx, 4)) ? 1 : 0); // slt $v0,$v0,$a0
    SET_GPR_U64(ctx, 9, 0);                                          // beqz delay: daddu $t1,$zero,$zero, both paths
    if (GPR_U64(ctx, 2) == 0)                                       // prev not older: no evict walk
        goto label_16d024;
    SET_GPR_U64(ctx, 7, GPR_U64(ctx, 8));                            // daddu $a3,$t0,$zero: cache base
    SET_GPR_U64(ctx, 8, GPR_U64(ctx, 3));                            // daddu $t0,$v1,$zero: entry(prev)
label_16cfd0:                                                        // evict-walk head
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 6), 1));                  // sll $v0,$a2,1
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 6)));    // addu $v0,$v0,$a2: 3*a2
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                  // sll $v0,$v0,2: 12*a2
    SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 7)));    // addu $a0,$v0,$a3: entry(a2)
    SET_GPR_S32(ctx, 3, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 4), 8))); // lh $v1,0x8($a0): flag
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 6), 1));                  // bnez delay: addiu $v0,$a2,1, both paths
    if (GPR_U64(ctx, 3) != 0)                                       // occupied: stop walking
        goto label_16d158;
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 4), 0)));          // lw $a0,0x0($a0): tex ptr
    SET_GPR_U64(ctx, 5, GPR_U64(ctx, 2) & 15);                       // andi $a1,$v0,0xF: next slot
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 5), 1));                  // sll $v1,$a1,1
    g.st16(ADD32(GPR_U32(ctx, 4), 0x18), 0);                         // sh $zero,0x18($a0): clear cached
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 5)));    // addu $v1,$v1,$a1: 3*next
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 3), 2));                  // sll $v1,$v1,2: 12*next
    SET_GPR_S32(ctx, 2, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 8), 4))); // lh $v0,0x4($t0): entry(prev).stamp
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 7)));    // addu $v1,$v1,$a3: entry(next)
    g.st32(ADD32(GPR_U32(ctx, 28), 4294963072), GPR_U32(ctx, 5));    // sw $a1,-0x1080($gp): probe = next
    SET_GPR_S32(ctx, 4, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 3), 4))); // lh $a0,0x4($v1): entry(next).stamp
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 2) < (int64_t)GPR_S64(ctx, 4)) ? 1 : 0); // slt $v0,$v0,$a0
    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 5));                            // bnez delay: daddu $a2,$a1,$zero, both paths
    if (GPR_U64(ctx, 2) != 0)                                       // prev older than next: keep walking
    {
        if (g.backedge(0x16cfd0u, 58))
            return;
        goto label_16cfd0;
    }
    SET_GPR_S32(ctx, 7, g.ld32(ADD32(GPR_U32(ctx, 28), 4294963068))); // lw $a3,-0x1084($gp)
label_16d024:
    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 5));                            // beq delay: daddu $a2,$a1,$zero, both paths
    if (GPR_U64(ctx, 5) == GPR_U64(ctx, 7))                         // beq $a1,$a3: wrapped -> insert tail
        goto label_16d0d4;
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 5), 1));                  // sll $v0,$a1,1
    SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 13), 0x5D80));            // addiu $a0,$t5,0x5D80: cache base
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 5)));    // addu $v0,$v0,$a1: 3*a1
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                  // sll $v0,$v0,2: 12*a1
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 4)));    // addu $v0,$v0,$a0: entry(a1)
    SET_GPR_S32(ctx, 3, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 2), 4))); // lh $v1,0x4($v0): entry.stamp
    SET_GPR_U64(ctx, 3, ((int64_t)GPR_S64(ctx, 3) < (int64_t)GPR_S64(ctx, 9)) ? 1 : 0); // slt $v1,$v1,$t1
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 7), 1));                  // bnez delay: addiu $v0,$a3,1, both paths
    if (GPR_U64(ctx, 3) != 0)                                       // newer than t1: insert after
        goto label_16d0d8;
    SET_GPR_U64(ctx, 8, GPR_U64(ctx, 4));                            // daddu $t0,$a0,$zero: entry cursor
    SET_GPR_S32(ctx, 10, ADD32(GPR_U32(ctx, 9), GPR_U32(ctx, 11)));  // addu $t2,$t1,$t3: limit
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 6), 1));                  // sll $v0,$a2,1
label_16d060:                                                        // insert-walk head
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 6)));    // addu $v0,$v0,$a2: 3*a2
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                  // sll $v0,$v0,2: 12*a2
    SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 8)));    // addu $a0,$v0,$t0: entry(a2)
    SET_GPR_S32(ctx, 3, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 4), 4))); // lh $v1,0x4($a0): entry.stamp
    SET_GPR_U64(ctx, 3, ((int64_t)GPR_S64(ctx, 3) < (int64_t)GPR_S64(ctx, 10)) ? 1 : 0); // slt $v1,$v1,$t2
    if (GPR_U64(ctx, 3) == 0)                                       // beql (likely): delay only when taken
    {
        SET_GPR_S32(ctx, 7, g.ld32(ADD32(GPR_U32(ctx, 28), 4294963068))); // delay: lw $a3,-0x1084($gp)
        goto label_16d0c8;
    }
    SET_GPR_S32(ctx, 2, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 4), 8))); // lh $v0,0x8($a0): flag
    { // bnez tests $v0; the delay slot addiu $v0,$a2,1 clobbers it on both paths
        const bool occupied = GPR_U64(ctx, 2) != 0;
        SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 6), 1));              // bnez delay: addiu $v0,$a2,1, both paths
        if (occupied)
            goto label_16d158;
    }
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 4), 0)));          // lw $a0,0x0($a0): tex ptr
    SET_GPR_U64(ctx, 5, GPR_U64(ctx, 2) & 15);                       // andi $a1,$v0,0xF: next slot
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 5), 1));                  // sll $v1,$a1,1
    g.st16(ADD32(GPR_U32(ctx, 4), 0x18), 0);                         // sh $zero,0x18($a0): clear cached
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 5)));    // addu $v1,$v1,$a1: 3*next
    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 5));                            // daddu $a2,$a1,$zero
    SET_GPR_S32(ctx, 3, SLL32(GPR_U32(ctx, 3), 2));                  // sll $v1,$v1,2: 12*next
    g.st32(ADD32(GPR_U32(ctx, 28), 4294963072), GPR_U32(ctx, 5));    // sw $a1,-0x1080($gp): probe = next
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 8)));    // beq delay: addu $v1,$v1,$t0, both paths
    if (GPR_U64(ctx, 5) == GPR_U64(ctx, 7))                         // beq $a1,$a3: wrapped
        goto label_16d0d0;
    SET_GPR_S32(ctx, 2, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 3), 4))); // lh $v0,0x4($v1): entry(next).stamp
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 2) < (int64_t)GPR_S64(ctx, 9)) ? 1 : 0); // slt $v0,$v0,$t1
    { // beqz tests the slt result; the delay slot sll $v0,$a2,1 clobbers it on both paths
        const bool walk = GPR_U64(ctx, 2) == 0;
        SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 6), 1));              // beqz delay: sll $v0,$a2,1, both paths
        if (walk)
        {
            if (g.backedge(0x16d060u, 34))
                return;
            goto label_16d060;
        }
    }
    SET_GPR_S32(ctx, 7, g.ld32(ADD32(GPR_U32(ctx, 28), 4294963068))); // b delay: lw $a3,-0x1084($gp)
    goto label_16d0d4;
label_16d0c8:
    SET_GPR_S32(ctx, 5, g.ld32(ADD32(GPR_U32(ctx, 28), 4294963072))); // b delay: lw $a1,-0x1080($gp)
    goto label_16d0d4;
label_16d0d0:
    SET_GPR_S32(ctx, 7, g.ld32(ADD32(GPR_U32(ctx, 28), 4294963068))); // lw $a3,-0x1084($gp)
label_16d0d4:
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 7), 1));                  // addiu $v0,$a3,1
label_16d0d8:
    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 2) & 15);                       // andi $a2,$v0,0xF: insert slot
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 7), 1));                  // bne delay: sll $v0,$a3,1, both paths
    if (GPR_U64(ctx, 6) != GPR_U64(ctx, 5))                         // bne $a2,$a1: slot differs -> insert
        goto label_16d11c;
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 6), 1));                  // sll $v0,$a2,1
    SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 13), 0x5D80));            // addiu $a0,$t5,0x5D80: cache base
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 6)));    // addu $v0,$v0,$a2: 3*a2
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                  // sll $v0,$v0,2: 12*a2
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 4)));    // addu $v0,$v0,$a0: entry(a2)
    SET_GPR_S32(ctx, 3, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 2), 8))); // lh $v1,0x8($v0): flag
    SET_GPR_S32(ctx, 7, g.ld32(ADD32(GPR_U32(ctx, 28), 4294963068))); // bnez delay: lw $a3,-0x1084($gp), both paths
    if (GPR_U64(ctx, 3) != 0)                                       // occupied: give up
        goto label_16d158;
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 2), 0)));          // lw $v1,0x0($v0): tex ptr
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 6), 1));                  // addiu $v0,$a2,1
    SET_GPR_U64(ctx, 5, GPR_U64(ctx, 2) & 15);                       // andi $a1,$v0,0xF
    g.st16(ADD32(GPR_U32(ctx, 3), 0x18), 0);                         // sh $zero,0x18($v1): clear cached
    g.st32(ADD32(GPR_U32(ctx, 28), 4294963072), GPR_U32(ctx, 5));    // sw $a1,-0x1080($gp)
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 7), 1));                  // sll $v0,$a3,1
label_16d11c:
    SET_GPR_ZE32(ctx, 4, g.ld16(ADD32(GPR_U32(ctx, 28), 4294963052))); // lhu $a0,-0x1094($gp): counter
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 7)));    // addu $v0,$v0,$a3: 3*a3
    SET_GPR_ZE32(ctx, 5, g.ld16(ADD32(GPR_U32(ctx, 28), 4294963068))); // lhu $a1,-0x1084($gp): cur slot
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 13), 0x5D80));            // addiu $v1,$t5,0x5D80: cache base
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                  // sll $v0,$v0,2: 12*a3
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 3)));    // addu $v0,$v0,$v1: insert entry
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 9), GPR_U32(ctx, 11)));   // addu $v1,$t1,$t3
    SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 4), GPR_U32(ctx, 9)));    // addu $a0,$a0,$t1: counter + t1
    g.st16(ADD32(GPR_U32(ctx, 2), 6), GPR_U32(ctx, 3));              // sh $v1,0x6($v0)
    g.st16(ADD32(GPR_U32(ctx, 2), 4), GPR_U32(ctx, 9));              // sh $t1,0x4($v0)
    g.st16(ADD32(GPR_U32(ctx, 2), 8), 0);                            // sh $zero,0x8($v0): clear flag
    g.st32(ADD32(GPR_U32(ctx, 2), 0), GPR_U32(ctx, 12));             // sw $t4,0x0($v0): tex ptr
    g.st16(ADD32(GPR_U32(ctx, 12), 0x1A), GPR_U32(ctx, 5));          // sh $a1,0x1A($t4): cache index
    g.st16(ADD32(GPR_U32(ctx, 12), 0x18), GPR_U32(ctx, 4));          // sh $a0,0x18($t4): cached stamp
    g.st32(ADD32(GPR_U32(ctx, 28), 4294963068), GPR_U32(ctx, 6));    // sw $a2,-0x1084($gp): cur = slot
label_16d158:
    g.ret();                                                         // jr $ra, no delay slot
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
HALOGEN_GAME_FUNC(0x16d410, makeUnscrambleTable, Void);
HALOGEN_GAME_FUNC(0x1711d0, processHuffman, Void);
HALOGEN_GAME_FUNC(0x16d160, textureInitTexture, Void);
HALOGEN_GAME_FUNC(0x16d278, textureInitTextureBlock, Void);
HALOGEN_GAME_FUNC(0x16cf20, textureCacheIn, Void);
