// Engine globals (engine and world modules).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kDraw = 0x790ff0;                 // static draw state; +8 is the current field
constexpr uint32_t kDrawField = kDraw + 8;
constexpr uint32_t kEngineDisplayDisable = 0x48440c; // int engineDisplayDisable
constexpr uint32_t kFarClip = 0x4869d8;              // float farClip
constexpr float kMaxFarClip = 1800.0f;
constexpr uint32_t kCompositeAlpha = 0x484428;       // int compositeAlpha, then compositeR/G/B
constexpr uint32_t kVideoModeGate = 0x48441c;   // int video-mode gate word (gp - 0x35D4)
constexpr uint32_t kVideoMode = 0x4843e4;       // int current video mode (gp - 0x360C)
constexpr uint32_t kVideoModePrev = 0x484474;   // int video-mode mirror (gp - 0x357C)
constexpr uint32_t kVideoModeFlip = 0x4843e0;   // int mode^1 written on change (gp - 0x3610)
constexpr uint32_t kCompositeR = 0x48442c;
constexpr uint32_t kCompositeG = 0x484430;
constexpr uint32_t kCompositeB = 0x484434;
constexpr int32_t kCompositeBase = 0x80;

// int engineGetField()
void engineGetField(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    g.ret(g.ld32(kDrawField));
}

// void engineSetDisplayDisable(int disable)
void engineSetDisplayDisable(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st32(kEngineDisplayDisable, g.arg(0));
    g.ret();
}

// void worldSetFarClip(float clip): clamps to 1800.
void worldSetFarClip(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    float clip = g.farg(0);
    if (FPU_C_OLT_S(kMaxFarClip, clip))
        clip = kMaxFarClip;
    g.stf(kFarClip, clip);
    g.ret();
}

constexpr uint32_t kWorldViewCenter = 0x37ee90; // float view center x,y,z (sdl/sdr/sw target)
constexpr uint32_t kWorldViewBase = 0x37ee80;   // float base the center is built from (+0/+4/+8)
constexpr uint32_t kWorldViewOffset = 0x37ef00; // source struct; floats at +0x08/+0x14/+0x20

// void worldSetViewCenter(): viewCenter[i] = base[i] + 600 * src[i].
void worldSetViewCenter(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(40);
    constexpr float kScale = 600.0f; // mtc1 $at = 0x44160000
    g.stf(kWorldViewCenter + 0,
          FPU_ADD_S(g.ldf(kWorldViewBase + 0), FPU_MUL_S(g.ldf(kWorldViewOffset + 0x08), kScale)));
    g.stf(kWorldViewCenter + 4,
          FPU_ADD_S(g.ldf(kWorldViewBase + 4), FPU_MUL_S(g.ldf(kWorldViewOffset + 0x14), kScale)));
    g.stf(kWorldViewCenter + 8,
          FPU_ADD_S(g.ldf(kWorldViewBase + 8), FPU_MUL_S(g.ldf(kWorldViewOffset + 0x20), kScale)));
    g.ret();
}

// void engineSetBlur(int blur): composite alpha only ever drops to 0x80 - blur.
void engineSetBlur(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    const int32_t alpha = static_cast<int32_t>(g.ld32(kCompositeAlpha));
    const int32_t wanted = static_cast<int32_t>(static_cast<uint32_t>(kCompositeBase) - g.arg(0));
    g.st32(kCompositeAlpha, static_cast<uint32_t>(wanted < alpha ? wanted : alpha));
    g.ret();
}

// void engineSetScreenColor(int r, int g, int b, int unused): stored as 0x80-biased values.
void engineSetScreenColor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    g.st32(kCompositeR, g.arg(0) + kCompositeBase);
    g.st32(kCompositeG, g.arg(1) + kCompositeBase);
    g.st32(kCompositeB, g.arg(2) + kCompositeBase);
    g.ret();
}

// void enginePushBorderColor(unsigned, int): empty stub in the retail build (jr $ra).
void enginePushBorderColor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

// void enginePopBorderColor(): empty stub in the retail build (jr $ra).
void enginePopBorderColor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

constexpr uint32_t kDrawFrameNm = 0x4844a8;    // int drawFrameNm
constexpr uint32_t kCoreLoading = 0x486680;   // int coreLoading
constexpr uint32_t kCoreLoadingStart = 0x486698; // int coreLoadingStart

// void coreStartLoading(): coreLoading = 10, coreLoadingStart = drawFrameNm.
void coreStartLoading(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    uint32_t frame = g.ld32(kDrawFrameNm);   // lw $v1, drawFrameNm
    g.st32(kCoreLoading, 10);               // sw $zero+10, coreLoading
    g.st32(kCoreLoadingStart, frame);       // delay slot: sw $v1, coreLoadingStart
    g.ret();
}

constexpr uint32_t kLightHaloTexture = 0x4869dc; // _texture *lightHaloTexture (sw -0x1014($gp))

// void worldSetLightHaloTexture(_texture *tex)
void worldSetLightHaloTexture(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st32(kLightHaloTexture, g.arg(0)); // sw $a0 in the jr delay slot
    g.ret();
}

constexpr uint32_t kAiStepFlag = 0x4843e0;  // int (lw -0x3610($gp))
constexpr uint32_t kAiStepBias = 0x4843f0; // char (lb -0x3600($gp), the bnez delay slot)
constexpr uint32_t kAiStepCount = 0x486a38; // int (lw -0xfb8($gp))

// int engineGetAIStepCount(): the slt/movz pair yields max(x, 1) and the movn
// pair caps at 2, so both paths are clamp(x, 1, 2) with x = bias byte + 1 when
// the flag is set, else the stored count. The loaded byte is dead on the
// flag==0 path (addiu $a1... overwrites it before any use).
void engineGetAIStepCount(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(21);
    const int32_t x = (g.ld32(kAiStepFlag) != 0)
                          ? static_cast<int32_t>(g.lds8(kAiStepBias)) + 1
                          : static_cast<int32_t>(g.ld32(kAiStepCount));
    g.ret(static_cast<uint32_t>(x < 1 ? 1 : (x > 2 ? 2 : x)));
}

// float worldQueryLightMap(_worldHeader *, Point3 *): retail stub - always
// reports fully lit. The generated code copies the Point3 argument onto dead
// stack below entry $sp (not compared by replay) and returns f0 = 1.0f.
void worldQueryLightMap(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.retf(1.0f);
}

constexpr uint32_t kWorldDoors = 0x54;       // _worldHeader *doors at +0x54
constexpr uint32_t kMapRevealed = 0x4868bc; // int _3map$revealed (gp - 0x1134)
constexpr uint32_t kWillDrawCounter = 0x4844c8;      // int counter (gp - 0x3528)
constexpr uint32_t kWillDrawCounterBase = 0x4844c4; // int base (gp - 0x352C)
constexpr uint32_t kWillDrawDistance = 0x484468;    // int distance (gp - 0x3588)
constexpr uint32_t kWorldToMapScale = 0x47ff40;   // float world->map scale (gp - 0x7AB0)
constexpr uint32_t kWorldToMapOffsets = 0x483e80; // float pair: map offsets x,y (gp - 0x3B70)
constexpr uint32_t kWorldDoorStride = 28;   // bytes per door (index * 7 * 4)
constexpr uint32_t kWorldDoorFlag = 0x6;    // u16 flags inside a door
constexpr uint32_t kWorldCollList = 0x20;     // _worldHeader *collision list at +0x20
constexpr uint32_t kCollDoorIndex = 0x18;     // s16 collision index inside a door entry
constexpr uint32_t kCollElemStride = 36;      // bytes per collision element (index * 9 * 4)
constexpr uint32_t kCollFlags = 0x10;         // u16 flags inside a collision element

// void worldReleaseDoor(_worldHeader *, int index): clears bit 0 of the door's
// flag u16; a negative index is a no-op (bltz in the generated code).
void worldReleaseDoor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    const int32_t index = g.sarg(1);
    if (index >= 0)
    {
        const uint32_t doors = g.ld32(g.arg(0) + kWorldDoors);
        const uint32_t door = doors + static_cast<uint32_t>(index) * kWorldDoorStride;
        g.st16(door + kWorldDoorFlag,
               static_cast<uint16_t>(g.ld16(door + kWorldDoorFlag) & 0xFFFE));
    }
    g.ret();
}

// void worldSetDoorCollision(_worldHeader *, int index, int value): sets bit 1 of the
// collision element's flags when value == 0, otherwise clears it; negative index no-op.
void worldSetDoorCollision(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(33);
    const int32_t index = g.sarg(1);
    if (index >= 0) // bltz $a1 -> return
    {
        const uint32_t idx8 = static_cast<uint32_t>(index) << 3;          // sll $v1, $a1, 3
        const uint32_t doorOff = ((idx8 - static_cast<uint32_t>(index)) << 2); // (v1 - a1) * 4 = index * 28
        const uint32_t doors = g.ld32(g.arg(0) + kWorldDoors);            // lw $v0, 0x54($a0)
        const uint32_t door = doors + doorOff;
        const uint32_t elemIdx = static_cast<uint32_t>(g.lds16(door + kCollDoorIndex));
        const uint32_t list = g.ld32(g.arg(0) + kWorldCollList);          // lw $a1, 0x20($a0)
        const uint32_t elem = list + (elemIdx * kCollElemStride);
        const uint32_t flags = g.ld16(elem + kCollFlags);                 // lhu $v1, 0x10($v0)
        if (g.sarg(2) == 0)                                               // beqz $a2 -> set
            g.st16(elem + kCollFlags, static_cast<uint16_t>(flags | 0x2));      // ori 0x2
        else
            g.st16(elem + kCollFlags, static_cast<uint16_t>(flags & 0xFFFD));   // andi 0xFFFD
    }
    g.ret();
}

// int map::isRevealed(): the 3map revealed flag word; charge 2.
void mapIsRevealed(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(static_cast<uint32_t>(static_cast<int32_t>(g.ld32(kMapRevealed))));
}

// int map::willDraw(_worldHeader *header, float scale): the header argument is
// ignored. Returns 0 when both self +0x6C and +0x70 are zero; otherwise d =
// [gp-0x3588] - (([gp-0x3528] - [gp-0x352C]) >> 3) in 32-bit sra, and 0 when
// d < 12000 (signed). Else 1 only when the mfc1-zero-extended cvt.w.s(scale)
// pattern is >= 2 (the slti/sltiu pair at 0x15e184/88), so negatives count too.
void mapWillDraw(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(21);
    const uint32_t self = g.arg(0);
    if (g.ld32(self + 0x6C) == 0)             // bnez $v0 -> 0x15e15c; delay lw $v1,[gp-0x3528]
    {
        if (g.ld32(self + 0x70) == 0)         // beqz -> 0; daddu $v0,$zero,$zero delay
        {
            g.ret(0);
            return;
        }
    }
    const uint32_t tick = g.ld32(kWillDrawCounter); // lw $v1,-0x3528($gp): delay slot or 0x15e158 reload
    const int32_t shifted = static_cast<int32_t>(tick - g.ld32(kWillDrawCounterBase)) >> 3; // subu; sra 3
    const int32_t dist = static_cast<int32_t>(g.ld32(kWillDrawDistance) - static_cast<uint32_t>(shifted)); // subu
    if (dist < 12000)                         // slti 0x2EE0; bnez -> 0; daddu delay
    {
        g.ret(0);
        return;
    }
    const uint32_t bits = static_cast<uint32_t>(FPU_CVT_W_S(g.farg(0))); // cvt.w.s $f0,$f12; mfc1 zero-extends
    g.ret(bits >= 2u ? 1u : 0u);             // slti <2; sltiu <1 -> 1 only when pattern >= 2
}

// void map::worldToMap(Point2 *world, float *outX, float *outY): world -> map
// coords: out = offset + (coord * 0.25f * scale), with the two muls kept in that
// order (mul.s chain). The final swc1 for y runs in the jr $ra delay slot.
void mapWorldToMap(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(17);
    const uint32_t world = g.arg(0);
    const float scale = g.ldf(kWorldToMapScale);   // lwc1 $f2,-0x7AB0($gp)
    const float offsX = g.ldf(kWorldToMapOffsets); // lwc1 $f1,0($v0)
    const float offsY = g.ldf(kWorldToMapOffsets + 4);
    float t = g.ldf(world) * 0.25f;               // mul.s $f0,$f0,$f3 (0x3E800000)
    t *= scale;                                   // mul.s $f0,$f0,$f2
    g.stf(g.arg(1), offsX + t);                  // add.s $f1; swc1 $f1,0($a1)
    t = g.ldf(world + 4) * 0.25f;                // lwc1 $f0,0x4($a0)
    t *= scale;
    g.stf(g.arg(2), offsY + t);                  // delay slot: swc1 $f1,0($a2)
    g.ret();
}

// void engineSetVideoMode(bool mode): applies a video-mode change only when the
// gate word (gp-0x35D4) is zero, compositeAlpha (gp-0x35C8) is >= 128 and the
// current mode (gp-0x360C) differs from `mode`; then stores mode at gp-0x357C
// and gp-0x360C and mode^1 at gp-0x3610. Every path leaves $v0 as the generated
// code does (delay-slot loads still run on taken branches).
void engineSetVideoMode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(13);
    const uint32_t gate = g.ld32(kVideoModeGate);   // lw $v0,-0x35D4($gp)
    const uint32_t alpha = g.ld32(kCompositeAlpha); // delay slot: lw $v0,-0x35C8($gp)
    if (gate != 0)                                  // bnez $v0
    {
        g.ret(alpha);
        return;
    }
    if (alpha < 128)                               // slti $v0,$v0,0x80 + bnez
    {
        g.ret(g.ld32(kVideoMode));                 // delay slot: lw $v0,-0x360C($gp)
        return;
    }
    const uint32_t cur = g.ld32(kVideoMode);       // second bnez delay slot
    const uint32_t mode = g.arg(0);
    if (cur == mode)                               // beq $v0,$a0
    {
        g.ret(mode ^ 1u);                          // delay slot: xori $v0,$a0,1
        return;
    }
    g.st32(kVideoModePrev, mode);                 // sw $a0,-0x357C($gp)
    g.st32(kVideoMode, mode);                     // sw $a0,-0x360C($gp)
    g.st32(kVideoModeFlip, mode ^ 1u);            // sw $v0,-0x3610($gp), $v0 = mode^1
    g.ret(mode ^ 1u);
}

// void translate(PolysetHeader *h, int dx, int dy, int dz) (0x26bd00): shifts the
// header's float bbox corners (0x8..0x1C, x/y/z cycling) by d*4.0f (sll 2; mtc1;
// cvt.s.w) and its int extents (0x28/0x2C/0x30 = x/y/z) by d*16 (sll 4; addu).
void polysetTranslate(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(40);
    const uint32_t h = g.arg(0);
    const uint32_t dx = g.arg(1), dy = g.arg(2), dz = g.arg(3);
    const float fx = FPU_CVT_S_W(static_cast<int32_t>(dx << 2)); // sll $v0,$a1,2; cvt.s.w $f7
    const float fy = FPU_CVT_S_W(static_cast<int32_t>(dy << 2)); // sll $v1,$a2,2; cvt.s.w $f6
    const float fz = FPU_CVT_S_W(static_cast<int32_t>(dz << 2)); // sll $t0,$a3,2; cvt.s.w $f8
    g.stf(h + 0x8, FPU_ADD_S(g.ldf(h + 0x8), fx));
    g.stf(h + 0xC, FPU_ADD_S(g.ldf(h + 0xC), fy));
    g.stf(h + 0x10, FPU_ADD_S(g.ldf(h + 0x10), fz));
    g.stf(h + 0x14, FPU_ADD_S(g.ldf(h + 0x14), fx));
    g.stf(h + 0x18, FPU_ADD_S(g.ldf(h + 0x18), fy));
    g.stf(h + 0x1C, FPU_ADD_S(g.ldf(h + 0x1C), fz));
    g.st32(h + 0x28, g.ld32(h + 0x28) + (dx << 4)); // addu $t0,$t0,$a1(<<4); sw
    g.st32(h + 0x2C, g.ld32(h + 0x2C) + (dy << 4)); // addu $v1,$v1,$a2(<<4); sw
    g.st32(h + 0x30, g.ld32(h + 0x30) + (dz << 4)); // addu $v0,$v0,$a3(<<4); sw
    g.ret();
}

