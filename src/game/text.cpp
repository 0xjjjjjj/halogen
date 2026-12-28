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

// void drawTexture(Packet&, int, int, int, int, int, int, int, int, int): writes one
// texture block into the GS packet at $a0 and advances the packet word by 0x20. The
// state at kScanMask picks the variant: (flag && state==2) || (!flag && state==3)
// emits the plain block (x/y pairs +4 each); the swapped condition emits the fractal
// variant whose first coordinate packs ((a1>>1)<<4)+arg instead of arg+4, and stores
// the advance word before the block. flag = a3 & 0x10. Args: Packet& in $4, seven
// ints in $5-$11, two more ints in the caller frame at [sp]/[sp+8] (st1/st2 below,
// both loaded unconditionally: the lw $17 sits in a non-likely beqz delay slot).
// The prologue saves the caller's full 64-bit $s0/$s1 to the new frame (sd to
// [sp-0x10]/[sp-8] after addiu -0x10) and reuses the registers as st2/st1; state is
// reloaded after the first block. Each generated sd ORs two sign-extended 32-bit
// pieces: both words are written, low = u32 OR, high = shi(x)|shi(y); caller-resident
// pieces ($a2/$a4 moved whole) keep the caller's upper half.
void drawTexture(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(75);
    constexpr uint32_t kScanMask = 0x4869ac; // lw -0x1044($gp): block-select state
    const uint32_t sp = GPR_U32(ctx, 29);   // entry $sp (generated code adds -0x10 first)
    const uint32_t pkt = g.arg(0);          // $t8 = $a0
    const bool flag = (g.arg(3) & 0x10) != 0; // andi $14,$13,0x10 ($13 = whole $a3)

    const uint64_t s0 = GPR_U64(ctx, 16);  // sd $16,0($sp): caller's $s0
    const uint64_t s1 = GPR_U64(ctx, 17);  // sd $17,8($sp): caller's $s1
    g.st32(sp - 16, static_cast<uint32_t>(s0));
    g.st32(sp - 12, static_cast<uint32_t>(s0 >> 32));
    g.st32(sp - 8, static_cast<uint32_t>(s1));
    g.st32(sp - 4, static_cast<uint32_t>(s1 >> 32));

    const uint32_t st2 = g.ld32(sp + 8); // lw $16,0x18($sp)
    const uint32_t st1 = g.ld32(sp);     // lw $17,0x10($sp): beqz delay slot, always runs
    uint32_t state = g.ld32(kScanMask);

    // The runtime sign-extends every 32-bit ALU result (SET_GPR_S32) while OR keeps
    // the full 64 bits; sext() reproduces that extension for the sd writes below.
    auto sext = [](uint32_t v) {
        return static_cast<uint64_t>(static_cast<int32_t>(v));
    };
    auto sll16 = [](uint32_t v) { return static_cast<uint32_t>(v << 16); };
    auto st64 = [&g](uint32_t a, uint64_t v) {
        g.st32(a, static_cast<uint32_t>(v));
        g.st32(a + 4, static_cast<uint32_t>(v >> 32));
    };

    if ((flag ? state == 2 : state == 3)) // beqz $14 picks the state==3 / state==2 test
    {
        const uint32_t ptr = g.ld32(pkt); // lw $4,0($12) at 0x173334
        st64(ptr + 0x00, sext(g.arg(6) + 4) | sext(sll16(g.arg(7) + 4))); // or/sd $2
        st64(ptr + 0x08, GPR_U64(ctx, 6) | sext(sll16(g.arg(3))));        // or/sd $15|$3
        st64(ptr + 0x10, sext(st1 + 4) | sext(sll16(st2 + 4)));           // or/sd $7|$6
        st64(ptr + 0x18, GPR_U64(ctx, 8) | sext(sll16(g.arg(5))));        // or/sd $24|$8
        g.st32(pkt, ptr + 0x20);      // sw $2,0($12): advance the packet
        state = g.ld32(kScanMask);    // lw at 0x173378, after the block
    }
    if ((flag ? state == 3 : state == 2))
    {
        const uint32_t ptr = g.ld32(pkt); // lw $7,0($12) at 0x1733a4, before the sw below
        const uint32_t half = static_cast<uint32_t>(static_cast<int32_t>(g.arg(1)) >> 1); // sra $2,$25,1
        const uint32_t vinit = half << 4;                                                  // sll $2,$2,4
        g.st32(pkt, ptr + 0x20);       // sw $2,0($12) at 0x1733e0: advance first
        st64(ptr + 0x00, sext(g.arg(6) + 4) | sext(sll16(vinit + g.arg(7)))); // addu $2,$2,$11
        st64(ptr + 0x08, GPR_U64(ctx, 6) | sext(sll16(g.arg(3))));            // or/sd $15|$5
        st64(ptr + 0x10, sext(st1 + 4) | sext(sll16(vinit + st2)));           // addu $3,$2,$16
        st64(ptr + 0x18, GPR_U64(ctx, 8) | sext(sll16(g.arg(5))));            // or/sd $24|$9
    }
    g.ret();
}

