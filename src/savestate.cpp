// Item 39n (halogen savestates phase 1): file format + save/load driver.
// See src/savestate.h for the section map and known gaps.
#include "savestate.h"

#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h"
#include "runtime/ps2_memory.h"
#include "runtime/ps2_vu1.h"

#include <cstdio>
#include <cstring>
#include <iostream>

namespace halogen::savestate
{
namespace
{
    constexpr size_t kPreambleSize = 4 + 4 + 8 + 8; // magic, version, vsyncTick, engineFrames

    void putU32(std::vector<char> &out, uint64_t value)
    {
        for (int i = 0; i < 4; ++i)
            out.push_back(static_cast<char>((value >> (8 * i)) & 0xFFu));
    }

    void putU64(std::vector<char> &out, uint64_t value)
    {
        for (int i = 0; i < 8; ++i)
            out.push_back(static_cast<char>((value >> (8 * i)) & 0xFFu));
    }

    // Streams one TLV section: tag, payload length, payload.
    void writeSection(FILE *f, uint32_t tag, const std::vector<char> &payload)
    {
        std::vector<char> header;
        putU32(header, tag);
        putU64(header, payload.size());
        fwrite(header.data(), 1, header.size(), f);
        if (!payload.empty())
            fwrite(payload.data(), 1, payload.size(), f);
    }

    void writeRawSection(FILE *f, uint32_t tag, const void *data, size_t size)
    {
        std::vector<char> header;
        putU32(header, tag);
        putU64(header, size);
        fwrite(header.data(), 1, header.size(), f);
        fwrite(data, 1, size, f);
    }

    void writeGsRegs(ps2x::SavestateWriter &w, const GSRegisters &g)
    {
        w.u64(g.pmode);
        w.u64(g.smode1);
        w.u64(g.smode2);
        w.u64(g.srfsh);
        w.u64(g.synch1);
        w.u64(g.synch2);
        w.u64(g.syncv);
        w.u64(g.dispfb1);
        w.u64(g.display1);
        w.u64(g.dispfb2);
        w.u64(g.display2);
        w.u64(g.extbuf);
        w.u64(g.extdata);
        w.u64(g.extwrite);
        w.u64(g.bgcolor);
        w.u64(g.csr.load(std::memory_order_relaxed));
        w.u64(g.vsyncTick.load(std::memory_order_relaxed));
        w.u64(g.imr);
        w.u64(g.busdir);
        w.u64(g.siglblid);
    }

    void readGsRegs(ps2x::SavestateReader &r, GSRegisters &g)
    {
        g.pmode = r.u64();
        g.smode1 = r.u64();
        g.smode2 = r.u64();
        g.srfsh = r.u64();
        g.synch1 = r.u64();
        g.synch2 = r.u64();
        g.syncv = r.u64();
        g.dispfb1 = r.u64();
        g.display1 = r.u64();
        g.dispfb2 = r.u64();
        g.display2 = r.u64();
        g.extbuf = r.u64();
        g.extdata = r.u64();
        g.extwrite = r.u64();
        g.bgcolor = r.u64();
        g.csr.store(r.u64(), std::memory_order_relaxed);
        g.vsyncTick.store(r.u64(), std::memory_order_relaxed);
        g.imr = r.u64();
        g.busdir = r.u64();
        g.siglblid = r.u64();
    }

    void writePendingTransfers(ps2x::SavestateWriter &w,
                               const std::vector<PS2Memory::PendingTransfer> &transfers)
    {
        w.u32(transfers.size());
        for (const auto &t : transfers)
        {
            w.u8(t.fromScratchpad ? 1u : 0u);
            w.u32(t.srcAddr);
            w.u32(t.qwc);
            w.u32(t.chainData.size());
            w.raw(t.chainData.data(), t.chainData.size());
            w.u64(t.r3z5Seq);
        }
    }

    bool readPendingTransfers(ps2x::SavestateReader &r, std::vector<PS2Memory::PendingTransfer> &out)
    {
        out.clear();
        const uint64_t count = r.u32();
        for (uint64_t i = 0; i < count && r.ok(); ++i)
        {
            PS2Memory::PendingTransfer t{};
            t.fromScratchpad = r.u8() != 0u;
            t.srcAddr = static_cast<uint32_t>(r.u32());
            t.qwc = static_cast<uint32_t>(r.u32());
            const uint64_t size = r.u32();
            t.chainData.resize(static_cast<size_t>(size));
            if (!t.chainData.empty())
                r.raw(t.chainData.data(), t.chainData.size());
            t.r3z5Seq = r.u64();
            out.push_back(std::move(t));
        }
        return r.ok();
    }

