// Matrix34 helpers (mat module): 3x3 rotation rows at +0x00/+0x10/+0x20 stride 12, translation last.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kMatrix34Floats = 12; // 3x3 rotation then translation x,y,z
constexpr uint32_t kRotationFloats = 9;

// void matIdent(Matrix34 *m)
void matIdent(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(15);
    const uint32_t m = g.arg(0);
    for (uint32_t i = 0; i < kMatrix34Floats; ++i)
    {
        if (i == 0 || i == 4 || i == 8)
            g.stf(m + i * 4, 1.0f);
        else
            g.st32(m + i * 4, 0);
    }
    g.ret();
}

// void matScale(Matrix34 *m, float s): scales the rotation part, leaves translation alone.
void matScale(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(28);
    const uint32_t m = g.arg(0);
    const float s = g.farg(0);
    for (uint32_t i = 0; i < kRotationFloats; ++i)
        g.stf(m + i * 4, FPU_MUL_S(g.ldf(m + i * 4), s));
    g.ret();
}

// float distanceToPlane(Point3 *origin, Point3 *normal, Point3 *p): dot(normal, p - origin).
void distanceToPlane(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(18);
    const uint32_t origin = g.arg(0), normal = g.arg(1), p = g.arg(2);
    const float dx = FPU_SUB_S(g.ldf(p + 0), g.ldf(origin + 0));
    const float dy = FPU_SUB_S(g.ldf(p + 4), g.ldf(origin + 4));
    const float dz = FPU_SUB_S(g.ldf(p + 8), g.ldf(origin + 8));
    const float xy = FPU_ADD_S(FPU_MUL_S(g.ldf(normal + 0), dx), FPU_MUL_S(g.ldf(normal + 4), dy));
    g.retf(FPU_ADD_S(xy, FPU_MUL_S(g.ldf(normal + 8), dz)));
}

constexpr uint32_t kYawTrigCoeffs = 0x47fed4; // Taylor coeffs for matMakeTransYaw (gp - 0x7B1C)

// sin-like 7th-order Taylor the game uses for yaw, from its coefficient table.
float yawTaylorSin(Guest &g, float x, uint32_t coeffs)
{
    const float c9 = g.ldf(coeffs + 0);   // lwc1 $f9,-0x7B1C($gp)
    const float c10 = g.ldf(coeffs + 4);  // lwc1 $f10,-0x7B18($gp)
    const float c11 = g.ldf(coeffs + 8);  // lwc1 $f11,-0x7B14($gp)
    const float c12 = g.ldf(coeffs + 12); // lwc1 $f12,-0x7B10($gp)
    const float a = FPU_MUL_S(x, c9);             // mul.s $f2,$f2,$f9
    const float b = FPU_MUL_S(a, a);              // mul.s $f1,$f2,$f2
    const float a3 = FPU_MUL_S(a, b);             // mul.s $f0,$f2,$f1
    const float t3 = FPU_MUL_S(a3, c10);          // mul.s $f3,$f0,$f10
    const float a5 = FPU_MUL_S(a3, b);            // mul.s $f0,$f0,$f1
    const float a7 = FPU_MUL_S(a5, b);            // mul.s $f1,$f0,$f1
    const float t5 = FPU_MUL_S(a5, c11);          // mul.s $f0,$f0,$f11
    const float t7 = FPU_MUL_S(a7, c12);          // mul.s $f1,$f1,$f12
    const float s = FPU_SUB_S(FPU_ADD_S(FPU_SUB_S(a, t3), t5), t7); // add/sub chain
    const float dbl = FPU_ADD_S(s, s);            // add.s $f0,$f2,$f2
    const float sq = FPU_MUL_S(dbl, s);           // mul.s $f0,$f0,$f2
    return FPU_SUB_S(1.0f, sq);                   // sub.s $f0,$f8,$f0 (f8 = 1.0)
}