// void fontStart(Font *, int, unsigned, int): carves the next font region. Copies the glistp base
// as two qwords (the glistp base plus two words of stack garbage -- an ldl/ldr over-read) into
// the heap cursor at 0x6E93D0, advances it by 12, zero-fills from there up to the next (addr & 15) == 12 byte, then
// writes the entry's qwords around the fill pointer and rewrites the cursor globals. The fill loop
// is the only yield point (backedge 0x172c78, 49 cycles); $t8/$v1 live in ctx for the resume.
void fontStart(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kGlistp = 0x4844C8;         // data glistp: region base
    constexpr uint32_t kFontCharAlpha = 0x484118;  // receives arg3 here
    constexpr uint32_t kLastFontColor = 0x486988;  // receives arg2 here
    constexpr uint32_t kCurFont = 0x48698C;        // bss curFont: the font argument
    constexpr uint32_t kRegionEnd = 0x486990;      // bss vifDirectQWordCount: final $t8 here
    constexpr uint32_t kHeapHead = 0x486994;       // bss reglistLoopCount: $t8+0x84 here
    constexpr uint32_t kNmChars = 0x486998;        // bss nmChars: zeroed here
    constexpr uint32_t kNmDirectQWords = 0x48699C; // bss nmDirectQWords: 9 here
    constexpr uint32_t kRestrictChars = 0x4869A0;  // bss restrictChars: 0x186A0 here
    constexpr uint32_t kScissored = 0x4869A4;      // bss scissored: zeroed here
    constexpr uint32_t kDrawBucket = 0x4869A8;     // bss drawBucket: arg1 here
    constexpr uint32_t kHeapCursor = 0x6E93D0;     // bss p: region cursor (fontColor's kHeapCursor)
    constexpr uint32_t kHeapCursorPrev = 0x6E93D8; // bss: previous chunk (fontColor's name)

    bool fillSkipped = false;
    if (ctx->pc != 0x172c78u) // fresh entry (generated switch default); 0x172c78 resumes the fill loop
    {
        g.charge(126);
        ctx->pc = 0x172bc8u;
        const uint32_t base0 = g.ld32(kGlistp);        // lw $v1,-0x3528($gp)
        SET_GPR_S32(ctx, 29, GPR_S32(ctx, 29) - 0x60); // addiu $sp,$sp,-0x60
        const uint32_t sp = GPR_U32(ctx, 29);
        WRITE64(sp + 0x50, GPR_U64(ctx, 30));          // sd $fp,0x50($sp)
        SET_GPR_S32(ctx, 30, 0x6F0000);                // lui $fp,0x6F: $t0 = fp-0x6C30 = kHeapCursor
        for (int i = 0; i < 8; ++i)                    // sd $s0..$s7,0x10($sp)..0x48($sp)
            WRITE64(sp + 0x10 + 8u * static_cast<uint32_t>(i), GPR_U64(ctx, 16 + i));
        g.st32(sp, base0);                             // sw $v1,0($sp)
        const uint64_t q = READ64(sp);                // ldl 0x7/ldr 0x0($sp): 8 bytes at sp+0
        WRITE64(kHeapCursor, q);                      // sdl 0x7/sdr 0x0($t0)
        const uint64_t q2 = READ64(sp + 8);           // ldl 0xF/ldr 0x8($sp): next 8 bytes
        WRITE64(kHeapCursor + 8, q2);                 // sdl 0xF/sdr 0x8($t0)
        g.st32(kDrawBucket, g.arg(1));                // sw $a1,-0x1048($gp)
        const uint32_t base = g.ld32(kHeapCursor);    // lw $v1,0($t0): q's low half
        g.st32(kCurFont, g.arg(0));                   // sw $a0,-0x1064($gp)
        const uint32_t cur = base + 12;               // addiu $a0,$v1,0xC / daddu $t8,$a0,$zero
        g.st32(kRestrictChars, 0x186A0);              // sw $v0,-0x1050($gp): lui 1 | ori 0x86A0
        g.st32(kFontCharAlpha, g.arg(3));             // sw $a3,-0x38D8($gp)
        g.st32(kHeapCursor, cur);                     // sw $a0,0($t0): cursor advances 12
        g.st32(kNmChars, 0);                          // sw $zero,-0x1058($gp)
        g.st32(kLastFontColor, g.arg(2));             // sw $t9,-0x1068($gp): $t9 = arg2 (daddu)
        g.st32(base + 8, 0x11000000);                 // sw $a2,0x8($v1): lui 0x1100
        SET_GPR_S32(ctx, 24, static_cast<int32_t>(cur)); // $t8 in ctx: the fill loop may yield
        if ((cur & 15u) == 12u)                       // beq $v0,$t1 ($v0 = andi'd $t8): no fill
        {
            g.st32(kHeapCursor + 4, base);            // delay sw $v1,4($t0)
            fillSkipped = true;
        }
        else
        {
            SET_GPR_S32(ctx, 3, 12);                  // addiu $v1,$zero,0xC: fill limit (offset 12)
            g.st8(cur, 0);                            // sb $zero,0($t8)
        }
    }
    if (!fillSkipped)
    {
        for (;;)                                      // loop head 0x172c78
        {
            const uint32_t t8 = static_cast<uint32_t>(GPR_S32(ctx, 24) + 1); // addiu $t8,$t8,1
            SET_GPR_S32(ctx, 24, static_cast<int32_t>(t8));
            if ((t8 & 15u) != GPR_U32(ctx, 3))       // bnel $v0,$v1: keep filling
            {
                g.st8(t8, 0);                        // sb $zero,0($t8): delay slot, taken only
                if (g.backedge(0x172c78u, 49))
                    return;                          // yield: resumes at 0x172c78
            }
            else
                break;                               // bnel not taken -> label_172c94
        }
    }
    {
        // label_172c94: initialise the carved entry around $t8 (the final fill pointer).
        const uint32_t t8 = GPR_U32(ctx, 24);
        g.st32(kRegionEnd, t8);                      // sw $t8,-0x1060($gp)
        WRITE64(t8 + 0x04, 1ull << 60);              // sd $v0: 0x8000 dsll32 13
        WRITE64(t8 + 0x0C, 14);                      // sd $a1,8($a0): $a1 = 0xE, $a0 = $t8+4
        WRITE64(t8 + 0x14, 0);                       // sd $zero,0($t1): $t1 = $t8+0x14
        WRITE64(t8 + 0x1C, 63);                      // sd $a2,8($t1): $a2 = 0x3F
        WRITE64(t8 + 0x24, 0);                       // sd $zero,0($t3): $t3 = $t8+0x24
        WRITE64(t8 + 0x2C, 6);                       // sd $t2,8($t3): $t2 = 6
        WRITE64(t8 + 0x34, 1);                       // sd $t7,0($t6): $t7 = 1, $t6 = $t8+0x34
        WRITE64(t8 + 0x3C, 20);                      // sd $t5,8($t6): $t5 = 0x14
        WRITE64(t8 + 0x4C, 1);                       // sd $t7,8($t0): $t0 = $t8+0x44
        WRITE64(t8 + 0x54, 68);                      // sd $s6,0($s0): $s6 = 0x44, $s0 = $t8+0x54
        WRITE64(t8 + 0x5C, 66);                      // sd $s2,8($s0): $s2 = 0x42
        WRITE64(t8 + 0x64, 342);                     // sd $s4,0($s1): $s4 = 0x156, $s1 = $t8+0x64
        WRITE64(t8 + 0x6C, 0);                       // sd $zero,8($s1)
        WRITE64(t8 + 0x74, 0x3001D);                 // sd $s7,0($s3): lui 3|ori 0x1D, $s3 = $t8+0x74
        WRITE64(t8 + 0x7C, 71);                      // sd $s5,8($s3): $s5 = 0x47
        const uint64_t v0 = READ64(t8 + 0x04) | 7ull; // ld $v0,0($a0); or $v1 (net 7: ((0x80>>3)-2)>>1)
        WRITE64(t8 + 0x04, v0);                      // sd $v0,0($a0): net (1<<60)|7
        g.st32(t8, 0x50000000);                      // sw $a2,0($t8): lui 0x5000
        g.st32(kHeapCursor, t8 + 148);               // sw $t4,0($t1): $t4 = $t8+0x94, $t1 = kHeapCursor
        g.st32(t8 + 0x44, g.arg(2));                 // sw $t9,0($t0): the stored arg2 into the entry
        g.st32(t8 + 0x48, 0);                        // sw $zero,4($t0)
        g.st32(kHeapCursorPrev, t8 + 4);            // sw $a0,8($t1): $t1 = kHeapCursor, $a0 = $t8+4
        g.st32(kHeapHead, t8 + 132);                 // sw $a3,-0x105C($gp): $a3 = $t8+0x84
        WRITE64(t8 + 0x84, 0x2400000000008000ull);  // sd $t2,0($a3): 0x2400 << 32 | 0x8000
        WRITE64(t8 + 0x8C, 83);                      // sd $t3,8($a3): $t3 = 0x53
        g.st32(kNmDirectQWords, 9);                  // sw $a1,-0x1054($gp): $a1 = ((0x94-4)>>4) = 9
        g.st32(kScissored, 0);                       // sw $zero,-0x104C($gp)
        SET_GPR_U64(ctx, 2, v0);                     // leave the or'ed $v0 (Void: not compared)
        const uint32_t sp = GPR_U32(ctx, 29);        // frame sp unchanged since the prologue
        for (int i = 0; i < 8; ++i)                  // ld $s0..$s7,0x10($sp)..0x48($sp)
            SET_GPR_U64(ctx, 16 + i, READ64(sp + 0x10 + 8u * static_cast<uint32_t>(i)));
        SET_GPR_U64(ctx, 30, READ64(sp + 0x50));     // ld $fp,0x50($sp)
        SET_GPR_S32(ctx, 29, GPR_S32(ctx, 29) + 0x60); // jr delay: addiu $sp,$sp,0x60
        g.ret();                                     // 0x172db8: jr $ra
    }
}