    void writeByteVectorList(ps2x::SavestateWriter &w, const std::vector<std::vector<uint8_t>> &list)
    {
        w.u32(list.size());
        for (const auto &item : list)
        {
            w.u32(item.size());
            w.raw(item.data(), item.size());
        }
    }

    bool readByteVectorList(ps2x::SavestateReader &r, std::vector<std::vector<uint8_t>> &out)
    {
        out.clear();
        const uint64_t count = r.u32();
        for (uint64_t i = 0; i < count && r.ok(); ++i)
        {
            const uint64_t size = r.u32();
            std::vector<uint8_t> item(static_cast<size_t>(size));
            if (!item.empty())
                r.raw(item.data(), item.size());
            out.push_back(std::move(item));
        }
        return r.ok();
    }
} // namespace

uint64_t hashVram(const uint8_t *vram, size_t size)
{
    uint64_t h = 0xcbf29ce484222325ull;
    const uint64_t prime = 0x100000001b3ull;
    const size_t words = size / sizeof(uint64_t);
    const uint64_t *w = reinterpret_cast<const uint64_t *>(vram); // 64-byte aligned allocations
    for (size_t i = 0; i < words; ++i)
    {
        h ^= w[i];
        h *= prime;
    }
    const uint8_t *tail = vram + words * sizeof(uint64_t);
    for (size_t i = 0; i < size - words * sizeof(uint64_t); ++i)
    {
        h ^= tail[i];
        h *= prime;
    }
    return h;
}

bool save(PS2Runtime &runtime, const std::string &path, uint64_t engineFrames)
{
    PS2Memory &mem = runtime.memory();
    FILE *f = fopen(path.c_str(), "wb");
    if (!f)
    {
        std::cerr << "[savestate] cannot open " << path << " for writing" << std::endl;
        return false;
    }

    // Preamble: magic, version, save-time vsyncTick, save-time engine frames.
    std::vector<char> preamble;
    putU32(preamble, kMagic);
    putU32(preamble, kVersion);
    putU64(preamble, mem.gs().vsyncTick.load(std::memory_order_relaxed));
    putU64(preamble, engineFrames);
    fwrite(preamble.data(), 1, preamble.size(), f);

    writeRawSection(f, kSecEeRam, mem.getRDRAM(), PS2_RAM_SIZE);
    writeRawSection(f, kSecScratchpad, mem.getScratchpad(), PS2_SCRATCHPAD_SIZE);
    writeRawSection(f, kSecIopRam, mem.getIOPRAM(), 2u * 1024u * 1024u);
    writeRawSection(f, kSecGsVram, mem.getGSVRAM(), PS2_GS_VRAM_SIZE);
    writeRawSection(f, kSecVu0Code, mem.getVU0Code(), PS2_VU0_CODE_SIZE);
    writeRawSection(f, kSecVu0Data, mem.getVU0Data(), PS2_VU0_DATA_SIZE);
    writeRawSection(f, kSecVu1Code, mem.getVU1Code(), PS2_VU1_CODE_SIZE);
    writeRawSection(f, kSecVu1Data, mem.getVU1Data(), PS2_VU1_DATA_SIZE);

    {
        ps2x::SavestateWriter w;
        w.pod(runtime.vu0().state());
        writeSection(f, kSecVu0State, w.buffer());
    }
    {
        ps2x::SavestateWriter w;
        w.pod(runtime.vu1().state());
        writeSection(f, kSecVu1State, w.buffer());
    }
    {
        ps2x::SavestateWriter w;
        writeGsRegs(w, mem.gs());
        writeSection(f, kSecGsRegs, w.buffer());
    }
    {
        ps2x::SavestateWriter w;
        w.pod(mem.vif0_regs);
        writeSection(f, kSecVif0Regs, w.buffer());
        ps2x::SavestateWriter w1;
        w1.pod(mem.vif1_regs);
        writeSection(f, kSecVif1Regs, w1.buffer());
        ps2x::SavestateWriter wd;
        for (int i = 0; i < 10; ++i)
            wd.pod(mem.dma_regs[i]);
        writeSection(f, kSecDmaRegs, wd.buffer());
    }
    {
        ps2x::SavestateWriter w;
        w.u32(mem.m_ioRegisters.size());
        for (const auto &[address, value] : mem.m_ioRegisters)
        {
            w.u32(address);
            w.u32(value);
        }
        writeSection(f, kSecIoRegisters, w.buffer());
    }
    {
        ps2x::SavestateWriter w;
        w.u32(mem.m_tlbEntries.size());
        for (const auto &entry : mem.m_tlbEntries)
        {
            w.u32(entry.vpn);
            w.u32(entry.pfn);
            w.u32(entry.mask);
            w.u8(entry.valid ? 1u : 0u);
        }
        writeSection(f, kSecTlb, w.buffer());
    }
    {
        ps2x::SavestateWriter w;
        mem.writeEeTimerState(w);
        writeSection(f, kSecEeTimers, w.buffer());
    }
    {
        ps2x::SavestateWriter w;
        w.u8(mem.m_vu1MscalPending ? 1u : 0u);
        w.u32(mem.m_vu1PendingPc);
        w.u32(mem.m_vu1PendingTop);
        w.u32(mem.m_vu1PendingItop);
        w.u32(mem.m_vif1PendingPath2ImageQwc);
        w.u8(mem.m_vif1PendingPath2DirectHl ? 1u : 0u);
        w.u8(mem.m_path3Masked ? 1u : 0u);
        w.u8(mem.m_vu1DataAliased ? 1u : 0u);
        writeSection(f, kSecVuPending, w.buffer());
    }
    {
        ps2x::SavestateWriter w;
        writeByteVectorList(w, mem.m_path3MaskedFifo);
        writeSection(f, kSecPath3Fifo, w.buffer());
    }
    {
        ps2x::SavestateWriter w;
        writePendingTransfers(w, mem.m_pendingGifTransfers);
        writeSection(f, kSecPendingGif, w.buffer());
        ps2x::SavestateWriter w0;
        writePendingTransfers(w0, mem.m_pendingVif0Transfers);
        writeSection(f, kSecPendingVif0, w0.buffer());
        ps2x::SavestateWriter w1;
        writePendingTransfers(w1, mem.m_pendingVif1Transfers);
        writeSection(f, kSecPendingVif1, w1.buffer());
    }
    {
        ps2x::SavestateWriter w;
        std::lock_guard<std::mutex> lock(mem.m_completedDmacMutex);
        w.u32(mem.m_completedDmacCauses.size());
        for (const uint32_t cause : mem.m_completedDmacCauses)
            w.u32(cause);
        writeSection(f, kSecDmacCauses, w.buffer());
    }
    {
        ps2x::SavestateWriter w;
        runtime.gs().writeState(w);
        writeSection(f, kSecGsFrontend, w.buffer());
    }
    {
        ps2x::SavestateWriter w;
        runtime.gifArbiter().writeState(w);
        writeSection(f, kSecGifQueue, w.buffer());
    }
    {
        ps2x::SavestateWriter w;
        runtime.eeScheduler().writeState(w);
        writeSection(f, kSecScheduler, w.buffer());
    }
    {
        ps2x::SavestateWriter w;
        runtime.writeSavestateExtras(w);
        writeSection(f, kSecRuntimeExtras, w.buffer());
    }

    if (ferror(f))
    {
        std::cerr << "[savestate] write error for " << path << std::endl;
        fclose(f);
        return false;
    }
    if (fclose(f) != 0)
    {
        std::cerr << "[savestate] fclose failed for " << path << std::endl;
        return false;
    }
    return true;
}

bool loadFile(const std::string &path, LoadedFile &out)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (!f)
    {
        std::cerr << "[savestate] cannot open " << path << std::endl;
        return false;
    }
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < static_cast<long>(kPreambleSize))
    {
        std::cerr << "[savestate] " << path << " too small (" << size << " bytes)" << std::endl;
        fclose(f);
        return false;
    }
    out.buf.resize(static_cast<size_t>(size));
    const size_t got = fread(out.buf.data(), 1, out.buf.size(), f);
    fclose(f);
    if (got != out.buf.size())
    {
        std::cerr << "[savestate] " << path << " truncated while reading" << std::endl;
        return false;
    }
    ps2x::SavestateReader r(out.buf.data(), out.buf.size());
    const uint64_t magic = r.u32();
    const uint64_t version = r.u32();
    if (magic != kMagic || version != kVersion)
    {
        std::cerr << "[savestate] bad magic/version in " << path << std::endl;
        return false;
    }
    out.saveVsyncTick = r.u64();
    out.saveEngineFrames = r.u64();
    if (!r.ok())
    {
        std::cerr << "[savestate] preamble truncated" << std::endl;
        return false;
    }
    return true;
}

