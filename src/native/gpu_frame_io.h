// GpuFrame to and from a file (HALOGEN_GPU_DRAW_DUMP), so ed_gpu can render a live frame offline.
#pragma once
#include "engine_draw.h"

#include <cstdio>
#include <type_traits>

namespace gpuframeio
{
    template <class T> void put(FILE *f, const std::vector<T> &v)
    {
        const uint64_t n = v.size();
        std::fwrite(&n, 8, 1, f);
        if (n) std::fwrite(v.data(), sizeof(T), n, f);
    }
    template <class T> bool get(FILE *f, std::vector<T> &v)
    {
        uint64_t n = 0;
        if (std::fread(&n, 8, 1, f) != 1 || n > (1ull << 32)) return false;
        v.resize(n);
        return !n || std::fread(v.data(), sizeof(T), n, f) == n;
    }
    static_assert(std::is_trivially_copyable_v<enginedraw::GpuFrame::Draw>, "Draw is written raw");

    inline bool write(const char *path, const enginedraw::GpuFrame &g)
    {
        FILE *f = std::fopen(path, "wb");
        if (!f) return false;
        const uint32_t magic = 0x31465047u; // "GPF1"
        std::fwrite(&magic, 4, 1, f);
        std::fwrite(&g.frame, 8, 1, f);
        std::fwrite(&g.ofx, 4, 1, f);
        std::fwrite(&g.ofy, 4, 1, f);
        std::fwrite(g.scissor, 2, 4, f);
        std::fwrite(&g.fbp, 4, 1, f);
        std::fwrite(&g.fbw, 4, 1, f);
        const uint64_t nm = g.meshes.size();
        std::fwrite(&nm, 8, 1, f);
        for (const auto &m : g.meshes)
        {
            std::fwrite(&m.key, 8, 1, f);
            std::fwrite(&m.gen, 4, 1, f);
            std::fwrite(&m.stride, 4, 1, f);
            put(f, m.vtx);
            put(f, m.idx);
        }
        put(f, g.draws);
        put(f, g.palette);
        const uint64_t nt = g.textures.size();
        std::fwrite(&nt, 8, 1, f);
        for (const auto &t : g.textures)
        {
            std::fwrite(&t.id, 8, 1, f);
            std::fwrite(&t.w, 4, 1, f);
            std::fwrite(&t.h, 4, 1, f);
            put(f, t.rgba);
        }
        std::fclose(f);
        return true;
    }

    inline bool read(const char *path, enginedraw::GpuFrame &g)
    {
        FILE *f = std::fopen(path, "rb");
        if (!f) return false;
        uint32_t magic = 0;
        bool ok = std::fread(&magic, 4, 1, f) == 1 && magic == 0x31465047u;
        ok = ok && std::fread(&g.frame, 8, 1, f) == 1 && std::fread(&g.ofx, 4, 1, f) == 1;
        ok = ok && std::fread(&g.ofy, 4, 1, f) == 1 && std::fread(g.scissor, 2, 4, f) == 4;
        ok = ok && std::fread(&g.fbp, 4, 1, f) == 1 && std::fread(&g.fbw, 4, 1, f) == 1;
        uint64_t nm = 0;
        ok = ok && std::fread(&nm, 8, 1, f) == 1;
        for (uint64_t i = 0; ok && i < nm; ++i)
        {
            enginedraw::GpuFrame::MeshData m;
            ok = std::fread(&m.key, 8, 1, f) == 1 && std::fread(&m.gen, 4, 1, f) == 1 &&
                 std::fread(&m.stride, 4, 1, f) == 1 && get(f, m.vtx) && get(f, m.idx);
            g.meshes.push_back(std::move(m));
        }
        ok = ok && get(f, g.draws) && get(f, g.palette);
        uint64_t nt = 0;
        ok = ok && std::fread(&nt, 8, 1, f) == 1;
        for (uint64_t i = 0; ok && i < nt; ++i)
        {
            enginetex::TexImage t;
            ok = std::fread(&t.id, 8, 1, f) == 1 && std::fread(&t.w, 4, 1, f) == 1 && std::fread(&t.h, 4, 1, f) == 1 &&
                 get(f, t.rgba);
            g.textures.push_back(std::move(t));
        }
        std::fclose(f);
        return ok;
    }
}
