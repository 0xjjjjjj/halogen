// GS tap and texture decode for HALOGEN_GPU_DRAW (docs/native-render.md section 5, textures).
#include "engine_tex.h"
#include "gpu_prof.h"
#include "frame_stats.h"

#include "runtime/gs/ps2_gs_psmct16.h"
#include "runtime/gs/ps2_gs_psmct32.h"
#include "runtime/gs/ps2_gs_psmt4.h"
#include "runtime/gs/ps2_gs_psmt8.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include "runtime/ps2_fpenv.h"
#include <chrono>

namespace enginetex
{
namespace
{
    constexpr uint32_t kVram = 4u << 20, kPage = 8192u, kPages = kVram / kPage;
    enum Psm : uint32_t { CT32 = 0, CT24 = 1, CT16 = 2, CT16S = 0xA, T8 = 0x13, T4 = 0x14, T8H = 0x1B,
                          T4HL = 0x24, T4HH = 0x2C };

    struct Ctx { uint64_t tex0 = 0, tex1 = 0, clamp = 0, alpha = 0, test = 0; bool zSeen = false, zmsk = false; };
    struct Tap
    {
        std::unique_ptr<uint8_t[]> vram{new uint8_t[kVram]()};
        std::unique_ptr<uint8_t[]> vramRef; // HALOGEN_GPU_TEX_VERIFY=N: per-pixel copy, check every Nth frame
        uint64_t verified = 0, badTex = 0, badVram = 0, vframe = 0, vevery = 1; // check 1 frame in vevery
        uint64_t pageGen[kPages] = {};
        uint8_t pageDirty[kPages] = {}; // written since pageHash was taken
        uint64_t pageHash[kPages] = {};
        uint64_t stamp = 1;
        Ctx ctx[2];
        uint64_t texa = 0, bitbltbuf = 0, trxpos = 0, trxreg = 0;
        // Host to local transfer in progress: pixel cursor
        bool xfer = false;
        uint32_t xx = 0, xy = 0, nib = 0;
        uint32_t clut[512] = {}; // CLUT buffer as RGBA (CSM1), CSA * 16 offset for 4-bit
        uint32_t cbp0 = ~0u, cbp1 = ~0u;
        uint64_t clutHash = 0;
        uint64_t pendingImage = 0; // IMAGE qwords still to come in the next transfer
        // A decoded image; used: tap frame of its last decode or hit (sweep drops the old ones)
        struct Live { std::shared_ptr<TexImage> img; uint64_t used = 0; uint32_t bytes = 0; };
        struct Entry { uint64_t id, stamp; std::vector<uint32_t> pages; Live *live = nullptr; uint64_t used = 0, made = 0; };
        struct Content { uint64_t id = 0, used = 0; };
        std::unordered_map<uint64_t, Entry> cache; // (tex0 bits, texa, clut) -> decoded id
        std::unordered_map<uint64_t, Content> byContent; // cache key + its pages' content -> id
        std::unordered_map<uint64_t, Content> bySrc;     // PSM, crop, CLUT/TEXA + its blocks' bytes -> id
        std::unordered_map<uint64_t, uint64_t> unionRect; // TEX0 (no TBP crop) -> merged crop x0,y0,x1,y1
        uint64_t srcHits = 0;
        std::unordered_map<uint64_t, Live> images;
        std::unordered_set<uint64_t> handed; // ids already in a host frame
        std::vector<uint64_t> dropped;       // handed ids the sweep removed: the host frees them
        uint64_t frame = 0;                  // frameDone count, on the tap's thread
        uint64_t decodes = 0, hits = 0, contentHits = 0, swept = 0, capped = 0, capAge = 0;
        uint64_t memoTex0 = 0, memoKey = 0, memoStamp = 0, memoId = 0; // last page-checked hit
        Live *memoLive = nullptr;
        uint64_t writes = 0;              // imageData calls: a CLUT load is a no-op when none came since
        uint64_t clutKey = ~0ull, clutWrites = ~0ull; // the last CLUT load (HALOGEN_GPU_TEX_CLUTMEMO=0: off)
        uint64_t st[13] = {}, src[4] = {}; // FPLOG tapstat: image bytes CT32/CT16/T8/T4/other, calls, clut loads/skips,
                              // decodes, hashed KB, draw states, frames, stale reuses
    };
    Tap *g_tap = nullptr;
    int g_on = -1;
    std::atomic<uint64_t> g_backlog{0}; // worker: GS bytes queued behind the batch it runs
    int g_decSrc = 3; // [tmp] tapstat: who asked for the decode (0 draw, 1 ticket, 2 2d here, 3 other)

    uint64_t bits(uint64_t v, int lo, int n) { return (v >> lo) & ((1ull << n) - 1ull); }
    uint64_t fnv64(const void *p, size_t n, uint64_t h = 1469598103934665603ull)
    {
        const uint8_t *b = static_cast<const uint8_t *>(p);
        for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull;
        return h;
    }

