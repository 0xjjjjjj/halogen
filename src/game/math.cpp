// Fixed-point trig: angles are 16-bit (0x10000 = full turn), results use EE float rounding.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

// sin(x) coefficients in .sdata: {scale to radians/2, x^3, x^5, x^7}.
constexpr uint32_t kIcosCoefs = 0x47fefc;
constexpr uint32_t kIsinCoefs = 0x47ff0c;

// cos(2x) = 1 - 2 sin^2(x), with sin(x) a 7th-order odd polynomial over a quarter turn.
float cosFromQuarter(Guest &g, int32_t angle, uint32_t coefs)
{
    const int32_t a = static_cast<int16_t>(angle);
    float sign = 1.0f;
    int32_t folded = a;
    // Bit 15 xor bit 14 set means the angle is past a quarter turn either way: fold and negate.
    if (((a ^ (a << 1)) & 0x8000) != 0)
    {
        sign = -1.0f;
        folded = static_cast<int32_t>(static_cast<uint32_t>(a) << 17) >> 17;
    }
    const float k0 = g.ldf(coefs + 0), k3 = g.ldf(coefs + 4), k5 = g.ldf(coefs + 8), k7 = g.ldf(coefs + 12);
    const float x = FPU_MUL_S(FPU_CVT_S_W(folded), k0);
    const float x2 = FPU_MUL_S(x, x);
    float xn = FPU_MUL_S(x, x2);
    float s = FPU_SUB_S(x, FPU_MUL_S(xn, k3));
    xn = FPU_MUL_S(xn, x2);
    s = FPU_ADD_S(s, FPU_MUL_S(xn, k5));
    xn = FPU_MUL_S(xn, x2);
    s = FPU_SUB_S(s, FPU_MUL_S(xn, k7));
    const float twoS2 = FPU_MUL_S(FPU_ADD_S(s, s), s);
    return FPU_MUL_S(sign, FPU_SUB_S(1.0f, twoS2));
}

// float icos(int angle)
void icos(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(36);
    g.retf(cosFromQuarter(g, g.sarg(0), kIcosCoefs));
}

// float isin(int angle): sin(a) = cos(a - quarter turn).
void isin(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(37);
    g.retf(cosFromQuarter(g, g.sarg(0) - 0x4000, kIsinCoefs));
}

// Cubic Hermite through 3D control points: out = h00*A + h01*B + h10*C + h11*D with
// h00=2t^3-3t^2+1, h01=-2t^3+3t^2, h10=t^3-2t^2+t, h11=t^3-t^2 (b/c act as tangents).
float hermiteAxis(Guest &g, uint32_t a, uint32_t b, uint32_t c, uint32_t d, int off,
                  float h00, float h01, float h10, float h11)
{
    float acc = FPU_MUL_S(g.ldf(static_cast<uint32_t>(a) + off), h00); // lwc1; mul.s
    acc = FPU_ADD_S(acc, FPU_MUL_S(g.ldf(static_cast<uint32_t>(b) + off), h01));
    acc = FPU_ADD_S(acc, FPU_MUL_S(g.ldf(static_cast<uint32_t>(c) + off), h10));
    acc = FPU_ADD_S(acc, FPU_MUL_S(g.ldf(static_cast<uint32_t>(d) + off), h11));
    return acc;
}

// void evalHermite3D(float t, Point3 *a, Point3 *b, Point3 *c, Point3 *d, Point3 *out)
void evalHermite3D(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(76);
    const float t = g.farg(0);                                  // $f12
    const float t2 = FPU_MUL_S(t, t);                          // mul.s $f11,$f12,$f12
    const float t3 = FPU_MUL_S(t2, t);                         // mul.s $f6,$f11,$f12
    const float threeT2 = FPU_MUL_S(t2, 3.0f);                 // 0x40400000
    const float h00 = FPU_ADD_S(FPU_SUB_S(FPU_ADD_S(t3, t3), threeT2), 1.0f);
    const float h01 = FPU_ADD_S(FPU_MUL_S(t3, -2.0f), threeT2); // 0xC0000000
    const float h10 = FPU_ADD_S(FPU_SUB_S(t3, FPU_ADD_S(t2, t2)), t);
    const float h11 = FPU_SUB_S(t3, t2);
    const uint32_t a = g.arg(0), b = g.arg(1), c = g.arg(2), d = g.arg(3);
    const uint32_t out = g.arg(4);                             // fifth int arg: $t0
    g.stf(out + 8, hermiteAxis(g, a, b, c, d, 8, h00, h01, h10, h11));  // swc1 z
    g.stf(out + 0, hermiteAxis(g, a, b, c, d, 0, h00, h01, h10, h11)); // swc1 x
    g.stf(out + 4, hermiteAxis(g, a, b, c, d, 4, h00, h01, h10, h11)); // swc1 y
    g.ret();                                                   // jr $ra; delay restores $sp
}

