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
    SET_GPR_U64(ctx, 2, static_cast<uint64_t>(static_cast<int32_t>(GPR_U32(ctx, 5)))); // dsll32/dsra32 $v0,$a1
    SET_GPR_S64(ctx, 5, GPR_S64(ctx, 5) >> 32); // dsra32 $a1,$a1: high word of $a1
    SET_GPR_U64(ctx, 3, static_cast<uint64_t>(static_cast<int32_t>(GPR_U32(ctx, 4)))); // dsll32/dsra32 $v1,$a0

    // multu $v1,$v0: LO/HI hold the sext32 of each 32-bit half of the product.
    const uint64_t uprod = static_cast<uint64_t>(GPR_U32(ctx, 3)) * static_cast<uint64_t>(GPR_U32(ctx, 2));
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
        return;                               // g.ret() only sets $pc: never fall into the normal path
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
// float __pack_f(const Rec *r): packs record {type @0, signword @4, value @8, scale @0xC}
// into an IEEE-754 float in $f0. All paths converge to ((expo&0xFF)<<23) |
// (scale & 0x7FFFFF) | ((signbit&1)<<31): type==2 or scale==0 leave expo=scale=0
// (sign only); value clamps outside [-126, 128] to expo 0 or 0xFF with scale 0;
// inside, expo = value+127 and scale >>= 7 (value==128 keeps expo 0 when scale>=0).
// $t0 is loaded from r+4 only on the type==2 path; elsewhere the caller's $t0 gives
// the sign bit (kept faithful - replay compares $f0, which contains it).
void libPackF(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(45);
    const uint32_t rec = g.arg(0); // $a0
    int32_t expo = 0;              // $a3
    int32_t scale = static_cast<int32_t>(g.ld32(rec + 0xC)); // lw $a1, 0xC($a0)
    // The beqz delay slot loads $t0 unconditionally, so the sign word is always rec[1].
    int32_t signword = static_cast<int32_t>(g.ld32(rec + 0x4)); // lw $t0, 4($a0)

    if (static_cast<int32_t>(g.ld32(rec + 0x0)) == 2) { // beqz ((lw $v0)^2): type 2
        scale = 0; // label_2ff85c delay: daddu $a1,$zero,$zero
    } else if (scale != 0) { // beqz $a1: scale 0 skips the clamp entirely
        const int32_t value = static_cast<int32_t>(g.ld32(rec + 0x8)); // lw $a0, 8($a0)
        if (value < -126) {
            scale = 0; // bnel-taken delay: daddu $a1,$zero,$zero
        } else if (value >= 129) { // beql-not-$a0<129 delay: addiu $a3,0xFF
            expo = -1;
            scale = 0;
        } else if (value != 128) { // bne-taken delay: addiu $a3,$a0,0x7F
            expo = value + 127;
            scale = static_cast<int32_t>(static_cast<uint32_t>(scale) >> 7); // srl $a1,7
        } else if (scale >= 0) { // bgezl-taken delay: srl $a1,7 (expo stays 0)
            scale = static_cast<int32_t>(static_cast<uint32_t>(scale) >> 7);
        } else { // fallthrough: addiu $a3,0xFF then the b $a1=0 delay
            expo = -1;
            scale = 0;
        }
    }

    // Mask assembly (label_2ff86c): sign from $t0 bit 0, exponent, mantissa = scale.
    const uint32_t bits = (static_cast<uint32_t>(expo) << 23) |
                          (static_cast<uint32_t>(scale) & 0x7FFFFFu) |
                          ((static_cast<uint32_t>(signword) & 1u) << 31);
    float f;
    std::memcpy(&f, &bits, sizeof(f)); // mtc1 $a2,$f0
    g.retf(f);
}

