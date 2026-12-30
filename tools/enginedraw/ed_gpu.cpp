// HALOGEN_GPU_DRAW renderer, offline: ed_gpu meshes.bin frame.edf out.ppm [WxH] | ed_gpu f.gpf out.ppm [WxH]
#include "context.hpp"
#include "device.hpp"
#include "gpu_draw.h"
#include "gpu_frame_io.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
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

bool readMeshes(const char *path, std::unordered_map<uint64_t, Mesh> &out)
{
    FILE *f = std::fopen(path, "rb");
    if (!f) return false;
    uint32_t h[8];
    while (std::fread(h, sizeof(h), 1, f) == 1 && h[0] == 0x314D4445u)
    {
        Mesh m{h[1], h[2], h[3], h[4], {}, {}, {}, {}};
        m.pos.resize(h[5] * 3u);
        m.nrm.resize(h[5] * 3u);
        m.verts.resize(h[6]);
        m.tris.resize(h[7] * 3u);
        bool ok = std::fread(m.pos.data(), 2, m.pos.size(), f) == m.pos.size();
        ok &= std::fread(m.nrm.data(), 1, m.nrm.size(), f) == m.nrm.size();
        ok &= std::fread(m.verts.data(), sizeof(Vertex), m.verts.size(), f) == m.verts.size();
        ok &= std::fread(m.tris.data(), 4, m.tris.size(), f) == m.tris.size();
        if (!ok) break;
        out[(uint64_t(m.qwc) << 32) | m.key] = std::move(m);
    }
    std::fclose(f);
    return true;
}

// Same packing as enginedraw::captureGpu: each mesh once, draws refer to it by key.
void build(const std::unordered_map<uint64_t, Mesh> &meshes, const std::vector<Item> &items,
           enginedraw::GpuFrame &f)
{
    std::unordered_map<uint64_t, bool> sent;
    for (const Item &it : items)
    {
        if (it.kind != 1u || it.nrows < 4u || !it.qwc) continue;
        const uint64_t key = (uint64_t(it.qwc) << 32) | it.packet;
        auto mi = meshes.find(key);
        if (mi == meshes.end() || mi->second.tris.empty()) continue;
        const Mesh &m = mi->second;
        if (!sent[key])
        {
            sent[key] = true;
            enginedraw::GpuFrame::MeshData md;
            md.key = key;
            md.gen = 1;
            for (const Vertex &v : m.verts)
            {
                for (int c = 0; c < 3; ++c) md.vtx.push_back(float(m.pos[v.pos * 3u + c]));
                for (int c = 0; c < 3; ++c) md.vtx.push_back(float(m.nrm[v.pos * 3u + c]));
                md.vtx.push_back(v.u / 16.0f);
                md.vtx.push_back(v.v / 16.0f);
            }
            md.idx = m.tris;
            f.meshes.push_back(std::move(md));
        }
        enginedraw::GpuFrame::Draw d{};
        std::memcpy(d.m, it.m, sizeof(d.m));
        for (int c = 0; c < 3; ++c) d.row[c] = m.offsetMode == 1u ? float(it.row[c]) : 0.0f;
        d.mesh = key;
        d.gen = 1;
        d.flags = it.flags;
        f.draws.push_back(d);
    }
}
}

