// Creature accessors and message stubs (creature module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kCreatureExitState = 0x31a; // short creature exit/pursue state word

// int Creature::bExitStatePersueIdle(): true when the short state word at 0x31A
// is zero (sltiu $v0,$v0,1 runs in the jr $ra delay slot).
void creatureBExitStatePersueIdle(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(3);
    const int32_t state = g.lds16(g.arg(0) + kCreatureExitState); // lh $v0,0x31A($a0)
    g.ret(state == 0 ? 1u : 0u);                                  // delay slot: sltiu $v0,$v0,1
}

// void Creature::msg_collisionWorld(GameObject *, Point3 *p): copies the 12 bytes
// of `p` into a temporary stack slot -- the ldl/ldr + sdl/sdr pairs collapse to one
// unaligned qword copy plus a word -- and returns; $sp is decremented then restored.
void creatureMsgCollisionWorld(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(9);
    const uint32_t sp = GPR_U32(ctx, 29) - 0x10; // addiu $sp,$sp,-0x10
    SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp));
    const uint32_t p = g.arg(1);
    const uint64_t q = static_cast<uint64_t>(g.ld32(p)) | (static_cast<uint64_t>(g.ld32(p + 4)) << 32);
    g.st32(sp, static_cast<uint32_t>(q));       // sdl $v0,0x7($sp) + sdr $v0,0x0($sp)
    g.st32(sp + 4, static_cast<uint32_t>(q >> 32));
    g.st32(sp + 8, g.ld32(p + 8));              // lw $v1,0x8($a1); sw $v1,0x8($sp)
    SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp + 0x10)); // jr delay slot: addiu $sp,$sp,0x10
    g.ret();
}

// void Creature::setAnimEventFlags(int idx, char a, float x, char b, float y,
// char c, float z, char d, float w): writes four anim-event slots at
// ld32(this+0x24) + idx*8; the slot's payload pointer is the word at +4. The
// store pairs land at +0x18/+0x14, +0x20/+0x1C, +0x28/+0x24 and +0x30/+0x2C of
// the payload. The generated code reloads the slot pointer before every pair;
// the reloads are kept so a store that aliases it behaves identically.
void creatureSetAnimEventFlags(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(22);
    const uint32_t base = g.ld32(g.arg(0) + 0x24);   // lw $v0,0x24($a0)
    const uint32_t idx = g.arg(1) * 8;              // sll $a1,$a1,3
    uint32_t ev = g.ld32(base + idx + 4);           // lw $v1,0x4($v0)
    g.st8(ev + 0x18, g.arg(2));                     // sb $a2,0x18($v1)
    g.stf(ev + 0x14, g.farg(0));                    // swc1 $f12,0x14($v1)
    ev = g.ld32(g.ld32(g.arg(0) + 0x24) + idx + 4); // reload before pair 2
    g.st8(ev + 0x20, g.arg(3));                     // sb $a3,0x20($v1)
    g.stf(ev + 0x1c, g.farg(1));                    // swc1 $f13,0x1C($v1)
    ev = g.ld32(g.ld32(g.arg(0) + 0x24) + idx + 4); // reload before pair 3
    g.st8(ev + 0x28, g.arg(4));                     // sb $t0,0x28($v1)
    g.stf(ev + 0x24, g.farg(2));                    // swc1 $f14,0x24($v1)
    ev = g.ld32(g.ld32(g.arg(0) + 0x24) + idx + 4); // reload before pair 4
    g.st8(ev + 0x30, g.arg(5));                     // sb $t1,0x30($v1)
    g.stf(ev + 0x2c, g.farg(3));                    // jr delay slot: swc1 $f15,0x2C($v1)
    g.ret();
}

// void Creature::resetRouting(): clears the routing state at +0x2C4/+0x2CC and
// resets the two route indices at +0x244/+0x248 to -1; stores -1.0f floats at
// +0x104/+0x108 (swc1 in the jr $ra delay slot). Always leaves -1 in $v0.
void creatureResetRouting(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(10);
    const uint32_t self = g.arg(0);
    g.st32(self + 0x2cc, 0);              // sw $zero,0x2CC($a0)
    g.st32(self + 0x244, 0xFFFFFFFFu);   // sw $v0 (-1),0x244($a0)
    g.stf(self + 0x104, -1.0f);          // swc1 $f0,0x104($a0), $f0 = -1.0 (mtc1 0xBF80)
    g.st32(self + 0x2c4, 0);             // sw $zero,0x2C4($a0)
    g.st32(self + 0x248, 0xFFFFFFFFu);   // sw $v0 (-1),0x248($a0)
    g.stf(self + 0x108, -1.0f);          // jr $ra delay slot: swc1 $f0,0x108($a0)
    g.ret(0xFFFFFFFFu);                  // $v0 = -1; jr $ra
}

