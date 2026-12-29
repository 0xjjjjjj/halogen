// HALOGEN_GPU_DRAW effects pass: GpuFrame::fx batches with the GS ALPHA / TEST / PRIM / TEX0 state mapped.
#include "gpu_draw.h"

#include "command_buffer.hpp"
#include "gpu_draw_fx_spv.h"
#include "image.hpp"
#include "shader.hpp"

#include <cstring>

using namespace Vulkan;

namespace gpudraw
{
void drawFx(Device &device, CommandBuffer &cmd, const MeshCache &cache, const enginedraw::GpuFrame &frame, float sx,
            float sy, float near, float offX, float offY)
{
    if (frame.fx.empty() || frame.fxBatches.empty()) return;
    auto white = cache.textures.find(0);
    if (white == cache.textures.end()) return;
    ResourceLayout vl{}, fl{};
    vl.input_mask = 0x7u;
    vl.output_mask = 0x3u;
    vl.push_constant_size = 64;
    fl.input_mask = 0x3u;
    fl.output_mask = 0x1u;
    fl.push_constant_size = 64;
    fl.sets[0].sampled_image_mask = 1u;
    fl.sets[0].fp_mask = 1u;
    fl.sets[0].meta[0].array_size = 1;
    Program *prog = device.request_program(kGpuDrawFxVert, sizeof(kGpuDrawFxVert), kGpuDrawFxFrag,
                                           sizeof(kGpuDrawFxFrag), &vl, &fl);
    if (!prog) return;
    using V = enginedraw::GpuFrame::FxVertex;
    cmd.set_program(prog);
    cmd.set_primitive_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    cmd.set_cull_mode(VK_CULL_MODE_NONE);
    void *dst = cmd.allocate_vertex_data(0, frame.fx.size() * sizeof(V), sizeof(V));
    std::memcpy(dst, frame.fx.data(), frame.fx.size() * sizeof(V));
    cmd.set_vertex_attrib(0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(V, x));
    cmd.set_vertex_attrib(1, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(V, rgba));
    cmd.set_vertex_attrib(2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(V, u));
    const bool depth = frame.zB != 0.0f;
    for (size_t i = 0; i < frame.fxBatches.size(); ++i)
    {
        const auto &b = frame.fxBatches[i];
        if (b.first + b.count > frame.fx.size()) continue;
        const bool abe = (b.prim >> 6) & 1u, tme = (b.prim >> 4) & 1u, fst = (b.prim >> 8) & 1u;
        const uint32_t A = b.alpha & 3u, B = (b.alpha >> 2) & 3u, C = (b.alpha >> 4) & 3u, D = (b.alpha >> 6) & 3u;
        const float fix = float((b.alpha >> 32) & 0xFFu) / 128.0f;
        const enginedraw::GpuFrame::FxTex *ft = i < frame.fxTex.size() ? &frame.fxTex[i] : nullptr;
        auto t = ft && tme && ft->texId ? cache.textures.find(ft->texId) : cache.textures.end();
        const bool textured = t != cache.textures.end();
        if (tme && !textured) continue; // no texture decoded: a flat quad would be wrong (white blobs)
        // GS ZTE / ZTST: 0 never, 1 always, 2 GEQUAL, 3 GREATER; ATE + AFAIL KEEP / ZB_ONLY discard on fail
        const uint32_t zte = (b.test >> 16) & 1u, ztst = (b.test >> 17) & 3u;
        const uint32_t ate = b.test & 1u, atst = (b.test >> 1) & 7u, afail = (b.test >> 12) & 3u;
        const bool zt = depth && zte && ztst >= 2u;
        struct { float a[4], b[4], c[4]; int32_t m[4]; } pc{{sx, sy, offX, offY}, {frame.zA, frame.zB, near, zt ? 1.0f : 0.0f},
                                                         {1.0f, 1.0f, -1.0f, -1.0f}, {0, int32_t(atst), 0, 0}};
        if (textured)
        {
            pc.c[0] = float(ft->w);
            pc.c[1] = float(ft->h);
            pc.m[0] = 1 | int32_t((ft->tex0 >> 34) & 1u) << 1 | int32_t((ft->tex0 >> 35) & 3u) << 2;
        }
        if (fst) pc.m[0] |= 16;
        if (abe && C == 2u) pc.c[2] = fix;
        if (ate && (afail == 0u || afail == 2u)) pc.c[3] = float((b.test >> 4) & 0xFFu) / 128.0f;
        const bool linear = textured && ((ft->tex1 >> 5) & 1u);
        const bool clampUV = textured && (ft->clamp & 3u) == 1u;
        cmd.set_texture(0, 0, (textured ? t : white)->second->get_view(),
                        linear ? (clampUV ? StockSampler::LinearClamp : StockSampler::LinearWrap)
                               : (clampUV ? StockSampler::NearestClamp : StockSampler::NearestWrap));
        cmd.set_blend_enable(abe);
        if (abe)
        { // (A - B) * C + D: lerp, additive, reverse-subtract; other forms fall back to lerp
            if (A == 0u && B == 2u && D == 1u) cmd.set_blend_factors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE);
            else if (A == 2u && B == 0u && D == 1u)
                cmd.set_blend_factors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE);
            else cmd.set_blend_factors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA);
            cmd.set_blend_op(A == 2u && B == 0u ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD);
        }
        // Z write only when nothing blends and the alpha test does not drop it (FB_ONLY: colour only)
        const bool zw = zt && !abe && !(ate && afail == 1u);
        cmd.set_depth_test(zt, zw);
        cmd.set_depth_compare(ztst == 2u ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_GREATER);
        cmd.push_constants(&pc, 0, sizeof(pc));
        cmd.draw(b.count, 1, b.first, 0);
    }
    cmd.set_blend_enable(false);
}
}
