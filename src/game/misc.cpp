// Small game-side helpers: object RNG, list copy hook, param state.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;
using halogen::grind::generatedFunction;

constexpr uint32_t kGameObjectRandSeed = 0x44; // u32 per-object LCG state
constexpr uint32_t kRandMul = 0x19660d;        // Numerical Recipes LCG
constexpr uint32_t kRandAdd = 0x3c6ef35f;
constexpr uint32_t kCopyObject = 0x48451c;     // void *copyObject
constexpr uint32_t kPauseFlag = 0x483829;      // char pause flag (gp - 0x41C7)
constexpr uint32_t kPauseIndex = 0x486cc5;     // uchar pause-stack index (gp - 0xD2B)
constexpr uint32_t kPauseSavedFlag = 0x483f14; // uchar saved pause flag (gp - 0x3ADC)
constexpr uint32_t kPauseGate = 0x483f30;      // int pause gate (gp - 0x3AC0)
constexpr uint32_t kPauseResetFlag = 0x484300; // uchar pause reset flag (gp - 0x36F0)
constexpr uint32_t kPauseArray = 0x486cc0;   // uchar saved-pause slots (gp - 0xD30)
constexpr uint32_t kPauseCountdown = 0x483f1c; // int pause countdown (gp - 0x3AD4)
constexpr uint32_t kProgressFlag = 0x486ca0;   // progress flag, cleared by startProgress (gp - 0xD50)
constexpr uint32_t kGameRampF1 = 0x48068c;     // float ramp factor (gp - 0x7364)
constexpr uint32_t kGameRampF0 = 0x484cac;     // float ramp factor (gp - 0x2D44)
constexpr uint32_t kCloseToCameraFocus = 0x37ee90; // global float pair x,y used by gameCloseToCamera
constexpr uint32_t kBrowserUndoSrc = 0x7f7fc0;     // 64-byte browser undo block source
constexpr uint32_t kBrowserUndoDst = 0x8d1500;     // copy destination of prepareBrowserUndo
constexpr uint32_t kGameLinePoints = 0x8d57a8; // gameLinePath point table (lui 0x8D + 0x57A8)

// unsigned GameObject::eRand(): steps the object's LCG and returns the high 16 bits.
void GameObject_eRand(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(10);
    const uint32_t seedAddr = g.arg(0) + kGameObjectRandSeed;
    const uint32_t seed = g.ld32(seedAddr) * kRandMul + kRandAdd;
    g.st32(seedAddr, seed);
    g.ret(seed >> 16);
}

// void listSetCopyObject(void *object)
void listSetCopyObject(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st32(kCopyObject, g.arg(0));
    g.ret();
}

// int paramRunning(): the param tweak menu is compiled out of the retail build.
void paramRunning(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(0);
}

// void __static_initialization_and_destruction_0(): an empty ctor hook; compiles to jr $ra.
void staticInitEmpty0(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

// void memCheckHeapReal(const char *, int): a debug heap check compiled out of the retail build.
void memCheckHeapReal(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

// void gameLineDebugDraw(): line debug drawing compiled out of the retail build.
void gameLineDebugDraw(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

// Empty __static_initialization_and_destruction_0 hooks (bare jr $ra), one per TU.
#define EMPTY_STATIC_INIT(name) \
    void name(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) \
    { \
        Guest g{rdram, ctx, runtime}; \
        g.charge(2); \
        g.ret(); \
    }
EMPTY_STATIC_INIT(staticInitEmpty1) // 0x15e008
EMPTY_STATIC_INIT(staticInitEmpty2) // 0x16c548
EMPTY_STATIC_INIT(staticInitEmpty3) // 0x18e300
EMPTY_STATIC_INIT(staticInitEmpty4) // 0x191098
EMPTY_STATIC_INIT(staticInitEmpty5) // 0x280480
#undef EMPTY_STATIC_INIT

// int __static_initialization_and_destruction_0(int init, int destroy): guard hook whose
// initialization was compiled away; runs an empty 32-step countdown and returns -1.
void staticInitCountdown(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc != 0x2c5778u) // checkpoint resume at the countdown head: $v0/$v1 already in ctx
    {
        for (;;)
        {
            const bool taken = GPR_S32(ctx, 2) != GPR_S32(ctx, 3); // bne $v0,$v1
            SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) - 0x20);           // delay slot: addiu $v0 (always)
            if (!taken)
                break;
            if (g.backedge(0x2c57a0, 14))
                return;         // checkpoint may yield at the loop head
        }
        g.ret(0xFFFF);
        return;
    }
    g.charge(20);
    if (GPR_U64(ctx, 5) != 0xFFFFu) // bne $a1,$v0: not a destruction request
    {
        g.ret(0xFFFF);
        return;
    }
    if (GPR_U64(ctx, 4) != 1u)    // bne $a0,$v0: not an initialization request
    {
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(0xFFFF)); // delay slot: ori $v0 (always)
        g.ret(0xFFFF);
        return;
    }
    SET_GPR_S32(ctx, 2, 0x1FF - 0x20); // addiu $v0,$zero,0x1FF; addiu $v0,$v0,-0x20
    SET_GPR_S32(ctx, 3, -1);           // addiu $v1,$zero,-1
    for (;;)
    {
        const bool taken = GPR_S32(ctx, 2) != GPR_S32(ctx, 3); // bne $v0,$v1
        SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) - 0x20);           // delay slot: addiu $v0 (always)
        if (!taken)
            break;
        if (g.backedge(0x2c57a0, 14))
            return;         // checkpoint may yield at the loop head
    }
    g.ret(0xFFFF);          // ori $v0,$zero,0xFFFF; jr $ra
}

// int __static_initialization_and_destruction_0(int init, int destroy): guard hook that, when
// called as (1, 0xFFFF), runs two nested empty countdowns (outer 0x95 steps, inner 0x3F each)
// and returns -1; any other arguments return immediately (0xFFFF or 1 in $v0).
void staticInitNestedCountdown(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    bool headAddiu; // 0x163768 (addiu $v0,$v0,-1) runs before the inner check or not
    if (ctx->pc == 0x16376cu) // checkpoint resume at the inner check (0x16376c): skip the addiu
    {
        headAddiu = false;
    }
    else
    {
        if (ctx->pc != 0x163768u) // fresh call (or any pc the generated switch treats as default)
        {
            g.charge(26); // eeCharge(26) then the guards
            SET_GPR_U64(ctx, 2, GPR_U64(ctx, 0) | 0xFFFFu); // ori $v0,$zero,0xFFFF
            if (GPR_U64(ctx, 5) != GPR_U64(ctx, 2))         // bne $a1,$v0: not a destruction call
            {
                g.ret();
                return;
            }
            SET_GPR_S32(ctx, 2, 1);          // addiu $v0,$zero,1
            if (GPR_U64(ctx, 4) != GPR_U64(ctx, 2)) // bne $a0,$v0: not an initialization call
            {
                g.ret();
                return;
            }
            SET_GPR_S32(ctx, 4, 0x95);       // addiu $a0,$zero,0x95: outer countdown
            SET_GPR_S32(ctx, 3, -1);         // addiu $v1,$zero,-1
            SET_GPR_S32(ctx, 2, 0x3F);       // addiu $v0,$zero,0x3F: inner countdown
        }
        headAddiu = true; // fresh entry or resume at 0x163768: run its addiu first
    }
    for (;;)
    {
        if (headAddiu)
        {
            SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) - 1); // 0x163768: addiu $v0,$v0,-1
            headAddiu = false;
        }
        while (GPR_U64(ctx, 2) != GPR_U64(ctx, 3))   // 0x163780: bnel $v0,$v1
        {
            SET_GPR_S32(ctx, 2, GPR_S32(ctx, 2) - 1); // 0x163784 delay: addiu $v0,$v0,-1
            if (g.backedge(0x16376c, 15))
                return;         // checkpoint may yield at the inner check
        }
        SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) - 1);    // 0x163788: addiu $a0,$a0,-1
        if (GPR_U64(ctx, 4) == GPR_U64(ctx, 3))     // 0x163798: bnel $a0,$v1 not taken: done
            break;
        SET_GPR_S32(ctx, 2, 0x3F);                  // 0x16379c delay: addiu $v0,$zero,0x3F
        if (g.backedge(0x163768, 5))
            return;         // checkpoint may yield at the inner head
        headAddiu = true;
    }
    g.ret();                 // jr $ra: $v0 holds -1 (last inner countdown value)
}

// int __static_initialization_and_destruction_0(): empty hook returning -1 (ori $v0, 0xFFFF).
void staticInitNegOne(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(0xFFFF);
}

// int __static_initialization_and_destruction_0(): empty hook returning -1 (ori $v0, 0xFFFF).
void staticInitNegTwo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(0xFFFF);
}

// int playerSelectionRunning(): the player-selection screen is up.
void playerSelectionRunning(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(g.ld32(0x485ec4));
}

// int jumpGateJumping(): the jump-gate transition is running.
void jumpGateJumping(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret(g.ld32(0x486030));
}

// void objectSetCreateByNameFunction(void *fn): stores the create-by-name callback.
void objectSetCreateByNameFunction(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st32(0x486894, g.arg(0));
    g.ret();
}

// void VIKeyboard::VIKeyboard(): resets the virtual keyboard object's slot 4 to -1.
void viKeyboardCtor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(3);
    g.st32(g.arg(0) + 4, 0xFFFFFFFF);
    g.ret();
}

// int VIKeyboard::DequeueKeyEvent(VIConsoleKey *out): if the key queue (count at +12, a
// 2-byte-per-entry buffer pointer at +8) is non-empty, copy the first entry to out, decrement
// the count, then shift every remaining entry down one slot (2 bytes). Returns 1 when an entry
// was dequeued, 0 when the queue was empty. Mirrors the generated control flow, including the
// delay-slot stores that run on both branch paths.
void dequeueKeyEvent(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc != 0x2cc0e8u) // checkpoint resume at the shift-loop head: state is already in ctx
    {
        g.charge(30);
        const uint32_t kb = g.arg(0);
        const uint32_t out = g.arg(1);
        uint32_t v0 = g.ld32(kb + 12);            // lw $v0,0xC($a0): count
        SET_GPR_U64(ctx, 6, 0);                   // 0x2cc0b8 delay: daddu $a2,$zero,$zero (always): index = 0
        if (v0 == 0)                              // beqz $v0 taken: empty queue
        {
            SET_GPR_S32(ctx, 2, 0);               // jr delay: daddu $v0,$zero,$zero -> 0
            g.ret();
            return;
        }
        const uint32_t buf = g.ld32(kb + 8);      // lw $v1,0x8($a0): buffer pointer
        g.st8(out, g.ld8(buf));                   // sb $v0,0($a1): out[0] = buf[0]
        g.st8(out + 1, g.ld8(buf + 1));           // sb $a3,1($a1): out[1] = buf[1]
        v0 = g.ld32(kb + 12) - 1;                 // lw + addiu $v0,$v0,-1: count-1
        g.st32(kb + 12, v0);                      // 0x2cc0dc delay: sw $v0,0xC($a0) (always)
        if (static_cast<int32_t>(v0) <= 0)        // blez $v0 taken (count was 1)
        {
            SET_GPR_S32(ctx, 2, 1);               // jr delay: addiu $v0,$zero,1 -> 1
            g.ret();
            return;
        }
        SET_GPR_U32(ctx, 2, buf);                 // 0x2cc0e0: lw $v0,0x8($a0): buf for the loop
    }
    for (;;) // label_2cc0e8: live in ctx, $a2 (reg 6) = slot index, $v0 (reg 2) = buf
    {
        const uint32_t a2 = GPR_U32(ctx, 6);
        const uint32_t buf = GPR_U32(ctx, 2);
        const uint32_t v1 = (a2 << 1) + buf;      // sll $v1,$a2,1 ; addu $v1,$v1,$v0
        SET_GPR_S32(ctx, 6, static_cast<int32_t>(a2 + 1)); // addiu $a2,$a2,1
        g.st8(v1, g.ld8(v1 + 2));                 // sb $v0,0($v1): shift entry down one slot
        g.st8(v1 + 1, g.ld8(v1 + 3));             // sb $a1,1($v1)
        const uint32_t count = g.ld32(GPR_U32(ctx, 4) + 12); // lw $v0,0xC($a0): remaining count
        const bool taken = GPR_S64(ctx, 6) < static_cast<int64_t>(static_cast<int32_t>(count));
        if (!taken)                               // bnel $v0,$zero not taken: a2 >= count
            break;
        if (g.backedge(0x2cc0e8, 22))
            return;          // checkpoint may yield at the loop head
    }
    SET_GPR_S32(ctx, 2, 1);   // 0x2cc114: jr $ra, delay addiu $v0,$zero,1 -> 1
    g.ret();
}