// int getSegmentBlocks(_worldHeader *wh, int base, int extra): block count for
// terrain segment `base + extra*100`; every out-of-range case returns 0 (each
// early exit's delay slot leaves $v0 = 0).
void getSegmentBlocks(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(45);
    const uint32_t wh = g.arg(0);                        // daddu $a3,$a0,$zero
    const uint32_t idx = g.arg(1) + g.arg(2) * 100u;    // sll/addu chain: a1 += a2*100
    const int32_t lo = g.lds16(0x485C4Eu);              // lh $t0,-0x1DA2($gp)
    if (static_cast<int32_t>(idx) < lo)                 // slt + bnez -> jr $ra
    {
        g.ret(0);
        return;
    }
    const int32_t hi = g.lds16(0x485C50u);              // lh $v1,-0x1DA0($gp)
    if (hi < static_cast<int32_t>(idx))                 // bnez -> jr $ra ($v0 still 0)
    {
        g.ret(0);
        return;
    }
    const uint32_t off = static_cast<uint32_t>(static_cast<int32_t>(idx) - lo); // subu/sll 1
    const int32_t tab = g.lds16(0x430750u + (off << 1)); // lui 0x43 + lh 0x750
    const int32_t w58 = static_cast<int32_t>(g.ld32(wh + 0x58)); // lw $a0,0x58($a3)
    if (tab < w58)                                      // slt + bnez -> jr (zeroes $v0)
    {
        g.ret(0);
        return;
    }
    const int32_t w5C = static_cast<int32_t>(g.ld32(wh + 0x5C)); // lw $v0,0x5C($a3)
    if (w5C < tab)                                     // beql not taken -> jr (zeroes $v0)
    {
        g.ret(0);
        return;
    }
    const uint32_t e = static_cast<uint32_t>(tab - w5C) << 3;    // beql delay slot + sll 3
    const int32_t f = static_cast<int32_t>(g.ld32(g.ld32(wh + 0x64) + e + 4)); // lw $v1,0x4($v0)
    int32_t r = 0x1FFFF + f;                       // lui/ori 0x0001FFFF + addu
    if (r < 0)                                     // slti + movn
        r = 0x3FFFE + f;                          // lui/ori 0x0003FFFE + addu
    g.ret(SRA32(static_cast<uint32_t>(r), 17));   // sra $v0,$v0,17
}

// void enginePrintTasks(): busy-wait countdown on the global at gp-0x3578 (0x484478);
// only burns EE cycles (9 per iteration) and writes nothing.
void enginePrintTasks(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    int32_t v0;
    if (ctx->pc == 0x191738u)
    {
        g.charge(13);
        v0 = static_cast<int32_t>(g.ld32(0x484478)); // lw $v0,-0x3578($gp)
        if (v0 <= 0)                                 // blez $v0: nothing to wait for
        {
            g.ret();
            return;
        }
        v0 -= 1; // addiu $v0,$v0,-1: first step before the loop
    }
    else         // checkpoint resume at the loop head: state is already in ctx
    {
        v0 = GPR_S32(ctx, 2);
    }
    for (;;)
    {
        if (v0 == 0) // bnel $v0,$zero not taken: done
            break;
        v0 -= 1;     // bnel delay slot: addiu $v0,$v0,-1 (only when taken)
        SET_GPR_S32(ctx, 2, v0);
        if (g.backedge(0x191748, 9))
            return;  // checkpoint may yield at the loop head
    }
    g.ret();
}

// void initParticleSystems(): zeroes 16 words with stride -0x138 starting at 0x6f6e48
// and sets the global at gp-0x36e8 (0x484308, nm "psSequenceNm") to 1.
void initParticleSystems(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    uint32_t addr;
    int32_t count;
    if (ctx->pc == 0x180228u)
    {
        g.charge(14);
        addr = 0x6f6e48; // lui 0x6f + addiu 0x5ad0 + addiu 0x1378
        count = 15;      // addiu $v1,$zero,0xf
    }
    else                 // checkpoint resume at the loop head: state is already in ctx
    {
        addr = GPR_U32(ctx, 2);
        count = GPR_S32(ctx, 3);
    }
    for (;;)
    {
        count -= 1;         // addiu $v1,$v1,-1
        g.st32(addr, 0);    // sw $zero,0($v0)
        const bool taken = count >= 0; // bgez $v1
        addr -= 0x138;      // bgez delay slot: addiu $v0,$v0,-0x138 (generated: runs always)
        SET_GPR_U32(ctx, 2, addr);
        SET_GPR_S32(ctx, 3, count);
        if (!taken)
            break;
        if (g.backedge(0x180238, 10))
            return;         // checkpoint may yield at the loop head
    }
    g.st32(0x484308, 1);    // jr delay slot: sw $v0,-0x36e8($gp) with $v0 = 1
    g.ret(1);
}

// void drawListClear(): resets nmDrawUsed and rewrites the head pointer of every draw list
// (n = writeBuffer): list i points into drawRecords at (i*2048)<<4, 8 slots per list, each
// record's +0xc word cleared.
void drawListClear(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kWriteBuffer = 0x483EF4; // lw $v0,-0x3AFC($gp): number of draw lists
    constexpr uint32_t kNmDrawUsed = 0x4868E4;  // sw $zero/-0x110C($gp): used-list counter
    constexpr uint32_t kDrawRecords = 0x604200; // lui/addiu $v1: draw record pool
    constexpr uint32_t kDrawHead = 0x614200;    // lui/addiu $at: draw list head array
    if (ctx->pc == 0x15fa40u)
    {
        g.charge(23);
        const int32_t n = g.ld32(kWriteBuffer);
        g.st32(kNmDrawUsed, 0); // sw $zero: nmDrawUsed = 0
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(kDrawHead + static_cast<uint32_t>(n << 5)));
        SET_GPR_S32(ctx, 7, n << 11);          // addiu-equivalent: list stride base
        SET_GPR_S32(ctx, 5, 0);                // a1: list index
        SET_GPR_S32(ctx, 6, 7);                // a2: slots left in this list
        SET_GPR_S32(ctx, 3, static_cast<int32_t>(kDrawRecords));
    }
    else               // checkpoint resume at the loop head: state is already in ctx
    {
        // $a0-$a3 and $v1 live in ctx
    }
    for (;;)
    {
        uint32_t rec = ((GPR_U32(ctx, 7) + GPR_U32(ctx, 5)) << 4) // addu $v0,$a3,$a1; sll $v0,$v0,4
                       + GPR_U32(ctx, 3);                         // addu $v0,$v0,$v1
        SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) + 1);               // addiu $a1
        SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) - 1);               // addiu $a2
        const uint32_t slot = GPR_U32(ctx, 4);
        g.st32(slot, rec);                                      // sw $v0,0($a0)
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(slot + 4));   // addiu $a0
        g.st32(rec + 0xc, 0);                                   // bgez delay: clear +0xc (always)
        const bool taken = GPR_S32(ctx, 6) >= 0;               // bgez $a2
        if (!taken)
            break;
        if (g.backedge(0x15fa70, 20))
            return;         // checkpoint may yield at the loop head
    }
    g.st32(kNmDrawUsed, static_cast<uint32_t>(GPR_S32(ctx, 5))); // jr delay: sw $a1,nmDrawUsed
    g.ret();
}


// int checkCanAllocDescriptor(): whether the 32-entry particle-descriptor table at
// 0x780280 has a free (-1) entry; scans up to 31 entries (the last slot is never read,
// and an empty first entry short-circuits) and returns count != 32.
void checkCanAllocDescriptor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kDescTable = 0x780280; // lui $v0,0x78; addiu $v1,0x280
    bool scan = true;
    if (ctx->pc == 0x187268u)
    {
        g.charge(22);
        const uint32_t first = g.ld32(kDescTable); // lw $v0,0($v1)
        if (first == 0xFFFFFFFFu) // beq $v0,$v1(-1): first entry already free
        {
            SET_GPR_S32(ctx, 4, 0); // delay slot: daddu $a0,$zero,$zero (always)
            scan = false;
        }
        else
        {
            SET_GPR_S32(ctx, 3, static_cast<int32_t>(kDescTable)); // daddu $v1,$a1,$zero: cursor
            SET_GPR_S32(ctx, 5, -1);                               // addiu $a1,-1: sentinel
            SET_GPR_S32(ctx, 4, 1);                                // addiu $a0,$a0,1
        }
    }
    else               // checkpoint resume at the loop head: state is already in ctx
    {
        // $a0/$v1/$a1 live in ctx
    }
    if (scan)
    {
        for (;;)
        {
            const bool cont = GPR_S32(ctx, 4) < 32; // slti $v0,$a0,0x20 + beqz
            SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) + 4); // beqz delay: addiu $v1 (always)
            if (!cont)
                break;
            const int32_t word = g.ld32(GPR_U32(ctx, 3)); // lw $v0,0($v1)
            if (static_cast<uint32_t>(word) == GPR_U32(ctx, 5)) // bnel $v0,$a1 not taken: free
                break;
            SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 1); // bnel delay: addiu $a0 (taken only)
            if (g.backedge(0x187290, 16))
                return;      // checkpoint may yield at the loop head
        }
    }
    const uint64_t x = GPR_U64(ctx, 4) ^ 0x20; // xori $v0,$a0,0x20
    g.ret((0 < x) ? 1 : 0);                    // jr delay: sltu $v0,$zero,$v0
}

// int worldClipCubeToClipFrustum(float *vertices, int clipCode): for each of the 6 frustum
// planes whose bit is clear in clipCode, decode the axis sign bytes into vertex offsets, dot
// them with the plane and set the bit when the result is >= 0.0. Returns the updated code.
void worldClipCubeToClipFrustum(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    constexpr uint32_t kPlanes = 0x6eb9f8; // lui 0x6F + addiu -0x4608: plane array, 16 bytes per plane
    constexpr uint32_t kSigns = 0x6ec7a8;  // lui 0x6F + addiu -0x3858: sign table, 3 bytes per axis
    Guest g{rdram, ctx, runtime};
    g.charge(52);
    ctx->f[6] = 0.0f;                                     // mtc1 $zero,$f6: comparison constant
    SET_GPR_S32(ctx, 6, static_cast<int32_t>(kPlanes));  // addiu $a2: plane cursor
    SET_GPR_S32(ctx, 8, static_cast<int32_t>(kSigns));   // addiu $t0: sign-table cursor
    SET_GPR_U64(ctx, 7, 0);                             // daddu $a3,$zero,$zero: axis counter
    SET_GPR_S32(ctx, 9, 1);                            // addiu $t1,$zero,1: bit mask
    for (;;) // Axis loop at label_178028.
    {
        const uint32_t bit = static_cast<uint32_t>(static_cast<int32_t>(GPR_U32(ctx, 5))
                                                   >> (GPR_U32(ctx, 7) & 0x1f)) & 1u; // srav + andi 1
        if (bit != 0) // bnel $v0,$zero: bit already set -> skip this axis
        {
            SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) + 1); // bnel taken delay: addiu $a3 (likely: taken only)
        }
        else
        {
            const uint32_t signs = GPR_U32(ctx, 8);
            // Sign byte ^ 1, << 24, arithmetic >> 22 -> vertex offset (0 or 64).
            const int32_t sx = static_cast<int32_t>((g.ld8(signs) ^ 1u) << 24) >> 22;
            const int32_t sy = static_cast<int32_t>((g.ld8(signs + 1) ^ 1u) << 24) >> 22;
            ctx->f[4] = g.ldf(GPR_U32(ctx, 6));                       // lwc1 $f4,0($a2)
            const uint32_t ax = GPR_U32(ctx, 4) + static_cast<uint32_t>(sx); // addu $v0,$v0,$a0
            ctx->f[0] = g.ldf(ax);                                    // lwc1 $f0,0($v0)
            const uint32_t ay = GPR_U32(ctx, 4) + static_cast<uint32_t>(sy); // addu $v1,$v1,$a0
            ctx->f[4] = FPU_MUL_S(ctx->f[4], ctx->f[0]);              // mul.s $f4,$f4,$f0
            ctx->f[5] = g.ldf(ay + 8);                                // lwc1 $f5,8($v1)
            ctx->f[1] = g.ldf(GPR_U32(ctx, 6) + 12);                 // lwc1 $f1,0xC($a2)
            ctx->f[3] = g.ldf(GPR_U32(ctx, 6) + 4);                  // lwc1 $f3,4($a2)
            const int32_t sz = static_cast<int32_t>((g.ld8(signs + 2) ^ 1u) << 24) >> 22;
            ctx->f[2] = g.ldf(GPR_U32(ctx, 6) + 8);                  // lwc1 $f2,8($a2)
            ctx->f[3] = FPU_MUL_S(ctx->f[3], ctx->f[5]);              // mul.s $f3,$f3,$f5
            const uint32_t az = GPR_U32(ctx, 4) + static_cast<uint32_t>(sz); // addu $v0,$v0,$a0
            ctx->f[1] = FPU_ADD_S(ctx->f[1], ctx->f[4]);              // add.s $f1,$f1,$f4
            ctx->f[0] = g.ldf(az + 16);                               // lwc1 $f0,0x10($v0)
            ctx->f[2] = FPU_MUL_S(ctx->f[2], ctx->f[0]);              // mul.s $f2,$f2,$f0
            ctx->f[1] = FPU_ADD_S(ctx->f[1], ctx->f[3]);              // add.s $f1,$f1,$f3
            ctx->f[1] = FPU_ADD_S(ctx->f[1], ctx->f[2]);              // add.s $f1,$f1,$f2
            ctx->fcr31 = FPU_C_OLE_S(ctx->f[6], ctx->f[1]) ? (ctx->fcr31 | 0x800000)
                                                           : (ctx->fcr31 & ~0x800000); // c.le.s $f6,$f1
            if (!(ctx->fcr31 & 0x800000)) // bc1fl: outside the plane -> do not set the bit
            {
                SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) + 1); // bnel taken delay: addiu $a3 (likely: taken only)
            }
            else
            {
                SET_GPR_S32(ctx, 2, 1u << (GPR_U32(ctx, 7) & 0x1f)); // sllv $v0,$t1,$a3
                SET_GPR_U64(ctx, 5, GPR_U64(ctx, 5) | GPR_U64(ctx, 2)); // or $a1,$a1,$v0
                SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) + 1); // addiu $a3 (plain instruction at 0x1780bc)
            }
        }
        SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) + 16);    // label_1780c0: addiu $a2,$a2,0x10
        const bool more = GPR_S32(ctx, 7) < 6;        // slti $v0,$a3,6
        SET_GPR_S32(ctx, 8, GPR_S32(ctx, 8) + 3);     // bnez delay: addiu $t0,$t0,3 (plain: both paths)
        if (!more)
            break;                                    // jr $ra; delay daddu $v0,$a1,$zero
        if (g.backedge(0x178028u, 47))
            return;                                   // checkpoint may yield at the loop head
    }
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 5));            // jr delay: daddu $v0,$a1,$zero
    g.ret();                                         // return the updated clip code
}

