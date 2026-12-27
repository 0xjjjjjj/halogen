// Text/charset helpers (no existing module fits; new file per grind README).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;
using halogen::grind::generatedFunction;

constexpr uint32_t kSjisTable = 0x42df0c; // u16 entries at stride 4: lui 0x43 + addiu -0x20F4
constexpr uint32_t kSjisSpecial = 0x42e010; // 3 x {u16 base, u16 sub} for digits/A-Z/a-z

// int Ascii2Sjis(unsigned char c): classify the byte into a range and map it to SJIS.
// Punctuation ranges read kSjisTable[(c - base) * 4] (bases 1, 0xB, 0x25, 0x3F cover
// contiguous indices 0x1F..0x3F); digits/A-Z/a-z use kSjisSpecial[a1]: base + c - sub.
// Bytes outside every range (and 0x7F..0xFF) return 0.
void ascii2Sjis(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(66);
    const uint32_t c = g.arg(0) & 0xff;                  // andi $a2,$a0,0xFF
    uint32_t a0 = 0;                                     // daddu $a0,$zero,$zero: table base
    uint32_t a1 = 0;                                     // special-path selector
    auto inRange = [&](uint32_t add, uint32_t n) { return ((c + add) & 0xff) < n; };
    if (inRange(0xe0, 0x10))
        a0 = 1;                                         // 0x20..0x2F
    else if (inRange(0xd0, 0x0a))
        a1 = 0;                                       // 0x30..0x39: special path
    else if (inRange(0xc6, 0x07))
        a0 = 0xb;                                     // 0x3A..0x40
    else if (inRange(0xbf, 0x1a))
        a1 = 1;                                       // 0x41..0x5A: special path
    else if (inRange(0xa5, 0x06))
        a0 = 0x25;                                    // 0x5B..0x60
    else if (inRange(0x9f, 0x1a))
        a1 = 2;                                       // 0x61..0x7A: special path
    else
    {
        a0 = 0x3f;                                   // 0x24fbb0
        if (!inRange(0x85, 0x04))                    // not 0x7B..0x7E: daddu $v0,$zero,$zero
        {
            g.ret(0);
            return;
        }
    }
    if (a0 != 0)                                     // beqz $a0 -> special path
    {
        g.ret(g.ld16(kSjisTable + (c - a0) * 4));   // lhu -0x20F4(0x430000 + (c-a0)<<2)
        return;
    }
    const uint32_t ptr = kSjisSpecial + a1 * 4;      // sll $a0,$a1,2; addiu $v1,-0x1FF0
    g.ret((g.ld16(ptr) + c - g.ld16(ptr + 2)) & 0xffff); // addu/subu; andi delay slot
}

// int fontStringSizeu(Font *, unsigned short *, int): tail thunk into the real
// _fontStringSizeu at 0x173140 (sd/ld $ra prologue is dead scratch, omitted).
void fontStringSizeu(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    generatedFunction(0x173140)(rdram, ctx, runtime);
}

// int fontStringSize(Font *, char *, int): tail thunk into the real
// _fontStringSize at 0x172AB8 (sd/ld $ra prologue is dead scratch, omitted;
// the addiu $sp delay slot only undoes the prologue's -0x10).
void fontStringSize(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    generatedFunction(0x172AB8)(rdram, ctx, runtime);
}