    // Byte address (nibble address for 4-bit) of a pixel; ok = false for an unknown PSM
    uint32_t addr(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
    {
        switch (psm)
        {
        case CT32: case CT24: case T8H: case T4HL: case T4HH: return GSPSMCT32::addrPSMCT32(bp, bw, x, y);
        case CT16: return GSPSMCT16::addrPSMCT16(bp, bw, x, y);
        case CT16S: return GSPSMCT16::addrPSMCT16S(bp, bw, x, y);
        case T8: return GSPSMT8::addrPSMT8(bp, bw, x, y);
        case T4: return GSPSMT4::addrPSMT4(bp, bw, x, y);
        default: return 0;
        }
    }
    bool known(uint32_t psm)
    {
        return psm == CT32 || psm == CT24 || psm == CT16 || psm == CT16S || psm == T8 || psm == T4 || psm == T8H ||
               psm == T4HL || psm == T4HH;
    }
    uint32_t byteAddr(uint32_t psm, uint32_t a) { return (psm == T4 ? a >> 1 : a) & (kVram - 1u); }

    uint32_t readAt(const uint8_t *v, uint32_t psm, uint32_t a)
    {
        switch (psm)
        {
        case CT32: { uint32_t w; std::memcpy(&w, v + (a & (kVram - 4u)), 4); return w; }
        case CT24: { uint32_t w; std::memcpy(&w, v + (a & (kVram - 4u)), 4); return w & 0xFFFFFFu; }
        case CT16: case CT16S: { uint16_t w; std::memcpy(&w, v + (a & (kVram - 2u)), 2); return w; }
        case T8: return v[a & (kVram - 1u)];
        case T4: return (v[(a >> 1) & (kVram - 1u)] >> ((a & 1u) * 4u)) & 0xFu;
        case T8H: return v[(a + 3u) & (kVram - 1u)];
        case T4HL: return v[(a + 3u) & (kVram - 1u)] & 0xFu;
        case T4HH: return v[(a + 3u) & (kVram - 1u)] >> 4;
        default: return 0;
        }
    }
    uint32_t read(const Tap &t, uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
    {
        return readAt(t.vram.get(), psm, addr(psm, bp, bw, x, y));
    }
    void write(Tap &t, uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t val)
    {
        const uint32_t a = addr(psm, bp, bw, x, y);
        uint8_t *v = t.vram.get();
        const uint32_t b = byteAddr(psm, a);
        const uint32_t pg = b / kPage;
        t.pageGen[pg] = t.stamp;
        t.pageDirty[pg] = 1;
        switch (psm)
        {
        case CT32: std::memcpy(v + (a & (kVram - 4u)), &val, 4); break;
        case CT24: std::memcpy(v + (a & (kVram - 4u)), &val, 3); break;
        case CT16: case CT16S: { const uint16_t w = uint16_t(val); std::memcpy(v + (a & (kVram - 2u)), &w, 2); break; }
        case T8: v[a & (kVram - 1u)] = uint8_t(val); break;
        case T4:
        {
            uint8_t &d = v[(a >> 1) & (kVram - 1u)];
            d = (a & 1u) ? uint8_t((d & 0x0Fu) | (val << 4)) : uint8_t((d & 0xF0u) | (val & 0xFu));
            break;
        }
        case T8H: v[(a + 3u) & (kVram - 1u)] = uint8_t(val); break;
        case T4HL: { uint8_t &d = v[(a + 3u) & (kVram - 1u)]; d = uint8_t((d & 0xF0u) | (val & 0xFu)); break; }
        case T4HH: { uint8_t &d = v[(a + 3u) & (kVram - 1u)]; d = uint8_t((d & 0x0Fu) | (val << 4)); break; }
        default: break;
        }
    }

    uint32_t ct16ToRgba(uint32_t c, uint64_t texa)
    {
        const uint32_t r = (c & 0x1Fu) << 3, g = ((c >> 5) & 0x1Fu) << 3, b = ((c >> 10) & 0x1Fu) << 3;
        const bool aem = bits(texa, 15, 1) != 0;
        uint32_t a = (c & 0x8000u) ? uint32_t(bits(texa, 32, 8)) : uint32_t(bits(texa, 0, 8));
        if (aem && !(c & 0x7FFFu)) a = 0;
        return r | g << 8 | b << 16 | a << 24;
    }

    // Swizzled addresses are block base + an offset that depends only on (x, y) inside the block
    struct BlockShape { uint32_t xs = 0, ys = 0; std::vector<uint32_t> off; bool ok = false, pairs = false; };
    void blockLog2(uint32_t psm, uint32_t &xs, uint32_t &ys)
    {
        switch (psm)
        {
        case CT16: case CT16S: xs = 4; ys = 3; break;
        case T8: xs = 4; ys = 4; break;
        case T4: xs = 5; ys = 4; break;
        default: xs = 3; ys = 3; break;
        }
    }
    const BlockShape &shapeOf(uint32_t psm)
    {
        static BlockShape shapes[64];
        static bool built[64] = {};
        BlockShape &b = shapes[psm & 63u];
        if (built[psm & 63u]) return b;
        built[psm & 63u] = true;
        blockLog2(psm, b.xs, b.ys);
        const uint32_t bw = 1u << b.xs, bh = 1u << b.ys, o0 = addr(psm, 0, 1, 0, 0);
        b.off.resize(bw * bh);
        for (uint32_t y = 0; y < bh; ++y)
            for (uint32_t x = 0; x < bw; ++x) b.off[y * bw + x] = addr(psm, 0, 1, x, y) - o0;
        b.ok = true; // checked against the per-pixel address over a few buffers before use
        b.pairs = psm == CT32; // CT32 columns hold pixel pairs: x even and x + 1 are 4 bytes apart
        for (uint32_t i = 0; i + 1 < b.off.size() && b.pairs; i += 2) b.pairs = b.off[i + 1] == b.off[i] + 4u && !(b.off[i] & 7u);
        const uint32_t tests[][2] = {{0, 1}, {0, 2}, {0x1234, 4}, {0x2a0, 10}, {0x3fe0, 16}};
        for (const auto &bpw : tests)
            for (uint32_t y = 0; y < 256 && b.ok; ++y)
                for (uint32_t x = 0; x < 256; ++x)
                {
                    const uint32_t base = addr(psm, bpw[0], bpw[1], x & ~(bw - 1u), y & ~(bh - 1u)) - o0;
                    if (addr(psm, bpw[0], bpw[1], x, y) != base + b.off[(y & (bh - 1u)) * bw + (x & (bw - 1u))])
                    {
                        b.ok = false;
                        std::fprintf(stderr, "[enginetex] psm 0x%x: block offsets do not match, per-pixel upload\n",
                                     psm);
                        break;
                    }
                }
        return b;
    }

    template <uint32_t P> void store(uint8_t *v, uint32_t a, uint32_t val)
    { // the same stores as write()
        switch (P)
        {
        case CT32: std::memcpy(v + (a & (kVram - 4u)), &val, 4); break;
        case CT16: case CT16S: { const uint16_t w = uint16_t(val); std::memcpy(v + (a & (kVram - 2u)), &w, 2); break; }
        case T8: v[a & (kVram - 1u)] = uint8_t(val); break;
        case T4:
        {
            uint8_t &d = v[(a >> 1) & (kVram - 1u)];
            d = (a & 1u) ? uint8_t((d & 0x0Fu) | (val << 4)) : uint8_t((d & 0xF0u) | (val & 0xFu));
            break;
        }
        default: break;
        }
    }

    template <uint32_t P> uint32_t pixelAt(const uint8_t *p, size_t k)
    { // k-th pixel of the upload data
        switch (P)
        {
        case CT32: { uint32_t w; std::memcpy(&w, p + k * 4u, 4); return w; }
        case CT16: case CT16S: return uint32_t(p[k * 2u]) | uint32_t(p[k * 2u + 1u]) << 8;
        case T8: return p[k];
        default: return (p[k >> 1] >> ((k & 1u) * 4u)) & 0xFu; // 4-bit, low nibble first
        }
    }

    // Fast path of imageData for CT32/CT16/CT16S/T8/T4: row runs inside a block share one base address
    template <uint32_t P>
    void imageFast(Tap &t, const BlockShape &b, const uint8_t *p, size_t n, uint32_t bp, uint32_t bw, uint32_t sx,
                   uint32_t sy, uint32_t rw, uint32_t rh)
    {
        uint8_t *v = t.vram.get();
        const uint32_t xm = (1u << b.xs) - 1u, ym = (1u << b.ys) - 1u, o0 = addr(P, 0, 1, 0, 0);
        const size_t total = P == CT32 ? n / 4u : (P == T8 ? n : (P == T4 ? n * 2u : n / 2u));
        size_t k = 0;
        while (k < total && t.xy < rh)
        {
            const uint32_t x = sx + t.xx, y = sy + t.xy;
            const uint32_t run = std::min<uint32_t>({xm + 1u - (x & xm), rw - t.xx, uint32_t(std::min<size_t>(total - k, 1u << 30))});
            const uint32_t base = addr(P, bp, bw, x & ~xm, y & ~ym) - o0;
            const uint32_t pg = byteAddr(P, base) / kPage;
            t.pageGen[pg] = t.stamp;
            t.pageDirty[pg] = 1;
            const uint32_t *off = b.off.data() + ((y & ym) << b.xs);
            if (P == CT32 && b.pairs && run == xm + 1u)
                for (uint32_t r = 0; r < run; r += 2) // whole block row: 8-byte pair stores
                    std::memcpy(v + ((base + off[r]) & (kVram - 8u)), p + (k + r) * 4u, 8);
            else
                for (uint32_t r = 0; r < run; ++r) store<P>(v, base + off[(x + r) & xm], pixelAt<P>(p, k + r));
            k += run;
            t.xx += run;
            if (t.xx >= rw) { t.xx = 0; ++t.xy; }
        }
    }

    // Host to local IMAGE data: pixels in raster order inside TRXREG at TRXPOS
    void imageData(Tap &t, const uint8_t *p, size_t n)
    {
        if (!t.xfer) return;
        gpuprof::Scope sc(gpuprof::Image);
        const uint32_t psm = uint32_t(bits(t.bitbltbuf, 56, 6)), bp = uint32_t(bits(t.bitbltbuf, 32, 14));
        const uint32_t bw = uint32_t(bits(t.bitbltbuf, 48, 6));
        const uint32_t sx = uint32_t(bits(t.trxpos, 32, 11)), sy = uint32_t(bits(t.trxpos, 48, 11));
        const uint32_t rw = uint32_t(bits(t.trxreg, 0, 12)), rh = uint32_t(bits(t.trxreg, 32, 12));
        if (!known(psm) || !rw || !rh) { t.xfer = false; return; }
        ++t.writes;
        t.st[psm == CT32 ? 0 : psm == CT16 || psm == CT16S ? 1 : psm == T8 ? 2 : psm == T4 ? 3 : 4] += n;
        ++t.st[5];
        if (t.vramRef)
        { // verify mode: the per-pixel path into the reference copy, then the fast one as usual
            const uint32_t xx = t.xx, xy = t.xy;
            std::swap(t.vram, t.vramRef);
            auto slow = [&](uint32_t v) {
                if (t.xy >= rh) return;
                write(t, psm, bp, bw, sx + t.xx, sy + t.xy, v);
                if (++t.xx >= rw) { t.xx = 0; ++t.xy; }
            };
            size_t i = 0;
            switch (psm)
            {
            case CT32: for (; i + 4 <= n; i += 4) { uint32_t v; std::memcpy(&v, p + i, 4); slow(v); } break;
            case CT24: for (; i + 3 <= n; i += 3) slow(uint32_t(p[i]) | uint32_t(p[i + 1]) << 8 | uint32_t(p[i + 2]) << 16); break;
            case CT16: case CT16S: for (; i + 2 <= n; i += 2) slow(uint32_t(p[i]) | uint32_t(p[i + 1]) << 8); break;
            case T8: case T8H: for (; i < n; ++i) slow(p[i]); break;
            default: for (; i < n; ++i) { slow(p[i] & 0xFu); slow(p[i] >> 4); } break;
            }
            std::swap(t.vram, t.vramRef);
            t.xx = xx;
            t.xy = xy;
        }
        if (psm == CT32 || psm == CT16 || psm == CT16S || psm == T8 || psm == T4)
        {
            const BlockShape &b = shapeOf(psm);
            if (b.ok)
            {
                switch (psm)
                {
                case CT32: imageFast<CT32>(t, b, p, n, bp, bw, sx, sy, rw, rh); break;
                case CT16: imageFast<CT16>(t, b, p, n, bp, bw, sx, sy, rw, rh); break;
                case CT16S: imageFast<CT16S>(t, b, p, n, bp, bw, sx, sy, rw, rh); break;
                case T8: imageFast<T8>(t, b, p, n, bp, bw, sx, sy, rw, rh); break;
                default: imageFast<T4>(t, b, p, n, bp, bw, sx, sy, rw, rh); break;
                }
                if (t.xy >= rh) t.xfer = false;
                return;
            }
        }
        auto put = [&](uint32_t v) {
            if (t.xy >= rh) return;
            write(t, psm, bp, bw, sx + t.xx, sy + t.xy, v);
            if (++t.xx >= rw) { t.xx = 0; ++t.xy; }
        };
        size_t i = 0;
        switch (psm)
        {
        case CT32: for (; i + 4 <= n; i += 4) { uint32_t v; std::memcpy(&v, p + i, 4); put(v); } break;
        case CT24: for (; i + 3 <= n; i += 3) put(uint32_t(p[i]) | uint32_t(p[i + 1]) << 8 | uint32_t(p[i + 2]) << 16); break;
        case CT16: case CT16S: for (; i + 2 <= n; i += 2) put(uint32_t(p[i]) | uint32_t(p[i + 1]) << 8); break;
        case T8: case T8H: for (; i < n; ++i) put(p[i]); break;
        default: for (; i < n; ++i) { put(p[i] & 0xFu); put(p[i] >> 4); } break; // 4-bit, low nibble first
        }
        if (t.xy >= rh) t.xfer = false;
    }

    uint64_t hashBytes(const uint8_t *p, size_t n)
    { // 4 independent lanes: page hashes cover every page the game uploads to
        uint64_t h[4] = {0x243F6A8885A308D3ull, 0x13198A2E03707344ull, 0xA4093822299F31D0ull, 0x082EFA98EC4E6C89ull};
        size_t i = 0;
        for (; i + 32 <= n; i += 32)
            for (int l = 0; l < 4; ++l)
            {
                uint64_t w;
                std::memcpy(&w, p + i + l * 8, 8);
                h[l] = (h[l] ^ w) * 0x9E3779B97F4A7C15ull;
                h[l] ^= h[l] >> 31;
            }
        uint64_t r = n;
        for (; i < n; ++i) r = (r ^ p[i]) * 0x100000001B3ull;
        for (int l = 0; l < 4; ++l) r = (r ^ h[l]) * 0x9E3779B97F4A7C15ull;
        return r;
    }

    void loadClut(Tap &t, uint64_t tex0)
    {
        const uint32_t psm = uint32_t(bits(tex0, 20, 6)), cbp = uint32_t(bits(tex0, 37, 14));
        const uint32_t cpsm = uint32_t(bits(tex0, 51, 4)), csm = uint32_t(bits(tex0, 55, 1));
        const uint32_t csa = uint32_t(bits(tex0, 56, 5)), cld = uint32_t(bits(tex0, 61, 3));
        if (psm != T8 && psm != T4 && psm != T8H && psm != T4HL && psm != T4HH) return;
        bool load = false;
        switch (cld)
        {
        case 1: load = true; break;
        case 2: load = true; t.cbp0 = cbp; break;
        case 3: load = true; t.cbp1 = cbp; break;
        case 4: load = cbp != t.cbp0; t.cbp0 = cbp; break;
        case 5: load = cbp != t.cbp1; t.cbp1 = cbp; break;
        default: break;
        }
        if (!load || csm) return; // CSM2 not used by these draws
        const bool eight = psm == T8 || psm == T8H;
        const uint32_t n = eight ? 256u : 16u, at = eight ? 0u : (csa & 0x1Fu) * 16u;
        const uint32_t cps = cpsm == 0 ? CT32 : (cpsm == 0xA ? CT16S : CT16);
        static const bool memo = [] { const char *e = std::getenv("HALOGEN_GPU_TEX_CLUTMEMO"); return !e || std::atoi(e); }();
        const uint64_t key = (uint64_t(cbp) | uint64_t(cps) << 14 | uint64_t(at) << 20 | uint64_t(eight) << 30) ^
                             (cps == CT32 ? 0u : (t.texa * 0x9E3779B97F4A7C15ull) & ~0x7FFFFFFFull);
        ++t.st[6];
        if (memo && key == t.clutKey && t.writes == t.clutWrites) { ++t.st[7]; return; } // same VRAM, same CLUT
        t.clutKey = key, t.clutWrites = t.writes;
        for (uint32_t i = 0; i < n; ++i)
        {
            const uint32_t x = eight ? (i & 7u) | ((i & 0x10u) >> 1) : (i & 7u);
            const uint32_t y = eight ? ((i & 0xE0u) >> 4) | ((i & 8u) >> 3) : (i >> 3);
            const uint32_t c = read(t, cps, cbp, 1, x, y);
            t.clut[(at + i) & 511u] = cps == CT32 ? c : ct16ToRgba(c, t.texa);
        }
        t.clutHash = hashBytes(reinterpret_cast<const uint8_t *>(t.clut), sizeof(t.clut));
    }

    void reg(Tap &t, uint32_t r, uint64_t v)
    {
        switch (r)
        {
        case 0x06: case 0x07: t.ctx[r - 0x06].tex0 = v; loadClut(t, v); break;
        case 0x08: case 0x09: t.ctx[r - 0x08].clamp = v; break;
        case 0x14: case 0x15: t.ctx[r - 0x14].tex1 = v; break;
        case 0x16: case 0x17:
        { // TEX2: the CLUT fields of TEX0 only
            const uint64_t keep = bits(t.ctx[r - 0x16].tex0, 0, 20) | (bits(t.ctx[r - 0x16].tex0, 26, 11) << 26);
            const uint64_t mask = (0x3Full << 20) | (0x7FFFFFFull << 37);
            t.ctx[r - 0x16].tex0 = keep | (v & mask);
            loadClut(t, t.ctx[r - 0x16].tex0);
            break;
        }
        case 0x3B: t.texa = v; break;
        case 0x42: case 0x43: t.ctx[r - 0x42].alpha = v; break;
        case 0x47: case 0x48: t.ctx[r - 0x47].test = v; break;
        case 0x4E: case 0x4F: t.ctx[r - 0x4E].zSeen = true, t.ctx[r - 0x4E].zmsk = bits(v, 32, 1) != 0; break; // ZBUF
        case 0x50: t.bitbltbuf = v; break;
        case 0x51: t.trxpos = v; break;
        case 0x52: t.trxreg = v; break;
        case 0x53:
            t.xfer = bits(v, 0, 2) == 0;
            t.xx = t.xy = 0;
            ++t.stamp;
            break;
        default: break;
        }
    }

    // One GIF stream: PACKED A+D and state registers, REGLIST, IMAGE (continued across transfers)
    void parse(Tap &t, const uint8_t *d, size_t n)
    {
        size_t o = 0;
        if (t.pendingImage)
        {
            const size_t take = std::min<size_t>(t.pendingImage * 16u, n);
            imageData(t, d, take);
            t.pendingImage -= take / 16u;
            o = take;
        }
        while (o + 16 <= n)
        {
            uint64_t lo, hi;
            std::memcpy(&lo, d + o, 8);
            std::memcpy(&hi, d + o + 8, 8);
            o += 16;
            const uint32_t nloop = uint32_t(bits(lo, 0, 15)), flg = uint32_t(bits(lo, 58, 2));
            uint32_t nreg = uint32_t(bits(lo, 60, 4));
            if (!nreg) nreg = 16;
            bool state = false; // A+D or TEX0/CLAMP descriptors: geometry-only tags are skipped whole
            for (uint32_t k = 0; k < nreg; ++k)
            {
                const uint32_t desc = uint32_t(bits(hi, int(k * 4), 4));
                state |= (flg == 0 && desc == 0xE) || (desc >= 6 && desc <= 9);
            }
            if (flg < 2 && !state)
            {
                const size_t bytes = flg == 0 ? size_t(nloop) * nreg * 16u : (size_t(nloop) * nreg + 1u) / 2u * 16u;
                o += std::min(bytes, n - o);
                continue;
            }
            if (flg == 0)
            {
                for (uint32_t l = 0; l < nloop; ++l)
                    for (uint32_t k = 0; k < nreg && o + 16 <= n; ++k, o += 16)
                    {
                        const uint32_t desc = uint32_t(bits(hi, int(k * 4), 4));
                        uint64_t v;
                        std::memcpy(&v, d + o, 8);
                        if (desc == 0xE) reg(t, d[o + 8], v);
                        else if (desc >= 6 && desc <= 9) reg(t, desc, v);
                    }
            }
            else if (flg == 1)
            {
                const size_t words = size_t(nloop) * nreg;
                for (size_t k = 0; k < words && o + 8 <= n; ++k, o += 8)
                {
                    uint64_t v;
                    std::memcpy(&v, d + o, 8);
                    const uint32_t desc = uint32_t(bits(hi, int((k % nreg) * 4), 4));
                    if (desc >= 6 && desc <= 9) reg(t, desc, v);
                }
                if (words & 1u) o += 8;
            }
            else
            {
                const size_t want = size_t(nloop) * 16u, take = std::min(want, n - o);
                imageData(t, d + o, take);
                o += take;
                t.pendingImage = (want - take) / 16u;
            }
        }
    }

    uint64_t hashPage(Tap &t, uint32_t p)
    {
        if (t.pageDirty[p])
        {
            const uint8_t *v = t.vram.get() + size_t(p) * kPage;
            t.pageHash[p] = hashBytes(v, kPage) ^ p;
            t.st[9] += kPage / 1024u;
            t.pageDirty[p] = 0;
        }
        return t.pageHash[p];
    }

    std::vector<uint32_t> pagesOf(uint64_t tex0, uint32_t ox, uint32_t oy, uint32_t w, uint32_t h, const Tap &t)
    {
        const uint32_t psm = uint32_t(bits(tex0, 20, 6)), bp = uint32_t(bits(tex0, 0, 14));
        const uint32_t bw = uint32_t(bits(tex0, 14, 6));
        std::vector<uint32_t> pg;
        for (uint32_t y = 0; y < h; y += 16)
            for (uint32_t x = 0; x < w; x += 16)
                for (uint32_t c = 0; c < 2; ++c)
                {
                    const uint32_t px = std::min(x + c * 15u, w - 1), py = std::min(y + c * 15u, h - 1);
                    pg.push_back(byteAddr(psm, addr(psm, bp, bw, ox + px, oy + py)) / kPage);
                }
        std::sort(pg.begin(), pg.end());
        pg.erase(std::unique(pg.begin(), pg.end()), pg.end());
        (void)t;
        return pg;
    }

    // Only the texels a mesh's UVs reach: the game declares 1024x1024 for small cached textures
    void cropRect(uint64_t rect, uint32_t &ox, uint32_t &oy, uint32_t &w, uint32_t &h)
    {
        static const bool on = [] { const char *v = std::getenv("HALOGEN_GPU_TEX_CROP"); return !v || std::atoi(v); }();
        ox = oy = 0;
        if (!on) return; // HALOGEN_GPU_TEX_CROP=0: the whole declared size
        const uint32_t u0 = uint32_t(rect & 0xFFFFu), v0 = uint32_t(rect >> 16 & 0xFFFFu);
        const uint32_t u1 = uint32_t(rect >> 32 & 0xFFFFu), v1 = uint32_t(rect >> 48);
        if (u1 > u0 && u1 <= w) ox = u0, w = u1 - u0;
        if (v1 > v0 && v1 <= h) oy = v0, h = v1 - v0;
    }

    // Texel of a fixed PSM at address a (readAt without the switch) and its RGBA
    template <uint32_t P> uint32_t texelRgba(const uint8_t *v, uint32_t a, const uint32_t *clut, uint32_t csa,
                                             uint32_t ta0, uint32_t ta1, bool aem)
    {
        switch (P)
        {
        case CT32: { uint32_t w; std::memcpy(&w, v + (a & (kVram - 4u)), 4); return w; }
        case CT24:
        {
            uint32_t w;
            std::memcpy(&w, v + (a & (kVram - 4u)), 4);
            w &= 0xFFFFFFu;
            return w | (aem && !w ? 0u : ta0 << 24);
        }
        case CT16: case CT16S:
        {
            uint16_t c;
            std::memcpy(&c, v + (a & (kVram - 2u)), 2);
            const uint32_t r = (c & 0x1Fu) << 3, g = ((c >> 5) & 0x1Fu) << 3, b = ((c >> 10) & 0x1Fu) << 3;
            uint32_t al = (c & 0x8000u) ? ta1 : ta0;
            if (aem && !(c & 0x7FFFu)) al = 0;
            return r | g << 8 | b << 16 | al << 24;
        }
        case T8: return clut[v[a & (kVram - 1u)]];
        case T4: return clut[(csa + ((v[(a >> 1) & (kVram - 1u)] >> ((a & 1u) * 4u)) & 0xFu)) & 511u];
        case T8H: return clut[v[(a + 3u) & (kVram - 1u)]];
        case T4HL: return clut[(csa + (v[(a + 3u) & (kVram - 1u)] & 0xFu)) & 511u];
        case T4HH: return clut[(csa + (v[(a + 3u) & (kVram - 1u)] >> 4)) & 511u];
        default: return 0;
        }
    }

    struct DecodeJob
    {
        const uint8_t *vram;
        const BlockShape *b;
        uint32_t bp, bw, ox, oy, w, h, csa;
        const uint32_t *clut;
        uint64_t texa;
        uint32_t *out;
    };
    // Rows [y0, y1) of a decode: one block base per run of texels inside a block row (as decodeImpl's loop)
    template <uint32_t P> void decodeBand(const DecodeJob &j, uint32_t y0, uint32_t y1)
    {
        const BlockShape &b = *j.b;
        const uint32_t xm = (1u << b.xs) - 1u, ym = (1u << b.ys) - 1u, o0 = addr(P, 0, 1, 0, 0);
        const uint32_t ta0 = uint32_t(bits(j.texa, 0, 8)), ta1 = uint32_t(bits(j.texa, 32, 8));
        const bool aem = bits(j.texa, 15, 1) != 0;
        for (uint32_t y = y0; y < y1; ++y)
        {
            const uint32_t Y = j.oy + y;
            const uint32_t *off = b.off.data() + ((Y & ym) << b.xs);
            uint32_t *o = j.out + size_t(y) * j.w;
            for (uint32_t x = 0; x < j.w;)
            {
                const uint32_t X = j.ox + x, run = std::min(xm + 1u - (X & xm), j.w - x);
                const uint32_t base = addr(P, j.bp, j.bw, X & ~xm, Y & ~ym) - o0;
                for (uint32_t r = 0; r < run; ++r)
                    o[x + r] = texelRgba<P>(j.vram, base + off[(X + r) & xm], j.clut, j.csa, ta0, ta1, aem);
                x += run;
            }
        }
    }
    void decodeBandAny(const DecodeJob &j, uint32_t psm, uint32_t y0, uint32_t y1)
    {
        switch (psm)
        {
        case CT32: decodeBand<CT32>(j, y0, y1); break;
        case CT24: decodeBand<CT24>(j, y0, y1); break;
        case CT16: decodeBand<CT16>(j, y0, y1); break;
        case CT16S: decodeBand<CT16S>(j, y0, y1); break;
        case T8: decodeBand<T8>(j, y0, y1); break;
        case T4: decodeBand<T4>(j, y0, y1); break;
        case T8H: decodeBand<T8H>(j, y0, y1); break;
        case T4HL: decodeBand<T4HL>(j, y0, y1); break;
        case T4HH: decodeBand<T4HH>(j, y0, y1); break;
        default: break;
        }
    }

    // Helpers for big decodes (the tap's VRAM is only read meanwhile): HALOGEN_GPU_TEX_THREADS, default 3
    class DecodePool
    {
    public:
        explicit DecodePool(unsigned n)
        {
            for (unsigned i = 0; i < n; ++i) std::thread([this] { ps2fpenv::threadStart("texpool"); loop(); }).detach();
            helpers_ = n;
        }
        unsigned helpers() const { return helpers_; }
        void run(const DecodeJob &j, uint32_t psm, uint32_t parts)
        {
            {
                std::lock_guard<std::mutex> lk(mu_);
                job_ = j, psm_ = psm, parts_ = parts, next_ = 0, left_ = parts;
                ++gen_;
            }
            cv_.notify_all();
            work();
            std::unique_lock<std::mutex> lk(mu_);
            done_.wait(lk, [this] { return left_ == 0; });
        }

    private:
        void work()
        {
            for (;;)
            {
                uint32_t i, parts, psm;
                DecodeJob j;
                {
                    std::lock_guard<std::mutex> lk(mu_);
                    if (next_ >= parts_) return;
                    i = next_++, parts = parts_, psm = psm_, j = job_;
                }
                decodeBandAny(j, psm, j.h * i / parts, j.h * (i + 1u) / parts);
                std::lock_guard<std::mutex> lk(mu_);
                if (--left_ == 0) done_.notify_all();
            }
        }
        void loop()
        {
            uint64_t seen = 0;
            std::unique_lock<std::mutex> lk(mu_);
            for (;;)
            {
                cv_.wait(lk, [&] { return gen_ != seen; });
                seen = gen_;
                lk.unlock();
                work();
                lk.lock();
            }
        }
        std::mutex mu_;
        std::condition_variable cv_, done_;
        DecodeJob job_{};
        uint32_t psm_ = 0, parts_ = 0, next_ = 0, left_ = 0;
        uint64_t gen_ = 0;
        unsigned helpers_ = 0;
    };

    void decodeFast(const uint8_t *vram, uint32_t psm, const BlockShape &b, uint32_t bp, uint32_t bw, uint32_t ox,
                    uint32_t oy, uint32_t w, uint32_t h, const uint32_t *clut, uint32_t csa, uint64_t texa,
                    uint32_t *out)
    {
        static DecodePool *pool = []
        {
            const char *v = std::getenv("HALOGEN_GPU_TEX_THREADS");
            const int n = v ? std::atoi(v) : 3;
            return n > 0 ? new DecodePool(unsigned(n)) : nullptr;
        }();
        const DecodeJob j{vram, &b, bp, bw, ox, oy, w, h, csa, clut, texa, out};
        const uint32_t parts = pool && size_t(w) * h >= 16384u ? std::min(h / 8u, (pool->helpers() + 1u) * 2u) : 1u;
        if (parts > 1u) pool->run(j, psm, parts);
        else decodeBandAny(j, psm, 0, h);
    }

    // Big overlapping crops of one TEX0 (an atlas: ~20 per frame) share one image of their bounding box
    void mergeCrop(Tap &t, uint64_t k, uint32_t &ox, uint32_t &oy, uint32_t &w, uint32_t &h)
    {
        static const bool on = [] { const char *v = std::getenv("HALOGEN_GPU_TEX_MERGE"); return !v || std::atoi(v); }();
        if (!on || uint64_t(w) * h < 16384u) return;
        uint64_t &u = t.unionRect[k];
        const uint32_t x0 = uint32_t(u & 0xFFFFu), y0 = uint32_t(u >> 16 & 0xFFFFu);
        const uint32_t x1 = uint32_t(u >> 32 & 0xFFFFu), y1 = uint32_t(u >> 48);
        const uint64_t ua = uint64_t(x1 - x0) * (y1 - y0), ra = uint64_t(w) * h;
        const uint32_t bx0 = u ? std::min(x0, ox) : ox, by0 = u ? std::min(y0, oy) : oy;
        const uint32_t bx1 = u ? std::max(x1, ox + w) : ox + w, by1 = u ? std::max(y1, oy + h) : oy + h;
        const uint64_t ba = uint64_t(bx1 - bx0) * (by1 - by0);
        if (u && ba * 2u > std::max(ua, ra) * 3u) return; // little overlap: its own image
        u = bx0 | uint64_t(by0) << 16 | uint64_t(bx1) << 32 | uint64_t(by1) << 48;
        ox = bx0, oy = by0, w = bx1 - bx0, h = by1 - by0;
    }

    // Key of the bytes a decode reads: its 256-byte blocks in order, PSM/TBW/CSA, crop, CLUT and TEXA
    uint64_t srcKey(const Tap &t, uint64_t tex0, uint64_t keyBits, uint64_t key, uint32_t ox, uint32_t oy, uint32_t w,
                    uint32_t h)
    {
        const uint32_t psm = uint32_t(bits(tex0, 20, 6)), bp = uint32_t(bits(tex0, 0, 14));
        const uint32_t bw = uint32_t(bits(tex0, 14, 6));
        uint32_t xs, ys;
        blockLog2(psm, xs, ys);
        // TBP, CBP and TW/TH out: a texture streamed into another slot (its CLUT beside it) is the same image
        static const bool moved = [] { const char *e = std::getenv("HALOGEN_GPU_TEX_SRCKEY"); return !e || std::atoi(e); }();
        const uint64_t drop = moved ? 0x3FFFull | 0x3FFFull << 37 | 0xFFull << 26 : 0x3FFFull;
        uint64_t hsh = (key ^ keyBits * 0x9E3779B97F4A7C15ull) ^ (keyBits & ~drop) * 0xD6E8FEB86659FD93ull;
        const uint8_t *v = t.vram.get();
        for (uint32_t by = oy >> ys; by <= (oy + h - 1u) >> ys; ++by)
            for (uint32_t bx = ox >> xs; bx <= (ox + w - 1u) >> xs; ++bx)
            {
                const uint32_t b = byteAddr(psm, addr(psm, bp, bw, bx << xs, by << ys));
                if (b & 255u) return 0; // not a block start: no key
                hsh = (hsh ^ hashBytes(v + b, 256)) * 0x100000001B3ull;
            }
        return hsh | 1u;
    }

    uint64_t decodeImpl(Tap &t, uint64_t tex0, uint32_t &w, uint32_t &h, uint32_t &ox, uint32_t &oy,
                        uint64_t rect);
    // Verify mode: every texture a draw gets is decoded again per pixel from the reference VRAM
    uint64_t decode(Tap &t, uint64_t tex0, uint32_t &w, uint32_t &h, uint32_t &ox, uint32_t &oy, uint64_t rect)
    {
        const uint64_t id = decodeImpl(t, tex0, w, h, ox, oy, rect);
        if (!t.vramRef || !id || t.vframe % t.vevery) return id;
        const uint32_t psm = uint32_t(bits(tex0, 20, 6)), bp = uint32_t(bits(tex0, 0, 14));
        const uint32_t bw = uint32_t(bits(tex0, 14, 6)), csa = uint32_t(bits(tex0, 56, 5)) * 16u;
        std::swap(t.vram, t.vramRef);
        const TexImage &img = *t.images[id].img;
        bool same = img.w == w && img.h == h;
        for (uint32_t y = 0; y < h && same; ++y)
            for (uint32_t x = 0; x < w && same; ++x)
            {
                const uint32_t v = read(t, psm, bp, bw, ox + x, oy + y);
                uint32_t c;
                if (psm == CT32) c = v;
                else if (psm == CT24) c = v | (bits(t.texa, 15, 1) && !v ? 0u : uint32_t(bits(t.texa, 0, 8)) << 24);
                else if (psm == CT16 || psm == CT16S) c = ct16ToRgba(v, t.texa);
                else if (psm == T8 || psm == T8H) c = t.clut[v & 0xFFu];
                else c = t.clut[(csa + v) & 511u];
                same = img.rgba[size_t(y) * w + x] == c;
            }
        std::swap(t.vram, t.vramRef);
        ++t.verified;
        if (!same && ++t.badTex <= 20)
            std::fprintf(stderr, "[enginetex] verify: tex0 %016llx decodes differently\n", (unsigned long long)tex0);
        return id;
    }
    uint64_t decode(Tap &t, uint64_t tex0, uint32_t &w, uint32_t &h)
    {
        uint32_t ox, oy;
        return decode(t, tex0, w, h, ox, oy, 0);
    }

    uint64_t decodeImpl(Tap &t, uint64_t tex0, uint32_t &w, uint32_t &h, uint32_t &ox, uint32_t &oy,
                        uint64_t rect)
    {
        const uint32_t psm = uint32_t(bits(tex0, 20, 6));
        const uint32_t tw = uint32_t(bits(tex0, 26, 4)), th = uint32_t(bits(tex0, 30, 4));
        if (!known(psm) || tw > 10 || th > 10) return 0;
        w = 1u << tw;
        h = 1u << th;
        cropRect(rect, ox, oy, w, h);
        const bool pal = psm == T8 || psm == T4 || psm == T8H || psm == T4HL || psm == T4HH;
        mergeCrop(t, tex0 ^ (pal ? t.clutHash : 0) ^ (t.texa << 1), ox, oy, w, h);
        const uint64_t keyBits = tex0 & ((1ull << 61) - 1ull) & ~(1ull << 34) & ~(3ull << 35); // drop CLD/TCC/TFX
        uint64_t key = keyBits * 0x9E3779B97F4A7C15ull ^ (pal ? t.clutHash : 0) ^ (t.texa << 1) ^
                       ((uint64_t(ox) | uint64_t(oy) << 11 | uint64_t(w) << 22 | uint64_t(h) << 33) *
                        0xC2B2AE3D27D4EB4Full); // crops of one TEX0 are separate images
        if (tex0 == t.memoTex0 && key == t.memoKey && t.stamp == t.memoStamp)
        { // same TEX0, CLUT and TEXA as the last call and nothing uploaded or decoded since
            ++t.hits;
            if (t.memoLive) t.memoLive->used = t.frame;
            return t.memoId;
        }
        auto it = t.cache.find(key);
        if (it != t.cache.end())
        {
            bool ok = true;
            for (uint32_t p : it->second.pages) ok &= t.pageGen[p] < it->second.stamp;
            if (ok)
            {
                ++t.hits;
                it->second.used = t.frame;
                if (it->second.live) it->second.live->used = t.frame;
                t.memoTex0 = tex0, t.memoKey = key, t.memoStamp = t.stamp, t.memoId = it->second.id;
                t.memoLive = it->second.live;
                return it->second.id;
            }
        }
        static const uint64_t staleMax = [] { const char *e = std::getenv("HALOGEN_GPU_TEX_STALE"); return e ? uint64_t(std::atoll(e)) : 8u; }();
        if (it != t.cache.end() && staleMax && t.frame - it->second.made <= staleMax &&
            g_backlog.load(std::memory_order_relaxed) > (16u << 20))
        { // the tap is behind: this key's image from <= staleMax frames ago, not a re-decode (shed load)
            ++t.hits;
            ++t.st[12];
            it->second.used = t.frame;
            if (it->second.live) it->second.live->used = t.frame;
            return it->second.id;
        }
        // Re-uploaded with the same bytes (the game streams textures every frame): the content key hits
        std::vector<uint32_t> pages =
            it != t.cache.end() ? std::move(it->second.pages) : pagesOf(tex0, ox, oy, w, h, t);
        uint64_t ckey = key;
        for (uint32_t p : pages) ckey = (ckey ^ hashPage(t, p)) * 0x100000001B3ull + p;
        if (auto ci = t.byContent.find(ckey); ci != t.byContent.end())
        {
            ++t.contentHits;
            ++t.stamp;
            ci->second.used = t.frame;
            auto li = t.images.find(ci->second.id);
            Tap::Live *live = li != t.images.end() ? &li->second : nullptr;
            if (live) live->used = t.frame;
            t.cache[key] = Tap::Entry{ci->second.id, t.stamp, std::move(pages), live, t.frame, t.frame};
            return ci->second.id;
        }
        const uint32_t bp = uint32_t(bits(tex0, 0, 14)), bw = uint32_t(bits(tex0, 14, 6));
        const uint32_t csa = uint32_t(bits(tex0, 56, 5)) * 16u;
        // Same bytes in the blocks it reads (a neighbour in its page changed, or it moved): same image
        const uint64_t skey = srcKey(t, tex0, keyBits, key, ox, oy, w, h);
        if (auto si = skey ? t.bySrc.find(skey) : t.bySrc.end(); si != t.bySrc.end())
            if (auto li = t.images.find(si->second.id); li != t.images.end())
            {
                ++t.srcHits;
                ++t.stamp;
                si->second.used = t.frame;
                li->second.used = t.frame;
                t.byContent[ckey] = Tap::Content{si->second.id, t.frame};
                t.cache[key] = Tap::Entry{si->second.id, t.stamp, std::move(pages), &li->second, t.frame, t.frame};
                return si->second.id;
            }
        gpuprof::Scope sc(gpuprof::Decode);
        const auto dt0 = std::chrono::steady_clock::now();
        // Decoded into a kept buffer; a new image takes it, a repeat (same texels) leaves it for the next
        thread_local std::vector<uint32_t> texels;
        texels.assign(size_t(w) * h, 0u);
        const BlockShape &shape = shapeOf(psm);
        if (shape.ok) decodeFast(t.vram.get(), psm, shape, bp, bw, ox, oy, w, h, t.clut, csa, t.texa, texels.data());
        else // per-pixel addresses (shapeOf found no block split)
            for (uint32_t y = 0; y < h; ++y)
                for (uint32_t x = 0; x < w; ++x)
                {
                    const uint32_t v = read(t, psm, bp, bw, ox + x, oy + y);
                    uint32_t c;
                    if (psm == CT32) c = v;
                    else if (psm == CT24)
                    {
                        const bool aem = bits(t.texa, 15, 1) != 0;
                        c = v | (aem && !v ? 0u : uint32_t(bits(t.texa, 0, 8)) << 24);
                    }
                    else if (psm == CT16 || psm == CT16S) c = ct16ToRgba(v, t.texa);
                    else if (psm == T8 || psm == T8H) c = t.clut[v & 0xFFu];
                    else c = t.clut[(csa + v) & 511u];
                    texels[size_t(y) * w + x] = c;
                }
        // The source key (its blocks, crop, CLUT, TEXA) fixes the texels: a quarter of the bytes to hash for T8
        static const bool srcId = [] { const char *e = std::getenv("HALOGEN_GPU_TEX_SRCID"); return !e || std::atoi(e); }();
        const uint64_t id = srcId && skey ? ((skey ^ 0x5851F42D4C957F2Dull) * 0x9E3779B97F4A7C15ull) | 1u
                                          : (hashBytes(reinterpret_cast<const uint8_t *>(texels.data()), texels.size() * 4u) ^
                                             (w * 131u + h)) | 1u;
        static const bool trace = [] { const char *f = std::getenv("HALOGEN_FPLOG"); return f && std::strstr(f, "dectrace"); }();
        if (trace) // [tmp] item 40: what the decode bursts are
            std::fprintf(stderr, "[dectrace] f=%llu src=%d tex0=%016llx o=%u,%u wh=%ux%u rect=%llx old=%d cache=%d dup=%d us=%.0f\n",
                         (unsigned long long)t.frame, g_decSrc, (unsigned long long)tex0, ox, oy, w, h, (unsigned long long)rect,
                         it != t.cache.end(), int(t.cache.size()), t.images.count(id) != 0,
                         std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - dt0).count());
        ++t.decodes;
        ++t.st[8];
        t.st[9] += srcId && skey ? 0u : size_t(w) * h * 4u / 1024u;
        t.src[g_decSrc] += size_t(w) * h * 4u;
        ftstat::add(ftstat::Decodes, 1);
        ++t.stamp;
        t.byContent[ckey] = Tap::Content{id, t.frame};
        if (skey) t.bySrc[skey] = Tap::Content{id, t.frame};
        auto li = t.images.find(id);
        if (li == t.images.end())
        {
            auto img = std::make_shared<TexImage>();
            img->id = id;
            img->w = w;
            img->h = h;
            if (texels.capacity() > 2u * texels.size()) img->rgba = texels; // no oversized image
            else img->rgba.swap(texels);
            li = t.images.emplace(id, Tap::Live{img, 0, uint32_t(img->rgba.size() * 4u)}).first;
        }
        li->second.used = t.frame;
        t.cache[key] = Tap::Entry{id, t.stamp, std::move(pages), &li->second, t.frame, t.frame};
        if ((t.decodes & 0x3FFu) == 1u)
            std::fprintf(stderr, "[enginetex] decodes=%llu hits=%llu content=%llu images=%zu\n",
                         static_cast<unsigned long long>(t.decodes), static_cast<unsigned long long>(t.hits),
                         static_cast<unsigned long long>(t.contentHits), t.images.size());
        return id;
    }
}

namespace
{
    // Sweep (tap thread): texels in RAM <= 2 s unused and 64 MB, host copies <= 10 s and 512 MB
    constexpr uint64_t kAgeHeld = 120, kAgeHanded = 600, kCapHeld = 64ull << 20, kCapHost = 512ull << 20;
    constexpr uint64_t kSweepEvery = 30;
    std::atomic<uint64_t> g_stat[9]; // images, held, host bytes, cache, content, dropped, handed, capped, age