// void matMakeTransYaw(Matrix34 *m, Point3 *p, short yaw): Y-rotation rows from the
// Taylor sin/cos above with sign flips from the yaw bit-15 patterns, plus translation.
void matMakeTransYaw(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(89);
    const uint32_t m = g.arg(0);
    const uint32_t p = g.arg(1);
    const int32_t yaw = static_cast<int16_t>(g.arg(2));       // sll/sra 16 pair on $a2
    // The point is spilled below entry $sp (unchecked) and read back; keep it local.
    const float px = g.ldf(p), py = g.ldf(p + 4), pz = g.ldf(p + 8);
    const int32_t yawM = static_cast<int16_t>(yaw - 0x4000);  // addiu + sll/sra 16 pair
    // beqz $v1: bit 15 of yaw ^ 2*yaw picks the sign and wraps the first sin argument.
    const bool flipA = ((static_cast<uint32_t>(yaw ^ (yaw << 1)) & 0x8000u) != 0);
    const int32_t t0 = yawM << 17;                            // delay-slot sll $t0,$a1,17 ($a1 = yawM)
    const float x1 = FPU_CVT_S_W(flipA ? (static_cast<int32_t>(static_cast<uint32_t>(yaw) << 17) >> 17) : yaw);
    const float cos1 = yawTaylorSin(g, x1, kYawTrigCoeffs);
    const float f0 = FPU_MUL_S(flipA ? -1.0f : 1.0f, cos1);   // delay-slot mul.s $f4,$f0
    // beqz $v0: bit 15 of yawM ^ 2*yawM picks the second sign and argument.
    const bool flipB = ((static_cast<uint32_t>(yawM ^ (yawM << 1)) & 0x8000u) != 0);
    const float x2 = FPU_CVT_S_W(flipB ? (t0 >> 17) : yawM);  // mtc1 $a1; cvt.s.w
    const float f1 = FPU_MUL_S(flipB ? -1.0f : 1.0f, yawTaylorSin(g, x2, kYawTrigCoeffs)); // beqz fall-thru: -1
    g.stf(m + 0x00, f0);                                      // swc1 $f0,0x0($a0)
    g.stf(m + 0x10, f0);                                      // swc1 $f0,0x10($a0)
    g.stf(m + 0x20, 1.0f);                                    // swc1 $f8,0x20($a0)
    g.st32(m + 0x08, 0);                                      // sw $zero,0x8($a0)
    g.st32(m + 0x14, 0);                                      // sw $zero,0x14($a0)
    g.st32(m + 0x18, 0);                                      // sw $zero,0x18($a0)
    g.st32(m + 0x1C, 0);                                      // sw $zero,0x1C($a0)
    g.stf(m + 0x2C, pz);                                      // swc1 $f5,0x2C($a0)
    g.stf(m + 0x24, px);                                      // swc1 $f6,0x24($a0)
    g.stf(m + 0x28, py);                                      // swc1 $f7,0x28($a0)
    g.stf(m + 0x04, f1);                                      // swc1 $f1,0x4($a0)
    g.stf(m + 0x0C, FPU_NEG_S(f1));                           // neg.s $f0; swc1 $f0,0xC($a0)
    g.ret();
}


constexpr uint32_t kYawTrigCoeffsScaled = 0x47fee4; // Taylor coeffs for the Scale variant (gp - 0x7B0C)

