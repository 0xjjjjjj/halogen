// Engine-level draw recording, observe-only: world polysets decoded once (docs/native-render.md).
#include "engine_draw.h"
#include "engine_2d.h"
#include "profile.h"
#include "gpu_frame_io.h"
#include "gpu_prof.h"
#include "frame_stats.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/ps2_vu1.h"
#include "runtime/ps2_vu1_thread.h"

#include <algorithm>
#include <cmath>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <filesystem>
#include <unordered_map>
#include <unordered_set>
#include <deque>
#include <thread>
#include <vector>

extern int g_vifLogFrame; // present-frame counter (main_headless_render.cpp)
static int presentNo() { return g_vifLogFrame - g_vifLogBias; }

namespace enginedraw
{
namespace
{
    constexpr uint32_t kRamMask = 0x1FFFFFFu;
    // drawAddToList(chain, list, _texture*, _drawRecord*, int) callers' return addresses (profile)
    uint32_t g_retWorldPolyset = 0; // drawWorldPolyset's call
    uint32_t g_retWorldObject = 0;  // drawWorldObject's call
    uint32_t g_retModelDraw = 0;    // modelDraw (characters)
    uint32_t g_retAttachment = 0;   // modelDrawAttachment (worn and held parts)
    constexpr uint32_t kMscal230 = 0x46u;            // MSCAL imm of VU1 program 0x230 (startPC = imm*8)

    PS2Runtime::RecompiledFunction g_addToList = nullptr, g_waitFinished = nullptr;
    uint32_t g_addToListAddr = 0, g_waitFinishedAddr = 0; // drawAddToList, drawWaitFinished (profile)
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
    struct InFlight // kicks of this mesh posted to the VU1 thread and not emitted yet (survives rebuilds)
    {
        std::atomic<int> n{0};
        InFlight() = default;
        InFlight(const InFlight &) {}
        InFlight &operator=(const InFlight &) { return *this; }
    };
    struct Mesh
    {
        mutable InFlight inFlight;
        uint32_t key = 0, qwc = 0, check = 0, offsetMode = 0, batches = 0, skipped = 0;
        uint32_t gen = 0;  // build number (GPU copy identity)
        uint32_t prog = 0; // 0x230 (world chunk) or 0x210 (model: bone-switch header per batch)
        std::vector<int16_t> pos;  // xyz per stored vertex, as unpacked (V3-16)
        std::vector<int8_t> nrm;   // xyz per stored vertex (V3-8)
        std::vector<Vertex> verts;
        std::vector<uint32_t> tris;
        bool written = false;
        std::vector<uint8_t> head, tail; // first and last 64 bytes, for the in-place change log
        struct Rec { int32_t pos; uint16_t u, v, w; }; // output record: position, UV, slot value (ADC bit 15)
        struct MBatch { uint8_t tag[32]; uint32_t rec0, nloop, pos0, npos, prog; std::vector<uint8_t> direct, hdr; };
        std::vector<Rec> recs;
        std::vector<MBatch> mb;
        std::vector<uint8_t> direct; // DIRECT data seen since the last batch, sent before the next
        uint64_t uvRect = 0; // texels its UVs cover (enginetex::drawState): the texture decode is cropped to it
    };

    // Cheap identity check of a cached packet: size plus head and tail bytes.
    uint32_t quickCheck(uint32_t addr, uint32_t qwc)
    {
        const uint8_t *p = g_ram + (addr & kRamMask);
        const uint32_t n = qwc * 16u, k = std::min(n, 64u);
        return fnv(p + n - k, k, fnv(p, k, qwc));
    }

