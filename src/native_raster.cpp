// Round-2 item 4 (2026-12-21): native rasteriser port, observe-only feed.
// Decoding/assembly rules mirror tools/native-raster/i7_world.py byte for
// byte so the in-game PNG and the offline image of the same frame stamp
// agree (item 4's gate). Mapping B: screen x = buffer x / 2.
#include "native_raster.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

// [tmp] round-2 item 7 (2026-12-21): global-scope externs for the provenance
// stamp (vendor gs_frontend.cpp) and the RCC2 per-host-frame counter rows
// (vendor ps2_runtime.cpp), both defined outside any namespace.
extern uint32_t g_tmpGsProvenance;
extern const uint32_t *Rcc2Frames();
extern uint32_t Rcc2CountN();
extern uint32_t Rcc2FrameLo();
extern uint32_t Rcc2FrameSpan();

namespace halogen::native_raster
{
namespace
{
constexpr int kW = 640;
constexpr int kH = 448;

// [tmp] round-2 item 5a (2026-12-22): HALOGEN_NR_S=1 renders in GS buffer
// coordinates (1280x448, no mapping-B halving) and writes frame_N_S.png -
// the scene-mode oracle side of docs/QUEUE.md item 5a.
static int bufW()
{
    static const int w = std::getenv("HALOGEN_NR_S") ? 1280 : 640;
    return w;
}

// [tmp] item 5a: the GS scene copy carries 447 rows (result.height), so the
// buffer-coordinate PNG must match it exactly for halogen-score --scene.
static int bufH()
{
    static const int h = std::getenv("HALOGEN_NR_S") ? 447 : kH;
    return h;
}

struct Pkt
{
    uint64_t lo, hi;
    uint32_t ofx, ofy;
    std::vector<uint8_t> payload;
};

struct Vert
{
    // double, not float: the offline reference (i7_world.py) fills in Python
    // doubles; float32 underflows near-degenerate strip slivers and drops
    // whole bands of triangles (item 4 gate debugging, 2026-12-21).
    double x, y;
    uint8_t r, g, b, a;
    bool adk;
    // [tmp] round-2 item 4: signed 24-bit GS depth for the persistent z-buffer.
    int32_t z;
};

std::map<uint32_t, std::vector<Pkt>> g_byFrame;
std::mutex g_mtx; // observe runs on the VIF/DMA thread, endFrame at Present
const char *g_dir = nullptr;

uint64_t ld64(const uint8_t *p)
{
    uint64_t v;
    std::memcpy(&v, p, 8);
    return v;
}
uint32_t ld32(const uint8_t *p)
{
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

// Mirrors visitPackedGifPacket's acceptance: a whole transfer is skipped at
// the first non-packed tag or when the chain does not end exactly at size.
void collect(const uint8_t *data, uint32_t sizeBytes, uint32_t frame,
             uint32_t ofx, uint32_t ofy)
{
    uint32_t off = 0;
    while (off + 16 <= sizeBytes)
    {
        const uint64_t lo = ld64(data + off);
        const uint64_t hi = ld64(data + off + 8);
        if (((lo >> 58) & 3) != 0)
            return;
        const uint32_t nloop = (uint32_t)(lo & 0x7FFF);
        uint32_t nreg = (uint32_t)((lo >> 60) & 0xF);
        if (nreg == 0)
            nreg = 16;
        const uint64_t pbytes = (uint64_t)nloop * nreg * 16ull;
        off += 16;
        if (pbytes > sizeBytes - off)
            return;
        bool geom = false;
        for (uint32_t r = 0; r < nreg; ++r)
        {
            const uint8_t reg = (uint8_t)((hi >> (r * 4)) & 0xF);
            if (reg == 4 || reg == 5)
                geom = true;
        }
        if (geom && nloop != 0)
        {
            Pkt p;
            p.lo = lo;
            p.hi = hi;
            p.ofx = ofx;
            p.ofy = ofy;
            p.payload.assign(data + off, data + off + pbytes);
            g_byFrame[frame].push_back(std::move(p));
        }
        off += (uint32_t)pbytes;
    }
    if (off != sizeBytes)
        return;
}

bool decode(const Pkt &p, uint8_t *type, std::vector<Vert> &verts)
{
    const uint64_t lo = p.lo;
    const uint64_t hi = p.hi;
    const uint32_t nloop = (uint32_t)(lo & 0x7FFF);
    uint32_t nreg = (uint32_t)((lo >> 60) & 0xF);
    if (nreg == 0)
        nreg = 16;
    if ((uint64_t)nloop * nreg * 16ull > p.payload.size())
        return false;
    int posr = -1, rgbr = -1;
    for (uint32_t r = 0; r < nreg; ++r)
    {
        const uint8_t reg = (uint8_t)((hi >> (r * 4)) & 0xF);
        if (posr < 0 && (reg == 4 || reg == 5))
            posr = (int)r;
        if (rgbr < 0 && reg == 1)
            rgbr = (int)r;
    }
    if (posr < 0)
        return false;
    verts.clear();
    for (uint32_t i = 0; i < nloop; ++i)
    {
        const uint64_t base = (uint64_t)i * nreg * 16;
        const uint64_t l = ld64(p.payload.data() + base + (uint64_t)posr * 16);
        const uint64_t h = ld64(p.payload.data() + base + (uint64_t)posr * 16 + 8);
        Vert v;
        v.x = (double)(l & 0xFFFF) / 16.0 - (double)(p.ofx >> 4);
        v.y = (double)((l >> 32) & 0xFFFF) / 16.0 - (double)(p.ofy >> 4);
        v.adk = ((h >> 47) & 1) != 0;
        {
            // [tmp] round-2 item 4: vendor writeRegisterPacked case 0x04 puts
            // packed-XYZF2 z at (hi>>4)&0xFFFFFF with fog at bits 36-43; the old
            // (h>>32) read picked up fog+adk and made depth noise (runs i28/i29).
            const uint8_t preg = (uint8_t)((hi >> (posr * 4)) & 0xF);
            if (preg == 5)
            {
                const uint32_t uz = (uint32_t)(h & 0xFFFFFFFFull);
                v.z = (int32_t)uz;
            }
            else
            {
                const uint32_t uz = (uint32_t)((h >> 4) & 0xFFFFFF);
                v.z = (uz & 0x800000u) ? (int32_t)(uz - 0x1000000u) : (int32_t)uz;
            }
        }
        if (rgbr >= 0)
        {
            const uint8_t *c = p.payload.data() + base + (uint64_t)rgbr * 16;
            v.r = ld32(c) & 0xFF;
            v.g = ld32(c + 4) & 0xFF;
            v.b = ld32(c + 8) & 0xFF;
            v.a = ld32(c + 12) & 0xFF;
        }
        else
        {
            v.r = 200;
            v.g = 200;
            v.b = 200;
            v.a = 255;
        }
        verts.push_back(v);
    }
    *type = (uint8_t)((lo >> 47) & 7);
    return true;
}

// Mirrors i7_world.assemble: strips emit on every queued vertex while ADK is
// clear and carry the last two, lists consume in threes, fans reset on ADK.
void assemble(uint8_t type, const std::vector<Vert> &verts,
              std::vector<std::array<int, 3>> &outTris,
              std::vector<Vert> &triVerts)
{
    triVerts.clear();
    if (type == 4)
    {
        std::vector<const Vert *> q;
        for (const Vert &v : verts)
        {
            q.push_back(&v);
            if (q.size() >= 3)
            {
                if (!v.adk)
                {
                    const size_t base = triVerts.size(); // vertex offset: the 3 verts pushed below land here
                    outTris.push_back({(int)base, (int)(base + 1), (int)(base + 2)});
                    triVerts.push_back(*q[q.size() - 3]);
                    triVerts.push_back(*q[q.size() - 2]);
                    triVerts.push_back(*q[q.size() - 1]);
                }
                q.erase(q.begin(), q.end() - 2);
            }
        }
    }
    else if (type == 3)
    {
        for (size_t i = 0; i + 2 < verts.size(); i += 3)
        {
            outTris.push_back({(int)i, (int)i + 1, (int)i + 2});
            triVerts.push_back(verts[i]);
            triVerts.push_back(verts[i + 1]);
            triVerts.push_back(verts[i + 2]);
        }
    }
    else if (type == 5 && !verts.empty())
    {
        std::vector<const Vert *> q{&verts[0]};
        for (size_t i = 1; i < verts.size(); ++i)
        {
            q.push_back(&verts[i]);
            if (q.size() == 3)
            {
                const size_t base = triVerts.size(); // vertex offset: the 3 verts pushed below land here
                outTris.push_back({(int)base, (int)(base + 1), (int)(base + 2)});
                triVerts.push_back(*q[0]);
                triVerts.push_back(*q[1]);
                triVerts.push_back(*q[2]);
                q.resize(1);
            }
            if (verts[i].adk)
                q.assign(1, &verts[i]);
        }
    }
}

// [tmp] item 7 A23: the world packets draw with ZTE method 2/3 (ctx.test bits
// 17-18; 0x507f5/0x587f4 dominant in the i38 bin) and the GS keeps per-pixel
// depth with z >= stored passing. HALOGEN_NR_Z=1 enables that test here with
// screen-linear interpolated z; off by default (painter order as before).
static bool g_zDepth = false;
static bool g_noBig = false;
static std::vector<float> *g_zbf = nullptr;

// Flat-shaded scanline fill, mapping B (screen x = buffer x / 2), i7_world.fill_tri.
void fillTri(uint32_t *px, std::vector<int32_t> *zb,
             const Vert &v0, const Vert &v1, const Vert &v2)
{
    // [tmp] round-2 item 4: per-pixel depth test so the persistent buffer keeps
    // the nearest surface per pixel like the GS; smaller signed z = nearer
    // (the larger-is-nearer reading rejected nearly every triangle, run i28).
    const int32_t ztri = (int32_t)((int64_t)v0.z + v1.z + v2.z) / 3;
    // [tmp] item 5a: mapping B halves x for the 640 screen; buffer coords keep x.
    // [tmp] item 7 A25: HALOGEN_NR_DIV2=1 halves x in scene mode too - the
    // scorer on scaled dumps says scene-buffer content sits at half the scale of
    // raw vertex xy (sx=0.5 scores 0.0414 vs 0.0100, holds on splits).
    static const double g_div2 = std::getenv("HALOGEN_NR_DIV2") ? 2.0 : 0.0;
    const double xs = (bufW() == 1280 && g_div2 == 0.0) ? 1.0 : 2.0;
    const double x0 = v0.x / xs, y0 = v0.y;
    const double x1 = v1.x / xs, y1 = v1.y;
    const double x2 = v2.x / xs, y2 = v2.y;
    int minx = (int)(std::min(x0, std::min(x1, x2)));
    int maxx = (int)(std::max(x0, std::max(x1, x2))) + 1;
    int miny = (int)(std::min(y0, std::min(y1, y2)));
    int maxy = (int)(std::max(y0, std::max(y1, y2))) + 1;
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx > bufW()) maxx = bufW();
    if (maxy > bufH()) maxy = bufH();
    if (maxx <= minx || maxy <= miny)
        return;
    const uint32_t col = ((uint32_t)v0.r) | ((uint32_t)v0.g << 8) | ((uint32_t)v0.b << 16);
    const double den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2);
    if (den == 0.0)
        return;
    for (int y = miny; y < maxy; ++y)
    {
        const double cy = y + 0.5;
        for (int x = minx; x < maxx; ++x)
        {
            const double cx = x + 0.5;
            const double w0 = ((y1 - y2) * (cx - x2) + (x2 - x1) * (cy - y2)) / den;
            const double w1 = ((y2 - y0) * (cx - x2) + (x0 - x2) * (cy - y2)) / den;
            const double w2 = 1.0 - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0)
                continue;
            // [tmp] round-2 item 4: depth DISABLED - flat per-triangle z was
            // noise in every convention tried (runs i28/i30/i32); the tree is
            // left in the A1 configuration: painter order + persistent buffer.
            // [tmp] item 7 A23: HALOGEN_NR_Z=1 re-enables depth per pixel with
            // interpolated z and the vendor's larger-is-nearer polarity.
            if (g_zDepth)
            {
                const size_t idx = (size_t)y * bufW() + x;
                const float zw = (float)(w0 * v0.z + w1 * v1.z + w2 * v2.z);
                if (zw < (*g_zbf)[idx])
                    continue;
                (*g_zbf)[idx] = zw;
            }
            px[y * (size_t)bufW() + x] = col | 0xFF000000u;
        }
    }
}