// int worldClipCubeToFrustum(float *vertices, int clipCode): for each of the 6 axes
// whose bit is clear in clipCode, decode the three sign bytes into vertex offsets,
// dot them with plane i; when the first partial sum goes negative the whole cube is
// outside and the function returns 0 early, otherwise the bit is set when the final
// sum is >= 0. Returns the updated code. Mirrors
// worldClipCubeToFrustum__FPA1_fi_0x177ed0 instruction by instruction, including
// every delay slot; the only resume point is the loop head 0x177ef8 (generated
// switch), with the live state in ctx.
void worldClipCubeToFrustum(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    constexpr uint32_t kPlanes = 0x37EEA0; // lui $v1,0x38 + addiu -0x1160: plane array, 16 bytes per plane
    constexpr uint32_t kSigns = 0x6EC790;  // lui $v0,0x6F + addiu -0x3870: sign table, 3 bytes per axis
    Guest g{rdram, ctx, runtime};
    const uint32_t pc = ctx->pc;
    if (pc == 0x177ed0u)
    {
        g.charge(77);
        SET_GPR_U64(ctx, 6, GPR_U64(ctx, 4));                  // daddu $a2,$a0,$zero: vertex array
        SET_GPR_U64(ctx, 8, GPR_U64(ctx, 5));                  // daddu $t0,$a1,$zero: clip code being built
        SET_GPR_S32(ctx, 7, static_cast<int32_t>(kSigns + 2)); // addiu $a3: sign cursor (points at byte 1)
        SET_GPR_S32(ctx, 9, static_cast<int32_t>(kPlanes));    // addiu $t1: plane cursor
        SET_GPR_U64(ctx, 10, 0);                               // daddu $t2,$zero,$zero: bit index
        SET_GPR_S32(ctx, 11, 1);                               // addiu $t3,$zero,1: bit mask
    }
    for (;;) // Axis loop at label_177ef8.
    {
        const uint32_t bit = static_cast<uint32_t>(SRA32(GPR_S32(ctx, 8), GPR_U32(ctx, 10) & 0x1f)) & 1u; // srav + andi 1
        if (bit != 0) // bnel $v0,$zero: bit already set -> skip this axis
        {
            SET_GPR_S32(ctx, 10, GPR_S32(ctx, 10) + 1); // bnel taken delay: addiu $t2 (likely: taken only)
        }
        else
        {
            const uint32_t signs = GPR_U32(ctx, 7);   // $a3 cursor
            const uint32_t verts = GPR_U32(ctx, 6);   // $a2 vertex array
            const uint32_t planes = GPR_U32(ctx, 9);  // $t1 plane cursor
            SET_GPR_S32(ctx, 3, static_cast<int32_t>(g.lds8(signs - 2)));          // 0x177f08: lb $v1,-0x2($a3)
            SET_GPR_U64(ctx, 2, 0);                                             // 0x177f0c: daddu $v0,$zero,$zero (early-exit value)
            ctx->f[6] = g.ldf(planes);                                          // 0x177f10: lwc1 $f6,0($t1)
            SET_GPR_S32(ctx, 3, static_cast<int32_t>(SLL32(GPR_U32(ctx, 3), 2))); // 0x177f14: sll $v1,$v1,2
            SET_GPR_S32(ctx, 4, static_cast<int32_t>(g.lds8(signs - 1)));       // 0x177f18: lb $a0,-0x1($a3)
            SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), verts));                 // 0x177f1c: addu $v1,$v1,$a2 -> vertex A
            SET_GPR_ZE32(ctx, 5, g.ld8(signs - 2));                             // 0x177f20: lbu $a1,-0x2($a3)
            ctx->f[1] = g.ldf(GPR_U32(ctx, 3));                                 // 0x177f24: lwc1 $f1,0($v1)
            SET_GPR_S32(ctx, 4, static_cast<int32_t>(SLL32(GPR_U32(ctx, 4), 2))); // 0x177f28: sll $a0,$a0,2
            SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 4), verts));                 // 0x177f2c: addu $a0,$a0,$a2 -> vertex B
            ctx->f[7] = g.ldf(planes + 0xC);                                    // 0x177f30: lwc1 $f7,0xC($t1)
            ctx->f[1] = FPU_MUL_S(ctx->f[6], ctx->f[1]);                        // 0x177f34: mul.s $f1,$f6,$f1
            ctx->f[4] = g.ldf(GPR_U32(ctx, 4) + 8);                             // 0x177f38: lwc1 $f4,0x8($a0)
            ctx->f[5] = g.ldf(planes + 4);                                      // 0x177f3c: lwc1 $f5,0x4($t1)
            SET_GPR_U64(ctx, 5, GPR_U64(ctx, 5) ^ 1u);                          // 0x177f40: xori $a1,$a1,1
            SET_GPR_S32(ctx, 3, static_cast<int32_t>(g.lds8(signs)));           // 0x177f44: lb $v1,0($a3)
            SET_GPR_S32(ctx, 5, static_cast<int32_t>(SLL32(GPR_U32(ctx, 5), 24))); // 0x177f48: sll $a1,$a1,24
            ctx->f[4] = FPU_MUL_S(ctx->f[5], ctx->f[4]);                        // 0x177f4c: mul.s $f4,$f5,$f4
            SET_GPR_S32(ctx, 5, SRA32(GPR_S32(ctx, 5), 22));                    // 0x177f50: sra $a1,$a1,22 (offset 0 or 64)
            ctx->f[1] = FPU_ADD_S(ctx->f[7], ctx->f[1]);                        // 0x177f54: add.s $f1,$f7,$f1
            SET_GPR_ZE32(ctx, 4, g.ld8(signs - 1));                             // 0x177f58: lbu $a0,-0x1($a3)
            SET_GPR_S32(ctx, 3, static_cast<int32_t>(SLL32(GPR_U32(ctx, 3), 2))); // 0x177f5c: sll $v1,$v1,2
            SET_GPR_S32(ctx, 5, ADD32(GPR_U32(ctx, 5), verts));                 // 0x177f60: addu $a1,$a1,$a2 -> vertex C
            SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), verts));                 // 0x177f64: addu $v1,$v1,$a2 -> vertex D
            ctx->f[0] = g.ldf(GPR_U32(ctx, 5));                                 // 0x177f68: lwc1 $f0,0($a1)
            ctx->f[2] = g.ldf(GPR_U32(ctx, 3) + 0x10);                          // 0x177f6c: lwc1 $f2,0x10($v1)
            SET_GPR_U64(ctx, 4, GPR_U64(ctx, 4) ^ 1u);                          // 0x177f70: xori $a0,$a0,1
            ctx->f[3] = g.ldf(planes + 8);                                      // 0x177f74: lwc1 $f3,0x8($t1)
            SET_GPR_S32(ctx, 4, static_cast<int32_t>(SLL32(GPR_U32(ctx, 4), 24))); // 0x177f78: sll $a0,$a0,24
            ctx->f[6] = FPU_MUL_S(ctx->f[6], ctx->f[0]);                        // 0x177f7c: mul.s $f6,$f6,$f0
            SET_GPR_S32(ctx, 4, SRA32(GPR_S32(ctx, 4), 22));                    // 0x177f80: sra $a0,$a0,22 (vertex C2)
            ctx->f[2] = FPU_MUL_S(ctx->f[3], ctx->f[2]);                        // 0x177f84: mul.s $f2,$f3,$f2
            SET_GPR_ZE32(ctx, 3, g.ld8(signs));                                 // 0x177f88: lbu $v1,0($a3)
            ctx->f[1] = FPU_ADD_S(ctx->f[1], ctx->f[4]);                        // 0x177f8c: add.s $f1,$f1,$f4
            SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 4), verts));                 // 0x177f90: addu $a0,$a0,$a2 -> vertex C2
            ctx->f[0] = g.ldf(GPR_U32(ctx, 4) + 8);                             // 0x177f94: lwc1 $f0,0x8($a0)
            SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) ^ 1u);                          // 0x177f98: xori $v1,$v1,1
            SET_GPR_S32(ctx, 3, static_cast<int32_t>(SLL32(GPR_U32(ctx, 3), 24))); // 0x177f9c: sll $v1,$v1,24
            ctx->f[7] = FPU_ADD_S(ctx->f[7], ctx->f[6]);                        // 0x177fa0: add.s $f7,$f7,$f6
            ctx->f[5] = FPU_MUL_S(ctx->f[5], ctx->f[0]);                        // 0x177fa4: mul.s $f5,$f5,$f0
            SET_GPR_S32(ctx, 3, SRA32(GPR_S32(ctx, 3), 22));                    // 0x177fa8: sra $v1,$v1,22 (vertex D2)
            ctx->f[1] = FPU_ADD_S(ctx->f[1], ctx->f[2]);                        // 0x177fac: add.s $f1,$f1,$f2
            SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), verts));                 // 0x177fb0: addu $v1,$v1,$a2 -> vertex D2
            ctx->f[0] = g.ldf(GPR_U32(ctx, 3) + 0x10);                          // 0x177fb4: lwc1 $f0,0x10($v1)
            ctx->f[2] = 0.0f;                                                   // 0x177fb8: mtc1 $zero,$f2 (+0.0)
            ctx->f[3] = FPU_MUL_S(ctx->f[3], ctx->f[0]);                        // 0x177fbc: mul.s $f3,$f3,$f0
            ctx->f[7] = FPU_ADD_S(ctx->f[7], ctx->f[5]);                        // 0x177fc0: add.s $f7,$f7,$f5
            ctx->fcr31 = FPU_C_OLT_S(ctx->f[1], ctx->f[2]) ? (ctx->fcr31 | 0x800000)
                                                           : (ctx->fcr31 & ~0x800000); // c.lt.s $f1,$f2
            ctx->f[7] = FPU_ADD_S(ctx->f[7], ctx->f[3]);                        // 0x177fcc: bc1t delay: add.s (always)
            if (ctx->fcr31 & 0x800000)                                          // bc1t: first sum < 0 -> cube fully outside
            {
                g.ret();                                                       // 0x177ffc: jr $ra with $v0 = 0 (no delay slot)
                return;
            }
            ctx->fcr31 = FPU_C_OLE_S(ctx->f[2], ctx->f[7]) ? (ctx->fcr31 | 0x800000)
                                                           : (ctx->fcr31 & ~0x800000); // c.le.s $f2,$f7
            if (!(ctx->fcr31 & 0x800000))                                      // bc1fl: sum < 0 -> do not set the bit
            {
                SET_GPR_S32(ctx, 10, GPR_S32(ctx, 10) + 1);                    // 0x177fd8: bc1fl taken delay (likely only)
            }
            else
            {
                SET_GPR_S32(ctx, 2, static_cast<int32_t>(SLL32(GPR_U32(ctx, 11), GPR_U32(ctx, 10) & 0x1f))); // sllv $v0,$t3,$t2
                SET_GPR_U64(ctx, 8, GPR_U64(ctx, 8) | GPR_U64(ctx, 2));        // or $t0,$t0,$v0
                SET_GPR_S32(ctx, 10, GPR_S32(ctx, 10) + 1);                    // addiu $t2 (plain instruction at 0x177fe4)
            }
        }
        SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) + 3);     // label_177fe8: addiu $a3,$a3,3
        const bool more = ((int64_t)GPR_S64(ctx, 10) < (int64_t)(int32_t)6); // slti $v0,$t2,6
        SET_GPR_U64(ctx, 2, more ? 1u : 0u);
        SET_GPR_S32(ctx, 9, GPR_S32(ctx, 9) + 16);    // bnez delay: addiu $t1,$t1,0x10 (plain: both paths)
        if (!more)
            break;
        if (g.backedge(0x177ef8u, 70))
            return;                                   // checkpoint may yield at the loop head
    }
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 8));            // 0x177ff8: daddu $v0,$t0,$zero
    g.ret();                                         // 0x177ffc: jr $ra (no delay slot): return the updated code
}

// bool gamePositionVisible(Point3 *p, float range)
// Two modes. If the flag at gp-0x3F27 is set, test p against one static box
// (kBox) with +/-range on x and y and return visibility. Otherwise scan the
// static player list at kListBase for `count` entries: an entry within range of
// p makes the function visible; a null entry just skips to the next slot. The
// return is always (index != count) computed as sltu 0 < ($v1 ^ $a2), so a hit
// mid-list returns 1 and exhaustion returns 0. Mirrors
// gamePositionVisible__FP6Point3f_0x1cd898 instruction by instruction; the only
// resume point is the loop head 0x1cd920 (generated switch), with live state in
// ctx, so setup is gated on a fresh entry pc.
void gamePositionVisible(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kBox = 0x37ee90;       // static box: lui $v0,0x38 + addiu -0x1170 (sign-extended)
    constexpr uint32_t kListBase = 0x40db70;  // player list: lui 0x41 / addiu -0x7A00 / addiu 0x5570

    if (ctx->pc == 0x1cd898u) // fresh entry only: charge, flag test, count/list setup
    {
        g.charge(63);                                            // eeCharge(63) at entry
        ctx->pc = 0x1cd898u;
        const int32_t flag = g.lds8(GPR_U32(ctx, 28) - 0x3f27); // lb $v0,-0x3F27($gp)
        SET_GPR_S32(ctx, 2, flag);
        if (flag != 0)                                           // beqz not taken: fixed-box test
        {
            const uint32_t p = g.arg(0);                         // $a0: never modified below
            const float range = g.farg(0);                       // $f12: never modified below
            const float px = g.ldf(p + 0);
            const float bx = g.ldf(kBox + 0);
            bool vis = FPU_C_OLE_S(px, FPU_ADD_S(bx, range));   // c.le.s $f2,$f0 (add.s)
            if (vis)
                vis = FPU_C_OLE_S(FPU_SUB_S(bx, range), px);    // c.le.s $f0,$f2 (sub.s)
            if (vis)
            {
                const float py = g.ldf(p + 4);
                const float by = g.ldf(kBox + 4);
                vis = FPU_C_OLE_S(py, FPU_ADD_S(by, range));
                if (vis)
                    vis = FPU_C_OLE_S(FPU_SUB_S(by, range), py);
            }
            // bc1tl at 0x1cd8f0 is always taken on arrival (all four checks passed):
            // delay addiu $v1,$zero,1; fallthrough of a failed check runs daddu $v1,$zero,$zero.
            SET_GPR_S32(ctx, 3, vis ? 1 : 0);
            SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3));                // jr delay: daddu $v0,$v1,$zero
            g.ret();                                             // 0x1cd8f8: jr $ra
            return;
        }
        // flag == 0: beqz taken (its delay lui $v0,0x38 is dead; $v0 is reloaded below).
        SET_GPR_S32(ctx, 6, g.ld32(GPR_U32(ctx, 28) - 0x34b8)); // lw $a2,-0x34B8($gp): count
        SET_GPR_S32(ctx, 3, 0);                                  // blez delay: daddu $v1,$zero,$zero (both paths)
        if (GPR_S64(ctx, 6) <= 0)                                // blez taken -> exhaustion exit
        {
            SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) ^ GPR_U64(ctx, 6)); // label_1cd988: xor $v0,$v1,$a2
            SET_GPR_U64(ctx, 2, (GPR_U64(ctx, 0) < GPR_U64(ctx, 2)) ? 1 : 0); // jr delay: sltu $v0,$zero,$v0
            g.ret();                                             // 0x1cd98c: jr $ra
            return;
        }
        SET_GPR_U64(ctx, 7, GPR_U64(ctx, 6));                   // daddu $a3,$a2,$zero: bound
        SET_GPR_S32(ctx, 5, kListBase);                         // addiu $a1: list base
        SET_GPR_S32(ctx, 2, g.ld32(kListBase));                 // lw $v0,0($a1): first entry
    }

    const float range = g.farg(0);                              // $f12: unmodified by this function
    const uint32_t p = g.arg(0);                                // $a0: unmodified by this function
    for (;;)
    {
        // label_1cd920: beqz $v0 -> label_1cd978; delay addiu $a1,$a1,0x5DB0 runs on BOTH paths.
        const bool nullSlot = (GPR_U64(ctx, 2) == GPR_U64(ctx, 0));
        SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) + 0x5db0);
        if (!nullSlot)
        {
            const uint32_t e = GPR_U32(ctx, 2);
            const float ex = g.ldf(e + 0x10);
            const float px = g.ldf(p + 0);
            bool inBox = FPU_C_OLE_S(px, FPU_ADD_S(ex, range)); // bc1fl chain: each failure skips
            if (inBox)                                           // the entry (delay addiu $v1,$v1,1)
                inBox = FPU_C_OLE_S(FPU_SUB_S(ex, range), px);
            if (inBox)
            {
                const float ey = g.ldf(e + 0x14);
                const float py = g.ldf(p + 4);
                inBox = FPU_C_OLE_S(py, FPU_ADD_S(ey, range));
                if (inBox)
                    inBox = FPU_C_OLE_S(FPU_SUB_S(ey, range), py);
            }
            if (!inBox)
            {
                SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) + 1);       // bc1fl taken-only delay -> loop test
            }
            else
            {
                // bc1t at 0x1cd970 always taken on arrival (all four checks passed): hit.
                SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) ^ GPR_U64(ctx, 6)); // xor $v0,$v1,$a2 (delay)
                SET_GPR_U64(ctx, 2, (GPR_U64(ctx, 0) < GPR_U64(ctx, 2)) ? 1 : 0); // sltu (delay)
                g.ret();                                         // 0x1cd98c: jr $ra
                return;
            }
        }
        else
        {
            SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) + 1);           // label_1cd978: addiu $v1,$v1,1
        }
        // label_1cd97c: slt $v0,$v1,$a3; bnel -> loop (delay lw $v0,0($a1), taken-only).
        if (!((int64_t)GPR_S64(ctx, 3) < (int64_t)GPR_S64(ctx, 7)))
            break;                                              // not taken -> exhaustion exit
        SET_GPR_S32(ctx, 2, g.ld32(GPR_U32(ctx, 5)));           // bnel delay: lw $v0,0($a1)
        if (g.backedge(0x1cd920u, 47))
            return;                                             // checkpoint may yield at the loop head
    }
    // Exhaustion: label_1cd988/1cd98c.
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) ^ GPR_U64(ctx, 6));     // xor $v0,$v1,$a2
    SET_GPR_U64(ctx, 2, (GPR_U64(ctx, 0) < GPR_U64(ctx, 2)) ? 1 : 0); // jr delay: sltu $v0,$zero,$v0
    g.ret();                                                    // 0x1cd98c: jr $ra
}