    struct Batch { const VifOp *u[6]; const VifOp *hdr; uint32_t prog; }; // hdr: 0x210/0x220 bone switches
    bool g_env = true; // HALOGEN_ENGINE_DRAW_ENV=0 keeps packets with 0x220 batches on the exact path
    bool g_dec240 = false; // HALOGEN_GPU_DRAW: decode 0x240 batches (0x230 layout) for the GPU frame only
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
        std::vector<uint16_t> wr(nloop, 0x8000u);
        auto rec = [&](uint16_t raw) { return static_cast<uint32_t>(raw & 0x7FFFu) / nreg; };
        auto put = [&](uint16_t raw, int32_t v) {
            const uint32_t r = rec(raw);
            if (r < nloop) { slot[r] = v; adc[r] = (raw & 0x8000u) ? 1 : 0; wr[r] = raw; }
        };
        auto get = [&](uint16_t raw) { const uint32_t r = rec(raw); return r < nloop ? slot[r] : -1; };
        for (uint32_t k = 0; k < n + 2u; ++k) // pipelined loop: row k stores vertex k-2
        {
            uint16_t row[3];
            std::memcpy(row, p + idxU.data + k * 6u, 6);
            const int32_t copied = get(row[1]);
            const int32_t own = k >= 2u ? static_cast<int32_t>(base + k - 2u) : -1;
            if (b.prog == 0x210u) { put(row[2], copied); put(row[0], own); } // 0x210 stores the copy first
            else { put(row[0], own); put(row[2], copied); }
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
        Mesh::MBatch mbatch{};
        std::memcpy(mbatch.tag, p + gifU.data, gifU.bytes >= 32u ? 32u : 16u); // 0x220: pass-2 tag, pass-1 tag
        mbatch.prog = b.prog;
        mbatch.rec0 = static_cast<uint32_t>(m.recs.size());
        mbatch.nloop = nloop;
        mbatch.direct.swap(m.direct);
        mbatch.pos0 = base;
        mbatch.npos = n;
        if (b.hdr) mbatch.hdr.assign(p + b.hdr->data, p + b.hdr->data + b.hdr->bytes);
        m.mb.push_back(std::move(mbatch));
        for (uint32_t r = 0; r < nloop; ++r)
        {
            uint16_t uv[2];
            std::memcpy(uv, p + uvU.data + r * 4u, 4);
            m.recs.push_back({slot[r], uv[0], uv[1], wr[r]});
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

    // Batch shapes: 0x230 pos, nrm, idx, stitch, tag; 0x210 adds a V4-8 header; MSCAL, then uv.
    void decodeMesh(Mesh &m, uint32_t addr, uint32_t qwc)
    {
        const uint8_t *p = g_ram + (addr & kRamMask);
        std::vector<VifOp> ops;
        walkVif(p, qwc * 16u, ops);
        static int listed = 0;
        if (g_list && listed++ < 1) listOps("mesh", addr, p, ops);
        static int listed220 = 0;
        if (g_list && listed220 < 2)
            for (const VifOp &o : ops)
                if ((o.cmd == 0x14u || o.cmd == 0x17u) && (o.imm * 8u == 0x220u || o.imm * 8u == 0x240u))
                { // the ops around the first 0x220 / 0x240 batch
                    const size_t at = static_cast<size_t>(&o - ops.data()), from = at > 8u ? at - 8u : 0u;
                    std::vector<VifOp> near(ops.begin() + from, ops.begin() + std::min(ops.size(), at + 5u));
                    listOps(o.imm * 8u == 0x240u ? "mesh 0x240" : "mesh 0x220", addr, p, near);
                    ++listed220;
                    break;
                }
        static const uint8_t k230[5] = {0x69, 0x6A, 0x69, 0x6D, 0x6C}, k210[6] = {0x69, 0x6A, 0x69, 0x6E, 0x6D, 0x6C};
        std::vector<const VifOp *> pending;
        uint32_t called = 0; // program whose MSCAL followed matching unpacks
        for (const VifOp &o : ops)
        {
            if (o.cmd >= 0x60u)
            {
                if (!called) { pending.push_back(&o); continue; }
                if ((o.cmd & 0x6Fu) != 0x65u) ++m.skipped;
                else if (called == 0x230u || called == 0x240u)
                    addBatch(m, p, Batch{{pending[0], pending[1], pending[2], pending[3], pending[4], &o}, nullptr, called});
                else
                    addBatch(m, p, Batch{{pending[0], pending[1], pending[2], pending[4], pending[5], &o}, pending[3],
                                         called});
                pending.clear();
                called = 0;
                continue;
            }
            if (o.cmd == 0x05u && pending.empty()) m.offsetMode = o.imm & 3u;
            if (o.cmd == 0x50u) m.direct.insert(m.direct.end(), p + o.data, p + o.data + o.bytes);
            if (o.cmd != 0x14u && o.cmd != 0x15u && o.cmd != 0x17u) continue;
            const uint32_t pc = o.imm * 8u;
            const bool w230 = pc == 0x230u || (pc == 0x240u && g_dec240); // 0x240: 0x230 unpacks, UV stride 4
            const uint8_t *fmt = w230 ? k230 : (pc == 0x210u || pc == 0x220u) ? k210 : nullptr;
            const size_t want = w230 ? 5u : 6u;
            const uint32_t family = w230 ? 0x230u : 0x210u; // 0x220 batches mix with 0x210 ones
            bool ok = fmt && pending.size() == want && (!m.prog || m.prog == family);
            if (ok && pc == 0x220u) ok = pending[5]->num == 2u && g_env;
            for (size_t i = 0; ok && i < want; ++i) ok = (pending[i]->cmd & 0x6Fu) == fmt[i];
            if (ok) { called = pc; m.prog = family; }
            else { ++m.skipped; ++g_skipMscal[o.imm]; pending.clear(); }
        }
    }

    std::unordered_map<uint64_t, Mesh> g_meshes;
    uint64_t g_newKey = 0, g_changed = 0; // builds: first sight of (addr, qwc), or bytes changed
    uint64_t g_built = 0, g_hits = 0;

    Mesh &mesh(uint32_t addr, uint32_t qwc)
    {
        const uint32_t check = quickCheck(addr, qwc);
        const uint64_t key = (static_cast<uint64_t>(qwc) << 32) | addr; // one packet can be sent at several lengths
        auto it = g_meshes.find(key);
        if (it != g_meshes.end() && it->second.check == check) { ++g_hits; return it->second; }
        if (it != g_meshes.end() && it->second.inFlight.n.load(std::memory_order_relaxed) < 0)
            vu1thread::count(vu1thread::MeshRace); // the count lost track: the wait below would be skipped
        if (it != g_meshes.end() && it->second.inFlight.n.load(std::memory_order_acquire) > 0)
        { // slots not emitted yet: some may be queued on the VU1 thread (the rest read the rebuild, as inline)
            vu1thread::count(vu1thread::SyncMesh);
            for (int i = 0; i < 200000 && it->second.inFlight.n.load(std::memory_order_acquire) > 0 && !vu1thread::idle(); ++i)
                std::this_thread::yield();
            if (it->second.inFlight.n.load(std::memory_order_acquire) > 0) vu1thread::sync(vu1thread::SyncMesh);
        }
        ++(it == g_meshes.end() ? g_newKey : g_changed);
        const uint8_t *p = g_ram + (addr & kRamMask);
        const uint32_t n = qwc * 16u, k = std::min(n, 64u);
        static int logged = 0;
        if (it != g_meshes.end() && g_list && logged < 12)
        { // which bytes moved: offsets of the first differences in head and tail
            ++logged;
            std::string d;
            char buf[48];
            for (uint32_t i = 0; i < k && d.size() < 120; ++i)
                if (it->second.head[i] != p[i]) { std::snprintf(buf, sizeof(buf), " h%u:%02x>%02x", i, it->second.head[i], p[i]); d += buf; }
            for (uint32_t i = 0; i < k && d.size() < 240; ++i)
                if (it->second.tail[i] != p[n - k + i])
                { std::snprintf(buf, sizeof(buf), " t%u:%02x>%02x", n - k + i, it->second.tail[i], p[n - k + i]); d += buf; }
            std::fprintf(stderr, "[enginedraw] changed 0x%x qwc=%u:%s\n", addr, qwc, d.c_str());
        }
        Mesh &m = g_meshes[key];
        m = Mesh{};
        m.key = addr; m.qwc = qwc; m.check = check;
        m.head.assign(p, p + k);
        m.tail.assign(p + n - k, p + n);
        decodeMesh(m, addr, qwc);
        uint32_t u0 = ~0u, v0 = ~0u, u1 = 0, v1 = 0; // 10.4 texels; a UV of 128.0 is a 128-texel edge
        for (const Vertex &v : m.verts)
            u0 = std::min<uint32_t>(u0, v.u), v0 = std::min<uint32_t>(v0, v.v), u1 = std::max<uint32_t>(u1, v.u),
            v1 = std::max<uint32_t>(v1, v.v);
        if (!m.verts.empty())
        {
            u0 /= 16u, v0 /= 16u, u1 = std::max((u1 + 15u) / 16u, u0 + 1u), v1 = std::max((v1 + 15u) / 16u, v0 + 1u);
            m.uvRect = u0 | uint64_t(v0) << 16 | uint64_t(std::min(u1, 0xFFFFu)) << 32 |
                       uint64_t(std::min(v1, 0xFFFFu)) << 48;
        }
        m.gen = static_cast<uint32_t>(++g_built);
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
    std::vector<Item> g_itemsKicked; // the previous frame's: its list is what the VU1 ran this frame
    bool prevItems() // HALOGEN_GPU_DRAW_PREV=0: GPU world draws from this frame's items (kicks lag them)
    {
        static const bool on = [] { const char *v = std::getenv("HALOGEN_GPU_DRAW_PREV"); return !v || std::atoi(v) != 0; }();
        return on;
    }

    // Replace mode: the REF to a stored packet becomes CNT 0 + ITOP slot + MSCAL kNativePc.
    struct Slot { const Mesh *mesh; int32_t row[3]; uint32_t gen; };
    Slot g_slots[1024];
    std::atomic<uint32_t> g_slotTaken[1024]; // gen of the slot's last emit (VU1 thread)
    uint32_t g_nextSlot = 0;
    bool g_replace = false;
    uint64_t g_eframe = 0, g_replaced = 0, g_emitted = 0, g_lit = 0, g_culled = 0, g_replacedObj = 0, g_variant = 0;
    uint64_t g_refs[8][5]; // chains by REF count and kind
    uint64_t g_kindReplaced[5], g_kindRefs[5];
    uint32_t g_kinds = 15;  // HALOGEN_ENGINE_DRAW_KINDS bits: 1 polysets, 2 objects, 4 models, 8 attachments

    bool replaceable(const Mesh &m)
    {
        if (m.skipped || m.mb.empty()) return false;
        for (const Mesh::MBatch &b : m.mb)
        {
            if (b.prog == 0x240u) return false; // GPU frame only: emit has no 0x240 output
            if ((b.tag[7] >> 4) != (b.prog == 0x220u ? 4u : 3u)) return false; // UV, [env UV,] RGBAQ, XYZF2
        }
        return true;
    }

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
        static std::vector<uint8_t> setup; // EE thread only, not re-entered: reused, not reallocated
        setup.clear();
        uint32_t tagAt = GPR_U32(ctx, 4) & kRamMask;
        struct Ref { uint32_t at, addr, qwc; };
        static std::vector<Ref> refs;
        refs.clear();
        for (int guard = 0; guard < 64; ++guard) // models chain one REF per part: 16 tags cut long chains
        {
            const uint64_t tag = rd64(tagAt);
            const uint32_t qwc = tag & 0xFFFFu, id = (tag >> 28) & 7u, addr = (tag >> 32) & 0x7FFFFFFFu;
            const uint8_t *t = rdram + tagAt;
            if (!it.packet) setup.insert(setup.end(), t + 8, t + 16);
            if (id == 3u) // REF: a stored mesh packet
            {
                if (!it.packet) { it.packet = addr; it.qwc = qwc; }
                refs.push_back({tagAt, addr, qwc});
                tagAt += 16u;
                continue;
            }
            if (id != 1u && id != 7u) break; // only CNT and END in this chain
            const uint8_t *d = rdram + ((tagAt + 16u) & kRamMask);
            if (!it.packet) setup.insert(setup.end(), d, d + qwc * 16u);
            tagAt += 16u + qwc * 16u;
            if (id == 7u) break;
        }
        static std::vector<VifOp> ops;
        ops.clear();
        walkVif(setup.data(), static_cast<uint32_t>(setup.size()), ops);
        static int listed[5] = {};
        if (g_list && listed[kind]++ < 2)
        {
            listOps(kind == 1 ? "setup" : "object setup", GPR_U32(ctx, 4), setup.data(), ops);
            std::vector<VifOp> pops;
            if (kind >= 2 && it.packet) walkVif(rdram + (it.packet & kRamMask), it.qwc * 16u, pops);
            if (kind >= 2 && it.packet) listOps("model packet", it.packet, rdram + (it.packet & kRamMask), pops);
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
        g_refs[std::min<size_t>(refs.size(), 7u)][kind]++;
        for (const Ref &r : refs)
        {
            if (!r.qwc) continue;
            const Mesh &m = mesh(r.addr, r.qwc);
            ++g_kindRefs[kind];
            const bool want = g_kinds & (1u << (kind - 1u));
            if (!g_replace || !replaceable(m) || m.prog != (kind == 1 ? 0x230u : 0x210u) || !want) continue;
            ++g_kindReplaced[kind];
            const uint32_t id = g_nextSlot & 1023u;
            if (g_slots[id].mesh && g_slotTaken[id].load(std::memory_order_acquire) != g_slots[id].gen)
            {
                vu1thread::sync(vu1thread::SyncSlots); // its last kick may be queued on the VU1 thread
                if (vu1thread::enabled() && g_slotTaken[id].load(std::memory_order_acquire) != g_slots[id].gen)
                    g_slots[id].mesh->inFlight.n.fetch_sub(1, std::memory_order_relaxed); // never kicked
            }
            g_slots[id].gen = ++g_nextSlot;
            g_slots[id].mesh = &m;
            if (vu1thread::enabled()) m.inFlight.n.fetch_add(1, std::memory_order_relaxed);
            std::memcpy(g_slots[id].row, it.row, 12);
            const uint32_t tag[4] = {1u << 28, 0u, 0x04000000u | id, 0x14000000u | (kNativePc / 8u)};
            std::memcpy(rdram + r.at, tag, 16);
            ++(kind == 1 ? g_replaced : g_replacedObj);
        }
        g_items.push_back(it);
    }

    // HALOGEN_GPU_DRAW: the host asks (g_gpuWant), endFrame fills g_gpuOut, the host takes it.
    bool g_gpu = false;
    PS2Runtime *g_rt = nullptr;
    std::atomic<bool> g_gpuWant{false};
    std::mutex g_gpuMutex;
    std::deque<GpuFrame> g_gpuOut; // finished captures, oldest first (under g_gpuMutex)
    GpuFrame g_gpuSpare; // the frame the host last gave back (under g_gpuMutex): its buffers are reused
    GpuFrame g_gpuReturned; // the host's previous frame, stripped into g_gpuSpare by finishGpu
    void reuseBuffers(GpuFrame &f, GpuFrame &old) // f fresh: take old's cleared vectors (capacity)
    {
        auto take = [](auto &dst, auto &src) { src.clear(); dst.swap(src); };
        take(f.draws, old.draws); take(f.palette, old.palette); take(f.colors, old.colors);
        take(f.fx, old.fx); take(f.fxBatches, old.fxBatches); take(f.fxTex, old.fxTex);
        take(f.fxStrip, old.fxStrip); take(f.fxStripAdc, old.fxStripAdc);
        take(f.envDraws, old.envDraws); take(f.envUv, old.envUv);
        engine2d::Frame &h = f.hud, &oh = old.hud; // HUD lists: classify clears them, capacity stays
        take(h.prims, oh.prims); take(h.grabs, oh.grabs); take(h.distort, oh.distort);
        take(h.sprites3d, oh.sprites3d); take(h.scratch, oh.scratch); take(h.scratchPrims, oh.scratchPrims);
        take(h.scratchDraws, oh.scratchDraws); take(h.scratchOf, oh.scratchOf); take(h.under, oh.under);
        old = GpuFrame{};
    }
    std::unordered_map<uint64_t, uint32_t> g_gpuSent; // mesh key -> build number already handed over
    uint32_t g_gpuPending = 0; // captures the tap worker has not finished (under g_gpuMutex)
    // HALOGEN_GPU_PIPE=N captures in flight (1: the old one at a time): a busy tap adds latency, not holds
    uint32_t gpuPipe()
    {
        static const uint32_t n = [] { const char *e = std::getenv("HALOGEN_GPU_PIPE"); return e ? std::max(1, std::atoi(e)) : 4; }();
        return n;
    }
    std::vector<uint64_t> g_gpuForget; // evicted on the host (under g_gpuMutex), applied at capture
    std::vector<uint64_t> g_gpuForgetTex; // textures the host failed to create (under g_gpuMutex)
    std::atomic<uint64_t> g_memMeshes{0}, g_memMeshBytes{0}, g_memSent{0};
    std::string g_gpuDump;             // HALOGEN_GPU_DRAW_DUMP dir, present frames _DUMP_FRAMES=a-b
    int g_gd0 = 0, g_gd1 = -1;
    // _DUMP_AT=K: K engine frames into a run of >= 50 draws that began at present _DUMP_MIN or later,
    // dump _DUMP_N engine frames
    int g_gdAt = -1, g_gdN = 6, g_gdLevel = 0, g_gdDone = 0, g_gdMin = 0, g_gdEvery = 0;
    std::vector<int> g_gdList; // r6.39h: HALOGEN_GPU_DRAW_DUMP_LIST present stamps
    std::atomic<int> g_gdWindow{0};
    int g_gdTail = 0; // presents of scanout after the last dump (host side, gpuDumpWindow)

    // Skinned meshes (0x210 kicks in replace mode): the palette rows the VU had, per kick
    struct GpuKick { uint64_t key; uint32_t gen; int32_t lo; float scale; std::vector<float> rows;
                     enginetex::DrawState tex; std::vector<uint8_t> col;
                     enginetex::DrawState envTex; std::vector<float> env; // 0x220 env pass, texels
                     float light[9][4]; bool gpuLit; }; // gpuLit: the shader lights it from `light`
    // col: RGBA per stored vertex; m: the kick's clip rows vf1-vf4 (which draw of the key it was)
    struct PolyKick { enginetex::DrawState tex; std::vector<uint8_t> col; float m[4][4]; int32_t row[3]; bool used;
                      float light[12][4]; bool gpuLit; };
    // HALOGEN_GPU_LIGHT=0: the EE lights the GPU copy; HALOGEN_GPU_LIGHT_CHECK=1: both, for the host's check
    bool gpuLight()
    {
        static const bool on = [] { const char *v = std::getenv("HALOGEN_GPU_LIGHT"); return !v || std::atoi(v) != 0; }();
        return on;
    }
    bool gpuLightCheck()
    {
        static const bool on = [] { const char *v = std::getenv("HALOGEN_GPU_LIGHT_CHECK"); return v && std::atoi(v) != 0; }();
        return on;
    }
    // polyset key -> state and colours of each kick this frame (instances lit by different lights)
    struct PolyKicks // the first n are this frame's; the rest keep their col capacity for reuse
    {
        std::vector<PolyKick> k;
        size_t n = 0;
        PolyKick *begin() { return k.data(); }
        PolyKick *end() { return k.data() + n; }
    };
    std::unordered_map<uint64_t, PolyKicks> g_polyTex;
    std::mutex g_gpuKickMutex;
    std::vector<GpuKick> g_gpuKicks; // first g_gpuKickN: since the last frame end; the rest: spare slots
    size_t g_gpuKickN = 0;
    std::vector<enginetex::DrawState> g_kick240; // GS state at native 0x240 kicks (meshes not replaced)


    // Per stored vertex: 4 palette rows and weights from the headers (bones()' walk); w0 < 0: one bone
    void skinOf(const Mesh &m, std::vector<float> &rows, std::vector<float> &w)
    {
        const size_t npos = m.pos.size() / 3u;
        rows.assign(npos * 4u, 0.0f);
        w.assign(npos * 4u, 0.0f);
        for (const Mesh::MBatch &b : m.mb)
        {
            const size_t entries = b.hdr.size() / 4u;
            size_t e = 0;
            auto entry = [&](uint32_t lane) -> uint32_t { return e < entries ? b.hdr[e * 4u + lane] : 0u; };
            float r[4] = {}, k[4] = {-1.0f, 0, 0, 0};
            uint32_t next = 0;
            for (uint32_t j = 0; j < b.npos; ++j)
            {
                if (j == next)
                {
                    const uint32_t a0 = entry(0), a1 = entry(1), a2 = entry(2), a3 = entry(3);
                    ++e;
                    for (int c = 0; c < 4; ++c) { r[c] = float(a0); k[c] = 0.0f; }
                    if (a2 == 0xFFu) { k[0] = -1.0f; next = j + a3; }
                    else
                    {
                        r[1] = float(a2); k[0] = float(a1); k[1] = float(a3);
                        if (a1 + a3 != 255u)
                        {
                            const uint32_t c0 = entry(0), c1 = entry(1), c2 = entry(2), c3 = entry(3);
                            ++e;
                            r[2] = float(c0); k[2] = float(c1);
                            if (c2 != 0xFFu) { r[3] = float(c2); k[3] = float(c3); }
                        }
                        next = j + 1u;
                    }
                }
                const size_t i = b.pos0 + j;
                if (i >= npos) break;
                for (int c = 0; c < 4; ++c) { rows[i * 4 + c] = r[c]; w[i * 4 + c] = k[c]; }
            }
        }
    }

    bool envPass() // the 0x220 env-map pass (HALOGEN_GPU_DRAW_ENV=0: off)
    {
        static const bool on = [] { const char *v = std::getenv("HALOGEN_GPU_DRAW_ENV"); return !v || std::atoi(v) != 0; }();
        return on;
    }

    void gpuKick(const Mesh &m, const uint8_t *data, const enginetex::DrawState &tex, std::vector<uint8_t> &col,
                 const enginetex::DrawState &envTex, const std::vector<float> &env, const float (*light)[4])
    { // light: the shader's rows (GpuKick::light), else null and col/env carry the EE's results
        uint32_t lo = 1023u, hi = 0u;
        for (const Mesh::MBatch &b : m.mb)
            for (size_t e = 0; e + 4u <= b.hdr.size(); e += 4u)
            {
                for (uint32_t lane : {0u, 2u})
                    if (lane == 0u || b.hdr[e + 2] != 0xFFu)
                    {
                        lo = std::min<uint32_t>(lo, b.hdr[e + lane]);
                        hi = std::max<uint32_t>(hi, b.hdr[e + lane]);
                    }
            }
        if (lo > hi) return;
        std::lock_guard<std::mutex> lk(g_gpuKickMutex);
        if (g_gpuKickN == g_gpuKicks.size()) g_gpuKicks.emplace_back();
        GpuKick &k = g_gpuKicks[g_gpuKickN++]; // a reused slot: assign/resize keep the capacity
        k.key = (static_cast<uint64_t>(m.qwc) << 32) | m.key;
        k.gen = m.gen;
        k.lo = static_cast<int32_t>(lo);
        k.tex = tex;
        k.envTex = envTex;
        k.col.assign(col.begin(), col.end());
        k.gpuLit = light != nullptr;
        if (light) std::memcpy(k.light, light, sizeof(k.light));
        k.env.clear();
        if (envTex.texId && env.size() == m.pos.size() / 3u * 2u)
        { // per stored vertex: env UV in texels (the 524288.0 bias off)
            k.env.resize(env.size());
            for (size_t i = 0; i < env.size(); ++i) k.env[i] = env[i] - 524288.0f;
        }
        std::memcpy(&k.scale, data + 1023u * 16u + 4u, 4);
        const uint32_t n = std::min(hi + 4u, 1024u) - lo;
        k.rows.resize(n * 4u);
        std::memcpy(k.rows.data(), data + lo * 16u, n * 16u);
    }

    // The host asked and took the last frame: a frame not taken yet must never be replaced, since
    // its meshes and textures are marked as handed over (they would never reach the host)
    bool gpuWanted()
    {
        std::lock_guard<std::mutex> lk(g_gpuMutex);
        const uint32_t inFlight = g_gpuPending + uint32_t(g_gpuOut.size());
        if (!g_gpuWant || inFlight >= gpuPipe()) return false;
        if (inFlight + 1u >= gpuPipe()) g_gpuWant = false; // full: the host asks again when it takes
        return true;
    }

    // The texture half of a capture, after the tap worker ran the frame's draw states: on the worker
    // (HALOGEN_GPU_TEX_LATE, default on), so the EE never waits for a decode burst; else inline
    void finishGpu(uint64_t arg)
    {
        GpuFrame *pf = reinterpret_cast<GpuFrame *>(static_cast<uintptr_t>(arg));
        GpuFrame &f = *pf;
        std::vector<uint64_t> forgetTex;
        GpuFrame back;
        {
            std::lock_guard<std::mutex> lk(g_gpuMutex);
            forgetTex.swap(g_gpuForgetTex);
            std::swap(back, g_gpuReturned);
        }
        { // the host's previous frame: big vectors back for reuse, its textures and meshes freed here
            GpuFrame keep;
            reuseBuffers(keep, back);
            std::lock_guard<std::mutex> lk(g_gpuMutex);
            if (g_gpuSpare.draws.capacity() == 0) std::swap(g_gpuSpare, keep);
        }
        enginetex::forget(forgetTex);
        for (GpuFrame::Draw &d : f.draws) enginetex::resolve(d.tex);
        size_t ne = 0;
        for (GpuFrame::EnvDraw &e : f.envDraws)
        {
            enginetex::resolve(e.tex);
            if (e.tex.texId) f.envDraws[ne++] = e;
        }
        f.envDraws.resize(ne);
        for (GpuFrame::FxTex &x : f.fxTex) enginetex::resolveTex(x.texId, x.w, x.h);
        engine2d::take(f.hud);
        {
            thread_local std::vector<uint64_t> used; // finishGpu runs on the tap worker or the EE
            used.clear();
            used.reserve(f.fxTex.size() + f.envDraws.size() + f.draws.size() + f.hud.prims.size());
            for (const GpuFrame::FxTex &t : f.fxTex) used.push_back(t.texId);
            for (const GpuFrame::EnvDraw &e : f.envDraws) used.push_back(e.tex.texId);
            for (const GpuFrame::Draw &d : f.draws) used.push_back(d.tex.texId);
            for (const engine2d::Prim &p : f.hud.prims) used.push_back(p.texId);
            for (const engine2d::Prim &p : f.hud.sprites3d) used.push_back(p.texId);
            for (const engine2d::Prim &p : f.hud.under) used.push_back(p.texId);
            for (const engine2d::Prim &p : f.hud.scratchPrims) used.push_back(p.texId);
            enginetex::takeNew(used, f.textures);
            enginetex::takeDropped(f.texDropped);
        }
        gpuFxExpand(f); // strips into triangles off the EE and the host's render loop
        std::lock_guard<std::mutex> lk(g_gpuMutex);
        g_gpuOut.push_back(std::move(f));
        if (g_gpuPending) --g_gpuPending;
        delete pf;
    }

    void captureGpu(uint64_t frame, bool now = false)
    {
        gpuprof::Scope sc(gpuprof::Capture);
        struct FtScope
        {
            uint64_t t0 = ftstat::on() ? gpuprof::now() : 0;
            ~FtScope() { if (t0) ftstat::add(ftstat::CaptureNs, gpuprof::now() - t0); }
        } ftScope;
        static const bool late = [] { const char *e = std::getenv("HALOGEN_GPU_TEX_LATE"); return !e || std::atoi(e); }();
        if (!late || now) enginetex::sync(); // the tap worker has run this frame's uploads and draw states
        GpuFrame f;
        {
            std::lock_guard<std::mutex> lk(g_gpuMutex);
            for (uint64_t k : g_gpuForget) g_gpuSent.erase(k);
            g_gpuForget.clear();
            reuseBuffers(f, g_gpuSpare);
        }
        f.frame = frame;
        // Per draw one RGBA per mesh vertex: the kick's VU colours, else 0x80 (record mode, 0x240 meshes)
        auto colours = [&f](const Mesh &m, const std::vector<uint8_t> *col, GpuFrame::Draw &d) {
            const bool ok = col && col->size() == m.pos.size() / 3u * 4u;
            d.colBase = static_cast<uint32_t>(f.colors.size() / 4u);
            d.lit = ok ? 1u : 0u;
            const size_t at = f.colors.size();
            f.colors.resize(at + m.verts.size() * 4u, uint8_t(0x80));
            if (ok)
            {
                uint8_t *o = f.colors.data() + at;
                for (const Vertex &v : m.verts) std::memcpy(o, col->data() + v.pos * 4u, 4), o += 4;
            }
        };
        // A GPU-lit draw: its light rows into the palette; the check keeps the EE colours beside it
        auto lightRows = [&f, &colours](const Mesh &m, const float *rows, uint32_t n, const std::vector<uint8_t> &col,
                                        GpuFrame::Draw &d) {
            uint32_t cpu = ~0u;
            if (gpuLightCheck() && col.size() == m.pos.size() / 3u * 4u) colours(m, &col, d), cpu = d.colBase;
            if (gpuLightCheck()) f.cpuCol.resize(f.draws.size(), ~0u), f.cpuCol.push_back(cpu);
            d.lit = 2u;
            d.colBase = static_cast<uint32_t>(f.palette.size() / 4u);
            f.palette.insert(f.palette.end(), rows, rows + n * 4u);
        };
        if (g_rt)
        {
            const GSDebugSnapshot snap = g_rt->gs().getDebugSnapshot(); // a reference into a temporary dangled
            const GSContext &c = snap.ctx[0]; // world draws use context 1
            f.ofx = c.xyoffset.ofx / 16.0f;
            f.ofy = float(c.xyoffset.ofy >> 4); // drop the 60 fps mode's half-line field offset
            const uint16_t sc[4] = {c.scissor.x0, c.scissor.x1, c.scissor.y0, c.scissor.y1};
            std::memcpy(f.scissor, sc, sizeof(sc));
            f.fbp = c.frame.fbp;
            f.fbw = c.frame.fbw;
        }
        std::vector<enginetex::DrawState> k240; // GS state at each native 0x240 kick, in order
        {
            std::lock_guard<std::mutex> lk(g_gpuKickMutex);
            k240.swap(g_kick240);
        }
        const std::vector<Item> &items = prevItems() ? g_itemsKicked : g_items;
        size_t n240 = 0, at240 = 0; // kicks the frame's 0x240 polysets should have made
        for (const Item &it : items)
        {
            const auto mi = it.kind == 1u && it.nrows >= 4u && it.qwc
                                ? g_meshes.find((static_cast<uint64_t>(it.qwc) << 32) | it.packet) : g_meshes.end();
            if (mi == g_meshes.end() || mi->second.tris.empty()) continue;
            for (const Mesh::MBatch &b : mi->second.mb) n240 += b.prog == 0x240u;
        }
        static const bool skipLog = [] { const char *e = std::getenv("HALOGEN_FPLOG"); return e && std::strstr(e, "edskip"); }();
        static uint64_t sk[6], skFrames = 0; // items: polysets, few rows, no mesh, no tris, drawn; frames
        for (const Item &it : items)
        {
            if (it.kind == 1u) ++sk[0];
            if (it.kind != 1u || it.nrows < 4u || !it.qwc) { sk[1] += it.kind == 1u; continue; }
            const uint64_t key = (static_cast<uint64_t>(it.qwc) << 32) | it.packet;
            auto mi = g_meshes.find(key);
            if (mi == g_meshes.end() || mi->second.tris.empty())
            {
                ++sk[mi == g_meshes.end() ? 2 : 3];
                continue;
            }
            ++sk[4];
            const Mesh &m = mi->second;
            uint32_t &sent = g_gpuSent[key];
            if (sent != m.gen)
            {
                sent = m.gen;
                GpuFrame::MeshData md;
                md.key = key;
                md.gen = m.gen;
                for (const Vertex &v : m.verts)
                {
                    for (int c = 0; c < 3; ++c) md.vtx.push_back(static_cast<float>(m.pos[v.pos * 3u + c]));
                    for (int c = 0; c < 3; ++c) md.vtx.push_back(static_cast<float>(m.nrm[v.pos * 3u + c]));
                    md.vtx.push_back(v.u / 16.0f);
                    md.vtx.push_back(v.v / 16.0f);
                }
                md.idx = m.tris;
                f.meshes.push_back(std::move(md));
            }
            GpuFrame::Draw d{};
            std::memcpy(d.m, it.m, sizeof(d.m));
            for (int c = 0; c < 3; ++c) d.row[c] = m.offsetMode == 1u ? static_cast<float>(it.row[c]) : 0.0f;
            d.mesh = key;
            d.gen = m.gen;
            d.flags = it.flags;
            auto ti = g_polyTex.find(key);
            const PolyKick *pk = nullptr;
            if (ti != g_polyTex.end() && ti->second.n)
            { // same STROW, nearest clip rows: exact when the items are the list the kicks ran
                PolyKick *best = nullptr;
                float bestErr = 3.4e38f;
                for (PolyKick &k : ti->second)
                {
                    if (k.used || std::memcmp(k.row, it.row, 12) != 0) continue;
                    float err = 0.0f;
                    for (int r = 0; r < 4 && err < bestErr; ++r)
                    {
                        float d = 0.0f, mag = 1e-30f;
                        for (int c = 0; c < 4; ++c)
                        {
                            d = std::max(d, std::fabs(k.m[r][c] - it.m[r][c]));
                            mag = std::max(mag, std::max(std::fabs(k.m[r][c]), std::fabs(it.m[r][c])));
                        }
                        err = std::max(err, d / mag);
                    }
                    if (err < bestErr) bestErr = err, best = &k;
                    if (err == 0.0f) break;
                }
                if (best) best->used = true, pk = best;
                if (!pk) pk = &ti->second.k[ti->second.n - 1u];
            }
            if (pk) d.tex = pk->tex;
            else if (n240 && n240 == k240.size())
            { // 0x240 mesh (VU1 runs it): its first kick's state, kicks in list order (setup TEX0 is 0)
                size_t n = 0;
                for (const Mesh::MBatch &b : m.mb) n += b.prog == 0x240u;
                if (n && at240 + n <= k240.size()) d.tex = k240[at240];
                at240 += n;
            }
            if (pk && pk->gpuLit) lightRows(m, pk->light[0], 12u, pk->col, d);
            else colours(m, pk ? &pk->col : nullptr, d);
            f.draws.push_back(d);
        }
        std::vector<GpuKick> kicks;
        size_t nKicks = 0;
        {
            std::lock_guard<std::mutex> lk(g_gpuKickMutex);
            kicks.swap(g_gpuKicks);
            nKicks = g_gpuKickN;
            g_gpuKickN = 0;
        }
        struct KicksBack // the slots go back for reuse when this scope ends
        {
            std::vector<GpuKick> &v;
            ~KicksBack() { std::lock_guard<std::mutex> lk(g_gpuKickMutex); if (g_gpuKicks.empty()) g_gpuKicks.swap(v); }
        } kicksBack{kicks};
        gpuFxTake(&f);
        for (size_t ki = 0; ki < nKicks; ++ki)
        {
            const GpuKick &k = kicks[ki];
            auto mi = g_meshes.find(k.key);
            if (mi == g_meshes.end() || mi->second.gen != k.gen || mi->second.tris.empty()) continue;
            const Mesh &m = mi->second;
            uint32_t &sent = g_gpuSent[k.key];
            if (sent != m.gen)
            {
                sent = m.gen;
                GpuFrame::MeshData md;
                md.key = k.key;
                md.gen = m.gen;
                md.stride = 16;
                std::vector<float> rows, w;
                skinOf(m, rows, w);
                for (const Vertex &v : m.verts)
                {
                    for (int c = 0; c < 3; ++c) md.vtx.push_back(static_cast<float>(m.pos[v.pos * 3u + c]));
                    for (int c = 0; c < 3; ++c) md.vtx.push_back(static_cast<float>(m.nrm[v.pos * 3u + c]));
                    md.vtx.push_back(v.u / 16.0f);
                    md.vtx.push_back(v.v / 16.0f);
                    for (int c = 0; c < 4; ++c) md.vtx.push_back(rows[v.pos * 4u + c]);
                    for (int c = 0; c < 4; ++c) md.vtx.push_back(w[v.pos * 4u + c]);
                }
                md.idx = m.tris;
                f.meshes.push_back(std::move(md));
            }
            GpuFrame::Draw d{};
            d.mesh = k.key;
            d.gen = m.gen;
            d.skinned = 1;
            d.palBase = static_cast<int32_t>(f.palette.size() / 4u) - k.lo;
            d.palScale = k.scale;
            d.tex = k.tex;
            f.palette.insert(f.palette.end(), k.rows.begin(), k.rows.end());
            if (k.gpuLit) lightRows(m, k.light[0], 9u, k.col, d);
            else colours(m, &k.col, d);
            const bool cpuEnv = !k.env.empty() && k.env.size() == m.pos.size() / 3u * 2u;
            if (k.envTex.texId && (cpuEnv || k.gpuLit))
            { // 0x220 env pass: the context-2 state and one env UV per mesh vertex (~0u: the shader's)
                GpuFrame::EnvDraw e{};
                e.draw = static_cast<uint32_t>(f.draws.size());
                e.uvBase = cpuEnv ? static_cast<uint32_t>(f.envUv.size() / 2u) : ~0u;
                e.tex = k.envTex;
                if (cpuEnv)
                    for (const Vertex &v : m.verts)
                        f.envUv.insert(f.envUv.end(), k.env.begin() + v.pos * 2u, k.env.begin() + v.pos * 2u + 2u);
                f.envDraws.push_back(e);
            }
            f.draws.push_back(d);
        }
        for (const GpuFrame::Draw &d : f.draws)
        { // GS Z = (clip.z / w + 2^65) mantissa >> 4 (XYZF2); clip.z = A * w + B, so Z = (A + B / w) / 2^46
            if (d.skinned || d.m[0][3] == 0.0f) continue;
            const float a = d.m[0][2] / d.m[0][3], k = std::ldexp(1.0f, -46);
            f.zA = a * k;
            f.zB = (d.m[3][2] - a * d.m[3][3]) * k;
            break;
        }
        if (skipLog && ++skFrames % 300u == 0u)
        {
            std::fprintf(stderr, "[enginedraw] edskip 300 captures: polysets=%llu fewrows=%llu nomesh=%llu notris=%llu"
                         " drawn=%llu | refs %llu replaced %llu, obj refs %llu replaced %llu\n",
                         (unsigned long long)sk[0], (unsigned long long)sk[1], (unsigned long long)sk[2],
                         (unsigned long long)sk[3], (unsigned long long)sk[4], (unsigned long long)g_kindRefs[1],
                         (unsigned long long)g_kindReplaced[1], (unsigned long long)g_kindRefs[2],
                         (unsigned long long)g_kindReplaced[2]);
            std::memset(sk, 0, sizeof(sk));
        }
        GpuFrame *pf = new GpuFrame(std::move(f));
        const uint64_t arg = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(pf));
        if (!late || now) { finishGpu(arg); return; }
        {
            std::lock_guard<std::mutex> lk(g_gpuMutex);
            ++g_gpuPending;
        }
        enginetex::post(finishGpu, arg); // after this frame's ops, before frameDone's reset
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

    // r6.39h: sparse GPF list capture (HALOGEN_GPU_DRAW_DUMP_LIST). Consumes each
    // stamp at the first observation where presentNo() has reached it. Called from
    // endFrame and from the render loop's per-present probe: presents advance 2-3
    // between engine-frame ends, so endFrame alone would skip half the stamps.
    bool gvhListCapture(int frame)
    {
        if (g_gdList.empty() || !g_gpu || g_gpuDump.empty())
            return false;
        const bool idle = [] { std::lock_guard<std::mutex> lk(g_gpuMutex); return g_gpuOut.empty() && !g_gpuPending; }();
        if (!idle)
            return false;
        static size_t gdIdx = 0;
        if (gdIdx >= g_gdList.size() || presentNo() < g_gdList[gdIdx])
            return false;
        // r6.39h: captures at the first frame end at or past the target. Presents run
        // 2-3 ahead between frame ends, so the stamp can overshoot; presents inside one
        // engine-frame image epoch show the same picture, so G and H still pair.
        const int target = g_gdList[gdIdx];
        ++gdIdx;
        const int present = presentNo();
        g_gpuSent.clear();
        captureGpu(static_cast<uint64_t>(frame), true);
        GpuFrame out;
        {
            std::lock_guard<std::mutex> lk(g_gpuMutex);
            out = std::move(g_gpuOut.back());
            g_gpuOut.clear();
        }
        gpuFxExpand(out);
        for (const GpuFrame::Draw &d : out.draws) // whole-frame dump: every texture its draws use
            if (d.tex.texId) enginetex::find(d.tex.texId, out.textures);
        for (const engine2d::Prim &p : out.hud.prims)
            if (p.texId) enginetex::find(p.texId, out.textures);
        for (const engine2d::Prim &p : out.hud.sprites3d)
            if (p.texId) enginetex::find(p.texId, out.textures);
        for (const engine2d::Prim &p : out.hud.under)
            if (p.texId) enginetex::find(p.texId, out.textures);
        for (const engine2d::Prim &p : out.hud.scratchPrims)
            if (p.texId) enginetex::find(p.texId, out.textures);
        for (const GpuFrame::FxTex &t : out.fxTex)
            if (t.texId) enginetex::find(t.texId, out.textures);
        for (const GpuFrame::EnvDraw &e : out.envDraws)
            if (e.tex.texId) enginetex::find(e.tex.texId, out.textures);
        char name[64];
        std::snprintf(name, sizeof(name), "/gpu_%06d.gpf", present);
        gpf::write((g_gpuDump + name).c_str(), out);
        // the host never sees this frame: hand its meshes and textures over again
        g_gpuSent.clear();
        std::vector<uint64_t> texIds;
        for (const enginetex::TexImage &t : out.textures) texIds.push_back(t.id);
        enginetex::forget(texIds);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now().time_since_epoch()).count();
        std::fprintf(stderr, "[gpudump] ef=%d present=%d target=%d ms=%llu draws=%zu hud=%zu -> %s\n",
                     frame, present, target, (unsigned long long)ms, out.draws.size(),
                     out.hud.prims.size(), name + 1);
        return true;
    }

    void endFrame()
    {
        const int frame = static_cast<int>(++g_eframe); // engine frames: drawWaitFinished calls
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
            uint64_t tris = 0, skipped = 0, bytes = 0;
            for (auto &kv : g_meshes)
            {
                const Mesh &m = kv.second;
                tris += m.tris.size() / 3u;
                skipped += m.skipped;
                bytes += sizeof(Mesh) + 64u + m.pos.capacity() * 2u + m.nrm.capacity() + m.tris.capacity() * 4u +
                         m.verts.capacity() * sizeof(Vertex) + m.recs.capacity() * sizeof(Mesh::Rec) +
                         m.head.capacity() + m.tail.capacity() + m.direct.capacity() +
                         m.mb.capacity() * sizeof(Mesh::MBatch);
                for (const Mesh::MBatch &b : m.mb) bytes += b.direct.capacity() + b.hdr.capacity();
            }
            g_memMeshes = g_meshes.size(), g_memMeshBytes = bytes, g_memSent = g_gpuSent.size();
            std::fprintf(stderr, "[enginedraw] ef=%d present=%d draws=%zu meshes=%zu built=%llu hits=%llu tris=%llu "
                         "skipped=%llu replaced=%llu obj=%llu emitted=%llu lit=%llu culled=%llu variant=%llu "
                         "newkey=%llu changed=%llu\n",
                         frame, presentNo(), g_items.size(), g_meshes.size(), static_cast<unsigned long long>(g_built),
                         static_cast<unsigned long long>(g_hits), static_cast<unsigned long long>(tris),
                         static_cast<unsigned long long>(skipped), static_cast<unsigned long long>(g_replaced),
                         static_cast<unsigned long long>(g_replacedObj),
                         static_cast<unsigned long long>(g_emitted), static_cast<unsigned long long>(g_lit),
                         static_cast<unsigned long long>(g_culled), static_cast<unsigned long long>(g_variant),
                         static_cast<unsigned long long>(g_newKey), static_cast<unsigned long long>(g_changed));
            std::fprintf(stderr, "[enginedraw] refs per chain (n:polyset/object/model/attach):");
            for (int k = 0; k < 8; ++k)
                if (g_refs[k][1] || g_refs[k][2] || g_refs[k][3] || g_refs[k][4])
                    std::fprintf(stderr, " %d:%llu/%llu/%llu/%llu", k, static_cast<unsigned long long>(g_refs[k][1]),
                                 static_cast<unsigned long long>(g_refs[k][2]), static_cast<unsigned long long>(g_refs[k][3]),
                                 static_cast<unsigned long long>(g_refs[k][4]));
            std::fprintf(stderr, " | replaced/refs by kind:");
            for (int k = 1; k < 5; ++k)
                std::fprintf(stderr, " %llu/%llu", static_cast<unsigned long long>(g_kindReplaced[k]),
                             static_cast<unsigned long long>(g_kindRefs[k]));
            std::fprintf(stderr, "\n");
        }
        if (frame >= g_f0 && frame <= g_f1 && !g_items.empty())
        {
            std::string line;
            char buf[32];
            for (auto &kv : g_callers) { std::snprintf(buf, sizeof(buf), " %u@%x", kv.second, kv.first); line += buf; }
            std::fprintf(stderr, "[enginedraw] f=%d present=%d callers(count@ra):%s\n", frame, presentNo(),
                         line.c_str());
            line.clear();
            for (auto &kv : g_skipMscal) { std::snprintf(buf, sizeof(buf), " %u@%x", kv.second, kv.first); line += buf; }
            std::fprintf(stderr, "[enginedraw] skipped batches(count@mscal):%s\n", line.c_str());
        }
        engine2d::frameEnd(static_cast<uint64_t>(frame), frame >= g_f0 && frame <= g_f1 ? g_dir : std::string());
        static int dumped = -1;
        bool atDump = false;
        if (g_gdAt >= 0 && g_gdWindow.load() < 2)
        { // auto window: the scanouts of these presents are written too (gpuDumpWindow)
            const bool level = g_items.size() >= 50u && (g_gdLevel || presentNo() >= g_gdMin);
            g_gdLevel = level ? g_gdLevel + 1 : 0; // a streak must start at present _DUMP_MIN or later
            if (g_gdLevel > g_gdAt && g_gdDone < g_gdN)
            {
                atDump = true;
                g_gdWindow = 1;
            }
        }
        const bool hostIdle = [] { std::lock_guard<std::mutex> lk(g_gpuMutex); return g_gpuOut.empty() && !g_gpuPending; }();
        static bool everyDue = false; // _DUMP_EVERY=N: every Nth engine frame, or the next one the host allows
        if (g_gdEvery > 0 && frame % g_gdEvery == 0) everyDue = true;
        if (everyDue && hostIdle) atDump = true, everyDue = false;
        gvhListCapture(frame); // r6.39h: sparse GPF list (see below)
        bool captured = false;
        if (g_gpu && !g_gpuDump.empty() && hostIdle && // a frame the host has not taken must not be replaced
            (atDump || (presentNo() >= g_gd0 && presentNo() <= g_gd1)) &&
            (atDump || presentNo() != dumped))
        { // HALOGEN_GPU_DRAW_DUMP: whole frames (every mesh) to DIR/gpu_PRESENT.gpf for ed_gpu
            dumped = presentNo();
            g_gpuSent.clear();
            captureGpu(static_cast<uint64_t>(frame), true);
            GpuFrame out;
            {
                std::lock_guard<std::mutex> lk(g_gpuMutex);
                out = std::move(g_gpuOut.back());
                g_gpuOut.clear();
            }
            gpuFxExpand(out);
            for (const GpuFrame::Draw &d : out.draws) // whole-frame dump: every texture its draws use
                if (d.tex.texId) enginetex::find(d.tex.texId, out.textures);
            for (const engine2d::Prim &p : out.hud.prims)
                if (p.texId) enginetex::find(p.texId, out.textures);
            for (const engine2d::Prim &p : out.hud.sprites3d)
                if (p.texId) enginetex::find(p.texId, out.textures);
            for (const engine2d::Prim &p : out.hud.under)
                if (p.texId) enginetex::find(p.texId, out.textures);
            for (const engine2d::Prim &p : out.hud.scratchPrims)
                if (p.texId) enginetex::find(p.texId, out.textures);
            for (const GpuFrame::FxTex &t : out.fxTex)
                if (t.texId) enginetex::find(t.texId, out.textures);
            for (const GpuFrame::EnvDraw &e : out.envDraws)
                if (e.tex.texId) enginetex::find(e.tex.texId, out.textures);
            char name[64];
            if (atDump) std::snprintf(name, sizeof(name), "/gpu_e%06d.gpf", frame);
            else std::snprintf(name, sizeof(name), "/gpu_%06d.gpf", presentNo());
            gpf::write((g_gpuDump + name).c_str(), out);
            // the host never sees this frame: hand its meshes and textures over again
            g_gpuSent.clear();
            std::vector<uint64_t> texIds;
            for (const enginetex::TexImage &t : out.textures) texIds.push_back(t.id);
            enginetex::forget(texIds);
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now().time_since_epoch())
                                .count();
            std::fprintf(stderr, "[gpudump] ef=%d present=%d ms=%llu draws=%zu hud=%zu -> %s\n", frame,
                         presentNo(), (unsigned long long)ms, out.draws.size(), out.hud.prims.size(), name + 1);
            if (atDump && ++g_gdDone >= g_gdN) g_gdTail = presentNo() + 12;
        }
        else if (g_gpu && fxLive() && (gpuWanted() || gpuprof::level() >= 2))
            captureGpu(static_cast<uint64_t>(frame)), captured = true;
        else if (g_gpu)
        {
            std::lock_guard<std::mutex> lk(g_gpuKickMutex);
            g_gpuKickN = 0;
            g_kick240.clear();
            gpuFxTake(nullptr);
        }
        if (g_gpu)
        { // the next frame records fx unless no host has asked for a frame in 30 (dumps: always)
            static uint32_t sinceWant = 0;
            const bool asked = captured || g_gpuWant.load() || !g_gpuDump.empty() || gpuprof::level() >= 2;
            sinceWant = asked ? 0u : sinceWant + 1u;
            setFxLive(sinceWant < 30u);
        }
        if (g_polyTex.size() > 8192u) g_polyTex.clear(); // keys of meshes long gone
        else for (auto &kv : g_polyTex) kv.second.n = 0;
        enginetex::frameDone();
        gpuprof::frameEnd();
        g_callers.clear();
        g_itemsKicked.swap(g_items);
        g_items.clear();
    }

