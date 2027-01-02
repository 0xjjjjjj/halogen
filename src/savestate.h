#pragma once
// Item 39n (halogen savestates phase 1): host-side file format and save/load
// driver for halogen-render. A state file is the whole emulated machine at one
// point: EE RAM/scratchpad, IOP RAM, GS VRAM + frontend state, VU memory +
// registers, DMA/VIF/GS registers, TLB, timers, pending DMA/GIF work, the EE
// kernel (threads, semas, event flags, alarms, IRQ handlers, deadlines) and the
// runtime's host-side bookkeeping (guest heap blocks, syscall tables).
//
// Known phase-1 gaps (documented in docs/QUEUE.md item 39n): IOP emulator
// internals beyond its 2 MB RAM are not captured (audio RPCs are native), and
// std::function payloads (wait completions, invocation callbacks) are dropped.
#include <cstdint>
#include <string>
#include <vector>

class PS2Runtime;

namespace halogen::savestate
{
    constexpr uint32_t kMagic = 0x53474C48u; // "HLGS" read little-endian
    constexpr uint32_t kVersion = 1;

    // TLV section tags (u32 tag, u64 payload length, payload).
    enum Section : uint32_t
    {
        kSecEeRam = 0x01,        // 32 MB raw
        kSecScratchpad = 0x02,   // 16 KB raw
        kSecIopRam = 0x03,       // 2 MB raw
        kSecGsVram = 0x04,       // 4 MB raw
        kSecVu0Code = 0x05,      // 4 KB raw
        kSecVu0Data = 0x06,      // 4 KB raw
        kSecVu1Code = 0x07,      // 16 KB raw
        kSecVu1Data = 0x08,      // 16 KB raw
        kSecVu0State = 0x09,     // VU1State pod (VU0 interpreter state)
        kSecVu1State = 0x0A,     // VU1State pod
        kSecGsRegs = 0x0B,       // GSRegisters (atomics field-by-field)
        kSecVif0Regs = 0x0C,     // VIFRegisters raw (23 x u32)
        kSecVif1Regs = 0x0D,     // VIFRegisters raw
        kSecDmaRegs = 0x0E,      // all 10 DMA channels, raw (10 x 7 u32)
        kSecIoRegisters = 0x0F, // EE IO register map (count + u32 pairs)
        kSecTlb = 0x10,          // TLB entries
        kSecEeTimers = 0x11,     // 4 x EeTimer via PS2Memory hooks
        kSecVuPending = 0x12,    // pending MSCAL/MSCNT/PATH2-image scalars
        kSecPath3Fifo = 0x13,    // masked PATH3 packets
        kSecPendingGif = 0x14,   // queued GIF transfers
        kSecPendingVif0 = 0x15,  // queued VIF0 transfers
        kSecPendingVif1 = 0x16,  // queued VIF1 transfers
        kSecDmacCauses = 0x17,   // completed DMAC causes awaiting drain
        kSecGsFrontend = 0x18,   // GS::writeState blob
        kSecGifQueue = 0x19,     // GifArbiter::writeState blob
        kSecScheduler = 0x1A,    // EeScheduler::writeState blob (kernel)
        kSecRuntimeExtras = 0x1B // PS2Runtime heap/syscall bookkeeping blob
    };

    struct LoadedFile
    {
        std::vector<char> buf;
        uint64_t saveVsyncTick = 0;
        uint64_t saveEngineFrames = 0;
    };

    // Writes the full state to `path`. Call on the EE executor thread at a
    // quiescent point (no guest function executing); `engineFrames` is stored
    // so a loaded run can resume the engine-frame counter and hash keys.
    bool save(PS2Runtime &runtime, const std::string &path, uint64_t engineFrames);

    // Reads and validates the whole file (main thread, before the run starts).
    bool loadFile(const std::string &path, LoadedFile &out);

    // Applies a loaded file to the runtime. The scheduler section must be
    // applied on the EE executor thread after EeScheduler::reset() and before
    // run(); apply() is written for exactly that position (dispatch thread).
    bool apply(PS2Runtime &runtime, const LoadedFile &file);

    // FNV-1a over 64-bit words of GS VRAM: the per-engine-frame comparison
    // key for the item 39n gate (same host => same endianness => stable).
    uint64_t hashVram(const uint8_t *vram, size_t size);
} // namespace halogen::savestate
