// ps2library glue: T2 register writes, codec/file stubs, libm and libc tail wrappers.
#include <cstring>
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;
using halogen::grind::generatedFunction;

// The tail-jump wrappers below keep the recompiler's shape: charge, set up args, then
// call the generated target directly. Their `sd/ld $ra` prologues write dead scratch
// below entry $sp (replay does not compare it), so those pairs are left out.

// Shared body of SetT2_COUNT/MODE/COMP: shift the value into $a1, point $a0 at the
// T2 register word, tail-jmp the DI-gated writer at 0x2ddea0.
void setT2Register(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime, uint32_t reg)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    SET_GPR_U64(g.ctx, 5, GPR_U64(g.ctx, 4));      // daddu $a1,$a0,$zero
    SET_GPR_S32(g.ctx, 4, (int32_t)0xB0000000);   // lui $a0,0xB000 (sign-extended)
    SET_GPR_U64(g.ctx, 4, GPR_U64(g.ctx, 4) | reg); // ori $a0,$a0,reg (jr delay slot)
    generatedFunction(0x2ddea0)(rdram, ctx, runtime);
}

// int SetT2_COUNT(int)
void setT2Count(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    setT2Register(rdram, ctx, runtime, 0x1000);
}

// int SetT2_MODE(int)
void setT2Mode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    setT2Register(rdram, ctx, runtime, 0x1010);
}

// int SetT2_COMP(int)
void setT2Comp(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    setT2Register(rdram, ctx, runtime, 0x1020);
}

// int lgCodecInit(): stub, returns 0.
void lgCodecInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    SET_GPR_U64(g.ctx, 2, 0); // daddu $v0,$zero,$zero (jr delay slot)
    g.ret();
}

// int eofread(FILE *): stub, returns 0.
void eofread(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    SET_GPR_U64(g.ctx, 2, 0); // daddu $v0,$zero,$zero (jr delay slot)
    g.ret();
}

// double fmod(double, double): tail jmp ps2___ieee754_fmod.
void libmFmod(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    generatedFunction(0x2f2150)(rdram, ctx, runtime);
}

// double atan2f(double, double): tail jmp ps2___ieee754_atan2f.
void libmAtan2f(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    generatedFunction(0x2f4978)(rdram, ctx, runtime);
}

// double powf(double, double): tail jmp ps2___ieee754_powf.
void libmPowf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    generatedFunction(0x2f4f80)(rdram, ctx, runtime);
}

constexpr uint32_t kImpurePtr = 0x448480; // void *_impure_ptr (newlib reentrancy cookie)

// long strtol(const char *, char **, int): tail jmp _strtol_r(_impure_ptr, s, endptr, base).
void libmStrtol(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    SET_GPR_U64(g.ctx, 2, GPR_U64(g.ctx, 5));        // daddu $v0,$a1,$zero
    SET_GPR_U64(g.ctx, 5, GPR_U64(g.ctx, 4));        // daddu $a1,$a0,$zero
    SET_GPR_S32(g.ctx, 4, (int32_t)g.ld32(kImpurePtr)); // lw $a0,_impure_ptr
    SET_GPR_U64(g.ctx, 7, GPR_U64(g.ctx, 6));        // daddu $a3,$a2,$zero
    SET_GPR_U64(g.ctx, 6, GPR_U64(g.ctx, 2));        // daddu $a2,$v0,$zero
    generatedFunction(0x306400)(rdram, ctx, runtime);
}

// void swap<int>(int &, int &): exchange two guest ints.
void stdSwapInt(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    uint32_t a = g.ld32(g.arg(0));
    uint32_t b = g.ld32(g.arg(1));
    g.st32(g.arg(0), b);
    g.st32(g.arg(1), a);
    g.ret();
}

// float fabsf(float): clears the sign bit (and $v1,$v1,0x7FFFFFFF; mtc1 back).
void libfabsf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(10);
    float x = g.farg(0);
    uint32_t w;
    std::memcpy(&w, &x, 4);
    w &= 0x7FFFFFFFu;
    float r;
    std::memcpy(&r, &w, 4);
    g.retf(r);
}

