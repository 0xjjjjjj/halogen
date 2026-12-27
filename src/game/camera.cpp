// Camera orientation and mode (camera module).
#include <algorithm>

#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kCameraMode = 0x34; // int camera mode
constexpr uint32_t kCameraYaw = 0x68;  // short camera yaw
constexpr uint32_t kCameraPitch = 0x6a; // short camera pitch
constexpr uint32_t kCameraTargetNum = 0x161; // u8 lock-on target number
constexpr uint32_t kCameraCutWasActive = 0x16d; // u8 cutscene-was-active flag
constexpr uint32_t kCamZoomAnchorA = 0x54;   // int zoom anchor A base/index
constexpr uint32_t kCamZoomAnchorB = 0x58;   // int zoom anchor B base/index
constexpr uint32_t kCamDist = 0x8c;          // float stored distance
constexpr uint32_t kCamZoomScale = 0x90;     // float zoom scale cap
constexpr uint32_t kCamMaxHeight = 0xa4;     // float max-height cap
constexpr uint32_t kCamPitchTable = 0x6c;    // short pitch table, one entry per level
constexpr uint32_t kCamPlayerCountScale = 0xc8; // float reset to 1.0 by playerCountChanged
constexpr uint32_t kCamZoomNear = 0xb0;      // float near zoom anchor value
constexpr uint32_t kCamZoomFar = 0xb8;       // float far zoom anchor value
constexpr uint32_t kCamZoomOut = 0xd8;       // float computed zoom-out value
constexpr uint32_t kCamZoomTarget = 0xfc;    // float zoom target written on return

// void Camera::SetYaw(int yaw)
void Camera_SetYaw(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st16(g.arg(0) + kCameraYaw, g.arg(1));
    g.ret();
}

// void Camera::SetPitch(int pitch)
void Camera_SetPitch(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st16(g.arg(0) + kCameraPitch, g.arg(1));
    g.ret();
}

// int Camera::GetMode()
void Camera_GetMode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(g.ld32(g.arg(0) + kCameraMode));
}

// void Camera::SetCutWasActive(): marks the camera as coming out of a cutscene (flag 5).
void Camera_SetCutWasActive(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(3);
    g.st8(g.arg(0) + kCameraCutWasActive, 5);
    g.ret();
}

// void Camera::SetZoomDistance(float dist): rescales the camera's zoom anchors around `dist`.
void Camera_SetZoomDistance(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(28);
    const uint32_t cam = g.arg(0);
    float f2 = g.ldf(cam + kCamZoomNear);          // lwc1 $f2,0xB0($a0)
    const uint32_t anchor = cam + 0xc;             // addiu $a1,$a0,0xC
    float f1 = g.ldf(cam + kCamZoomFar);           // lwc1 $f1,0xB8($a0)
    float f3 = FPU_SUB_S(g.farg(0), f2);           // sub.s $f3,$f12,$f2
    float f0 = 1.0f;                               // mtc1 $at(0x3F800000),$f0
    f1 = FPU_SUB_S(f1, f2);                        // sub.s $f1,$f1,$f2
    f2 = std::min(f0, g.ldf(cam + kCamZoomScale)); // lwc1 $f2,0x90($a0); min.s
    uint32_t v0 = g.ld32(cam + kCamZoomAnchorB) << 2; // lw $v0,0x58($a0); sll
    uint32_t v1 = g.ld32(cam + kCamZoomAnchorA) << 2; // lw $v1,0x54($a0); sll
    g.stf(cam + kCamDist, g.farg(0));              // swc1 $f12,0x8C($a0)
    if (f1 == 0.0f)
        g.ctx->fcr31 |= 0x100000; // div.s by zero sets the DZ flag
    f3 = FPU_DIV_S(f3, f1);                        // div.s $f3,$f3,$f1
    v0 += anchor;                                  // addu $v0,$v0,$a1
    v1 += anchor;                                  // addu $v1,$v1,$a1
    f0 = FPU_SUB_S(f0, f3);                        // sub.s $f0,$f0,$f3
    g.stf(cam + kCamZoomOut, f0);                 // swc1 $f0,0xD8($a0)
    f1 = g.ldf(v0 + kCamZoomNear);                // lwc1 $f1,0xB0($v0)
    f0 = g.ldf(v1 + kCamZoomNear);                // lwc1 $f0,0xB0($v1)
    f0 = FPU_MUL_S(FPU_SUB_S(f0, f1), f2);        // sub.s; mul.s $f0,$f0,$f2
    f1 = FPU_ADD_S(f1, f0);                       // add.s $f1,$f1,$f0
    g.stf(cam + kCamZoomTarget, f1);              // jr delay slot: swc1 $f1,0xFC($a0)
    g.ret();
}