    // Removes `gone` and every cache entry that leads to them (and entries unused for `age` frames)
    void drop(Tap &t, const std::unordered_set<uint64_t> &gone, bool tellHost, uint64_t age)
    {
        if (!gone.empty())
        {
            for (uint64_t id : gone)
            {
                t.images.erase(id);
                if (t.handed.erase(id) && tellHost) t.dropped.push_back(id);
            }
            t.memoLive = nullptr;
            t.memoStamp = 0;
            ++t.stamp; // the memo is stale
        }
        for (auto it = t.cache.begin(); it != t.cache.end();)
            if (gone.count(it->second.id) || t.frame - it->second.used > age) it = t.cache.erase(it);
            else ++it;
        for (auto it = t.byContent.begin(); it != t.byContent.end();)
            if (gone.count(it->second.id) || t.frame - it->second.used > age) it = t.byContent.erase(it);
            else ++it;
        for (auto it = t.bySrc.begin(); it != t.bySrc.end();)
            if (gone.count(it->second.id) || t.frame - it->second.used > age) it = t.bySrc.erase(it);
            else ++it;
        if (t.unionRect.size() > 4096u) t.unionRect.clear();
    }

    void sweep(Tap &t)
    {
        static const bool keep = [] { // HALOGEN_GPU_TEX_KEEP=1: never drop (the old unbounded tap)
            const char *v = std::getenv("HALOGEN_GPU_TEX_KEEP");
            return v && std::atoi(v);
        }();
        std::unordered_set<uint64_t> gone;
        uint64_t held = 0, host = 0;
        std::vector<std::pair<uint64_t, uint64_t>> byAge; // (used, id), the cap's candidates
        for (auto &kv : t.images)
        {
            const Tap::Live &l = kv.second;
            const bool handed = t.handed.count(kv.first) != 0, hasTexels = !l.img->rgba.empty();
            const uint64_t age = t.frame - l.used;
            if (!keep && (handed ? age > kAgeHanded : hasTexels && age > kAgeHeld)) { gone.insert(kv.first); continue; }
            held += hasTexels ? l.bytes : 0u;
            host += handed ? l.bytes : 0u;
            if (age >= 2) byAge.emplace_back(l.used, kv.first);
        }
        if (!keep && (held > kCapHeld || host > kCapHost))
        { // oldest first from the budget that is over; never what the last two frames used
            std::sort(byAge.begin(), byAge.end());
            for (const auto &u : byAge)
            {
                if (held <= kCapHeld && host <= kCapHost) break;
                const Tap::Live &l = t.images[u.second];
                const bool handed = t.handed.count(u.second) != 0, hasTexels = !l.img->rgba.empty();
                if (!(handed && host > kCapHost) && !(hasTexels && held > kCapHeld)) continue;
                held -= hasTexels ? l.bytes : 0u;
                host -= handed ? l.bytes : 0u;
                gone.insert(u.second);
                ++t.capped;
                t.capAge = t.frame - l.used; // the youngest dropped so far (byAge is oldest first)
            }
        }
        t.swept += gone.size();
        drop(t, gone, true, keep ? ~0ull : kAgeHanded);
        const uint64_t v[9] = {t.images.size(), held, host, t.cache.size(), t.byContent.size(), t.swept,
                               t.handed.size(), t.capped, t.capAge};
        for (int i = 0; i < 9; ++i) g_stat[i].store(v[i], std::memory_order_relaxed);
    }