int main(int argc, char **argv)
{
    const size_t al = argc > 1 ? std::strlen(argv[1]) : 0;
    const bool gpf = al > 4 && std::strcmp(argv[1] + al - 4, ".gpf") == 0; // HALOGEN_GPU_DRAW_DUMP file
    if (argc < (gpf ? 3 : 4))
    {
        std::fprintf(stderr, "usage: ed_gpu meshes.bin frame.edf out.ppm [WxH] | ed_gpu f.gpf out.ppm [WxH]\n");
        return 1;
    }
    enginedraw::GpuFrame frame;
    uint32_t hdr[4] = {};
    if (gpf)
    {
        if (!enginedraw::gpf::read(argv[1], frame)) { std::fprintf(stderr, "bad gpf\n"); return 1; }
        hdr[1] = uint32_t(frame.frame);
    }
    else
    {
        std::unordered_map<uint64_t, Mesh> meshes;
        if (!readMeshes(argv[1], meshes)) return 1;
        FILE *f = std::fopen(argv[2], "rb");
        if (!f || std::fread(hdr, sizeof(hdr), 1, f) != 1 || hdr[3] != sizeof(Item))
        {
            std::fprintf(stderr, "bad edf\n");
            return 1;
        }
        std::vector<Item> items(hdr[2]);
        const bool okItems = std::fread(items.data(), sizeof(Item), items.size(), f) == items.size();
        std::fclose(f);
        if (!okItems) return 1;
        frame.frame = hdr[1];
        build(meshes, items, frame);
        // HUD primitives of the same engine frame (engine_2d dump next to the .edf), if present
        std::string hudPath = argv[2];
        if (size_t at = hudPath.rfind("frame_"); at != std::string::npos)
        {
            hudPath.replace(at, 6, "hud_");
            hudPath.replace(hudPath.size() - 4, 4, ".bin");
            if (FILE *hf = std::fopen(hudPath.c_str(), "rb"))
            {
                uint32_t hh[4];
                if (std::fread(hh, sizeof(hh), 1, hf) == 1 && hh[3] == sizeof(engine2d::Prim))
                {
                    std::vector<engine2d::Prim> all(hh[2]);
                    if (std::fread(all.data(), sizeof(engine2d::Prim), all.size(), hf) == all.size())
                        engine2d::classify(all, frame.hud);
                }
                std::fclose(hf);
            }
        }
    }

    if (std::getenv("HALOGEN_ED_LIST"))
    { // one line per draw: mesh, triangles, texture, GS state, share of texels passing the alpha test
        std::unordered_map<uint64_t, size_t> tris;
        for (const auto &m : frame.meshes) tris[m.key] = m.idx.size() / 3u;
        std::unordered_map<uint64_t, const enginetex::TexImage *> tex;
        for (const auto &t : frame.textures) tex[t.id] = &t;
        for (size_t i = 0; i < frame.draws.size(); ++i)
        {
            const auto &d = frame.draws[i];
            const uint32_t atst = uint32_t(d.tex.test >> 1) & 0x7u, aref = uint32_t(d.tex.test >> 4) & 0xFFu;
            double pass = -1.0;
            if (auto it = tex.find(d.tex.texId); it != tex.end() && !it->second->rgba.empty())
            {
                size_t n = 0;
                for (uint32_t c : it->second->rgba)
                {
                    const uint32_t a = c >> 24;
                    const bool ok[8] = {false, true, a < aref, a <= aref, a == aref, a >= aref, a > aref, a != aref};
                    n += (d.tex.test & 1u) ? ok[atst] : true;
                }
                pass = double(n) / double(it->second->rgba.size());
            }
            double ta = 0, va = 0; // mean texel alpha, mean vertex alpha (GS scale, 128 = 1.0)
            if (auto it = tex.find(d.tex.texId); it != tex.end() && !it->second->rgba.empty())
            {
                for (uint32_t c : it->second->rgba) ta += c >> 24;
                ta /= double(it->second->rgba.size());
            }
            size_t nv = 0;
            for (const auto &m : frame.meshes)
                if (m.key == d.mesh) nv = m.vtx.size() / m.stride;
            for (size_t v = 0; v < nv && (d.colBase + v) * 4u + 3u < frame.colors.size(); ++v)
                va += frame.colors[(d.colBase + v) * 4u + 3u];
            if (nv) va /= double(nv);
            std::printf("draw %zu ta=%.1f va=%.1f lit=%u mesh=%llx skin=%u tris=%zu tex=%llx %ux%u tbp=%llu psm=%llx test=%llx atst=%u "
                        "aref=%u alpha=%llx prim=%x pass=%.3f\n", i, ta, va, d.lit, (unsigned long long)d.mesh, d.skinned,
                        tris.count(d.mesh) ? tris[d.mesh] : 0u, (unsigned long long)d.tex.texId, d.tex.w, d.tex.h,
                        (unsigned long long)(d.tex.tex0 & 0x3FFFu), (unsigned long long)((d.tex.tex0 >> 20) & 0x3Fu),
                        (unsigned long long)d.tex.test, atst, aref, (unsigned long long)d.tex.alpha, d.tex.prim, pass);
        }
    }
    if (std::getenv("HALOGEN_ED_LIST"))
        for (const auto &e : frame.envDraws)
            std::printf("env draw=%u tex=%llx %ux%u tbp=%llu psm=%llx test=%llx alpha=%llx prim=%x\n", e.draw,
                        (unsigned long long)e.tex.texId, e.tex.w, e.tex.h, (unsigned long long)(e.tex.tex0 & 0x3FFFu),
                        (unsigned long long)((e.tex.tex0 >> 20) & 0x3Fu), (unsigned long long)e.tex.test,
                        (unsigned long long)e.tex.alpha, e.tex.prim);
    if (const char *dir = std::getenv("HALOGEN_ED_TEXOUT"))
        for (const auto &t : frame.textures)
        { // each decoded texture as DIR/<id>.pam (RGBA, GS alpha doubled to 0-255)
            char path[512];
            std::snprintf(path, sizeof(path), "%s/%016llx.pam", dir, (unsigned long long)t.id);
            if (FILE *o = std::fopen(path, "wb"))
            {
                std::fprintf(o, "P7\nWIDTH %u\nHEIGHT %u\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", t.w, t.h);
                for (uint32_t c : t.rgba)
                {
                    const uint8_t px[4] = {uint8_t(c), uint8_t(c >> 8), uint8_t(c >> 16),
                                           uint8_t(std::min<uint32_t>((c >> 24) * 2u, 255u))};
                    std::fwrite(px, 1, 4, o);
                }
                std::fclose(o);
            }
        }
    if (const char *mk = std::getenv("HALOGEN_ED_MESH"))
    { // CPU skinning of one mesh as gpu_draw_skin.vert does: per draw, w <= 0 count and NDC bounds
        const uint64_t key = std::strtoull(mk, nullptr, 16);
        const enginedraw::GpuFrame::MeshData *md = nullptr;
        for (const auto &m : frame.meshes)
            if (m.key == key) md = &m;
        for (size_t i = 0; md && md->stride == 16 && i < frame.draws.size(); ++i)
        {
            const auto &d = frame.draws[i];
            if (d.mesh != key || !d.skinned) continue;
            const size_t nv = md->vtx.size() / 16u;
            size_t bad = 0, oob = 0;
            float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
            for (size_t v = 0; v < nv; ++v)
            {
                const float *x = &md->vtx[v * 16u];
                float c[4] = {};
                for (int k = 0; k < 4; ++k)
                {
                    const float wk = x[12] < 0.0f ? (k == 0 ? 1.0f : 0.0f) : x[12 + k] * d.palScale;
                    if (wk == 0.0f) continue;
                    const long b = long(d.palBase) + long(x[8 + k]);
                    if (b < 0 || size_t(b + 4) * 4u > frame.palette.size()) { ++oob; continue; }
                    const float *r = &frame.palette[size_t(b) * 4u];
                    for (int j = 0; j < 4; ++j)
                        c[j] += wk * (r[j] * x[0] / 16.0f + r[4 + j] * x[1] / 16.0f + r[8 + j] * x[2] / 16.0f + r[12 + j]);
                }
                if (c[3] <= 0.0f) { ++bad; continue; }
                for (int j = 0; j < 2; ++j) lo[j] = std::min(lo[j], c[j] / c[3]), hi[j] = std::max(hi[j], c[j] / c[3]);
            }
            std::printf("mesh %llx draw %zu verts=%zu w<=0=%zu oob=%zu palBase=%d scale=%g x %.1f..%.1f y %.1f..%.1f\n",
                        (unsigned long long)key, i, nv, bad, oob, d.palBase, d.palScale, lo[0], hi[0], lo[1], hi[1]);
            for (size_t v = 0; v < nv && v < 8; ++v)
            {
                const float *x = &md->vtx[v * 16u];
                std::printf("  v%zu pos %g %g %g rows %g %g %g %g w %g %g %g %g\n", v, x[0], x[1], x[2], x[8], x[9], x[10],
                            x[11], x[12], x[13], x[14], x[15]);
            }
        }
    }
    std::fflush(stdout); // the Granite teardown at exit can crash and drop buffered lines
    if (const char *r = std::getenv("HALOGEN_ED_DRAWS"))
    { // keep only draws a-b (indices of the list above)
        size_t a = 0, b = 0;
        if (std::sscanf(r, "%zu-%zu", &a, &b) == 2 && a <= b && b < frame.draws.size())
            {
            frame.draws = std::vector<enginedraw::GpuFrame::Draw>(frame.draws.begin() + a, frame.draws.begin() + b + 1);
            frame.envDraws.clear(); // env passes index the full list
        }
    }
    gpudraw::Options opt = gpudraw::optionsFromEnv();
    const char *outPath = argv[gpf ? 2 : 3];
    if (argc > (gpf ? 3 : 4)) std::sscanf(argv[gpf ? 3 : 4], "%ux%u", &opt.width, &opt.height);
    if (gpf && opt.vtxCheck) gpudraw::vertexCheck(opt, frame);
    if (!Vulkan::Context::init_loader(nullptr)) return 1;
    Vulkan::Context ctx;
    ctx.set_num_thread_indices(1);
    if (!ctx.init_instance_and_device(nullptr, 0, nullptr, 0)) return 1;
    Vulkan::Device device;
    device.set_context(ctx);
    device.init_frame_contexts(2);
    gpudraw::MeshCache cache;
    cache.upload(device, frame);
    auto img = gpudraw::render(device, cache, frame, opt);
    std::vector<uint8_t> rgba;
    if (!img || !gpudraw::readback(device, *img, rgba)) return 1;
    FILE *o = std::fopen(outPath, "wb");
    if (!o) return 1;
    std::fprintf(o, "P6\n%u %u\n255\n", opt.width, opt.height);
    for (size_t i = 0; i < rgba.size(); i += 4) std::fwrite(&rgba[i], 1, 3, o);
    std::fclose(o);
    std::printf("ef=%u draws=%zu meshes=%zu textures=%zu hud=%zu %ux%u -> %s\n", hdr[1], frame.draws.size(),
                frame.meshes.size(), frame.textures.size(), frame.hud.prims.size(), opt.width, opt.height, outPath);
    device.wait_idle();
    return 0;
}