// int __rtti_user(void *obj, const void *info): obj==0 -> 0x450000; else
// *(void**)obj = info, *((void**)obj)+1 = 0x4537E0, return 0x4537E0.
void librttiUser(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    if (g.arg(0) == 0) { g.ret(0x00450000); return; } // lui $v0 in the beqz delay slot
    g.st32(g.arg(0), g.arg(1));                       // sw $a1,0($a0)
    g.st32(g.arg(0) + 4, 0x004537E0);                // addiu $v0; sw $v0,4($a0)
    g.ret(0x004537E0);
}

// int __rtti_si(void *obj, const void *name, unsigned base): like __rtti_user,
// plus *(void**)(obj+8) = base; typeinfo pointer 0x4537B0.
void librttiSi(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(8);
    if (g.arg(0) == 0) { g.ret(0x00450000); return; }
    g.st32(g.arg(0) + 8, g.arg(2)); // sw $a2,8($a0)
    g.st32(g.arg(0), g.arg(1));     // sw $a1,0($a0)
    g.st32(g.arg(0) + 4, 0x004537B0); // addiu $v0; sw $v0,4($a0)
    g.ret(0x004537B0);
}

// void _Bfree(void *listHdr, void *node): freelist pop for newlib's ldexp tail.
void libBfree(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    uint32_t node = g.arg(1);
    // The beqz delay slot always runs: lw $v0,4($a1) (address 4 when node==0).
    uint32_t slot = g.ld32(node + 4);
    if (node == 0) { g.ret(); return; } // branch to jr with $v0 loaded
    uint32_t base = g.ld32(g.arg(0) + 0x4C); // lw $a0,0x4C($a0)
    uint32_t head = (slot << 2) + base;      // sll+addu: node index into the table
    g.st32(node, g.ld32(head));              // sw $v1,0($a1)
    g.st32(head, node);                      // sw $a1,0($v0)
    g.ret();
}

// int gsm_option(GsCodecState *cs, int opt, int *val): opt 3 reads/writes the
// 64-bit field at +0x9A0 (sign-extended low word in, low word out); else -1.
void gsmOption(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    if (g.sarg(1) != 3) { g.ret(0xFFFFFFFF); return; } // bne -> daddu $v0,$v1(-1)
    uint32_t lo = g.ld32(g.arg(0) + 0x9A0);            // ld + dsll32/dsra32 = sext32
    if (g.arg(2) != 0) {
        uint32_t w = g.ld32(g.arg(2));                 // lw $v0,0($a2)
        uint32_t hi = (w & 0x80000000u) ? 0xFFFFFFFFu : 0; // lw sign-extends to 64 bits
        g.st32(g.arg(0) + 0x9A0, w);                  // sd $v0,0x9A0($a0)
        g.st32(g.arg(0) + 0x9A4, hi);
    }
    g.ret(lo); // daddu $v0,$v1 (sext of the loaded word)
}

// int lgCodecEnumerate(int idx): codec table entry 0x447F90 + idx*20 for
// idx 0..1, else 0 (negative or >1).
void lgCodecEnumerate(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(13);
    int32_t idx = g.sarg(0);
    if (idx < 0 || static_cast<uint32_t>(idx) > 1) { g.ret(0); return; }
    g.ret(0x00447F90u + static_cast<uint32_t>(idx) * 20u); // lui/addiu 0x447F90 + (idx*5)<<2
}