// void SkillRegeneration::initRamps(): sets the regeneration skill's ramp fields.
void skillRegenerationInitRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    const float rate = g.ldf(0x482e48); // global ramp rate (gp - 0x4BA8)
    g.st16(g.arg(0) + 0xe, 1);
    g.stf(g.arg(0) + 0x24, rate);
    g.st16(g.arg(0) + 0x18, 10);
    g.ret();
}

// void scriptClear(): clears the script system's running state.
void scriptClear(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    g.st32(0x486b98, 0); // gp - 0xE58
    g.st32(0x486b9c, 0); // gp - 0xE54
    g.st32(0x485088, 0); // gp - 0x2968
    g.ret();
}

// void scriptSuperClear(): scriptClear plus a hard reset of the 0x7D55E8 flag.
void scriptSuperClear(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(6);
    g.st32(0x486b98, 0);
    g.st8(0x7d55e8, 0);
    g.st32(0x486b9c, 0);
    g.st32(0x485088, 0);
    g.ret();
}

// int convertEnd(int x): byteswaps a 32-bit value (endianness conversion).
void convertEnd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(10);
    const uint32_t x = g.arg(0);
    const uint32_t swapped = (x << 24) | ((x & 0xff00u) << 8) | ((x >> 8) & 0xff00u) | (x >> 24);
    g.ret(swapped);
}

// void newMode(int mode, int flag): stores mode in a global; with flag == 0 it also
// saves the previous value one slot down and clears a third slot.
void newMode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    if (g.arg(1) != 0)
    {
        g.st32(0x486c34, g.arg(0)); // gp - 0xDBC
    }
    else
    {
        const uint32_t prev = g.ld32(0x486c34); // gp - 0xDBC
        g.st32(0x486c38, prev); // gp - 0xDB8
        g.st32(0x486c34, g.arg(0));
        g.st32(0x486c3c, 0); // gp - 0xDB4
    }
    g.ret();
}

// int netPlayerIsLocal(int player): 1 for local players; otherwise the player's
// network flag byte from the per-player table.
void netPlayerIsLocal(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    const int32_t limit = (int32_t)g.ld32(0x48385c); // gp - 0x4194
    if ((int32_t)g.arg(0) >= limit) // slt + beqz: a0 >= limit returns 1
    {
        g.ret(1);
        return;
    }
    const uint32_t prod = (uint32_t)((int64_t)(int32_t)g.arg(0) * (int64_t)0x44e0);
    const int8_t flag = g.lds8(0x4e0000u + prod + 0x6754u);
    g.ret((uint32_t)(int32_t)flag);
}

// int netPlayerIsConnected(int player): 1 while the global net flag byte
// (gp - 0x41C7) is zero; else 0 once `player` reaches the limit word at
// 0x48385c; else the connection byte one past netPlayerIsLocal's status byte
// (0x4e0000 + player*0x44E0 + 0x6755), returned as 1 when that byte is zero
// (sltiu $v0,$v0,1; a negative byte fails the unsigned compare).
void netPlayerIsConnected(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(15);
    const int32_t flag = g.lds8(0x483829); // lb $v1,-0x41C7($gp)
    if (flag == 0) // beqz $v1
    {
        g.ret(1); // delay slot: addiu $v0,$zero,1
        return;   // explicit return: no fall-through into the slt path
    }
    const int32_t limit = static_cast<int32_t>(g.ld32(0x48385c)); // lw $v1,-0x4194($gp)
    if (g.sarg(0) >= limit) // slt + beqz: a0 >= limit returns 0
    {
        g.ret(0); // delay slot: daddu $v0,$zero,$zero
        return;
    }
    const uint32_t prod = (uint32_t)((int64_t)(int32_t)g.arg(0) * (int64_t)0x44e0); // mult
    const int8_t b = g.lds8(0x4e0000u + prod + 0x6755u); // lb $v0,0x6755($v0)
    g.ret(static_cast<uint32_t>(static_cast<uint32_t>(b) < 1u ? 1u : 0u)); // sltiu
}

// int netGetCameraCustomControl(int idx): when the global net flag byte
// (gp - 0x41C7 = 0x483829) is nonzero, returns bit 0 of the halfword at
// gp - 0x11E0 + idx*2 (lhu; andi $v0,$v0,1 in the jr $ra delay slot); the
// bnez delay slot doubles idx first. With the flag zero it loads the camera
// pointer from gp - 0x2AA0, XORs the word at +0x34 with 1 and returns 1 when
// that value is nonzero (sltu $v0,$zero,$v0 delay slot). Re-entry at 0x135398
// skips the charge, the flag test and the idx doubling.
void netGetCameraCustomControl(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    uint32_t idx = g.arg(0);
    if (ctx->pc != 0x135398)              // normal entry at 0x135378
    {
        g.charge(12);
        if (g.lds8(0x483829) != 0)       // lb $v0,-0x41C7($gp); bnez -> table path
        {
            idx <<= 1;                   // bnez delay slot: sll $a0,$a0,1
            g.ret(g.ld16(0x486810 + idx * 2) & 1); // lhu; jr delay slot: andi $v0,$v0,1
            return;
        }
        const uint32_t cam = g.ld32(0x484f50);     // lw $v1,-0x2AA0($gp)
        const uint64_t x = static_cast<uint64_t>(static_cast<int32_t>(g.ld32(cam + 0x34))) ^ 1u;
        g.ret(x != 0 ? 1u : 0u);         // xori $v0,$v0,1; jr delay slot: sltu $v0,$zero,$v0
        return;
    }
    // label_135398
    g.ret(g.ld16(0x486810 + idx * 2) & 1); // lhu; andi delay slot
}

// int netGetLocalPlayerNm(int player): returns player unchanged while the global
// net flag byte (gp - 0x41C7 = 0x483829) is zero. With the flag set it scans the
// per-player table from 0x4e6754 with stride 0x44e0 for `limit` entries (the word
// at gp - 0x4194 = 0x48385c, loaded in the bnez delay slot): each entry whose
// first byte is nonzero decrements player, and once player hits -1 the current
// index comes back; a zero byte only advances the index. Scan exhausted: -1.
void netGetLocalPlayerNm(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(27);
    SET_GPR_S32(ctx, 2, g.lds8(0x483829));                 // lb $v0,-0x41C7($gp)
    const bool flagSet = GPR_U64(ctx, 2) != 0u;           // bnez $v0
    SET_GPR_S32(ctx, 5, static_cast<int32_t>(g.ld32(0x48385c))); // bnez delay: lw $a1,-0x4194($gp)
    if (!flagSet)
    {
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 4));             // jr delay: move $v0,$a0
        g.ret();
        return;
    }
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 0));                 // 0x13545c blez delay: move $v1,$zero
    if (GPR_S64(ctx, 5) <= 0)                             // blez $a1: empty table
    {
        g.ret(0xFFFFFFFFu);                              // jr delay: addiu $v0,$zero,-1
        return;
    }
    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 5));                // 0x135464 move $a2,$a1: limit
    SET_GPR_S32(ctx, 7, -1);                             // 0x13546c addiu $a3,$zero,-1
    SET_GPR_S32(ctx, 5, 0x4E6754);                       // 0x135470 addiu $a1: table base
    SET_GPR_S32(ctx, 2, g.lds8(0x4E6754));               // 0x135474 lb $v0,0($a1)
    for (;;)                                             // loop head 0x135478
    {
        const bool zero = GPR_U64(ctx, 2) == 0u;        // beqz $v0: empty entry
        SET_GPR_S32(ctx, 5, ADD32(GPR_U32(ctx, 5), 0x44E0)); // delay: addiu $a1,$a1,0x44e0
        if (!zero)
        {
            SET_GPR_S32(ctx, 4, ADD32(GPR_U32(ctx, 4), 0xFFFFFFFFu)); // 0x135480 addiu $a0,-1
            if (GPR_U64(ctx, 4) == GPR_U64(ctx, 7))     // beq $a0,$a3 -> 0x135450
            {
                ctx->pc = 0x135450u;
                if (runtime->eeCheckpointDue(15u))
                    return;                             // resume in the generated code at 0x135450
                SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3));  // 0x135454 delay: move $v0,$v1
                g.ret();
                return;
            }
        }
        SET_GPR_S32(ctx, 3, ADD32(GPR_U32(ctx, 3), 1)); // 0x13548c addiu $v1,$v1,1
        const bool again = GPR_S64(ctx, 3) < GPR_S64(ctx, 6); // slt $v0,$v1,$a2
        SET_GPR_U64(ctx, 2, again ? 1u : 0u);
        if (!again)
            break;                                      // bnezl not taken -> 0x13549c
        SET_GPR_S32(ctx, 2, g.lds8(GPR_U32(ctx, 5)));  // 0x135498 delay: lb $v0,0($a1)
        if (g.backedge(0x135478u, 3u))
            return;                                     // checkpoint may yield at the loop head
    }
    g.ret(0xFFFFFFFFu);                               // 0x13549c jr delay: addiu $v0,$zero,-1
}

// int netRegisterMessageHandler(void (*handler)(int, uchar)): registers handler in the
// 16-slot word table at 0x4F3ED0 (lui 0x4F + addiu 0x3ED0). The first pass scans all 16
// slots for an existing registration of handler (11 cycles per step) and returns that
// index. Not found: slot 0 is rechecked -- empty, register there and return 0; else
// slots 1..15 are scanned for the first empty one (13 cycles per step), registered and
// its index returned. All 16 full: handler is written to the word just past the table
// (0x4F3F10) and 16 returned.
void netRegisterMessageHandler(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(39);
    constexpr uint32_t kTable = 0x4F3ED0; // 16 handler slots (0x4F0000 + 0x3ED0)
    const uint64_t handler = GPR_U64(ctx, 4);        // $a0, compared as full 64-bit words

    for (uint32_t i = 0;; ++i)                       // 0x134ed8: look for an existing registration
    {
        SET_GPR_S32(ctx, 2, (int32_t)g.ld32(kTable + i * 4u)); // lw $v0,0($a1)
        if (GPR_U64(ctx, 2) == handler)              // beq $v0,$a0: already registered
        {
            g.ret(i);                                // jr delay: daddu $v0,$a2,$zero
            return;
        }
        if (i + 1 >= 16)                            // slti $v0,$a2,0x10: all 16 checked
            break;
        if (g.backedge(0x134ED8u, 11u))             // bnel taken: charge 11, next slot
            return;                                 // checkpoint may yield at the loop head
    }

    // 0x134efc: no match; the scan restarts at slot 0 ($a2 reset there).
    if (g.ld32(kTable) == 0)                        // beqz $v0: empty slot 0 ($a3 = 0 delay)
    {
        g.st32(kTable, g.arg(0));                   // 0x134f5c jr delay: sw $a0,0($v1)
        g.ret(0);                                   // $a2 was reset to 0 at 0x134f00
        return;
    }

    for (uint32_t i = 1;; ++i)                      // 0x134f18: first empty slot ($t0 = table)
    {
        if (i >= 16)                                // slti taken -> beqz: table full, write past end
        {
            g.st32(kTable + 64u, g.arg(0));         // v1 = 0x4F3ED0 + 16*4; sw $a0 (jr delay)
            g.ret(16);
            return;
        }
        if (g.ld32(kTable + i * 4u) == 0)           // lw; bnel not taken: empty slot found
        {
            g.st32(kTable + i * 4u, g.arg(0));      // v1 = table + i*4; sw $a0 (jr delay)
            g.ret(i);
            return;
        }
        if (g.backedge(0x134F18u, 13u))             // bnel taken: charge 13, next slot
            return;                                 // checkpoint may yield at the loop head
    }
}