// void matMakeTransYawScale(Matrix34 *m, Point3 *p, short yaw, float scale): like
// matMakeTransYaw but both cosines and m[0x20] carry the scale factor.
void matMakeTransYawScale(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(91);
    const uint32_t m = g.arg(0);
    const uint32_t p = g.arg(1);
    const float scale = g.farg(0);                            // $f12
    const int32_t yaw = static_cast<int16_t>(g.arg(2));       // sll/sra 16 pair on $a2
    // The point is spilled below entry $sp (unchecked) and read back; keep it local.
    const float px = g.ldf(p), py = g.ldf(p + 4), pz = g.ldf(p + 8);
    const int32_t yawM = static_cast<int16_t>(yaw - 0x4000);  // addiu + sll/sra 16 pair
    // beqz $v1: bit 15 of yaw ^ 2*yaw picks the sign and wraps the first sin argument.
    const bool flipA = ((static_cast<uint32_t>(yaw ^ (yaw << 1)) & 0x8000u) != 0);
    const int32_t t0 = yawM << 17;                            // delay-slot sll $t0,$a1,17 ($a1 = yawM)
    const float x1 = FPU_CVT_S_W(flipA ? (static_cast<int32_t>(static_cast<uint32_t>(yaw) << 17) >> 17) : yaw);
    const float f0 = FPU_MUL_S(FPU_MUL_S(flipA ? -1.0f : 1.0f, yawTaylorSin(g, x1, kYawTrigCoeffsScaled)), scale);
    // beqz $v0: bit 15 of yawM ^ 2*yawM picks the second sign and argument.
    const bool flipB = ((static_cast<uint32_t>(yawM ^ (yawM << 1)) & 0x8000u) != 0);
    const float x2 = FPU_CVT_S_W(flipB ? (t0 >> 17) : yawM);  // mtc1 $a1; cvt.s.w
    const float f1 = FPU_MUL_S(FPU_MUL_S(flipB ? -1.0f : 1.0f, yawTaylorSin(g, x2, kYawTrigCoeffsScaled)), scale);
    g.stf(m + 0x00, f0);                                      // swc1 $f0,0x0($a0)
    g.stf(m + 0x10, f0);                                      // swc1 $f0,0x10($a0)
    g.stf(m + 0x20, scale);                                   // swc1 $f12,0x20($a0)
    g.st32(m + 0x08, 0);                                      // sw $zero,0x8($a0)
    g.st32(m + 0x14, 0);                                      // sw $zero,0x14($a0)
    g.st32(m + 0x18, 0);                                      // sw $zero,0x18($a0)
    g.st32(m + 0x1C, 0);                                      // sw $zero,0x1C($a0)
    g.stf(m + 0x2C, pz);                                      // swc1 $f5,0x2C($a0)
    g.stf(m + 0x24, px);                                      // swc1 $f6,0x24($a0)
    g.stf(m + 0x28, py);                                      // swc1 $f7,0x28($a0)
    g.stf(m + 0x04, f1);                                      // swc1 $f1,0x4($a0)
    g.stf(m + 0x0C, FPU_NEG_S(f1));                           // neg.s $f0; swc1 $f0,0xC($a0)
    g.ret();
}

// void matScale(Matrix44 *m, float s): scales the nine floats at +0x0..+0x28
// except +0xC (the 0x159700 matScale is the Matrix34 overload).
void matScaleM44(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(28);
    const uint32_t m = g.arg(0);
    const float s = g.farg(0); // $f12
    for (const uint32_t off : {0u, 4u, 8u, 0x10u, 0x14u, 0x18u, 0x20u, 0x24u, 0x28u})
        g.stf(m + off, FPU_MUL_S(g.ldf(m + off), s)); // lwc1/mul.s/swc1 per element
    g.ret();
}

// void matMakeTrans(Matrix34 *m, Point3 *p): identity rotation, p as translation.
// The generated ldl/ldr + sdl/sdr stack dance is a byte-exact 12-byte copy of p for
// any alignment (simulated); the floats are then reloaded from the stack with lwc1.
void matMakeTrans(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(26);
    const uint32_t m = g.arg(0), p = g.arg(1);
    const float px = g.ldf(p + 0x00), py = g.ldf(p + 0x04), pz = g.ldf(p + 0x08);
    g.stf(m + 0x00, 1.0f); // swc1 $f1 (lui 0x3F80), 0($a0)
    g.st32(m + 0x04, 0);   // sw $zero rows: 0x4/0x8/0xC and 0x14/0x18/0x1C
    g.st32(m + 0x08, 0);
    g.st32(m + 0x0C, 0);
    g.stf(m + 0x10, 1.0f);
    g.st32(m + 0x14, 0);
    g.st32(m + 0x18, 0);
    g.st32(m + 0x1C, 0);
    g.stf(m + 0x20, 1.0f);
    g.stf(m + 0x24, px);   // swc1 $f2/$f3/$f0 <- lwc1 of the stack copy
    g.stf(m + 0x28, py);
    g.stf(m + 0x2C, pz);
    g.ret();
}