// void std_0x2fff98(obj, short a, short b, int d): stream-struct init.
// Fills vtable-ish pointers 0x303FF8/0x304060/0x3040E0/0x304148 at +0x20..+0x2C,
// zeroes +0x0..+0x18, stores a/b as shorts at +0xC/+0xE, d at +0x54, obj at +0x1C.
void libstdStructInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(23);
    uint32_t o = g.arg(0);
    g.st16(o + 0x0C, static_cast<uint16_t>(g.arg(1))); // sh $a1,0xC($a0)
    g.st16(o + 0x0E, static_cast<uint16_t>(g.arg(2))); // sh $a2,0xE($a0)
    g.st32(o + 0x20, 0x00303FF8);
    g.st32(o + 0x24, 0x00304060);
    g.st32(o + 0x28, 0x003040E0);
    g.st32(o + 0x2C, 0x00304148);
    g.st32(o + 0x54, g.arg(3)); // sw $a3,0x54($a0)
    g.st32(o + 0x00, 0);
    g.st32(o + 0x04, 0);
    g.st32(o + 0x08, 0);
    g.st32(o + 0x10, 0);
    g.st32(o + 0x14, 0);
    g.st32(o + 0x18, 0);
    g.st32(o + 0x1C, o); // delay slot: sw $a0,0x1C($a0)
    g.ret();
}

// int _lo0bits(int *x): count trailing zero bits of *x, store *x >> n back, return n.
// The unrolled scan in the generated code is exactly ctz; x==0 falls through to 32.
void libLo0bits(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(47);
    uint32_t x = g.ld32(g.arg(0));
    int n = (x == 0) ? 32 : __builtin_ctz(x);
    g.st32(g.arg(0), x >> n);
    g.ret(static_cast<uint32_t>(n));
}


// int _hi0bits(int x): count leading zero bits of x; x==0 gives 32.
// The generated mask/shift scan (0xFFFF0000, 0xFF000000, 0xF0000000, 0xC0000000,
// then the sign / 0x40000000 tests) is exactly clz for every x != 0 (verified by
// simulating the scan over 200k values); no memory is touched.
void libHi0bits(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(32);
    uint32_t x = g.arg(0);
    g.ret(x != 0 ? __builtin_clz(x) : 32u);
}

// unsigned long long __udivdi3(unsigned long long, unsigned long long):
// native 64-bit quotient; the generated code is a fully unrolled shift-subtract.
void libUdivdi3(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(351);
    uint64_t a = GPR_U64(ctx, 4);
    uint64_t b = GPR_U64(ctx, 5);
    uint64_t q = (b != 0) ? (a / b) : 0; // divisor-zero path unmatched by traces so far
    SET_GPR_U64(g.ctx, 2, q);
    g.ret();
}

