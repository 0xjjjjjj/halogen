// HALOGEN_GPU_DRAW effects pass: GpuFrame::fx batches with the GS ALPHA / TEST / PRIM state mapped.
#include "gpu_draw.h"

#include "command_buffer.hpp"
#include "gpu_draw_fx_spv.h"
#include "shader.hpp"

#include <cstring>

using namespace Vulkan;

namespace gpudraw
{
void drawFx(Device &device, CommandBuffer &cmd, const enginedraw::GpuFrame &frame, float sx, float sy, float near,
            float offX, float offY)
{
    if (frame.fx.empty() || frame.fxBatches.empty()) return;
    ResourceLayout vl{}, fl{};
    vl.input_mask = 0x7u;
    vl.output_mask = 0x3u;
    vl.push_constant_size = 32;
    fl.input_mask = 0x3u;
    fl.output_mask = 0x1u;
    fl.push_constant_size = 32;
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
    for (const auto &b : frame.fxBatches)
    {
        if (b.first + b.count > frame.fx.size()) continue;
        const bool abe = (b.prim >> 6) & 1u;
        const uint32_t A = b.alpha & 3u, B = (b.alpha >> 2) & 3u, C = (b.alpha >> 4) & 3u, D = (b.alpha >> 6) & 3u;
        const float fix = float((b.alpha >> 32) & 0xFFu) / 128.0f;
        const bool hasQ = frame.fx[b.first].q != 1.0f && frame.fx[b.first].q > 0.0f;
        struct { float a[4], b[4]; } pc{{sx, sy, near, offY}, {offX, hasQ ? 1.0f : 0.0f, -1.0f, -1.0f}};
        if (abe && C == 2u) pc.b[2] = fix;
        const uint32_t ate = b.test & 1u, atst = (b.test >> 1) & 7u;
        if (ate && (atst == 5u || atst == 6u)) pc.b[3] = float((b.test >> 4) & 0xFFu) / 128.0f;
        cmd.set_blend_enable(abe);
        if (abe)
        { // (A - B) * C + D: lerp, additive, reverse-subtract; other forms fall back to lerp
            if (A == 0u && B == 2u && D == 1u) cmd.set_blend_factors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE);
            else if (A == 2u && B == 0u && D == 1u)
                cmd.set_blend_factors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE);
            else cmd.set_blend_factors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA);
            cmd.set_blend_op(A == 2u && B == 0u ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD);
        }
        cmd.set_depth_test(hasQ, !abe && hasQ);
        cmd.set_depth_compare(VK_COMPARE_OP_GREATER_OR_EQUAL);
        cmd.push_constants(&pc, 0, sizeof(pc));
        cmd.draw(b.count, 1, b.first, 0);
    }
    cmd.set_blend_enable(false);
}
}