// int allocDescriptor(ParticleDef *def): finds the first free descriptor slot
// (word == -1) among the 32 words at 0x780280, marks it with 1, stores the index
// at def+4 and copies def+0x10..0x4F to 0x780000+idx*64+0x300..0x33F. Returns 1
// when a slot was taken, 0 when the table is full. Mirrors
// allocDescriptor__FP11ParticleDef_0x1872c0 instruction by instruction; the only
// resume point is the loop head 0x1872e8 (generated switch), with live state in
// ctx, so setup is gated on a fresh entry pc.
void allocDescriptor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kTable = 0x780000;          // lui $t0/$at, 0x78
    constexpr uint32_t kDesc = kTable + 0x280;     // addiu $a2,$t0,0x280: descriptor words

    bool toTail = false;
    if (ctx->pc == 0x1872c0u) // fresh entry only: charge, prologue, first-slot precheck
    {
        g.charge(96);                                            // eeCharge(96) at entry
        ctx->pc = 0x1872c0u;
        SET_GPR_S32(ctx, 8, (int32_t)(0x78u << 16));             // lui $t0,0x78
        SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 0), 0xffffffffu)); // addiu $v1,$zero,-1
        SET_GPR_S32(ctx, 6, ADD32(GPR_U32(ctx, 8), 0x280));      // addiu $a2: descriptor words
        SET_GPR_U64(ctx, 7, GPR_U64(ctx, 4));                    // daddu $a3,$a0,$zero: def
        SET_GPR_S32(ctx, 2, g.ld32(kDesc));                      // lw $v0,0($a2): desc[0]
        SET_GPR_S32(ctx, 5, 0);                                  // beq delay (both paths): daddu $a1,$zero,$zero
        if (GPR_U64(ctx, 2) == GPR_U64(ctx, 3))                  // beq $v0,$v1 taken: desc[0] free
            toTail = true;                                       // -> label_18730c, loop skipped
        else
        {
            SET_GPR_U64(ctx, 3, GPR_U64(ctx, 6));                // daddu $v1,$a2,$zero: &desc[0]
            SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 0), 0xffffffffu)); // addiu $a0,$zero,-1
            SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) + 1);            // addiu $a1,$a1,1: idx = 1
        }
    }
    if (!toTail)
      for (;;) // loop head 0x1872e8 (generated switch resumes here with live ctx)
    {
        const bool more = ((int64_t)GPR_S64(ctx, 5) < (int64_t)(int32_t)32); // slti $v0,$a1,0x20
        SET_GPR_U64(ctx, 2, more ? 1u : 0u);
        SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) + 4); // beqz delay (both paths): addiu $v1,$v1,4
        if (!more)
            break;                                // beqz taken: table scanned -> tail
        SET_GPR_S32(ctx, 2, g.ld32(GPR_U32(ctx, 3))); // lw $v0,0($v1)
        if (GPR_U64(ctx, 2) != GPR_U64(ctx, 4))  // bnel $v0,$a0: slot still used
        {
            SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) + 1); // bnel delay (taken only): addiu $a1,$a1,1
            if (g.backedge(0x1872e8u, 16))
                return;                           // checkpoint may yield at the loop head
            continue;
        }
        break;                                   // free slot found -> tail
    }
    SET_GPR_S32(ctx, 3, 32);                     // label_18730c: addiu $v1,$zero,0x20
    SET_GPR_U64(ctx, 2, 0);                      // beq delay (both paths): daddu $v0,$zero,$zero
    if (GPR_U64(ctx, 5) == GPR_U64(ctx, 3))      // beq $a1,$v1: all 32 slots used
    {
        g.ret();                                 // 0x187438: jr $ra (no delay slot): return 0
        return;
    }
    const uint32_t idx = GPR_U32(ctx, 5);
    const uint32_t def = GPR_U32(ctx, 7);        // $a3: ParticleDef*
    const uint32_t at = kTable + SLL32(idx, 6);  // lui $at,0x78 + addu $at,$at,$a0 ($a0 = idx<<6)
    g.st32(kDesc + SLL32(idx, 2), 1);            // sw $v1,0($v0): desc[idx] = 1
    g.st32(def + 4, idx);                        // sw $a1,4($a3): def->field4 = idx
    SET_GPR_U64(ctx, 2, 1);                      // addiu $v0,$zero,1: the return value
    // Copy block (0x187338-0x187434), generated order: four ldl/ldr pairs into
    // $v1/$a1/$a2/$t0, four sdl/sdr pairs out, then the same for the second
    // half. A pair at X+7/X composes to one contiguous 8-byte move at X for any
    // alignment (matMul precedent), and every destination byte is written, so
    // plain locals stand in for the registers.
    for (int group = 0; group < 2; ++group)
    {
        uint64_t q[4];
        for (int i = 0; i < 4; ++i)
            q[i] = READ64(def + 0x10 + group * 0x20 + i * 8);
        for (int i = 0; i < 4; ++i)
            WRITE64(at + 0x300 + group * 0x20 + i * 8, q[i]);
    }
    g.ret();                                     // 0x187438: jr $ra (no delay slot): return 1
}

// void worldReset(_worldHeader *hdr): zero-fill the header's string table (hdr+0x38,
// hdr+0x30 bytes per entry, hdr+0x34 entries), clear flag words in the hdr+0x24 entry
// array (stride 0x3C), recopy subtable slots (hdr+0x54 base, stride 0x1C) into the
// hdr+0x24 array at 60-byte stride, clear 64 0x30-byte blocks at 0x6EBB44, then store
// render constants to gp-0x38xx globals. Mirrors worldReset__FP12_worldHeader_0x17c448
// instruction by instruction; resume pcs 0x17c460/0x17c478/0x17c4b8/0x17c518/0x17c540/
// 0x17c640 skip the entry charge like the switch. Plain-branch (blez/bnez/beqz/bgez)
// delay slots run on both paths; blezl/bnel delays only when taken. The beqz at
// 0x17c4d8 has no delay-slot instruction in the generated code and is mirrored as such.
void worldReset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    switch (ctx->pc)
    {
    case 0x17c460u:
        goto label_17c460;
    case 0x17c478u:
        goto label_17c478;
    case 0x17c4b8u:
        goto label_17c4b8;
    case 0x17c518u:
        goto label_17c518;
    case 0x17c540u:
        goto label_17c540;
    case 0x17c640u:
        goto label_17c640;
    default:
        break;
    }
    g.charge(153);
    SET_GPR_U64(ctx, 8, GPR_U64(ctx, 4));                          // daddu $t0,$a0,$zero: hdr
    SET_GPR_U64(ctx, 9, 0);                                        // daddu $t1,$zero,$zero
    SET_GPR_S32(ctx, 6, g.ld32(ADD32(GPR_U32(ctx, 8), 0x34)));     // lw $a2,0x34($t0): string count
    // 0x17c454 blez $a2: delay lw $a1,0x30($t0) runs on both paths
    SET_GPR_S32(ctx, 5, g.ld32(ADD32(GPR_U32(ctx, 8), 0x30)));     // lw $a1,0x30($t0): bytes per string
    if (GPR_S64(ctx, 6) <= 0)
        goto label_17c4a4;
    SET_GPR_U64(ctx, 7, 0);                                        // daddu $a3,$zero,$zero
label_17c460:
    // 0x17c460 blezl $a1 (likely): delay addiu $t1,$t1,1 only when taken
    if (GPR_S64(ctx, 5) <= 0)
    {
        SET_GPR_S32(ctx, 9, ADD32(GPR_U32(ctx, 9), 1));
        goto label_17c498;
    }
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 8), 0x38)));     // lw $v1,0x38($t0): table base
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 7), 2));                // sll $v0,$a3,2
    SET_GPR_U64(ctx, 4, GPR_U64(ctx, 5));                          // daddu $a0,$a1,$zero
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 3)));  // addu $v1,$v0,$v1
label_17c478:                                                      // zero-fill loop over $a0 bytes
    SET_GPR_ZE32(ctx, 2, g.ld8(ADD32(GPR_U32(ctx, 3), 0)));        // lbu $v0,0($v1)
    SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 4), 4294967295));       // addiu $a0,$a0,-1
    g.st32(ADD32(GPR_U32(ctx, 3), 0), GPR_U32(ctx, 2));            // sw $v0,0($v1)
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), 4));                // bnez delay: addiu $v1,$v1,4, both paths
    if (GPR_U64(ctx, 4) != 0)
    {
        if (g.backedge(0x17c478u, 16u))
            return;
        goto label_17c478;
    }
    SET_GPR_S32(ctx, 9, ADD32(GPR_U32(ctx, 9), 1));                // addiu $t1,$t1,1
label_17c498:
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 9) < (int64_t)GPR_S64(ctx, 6)) ? 1 : 0); // slt $v0,$t1,$a2
    SET_GPR_S32(ctx, 7, ADD32(GPR_U32(ctx, 7), GPR_U32(ctx, 5)));  // bnez delay: addu $a3,$a3,$a1, both paths
    if (GPR_U64(ctx, 2) != 0)
    {
        if (g.backedge(0x17c460u, 3u))
            return;
        goto label_17c460;
    }
label_17c4a4:
    SET_GPR_S32(ctx, 6, g.ld32(ADD32(GPR_U32(ctx, 8), 0)));        // lw $a2,0($t0): entry count
    SET_GPR_U64(ctx, 9, 0);                                        // blez delay: daddu $t1,$zero,$zero, both paths
    if (GPR_S64(ctx, 6) <= 0)
        goto label_17c504;
    SET_GPR_U64(ctx, 7, 0);                                        // daddu $a3,$zero,$zero
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 8), 0x24)));     // lw $v0,0x24($t0): array base
label_17c4b8:                                                      // entry loop, stride 0x3C in $a3
    SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 7)));  // addu $a0,$v0,$a3: entry
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 4), 0x24)));     // lw $v0,0x24($a0): flags word
    SET_GPR_U64(ctx, 5, GPR_U64(ctx, 2) & (uint64_t)(uint16_t)2048); // andi $a1,$v0,0x800
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) & (uint64_t)(uint16_t)128);  // andi $v0,$v0,0x80
    SET_GPR_S32(ctx, 7, ADD32(GPR_U32(ctx, 7), 60));               // beqz delay: addiu $a3,$a3,0x3C, both paths
    if (GPR_U64(ctx, 2) == 0)
        goto label_17c4e8;
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 4), 0)));        // lw $v1,0($a0)
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 3), 8)));        // lw $v0,8($v1)
    if (GPR_U64(ctx, 2) == 0)                                      // beqz $v0: no delay-slot op generated
        goto label_17c4e8;
    g.st32(ADD32(GPR_U32(ctx, 2), 0x12A0), 0);                     // sw $zero,0x12A0($v0)
    g.st32(ADD32(GPR_U32(ctx, 3), 8), 0);                          // sw $zero,8($v1)
label_17c4e8:
    SET_GPR_S32(ctx, 9, ADD32(GPR_U32(ctx, 9), 1));                // beqz delay: addiu $t1,$t1,1, both paths
    if (GPR_U64(ctx, 5) == 0)                                      // beqz $a1
        goto label_17c4f8;
    g.st32(ADD32(GPR_U32(ctx, 4), 4), 0);                          // sw $zero,4($a0)
    SET_GPR_S32(ctx, 6, g.ld32(ADD32(GPR_U32(ctx, 8), 0)));        // lw $a2,0($t0): reload count
label_17c4f8:
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 9) < (int64_t)GPR_S64(ctx, 6)) ? 1 : 0); // slt $v0,$t1,$a2
    if (GPR_U64(ctx, 2) != 0)                                      // bnel $v0,$zero (likely): delay only when taken
    {
        SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 8), 0x24))); // delay: lw $v0,0x24($t0)
        if (g.backedge(0x17c4b8u, 19u))
            return;
        goto label_17c4b8;
    }
label_17c504:
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 8), 0x50)));     // lw $a0,0x50($t0): subtable count
    SET_GPR_U64(ctx, 11, 0);                                       // blez delay: daddu $t3,$zero,$zero, both paths
    if (GPR_S64(ctx, 4) <= 0)
        goto label_17c630;
    SET_GPR_S32(ctx, 13, ADD32(GPR_U32(ctx, 0), 4294967294));      // addiu $t5,$zero,-2
    SET_GPR_U64(ctx, 10, 0);                                       // daddu $t2,$zero,$zero
label_17c518:                                                      // outer loop, stride 0x1C in $t2
    SET_GPR_S32(ctx, 2, g.ld32(ADD32(GPR_U32(ctx, 8), 0x54)));     // lw $v0,0x54($t0): subtable base
    SET_GPR_U64(ctx, 9, 0);                                        // daddu $t1,$zero,$zero
    SET_GPR_S32(ctx, 7, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 10))); // addu $a3,$v0,$t2: subtable entry
    SET_GPR_ZE32(ctx, 3, g.ld16(ADD32(GPR_U32(ctx, 7), 6)));       // lhu $v1,6($a3)
    SET_GPR_S32(ctx, 2, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 7), 4)));// lh $v0,4($a3): slot count
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) & GPR_U64(ctx, 13));       // and $v1,$v1,$t5
    g.st16(ADD32(GPR_U32(ctx, 7), 6), GPR_U32(ctx, 3));            // blez delay: sh $v1,6($a3), both paths
    if (GPR_S64(ctx, 2) <= 0)
        goto label_17c620;
    SET_GPR_S32(ctx, 12, ADD32(GPR_U32(ctx, 0), 4294967293));      // addiu $t4,$zero,-3
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 7), 0)));        // lw $v1,0($a3): slot index base
label_17c540:                                                      // inner loop: slot copies into the hdr+0x24 array
    SET_GPR_S32(ctx, 5, g.ld32(ADD32(GPR_U32(ctx, 8), 0x24)));     // lw $a1,0x24($t0): array base
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 9)));  // addu $v1,$v1,$t1
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 7), 8)));        // lw $a0,8($a3)
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 3), 4));                // sll $v0,$v1,4
    SET_GPR_ZE32(ctx, 6, g.ld16(ADD32(GPR_U32(ctx, 7), 0x14)));    // lhu $a2,0x14($a3)
    SET_GPR_S32(ctx, 2, SUB32(GPR_U32(ctx, 2), GPR_U32(ctx, 3)));  // subu $v0,$v0,$v1: v1*15
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                // sll $v0,$v0,2: v1*60
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 5)));  // addu $v0,$v0,$a1: slot
    g.st32(ADD32(GPR_U32(ctx, 2), 0x28), GPR_U32(ctx, 4));         // sw $a0,0x28($v0)
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 7), 0)));        // lw $v1,0($a3)
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 7), 0xC)));      // lw $a0,0xC($a3)
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 9)));  // addu $v1,$v1,$t1
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 3), 4));                // sll $v0,$v1,4
    SET_GPR_S32(ctx, 2, SUB32(GPR_U32(ctx, 2), GPR_U32(ctx, 3)));  // subu: v1*15
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                // sll: v1*60
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 5)));  // addu $v0,$v0,$a1
    g.st32(ADD32(GPR_U32(ctx, 2), 0x2C), GPR_U32(ctx, 4));         // sw $a0,0x2C($v0)
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 7), 0)));        // lw $v1,0($a3)
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 7), 0x10)));     // lw $a0,0x10($a3)
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 9)));  // addu $v1,$v1,$t1
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 3), 4));                // sll $v0,$v1,4
    SET_GPR_S32(ctx, 2, SUB32(GPR_U32(ctx, 2), GPR_U32(ctx, 3)));  // subu: v1*15
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                // sll: v1*60
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 5)));  // addu $v0,$v0,$a1
    g.st32(ADD32(GPR_U32(ctx, 2), 0x30), GPR_U32(ctx, 4));         // sw $a0,0x30($v0)
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 7), 0)));        // lw $v1,0($a3)
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 9)));  // addu $v1,$v1,$t1
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 3), 4));                // sll $v0,$v1,4
    SET_GPR_S32(ctx, 2, SUB32(GPR_U32(ctx, 2), GPR_U32(ctx, 3)));  // subu: v1*15
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                // sll: v1*60
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 5)));  // addu $v0,$v0,$a1
    g.st16(ADD32(GPR_U32(ctx, 2), 0x36), GPR_U32(ctx, 6));         // sh $a2,0x36($v0)
    SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 7), 0)));        // lw $v1,0($a3)
    SET_GPR_S32(ctx, 5, g.ld32(ADD32(GPR_U32(ctx, 8), 0x24)));     // lw $a1,0x24($t0): array base again
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 9)));  // addu $v1,$v1,$t1
    SET_GPR_S32(ctx, 9, ADD32(GPR_U32(ctx, 9), 1));                // addiu $t1,$t1,1 (after the addu)
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 3), 4));                // sll $v0,$v1,4
    SET_GPR_ZE32(ctx, 4, g.ld16(ADD32(GPR_U32(ctx, 7), 0x16)));    // lhu $a0,0x16($a3)
    SET_GPR_S32(ctx, 2, SUB32(GPR_U32(ctx, 2), GPR_U32(ctx, 3)));  // subu: v1*15
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                // sll: v1*60
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 5)));  // addu $v0,$v0,$a1
    g.st16(ADD32(GPR_U32(ctx, 2), 0x38), GPR_U32(ctx, 4));         // sh $a0,0x38($v0)
    SET_GPR_S32(ctx, 3, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 7), 0x18)));// lh $v1,0x18($a3)
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 8), 0x20)));     // lw $a0,0x20($t0): second base
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 3), 3));                // sll $v0,$v1,3
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 3)));  // addu $v0,$v0,$v1: v1*9
    SET_GPR_S32(ctx, 2, SLL32(GPR_U32(ctx, 2), 2));                // sll $v0,$v0,2: v1*36
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 4)));  // addu $v0,$v0,$a0: slot2
    SET_GPR_ZE32(ctx, 3, g.ld16(ADD32(GPR_U32(ctx, 2), 0x10)));    // lhu $v1,0x10($v0)
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) & GPR_U64(ctx, 12));       // and $v1,$v1,$t4
    g.st16(ADD32(GPR_U32(ctx, 2), 0x10), GPR_U32(ctx, 3));         // sh $v1,0x10($v0)
    SET_GPR_S32(ctx, 4, (int16_t)g.ld16(ADD32(GPR_U32(ctx, 7), 4)));// lh $a0,4($a3): slot count again
    SET_GPR_U64(ctx, 4, ((int64_t)GPR_S64(ctx, 9) < (int64_t)GPR_S64(ctx, 4)) ? 1 : 0); // slt $a0,$t1,$a0
    if (GPR_U64(ctx, 4) != 0)                                      // bnel $a0,$zero (likely): delay only when taken
    {
        SET_GPR_S32(ctx, 3, g.ld32(ADD32(GPR_U32(ctx, 7), 0)));    // delay: lw $v1,0($a3)
        if (g.backedge(0x17c540u, 67u))
            return;
        goto label_17c540;
    }
    SET_GPR_S32(ctx, 4, g.ld32(ADD32(GPR_U32(ctx, 8), 0x50)));     // lw $a0,0x50($t0): reload count
