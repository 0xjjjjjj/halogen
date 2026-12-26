// CPU raster of a draw list: ed_raster meshes.bin frame.edf out [scene.ppm] [kx cx cy]
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

struct Vertex { uint32_t pos; uint16_t u, v; };
struct Mesh
{
    uint32_t key, qwc, check, offsetMode;
    std::vector<int16_t> pos;
    std::vector<int8_t> nrm;
    std::vector<Vertex> verts;
    std::vector<uint32_t> tris;
};
struct Item // must match engine_draw.cpp
{
    uint32_t kind, packet, qwc, record, flags, texture, list, cellWord, texOffset, nrows, nad, mscals;
    int32_t row[4];
    float m[6][4];
    uint8_t reg[8];
    uint64_t val[8];
};

static bool readMeshes(const char *path, std::unordered_map<uint32_t, Mesh> &out)
{
    FILE *f = std::fopen(path, "rb");
    if (!f) return false;
    uint32_t h[8];
    while (std::fread(h, sizeof(h), 1, f) == 1 && h[0] == 0x314D4445u)
    {
        Mesh m{h[1], h[2], h[3], h[4], {}, {}, {}, {}};
        m.pos.resize(h[5] * 3u); m.nrm.resize(h[5] * 3u); m.verts.resize(h[6]); m.tris.resize(h[7] * 3u);
        bool ok = std::fread(m.pos.data(), 2, m.pos.size(), f) == m.pos.size();
        ok &= std::fread(m.nrm.data(), 1, m.nrm.size(), f) == m.nrm.size();
        ok &= std::fread(m.verts.data(), sizeof(Vertex), m.verts.size(), f) == m.verts.size();
        ok &= std::fread(m.tris.data(), 4, m.tris.size(), f) == m.tris.size();
        if (!ok) break;
        out[m.key] = std::move(m);
    }
    std::fclose(f);
    return true;
}

static bool readPpm(const char *path, int &w, int &h, std::vector<uint8_t> &rgb)
{
    FILE *f = std::fopen(path, "rb");
    if (!f) return false;
    int maxv = 0;
    if (std::fscanf(f, "P6 %d %d %d", &w, &h, &maxv) != 3) { std::fclose(f); return false; }
    std::fgetc(f);
    rgb.resize(static_cast<size_t>(w) * h * 3);
    const bool ok = std::fread(rgb.data(), 1, rgb.size(), f) == rgb.size();
    std::fclose(f);
    return ok;
}

static void writePpm(const std::string &path, int w, int h, const std::vector<uint8_t> &rgb)
{
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
}

struct SV { float x, y, iw, u, v, shade; };