    void tick(uint64_t)
    {
        Tap &t = *g_tap;
        if (++t.frame % kSweepEvery == 0) sweep(t);
        static const bool log = [] { const char *f = std::getenv("HALOGEN_FPLOG"); return f && std::strstr(f, "tapstat"); }();
        if (log && ++t.st[11] >= 300u)
        {
            const auto mb = [&](int i) { return double(t.st[i]) / 1048576.0; };
            std::fprintf(stderr, "[tapstat] 300 frames: image MB ct32=%.1f ct16=%.1f t8=%.1f t4=%.1f other=%.1f calls=%llu"
                         " clut loads=%llu skipped=%llu decodes=%llu hashedMB=%.1f drawstates=%llu stale=%llu\n", mb(0), mb(1), mb(2),
                         mb(3), mb(4), (unsigned long long)t.st[5], (unsigned long long)t.st[6], (unsigned long long)t.st[7],
                         (unsigned long long)t.st[8], double(t.st[9]) / 1024.0, (unsigned long long)t.st[10],
                         (unsigned long long)t.st[12]);
            std::fprintf(stderr, "[tapstat] decoded MB by source draw=%.1f ticket=%.1f 2d=%.1f other=%.1f\n", double(t.src[0]) / 1048576.0,
                         double(t.src[1]) / 1048576.0, double(t.src[2]) / 1048576.0, double(t.src[3]) / 1048576.0);
            for (uint64_t &v : t.st) v = 0;
            for (uint64_t &v : t.src) v = 0;
        }
    }
}

// HALOGEN_GPU_TEX_ASYNC (default 1): the tap runs on one worker fed in order by the EE thread
namespace
{
    struct Worker
    {
        std::thread th;
        std::mutex mu;
        std::condition_variable wake, done;
        std::deque<std::vector<uint8_t>> full;  // published batches, in order
        std::vector<std::vector<uint8_t>> spare; // recycled batch-size buffers
        std::vector<std::vector<uint8_t>> big;   // recycled buffers of big ops (never used for batches)
        std::vector<uint8_t> cur;                 // EE side: not published yet
        uint64_t published = 0, processed = 0, queuedBytes = 0;
        uint32_t ticket = 1;         // EE side: next ticket (0 is never handed out)
        uint32_t base = 1;           // worker side: ticket of results[0]
        std::vector<DrawState> results;
        uint64_t waits = 0, waitNs = 0, frames = 0;
    };
    Worker *g_w = nullptr;
    void (*g_fwd)(const uint8_t *, uint32_t, uint32_t) = nullptr; // on the worker, after each feed
    std::atomic<bool> g_idleReq{false}; // host: its GS draws nothing (setForwardIdle)
    std::atomic<bool> g_hidden{false};  // host: its GS draws but is not shown (setForwardHidden)
    bool g_idle = false;                 // EE: latched at frameDone, when no transfer is half done
    bool g_wIdle = false;                // worker: the last fed transfer was for an idle host GS
    size_t g_idlePass = 0;               // worker: qwords continued from the last transfer
    std::vector<uint8_t> g_idleBuf;      // worker: compacted transfer
    std::atomic<uint64_t> g_idleIn{0}, g_idleOut{0};
    void (*g_gif)(const uint8_t *, size_t, int) = nullptr; // setGifObserver
    constexpr size_t kBatch = 64u << 10; // small: short frame-end wait
    constexpr uint64_t kMaxQueued = 96ull << 20; // backpressure: the EE waits past this
    constexpr size_t kSpares = 64, kBigSpares = 96; // recycled buffers kept (batch size, big ops)
    constexpr size_t kBigBytes = 64u << 20;         // and at most this much in big ones