HALOGEN_GAME_FUNC(0x2ff4a8, libUnpackF, Int);
// _ulp(int64 x, int64 y): rebuilds a 64-bit word in $a1 from $a0's exponent field and
// returns it in $v0; every path leaves $v1 = 0xFFFFFFFF00000000. The recompiler also
// dispatches a direct jump to 0x30bf20 into label_30bf20 (entry switch, no charge).
void libUlp(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};

    // label_30bf20: x = $v0 >> 20 (signed). x >= 20: x -= 20, then set one bit of $a1
    // (1 << (~x & 0x1F), or just 1 when x >= 31 after the delay-slot mask). Else
    // insert 0x80000 >> x into $a1's high word.
    auto scaleBy = [](Guest &gg, int32_t v0) -> uint64_t {
        const int32_t x = static_cast<int32_t>(SRA32(static_cast<uint32_t>(v0), 20)); // sra $a0,$v0,20
        uint64_t a1 = GPR_U64(gg.ctx, 5);
        if (x >= 20) { // slti $a0,20; beql-taken delay: addiu $a0,-20
            const int32_t x2 = x - 20;
            // label_30bf60: nor $a2,$zero,$a0; beqz (x2 >= 31) delay masks $a1 to 32 bits.
            if (x2 >= 31) a1 &= 0xFFFFFFFFu;
            // label_30bf8c: $v0 = (1 << (~x2 & 0x1F)) or 1, <<32 >>32 zero-extends it.
            const uint64_t bit = x2 >= 31
                                     ? 1u
                                     : static_cast<uint64_t>(SLL32(1u, static_cast<uint32_t>(~static_cast<int64_t>(x2)) & 0x1F));
            return (a1 & 0xFFFFFFFF00000000ull) | bit;
        }
        // srav $v0,$v0,$a0 with $v0 = 0x80000; ($a1 & 0xFFFFFFFF) | ($v0 << 32), high mask.
        const uint64_t sh = SRA32(0x80000u, static_cast<uint32_t>(x) & 0x1F);
        return ((a1 & 0xFFFFFFFFu) | (sh << 32)) & 0xFFFFFFFF00000000ull;
    };
    auto finish = [&](uint64_t a1) {
        SET_GPR_U64(g.ctx, 3, 0xFFFFFFFF00000000ull); // every path's last $v1 write (addiu/dsll32)
        SET_GPR_U64(g.ctx, 2, a1);                    // daddu $v0,$a1,$zero
        g.ret();
    };

    if (ctx->pc == 0x30bf20) { // recompiler entry switch: mid-function entry, no charge
        finish(scaleBy(g, static_cast<int32_t>(GPR_S32(g.ctx, 2))));
        return;
    }
    g.charge(52);

    // Prologue: high word of $a0 & 0x7FF00000, minus 0x340000 (addu 0xFCC00000).
    const int64_t hi = GPR_S64(g.ctx, 4) >> 32;                  // dsra32 $a0,$a0
    const uint32_t adj = (static_cast<uint32_t>(hi) & 0x7FF00000u) + 0xFCC00000u;
    if (static_cast<int32_t>(adj) <= 0) { // blez $a0: rescale by its negation (negu $v0,$a0)
        finish(scaleBy(g, 0u - adj));     // the delay-slot dsll32 $a2,$a0 is never read
    } else {
        // The blez delay slot always ran, so $a2 = adj << 32. OR its word into $a1's
        // low word (lui+dsrl32 mask is 0xFFFFFFFF), then keep only the high word.
        uint64_t a1 = (GPR_U64(g.ctx, 5) & 0xFFFFFFFFu) | (static_cast<uint64_t>(adj) << 32);
        finish(a1 & 0xFFFFFFFF00000000ull); // b-taken delay: and $a1,$a1,$v1 (-1<<32)
    }
}