label_17c620:
    SET_GPR_S32(ctx, 11, ADD32(GPR_U32(ctx, 11), 1));              // addiu $t3,$t3,1
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 11) < (int64_t)GPR_S64(ctx, 4)) ? 1 : 0); // slt $v0,$t3,$a0
    SET_GPR_S32(ctx, 10, ADD32(GPR_U32(ctx, 10), 28));             // bnez delay: addiu $t2,$t2,0x1C, both paths
    if (GPR_U64(ctx, 2) != 0)
    {
        if (g.backedge(0x17c518u, 4u))
            return;
        goto label_17c518;
    }
label_17c630:
    SET_GPR_S32(ctx, 2, (int32_t)((uint32_t)111 << 16));           // lui $v0,0x6F
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 0), 63));               // addiu $v1,$zero,0x3F
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), 4294949696));       // addiu $v0,$v0,-0x44C0: 0x6EBB40
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), 4));                // addiu $v0,$v0,4: 0x6EBB44
label_17c640:                                                      // clear 64 blocks of 0x30 bytes
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), 4294967295));       // addiu $v1,$v1,-1
    g.st32(ADD32(GPR_U32(ctx, 2), 0x24), 0);                       // sw $zero,0x24($v0)
    g.st8(ADD32(GPR_U32(ctx, 2), 0), 0);                           // sb $zero,0($v0)
    SET_GPR_S32(ctx, 2, ADD32(GPR_U32(ctx, 2), 48));               // bgez delay: addiu $v0,$v0,0x30, both paths
    if (GPR_S64(ctx, 3) >= 0)
    {
        if (g.backedge(0x17c640u, 10u))
            return;
        goto label_17c640;
    }
    SET_GPR_S32(ctx, 1, (int32_t)((uint32_t)15552 << 16));         // lui $at,0x3CC0
    { uint32_t bits = GPR_U32(ctx, 1); std::memcpy(&ctx->f[2], &bits, sizeof(bits)); } // mtc1 $at,$f2
    SET_GPR_S32(ctx, 2, (int32_t)((uint32_t)128 << 16));           // lui $v0,0x80
    SET_GPR_S32(ctx, 1, (int32_t)((uint32_t)16932 << 16));         // lui $at,0x4224
    { uint32_t bits = GPR_U32(ctx, 1); std::memcpy(&ctx->f[1], &bits, sizeof(bits)); } // mtc1 $at,$f1
    SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 0), 6));                // addiu $a0,$zero,6
    SET_GPR_S32(ctx, 1, (int32_t)((uint32_t)16512 << 16));         // lui $at,0x4080
    { uint32_t bits = GPR_U32(ctx, 1); std::memcpy(&ctx->f[0], &bits, sizeof(bits)); } // mtc1 $at,$f0
    SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 0), 98));               // addiu $v1,$zero,0x62
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) | (uint64_t)(uint16_t)32896); // ori $v0,$v0,0x8080: 0x80808000
    g.stf(ADD32(GPR_U32(ctx, 28), 4294952812), ctx->f[2]);         // swc1 $f2,-0x3894($gp)
    g.stf(ADD32(GPR_U32(ctx, 28), 4294952780), ctx->f[1]);         // swc1 $f1,-0x38B4($gp)
    g.stf(ADD32(GPR_U32(ctx, 28), 4294952784), ctx->f[0]);         // swc1 $f0,-0x38B0($gp)
    g.st32(ADD32(GPR_U32(ctx, 28), 4294952788), GPR_U32(ctx, 4));  // sw $a0,-0x38AC($gp)
    g.st32(ADD32(GPR_U32(ctx, 28), 4294952796), GPR_U32(ctx, 3));  // sw $v1,-0x38A4($gp)
    g.st32(ADD32(GPR_U32(ctx, 28), 4294952804), GPR_U32(ctx, 2));  // sw $v0,-0x389C($gp)
    g.st32(ADD32(GPR_U32(ctx, 28), 4294952816), 0);                // sw $zero,-0x3890($gp)
    g.st32(ADD32(GPR_U32(ctx, 28), 4294952800), 0);                // sw $zero,-0x38A0($gp)
    g.st32(ADD32(GPR_U32(ctx, 28), 4294952808), 0);                // jr delay: sw $zero,-0x3898($gp)
    g.ret();                                                       // 0x17c6a4: jr $ra
}

// worldTransformFrustum(Matrix34 *m): 0x177a48-0x177ecc. Mechanical conversion of the
// generated code (replay-verified); game-level semantics not independently verified.
// Entry charge 289. Four loop passes, checkpoint heads and backedge charges:
//   head 0x177ba8 / 136 (backedge from 0x177c78 bnez $v0),
//   head 0x177cf8 / 51  (from 0x177d54),
//   head 0x177d78 / 47  (from 0x177e14),
//   head 0x177e60 / 38  (from 0x177ebc bgez $t0).
// Branches at 0x177d08/0x177d20/0x177d40/0x177e70/0x177e88/0x177ea8 test the FPU
// condition flag fcr31 & 0x800000. Returns via jr $ra at 0x177ec4 (delay: addiu $sp).
void worldTransformFrustum(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};

    switch (ctx->pc) {
        case 0x177ba8u: goto label_177ba8;
        case 0x177cf8u: goto label_177cf8;
        case 0x177d78u: goto label_177d78;
        case 0x177e60u: goto label_177e60;
        default: break;
    }

    g.charge(289);

    // 0x177a48: 0x80382d  daddu       $a3, $a0, $zero
    SET_GPR_U64(ctx, 7, (uint64_t)GPR_U64(ctx, 4) + (uint64_t)GPR_U64(ctx, 0));
    // 0x177a4c: 0x9384c744  lbu         $a0, -0x38BC($gp)
    SET_GPR_ZE32(ctx, 4, (uint8_t)READ8(ADD32(GPR_U32(ctx, 28), 4294952772)));
    // 0x177a50: 0xc4e00024  lwc1        $f0, 0x24($a3)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 7), 36));
    // 0x177a54: 0x27bdffc0  addiu       $sp, $sp, -0x40
    SET_GPR_S32(ctx, 29, (int32_t)ADD32(GPR_U32(ctx, 29), 4294967232));
    // 0x177a58: 0xc4e70028  lwc1        $f7, 0x28($a3)
    ctx->f[7] = g.ldf(ADD32(GPR_U32(ctx, 7), 40));
    // 0x177a5c: 0x3c02006f  lui         $v0, 0x6F
    SET_GPR_S32(ctx, 2, (int32_t)((uint32_t)111 << 16));
    // 0x177a60: 0x46000007  neg.s       $f0, $f0
    ctx->f[0] = FPU_NEG_S(ctx->f[0]);
    // 0x177a64: 0xc4e1002c  lwc1        $f1, 0x2C($a3)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 7), 44));
    // 0x177a68: 0xc4ec0000  lwc1        $f12, 0x0($a3)
    ctx->f[12] = g.ldf(ADD32(GPR_U32(ctx, 7), 0));
    // 0x177a6c: 0x460039c7  neg.s       $f7, $f7
    ctx->f[7] = FPU_NEG_S(ctx->f[7]);
    // 0x177a70: 0xc4eb0004  lwc1        $f11, 0x4($a3)
    ctx->f[11] = g.ldf(ADD32(GPR_U32(ctx, 7), 4));
    // 0x177a74: 0x46000847  neg.s       $f1, $f1
    ctx->f[1] = FPU_NEG_S(ctx->f[1]);
    // 0x177a78: 0xc4e8000c  lwc1        $f8, 0xC($a3)
    ctx->f[8] = g.ldf(ADD32(GPR_U32(ctx, 7), 12));
    // 0x177a7c: 0x244ab9b0  addiu       $t2, $v0, -0x4650
    SET_GPR_S32(ctx, 10, (int32_t)ADD32(GPR_U32(ctx, 2), 4294949296));
    // 0x177a80: 0xe7a00010  swc1        $f0, 0x10($sp)
    g.stf(ADD32(GPR_U32(ctx, 29), 16), ctx->f[0]);
    // 0x177a84: 0x27af0020  addiu       $t7, $sp, 0x20
    SET_GPR_S32(ctx, 15, (int32_t)ADD32(GPR_U32(ctx, 29), 32));
    // 0x177a88: 0x460b3a42  mul.s       $f9, $f7, $f11
    ctx->f[9] = FPU_MUL_S(ctx->f[7], ctx->f[11]);
    // 0x177a8c: 0x27ae0030  addiu       $t6, $sp, 0x30
    SET_GPR_S32(ctx, 14, (int32_t)ADD32(GPR_U32(ctx, 29), 48));
    // 0x177a90: 0xc4e40010  lwc1        $f4, 0x10($a3)
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 7), 16));
    // 0x177a94: 0x46080202  mul.s       $f8, $f0, $f8
    ctx->f[8] = FPU_MUL_S(ctx->f[0], ctx->f[8]);
    // 0x177a98: 0xc4e50018  lwc1        $f5, 0x18($a3)
    ctx->f[5] = g.ldf(ADD32(GPR_U32(ctx, 7), 24));
    // 0x177a9c: 0x254d000c  addiu       $t5, $t2, 0xC
    SET_GPR_S32(ctx, 13, (int32_t)ADD32(GPR_U32(ctx, 10), 12));
    // 0x177aa0: 0xc4e3001c  lwc1        $f3, 0x1C($a3)
    ctx->f[3] = g.ldf(ADD32(GPR_U32(ctx, 7), 28));
    // 0x177aa4: 0x46043902  mul.s       $f4, $f7, $f4
    ctx->f[4] = FPU_MUL_S(ctx->f[7], ctx->f[4]);
    // 0x177aa8: 0x46050142  mul.s       $f5, $f0, $f5
    ctx->f[5] = FPU_MUL_S(ctx->f[0], ctx->f[5]);
    // 0x177aac: 0xc4ea0008  lwc1        $f10, 0x8($a3)
    ctx->f[10] = g.ldf(ADD32(GPR_U32(ctx, 7), 8));
    // 0x177ab0: 0x460338c2  mul.s       $f3, $f7, $f3
    ctx->f[3] = FPU_MUL_S(ctx->f[7], ctx->f[3]);
    // 0x177ab4: 0xc4e60014  lwc1        $f6, 0x14($a3)
    ctx->f[6] = g.ldf(ADD32(GPR_U32(ctx, 7), 20));
    // 0x177ab8: 0x460c0002  mul.s       $f0, $f0, $f12
    ctx->f[0] = FPU_MUL_S(ctx->f[0], ctx->f[12]);
    // 0x177abc: 0xc4e20020  lwc1        $f2, 0x20($a3)
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 7), 32));
    // 0x177ac0: 0x46060982  mul.s       $f6, $f1, $f6
    ctx->f[6] = FPU_MUL_S(ctx->f[1], ctx->f[6]);
    // 0x177ac4: 0xe7a10018  swc1        $f1, 0x18($sp)
    g.stf(ADD32(GPR_U32(ctx, 29), 24), ctx->f[1]);
    // 0x177ac8: 0x46020882  mul.s       $f2, $f1, $f2
    ctx->f[2] = FPU_MUL_S(ctx->f[1], ctx->f[2]);
    // 0x177acc: 0xe7a70014  swc1        $f7, 0x14($sp)
    g.stf(ADD32(GPR_U32(ctx, 29), 20), ctx->f[7]);
    // 0x177ad0: 0x46044200  add.s       $f8, $f8, $f4
    ctx->f[8] = FPU_ADD_S(ctx->f[8], ctx->f[4]);
    // 0x177ad4: 0x8383c744  lb          $v1, -0x38BC($gp)
    SET_GPR_S32(ctx, 3, (int8_t)READ8(ADD32(GPR_U32(ctx, 28), 4294952772)));
    // 0x177ad8: 0x46032940  add.s       $f5, $f5, $f3
    ctx->f[5] = FPU_ADD_S(ctx->f[5], ctx->f[3]);
    // 0x177adc: 0x46090000  add.s       $f0, $f0, $f9
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[9]);
    // 0x177ae0: 0x460a0842  mul.s       $f1, $f1, $f10
    ctx->f[1] = FPU_MUL_S(ctx->f[1], ctx->f[10]);
    // 0x177ae4: 0x46064200  add.s       $f8, $f8, $f6
    ctx->f[8] = FPU_ADD_S(ctx->f[8], ctx->f[6]);
    // 0x177ae8: 0x460229c0  add.s       $f7, $f5, $f2
    ctx->f[7] = FPU_ADD_S(ctx->f[5], ctx->f[2]);
    // 0x177aec: 0x46010180  add.s       $f6, $f0, $f1
    ctx->f[6] = FPU_ADD_S(ctx->f[0], ctx->f[1]);
    // 0x177af0: 0xe7a80004  swc1        $f8, 0x4($sp)
    g.stf(ADD32(GPR_U32(ctx, 29), 4), ctx->f[8]);
    // 0x177af4: 0xe7a70008  swc1        $f7, 0x8($sp)
    g.stf(ADD32(GPR_U32(ctx, 29), 8), ctx->f[7]);
    // 0x177af8: 0xe7a60000  swc1        $f6, 0x0($sp)
    g.stf(ADD32(GPR_U32(ctx, 29), 0), ctx->f[6]);
    // 0x177afc: 0x69420007  ldl         $v0, 0x7($t2)
    { uint32_t addr = ADD32(GPR_U32(ctx, 10), 7); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint64_t mem = READ64(aligned_addr); uint32_t shift = (7u - offset) << 3; uint64_t keepMask = (shift == 0) ? 0ull : ((1ull << shift) - 1ull); SET_GPR_U64(ctx, 2, (GPR_U64(ctx, 2) & keepMask) | (mem << shift)); }
    // 0x177b00: 0x6d420000  ldr         $v0, 0x0($t2)
    { uint32_t addr = ADD32(GPR_U32(ctx, 10), 0); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint64_t mem = READ64(aligned_addr); uint32_t shift = offset << 3; uint64_t keepMask = (offset == 0) ? 0ull : (0xFFFFFFFFFFFFFFFFull << ((8u - offset) << 3)); SET_GPR_U64(ctx, 2, (GPR_U64(ctx, 2) & keepMask) | (mem >> shift)); }
    // 0x177b04: 0x8d450008  lw          $a1, 0x8($t2)
    SET_GPR_S32(ctx, 5, (int32_t)FAST_READ32(0x6EB9B8u));
    // 0x177b08: 0xb1e20007  sdl         $v0, 0x7($t7)
    { uint32_t addr = ADD32(GPR_U32(ctx, 15), 7); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint32_t shift = (7u - offset) << 3; uint64_t mask = 0xFFFFFFFFFFFFFFFFull >> shift; uint64_t old_data = READ64(aligned_addr); uint64_t val = GPR_U64(ctx, 2); uint64_t new_data = (old_data & ~mask) | ((val >> shift) & mask); WRITE64(aligned_addr, new_data); }
    // 0x177b0c: 0xb5e20000  sdr         $v0, 0x0($t7)
    { uint32_t addr = ADD32(GPR_U32(ctx, 15), 0); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint32_t shift = offset << 3; uint64_t mask = 0xFFFFFFFFFFFFFFFFull << shift; uint64_t old_data = READ64(aligned_addr); uint64_t val = GPR_U64(ctx, 2); uint64_t new_data = (old_data & ~mask) | ((val << shift) & mask); WRITE64(aligned_addr, new_data); }
    // 0x177b10: 0xade50008  sw          $a1, 0x8($t7)
    WRITE32(ADD32(GPR_U32(ctx, 15), 8), GPR_U32(ctx, 5));
    // 0x177b14: 0x69a20007  ldl         $v0, 0x7($t5)
    { uint32_t addr = ADD32(GPR_U32(ctx, 13), 7); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint64_t mem = READ64(aligned_addr); uint32_t shift = (7u - offset) << 3; uint64_t keepMask = (shift == 0) ? 0ull : ((1ull << shift) - 1ull); SET_GPR_U64(ctx, 2, (GPR_U64(ctx, 2) & keepMask) | (mem << shift)); }
    // 0x177b18: 0x6da20000  ldr         $v0, 0x0($t5)
    { uint32_t addr = ADD32(GPR_U32(ctx, 13), 0); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint64_t mem = READ64(aligned_addr); uint32_t shift = offset << 3; uint64_t keepMask = (offset == 0) ? 0ull : (0xFFFFFFFFFFFFFFFFull << ((8u - offset) << 3)); SET_GPR_U64(ctx, 2, (GPR_U64(ctx, 2) & keepMask) | (mem >> shift)); }
    // 0x177b1c: 0x8da50008  lw          $a1, 0x8($t5)
    SET_GPR_S32(ctx, 5, (int32_t)FAST_READ32(0x6EB9C4u));
    // 0x177b20: 0xb1c20007  sdl         $v0, 0x7($t6)
    { uint32_t addr = ADD32(GPR_U32(ctx, 14), 7); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint32_t shift = (7u - offset) << 3; uint64_t mask = 0xFFFFFFFFFFFFFFFFull >> shift; uint64_t old_data = READ64(aligned_addr); uint64_t val = GPR_U64(ctx, 2); uint64_t new_data = (old_data & ~mask) | ((val >> shift) & mask); WRITE64(aligned_addr, new_data); }
    // 0x177b24: 0xb5c20000  sdr         $v0, 0x0($t6)
    { uint32_t addr = ADD32(GPR_U32(ctx, 14), 0); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint32_t shift = offset << 3; uint64_t mask = 0xFFFFFFFFFFFFFFFFull << shift; uint64_t old_data = READ64(aligned_addr); uint64_t val = GPR_U64(ctx, 2); uint64_t new_data = (old_data & ~mask) | ((val << shift) & mask); WRITE64(aligned_addr, new_data); }
    // 0x177b28: 0x10600018  beqz        $v1, . + 4 + (0x18 << 2)
    {
        const bool branch_taken_0x177b28 = (GPR_U64(ctx, 3) == GPR_U64(ctx, 0));
        // 0x177b2c: 0xadc50008  sw          $a1, 0x8($t6) (Delay Slot)
        WRITE32(ADD32(GPR_U32(ctx, 14), 8), GPR_U32(ctx, 5));
        if (branch_taken_0x177b28) {
            goto label_177b8c;
        }
    }
    // 0x177b30: 0x24020001  addiu       $v0, $zero, 0x1
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 0), 1));
    // 0x177b34: 0x10620003  beq         $v1, $v0, . + 4 + (0x3 << 2)
    {
        const bool branch_taken_0x177b34 = (GPR_U64(ctx, 3) == GPR_U64(ctx, 2));
        // 0x177b38: 0x24020003  addiu       $v0, $zero, 0x3 (Delay Slot)
        SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 0), 3));
        if (branch_taken_0x177b34) {
            goto label_177b44;
        }
    }
    // 0x177b3c: 0x14620007  bne         $v1, $v0, . + 4 + (0x7 << 2)
    {
        const bool branch_taken_0x177b3c = (GPR_U64(ctx, 3) != GPR_U64(ctx, 2));
        // 0x177b40: 0x2482fffe  addiu       $v0, $a0, -0x2 (Delay Slot)
        SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 4), 4294967294));
        if (branch_taken_0x177b3c) {
            goto label_177b5c;
        }
    }