    // OpFeedIdle: OpFeed for an idle host GS (the worker compacts what it forwards)
    enum Op : uint8_t { OpFeed = 1, OpDraw = 2, OpTex0 = 3, OpReset = 4, OpFeedIdle = 5, OpCall = 6 };

    DrawState drawStateNow(Tap &t, const uint8_t *direct, size_t n, const uint8_t *tag, uint64_t rect)
    {
        ++t.st[10];
        DrawState s;
        if (direct && n) parse(t, direct, n);
        if (tag)
        {
            uint64_t lo;
            std::memcpy(&lo, tag, 8);
            if (bits(lo, 46, 1)) s.prim = uint32_t(bits(lo, 47, 11));
        }
        const Ctx &c = t.ctx[(s.prim >> 9) & 1u];
        s.tex0 = c.tex0;
        s.tex1 = c.tex1;
        s.clamp = c.clamp;
        s.alpha = c.alpha;
        s.test = c.test;
        s.texa = t.texa;
        if (c.zSeen) s.prim |= DrawState::kZKnown | (c.zmsk ? DrawState::kZMask : 0u);
        uint32_t ox = 0, oy = 0;
        if ((s.prim & 0x10u) && c.tex0) s.texId = decode(t, c.tex0, s.w, s.h, ox, oy, rect);
        s.ox = uint16_t(ox), s.oy = uint16_t(oy);
        return s;
    }