// int netRegisterPacketHandler(void (*handler)(int, uchar)): same shape as
// netRegisterMessageHandler, for the 4-slot packet table at 0x4F3F10 (lui 0x4F +
// addiu 0x3F10, right after the message-handler table). Scans the 4 slots for an
// existing registration (11 cycles per step) and returns its index; else slot 0
// empty -> register there, return 0; else first empty of slots 1..3 (13 cycles per
// step), register, return index. All 4 full: writes to the word just past the table
// (0x4F3F20) and returns 4.
void netRegisterPacketHandler(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(39);
    constexpr uint32_t kTable = 0x4F3F10; // 4 packet-handler slots
    const uint64_t handler = GPR_U64(ctx, 4);        // $a0, compared as full 64-bit words

    for (uint32_t i = 0;; ++i)                       // 0x135078: look for an existing registration
    {
        SET_GPR_S32(ctx, 2, (int32_t)g.ld32(kTable + i * 4u)); // lw $v0,0($a1)
        if (GPR_U64(ctx, 2) == handler)              // beq $v0,$a0: already registered
        {
            g.ret(i);                                // jr delay: daddu $v0,$a2,$zero
            return;
        }
        if (i + 1 >= 4)                             // slti $v0,$a2,0x4: all 4 checked
            break;
        if (g.backedge(0x135078u, 11u))             // bnel taken: charge 11, next slot
            return;                                 // checkpoint may yield at the loop head
    }

    // 0x13509c: no match; the scan restarts at slot 0 ($a2 reset there).
    if (g.ld32(kTable) == 0)                        // beqz $v0: empty slot 0 ($a3 = 0 delay)
    {
        g.st32(kTable, g.arg(0));                   // 0x1350fc jr delay: sw $a0,0($v1)
        g.ret(0);                                   // $a2 was reset to 0 at 0x1350a0
        return;
    }

    for (uint32_t i = 1;; ++i)                      // 0x1350b8: first empty slot ($t0 = table)
    {
        if (i >= 4)                                 // slti taken -> beqz: table full, write past end
        {
            g.st32(kTable + 16u, g.arg(0));         // v1 = 0x4F3F10 + 4*4; sw $a0 (jr delay)
            g.ret(4);
            return;
        }
        if (g.ld32(kTable + i * 4u) == 0)           // lw; bnel not taken: empty slot found
        {
            g.st32(kTable + i * 4u, g.arg(0));      // v1 = table + i*4; sw $a0 (jr delay)
            g.ret(i);
            return;
        }
        if (g.backedge(0x1350B8u, 13u))             // bnel taken: charge 13, next slot
            return;                                 // checkpoint may yield at the loop head
    }
}

// void wakeMonster(GameObject *go): clears bit 4 of the byte at go+0x23A for a monster
// whose flags (go+0xC) have bit 5 set but bit 6 clear.
void wakeMonster(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    const uint32_t go = g.arg(0);
    const uint32_t flags = g.ld32(go + 0xC);
    if ((flags & 0x20) && !(flags & 0x40))
        g.st8(go + 0x23a, g.ld8(go + 0x23a) & 0xef);
    g.ret();
}

// void staticInitGuard1(int p, int priority): GCC global-ctor guard; zeroes a flag
// global when it runs with (1, 0xFFFF).
void staticInitGuard1(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(8);
    if (g.arg(0) == 1u && g.arg(1) == 0xffffu)
        g.st32(0x8d5570, 0);
    g.ret();
}

// void staticInitGuard2(int p, int priority): GCC global-ctor guard; copies a global
// pointer when it runs with (1, 0xFFFF).
void staticInitGuard2(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(9);
    if (g.arg(0) == 1u && g.arg(1) == 0xffffu)
        g.st32(0x6e93d0, g.ld32(0x4844c8)); // src: gp - 0x3528
    g.ret();
}

// 64-bit guest loads/stores from the traced 32-bit ops (ldl/ldr/sdl/sdr need them).
uint64_t ld64(Guest &g, uint32_t a)
{
    return static_cast<uint64_t>(g.ld32(a)) | (static_cast<uint64_t>(g.ld32(a + 4)) << 32);
}

void st64(Guest &g, uint32_t a, uint64_t v)
{
    g.st32(a, static_cast<uint32_t>(v));
    g.st32(a + 4, static_cast<uint32_t>(v >> 32));
}

// int pushPause(): pushes the pause state; returns the previous index byte when already paused.
void pushPause(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(17);
    const int32_t flag = g.lds8(kPauseFlag); // lb $v0,-0x41C7($gp)
    if (flag != 0)
    {
        g.ret(g.ld8(kPauseIndex)); // bnez delay slot: lbu $v0,-0xD2B($gp)
        return;
    }
    const int32_t index = g.lds8(kPauseIndex);    // lb $a1,-0xD2B($gp)
    const uint8_t saved = g.ld8(kPauseSavedFlag); // lbu $v1,-0x3ADC($gp)
    const uint32_t gate = g.ld32(kPauseGate);     // lw $a0,-0x3AC0($gp)
    g.st8(0x4879f0 + static_cast<uint32_t>(index) - 0xd30, saved); // sb $v1,-0xD30($a1+$gp)
    g.st8(kPauseIndex, static_cast<uint8_t>(flag + 1)); // delay slot: sb $v0,-0xD2B($gp), always
    if (gate != 0)
    {
        g.ret(1);
        return;
    }
    g.st8(kPauseResetFlag, 1);  // sb $v0,-0x36F0($gp)
    g.st32(kPauseSavedFlag, 1); // sw $v1,-0x3ADC($gp)
    g.ret(1);
}

// int popPause(int arg): pops the pause stack; returns the index byte while paused,
// else restores the saved pause state and returns 60.
void popPause(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(25);
    const int32_t flag = g.lds8(kPauseFlag); // lb $v0,-0x41C7($gp)
    const uint32_t idx = g.ld8(kPauseIndex); // bnez delay slot: lbu $v0,-0xD2B($gp), always
    if (flag != 0)
    {
        g.ret(idx);
        return;
    }
    const int32_t indexNew = static_cast<int32_t>(idx) - 1; // addiu $v0,$v0,-1
    const int8_t sb = static_cast<int8_t>(indexNew);        // sll/sra 24 pair -> $v1
    g.st8(kPauseIndex, static_cast<uint8_t>(indexNew));     // sb $v0,-0xD2B($gp)
    if (g.arg(0) != 0) // beqz $a0: clear the popped slot too
        g.st8(kPauseArray + static_cast<uint32_t>(sb), 0); // addu $at,$v1,$gp; sb $zero,-0xD30($at)
    const uint32_t addr = kPauseArray + static_cast<uint32_t>(sb); // delay-slot sll + sra, addu
    const int32_t savedS = g.lds8(addr); // lb $a0,0($v0)
    const uint8_t savedU = g.ld8(addr);  // lbu $v0,0($v0)
    g.st32(kPauseSavedFlag, savedS);     // bnez delay slot: sw $a0,-0x3ADC($gp), always
    if (g.ld32(kPauseGate) == 0)         // bnez $v1 not taken
        g.st8(kPauseResetFlag, savedU);  // sb $v0,-0x36F0($gp)
    if (savedS != 0)
    {
        g.ret(60); // bnez $a0 delay slot: addiu $v0,$zero,0x3C
        return;
    }
    g.st32(kPauseCountdown, 60); // sw $v0,-0x3AD4($gp)
    g.ret(60);
}

// void startProgress(): clears the progress flag; the sw $zero in the jr $ra
// delay slot stores to -0xD50($gp).
void startProgress(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.st32(kProgressFlag, 0); // sw $zero,-0xD50($gp), jr $ra delay slot
    g.ret();
}

// void prepareBrowserUndo(): copies the 64-byte undo block from 0x7F7FC0 to
// 0x8D1500. The generated code is four unrolled ldl/ldr + sdl/sdr pairs; both
// addresses are qword-aligned, so every pair collapses to one READ64/WRITE64
// (each store even repeats the same qword right after its sdl).
void prepareBrowserUndo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(37);
    for (uint32_t off = 0; off < 64; off += 8)
        WRITE64(kBrowserUndoDst + off, READ64(kBrowserUndoSrc + off));
    g.ret();
}

// int gameLineGetNextPoint(gameLinePathState *state, int offset, Point3 *out): walks the
// path table `offset` points past state's index and writes that point to *out.
void gameLineGetNextPoint(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(20);
    const uint32_t state = g.arg(0);
    uint32_t v1 = g.ld32(state + 0x1c); // lw $v0,0x1C($a0): point index
    const uint32_t pos = g.ld32(state + 0x20); // lw $a3,0x20($a0)
    const uint32_t entry = g.ld32(kGameLinePoints + (v1 << 2)); // lw $t0,0x57A8(...)
    const int32_t dividend = static_cast<int32_t>(pos + static_cast<uint32_t>(g.arg(1))); // addu
    const int32_t divisor = static_cast<int32_t>(g.ld32(entry + 4)); // lw $a0,4($t0)
    v1 = g.ld32(entry + 0x14); // lw $v1,0x14($t0)
    // div $a3,$a0 -> mfhi $v0; LO/HI are not compared, so recompute the remainder.
    int64_t hi;
    if (divisor != 0)
        hi = (divisor == -1 && dividend == INT32_MIN) ? 0 : dividend % divisor;
    else
        hi = dividend; // generated code: hi = sext(dividend) when divisor is 0
    // mfhi $v0; sll $v0,$v0,6 -> v0 = sext32(hi << 6)
    uint64_t v0 = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(
        static_cast<uint32_t>(hi) << 6)));
    v1 += static_cast<uint32_t>(v0); // addu $v1,$v1,$v0
    // ldl $v0,7($v1) / ldr $v0,0($v1): merge the unaligned 64-bit point into $v0.
    const uint32_t ldlAddr = (v1 + 7) & ~7u;
    const uint32_t ldlOff = (v1 + 7) & 7u;
    const uint32_t ldlShift = (7 - ldlOff) << 3;
    const uint64_t ldlKeep = ldlShift == 0 ? 0 : (1ull << ldlShift) - 1;
    v0 = (v0 & ldlKeep) | (ld64(g, ldlAddr) << ldlShift);
    const uint32_t ldrAddr = v1 & ~7u;
    const uint32_t ldrOff = v1 & 7u;
    const uint32_t ldrShift = ldrOff << 3;
    const uint64_t ldrKeep = ldrOff == 0 ? 0 : (~0ull << ((8 - ldrOff) << 3));
    v0 = (v0 & ldrKeep) | (ld64(g, ldrAddr) >> ldrShift);
    const uint32_t pointEnd = g.ld32(v1 + 8); // lw $a0,8($v1)
    // sdl $v0,7($a2) / sdr $v0,0($a2): write the point back unaligned.
    const uint32_t out = g.arg(2);
    const uint32_t sdlAddr = (out + 7) & ~7u;
    const uint32_t sdlOff = (out + 7) & 7u;
    const uint32_t sdlShift = (7 - sdlOff) << 3;
    const uint64_t sdlMask = ~0ull >> sdlShift;
    st64(g, sdlAddr, (ld64(g, sdlAddr) & ~sdlMask) | ((v0 >> sdlShift) & sdlMask));
    const uint32_t sdrAddr = out & ~7u;
    const uint32_t sdrOff = out & 7u;
    const uint32_t sdrShift = sdrOff << 3;
    const uint64_t sdrMask = ~0ull << sdrShift;
    st64(g, sdrAddr, (ld64(g, sdrAddr) & ~sdrMask) | ((v0 << sdrShift) & sdrMask));
    g.st32(out + 8, pointEnd); // jr delay slot: sw $a0,8($a2)
    SET_GPR_U64(g.ctx, 2, v0); // $v0 keeps the full 64-bit ldr result
    g.ret();
}

