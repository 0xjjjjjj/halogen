// GS tap and texture decode for HALOGEN_GPU_DRAW (docs/native-render.md section 5, textures).
#include "engine_tex.h"
#include "gpu_prof.h"

#include "runtime/gs/ps2_gs_psmct16.h"
#include "runtime/gs/ps2_gs_psmct32.h"
#include "runtime/gs/ps2_gs_psmt4.h"
#include "runtime/gs/ps2_gs_psmt8.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <unordered_map>

namespace enginetex
{
namespace
{
    constexpr uint32_t kVram = 4u << 20, kPage = 8192u, kPages = kVram / kPage;
    enum Psm : uint32_t { CT32 = 0, CT24 = 1, CT16 = 2, CT16S = 0xA, T8 = 0x13, T4 = 0x14, T8H = 0x1B,
                          T4HL = 0x24, T4HH = 0x2C };

    struct Ctx { uint64_t tex0 = 0, tex1 = 0, clamp = 0, alpha = 0, test = 0; };
    struct Tap
    {
        std::unique_ptr<uint8_t[]> vram{new uint8_t[kVram]()};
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
        struct Entry { uint64_t id, stamp; std::vector<uint32_t> pages; };
        std::unordered_map<uint64_t, Entry> cache; // (tex0 bits, texa, clut) -> decoded id
        std::unordered_map<uint64_t, uint64_t> byContent; // cache key + its pages' content -> id
        std::unordered_map<uint64_t, std::shared_ptr<TexImage>> images;
        std::vector<uint64_t> fresh;
        uint64_t decodes = 0, hits = 0, contentHits = 0;
    };
    Tap *g_tap = nullptr;
    int g_on = -1;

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