// float evalHermite(float t, float p0, float p1, float m0, float m1): the five
// floats arrive in $f12-$f16; exact op sequence of the generated code (the h00
// term is (2t^3-3t^2)*p0 + p0, NOT p0*((2t^3-3t^2)+1) - those can differ 1 ulp).
void evalHermite(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(24);
    const float t = g.farg(0);
    const float p0 = g.farg(1), p1 = g.farg(2), m0 = g.farg(3), m1 = g.farg(4);
    const float t2 = FPU_MUL_S(t, t);                       // $f3
    const float t3 = FPU_MUL_S(t2, t);                      // $f1
    const float threeT2 = FPU_MUL_S(t2, 3.0f);              // $f5 (0x40400000)
    const float negTwoT3 = FPU_MUL_S(t3, -2.0f);            // $f4 (0xC0000000)
    const float twoT2 = FPU_ADD_S(t2, t2);                  // $f2
    const float twoT3 = FPU_ADD_S(t3, t3);                  // $f0
    float f2 = FPU_SUB_S(t3, twoT2);                        // t^3 - 2t^2
    float f1 = FPU_SUB_S(t3, t2);                          // t^3 - t^2   ($f1 -> m1 term)
    float f0 = FPU_SUB_S(twoT3, threeT2);                  // 2t^3 - 3t^2 ($f0 -> p0 term)
    float f4 = FPU_ADD_S(negTwoT3, threeT2);               // 3t^2 - 2t^3 ($f4 -> p1 term)
    f2 = FPU_ADD_S(f2, t);                                 // t^3 - 2t^2 + t ($f2 -> m0 term)
    f1 = FPU_MUL_S(f1, m1);
    f0 = FPU_MUL_S(f0, p0);
    f4 = FPU_MUL_S(f4, p1);
    f2 = FPU_MUL_S(f2, m0);
    f0 = FPU_ADD_S(f0, p0);                                // + $f13: completes h00*p0
    f0 = FPU_ADD_S(f0, f4);
    f0 = FPU_ADD_S(f0, f2);
    f0 = FPU_ADD_S(f0, f1);                                // jr delay slot
    g.retf(f0);
}

// void quatNormalize(Quat *q): scale xyzw by rsqrt(x^2+y^2+z^2+w^2) (rsqrt.s form).
void quatNormalize(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(25);
    const uint32_t q = g.arg(0);
    const float x = g.ldf(q + 0x0);   // $f5
    const float y = g.ldf(q + 0x4);   // $f3
    const float z = g.ldf(q + 0x8);   // $f1
    const float w = g.ldf(q + 0xC);   // $f4
    float sum = FPU_ADD_S(FPU_MUL_S(w, w), FPU_MUL_S(x, x)); // $f0 = w^2 + x^2
    sum = FPU_ADD_S(sum, FPU_MUL_S(y, y));                   // + y^2
    sum = FPU_ADD_S(sum, FPU_MUL_S(z, z));                   // + z^2
    const float inv = FPU_RSQRT_S(1.0f, sum);                // rsqrt.s $f2, $f2=1.0, $f0
    g.stf(q + 0x8, FPU_MUL_S(z, inv));                       // swc1 $f1 (z')
    g.stf(q + 0xC, FPU_MUL_S(w, inv));                       // swc1 $f4 (w')
    g.stf(q + 0x0, FPU_MUL_S(x, inv));                       // swc1 $f5 (x')
    g.stf(q + 0x4, FPU_MUL_S(y, inv));                       // delay: swc1 $f3 (y')
    g.ret();
}