// unsigned _fontStringSizeu(Font *, unsigned short *, int): summed glyph advance width of
// `int` u16 chars at `str`, returned >>4. Per char: newline (0xA) and unmatched/2047 glyphs
// contribute nothing but still consume the char; chars < 0x100 use font+0x14+2c (negative
// entries fall back to font+0x6E), chars >= 0x100 walk the font+8 index table for a matching
// u16 glyph id, then either take the entry's negative lh<<1 width or scan the 6-byte-per-glyph
// subtable at font+0xC (terminator = the glyph id itself; $a3 from lbu $gp-0x3544 <<24 >>24
// selects the lh+4 extended path). The matched index becomes the new terminator ($t5) for the
// next char. Mirrors _fontStringSizeu__FP4FontPUsi_0x173140 instruction by instruction; the
// resume pcs 0x173170/0x1731a8/0x1731b0/0x1731c8/0x173218/0x173268/0x173288 skip the entry
// charge like the switch. Plain-branch delay slots run on both paths; beql/bnel delays only
// when taken.
void _fontStringSizeu(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    switch (ctx->pc)
    {
    case 0x173170u:
        goto label_173170;
    case 0x1731a8u:
        goto label_1731a8;
    case 0x1731b0u:
        goto label_1731b0;
    case 0x1731c8u:
        goto label_1731c8;
    case 0x173218u:
        goto label_173218;
    case 0x173268u:
        goto label_173268;
    case 0x173288u:
        goto label_173288;
    default:
        break;
    }
    g.charge(101);
    SET_GPR_U64(ctx, 9, GPR_U64(ctx, 4));                           // daddu $t1,$a0,$zero: font base
    SET_GPR_S32(ctx, 13, (int32_t)ADD32(0u, 0xFFFFFFFFu));          // addiu $t5,$zero,-1: terminator sentinel
    SET_GPR_U64(ctx, 10, GPR_U64(ctx, 0));                          // daddu $t2,$zero,$zero: width accumulator
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 0));                           // beqz delay: daddu $v0,$zero,$zero (always)
    if (GPR_U64(ctx, 6) == GPR_U64(ctx, 0))                         // beqz $a2: empty string -> 0
    {
        g.ret();
        return;
    }
    SET_GPR_ZE32(ctx, 2, g.ld16(GPR_U32(ctx, 5)));                  // lhu $v0,0($a1)
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 0))                         // beqz $v0: empty char -> 0
    {
        SET_GPR_S32(ctx, 2, (int32_t)SRA32(GPR_U32(ctx, 10), 4));   // delay: sra $v0,$t2,4 (always)
        g.ret();
        return;
    }
    SET_GPR_S32(ctx, 2, (int32_t)SRA32(GPR_U32(ctx, 10), 4));       // delay: sra $v0,$t2,4 (always)
    SET_GPR_ZE32(ctx, 2, g.ld8(0x4844AC));                          // lbu $v0,-0x3544($gp): subtable selector byte
    SET_GPR_S32(ctx, 14, (int32_t)SLL32(GPR_U32(ctx, 2), 24));      // sll $t6,$v0,24
    SET_GPR_ZE32(ctx, 4, g.ld16(GPR_U32(ctx, 5)));                  // lhu $a0,0($a1): first char

