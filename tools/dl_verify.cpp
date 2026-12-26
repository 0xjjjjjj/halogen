// Item 24 check: replay HALOGEN_DL_REC kicks natively, compare GIF bytes and memory per packet
#include "../src/native/vu_world.h"
#include "runtime/gs/gs_frontend.h"
#include "runtime/ps2_memory.h"
#include "runtime/ps2_vu1.h"

#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace
{
    struct Rec
    {
        uint32_t pc, top, itop, frame, cyc;
        VU1State pre, post;
        std::vector<uint8_t> pd, qd, out, code;
        bool hasCode = false;
    };
    bool readRec(FILE *f, Rec &r)
    {
        uint32_t h[8];
        if (std::fread(h, 4, 8, f) != 8 || (h[0] != 0x31524c44u && h[0] != 0x32524c44u) ||
            h[6] != sizeof(VU1State)) return false;
        r.hasCode = h[0] == 0x32524c44u;
        r.pc = h[1]; r.top = h[2]; r.itop = h[3]; r.frame = h[4]; r.cyc = h[7];
        r.pd.resize(16384); r.qd.resize(16384); r.out.resize(h[5]);
        return std::fread(&r.pre, sizeof(VU1State), 1, f) == 1 && std::fread(r.pd.data(), 1, 16384, f) == 16384 &&
               std::fread(&r.post, sizeof(VU1State), 1, f) == 1 && std::fread(r.qd.data(), 1, 16384, f) == 16384 &&
               std::fread(r.out.data(), 1, r.out.size(), f) == r.out.size() &&
               (!r.hasCode || (r.code.resize(16384), std::fread(r.code.data(), 1, 16384, f) == 16384));
    }
    double secs(std::chrono::steady_clock::time_point a)
    {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count();
    }
}

