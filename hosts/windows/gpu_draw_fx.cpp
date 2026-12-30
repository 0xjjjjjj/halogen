// HALOGEN_GPU_DRAW effects pass: GpuFrame::fx batches with the GS ALPHA / TEST / PRIM / TEX0 state mapped.
#include "gpu_draw.h"

#include "command_buffer.hpp"
#include "gpu_draw_fx_spv.h"
#include "image.hpp"
#include "shader.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace Vulkan;

namespace gpudraw
{
namespace
{
    Program *fxProgram(Device &device)
    {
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
        return device.request_program(kGpuDrawFxVert, sizeof(kGpuDrawFxVert), kGpuDrawFxFrag, sizeof(kGpuDrawFxFrag),
                                      &vl, &fl);
    }

    // GS ALPHA (A - B) * C + D as Vulkan blend: lerp, additive, reverse-subtract; others fall back to lerp
    void setGsBlend(CommandBuffer &cmd, uint64_t alpha)
    {
        const uint32_t A = alpha & 3u, B = (alpha >> 2) & 3u, D = (alpha >> 6) & 3u;
        if (A == 1u && B == 0u && D == 2u)
        { // (Cd - Cs) * C (blob shadows, ALPHA 0xa1); the shader outputs C as alpha
            cmd.set_blend_factors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_SRC_ALPHA);
            cmd.set_blend_op(VK_BLEND_OP_REVERSE_SUBTRACT);
            return;
        }
        if ((A == 0u && B == 2u && D == 1u) || (A == 2u && B == 0u && D == 1u))
            cmd.set_blend_factors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE);
        else cmd.set_blend_factors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA);
        cmd.set_blend_op(A == 2u && B == 0u ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD);
    }
}