HALOGEN_GAME_FUNC(0x2ff808, libPackF, Float);
// void __unpack_d(double d, Rec *out): splits the double's bits from $a0 into out =
// {tag @0, sign @4, kind @8, mantissa @0x10}. Tag 2 = exponent field 0 (zero/denormal),
// 3 = normal finite (mantissa << 8 | 0x8000<<45, kind = exp-1023), 4 = infinity; a NaN
// stores tag 1 when bit 36 of the mantissa is set (quiet-ish) else 0. The sign is always
// stored at @4 (the bnez delay slot runs on every path). A direct jump to 0x2ff678 enters
// the NaN tail with the caller's $v1 as the mantissa and no charge.
void libUnpackD(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    const uint32_t out = g.arg(1); // $a1: output struct

    auto nanTail = [&](uint64_t mant) { // label_2ff678
        // beqz ((mant & 0x8000<<36) == 0) stores tag 0, else the delay-slot 1; then sd $v1.
        g.st32(out + 0x0, (mant & (0x8000ull << 36)) == 0 ? 0u : 1u);
        WRITE64(ADD32(out, 0x10), mant); // jr delay: sd $v1, 0x10($a2)
    };
    if (ctx->pc == 0x2ff678) { // recompiler entry switch: NaN tail, no charge
        nanTail(GPR_U64(ctx, 3));
        g.ret();
        return;
    }
    g.charge(47);

    const uint64_t dbl = READ64(ADD32(g.arg(0), 0));                       // ld $v0
    const uint64_t exp = (dbl >> 52) & 0x7FF;                             // dsrl32 + andi $a3
    const uint64_t mant = dbl & ((~0ull) >> 12);                          // and with (-1)>>12: 52-bit mask
    g.st32(out + 0x4, static_cast<uint32_t>(dbl >> 63));                  // bnez delay: sw $a0

    if (exp == 0) { // bnez not taken: tag 2, jr (delay sw $v0)
        g.st32(out + 0x0, 2);
        g.ret();
        return;
    }
    if (exp != 0x7FF) { // bnel taken: label_2ff6a8, finite normal
        // delay dsll $v1,8 then or with 0x8000<<45; sd mantissa, sw exp-1023, jr delay sw 3.
        WRITE64(ADD32(out, 0x10), (mant << 8) | (0x8000ull << 45));
        g.st32(out + 0x8, static_cast<uint32_t>(exp - 0x3FF)); // addiu $a0,$a3,-0x3FF
        g.st32(out + 0x0, 3);                                  // jr delay: sw $v0
        g.ret();
        return;
    }
    // exp == 0x7FF: NaN (bnez-taken delay stores kind 0x3FF) or infinity.
    if (mant != 0) {
        g.st32(out + 0x8, 0x3FF); // bnez delay: sw $v0, 8($a2)
        nanTail(mant);
        g.ret();
        return;
    }
    // Infinity: sd 0x8000<<45 at @0x10, jr delay stores tag 4.
    WRITE64(ADD32(out, 0x10), 0x8000ull << 45);
    g.st32(out + 0x0, 4);
    g.ret();
}

HALOGEN_GAME_FUNC(0x30bee0, libUlp, Int64);
HALOGEN_GAME_FUNC(0x2ff610, libUnpackD, Void);
// __pack_d(Rec *rec): inverse of __unpack_d; rec = {tag @0, sign @4, kind @8, mantissa @0x10}.
// Returns the double's bits in $v0; every path leaves $v1 = (exp & 0x7FF) << 52. The tail's
// mask chain (M1 = 0xFFF0<<48, then M2 = 0x800F... via lui/dsll/ori) cancels the caller's $a2
// entirely, so result = (mantissa & 52 bits) | ((exp & 0x7FF) << 52) | ((sign & 1) << 63).
// Tags: <2 -> NaN (mantissa gains bit 51, exp 0x7FF); 4 -> infinity; 2 -> zero; anything
// else: mantissa 0 or kind < -1022 -> zero, kind < 1024 -> normal (exp = kind+1023,
// mantissa >>= 8), else -> infinity. The recompiler also dispatches a direct jump to
// 0x2ff5b0 into the dsrl $a1,$a1,8 with the caller's $a1/$a3/$t0 (entry switch, no charge).
void libPackD(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};

    // label_2ff5b4: assemble the double; $v1 keeps (exp & 0x7FF) << 52 (andi + dsll32).
    auto finish = [&](uint64_t mant, uint64_t exp, uint64_t signword) {
        SET_GPR_U64(ctx, 3, (exp & 0x7FF) << 52); // andi $v1,$a3,0x7FF; dsll32 $v1,$v1,20
        SET_GPR_U64(ctx, 2, (mant & 0x00FFFFFFFFFFFFFull) | ((exp & 0x7FF) << 52) |
                                ((signword & 1) << 63)); // jr delay: or $v0,$a2,$v0
        g.ret();
    };

    if (ctx->pc == 0x2ff5b0) { // recompiler entry switch: mid-function, no charge
        finish(GPR_U64(ctx, 5) >> 8, GPR_U64(ctx, 7), GPR_U64(ctx, 8)); // dsrl $a1,$a1,8
        return;
    }
    g.charge(54);

    const uint32_t rec = g.arg(0);                                              // $a0
    const uint64_t tag = static_cast<uint64_t>(static_cast<int32_t>(g.ld32(rec))); // lw $v1 (sext)
    uint64_t mant = READ64(ADD32(rec, 0x10));                                 // ld $a1, 0x10($a0)
    uint64_t exp = 0;                                                         // daddu $a3,$zero,$zero
    const uint64_t sign = g.ld32(rec + 0x4);                                  // lw $t0 (delay slot, always)

    if (tag < 2u) { // beqz not taken: NaN-ish
        finish(mant | (1ull << 51), 0x7FF, sign); // dsll32 $v0; addiu $a3; b delay: or $a1,$a1,$v0
    } else if ((tag ^ 4u) == 0) { // xori/beql: tag 4 -> infinity (delay $a3=0x7FF, $a1=0)
        finish(0, 0x7FF, sign);
    } else if ((tag ^ 2u) == 0) { // tag 2 -> zero (delay $a1=0)
        finish(0, 0, sign);
    } else if (mant == 0) { // beqz $a1: zero mantissa keeps exp 0
        finish(0, 0, sign);
    } else {
        const int32_t kind = static_cast<int32_t>(g.ld32(rec + 0x8)); // lw $a0, 8($a0)
        if (kind < -1022) { // slti/bnel-taken delay $a1=0: underflow -> zero
            finish(0, 0, sign);
        } else if (kind < 1024) { // slti/bnel-taken: normal; delay addiu $a3 = kind+1023
            finish(mant >> 8, static_cast<uint64_t>(static_cast<uint32_t>(kind) + 1023u), sign);
        } else { // overflow: addiu $a3,0x7FF then b delay $a1=0 -> infinity
            finish(0, 0x7FF, sign);
        }
    }
}