// void matTransform(Point3 *out, Matrix34 *m, float *s): out[j] =
// ((m[j]*s0 + m[0xC+j]*s1) + m[0x18+j]*s2) + m[0x24+j], the four 12-byte-strided
// rows of m dotted with s plus the last row. The generated ldl/ldr/sdl/sdr dance
// copying *s to the stack is a byte-exact 3-float copy (as in matMakeTrans).
void matTransformM34(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(46);
    const uint32_t out = g.arg(0), m = g.arg(1), s = g.arg(2);
    const float s0 = g.ldf(s + 0x00), s1 = g.ldf(s + 0x04), s2 = g.ldf(s + 0x08);
    for (const uint32_t j : {0u, 4u, 8u})
    {
        const float a = FPU_MUL_S(g.ldf(m + j), s0);        // mul.s $f1,$f5 / $f0,$f5 / $f1,$f5
        const float b = FPU_MUL_S(g.ldf(m + 0x0C + j), s1); // mul.s $f2,$f6
        const float c = FPU_MUL_S(g.ldf(m + 0x18 + j), s2); // mul.s $f0/$f1,$f4
        const float d = g.ldf(m + 0x24 + j);                // lwc1 of the fourth row
        g.stf(out + j, FPU_ADD_S(FPU_ADD_S(FPU_ADD_S(a, b), c), d));
    }
    g.ret();
}

// void matTransform(Point3 *out, Matrix44 *m, float *s): out[j] =
// ((m[j]*s0 + m[0x10+j]*s1) + m[0x20+j]*s2) + m[0x30+j], 16-byte row stride.
// The generated fourth (w) block is computed into $f0 but never stored; omitted
// as dead. The *s copy dance is the byte-exact 3-float stack copy again.
void matTransformM44(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(55);
    const uint32_t out = g.arg(0), m = g.arg(1), s = g.arg(2);
    const float s0 = g.ldf(s + 0x00), s1 = g.ldf(s + 0x04), s2 = g.ldf(s + 0x08);
    for (const uint32_t j : {0u, 4u, 8u})
    {
        const float a = FPU_MUL_S(g.ldf(m + j), s0);
        const float b = FPU_MUL_S(g.ldf(m + 0x10 + j), s1);
        const float c = FPU_MUL_S(g.ldf(m + 0x20 + j), s2);
        const float d = g.ldf(m + 0x30 + j);
        g.stf(out + j, FPU_ADD_S(FPU_ADD_S(FPU_ADD_S(a, b), c), d));
    }
    g.ret();
}

// void matTrans(Matrix44 *m, float sx, float sy, float sz): for each column
// element j in {0,4,8,0xC}: m[0x30+j] += ((m[j]*sx + m[0x10+j]*sy) + m[0x20+j]*sz).
// All 16 floats are read before the four row-3 stores (in-place update).
void matTrans(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(45);
    const uint32_t m = g.arg(0);
    const float sx = g.farg(0), sy = g.farg(1), sz = g.farg(2); // $f12-$f14
    for (const uint32_t j : {0u, 4u, 8u, 0xCu})
    {
        const float acc = FPU_ADD_S(FPU_ADD_S(FPU_MUL_S(g.ldf(m + j), sx),
                                              FPU_MUL_S(g.ldf(m + 0x10 + j), sy)),
                                    FPU_MUL_S(g.ldf(m + 0x20 + j), sz));
        g.stf(m + 0x30 + j, FPU_ADD_S(g.ldf(m + 0x30 + j), acc)); // add.s $f11/$f7/$f6/$f2, row, acc
    }
    g.ret();
}

