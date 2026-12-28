// Sound volume controls (sound module).
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

constexpr uint32_t kSoundDisableValue = 0x486bd0; // int scaled disable level (gp - 0xE20)
constexpr float kSoundDisableScale = 60.0f;       // 0x42700000
constexpr uint32_t kSoundRamUsed = 0x48599c;    // int sound RAM in use (gp - 0x2054)
constexpr uint32_t kSoundEntryIndex = 0x48594c; // int selected sound entry index (gp - 0x20A4)
constexpr uint32_t kSoundEntrySizes = 0x7d9278; // entry sizes at 0x7E0000 - 0x6D88
constexpr uint32_t kStreamTable = 0x7dd290;   // BSS `stream`: 452-byte channel records
constexpr uint32_t kSfxVolume = 0x485930;      // float soundSfxVolume (gp - 0x20C0)
constexpr uint32_t kStereoEnable = 0x485938;   // int soundStereoEnable (gp - 0x20B8)
constexpr uint32_t kMasterVol = 0x482028;      // float master volume (gp - 0x59C8, unnamed)
constexpr uint32_t kChannelVoiceInfo = 0x42ddb8; // uchar channelVoiceInfo[] (2-byte records)
constexpr uint32_t kNmBatchCommands = 0x485954;  // int at gp - 0x209C; SFX slot index here
constexpr uint32_t kVoiceTable = 0x7dc280;     // BSS: 8-byte SFX voice records (unnamed); lui 0x7E + addiu -0x3D80
constexpr float kMonoHalf = 0.5f;               // 0x3F000000

// void soundDisable(float volume): stores (int)(volume * 60) at the disable level.
void soundDisable(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(7);
    const int32_t scaled = FPU_CVT_W_S(FPU_MUL_S(g.farg(0), kSoundDisableScale));
    g.st32(kSoundDisableValue, static_cast<uint32_t>(scaled));
    g.ret();
}

// int soundGetFreeRam(): free sound RAM = 2 MB minus what is used, minus the entry size.
void soundGetFreeRam(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    uint32_t freeRam = 0x200000u - g.ld32(kSoundRamUsed); // subu $v1,$v1,$v0
    const uint32_t index = g.ld32(kSoundEntryIndex);      // lw $a0,-0x20A4($gp)
    if (index == 0)
    {
        g.ret(freeRam); // beqz taken: jr, delay slot moves $v1 to $v0
        return;
    }
    const uint32_t sizeAddr = kSoundEntrySizes + (index << 4); // sll; lw -0x6D88($at)
    freeRam -= g.ld32(sizeAddr);
    g.ret(freeRam);
}

// void soundPrintStream(int idx) (0x24f448): busy-wait countdown on the per-stream
// counter at 0x7dd450 + 452*idx (the "stream" table at 0x7dd290); writes nothing.
void soundPrintStream(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    int32_t v0;
    if (ctx->pc == 0x24f448u)
    {
        g.charge(21);
        uint32_t t = g.arg(0) * 8u; // sll $v0,$a0,3
        t -= g.arg(0);              // subu $v0,$v0,$a0
        t <<= 4;                    // sll $v0,$v0,4
        t += g.arg(0);              // addu $v0,$v0,$a0
        t <<= 2;                    // sll $v0,$v0,2: idx * 452
        v0 = static_cast<int32_t>(g.ld32(0x7dd450u + t)); // lw -0x2bb0 from lui 0x7e base
        if (v0 <= 0)                // blez $v0: nothing to wait for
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
        if (g.backedge(0x24f478, 17))
            return;  // checkpoint may yield at the loop head
    }
    g.ret();
}