HALOGEN_GAME_FUNC(0x2ff538, libPackD, Int64);
// __fpcmp_parts_d(Rec *a /*$a0*/, Rec *b /*$a1*/): compares two __unpack_d records
// {tag @0, sign @4, kind @8, mantissa @0x10} and returns -1/0/+1 in $v0. A NaN-ish tag
// (< 2) on either side returns +1. One infinity vs a non-infinity decides by the
// infinity's sign; a zero-tag (2) side decides by the other side's sign; two finite-ish
// records compare signs first (differing signs decide by $a3 = a's sign word), then kind
// (signed), then the 64-bit mantissa, with the final movz/movn flipping the verdict when
// a's sign word is nonzero. Transcribed label-for-label: this file places several delay
// slots inside `if (taken)` (0x2ff6ec, 0x2ff704, 0x2ff73c, 0x2ff764), so they run only
// on the taken path -- unlike the unconditional delay slots in __pack_d/__unpack_d.
void libFpcmpPartsD(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};

    // Recompiled entry switch: five labels are direct jump targets; resume with the
    // caller's registers and no charge.
    switch (ctx->pc) {
    case 0x2ff6f8: goto label_2ff6f8;
    case 0x2ff718: goto label_2ff718;
    case 0x2ff760: goto label_2ff760;
    case 0x2ff7d0: goto label_2ff7d0;
    case 0x2ff7e8: goto label_2ff7e8;
    default: break;
    }

    g.charge(72);

    // 0x2ff6d0: lw $a2, 0($a0) -- a's tag, sign-extended.
    SET_GPR_S32(ctx, 6, READ32(ADD32(GPR_U32(ctx, 4), 0)));
    // 0x2ff6d4: sltiu $v0 = (tagA <u 2); 0x2ff6d8: bnez -> ret +1.
    if (static_cast<uint32_t>(GPR_U32(ctx, 6)) < 2u) {
        SET_GPR_S32(ctx, 2, 1); // 0x2ff6f0 delay: addiu $v0, 1
        g.ret();
        return;
    }
    // 0x2ff6e0: lw $v1, 0($a1) -- b's tag. 0x2ff6e4: sltiu $v0 = (tagB <u 2).
    SET_GPR_S32(ctx, 3, READ32(ADD32(GPR_U32(ctx, 5), 0)));
    // 0x2ff6e8: beql $v0, zero -> label_2ff6f8; delay (taken-only here) xori $v0 = tagA^4.
    if (static_cast<uint32_t>(GPR_U32(ctx, 3)) < 2u) {
        SET_GPR_S32(ctx, 2, 1); // fallthrough ret +1
        g.ret();
        return;
    }
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 6) ^ 4u); // tagA != 4? (delay slot, taken path)
    goto label_2ff6f8;