// unsigned fontColor(unsigned pos, int alpha, int flag): bumps the font-texture
// heap cursor: carves a 0x30-byte chunk out of the block at kHeapCursor, writes
// its header qwords, and chains the cursors. *kHeapHead (u16) accumulates 2*nmChars;
// kNmDirectQWords gains 2*nmChars then +3, which is also the returned $v0. flag==0
// also records lastFontColor/lastFontCharAlpha. The generated dsll32/sd qwords are
// paired st32s (native memcpy: lo word at +0, hi word at +4).
void fontColor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(50);
    constexpr uint32_t kLastFontColor = 0x486988;      // bss lastFontColor
    constexpr uint32_t kHeapHead = 0x486994;          // bss reglistLoopCount: heap cursor here
    constexpr uint32_t kNmChars = 0x486998;           // bss nmChars: u16 char counter
    constexpr uint32_t kNmDirectQWords = 0x48699C;    // bss nmDirectQWords: qword counter
    constexpr uint32_t kFontCharAlpha = 0x484118;     // fontCharAlpha
    constexpr uint32_t kLastFontCharAlpha = 0x48411C; // lastFontCharAlpha
    constexpr uint32_t kHeapCursor = 0x6E93D0;        // bss: current chunk (lui 0x6F/addiu -0x6C30)
    constexpr uint32_t kHeapCursorPrev = 0x6E93D8;    // bss: previous chunk

    const uint32_t arg0 = g.arg(0), arg1 = g.arg(1), arg2 = g.arg(2);
    const uint32_t head = g.ld32(kHeapHead);
    const uint32_t chars = g.ld32(kNmChars);
    const uint32_t heap = g.ld32(kHeapCursor);
    const uint32_t qwords = g.ld32(kNmDirectQWords);
    auto st64 = [&g](uint32_t a, uint64_t v) {
        g.st32(a, static_cast<uint32_t>(v));
        g.st32(a + 4, static_cast<uint32_t>(v >> 32));
    };

    g.st16(head, static_cast<uint16_t>(g.ld16(head) + chars * 2)); // lhu/addu/sh
    g.st32(kNmChars, 0);                                // sw $zero, -0x1058($gp)
    g.st32(kNmDirectQWords, qwords + chars * 2);       // addu/sw before the chunk writes
    st64(heap + 0x00, 0x1000000000000001ull);          // 0x8000 dsll32 13; ld/or $t7/sd net
    st64(heap + 0x08, 14);                             // sd $t5 (0xE)
    g.st32(heap + 0x10, arg0);                         // sw $t8 (entry $a0)
    g.st32(heap + 0x14, 0);                            // sw $zero
    st64(heap + 0x18, 1);                              // sd $t4
    g.st32(kHeapCursor, heap + 0x30);                 // sw $v1: cursor -> next chunk
    g.st32(kHeapHead, heap + 0x20);                   // sw $a0 (heap + 0x20)
    st64(heap + 0x20, 0x2400000000008000ull);         // sd $t2 (0x2400 << 32 | 0x8000)
    st64(heap + 0x28, 0x53);                          // sd $t3 (83)
    g.st32(kHeapCursorPrev, heap);                    // sw $a3: prev cursor
    const uint32_t result = qwords + chars * 2 + 3;   // lw counter/addiu 3 in the bnez delay slot
    g.st32(kNmDirectQWords, result);
    if (arg2 == 0)                                    // bnez $a2 skips the three stores
    {
        g.st32(kLastFontColor, arg0);
        g.st32(kLastFontCharAlpha, arg1);
        g.st32(kFontCharAlpha, arg1);
    }
    g.ret(result);
}