// short lerpShortRot(short from, short to, float t, float lo, float hi): lerp the
// 16-bit angle delta from->to by t; lo/hi clamp the scaled delta when not -1.0f;
// the product with the delta sign is added to from and wrapped back to short.
void lerpShortRot(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(42);
    const int32_t from = static_cast<int16_t>(g.sarg(0)); // sll/sra 16 sign-extend
    const int32_t to = static_cast<int16_t>(g.sarg(1));
    const float t = g.farg(0), lo = g.farg(1), hi = g.farg(2);
    const int32_t diff = static_cast<int16_t>(from - to); // subu then sll/sra 16
    const int32_t absdiff = diff >= 0 ? diff : -diff;     // bgez/negu
    float scaled = FPU_MUL_S(FPU_CVT_S_W(absdiff), t);    // cvt.s.w; mul.s $f12 in the bc1t delay slot
    if (lo != -1.0f && scaled < lo)
        scaled = lo; // c.eq.s/c.lt.s/mov.s clamp on $f13 (-1.0f disables)
    if (hi != -1.0f && hi < scaled)
        scaled = hi; // same clamp on $f14
    const int32_t w = FPU_CVT_W_S(scaled);                // cvt.w.s + mfc1 $v0
    const int64_t prod = static_cast<int64_t>(w) * (diff > 0 ? -1 : 1); // mult $v0, $a2: $a2 starts -1, movz makes it +1 when diff <= 0
    ctx->lo = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(prod)));
    ctx->hi = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(prod >> 32)));
    int32_t result = static_cast<int32_t>(prod) + from;  // addu $v0, $v1, $a0
    result = static_cast<int16_t>((result << 16) >> 16); // sll/sra 16 wrap to short
    g.ret(static_cast<uint32_t>(result));
}

// float ef1Noise(int idx): 1D value noise. The low nibble of idx is the fraction;
// the signed shorts noiseTable[(hi+1)&0xFF] and noiseTable[hi&0xFF] (hi = idx>>4)
// are lerped by it and scaled by 2^-16.
constexpr uint32_t kNoiseTable = 0x6021C8; // noiseTable: lui 0x60 + addiu 0x21C8

void ef1Noise(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(32);
    const int32_t hi = g.sarg(0) >> 4;                       // sra $a0, $a0, 4
    float f = FPU_CVT_S_W(static_cast<int32_t>(g.arg(0) & 0xF)); // andi; mtc1; cvt.s.w $f3
    f = FPU_MUL_S(f, 0.0625f);                               // mul.s $f3,$f3,$f0 (0x3D800000)
    const uint32_t aOff = ((static_cast<uint32_t>(hi) + 1u) & 0xFFu) << 1; // addiu/andi/sll
    const uint32_t bOff = (static_cast<uint32_t>(hi) & 0xFFu) << 1;        // andi; sll
    const int32_t va = g.lds16(kNoiseTable + aOff);          // lh $a1
    const int32_t vb = g.lds16(kNoiseTable + bOff);          // lh $v1
    const float fa = FPU_CVT_S_W(va);                        // mtc1; cvt.s.w $f2
    const float fb = FPU_CVT_S_W(vb);                        // mtc1; cvt.s.w $f0
    const float w = FPU_SUB_S(1.0f, f);                      // sub.s $f1,$f1,$f3 (0x3F800000)
    const float r = FPU_ADD_S(FPU_MUL_S(fb, w), FPU_MUL_S(fa, f)); // mul/mul/add $f0
    g.retf(FPU_MUL_S(r, 3.0517578125e-05f));                 // jr delay: mul.s $f0,$f0,$f4 (0x38000000 = 2^-15)
}