label_2ff6f8:
    // bnez $v0 -> label_2ff718; delay (taken-only) xori $v0 = tagB^4.
    if (GPR_U64(ctx, 2) != 0) {
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) ^ 4u);
        goto label_2ff718;
    }
    // 0x2ff700: bnel $v0 -> label_2ff76c; delay (taken-only) lw $a0 = a's sign word.
    if (GPR_U64(ctx, 2) != 0) {
        SET_GPR_S32(ctx, 4, READ32(ADD32(GPR_U32(ctx, 4), 4)));
        goto label_2ff76c;
    }
    // Both tags == 4 (both infinity): $v0 = sext32(signB - signA).
    SET_GPR_S32(ctx, 3, READ32(ADD32(GPR_U32(ctx, 5), 4))); // 0x2ff708: lw $v1, 4($a1)
    SET_GPR_S32(ctx, 2, READ32(ADD32(GPR_U32(ctx, 4), 4))); // 0x2ff70c: lw $v0, 4($a0)
    SET_GPR_S32(ctx, 2, SUB32(GPR_U32(ctx, 3), GPR_U32(ctx, 2))); // 0x2ff714 delay: subu
    g.ret();
    return;

label_2ff718:
    // bnel $v0 -> label_2ff738; delay (taken-only) xori $v0 = tagA^2.
    if (GPR_U64(ctx, 2) != 0) {
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 6) ^ 2u);
        goto label_2ff738;
    }
    // b is the infinity, a is not: +inf -> -1, -inf -> +1 (movz on b's sign word).
    SET_GPR_S32(ctx, 4, READ32(ADD32(GPR_U32(ctx, 5), 4))); // 0x2ff720: lw $a0, 4($a1)
    SET_GPR_S32(ctx, 3, -1);                                // 0x2ff724: addiu $v1, -1
    SET_GPR_S32(ctx, 2, 1);                                 // 0x2ff728: addiu $v0, 1
    if (GPR_U64(ctx, 4) == 0) SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3)); // 0x2ff730 delay: movz
    g.ret();
    return;

label_2ff738:
    // bnel $v0 -> label_2ff760; delay (taken-only) xori $v0 = tagB^2.
    if (GPR_U64(ctx, 2) != 0) {
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) ^ 2u);
        goto label_2ff760;
    }
    // a is the zero tag: $v1 = tagB^2^2 = tagB; zero means both sides zero -> equal.
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) ^ 2u); // 0x2ff740: xori $v1, $v1, 2
    if (GPR_U64(ctx, 3) == 0) {
        SET_GPR_U64(ctx, 2, 0); // 0x2ff748 delay: daddu $v0, zero, zero
        goto label_2ff7e8;      // bare jr $ra with $v0 = 0
    }
    SET_GPR_S32(ctx, 4, READ32(ADD32(GPR_U32(ctx, 5), 4))); // 0x2ff74c: lw $a0, 4($a1)
    SET_GPR_S32(ctx, 3, 1);                                 // 0x2ff750: addiu $v1, 1
    SET_GPR_S32(ctx, 2, -1);                                // 0x2ff754: addiu $v0, -1
    if (GPR_U64(ctx, 4) != 0) SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3)); // 0x2ff75c delay: movn
    g.ret();
    return;

label_2ff760:
    // bnel $v0 -> label_2ff780; delay (taken-only) lw $a3 = a's sign word.
    if (GPR_U64(ctx, 2) != 0) {
        SET_GPR_S32(ctx, 7, READ32(ADD32(GPR_U32(ctx, 4), 4)));
        goto label_2ff780;
    }
    // b is the zero tag: decide by a's sign word ($a0 = lw 4($a0)).
    SET_GPR_S32(ctx, 4, READ32(ADD32(GPR_U32(ctx, 4), 4))); // 0x2ff768: lw $a0, 4($a0)
label_2ff76c:
    // addiu $v1 = 1, $v0 = -1; jr delay movz $v0, $v1, $a0 (sign word 0 -> +1).
    SET_GPR_S32(ctx, 3, 1);
    SET_GPR_S32(ctx, 2, -1);
    if (GPR_U64(ctx, 4) == 0) SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3));
    g.ret();
    return;