    void addToListHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
    {
        g_ram = rdram;
        if (ctx->pc == g_addToListAddr)
        {
            ++g_callers[GPR_U32(ctx, 31)];
            if (GPR_U32(ctx, 31) == g_retWorldPolyset) recordWorld(rdram, ctx, 1);
            else if (GPR_U32(ctx, 31) == g_retWorldObject) recordWorld(rdram, ctx, 2);
            else if (GPR_U32(ctx, 31) == g_retModelDraw) recordWorld(rdram, ctx, 3);
            else if (GPR_U32(ctx, 31) == g_retAttachment) recordWorld(rdram, ctx, 4);
        }
        g_addToList(rdram, ctx, rt);
    }

    void waitFinishedHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
    {
        g_ram = rdram;
        if (ctx->pc == g_waitFinishedAddr)
        {
            vu1thread::sync(vu1thread::SyncFrameEnd); // the frame's kicks, as the PS2 waits for its DMA
            const uint64_t t0 = ftstat::on() ? gpuprof::now() : 0;
            endFrame();
            if (t0) ftstat::add(ftstat::FrameEndNs, gpuprof::now() - t0);
        }
        g_waitFinished(rdram, ctx, rt);
    }

    void syncWaitHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt)
    {
        if (ctx->pc == g_waitFinishedAddr) vu1thread::sync(vu1thread::SyncFrameEnd);
        g_waitFinished(rdram, ctx, rt);
    }
}