label_173170:                                                       // per-char loop head
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(0u, 10));                    // addiu $v0,$zero,0xA
    SET_GPR_S32(ctx, 8, (int32_t)ADD32(0u, 2047));                  // beq delay: addiu $t0,$zero,0x7FF (always)
    if (GPR_U64(ctx, 4) == GPR_U64(ctx, 2))                         // beq $a0,$v0 taken: newline -> t0=2047 path
        goto label_1731f8;
    SET_GPR_U64(ctx, 2, (GPR_U64(ctx, 4) < 256ULL) ? 1 : 0);        // sltiu $v0,$a0,0x100
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 0))                         // beql $v0,$zero taken: char >= 0x100
    {
        SET_GPR_S32(ctx, 2, g.lds16(GPR_U32(ctx, 9)));              // delay: lh $v0,0($t1): font+0 entry
        goto label_1731b0;
    }
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 4), 1));        // sll $v0,$a0,1
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 9))); // addu $v0,$v0,$t1
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 20));       // addiu $v0,$v0,0x14: font+0x14+2c
    SET_GPR_S32(ctx, 3, g.lds16(GPR_U32(ctx, 2)));                  // lh $v1,0($v0)
    if (GPR_S64(ctx, 3) >= 0)                                       // bgezl $v1 taken: known glyph
    {
        SET_GPR_ZE32(ctx, 8, g.ld16(GPR_U32(ctx, 2)));              // delay: lhu $t0,0($v0): glyph id
        goto label_1731f8;
    }
    SET_GPR_ZE32(ctx, 8, g.ld16(GPR_U32(ctx, 9) + 110));            // b delay: lhu $t0,0x6E($t1): fallback id
    goto label_1731f8;