// void soundLock(int value) (0x24f540): for each of the nmSounds entries in soundList
// (16 bytes each), raises the signed byte at +0xc to value's low byte when it is lower.
void soundLock(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    int32_t remaining;
    uint32_t cursor;
    if (ctx->pc == 0x24f540u)
    {
        g.charge(17);
        const int32_t n = static_cast<int32_t>(g.ld32(0x48594c)); // lw $v1,-0x20a4($gp): nmSounds
        if (n <= 0) // blez $v1: nothing to clamp (its delay-slot lui is dead on this path)
        {
            g.ret();
            return;
        }
        remaining = n;     // daddu $a1,$v1,$zero
        cursor = 0x7d9280; // addiu $v1,$v0,-0x6d80 after the delay-slot lui: soundList
    }
    else               // checkpoint resume at the loop head: state is already in ctx
    {
        remaining = GPR_S32(ctx, 5);
        cursor = GPR_U32(ctx, 3);
    }
    for (;;)
    {
        const int64_t cur = g.lds8(cursor + 0xc); // lb $v0,0xc($v1)
        if (cur < static_cast<int64_t>(GPR_S64(ctx, 4))) // slt $v0,$v0,$a0 + bnel taken
            g.st8(cursor + 0xc, static_cast<uint8_t>(GPR_U32(ctx, 4))); // sb $a0 (delay slot)
        remaining -= 1; // addiu $a1,$a1,-1
        cursor += 16u;   // bnez delay slot: addiu $v1,$v1,0x10 (OUTSIDE: runs always)
        SET_GPR_S32(ctx, 5, remaining);
        SET_GPR_U32(ctx, 3, cursor);
        if (remaining == 0) // bnez $a1 not taken: done
            break;
        if (g.backedge(0x24f558, 12))
            return;       // checkpoint may yield at the loop head
    }
    g.ret();
}


// int findChannel(): index of the first sound channel whose record flags (halfword +4,
// bits 0 and 2 clear) mark it free, advancing nextChannel (wrapping below 43); -1 after
// 44 tries. Channel records are 20 bytes at 0x7D8F20.
void findChannel(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    constexpr uint32_t kNextChannel = 0x485948; // lw/sw -0x20A8($gp): nextChannel
    constexpr uint32_t kChannelBase = 0x7D8F20; // lui/addiu $a2: channel record array
    if (ctx->pc == 0x24f910u)
    {
        g.charge(25);
        SET_GPR_S32(ctx, 5, 0);                      // daddu $a1,$zero,$zero: tries
        SET_GPR_S32(ctx, 6, static_cast<int32_t>(kChannelBase)); // addiu $a2
        SET_GPR_S32(ctx, 3, 0);                      // daddu $v1,$a1,$zero: slti probe
    }
    else               // checkpoint resume at the loop head: state is already in ctx
    {
        // $a1/$v1/$a2 live in ctx
    }
    for (;;)
    {
        SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) + 1); // head: addiu $a1,$a1,1
        const bool cont = GPR_S32(ctx, 3) < 44;   // slti $v1,$v1,0x2C + beqz
        SET_GPR_S32(ctx, 2, -1);                  // beqz delay: addiu $v0,-1 (always)
        if (!cont)
            break;                                // gives up: returns -1
        int32_t chan = g.ld32(kNextChannel) + 1; // lw $v1; addiu $v1,$v1,1
        if (chan >= 43)
            chan = 0;                            // slti $a0,$v1,43 + movz $v1,$zero,$a0: wrap at 43
        SET_GPR_S32(ctx, 4, chan);               // daddu $a0,$v1,$zero
        g.st32(kNextChannel, static_cast<uint32_t>(chan)); // sw $a0,nextChannel
        const uint32_t rec = (((static_cast<uint32_t>(chan) << 2) + static_cast<uint32_t>(chan)) << 2)
                             + GPR_U32(ctx, 6); // sll/addu/sll/addu: chan*20 + base
        const uint32_t flags = g.ld16(rec + 4) & 5u; // lhu $v1,4($v0); andi $v1,5
        SET_GPR_S32(ctx, 3, GPR_S32(ctx, 5));    // bnez delay: daddu $v1,$a1 (always)
        if (flags == 0)                          // bnez not taken: channel found
        {
            SET_GPR_S32(ctx, 2, chan);           // daddu $v0,$a0,$zero
            break;
        }
        if (g.backedge(0x24f920, 20))
            return;          // checkpoint may yield at the loop head
    }
    g.ret();                 // $v0 already holds the index or -1
}

} // namespace