void install(PS2Runtime &runtime)
{
    const char *gpu = std::getenv("HALOGEN_GPU_DRAW");
    g_gpu = gpu && std::atoi(gpu) != 0;
    g_rt = &runtime;
    engine2d::install(runtime); // HUD capture, HALOGEN_GPU_DRAW only
    const char *mode = std::getenv("HALOGEN_ENGINE_DRAW");
    if (!mode && g_gpu) mode = "record"; // the GPU backend needs the draw list
    if (!mode || (std::strcmp(mode, "record") != 0 && std::strcmp(mode, "replace") != 0))
    { // no engine draw: still bound the VU1 thread to the frame
        const uint32_t waitAddr = vu1thread::enabled() ? profile::addr("drawWaitFinished") : 0u;
        if (vu1thread::enabled() && waitAddr && runtime.hasFunction(waitAddr))
        {
            g_waitFinishedAddr = waitAddr;
            g_waitFinished = runtime.lookupFunction(waitAddr);
            runtime.registerFunction(waitAddr, syncWaitHook);
        }
        return;
    }
    g_replace = std::strcmp(mode, "replace") == 0;
    if (const char *e = std::getenv("HALOGEN_ENGINE_DRAW_ENV")) g_env = std::atoi(e) != 0;
    g_dec240 = g_gpu && !(std::getenv("HALOGEN_GPU_DRAW_240") && std::atoi(std::getenv("HALOGEN_GPU_DRAW_240")) == 0);
    if (const char *k = std::getenv("HALOGEN_ENGINE_DRAW_KINDS")) g_kinds = static_cast<uint32_t>(std::atoi(k));
    if (const char *d = std::getenv("HALOGEN_ENGINE_DRAW_DIR")) g_dir = d;
    if (const char *r = std::getenv("HALOGEN_ENGINE_DRAW_FRAMES")) std::sscanf(r, "%d-%d", &g_f0, &g_f1);
    g_list = std::getenv("HALOGEN_ENGINE_DRAW_LIST") != nullptr;
    if (const char *d = std::getenv("HALOGEN_GPU_DRAW_DUMP")) g_gpuDump = d;
    if (const char *r = std::getenv("HALOGEN_GPU_DRAW_DUMP_FRAMES")) std::sscanf(r, "%d-%d", &g_gd0, &g_gd1);
    if (const char *r = std::getenv("HALOGEN_GPU_DRAW_DUMP_AT")) g_gdAt = std::atoi(r);
    if (const char *r = std::getenv("HALOGEN_GPU_DRAW_DUMP_N")) g_gdN = std::max(1, std::atoi(r));
    if (const char *r = std::getenv("HALOGEN_GPU_DRAW_DUMP_MIN")) g_gdMin = std::atoi(r);
    if (const char *r = std::getenv("HALOGEN_GPU_DRAW_DUMP_EVERY")) g_gdEvery = std::max(0, std::atoi(r));
    if (const char *r = std::getenv("HALOGEN_GPU_DRAW_DUMP_LIST"))
    { // r6.39h: dump the GpuFrame of exactly these present stamps (comma list), for the gvh stage
        const char *p = r;
        while (*p)
        {
            g_gdList.push_back(std::atoi(p));
            const char *c = std::strchr(p, ',');
            if (!c) break;
            p = c + 1;
        }
        std::sort(g_gdList.begin(), g_gdList.end());
    }
    std::error_code dec;
    if (!g_gpuDump.empty()) std::filesystem::create_directories(g_gpuDump, dec);
    std::error_code ec;
    std::filesystem::create_directories(g_dir, ec);
    std::remove((g_dir + "/meshes.bin").c_str());
    const uint32_t addAddr = profile::addr("drawAddToList");
    const uint32_t waitAddr = profile::addr("drawWaitFinished");
    g_retWorldPolyset = profile::addr("retWorldPolyset");
    g_retWorldObject = profile::addr("retWorldObject");
    g_retModelDraw = profile::addr("retModelDraw");
    g_retAttachment = profile::addr("retAttachment");
    if (!addAddr || !waitAddr)
        return; // profile entry missing: engine draw stays off (addr() logged it)
    if (!runtime.hasFunction(addAddr) || !runtime.hasFunction(waitAddr))
    {
        std::fprintf(stderr, "[enginedraw] 0x%x/0x%x not found in ELF; engine draw stays off\n", addAddr, waitAddr);
        return;
    }
    g_addToListAddr = addAddr;
    g_waitFinishedAddr = waitAddr;
    g_addToList = runtime.lookupFunction(addAddr);
    g_waitFinished = runtime.lookupFunction(waitAddr);
    runtime.registerFunction(addAddr, addToListHook);
    runtime.registerFunction(waitAddr, waitFinishedHook);
    std::fprintf(stderr, "[enginedraw] %s: dir=%s engine frames=%d-%d\n", mode, g_dir.c_str(), g_f0, g_f1);
}