label_1731a8:                                                       // next char of the index-table walk
    SET_GPR_U64(ctx, 8, GPR_U64(ctx, 7) & 0xFFFFULL);               // b delay: andi $t0,$a3,0xFFFF
    goto label_1731f8;

label_1731b0:                                                       // char >= 0x100: walk font+8 index table
    SET_GPR_U64(ctx, 7, GPR_U64(ctx, 0));                           // blez delay: daddu $a3,$zero,$zero (always)
    if (GPR_S64(ctx, 2) <= 0)                                       // blez $v0 taken: no table -> t0=0
        goto label_1731f4;
    SET_GPR_S32(ctx, 3, g.ld32(GPR_U32(ctx, 9) + 8));               // lw $v1,8($t1): index table
    SET_GPR_U64(ctx, 8, GPR_U64(ctx, 2));                           // daddu $t0,$v0,$zero: entry count (full copy)
    SET_GPR_ZE32(ctx, 2, g.ld16(GPR_U32(ctx, 3)));                  // lhu $v0,0($v1)

label_1731c8:
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), 16));       // beq delay: addiu $v1,$v1,0x10 (always)
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 4))                         // beq $v0,$a0 taken: id found -> andi path
    {
        if (g.backedge(0x1731a8, 29))
            return;
        goto label_1731a8;
    }
    SET_GPR_S32(ctx, 7, (int32_t)ADD32(GPR_U32(ctx, 7), 1));        // addiu $a3,$a3,1
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 7) < (int64_t)GPR_S64(ctx, 8)) ? 1 : 0); // slt $v0,$a3,$t0
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 0))                         // bnel $v0,$zero taken: more entries
    {
        SET_GPR_ZE32(ctx, 2, g.ld16(GPR_U32(ctx, 3)));              // delay: lhu $v0,0($v1)
        if (g.backedge(0x1731c8, 6))
            return;
        goto label_1731c8;
    }