bool apply(PS2Runtime &runtime, const LoadedFile &file)
{
    PS2Memory &mem = runtime.memory();
    ps2x::SavestateReader r(file.buf.data() + kPreambleSize, file.buf.size() - kPreambleSize);

    bool haveEeRam = false;
    bool haveGsVram = false;
    bool haveScheduler = false;
    std::vector<char> schedulerPayload;
    bool sawScheduler = false;

    while (r.ok())
    {
        // TLV framing: u32 tag, u64 length, payload. Read through a scratch
        // reader so the section payload can be handed to its own parser.
        const size_t pos = static_cast<size_t>(r.position());
        if (pos + 12 > r.size())
            break;
        ps2x::SavestateReader hdr(file.buf.data() + kPreambleSize + pos, r.size() - pos);
        const uint32_t tag = static_cast<uint32_t>(hdr.u32());
        const uint64_t length = hdr.u64();
        if (!hdr.ok() || pos + 12 + length > r.size())
        {
            std::cerr << "[savestate] malformed TLV at offset " << pos << " (tag " << tag << ")"
                      << std::endl;
            return false;
        }
        const char *payload = file.buf.data() + kPreambleSize + pos + 12;
        ps2x::SavestateReader sec(payload, static_cast<size_t>(length));

        switch (tag)
        {
        case kSecEeRam:
            if (length == PS2_RAM_SIZE)
            {
                memcpy(mem.getRDRAM(), payload, PS2_RAM_SIZE);
                haveEeRam = true;
            }
            break;
        case kSecScratchpad:
            if (length == PS2_SCRATCHPAD_SIZE)
                memcpy(mem.getScratchpad(), payload, PS2_SCRATCHPAD_SIZE);
            break;
        case kSecIopRam:
            if (length == 2u * 1024u * 1024u)
                memcpy(mem.getIOPRAM(), payload, 2u * 1024u * 1024u);
            break;
        case kSecGsVram:
            if (length == PS2_GS_VRAM_SIZE)
            {
                memcpy(mem.getGSVRAM(), payload, PS2_GS_VRAM_SIZE);
                haveGsVram = true;
            }
            break;
        case kSecVu0Code:
            if (length == PS2_VU0_CODE_SIZE)
                memcpy(mem.getVU0Code(), payload, PS2_VU0_CODE_SIZE);
            break;
        case kSecVu0Data:
            if (length == PS2_VU0_DATA_SIZE)
                memcpy(mem.getVU0Data(), payload, PS2_VU0_DATA_SIZE);
            break;
        case kSecVu1Code:
            if (length == PS2_VU1_CODE_SIZE)
                memcpy(mem.getVU1Code(), payload, PS2_VU1_CODE_SIZE);
            break;
        case kSecVu1Data:
            if (length == PS2_VU1_DATA_SIZE)
                memcpy(mem.getVU1Data(), payload, PS2_VU1_DATA_SIZE);
            break;
        case kSecVu0State:
            sec.pod(runtime.vu0().state());
            break;
        case kSecVu1State:
            sec.pod(runtime.vu1().state());
            break;
        case kSecGsRegs:
            readGsRegs(sec, mem.gs());
            break;
        case kSecVif0Regs:
            if (length == sizeof(VIFRegisters))
                sec.pod(mem.vif0_regs);
            break;
        case kSecVif1Regs:
            if (length == sizeof(VIFRegisters))
                sec.pod(mem.vif1_regs);
            break;
        case kSecDmaRegs:
            if (length == 10u * sizeof(DMARegisters))
                for (int i = 0; i < 10; ++i)
                    sec.pod(mem.dma_regs[i]);
            break;
        case kSecIoRegisters:
        {
            mem.m_ioRegisters.clear();
            const uint64_t count = sec.u32();
            for (uint64_t i = 0; i < count && sec.ok(); ++i)
                mem.m_ioRegisters[static_cast<uint32_t>(sec.u32())] =
                    static_cast<uint32_t>(sec.u32());
            break;
        }
        case kSecTlb:
        {
            mem.m_tlbEntries.clear();
            const uint64_t count = sec.u32();
            for (uint64_t i = 0; i < count && sec.ok(); ++i)
            {
                PS2Memory::TLBEntry entry{};
                entry.vpn = static_cast<uint32_t>(sec.u32());
                entry.pfn = static_cast<uint32_t>(sec.u32());
                entry.mask = static_cast<uint32_t>(sec.u32());
                entry.valid = sec.u8() != 0u;
                mem.m_tlbEntries.push_back(entry);
            }
            break;
        }
        case kSecEeTimers:
            if (!mem.readEeTimerState(sec))
            {
                std::cerr << "[savestate] EE timer section truncated" << std::endl;
                return false;
            }
            break;
        case kSecVuPending:
            mem.m_vu1MscalPending = sec.u8() != 0u;
            mem.m_vu1PendingPc = static_cast<uint32_t>(sec.u32());
            mem.m_vu1PendingTop = static_cast<uint32_t>(sec.u32());
            mem.m_vu1PendingItop = static_cast<uint32_t>(sec.u32());
            mem.m_vif1PendingPath2ImageQwc = static_cast<uint32_t>(sec.u32());
            mem.m_vif1PendingPath2DirectHl = sec.u8() != 0u;
            mem.m_path3Masked = sec.u8() != 0u;
            mem.m_vu1DataAliased = sec.u8() != 0u;
            break;
        case kSecPath3Fifo:
            if (!readByteVectorList(sec, mem.m_path3MaskedFifo))
                return false;
            break;
        case kSecPendingGif:
            if (!readPendingTransfers(sec, mem.m_pendingGifTransfers))
                return false;
            break;
        case kSecPendingVif0:
            if (!readPendingTransfers(sec, mem.m_pendingVif0Transfers))
                return false;
            break;
        case kSecPendingVif1:
            if (!readPendingTransfers(sec, mem.m_pendingVif1Transfers))
                return false;
            break;
        case kSecDmacCauses:
        {
            std::lock_guard<std::mutex> lock(mem.m_completedDmacMutex);
            mem.m_completedDmacCauses.clear();
            const uint64_t count = sec.u32();
            for (uint64_t i = 0; i < count && sec.ok(); ++i)
                mem.m_completedDmacCauses.push_back(static_cast<uint32_t>(sec.u32()));
            break;
        }
        case kSecGsFrontend:
            if (!runtime.gs().readState(sec))
                return false;
            break;
        case kSecGifQueue:
            if (!runtime.gifArbiter().readState(sec))
                return false;
            break;
        case kSecScheduler:
            // Applied after the loop so kernel state lands on top of memory.
            schedulerPayload.assign(payload, payload + length);
            sawScheduler = true;
            break;
        case kSecRuntimeExtras:
            if (!runtime.readSavestateExtras(sec))
                return false;
            break;
        default:
            // Unknown section: skip (forward compatibility).
            break;
        }

        if (!sec.ok() && tag != kSecScheduler)
        {
            std::cerr << "[savestate] section " << tag << " truncated" << std::endl;
            return false;
        }
        // Advance the outer reader past this section.
        r.skip(12 + static_cast<size_t>(length));
        (void)pos;
    }

    if (!haveEeRam || !haveGsVram)
    {
        std::cerr << "[savestate] missing required sections (eeRam=" << haveEeRam
                  << " gsVram=" << haveGsVram << ")" << std::endl;
        return false;
    }
    if (!sawScheduler)
    {
        std::cerr << "[savestate] no scheduler section" << std::endl;
        return false;
    }
    haveScheduler = true;

    ps2x::SavestateReader sched(schedulerPayload.data(), schedulerPayload.size());
    if (!runtime.eeScheduler().readState(sched))
        return false;
    (void)haveScheduler;
    return true;
}
} // namespace halogen::savestate