// void soundStopSound(int id): stops one sound. id == -1 does nothing. Without
// bit 15, id is a slot index: its bit is moved between the two control words of
// its channelVoiceInfo record pair and the table entry's flag halfword is zeroed.
// With bit 15, the low byte is a channel and bits 8-14 a group: the group entry's
// flag byte is cleared when it matches, then the 43-entry table at 0x7D8F20 is
// scanned and every entry with flag 4, channel and group matching recursively
// calls soundStopSound(entry index) (a guest jal to this same function, $ra =
// 0x24d028). Mirrors soundStopSound__Fi_0x24cf80 instruction by instruction;
// resume heads are the loop head 0x24cff8, the post-call 0x24d028 and the
// plain-slot path 0x24d040 (generated switch), with live state in ctx.
void soundStopSound(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    auto epilogue = [&]()
    {
        // label_24d0ac/24d0b0: restore the callee-saved registers and $ra from the
        // frame, then jr $ra with addiu $sp,$sp,0x30 in the delay slot.
        const uint32_t sp = GPR_U32(ctx, 29);
        SET_GPR_U64(ctx, 16, READ64(sp + 0x00));                // ld $s0,0($sp)
        SET_GPR_U64(ctx, 17, READ64(sp + 0x08));                // ld $s1,8($sp)
        SET_GPR_U64(ctx, 18, READ64(sp + 0x10));                // ld $s2,0x10($sp)
        SET_GPR_U64(ctx, 19, READ64(sp + 0x18));                // ld $s3,0x18($sp)
        SET_GPR_U64(ctx, 31, READ64(sp + 0x20));                // ld $ra,0x20($sp)
        SET_GPR_S32(ctx, 29, GPR_S32(ctx, 29) + 0x30);          // jr delay: addiu $sp,$sp,0x30
        g.ret();                                                // 0x24d0c0: jr $ra
    };
    auto clearSlot = [&]()
    {
        // label_24d040: $a3 (id) is a slot index. Straight-line, no yield; every
        // temporary here is caller-saved, so plain locals stand in for them.
        const uint32_t id = GPR_U32(ctx, 7);
        const uint32_t rec = ADD32(kChannelVoiceInfo, SLL32(id, 1)); // 2-byte record
        const int32_t bank = g.lds8(rec);                       // lb $v1,0($a0)
        const int32_t bit = g.lds8(rec + 1);                    // lb $a0,1($v0)
        const uint32_t wordA = ADD32(GPR_U32(ctx, 28) - 0xe30, SLL32(bank, 2)); // addiu $t0,$gp,-0xE30 + 4*bank
        const uint32_t wordB = ADD32(GPR_U32(ctx, 28) - 0xe28, SLL32(bank, 2)); // addiu $at,$gp,-0xE28 + 4*bank
        const uint32_t mask = 1u << (static_cast<uint32_t>(bit) & 0x1f);        // sllv $a2,$a2,$a0
        const uint32_t wA = g.ld32(wordA);                       // lw $a0,0($t0)
        const uint32_t wB = g.ld32(wordB);                       // lw $v0,0($v1)
        uint32_t x = SLL32(id, 2);                               // sll $a1,$a3,2
        x = ADD32(x, id);                                        // addu $a1,$a1,$a3: *5
        x = SLL32(x, 2);                                         // sll $a1: *20
        g.st16(ADD32(0x7e0000u + x, 0xffff8f24u), 0);           // sh $zero,-0x70DC($at): 0x7D8F24 + 20*id
        g.st32(wordB, wB | mask);                               // or $v0,$v0,$a2 + sw $v0,0($v1)
        g.st32(wordA, wA & ~mask);                              // and $a0,$a0,$a3 + sw $a0,0($t0)
    };

    if (ctx->pc == 0x24cf80u) // fresh entry only: charge, frame, dispatch on id
    {
        g.charge(82);                                            // eeCharge(82) at entry
        ctx->pc = 0x24cf80u;
        SET_GPR_S32(ctx, 29, GPR_S32(ctx, 29) - 0x30);          // addiu $sp,$sp,-0x30
        SET_GPR_U64(ctx, 7, GPR_U64(ctx, 4));                   // daddu $a3,$a0,$zero: id
        SET_GPR_S32(ctx, 2, (int32_t)ADD32(GPR_U32(ctx, 0), 0xffffffffu)); // addiu $v0,$zero,-1
        const uint32_t sp = GPR_U32(ctx, 29);
        WRITE64(sp + 0x00, GPR_U64(ctx, 16));                   // sd $s0,0($sp)
        WRITE64(sp + 0x08, GPR_U64(ctx, 17));                   // sd $s1,8($sp)
        WRITE64(sp + 0x10, GPR_U64(ctx, 18));                   // sd $s2,0x10($sp)
        WRITE64(sp + 0x18, GPR_U64(ctx, 19));                   // sd $s3,0x18($sp)
        const bool idMinus1 = (GPR_U64(ctx, 7) == GPR_U64(ctx, 2)); // beq $a3,$v0
        WRITE64(sp + 0x20, GPR_U64(ctx, 31));                   // beq delay (both paths): sd $ra,0x20($sp)
        if (idMinus1)
        {
            epilogue();                                         // label_24d0ac: id == -1 does nothing
            return;
        }
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 7) & 0x8000);          // andi $v0,$a3,0x8000
        SET_GPR_U64(ctx, 18, GPR_U64(ctx, 7) & 0xff);           // beqz delay (both paths): andi $s2,$a3,0xFF
        if ((GPR_U64(ctx, 2) & 0x8000) == 0)                    // beqz taken: plain slot stop
        {
            clearSlot();                                        // label_24d040
            epilogue();
            return;
        }
        // Bit-15 id: low byte = channel, bits 8-14 = group. Look up the group entry.
        const uint32_t s2 = GPR_U32(ctx, 18);
        const uint32_t s3 = static_cast<uint32_t>(SRA32(GPR_S32(ctx, 7), 8)) & 0x7f; // sra+andi $s3
        SET_GPR_U64(ctx, 19, s3);
        uint32_t x = SLL32(s2, 2);                              // sll $v0,$s2,2
        x = ADD32(x, s2);                                       // addu $v0,$v0,$s2: *5
        x = SLL32(x, 2);                                        // sll $v0: *20
        x = SUB32(x, s2);                                       // subu $v0,$v0,$s2: *19
        const uint32_t ent = ADD32(0x7d8110, SLL32(x, 2));      // addu $v1,$a0,$a1: *76 + (lui 0x7E - 0x7EF0)
        if (g.ld16(ent + 0x38) == s3)                           // lhu $v0,0x38($v1) + bne $v0,$s3
            g.st8(ent + 4, 0);                                  // sb $zero,4($v0): clear the group flag byte
        SET_GPR_U64(ctx, 17, 0);                                // label_24cff0: daddu $s1,$zero,$zero
        SET_GPR_S32(ctx, 16, 0x7d8f20);                         // addiu $s0,$v0,-0x70E0 ($v0 always 0x7E0000)
    }
    else if (ctx->pc == 0x24d040u) // resume insurance: plain-slot path head
    {
        clearSlot();
        epilogue();
        return;
    }
    bool skipBody = (ctx->pc == 0x24d028u); // resume insurance: post-call head does s1++ only
    for (;;) // loop head 0x24cff8 (generated switch resumes here with live ctx)
    {
        if (!skipBody)
        {
            const uint32_t s0 = GPR_U32(ctx, 16);
            bool matched = false;
            if ((g.ld16(s0 + 4) & 4) != 0)                      // lhu+andi: beql skips entries without flag 4
            {
                if (static_cast<int32_t>(static_cast<int16_t>(g.ld16(s0 + 6))) == GPR_S32(ctx, 18))
                    if (static_cast<int32_t>(static_cast<int16_t>(g.ld16(s0 + 8))) == GPR_S32(ctx, 19))
                        matched = true;
            }
            if (matched)
            {
                // jal func_24CF80 (itself): stops slot $s1 through the plain-slot
                // path. $ra = 0x24d028; that path has no loop, so it cannot yield.
                SET_GPR_U32(ctx, 31, 0x24d028u);
                SET_GPR_U64(ctx, 4, GPR_U64(ctx, 17));          // daddu $a0,$s1,$zero
                ctx->pc = 0x24cf80u;
                soundStopSound(rdram, ctx, runtime);
            }
        }
        skipBody = false;
        SET_GPR_S32(ctx, 17, GPR_S32(ctx, 17) + 1);             // branch delay / label_24d028: addiu $s1,$s1,1
        const bool more = ((int64_t)GPR_S64(ctx, 17) < (int64_t)(int32_t)43); // slti $v0,$s1,0x2B
        SET_GPR_S32(ctx, 16, GPR_S32(ctx, 16) + 20);            // bnez delay (both paths): addiu $s0,$s0,0x14
        if (!more)
            break;                                              // b at 0x24d038 -> epilogue
        if (g.backedge(0x24cff8u, 38))
            return;                                             // checkpoint may yield at the loop head
    }
    epilogue();
}