// matMakeViewMatrix(Matrix44 *m, float fx, float fy, float fz,
//                   float ax, float ay, float t0, float t1) ($f12-$f18):
// col0 = (fz*fx, 0, 0, 0), col1 = (0, fz*fy, 0, 0),
// m[0]=fz*fx, m[0x14]=fz*fy, m[0x28]=ay-k, m[0x2C]=1, m[0x38]=q/dz where
// dz = t1 - t0, k = ((ay-ax)*t1)/dz and q = ((ay-ax)*t1)*t0. Note the
// generated div.s $f0,$f15,$f1 leaves $f15 UNDIVIDED, so the second mul.s
// reuses the pre-division product: q/dz divides by dz once, not twice.
// Both div.s set the DZ flag when dz is exactly zero.
void matMakeViewMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(32);
    const uint32_t m = g.arg(0);
    const float fx = g.farg(0), fy = g.farg(1), fz = g.farg(2); // $f12-$f14
    const float ax = g.farg(3), ay = g.farg(4);                 // $f15-$f16
    const float t0 = g.farg(5), t1 = g.farg(6);                 // $f17-$f18
    const float dz = FPU_SUB_S(t1, t0);                         // sub.s $f1,$f18,$f17
    const float p = FPU_MUL_S(FPU_SUB_S(ay, ax), t1);           // sub.s; mul.s $f15 = (ay-ax)*t1
    if (dz == 0.0f)
        g.ctx->fcr31 |= 0x100000;                               // div.s DZ flag
    const float k = FPU_DIV_S(p, dz);                           // div.s $f0,$f15,$f1: $f15 stays undivided
    if (dz == 0.0f)
        g.ctx->fcr31 |= 0x100000;                               // div.s DZ flag again
    const float ky = FPU_DIV_S(FPU_MUL_S(p, t0), dz);           // mul.s $f15,$f15,$f17; div.s $f15,$f15,$f1
    for (const uint32_t off : {0x4u, 0x8u, 0xCu, 0x10u, 0x18u, 0x1Cu, 0x20u, 0x24u, 0x30u, 0x34u, 0x3Cu})
        g.st32(m + off, 0);                                     // sw $zero (11 words)
    g.stf(m + 0x00, FPU_MUL_S(fz, fx));                         // swc1 $f14 = f14*f12
    g.stf(m + 0x14, FPU_MUL_S(fz, fy));                         // swc1 $f13 = f14*f13
    g.stf(m + 0x28, FPU_SUB_S(ay, k));                          // sub.s $f16,$f16,$f0; swc1
    g.stf(m + 0x2C, 1.0f);                                      // swc1 $f0 (mtc1 0x3F800000)
    g.stf(m + 0x38, ky);                                        // jr delay: swc1 $f15
    g.ret();
}

// void matTrans(Matrix34 *m, float sx, float sy, float sz): the words at
// 0x24/0x28/0x2C each gain ((m[k]*sx + m[0xC+k]*sy) + m[0x18+k]*sz) for
// k in {0,4,8}. Same shape as matTrans(Matrix44*); sources never alias stores.
void matTransM34(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(34);
    const uint32_t m = g.arg(0);
    const float sx = g.farg(0), sy = g.farg(1), sz = g.farg(2); // $f12-$f14
    for (const uint32_t k : {0u, 4u, 8u})
    {
        const float acc = FPU_ADD_S(FPU_ADD_S(FPU_MUL_S(g.ldf(m + k), sx),
                                              FPU_MUL_S(g.ldf(m + 0xC + k), sy)),
                                    FPU_MUL_S(g.ldf(m + 0x18 + k), sz));
        g.stf(m + 0x24 + k, FPU_ADD_S(g.ldf(m + 0x24 + k), acc)); // add.s then swc1
    }
    g.ret();
}