    void put(Worker &w, uint32_t ticket, const DrawState &s)
    {
        const size_t i = ticket - w.base;
        if (w.results.size() <= i) w.results.resize(i + 1u);
        w.results[i] = s;
    }

    void run(Worker &w, const std::vector<uint8_t> &b)
    {
        Tap &t = *g_tap;
        size_t o = 0;
        while (o + 8 <= b.size())
        {
            uint32_t hdr[2];
            std::memcpy(hdr, b.data() + o, 8);
            const uint8_t op = uint8_t(hdr[0] & 0xFFu);
            const uint32_t n = hdr[1];
            const uint8_t *p = b.data() + o + 8;
            o += 8 + n;
            switch (op)
            {
            case OpFeed:
            case OpFeedIdle:
            { // [frame][path][GIF bytes]
                uint32_t frame, path;
                std::memcpy(&frame, p, 4);
                std::memcpy(&path, p + 4, 4);
                const uint8_t *g = p + 8;
                const size_t gn = n - 8u;
                {
                    gpuprof::Scope sc(gpuprof::Feed);
                    parse(t, g, gn);
                }
                if (g_gif) g_gif(g, gn, int(path));
                if (!g_fwd) break;
                if (op == OpFeedIdle)
                { // engine frame end comes first: no transfer is half done, compaction starts at a tag
                    if (!g_wIdle) g_idlePass = 0;
                    g_idleBuf.clear();
                    forwardCompact(g, gn, g_idleBuf, g_idlePass);
                    g_idleIn.fetch_add(gn, std::memory_order_relaxed);
                    g_idleOut.fetch_add(g_idleBuf.size(), std::memory_order_relaxed);
                    g_fwd(g_idleBuf.data(), uint32_t(g_idleBuf.size()), frame);
                }
                else g_fwd(g, uint32_t(gn), frame);
                g_wIdle = op == OpFeedIdle;
                break;
            }
            case OpCall:
            { // [fn][arg]
                void (*fn)(uint64_t);
                uint64_t arg;
                std::memcpy(&fn, p, sizeof(fn));
                std::memcpy(&arg, p + sizeof(fn), 8);
                fn(arg);
                break;
            }
            case OpDraw:
            { // [ticket][has tag][tag 16][uv rect][direct]
                uint32_t tk, has;
                uint64_t rect;
                std::memcpy(&tk, p, 4);
                std::memcpy(&has, p + 4, 4);
                std::memcpy(&rect, p + 24, 8);
                gpuprof::Scope sc(gpuprof::DrawState);
                g_decSrc = 0;
                put(w, tk, drawStateNow(t, p + 32, n - 32u, has ? p + 8 : nullptr, rect));
                g_decSrc = 3;
                break;
            }
            case OpTex0:
            {
                uint32_t tk;
                uint64_t tex0;
                std::memcpy(&tk, p, 4);
                std::memcpy(&tex0, p + 4, 8);
                DrawState s;
                g_decSrc = 1;
                s.texId = decode(t, tex0, s.w, s.h);
                g_decSrc = 3;
                put(w, tk, s);
                break;
            }
            case OpReset:
            {
                uint32_t nb;
                std::memcpy(&nb, p, 4);
                w.results.clear();
                w.base = nb;
                break;
            }
            default: break;
            }
        }
    }