// void initPosition(gameLinePathState *state): finds the path point closest to the
// state position and records it. state+0x1C indexes the gameLinePath table at
// kGameLinePoints (0x8D57A8); the point header's +0x14 is the element array (stride
// 0x40, x/y/z floats) and +4 its count; *state is the position vector. Point 0's
// distance seeds $f3; elements 1..count-1 are measured (sqrt of the squared delta to
// the state position, 53 cycles per step) and a strictly smaller distance updates $f3
// and remembers the index in $t0. Exits: state+0x20 = best index ($t0; 0 when
// count <= 1, else the incoming $t0 when nothing improves on point 0) and the byte
// at state+0x11 = 1; returns 1.
void initPosition(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(60);
    const uint32_t st = g.arg(0);                     // $a3 = $a0: state
    uint32_t i = 1;                                  // $a2: element index, starts at 1
    const uint32_t base = g.ld32(st);                // lw $v1,0($a3): position vector
    const uint32_t sel = g.ld32(st + 0x1c) << 2;     // lw $v0,0x1C($a3); sll $v0,$v0,2
    const uint32_t pt = g.ld32(kGameLinePoints + sel); // lw $a0,0x57A8(0x8D0000+$v0)
    const uint32_t pts = g.ld32(pt + 0x14);          // lw $a1,0x14($a0): element array
    const int64_t count = (int64_t)(int32_t)g.ld32(pt + 4); // lw $v1,0x4($a0): count

    ctx->f[6] = g.ldf(base);                         // lwc1 $f6,0($v1)
    ctx->f[5] = g.ldf(base + 4);                    // lwc1 $f5,0x4($v1)
    ctx->f[0] = FPU_SUB_S(ctx->f[6], g.ldf(pts));   // sub.s $f0,$f6,$f0 ($f0 = [a1])
    ctx->f[2] = FPU_SUB_S(ctx->f[5], g.ldf(pts + 4)); // sub.s $f2,$f5,$f2
    ctx->f[4] = g.ldf(base + 8);                    // lwc1 $f4,0x8($v1)
    ctx->f[1] = FPU_SUB_S(ctx->f[4], g.ldf(pts + 8)); // sub.s $f1,$f4,$f1
    ctx->f[0] = FPU_MUL_S(ctx->f[0], ctx->f[0]);    // mul.s $f0,$f0,$f0
    ctx->f[2] = FPU_MUL_S(ctx->f[2], ctx->f[2]);    // mul.s $f2,$f2,$f2
    ctx->f[1] = FPU_MUL_S(ctx->f[1], ctx->f[1]);    // mul.s $f1,$f1,$f1
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[2]);    // add.s $f0,$f0,$f2
    ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[1]);    // add.s $f0,$f0,$f1
    ctx->f[3] = FPU_SQRT_S(ctx->f[0]);              // c1 0xC4: $f3 = dist(point 0)
    SET_GPR_U64(ctx, 8, 0);                         // 0x278bbc beqz delay: daddu $t0 (always)

    if (1 >= count)                                  // slt $v0,$a2,$v1; beqz taken
    {
    }
    else
    {
        uint32_t elem = pts + 0x40;                 // $v1 = $a1 + 0x40: element 1
        ctx->f[0] = g.ldf(elem);                    // lwc1 $f0,0($v1)
        for (;;)                                    // loop head 0x278bd0
        {
            ctx->f[2] = FPU_SUB_S(ctx->f[5], g.ldf(elem + 4)); // sub.s $f2,$f5,$f2
            ctx->f[0] = FPU_SUB_S(ctx->f[6], ctx->f[0]);       // sub.s $f0,$f6,$f0
            ctx->f[1] = FPU_SUB_S(ctx->f[4], g.ldf(elem + 8)); // sub.s $f1,$f4,$f1
            ctx->f[0] = FPU_MUL_S(ctx->f[0], ctx->f[0]);
            ctx->f[2] = FPU_MUL_S(ctx->f[2], ctx->f[2]);
            ctx->f[1] = FPU_MUL_S(ctx->f[1], ctx->f[1]);
            ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[2]);
            ctx->f[0] = FPU_ADD_S(ctx->f[0], ctx->f[1]);
            ctx->f[0] = FPU_SQRT_S(ctx->f[0]);      // c1 0x4: $f0 = dist(element)
            ctx->fcr31 = FPU_C_OLT_S(ctx->f[0], ctx->f[3]) ? (ctx->fcr31 | 0x800000)
                                                           : (ctx->fcr31 & ~0x800000);
            elem += 0x40;                           // bc1f delay slot (always runs)
            if (ctx->fcr31 & 0x800000)              // bc1f not taken: closer than best
            {
                ctx->f[3] = ctx->f[0];              // mov.s $f3,$f0
                SET_GPR_U64(ctx, 8, i);             // daddu $t0,$a2,$zero: remember index
            }
            ++i;                                    // 0x278c18 addiu $a2,$a2,1
            const bool more = (int64_t)i < count;   // slt $v0,$a2,$a0
            SET_GPR_U64(ctx, 2, more ? 1u : 0u);
            if (!more)
                break;                              // bnel not taken -> 0x278c28
            ctx->f[0] = g.ldf(elem);                // bnel delay: lwc1 $f0,0($v1)
            if (g.backedge(0x278BD0u, 53u))
                return;                             // checkpoint may yield at the loop head
        }
    }

    SET_GPR_S32(ctx, 2, 1);                         // 0x278c28 addiu $v0,$zero,1
    g.st32(st + 0x20, GPR_U32(ctx, 8));             // sw $t0,0x20($a3): best index
    g.st8(st + 0x11, (uint8_t)GPR_U32(ctx, 2));     // jr delay: sb $v0,0x11($a3) = 1
    g.ret();
}

// Spatial-grid constants for objectUpdateInGrid: cell = ((int)coord + 0x3C00) >> 8,
// cells 0..0x77 per axis; two bucket tables (row stride 120 u32) picked by flag 0x800.
constexpr uint32_t kGridBucketBig = 0x50a1c0;   // lui 0x51 + addiu -0x5E40
constexpr uint32_t kGridBucketSmall = 0x4fc0c0; // lui 0x50 + addiu -0x3F40
constexpr uint32_t kGridBucketNone = 0x486890;  // gp - 0x1160: out-of-range fallback bucket

// void objectUpdateInGrid(GameObject *obj): unlink obj->field8 from its current list and
// push it onto the head of its spatial-grid bucket (doubly linked via +0/+4).
void objectUpdateInGrid(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(60);
    const uint32_t obj = g.arg(0);                       // $a0
    const uint32_t node = g.ld32(obj + 8);              // lw $v0,0x8($a0)
    const uint32_t ent = g.ld32(node + 8);              // lw $a1,0x8($v0)
    g.st32(g.ld32(ent + 4), g.ld32(ent));              // unlink: (ent->4)->0 = ent->0
    const uint32_t prev = g.ld32(ent);                 // lw $v1,0x0($a1)
    if (prev != 0)                                      // beql $v1,$zero taken skips the link
        g.st32(prev + 4, g.ld32(ent + 4));            // (ent->0)->4 = ent->4
    const float fx = g.ldf(obj + 0x10);               // lwc1 $f0 (both beql paths load it)
    const float fz = g.ldf(obj + 0x14);               // lwc1 $f1,0x14($a0)
    int32_t vx = FPU_CVT_W_S(fx);                     // cvt.w.s; mfc1 $v0
    int32_t vy = FPU_CVT_W_S(fz);                     // cvt.w.s; mfc1 $v1
    vx += 0x3c00;                                     // addiu
    const int32_t cx = vx >> 8;                       // sra $a2,$v0,8
    vy += 0x3c00;                                     // addiu
    const int32_t cy = vy >> 8;                      // sra delay slot, always runs
    uint32_t bucket;                                  // $v1 at label_143700
    uint32_t head;                                    // $v0
    if (static_cast<uint32_t>(cx) < 0x78 && cy >= 0 && cy < 0x78)
    {
        uint32_t idx = static_cast<uint32_t>(cy << 4) - static_cast<uint32_t>(cy); // subu; sll 3 next
        idx = (idx << 3) + static_cast<uint32_t>(cx);
        idx <<= 2;
        if ((g.ld32(obj + 0xc) & 0x800) != 0)         // andi $v0,$v0,0x800; beqz taken -> small grid
        {
            bucket = kGridBucketBig + idx;
        }
        else
        {
            bucket = kGridBucketSmall + idx;
        }
        head = g.ld32(bucket);                        // b delay-slot lw $v0,0x0($v1)
    }
    else
    {
        bucket = kGridBucketNone;                     // label_1436f8: addiu $v1,$gp,-0x1160
        head = g.ld32(bucket);                       // lw $v0,0x0($v1)
    }
    g.st32(ent + 4, bucket);                         // sw $v1,0x4($a1): back pointer
    g.st32(ent, head);                              // sw $v0,0x0($a1): previous head
    g.st32(bucket, ent);                            // sw $a1,0x0($v1): new head
    const uint32_t old = g.ld32(ent);               // lw $v0,0x0($a1)
    if (old != 0)                                   // bnel taken: delay slot runs, then jr
        g.st32(old + 4, ent);                      // sw $a1,0x4($v0)
    g.ret();                                        // label_143718: jr $ra
}

// bool ParticleEmitterData::__eq(const ParticleEmitterData &other): field-by-field compare.
// Layout: u8[8] at +0, u16 at +8/+0xA, s16 at +0xC, u8 at +0xE/+0xF, u8 at +0x10.
// Quirk mirrored from the generated code: a mismatch on bytes 1..0xF returns the caller's
// stale $a2 (only the first compare's delay slot zeroes it); the final compare is
// (b[0x10] ^ other[0x10]) < 1, and $v0 is a full 64-bit copy of $a2.
void particleEmitterEq(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(58);
    const uint32_t a = g.arg(0), b = g.arg(1);
    uint64_t a2 = GPR_U64(ctx, 6);                    // $a2 at entry: pass-through value
    for (int i = 0; i < 8; ++i)                       // 8x lbu pairs, +0..+7
    {
        if (g.ld8(a + i) != g.ld8(b + i))
        {
            if (i == 0)
                a2 = 0;                              // daddu $a2,$zero,$zero delay slot
            goto done;
        }
    }
    if (g.ld16(a + 8) != g.ld16(b + 8))              // lhu pair
        goto done;
    if (g.ld16(a + 0xa) != g.ld16(b + 0xa))          // lhu pair
        goto done;
    if (g.ld16(a + 0xc) != g.ld16(b + 0xc))          // lh pair: sign extension keeps equality
        goto done;
    if (g.ld8(a + 0xe) != g.ld8(b + 0xe))            // lbu pair
        goto done;
    if (g.ld8(a + 0xf) != g.ld8(b + 0xf))            // lbu pair
        goto done;
    a2 = (g.ld8(a + 0x10) ^ g.ld8(b + 0x10)) < 1;    // xor; sltiu $a2,$v0,1
done:
    SET_GPR_U64(ctx, 2, a2);                         // daddu $v0,$a2,$zero (jr delay slot)
    g.ret();
}

// uint lerpColor(uint a, uint b, float t): per-channel float lerp of two packed colors,
// returned packed the same way. Each channel: r = A + (B-A)*t; if 2^24 <= r the result is
// ((int)(r - 2^24)) | 0x80000000 (a saturation quirk of the original code). Channel order
// in the generated code is 0, 3, 2, 1; the mfc1/sll/or steps below mirror the GPR macros
// (sign-extended 32-bit writes, 64-bit ors) so $v0's upper bits match bit-for-bit.
void lerpColor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(176);
    const uint32_t ca = g.arg(0), cb = g.arg(1);    // read before $a0/$a1 get reused
    const float t = g.farg(0);                      // $f12
    const float two24 = 16777216.0f;                // 0x4F000000 (lui 0x4F00)
    auto cval = [](uint32_t v) { return FPU_CVT_S_W(static_cast<int32_t>(v)); }; // mtc1+cvt.s.w
    const float a0f = cval(ca & 0xff), a1f = cval((ca & 0xff00) >> 8),
                a2f = cval((ca & 0xff0000) >> 16), a3f = cval(ca >> 24),
                b0f = cval(cb & 0xff), b1f = cval((cb & 0xff00) >> 8),
                b2f = cval((cb & 0xff0000) >> 16), b3f = cval(cb >> 24);
    auto lerp = [&](float base, float other, int dst) {
        const float r = FPU_ADD_S(base, FPU_MUL_S(FPU_SUB_S(other, base), t)); // sub/mul/add.s
        if (FPU_C_OLE_S(two24, r))                 // c.le.s $f4,$f0 -> bc1fl not taken
        {
            SET_GPR_U32(ctx, dst, static_cast<uint32_t>(FPU_CVT_W_S(FPU_SUB_S(r, two24))));
            SET_GPR_S32(ctx, 2, static_cast<int32_t>(0x80000000));             // lui $v0,0x8000
            SET_GPR_U64(ctx, dst, GPR_U64(ctx, dst) | GPR_U64(ctx, 2));        // or
        }
        else
        {
            SET_GPR_U32(ctx, dst, static_cast<uint32_t>(FPU_CVT_W_S(r)));      // cvt.w.s; mfc1
        }
    };
    lerp(a0f, b0f, 3);                             // channel 0 -> $v1
    lerp(a3f, b3f, 4);                             // channel 3 -> $a0
    SET_GPR_S32(ctx, 2, static_cast<int32_t>(SLL32(GPR_U32(ctx, 4), 24)));     // sll $v0,$a0,24
    SET_GPR_U64(ctx, 3, GPR_U64(ctx, 3) | GPR_U64(ctx, 2));                    // or $v1,$v1,$v0
    lerp(a2f, b2f, 4);                             // channel 2 -> $a0
    SET_GPR_S32(ctx, 5, static_cast<int32_t>(SLL32(GPR_U32(ctx, 4), 16)));     // sll $a1,$a0,16
    lerp(a1f, b1f, 4);                             // channel 1 -> $a0
    SET_GPR_S32(ctx, 2, static_cast<int32_t>(SLL32(GPR_U32(ctx, 4), 8)));      // sll $v0,$a0,8
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 5) | GPR_U64(ctx, 2));                    // or $v0,$a1,$v0
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) | GPR_U64(ctx, 2));                    // jr delay: or $v0,$v1,$v0
    g.ret();                                      // label end: jr $ra
}

