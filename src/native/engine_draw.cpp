// Engine-level draw recording, observe-only: world polysets decoded once (docs/native-render.md).
#include "engine_draw.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unordered_map>
#include <vector>

extern int g_vifLogFrame; // present-frame counter (main_headless_render.cpp)

namespace enginedraw
{
namespace
{
    constexpr uint32_t kRamMask = 0x1FFFFFFu;
    constexpr uint32_t kDrawAddToList = 0x15eb80u;   // drawAddToList(chain, list, _texture*, _drawRecord*, int)
    constexpr uint32_t kDrawWaitFinished = 0x15faa0u; // frame end
    constexpr uint32_t kRetWorldPolyset = 0x17a5f4u;  // return address of drawWorldPolyset's call
    constexpr uint32_t kRetWorldObject = 0x179b14u;   // return address of drawWorldObject's call
    constexpr uint32_t kMscal230 = 0x46u;            // MSCAL imm of VU1 program 0x230 (startPC = imm*8)

    PS2Runtime::RecompiledFunction g_addToList = nullptr, g_waitFinished = nullptr;
    const uint8_t *g_ram = nullptr;
    std::string g_dir = "/tmp/enginedraw";
    int g_f0 = -1, g_f1 = -1; // dump range of present frames (inclusive)
    bool g_list = false;      // HALOGEN_ENGINE_DRAW_LIST: print the VIF ops of the first meshes

    uint32_t rd32(uint32_t a) { uint32_t v; std::memcpy(&v, g_ram + (a & kRamMask), 4); return v; }
    uint64_t rd64(uint32_t a) { uint64_t v; std::memcpy(&v, g_ram + (a & kRamMask), 8); return v; }

    // One VIF code as the VIF1 decoder sees it, with where its data sits in the walked span.
    struct VifOp
    {
        uint8_t cmd, num;
        uint16_t imm;
        uint32_t data, bytes; // offset into the span, data size
        uint8_t cl, wl, mode; // STCYCL and STMOD in force
    };

    // Walk a VIF stream; unpack sizes follow CL/WL (filling writes read fewer elements).
    void walkVif(const uint8_t *p, uint32_t size, std::vector<VifOp> &ops)
    {
        uint32_t at = 0;
        uint8_t cl = 1, wl = 1, mode = 0;
        while (at + 4 <= size)
        {
            uint32_t code;
            std::memcpy(&code, p + at, 4);
            at += 4;
            VifOp op{static_cast<uint8_t>((code >> 24) & 0x7Fu), static_cast<uint8_t>((code >> 16) & 0xFFu),
                     static_cast<uint16_t>(code & 0xFFFFu), at, 0, cl, wl, mode};
            const uint32_t c = op.cmd;
            if (c >= 0x60u)
            {
                const uint32_t n = op.num ? op.num : 256u;
                const uint32_t reads = wl <= cl ? n : (n / wl) * cl + std::min(n % wl, static_cast<uint32_t>(cl));
                const uint32_t vn = (c >> 2) & 3u, vl = c & 3u;
                const uint32_t bits = (c & 0xFu) == 0xFu ? 16u : (vn + 1u) * (32u >> vl);
                op.bytes = (reads * bits + 31u) / 32u * 4u;
            }
            else if (c == 0x01u) { cl = op.imm & 0xFFu; wl = op.imm >> 8; }
            else if (c == 0x05u) mode = op.imm & 3u;
            else if (c == 0x20u) op.bytes = 4;
            else if (c == 0x30u || c == 0x31u) op.bytes = 16;
            else if (c == 0x4Au) op.bytes = (op.num ? op.num : 256u) * 8u;
            else if (c == 0x50u || c == 0x51u) op.bytes = (op.imm ? op.imm : 0x10000u) * 16u;
            op.cl = cl; op.wl = wl; op.mode = mode;
            if (at + op.bytes > size) break;
            at += op.bytes;
            ops.push_back(op);
        }
    }