    // Under w.mu: a buffer back to its pool (a full big pool keeps its biggest, within kBigBytes)
    void giveSpare(Worker &w, std::vector<uint8_t> &&b)
    {
        b.clear();
        if (b.capacity() <= kBatch + 4096u)
        {
            if (b.capacity() == kBatch + 4096u && w.spare.size() < kSpares) w.spare.push_back(std::move(b));
            return;
        }
        size_t held = 0;
        for (const auto &x : w.big) held += x.capacity();
        if (w.big.size() < kBigSpares && held + b.capacity() <= kBigBytes) { w.big.push_back(std::move(b)); return; }
        if (w.big.empty()) return;
        auto small = std::min_element(w.big.begin(), w.big.end(),
                                      [](const auto &x, const auto &y) { return x.capacity() < y.capacity(); });
        if (small->capacity() < b.capacity() && held - small->capacity() + b.capacity() <= kBigBytes) small->swap(b);
    }

    std::atomic<std::thread::id> g_workerId{};
    bool onWorker() { return std::this_thread::get_id() == g_workerId.load(std::memory_order_relaxed); }
    void loop(Worker &w)
    {
        g_workerId.store(std::this_thread::get_id());
        std::unique_lock<std::mutex> lk(w.mu);
        for (;;)
        {
            w.wake.wait(lk, [&w] { return !w.full.empty(); });
            std::vector<uint8_t> b = std::move(w.full.front());
            w.full.pop_front();
            lk.unlock();
            run(w, b);
            const size_t sz = b.size();
            b.clear();
            lk.lock();
            w.queuedBytes -= sz;
            g_backlog.store(w.queuedBytes, std::memory_order_relaxed);
            giveSpare(w, std::move(b));
            ++w.processed;
            w.done.notify_all();
        }
    }

    // Under w.mu, w.cur empty: a batch buffer, or the smallest big one that holds `need`, else fresh
    void takeSpare(Worker &w, size_t need)
    {
        constexpr size_t kCap = kBatch + 4096u;
        if (need <= kCap)
        {
            if (w.cur.capacity() >= kCap) return;
            if (!w.spare.empty())
            {
                w.cur.swap(w.spare.back());
                w.spare.pop_back();
            }
            else w.cur.reserve(kCap);
            return;
        }
        size_t best = w.big.size();
        for (size_t i = 0; i < w.big.size(); ++i)
            if (w.big[i].capacity() >= need && (best == w.big.size() || w.big[i].capacity() < w.big[best].capacity()))
                best = i;
        if (w.cur.capacity()) giveSpare(w, std::move(w.cur));
        w.cur = std::vector<uint8_t>();
        if (best < w.big.size())
        {
            w.cur.swap(w.big[best]);
            w.big.erase(w.big.begin() + std::ptrdiff_t(best));
            return;
        }
        size_t cap = size_t(1) << 19; // powers of two: a slightly bigger op reuses one
        while (cap < need) cap *= 2u;
        w.cur.reserve(cap);
    }

    void publish(Worker &w, size_t need = 0)
    {
        if (w.cur.empty()) return;
        std::unique_lock<std::mutex> lk(w.mu);
        if (w.queuedBytes > kMaxQueued)
        {
            const auto t0 = std::chrono::steady_clock::now();
            w.done.wait(lk, [&w] { return w.queuedBytes <= kMaxQueued; });
            ftstat::add(ftstat::TexPubWaitNs, uint64_t((std::chrono::steady_clock::now() - t0).count()));
        }
        w.queuedBytes += w.cur.size();
        w.full.push_back(std::move(w.cur));
        ++w.published;
        w.cur = std::vector<uint8_t>();
        takeSpare(w, need);
        w.wake.notify_one();
    }