// animFrame: 300 float stores from five globals into the frame block at 0x34BA08, but only when
// drawFrameNm's low nibble is 0; otherwise it just returns with $v0 = 0x350000.
constexpr uint32_t kDrawFrameNm = 0x4844a8;    // drawFrameNm (lw -0x3548($gp))
constexpr uint32_t kAnimFloat[5] = {0x47ff84, 0x47ff88, 0x47ff8c, 0x47ff90, 0x47ff94};
struct AnimStore { uint32_t off; uint8_t reg; };
constexpr AnimStore kAnimStores[] = {
    {0x0030, 1}, {0x0000, 0}, {0x0004, 0}, {0x0008, 0},
    {0x000C, 0}, {0x0010, 0}, {0x0014, 3}, {0x0018, 0},
    {0x001C, 0}, {0x0020, 0}, {0x0024, 0}, {0x0028, 2},
    {0x002C, 0}, {0x0034, 0}, {0x0038, 2}, {0x003C, 0},
    {0x0040, 0}, {0x0044, 0}, {0x0048, 3}, {0x004C, 0},
    {0x0050, 0}, {0x0054, 2}, {0x0058, 0}, {0x005C, 0},
    {0x0060, 0}, {0x0064, 0}, {0x0068, 0}, {0x006C, 0},
    {0x0070, 0}, {0x0074, 0}, {0x0078, 0}, {0x007C, 2},
    {0x0080, 2}, {0x0084, 2}, {0x00A0, 3}, {0x00AC, 2},
    {0x0088, 2}, {0x008C, 0}, {0x0090, 0}, {0x0094, 0},
    {0x0098, 0}, {0x009C, 0}, {0x00A4, 0}, {0x00A8, 0},
    {0x00B0, 0}, {0x00B4, 0}, {0x00B8, 0}, {0x00BC, 0},
    {0x00C0, 0}, {0x00C4, 0}, {0x00C8, 0}, {0x00CC, 0},
    {0x00D0, 0}, {0x00D4, 0}, {0x00D8, 0}, {0x00DC, 0},
    {0x00E0, 0}, {0x00E4, 0}, {0x00E8, 0}, {0x00EC, 0},
    {0x00F0, 0}, {0x00F4, 0}, {0x00F8, 0}, {0x00FC, 0},
    {0x0100, 0}, {0x0104, 0}, {0x0108, 0}, {0x010C, 0},
    {0x0120, 4}, {0x0110, 0}, {0x0114, 0}, {0x0118, 0},
    {0x011C, 0}, {0x0124, 0}, {0x0128, 0}, {0x012C, 0},
    {0x0130, 0}, {0x0134, 0}, {0x0138, 0}, {0x013C, 0},
    {0x0140, 0}, {0x0144, 0}, {0x0148, 0}, {0x014C, 0},
    {0x0150, 0}, {0x0154, 0}, {0x0158, 0}, {0x015C, 0},
    {0x0160, 0}, {0x0164, 0}, {0x0168, 0}, {0x016C, 0},
    {0x0170, 0}, {0x0174, 0}, {0x0178, 0}, {0x017C, 0},
    {0x0180, 0}, {0x0184, 0}, {0x0188, 0}, {0x018C, 0},
    {0x0190, 0}, {0x0194, 0}, {0x0198, 0}, {0x019C, 0},
    {0x01A0, 0}, {0x01A4, 0}, {0x01A8, 0}, {0x01AC, 0},
    {0x01B0, 0}, {0x01B4, 0}, {0x01B8, 0}, {0x01BC, 0},
    {0x01C0, 0}, {0x01C4, 0}, {0x01C8, 0}, {0x01CC, 0},
    {0x01D0, 0}, {0x01D4, 0}, {0x01D8, 0}, {0x01DC, 0},
    {0x01E0, 0}, {0x01E4, 0}, {0x01E8, 0}, {0x01EC, 0},
    {0x01F0, 0}, {0x01F4, 0}, {0x01F8, 0}, {0x01FC, 0},
    {0x0200, 0}, {0x0204, 0}, {0x0208, 0}, {0x020C, 0},
    {0x0210, 0}, {0x0214, 0}, {0x0218, 0}, {0x021C, 0},
    {0x0220, 0}, {0x0224, 0}, {0x0228, 0}, {0x022C, 0},
    {0x0230, 0}, {0x0234, 0}, {0x0238, 0}, {0x023C, 0},
    {0x0240, 0}, {0x0244, 0}, {0x0248, 0}, {0x024C, 0},
    {0x0250, 0}, {0x0254, 0}, {0x0258, 0}, {0x025C, 0},
    {0x0260, 0}, {0x0264, 0}, {0x0268, 0}, {0x026C, 0},
    {0x0270, 0}, {0x0274, 0}, {0x0278, 0}, {0x027C, 0},
    {0x0280, 0}, {0x0284, 0}, {0x0288, 0}, {0x028C, 0},
    {0x0290, 0}, {0x0294, 0}, {0x0298, 0}, {0x029C, 0},
    {0x02A0, 0}, {0x02A4, 0}, {0x02A8, 0}, {0x02AC, 0},
    {0x02B0, 0}, {0x02B4, 0}, {0x02B8, 0}, {0x02BC, 0},
    {0x02C0, 0}, {0x02C4, 0}, {0x02C8, 0}, {0x02CC, 0},
    {0x02D0, 0}, {0x02D4, 0}, {0x02D8, 0}, {0x02DC, 0},
    {0x02E0, 0}, {0x02E4, 0}, {0x02E8, 0}, {0x02EC, 0},
    {0x02F0, 0}, {0x02F4, 0}, {0x02F8, 0}, {0x02FC, 0},
    {0x0300, 0}, {0x0304, 0}, {0x0308, 0}, {0x030C, 0},
    {0x0310, 0}, {0x0314, 0}, {0x0318, 0}, {0x031C, 0},
    {0x0320, 0}, {0x0324, 0}, {0x0328, 0}, {0x032C, 0},
    {0x0330, 0}, {0x0334, 0}, {0x0338, 0}, {0x033C, 0},
    {0x0340, 0}, {0x0344, 0}, {0x0348, 0}, {0x034C, 0},
    {0x0350, 0}, {0x0354, 0}, {0x0358, 0}, {0x035C, 0},
    {0x0360, 0}, {0x0364, 0}, {0x0368, 0}, {0x036C, 0},
    {0x0370, 0}, {0x0374, 0}, {0x0378, 0}, {0x037C, 0},
    {0x0380, 0}, {0x0384, 0}, {0x0388, 0}, {0x038C, 0},
    {0x0390, 0}, {0x0394, 0}, {0x0398, 0}, {0x039C, 0},
    {0x03A0, 0}, {0x03A4, 0}, {0x03A8, 0}, {0x03AC, 0},
    {0x03B0, 0}, {0x03B4, 0}, {0x03B8, 0}, {0x03BC, 0},
    {0x03C0, 0}, {0x03C4, 0}, {0x03C8, 0}, {0x03CC, 0},
    {0x03D0, 0}, {0x03D4, 0}, {0x03D8, 0}, {0x03DC, 0},
    {0x03E0, 0}, {0x03E4, 0}, {0x03E8, 0}, {0x03EC, 0},
    {0x03F0, 0}, {0x03F4, 0}, {0x03F8, 0}, {0x03FC, 0},
    {0x0400, 0}, {0x0404, 0}, {0x0408, 0}, {0x040C, 0},
    {0x0410, 0}, {0x0414, 0}, {0x0418, 0}, {0x041C, 0},
    {0x0420, 0}, {0x0424, 0}, {0x0428, 0}, {0x042C, 0},
    {0x0430, 0}, {0x0434, 0}, {0x0438, 0}, {0x043C, 0},
    {0x04AC, 0}, {0x0440, 0}, {0x0444, 0}, {0x0448, 0},
    {0x044C, 0}, {0x0450, 0}, {0x0454, 0}, {0x0458, 0},
    {0x045C, 0}, {0x0460, 0}, {0x0464, 0}, {0x0468, 0},
    {0x046C, 0}, {0x0470, 0}, {0x0474, 0}, {0x0478, 0},
    {0x047C, 0}, {0x0480, 0}, {0x0484, 0}, {0x0488, 0},
    {0x048C, 0}, {0x0490, 0}, {0x0494, 0}, {0x0498, 0},
    {0x049C, 0}, {0x04A0, 0}, {0x04A4, 0}, {0x04A8, 0},
};

void animFrame(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(312);
    const uint32_t nm = g.ld32(kDrawFrameNm) & 0xf;          // lw drawFrameNm; andi $v0,$v0,0xF
    SET_GPR_S32(ctx, 2, static_cast<int32_t>(0x350000));     // lui $v0,0x35 (bnez delay slot: always runs)
    if (nm != 0)
    {
        g.ret();                                            // bnez taken: jr $ra at 0x163738
        return;                                            // g.ret() only sets $pc; stop here too
    }
    const float f0 = g.ldf(kAnimFloat[0]);                   // lwc1 $f0,-0x7A6C($gp)
    const float f2 = g.ldf(kAnimFloat[1]);                   // lwc1 $f2,-0x7A68($gp)
    const uint32_t base = 0x350000u - 0x45f8u;               // addiu $v0,$v0,-0x45F8 -> 0x34BA08
    SET_GPR_S32(ctx, 2, static_cast<int32_t>(base));
    const float f3 = g.ldf(kAnimFloat[2]);                   // lwc1 $f3,-0x7A64($gp)
    const float f1 = g.ldf(kAnimFloat[3]);                   // lwc1 $f1,-0x7A60($gp)
    const float f4 = g.ldf(kAnimFloat[4]);                   // lwc1 $f4,-0x7A5C($gp)
    const float fl[5] = {f0, f1, f2, f3, f4};
    for (const AnimStore &s : kAnimStores)                   // 300 swc1 stores, no offset dups
        g.stf(base + s.off, fl[s.reg]);
    g.ret();                                                 // jr $ra at 0x163738
}

// void DPRINT(const char *, ...): debug stub. Saves a1-a3 and t0-t3 (64-bit)
// into its own 0x80-byte frame at sp-0x38..sp-0x8, then returns. Side effects only.
void dprintStub(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(10);
    uint32_t base = GPR_U32(ctx, 29) - 0x80; // addiu $sp,$sp,-0x80
    // sd $aN/$tN at base+0x48..0x78: registers 5-11, low then high word (LE).
    for (int reg = 5; reg <= 11; ++reg) {
        uint64_t v = GPR_U64(ctx, reg);
        g.st32(base + 0x48 + static_cast<uint32_t>(reg - 5) * 8, static_cast<uint32_t>(v));
        g.st32(base + 0x50 + static_cast<uint32_t>(reg - 5) * 8, static_cast<uint32_t>(v >> 32));
    }
    g.ret();
}

constexpr uint32_t kMapiInitA = 0x4868b8; // int (gp - 0x1138), mapi::init zeroes both
constexpr uint32_t kMapiInitB = 0x4868bc; // int (gp - 0x1134)
constexpr uint32_t kBoxEmptyA = 0x47ff20; // float (gp - 0x7AD0), Box "empty" values
constexpr uint32_t kBoxEmptyB = 0x47ff24; // float (gp - 0x7ACC)

// void mapi::init(): zeroes the two module globals.
void mapiInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(3);
    g.st32(kMapiInitA, 0);
    g.st32(kMapiInitB, 0); // sw $zero in the jr delay slot
    g.ret();
}

// void boxAdd(Box *dst, const Box *src): grow dst to contain src. Fields 0/4/8 keep
// the minimum (store src when src < dst), fields 0xC/0x10/0x14 keep the maximum
// (store src when dst < src); NaN comparisons take the "keep" side like c.lt.s.
void boxAdd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(32);
    const uint32_t dst = g.arg(0);
    const uint32_t src = g.arg(1);
    for (uint32_t off = 0; off <= 8; off += 4) // c.lt.s $f1(src), $f0(dst) + bc1tl
        if (g.ldf(src + off) < g.ldf(dst + off))
            g.stf(dst + off, g.ldf(src + off));
    for (uint32_t off = 0xC; off <= 0x14; off += 4) // c.lt.s $f0(dst), $f1(src) + bc1tl
        if (g.ldf(dst + off) < g.ldf(src + off))
            g.stf(dst + off, g.ldf(src + off));
    g.ret();
}