// Shared body of matMakeCharViewMatrix (0x159410) and matMakeWorldViewMatrix
// (0x1594b0): their generated instruction streams are identical (36 words,
// eeCharge 40 each). The view matrix with the two depth components (ay - k
// and (k*t0)/dz) additionally scaled by 16.0f (0x41800000) and
// 70368744177664.0f (0x56800000).
void charWorldViewMatrix(Guest &g, const uint32_t m,
                         const float fx, const float fy, const float fz,
                         const float ax, const float ay, const float t0, const float t1)
{
    const float dz = FPU_SUB_S(t1, t0);                         // sub.s $f1,$f18,$f17
    const float p = FPU_MUL_S(FPU_SUB_S(ay, ax), t1);           // sub.s; mul.s $f15 = (ay-ax)*t1
    if (dz == 0.0f)
        g.ctx->fcr31 |= 0x100000;                               // div.s DZ flag
    const float k = FPU_DIV_S(p, dz);                           // div.s $f0,$f15,$f1: $f15 stays undivided
    if (dz == 0.0f)
        g.ctx->fcr31 |= 0x100000;                               // div.s DZ flag again
    float ky = FPU_DIV_S(FPU_MUL_S(p, t0), dz);                 // mul.s $f15,$f15,$f17; div.s $f15,$f15,$f1
    float z = FPU_SUB_S(ay, k);                                 // sub.s $f16,$f16,$f0
    z = FPU_MUL_S(FPU_MUL_S(z, 16.0f), 70368744177664.0f);      // mul.s $f16,*$f2,*$f3
    ky = FPU_MUL_S(FPU_MUL_S(ky, 16.0f), 70368744177664.0f);    // mul.s $f15,*$f2,*$f3
    for (const uint32_t off : {0x4u, 0x8u, 0xCu, 0x10u, 0x18u, 0x1Cu, 0x20u, 0x24u, 0x30u, 0x34u, 0x3Cu})
        g.st32(m + off, 0);                                     // sw $zero (11 words)
    g.stf(m + 0x00, FPU_MUL_S(fz, fx));                         // swc1 $f14 = f14*f12
    g.stf(m + 0x14, FPU_MUL_S(fz, fy));                         // swc1 $f13 = f14*f13
    g.stf(m + 0x28, z);                                         // swc1 $f16
    g.stf(m + 0x2C, 1.0f);                                      // swc1 $f0 (mtc1 0x3F800000)
    g.stf(m + 0x38, ky);                                        // jr delay: swc1 $f15
}

// void matMakeCharViewMatrix(Matrix44 *m, float fx, float fy, float fz,
//                            float ax, float ay, float t0, float t1): see above.
void matMakeCharViewMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(40);
    charWorldViewMatrix(g, g.arg(0), g.farg(0), g.farg(1), g.farg(2),
                        g.farg(3), g.farg(4), g.farg(5), g.farg(6));
    g.ret();
}

// void matMakeWorldViewMatrix(Matrix44 *m, float fx, float fy, float fz,
//                             float ax, float ay, float t0, float t1):
// identical generated code to matMakeCharViewMatrix.
void matMakeWorldViewMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(40);
    charWorldViewMatrix(g, g.arg(0), g.farg(0), g.farg(1), g.farg(2),
                        g.farg(3), g.farg(4), g.farg(5), g.farg(6));
    g.ret();
}

// void matTransform(Point3 *out, Matrix33 *m, Point3 *in): out[c] is the dot
// product of column c of m (row stride 0xC) with in. The generated code copies
// in's three floats to a stack spill through an ldl/ldr pair and reads m word
// by word; the spill is dead stack, so this override reads both directly.
void matTransform(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(40);
    const uint32_t out = g.arg(0), m = g.arg(1), p = g.arg(2);
    const float px = g.ldf(p + 0x0), py = g.ldf(p + 0x4), pz = g.ldf(p + 0x8);
    for (const uint32_t c : {0u, 4u, 8u})
    {
        const float acc = FPU_ADD_S(FPU_ADD_S(FPU_MUL_S(g.ldf(m + c), px),
                                              FPU_MUL_S(g.ldf(m + 0xC + c), py)),
                                    FPU_MUL_S(g.ldf(m + 0x18 + c), pz));
        g.stf(out + c, acc); // swc1 per component, x then y then z
    }
    g.ret();
}

// void matTransform34Vec(Point3 *out, Matrix34 *m, Point3 *in): a complete clone
// of matTransform (0x159880) - the generated instruction streams are identical
// apart from the address header. Delegates to the same body (charge 40, ret via $ra).
void matTransform34Vec(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    matTransform(rdram, ctx, runtime);
}

