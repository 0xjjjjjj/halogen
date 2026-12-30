// GpuFrame to and from a file ("GPF1"): one handed-over frame with all of its meshes, for ed_gpu.
#pragma once
#include "engine_draw.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace enginedraw
{
namespace gpf
{
    template <typename T> inline void putVec(FILE *f, const std::vector<T> &v)
    {
        const uint32_t n = static_cast<uint32_t>(v.size());
        std::fwrite(&n, 4, 1, f);
        if (n) std::fwrite(v.data(), sizeof(T), n, f);
    }
    template <typename T> inline bool getVec(FILE *f, std::vector<T> &v)
    {
        uint32_t n = 0;
        if (std::fread(&n, 4, 1, f) != 1 || n > (1u << 28)) return false;
        v.resize(n);
        return !n || std::fread(v.data(), sizeof(T), n, f) == n;
    }

    inline bool write(const char *path, const GpuFrame &g)
    {
        FILE *f = std::fopen(path, "wb");
        if (!f) return false;
        const uint32_t hdr[4] = {0x31465047u, static_cast<uint32_t>(sizeof(GpuFrame::Draw)),
                                 static_cast<uint32_t>(sizeof(GpuFrame::FxVertex)),
                                 static_cast<uint32_t>(sizeof(engine2d::Prim))}; // [3]: HUD prims follow
        std::fwrite(hdr, sizeof(hdr), 1, f);
        std::fwrite(&g.frame, 8, 1, f);
        std::fwrite(&g.ofx, 4, 1, f);
        std::fwrite(&g.ofy, 4, 1, f);
        std::fwrite(g.scissor, 2, 4, f);
        std::fwrite(&g.fbp, 4, 1, f);
        std::fwrite(&g.fbw, 4, 1, f);
        const uint32_t nm = static_cast<uint32_t>(g.meshes.size());
        std::fwrite(&nm, 4, 1, f);
        for (const GpuFrame::MeshData &m : g.meshes)
        {
            std::fwrite(&m.key, 8, 1, f);
            std::fwrite(&m.gen, 4, 1, f);
            std::fwrite(&m.stride, 4, 1, f);
            putVec(f, m.vtx);
            putVec(f, m.idx);
        }
        putVec(f, g.draws);
        putVec(f, g.palette);
        putVec(f, g.fx);
        putVec(f, g.fxBatches);
        const uint32_t nt = static_cast<uint32_t>(g.textures.size()); // HALOGEN_GPU_DRAW_TEX images
        std::fwrite(&nt, 4, 1, f);
        for (const enginetex::TexImage &t : g.textures)
        {
            std::fwrite(&t.id, 8, 1, f);
            std::fwrite(&t.w, 4, 1, f);
            std::fwrite(&t.h, 4, 1, f);
            putVec(f, t.rgba);
        }
        const uint32_t hud[3] = {g.hud.fbp, g.hud.width, g.hud.height};
        std::fwrite(hud, sizeof(hud), 1, f);
        putVec(f, g.hud.prims);
        putVec(f, g.colors); // vertex colours (Draw::colBase)
        std::fwrite(&g.hud.clear, 4, 1, f); // the game's clear colour (older files end before it)
        std::fwrite(&g.hud.post, 4, 1, f);  // and the display copy's colour scale
        putVec(f, g.fxTex);                 // fx textures and the Z mapping (older files end before)
        std::fwrite(&g.zA, 4, 1, f);
        std::fwrite(&g.zB, 4, 1, f);
        putVec(f, g.envDraws); // 0x220 env pass (older files end before)
        putVec(f, g.envUv);
        putVec(f, g.hud.grabs); // heat-shimmer copies and their prims (older files end before)
        putVec(f, g.hud.distort);
        putVec(f, g.hud.sprites3d); // EE-built z-tested sprites (older files end before)
        putVec(f, g.hud.scratch); // blob shadow targets, their prims and draws (older files end before)
        putVec(f, g.hud.scratchPrims);
        putVec(f, g.hud.scratchDraws);
        putVec(f, g.hud.scratchOf);
        std::fclose(f);
        return true;
    }

    inline bool read(const char *path, GpuFrame &g)
    {
        FILE *f = std::fopen(path, "rb");
        if (!f) return false;
        uint32_t hdr[4], nm = 0;
        // hdr[1]: Draw size; files from before the vertex colours (8 bytes shorter) still read
        const size_t oldDraw = sizeof(GpuFrame::Draw) - 8u;
        bool ok = std::fread(hdr, sizeof(hdr), 1, f) == 1 && hdr[0] == 0x31465047u &&
                  (hdr[1] == sizeof(GpuFrame::Draw) || hdr[1] == oldDraw) && hdr[2] == sizeof(GpuFrame::FxVertex);
        ok = ok && std::fread(&g.frame, 8, 1, f) == 1 && std::fread(&g.ofx, 4, 1, f) == 1 &&
             std::fread(&g.ofy, 4, 1, f) == 1 && std::fread(g.scissor, 2, 4, f) == 4 &&
             std::fread(&g.fbp, 4, 1, f) == 1 && std::fread(&g.fbw, 4, 1, f) == 1 && std::fread(&nm, 4, 1, f) == 1;
        for (uint32_t i = 0; ok && i < nm; ++i)
        {
            GpuFrame::MeshData m;
            ok = std::fread(&m.key, 8, 1, f) == 1 && std::fread(&m.gen, 4, 1, f) == 1 &&
                 std::fread(&m.stride, 4, 1, f) == 1 && getVec(f, m.vtx) && getVec(f, m.idx);
            g.meshes.push_back(std::move(m));
        }
        if (ok && hdr[1] == oldDraw)
        {
            std::vector<uint8_t> raw;
            uint32_t n = 0;
            ok = std::fread(&n, 4, 1, f) == 1 && n < (1u << 24);
            raw.resize(size_t(n) * oldDraw);
            ok = ok && (!n || std::fread(raw.data(), oldDraw, n, f) == n);
            g.draws.assign(n, GpuFrame::Draw{});
            for (uint32_t i = 0; ok && i < n; ++i) std::memcpy(&g.draws[i], raw.data() + i * oldDraw, oldDraw);
        }
        else ok = ok && getVec(f, g.draws);
        ok = ok && getVec(f, g.palette) && getVec(f, g.fx) && getVec(f, g.fxBatches);
        uint32_t nt = 0;
        ok = ok && std::fread(&nt, 4, 1, f) == 1;
        for (uint32_t i = 0; ok && i < nt; ++i)
        {
            enginetex::TexImage t;
            ok = std::fread(&t.id, 8, 1, f) == 1 && std::fread(&t.w, 4, 1, f) == 1 &&
                 std::fread(&t.h, 4, 1, f) == 1 && getVec(f, t.rgba);
            g.textures.push_back(std::move(t));
        }
        uint32_t hud[3] = {};
        if (ok && hdr[3] == sizeof(engine2d::Prim) && std::fread(hud, sizeof(hud), 1, f) == 1 && getVec(f, g.hud.prims))
        { // files without the HUD (hdr[3] = 0) end after the textures
            g.hud.fbp = hud[0];
            g.hud.width = hud[1];
            g.hud.height = hud[2];
            if (!getVec(f, g.colors)) g.colors.clear();
            else if (std::fread(&g.hud.clear, 4, 1, f) != 1 || std::fread(&g.hud.post, 4, 1, f) != 1)
                g.hud.clear = g.hud.post = 0;
            else if (!getVec(f, g.fxTex) || std::fread(&g.zA, 4, 1, f) != 1 || std::fread(&g.zB, 4, 1, f) != 1)
            {
                g.fxTex.clear();
                g.zA = g.zB = 0.0f;
            }
            else if (!getVec(f, g.envDraws) || !getVec(f, g.envUv))
            {
                g.envDraws.clear();
                g.envUv.clear();
            }
            else if (!getVec(f, g.hud.grabs) || !getVec(f, g.hud.distort))
            {
                g.hud.grabs.clear();
                g.hud.distort.clear();
            }
            else if (!getVec(f, g.hud.sprites3d)) g.hud.sprites3d.clear();
            else if (!getVec(f, g.hud.scratch) || !getVec(f, g.hud.scratchPrims) || !getVec(f, g.hud.scratchDraws) ||
                     !getVec(f, g.hud.scratchOf) || g.hud.scratchOf.size() != g.hud.scratchDraws.size())
            {
                g.hud.scratch.clear();
                g.hud.scratchPrims.clear();
                g.hud.scratchDraws.clear();
                g.hud.scratchOf.clear();
            }
        }
        std::fclose(f);
        return ok;
    }
}
}