// void Creature::msg_route(int mode): the beqz delay slot clears +0x2C4 on both
// paths; mode != 0 additionally clears +0x2CC and returns. mode == 0 falls into
// label_113498 which bumps the route count: +0x248/+0x244 get -1 and +0x2CC
// gets old+1 (jr $ra delay slot), returned in $v0. Re-entry at 0x113498 (some
// callers jump into the middle) skips eeCharge and the beqz dispatcher, exactly
// like the generated switch on ctx->pc.
void creatureMsgRoute(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    const uint32_t self = g.arg(0);
    if (ctx->pc != 0x113498)              // normal entry at 0x113488
    {
        g.charge(11);
        g.st32(self + 0x2c4, 0);          // beqz delay slot: sw $zero,0x2C4($a0), both paths
        if (g.arg(1) != 0)                // beqz $a1 not taken
        {
            g.st32(self + 0x2cc, 0);      // jr $ra delay slot: sw $zero,0x2CC($a0)
            g.ret();                      // $v0 keeps its entry value, as generated
            return;
        }
    }
    // label_113498
    uint32_t count = g.ld32(self + 0x2cc); // lw $v0,0x2CC($a0)
    const uint32_t neg1 = 0xFFFFFFFFu;    // addiu $v1,$zero,-1
    g.st32(self + 0x248, neg1);           // sw $v1,0x248($a0)
    count += 1;                           // addiu $v0,$v0,1
    g.st32(self + 0x244, neg1);           // sw $v1,0x244($a0)
    g.st32(self + 0x2cc, count);          // jr $ra delay slot: sw $v0,0x2CC($a0)
    g.ret(count);
}

// void Creature::getCurrentRoutePoint(void *out): copies three floats to out.
// The route index at this+0x2C4 selects the source: below 16, the two ints at
// base+4/base+8 (base = this + idx*8 + 0x240) converted with cvt.s.w; otherwise
// (-1.0, -1.0, -1.0). Built on the stack frame like generated (the ldl/ldr +
// sdl/sdr pair is a plain 12-byte copy), then $sp is restored in the jr delay
// slot. $v0 keeps the out pointer, as generated.
void creatureGetCurrentRoutePoint(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(28);
    const uint32_t out = g.arg(0);
    const uint32_t self = g.arg(1);
    const int32_t idx = static_cast<int32_t>(g.ld32(self + 0x2c4)); // lw $a2,0x2C4($a1)
    const uint32_t sp = GPR_U32(ctx, 29) - 0x10; // addiu $sp,$sp,-0x10
    SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp));
    g.stf(sp + 8, -1.0f);                 // swc1 $f0,0x8($sp), $f0 = -1.0 (mtc1 0xBF80)
    const uint32_t base = self + static_cast<uint32_t>(idx) * 8 + 0x240; // sll 3; addiu; addu $a3,$a1,$v1
    g.stf(sp, -1.0f);                    // swc1 $f0,0x0($sp)
    if (idx < 16)                        // slti $a2,$a2,0x10; beqz taken when idx >= 16
    {
        g.stf(sp, FPU_CVT_S_W(g.ld32(base + 4)));   // lwc1 $f0,0x4($a1); cvt.s.w; swc1 $f0,0x0($sp)
        g.stf(sp + 4, FPU_CVT_S_W(g.ld32(base + 8))); // lwc1 $f1,0x8($a3); cvt.s.w; swc1 $f1,0x4($sp)
    }
    else
    {
        g.stf(sp + 4, -1.0f);            // beqz delay slot: swc1 $f0,0x4($sp)
    }
    g.st32(out, g.ld32(sp));             // sdr $v1,0x0($a0) + lwl/ldr pair = 12-byte copy
    g.st32(out + 4, g.ld32(sp + 4));     // sdl $v1,0x7($a0) covers out+4..7
    g.st32(out + 8, g.ld32(sp + 8));     // lw $a1,0x8($sp); sw $a1,0x8($a0)
    SET_GPR_S32(ctx, 29, static_cast<int32_t>(sp + 0x10)); // jr delay slot: addiu $sp,$sp,0x10
    g.ret();
}

