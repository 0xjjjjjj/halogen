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

} // namespace

HALOGEN_GAME_FUNC(0x15a070, icos, Float);
HALOGEN_GAME_FUNC(0x15a100, isin, Float);