// void boxSetEmpty(Box *box): fills the box with the two "empty" globals:
// [0]/[4]/[8] = A and [0xC]/[0x10]/[0x14] = B.
void boxSetEmpty(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(9);
    const uint32_t box = g.arg(0);
    const float a = g.ldf(kBoxEmptyA);
    const float b = g.ldf(kBoxEmptyB);
    g.stf(box + 0x8, a);
    g.stf(box + 0x14, b);
    g.stf(box + 0x0, a);
    g.stf(box + 0x4, a);
    g.stf(box + 0xC, b);
    g.stf(box + 0x10, b); // swc1 in the jr delay slot
    g.ret();
}

// unsigned colorScale(unsigned c, float s): scales the three low bytes of a packed
// color by s; the top byte passes through untouched. Bytes come from srl+andi,
// cvt.s.w, mul.s $f12, cvt.w.s (truncate toward zero), then an slti/movz clamp:
// each lane is seeded with 0 and movz (which moves on a ZERO condition) only takes
// the scaled result when it is >= 0, so negatives become 0 in ALL three lanes
// (seeds: move $10/$9/$zero at 0x191a40/0x191a4c/0x191a94). Results >= 256 clamp
// to 255 (slti 0x100 / movz $t0) in all three lanes too.
void colorScale(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(44);
    const uint32_t c = g.arg(0);
    const float s = g.farg(0); // $f12
    uint32_t result = c & 0xFF000000u; // srl 24 / sll 24 keep byte 3 in place
    for (const uint32_t shift : {16u, 8u, 0u})
    {
        const uint32_t orig = (c >> shift) & 0xFFu;
        const float bf = FPU_CVT_S_W(static_cast<int32_t>(orig));
        int32_t w = FPU_CVT_W_S(FPU_MUL_S(bf, s));
        if (w < 0)
            w = 0; // movz keeps the seeded zero when the scaled value is negative
        if (w >= 256)
            w = 255;
        result |= static_cast<uint32_t>(w) << shift;
    }
    g.ret(result);
}

// void ResourceMap::ResourceMap(char *key, char *arg): invalidate get()'s cache tag
// and store the two pointers that get() hands to the lazy resolver.
void resourceMapCtor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    const uint32_t self = g.arg(0);
    SET_GPR_S32(ctx, 2, -1);              // addiu $v0, $zero, -1
    g.st32(self + 0x4, g.arg(1));        // sw $a1, 0x4($a0): key pointer
    g.st32(self + 0x0, 0xFFFFFFFFu);     // sw $v0, 0x0($a0): cache tag = invalid
    g.st32(self + 0x8, g.arg(2));        // jr delay: sw $a2, 0x8($a0): arg pointer
    g.ret();
}

// void ParticleDef ctor: init field4 = -1, field8 = 0, then tail-jump setParticleDef.
void particleDefCtor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(9);
    const uint32_t self = g.arg(0);
    SET_GPR_S32(ctx, 2, -1);                  // addiu $v0, $zero, -1
    g.st32(self + 0x4, 0xFFFFFFFFu);         // sw $v0, 0x4($v1)
    g.st32(self + 0x8, 0);                   // sw $zero, 0x8($v1)
    generatedFunction(0x180820)(rdram, ctx, runtime); // tail j setParticleDef; dead sd/ld $ra left out
}

constexpr uint32_t kFaceSpriteCount = 0x4869f8; // int sprite count (lw -0xFF8($gp) = 0x4879f0-0xff8)
constexpr uint32_t kFaceSpritePool = 0x6ec880;  // 0x400 x 32-byte face-sprite entries

// void P_FaceSprite(Point3 *pos, float u, float v, int a, int b, int c, int d,
//                   _textures *tex, int e): appends one entry to the static
// face-sprite pool while count != 0x400. $t3 (an int past the mangled name's
// last arg) is stored as well; the override reads the same register either way.
void P_FaceSprite(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(37);
    const uint32_t count = g.ld32(kFaceSpriteCount);
    if (count == 0x400) // beq $v0,$v1: pool full -> jr $ra (dead stack spill left out)
    {
        g.ret();
        return;
    }
    const uint32_t entry = kFaceSpritePool + count * 32;
    g.st32(kFaceSpriteCount, count + 1); // sw $v1, 0($a0)
    const uint32_t pos = g.arg(0);
    g.st32(entry + 0, g.ld32(pos + 0)); // Point3 copy via ldl/ldr/sdl/sdr: net three words
    g.st32(entry + 4, g.ld32(pos + 4));
    g.st32(entry + 8, g.ld32(pos + 8));
    g.st16(entry + 0x1c, GPR_U32(ctx, 10)); // sh $t2 (sll/sra 16 keeps the low 16 bits)
    g.stf(entry + 0x10, g.farg(0));         // swc1 $f12
    g.stf(entry + 0xc, g.farg(1));          // swc1 $f13
    g.st8(entry + 0x14, g.arg(1));          // sb $a1
    g.st8(entry + 0x15, g.arg(2));          // sb $a2
    g.st8(entry + 0x16, g.arg(3));          // sb $a3
    g.st8(entry + 0x17, GPR_U32(ctx, 8));   // sb $t0
    g.st32(entry + 0x18, GPR_U32(ctx, 9));  // sw $t1 (_textures*)
    g.st16(entry + 0x1e, GPR_U32(ctx, 11)); // sh $t3
    g.ret();
}

// _$_16ListSafeIterator(self, flag): doubly-linked removal - link self's two
// neighbour words through each other, then tail-jump operator delete(self)
// when flag & 1. The generated sd/ld $ra and $sp +/-0x10 are net zero.
void listSafeIteratorRemove(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(20);
    const uint32_t self = g.arg(0);
    const uint32_t flag = g.arg(1) & 1;          // andi $a1, $a1, 1
    const uint32_t n0 = g.ld32(self + 0x0);      // lw $a2, 0($v1)
    if (n0 != 0)
    {
        const uint32_t f1 = g.ld32(self + 0x4);  // lw $v0, 0x4($v1)
        g.st32(n0 + 0x4, f1);                    // sw $v0, 0x4($a2)
        SET_GPR_S32(ctx, 2, f1);                 // $v0 keeps the loaded word
    }
    const uint32_t n1 = g.ld32(self + 0x4);      // lw $a2, 0x4($v1), reloaded
    if (n1 != 0)
    {
        const uint32_t f0 = g.ld32(self + 0x0);  // lw $v0, 0($v1), reloaded
        g.st32(n1 + 0x0, f0);                    // sw $v0, 0($a2)
        SET_GPR_S32(ctx, 2, f0);                 // $v0 keeps the loaded word
    }
    if (flag)
        generatedFunction(0x2FEDF0)(rdram, ctx, runtime); // tail j operator delete
    else
        g.ret();                                 // jr $ra
}

// ListSafeIterator::next(self): walks self->cur (word 0) past nodes whose +0xC
// word is zero or whose +0xC-> +0xC word misses self->mask (word 0x14), then
// splices the walker out and re-links it behind self->word4 (a move-to-tail on
// the safe list). beql/bnel are branch-likely: their delay lw $a1 runs only on
// the taken path. Both walk steps are back-edges to 0x194758 (5 / 4 cycles).
void listSafeIteratorNext(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(31);
    const uint32_t self = g.arg(0);
    SET_GPR_S32(ctx, 5, static_cast<int32_t>(g.ld32(self)));       // lw $a1, 0($a0)
    SET_GPR_U64(ctx, 6, GPR_U64(ctx, 5));                          // daddu $a2,$a1,$zero
    for (;;)                                                        // label_194758
    {
        if (GPR_U64(ctx, 5) == 0u)                                 // beqz $a1 -> tail
            break;
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 5) + 0xC))); // lw $v0,0xC($a1)
        if (GPR_U64(ctx, 2) == 0u)                                 // beql taken: delay runs
        {
            SET_GPR_S32(ctx, 5, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 5))));   // lw $a1,0($a1)
            if (g.backedge(0x194758u, 5u))
                return;                                            // resume in generated code
            continue;
        }
        // beql not taken: the delay-slot lw $a1 is skipped (branch likely)
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 2) + 0xC))); // lw $v0,0xC($v0)
        SET_GPR_S32(ctx, 3, static_cast<int32_t>(g.ld32(self + 0x14)));           // lw $v1,0x14($a0)
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 2) & GPR_U64(ctx, 3));                   // and $v0,$v0,$v1
        if (GPR_U64(ctx, 2) != 0u)                                 // bnel taken: delay runs
        {
            SET_GPR_S32(ctx, 5, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 5))));   // lw $a1,0($a1)
            if (g.backedge(0x194758u, 4u))
                return;
            continue;
        }
        break;                                                     // mask hit: fall into tail
    }
    SET_GPR_S32(ctx, 2, static_cast<int32_t>(g.ld32(self + 4)));  // 0x194780 delay: lw $v0,4($a0)
    if (GPR_U64(ctx, 6) != 0u)                                    // beqz $a2 not taken
    {
        g.st32(GPR_U32(ctx, 6) + 4, GPR_U32(ctx, 2));             // sw $v0,4($a2)
        SET_GPR_S32(ctx, 6, static_cast<int32_t>(g.ld32(self)));  // lw $a2,0($a0)
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(g.ld32(self + 4))); // lw $v0,4($a0)
    }
    g.st32(GPR_U32(ctx, 2), GPR_U32(ctx, 6));                     // 0x194794 delay: sw $a2,0($v0)
    if (GPR_U64(ctx, 5) == 0u)                                    // beqz $a1 -> 0x1947c0
    {
        g.st32(self + 4, 0);                                      // sw $zero,4($a0)
        g.st32(self, 0);                                          // jr delay: sw $zero,0($a0)
        g.ret();
        return;
    }
    SET_GPR_S32(ctx, 2, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 5)))); // lw $v0,0($a1)
    g.st32(self + 4, GPR_U32(ctx, 5));                           // sw $a1,4($a0)
    g.st32(self, GPR_U32(ctx, 2));                               // 0x1947a8 delay: sw $v0,0($a0), both paths
    if (GPR_U64(ctx, 2) != 0u)                                   // beqz $v0 not taken
        g.st32(GPR_U32(ctx, 2) + 4, self);                       // sw $a0,4($v0)
    SET_GPR_S32(ctx, 2, static_cast<int32_t>(g.ld32(self + 4))); // 0x1947b0 lw $v0,4($a0)
    g.st32(GPR_U32(ctx, 2), self);                               // jr delay: sw $a0,0($v0)
    g.ret();
}

// float gameTreasureRamp(): product of two global ramp floats; the mul.s runs
// in the jr $ra delay slot.
void gameTreasureRamp(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(4);
    const float f0 = g.ldf(kGameRampF0); // lwc1 $f0,-0x2D44($gp)
    const float f1 = g.ldf(kGameRampF1); // lwc1 $f1,-0x7364($gp)
    g.retf(f0 * f1);                     // delay slot: mul.s $f0,$f0,$f1
}

// int gameCloseToCamera(Point3 *p): 1 when p is within +/-480.0f of the focus
// pair at 0x37EE90 on both axes, 0 when p.x is above the range. The x-below,
// y-above and y-below exits have nop delay slots and return the caller's $v1
// untouched through the jr $ra move (game-code quirk, mirrored bit-for-bit).
// fcr31 is mirrored on every c.le.s as the guest may rely on the flags.
void gameCloseToCamera(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(26);
    constexpr float kLim = 480.0f;                   // mtc1 $at(0x43F00000),$f3
    const uint32_t p = g.arg(0);
    const float fx = g.ldf(kCloseToCameraFocus);    // lwc1 $f2,0($v0)
    const float px = g.ldf(p);                      // lwc1 $f1,0($a0)
    ctx->fcr31 = FPU_C_OLE_S(px, FPU_ADD_S(fx, kLim)) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    // 0x1d0e2c: daddu $v1,$zero,$zero -- bc1f delay slot, executes taken or not
    SET_GPR_U64(ctx, 3, 0);
    if (!(ctx->fcr31 & 0x800000))                   // bc1f: x above range
    {
        g.ret(0);                                   // move $v0,$v1 in the jr delay ($v1 just cleared)
        return;
    }
    if (!FPU_C_OLE_S(FPU_SUB_S(fx, kLim), px))     // c.le.s $f0,$f1; bc1f (nop delay)
    {
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3));      // move $v0,$v1 = 0
        g.ret();
        return;
    }
    const float fy = g.ldf(kCloseToCameraFocus + 4); // lwc1 $f1,0x4($v0)
    const float py = g.ldf(p + 4);                   // lwc1 $f2,0x4($a0)
    ctx->fcr31 = FPU_C_OLE_S(py, FPU_ADD_S(fy, kLim)) ? (ctx->fcr31 | 0x800000) : (ctx->fcr31 & ~0x800000);
    if (!(ctx->fcr31 & 0x800000))                   // bc1f: y above range (nop delay)
    {
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3));      // move $v0,$v1 = 0
        g.ret();
        return;
    }
    if (FPU_C_OLE_S(FPU_SUB_S(fy, kLim), py))      // c.le.s $f0,$f2; bc1tl taken
    {
        SET_GPR_S32(ctx, 3, 1);                    // delay: addiu $v1,$zero,1
        g.ret(1);                                  // move $v0,$v1 in the jr delay
        return;
    }
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3));          // fall-through (y below range): $v1 = 0
    g.ret();
}