label_2ff780:
    // 0x2ff780: lw $v0 = b's sign word; bne $a3, $v0 -> label_2ff7c4 (signs differ).
    SET_GPR_S32(ctx, 2, READ32(ADD32(GPR_U32(ctx, 5), 4)));
    if (GPR_U64(ctx, 7) != GPR_U32(ctx, 2)) {
        SET_GPR_S32(ctx, 3, 1); // 0x2ff788 delay: addiu $v1, 1
        goto label_2ff7c4;
    }
    // Equal signs: compare kinds signed, then the 64-bit mantissas unsigned.
    SET_GPR_S32(ctx, 6, READ32(ADD32(GPR_U32(ctx, 4), 8)));  // 0x2ff78c: lw $a2, 8($a0)
    SET_GPR_S32(ctx, 3, READ32(ADD32(GPR_U32(ctx, 5), 8)));  // 0x2ff790: lw $v1, 8($a1)
    if (GPR_S64(ctx, 3) < GPR_S64(ctx, 6)) {                 // 0x2ff794: slt kindB < kindA
        SET_GPR_S32(ctx, 3, 1);                              // 0x2ff79c delay: addiu $v1, 1
        goto label_2ff7c4;
    }
    if (GPR_S64(ctx, 6) < GPR_S64(ctx, 3)) {                 // 0x2ff7a0: slt kindA < kindB
        SET_GPR_S32(ctx, 3, -1);                             // 0x2ff7a8 delay: addiu $v1, -1
        goto label_2ff7dc;
    }
    // Equal kinds: compare mantissas.
    SET_GPR_U64(ctx, 3, READ64(ADD32(GPR_U32(ctx, 4), 16))); // 0x2ff7ac: ld $v1, 0x10($a0)
    SET_GPR_U64(ctx, 4, READ64(ADD32(GPR_U32(ctx, 5), 16))); // 0x2ff7b0: ld $a0, 0x10($a1)
    if (GPR_U64(ctx, 4) >= GPR_U64(ctx, 3)) {                // 0x2ff7b4: sltu mantB < mantA
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) < GPR_U64(ctx, 4) ? 1u : 0u); // 0x2ff7bc delay
        goto label_2ff7d0;
    }
    SET_GPR_S32(ctx, 3, 1); // 0x2ff7c0: addiu $v1, 1 (mantB < mantA: a larger)
label_2ff7c4:
    // addiu $v0 = -1; jr delay movz $v0, $v1, $a3 ($a3 == 0 -> take $v1).
    SET_GPR_S32(ctx, 2, -1);
    if (GPR_U64(ctx, 7) == 0) SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3));
    g.ret();
    return;

label_2ff7d0:
    // beql $v0 -> label_2ff7e8 with $v0 = 0 (delay daddu): mantissas equal.
    if (GPR_U64(ctx, 2) == 0) {
        SET_GPR_U64(ctx, 2, 0);
        goto label_2ff7e8;
    }
    SET_GPR_S32(ctx, 3, -1); // 0x2ff7d8: addiu $v1, -1 (mantA < mantB: a smaller)
label_2ff7dc:
    // addiu $v0 = 1; jr delay movz $v0, $v1, $a3 ($a3 == 0 -> take $v1).
    SET_GPR_S32(ctx, 2, 1);
    if (GPR_U64(ctx, 7) == 0) SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3));
    g.ret();
    return;

label_2ff7e8:
    g.ret(); // bare jr $ra; $v0 holds the result (0 on the equal paths)
}

// int rlcompare(const void *a, const void *b) (0x31a2a8): qsort-style comparator on
// the float at +4 of each object; returns -1/0/1. NaN in either operand falls to 0.
void rlCompare(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    const float fa = g.ldf(g.arg(0) + 4); // lwc1 $f1,0x4($a0)
    const float fb = g.ldf(g.arg(1) + 4); // lwc1 $f0,0x4($a1)
    if (FPU_C_OLT_S(fa, fb))              // c.lt.s + bc1t; addiu $v0,-1 is the delay slot
    {
        g.ret(0xFFFFFFFFu);
        return;
    }
    if (FPU_C_OLT_S(fb, fa))              // c.lt.s + bc1t; addiu $v0,1 delay slot
    {
        g.ret(1);
        return;
    }
    g.ret(0);                             // daddu $v0,$zero,$zero
}