// int Creature::bFarFromHome(): true when the squared distance from the creature's
// position at +0x10 to its home position at +0x308 exceeds the squared radius at
// +0x314 (c.lt.s $f2,$f0; bc1t returns 1 via its delay slot, the daddu
// fall-through returns 0). The fcr31 update is mirrored because the guest may
// rely on the flags afterwards.
void creatureBFarFromHome(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(24);
    const uint32_t self = g.arg(0);
    float f0 = FPU_SUB_S(g.ldf(self + 0x10), g.ldf(self + 0x308)); // sub.s $f0,$f0,$f2 (x)
    float f3 = FPU_SUB_S(g.ldf(self + 0x14), g.ldf(self + 0x30c)); // sub.s $f3,$f3,$f5 (y)
    float f1 = FPU_SUB_S(g.ldf(self + 0x18), g.ldf(self + 0x310)); // sub.s $f1,$f1,$f4 (z)
    float f2 = g.ldf(self + 0x314);                                 // lwc1 $f2,0x314($a0)
    f0 = FPU_MUL_S(f0, f0); // mul.s $f0,$f0,$f0
    f3 = FPU_MUL_S(f3, f3); // mul.s $f3,$f3,$f3
    f2 = FPU_MUL_S(f2, f2); // mul.s $f2,$f2,$f2
    f1 = FPU_MUL_S(f1, f1); // mul.s $f1,$f1,$f1
    f0 = FPU_ADD_S(f0, f3); // add.s $f0,$f0,$f3
    f0 = FPU_ADD_S(f0, f1); // add.s $f0,$f0,$f1
    ctx->fcr31 = FPU_C_OLT_S(f2, f0) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    g.ret((ctx->fcr31 & 0x800000) ? 1u : 0u); // bc1t -> addiu 1; daddu fall-through -> 0
}

// int Creature::getModel(): the model object is the word at +0x24; the returned
// handle is the word at +0xC of that (lw in the jr $ra delay slot).
void creatureGetModel(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(3);
    const uint32_t model = g.ld32(g.arg(0) + 0x24); // lw $v1,0x24($a0)
    g.ret(g.ld32(model + 0xc));                    // delay slot: lw $v0,0xC($v1)
}

// int Creature::msgMoveCollision(GameObject **list) (0x113738): walks the null-terminated
// object list; reads only, and $v0 is 0 on every exit path.
void creatureMsgMoveCollision(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    uint32_t list;
    if (ctx->pc == 0x113738u)
    {
        g.charge(13);
        list = g.arg(1);
        if (g.ld32(list) == 0) // lw $v0,0($a1) + beqz: empty list, done with $v0 = 0
        {
            g.ret(0);
            return;
        }
        list += 4;             // addiu $a1,$a1,4
    }
    else                       // checkpoint resume at the loop head: state is already in ctx
    {
        list = GPR_U32(ctx, 5);
    }
    for (;;)
    {
        if (g.ld32(list) == 0) // lw $v0,0($a1) + bnel not taken: done, $v0 = 0
            break;
        list += 4;             // bnel delay slot: addiu $a1,$a1,4 (only when taken)
        SET_GPR_U32(ctx, 5, list);
        if (g.backedge(0x113748, 9))
            return;            // checkpoint may yield at the loop head
    }
    g.ret(0);
}

// void netClearContact(): zeroes nmPartners-count (global at gp-0x4194, 0x48385c) words
// with stride 0x44e0 from 0x4e6750 up; the count global itself is left untouched.
void netClearContact(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    int32_t count;
    uint32_t addr;
    if (ctx->pc == 0x135238u)
    {
        g.charge(15);
        count = static_cast<int32_t>(g.ld32(0x48385c)); // lw $v1,-0x4194($gp): nmPartners
        if (count <= 0)                                 // blez $v1: nothing to clear
        {
            g.ret();
            return;
        }
        addr = 0x4e6750; // lui 0x4e + addiu 0x2280 + addiu 0x44d0
    }
    else                 // checkpoint resume at the loop head: state is already in ctx
    {
        count = GPR_S32(ctx, 3);
        addr = GPR_U32(ctx, 2);
    }
    for (;;)
    {
        count -= 1;          // addiu $v1,$v1,-1
        g.st32(addr, 0);     // sw $zero,0($v0)
        const bool taken = count != 0; // bnez $v1
        addr += 0x44e0;      // bnez delay slot: addiu $v0,$v0,0x44e0 (generated: runs always)
        SET_GPR_S32(ctx, 3, count);
        SET_GPR_U32(ctx, 2, addr);
        if (!taken)
            break;
        if (g.backedge(0x135250, 11))
            return;          // checkpoint may yield at the loop head
    }
    g.ret();
}

} // namespace

HALOGEN_GAME_FUNC(0x112e08, creatureBExitStatePersueIdle, Int);
HALOGEN_GAME_FUNC(0x113708, creatureMsgCollisionWorld, Void);
HALOGEN_GAME_FUNC(0x1128a8, creatureSetAnimEventFlags, Void);
HALOGEN_GAME_FUNC(0x113460, creatureResetRouting, Int);
HALOGEN_GAME_FUNC(0x113488, creatureMsgRoute, Int);
HALOGEN_GAME_FUNC(0x113200, creatureGetCurrentRoutePoint, Void);
HALOGEN_GAME_FUNC(0x112da8, creatureBFarFromHome, Int);
HALOGEN_GAME_FUNC(0x30d570, creatureGetModel, Int);
HALOGEN_GAME_FUNC(0x113738, creatureMsgMoveCollision, Int);
HALOGEN_GAME_FUNC(0x135238, netClearContact, Void);