namespace
{
    // 0x210 (run210 loop 0x1740): bone palette from the header, lights vf5-vf12, cap qword 1023.w
    void bones(const Mesh &m, const VU1State &st, const uint8_t *data, std::vector<float> &scr,
               std::vector<float> &rgba, std::vector<float> &env, const uint8_t *want, bool lightAll)
    { // want: per vertex, 0 = the GIF never reads it (trimmed); null: every vertex. lightAll: colours anyway
        auto row = [&](uint32_t a, float *v) { std::memcpy(v, data + (a & 0x3FFu) * 16u, 16); };
        float k1023[4], k1022[4];
        row(1023u, k1023);
        row(1022u, k1022);
        const float ex = k1022[0] * 64.0f, ey = k1022[1] * 64.0f; // 0x220 env UV scale
        const float scale = k1023[1], cap = k1023[3];
        const float bxy = 526336.0f, bz = std::ldexp(1.0f, 65);
        for (const Mesh::MBatch &b : m.mb)
        {
            const size_t entries = b.hdr.size() / 4u;
            size_t e = 0;
            auto entry = [&](uint32_t lane) -> uint32_t { return e < entries ? b.hdr[e * 4u + lane] : 0u; };
            float M[4][4] = {};
            uint32_t next = 0, a0 = 0, a1 = 0, a2 = 0, a3 = 0, c0 = 0, c1 = 0, c2 = 0, c3 = 0;
            bool more = false, dirty = false; // dirty: the header entry is read, its matrix not built yet
            for (uint32_t j = 0; j < b.npos; ++j)
            {
                if (j == next)
                {
                    a0 = entry(0), a1 = entry(1), a2 = entry(2), a3 = entry(3);
                    ++e;
                    more = a2 != 0xFFu && static_cast<float>(a3) + static_cast<float>(a1) != 255.0f;
                    if (more) c0 = entry(0), c1 = entry(1), c2 = entry(2), c3 = entry(3), ++e;
                    next = a2 == 0xFFu ? j + a3 : j + 1u;
                    dirty = true;
                }
                const size_t i = b.pos0 + j;
                const bool pos = !want || want[i];
                if (!pos && !lightAll) continue;
                if (dirty && a2 == 0xFFu)
                    for (int r = 0; r < 4; ++r) row(a0 + r, M[r]);
                else if (dirty)
                {
                    const float wy = static_cast<float>(a1) * scale, ww = static_cast<float>(a3) * scale;
                    for (int r = 0; r < 4; ++r)
                    {
                        float pa[4], pb[4];
                        row(a0 + r, pa);
                        row(a2 + r, pb);
                        for (int c = 0; c < 4; ++c) M[r][c] = pb[c] * ww + pa[c] * wy;
                    }
                    if (more)
                    { // third and fourth bones from the next header entry
                        const float wy2 = static_cast<float>(c1) * scale, ww2 = static_cast<float>(c3) * scale;
                        for (int r = 0; r < 4; ++r)
                        {
                            float pc[4], pd[4];
                            row(c0 + r, pc);
                            for (int c = 0; c < 4; ++c) M[r][c] = pc[c] * wy2 + M[r][c];
                            if (c2 == 0xFFu) continue;
                            row(c2 + r, pd);
                            for (int c = 0; c < 4; ++c) M[r][c] = pd[c] * ww2 + M[r][c];
                        }
                    }
                }
                dirty = false;
                float p[3], n[3];
                for (int c = 0; c < 3; ++c) p[c] = static_cast<float>(m.pos[i * 3 + c]) / 16.0f;
                for (int c = 0; c < 3; ++c) n[c] = static_cast<float>(m.nrm[i * 3 + c]) / 32768.0f;
                float clip[4], nr[3], d[4];
                for (int c = 0; c < 4 && pos; ++c)
                {
                    float acc = M[0][c] * p[0];
                    acc = acc + M[1][c] * p[1];
                    acc = acc + M[2][c] * p[2];
                    clip[c] = acc + M[3][c];
                }
                for (int c = 0; c < 3; ++c)
                {
                    float acc = M[0][c] * n[0];
                    acc = acc + M[1][c] * n[1];
                    nr[c] = acc + M[2][c] * n[2];
                }
                if (b.prog == 0x220u)
                { // env UV: rotated normal xy times the scale, 10.4 through the 524480.0 bias
                    env[i * 2] = nr[0] * ex + 524480.0f;
                    env[i * 2 + 1] = nr[1] * ey + 524480.0f;
                }
                for (int l = 0; l < 4; ++l)
                {
                    float acc = st.vf[6][l] * nr[0];
                    acc = acc + st.vf[7][l] * nr[1];
                    d[l] = std::max(acc + st.vf[8][l] * nr[2], 0.0f);
                }
                for (int c = 0; c < 4; ++c)
                {
                    float acc = st.vf[9][c] * d[0];
                    acc = acc + st.vf[10][c] * d[1];
                    acc = acc + st.vf[11][c] * d[2];
                    acc = acc + st.vf[12][c] * d[3];
                    rgba[i * 4 + c] = std::min(st.vf[5][c] + acc, cap);
                }
                if (!pos) continue;
                const float q = clip[3] != 0.0f ? 1.0f / clip[3] : 3.4e38f;
                scr[i * 3] = clip[0] * q + bxy;
                scr[i * 3 + 1] = clip[1] * q + bxy;
                scr[i * 3 + 2] = clip[2] * q + bz;
            }
        }
    }
}

