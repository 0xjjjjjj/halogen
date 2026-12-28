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