// int soundFadeStream(int stream): clears one stream channel's fade record and bumps
// its fade counter; does nothing once the counter reaches 8.
void soundFadeStream(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(36);
    const uint32_t s = g.arg(0);
    uint32_t x = s << 3; // sll $v0,$a0,3
    x -= s;              // subu $v0,$v0,$a0: *7
    x <<= 4;             // sll $v0: *112
    x += s;              // addu $v0: *113
    x <<= 2;             // sll $a1: record offset, stride 452
    const uint32_t countPtr = kStreamTable + 0x1c0 + x; // addu $t1,$v1,$t2
    const int32_t count = static_cast<int32_t>(g.ld32(countPtr)); // lw $v0,0($t1)
    uint32_t slot = (static_cast<uint32_t>(count) << 1) + static_cast<uint32_t>(count);
    if (count >= 8) // slti $a0,$v0,8 + beqz: counters >= 8 have no fade slots
    {
        g.ret(slot); // delay slot left 3*count in $v0
        return;
    }
    slot <<= 4;      // sll $v0: *16
    slot += x;       // addu $v0,$v0,$a1
    const uint32_t y = kStreamTable + slot + 0x50; // addu chain, daddu $v1,$t0,$zero
    g.st8(y - 0x10, 0);    // sb $zero,0x40($a1)
    g.st32(y + 0x1c, 2);   // sw $a3,0x60($v0)
    g.st32(y, 0);          // sw $zero,0x0($a0)
    g.st32(y + 4, 0);      // sw $zero,0x4($t0)
    g.st32(y + 8, 0);      // sw $zero,0x8($v1)
    g.st32(y + 0xc, 0);    // sw $zero,0x0($a2)
    const uint32_t next = static_cast<uint32_t>(count) + 1; // lw/addiu/sw on $t1
    g.st32(countPtr, next);
    g.ret(next);
}