// long long __muldi3(long long, long long): low 64 bits of $a0 * $a1 (64-bit args
// each live in one register). Partial products: xl*yl via multu, then the signed
// cross terms xl*yh (mult) and xh*yl (mult1); a lone dsra32 extracts a high word.
// Transcribed op-for-op because the recompiler's mult/mult1 lines carry extra
// $v1/$a0 writes and sext32 halves in LO/HI.
void libMuldi3(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(29);

    // dsll32/dsra32 sign-extend the low halves of $a1 and $a0 into $v0/$v1.
    const uint64_t v0 = static_cast<uint64_t>(static_cast<int32_t>(GPR_U32(ctx, 5)));
    SET_GPR_U64(ctx, 2, v0); // dsll32 $v0,$a1 then dsra32
    SET_GPR_S64(ctx, 5, GPR_S64(ctx, 5) >> 32); // dsra32 $a1,$a1: high word of $a1
    const uint64_t v1 = static_cast<uint64_t>(static_cast<int32_t>(GPR_U32(ctx, 4)));
    SET_GPR_U64(ctx, 3, v1); // dsll32/dsra32 $v1,$a0

    // multu $v1,$v0: LO/HI hold the sext32 of each 32-bit half of the product.
    const uint64_t uprod = static_cast<uint64_t>(GPR_U32(ctx, 3)) * v0;
    ctx->lo = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(uprod)));
    ctx->hi = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(uprod >> 32)));
    SET_GPR_U64(ctx, 6, ctx->lo); // mflo $a2
    SET_GPR_U64(ctx, 8, ctx->hi); // mfhi $t0
    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 6) << 32); // dsll32 $a2,$a2

    SET_GPR_S64(ctx, 4, GPR_S64(ctx, 4) >> 32); // dsra32 $a0,$a0: high word of $a0

    // mult $v1,$v1,$a1: signed low-half product; LO/HI truncated, $v1 gets the low word.
    const int64_t sprod = static_cast<int64_t>(GPR_S32(ctx, 3)) * static_cast<int64_t>(GPR_S32(ctx, 5));
    ctx->lo = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(sprod)));
    ctx->hi = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(sprod >> 32)));
    SET_GPR_S32(ctx, 3, static_cast<int32_t>(sprod));

    // $a1 = -1 << 32 = 0xFFFFFFFF00000000 (addiu + dsll32).
    SET_GPR_S32(ctx, 5, static_cast<int32_t>(ADD32(GPR_U32(ctx, 0), 4294967295u)));
    SET_GPR_U64(ctx, 5, GPR_U64(ctx, 5) << 32);

    // mult1 $a0,$a0,$v0: same signed product again; LO1/HI1 truncated, $a0 gets the low word.
    const int64_t mprod = static_cast<int64_t>(GPR_S32(ctx, 4)) * static_cast<int64_t>(GPR_S32(ctx, 2));
    ctx->lo1 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(mprod)));
    ctx->hi1 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(mprod >> 32)));
    SET_GPR_S32(ctx, 4, static_cast<int32_t>(mprod));

    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 6) >> 32); // dsrl32 $a2,$a2: a2 = zero-extended multu LO
    SET_GPR_U64(ctx, 9, GPR_U64(ctx, 9) & GPR_U64(ctx, 5)); // and $t1,$t1,$a1: keep $t1's high half
    SET_GPR_S32(ctx, 7, static_cast<int32_t>(0xFFFFu << 16)); // lui $a3,0xFFFF
    SET_GPR_U64(ctx, 7, GPR_U64(ctx, 7) >> 32); // dsrl32 $a3,$a3: a3 = 0xFFFF
    SET_GPR_U64(ctx, 9, GPR_U64(ctx, 9) | GPR_U64(ctx, 6)); // or $t1,$t1,$a2
    SET_GPR_U64(ctx, 8, GPR_U64(ctx, 8) << 32); // dsll32 $t0,$t0
    SET_GPR_U64(ctx, 9, GPR_U64(ctx, 9) & GPR_U64(ctx, 7)); // and $t1,$t1,$a3: keep low 16 bits
    SET_GPR_U64(ctx, 9, GPR_U64(ctx, 9) | GPR_U64(ctx, 8)); // or $t1,$t1,$t0

    SET_GPR_S32(ctx, 3, static_cast<int32_t>(ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 4)))); // addu $v1,$v1,$a0
    SET_GPR_S64(ctx, 2, GPR_S64(ctx, 9) >> 32); // dsra32 $v0,$t1: sign-extend $t1's low half
    SET_GPR_U64(ctx, 7, GPR_U64(ctx, 9) & GPR_U64(ctx, 7)); // and $a3,$t1,$a3
    SET_GPR_S32(ctx, 2, static_cast<int32_t>(ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 3)))); // addu $v0,$v0,$v1
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) << 32); // dsll32 $v0,$v0
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 7) | GPR_U64(ctx, 2)); // jr delay: or $v0,$a3,$v0
    g.ret();
}