// void fontScissor(int x, int y, int w, int h): like fontColor's chunk carve, but the
// +0x10 qword holds a packed GS screen register: sext32(x*2) | sext32(2w-1)<<16 |
// y<<32 | h<<48, with x,y clamped >= 0 and w <= 640, h <= 447 (slti/movz/movn on the
// low 32 bits). dsll32 sa=0 compiles as a 32-bit shift, so y lands in the high half.
// *kHeapHead gains 2*nmChars, kNmDirectQWords gains
// 2*nmChars then +3, kHeapHead moves to heap+0x20, scissored is set to 1.
void fontScissor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(64);
    constexpr uint32_t kHeapHead = 0x486994;       // bss: pointer whose u16 counts chars
    constexpr uint32_t kNmChars = 0x486998;        // bss nmChars: u16 char counter
    constexpr uint32_t kNmDirectQWords = 0x48699C; // bss nmDirectQWords: qword counter
    constexpr uint32_t kScissored = 0x4869A4;      // bss scissored flag
    constexpr uint32_t kHeapCursor = 0x6E93D0;     // bss: current chunk
    constexpr uint32_t kHeapCursorPrev = 0x6E93D8; // bss: previous chunk
    auto st64 = [&g](uint32_t a, uint64_t v) {
        g.st32(a, static_cast<uint32_t>(v));
        g.st32(a + 4, static_cast<uint32_t>(v >> 32));
    };

    const uint32_t head = g.ld32(kHeapHead);
    const uint32_t chars = g.ld32(kNmChars);
    // movz clamps w on the low 32 bits: (int32)w >= 641 -> 640.
    uint32_t w32 = static_cast<uint32_t>(g.arg(2));
    if (static_cast<int32_t>(w32) >= 641)
        w32 = 640;
    g.st16(head, static_cast<uint16_t>(g.ld16(head) + chars * 2)); // lhu/addu/sh
    // movn clamps x and y at 0 (slti on the low 32 bits + movn $zero);
    // movz clamps h: (int32)h >= 448 -> 447.
    uint64_t x64 = GPR_U64(ctx, 4);
    if (static_cast<int32_t>(static_cast<uint32_t>(x64)) < 0)
        x64 = 0;
    uint64_t y64 = GPR_U64(ctx, 5);
    if (static_cast<int32_t>(static_cast<uint32_t>(y64)) < 0)
        y64 = 0;
    uint64_t h64 = GPR_U64(ctx, 7);
    if (static_cast<int32_t>(static_cast<uint32_t>(h64)) >= 448)
        h64 = 447;
    // Packed GS register, mirroring sll/addiu/dsll/dsll32/or:
    // sext32(2w-1) << 16 | y << 32 (dsll32 sa=0 compiles as <<32) | h << 48 | sext32(x*2).
    const uint32_t w2m1 = (w32 << 1) - 1u; // sll $6,1 then addiu $6,-1
    const uint64_t packed = (static_cast<uint64_t>(static_cast<int32_t>(w2m1)) << 16)
                          | (y64 << 32)
                          | (h64 << 48)
                          | static_cast<uint64_t>(static_cast<int32_t>(static_cast<uint32_t>(x64) << 1));
    const uint32_t qwords = g.ld32(kNmDirectQWords);
    g.st32(kNmDirectQWords, qwords + chars * 2); // addu/sw at 0x172f1c
    g.st32(kNmChars, 0);                        // sw $zero at 0x172f2c: reset the char counter
    const uint32_t heap = g.ld32(kHeapCursor);
    st64(heap + 0x00, 0x1000000000000000ull);    // sd $v0 (0x8000 dsll32 13)
    st64(heap + 0x08, 14);                       // sd $a0 (0xE)
    st64(heap + 0x18, 0x40);                     // sd $a2 (64) at chunk+0x10+8
    st64(heap + 0x10, packed);                   // sd $a3 at chunk+0x10
    g.st32(kHeapCursor, heap + 0x30);            // sw $a0: cursor -> next chunk
    uint64_t q0 = 0;                             // ld $v0, 0($v1): read back what we stored
    {
        q0 = static_cast<uint64_t>(g.ld32(heap)) | (static_cast<uint64_t>(g.ld32(heap + 4)) << 32);
    }
    g.st32(kHeapCursorPrev, heap);               // sw $v1, 8($t1)
    st64(heap + 0x00, q0 | 1);                   // ld/or $t4/sd: header ends 0x...0001
    g.st32(kHeapHead, heap + 0x20);              // sw $a1
    st64(heap + 0x28, 0x53);                     // sd $t3 (83)
    st64(heap + 0x20, 0x2400000000008000ull);    // sd $t2 (0x2400 << 32 | 0x8000)
    g.st32(kScissored, 1);                       // sw $a2
    g.st32(kNmDirectQWords, qwords + chars * 2 + 3); // lw/addiu 3/sw in the jr delay slot
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x24fb08, ascii2Sjis, Int);
HALOGEN_GAME_FUNC(0x1744a0, fontStringSizeu, Int);
HALOGEN_GAME_FUNC(0x174390, fontStringSize, Int);
HALOGEN_GAME_FUNC(0x172dc0, fontColor, Int);
HALOGEN_GAME_FUNC(0x172e88, fontScissor, Void);
