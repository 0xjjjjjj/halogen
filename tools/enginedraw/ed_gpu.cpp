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