// The 0x230 output for a cached mesh: UV, the setup's colour, XYZF2 from vf1-vf4 as the VU computes.
bool emit(VU1State &st, const uint8_t *data, std::vector<uint8_t> &gif)
{
    // A copy, and the slot marked taken only at the end: until then the EE may not reuse it
    const uint32_t slot = st.itop & 1023u;
    const Slot s = g_slots[slot];
    if (!s.mesh) return true;
    struct Done
    {
        const Mesh &m;
        uint32_t slot, gen, meshGen;
        bool first; // a chain kicked twice emits the slot twice: only the first ends its count
        ~Done()
        {
            if (m.gen != meshGen || g_slots[slot].gen != gen) vu1thread::count(vu1thread::MeshRace);
            if (!first) return;
            if (vu1thread::enabled()) m.inFlight.n.fetch_sub(1, std::memory_order_release);
            g_slotTaken[slot].store(gen, std::memory_order_release);
        }
    } done{*s.mesh, slot, s.gen, s.mesh->gen, g_slotTaken[slot].load(std::memory_order_acquire) != s.gen};
    const Mesh &m = *s.mesh;
    ++g_emitted;
    const uint32_t out = (st.top & 0x3FFu) == 0x27Bu ? 0x181u : 0x2FCu;
    uint8_t colour[16];
    std::memcpy(colour, data + 1020u * 16u, 16);
    const float *v5 = st.vf[5];
    const bool model = m.prog == 0x210u;
    auto iw = [&](uint32_t a, int lane) {
        uint32_t v;
        std::memcpy(&v, data + (a & 0x3FFu) * 16u + lane * 4, 4);
        return static_cast<int32_t>(static_cast<int16_t>(v & 0xFFFFu));
    };
    const bool lit = model || v5[0] != 0.0f || v5[1] != 0.0f || v5[2] != 0.0f || v5[3] != 0.0f;
    if (lit) ++g_lit;
    if (model && iw(1019u, 3) != 0) ++g_variant; // 0x210's other variant (0x21f0): drawn as the main one
    const bool cull = model ? iw(1022u, 3) != 0 : st.vi[11] != 0;
    if (cull) ++g_culled;
    const float *m1 = st.vf[1], *m2 = st.vf[2], *m3 = st.vf[3], *m4 = st.vf[4];
    const float bxy = 526336.0f, bz = std::ldexp(1.0f, 65);
    const size_t npos = m.pos.size() / 3u;
    static std::vector<float> scr, rgba, env; // EE thread only; mingw thread_local is emulated
    static std::vector<uint8_t> twoRecs; // a 0x220 batch's records, sent again after the state packet
    if (model) scr.assign(npos * 3u, 0.0f), rgba.assign(lit ? npos * 4u : 0u, 0.0f);
    else scr.resize(npos * 3u), rgba.resize(lit ? npos * 4u : 0u); // the loop below writes every entry
    float base[4];
    std::memcpy(base, colour, 16);
    env.assign(model ? npos * 2u : 0u, 524480.0f);
    // Host GS idle: only the last 4 records per kick reach the GIF
    const bool trim = g_gpu && enginetex::forwardIdle();
    static std::vector<uint8_t> want; // model + trim: the vertices those records read
    if (model && trim)
    {
        want.assign(npos, 0);
        for (const Mesh::MBatch &b : m.mb)
            for (uint32_t r = b.nloop > 4u ? b.nloop - 4u : 0u; r < b.nloop; ++r)
                if (const int32_t pi = m.recs[b.rec0 + r].pos; pi >= 0 && size_t(pi) < npos) want[size_t(pi)] = 1;
    }
    const bool gpuNow = g_gpu && fxLive(); // no capture this frame: no texture state, colours, palette
    const bool shade = gpuNow && gpuLight(), eeCol = !shade || gpuLightCheck(); // eeCol: EE colours too
    if (model) bones(m, st, data, scr, rgba, env, trim ? want.data() : nullptr, gpuNow && eeCol);
    enginetex::DrawState ts, envTs;
    if (gpuNow && enginetex::enabled() && !m.mb.empty())
    {
        const Mesh::MBatch &b0 = m.mb[0];
        // 0x220: the first kick (second tag, PRIM CTXT 2, env UV) is the env map; the GPU mesh carries the
        // base UV, so take the base pass's state (first tag, context 1)
        ts = enginetex::drawState(b0.direct.data(), b0.direct.size(), b0.tag, m.uvRect);
        if (model && b0.prog == 0x220u && envPass()) envTs = enginetex::drawState(nullptr, 0, b0.tag + 16);
    }
    auto project = [&](size_t i, const float *p) {
        float clip[4];
        for (int c = 0; c < 4; ++c)
        {
            float acc = m1[c] * p[0];
            acc = acc + m2[c] * p[1];
            acc = acc + m3[c] * p[2];
            clip[c] = acc + m4[c];
        }
        const float q = clip[3] != 0.0f ? 1.0f / clip[3] : 3.4e38f;
        scr[i * 3] = clip[0] * q + bxy;
        scr[i * 3 + 1] = clip[1] * q + bxy;
        scr[i * 3 + 2] = clip[2] * q + bz;
    };
    auto local = [&](size_t i, float *p) {
        for (int c = 0; c < 3; ++c)
            p[c] = static_cast<float>(static_cast<int32_t>(m.pos[i * 3 + c]) + (m.offsetMode == 1 ? s.row[c] : 0)) / 16.0f;
    };
    auto light = [&](size_t i, const float *p) {
        // 4 point lights (SoA vf6-8), colours vf9-12, falloff (d^2 - vf5) * vf15, N.L for vi13 lanes
        float att[4];
        const float n0 = m.nrm[i * 3] / 32768.0f, n1 = m.nrm[i * 3 + 1] / 32768.0f, n2 = m.nrm[i * 3 + 2] / 32768.0f;
        for (int l = 0; l < 4; ++l)
        {
            const float dx = st.vf[6][l] - p[0], dy = st.vf[7][l] - p[1], dz = st.vf[8][l] - p[2];
            const float d2 = dx * dx + dy * dy + dz * dz;
            float a = std::max((d2 - st.vf[5][l]) * st.vf[15][l], 0.0f);
            if ((st.vi[13] & (0x80 >> l)) && d2 > 0.0f)
            { // light vector scaled to 255 (RSQRT 255), dot with the s8/32768 normal, floor vf18
                const float k = 255.0f / std::sqrt(d2);
                const float dot = (dx * k) * n0 + (dy * k) * n1 + (dz * k) * n2;
                a *= std::min(std::max(dot, st.vf[18][l]), 1.0f);
            }
            att[l] = std::min(a, 1.0f);
        }
        for (int c = 0; c < 4; ++c)
        {
            float v = base[c];
            for (int l = 0; l < 4; ++l) v += st.vf[9 + l][c] * att[l];
            rgba[i * 4 + c] = std::min(std::max(v, 8388608.0f), 8388863.0f);
        }
    };
    // Every vertex when the GIF carries them all or the EE colours the GPU copy; else in the record loop
    const bool allLit = lit && (!trim || (gpuNow && eeCol));
    for (size_t i = 0; i < npos && !model && (allLit || !trim); ++i)
    {
        float p[3];
        local(i, p);
        if (allLit) light(i, p);
        if (!trim) project(i, p);
    }
    if (gpuNow)
    { // GPU copy: RGBAQ bytes per stored vertex as the GS reads them (low byte of each lane)
        gpuprof::Scope sc(gpuprof::EmitCol);
        PolyKick *pk = nullptr; // world polyset: a reused slot (its col keeps its capacity), <= 64 a frame
        if (!model)
        {
            PolyKicks &v = g_polyTex[(static_cast<uint64_t>(m.qwc) << 32) | m.key];
            if (v.n < 64u)
            {
                if (v.n == v.k.size()) v.k.emplace_back();
                pk = &v.k[v.n++];
            }
        }
        static std::vector<uint8_t> modelCol; // EE thread only, like scr/rgba above
        static const std::vector<float> noEnv;
        std::vector<uint8_t> &col = pk ? pk->col : modelCol;
        if (!eeCol) col.clear();
        float rows[12][4]; // the shader's light rows (GpuKick::light, PolyKick::light)
        if (shade && model)
        {
            float k1023[4], k1022[4];
            std::memcpy(k1023, data + 1023u * 16u, 16);
            std::memcpy(k1022, data + 1022u * 16u, 16);
            std::memcpy(rows[0], st.vf[5], 16);
            for (int r = 0; r < 3; ++r) std::memcpy(rows[1 + r], st.vf[6 + r], 16);
            for (int r = 0; r < 4; ++r) std::memcpy(rows[4 + r], st.vf[9 + r], 16);
            const float k[4] = {k1023[3], k1022[0] * 64.0f, k1022[1] * 64.0f, 0.0f};
            std::memcpy(rows[8], k, 16);
        }
        else if (shade)
        {
            std::memcpy(rows[0], colour, 16);
            for (int r = 0; r < 3; ++r) std::memcpy(rows[1 + r], st.vf[6 + r], 16);
            std::memcpy(rows[4], st.vf[5], 16);
            std::memcpy(rows[5], st.vf[15], 16);
            std::memcpy(rows[6], st.vf[18], 16);
            for (int r = 0; r < 4; ++r) std::memcpy(rows[7 + r], st.vf[9 + r], 16);
            const int32_t info[4] = {st.vi[13], lit ? 1 : 0, 0, 0};
            std::memcpy(rows[11], info, 16);
        }
        if ((model || pk) && eeCol)
        {
            col.resize(npos * 4u);
            for (size_t i = 0; i < npos; ++i)
                for (int c = 0; c < 4; ++c)
                {
                    uint32_t bits;
                    if (lit) std::memcpy(&bits, &rgba[i * 4u + c], 4);
                    else std::memcpy(&bits, colour + c * 4, 4);
                    col[i * 4u + c] = static_cast<uint8_t>(bits & 0xFFu);
                }
        }
        if (model) gpuKick(m, data, ts, col, envTs, eeCol ? env : noEnv, shade ? rows : nullptr); // palette
        else if (pk)
        {
            pk->tex = ts;
            pk->used = false;
            pk->gpuLit = shade;
            if (shade) std::memcpy(pk->light, rows, sizeof(pk->light));
            for (int r = 0; r < 4; ++r) std::memcpy(pk->m[r], st.vf[1 + r], 16);
            std::memcpy(pk->row, s.row, 12); // STROW: tiles share the clip rows
        }
    }
    for (const Mesh::MBatch &b : m.mb)
    {
        const bool two = b.prog == 0x220u; // records: UV, env UV, RGBAQ, XYZF2; kicked twice
        const uint32_t rq = two ? 4u : 3u;
        const uint32_t r0 = trim && b.nloop > 4u ? b.nloop - 4u : 0u;
        gif.insert(gif.end(), b.direct.begin(), b.direct.end());
        gif.insert(gif.end(), b.tag + (two ? 16 : 0), b.tag + (two ? 32 : 16));
        auto trimTag = [&]() { // NLOOP 4: the GS state and queue the whole tag would leave (idleLoops)
            if (!r0) return;
            uint8_t *t = gif.data() + gif.size() - 16u;
            const uint16_t lo = static_cast<uint16_t>(((t[0] | t[1] << 8) & 0x8000u) | 4u);
            t[0] = static_cast<uint8_t>(lo);
            t[1] = static_cast<uint8_t>(lo >> 8);
        };
        trimTag();
        const size_t at = gif.size();
        gif.resize(at + (b.nloop - r0) * rq * 16u);
        uint8_t *o = gif.data() + at;
        uint32_t prevFlags = 0, prev2Flags = 0;
        const uint32_t cnt = b.nloop & 0x1FFu;
        for (uint32_t r = r0; r < b.nloop; ++r, o += rq * 16u)
        {
            const Mesh::Rec &rc = m.recs[b.rec0 + r];
            if (trim && !model && rc.pos >= 0)
            {
                float p[3];
                local(static_cast<size_t>(rc.pos), p);
                project(static_cast<size_t>(rc.pos), p);
                if (lit && !allLit) light(static_cast<size_t>(rc.pos), p);
            }
            const uint32_t uv[4] = {rc.u, rc.v, 0u, 0u};
            std::memcpy(o, uv, 16);
            uint8_t *c16 = o + (two ? 32 : 16), *x16 = o + (two ? 48 : 32);
            if (two)
            {
                float e[4] = {524480.0f, 524480.0f, 0.0f, 0.0f};
                if (rc.pos >= 0) std::memcpy(e, &env[static_cast<size_t>(rc.pos) * 2u], 8);
                std::memcpy(o + 16, e, 16);
            }
            if (lit && rc.pos >= 0) std::memcpy(c16, &rgba[static_cast<size_t>(rc.pos) * 4u], 16);
            else std::memcpy(c16, colour, 16);
            float xyz[3] = {bxy, bxy, bz};
            if (rc.pos >= 0) std::memcpy(xyz, &scr[static_cast<size_t>(rc.pos) * 3u], 12);
            std::memcpy(x16, xyz, 12);
            const uint16_t w16 = static_cast<uint16_t>((rc.w + out) & 0xFFFFu);
            int32_t lane3 = static_cast<int16_t>(w16);
            if (cull && r < cnt)
            { // guard band of the cull pass: ADC when this or the two prior records leave +-1000
                const float c[3] = {xyz[0] - bxy, xyz[1] - bxy, xyz[2] - bz};
                uint32_t f = 0;
                for (int k = 0; k < 3; ++k)
                {
                    if (c[k] > 1000.0f) f |= 1u << (2 * k);
                    if (-c[k] > 1000.0f) f |= 2u << (2 * k);
                }
                const bool hit = ((f | prevFlags | prev2Flags) & 0x2Fu) != 0u;
                prev2Flags = prevFlags;
                prevFlags = f;
                lane3 = static_cast<uint16_t>((hit ? 0x8000 : 0x7FFF) | static_cast<int16_t>(w16));
            }
            std::memcpy(x16 + 12, &lane3, 4);
        }
        if (!two) continue;
        twoRecs.assign(gif.begin() + static_cast<std::ptrdiff_t>(at), gif.end()); // no allocation per batch
        for (uint32_t a = 0x3F6u, guard = 0; a < 0x400u && guard < 8u; ++guard)
        { // the state packet the setup left at qword 0x3f6, as the program's middle XGKICK sends it
            uint64_t tag;
            std::memcpy(&tag, data + a * 16u, 8);
            const uint32_t nloop = tag & 0x7FFFu, flg = (tag >> 58) & 3u, nreg = (tag >> 60) ? (tag >> 60) : 16u;
            const uint32_t q = flg == 0u ? nloop * nreg : flg == 1u ? (nloop * nreg + 1u) / 2u : nloop;
            const uint32_t end = std::min<uint32_t>(a + 1u + q, 0x400u);
            gif.insert(gif.end(), data + a * 16u, data + end * 16u);
            a = end;
            if ((tag >> 15) & 1u) break;
        }
        gif.insert(gif.end(), b.tag, b.tag + 16);
        trimTag();
        gif.insert(gif.end(), twoRecs.begin(), twoRecs.end());
    }
    return true;
}
}