// void soundChangeVolume(int chan, float left, float right): scales both channels by
// soundSfxVolume (mono-averaged when stereo is off) and by the master volume, clamps
// to [0, 0x3FFF], and updates the SFX channel slot when there is one.
void soundChangeVolume(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(73);
    const int32_t chan = g.sarg(0);
    const uint32_t slot = static_cast<uint32_t>(chan << 1); // delay-slot sll $a2,$a0,1, always
    if (chan == -1)                                         // beq $a0,$v0 -> jr $ra
    {
        g.ret();
        return;
    }
    float l = g.farg(0), r = g.farg(1);                    // $f12, $f13
    const float sfx = g.ldf(kSfxVolume);                   // lwc1 $f0,-0x20C0($gp)
    l = FPU_MUL_S(l, sfx);                                 // mul.s $f12,$f12,$f0
    r = FPU_MUL_S(r, sfx);                                 // bnez delay slot: mul.s $f13, always
    if (g.ld32(kStereoEnable) == 0)                        // bnez $v0 not taken: mono mix
    {
        const float sum = FPU_ADD_S(l, r);                 // add.s $f1,$f12,$f13
        l = FPU_MUL_S(sum, kMonoHalf);                     // mul.s $f12,$f1,$f0 (0x3F000000)
        r = l;                                             // mov.s $f13,$f12
    }
    const float master = g.ldf(kMasterVol);                // lwc1 $f1,-0x59C8($gp)
    const uint32_t info = kChannelVoiceInfo + slot;        // channelVoiceInfo + 2*chan
    const int8_t b1 = g.lds8(info + 1);                    // lb $v1,0x1($a0)
    const int8_t b0 = g.lds8(info);                        // lb $a0,0x0($v0)
    l = FPU_MUL_S(l, master);                              // mul.s $f0,$f12,$f1
    r = FPU_MUL_S(r, master);                              // mul.s $f1,$f13,$f1
    int32_t li = FPU_CVT_W_S(l);                           // cvt.w.s $f2; mfc1 $a0
    int32_t ri = FPU_CVT_W_S(r);                           // cvt.w.s $f0; mfc1 $a3
    const int32_t flags = b0 | (b1 << 1);                  // sll $v1; or $t3
    const int32_t flagsSet = flags | 0x100;                // ori $t4,$t3,0x100
    int32_t left = 0x3fff;                                 // addiu $t1; movn keeps li when < 0x4000
    if (li < 0x4000)
        left = li;                                         // movn $t1,$a0,$v0 (slti $v0)
    if (ri >= 0x4000)
        ri = 0x3fff;                                       // movz $a3,$a1,$v1 (slti $v1)
    const int32_t idx0 = g.ld32(kNmBatchCommands);         // lw $t0,-0x209C($gp)
    if (left < 0)
        left = 0;                                          // movn $t1,$zero,$v0 (slti)
    if (ri < 0)
        ri = 0;                                            // beqz delay slot: movn $a3,$zero,$v1, always
    int32_t idx = idx0;
    if (idx0 < 0x200)                                      // slti $a2,$t0,0x200; beqz not taken
    {
        const uint32_t rec = kVoiceTable + 8u * static_cast<uint32_t>(idx0); // lui/addiu + sll 3
        g.st32(rec + 4, left);                            // sw $t1,0x4($a0)
        g.st16(rec, 1);                                   // sh $a1,0x0($v0)
        g.st32(kNmBatchCommands, static_cast<uint32_t>(idx0) + 1); // sw $v1,0x0($a2): t0+1
        g.st16(rec + 2, static_cast<uint16_t>(flags));     // sh $t3,0x2($v0): no 0x100 bit here
        idx = static_cast<int32_t>(g.ld32(kNmBatchCommands)); // lw $t0,-0x209C($gp) reload
    }
    if (idx < 0x200)                                      // label_24ccf0: slti; beqz not taken
    {
        const uint32_t rec = kVoiceTable + 8u * static_cast<uint32_t>(idx);
        g.st32(rec + 4, static_cast<uint32_t>(ri));       // sw $a3,0x4($a0)
        g.st16(rec + 2, static_cast<uint16_t>(flagsSet)); // sh $t4,0x2($v1)
        const int32_t count = static_cast<int32_t>(g.ld32(kNmBatchCommands)); // lw $v0,0x0($a2)
        g.st16(rec, 1);                                   // sh $a1,0x0($v1)
        g.st32(kNmBatchCommands, static_cast<uint32_t>(count) + 1); // addiu; sw $v0,0x0($a2)
    }
    g.ret();                                              // label_24cd2c: jr $ra
}

