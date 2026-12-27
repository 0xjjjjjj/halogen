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
    struct V2 { float x, y, r, g, b, a; };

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
              float alphaScale, bool useFix)
    {
        auto vert = [&](float x, float y, const engine2d::Prim::V &c) {
            float r = c.rgba[0] / 128.0f, g = c.rgba[1] / 128.0f, b = c.rgba[2] / 128.0f;
            float a = useFix ? alphaScale : c.rgba[3] / 128.0f;
            if (p.tme)
            { // placeholder texel: white, half coverage (textures come from the texture lane)
                if (p.tfx == 1u) r = g = b = 1.0f;
                a *= p.tcc ? 0.5f : 1.0f;
            }
            out.push_back({(x / float(f.width) * 2.0f - 1.0f) * sx, (y / float(f.height) * 2.0f - 1.0f) * sy,
                           std::min(r, 1.0f), std::min(g, 1.0f), std::min(b, 1.0f), std::min(a, 1.0f)});
        };
        if (p.type == 6u && p.nv >= 2)
        { // sprite: flat colour of the second vertex
            const auto &c = p.v[1];
            const float x0 = p.v[0].x, y0 = p.v[0].y, x1 = p.v[1].x, y1 = p.v[1].y;
            vert(x0, y0, c); vert(x1, y0, c); vert(x0, y1, c);
            vert(x1, y0, c); vert(x1, y1, c); vert(x0, y1, c);
        }
        else if (p.type >= 3u && p.type <= 5u && p.nv == 3)
        {
            for (int i = 0; i < 3; ++i) vert(p.v[i].x, p.v[i].y, p.v[i]);
        }
        else if ((p.type == 1u || p.type == 2u) && p.nv >= 2)
        { // line: one buffer pixel wide quad
            const float x0 = p.v[0].x, y0 = p.v[0].y, x1 = p.v[1].x, y1 = p.v[1].y;
            const bool horiz = std::fabs(x1 - x0) >= std::fabs(y1 - y0);
            const float ox = horiz ? 0.0f : 0.5f, oy = horiz ? 0.5f : 0.0f;
            vert(x0 - ox, y0 - oy, p.v[0]); vert(x1 - ox, y1 - oy, p.v[1]); vert(x0 + ox, y0 + oy, p.v[0]);
            vert(x1 - ox, y1 - oy, p.v[1]); vert(x1 + ox, y1 + oy, p.v[1]); vert(x0 + ox, y0 + oy, p.v[0]);
        }
    }
}

void drawHud(Device &device, CommandBuffer &cmd, const engine2d::Frame &hud, const Options &opt)
{
    if (hud.prims.empty() || !hud.width || !hud.height) return;
    if (const char *s = std::getenv("HALOGEN_GPU_2D"); s && std::atoi(s) == 0) return;
    ResourceLayout vl{}, fl{};
    vl.input_mask = 0x3u;
    vl.output_mask = 0x1u;
    fl.input_mask = 0x1u;
    fl.output_mask = 0x1u;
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
    cmd.set_vertex_attrib(1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 8);
    std::vector<V2> run;
    Blend runBlend = kOpaque;
    const uint16_t *runSc = nullptr;
    // HUD pixel rect (GS scissor, inclusive) to target pixels, through the same 4:3 mapping
    auto scissorOf = [&](const uint16_t *sc) {
        auto px = [&](float v, float n, float s, unsigned size) {
            const float t = ((v / n * 2.0f - 1.0f) * s + 1.0f) * 0.5f * float(size);
            return int(std::lround(std::max(0.0f, std::min(t, float(size)))));
        };
        const int x0 = px(sc[0], float(hud.width), sx, opt.width), x1 = px(sc[1] + 1.0f, float(hud.width), sx, opt.width);
        const int y0 = px(sc[2], float(hud.height), sy, opt.height);
        const int y1 = px(sc[3] + 1.0f, float(hud.height), sy, opt.height);
        VkRect2D r{{x0, y0}, {uint32_t(std::max(0, x1 - x0)), uint32_t(std::max(0, y1 - y0))}};
        return r;
    };
    auto flush = [&]() {
        if (run.empty()) return;
        cmd.set_scissor(scissorOf(runSc));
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
    for (const auto &p : hud.prims)
    {
        float as = 1.0f;
        bool fix = false;
        const Blend b = blendOf(p, as, fix);
        if (b != runBlend || !runSc || std::memcmp(runSc, p.scissor, sizeof(p.scissor)) != 0) flush();
        runBlend = b;
        runSc = p.scissor;
        emit(run, p, hud, sx, sy, as, fix);
    }
    flush();
    restore();
}
}
