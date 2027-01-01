// HALOGEN_GPU_DRAW HUD pass: the frame's 2D GS primitives in screen space over the 3D.
#include "gpu_draw.h"

#include "command_buffer.hpp"
#include "gpu_draw_2d_spv.h"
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
    enum Blend : uint8_t { kOpaque, kAlpha, kAdd, kMul };
    struct V2 { float x, y, u, v, r, g, b, a, mode, rect[4] = {0, 0, 1, 1}, gy = 0; }; // gy: buffer row

    // GS ALPHA (A - B) * C + D: A, B, D pick Cs, Cd or 0; C picks As, Ad or FIX
    Blend blendOf(const engine2d::Prim &p, float &alphaScale, bool &useFix)
    {
        useFix = false;
        alphaScale = 1.0f;
        if (!p.abe) return kOpaque;
        const uint32_t a = p.alpha & 3u, b = (p.alpha >> 2) & 3u, c = (p.alpha >> 4) & 3u, d = (p.alpha >> 6) & 3u;
        if (c == 2u)
        {
            useFix = true;
            alphaScale = float((p.alpha >> 32) & 0xFFu) / 128.0f;
        }
        if (a == 0u && b == 1u && d == 1u) return kAlpha;
        if (a == 0u && b == 2u && d == 1u) return kAdd;
        if (a == 0u && b == 2u && d == 2u) return kMul;
        return kAlpha;
    }

    // HUD layout is 4:3: centred pillarbox on wide targets, letterbox on tall ones
    void hudScale(const Options &opt, float &sx, float &sy)
    {
        const float aspect = opt.aspect > 0.0f ? opt.aspect : float(opt.width) / float(opt.height);
        sx = aspect > 4.0f / 3.0f ? (4.0f / 3.0f) / aspect : 1.0f;
        sy = aspect < 4.0f / 3.0f ? aspect / (4.0f / 3.0f) : 1.0f;
    }

    void emit(std::vector<V2> &out, const engine2d::Prim &p, const engine2d::Frame &f, float sx, float sy,
              float alphaScale, bool useFix, bool textured, bool sharp)
    {
        // SCANMSK 2/3 (bits 6-7): the GS skips even/odd rows; CoN draws text twice, one atlas half per parity
        static const bool scanOn = [] { // HALOGEN_HUD_SCANMSK=0: every row (the old look)
            const char *e = std::getenv("HALOGEN_HUD_SCANMSK");
            return !(e && *e == '0');
        }();
        const uint32_t scan = scanOn && p.scanmsk >= 2u ? 64u | (p.scanmsk == 3u ? 128u : 0u) : 0u;
        const float mode = float((textured ? 1u | (p.tcc ? 2u : 0u) | (p.tfx & 3u) << 2 | (sharp ? 16u : 0u) | 32u : 0u) | scan);
        float rect[4] = {0, 0, 1, 1}; // the texels the GS reads (nearest), normalised: no bleed past them
        auto setRect = [&](const float *us, const float *vs, int n) {
            const float w = float(std::max(1u, p.texW)), h = float(std::max(1u, p.texH));
            float a = us[0], b = us[0], c = vs[0], d = vs[0];
            for (int i = 1; i < n; ++i)
                a = std::min(a, us[i]), b = std::max(b, us[i]), c = std::min(c, vs[i]), d = std::max(d, vs[i]);
            rect[0] = std::floor(a * w) / w;
            rect[2] = std::max(std::ceil(b * w), std::floor(a * w) + 1.0f) / w;
            rect[1] = std::floor(c * h) / h;
            rect[3] = std::max(std::ceil(d * h), std::floor(c * h) + 1.0f) / h;
        };
        auto vert = [&](float x, float y, const engine2d::Prim::V &c, float tu, float tv) {
            float r = c.rgba[0] / 128.0f, g = c.rgba[1] / 128.0f, b = c.rgba[2] / 128.0f;
            float a = useFix ? alphaScale : c.rgba[3] / 128.0f;
            if (p.tme && !textured)
            { // placeholder texel: white, half coverage (texture not decoded)
                if (p.tfx == 1u) r = g = b = 1.0f;
                a *= p.tcc ? 0.5f : 1.0f;
            }
            out.push_back({(x / float(f.width) * 2.0f - 1.0f) * sx, (y / float(f.height) * 2.0f - 1.0f) * sy, tu, tv,
                           r, g, b, a, mode, {rect[0], rect[1], rect[2], rect[3]}, y});
        };
        auto uv = [&](const engine2d::Prim::V &c, float &tu, float &tv) { // normalised texture coordinates
            if (p.fst) { tu = c.u / 16.0f / float(std::max(1u, p.texW)); tv = c.v / 16.0f / float(std::max(1u, p.texH)); }
            else { const float q = c.q != 0.0f ? c.q : 1.0f; tu = c.s / q; tv = c.t / q; }
        };
        if (p.type == 6u && p.nv >= 2)
        { // sprite: flat colour of the second vertex
            const auto &c = p.v[1];
            const float x0 = p.v[0].x, y0 = p.v[0].y, x1 = p.v[1].x, y1 = p.v[1].y;
            float u0, v0, u1, v1;
            uv(p.v[0], u0, v0);
            uv(p.v[1], u1, v1);
            const float us[2] = {u0, u1}, vs[2] = {v0, v1};
            setRect(us, vs, 2);
            // the GS samples a pixel at its top-left corner, Vulkan at its centre: half a pixel back
            if (x1 != x0) { const float d = 0.5f * (u1 - u0) / (x1 - x0); u0 -= d; u1 -= d; }
            if (y1 != y0) { const float d = 0.5f * (v1 - v0) / (y1 - y0); v0 -= d; v1 -= d; }
            vert(x0, y0, c, u0, v0); vert(x1, y0, c, u1, v0); vert(x0, y1, c, u0, v1);
            vert(x1, y0, c, u1, v0); vert(x1, y1, c, u1, v1); vert(x0, y1, c, u0, v1);
        }
        else if (p.type >= 3u && p.type <= 5u && p.nv == 3)
        {
            float us[3], vs[3];
            for (int i = 0; i < 3; ++i) uv(p.v[i], us[i], vs[i]);
            setRect(us, vs, 3);
            for (int i = 0; i < 3; ++i) vert(p.v[i].x, p.v[i].y, p.v[i], us[i], vs[i]);
        }
        else if ((p.type == 1u || p.type == 2u) && p.nv >= 2)
        { // line: one buffer pixel wide quad
            const float x0 = p.v[0].x, y0 = p.v[0].y, x1 = p.v[1].x, y1 = p.v[1].y;
            const bool horiz = std::fabs(x1 - x0) >= std::fabs(y1 - y0);
            const float ox = horiz ? 0.0f : 0.5f, oy = horiz ? 0.5f : 0.0f;
            vert(x0 - ox, y0 - oy, p.v[0], 0, 0); vert(x1 - ox, y1 - oy, p.v[1], 0, 0);
            vert(x0 + ox, y0 + oy, p.v[0], 0, 0); vert(x1 - ox, y1 - oy, p.v[1], 0, 0);
            vert(x1 + ox, y1 + oy, p.v[1], 0, 0); vert(x0 + ox, y0 + oy, p.v[0], 0, 0);
        }
    }
}