// --- minimal RGBA8 PNG writer (stored deflate; no deps in this target) ---
uint32_t crcTable[256];
struct CrcInit
{
    CrcInit()
    {
        for (uint32_t i = 0; i < 256; ++i)
        {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            crcTable[i] = c;
        }
    }
} g_crcInit;
uint32_t crc32Buf(const uint8_t *d, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i)
        c = crcTable[(c ^ d[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
void put32be(std::vector<uint8_t> &v, uint32_t x)
{
    v.push_back((uint8_t)(x >> 24));
    v.push_back((uint8_t)(x >> 16));
    v.push_back((uint8_t)(x >> 8));
    v.push_back((uint8_t)x);
}
void chunk(std::vector<uint8_t> &out, const char *type, const std::vector<uint8_t> &data)
{
    put32be(out, (uint32_t)data.size());
    const size_t head = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = head; i < out.size(); ++i)
        c = crcTable[(c ^ out[i]) & 0xFF] ^ (c >> 8);
    c ^= 0xFFFFFFFFu;
    put32be(out, c);
}

bool writePng(const char *path, const uint32_t *px)
{
    std::vector<uint8_t> raw;
    raw.reserve((size_t)(bufH() + 1) * bufW() * 4);
    for (int y = 0; y < bufH(); ++y)
    {
        raw.push_back(0);
        for (int x = 0; x < bufW(); ++x)
        {
            const uint32_t p = px[y * (size_t)bufW() + x];
            raw.push_back((uint8_t)(p & 0xFF));
            raw.push_back((uint8_t)((p >> 8) & 0xFF));
            raw.push_back((uint8_t)((p >> 16) & 0xFF));
            raw.push_back(0xFF);
        }
    }
    std::vector<uint8_t> idat;
    idat.push_back(0x78);
    idat.push_back(0x9C);
    size_t pos = 0;
    while (pos < raw.size())
    {
        const size_t n = std::min<size_t>(65535, raw.size() - pos);
        idat.push_back(pos + n >= raw.size() ? 1 : 0);
        idat.push_back((uint8_t)(n & 0xFF));
        idat.push_back((uint8_t)(n >> 8));
        idat.push_back((uint8_t)(~n & 0xFF));
        idat.push_back((uint8_t)((~n >> 8) & 0xFF));
        idat.insert(idat.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
    }
    uint32_t ad1 = 1, ad2 = 0;
    for (uint8_t b : raw)
    {
        ad1 += b;
        if (ad1 >= 65521)
            ad1 -= 65521;
        ad2 += ad1;
        if (ad2 >= 65521)
            ad2 -= 65521;
    }
    idat.push_back((uint8_t)(ad2 >> 8));
    idat.push_back((uint8_t)(ad2 & 0xFF));
    idat.push_back((uint8_t)(ad1 >> 8));
    idat.push_back((uint8_t)(ad1 & 0xFF));
    static const uint8_t kSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> png(kSig, kSig + 8);
    std::vector<uint8_t> ihdr;
    put32be(ihdr, (uint32_t)bufW());
    put32be(ihdr, (uint32_t)bufH());
    ihdr.push_back(8);
    ihdr.push_back(6);
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    chunk(png, "IHDR", ihdr);
    chunk(png, "IDAT", idat);
    std::vector<uint8_t> iend;
    chunk(png, "IEND", iend);
    FILE *f = fopen(path, "wb");
    if (!f)
        return false;
    fwrite(png.data(), 1, png.size(), f);
    fclose(f);
    // adler trailer belongs in IDAT's stream; append checksum to idat instead
    return true;
}
} // namespace

// [tmp] round 4 item 1 (2026-12-23): HALOGEN_NR_OFF=1 disables the whole
// observe-only rasteriser. It runs inside the GS transfer path and writes a PNG
// per frame, so it is host overhead that has nothing to do with what the
// engine-frame-rate gate measures; timing runs set it to get a clean rate.
bool rasterDisabled()
{
    static const bool off = std::getenv("HALOGEN_NR_OFF") != nullptr;
    return off;
}

void observeTransfer(const uint8_t *data, uint32_t sizeBytes, uint32_t frame,
                     uint32_t ofx, uint32_t ofy)
{
    if (rasterDisabled())
        return;
    // [tmp] round-2 item 7 (2026-12-21): world-only feed. The item-0 provenance
    // stamp (VU1 MSCAL startPC, gs_frontend.cpp global) marks the skinned
    // character pass at 0x210; item 6/7 draw the world without it.
    // [tmp] item 7 A2: HALOGEN_NR_ALL=1 drops the 0x210 world-only filter to
    // test whether content the GS scene shows (e.g. foreground decking) is in
    // packets the filter excludes.
    if (!std::getenv("HALOGEN_NR_ALL") && (g_tmpGsProvenance & 0xFFFFu) == 0x210u)
        return;
    std::lock_guard<std::mutex> lk(g_mtx);
    collect(data, sizeBytes, frame, ofx, ofy);
}

void setDir(const char *dir)
{
    g_dir = dir;
}

void endFrame(uint32_t frame, const char *dir)
{
    if (rasterDisabled())
        return;
    std::lock_guard<std::mutex> lk(g_mtx);
    auto it = g_byFrame.find(frame);
    if (it == g_byFrame.end())
        return;
    // [tmp] round-2 item 4: the native framebuffer PERSISTS across frames like
    // the GS's. The game streams world geometry in bursts and never clears the
    // scene buffer inside charcreate, so a per-frame reset showed single-stamp
    // fragments while the emulator's Present shows the accumulated frame.
    static std::vector<uint32_t> px((size_t)bufW() * bufH(), 0xFF000000u);
    static std::vector<int32_t> zb((size_t)bufW() * bufH(), INT32_MIN);
    // [tmp] item 7 A20: HALOGEN_NR_WINW=<hostframes> clears the persistent buffer
    // when the last accumulated stamp is older, so the snapshot only carries the
    // recent camera states. KEPT per rule 3b (A20 splits 0.0082/0.0130 vs baseline
    // 0.0069/0.0070): removes stale px that can never match the live scene.
    // Default on at 400 host frames; HALOGEN_NR_WINW=0 disables.
    static uint32_t winW = 400;
    static bool winWInit = false;
    static uint32_t bufFrom = 0;
    if (!winWInit)
    {
        winWInit = true;
        if (const char *e = std::getenv("HALOGEN_NR_WINW"))
            winW = static_cast<uint32_t>(std::atoi(e));
        g_zDepth = std::getenv("HALOGEN_NR_Z") != nullptr;
        g_noBig = std::getenv("HALOGEN_NR_NOBIG") != nullptr;
        bufFrom = frame;
    }
    static std::vector<float> zbf((size_t)bufW() * bufH(),
                                  -std::numeric_limits<float>::max());
    g_zbf = &zbf;
    if (winW != 0 && frame > bufFrom + winW)
    {
        std::fill(px.begin(), px.end(), 0xFF000000u);
        std::fill(zb.begin(), zb.end(), INT32_MIN);
        if (g_zDepth)
            std::fill(zbf.begin(), zbf.end(), -std::numeric_limits<float>::max());
        bufFrom = frame;
    }
    int npkt = 0, ntri = 0;
    std::vector<std::array<int, 3>> tris;
    std::vector<Vert> tv;
    for (const Pkt &p : it->second)
    {
        uint8_t type;
        std::vector<Vert> verts;
        if (!decode(p, &type, verts))
            continue;
        // [tmp] item 7 A24: HALOGEN_NR_NOBIG=1 skips packets whose decoded
        // vertex bbox exceeds the canvas by far (the 28% family that overdraws
        // the grey mass), to test whether the GS shows them at all.
        if (g_noBig && !verts.empty())
        {
            double mnx = verts[0].x, mxx = verts[0].x, mny = verts[0].y, mxy = verts[0].y;
            for (const Vert &v : verts)
            {
                mnx = std::min(mnx, v.x);
                mxx = std::max(mxx, v.x);
                mny = std::min(mny, v.y);
                mxy = std::max(mxy, v.y);
            }
            if (mxx - mnx > 900.0 && mxy - mny > 300.0)
                continue;
        }
        tris.clear();
        assemble(type, verts, tris, tv);
        for (const auto &t : tris)
        {
            // [tmp] round-2 item 7 A5: the alpha<32 skip is OFF. Run i35's
            // capture shows that under the 0x210 provenance filter only ~300
            // of ~36k charcreate world packets carry any alpha>=32 vertex, so
            // the skip left tris=0 on every frame (the green-field gframes).
            // The offline world render this feed must mirror (i00_prov.py)
            // applies no alpha test at all.
            // [tmp] round-2 item 7 A7: triangle-level skipa0 (all three verts
            // alpha==0), mirroring i06_gameframe.py --skipa0. The magenta
            // alpha-0 plane family is invisible to the GS but paints opaque
            // here; skipping those triangles scored 0.1234 vs 0.0853 offline
            // (both split ranges), scorer v2.
            if (tv[t[0]].a == 0 && tv[t[1]].a == 0 && tv[t[2]].a == 0)
                continue;
            fillTri(px.data(), &zb, tv[t[0]], tv[t[1]], tv[t[2]]);
            ++ntri;
        }
        ++npkt;
    }
    char path[512];
    const char *base = dir ? dir : (g_dir ? g_dir : "/tmp/nr");
    snprintf(path, sizeof(path), "%s/frame_%06d%s.png", base, frame,
             bufW() == 1280 ? "_S" : "");
    if (writePng(path, px.data()))
        fprintf(stderr, "[tmp] NRRAST f=%u pkts=%d tris=%d -> %s\n", frame, npkt, ntri, path);
    // [tmp] round-2 item 7 (2026-12-21): one PNG per GAME frame of the same
    // persistent buffer. The game starts ~1 engineFrameStart every ~11 host
    // frames; RCC2 column 0 is the FrameStart count per host row, so the
    // cumulative sum up to this stamp is the game-frame index. Snapshot when it
    // changes: that PNG is "one game frame" of the world-only accumulation.
    static int lastGi = -1;
    {
        const uint32_t n = Rcc2CountN(), lo = Rcc2FrameLo(), span = Rcc2FrameSpan();
        if (n > 0 && frame >= lo && frame < lo + span)
        {
            uint32_t gi = 0;
            for (uint32_t f = lo; f < frame; ++f)
                gi += Rcc2Frames()[(size_t)(f - lo) * (size_t)n];
            if ((int)gi != lastGi)
            {
                lastGi = (int)gi;
                snprintf(path, sizeof(path), "%s/gframe_%06d.png", base, gi);
                if (writePng(path, px.data()))
                    fprintf(stderr, "[tmp] NRGF g=%u hostf=%u -> %s\n", gi, frame, path);
            }
        }
    }
    g_byFrame.erase(it);
}
} // namespace halogen::native_raster