// void pan(Point3 const& pos, float nearDist, float farDist, float* outA, float* outB):
// camera-distance ramp for audio panning. dist = |pos - worldCameraPos|; the ramp is 1.0 at or
// below 360 and falls to 0 at farDist (clamped >= 0). val is pos projected onto rows of
// worldCameraMatrix, scaled by 1/farDist and clamped to [-1, 1]. Outputs: outA = ramp*(1-val),
// outB = ramp*(val+1). The original's stack frame is dead scratch; locals mirror it 1:1.
void pan(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(99);
    const uint32_t p = g.arg(0);                        // Point3& input ($a0; scratch later)
    const uint32_t outA = g.arg(1), outB = g.arg(2);   // float* outputs ($a1/$a2)
    const float nearD = g.farg(0), farD = g.farg(1);   // $f12/$f13 (360/840 in recorded runs)
    constexpr uint32_t kPanCenter = 0x37ee80;          // worldCameraPos (lui 0x38 + addiu -0x1180)
    constexpr uint32_t kPanMatrix = 0x37ef00;          // worldCameraMatrix (addiu -0x1100)
    const float dx = FPU_SUB_S(g.ldf(p + 0x0), g.ldf(kPanCenter + 0x0));
    const float dy = FPU_SUB_S(g.ldf(p + 0x4), g.ldf(kPanCenter + 0x4));
    const float dz = FPU_SUB_S(g.ldf(p + 0x8), g.ldf(kPanCenter + 0x8));
    const float d2 = FPU_ADD_S(FPU_ADD_S(FPU_MUL_S(dx, dx), FPU_MUL_S(dy, dy)), FPU_MUL_S(dz, dz));
    const float dist = FPU_SQRT_S(d2);                 // c1 0x44: sqrt.s
    float ramp = 1.0f;                                 // $f12 on return
    if (FPU_C_OLT_S(360.0f, dist))                     // c.lt.s $f4,$f1; bc1f: dist <= 360 keeps 1.0
    {
        const float inv = FPU_DIV_S(1.0f, FPU_SUB_S(farD, nearD)); // div.s (DZ -> inf)
        ramp = FPU_SUB_S(1.0f, FPU_MUL_S(FPU_SUB_S(dist, nearD), inv));
        if (FPU_C_OLT_S(ramp, 0.0f))                  // bc1tl taken: mov.s delay clamps to 0
            ramp = 0.0f;
    }
    const float m0 = g.ldf(kPanMatrix + 0x00);
    const float mC = g.ldf(kPanMatrix + 0x0c);
    const float m18 = g.ldf(kPanMatrix + 0x18);
    const float invFar = FPU_DIV_S(1.0f, farD);       // div.s $f5,$f8,$f13 (DZ -> inf)
    float val = FPU_MUL_S(FPU_ADD_S(FPU_ADD_S(FPU_MUL_S(dx, m0), FPU_MUL_S(dy, mC)),
                                   FPU_MUL_S(dz, m18)), invFar);
    if (FPU_C_OLT_S(val, -1.0f))                      // bc1tl: mov.s $f0,$f9 delay clamps low
        val = -1.0f;
    if (FPU_C_OLT_S(1.0f, val))                       // bc1tl: mov.s $f0,$f8 delay clamps high
        val = 1.0f;
    const float up = FPU_MUL_S(ramp, FPU_ADD_S(val, 1.0f));   // f1 -> outB
    const float down = FPU_MUL_S(ramp, FPU_SUB_S(1.0f, val)); // f0 -> outA
    g.stf(outA, down);                                // swc1 $f0, 0x0($a1)
    g.stf(outB, up);                                 // swc1 $f1, 0x0($a2)
    g.ret();                                         // jr $ra (delay restores $sp; no net change)
}