    // Appends one op; `a`/`b` are copied back to back as its payload
    void append(Worker &w, Op op, const void *a, size_t na, const void *b = nullptr, size_t nb = 0)
    {
        const uint32_t hdr[2] = {op, uint32_t(na + nb)};
        const uint8_t *h = reinterpret_cast<const uint8_t *>(hdr);
        const uint8_t *pa = static_cast<const uint8_t *>(a), *pb = static_cast<const uint8_t *>(b);
        const size_t need = 8u + na + nb;
        if (!w.cur.empty() && w.cur.size() + need > w.cur.capacity()) publish(w, need); // no regrow copy
        else if (need > w.cur.capacity())
        { // a big op into an empty batch: a recycled big buffer, not fresh pages
            std::lock_guard<std::mutex> lk(w.mu);
            takeSpare(w, need);
        }
        w.cur.insert(w.cur.end(), h, h + 8); // insert, not resize: resize zero-fills first
        if (na) w.cur.insert(w.cur.end(), pa, pa + na);
        if (nb) w.cur.insert(w.cur.end(), pb, pb + nb);
        if (w.cur.size() >= kBatch) publish(w);
    }
}

void (*g_workerStartHook)() = nullptr;

bool enabled()
{
    if (g_on < 0)
    {
        const char *g = std::getenv("HALOGEN_GPU_DRAW"), *x = std::getenv("HALOGEN_GPU_DRAW_TEX");
        g_on = g && std::atoi(g) != 0 && !(x && std::atoi(x) == 0);
        if (g_on) g_tap = new Tap();
        if (g_on && std::getenv("HALOGEN_GPU_TEX_VERIFY") && std::atoi(std::getenv("HALOGEN_GPU_TEX_VERIFY")))
        {
            g_tap->vramRef.reset(new uint8_t[kVram]());
            g_tap->vevery = uint64_t(std::atoi(std::getenv("HALOGEN_GPU_TEX_VERIFY")));
        }
        const char *as = std::getenv("HALOGEN_GPU_TEX_ASYNC"), *fl = std::getenv("HALOGEN_FPLOG");
        // FPLOG token too: winbridge passes few env names
        const bool off = (as && std::atoi(as) == 0) || (fl && std::strstr(fl, "noasync"));
        if (g_on && !off)
        {
            g_w = new Worker();
            g_w->cur.reserve(kBatch + 4096u);
            g_w->th = std::thread([] {
                ps2fpenv::threadStart("tap");
                if (g_workerStartHook) g_workerStartHook();
                loop(*g_w);
            });
            g_w->th.detach();
            std::fprintf(stderr, "[enginetex] tap on a worker thread (HALOGEN_GPU_TEX_ASYNC=0: EE thread)\n");
        }
    }
    return g_on != 0;
}

void feed(const uint8_t *data, uint32_t size, uint32_t frame, int path)
{
    if (!enabled() || !data) return;
    { // [tmp] r6.39j: kicks and bytes per GIF path through the tap
        static uint64_t pk[5], by[5];
        const int pi = path >= 0 && path < 4 ? path : 4;
        pk[pi]++; by[pi] += size;
        if (pk[0] + pk[1] + pk[2] + pk[3] + pk[4] >= 8192u)
        {
            std::fprintf(stderr, "[tmp] r6.39j feed kicks");
            for (int i = 0; i < 5; ++i) std::fprintf(stderr, " p%d=%llu/%lluMB", i, (unsigned long long)pk[i], (unsigned long long)(by[i] >> 20));
            std::fprintf(stderr, "\n");
            for (int i = 0; i < 5; ++i) { pk[i] = 0; by[i] = 0; }
        }
    }
    if (g_w)
    { // host GS idle: the worker compacts its copy (the forward); the tap and the HUD see it whole
        const uint32_t head[2] = {frame, uint32_t(path)};
        append(*g_w, g_idle ? OpFeedIdle : OpFeed, head, 8, data, size);
        return;
    }
    {
        gpuprof::Scope sc(gpuprof::Feed);
        parse(*g_tap, data, size);
    }
    if (g_gif) g_gif(data, size, path);
}

void setGifObserver(void (*fn)(const uint8_t *data, size_t size, int path)) { g_gif = fn; }

void post(void (*fn)(uint64_t), uint64_t arg)
{
    if (!g_w) { fn(arg); return; }
    uint8_t b[sizeof(fn) + 8];
    std::memcpy(b, &fn, sizeof(fn));
    std::memcpy(b + sizeof(fn), &arg, 8);
    append(*g_w, OpCall, b, sizeof(b));
}

uint64_t decodeHere(uint64_t tex0, uint32_t &w, uint32_t &h)
{
    g_decSrc = 2;
    const uint64_t id = enabled() ? decode(*g_tap, tex0, w, h) : 0;
    g_decSrc = 3;
    return id;
}

bool forwardIdle() { return g_w && g_fwd && g_idle; }

DrawState drawState(const uint8_t *direct, size_t n, const uint8_t *tag, uint64_t uvRect)
{
    if (!enabled()) return DrawState{};
    if (g_w)
    {
        uint8_t head[32] = {};
        const uint32_t tk = g_w->ticket++, has = tag ? 1u : 0u;
        std::memcpy(head, &tk, 4);
        std::memcpy(head + 4, &has, 4);
        if (tag) std::memcpy(head + 8, tag, 16);
        std::memcpy(head + 24, &uvRect, 8);
        append(*g_w, OpDraw, head, sizeof(head), direct, direct ? n : 0u);
        DrawState s;
        s.texId = uint64_t(tk) << 1; // even: pending (decoded ids are odd), resolve() fills it in
        return s;
    }
    gpuprof::Scope sc(gpuprof::DrawState);
    return drawStateNow(*g_tap, direct, n, tag, uvRect);
}

void sync()
{
    if (!g_w || onWorker()) return; // an OpCall (finishGpu): everything before it has run
    gpuprof::Scope sc(gpuprof::TexWait);
    Worker &w = *g_w;
    publish(w);
    std::unique_lock<std::mutex> lk(w.mu);
    if (w.processed == w.published) return;
    const auto t0 = std::chrono::steady_clock::now();
    w.done.wait(lk, [&w] { return w.processed == w.published; });
    const uint64_t waited = uint64_t((std::chrono::steady_clock::now() - t0).count());
    w.waitNs += waited;
    ftstat::add(ftstat::TexSyncNs, waited);
    ++w.waits;
}

void resolve(DrawState &s)
{
    if (!g_w || !s.texId || (s.texId & 1u)) return;
    const size_t i = size_t(s.texId >> 1) - g_w->base;
    s = i < g_w->results.size() ? g_w->results[i] : DrawState{};
}

void resolveTex(uint64_t &texId, uint32_t &w, uint32_t &h)
{
    if (!g_w || !texId || (texId & 1u)) return;
    const size_t i = size_t(texId >> 1) - g_w->base;
    const DrawState s = i < g_w->results.size() ? g_w->results[i] : DrawState{};
    texId = s.texId;
    w = s.w;
    h = s.h;
}

void frameDone()
{
    if (!enabled()) return;
    post(tick, 0); // ages and sweeps on the tap's thread, after this frame's decodes
    if (!g_w) return;
    const uint32_t nb = g_w->ticket;
    append(*g_w, OpReset, &nb, 4);
    if (g_fwd && !g_idle && !g_hidden.load(std::memory_order_relaxed))
        sync(); // the host's GS gets the whole frame before the game flips to it
    else publish(*g_w); // the worker starts on this frame's tail while the EE runs the next frame
    if (g_fwd) g_idle = g_idleReq.load(std::memory_order_relaxed); // engine frame end: no half transfer
    if (++g_w->frames % 600u == 0u)
    {
        std::fprintf(stderr, "[enginetex] worker: EE waited %.3f ms per engine frame (%llu waits / 600)"
                     " idle=%d fed MB %.1f -> %.1f\n", double(g_w->waitNs) / 600e6, (unsigned long long)g_w->waits,
                     int(g_idle), g_idleIn.exchange(0) / 1e6, g_idleOut.exchange(0) / 1e6);
        g_w->waitNs = g_w->waits = 0;
    }
}

void setForwardIdle(bool idle) { g_idleReq.store(idle, std::memory_order_relaxed); }
void setForwardHidden(bool hidden) { g_hidden.store(hidden, std::memory_order_relaxed); }

void forwardCompact(const uint8_t *p, size_t n, std::vector<uint8_t> &out, size_t &pass)
{
    size_t o = std::min(n, pass * 16u);
    pass -= o / 16u;
    out.insert(out.end(), p, p + o);
    while (o + 16 <= n)
    {
        uint64_t lo, hi;
        std::memcpy(&lo, p + o, 8);
        std::memcpy(&hi, p + o + 8, 8);
        const uint32_t nloop = uint32_t(lo & 0x7fffu), flg = uint32_t(lo >> 58) & 3u;
        const uint32_t nreg = (uint32_t(lo >> 60) & 0xfu) ? uint32_t(lo >> 60) & 0xfu : 16u;
        const size_t dataQw = flg == 0 ? size_t(nloop) * nreg
                              : flg == 1 ? (size_t(nloop) * nreg + 1u) / 2u : size_t(nloop);
        const size_t end = std::min(n, o + 16 + dataQw * 16);
        pass = dataQw - (end - o - 16) / 16u; // the rest arrives with the next transfer
        uint64_t tlo = lo, thi = hi;
        size_t from = o + 16;
        if (flg == 0)
        {
            bool geom = ((lo >> 46) & 1u) && ((lo >> 47) & 7u) != 5u && nloop > 4 && !pass;
            for (uint32_t r = 0; r < nreg && geom; ++r) // RGBAQ ST UV XYZF2 XYZ2 FOG XYZF3 XYZ3 NOP
                geom = (0xB43Eu >> (uint32_t(hi >> (4 * r)) & 0xfu)) & 1u;
            if (geom)
            {
                from = o + 16 + (size_t(nloop) - 4u) * nreg * 16u;
                tlo = (lo & ~uint64_t(0x7fffu)) | 4u;
            }
        }
        else if (flg == 1) // REGLIST: XYZF2/XYZ2 descriptors become XYZF3/XYZ3
            for (uint32_t r = 0; r < nreg; ++r)
                if (((thi >> (4 * r)) & 0xeu) == 4u) thi |= 8ull << (4 * r);
        const size_t at = out.size();
        const uint64_t tag[2] = {tlo, thi}; // insert, not resize: resize zero-fills first
        out.insert(out.end(), reinterpret_cast<const uint8_t *>(tag), reinterpret_cast<const uint8_t *>(tag) + 16);
        out.insert(out.end(), p + from, p + end);
        if (flg == 0)
        { // ADC (bit 111) on packed XYZF2/XYZ2; A+D to XYZF2/XYZ2 goes to XYZF3/XYZ3
            uint8_t *q = out.data() + at + 16;
            const size_t qn = (end - from) / 16u;
            for (size_t i = 0; i < qn; ++i)
            {
                const uint32_t reg = uint32_t(hi >> (4 * (i % nreg))) & 0xfu;
                if (reg == 4 || reg == 5) q[i * 16 + 13] |= 0x80u;
                else if (reg == 0xe && (q[i * 16 + 8] == 4 || q[i * 16 + 8] == 5)) q[i * 16 + 8] |= 8u;
            }
        }
        o = end;
    }
    if (o < n) out.insert(out.end(), p + o, p + n); // a partial tag: as it came
}

bool setForward(void (*fn)(const uint8_t *data, uint32_t size, uint32_t frame))
{
    const char *f = std::getenv("HALOGEN_GPU_TEX_FWD"), *fl = std::getenv("HALOGEN_FPLOG");
    if (!enabled() || !g_w || (f && std::atoi(f) == 0) || (fl && std::strstr(fl, "nofwd"))) return false;
    g_fwd = fn;
    std::fprintf(stderr, "[enginetex] GS transfers reach the host from the tap worker (HALOGEN_GPU_TEX_FWD=0: EE)\n");
    return true;
}

void takeNew(const std::vector<uint64_t> &used, std::vector<TexImage> &out)
{
    if (!enabled()) return;
    sync();
    if (Tap &t = *g_tap; t.vramRef)
    {
        if (t.vframe % t.vevery == 0 && std::memcmp(t.vram.get(), t.vramRef.get(), kVram)) ++t.badVram;
        if ((++t.vframe & 63u) == 0)
            std::fprintf(stderr, "[enginetex] verify: %llu textures checked, %llu differ; vram differs %llu times\n",
                         (unsigned long long)t.verified, (unsigned long long)t.badTex, (unsigned long long)t.badVram);
    }
    // Only what this frame draws, each id once: decoded-but-unused images stay here (the first
    // capture used to carry every image since boot, ~1700, past the laptop's 8 GB of VRAM).
    // Texels move to the host unless a whole-frame dump (find) or verify mode reads them again.
    static const bool keep = std::getenv("HALOGEN_GPU_DRAW_DUMP") || g_tap->vramRef;
    for (uint64_t id : used)
    {
        auto it = id ? g_tap->images.find(id) : g_tap->images.end();
        if (it == g_tap->images.end() || !g_tap->handed.insert(id).second) continue; // handed: the host has it
        TexImage &img = *it->second.img;
        if (keep) out.push_back(img);
        else
        {
            out.push_back(std::move(img));
            img.id = out.back().id; // the id stays: the map still dedupes re-decodes
            std::vector<uint32_t>().swap(img.rgba);
        }
    }
}

void takeDropped(std::vector<uint64_t> &out)
{
    if (!enabled()) return;
    sync();
    out.insert(out.end(), g_tap->dropped.begin(), g_tap->dropped.end());
    g_tap->dropped.clear();
}

void forget(const std::vector<uint64_t> &ids)
{
    if (!enabled() || ids.empty()) return;
    sync();
    drop(*g_tap, std::unordered_set<uint64_t>(ids.begin(), ids.end()), false, ~0ull);
}

MemStats memStats()
{
    MemStats m;
    if (!g_tap) return m;
    m.images = g_stat[0].load(), m.heldBytes = g_stat[1].load(), m.hostBytes = g_stat[2].load();
    m.cache = g_stat[3].load(), m.content = g_stat[4].load(), m.dropped = g_stat[5].load();
    m.handed = g_stat[6].load(), m.capped = g_stat[7].load(), m.capAge = g_stat[8].load();
    if (g_w)
    {
        std::lock_guard<std::mutex> lk(g_w->mu);
        m.queuedBytes = g_w->queuedBytes;
    }
    return m;
}

uint64_t decodeTex0(uint64_t tex0, uint32_t &w, uint32_t &h)
{
    if (!enabled()) return 0;
    if (g_w)
    {
        Worker &k = *g_w;
        w = h = 0;
        static uint64_t lastTex0 = 0, lastPub = 0; // EE thread only
        static size_t lastEnd = 0;
        static uint32_t lastTk = 0;
        if (lastTk && tex0 == lastTex0 && k.cur.size() == lastEnd && k.published == lastPub)
            return uint64_t(lastTk) << 1; // no op since the same TEX0: the worker would decode the same
        uint8_t head[12];
        const uint32_t tk = k.ticket++;
        std::memcpy(head, &tk, 4);
        std::memcpy(head + 4, &tex0, 8);
        append(k, OpTex0, head, sizeof(head));
        lastTex0 = tex0, lastPub = k.published, lastEnd = k.cur.size(), lastTk = tk;
        return uint64_t(tk) << 1;
    }
    return decode(*g_tap, tex0, w, h);
}

bool find(uint64_t id, std::vector<TexImage> &out)
{
    if (!enabled()) return false;
    sync();
    for (const TexImage &t : out)
        if (t.id == id) return true;
    auto it = g_tap->images.find(id);
    if (it == g_tap->images.end()) return false;
    out.push_back(*it->second.img);
    return true;
}
}