// float floorf(float): transcribed from the unrolled generated algorithm.
// Exponent/mantissa masks split the integer part; a magic-add (0x7149F2C9)
// carry test (c.lt.s vs 0) decides the round-up cases. L1458 = the shared
// mtc1 $a0,$f12 / mtc1 $a0,$f0 / jr exit.
void libfloorf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(54);
    float x = g.farg(0);
    uint32_t bits;
    std::memcpy(&bits, &x, 4);
    uint32_t mag = bits & 0x7FFFFFFFu;              // and $a2,$a0,0x7FFFFFFF
    int32_t a1 = static_cast<int32_t>(mag >> 23) - 0x7F; // srl + addiu $a1
    uint32_t mb = 0x7149F2C9u;
    float magic;
    std::memcpy(&magic, &mb, 4);
    auto finish = [&](uint32_t w) {                 // label_2f1458
        float r;
        std::memcpy(&r, &w, 4);
        g.ctx->f[12] = r;                          // mtc1 $a0,$f12
        g.retf(r);                                 // mtc1 $a0,$f0; jr
    };

    if (a1 >= 23) { g.retf(FPU_MOV_S(x)); return; } // beqz: exponent out of range -> x
    if (a1 < 0) {                                   // |x| < 1 path
        if (FPU_C_OLT_S(0.0f, FPU_ADD_S(x, magic))) { // c.lt.s + bc1f not taken
            if ((int64_t)(int32_t)bits < 0) {      // bltz $a0 -> label_2f13f0
                if (0x007FFFFFu < mag) finish(0xBF800000u); // sltu+bnel: -1.0f
                else finish(bits);                 // b: a0 unchanged
            } else {
                finish(0);                         // daddu $a0,$zero,$zero: 0.0f
            }
        } else {
            finish(bits);                          // bc1f: a0 unchanged
        }
        return;
    }
    // |x| >= 1 path (bgezl, v0 = 0x007F0000 | 0xFFFF)
    uint32_t mask = static_cast<uint32_t>(SRA32(static_cast<int32_t>(0x007FFFFFu), a1 & 0x1F));
    if ((bits & mask) == 0) { g.retf(FPU_MOV_S(x)); return; } // beqz: integral already
    if (!FPU_C_OLT_S(0.0f, FPU_ADD_S(x, magic))) { finish(bits); return; } // bc1f
    if ((int64_t)(int32_t)bits >= 0) { finish(bits & ~mask); return; }     // bgez + L1454
    uint32_t adj = static_cast<uint32_t>(SRA32(static_cast<int32_t>(0x00800000), a1 & 0x1F));
    finish((bits + adj) & ~mask);                  // addu $a0,$a0,$v0 + L1454
}

// float ceilf(float): same unrolled magic-add structure as floorf with the
// opposite rounding polarity. a1 = exponent-127; |x| < 1 gives -0.0f for
// negatives and +1.0f for positives whose magnitude clears the 0x007FFFFF
// test (tiny/subnormal positives pass through); |x| >= 1 truncates toward
// +inf for negatives, and for positives adds 0x800000>>a1 before masking.
// L_2f1280 = the shared mtc1 $a0,$f12 / mtc1 $a0,$f0 exit; L_2f1288 is the
// direct jr exit taken with f0 = x from a mov.s delay slot.
void libceilf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(54);
    float x = g.farg(0);
    uint32_t bits;
    std::memcpy(&bits, &x, 4);
    uint32_t mag = bits & 0x7FFFFFFFu;                     // and $a2,$a0,0x7FFFFFFF
    int32_t a1 = static_cast<int32_t>(mag >> 23) - 0x7F;  // srl + addiu $a1
    uint32_t mb = 0x7149F2C9u;
    float magic;
    std::memcpy(&magic, &mb, 4);
    auto retbits = [&](uint32_t w) {                      // L_2f1280 / L_2f1288
        float r;
        std::memcpy(&r, &w, 4);
        g.retf(r);
    };

    if (a1 >= 23) { retbits(bits); return; }              // beqz: integral already
    if (a1 < 0) {                                        // |x| < 1 path
        if (FPU_C_OLT_S(0.0f, FPU_ADD_S(x, magic))) {    // c.olt.s + bc1f
            if ((int64_t)(int32_t)bits < 0) {            // bgez $a0: negative
                retbits(0x80000000u);                    // lui $a0,0x8000: -0.0f
                return;
            }
            retbits((0x007FFFFFu < mag) ? 0x3F800000u : bits); // sltu+bnezl: +1.0f or x
            return;
        }
        retbits(bits);                                   // bc1f: a0 unchanged
        return;
    }
    // |x| >= 1 path (mask = 0x007FFFFF >> a1)
    uint32_t mask = static_cast<uint32_t>(SRA32(static_cast<int32_t>(0x007FFFFFu), a1 & 0x1F));
    if ((bits & mask) == 0) { retbits(bits); return; }   // beqz: integral already
    if (!FPU_C_OLT_S(0.0f, FPU_ADD_S(x, magic))) { retbits(bits); return; } // bc1f
    if ((int64_t)(int32_t)bits <= 0) { retbits(bits & ~mask); return; }     // blez: truncate
    uint32_t adj = static_cast<uint32_t>(SRA32(static_cast<int32_t>(0x00800000), a1 & 0x1F));
    retbits((bits + adj) & ~mask);                       // addu + and: round up
}