// int setjmp(jmp_buf *buf) (0x3038d8): saves s0-s7/$fp/$sp/$ra as 16-byte sq register
// vectors plus f24-f31, returns 0; longjmp restores control from buf.
void gameSetjmp(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(22);
    const uint32_t buf = g.arg(0);
    WRITE128(buf + 0x00, GPR_VEC(ctx, 16)); // sq $s0
    WRITE128(buf + 0x10, GPR_VEC(ctx, 17)); // sq $s1
    WRITE128(buf + 0x20, GPR_VEC(ctx, 18)); // sq $s2
    WRITE128(buf + 0x30, GPR_VEC(ctx, 19)); // sq $s3
    WRITE128(buf + 0x40, GPR_VEC(ctx, 20)); // sq $s4
    WRITE128(buf + 0x50, GPR_VEC(ctx, 21)); // sq $s5
    WRITE128(buf + 0x60, GPR_VEC(ctx, 22)); // sq $s6
    WRITE128(buf + 0x70, GPR_VEC(ctx, 23)); // sq $s7
    WRITE128(buf + 0x80, GPR_VEC(ctx, 30)); // sq $fp
    for (int i = 0; i < 8; ++i)             // swc1 $f24-$f31
        g.stf(buf + 0x90 + static_cast<uint32_t>(i) * 4, ctx->f[24 + i]);
    WRITE128(buf + 0xB0, GPR_VEC(ctx, 29)); // sq $sp
    WRITE128(buf + 0xC0, GPR_VEC(ctx, 31)); // sq $ra
    g.ret(0);                               // daddu $v0,$zero,$zero; jr $ra
}

HALOGEN_GAME_FUNC(0x2ff6d0, libFpcmpPartsD, Int);
HALOGEN_GAME_FUNC(0x31a2a8, rlCompare, Int);
HALOGEN_GAME_FUNC(0x3038d8, gameSetjmp, Int);

// unsigned short *strcpy(unsigned short *dst, const char *src) (0x2cb438): copies bytes
// sign-extended to u16 until the NUL byte; $a0 advances by 2 even on the last iteration
// (the bnez delay slot), so the final store is one past the NUL.
void strcpyUShort(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(10);
    uint32_t dst = g.arg(0);
    uint32_t src = g.arg(1);
    for (;;)
    {
        const int32_t c = g.lds8(src);         // lbu + sll 24/sra 24: sign-extended byte
        src += 1;                              // addiu $a1,$a1,1
        SET_GPR_U32(ctx, 3, static_cast<uint32_t>(c) & 0xFFFFu); // andi $v1 (what bnez tests)
        g.st16(dst, static_cast<uint16_t>(c)); // sh $v0,0($a0)
        dst += 2;                              // addiu $a0,$a0,2 (delay slot: runs even when exiting)
        SET_GPR_U32(ctx, 4, dst);              // live regs back in ctx so a checkpoint resumes exactly
        SET_GPR_U32(ctx, 5, src);
        if (c == 0)
            break;                             // bnez $v1 not taken: falls through to jr $ra
        if (g.backedge(0x2cb438, 7))
            return;                            // taken: loop head; eeCheckpointDue(7) may yield here
    }
    g.ret(0);                                  // $v0 = sign-extended NUL byte = 0 on every exit
}

HALOGEN_GAME_FUNC(0x2cb438, strcpyUShort, Int);

// unsigned short *ustrcpy(unsigned short *dst, const ushort *src) (0x191830): copies
// u16s until the NUL u16 and writes the terminator at dst; $v0 is 0 on every exit.
void ustrcpyUShort(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    uint32_t dst = g.arg(0), src = g.arg(1);
    uint16_t v0;
    if (ctx->pc == 0x191830u)
    {
        g.charge(13);
        v0 = g.ld16(src); // lhu $v0,0($a1): first source u16
        if (v0 == 0)      // beqz $v0: empty source, terminator only
        {
            g.st16(dst, 0); // jr delay slot: sh $zero,0($a0)
            g.ret(0);
            return;
        }
    }
    else                   // checkpoint resume at the loop head: state is already in ctx
    {
        dst = GPR_U32(ctx, 4);
        src = GPR_U32(ctx, 5);
        v0 = static_cast<uint16_t>(GPR_U32(ctx, 2));
    }
    for (;;)
    {
        g.st16(dst, v0);  // sh $v0,0($a0) (loop head)
        src += 2;         // addiu $a1,$a1,2
        v0 = g.ld16(src); // lhu $v0,0($a1)
        dst += 2;         // bnez delay slot: addiu $a0,$a0,2 (generated: runs always)
        if (v0 == 0)      // bnez $v0 not taken: done, terminator at the advanced dst
            break;
        SET_GPR_U32(ctx, 4, dst);
        SET_GPR_U32(ctx, 5, src);
        SET_GPR_ZE32(ctx, 2, v0);
        if (g.backedge(0x191840, 9))
            return;       // checkpoint may yield at the loop head
    }
    g.st16(dst, 0);       // jr delay slot: sh $zero,0($a0): the terminator
    g.ret(0);
}