// void Vehicle::setMassAndIBody() (0x277d60): from the box dims at 0x374/0x378/
// 0x37C/0x380 and two gp globals (-0x577C scale, -0x5778 density) rewrites 0x29C
// (raw dim), 0x2A0 (1/dim) and the inertia diagonal 0x4BC/0x4C0/0x4C4 plus their
// inverses 0x4C8/0x4CC/0x4D0. Every div.s sets the DZ flag on a zero divisor.
void setMassAndIBody(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(44);
    const uint32_t v = g.arg(0); // $a0 Vehicle*
    const uint32_t gp = GPR_U32(ctx, 28);
    const float scale = g.ldf(ADD32(gp, 0xFFFFA884u));   // lwc1 $f4,-0x577C($gp)
    const float density = g.ldf(ADD32(gp, 0xFFFFA888u)); // lwc1 $f6,-0x5778($gp)
    float f0 = FPU_MUL_S(g.ldf(v + 0x378), scale);       // $f0 = dim_x * scale
    float f2 = FPU_MUL_S(g.ldf(v + 0x37C), scale);       // $f2 = dim_z * scale
    float f1 = FPU_MUL_S(g.ldf(v + 0x380), scale);       // $f1 = dim_y * scale
    const float d = g.ldf(v + 0x374);                    // $f3 = raw dim
    g.stf(v + 0x29C, d);                                // swc1 $f3 (before $f3 is reused)
    f0 = FPU_MUL_S(f0, f0);                             // squares
    f2 = FPU_MUL_S(f2, f2);
    f1 = FPU_MUL_S(f1, f1);
    if (d == 0.0f)
        g.ctx->fcr31 |= 0x100000;                       // div.s $f7,$f5,$f3 DZ
    const float iz = FPU_DIV_S(1.0f, d);               // $f7 = 1/d ($f5 = mtc1 0x3F800000)
    // Diagonal terms: (d * (sum of two squared scaled dims)) * density, in chain order.
    const float exx = FPU_MUL_S(FPU_MUL_S(d, FPU_ADD_S(f0, f2)), density); // $f4 -> 0x4C0
    const float eyy = FPU_MUL_S(FPU_MUL_S(d, FPU_ADD_S(f0, f1)), density); // $f0 -> 0x4C4
    const float ezz = FPU_MUL_S(FPU_MUL_S(d, FPU_ADD_S(f1, f2)), density); // $f3 -> 0x4BC
    g.stf(v + 0x2A0, iz);
    g.stf(v + 0x4C0, exx);
    g.stf(v + 0x4C4, eyy);
    g.stf(v + 0x4BC, ezz);
    if (exx == 0.0f)
        g.ctx->fcr31 |= 0x100000;                       // div.s $f1,$f5,$f4 DZ
    const float ixx = FPU_DIV_S(1.0f, exx);
    if (eyy == 0.0f)
        g.ctx->fcr31 |= 0x100000;                       // div.s $f0,$f5,$f0 DZ
    const float iyy = FPU_DIV_S(1.0f, eyy);
    if (ezz == 0.0f)
        g.ctx->fcr31 |= 0x100000;                       // div.s $f5,$f5,$f3 DZ
    const float izz = FPU_DIV_S(1.0f, ezz);
    g.stf(v + 0x4CC, ixx);
    g.stf(v + 0x4D0, iyy);
    g.stf(v + 0x4C8, izz);                             // jr delay: swc1 $f5
    g.ret();
}

// int moreRecent(int a, int b): 1 when table entry a is more recent than b in
// the 64-byte-slot list at 0x42E400. Keys compare as u16 at +0xE, then u8 at
// +0xD and +0xC, then a packed 24-bit key from bytes 0xB..0x9; ties favor a.
void moreRecent(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(48);
    const uint32_t A = 0x42E400u + (g.arg(0) << 6); // lui 0x43 + addiu -0x1C00 + sll 6
    const uint32_t B = 0x42E400u + (g.arg(1) << 6);
    const uint32_t u16A = g.ld16(A + 0xE); // lhu $v1,0xE($a2)
    const uint32_t u16B = g.ld16(B + 0xE); // lhu $a0,0xE($t0)
    if (u16A < u16B)
    {
        g.ret(0); // bnez: a older -> 0
        return;
    }
    if (u16B < u16A)
    {
        g.ret(1); // bnez: b older -> 1
        return;
    }
    const uint32_t u8A = g.ld8(A + 0xD); // lbu $v1,0xD($a2)
    const uint32_t u8B = g.ld8(B + 0xD); // lbu $a0,0xD($t0)
    if (u8A < u8B)
    {
        g.ret(0);
        return;
    }
    if (u8B < u8A)
    {
        g.ret(1);
        return;
    }
    const uint32_t cA = g.ld8(A + 0xC); // lbu $v1,0xC($a2)
    const uint32_t cB = g.ld8(B + 0xC); // lbu $a0,0xC($t0)
    if (cA < cB)
    {
        g.ret(0);
        return;
    }
    if (cB < cA)
    {
        g.ret(1);
        return;
    }
    const uint32_t keyA = (g.ld8(A + 0xB) << 16) | (g.ld8(A + 0xA) << 8) | g.ld8(A + 0x9);
    const uint32_t keyB = (g.ld8(B + 0xB) << 16) | (g.ld8(B + 0xA) << 8) | g.ld8(B + 0x9);
    g.ret(keyA >= keyB ? 1 : 0); // sltu/sltiu: (keyA < keyB) ? 0 : 1
}

// void swap<unsigned short>(unsigned short *&a, unsigned short *&b) (0x316460):
// exchanges the 16-bit words at *a and *b (lh/lhu + sh; sh truncates, sign irrelevant).
void swapUShort(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    const uint32_t a = g.arg(0), b = g.arg(1);
    const uint32_t va = g.ld16(a), vb = g.ld16(b);
    g.st16(a, vb);
    g.st16(b, va);
    g.ret();
}

// void swap<float>(float *&a, float *&b) (0x316478): exchanges the floats at *a and *b.
void swapFloat(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(5);
    const uint32_t a = g.arg(0), b = g.arg(1);
    const float va = g.ldf(a), vb = g.ldf(b);
    g.stf(a, vb);
    g.stf(b, va);
    g.ret();
}

// void GameObject::msg_load(char *) (0x312e78): empty stub; jr $ra with a daddu delay slot.
void gameObjectMsgLoad(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(2);
    g.ret();
}

// 64-bit load/store through the ldl/ldr and sdl/sdr pairs the recompiler emits for
// 8-byte struct accesses (mask expressions transcribed from the generated code; both
// pairs equal a byte-wise unaligned access at all 8 alignments, checked offline).
// The load pair never lets $v0's entry value survive, so ldl starts from zero.
uint64_t ld64u(Guest &g, uint32_t a)
{
    const uint32_t la = (a + 7) & ~7u;               // ldl $v0,7(a)
    const uint32_t lshift = (7 - ((a + 7) & 7u)) << 3;
    uint64_t v0 = ld64(g, la) << lshift;
    const uint32_t roff = a & 7u;                   // ldr $v0,0(a)
    if (roff == 0)
        return ld64(g, a);
    const uint64_t rkeep = ~0ull << ((8 - roff) << 3);
    return (v0 & rkeep) | (ld64(g, a & ~7u) >> (roff << 3));
}

void st64u(Guest &g, uint32_t a, uint64_t v)
{
    const uint32_t sa = (a + 7) & ~7u;              // sdl $v0,7(a)
    const uint32_t sshift = (7 - ((a + 7) & 7u)) << 3;
    const uint64_t smask = ~0ull >> sshift;
    st64(g, sa, (ld64(g, sa) & ~smask) | ((v >> sshift) & smask));
    const uint32_t roff = a & 7u;                  // sdr $v0,0(a)
    const uint32_t rshift = roff << 3;
    const uint64_t rmask = ~0ull << rshift;
    st64(g, a & ~7u, (ld64(g, a & ~7u) & ~rmask) | ((v << rshift) & rmask));
}

// void swap<RouteHeap>(RouteHeap *&, RouteHeap *&) (0x31a3c8): exchanges the 8-byte
// structs at *a and *b through a stack temp (the generated code's spill area).
void swapRouteHeap8(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(15);
    const uint32_t a = g.arg(0), b = g.arg(1);
    const uint32_t sp = GPR_U32(ctx, 29) - 0x10; // addiu $sp,$sp,-0x10 (scratch only)
    const uint64_t va = ld64u(g, a);             // ldl/ldr pair on $a0
    st64u(g, sp, va);                            // sdl/sdr pair on $sp
    const uint64_t vb = ld64u(g, b);             // ldl/ldr pair on $a1
    st64u(g, a, vb);                             // sdl/sdr pair on $a0
    st64u(g, b, ld64u(g, sp));                   // reload the temp, store on $a1
    g.ret();
}

// void swap<RouteBuffer>(RouteBuffer *&, RouteBuffer *&) (0x31a408): same 8-byte swap;
// traced calls pass 4-aligned pointers, so the unaligned path really runs here.
void swapRouteBuffer8(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(15);
    const uint32_t a = g.arg(0), b = g.arg(1);
    const uint32_t sp = GPR_U32(ctx, 29) - 0x10;
    const uint64_t va = ld64u(g, a);
    st64u(g, sp, va);
    const uint64_t vb = ld64u(g, b);
    st64u(g, a, vb);
    st64u(g, b, ld64u(g, sp));
    g.ret();
}

// char **backtrace(char **sp, char **end) (0x26b2f0): walks stack slots down from sp-4
// until a null slot or below end; returns the last non-null slot plus 4.
void gameBacktrace(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    uint32_t sp;
    if (ctx->pc == 0x26b2f0u)
    {
        g.charge(10);
        sp = g.arg(0) - 4u; // addiu $a0,$a0,-4
        SET_GPR_U32(ctx, 4, sp);
    }
    else                    // checkpoint resume at the loop head: state is already in ctx
    {
        sp = GPR_U32(ctx, 4);
    }
    const uint32_t end = g.arg(1);
    for (;;)
    {
        if (sp < end)       // sltu $v0,$a0,$a1 + bnez: walked past the range
            break;
        const uint32_t slot = g.ld32(sp); // lw $v0,0($a0)
        if (slot == 0)      // bnel $v0,$zero not taken: done
            break;
        sp -= 4u;           // bnel delay slot: addiu $a0,$a0,-4 (only when taken)
        SET_GPR_U32(ctx, 4, sp);
        if (g.backedge(0x26b2f8, 6))
            return;         // checkpoint may yield at the loop head
    }
    g.ret(sp + 4u);         // jr $ra delay slot: addiu $v0,$a0,4
}

// void menuSetPos(Menu *menu, int pos): scans the menu's 16-byte entry array from index 1 for the
// first NULL slot (index i), clamps pos (negative -> 0, capped at i-1) and stores packed
// pos|(pos<<8) into word 4 of the chosen entry. $a2 is set by the beqz delay slot on every entry.
void menuSetPos(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc != 0x1940f8u) // fresh call (the generated switch treats any other pc as default)
    {
        g.charge(27);
        SET_GPR_U64(ctx, 7, GPR_U64(ctx, 4));           // move $a3,$a0: menu base
        SET_GPR_U64(ctx, 4, 0);                         // move $a0,$zero: index i
        const uint32_t head = g.ld32(GPR_U32(ctx, 7)); // lw $v0,0($a3): entry 0
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(head));
        SET_GPR_U64(ctx, 6, GPR_U64(ctx, 5));           // 0x1940f0 delay (plain beqz): move $a2,$a1
        if (head == 0)                                  // beqz $v0 taken: entry 0 already empty
        {
            SET_GPR_U64(ctx, 5, 0);                    // 0x194120: move $a1,$zero
            SET_GPR_U64(ctx, 2, GPR_S64(ctx, 6) < 0 ? 1 : 0); // slti $v0,$a2,0
            goto clamp;
        }
        SET_GPR_S32(ctx, 4, 1);                        // addiu $a0,$a0,1
    }
    for (;;)
    {
        SET_GPR_S32(ctx, 5, static_cast<int32_t>(SLL32(GPR_U32(ctx, 4), 4))); // sll $a1,$a0,4
        const uint32_t ent = ADD32(GPR_U32(ctx, 5), GPR_U32(ctx, 7));         // addu $v0,$a1,$a3
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(ent));
        const uint32_t slot = g.ld32(ent);            // lw $v1,0($v0)
        SET_GPR_S32(ctx, 3, static_cast<int32_t>(slot));
        if (slot == 0)                                // bnezl $v1,$zero not taken: first empty slot
            break;
        SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 1);    // bnezl-taken delay: addiu $a0 (nullified else)
        if (g.backedge(0x1940f8, 11))
            return;                                  // checkpoint may yield at the loop head
    }
    SET_GPR_U64(ctx, 2, GPR_S64(ctx, 6) < 0 ? 1 : 0); // 0x194118 delay: slti $v0,$a2,0 (always runs)