label_1731f4:
    SET_GPR_U64(ctx, 8, GPR_U64(ctx, 0));                           // daddu $t0,$zero,$zero: no match

label_1731f8:                                                       // width dispatch on glyph id $t0
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(0u, 2047));                  // addiu $v0,$zero,0x7FF
    if (GPR_U64(ctx, 8) == GPR_U64(ctx, 2))                         // beql $t0,$v0 taken: 2047 -> no width
    {
        SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 6), 0xFFFFFFFFu)); // delay: addiu $a2,$a2,-1
        goto label_1732b4;
    }
    if (GPR_S64(ctx, 8) > 0)                                        // bgtzl $t0 taken: real glyph -> subtable walk
    {
        SET_GPR_S32(ctx, 12, g.ld32(GPR_U32(ctx, 9) + 8));          // delay: lw $t4,8($t1): index table
        goto label_173228;
    }
    SET_GPR_S32(ctx, 3, g.ld32(GPR_U32(ctx, 9) + 8));               // b delay: lw $v1,8($t1)
    goto label_1732a0;

label_173228:                                                       // find the glyph's subtable entry
    SET_GPR_S32(ctx, 11, (int32_t)SLL32(GPR_U32(ctx, 8), 4));       // sll $t3,$t0,4: id * 16
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 11), GPR_U32(ctx, 12))); // addu $v0,$t3,$t4
    SET_GPR_S32(ctx, 3, g.lds16(GPR_U32(ctx, 2) + 14));             // lh $v1,0xE($v0): entry width hint
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 3), 1));        // bltz delay: sll $v0,$v1,1 (always)
    if (GPR_S64(ctx, 3) < 0)                                        // bltz $v1 taken: negative -> direct width
        goto label_17329c;
    SET_GPR_S32(ctx, 4, g.ld32(GPR_U32(ctx, 9) + 12));              // lw $a0,0xC($t1): subtable base
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 3))); // addu $v0,$v0,$v1
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 2), 1));        // sll $v0,$v0,1
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 4))); // addu $v0,$v0,$a0
    SET_GPR_ZE32(ctx, 3, g.ld16(GPR_U32(ctx, 2) + 2));              // lhu $v1,0x2($v0): stored glyph id
    if (GPR_U64(ctx, 3) != GPR_U64(ctx, 8))                         // bne $v1,$t0 taken: mismatch -> resync
    {
        SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 11), GPR_U32(ctx, 12))); // delay: addu $v1,$t3,$t4
        goto label_1732a0;
    }
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 2));                           // daddu $a0,$v0,$zero: entry pointer
    SET_GPR_S32(ctx, 7, SRA32(GPR_U32(ctx, 14), 24));               // sra $a3,$t6,24: extended-entry flag
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 2), 2));        // addiu $v1,$v0,2