ScratchAtlas drawScratch(Device &device, CommandBuffer &cmd, const MeshCache &cache, const enginedraw::GpuFrame &frame)
{
    ScratchAtlas at;
    const engine2d::Frame &h = frame.hud;
    auto white = cache.textures.find(0);
    if (h.scratch.empty() || h.scratchDraws.empty() || white == cache.textures.end()) return at;
    Program *prog = fxProgram(device);
    if (!prog) return at;
    // HALOGEN_GPU_DRAW_SHADOW_SCALE: atlas pixels per target pixel (default 2)
    static const uint32_t scale = [] {
        const char *v = std::getenv("HALOGEN_GPU_DRAW_SHADOW_SCALE");
        return v ? std::clamp(uint32_t(std::atoi(v)), 1u, 8u) : 2u;
    }();
    uint32_t side = 1;
    for (const auto &sc : h.scratch) side = std::max({side, sc.w, sc.h});
    at.cell = side * scale;
    at.grid = 1;
    while (at.grid * at.grid < h.scratch.size() && (at.grid + 1) * at.cell <= 4096u) ++at.grid;
    // One atlas kept across frames (grown when needed) instead of a new image per frame
    static ImageHandle keep;
    static bool fresh = true;
    const uint32_t need = at.grid * at.cell;
    if (!keep || keep->get_width() < need || keep->get_width() % at.cell)
    {
        const uint32_t dim = (std::max(need, 512u) + at.cell - 1u) / at.cell * at.cell;
        ImageCreateInfo ci = ImageCreateInfo::render_target(dim, dim, VK_FORMAT_R8G8B8A8_UNORM);
        ci.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
        ci.initial_layout = VK_IMAGE_LAYOUT_UNDEFINED;
        keep = device.create_image(ci);
        fresh = true;
    }
    if (!keep) return at;
    at.img = keep;
    at.grid = keep->get_width() / at.cell; // the shader maps tiles over the whole image
    cmd.image_barrier(*at.img, fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    fresh = false;
    using V = enginedraw::GpuFrame::FxVertex;
    std::vector<V> verts;
    struct Run { uint32_t first, count, prim, tile; };
    std::vector<Run> runs;
    auto vtx = [](const engine2d::Prim &p, const engine2d::Prim::V &pv) {
        V v{};
        v.x = pv.x;
        v.y = pv.y;
        v.q = p.fst ? 1.0f : pv.q;
        std::memcpy(v.rgba, pv.rgba, 4);
        v.u = p.fst ? pv.u / 16.0f : pv.s;
        v.v = p.fst ? pv.v / 16.0f : pv.t;
        return v;
    };
    const uint32_t tiles = std::min<uint32_t>(uint32_t(h.scratch.size()), at.grid * at.grid);
    for (uint32_t k = 0; k < tiles; ++k)
    {
        const auto &sc = h.scratch[k];
        for (uint32_t i = sc.first; i < sc.first + sc.count && i < h.scratchPrims.size(); ++i)
        {
            const engine2d::Prim &p = h.scratchPrims[i];
            if (p.tme && !cache.textures.count(p.texId)) continue;
            const uint32_t first = uint32_t(verts.size());
            if (p.type == 6u && p.nv >= 2u)
            { // sprite: corners from the two vertices, colour of the second
                V a = vtx(p, p.v[1]), b = a, c = a, d = a;
                const V o = vtx(p, p.v[0]);
                a.x = o.x; a.y = o.y; a.u = o.u; a.v = o.v;
                b.x = o.x; b.u = o.u;
                c.y = o.y; c.v = o.v;
                const V t[6] = {a, c, b, c, d, b};
                verts.insert(verts.end(), t, t + 6);
            }
            else if (p.nv == 3u && p.type >= 3u && p.type <= 5u)
                for (int j = 0; j < 3; ++j) verts.push_back(vtx(p, p.v[j]));
            else continue;
            const uint32_t n = uint32_t(verts.size()) - first;
            if (!runs.empty() && runs.back().tile == k)
            { // same state as the previous prim of this tile: one draw
                const engine2d::Prim &q = h.scratchPrims[runs.back().prim];
                if (q.tme == p.tme && q.texId == p.texId && q.abe == p.abe && q.alpha == p.alpha && q.test == p.test &&
                    q.tcc == p.tcc && q.tfx == p.tfx && q.fst == p.fst && q.clamp == p.clamp && q.tex1 == p.tex1)
                {
                    runs.back().count += n;
                    continue;
                }
            }
            runs.push_back({first, n, i, k});
        }
    }
    RenderPassInfo rp{};
    rp.num_color_attachments = 1;
    rp.color_attachments[0] = &at.img->get_view();
    rp.clear_attachments = 1;
    rp.store_attachments = 1;
    cmd.begin_render_pass(rp);
    if (!verts.empty())
    {
        cmd.set_program(prog);
        cmd.set_opaque_state();
        cmd.set_primitive_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
        cmd.set_cull_mode(VK_CULL_MODE_NONE);
        cmd.set_depth_test(false, false);
        void *dst = cmd.allocate_vertex_data(0, verts.size() * sizeof(V), sizeof(V));
        std::memcpy(dst, verts.data(), verts.size() * sizeof(V));
        cmd.set_vertex_attrib(0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(V, x));
        cmd.set_vertex_attrib(1, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(V, rgba));
        cmd.set_vertex_attrib(2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(V, u));
        for (const Run &r : runs)
        {
            const engine2d::Prim &p = h.scratchPrims[r.prim];
            const auto &sc = h.scratch[r.tile];
            const float x0 = float((r.tile % at.grid) * at.cell), y0 = float((r.tile / at.grid) * at.cell);
            cmd.set_viewport({x0, y0, float(at.cell), float(at.cell), 0.0f, 1.0f});
            cmd.set_scissor({{int32_t(x0), int32_t(y0)}, {at.cell, at.cell}});
            const uint32_t ate = p.test & 1u, atst = (p.test >> 1) & 7u, afail = (p.test >> 12) & 3u;
            const uint32_t C = (p.alpha >> 4) & 3u;
            const int32_t mode = p.tme ? 1 | int32_t(p.tcc & 1u) << 1 | int32_t(p.tfx & 3u) << 2 | (p.fst ? 16 : 0) : 0;
            struct { float a[4], b[4], c[4]; int32_t m[4]; } pc{{2.0f / float(std::max(sc.w, 1u)), 2.0f / float(std::max(sc.h, 1u)), -1.0f, -1.0f},
                                                             {0.0f, 0.0f, 0.0f, 0.0f},
                                                             {float(std::max(p.texW, 1u)), float(std::max(p.texH, 1u)), -1.0f, -1.0f},
                                                             {mode, int32_t(atst), 0, 0}};
            if (p.abe && C == 2u) pc.c[2] = float((p.alpha >> 32) & 0xFFu) / 128.0f;
            if (ate && (afail == 0u || afail == 2u)) pc.c[3] = float((p.test >> 4) & 0xFFu) / 128.0f;
            const auto t = p.tme ? cache.textures.find(p.texId) : white;
            const bool linear = (p.tex1 >> 5) & 1u, clampUV = (p.clamp & 3u) == 1u;
            cmd.set_texture(0, 0, t->second->get_view(),
                            linear ? (clampUV ? StockSampler::LinearClamp : StockSampler::LinearWrap)
                                   : (clampUV ? StockSampler::NearestClamp : StockSampler::NearestWrap));
            cmd.set_blend_enable(p.abe != 0);
            if (p.abe) setGsBlend(cmd, p.alpha);
            cmd.push_constants(&pc, 0, sizeof(pc));
            cmd.draw(r.count, 1, r.first, 0);
        }
        cmd.set_blend_enable(false);
    }
    cmd.end_render_pass();
    cmd.image_barrier(*at.img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    at.tiles = tiles;
    return at;
}

uint32_t drawShadows(Device &device, CommandBuffer &cmd, const enginedraw::GpuFrame &frame, const ScratchAtlas &at,
                     float sx, float sy, float near, float offX, float offY)
{
    const engine2d::Frame &h = frame.hud;
    if (!at.img || h.scratchDraws.empty() || h.scratchOf.size() != h.scratchDraws.size()) return 0;
    Program *prog = fxProgram(device);
    if (!prog) return 0;
    using V = enginedraw::GpuFrame::FxVertex;
    std::vector<V> verts;
    std::vector<uint32_t> prim; // per triangle: index into scratchDraws
    for (size_t i = 0; i < h.scratchDraws.size(); ++i)
    {
        if (h.scratchOf[i] >= at.tiles) continue;
        const engine2d::Prim &p = h.scratchDraws[i];
        for (uint32_t j = 0; j < 3; ++j)
        {
            const auto &pv = p.v[j];
            V v{};
            v.x = pv.x - 2048.0f;
            v.y = pv.y - 2048.0f;
            v.z = float(uint32_t(pv.u) | uint32_t(pv.v) << 16); // GS Z (engine2d packs it for STQ prims)
            v.q = pv.q;
            std::memcpy(v.rgba, pv.rgba, 4);
            v.u = pv.s;
            v.v = pv.t;
            verts.push_back(v);
        }
        prim.push_back(uint32_t(i));
    }
    if (verts.empty()) return 0;
    cmd.set_program(prog);
    cmd.set_opaque_state();
    cmd.set_primitive_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    cmd.set_cull_mode(VK_CULL_MODE_NONE);
    void *dst = cmd.allocate_vertex_data(0, verts.size() * sizeof(V), sizeof(V));
    std::memcpy(dst, verts.data(), verts.size() * sizeof(V));
    cmd.set_vertex_attrib(0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(V, x));
    cmd.set_vertex_attrib(1, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(V, rgba));
    cmd.set_vertex_attrib(2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(V, u));
    cmd.set_texture(0, 0, at.img->get_view(), StockSampler::LinearClamp);
    for (size_t t = 0; t < prim.size(); ++t)
    {
        const engine2d::Prim &p = h.scratchDraws[prim[t]];
        const uint32_t zte = (p.test >> 16) & 1u, ztst = (p.test >> 17) & 3u;
        const uint32_t ate = p.test & 1u, atst = (p.test >> 1) & 7u, afail = (p.test >> 12) & 3u;
        const bool zt = frame.zB != 0.0f && zte && ztst >= 2u;
        const uint32_t C = (p.alpha >> 4) & 3u;
        struct { float a[4], b[4], c[4]; int32_t m[4]; } pc{{sx, sy, offX, offY},
                                                         {frame.zA, frame.zB, near, zt ? 1.0f : 0.0f},
                                                         {1.0f, 1.0f, -1.0f, -1.0f},
                                                         {1 | int32_t(p.tcc & 1u) << 1 | int32_t(p.tfx & 3u) << 2 | 32,
                                                          int32_t(atst), int32_t(h.scratchOf[prim[t]]), int32_t(at.grid)}};
        if (p.abe && C == 2u) pc.c[2] = float((p.alpha >> 32) & 0xFFu) / 128.0f;
        if (ate && (afail == 0u || afail == 2u)) pc.c[3] = float((p.test >> 4) & 0xFFu) / 128.0f;
        cmd.set_blend_enable(p.abe != 0);
        if (p.abe) setGsBlend(cmd, p.alpha);
        cmd.set_depth_test(zt, zt && !p.abe && !(ate && afail == 1u));
        cmd.set_depth_compare(ztst == 2u ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_GREATER);
        cmd.push_constants(&pc, 0, sizeof(pc));
        cmd.draw(3, 1, uint32_t(t * 3u), 0);
    }
    cmd.set_blend_enable(false);
    return uint32_t(prim.size());
}

uint32_t drawDistort(Device &device, CommandBuffer &cmd, const enginedraw::GpuFrame &frame, const Image &color,
                     const RenderPassInfo &rpLoad, float sx, float sy, float near, float offX, float offY)
{
    const engine2d::Frame &h = frame.hud;
    if (h.grabs.empty() || h.distort.empty()) return 0;
    Program *prog = fxProgram(device);
    if (!prog) return 0;
    const auto &ci = color.get_create_info();
    const float W = float(ci.width), H = float(ci.height);
    // GS window pixel (XYOFFSET included) to our target pixel, as the fx vertex shader maps it
    auto toX = [&](float gx) { return ((gx - 2048.0f) * sx + offX + 1.0f) * 0.5f * W; };
    auto toY = [&](float gy) { return ((gy - 2048.0f) * sy + offY + 1.0f) * 0.5f * H; };
    struct R { int x0, y0, x1, y1; };
    auto clipR = [&](float a, float b, float c, float d) {
        R r{int(std::floor(a)) - 1, int(std::floor(b)) - 1, int(std::ceil(c)) + 1, int(std::ceil(d)) + 1};
        r.x0 = std::max(r.x0, 0);
        r.y0 = std::max(r.y0, 0);
        r.x1 = std::min(r.x1, int(ci.width));
        r.y1 = std::min(r.y1, int(ci.height));
        return r;
    };
    auto overlap = [](const R &a, const R &b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; };
    ImageCreateInfo gi = ImageCreateInfo::render_target(ci.width, ci.height, ci.format);
    gi.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    gi.initial_layout = VK_IMAGE_LAYOUT_UNDEFINED;
    auto grab = device.create_image(gi);
    if (!grab) return 0;
    using V = enginedraw::GpuFrame::FxVertex;
    uint32_t copies = 0;
    bool first = true;
    size_t gi0 = 0;
    while (gi0 < h.grabs.size())
    { // a segment: grabs whose source rects nothing drawn earlier in the segment touches
        std::vector<R> src, drawn;
        std::vector<V> verts;
        std::vector<uint32_t> segFirst; // per grab in the segment: first vertex
        size_t gi1 = gi0;
        for (; gi1 < h.grabs.size(); ++gi1)
        {
            const auto &g = h.grabs[gi1];
            if (g.first + g.count > h.distort.size() || !g.count) { segFirst.push_back(uint32_t(verts.size())); continue; }
            const float ox = h.distort[g.first].ofx, oy = h.distort[g.first].ofy;
            const R s = clipR(toX(g.sx + ox), toY(g.sy + oy), toX(g.sx + g.w + ox), toY(g.sy + g.h + oy));
            bool hit = false;
            for (const R &d : drawn) hit = hit || overlap(s, d);
            if (hit && gi1 > gi0) break;
            if (s.x1 > s.x0 && s.y1 > s.y0) src.push_back(s);
            segFirst.push_back(uint32_t(verts.size()));
            for (uint32_t k = 0; k < g.count; ++k)
            {
                const engine2d::Prim &p = h.distort[g.first + k];
                float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
                for (uint32_t j = 0; j < 3; ++j)
                {
                    const auto &pv = p.v[j];
                    V v{};
                    v.x = pv.x - 2048.0f;
                    v.y = pv.y - 2048.0f;
                    v.z = pv.q; // GS Z (engine2d: FST prims that sample a copy carry it in Q)
                    v.q = 1.0f;
                    std::memcpy(v.rgba, pv.rgba, 4);
                    // texel (u, v) of the buffer = target pixel (sx + u - dx, sy + v - dy), inside the copy
                    const float tu = std::clamp(pv.u / 16.0f - g.dx, 0.0f, float(g.w));
                    const float tv = std::clamp(pv.v / 16.0f - g.dy, 0.0f, float(g.h));
                    v.u = toX(g.sx + tu + p.ofx) / W;
                    v.v = toY(g.sy + tv + p.ofy) / H;
                    verts.push_back(v);
                    bx0 = std::min(bx0, toX(pv.x));
                    by0 = std::min(by0, toY(pv.y));
                    bx1 = std::max(bx1, toX(pv.x));
                    by1 = std::max(by1, toY(pv.y));
                }
                drawn.push_back(clipR(bx0, by0, bx1, by1));
            }
        }
        // GPU copy of the source rects out of the colour target (no host round trip)
        cmd.end_render_pass();
        cmd.image_barrier(color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                          VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        cmd.image_barrier(*grab, first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
                          VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        first = false;
        for (const R &s : src)
            cmd.copy_image(*grab, color, {s.x0, s.y0, 0}, {s.x0, s.y0, 0},
                           {uint32_t(s.x1 - s.x0), uint32_t(s.y1 - s.y0), 1}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                           {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1});
        copies += uint32_t(gi1 - gi0);
        cmd.image_barrier(*grab, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                          VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                          VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        cmd.image_barrier(color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                          VK_PIPELINE_STAGE_2_COPY_BIT, 0, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                          VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        cmd.begin_render_pass(rpLoad);
        if (!verts.empty())
        {
            cmd.set_program(prog);
            cmd.set_opaque_state();
            cmd.set_primitive_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
            cmd.set_cull_mode(VK_CULL_MODE_NONE);
            void *dst = cmd.allocate_vertex_data(0, verts.size() * sizeof(V), sizeof(V));
            std::memcpy(dst, verts.data(), verts.size() * sizeof(V));
            cmd.set_vertex_attrib(0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(V, x));
            cmd.set_vertex_attrib(1, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(V, rgba));
            cmd.set_vertex_attrib(2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(V, u));
            cmd.set_texture(0, 0, grab->get_view(), StockSampler::LinearClamp);
            for (size_t k = gi0; k < gi1; ++k)
            {
                const auto &g = h.grabs[k];
                if (!g.count || g.first + g.count > h.distort.size()) continue;
                const engine2d::Prim &p = h.distort[g.first];
                const uint32_t zte = (p.test >> 16) & 1u, ztst = (p.test >> 17) & 3u;
                const bool zt = frame.zB != 0.0f && zte && ztst >= 2u;
                const int32_t mode = 1 | int32_t(p.tcc & 1u) << 1 | int32_t(p.tfx & 3u) << 2 | 16; // UV pre-divided
                struct { float a[4], b[4], c[4]; int32_t m[4]; } pc{{sx, sy, offX, offY},
                                                                 {frame.zA, frame.zB, near, zt ? 1.0f : 0.0f},
                                                                 {1.0f, 1.0f, -1.0f, -1.0f}, {mode, 0, 0, 0}};
                cmd.set_blend_enable(p.abe != 0);
                if (p.abe) setGsBlend(cmd, p.alpha);
                cmd.set_depth_test(zt, false);
                cmd.set_depth_compare(ztst == 2u ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_GREATER);
                cmd.push_constants(&pc, 0, sizeof(pc));
                cmd.draw(g.count * 3u, 1, segFirst[k - gi0], 0);
            }
            cmd.set_blend_enable(false);
        }
        gi0 = gi1;
    }
    return copies;
}

void drawSprites3d(Device &device, CommandBuffer &cmd, const MeshCache &cache, const enginedraw::GpuFrame &frame,
                   float sx, float sy, float near, float offX, float offY)
{
    const auto &sp = frame.hud.sprites3d;
    if (sp.empty()) return;
    Program *prog = fxProgram(device);
    if (!prog) return;
    using V = enginedraw::GpuFrame::FxVertex;
    std::vector<V> verts;
    verts.reserve(sp.size() * 6u);
    struct Run { size_t first, count, prim; };
    std::vector<Run> runs;
    auto vtx = [](const engine2d::Prim::V &pv) {
        V v{};
        v.x = pv.x - 2048.0f;
        v.y = pv.y - 2048.0f;
        v.z = pv.q; // GS Z (engine2d keeps it in Q for these FST prims)
        v.q = 1.0f;
        std::memcpy(v.rgba, pv.rgba, 4);
        v.u = pv.u / 16.0f;
        v.v = pv.v / 16.0f;
        return v;
    };
    for (size_t i = 0; i < sp.size(); ++i)
    {
        const engine2d::Prim &p = sp[i];
        if (!cache.textures.count(p.texId)) continue;
        const size_t first = verts.size();
        if (p.type == 6u && p.nv >= 2u)
        { // sprite: corners from the two vertices, colour and Z of the second
            V a = vtx(p.v[1]), b = a, c = a, d = a;
            const V o = vtx(p.v[0]);
            a.x = o.x; a.y = o.y; a.u = o.u; a.v = o.v;
            b.x = o.x; b.u = o.u;
            c.y = o.y; c.v = o.v;
            const V t[6] = {a, c, b, c, d, b};
            verts.insert(verts.end(), t, t + 6);
        }
        else if (p.nv == 3u && p.type >= 3u && p.type <= 5u)
            for (int k = 0; k < 3; ++k) verts.push_back(vtx(p.v[k]));
        else continue;
        const engine2d::Prim &q = runs.empty() ? p : sp[runs.back().prim];
        const bool same = !runs.empty() && q.texId == p.texId && q.alpha == p.alpha && q.test == p.test &&
                          q.tfx == p.tfx && q.tcc == p.tcc && q.abe == p.abe && q.clamp == p.clamp;
        if (same) runs.back().count += verts.size() - first;
        else runs.push_back({first, verts.size() - first, i});
    }
    if (verts.empty()) return;
    cmd.set_program(prog);
    cmd.set_opaque_state();
    cmd.set_primitive_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    cmd.set_cull_mode(VK_CULL_MODE_NONE);
    void *dst = cmd.allocate_vertex_data(0, verts.size() * sizeof(V), sizeof(V));
    std::memcpy(dst, verts.data(), verts.size() * sizeof(V));
    cmd.set_vertex_attrib(0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(V, x));
    cmd.set_vertex_attrib(1, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(V, rgba));
    cmd.set_vertex_attrib(2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(V, u));
    for (const Run &r : runs)
    {
        const engine2d::Prim &p = sp[r.prim];
        const auto t = cache.textures.find(p.texId);
        const uint32_t zte = (p.test >> 16) & 1u, ztst = (p.test >> 17) & 3u;
        const uint32_t ate = p.test & 1u, atst = (p.test >> 1) & 7u, afail = (p.test >> 12) & 3u;
        const bool zt = frame.zB != 0.0f && zte && ztst >= 2u;
        const uint32_t C = (p.alpha >> 4) & 3u;
        struct { float a[4], b[4], c[4]; int32_t m[4]; } pc{{sx, sy, offX, offY},
                                                         {frame.zA, frame.zB, near, zt ? 1.0f : 0.0f},
                                                         {float(std::max(p.texW, 1u)), float(std::max(p.texH, 1u)), -1.0f, -1.0f},
                                                         {1 | int32_t(p.tcc & 1u) << 1 | int32_t(p.tfx & 3u) << 2 | 16,
                                                          int32_t(atst), 0, 0}};
        if (p.abe && C == 2u) pc.c[2] = float((p.alpha >> 32) & 0xFFu) / 128.0f;
        if (ate && (afail == 0u || afail == 2u)) pc.c[3] = float((p.test >> 4) & 0xFFu) / 128.0f;
        cmd.set_texture(0, 0, t->second->get_view(),
                        (p.clamp & 3u) == 1u ? StockSampler::LinearClamp : StockSampler::LinearWrap);
        cmd.set_blend_enable(p.abe != 0);
        if (p.abe) setGsBlend(cmd, p.alpha);
        cmd.set_depth_test(zt, zt && !p.abe && !(ate && afail == 1u));
        cmd.set_depth_compare(ztst == 2u ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_GREATER);
        cmd.push_constants(&pc, 0, sizeof(pc));
        cmd.draw(uint32_t(r.count), 1, uint32_t(r.first), 0);
    }
    cmd.set_blend_enable(false);
}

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
        ++stats().fxBatches;
        if (tme && !textured) { ++stats().fxNoTex; continue; } // no texture: a flat quad would be wrong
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
        ++stats().fxDraws;
    }
    cmd.set_blend_enable(false);
}
}