label_177b44:
    // 0x177b44: 0x3c013f80  lui         $at, 0x3F80
    SET_GPR_S32(ctx, 1, (int32_t)((uint32_t)16256 << 16));
    // 0x177b48: 0x44810000  mtc1        $at, $f0
    { uint32_t bits = GPR_U32(ctx, 1); std::memcpy(&ctx->f[0], &bits, sizeof(bits)); }
    // 0x177b4c: 0xad400004  sw          $zero, 0x4($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 4), GPR_U32(ctx, 0));
    // 0x177b50: 0xe5400000  swc1        $f0, 0x0($t2)
    g.stf(ADD32(GPR_U32(ctx, 10), 0), ctx->f[0]);
    // 0x177b54: 0xad400008  sw          $zero, 0x8($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 8), GPR_U32(ctx, 0));
    // 0x177b58: 0x2482fffe  addiu       $v0, $a0, -0x2
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 4), 4294967294));
label_177b5c:
    // 0x177b5c: 0x304200ff  andi        $v0, $v0, 0xFF
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) & (uint64_t)(uint16_t)255);
    // 0x177b60: 0x2c420002  sltiu       $v0, $v0, 0x2
    SET_GPR_U64(ctx, 2, ((uint64_t)GPR_U64(ctx, 2) < (uint64_t)(int64_t)(int32_t)2) ? 1 : 0);
    // 0x177b64: 0x50400007  beql        $v0, $zero, . + 4 + (0x7 << 2)
    {
        const bool branch_taken_0x177b64 = (GPR_U64(ctx, 2) == GPR_U64(ctx, 0));
        if (branch_taken_0x177b64) {
            // 0x177b68: 0xc4ec0000  lwc1        $f12, 0x0($a3) (Delay Slot)
            ctx->f[12] = g.ldf(ADD32(GPR_U32(ctx, 7), 0));
            goto label_177b84;
        }
    }
    // 0x177b6c: 0x3c01bf80  lui         $at, 0xBF80
    SET_GPR_S32(ctx, 1, (int32_t)((uint32_t)49024 << 16));
    // 0x177b70: 0x44810000  mtc1        $at, $f0
    { uint32_t bits = GPR_U32(ctx, 1); std::memcpy(&ctx->f[0], &bits, sizeof(bits)); }
    // 0x177b74: 0xad400010  sw          $zero, 0x10($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 16), GPR_U32(ctx, 0));
    // 0x177b78: 0xe540000c  swc1        $f0, 0xC($t2)
    g.stf(ADD32(GPR_U32(ctx, 10), 12), ctx->f[0]);
    // 0x177b7c: 0xad400014  sw          $zero, 0x14($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 20), GPR_U32(ctx, 0));
    // 0x177b80: 0xc4ec0000  lwc1        $f12, 0x0($a3)
    ctx->f[12] = g.ldf(ADD32(GPR_U32(ctx, 7), 0));
label_177b84:
    // 0x177b84: 0xc4eb0004  lwc1        $f11, 0x4($a3)
    ctx->f[11] = g.ldf(ADD32(GPR_U32(ctx, 7), 4));
    // 0x177b88: 0xc4ea0008  lwc1        $f10, 0x8($a3)
    ctx->f[10] = g.ldf(ADD32(GPR_U32(ctx, 7), 8));
label_177b8c:
    // 0x177b8c: 0x402d  daddu       $t0, $zero, $zero
    SET_GPR_U64(ctx, 8, (uint64_t)GPR_U64(ctx, 0) + (uint64_t)GPR_U64(ctx, 0));
    // 0x177b90: 0x3c0b0038  lui         $t3, 0x38
    SET_GPR_S32(ctx, 11, (int32_t)((uint32_t)56 << 16));
    // 0x177b94: 0xc7a60000  lwc1        $f6, 0x0($sp)
    ctx->f[6] = g.ldf(ADD32(GPR_U32(ctx, 29), 0));
    // 0x177b98: 0xc7a80004  lwc1        $f8, 0x4($sp)
    ctx->f[8] = g.ldf(ADD32(GPR_U32(ctx, 29), 4));
    // 0x177b9c: 0x10000006  b           . + 4 + (0x6 << 2)
    {
        const bool branch_taken_0x177b9c = (GPR_U64(ctx, 0) == GPR_U64(ctx, 0));
        // 0x177ba0: 0xc7a70008  lwc1        $f7, 0x8($sp) (Delay Slot)
        ctx->f[7] = g.ldf(ADD32(GPR_U32(ctx, 29), 8));
        if (branch_taken_0x177b9c) {
            goto label_177bb8;
        }
    }
    // 0x177ba4: 0x0  nop
    // NOP
label_177ba8:
    // 0x177ba8: 0xc4ec0000  lwc1        $f12, 0x0($a3)
    ctx->f[12] = g.ldf(ADD32(GPR_U32(ctx, 7), 0));
    // 0x177bac: 0xc4eb0004  lwc1        $f11, 0x4($a3)
    ctx->f[11] = g.ldf(ADD32(GPR_U32(ctx, 7), 4));
    // 0x177bb0: 0xc4ea0008  lwc1        $f10, 0x8($a3)
    ctx->f[10] = g.ldf(ADD32(GPR_U32(ctx, 7), 8));
    // 0x177bb4: 0x0  nop
    // NOP