// int soundContinueStream(int chan): scans the channel's voice entries (stride 0x30 from
// entry+0x6C, count at entry+0x1C0). An entry with flag bit 0x8 gets the bit cleared and ends the
// scan; otherwise $a1 counts visited entries. Returns the masked flags when a bit-0x8 entry is
// found, the entry address when there are no voices, and 0 (the slt result) when the scan exhausts.
void soundContinueStream(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc != 0x24f250u) // fresh call (the generated switch treats any other pc as default)
    {
        g.charge(27);
        const uint32_t chan = g.arg(0);
        uint32_t v0 = SUB32(SLL32(chan, 3), chan);       // sll $v0,$a0,3; subu: 7*chan
        v0 = SLL32(v0, 4);                               // sll $v0,$v0,4
        v0 = ADD32(v0, chan);                            // addu: 0x71*chan
        v0 = SLL32(v0, 2);                              // sll: 0x1C4*chan
        const uint32_t entry = ADD32(v0, 0x7dd290);     // lui/addiu/addu: channel table entry
        const int32_t count = static_cast<int32_t>(g.ld32(entry + 0x1c0)); // lw $v1,0x1C0($v0)
        SET_GPR_S32(ctx, 3, count);
        SET_GPR_U64(ctx, 5, 0);                         // 0x24f240 delay (plain blez: always): a1=0
        if (count <= 0)                                 // blez $v1 taken: no voices
        {
            g.ret();                                   // jr $ra ($v0 = entry address, as generated)
            return;
        }
        SET_GPR_U64(ctx, 6, GPR_U64(ctx, 3));          // daddu $a2,$v1,$zero: limit
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(entry + 0x6c)); // addiu $a0,$v0,0x6C
        SET_GPR_S32(ctx, 7, -9);                       // addiu $a3,$zero,-9: clear-bit mask
    }
    for (;;)
    {
        const uint32_t flags = g.ld32(GPR_U32(ctx, 4)); // 0x24f250: lw $v1,0($a0)
        SET_GPR_S32(ctx, 3, static_cast<int32_t>(flags));
        if ((flags & 8u) == 0)                         // beql $v0,$zero taken: bit not set -> count it
        {
            SET_GPR_S32(ctx, 5, GPR_S32(ctx, 5) + 1); // taken delay: addiu $a1,$a1,1
            const bool more = GPR_S64(ctx, 5) < GPR_S64(ctx, 6); // slt $v0,$a1,$a2 + bnez
            SET_GPR_S32(ctx, 2, more ? 1 : 0);
            SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 0x30); // 0x24f278 delay: addiu $a0 (always)
            if (!more)
                break;                                 // exhausted: $v0 = slt result (0)
            if (g.backedge(0x24f250, 21))
                return;                               // checkpoint may yield at the loop head
            continue;
        }
        // Bit 0x8 set: clear it, write back, and return the new flags.
        SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3) & GPR_U64(ctx, 7)); // and $v0,$v1,$a3
        g.st32(GPR_U32(ctx, 4), GPR_U32(ctx, 2));      // jr delay: sw $v0,0($a0)
        g.ret();                                       // jr $ra
        return;
    }
    g.ret();                                          // jr $ra
}