namespace enginedraw
{
bool gpuEnabled() { return g_gpu; }

void gpuKick240(const uint8_t *gif, size_t bytes)
{ // the base pass: the GIF tag with PRIM (PRE) in context 1; the DIRECT before MSCAL set its TEX0
    if (!enginetex::enabled()) return;
    for (size_t pos = 0; pos + 16u <= bytes;)
    {
        uint64_t lo;
        std::memcpy(&lo, gif + pos, 8);
        const uint32_t nloop = lo & 0x7FFFu, flg = (lo >> 58) & 3u;
        const uint32_t nreg = ((lo >> 60) & 0xFu) ? uint32_t((lo >> 60) & 0xFu) : 16u;
        const uint32_t prim = uint32_t((lo >> 47) & 0x7FFu);
        if (((lo >> 46) & 1u) && (prim & 0x10u) && !(prim & 0x200u))
        {
            const enginetex::DrawState st = enginetex::drawState(nullptr, 0, gif + pos);
            std::lock_guard<std::mutex> lk(g_gpuKickMutex);
            if (g_kick240.size() < 4096u) g_kick240.push_back(st);
            return;
        }
        pos += 16u + (flg == 0u ? size_t(nloop) * nreg : flg == 1u ? (size_t(nloop) * nreg + 1u) / 2u : nloop) * 16u;
    }
}
const PS2Runtime *gpuRuntime() { return g_rt; }

bool gpuTake(GpuFrame &out)
{
    if (!g_gpu) return false;
    GpuFrame next;
    std::deque<GpuFrame> older;
    {
        std::lock_guard<std::mutex> lk(g_gpuMutex);
        g_gpuWant = true; // under the lock: endFrame must not see want while the old frame is untaken
        if (g_gpuOut.empty()) return false;
        next = std::move(g_gpuOut.back());
        g_gpuOut.pop_back();
        older.swap(g_gpuOut);
    }
    if (!older.empty())
    { // the newest is drawn; the older ones' uploads and drops reach the host through it, in order
        std::unordered_set<uint64_t> dropLater(next.texDropped.begin(), next.texDropped.end());
        std::vector<enginetex::TexImage> tex;
        std::vector<GpuFrame::MeshData> meshes;
        std::vector<uint64_t> drops;
        for (size_t i = older.size(); i-- > 0;)
        { // newest first: a texture an older frame added and a later one dropped is left out
            GpuFrame &o = older[i];
            for (enginetex::TexImage &t : o.textures)
                if (!dropLater.count(t.id)) tex.push_back(std::move(t));
            dropLater.insert(o.texDropped.begin(), o.texDropped.end());
        }
        std::reverse(tex.begin(), tex.end());
        for (GpuFrame &o : older)
        {
            drops.insert(drops.end(), o.texDropped.begin(), o.texDropped.end());
            for (GpuFrame::MeshData &m : o.meshes) meshes.push_back(std::move(m));
        }
        for (enginetex::TexImage &t : next.textures) tex.push_back(std::move(t));
        for (GpuFrame::MeshData &m : next.meshes) meshes.push_back(std::move(m));
        drops.insert(drops.end(), next.texDropped.begin(), next.texDropped.end());
        next.textures.swap(tex);
        next.meshes.swap(meshes);
        next.texDropped.swap(drops);
    }
    {
        std::lock_guard<std::mutex> lk(g_gpuMutex);
        std::swap(g_gpuReturned, out); // finishGpu frees it on the tap worker (an unstripped one is freed here)
    }
    out = std::move(next);
    gpuFxExpand(out); // already done by finishGpu unless the capture finished inline
    return true;
}
}

namespace enginedraw
{
int gpuDumpWindow()
{
    const int w = g_gdWindow.load();
    if (w == 1 && g_gdDone >= g_gdN && g_gdTail && presentNo() > g_gdTail) g_gdWindow = 2;
    return g_gdWindow.load();
}


void gpuForgetTex(const std::vector<uint64_t> &ids)
{
    if (ids.empty()) return;
    std::lock_guard<std::mutex> lk(g_gpuMutex);
    g_gpuForgetTex.insert(g_gpuForgetTex.end(), ids.begin(), ids.end());
}

MemStats memStats() { return {g_memMeshes.load(), g_memMeshBytes.load(), g_memSent.load()}; }

void gpuForget(const std::vector<uint64_t> &keys)
{
    if (keys.empty()) return;
    std::lock_guard<std::mutex> lk(g_gpuMutex);
    g_gpuForget.insert(g_gpuForget.end(), keys.begin(), keys.end());
}
}