// void Camera::SetMaxHeight(float h): stores the cap at 0xA4 (swc1 in the jr $ra
// delay slot).
void Camera_SetMaxHeight(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.stf(g.arg(0) + kCamMaxHeight, g.farg(0)); // swc1 $f12,0xA4($a0)
    g.ret();
}

// int Camera::GetYaw(): returns the sign-extended short yaw at 0x68 (lh in the
// jr $ra delay slot).
void Camera_GetYaw(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(static_cast<uint32_t>(g.lds16(g.arg(0) + kCameraYaw))); // lh $v0,0x68($a0)
}

// int Camera::GetTargetNum(): returns the sign-extended lock-on target byte at
// 0x161 (lb in the jr $ra delay slot).
void Camera_GetTargetNum(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(static_cast<uint32_t>(g.lds8(g.arg(0) + kCameraTargetNum))); // lb $v0,0x161($a0)
}

// void Camera::playerCountChanged(): resets the float at 0xC8 to 1.0f (lui/mtc1
// build the bits; swc1 runs in the jr $ra delay slot).
void Camera_PlayerCountChanged(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    g.stf(g.arg(0) + kCamPlayerCountScale, 1.0f); // swc1 $f0,0xC8($a0)
    g.ret();
}

// void Camera::SetPitchAtLevel(int level, int pitch): writes pitch into the
// per-level table at 0x6C (stride 2; sh in the bne delay slot); when `level`
// equals the word at 0x54 it also updates the live pitch short at 0x6A.
void Camera_SetPitchAtLevel(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(8);
    const uint32_t cam = g.arg(0);
    const uint32_t level = g.arg(1);
    const uint32_t pitch = g.arg(2);
    const uint32_t slot = cam + level * 2 + kCamPitchTable; // sll 1; addu; 0x6C base
    g.st16(slot, static_cast<uint16_t>(pitch));             // delay slot: sh $a2,0x6C($v0)
    if (level == g.ld32(cam + 0x54))                        // bne $a1,$v1 not taken
        g.st16(cam + kCameraPitch, static_cast<uint16_t>(pitch)); // sh $a2,0x6A($a0)
    g.ret();
}