void drawPost(Device &device, CommandBuffer &cmd, const MeshCache &cache, const engine2d::Frame &hud)
{
    if (!hud.post || (hud.post & 0xFFFFFFu) == 0x808080u) return;
    if (const char *s = std::getenv("HALOGEN_GPU_POST"); s && std::atoi(s) == 0) return;
    auto white = cache.textures.find(0);
    if (white == cache.textures.end()) return;
    float k[3];
    bool up = true;
    for (int c = 0; c < 3; ++c)
    {
        k[c] = std::min(float((hud.post >> (8 * c)) & 0xFFu) / 128.0f, 2.0f);
        up = up && k[c] >= 1.0f;
    }
    ResourceLayout vl{}, fl{};
    vl.input_mask = 0x3Fu;
    vl.output_mask = 0x1Fu;
    fl.input_mask = 0x1Fu;
    fl.output_mask = 0x1u;
    fl.sets[0].sampled_image_mask = 1u;
    fl.sets[0].meta[0].array_size = 1;
    Program *prog = device.request_program(kGpuDraw2DVert, sizeof(kGpuDraw2DVert), kGpuDraw2DFrag,
                                           sizeof(kGpuDraw2DFrag), &vl, &fl);
    if (!prog) return;
    cmd.set_program(prog);
    cmd.set_opaque_state();
    cmd.set_cull_mode(VK_CULL_MODE_NONE);
    cmd.set_depth_test(false, false);
    cmd.set_primitive_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    cmd.set_vertex_attrib(0, 0, VK_FORMAT_R32G32_SFLOAT, 0);
    cmd.set_vertex_attrib(1, 0, VK_FORMAT_R32G32_SFLOAT, 8);
    cmd.set_vertex_attrib(2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16);
    cmd.set_vertex_attrib(3, 0, VK_FORMAT_R32_SFLOAT, 32);
    cmd.set_vertex_attrib(4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 36);
    cmd.set_vertex_attrib(5, 0, VK_FORMAT_R32_SFLOAT, 52);
    cmd.set_texture(0, 0, white->second->get_view(), StockSampler::NearestClamp);
    // Brighter: dst + dst * (k - 1); darker: dst * k (UNORM outputs clamp to 1, hence two forms)
    const float r = up ? k[0] - 1.0f : k[0], g = up ? k[1] - 1.0f : k[1], b = up ? k[2] - 1.0f : k[2];
    cmd.set_blend_enable(true);
    cmd.set_blend_op(VK_BLEND_OP_ADD);
    if (up) cmd.set_blend_factors(VK_BLEND_FACTOR_DST_COLOR, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE);
    else cmd.set_blend_factors(VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_SRC_COLOR, VK_BLEND_FACTOR_ONE);
    const V2 tri[3] = {{-1, -1, 0, 0, r, g, b, 1, 0}, {3, -1, 0, 0, r, g, b, 1, 0}, {-1, 3, 0, 0, r, g, b, 1, 0}};
    void *mem = cmd.allocate_vertex_data(0, sizeof(tri), sizeof(V2));
    std::memcpy(mem, tri, sizeof(tri));
    cmd.draw(3);
}