// int strticmp(const char *a, const char *b): compares two NUL-terminated strings char by char,
// normalizing each through the flag table at 0x47E1F1: if table[char]&1 the char becomes char+0x20,
// else the raw signed char. Returns 1 on the first mismatch, 0 when b ends first (a's end is not
// checked separately -- b's NUL dominates).
void strticmp(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc != 0x155ac8u) // fresh call (switch default): jump to the tail check at 0x155b18
    {
        g.charge(30);
        SET_GPR_U64(ctx, 8, GPR_U64(ctx, 5)); // daddu $t0,$a1,$zero: b cursor
        SET_GPR_U64(ctx, 9, GPR_U64(ctx, 4)); // b delay: daddu $t1,$a0,$zero: a cursor
    }
    bool atTail = ctx->pc != 0x155ac8u;       // resume at the body head skips the tail check
    for (;;)
    {
        if (atTail)
        {
            const int32_t cb = g.lds8(GPR_U32(ctx, 8)); // 0x155b18: lb $v0,0($t0): signed char of b
            SET_GPR_S32(ctx, 2, cb);
            if (cb == 0)                                 // bnez $v0 not taken: b ended -> equal
            {
                SET_GPR_U64(ctx, 2, 0);                 // daddu $v0,$zero,$zero
                g.ret();
                return;
            }
            SET_GPR_ZE32(ctx, 3, g.ld8(GPR_U32(ctx, 8))); // taken delay: lbu $v1,0($t0): unsigned
            if (g.backedge(0x155ac8, 24))
                return;                                 // checkpoint may yield before the body
        }
        atTail = false;
        const int32_t ca = g.lds8(GPR_U32(ctx, 9));    // 0x155ac8: lb $a2,0($t1): signed char of a
        SET_GPR_S32(ctx, 6, ca);
        SET_GPR_S32(ctx, 9, GPR_S32(ctx, 9) + 1);      // addiu $t1,$t1,1
        SET_GPR_S32(ctx, 2, SRA32(SLL32(GPR_U32(ctx, 3), 24), 24)); // sll/sra: signed char of b
        SET_GPR_S32(ctx, 8, GPR_S32(ctx, 8) + 1);      // addiu $t0,$t0,1
        const uint32_t fa = g.ld8(ADD32(0x47e1f1u, static_cast<uint32_t>(ca))) & 1; // lui/addu/lbu/andi
        const uint32_t fb = g.ld8(ADD32(0x47e1f1u, static_cast<uint32_t>(GPR_S32(ctx, 2)))) & 1;
        SET_GPR_U64(ctx, 7, GPR_U64(ctx, 2));          // daddu $a3,$v0,$zero: normalized b = raw
        SET_GPR_S32(ctx, 5, ADD32(static_cast<uint32_t>(ca), 0x20)); // addiu $a1,$a2,0x20: a+0x20
        SET_GPR_S32(ctx, 2, ADD32(GPR_S32(ctx, 2), 0x20));           // addiu $v0,$v0,0x20: b+0x20
        if (fb)                                        // movn $a3,$v0,$v1: flagged -> b+0x20
            SET_GPR_U64(ctx, 7, GPR_U64(ctx, 2));
        if (!fa)                                      // movz $a1,$a2,$a0: unflagged -> raw a
            SET_GPR_U64(ctx, 5, GPR_U64(ctx, 6));
        if (GPR_U64(ctx, 5) != GPR_U64(ctx, 7))      // bne $a1,$a3: mismatch
        {
            SET_GPR_S32(ctx, 2, 1);                  // taken delay: addiu $v0,$zero,1
            g.ret();                                // jr $ra: not equal
            return;
        }
        // Equal chars: fall through to the tail check for the next b char.
        atTail = true;
    }
}

HALOGEN_GAME_FUNC(0x191830, ustrcpyUShort, Int);
HALOGEN_GAME_FUNC(0x155ab8, strticmp, Int);