int main(int argc, char **argv)
{
    if (argc < 4) { std::fprintf(stderr, "usage: ed_raster meshes.bin frame.edf out [scene.ppm] [kx cx cy]\n"); return 1; }
    std::unordered_map<uint32_t, Mesh> meshes;
    if (!readMeshes(argv[1], meshes)) { std::fprintf(stderr, "no meshes\n"); return 1; }
    FILE *f = std::fopen(argv[2], "rb");
    uint32_t hdr[4];
    if (!f || std::fread(hdr, sizeof(hdr), 1, f) != 1 || hdr[3] != sizeof(Item)) { std::fprintf(stderr, "bad edf\n"); return 1; }
    std::vector<Item> items(hdr[2]);
    if (std::fread(items.data(), sizeof(Item), items.size(), f) != items.size()) return 1;
    std::fclose(f);
    int W = 1280, H = 447;
    std::vector<uint8_t> scene;
    const bool haveScene = argc > 4 && readPpm(argv[4], W, H, scene);
    // window x = kx * s + cx, s = clip.x / clip.w (the VU adds 2048 with its 12.4 float-bias trick)
    const float kx = argc > 7 ? std::atof(argv[5]) : 1.0f;
    const float cx = argc > 7 ? std::atof(argv[6]) : W / 2.0f, cy = argc > 7 ? std::atof(argv[7]) : H / 2.0f;
    std::vector<uint8_t> img(static_cast<size_t>(W) * H * 3, 0);
    std::vector<float> depth(static_cast<size_t>(W) * H, 0.0f);
    std::vector<uint8_t> edge(static_cast<size_t>(W) * H, 0);
    float sxMin = 1e9f, sxMax = -1e9f, syMin = 1e9f, syMax = -1e9f;
    uint64_t drawn = 0, behind = 0, missing = 0;
    for (const Item &it : items)
    {
        auto mi = meshes.find(it.packet);
        if (mi == meshes.end() || it.nrows < 4) { ++missing; continue; }
        const Mesh &m = mi->second;
        std::vector<SV> sv(m.verts.size());
        std::vector<uint8_t> ok(m.verts.size(), 0);
        for (size_t i = 0; i < m.verts.size(); ++i)
        {
            const uint32_t p = m.verts[i].pos;
            float x = m.pos[p * 3], y = m.pos[p * 3 + 1], z = m.pos[p * 3 + 2];
            if (m.offsetMode == 1) { x += it.row[0]; y += it.row[1]; z += it.row[2]; }
            x /= 16.0f; y /= 16.0f; z /= 16.0f;
            float c[4];
            for (int k = 0; k < 4; ++k) c[k] = it.m[0][k] * x + it.m[1][k] * y + it.m[2][k] * z + it.m[3][k];
            if (c[3] <= 1e-6f) continue;
            const float sx = c[0] / c[3], sy = c[1] / c[3];
            sxMin = std::fmin(sxMin, sx); sxMax = std::fmax(sxMax, sx);
            syMin = std::fmin(syMin, sy); syMax = std::fmax(syMax, sy);
            const float n0 = m.nrm[p * 3], n1 = m.nrm[p * 3 + 1], n2 = m.nrm[p * 3 + 2];
            const float nl = std::sqrt(n0 * n0 + n1 * n1 + n2 * n2) + 1e-6f;
            const float shade = 0.45f + 0.55f * std::fabs((0.3f * n0 + 0.4f * n1 + 0.87f * n2) / nl);
            sv[i] = {kx * sx + cx, sy + cy, 1.0f / c[3], m.verts[i].u / 16.0f, m.verts[i].v / 16.0f, shade};
            ok[i] = 1;
        }
        for (size_t t = 0; t + 2 < m.tris.size(); t += 3)
        {
            const uint32_t a = m.tris[t], b = m.tris[t + 1], cc = m.tris[t + 2];
            if (!ok[a] || !ok[b] || !ok[cc]) { ++behind; continue; }
            const SV &A = sv[a], &B = sv[b], &C = sv[cc];
            const float area = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
            if (std::fabs(area) < 1e-6f) continue;
            const int x0 = std::max(0, (int)std::floor(std::fmin(A.x, std::fmin(B.x, C.x))));
            const int x1 = std::min(W - 1, (int)std::ceil(std::fmax(A.x, std::fmax(B.x, C.x))));
            const int y0 = std::max(0, (int)std::floor(std::fmin(A.y, std::fmin(B.y, C.y))));
            const int y1 = std::min(H - 1, (int)std::ceil(std::fmax(A.y, std::fmax(B.y, C.y))));
            if (x1 - x0 > 4 * W || y1 - y0 > 4 * H) continue;
            ++drawn;
            const float len = std::sqrt(std::fabs(area));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const float px = x + 0.5f, py = y + 0.5f;
                    const float w0 = ((B.x - px) * (C.y - py) - (B.y - py) * (C.x - px)) / area;
                    const float w1 = ((C.x - px) * (A.y - py) - (C.y - py) * (A.x - px)) / area;
                    const float w2 = 1.0f - w0 - w1;
                    if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                    const float iw = w0 * A.iw + w1 * B.iw + w2 * C.iw;
                    const size_t o = static_cast<size_t>(y) * W + x;
                    if (iw <= depth[o]) continue;
                    depth[o] = iw;
                    const float u = (w0 * A.u * A.iw + w1 * B.u * B.iw + w2 * C.u * C.iw) / iw;
                    const float v = (w0 * A.v * A.iw + w1 * B.v * B.iw + w2 * C.v * C.iw) / iw;
                    const float s = w0 * A.shade + w1 * B.shade + w2 * C.shade;
                    const int cu = static_cast<int>(std::floor(u / 16.0f)), cv = static_cast<int>(std::floor(v / 16.0f));
                    const float base = ((cu + cv) & 1) ? 200.0f : 120.0f;
                    img[o * 3] = static_cast<uint8_t>(std::fmin(255.0f, base * s));
                    img[o * 3 + 1] = static_cast<uint8_t>(std::fmin(255.0f, (base * 0.8f + 40.0f * (it.flags >> 9 & 1)) * s));
                    img[o * 3 + 2] = static_cast<uint8_t>(std::fmin(255.0f, base * 0.6f * s));
                    edge[o] = std::fmin(w0, std::fmin(w1, w2)) * len < 0.6f ? 1 : 0;
                }
        }
    }
    std::fprintf(stderr, "items=%zu drawn=%llu behind=%llu missing=%llu s.x %.1f..%.1f s.y %.1f..%.1f\n", items.size(),
                 (unsigned long long)drawn, (unsigned long long)behind, (unsigned long long)missing, sxMin, sxMax, syMin, syMax);
    const std::string prefix = argv[3];
    writePpm(prefix + "_ed.ppm", W, H, img);
    if (!haveScene) return 0;
    std::vector<uint8_t> ov = scene; // our triangle edges in green over the exact path's scene buffer
    for (size_t o = 0; o < edge.size(); ++o)
        if (edge[o]) { ov[o * 3] = 0; ov[o * 3 + 1] = 255; ov[o * 3 + 2] = 0; }
    writePpm(prefix + "_overlay.ppm", W, H, ov);
    auto lum = [&](int x, int y) {
        const size_t o = (static_cast<size_t>(y) * W + x) * 3;
        return 0.3f * scene[o] + 0.59f * scene[o + 1] + 0.11f * scene[o + 2];
    };
    auto score = [&](int dx, int dy) { // mean scene gradient under our edge pixels, shifted by dx,dy
        double sum = 0; uint64_t n = 0;
        for (int y = 1; y < H - 1; ++y)
            for (int x = 1; x < W - 1; ++x)
            {
                if (!edge[static_cast<size_t>(y) * W + x]) continue;
                const int sx = x + dx, sy = y + dy;
                if (sx < 1 || sy < 1 || sx >= W - 1 || sy >= H - 1) continue;
                sum += std::fabs(lum(sx + 1, sy) - lum(sx - 1, sy)) + std::fabs(lum(sx, sy + 1) - lum(sx, sy - 1));
                ++n;
            }
        return n ? sum / n : 0.0;
    };
    double best = 0; int bx = 0, by = 0;
    for (int dy = -12; dy <= 12; dy += 2)
        for (int dx = -24; dx <= 24; dx += 2)
        {
            const double s = score(dx, dy);
            if (s > best) { best = s; bx = dx; by = dy; }
        }
    std::fprintf(stderr, "edge gradient: at 0,0 %.2f, best %.2f at %d,%d, shifted 16,8 %.2f\n", score(0, 0), best, bx, by,
                 score(16, 8));
    return 0;
}
