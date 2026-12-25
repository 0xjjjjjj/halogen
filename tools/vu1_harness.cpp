// Standalone VU1 runner (round 5 item 6): execute one VU1 program from images of
// VU1 micro code + data memory, with no game loop, no ELF, no scheduler.
// Links against vendor libps2_runtime.a so it uses the same interpreter core,
// normalizeOperand and FMAC paths as halogen-render.
#include "runtime/gs/gs_frontend.h"
#include "runtime/ps2_memory.h"
#include "runtime/ps2_vu1.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{
    bool loadFile(const char *path, std::vector<uint8_t> &out)
    {
        FILE *f = std::fopen(path, "rb");
        if (!f) return false;
        std::fseek(f, 0, SEEK_END);
        const long n = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        out.resize(static_cast<size_t>(n));
        const size_t rd = std::fread(out.data(), 1, out.size(), f);
        std::fclose(f);
        return rd == out.size();
    }

    uint32_t expo(float v)
    {
        uint32_t u;
        std::memcpy(&u, &v, 4);
        return (u >> 23) & 0xFFu;
    }

    // Count data-memory words whose float exponent is >= 0xF8 (inf/nan/huge) or
    // whose value as float has a huge exponent, like the spike signature.
    void scanData(const uint8_t *d, size_t n, const char *tag)
    {
        size_t huge = 0, infnan = 0;
        for (size_t a = 0; a + 4 <= n; a += 4)
        {
            uint32_t w;
            std::memcpy(&w, d + a, 4);
            const uint32_t e = (w >> 23) & 0xFFu;
            if (e == 0xFFu) ++infnan;
            else if (e >= 0xF8u) ++huge;
        }
        std::fprintf(stderr, "[harness] %s: inf/nan words=%zu exp>=0xF8 words=%zu\n", tag, infnan, huge);
    }
}