label_177bb8:
    // 0x177bb8: 0x81040  sll         $v0, $t0, 1
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 8), 1));
    // 0x177bbc: 0x81900  sll         $v1, $t0, 4
    SET_GPR_S32(ctx, 3, (int32_t)SLL32(GPR_U32(ctx, 8), 4));
    // 0x177bc0: 0x481021  addu        $v0, $v0, $t0
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 8)));
    // 0x177bc4: 0x25080001  addiu       $t0, $t0, 0x1
    SET_GPR_S32(ctx, 8, (int32_t)ADD32(GPR_U32(ctx, 8), 1));
    // 0x177bc8: 0x21080  sll         $v0, $v0, 2
    SET_GPR_S32(ctx, 2, (int32_t)SLL32(GPR_U32(ctx, 2), 2));
    // 0x177bcc: 0x2569eea0  addiu       $t1, $t3, -0x1160
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 11), 4294962848));
    // 0x177bd0: 0x4a1021  addu        $v0, $v0, $t2
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), GPR_U32(ctx, 10)));
    // 0x177bd4: 0x692021  addu        $a0, $v1, $t1
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 3), GPR_U32(ctx, 9)));
    // 0x177bd8: 0xc4430000  lwc1        $f3, 0x0($v0)
    ctx->f[3] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));
    // 0x177bdc: 0x1232821  addu        $a1, $t1, $v1
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 9), GPR_U32(ctx, 3)));
    // 0x177be0: 0xc4450004  lwc1        $f5, 0x4($v0)
    ctx->f[5] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));
    // 0x177be4: 0xa0302d  daddu       $a2, $a1, $zero
    SET_GPR_U64(ctx, 6, (uint64_t)GPR_U64(ctx, 5) + (uint64_t)GPR_U64(ctx, 0));
    // 0x177be8: 0x460c1842  mul.s       $f1, $f3, $f12
    ctx->f[1] = FPU_MUL_S(ctx->f[3], ctx->f[12]);
    // 0x177bec: 0xc4440008  lwc1        $f4, 0x8($v0)
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));
    // 0x177bf0: 0x460b2882  mul.s       $f2, $f5, $f11
    ctx->f[2] = FPU_MUL_S(ctx->f[5], ctx->f[11]);
    // 0x177bf4: 0xc0182d  daddu       $v1, $a2, $zero
    SET_GPR_U64(ctx, 3, (uint64_t)GPR_U64(ctx, 6) + (uint64_t)GPR_U64(ctx, 0));
    // 0x177bf8: 0x460a2002  mul.s       $f0, $f4, $f10
    ctx->f[0] = FPU_MUL_S(ctx->f[4], ctx->f[10]);
    // 0x177bfc: 0x29020006  slti        $v0, $t0, 0x6
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 8) < (int64_t)(int32_t)6) ? 1 : 0);
    // 0x177c00: 0x46020840  add.s       $f1, $f1, $f2
    ctx->f[1] = FPU_ADD_S(ctx->f[1], ctx->f[2]);
    // 0x177c04: 0x46000840  add.s       $f1, $f1, $f0
    ctx->f[1] = FPU_ADD_S(ctx->f[1], ctx->f[0]);
    // 0x177c08: 0xe4810000  swc1        $f1, 0x0($a0)
    g.stf(ADD32(GPR_U32(ctx, 4), 0), ctx->f[1]);
    // 0x177c0c: 0xc4e0000c  lwc1        $f0, 0xC($a3)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 7), 12));
    // 0x177c10: 0xc4e20010  lwc1        $f2, 0x10($a3)
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 7), 16));
    // 0x177c14: 0x46001802  mul.s       $f0, $f3, $f0
    ctx->f[0] = FPU_MUL_S(ctx->f[3], ctx->f[0]);
    // 0x177c18: 0xc4e10014  lwc1        $f1, 0x14($a3)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 7), 20));
    // 0x177c1c: 0x46022882  mul.s       $f2, $f5, $f2
    ctx->f[2] = FPU_MUL_S(ctx->f[5], ctx->f[2]);
    // 0x177c20: 0x46012042  mul.s       $f1, $f4, $f1
    ctx->f[1] = FPU_MUL_S(ctx->f[4], ctx->f[1]);
    // 0x177c24: 0x46020000  add.s       $f0, $f0, $f2
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[2]);
    // 0x177c28: 0x46010000  add.s       $f0, $f0, $f1
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[1]);
    // 0x177c2c: 0xe4a00004  swc1        $f0, 0x4($a1)
    g.stf(ADD32(GPR_U32(ctx, 5), 4), ctx->f[0]);
    // 0x177c30: 0xc4e10018  lwc1        $f1, 0x18($a3)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 7), 24));
    // 0x177c34: 0xc4e2001c  lwc1        $f2, 0x1C($a3)
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 7), 28));
    // 0x177c38: 0x460118c2  mul.s       $f3, $f3, $f1
    ctx->f[3] = FPU_MUL_S(ctx->f[3], ctx->f[1]);
    // 0x177c3c: 0xc4e00020  lwc1        $f0, 0x20($a3)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 7), 32));
    // 0x177c40: 0x46022942  mul.s       $f5, $f5, $f2
    ctx->f[5] = FPU_MUL_S(ctx->f[5], ctx->f[2]);
    // 0x177c44: 0x46002102  mul.s       $f4, $f4, $f0
    ctx->f[4] = FPU_MUL_S(ctx->f[4], ctx->f[0]);
    // 0x177c48: 0x460518c0  add.s       $f3, $f3, $f5
    ctx->f[3] = FPU_ADD_S(ctx->f[3], ctx->f[5]);
    // 0x177c4c: 0x460418c0  add.s       $f3, $f3, $f4
    ctx->f[3] = FPU_ADD_S(ctx->f[3], ctx->f[4]);
    // 0x177c50: 0xe4c30008  swc1        $f3, 0x8($a2)
    g.stf(ADD32(GPR_U32(ctx, 6), 8), ctx->f[3]);
    // 0x177c54: 0xc4800000  lwc1        $f0, 0x0($a0)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 4), 0));
    // 0x177c58: 0xc4820004  lwc1        $f2, 0x4($a0)
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 4), 4));
    // 0x177c5c: 0x46060002  mul.s       $f0, $f0, $f6
    ctx->f[0] = FPU_MUL_S(ctx->f[0], ctx->f[6]);
    // 0x177c60: 0xc4810008  lwc1        $f1, 0x8($a0)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 4), 8));
    // 0x177c64: 0x46081082  mul.s       $f2, $f2, $f8
    ctx->f[2] = FPU_MUL_S(ctx->f[2], ctx->f[8]);
    // 0x177c68: 0x46070842  mul.s       $f1, $f1, $f7
    ctx->f[1] = FPU_MUL_S(ctx->f[1], ctx->f[7]);
    // 0x177c6c: 0x46020000  add.s       $f0, $f0, $f2
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[2]);
    // 0x177c70: 0x46010000  add.s       $f0, $f0, $f1
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[1]);
    // 0x177c74: 0x46000007  neg.s       $f0, $f0
    ctx->f[0] = FPU_NEG_S(ctx->f[0]);
    // 0x177c78: 0x1440ffcb  bnez        $v0, . + 4 + (-0x35 << 2)
    {
        const bool branch_taken_0x177c78 = (GPR_U64(ctx, 2) != GPR_U64(ctx, 0));
        // 0x177c7c: 0xe460000c  swc1        $f0, 0xC($v1) (Delay Slot)
        g.stf(ADD32(GPR_U32(ctx, 3), 12), ctx->f[0]);
        if (branch_taken_0x177c78) {
            if (g.backedge(0x177BA8u, 136u))
                return;
            goto label_177ba8;
        }
    }
    // 0x177c80: 0xc78befe8  lwc1        $f11, -0x1018($gp)
    ctx->f[11] = g.ldf(ADD32(GPR_U32(ctx, 28), 4294963176));
    // 0x177c84: 0x3c02006f  lui         $v0, 0x6F
    SET_GPR_S32(ctx, 2, (int32_t)((uint32_t)111 << 16));
    // 0x177c88: 0xc521004c  lwc1        $f1, 0x4C($t1)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 9), 76));
    // 0x177c8c: 0x2442c790  addiu       $v0, $v0, -0x3870
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 4294952848));
    // 0x177c90: 0xc520005c  lwc1        $f0, 0x5C($t1)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 9), 92));
    // 0x177c94: 0x120302d  daddu       $a2, $t1, $zero
    SET_GPR_U64(ctx, 6, (uint64_t)GPR_U64(ctx, 9) + (uint64_t)GPR_U64(ctx, 0));
    // 0x177c98: 0x69e30007  ldl         $v1, 0x7($t7)
    { uint32_t addr = ADD32(GPR_U32(ctx, 15), 7); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint64_t mem = READ64(aligned_addr); uint32_t shift = (7u - offset) << 3; uint64_t keepMask = (shift == 0) ? 0ull : ((1ull << shift) - 1ull); SET_GPR_U64(ctx, 3, (GPR_U64(ctx, 3) & keepMask) | (mem << shift)); }
    // 0x177c9c: 0x6de30000  ldr         $v1, 0x0($t7)
    { uint32_t addr = ADD32(GPR_U32(ctx, 15), 0); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint64_t mem = READ64(aligned_addr); uint32_t shift = offset << 3; uint64_t keepMask = (offset == 0) ? 0ull : (0xFFFFFFFFFFFFFFFFull << ((8u - offset) << 3)); SET_GPR_U64(ctx, 3, (GPR_U64(ctx, 3) & keepMask) | (mem >> shift)); }
    // 0x177ca0: 0x8de40008  lw          $a0, 0x8($t7)
    SET_GPR_S32(ctx, 4, (int32_t)READ32(ADD32(GPR_U32(ctx, 15), 8)));
    // 0x177ca4: 0xb1430007  sdl         $v1, 0x7($t2)
    { uint32_t addr = ADD32(GPR_U32(ctx, 10), 7); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint32_t shift = (7u - offset) << 3; uint64_t mask = 0xFFFFFFFFFFFFFFFFull >> shift; uint64_t old_data = READ64(aligned_addr); uint64_t val = GPR_U64(ctx, 3); uint64_t new_data = (old_data & ~mask) | ((val >> shift) & mask); WRITE64(aligned_addr, new_data); }
    // 0x177ca8: 0xb5430000  sdr         $v1, 0x0($t2)
    { uint32_t addr = ADD32(GPR_U32(ctx, 10), 0); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint32_t shift = offset << 3; uint64_t mask = 0xFFFFFFFFFFFFFFFFull << shift; uint64_t old_data = READ64(aligned_addr); uint64_t val = GPR_U64(ctx, 3); uint64_t new_data = (old_data & ~mask) | ((val << shift) & mask); WRITE64(aligned_addr, new_data); }
    // 0x177cac: 0x460b0840  add.s       $f1, $f1, $f11
    ctx->f[1] = FPU_ADD_S(ctx->f[1], ctx->f[11]);
    // 0x177cb0: 0x3c014190  lui         $at, 0x4190
    SET_GPR_S32(ctx, 1, (int32_t)((uint32_t)16784 << 16));
    // 0x177cb4: 0x44811000  mtc1        $at, $f2
    { uint32_t bits = GPR_U32(ctx, 1); std::memcpy(&ctx->f[2], &bits, sizeof(bits)); }
    // 0x177cb8: 0x244c0002  addiu       $t4, $v0, 0x2
    SET_GPR_S32(ctx, 12, (int32_t)ADD32(GPR_U32(ctx, 2), 2));
    // 0x177cbc: 0xad440008  sw          $a0, 0x8($t2)
    WRITE32(ADD32(GPR_U32(ctx, 10), 8), GPR_U32(ctx, 4));
    // 0x177cc0: 0x502d  daddu       $t2, $zero, $zero
    SET_GPR_U64(ctx, 10, (uint64_t)GPR_U64(ctx, 0) + (uint64_t)GPR_U64(ctx, 0));
    // 0x177cc4: 0x46020001  sub.s       $f0, $f0, $f2
    ctx->f[0] = FPU_SUB_S(ctx->f[0], ctx->f[2]);
    // 0x177cc8: 0x244b0001  addiu       $t3, $v0, 0x1
    SET_GPR_S32(ctx, 11, (int32_t)ADD32(GPR_U32(ctx, 2), 1));
    // 0x177ccc: 0x69c30007  ldl         $v1, 0x7($t6)
    { uint32_t addr = ADD32(GPR_U32(ctx, 14), 7); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint64_t mem = READ64(aligned_addr); uint32_t shift = (7u - offset) << 3; uint64_t keepMask = (shift == 0) ? 0ull : ((1ull << shift) - 1ull); SET_GPR_U64(ctx, 3, (GPR_U64(ctx, 3) & keepMask) | (mem << shift)); }
    // 0x177cd0: 0x6dc30000  ldr         $v1, 0x0($t6)
    { uint32_t addr = ADD32(GPR_U32(ctx, 14), 0); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint64_t mem = READ64(aligned_addr); uint32_t shift = offset << 3; uint64_t keepMask = (offset == 0) ? 0ull : (0xFFFFFFFFFFFFFFFFull << ((8u - offset) << 3)); SET_GPR_U64(ctx, 3, (GPR_U64(ctx, 3) & keepMask) | (mem >> shift)); }
    // 0x177cd4: 0x8dc40008  lw          $a0, 0x8($t6)
    SET_GPR_S32(ctx, 4, (int32_t)READ32(ADD32(GPR_U32(ctx, 14), 8)));
    // 0x177cd8: 0xb1a30007  sdl         $v1, 0x7($t5)
    { uint32_t addr = ADD32(GPR_U32(ctx, 13), 7); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint32_t shift = (7u - offset) << 3; uint64_t mask = 0xFFFFFFFFFFFFFFFFull >> shift; uint64_t old_data = READ64(aligned_addr); uint64_t val = GPR_U64(ctx, 3); uint64_t new_data = (old_data & ~mask) | ((val >> shift) & mask); WRITE64(aligned_addr, new_data); }
    // 0x177cdc: 0xb5a30000  sdr         $v1, 0x0($t5)
    { uint32_t addr = ADD32(GPR_U32(ctx, 13), 0); uint32_t aligned_addr = addr & ~7u; uint32_t offset = addr & 7u; uint32_t shift = offset << 3; uint64_t mask = 0xFFFFFFFFFFFFFFFFull << shift; uint64_t old_data = READ64(aligned_addr); uint64_t val = GPR_U64(ctx, 3); uint64_t new_data = (old_data & ~mask) | ((val << shift) & mask); WRITE64(aligned_addr, new_data); }
    // 0x177ce0: 0x44801000  mtc1        $zero, $f2
    { uint32_t bits = GPR_U32(ctx, 0); std::memcpy(&ctx->f[2], &bits, sizeof(bits)); }
    // 0x177ce4: 0xada40008  sw          $a0, 0x8($t5)
    WRITE32(ADD32(GPR_U32(ctx, 13), 8), GPR_U32(ctx, 4));
    // 0x177ce8: 0x24080005  addiu       $t0, $zero, 0x5
    SET_GPR_S32(ctx, 8, (int32_t)ADD32(GPR_U32(ctx, 0), 5));
    // 0x177cec: 0xe521004c  swc1        $f1, 0x4C($t1)
    g.stf(ADD32(GPR_U32(ctx, 9), 76), ctx->f[1]);
    // 0x177cf0: 0xe520005c  swc1        $f0, 0x5C($t1)
    g.stf(ADD32(GPR_U32(ctx, 9), 92), ctx->f[0]);
    // 0x177cf4: 0x0  nop
    // NOP
label_177cf8:
    // 0x177cf8: 0xc4c00000  lwc1        $f0, 0x0($a2)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 6), 0));
    // 0x177cfc: 0x1421821  addu        $v1, $t2, $v0
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 10), GPR_U32(ctx, 2)));
    // 0x177d00: 0x24040001  addiu       $a0, $zero, 0x1
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 0), 1));
    // 0x177d04: 0x46001034  c.lt.s      $f2, $f0
    ctx->fcr31 = (FPU_C_OLT_S(ctx->f[2], ctx->f[0])) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    // 0x177d08: 0x45010002  bc1t        . + 4 + (0x2 << 2)
    {
        const bool branch_taken_0x177d08 = ((ctx->fcr31 & 0x800000));
        // 0x177d0c: 0x254a0003  addiu       $t2, $t2, 0x3 (Delay Slot)
        SET_GPR_S32(ctx, 10, (int32_t)ADD32(GPR_U32(ctx, 10), 3));
        if (branch_taken_0x177d08) {
            goto label_177d14;
        }
    }
    // 0x177d10: 0x202d  daddu       $a0, $zero, $zero
    SET_GPR_U64(ctx, 4, (uint64_t)GPR_U64(ctx, 0) + (uint64_t)GPR_U64(ctx, 0));
label_177d14:
    // 0x177d14: 0xc4c00004  lwc1        $f0, 0x4($a2)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 6), 4));
    // 0x177d18: 0x24050001  addiu       $a1, $zero, 0x1
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 0), 1));
    // 0x177d1c: 0x46001034  c.lt.s      $f2, $f0
    ctx->fcr31 = (FPU_C_OLT_S(ctx->f[2], ctx->f[0])) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    // 0x177d20: 0x45010002  bc1t        . + 4 + (0x2 << 2)
    {
        const bool branch_taken_0x177d20 = ((ctx->fcr31 & 0x800000));
        // 0x177d24: 0xa0640000  sb          $a0, 0x0($v1) (Delay Slot)
        WRITE8(ADD32(GPR_U32(ctx, 3), 0), (uint8_t)GPR_U32(ctx, 4));
        if (branch_taken_0x177d20) {
            goto label_177d2c;
        }
    }
    // 0x177d28: 0x282d  daddu       $a1, $zero, $zero
    SET_GPR_U64(ctx, 5, (uint64_t)GPR_U64(ctx, 0) + (uint64_t)GPR_U64(ctx, 0));
label_177d2c:
    // 0x177d2c: 0xc4c00008  lwc1        $f0, 0x8($a2)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 6), 8));
    // 0x177d30: 0x24c60010  addiu       $a2, $a2, 0x10
    SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 6), 16));
    // 0x177d34: 0xa1650000  sb          $a1, 0x0($t3)
    WRITE8(ADD32(GPR_U32(ctx, 11), 0), (uint8_t)GPR_U32(ctx, 5));
    // 0x177d38: 0x256b0003  addiu       $t3, $t3, 0x3
    SET_GPR_S32(ctx, 11, (int32_t)ADD32(GPR_U32(ctx, 11), 3));
    // 0x177d3c: 0x46001034  c.lt.s      $f2, $f0
    ctx->fcr31 = (FPU_C_OLT_S(ctx->f[2], ctx->f[0])) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    // 0x177d40: 0x45010002  bc1t        . + 4 + (0x2 << 2)
    {
        const bool branch_taken_0x177d40 = ((ctx->fcr31 & 0x800000));
        // 0x177d44: 0x24030001  addiu       $v1, $zero, 0x1 (Delay Slot)
        SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 0), 1));
        if (branch_taken_0x177d40) {
            goto label_177d4c;
        }
    }
    // 0x177d48: 0x182d  daddu       $v1, $zero, $zero
    SET_GPR_U64(ctx, 3, (uint64_t)GPR_U64(ctx, 0) + (uint64_t)GPR_U64(ctx, 0));
label_177d4c:
    // 0x177d4c: 0x2508ffff  addiu       $t0, $t0, -0x1
    SET_GPR_S32(ctx, 8, (int32_t)ADD32(GPR_U32(ctx, 8), 4294967295));
    // 0x177d50: 0xa1830000  sb          $v1, 0x0($t4)
    WRITE8(ADD32(GPR_U32(ctx, 12), 0), (uint8_t)GPR_U32(ctx, 3));
    // 0x177d54: 0x501ffe8  bgez        $t0, . + 4 + (-0x18 << 2)
    {
        const bool branch_taken_0x177d54 = (GPR_S64(ctx, 8) >= 0);
        // 0x177d58: 0x258c0003  addiu       $t4, $t4, 0x3 (Delay Slot)
        SET_GPR_S32(ctx, 12, (int32_t)ADD32(GPR_U32(ctx, 12), 3));
        if (branch_taken_0x177d54) {
            if (g.backedge(0x177CF8u, 51u))
                return;
            goto label_177cf8;
        }
    }
    // 0x177d5c: 0x3c02006f  lui         $v0, 0x6F
    SET_GPR_S32(ctx, 2, (int32_t)((uint32_t)111 << 16));
    // 0x177d60: 0x3c03006f  lui         $v1, 0x6F
    SET_GPR_S32(ctx, 3, (int32_t)((uint32_t)111 << 16));
    // 0x177d64: 0x46003286  mov.s       $f10, $f6
    ctx->f[10] = FPU_MOV_S(ctx->f[6]);
    // 0x177d68: 0x46003a46  mov.s       $f9, $f7
    ctx->f[9] = FPU_MOV_S(ctx->f[7]);
    // 0x177d6c: 0x2442ba58  addiu       $v0, $v0, -0x45A8
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 4294949464));
    // 0x177d70: 0x2464b9f8  addiu       $a0, $v1, -0x4608
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 3), 4294949368));
    // 0x177d74: 0x24080005  addiu       $t0, $zero, 0x5
    SET_GPR_S32(ctx, 8, (int32_t)ADD32(GPR_U32(ctx, 0), 5));