    uint32_t read(const Tap &t, uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
    {
        const uint32_t a = addr(psm, bp, bw, x, y);
        const uint8_t *v = t.vram.get();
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
    void write(Tap &t, uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t val)
    {
        const uint32_t a = addr(psm, bp, bw, x, y);
        uint8_t *v = t.vram.get();
        const uint32_t b = byteAddr(psm, a);
        t.pageGen[b / kPage] = t.stamp;
        t.pageDirty[b / kPage] = 1;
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

    // Host to local IMAGE data: pixels in raster order inside TRXREG at TRXPOS
    void imageData(Tap &t, const uint8_t *p, size_t n)
    {
        if (!t.xfer) return;
        const uint32_t psm = uint32_t(bits(t.bitbltbuf, 56, 6)), bp = uint32_t(bits(t.bitbltbuf, 32, 14));
        const uint32_t bw = uint32_t(bits(t.bitbltbuf, 48, 6));
        const uint32_t sx = uint32_t(bits(t.trxpos, 32, 11)), sy = uint32_t(bits(t.trxpos, 48, 11));
        const uint32_t rw = uint32_t(bits(t.trxreg, 0, 12)), rh = uint32_t(bits(t.trxreg, 32, 12));
        if (!known(psm) || !rw || !rh) { t.xfer = false; return; }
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
        for (uint32_t i = 0; i < n; ++i)
        {
            const uint32_t x = eight ? (i & 7u) | ((i & 0x10u) >> 1) : (i & 7u);
            const uint32_t y = eight ? ((i & 0xE0u) >> 4) | ((i & 8u) >> 3) : (i >> 3);
            const uint32_t c = read(t, cps, cbp, 1, x, y);
            t.clut[(at + i) & 511u] = cps == CT32 ? c : ct16ToRgba(c, t.texa);
        }
        t.clutHash = fnv64(t.clut, sizeof(t.clut));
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
            uint64_t h = 0x243F6A8885A308D3ull ^ p;
            for (uint32_t i = 0; i < kPage; i += 8)
            {
                uint64_t w;
                std::memcpy(&w, v + i, 8);
                h = (h ^ w) * 0x9E3779B97F4A7C15ull;
                h ^= h >> 29;
            }
            t.pageHash[p] = h;
            t.pageDirty[p] = 0;
        }
        return t.pageHash[p];
    }

    std::vector<uint32_t> pagesOf(uint64_t tex0, uint32_t w, uint32_t h, const Tap &t)
    {
        const uint32_t psm = uint32_t(bits(tex0, 20, 6)), bp = uint32_t(bits(tex0, 0, 14));
        const uint32_t bw = uint32_t(bits(tex0, 14, 6));
        std::vector<uint32_t> pg;
        for (uint32_t y = 0; y < h; y += 16)
            for (uint32_t x = 0; x < w; x += 16)
                for (uint32_t c = 0; c < 2; ++c)
                {
                    const uint32_t px = std::min(x + c * 15u, w - 1), py = std::min(y + c * 15u, h - 1);
                    pg.push_back(byteAddr(psm, addr(psm, bp, bw, px, py)) / kPage);
                }
        std::sort(pg.begin(), pg.end());
        pg.erase(std::unique(pg.begin(), pg.end()), pg.end());
        (void)t;
        return pg;
    }

    uint64_t decode(Tap &t, uint64_t tex0, uint32_t &w, uint32_t &h)
    {
        const uint32_t psm = uint32_t(bits(tex0, 20, 6));
        const uint32_t tw = uint32_t(bits(tex0, 26, 4)), th = uint32_t(bits(tex0, 30, 4));
        if (!known(psm) || tw > 10 || th > 10) return 0;
        w = 1u << tw;
        h = 1u << th;
        const uint64_t keyBits = tex0 & ((1ull << 61) - 1ull) & ~(1ull << 34) & ~(3ull << 35); // drop CLD/TCC/TFX
        const bool pal = psm == T8 || psm == T4 || psm == T8H || psm == T4HL || psm == T4HH;
        uint64_t key = keyBits * 0x9E3779B97F4A7C15ull ^ (pal ? t.clutHash : 0) ^ (t.texa << 1);
        auto it = t.cache.find(key);
        if (it != t.cache.end())
        {
            bool ok = true;
            for (uint32_t p : it->second.pages) ok &= t.pageGen[p] < it->second.stamp;
            if (ok) { ++t.hits; return it->second.id; }
        }
        // Re-uploaded with the same bytes (the game streams textures every frame): the content key hits
        std::vector<uint32_t> pages = it != t.cache.end() ? std::move(it->second.pages) : pagesOf(tex0, w, h, t);
        uint64_t ckey = key;
        for (uint32_t p : pages) ckey = (ckey ^ hashPage(t, p)) * 0x100000001B3ull + p;
        if (auto ci = t.byContent.find(ckey); ci != t.byContent.end())
        {
            ++t.contentHits;
            ++t.stamp;
            t.cache[key] = Tap::Entry{ci->second, t.stamp, std::move(pages)};
            return ci->second;
        }
        const uint32_t bp = uint32_t(bits(tex0, 0, 14)), bw = uint32_t(bits(tex0, 14, 6));
        const uint32_t csa = uint32_t(bits(tex0, 56, 5)) * 16u;
        gpuprof::Scope sc(gpuprof::Decode);
        auto img = std::make_shared<TexImage>();
        img->w = w;
        img->h = h;
        img->rgba.resize(size_t(w) * h);
        for (uint32_t y = 0; y < h; ++y)
            for (uint32_t x = 0; x < w; ++x)
            {
                const uint32_t v = read(t, psm, bp, bw, x, y);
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
                img->rgba[size_t(y) * w + x] = c;
            }
        img->id = fnv64(img->rgba.data(), img->rgba.size() * 4u, w * 131u + h) | 1u;
        ++t.decodes;
        ++t.stamp;
        t.byContent[ckey] = img->id;
        t.cache[key] = Tap::Entry{img->id, t.stamp, std::move(pages)};
        if (!t.images.count(img->id))
        {
            t.images[img->id] = img;
            t.fresh.push_back(img->id);
        }
        if ((t.decodes & 0x3FFu) == 1u)
            std::fprintf(stderr, "[enginetex] decodes=%llu hits=%llu content=%llu images=%zu\n",
                         static_cast<unsigned long long>(t.decodes), static_cast<unsigned long long>(t.hits),
                         static_cast<unsigned long long>(t.contentHits), t.images.size());
        return img->id;
    }
}

bool enabled()
{
    if (g_on < 0)
    {
        const char *g = std::getenv("HALOGEN_GPU_DRAW"), *x = std::getenv("HALOGEN_GPU_DRAW_TEX");
        g_on = g && std::atoi(g) != 0 && !(x && std::atoi(x) == 0);
        if (g_on) g_tap = new Tap();
    }
    return g_on != 0;
}

void feed(const uint8_t *data, uint32_t size)
{
    if (!enabled() || !data) return;
    gpuprof::Scope sc(gpuprof::Feed);
    parse(*g_tap, data, size);
}

DrawState drawState(const uint8_t *direct, size_t n, const uint8_t *tag)
{
    DrawState s;
    if (!enabled()) return s;
    gpuprof::Scope sc(gpuprof::DrawState);
    Tap &t = *g_tap;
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
    if ((s.prim & 0x10u) && c.tex0) s.texId = decode(t, c.tex0, s.w, s.h);
    return s;
}

void takeNew(std::vector<TexImage> &out)
{
    if (!enabled()) return;
    for (uint64_t id : g_tap->fresh)
    {
        auto it = g_tap->images.find(id);
        if (it != g_tap->images.end()) out.push_back(*it->second);
    }
    g_tap->fresh.clear();
}

uint64_t decodeTex0(uint64_t tex0, uint32_t &w, uint32_t &h)
{
    if (!enabled()) return 0;
    return decode(*g_tap, tex0, w, h);
}

bool find(uint64_t id, std::vector<TexImage> &out)
{
    if (!enabled()) return false;
    for (const TexImage &t : out)
        if (t.id == id) return true;
    auto it = g_tap->images.find(id);
    if (it == g_tap->images.end()) return false;
    out.push_back(*it->second);
    return true;
}
}