label_173268:                                                       // scan 6-byte glyph records at $a0
    SET_GPR_ZE32(ctx, 2, g.ld16(GPR_U32(ctx, 4)));                  // lhu $v0,0($a0)
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 13))                        // bne $v0,$t5 taken: not terminator
    {
        SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), 6));    // delay: addiu $v1,$v1,6
        goto label_173288;
    }
    if (GPR_U64(ctx, 7) != GPR_U64(ctx, 0))                         // bnez $a3 taken: extended record
    {
        SET_GPR_S32(ctx, 2, g.lds16(GPR_U32(ctx, 4) + 4));          // delay: lh $v0,4($a0)
        if (g.backedge(0x173218, 26))
            return;
        goto label_173218;
    }
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 2), 3));        // sll $v0,$v0,3
    SET_GPR_S32(ctx, 10, (int32_t)ADD32(GPR_U32(ctx, 10), GPR_U32(ctx, 2))); // b delay: addu $t2,$t2,$v0
    goto label_17329c;

label_173218:
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 2), 4));        // sll $v0,$v0,4
    SET_GPR_S32(ctx, 10, (int32_t)ADD32(GPR_U32(ctx, 10), GPR_U32(ctx, 2))); // b delay: addu $t2,$t2,$v0
    goto label_17329c;

label_173288:
    SET_GPR_ZE32(ctx, 2, g.ld16(GPR_U32(ctx, 3)));                  // lhu $v0,0($v1)
    if (GPR_U64(ctx, 2) == GPR_U64(ctx, 8))                         // beq $v0,$t0 taken: id match -> next record
    {
        SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 4), 6));    // delay: addiu $a0,$a0,6
        if (g.backedge(0x173268, 6))
            return;
        goto label_173268;
    }

label_17329c:
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 11), GPR_U32(ctx, 12))); // addu $v1,$t3,$t4

label_1732a0:                                                       // accumulate this char's width
    SET_GPR_S32(ctx, 2, g.lds16(GPR_U32(ctx, 3) + 12));             // lh $v0,0xC($v1): entry width
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 2), 4));        // sll $v0,$v0,4
    SET_GPR_S32(ctx, 10, (int32_t)ADD32(GPR_U32(ctx, 10), GPR_U32(ctx, 2))); // addu $t2,$t2,$v0
    SET_GPR_U64(ctx, 13, GPR_U64(ctx, 8));                          // daddu $t5,$t0,$zero: terminator = glyph id
    SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 6), 0xFFFFFFFFu)); // addiu $a2,$a2,-1

label_1732b4:
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 5), 2));        // beqz delay: addiu $a1,$a1,2 (always)
    if (GPR_U64(ctx, 6) == GPR_U64(ctx, 0))                         // beqz $a2 taken: string done
        goto label_1732c8;
    SET_GPR_ZE32(ctx, 2, g.ld16(GPR_U32(ctx, 5)));                  // lhu $v0,0($a1)
    if (GPR_U64(ctx, 2) != GPR_U64(ctx, 0))                         // bnel $v0,$zero taken: next char
    {
        SET_GPR_ZE32(ctx, 4, g.ld16(GPR_U32(ctx, 5)));              // delay: lhu $a0,0($a1)
        if (g.backedge(0x173170, 9))
            return;
        goto label_173170;
    }

label_1732c8:
    SET_GPR_S32(ctx, 2, SRA32(GPR_U32(ctx, 10), 4));                // sra $v0,$t2,4: total width / 16

label_1732cc:
    g.ret();                                                        // jr $ra
}

} // namespace

HALOGEN_GAME_FUNC(0x24fb08, ascii2Sjis, Int);
HALOGEN_GAME_FUNC(0x1744a0, fontStringSizeu, Int);
HALOGEN_GAME_FUNC(0x174390, fontStringSize, Int);
HALOGEN_GAME_FUNC(0x172dc0, fontColor, Int);
HALOGEN_GAME_FUNC(0x172e88, fontScissor, Void);
HALOGEN_GAME_FUNC(0x172bc8, fontStart, Void);
HALOGEN_GAME_FUNC(0x1732d8, drawTexture, Void);
HALOGEN_GAME_FUNC(0x173140, _fontStringSizeu, Int);