void drawFade(Device &device, CommandBuffer &cmd, const ImageView &under, const ImageView &over, float alpha)
{
    ResourceLayout vl{}, fl{};
    vl.input_mask = 0x3Fu;
    vl.output_mask = 0x1Fu;
    fl.input_mask = 0x1Fu;
    fl.output_mask = 0x1u;
    fl.sets[0].sampled_image_mask = 1u;
    fl.sets[0].meta[0].array_size = 1;
    Program *prog = device.request_program(kGpuDraw2DVert, sizeof(kGpuDraw2DVert), kGpuDraw2DFrag,
                                           sizeof(kGpuDraw2DFrag), &vl, &fl);
    if (!prog) return;
    cmd.set_program(prog);
    cmd.set_opaque_state();
    cmd.set_cull_mode(VK_CULL_MODE_NONE);
    cmd.set_depth_test(false, false);
    cmd.set_primitive_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    cmd.set_vertex_attrib(0, 0, VK_FORMAT_R32G32_SFLOAT, 0);
    cmd.set_vertex_attrib(1, 0, VK_FORMAT_R32G32_SFLOAT, 8);
    cmd.set_vertex_attrib(2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16);
    cmd.set_vertex_attrib(3, 0, VK_FORMAT_R32_SFLOAT, 32);
    cmd.set_vertex_attrib(4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 36);
    cmd.set_vertex_attrib(5, 0, VK_FORMAT_R32_SFLOAT, 52);
    const float mode = float(1u | 1u << 2); // textured, TFX DECAL, alpha from the vertex
    for (int pass = 0; pass < 2; ++pass)
    {
        const float a = pass ? alpha : 1.0f;
        const V2 tri[3] = {{-1, -1, 0, 0, 1, 1, 1, a, mode}, {3, -1, 2, 0, 1, 1, 1, a, mode},
                           {-1, 3, 0, 2, 1, 1, 1, a, mode}};
        cmd.set_texture(0, 0, pass ? over : under, StockSampler::NearestClamp);
        cmd.set_blend_enable(pass == 1);
        cmd.set_blend_op(VK_BLEND_OP_ADD);
        cmd.set_blend_factors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                              VK_BLEND_FACTOR_ONE);
        void *mem = cmd.allocate_vertex_data(0, sizeof(tri), sizeof(V2));
        std::memcpy(mem, tri, sizeof(tri));
        cmd.draw(3);
    }
}