label_177d78:
    // 0x177d78: 0xc4440000  lwc1        $f4, 0x0($v0)
    ctx->f[4] = g.ldf(ADD32(GPR_U32(ctx, 2), 0));
    // 0x177d7c: 0x2508ffff  addiu       $t0, $t0, -0x1
    SET_GPR_S32(ctx, 8, (int32_t)ADD32(GPR_U32(ctx, 8), 4294967295));
    // 0x177d80: 0xc4470004  lwc1        $f7, 0x4($v0)
    ctx->f[7] = g.ldf(ADD32(GPR_U32(ctx, 2), 4));
    // 0x177d84: 0xc4e30000  lwc1        $f3, 0x0($a3)
    ctx->f[3] = g.ldf(ADD32(GPR_U32(ctx, 7), 0));
    // 0x177d88: 0xc4e10004  lwc1        $f1, 0x4($a3)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 7), 4));
    // 0x177d8c: 0x460320c2  mul.s       $f3, $f4, $f3
    ctx->f[3] = FPU_MUL_S(ctx->f[4], ctx->f[3]);
    // 0x177d90: 0xc4460008  lwc1        $f6, 0x8($v0)
    ctx->f[6] = g.ldf(ADD32(GPR_U32(ctx, 2), 8));
    // 0x177d94: 0x46013842  mul.s       $f1, $f7, $f1
    ctx->f[1] = FPU_MUL_S(ctx->f[7], ctx->f[1]);
    // 0x177d98: 0xc4e00008  lwc1        $f0, 0x8($a3)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 7), 8));
    // 0x177d9c: 0x2442000c  addiu       $v0, $v0, 0xC
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 12));
    // 0x177da0: 0x46003002  mul.s       $f0, $f6, $f0
    ctx->f[0] = FPU_MUL_S(ctx->f[6], ctx->f[0]);
    // 0x177da4: 0x460118c0  add.s       $f3, $f3, $f1
    ctx->f[3] = FPU_ADD_S(ctx->f[3], ctx->f[1]);
    // 0x177da8: 0x460018c0  add.s       $f3, $f3, $f0
    ctx->f[3] = FPU_ADD_S(ctx->f[3], ctx->f[0]);
    // 0x177dac: 0xe4830000  swc1        $f3, 0x0($a0)
    g.stf(ADD32(GPR_U32(ctx, 4), 0), ctx->f[3]);
    // 0x177db0: 0x460a18c2  mul.s       $f3, $f3, $f10
    ctx->f[3] = FPU_MUL_S(ctx->f[3], ctx->f[10]);
    // 0x177db4: 0xc4e1000c  lwc1        $f1, 0xC($a3)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 7), 12));
    // 0x177db8: 0xc4e20010  lwc1        $f2, 0x10($a3)
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 7), 16));
    // 0x177dbc: 0x46012042  mul.s       $f1, $f4, $f1
    ctx->f[1] = FPU_MUL_S(ctx->f[4], ctx->f[1]);
    // 0x177dc0: 0xc4e00014  lwc1        $f0, 0x14($a3)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 7), 20));
    // 0x177dc4: 0x46023882  mul.s       $f2, $f7, $f2
    ctx->f[2] = FPU_MUL_S(ctx->f[7], ctx->f[2]);
    // 0x177dc8: 0x46003002  mul.s       $f0, $f6, $f0
    ctx->f[0] = FPU_MUL_S(ctx->f[6], ctx->f[0]);
    // 0x177dcc: 0x46020840  add.s       $f1, $f1, $f2
    ctx->f[1] = FPU_ADD_S(ctx->f[1], ctx->f[2]);
    // 0x177dd0: 0x46000840  add.s       $f1, $f1, $f0
    ctx->f[1] = FPU_ADD_S(ctx->f[1], ctx->f[0]);
    // 0x177dd4: 0xe4810004  swc1        $f1, 0x4($a0)
    g.stf(ADD32(GPR_U32(ctx, 4), 4), ctx->f[1]);
    // 0x177dd8: 0x46080842  mul.s       $f1, $f1, $f8
    ctx->f[1] = FPU_MUL_S(ctx->f[1], ctx->f[8]);
    // 0x177ddc: 0xc4e00018  lwc1        $f0, 0x18($a3)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 7), 24));
    // 0x177de0: 0xc4e5001c  lwc1        $f5, 0x1C($a3)
    ctx->f[5] = g.ldf(ADD32(GPR_U32(ctx, 7), 28));
    // 0x177de4: 0x46002102  mul.s       $f4, $f4, $f0
    ctx->f[4] = FPU_MUL_S(ctx->f[4], ctx->f[0]);
    // 0x177de8: 0xc4e20020  lwc1        $f2, 0x20($a3)
    ctx->f[2] = g.ldf(ADD32(GPR_U32(ctx, 7), 32));
    // 0x177dec: 0x460539c2  mul.s       $f7, $f7, $f5
    ctx->f[7] = FPU_MUL_S(ctx->f[7], ctx->f[5]);
    // 0x177df0: 0x46023182  mul.s       $f6, $f6, $f2
    ctx->f[6] = FPU_MUL_S(ctx->f[6], ctx->f[2]);
    // 0x177df4: 0x460118c0  add.s       $f3, $f3, $f1
    ctx->f[3] = FPU_ADD_S(ctx->f[3], ctx->f[1]);
    // 0x177df8: 0x46072100  add.s       $f4, $f4, $f7
    ctx->f[4] = FPU_ADD_S(ctx->f[4], ctx->f[7]);
    // 0x177dfc: 0x46062100  add.s       $f4, $f4, $f6
    ctx->f[4] = FPU_ADD_S(ctx->f[4], ctx->f[6]);
    // 0x177e00: 0x46092002  mul.s       $f0, $f4, $f9
    ctx->f[0] = FPU_MUL_S(ctx->f[4], ctx->f[9]);
    // 0x177e04: 0xe4840008  swc1        $f4, 0x8($a0)
    g.stf(ADD32(GPR_U32(ctx, 4), 8), ctx->f[4]);
    // 0x177e08: 0x460018c0  add.s       $f3, $f3, $f0
    ctx->f[3] = FPU_ADD_S(ctx->f[3], ctx->f[0]);
    // 0x177e0c: 0x460018c7  neg.s       $f3, $f3
    ctx->f[3] = FPU_NEG_S(ctx->f[3]);
    // 0x177e10: 0xe483000c  swc1        $f3, 0xC($a0)
    g.stf(ADD32(GPR_U32(ctx, 4), 12), ctx->f[3]);
    // 0x177e14: 0x501ffd8  bgez        $t0, . + 4 + (-0x28 << 2)
    {
        const bool branch_taken_0x177e14 = (GPR_S64(ctx, 8) >= 0);
        // 0x177e18: 0x24840010  addiu       $a0, $a0, 0x10 (Delay Slot)
        SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 4), 16));
        if (branch_taken_0x177e14) {
            if (g.backedge(0x177D78u, 47u))
                return;
            goto label_177d78;
        }
    }
    // 0x177e1c: 0x2463b9f8  addiu       $v1, $v1, -0x4608
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), 4294949368));
    // 0x177e20: 0x3c014190  lui         $at, 0x4190
    SET_GPR_S32(ctx, 1, (int32_t)((uint32_t)16784 << 16));
    // 0x177e24: 0x44811000  mtc1        $at, $f2
    { uint32_t bits = GPR_U32(ctx, 1); std::memcpy(&ctx->f[2], &bits, sizeof(bits)); }
    // 0x177e28: 0xc461004c  lwc1        $f1, 0x4C($v1)
    ctx->f[1] = g.ldf(ADD32(GPR_U32(ctx, 3), 76));
    // 0x177e2c: 0x3c02006f  lui         $v0, 0x6F
    SET_GPR_S32(ctx, 2, (int32_t)((uint32_t)111 << 16));
    // 0x177e30: 0xc460005c  lwc1        $f0, 0x5C($v1)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 3), 92));
    // 0x177e34: 0x2442c7a8  addiu       $v0, $v0, -0x3858
    SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 2), 4294952872));
    // 0x177e38: 0x460b0840  add.s       $f1, $f1, $f11
    ctx->f[1] = FPU_ADD_S(ctx->f[1], ctx->f[11]);
    // 0x177e3c: 0x60302d  daddu       $a2, $v1, $zero
    SET_GPR_U64(ctx, 6, (uint64_t)GPR_U64(ctx, 3) + (uint64_t)GPR_U64(ctx, 0));
    // 0x177e40: 0x46020001  sub.s       $f0, $f0, $f2
    ctx->f[0] = FPU_SUB_S(ctx->f[0], ctx->f[2]);
    // 0x177e44: 0x244a0002  addiu       $t2, $v0, 0x2
    SET_GPR_S32(ctx, 10, (int32_t)ADD32(GPR_U32(ctx, 2), 2));
    // 0x177e48: 0x44801000  mtc1        $zero, $f2
    { uint32_t bits = GPR_U32(ctx, 0); std::memcpy(&ctx->f[2], &bits, sizeof(bits)); }
    // 0x177e4c: 0x24490001  addiu       $t1, $v0, 0x1
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 2), 1));
    // 0x177e50: 0x382d  daddu       $a3, $zero, $zero
    SET_GPR_U64(ctx, 7, (uint64_t)GPR_U64(ctx, 0) + (uint64_t)GPR_U64(ctx, 0));
    // 0x177e54: 0x24080005  addiu       $t0, $zero, 0x5
    SET_GPR_S32(ctx, 8, (int32_t)ADD32(GPR_U32(ctx, 0), 5));
    // 0x177e58: 0xe461004c  swc1        $f1, 0x4C($v1)
    g.stf(ADD32(GPR_U32(ctx, 3), 76), ctx->f[1]);
    // 0x177e5c: 0xe460005c  swc1        $f0, 0x5C($v1)
    g.stf(ADD32(GPR_U32(ctx, 3), 92), ctx->f[0]);
label_177e60:
    // 0x177e60: 0xc4c00000  lwc1        $f0, 0x0($a2)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 6), 0));
    // 0x177e64: 0xe21821  addu        $v1, $a3, $v0
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 7), GPR_U32(ctx, 2)));
    // 0x177e68: 0x24040001  addiu       $a0, $zero, 0x1
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 0), 1));
    // 0x177e6c: 0x46001034  c.lt.s      $f2, $f0
    ctx->fcr31 = (FPU_C_OLT_S(ctx->f[2], ctx->f[0])) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    // 0x177e70: 0x45010002  bc1t        . + 4 + (0x2 << 2)
    {
        const bool branch_taken_0x177e70 = ((ctx->fcr31 & 0x800000));
        // 0x177e74: 0x24e70003  addiu       $a3, $a3, 0x3 (Delay Slot)
        SET_GPR_S32(ctx, 7, (int32_t)ADD32(GPR_U32(ctx, 7), 3));
        if (branch_taken_0x177e70) {
            goto label_177e7c;
        }
    }
    // 0x177e78: 0x202d  daddu       $a0, $zero, $zero
    SET_GPR_U64(ctx, 4, (uint64_t)GPR_U64(ctx, 0) + (uint64_t)GPR_U64(ctx, 0));
label_177e7c:
    // 0x177e7c: 0xc4c00004  lwc1        $f0, 0x4($a2)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 6), 4));
    // 0x177e80: 0x24050001  addiu       $a1, $zero, 0x1
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 0), 1));
    // 0x177e84: 0x46001034  c.lt.s      $f2, $f0
    ctx->fcr31 = (FPU_C_OLT_S(ctx->f[2], ctx->f[0])) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    // 0x177e88: 0x45010002  bc1t        . + 4 + (0x2 << 2)
    {
        const bool branch_taken_0x177e88 = ((ctx->fcr31 & 0x800000));
        // 0x177e8c: 0xa0640000  sb          $a0, 0x0($v1) (Delay Slot)
        WRITE8(ADD32(GPR_U32(ctx, 3), 0), (uint8_t)GPR_U32(ctx, 4));
        if (branch_taken_0x177e88) {
            goto label_177e94;
        }
    }
    // 0x177e90: 0x282d  daddu       $a1, $zero, $zero
    SET_GPR_U64(ctx, 5, (uint64_t)GPR_U64(ctx, 0) + (uint64_t)GPR_U64(ctx, 0));
label_177e94:
    // 0x177e94: 0xc4c00008  lwc1        $f0, 0x8($a2)
    ctx->f[0] = g.ldf(ADD32(GPR_U32(ctx, 6), 8));
    // 0x177e98: 0x24c60010  addiu       $a2, $a2, 0x10
    SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 6), 16));
    // 0x177e9c: 0xa1250000  sb          $a1, 0x0($t1)
    WRITE8(ADD32(GPR_U32(ctx, 9), 0), (uint8_t)GPR_U32(ctx, 5));
    // 0x177ea0: 0x25290003  addiu       $t1, $t1, 0x3
    SET_GPR_S32(ctx, 9, (int32_t)ADD32(GPR_U32(ctx, 9), 3));
    // 0x177ea4: 0x46001034  c.lt.s      $f2, $f0
    ctx->fcr31 = (FPU_C_OLT_S(ctx->f[2], ctx->f[0])) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    // 0x177ea8: 0x45010002  bc1t        . + 4 + (0x2 << 2)
    {
        const bool branch_taken_0x177ea8 = ((ctx->fcr31 & 0x800000));
        // 0x177eac: 0x24030001  addiu       $v1, $zero, 0x1 (Delay Slot)
        SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 0), 1));
        if (branch_taken_0x177ea8) {
            goto label_177eb4;
        }
    }
    // 0x177eb0: 0x182d  daddu       $v1, $zero, $zero
    SET_GPR_U64(ctx, 3, (uint64_t)GPR_U64(ctx, 0) + (uint64_t)GPR_U64(ctx, 0));
label_177eb4:
    // 0x177eb4: 0x2508ffff  addiu       $t0, $t0, -0x1
    SET_GPR_S32(ctx, 8, (int32_t)ADD32(GPR_U32(ctx, 8), 4294967295));
    // 0x177eb8: 0xa1430000  sb          $v1, 0x0($t2)
    WRITE8(ADD32(GPR_U32(ctx, 10), 0), (uint8_t)GPR_U32(ctx, 3));
    // 0x177ebc: 0x501ffe8  bgez        $t0, . + 4 + (-0x18 << 2)
    {
        const bool branch_taken_0x177ebc = (GPR_S64(ctx, 8) >= 0);
        // 0x177ec0: 0x254a0003  addiu       $t2, $t2, 0x3 (Delay Slot)
        SET_GPR_S32(ctx, 10, (int32_t)ADD32(GPR_U32(ctx, 10), 3));
        if (branch_taken_0x177ebc) {
            if (g.backedge(0x177E60u, 38u))
                return;
            goto label_177e60;
        }
    }
    // 0x177ec4: 0x3e00008  jr          $ra
    {
        // 0x177ec8: 0x27bd0040  addiu       $sp, $sp, 0x40 (Delay Slot)
        SET_GPR_S32(ctx, 29, (int32_t)ADD32(GPR_U32(ctx, 29), 64));
        g.ret();     // 0x177ec4: jr $ra
        return;
    }
}

} // namespace

HALOGEN_GAME_FUNC(0x191300, engineGetField, Int);
HALOGEN_GAME_FUNC(0x1911f8, engineSetDisplayDisable, Void);
HALOGEN_GAME_FUNC(0x17da20, worldSetFarClip, Void);
HALOGEN_GAME_FUNC(0x1910a0, engineSetBlur, Void);
HALOGEN_GAME_FUNC(0x1910c0, engineSetScreenColor, Void);
HALOGEN_GAME_FUNC(0x191ba8, enginePushBorderColor, Void);
HALOGEN_GAME_FUNC(0x191bb0, enginePopBorderColor, Void);
HALOGEN_GAME_FUNC(0x2d0d98, coreStartLoading, Void);
HALOGEN_GAME_FUNC(0x17dd68, worldSetLightHaloTexture, Void);
HALOGEN_GAME_FUNC(0x1913d8, engineGetAIStepCount, Int);
HALOGEN_GAME_FUNC(0x17c368, worldQueryLightMap, Float);
HALOGEN_GAME_FUNC(0x17d318, worldReleaseDoor, Void);
HALOGEN_GAME_FUNC(0x17d348, worldSetDoorCollision, Void);
HALOGEN_GAME_FUNC(0x17b740, worldSetViewCenter, Void);
HALOGEN_GAME_FUNC(0x15e138, mapIsRevealed, Int);
HALOGEN_GAME_FUNC(0x15e140, mapWillDraw, Int);
HALOGEN_GAME_FUNC(0x26bd00, polysetTranslate, Void);
HALOGEN_GAME_FUNC(0x15e0f0, mapWorldToMap, Void);
HALOGEN_GAME_FUNC(0x1913a0, engineSetVideoMode, Void);
HALOGEN_GAME_FUNC(0x17d1e0, getSegmentBlocks, Int);
HALOGEN_GAME_FUNC(0x191738, enginePrintTasks, Void);
HALOGEN_GAME_FUNC(0x180228, initParticleSystems, Int);
HALOGEN_GAME_FUNC(0x15fa40, drawListClear, Void);
HALOGEN_GAME_FUNC(0x187268, checkCanAllocDescriptor, Int);
HALOGEN_GAME_FUNC(0x178008, worldClipCubeToClipFrustum, Int);
HALOGEN_GAME_FUNC(0x177ed0, worldClipCubeToFrustum, Int);
HALOGEN_GAME_FUNC(0x1cd898, gamePositionVisible, Int);
HALOGEN_GAME_FUNC(0x1872c0, allocDescriptor, Int);
HALOGEN_GAME_FUNC(0x17c448, worldReset, Void);
HALOGEN_GAME_FUNC(0x177a48, worldTransformFrustum, Void);
