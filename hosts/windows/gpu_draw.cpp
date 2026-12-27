// HALOGEN_GPU_DRAW renderer on the host's Granite Vulkan device (portable Vulkan, no Win32).
#include "gpu_draw.h"

#include "command_buffer.hpp"
#include "gpu_draw_spv.h"
#include "image.hpp"
#include "shader.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace Vulkan;

namespace gpudraw
{
Options optionsFromEnv()
{
    Options o;
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_SIZE"))
    {
        unsigned w = 0, h = 0;
        if (std::sscanf(s, "%ux%u", &w, &h) == 2 && w >= 16 && h >= 16 && w <= 8192 && h <= 8192)
        {
            o.width = w;
            o.height = h;
        }
    }
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_SX")) o.gsHalfX = float(std::atof(s));
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_SY")) o.gsHalfY = float(std::atof(s));
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_NEAR")) o.near = float(std::atof(s));
    return o;
}

ImageHandle render(Device &device, const enginedraw::GpuFrame &frame, const Options &opt)
{
    ResourceLayout vl{}, fl{};
    vl.input_mask = 0x7u;
    vl.output_mask = 0x3u;
    vl.push_constant_size = 96;
    fl.input_mask = 0x3u;
    fl.output_mask = 0x1u;
    Program *prog = device.request_program(kGpuDrawVert, sizeof(kGpuDrawVert), kGpuDrawFrag, sizeof(kGpuDrawFrag),
                                           &vl, &fl);
    auto color = device.create_image(ImageCreateInfo::render_target(opt.width, opt.height, VK_FORMAT_R8G8B8A8_UNORM));
    auto depth = device.create_image(ImageCreateInfo::render_target(opt.width, opt.height, VK_FORMAT_D32_SFLOAT));
    if (!prog || !color || !depth) return {};

    BufferHandle vbo, ibo;
    if (!frame.vtx.empty() && !frame.idx.empty())
    {
        BufferCreateInfo bi{};
        bi.domain = BufferDomain::Device;
        bi.size = frame.vtx.size() * sizeof(float);
        bi.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        vbo = device.create_buffer(bi, frame.vtx.data());
        bi.size = frame.idx.size() * sizeof(uint32_t);
        bi.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
        ibo = device.create_buffer(bi, frame.idx.data());
    }

    auto cmd = device.request_command_buffer();
    RenderPassInfo rp{};
    rp.num_color_attachments = 1;
    rp.color_attachments[0] = &color->get_view();
    rp.depth_stencil = &depth->get_view();
    rp.clear_attachments = 1;
    rp.store_attachments = 1;
    rp.op_flags = RENDER_PASS_OP_CLEAR_DEPTH_STENCIL_BIT;
    rp.clear_color[0].float32[0] = 0.10f;
    rp.clear_color[0].float32[1] = 0.12f;
    rp.clear_color[0].float32[2] = 0.16f;
    rp.clear_color[0].float32[3] = 1.0f;
    rp.clear_depth_stencil.depth = 0.0f; // reverse Z: far is 0
    cmd->begin_render_pass(rp);
    if (vbo && ibo)
    {
        cmd->set_program(prog);
        cmd->set_opaque_state();
        cmd->set_cull_mode(VK_CULL_MODE_NONE); // the GS has no culling
        cmd->set_depth_test(true, true);
        cmd->set_depth_compare(VK_COMPARE_OP_GREATER);
        cmd->set_primitive_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
        cmd->set_vertex_binding(0, *vbo, 0, 8 * sizeof(float));
        cmd->set_vertex_attrib(0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0);
        cmd->set_vertex_attrib(1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12);
        cmd->set_vertex_attrib(2, 0, VK_FORMAT_R32G32_SFLOAT, 24);
        cmd->set_index_buffer(*ibo, 0, VK_INDEX_TYPE_UINT32);
        // Hor+ widescreen: keep the 4:3 vertical extent, widen x with the target aspect
        const float aspect = float(opt.width) / float(opt.height);
        struct { float m[16], row[4], scale[4]; } pc{};
        pc.scale[0] = (4.0f / 3.0f) / (aspect * opt.gsHalfX);
        pc.scale[1] = 1.0f / opt.gsHalfY;
        pc.scale[2] = opt.near;
        for (const auto &d : frame.draws)
        {
            std::memcpy(pc.m, d.m, sizeof(pc.m));
            std::memcpy(pc.row, d.row, sizeof(pc.row));
            cmd->push_constants(&pc, 0, sizeof(pc));
            cmd->draw_indexed(d.indexCount, 1, d.firstIndex, int32_t(d.vertexOffset), 0);
        }
    }
    cmd->end_render_pass();
    cmd->image_barrier(*color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                       VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    device.submit(cmd);
    return color;
}

bool readback(Device &device, const Image &img, std::vector<uint8_t> &rgba)
{
    const auto &ci = img.get_create_info();
    BufferCreateInfo bi{};
    bi.size = VkDeviceSize(ci.width) * ci.height * 4;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bi.domain = BufferDomain::CachedHost;
    auto buf = device.create_buffer(bi, nullptr);
    auto cmd = device.request_command_buffer();
    cmd->copy_image_to_buffer(*buf, img, 0, {0, 0, 0}, {ci.width, ci.height, 1}, 0, 0,
                              {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1});
    cmd->barrier(VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                 VK_ACCESS_HOST_READ_BIT);
    Fence fence;
    device.submit(cmd, &fence);
    fence->wait();
    const auto *p = static_cast<const uint8_t *>(device.map_host_buffer(*buf, MEMORY_ACCESS_READ_BIT));
    if (!p) return false;
    rgba.assign(p, p + bi.size);
    device.unmap_host_buffer(*buf, MEMORY_ACCESS_READ_BIT);
    return true;
}
}