void drawHud(Device &device, CommandBuffer &cmd, const MeshCache &cache, const engine2d::Frame &hud,
             const Options &opt, const std::vector<engine2d::Prim> *list)
{
    const std::vector<engine2d::Prim> &prims = list ? *list : hud.prims;
    if (prims.empty() || !hud.width || !hud.height) return;
    if (const char *s = std::getenv("HALOGEN_GPU_2D"); s && std::atoi(s) == 0) return;
    ResourceLayout vl{}, fl{};
    vl.input_mask = 0x3Fu;
    vl.output_mask = 0x1Fu;
    fl.input_mask = 0x1Fu;
    fl.output_mask = 0x1u;
    fl.sets[0].sampled_image_mask = 1u;
    fl.sets[0].meta[0].array_size = 1;
    Program *prog = device.request_program(kGpuDraw2DVert, sizeof(kGpuDraw2DVert), kGpuDraw2DFrag,
                                           sizeof(kGpuDraw2DFrag), &vl, &fl);
    if (!prog) return;
    float sx = 1.0f, sy = 1.0f;
    hudScale(opt, sx, sy);
    cmd.set_program(prog);
    cmd.set_opaque_state();
    cmd.set_cull_mode(VK_CULL_MODE_NONE);
    cmd.set_depth_test(false, false);
    cmd.set_primitive_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    cmd.set_vertex_attrib(0, 0, VK_FORMAT_R32G32_SFLOAT, 0);
    cmd.set_vertex_attrib(1, 0, VK_FORMAT_R32G32_SFLOAT, 8);
    cmd.set_vertex_attrib(2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16);
    cmd.set_vertex_attrib(3, 0, VK_FORMAT_R32_SFLOAT, 32);
    cmd.set_vertex_attrib(4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 36);
    cmd.set_vertex_attrib(5, 0, VK_FORMAT_R32_SFLOAT, 52);
    auto white = cache.textures.find(0);
    const ImageView *runTex = nullptr;
    thread_local std::vector<V2> run; // kept across frames: a fresh one faulted in new pages each HUD
    run.clear();
    Blend runBlend = kOpaque;
    const uint16_t *runSc = nullptr;
    StockSampler runSampler = StockSampler::NearestClamp;
    // HALOGEN_HUD_FILTER=0: plain nearest for every texel (the old look)
    static const bool asGs = [] { const char *s = std::getenv("HALOGEN_HUD_FILTER"); return !(s && *s == '0'); }();
    // HUD pixel rect (GS scissor, inclusive) to target pixels, through the same 4:3 mapping
    bool runWide = false;
    auto scissorOf = [&](const uint16_t *sc, bool wide) {
        auto px = [&](float v, float n, float s, unsigned size) {
            const float t = ((v / n * 2.0f - 1.0f) * s + 1.0f) * 0.5f * float(size);
            return int(std::lround(std::max(0.0f, std::min(t, float(size)))));
        };
        const float sxs = wide ? 1.0f : sx;
        const int x0 = px(sc[0], float(hud.width), sxs, opt.width), x1 = px(sc[1] + 1.0f, float(hud.width), sxs, opt.width);
        const int y0 = px(sc[2], float(hud.height), sy, opt.height);
        const int y1 = px(sc[3] + 1.0f, float(hud.height), sy, opt.height);
        VkRect2D r{{x0, y0}, {uint32_t(std::max(0, x1 - x0)), uint32_t(std::max(0, y1 - y0))}};
        return r;
    };
    auto flush = [&]() {
        if (run.empty()) return;
        cmd.set_scissor(scissorOf(runSc, runWide));
        if (runTex) cmd.set_texture(0, 0, *runTex, runSampler);
        cmd.set_blend_enable(runBlend != kOpaque);
        cmd.set_blend_op(VK_BLEND_OP_ADD);
        const VkBlendFactor dst = runBlend == kAlpha ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA
                                  : runBlend == kAdd ? VK_BLEND_FACTOR_ONE
                                                     : VK_BLEND_FACTOR_ZERO;
        cmd.set_blend_factors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ZERO, dst, VK_BLEND_FACTOR_ONE);
        void *mem = cmd.allocate_vertex_data(0, run.size() * sizeof(V2), sizeof(V2));
        std::memcpy(mem, run.data(), run.size() * sizeof(V2));
        cmd.draw(uint32_t(run.size()));
        run.clear();
    };
    auto restore = [&]() { cmd.set_scissor({{0, 0}, {opt.width, opt.height}}); };
    for (const auto &p : prims)
    {
        float as = 1.0f;
        bool fix = false;
        const Blend b = blendOf(p, as, fix);
        auto t = p.tme && p.texId ? cache.textures.find(p.texId) : cache.textures.end();
        const bool textured = t != cache.textures.end();
        auto up = textured ? cache.hudUp.find(p.texId) : cache.hudUp.end();
        const bool upscaled = up != cache.hudUp.end();
        const ImageView *view = upscaled ? &up->second->get_view()
                                : textured ? &t->second->get_view()
                                : white != cache.textures.end() ? &white->second->get_view() : nullptr;
        if (!view) return; // the texture path is off: no sampler to bind
        // TEX1 MMAG (the HUD is magnified) picks the filter; nearest is drawn sharp (even texel widths)
        const bool linear = textured && asGs && (upscaled || ((p.tex1 >> 5) & 1u));
        const bool sharp = textured && asGs && !linear;
        const bool wrap = textured && (p.clamp & 3u) == 0u;
        const StockSampler smp = linear || sharp ? (wrap ? StockSampler::LinearWrap : StockSampler::LinearClamp)
                                                 : (wrap ? StockSampler::NearestWrap : StockSampler::NearestClamp);
        // A flat sprite across the whole HUD width (cutscene letterbox bars) spans the widescreen too
        const bool wide = p.type == 6u && !p.tme && p.nv >= 2 && std::min(p.v[0].x, p.v[1].x) <= 0.0f &&
                          std::max(p.v[0].x, p.v[1].x) >= float(hud.width);
        if (b != runBlend || !runSc || std::memcmp(runSc, p.scissor, sizeof(p.scissor)) != 0 || view != runTex ||
            smp != runSampler || wide != runWide)
            flush();
        runWide = wide;
        runBlend = b;
        runSc = p.scissor;
        runTex = view;
        runSampler = smp;
        emit(run, p, hud, wide ? 1.0f : sx, sy, as, fix, textured, sharp);
    }
    flush();
    restore();
}
}