    uint32_t fnv(const uint8_t *p, uint32_t n, uint32_t h = 2166136261u)
    {
        for (uint32_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
        return h;
    }

    struct Vertex { uint32_t pos; uint16_t u, v; }; // pos indexes Mesh::pos; UV in 10.4 texels
    struct Mesh
    {
        uint32_t key = 0, qwc = 0, check = 0, offsetMode = 0, batches = 0, skipped = 0;
        std::vector<int16_t> pos;  // xyz per stored vertex, as unpacked (V3-16)
        std::vector<int8_t> nrm;   // xyz per stored vertex (V3-8)
        std::vector<Vertex> verts;
        std::vector<uint32_t> tris;
        bool written = false;
    };

    // Cheap identity check of a cached packet: size plus head and tail bytes.
    uint32_t quickCheck(uint32_t addr, uint32_t qwc)
    {
        const uint8_t *p = g_ram + (addr & kRamMask);
        const uint32_t n = qwc * 16u, k = std::min(n, 64u);
        return fnv(p + n - k, k, fnv(p, k, qwc));
    }

    struct Batch { const VifOp *u[6]; };
    std::unordered_map<uint32_t, uint32_t> g_skipMscal; // MSCAL imm of batches not decoded
    std::unordered_map<uint32_t, uint32_t> g_callers;   // drawAddToList calls per return address

    // One 0x230 batch into triangles: the VU's slot table (index rows, then stitch rows) replayed.
    void addBatch(Mesh &m, const uint8_t *p, const Batch &b)
    {
        const VifOp &posU = *b.u[0], &nrmU = *b.u[1], &idxU = *b.u[2], &stU = *b.u[3], &gifU = *b.u[4], &uvU = *b.u[5];
        const uint32_t n = posU.num ? posU.num : 256u;
        uint64_t tag;
        std::memcpy(&tag, p + gifU.data, 8);
        const uint32_t nloop = tag & 0x7FFFu, nreg = static_cast<uint32_t>(tag >> 60) ? static_cast<uint32_t>(tag >> 60) : 16u;
        const uint32_t idxRows = idxU.num ? idxU.num : 256u, uvs = uvU.num ? uvU.num : 256u;
        if (idxRows < n + 2u || uvs < nloop || nloop > 1024u) { ++m.skipped; return; }
        const uint32_t base = static_cast<uint32_t>(m.pos.size() / 3u);
        for (uint32_t i = 0; i < n; ++i)
        {
            int16_t xyz[3];
            std::memcpy(xyz, p + posU.data + i * 6u, 6);
            for (int c = 0; c < 3; ++c) m.pos.push_back(xyz[c]);
            for (int c = 0; c < 3; ++c) m.nrm.push_back(static_cast<int8_t>(p[nrmU.data + i * 3u + c]));
        }
        std::vector<int32_t> slot(nloop, -1);
        std::vector<uint8_t> adc(nloop, 0);
        auto rec = [&](uint16_t raw) { return static_cast<uint32_t>(raw & 0x7FFFu) / nreg; };
        auto put = [&](uint16_t raw, int32_t v) {
            const uint32_t r = rec(raw);
            if (r < nloop) { slot[r] = v; adc[r] = (raw & 0x8000u) ? 1 : 0; }
        };
        auto get = [&](uint16_t raw) { const uint32_t r = rec(raw); return r < nloop ? slot[r] : -1; };
        for (uint32_t k = 0; k < n + 2u; ++k) // pipelined loop: row k stores vertex k-2
        {
            uint16_t row[3];
            std::memcpy(row, p + idxU.data + k * 6u, 6);
            const int32_t copied = get(row[1]);
            put(row[0], k >= 2u ? static_cast<int32_t>(base + k - 2u) : -1);
            put(row[2], copied);
        }
        uint16_t cnt;
        std::memcpy(&cnt, p + stU.data, 2);
        const uint32_t stRows = stU.num ? stU.num : 256u;
        for (uint32_t e = 1; e <= cnt && e < stRows; ++e)
        {
            uint16_t row[4];
            std::memcpy(row, p + stU.data + e * 8u, 8);
            const int32_t va = get(row[0]), vs = get(row[2]);
            put(row[1], va);
            put(row[3], vs);
        }
        std::vector<int32_t> vid(nloop, -1);
        std::unordered_map<uint64_t, uint32_t> seen;
        for (uint32_t r = 0; r < nloop; ++r)
        {
            if (slot[r] < 0) continue;
            uint16_t uv[2];
            std::memcpy(uv, p + uvU.data + r * 4u, 4);
            const uint64_t key = (static_cast<uint64_t>(slot[r]) << 32) | (static_cast<uint32_t>(uv[1]) << 16) | uv[0];
            auto it = seen.find(key);
            if (it == seen.end())
            {
                it = seen.emplace(key, static_cast<uint32_t>(m.verts.size())).first;
                m.verts.push_back({static_cast<uint32_t>(slot[r]), uv[0], uv[1]});
            }
            vid[r] = static_cast<int32_t>(it->second);
        }
        for (uint32_t r = 2; r < nloop; ++r) // GS triangle strip: a kick without ADC draws (r-2, r-1, r)
        {
            if (adc[r] || vid[r] < 0 || vid[r - 1] < 0 || vid[r - 2] < 0) continue;
            m.tris.push_back(static_cast<uint32_t>(vid[r - 2]));
            m.tris.push_back(static_cast<uint32_t>(vid[r - 1]));
            m.tris.push_back(static_cast<uint32_t>(vid[r]));
        }
        ++m.batches;
    }

    void listOps(const char *what, uint32_t addr, const uint8_t *p, const std::vector<VifOp> &ops)
    {
        std::fprintf(stderr, "[enginedraw] %s 0x%x ops=%zu\n", what, addr, ops.size());
        int shown = 0;
        for (const VifOp &o : ops)
        {
            if (++shown > 40) break;
            uint32_t w0 = 0;
            if (o.bytes >= 4) std::memcpy(&w0, p + o.data, 4);
            std::fprintf(stderr, "  cmd=%02x num=%3u imm=%04x bytes=%5u cl=%u wl=%u mode=%u w0=%08x\n", o.cmd, o.num,
                         o.imm, o.bytes, o.cl, o.wl, o.mode, w0);
        }
    }

    // A 0x230 batch: pos, nrm, idx, stitch, tag, MSCAL, then uv into the running batch's output.
    void decodeMesh(Mesh &m, uint32_t addr, uint32_t qwc)
    {
        const uint8_t *p = g_ram + (addr & kRamMask);
        std::vector<VifOp> ops;
        walkVif(p, qwc * 16u, ops);
        static int listed = 0;
        if (g_list && listed++ < 1) listOps("mesh", addr, p, ops);
        static const uint8_t kFmt[6] = {0x69, 0x6A, 0x69, 0x6D, 0x6C, 0x65};
        std::vector<const VifOp *> pending;
        bool called = false; // MSCAL 0x230 seen after five matching unpacks
        for (const VifOp &o : ops)
        {
            if (o.cmd >= 0x60u)
            {
                if (!called) { pending.push_back(&o); continue; }
                if ((o.cmd & 0x6Fu) == kFmt[5])
                    addBatch(m, p, Batch{{pending[0], pending[1], pending[2], pending[3], pending[4], &o}});
                else ++m.skipped;
                pending.clear();
                called = false;
                continue;
            }
            if (o.cmd == 0x05u && pending.empty()) m.offsetMode = o.imm & 3u;
            if (o.cmd != 0x14u && o.cmd != 0x15u && o.cmd != 0x17u) continue;
            bool ok = o.imm == kMscal230 && pending.size() == 5u;
            for (size_t i = 0; ok && i < 5u; ++i) ok = (pending[i]->cmd & 0x6Fu) == kFmt[i];
            if (ok) called = true;
            else { ++m.skipped; ++g_skipMscal[o.imm]; pending.clear(); }
        }
    }

    std::unordered_map<uint32_t, Mesh> g_meshes;
    uint64_t g_built = 0, g_hits = 0;

    Mesh &mesh(uint32_t addr, uint32_t qwc)
    {
        const uint32_t check = quickCheck(addr, qwc);
        auto it = g_meshes.find(addr);
        if (it != g_meshes.end() && it->second.qwc == qwc && it->second.check == check) { ++g_hits; return it->second; }
        Mesh &m = g_meshes[addr];
        m = Mesh{};
        m.key = addr; m.qwc = qwc; m.check = check;
        decodeMesh(m, addr, qwc);
        ++g_built;
        return m;
    }

    // One recorded draw: which mesh, with which transform and GS state.
    struct Item
    {
        uint32_t kind, packet, qwc, record, flags, texture, list, cellWord, texOffset, nrows, nad, mscals;
        int32_t row[4];  // STROW: added to positions by the unpack in offset mode
        float m[6][4];   // UNPACK V4-32 to qword 0: vf1-vf4 (clip matrix) and env rows
        uint8_t reg[8];
        uint64_t val[8]; // A+D writes of the setup DIRECT
    };
    std::vector<Item> g_items;

    // drawWorldPolyset's chain: CNT setup (DIRECT, matrix, lights, STROW), then REF to the mesh.
    void recordWorld(uint8_t *rdram, R5900Context *ctx, uint32_t kind)
    {
        Item it{};
        it.kind = kind; // 1 polyset, 2 world object (recorded, not decoded yet)
        it.record = GPR_U32(ctx, 16);
        it.list = GPR_U32(ctx, 5);
        it.texture = GPR_U32(ctx, 6);
        it.flags = rd32(it.record + 0x24u);
        it.cellWord = rd32(it.record + 0x34u);
        it.texOffset = rd32(it.record + 0x20u);
        std::vector<uint8_t> setup;
        uint32_t tagAt = GPR_U32(ctx, 4) & kRamMask;
        for (int guard = 0; guard < 16; ++guard)
        {
            const uint64_t tag = rd64(tagAt);
            const uint32_t qwc = tag & 0xFFFFu, id = (tag >> 28) & 7u, addr = (tag >> 32) & 0x7FFFFFFFu;
            const uint8_t *t = rdram + tagAt;
            if (!it.packet) setup.insert(setup.end(), t + 8, t + 16);
            if (id == 3u) { it.packet = addr; it.qwc = qwc; tagAt += 16u; continue; } // REF: the stored mesh
            if (id != 1u && id != 7u) break; // only CNT and END in this chain
            const uint8_t *d = rdram + ((tagAt + 16u) & kRamMask);
            if (!it.packet) setup.insert(setup.end(), d, d + qwc * 16u);
            tagAt += 16u + qwc * 16u;
            if (id == 7u) break;
        }
        std::vector<VifOp> ops;
        walkVif(setup.data(), static_cast<uint32_t>(setup.size()), ops);
        static int listed[3] = {};
        if (g_list && listed[kind]++ < 2)
        {
            listOps(kind == 1 ? "setup" : "object setup", GPR_U32(ctx, 4), setup.data(), ops);
            std::vector<VifOp> pops;
            if (kind == 2 && it.packet) walkVif(rdram + (it.packet & kRamMask), it.qwc * 16u, pops);
            if (kind == 2 && it.packet) listOps("object packet", it.packet, rdram + (it.packet & kRamMask), pops);
        }
        for (const VifOp &o : ops)
        {
            const uint8_t *d = setup.data() + o.data;
            if (o.cmd == 0x30u) std::memcpy(it.row, d, 16);
            else if (o.cmd == 0x14u) ++it.mscals;
            else if (o.cmd == 0x6Cu && (o.imm & 0x3FFu) == 0u && !it.nrows)
            {
                it.nrows = std::min<uint32_t>(o.num ? o.num : 256u, 6u);
                std::memcpy(it.m, d, it.nrows * 16u);
            }
            else if (o.cmd == 0x50u && o.bytes >= 16u)
            {
                uint64_t gt;
                std::memcpy(&gt, d, 8);
                const uint32_t nloop = gt & 0x7FFFu;
                for (uint32_t k = 0; k < nloop && it.nad < 8u && 16u + k * 16u + 16u <= o.bytes; ++k)
                {
                    std::memcpy(&it.val[it.nad], d + 16u + k * 16u, 8);
                    it.reg[it.nad++] = d[16u + k * 16u + 8u];
                }
            }
        }
        if (kind == 1 && it.packet && it.qwc) mesh(it.packet, it.qwc);
        g_items.push_back(it);
    }

    void writeMeshes()
    {
        FILE *f = std::fopen((g_dir + "/meshes.bin").c_str(), "ab");
        if (!f) return;
        for (auto &kv : g_meshes)
        {
            Mesh &m = kv.second;
            if (m.written) continue;
            m.written = true;
            const uint32_t hdr[8] = {0x314D4445u, m.key, m.qwc, m.check, m.offsetMode,
                                     static_cast<uint32_t>(m.pos.size() / 3u), static_cast<uint32_t>(m.verts.size()),
                                     static_cast<uint32_t>(m.tris.size() / 3u)};
            std::fwrite(hdr, sizeof(hdr), 1, f);
            std::fwrite(m.pos.data(), 2, m.pos.size(), f);
            std::fwrite(m.nrm.data(), 1, m.nrm.size(), f);
            std::fwrite(m.verts.data(), sizeof(Vertex), m.verts.size(), f);
            std::fwrite(m.tris.data(), 4, m.tris.size(), f);
        }
        std::fclose(f);
    }

    void endFrame()
    {
        const int frame = g_vifLogFrame;
        static uint64_t frames = 0;
        if (frame >= g_f0 && frame <= g_f1 && !g_items.empty())
        {
            writeMeshes();
            char name[64];
            std::snprintf(name, sizeof(name), "/frame_%06d.edf", frame);
            if (FILE *f = std::fopen((g_dir + name).c_str(), "wb"))
            {
                const uint32_t hdr[4] = {0x31464445u, static_cast<uint32_t>(frame), static_cast<uint32_t>(g_items.size()),
                                         static_cast<uint32_t>(sizeof(Item))};
                std::fwrite(hdr, sizeof(hdr), 1, f);
                std::fwrite(g_items.data(), sizeof(Item), g_items.size(), f);
                std::fclose(f);
            }
        }
        if ((++frames & 0xFFu) == 0u)
        {
            uint64_t tris = 0, skipped = 0;
            for (auto &kv : g_meshes) { tris += kv.second.tris.size() / 3u; skipped += kv.second.skipped; }
            std::fprintf(stderr, "[enginedraw] f=%d draws=%zu meshes=%zu built=%llu hits=%llu tris=%llu skipped=%llu\n",
                         frame, g_items.size(), g_meshes.size(), static_cast<unsigned long long>(g_built),
                         static_cast<unsigned long long>(g_hits), static_cast<unsigned long long>(tris),
                         static_cast<unsigned long long>(skipped));
        }
        if (frame >= g_f0 && frame <= g_f1 && !g_items.empty())
        {
            std::string line;
            char buf[32];
            for (auto &kv : g_callers) { std::snprintf(buf, sizeof(buf), " %u@%x", kv.second, kv.first); line += buf; }
            std::fprintf(stderr, "[enginedraw] f=%d callers(count@ra):%s\n", frame, line.c_str());
            line.clear();
            for (auto &kv : g_skipMscal) { std::snprintf(buf, sizeof(buf), " %u@%x", kv.second, kv.first); line += buf; }
            std::fprintf(stderr, "[enginedraw] skipped batches(count@mscal):%s\n", line.c_str());
        }
        g_callers.clear();
        g_items.clear();
    }

    void addToListHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
    {
        g_ram = rdram;
        if (ctx->pc == kDrawAddToList)
        {
            ++g_callers[GPR_U32(ctx, 31)];
            if (GPR_U32(ctx, 31) == kRetWorldPolyset) recordWorld(rdram, ctx, 1);
            else if (GPR_U32(ctx, 31) == kRetWorldObject) recordWorld(rdram, ctx, 2);
        }
        g_addToList(rdram, ctx, rt);
    }

    void waitFinishedHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
    {
        g_ram = rdram;
        if (ctx->pc == kDrawWaitFinished) endFrame();
        g_waitFinished(rdram, ctx, rt);
    }
}

void install(PS2Runtime &runtime)
{
    const char *mode = std::getenv("HALOGEN_ENGINE_DRAW");
    if (!mode || std::strcmp(mode, "record") != 0) return;
    if (const char *d = std::getenv("HALOGEN_ENGINE_DRAW_DIR")) g_dir = d;
    if (const char *r = std::getenv("HALOGEN_ENGINE_DRAW_FRAMES")) std::sscanf(r, "%d-%d", &g_f0, &g_f1);
    g_list = std::getenv("HALOGEN_ENGINE_DRAW_LIST") != nullptr;
    ::mkdir(g_dir.c_str(), 0755);
    std::remove((g_dir + "/meshes.bin").c_str());
    g_addToList = runtime.lookupFunction(kDrawAddToList);
    g_waitFinished = runtime.lookupFunction(kDrawWaitFinished);
    runtime.registerFunction(kDrawAddToList, addToListHook);
    runtime.registerFunction(kDrawWaitFinished, waitFinishedHook);
    std::fprintf(stderr, "[enginedraw] record: dir=%s frames=%d-%d\n", g_dir.c_str(), g_f0, g_f1);
}
}