// void matUntransform34Vec(Point3 *out, Matrix34 *m, Point3 *in): out[j] is the
// dot product of ROW j of m (words m[j], m[j+4], m[j+8]) with in - the transposed
// read of matTransform34Vec. Same dead-stack copy pattern; charge 40; x then y then z.
void matUntransform34Vec(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(40);
    const uint32_t out = g.arg(0), m = g.arg(1), p = g.arg(2);
    const float px = g.ldf(p + 0x0), py = g.ldf(p + 0x4), pz = g.ldf(p + 0x8);
    for (const uint32_t k : {0u, 1u, 2u})
    {
        // Row k of the matrix (rows 0xC apart) dotted with p, per component.
        const float acc = FPU_ADD_S(FPU_ADD_S(FPU_MUL_S(g.ldf(m + 0xC * k), px),
                                              FPU_MUL_S(g.ldf(m + 0xC * k + 4), py)),
                                    FPU_MUL_S(g.ldf(m + 0xC * k + 8), pz));
        g.stf(out + 4 * k, acc); // swc1 per component, x then y then z
    }
    g.ret();
}

// void matIdent(Matrix33 *m): identity matrix - 1.0f bits on the diagonal words
// 0x0/0x10/0x20, zero elsewhere; charge 12; $at only ever holds the 1.0f bits.
void matIdent33(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    const uint32_t m = g.arg(0);
    constexpr uint32_t one = 0x3f800000u;
    g.st32(m + 0x00, one);
    g.st32(m + 0x04, 0);
    g.st32(m + 0x08, 0);
    g.st32(m + 0x0c, 0);
    g.st32(m + 0x10, one);
    g.st32(m + 0x14, 0);
    g.st32(m + 0x18, 0);
    g.st32(m + 0x1c, 0);
    g.st32(m + 0x20, one);
    g.ret();
}

} // namespace

// [det-skip batch15] 2026-12-26: det charcreate frames 4800-4850 diverge from generated-only
// iff one override of the five below (1590c0..157668) and one of {0x1577d0, 0x15a248,
// 0x159ae0, 0x159920, 0x159648} are both installed (bisect I/J match gen with either set
// off; every single-function skip fails). Pair not isolated; all ten disabled per README.
// HALOGEN_GAME_FUNC(0x1590c0, matIdent, Void);

// HALOGEN_GAME_FUNC(0x159700, matScale, Void);

// HALOGEN_GAME_FUNC(0x1595d8, matScaleM44, Void);

// HALOGEN_GAME_FUNC(0x15a1d0, distanceToPlane, Float);

// HALOGEN_GAME_FUNC(0x157668, matMakeTransYaw, Void);

// HALOGEN_GAME_FUNC(0x1577d0, matMakeTransYawScale, Void);

// HALOGEN_GAME_FUNC(0x15a248, matMakeTrans, Void);

// HALOGEN_GAME_FUNC(0x159ae0, matTransformM34, Void);

// HALOGEN_GAME_FUNC(0x159920, matTransformM44, Void);

// HALOGEN_GAME_FUNC(0x159648, matTrans, Void);

// Batch-15 det bisect, 2026-12-26: round 1 cleared the 4 matrices above; round 2
// (runs/grind/20261226-122121_grind-13b-bisect2, 259 installed) still FAILED over
// frames 4800-4850, so the culprit is NOT in the [bisect2] lines below (also in
// math.cpp/misc.cpp) but among the kept batch-15 overrides. Next round bisects those.
// [bisect2] HALOGEN_GAME_FUNC(0x159390, matMakeViewMatrix, Void);
// [bisect2] HALOGEN_GAME_FUNC(0x159550, matTransM34, Void);
// [bisect2] HALOGEN_GAME_FUNC(0x159410, matMakeCharViewMatrix, Void);
// [bisect2] HALOGEN_GAME_FUNC(0x1594b0, matMakeWorldViewMatrix, Void);
// [bisect2] HALOGEN_GAME_FUNC(0x159880, matTransform, Void);
HALOGEN_GAME_FUNC(0x159b98, matTransform34Vec, Void);
HALOGEN_GAME_FUNC(0x159c38, matUntransform34Vec, Void);
HALOGEN_GAME_FUNC(0x159090, matIdent33, Void);