int main(int argc, char **argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: dl_verify rec.bin rec.bin.code [pc=0x230] [maxDiffsShown=3]\n");
        return 2;
    }
    const uint32_t wantPc = argc > 3 ? std::strtoul(argv[3], nullptr, 0) : 0x230u;
    int show = argc > 4 ? std::atoi(argv[4]) : 3;
    FILE *f = std::fopen(argv[1], "rb");
    FILE *cf = std::fopen(argv[2], "rb");
    if (!f || !cf) return 2;
    std::vector<uint8_t> code(16384);
    if (std::fread(code.data(), 1, code.size(), cf) != code.size()) return 2;
    PS2Memory mem;
    if (!mem.initialize()) return 2;
    GS gs;
    gs.init(mem.getGSVRAM(), static_cast<uint32_t>(PS2_GS_VRAM_SIZE), &mem.gs());
    std::memcpy(mem.getVU1Code(), code.data(), code.size());
    std::map<int, unsigned> fb;
    unsigned total = 0, exact = 0, memExact = 0, vtxTotal = 0, vtxExact = 0, interpMemExact = 0;
    unsigned long long cyc = 0, nativeHandledCyc = 0;
    double tNative = 0, tInterp = 0;
    uint32_t maxXY = 0, maxZ = 0;
    unsigned long long qwTotal = 0, qwExact = 0;
    int64_t maxWordDelta = 0;
    unsigned vfDiff[32]{}, viDiff[16]{}, accDiff = 0, qDiff = 0, macDiff = 0, statDiff = 0, clipDiff = 0, iDiff = 0, pDiff = 0, pcDiff = 0;
    int showFlags = 4;
    unsigned decodedKicks = 0, lists_ = 0, stateWrites = 0;
    Rec r;
    while (readRec(f, r))
    {
        if (r.pc != wantPc) continue;
        ++total;
        cyc += r.cyc;
        VU1State st = r.pre;
        std::vector<uint8_t> d = r.pd, gif;
        auto t0 = std::chrono::steady_clock::now();
        extern const uint8_t *g_halogenVu1Code;
        g_halogenVu1Code = r.hasCode ? r.code.data() : code.data();
        if (r.hasCode) std::memcpy(mem.getVU1Code(), r.code.data(), 16384);
        const vuworld::Fallback fr = vuworld::run(r.pc, st, d.data(), 16384, gif);
        tNative += secs(t0);
        ++fb[fr];
        { // interpreter replay of the same kick for host timing (one instance: warm decode cache)
            static VU1Interpreter vu;
            vu.state() = r.pre;
            std::memcpy(mem.getVU1Data(), r.pd.data(), 16384);
            auto t1 = std::chrono::steady_clock::now();
            vu.execute(mem.getVU1Code(), 16384, mem.getVU1Data(), 16384, gs, nullptr, r.pc, r.top, r.itop, 100000);
            tInterp += secs(t1);
            interpMemExact += std::memcmp(mem.getVU1Data(), r.qd.data(), 16384) == 0;
        }
        if (fr != vuworld::kHandled) continue;
        nativeHandledCyc += r.cyc;
        {
            std::vector<vuworld::DrawList> lists;
            if (vuworld::decodeAll(gif.data(), gif.size(), lists))
            {
                ++decodedKicks;
                for (const auto &l : lists) { ++lists_; stateWrites += l.state.size(); }
            }
        }
        for (int k = 1; k < 32; ++k)
            vfDiff[k] += std::memcmp(st.vf[k], r.post.vf[k], 16) != 0;
        for (int k = 1; k < 16; ++k)
            viDiff[k] += st.vi[k] != r.post.vi[k];
        accDiff += std::memcmp(st.acc, r.post.acc, 16) != 0;
        qDiff += std::memcmp(&st.q, &r.post.q, 4) != 0;
        macDiff += st.mac != r.post.mac; statDiff += st.status != r.post.status;
        clipDiff += st.clip != r.post.clip; iDiff += std::memcmp(&st.i, &r.post.i, 4) != 0;
        pDiff += std::memcmp(&st.p, &r.post.p, 4) != 0;
        pcDiff += st.pc != r.post.pc;
        if (st.mac != r.post.mac && showFlags-- > 0)
            std::printf("FLAGS f=%u mac native %04x interp %04x status native %03x interp %03x pre %03x\n",
                        r.frame, st.mac, r.post.mac, st.status, r.post.status, r.pre.status);
        if (st.status != r.post.status && st.mac == r.post.mac && showFlags-- > 0)
            std::printf("STATUS f=%u native %03x interp %03x pre %03x\n", r.frame, st.status, r.post.status, r.pre.status);
        const bool same = gif == r.out;
        if (gif.size() == r.out.size())
            for (size_t k = 0; k + 16 <= gif.size(); k += 16)
            {
                ++qwTotal;
                bool qe = true;
                for (int w = 0; w < 4; ++w)
                {
                    int32_t a4, b4;
                    std::memcpy(&a4, gif.data() + k + w * 4, 4);
                    std::memcpy(&b4, r.out.data() + k + w * 4, 4);
                    if (a4 != b4) { qe = false; maxWordDelta = std::max<int64_t>(maxWordDelta, std::llabs(int64_t(a4) - b4)); }
                }
                qwExact += qe;
            }
        exact += same;
        memExact += d == r.qd;
        vuworld::DrawList a, b;
        if (vuworld::decode(gif.data(), gif.size(), a) && vuworld::decode(r.out.data(), r.out.size(), b) &&
            a.verts.size() == b.verts.size())
        {
            for (size_t i = 0; i < a.verts.size(); ++i)
            {
                const auto &p = a.verts[i], &q = b.verts[i];
                ++vtxTotal;
                const bool ve = std::memcmp(gif.data() + 16 + i * 48, r.out.data() + 16 + i * 48, 48) == 0;
                vtxExact += ve;
                maxXY = std::max<uint32_t>(maxXY, std::max(std::abs(p.x - q.x), std::abs(p.y - q.y)));
                maxZ = std::max<uint32_t>(maxZ, static_cast<uint32_t>(std::abs(static_cast<int64_t>(p.z) - q.z)));
            }
        }
        if (!same && show > 0)
        {
            --show;
            size_t i = 0;
            while (i < gif.size() && i < r.out.size() && gif[i] == r.out[i]) ++i;
            std::printf("DIFF f=%u top=0x%x n=%u bytes native=%zu interp=%zu first diff byte %zu (qword %zu)\n",
                        r.frame, r.top, r.itop, gif.size(), r.out.size(), i, i / 16);
            for (size_t k = i / 16 * 16; k < i / 16 * 16 + 32 && k + 16 <= std::min(gif.size(), r.out.size()); k += 16)
            {
                uint32_t a4[4], b4[4];
                std::memcpy(a4, gif.data() + k, 16);
                std::memcpy(b4, r.out.data() + k, 16);
                std::printf("  q%zu native %08x %08x %08x %08x | interp %08x %08x %08x %08x\n", k / 16, a4[0], a4[1],
                            a4[2], a4[3], b4[0], b4[1], b4[2], b4[3]);
            }
        }
    }
    std::printf("pc=0x%x kicks=%u handled=%u lit=%u cull=%u\n", wantPc, total, fb[0], fb[1], fb[2]);
    std::printf("packets exact %u/%u, data memory exact %u/%u, vertices exact %u/%u, max |dXY| %u (1/16 px), "
                "max |dZ| %u\n", exact, fb[0], memExact, fb[0], vtxExact, vtxTotal, maxXY, maxZ);
    std::printf("GIF qwords exact %llu/%llu, max word delta %lld (raw 32-bit units)\n", qwExact, qwTotal,
                static_cast<long long>(maxWordDelta));
    std::printf("matrix switches 0x220 1/2/3+/4 bones %llu %llu %llu %llu, 0x210 %llu %llu %llu %llu\n",
                (unsigned long long)vuworld::g_paths[0], (unsigned long long)vuworld::g_paths[1],
                (unsigned long long)vuworld::g_paths[2], (unsigned long long)vuworld::g_paths[3],
                (unsigned long long)vuworld::g_paths[4], (unsigned long long)vuworld::g_paths[5],
                (unsigned long long)vuworld::g_paths[6], (unsigned long long)vuworld::g_paths[7]);
    std::printf("registers left different from the interpreter (kicks):");
    for (int k = 1; k < 32; ++k) if (vfDiff[k]) std::printf(" vf%d:%u", k, vfDiff[k]);
    for (int k = 1; k < 16; ++k) if (viDiff[k]) std::printf(" vi%d:%u", k, viDiff[k]);
    std::printf(" acc:%u q:%u i:%u p:%u pc:%u mac:%u status:%u clip:%u\n", accDiff, qDiff, iDiff, pDiff, pcDiff, macDiff,
                statDiff, clipDiff);
    std::printf("decodeAll: %u kicks -> %u draw lists, %u A+D state writes\n", decodedKicks, lists_, stateWrites);
    std::printf("interpreter replay data memory == recorded: %u/%u\n", interpMemExact, total);
    std::printf("VU1 cycles: all kicks %llu, handled kicks %llu (%.1f%%)\n", cyc, nativeHandledCyc,
                cyc ? 100.0 * nativeHandledCyc / cyc : 0.0);
    std::printf("host time per kick: native %.2f us (all kicks incl. fallback checks), interpreter %.2f us\n",
                total ? tNative * 1e6 / total : 0.0, total ? tInterp * 1e6 / total : 0.0);
    return 0;
}