// int soundAllFlags(int chan): ORs the flag words of one channel's voices. The channel table is at
// 0x7DD290 with stride 0x1C4; word 0x14 gates the read, 0x20 holds the initial flags, 0x1C0 counts
// the voices whose 0x30-stride words (from +0x6C) are ORed in. The bnez delay slot ORs even on the
// final iteration, so the last word always contributes.
void soundAllFlags(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    if (ctx->pc != 0x24f2d8u) // fresh call (the generated switch treats any other pc as default)
    {
        g.charge(29);
        const uint32_t chan = g.arg(0);
        uint32_t v0 = SUB32(SLL32(chan, 3), chan);       // sll $v0,$a0,3; subu $v0,$v0,$a0 (=7*chan)
        v0 = SLL32(v0, 4);                               // sll $v0,$v0,4
        v0 = ADD32(v0, chan);                            // addu $v0,$v0,$a0 (=0x71*chan)
        SET_GPR_S32(ctx, 4, static_cast<int32_t>(SLL32(v0, 2))); // sll $a0,$v0,2 (=0x1C4*chan)
        SET_GPR_S32(ctx, 7, 0x7dd290);                  // lui/addiu $a3: table base
        const uint32_t entry = ADD32(GPR_U32(ctx, 4), 0x7dd290); // addu $v1,$a0,$a3
        SET_GPR_S32(ctx, 3, static_cast<int32_t>(entry));
        const uint32_t gate = g.ld32(entry + 0x14);     // lw $v0,0x14($v1)
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(gate));
        if (gate == 0)                                  // beqz $v0 taken: no voice flags
            SET_GPR_U64(ctx, 6, 0);                    // delay: daddu $a2,$zero,$zero
        else
        {
            SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3));      // daddu $v0,$v1,$zero
            SET_GPR_S32(ctx, 6, static_cast<int32_t>(g.ld32(entry + 0x20))); // lw $a2,0x20($v0)
        }
        const uint32_t count = g.ld32(entry + 0x1c0);  // 0x24f2bc: lw $a1,0x1C0($v0): voice count
        SET_GPR_S32(ctx, 5, static_cast<int32_t>(count));
        if (GPR_S32(ctx, 5) <= 0)                      // blez $a1 taken: return the flags so far
        {
            SET_GPR_U64(ctx, 2, GPR_U64(ctx, 6));      // jr delay: daddu $v0,$a2,$zero
            g.ret();
            return;
        }
        SET_GPR_U64(ctx, 4, GPR_U64(ctx, 5));          // daddu $a0,$a1,$zero: countdown
        SET_GPR_S32(ctx, 3, static_cast<int32_t>(ADD32(GPR_U32(ctx, 2), 0x6c))); // addiu $v1,$v0,0x6C
    }
    for (;;)
    {
        const uint32_t word = g.ld32(GPR_U32(ctx, 3)); // 0x24f2d8: lw $v0,0($v1)
        SET_GPR_S32(ctx, 2, static_cast<int32_t>(word));
        SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) + 0x30);   // addiu $v1,$v1,0x30
        SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) - 1);      // addiu $a0,$a0,-1
        SET_GPR_U64(ctx, 6, GPR_U64(ctx, 6) | GPR_U64(ctx, 2)); // 0x24f2f0 delay: or (always runs)
        if (GPR_U64(ctx, 4) == 0)                      // bnez $a0 not taken: done
            break;
        if (g.backedge(0x24f2d8, 24))
            return;                                    // checkpoint may yield at the loop head
    }
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 6));             // 0x24f2f8 delay: daddu $v0,$a2,$zero
    g.ret();                                          // jr $ra
}

HALOGEN_GAME_FUNC(0x24f4b8, soundDisable, Void);
HALOGEN_GAME_FUNC(0x24f588, soundGetFreeRam, Int);
HALOGEN_GAME_FUNC(0x24a5d0, soundFadeStream, Int);
HALOGEN_GAME_FUNC(0x24cc10, soundChangeVolume, Void);
HALOGEN_GAME_FUNC(0x24cd38, pan, Void);
HALOGEN_GAME_FUNC(0x24f448, soundPrintStream, Void);
HALOGEN_GAME_FUNC(0x24f540, soundLock, Void);
HALOGEN_GAME_FUNC(0x24f910, findChannel, Int);
HALOGEN_GAME_FUNC(0x24f288, soundAllFlags, Int);
HALOGEN_GAME_FUNC(0x24f218, soundContinueStream, Int);
HALOGEN_GAME_FUNC(0x24cf80, soundStopSound, Void);
