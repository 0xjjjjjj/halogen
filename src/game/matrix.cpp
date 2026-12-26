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

} // namespace

HALOGEN_GAME_FUNC(0x1590c0, matIdent, Void);
HALOGEN_GAME_FUNC(0x159700, matScale, Void);
HALOGEN_GAME_FUNC(0x15a1d0, distanceToPlane, Float);