// float rayHit(Point3 *o, Point3 *dir, Point3 *cen, Point3 *scl): distance along
// `dir` from `o` to the ellipsoid at `cen` scaled by `scl`; -1 when the ray start
// is inside (dot >= 0) or behind (t < 0). The scaled offset is rounded through a
// stack frame, then projected back onto dir; the result is t^2 over that
// projection, clamped by the 0x47FEC4/0x47FEC8 constants for small projections.
void rayHit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(73);
    const uint32_t sp = GPR_U32(ctx, 29) - 0x20; // addiu $sp,$sp,-0x20
    SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp));
    const uint32_t o = g.arg(0);
    const uint32_t dir = g.arg(1);
    const uint32_t cen = g.arg(2);
    const uint32_t scl = g.arg(3);
    const float sx = g.ldf(scl), sy = g.ldf(scl + 4), sz = g.ldf(scl + 8);
    const float dx = g.ldf(dir), dy = g.ldf(dir + 4), dz = g.ldf(dir + 8);
    const float cx = g.ldf(cen), cy = g.ldf(cen + 4), cz = g.ldf(cen + 8);
    const float ox = g.ldf(o), oy = g.ldf(o + 4), oz = g.ldf(o + 8);
    const float dot = FPU_ADD_S(FPU_ADD_S(FPU_MUL_S(dx, sx), FPU_MUL_S(dy, sy)), FPU_MUL_S(dz, sz));
    if (FPU_C_OLE_S(0.0f, dot)) // c.le.s $f5,$f4 + bc1t -> -1.0
    {
        SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp + 0x20)); // jr delay: addiu $sp,$sp,0x20
        g.retf(-1.0f);
        return;
    }
    const float t = FPU_ADD_S(
        FPU_ADD_S(FPU_MUL_S(sx, FPU_SUB_S(ox, cx)), FPU_MUL_S(sy, FPU_SUB_S(oy, cy))),
        FPU_MUL_S(sz, FPU_SUB_S(oz, cz))); // bc1t delay slot: add.s $f4,$f0,$f1
    if (t < 0.0f) // c.lt.s + bc1fl (not taken): -1.0 without the scaled copy
    {
        SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp + 0x20));
        g.retf(-1.0f);
        return;
    }
    // bc1fl delay slot + frame stores: scaled offset copied through sp[0x10..0x1B]
    g.stf(sp + 0x10, FPU_MUL_S(sx, t)); // mul.s $f2,$f8,$f4; swc1 $f2,0($v0)
    g.stf(sp + 0x14, FPU_MUL_S(sy, t)); // swc1 $f1,0x14($sp)
    g.stf(sp + 0x18, FPU_MUL_S(sz, t)); // swc1 $f0,0x18($sp)
    for (int i = 0; i < 3; ++i) // ldl/ldr + lw / sdl/sdr + sw: plain 12-byte copy
        g.st32(sp + 4 * static_cast<uint32_t>(i), g.ld32(sp + 0x10 + 4 * static_cast<uint32_t>(i)));
    float f0 = FPU_ADD_S(
        FPU_ADD_S(FPU_MUL_S(g.ldf(sp), dx), FPU_MUL_S(g.ldf(sp + 4), dy)),
        FPU_MUL_S(g.ldf(sp + 8), dz)); // lwc1/mul/add chain
    f0 = FPU_NEG_S(f0);                // neg.s $f0
    const float f1 = FPU_ABS_S(f0);    // abs.s $f1
    float r;
    if (FPU_C_OLT_S(g.ldf(0x47FEC4u), f1)) // c.lt.s $f3,$f1 + bc1f not taken
    {
        r = FPU_DIV_S(t, f0);           // div.s $f0,$f4,$f0 (DZ flag unobserved)
        r = FPU_MUL_S(t, r);            // b delay slot: mul.s $f0,$f4,$f0
    }
    else
    {
        r = FPU_MUL_S(t, g.ldf(0x47FEC8u)); // lwc1 -0x7B28($gp); mul.s
        r = FPU_MUL_S(t, r);                // mul.s $f0,$f4,$f0
    }
    SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp + 0x20)); // jr delay: addiu $sp,$sp,0x20
    g.retf(r);
}

// unsigned ilog2(unsigned n) (0x159ff8): floor(log2(n)); the loop's unconditional
// delay-slot increment makes the exit-path count one more than a taken-only model.
void gameIlog2(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    uint32_t a0, v0 = 0;
    if (ctx->pc == 0x159ff8u)
    {
        g.charge(13);
        a0 = GPR_U32(ctx, 4) >> 1; // srl $a0,$a0,1
        SET_GPR_U32(ctx, 4, a0);
        if (a0 == 0)               // beqz $a0 (its delay slot sets $v0 = 0): done
        {
            g.ret(0);
            return;
        }
    }
    else                           // checkpoint resume at the loop head: state is already in ctx
    {
        a0 = GPR_U32(ctx, 4);
        v0 = GPR_U32(ctx, 2);
    }
    for (;;)
    {
        a0 >>= 1;                  // srl $a0,$a0,1 (loop head)
        const bool taken = a0 != 0; // bnez $a0
        v0 += 1;                   // bnez delay slot: addiu $v0,$v0,1 (generated: runs always)
        SET_GPR_U32(ctx, 4, a0);
        SET_GPR_U32(ctx, 2, v0);
        if (!taken)
            break;
        if (g.backedge(0x15a008, 9))
            return;                // checkpoint may yield at the loop head
    }
    g.ret(v0);
}

} // namespace

HALOGEN_GAME_FUNC(0x155fc0, evalHermite3D, Void);
HALOGEN_GAME_FUNC(0x15a070, icos, Float);
HALOGEN_GAME_FUNC(0x15a100, isin, Float);
HALOGEN_GAME_FUNC(0x159330, evalHermite, Float);
HALOGEN_GAME_FUNC(0x159f90, quatNormalize, Void);
HALOGEN_GAME_FUNC(0x157308, rayHit, Float);
HALOGEN_GAME_FUNC(0x159ff8, gameIlog2, Int);
// [bisect2] HALOGEN_GAME_FUNC(0x15a610, lerpShortRot, Int);
// [bisect2] HALOGEN_GAME_FUNC(0x15a540, ef1Noise, Float);