// void Camera::SetDistanceAtLevel(int level, float dist): stores dist into the
// per-level table at 0xB0 + level*4 (swc1 in the bne delay slot). Only when
// `level` equals the word at 0x54 does it also run the SetZoomDistance lerp:
// [0x8C] = dist, t = (dist - [0xB0]) / ([0xB8] - [0xB0]) (DZ flag on a zero
// span), [0xD8] = 1 - t, [0xFC] = arrB + (arrA - arrB) * min(1.0f, [0x90]).
void Camera_SetDistanceAtLevel(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(33);
    const uint32_t cam = g.arg(0);
    const uint32_t level = g.arg(1);
    const float dist = g.farg(0);
    const uint32_t anchor = cam + 0xc;                       // addiu $a2,$a0,0xC
    const uint32_t slot = cam + kCamZoomNear + level * 4;   // sll 2; addiu 0xB0; addu $v0,$a0,$v0
    // bne compares the full 64-bit registers: raw $a1 vs the sign-extended word
    if (GPR_U64(g.ctx, 5) != static_cast<int64_t>(static_cast<int32_t>(g.ld32(cam + kCamZoomAnchorA))))
    {
        g.stf(slot, dist);                                  // delay slot: swc1 $f12,0($v0)
        g.ret();
        return;
    }
    float f2 = g.ldf(cam + kCamZoomNear);           // lwc1 $f0,0xB0($a0)
    float f1 = g.ldf(cam + kCamZoomFar);            // lwc1 $f1,0xB8($a0)
    float f3 = 1.0f;                                // lui $at,0x3F80; mtc1 $at,$f3
    f1 = FPU_SUB_S(f1, f2);                         // sub.s $f1,$f1,$f0
    f2 = g.ldf(cam + kCamZoomScale);               // lwc1 $f2,0x90($a0)
    float f0 = FPU_SUB_S(dist, g.ldf(cam + kCamZoomNear)); // sub.s $f0,$f12,$f0 ($f0 still near)
    f2 = std::min(f3, f2);                         // min.s $f2,$f3,$f2
    uint32_t v0 = g.ld32(cam + kCamZoomAnchorB) << 2; // lw $v0,0x58($a0); sll 2
    g.stf(cam + kCamDist, dist);                   // swc1 $f12,0x8C($a0)
    if (f1 == 0.0f)
        g.ctx->fcr31 |= 0x100000;                  // div.s by zero sets the DZ flag
    f0 = FPU_DIV_S(f0, f1);                        // div.s $f0,$f0,$f1
    v0 += anchor;                                  // addu $v0,$v0,$a2
    f3 = FPU_SUB_S(f3, f0);                        // sub.s $f3,$f3,$f0
    g.stf(cam + kCamZoomOut, f3);                  // swc1 $f3,0xD8($a0)
    f1 = g.ldf(v0 + kCamZoomNear);                // lwc1 $f1,0xB0($v0): entry[[0x58]]
    f0 = g.ldf(anchor + kCamZoomNear + level * 4); // lwc1 $f0,0($a3): entry[level]
    f0 = FPU_MUL_S(FPU_SUB_S(f0, f1), f2);        // sub.s; mul.s $f0,$f0,$f2
    f1 = FPU_ADD_S(f1, f0);                       // add.s $f1,$f1,$f0
    g.stf(cam + kCamZoomTarget, f1);             // swc1 $f1,0xFC($a0)
    g.ret();
}

// void Camera::enforceMaxSpeed(Point3 *p): clamps each velocity component in
// place; x and y to [-3, 3], z to [-1, 1]. The bc1tl/bc1fl pairs are likely
// branches, so the clamp store only runs when its comparison passes; strict
// compares leave NaN untouched.
void Camera_enforceMaxSpeed(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(37);
    const uint32_t p = g.arg(1); // $a1: Point3* ($a0 is `this`, unused)
    for (int i = 0; i < 3; ++i) {
        const uint32_t off = static_cast<uint32_t>(4 * i);
        const float lim = (i == 2) ? 1.0f : 3.0f;
        const float v = g.ldf(p + off);
        if (FPU_C_OLT_S(lim, v))
            g.stf(p + off, lim);      // bc1tl taken: swc1 $f1 in delay slot
        else if (FPU_C_OLT_S(v, -lim))
            g.stf(p + off, -lim);     // bc1fl not-taken path stores the min
    }
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x26faf8, Camera_SetYaw, Void);
HALOGEN_GAME_FUNC(0x26fb00, Camera_SetPitch, Void);
HALOGEN_GAME_FUNC(0x26fc60, Camera_GetMode, Int);
HALOGEN_GAME_FUNC(0x26fc30, Camera_SetCutWasActive, Void);
HALOGEN_GAME_FUNC(0x26fb08, Camera_SetZoomDistance, Void);
HALOGEN_GAME_FUNC(0x26fb78, Camera_SetMaxHeight, Void);
HALOGEN_GAME_FUNC(0x26fc40, Camera_GetYaw, Int);
HALOGEN_GAME_FUNC(0x26fc88, Camera_GetTargetNum, Int);
HALOGEN_GAME_FUNC(0x26fde0, Camera_PlayerCountChanged, Void);
HALOGEN_GAME_FUNC(0x26fb80, Camera_SetPitchAtLevel, Void);
HALOGEN_GAME_FUNC(0x26fba0, Camera_SetDistanceAtLevel, Void);
HALOGEN_GAME_FUNC(0x26fdf0, Camera_enforceMaxSpeed, Void);