clamp:
    SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) - 1);        // addiu $a0,$a0,-1: last scanned index
    if (GPR_U64(ctx, 2) != 0)                        // movn $a2,$zero,$v0: negative pos -> 0
        SET_GPR_U64(ctx, 6, 0);
    SET_GPR_S32(ctx, 5, ADD32(GPR_U32(ctx, 5), GPR_U32(ctx, 7))); // addu $a1,$a1,$a3: entry address
    const bool under = GPR_S64(ctx, 4) < GPR_S64(ctx, 6);          // slt $v1,$a0,$a2
    SET_GPR_S32(ctx, 3, under ? 1 : 0);
    if (under)                                       // movn $a2,$a0,$v1: cap at the slot index
        SET_GPR_U64(ctx, 6, GPR_U64(ctx, 4));
    const uint32_t packed = GPR_U32(ctx, 6) | SLL32(GPR_U32(ctx, 6), 8); // sll $v0,$a2,8 + or
    SET_GPR_S32(ctx, 2, static_cast<int32_t>(packed));
    g.st32(GPR_U32(ctx, 5) + 4, packed);            // jr delay: sw $v0,4($a1)
    g.ret();                                        // jr $ra
}

// void removeAllQuestsFromLog(): for each of N sections (gp-0x34B8 = count; sections at
// 0x408600 + k*0x5DB0), if the section's quest count at +0x5568 is positive, fill two 9-byte
// entries per 0x40 block (at +0x4568 and +0x4588) from the blank template at 0x468D90, then
// zero the section count. Returns when the section counter reaches 0. Two loops, each with its
// own checkpoint resume point (0x1c1b68 outer, 0x1c1b80 inner).
void removeAllQuestsFromLog(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kBase0 = 0x408600u;      // lui 0x41 + addiu -0x7A00: first section
    constexpr uint32_t kStride = 0x5DB0u;       // bnez delay: addiu $a2: next section
    constexpr uint32_t kCountOff = 0x5568u;     // lw/sw: quest count within a section
    constexpr uint32_t kDst1 = 0x4568u;         // first entry offset in a 0x40 block
    constexpr uint32_t kDst2 = 0x4588u;         // second entry offset (0x20 later)
    constexpr uint32_t kTemplate = 0x468D90u;   // lui 0x47 + addiu -0x7270: blank quest entry
    const uint32_t gp = GPR_U32(ctx, 28);
    const uint32_t kNumSections = ADD32(gp, 0xFFFFCB48u); // gp - 0x34B8
    auto copy9 = [&](uint32_t dst, uint32_t src)   // ldl/ldr + sdl/sdr + lb/sb = 9-byte copy
    {
        for (uint32_t i = 0; i < 9; ++i)
            g.st8(dst + i, g.ld8(src + i));
    };

    if (ctx->pc == 0x1c1b68u)
        goto outer_head; // checkpoint resume at the outer-loop head
    if (ctx->pc == 0x1c1b80u)
        goto inner_head; // checkpoint resume at the inner-loop head
    {
        g.charge(35);
        const int32_t n = static_cast<int32_t>(g.ld32(kNumSections)); // lw $v1,-0x34B8($gp)
        if (n <= 0)                        // blez $v1 taken: nothing to clear
        {
            g.ret();
            return;
        }
        SET_GPR_S32(ctx, 7, n);           // $a3 = section counter
        SET_GPR_S32(ctx, 6, static_cast<int32_t>(kBase0)); // $a2 = first section
    }
outer_head:
    {
        const uint32_t sec = GPR_U32(ctx, 6);
        const uint32_t count = g.ld32(sec + kCountOff); // lw $v0,0x5568($a2)
        SET_GPR_S32(ctx, 4, 0);           // blez delay: daddu $a0,$zero,$zero (always)
        if (static_cast<int32_t>(count) > 0) // blez $v0 not taken: fill this section
        {
            SET_GPR_S32(ctx, 5, static_cast<int32_t>(kTemplate)); // $a1 = template
            SET_GPR_S32(ctx, 3, GPR_S32(ctx, 6));                 // $v1 = $a2
            goto inner_head;
        }
        goto outer_tail;                 // blez taken: section already empty
    }
inner_head:
    for (;;) // 0x1c1b80: two template copies per 0x40 block
    {
        const uint32_t v1 = GPR_U32(ctx, 3);
        copy9(v1 + kDst1, kTemplate);    // sdl/sdr + sb at +0x4568..+0x4570
        copy9(v1 + kDst2, kTemplate);    // sdl/sdr + sb at +0x4588..+0x4590
        SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 1); // addiu $a0,$a0,1
        const uint32_t count = g.ld32(GPR_U32(ctx, 6) + kCountOff); // lw $v0,0x5568($a2)
        SET_GPR_S32(ctx, 3, static_cast<int32_t>(v1 + 0x40)); // bnez delay: addiu $v1 (always)
        if (GPR_S32(ctx, 4) < static_cast<int32_t>(count)) // slt + bnez taken: next block
        {
            if (g.backedge(0x1c1b80, 26))
                return;      // checkpoint may yield at the inner head
        }
        else
            break;           // bnez not taken: section filled
    }
outer_tail:
    SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) - 1);       // addiu $a3,$a3,-1
    g.st32(GPR_U32(ctx, 6) + kCountOff, 0);         // sw $zero,0x5568($a2)
    SET_GPR_S32(ctx, 6, GPR_U32(ctx, 6) + kStride); // bnez delay: addiu $a2 (always)
    if (GPR_S32(ctx, 7) != 0)                       // bnez $a3 taken: more sections
    {
        if (g.backedge(0x1c1b68, 3))
            return;          // checkpoint may yield at the outer head
        goto outer_head;
    }
    g.ret(); // jr $ra
}

} // namespace

HALOGEN_GAME_FUNC(0x153fa8, GameObject_eRand, Int);
HALOGEN_GAME_FUNC(0x194490, listSetCopyObject, Void);
HALOGEN_GAME_FUNC(0x194150, paramRunning, Int);
HALOGEN_GAME_FUNC(0x13e6b8, staticInitEmpty0, Void);
HALOGEN_GAME_FUNC(0x144b60, memCheckHeapReal, Void);
HALOGEN_GAME_FUNC(0x279b50, gameLineDebugDraw, Void);
HALOGEN_GAME_FUNC(0x15e008, staticInitEmpty1, Void);
HALOGEN_GAME_FUNC(0x15fbe0, staticInitNegOne, Int);
HALOGEN_GAME_FUNC(0x16c548, staticInitEmpty2, Void);
HALOGEN_GAME_FUNC(0x18e300, staticInitEmpty3, Void);
HALOGEN_GAME_FUNC(0x191098, staticInitEmpty4, Void);
HALOGEN_GAME_FUNC(0x280480, staticInitEmpty5, Void);
HALOGEN_GAME_FUNC(0x26b2c0, staticInitNegTwo, Int);
HALOGEN_GAME_FUNC(0x280508, playerSelectionRunning, Int);
HALOGEN_GAME_FUNC(0x284830, jumpGateJumping, Int);
HALOGEN_GAME_FUNC(0x143d28, objectSetCreateByNameFunction, Void);
HALOGEN_GAME_FUNC(0x2cbef0, viKeyboardCtor, Void);
HALOGEN_GAME_FUNC(0x2b6b88, skillRegenerationInitRamps, Void);
HALOGEN_GAME_FUNC(0x1d4000, scriptClear, Void);
HALOGEN_GAME_FUNC(0x1d4048, scriptSuperClear, Void);
HALOGEN_GAME_FUNC(0x24f978, convertEnd, Int);
HALOGEN_GAME_FUNC(0x25bbd0, newMode, Void);
HALOGEN_GAME_FUNC(0x1353a8, netPlayerIsLocal, Int);
HALOGEN_GAME_FUNC(0x135150, netPlayerIsConnected, Int);
HALOGEN_GAME_FUNC(0x113c90, wakeMonster, Void);
HALOGEN_GAME_FUNC(0x265da0, staticInitGuard1, Void);
HALOGEN_GAME_FUNC(0x174328, staticInitGuard2, Void);
HALOGEN_GAME_FUNC(0x25b970, pushPause, Int);
HALOGEN_GAME_FUNC(0x25b9b8, popPause, Int);
HALOGEN_GAME_FUNC(0x279c10, gameLineGetNextPoint, Int);
HALOGEN_GAME_FUNC(0x278b48, initPosition, Int);
HALOGEN_GAME_FUNC(0x143630, objectUpdateInGrid, Void);
HALOGEN_GAME_FUNC(0x186a70, particleEmitterEq, Int);
HALOGEN_GAME_FUNC(0x193e20, lerpColor, Int);
HALOGEN_GAME_FUNC(0x163260, animFrame, Void);
HALOGEN_GAME_FUNC(0x2d4818, dprintStub, Void);
HALOGEN_GAME_FUNC(0x15e068, mapiInit, Void);
HALOGEN_GAME_FUNC(0x15a8b8, boxSetEmpty, Void);
HALOGEN_GAME_FUNC(0x15a6b8, boxAdd, Void);
// [bisect2] HALOGEN_GAME_FUNC(0x191a20, colorScale, Int);
HALOGEN_GAME_FUNC(0x166f30, resourceMapCtor, Void);
HALOGEN_GAME_FUNC(0x180d78, particleDefCtor, Void);
HALOGEN_GAME_FUNC(0x194700, listSafeIteratorRemove, Int);
HALOGEN_GAME_FUNC(0x194750, listSafeIteratorNext, Int);
HALOGEN_GAME_FUNC(0x1815c8, P_FaceSprite, Void);
HALOGEN_GAME_FUNC(0x1d0ff8, gameTreasureRamp, Float);
HALOGEN_GAME_FUNC(0x1d0e08, gameCloseToCamera, Int);
HALOGEN_GAME_FUNC(0x25b968, startProgress, Void);
HALOGEN_GAME_FUNC(0x25bbf0, prepareBrowserUndo, Void);
HALOGEN_GAME_FUNC(0x277d60, setMassAndIBody, Void);
HALOGEN_GAME_FUNC(0x135378, netGetCameraCustomControl, Int);
HALOGEN_GAME_FUNC(0x135438, netGetLocalPlayerNm, Int);
HALOGEN_GAME_FUNC(0x134ec8, netRegisterMessageHandler, Int);
HALOGEN_GAME_FUNC(0x135068, netRegisterPacketHandler, Int);
HALOGEN_GAME_FUNC(0x2562d8, moreRecent, Int);
HALOGEN_GAME_FUNC(0x316460, swapUShort, Void);
HALOGEN_GAME_FUNC(0x316478, swapFloat, Void);
HALOGEN_GAME_FUNC(0x31a3c8, swapRouteHeap8, Void);
HALOGEN_GAME_FUNC(0x31a408, swapRouteBuffer8, Void);
HALOGEN_GAME_FUNC(0x312e78, gameObjectMsgLoad, Void);
HALOGEN_GAME_FUNC(0x26b2f0, gameBacktrace, Int);
HALOGEN_GAME_FUNC(0x2c5778, staticInitCountdown, Int);
HALOGEN_GAME_FUNC(0x163740, staticInitNestedCountdown, Int);
HALOGEN_GAME_FUNC(0x1940e0, menuSetPos, Void);
HALOGEN_GAME_FUNC(0x2cc0b0, dequeueKeyEvent, Int);
HALOGEN_GAME_FUNC(0x1c1b50, removeAllQuestsFromLog, Void);