int main(int argc, char **argv)
{
    std::string microPath, dataPath, eePath, dumpDataPath, dumpVramPath;
    uint32_t loops = 0;
    uint32_t pc = 0x210, cycles = 200000, top = 0, itop = 0;
    uint32_t replayOff = 0, replayBytes = 0;
    std::vector<std::string> replayFiles;
    std::string runPcs;
    bool dumpRegs = false;
    bool unitUnpack = false;
    uint32_t unitVn = 2, unitVl = 1, unitCl = 1, unitWl = 1, unitNum = 4, unitImm = 0;
    bool unitMask = false;
    for (int i = 1; i < argc; ++i)
    {
        std::string a = argv[i];
        if (a == "--micro" && i + 1 < argc) microPath = argv[++i];
        else if (a == "--data" && i + 1 < argc) dataPath = argv[++i];
        else if (a == "--ee" && i + 1 < argc) eePath = argv[++i];
        else if (a == "--pc" && i + 1 < argc) pc = std::strtoul(argv[++i], nullptr, 0);
        else if (a == "--cycles" && i + 1 < argc) cycles = std::strtoul(argv[++i], nullptr, 0);
        else if (a == "--top" && i + 1 < argc) top = std::strtoul(argv[++i], nullptr, 0);
        else if (a == "--itop" && i + 1 < argc) itop = std::strtoul(argv[++i], nullptr, 0);
        else if (a == "--dump-data" && i + 1 < argc) dumpDataPath = argv[++i];
        else if (a == "--regs") dumpRegs = true;
        else if (a == "--dump-vram" && i + 1 < argc) dumpVramPath = argv[++i];
        else if (a == "--loops" && i + 1 < argc) loops = std::strtoul(argv[++i], nullptr, 0);
        else if (a == "--replay-file") { while (i + 1 < argc && argv[i + 1][0] != '-') replayFiles.push_back(argv[++i]); }
        else if (a == "--run-pcs" && i + 1 < argc) runPcs = argv[++i];
        else if (a == "--replay-list" && i + 1 < argc)
        {
            std::string listPath = argv[++i];
            FILE *lf = std::fopen(listPath.c_str(), "r");
            if (!lf) { std::fprintf(stderr, "[harness] cannot open %s\n", listPath.c_str()); return 2; }
            char line[4096];
            while (std::fgets(line, sizeof(line), lf))
            {
                size_t n = std::strlen(line);
                while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
                if (n) replayFiles.push_back(line);
            }
            std::fclose(lf);
        }
        else if (a == "--unit-unpack") unitUnpack = true;
        else if (a == "--vn" && i + 1 < argc) unitVn = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 0));
        else if (a == "--vl" && i + 1 < argc) unitVl = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 0));
        else if (a == "--mask" && i + 1 < argc) unitMask = std::strtoul(argv[++i], nullptr, 0) != 0u;
        else if (a == "--cl" && i + 1 < argc) unitCl = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 0));
        else if (a == "--wlen" && i + 1 < argc) unitWl = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 0));
        else if (a == "--unum" && i + 1 < argc) unitNum = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 0));
        else if (a == "--uimm" && i + 1 < argc) unitImm = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 0));
        else if (a == "--replay" && i + 2 < argc)
        { replayOff = std::strtoul(argv[++i], nullptr, 0); replayBytes = std::strtoul(argv[++i], nullptr, 0); }
        else { std::fprintf(stderr, "vu1_harness: unknown arg %s\n", a.c_str()); return 2; }
    }
    if (microPath.empty() || dataPath.empty())
    {
        std::fprintf(stderr,
                     "usage: vu1_harness --micro BIN --data BIN [--ee BIN] [--pc N] [--cycles N]\n"
                     "                   [--top N --itop N] [--dump-data BIN] [--regs]\n");
        return 2;
    }

    std::vector<uint8_t> micro, data;
    if (!loadFile(microPath.c_str(), micro) || micro.size() != PS2_VU1_CODE_SIZE)
    {
        std::fprintf(stderr, "[harness] bad --micro %s\n", microPath.c_str());
        return 2;
    }
    if (!loadFile(dataPath.c_str(), data) || data.size() != PS2_VU1_DATA_SIZE)
    {
        std::fprintf(stderr, "[harness] bad --data %s\n", dataPath.c_str());
        return 2;
    }

    PS2Memory mem;
    if (!mem.initialize())
    {
        std::fprintf(stderr, "[harness] PS2Memory init failed\n");
        return 2;
    }
    if (!eePath.empty())
    {
        std::vector<uint8_t> ee;
        if (loadFile(eePath.c_str(), ee) && ee.size() <= 32u * 1024u * 1024u)
            std::memcpy(mem.getRDRAM(), ee.data(), ee.size());
    }
    GS gs;
    gs.init(mem.getGSVRAM(), static_cast<uint32_t>(PS2_GS_VRAM_SIZE), &mem.gs());

    std::memcpy(mem.getVU1Code(), micro.data(), PS2_VU1_CODE_SIZE);
    std::memcpy(mem.getVU1Data(), data.data(), PS2_VU1_DATA_SIZE);
    scanData(mem.getVU1Data(), PS2_VU1_DATA_SIZE, "input data");

    if (unitUnpack)
    {
        // One STCYCL(cl,wl) + one UNPACK(vn,vl,mask,num,imm), payload of num vectors.
        // VU1 data is preloaded with a sentinel so "field left untouched" is visible.
        for (uint32_t a = 0; a < PS2_VU1_DATA_SIZE; a += 4)
        {
            const uint32_t sentinel = 0x41c8cccdu; // 25.1f
            std::memcpy(mem.getVU1Data() + a, &sentinel, 4);
        }
        std::vector<uint8_t> stream;
        auto push = [&stream](uint32_t w)
        {
            stream.push_back(static_cast<uint8_t>(w & 0xFFu));
            stream.push_back(static_cast<uint8_t>((w >> 8) & 0xFFu));
            stream.push_back(static_cast<uint8_t>((w >> 16) & 0xFFu));
            stream.push_back(static_cast<uint8_t>((w >> 24) & 0xFFu));
        };
        push((1u << 24) | (1u << 16) | ((unitWl << 8) | unitCl)); // STCYCL num=1 imm=(wl<<8)|cl
        const uint32_t topByte = 0x60u | ((unitVn << 2) & 0xCu) | (unitVl & 3u) | (unitMask ? 0x10u : 0u);
        push((topByte << 24) | (unitNum << 16) | unitImm);
        for (uint32_t v = 0; v < unitNum + 1u; ++v) // one extra vector: PCSX2 reads past V3/V2 vectors
        {
            for (uint32_t c = 0; c < 4u; ++c)
            {
                const int16_t s16 = static_cast<int16_t>(0x1000 + v * 16 + c);
                const uint8_t b[2] = {static_cast<uint8_t>(s16 & 0xFFu), static_cast<uint8_t>((s16 >> 8) & 0xFFu)};
                stream.push_back(b[0]);
                stream.push_back(b[1]);
            }
        }
        mem.processVIF1Data(stream.data(), static_cast<uint32_t>(stream.size()));
        std::fprintf(stderr, "[unit] vn=%u vl=%u mask=%u cl=%u wl=%u num=%u imm=0x%x payloadBytes=%zu\n",
                     unitVn, unitVl, unitMask ? 1u : 0u, unitCl, unitWl, unitNum, unitImm, stream.size() - 8u);
        const uint32_t baseVec = unitImm & 0x3FFu;
        for (uint32_t v = 0; v < unitNum; ++v)
        {
            const uint32_t off = ((baseVec + v) & 0x3FFu) * 16u;
            uint32_t w[4];
            std::memcpy(w, mem.getVU1Data() + off, sizeof(w));
            std::fprintf(stderr, "[unit] vec%02u @0x%04x: %08x %08x %08x %08x\n", v, off, w[0], w[1], w[2], w[3]);
        }
        return 0;
    }

    if (replayBytes != 0 || !replayFiles.empty())
    { // item 6 fallback: replay a VIF1 packet buffer through our unpack into
      // VU1 data memory, offline, no game loop. --replay-file takes the exact
      // chain bytes dumped by the r9a probe; --replay takes an EE offset/size.
        for (const std::string &rf : replayFiles)
        {
            std::vector<uint8_t> chain;
            if (!loadFile(rf.c_str(), chain))
            {
                std::fprintf(stderr, "[harness] bad --replay-file %s\n", rf.c_str());
                return 2;
            }
            mem.processVIF1Data(chain.data(), static_cast<uint32_t>(chain.size()));
        }
        std::fprintf(stderr, "[harness] replayed %zu chain(s)\n", replayFiles.size());
        if (!runPcs.empty())
        { // run the kicked VU1 programs after the uploads, like the live flow
            VU1Interpreter runVu;
            size_t pos = 0;
            while (pos < runPcs.size())
            {
                size_t comma = runPcs.find(',', pos);
                const std::string tok = runPcs.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
                pos = comma == std::string::npos ? runPcs.size() + 1 : comma + 1;
                if (tok.empty()) continue;
                const uint32_t rpc = static_cast<uint32_t>(std::strtoul(tok.c_str(), nullptr, 0));
                runVu.execute(mem.getVU1Code(), PS2_VU1_CODE_SIZE, mem.getVU1Data(), PS2_VU1_DATA_SIZE,
                              gs, &mem, rpc, 0, 0, 100000);
                std::fprintf(stderr, "[harness] ran pc=0x%x -> 0x%x cycles=%llu\n", rpc, runVu.state().pc,
                             static_cast<unsigned long long>(runVu.state().cycles));
            }
            scanData(mem.getVU1Data(), PS2_VU1_DATA_SIZE, "after programs");
        }
        if (replayBytes != 0)
        {
            const uint8_t *ee = mem.getRDRAM();
            std::fprintf(stderr, "[harness] replay VIF1 from EE 0x%x (%u bytes)\n", replayOff, replayBytes);
            mem.processVIF1Data(ee + replayOff, replayBytes);
        }
        scanData(mem.getVU1Data(), PS2_VU1_DATA_SIZE, "after replay");
        if (!dumpDataPath.empty())
        {
            if (FILE *f = std::fopen(dumpDataPath.c_str(), "wb"))
            {
                std::fwrite(mem.getVU1Data(), 1, PS2_VU1_DATA_SIZE, f);
                std::fclose(f);
            }
        }
        return 0;
    }

    if (loops > 0)
    { // timing: rerun the program from the same input image, report host time per run
        std::vector<uint8_t> data0(mem.getVU1Data(), mem.getVU1Data() + PS2_VU1_DATA_SIZE);
        VU1Interpreter tv;
        unsigned long long cyc = 0;
        const auto t0 = std::chrono::steady_clock::now();
        for (uint32_t n = 0; n < loops; ++n)
        {
            std::memcpy(mem.getVU1Data(), data0.data(), PS2_VU1_DATA_SIZE);
            const uint64_t c0 = tv.state().cycles;
            tv.execute(mem.getVU1Code(), PS2_VU1_CODE_SIZE, mem.getVU1Data(), PS2_VU1_DATA_SIZE,
                       gs, &mem, pc, top, itop, cycles);
            cyc += tv.state().cycles - c0;
        }
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        std::fprintf(stderr, "[harness] loops=%u us/run=%.2f vuCycles/run=%llu MHz=%.1f\n", loops, us / loops,
                     cyc / loops, cyc / us);
        std::memcpy(mem.getVU1Data(), data0.data(), PS2_VU1_DATA_SIZE);
    }

    VU1Interpreter vu1;
    vu1.execute(mem.getVU1Code(), PS2_VU1_CODE_SIZE, mem.getVU1Data(), PS2_VU1_DATA_SIZE,
                gs, &mem, pc, top, itop, cycles);

    const VU1State &st = vu1.state();
    std::fprintf(stderr, "[harness] ran pc=0x%x -> pc=0x%x cycles=%llu status=0x%x mac=0x%x clip=0x%x\n",
                 pc, st.pc, static_cast<unsigned long long>(st.cycles), st.status, st.mac, st.clip);
    scanData(mem.getVU1Data(), PS2_VU1_DATA_SIZE, "output data");

    if (dumpRegs)
    {
        std::fprintf(stderr, "[harness] vf:\n");
        for (int r = 0; r < 32; ++r)
        {
            uint32_t w[4];
            std::memcpy(w, st.vf[r], sizeof(w));
            std::fprintf(stderr, "  vf%02d %08x %08x %08x %08x\n", r, w[0], w[1], w[2], w[3]);
        }
        std::fprintf(stderr, "[harness] vi:");
        for (int r = 0; r < 16; ++r) std::fprintf(stderr, " %08x", static_cast<uint32_t>(st.vi[r]));
        uint32_t aw[4], qw, pw, iw;
        std::memcpy(aw, st.acc, sizeof(aw));
        std::memcpy(&qw, &st.q, 4);
        std::memcpy(&pw, &st.p, 4);
        std::memcpy(&iw, &st.i, 4);
        std::fprintf(stderr, "\n[harness] acc %08x %08x %08x %08x q=%08x p=%08x i=%08x r=%08x\n",
                     aw[0], aw[1], aw[2], aw[3], qw, pw, iw, st.r);
    }

    if (!dumpDataPath.empty())
    {
        if (FILE *f = std::fopen(dumpDataPath.c_str(), "wb"))
        {
            std::fwrite(mem.getVU1Data(), 1, PS2_VU1_DATA_SIZE, f);
            std::fclose(f);
        }
    }
    if (!dumpVramPath.empty())
    { // GS output of the run's XGKICKs, for interpreter-vs-candidate comparison
        if (FILE *f = std::fopen(dumpVramPath.c_str(), "wb"))
        {
            std::fwrite(mem.getGSVRAM(), 1, PS2_GS_VRAM_SIZE, f);
            std::fclose(f);
        }
    }
    return 0;
}