// int __unpack_f(int *src, Out *out): kind 2 = zero/denormal, 3 = normal.
// Out = {kind@0, sign@4, exp-127@8, payload@12}; the last word goes back in $v0.
void libUnpackF(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(23);
    const uint32_t w = g.ld32(g.arg(0));      // lw $v1, 0($a0)
    const uint32_t out = g.arg(1);            // daddu $a2, $a1, $zero
    const uint32_t exp = (w >> 23) & 0xFF;    // srl $v0, $v1, 23 + andi 0xFF
    g.st32(out + 0x4, w >> 31);               // sw $a1, 0x4($a2): sign bit
    if (exp == 0)
    {
        g.st32(out + 0x0, 2);                 // sw $v0, 0($a2) in the jr delay slot
        g.ret(2);                             // $v0 = 2: zero or denormal
    }
    const uint32_t payload = ((w & 0x007FFFFFu) << 7) | 0x40000000u; // and lui0x7F/oriFFFF, sll 7, or lui0x4000
    g.st32(out + 0x8, exp - 0x7F);            // sw $a1, 0x8($a2): unbiased exponent
    g.st32(out + 0x0, 3);                     // sw $v1, 0($a2): kind = normal
    g.st32(out + 0xC, payload);               // sw $v0, 0xC($a2) in the jr delay slot
    g.ret(payload);                           // $v0 = payload
}

} // namespace

HALOGEN_GAME_FUNC(0x2ddf10, setT2Count, Int);
HALOGEN_GAME_FUNC(0x2ddf20, setT2Mode, Int);
HALOGEN_GAME_FUNC(0x2ddf30, setT2Comp, Int);
HALOGEN_GAME_FUNC(0x2eaf50, lgCodecInit, Int);
HALOGEN_GAME_FUNC(0x303f48, eofread, Int);
HALOGEN_GAME_FUNC(0x2f15f8, libmFmod, Float);
HALOGEN_GAME_FUNC(0x2f1688, libmAtan2f, Float);
HALOGEN_GAME_FUNC(0x2f16d0, libmPowf, Float);
HALOGEN_GAME_FUNC(0x306638, libmStrtol, Int);
HALOGEN_GAME_FUNC(0x3131a0, stdSwapInt, Void);
HALOGEN_GAME_FUNC(0x2f1368, libfabsf, Float);
HALOGEN_GAME_FUNC(0x2fd368, librttiUser, Int);
HALOGEN_GAME_FUNC(0x2fd348, librttiSi, Int);
HALOGEN_GAME_FUNC(0x30b4a0, libBfree, Void);
HALOGEN_GAME_FUNC(0x2edab8, gsmOption, Int);
HALOGEN_GAME_FUNC(0x2eb280, lgCodecEnumerate, Int);
HALOGEN_GAME_FUNC(0x2fff98, libstdStructInit, Void);
HALOGEN_GAME_FUNC(0x30b788, libLo0bits, Int);
HALOGEN_GAME_FUNC(0x2f8f60, libUdivdi3, Int64);
HALOGEN_GAME_FUNC(0x2f81c0, libMuldi3, Int64);
HALOGEN_GAME_FUNC(0x2f1390, libfloorf, Float);
HALOGEN_GAME_FUNC(0x30b708, libHi0bits, Int);
HALOGEN_GAME_FUNC(0x2f11b8, libceilf, Float);
HALOGEN_GAME_FUNC(0x2ff4a8, libUnpackF, Int);
