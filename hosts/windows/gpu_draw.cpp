// HALOGEN_GPU_DRAW renderer on the host's Granite Vulkan device (portable Vulkan, no Win32).
#include "gpu_draw.h"

#include "command_buffer.hpp"
#include "gpu_draw_spv.h"
#include "image.hpp"
#include "shader.hpp"

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cmath>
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
        float a = 0.0f, b = 0.0f; // WxH,A,B: display aspect (640x448,4,3 matches the scanout)
        if (const char *at = std::strchr(s, ','); at && std::sscanf(at + 1, "%f,%f", &a, &b) == 2 && a > 0 && b > 0)
            o.aspect = a / b;
    }
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_SX"))
    {
        o.gsHalfX = float(std::atof(s));
        o.fromRegs = false;
    }
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_SY")) o.gsHalfY = float(std::atof(s));
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_NEAR")) o.near = float(std::atof(s));
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_ASPECT"))
    {
        float a = 0.0f, b = 0.0f;
        const int n = std::sscanf(s, "%f:%f", &a, &b);
        o.aspect = n == 2 && b > 0.0f ? a / b : (n == 1 ? a : 0.0f);
    }
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_VTXCHECK")) o.vtxCheck = std::atoi(s) != 0;
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_SKIN")) o.skinned = std::atoi(s) != 0;
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_LIGHT")) o.light = std::atoi(s) != 0;
    if (const char *s = std::getenv("HALOGEN_GPU_DRAW_EVICT")) o.evictAge = uint32_t(std::atoi(s));
    return o;
}

namespace
{
    // NDC = (clip / w) * s + off: the shader's x/y mapping, shared by render and vertexCheck
    struct Proj { float sx, sy, offX, offY; };
    Proj projection(const Options &opt, const enginedraw::GpuFrame &frame)
    {
        // Hor+ widescreen: keep the 4:3 vertical extent, widen x with the display aspect
        const float aspect = opt.aspect > 0.0f ? opt.aspect : float(opt.width) / float(opt.height);
        Proj p{(4.0f / 3.0f) / (aspect * opt.gsHalfX), 1.0f / opt.gsHalfY, 0.0f, 0.0f};
        // Window pixel = s + 2048 - XYOFFSET; the scissor rect is the image (scanout scales it)
        if (opt.fromRegs && frame.scissor[1] > frame.scissor[0] && frame.scissor[3] > frame.scissor[2])
        {
            const float hw = (frame.scissor[1] - frame.scissor[0] + 1) / 2.0f;
            const float hh = (frame.scissor[3] - frame.scissor[2] + 1) / 2.0f;
            p.sx = (4.0f / 3.0f) / (aspect * hw);
            p.sy = 1.0f / hh;
            p.offX = (2048.0f - frame.ofx - (frame.scissor[0] + hw)) * p.sx;
            p.offY = (2048.0f - frame.ofy - (frame.scissor[2] + hh)) * p.sy;
        }
        return p;
    }
}

void vertexCheck(const Options &opt, const enginedraw::GpuFrame &frame)
{
    if (!(frame.scissor[1] > frame.scissor[0] && frame.scissor[3] > frame.scissor[2])) return;
    const Proj pj = projection(opt, frame);
    std::unordered_map<uint64_t, const enginedraw::GpuFrame::MeshData *> byKey;
    for (const auto &md : frame.meshes) byKey[md.key] = &md;
    const float x0 = frame.scissor[0], w = frame.scissor[1] - x0 + 1.0f;
    const float y0 = frame.scissor[2], h = frame.scissor[3] - y0 + 1.0f;
    double maxX = 0, maxY = 0, sumX = 0, edgeX = 0;
    uint64_t n = 0, drawsChecked = 0;
    for (const auto &d : frame.draws)
    {
        auto it = byKey.find(d.mesh);
        if (d.skinned || it == byKey.end() || it->second->stride != 8) continue;
        ++drawsChecked;
        const auto &v = it->second->vtx;
        for (size_t i = 0; i + 8 <= v.size(); i += 8)
        {
            float c[4];
            for (int k = 0; k < 4; ++k)
            { // the VU's order: m0*x + m1*y + m2*z + m3, positions (raw + STROW) / 16
                c[k] = d.m[0][k] * ((v[i] + d.row[0]) / 16.0f) + d.m[1][k] * ((v[i + 1] + d.row[1]) / 16.0f) +
                       d.m[2][k] * ((v[i + 2] + d.row[2]) / 16.0f) + d.m[3][k];
            }
            if (c[3] <= 0.0f) continue;
            const float gx = c[0] / c[3] + 2048.0f - frame.ofx, gy = c[1] / c[3] + 2048.0f - frame.ofy;
            const float fx = (gx - x0) / w, fy = (gy - y0) / h; // where the scanout shows it (0..1)
            if (fx < 0.0f || fx > 1.0f || fy < 0.0f || fy > 1.0f) continue;
            const float nx = c[0] / c[3] * pj.sx + pj.offX, ny = c[1] / c[3] * pj.sy + pj.offY;
            const double ex = std::fabs((nx + 1.0f) * 0.5f - fx) * opt.width;
            const double ey = std::fabs((ny + 1.0f) * 0.5f - fy) * opt.height;
            maxX = std::max(maxX, ex);
            maxY = std::max(maxY, ey);
            sumX += ex;
            if (fx < 0.05f || fx > 0.95f) edgeX = std::max(edgeX, ex);
            ++n;
        }
    }
    const float aspect = opt.aspect > 0.0f ? opt.aspect : float(opt.width) / float(opt.height);
    std::fprintf(stderr,
                 "[gpudraw] vtxcheck ef=%llu draws=%llu vertices=%llu %ux%u aspect=%.4f target px error: "
                 "x max %.3f mean %.3f (edges %.3f), y max %.3f\n",
                 static_cast<unsigned long long>(frame.frame), static_cast<unsigned long long>(drawsChecked),
                 static_cast<unsigned long long>(n), opt.width, opt.height, aspect, maxX, n ? sumX / n : 0.0, edgeX,
                 maxY);
}

std::vector<uint64_t> MeshCache::evict(uint64_t maxAge)
{
    std::vector<uint64_t> gone;
    if (!maxAge || taken <= maxAge) return gone;
    for (auto it = entries.begin(); it != entries.end();)
    {
        if (it->second.used + maxAge < taken)
        {
            gone.push_back(it->first);
            meshBytes -= it->second.bytes;
            it = entries.erase(it);
        }
        else ++it;
    }
    evicted += gone.size();
    return gone;
}

void MeshCache::upload(Device &device, const enginedraw::GpuFrame &frame)
{
    ++taken;
    uploadTextures(device, *this, frame);
    for (const auto &md : frame.meshes)
    {
        if (md.vtx.empty() || md.idx.empty()) continue;
        Entry e;
        e.gen = md.gen;
        e.stride = md.stride;
        e.count = uint32_t(md.idx.size());
        BufferCreateInfo bi{};
        bi.domain = BufferDomain::Device;
        bi.size = md.vtx.size() * sizeof(float);
        bi.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        e.vbo = device.create_buffer(bi, md.vtx.data());
        bi.size = md.idx.size() * sizeof(uint32_t);
        bi.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
        e.ibo = device.create_buffer(bi, md.idx.data());
        auto old = entries.find(md.key);
        if (old != entries.end())
        {
            meshBytes -= old->second.bytes;
            entries.erase(old);
        }
        if (!e.vbo || !e.ibo)
        { // out of device memory: no entry (its draws skip), the engine hands it over again
            ++meshFailed;
            failedMeshes.push_back(md.key);
            continue;
        }
        e.bytes = uint32_t(md.vtx.size() * sizeof(float) + md.idx.size() * sizeof(uint32_t));
        meshBytes += e.bytes;
        entries[md.key] = std::move(e);
        ++uploads;
    }
    for (const auto &d : frame.draws)
    {
        auto it = entries.find(d.mesh);
        if (it != entries.end()) it->second.used = taken;
    }
}

namespace
{
    Program *skinProgram(Device &device)
    {
        ResourceLayout vl{}, fl{};
        vl.input_mask = 0x3Fu;
        vl.output_mask = 0x7u;
        vl.push_constant_size = 48;
        vl.sets[0].storage_buffer_mask = 1u;
        vl.sets[0].meta[0].array_size = 1;
        fl.input_mask = 0x7u;
        fl.output_mask = 0x1u;
        return device.request_program(kGpuDrawSkinVert, sizeof(kGpuDrawSkinVert), kGpuDrawFrag, sizeof(kGpuDrawFrag),
                                      &vl, &fl);
    }
}

Stats &stats()
{
    static Stats s;
    return s;
}

ImageHandle render(Device &device, const MeshCache &cache, const enginedraw::GpuFrame &frame, const Options &opt)
{
    ++stats().frames;
    static const bool sparseLog = [] { const char *e = std::getenv("HALOGEN_FPLOG"); return e && std::strstr(e, "sparse"); }();
    if (sparseLog)
    { // FPLOG token sparse: a frame with under half the running mean of world draws, or no HUD
        static double mean = 0.0;
        static int logged = 0;
        size_t world = 0, skin = 0;
        for (const auto &d : frame.draws) ++(d.skinned ? skin : world);
        if (mean > 40.0 && (double(world) < 0.5 * mean || frame.hud.prims.empty()) && logged < 200)
        {
            ++logged;
            std::fprintf(stderr, "[gpudraw] sparse ef=%llu world=%zu (mean %.0f) skinned=%zu meshes=%zu hud=%zu fx=%zu"
                         " clear=%08x fbp=%u scissor=%u-%u,%u-%u\n", (unsigned long long)frame.frame, world, mean, skin,
                         frame.meshes.size(), frame.hud.prims.size(), frame.fxBatches.size(), frame.hud.clear,
                         frame.fbp, frame.scissor[0], frame.scissor[1], frame.scissor[2], frame.scissor[3]);
        }
        mean = mean == 0.0 ? double(world) : mean * 0.98 + double(world) * 0.02;
    }
    ResourceLayout vl{}, fl{};
    vl.input_mask = 0x27u;
    vl.output_mask = 0x7u;
    vl.push_constant_size = 96;
    vl.sets[0].storage_buffer_mask = 1u; // light rows of GPU-lit draws
    vl.sets[0].meta[0].array_size = 1;
    fl.input_mask = 0x7u;
    fl.output_mask = 0x1u;
    Program *prog = device.request_program(kGpuDrawVert, sizeof(kGpuDrawVert), kGpuDrawFrag, sizeof(kGpuDrawFrag),
                                           &vl, &fl);
    auto color = device.create_image(ImageCreateInfo::render_target(opt.width, opt.height, VK_FORMAT_R8G8B8A8_UNORM));
    auto depth = device.create_image(ImageCreateInfo::render_target(opt.width, opt.height, VK_FORMAT_D32_SFLOAT));
    Program *texProg = texturedProgram(device, false);
    if (texProg) prog = texProg;
    if (!prog || !color || !depth) return {};

    auto cmd = device.request_command_buffer();
    // HALOGEN_GPU_DRAW_SHADOWS=0: no blob shadows (their targets are drawn before the main pass)
    static const bool shadowsOn = [] { const char *v = std::getenv("HALOGEN_GPU_DRAW_SHADOWS"); return !v || std::atoi(v) != 0; }();
    ScratchAtlas atlas;
    if (shadowsOn && !frame.draws.empty()) atlas = drawScratch(device, *cmd, cache, frame);
    RenderPassInfo rp{};
    rp.num_color_attachments = 1;
    rp.color_attachments[0] = &color->get_view();
    rp.depth_stencil = &depth->get_view();
    rp.clear_attachments = 1;
    rp.store_attachments = 1;
    rp.op_flags = RENDER_PASS_OP_CLEAR_DEPTH_STENCIL_BIT;
    // HALOGEN_GPU_DRAW_SHIMMER=0: no heat shimmer (the pass is split around its GPU copies)
    static const bool shimmer = [] { const char *v = std::getenv("HALOGEN_GPU_DRAW_SHIMMER"); return !v || std::atoi(v) != 0; }();
    const bool grabs = shimmer && !frame.draws.empty() && !frame.hud.grabs.empty();
    if (grabs) rp.op_flags |= RENDER_PASS_OP_STORE_DEPTH_STENCIL_BIT;
    rp.clear_color[0].float32[0] = 0.10f; // no clear sprite seen (record mode, HALOGEN_GPU_2D=0)
    rp.clear_color[0].float32[1] = 0.12f;
    rp.clear_color[0].float32[2] = 0.16f;
    rp.clear_color[0].float32[3] = 1.0f;
    if (frame.hud.clear)
        for (int c = 0; c < 3; ++c) rp.clear_color[0].float32[c] = float((frame.hud.clear >> (8 * c)) & 0xFFu) / 255.0f;
    rp.clear_depth_stencil.depth = 0.0f; // reverse Z: far is 0
    cmd->begin_render_pass(rp);
    drawHud(device, *cmd, cache, frame.hud, opt, &frame.hud.under); // 2D under the 3D (status screen)
    BufferHandle cols; // per draw and mesh vertex RGBA (binding 1, location 5), from the VU lighting
    if (opt.light && !frame.draws.empty() && !frame.colors.empty())
    {
        BufferCreateInfo bi{};
        bi.domain = BufferDomain::Device;
        bi.size = frame.colors.size();
        bi.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        cols = device.create_buffer(bi, frame.colors.data());
    }
    // Frames without colours (older dumps): one 0x80 colour for every vertex (stride 0)
    static const uint8_t kGrey[4] = {0x80, 0x80, 0x80, 0x80};
    static const uint8_t kGrey16[16] = {};
    BufferHandle grey;
    if (!cols)
    {
        BufferCreateInfo bi{};
        bi.domain = BufferDomain::Device;
        bi.size = 4;
        bi.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        grey = device.create_buffer(bi, kGrey);
    }
    // Palette and light rows as one storage buffer (skinned draws and GPU-lit draws read it)
    BufferHandle pal;
    if (!frame.draws.empty() && !frame.palette.empty())
    {
        BufferCreateInfo bi{};
        bi.domain = BufferDomain::Device;
        bi.size = frame.palette.size() * sizeof(float);
        bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        pal = device.create_buffer(bi, frame.palette.data());
        if (!pal)
        { // allocation can fail on 8 GB cards next to paraLLEl-GS: skip this frame's skinned draws
            static bool warned = false;
            if (!warned) std::fprintf(stderr, "[gpudraw] palette buffer allocation failed\n");
            warned = true;
        }
    }
    // Instance 1 + 2 * row (+1: env UV): the shader lights a lit == 2 draw from its rows; 0: vertex colours
    uint32_t drawIndex = 0;
    auto bindColours = [&](const enginedraw::GpuFrame::Draw &d) -> uint32_t {
        const uint32_t cpu = opt.cpuLight && drawIndex < frame.cpuCol.size() ? frame.cpuCol[drawIndex] : ~0u;
        const uint32_t base = d.lit == 2u ? cpu : d.colBase;
        if (cols && base != ~0u) cmd->set_vertex_binding(1, *cols, VkDeviceSize(base) * 4u, 4);
        else cmd->set_vertex_binding(1, grey ? *grey : *cols, 0, 0);
        return d.lit == 2u && pal && !opt.cpuLight ? 1u + 2u * d.colBase : 0u;
    };
    if (!frame.draws.empty() && (cols || grey)) // no colour buffer (out of memory): no 3D this frame
    {
        cmd->set_program(prog);
        cmd->set_opaque_state();
        cmd->set_cull_mode(VK_CULL_MODE_NONE); // the GS has no culling
        cmd->set_depth_test(true, true);
        cmd->set_depth_compare(VK_COMPARE_OP_GREATER);
        cmd->set_primitive_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
        cmd->set_vertex_attrib(0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0);
        cmd->set_vertex_attrib(1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12);
        cmd->set_vertex_attrib(2, 0, VK_FORMAT_R32G32_SFLOAT, 24);
        cmd->set_vertex_attrib(5, 1, VK_FORMAT_R8G8B8A8_UNORM, 0);
        const Proj pj = projection(opt, frame);
        struct { float m[16], row[4], scale[4]; } pc{};
        pc.scale[0] = pj.sx;
        pc.scale[1] = pj.sy;
        pc.scale[2] = opt.near;
        const float offX = pj.offX, offY = pj.offY;
        BufferHandle noRows; // no palette: the world shader's binding still needs a buffer
        if (!pal)
        {
            BufferCreateInfo bi{};
            bi.domain = BufferDomain::Device;
            bi.size = 16;
            bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
            noRows = device.create_buffer(bi, kGrey16);
        }
        if (pal || noRows) cmd->set_storage_buffer(0, 0, pal ? *pal : *noRows);
        for (size_t di = 0; di < frame.draws.size(); ++di)
        {
            const auto &d = frame.draws[di];
            auto e = cache.entries.find(d.mesh);
            if (d.skinned) continue;
            ++stats().draws;
            if (e == cache.entries.end() || e->second.gen != d.gen) // not handed over yet
            {
                ++(e == cache.entries.end() ? stats().noMesh : stats().oldGen);
                continue;
            }
            cmd->set_vertex_binding(0, *e->second.vbo, 0, 8 * sizeof(float));
            drawIndex = uint32_t(di);
            const uint32_t inst = bindColours(d);
            cmd->set_index_buffer(*e->second.ibo, 0, VK_INDEX_TYPE_UINT32);
            std::memcpy(pc.m, d.m, sizeof(pc.m));
            std::memcpy(pc.row, d.row, 3 * sizeof(float));
            pc.row[3] = offX;
            pc.scale[3] = offY;
            cmd->push_constants(&pc, 0, sizeof(pc));
            if (texProg && !bindDrawState(*cmd, cache, d)) { ++stats().noTex; continue; }
            cmd->draw_indexed(e->second.count, 1, 0, 0, inst);
        }
        // Skinned draws (0x210 objects and characters): palette rows as one storage buffer
        Program *skin = opt.skinned && pal ? skinProgram(device) : nullptr;
        Program *texSkin = skin ? texturedProgram(device, true) : nullptr;
        if (texSkin) skin = texSkin;
        if (skin)
        {
            cmd->set_program(skin);
            cmd->set_storage_buffer(0, 0, *pal);
            for (int a = 0; a < 5; ++a)
                cmd->set_vertex_attrib(a, 0, a < 2 ? VK_FORMAT_R32G32B32_SFLOAT
                                                   : a == 2 ? VK_FORMAT_R32G32_SFLOAT : VK_FORMAT_R32G32B32A32_SFLOAT,
                                       a == 0 ? 0 : a == 1 ? 12 : a == 2 ? 24 : a == 3 ? 32 : 48);
            cmd->set_vertex_attrib(5, 1, VK_FORMAT_R8G8B8A8_UNORM, 0);
            struct { int32_t info[4]; float scale[4], off[4]; } sp{};
            sp.scale[0] = pj.sx;
            sp.scale[1] = pj.sy;
            sp.scale[2] = opt.near;
            sp.off[0] = offX;
            sp.off[1] = offY;
            // 0x220 env-map pass (GS order: before the base pass), UV from envUv instead of the mesh
            static const bool envOn = envEnabled();
            std::vector<int32_t> envOf(envOn && texSkin && !frame.envDraws.empty() ? frame.draws.size() : 0u, -1);
            for (size_t i = 0; i < frame.envDraws.size(); ++i)
                if (frame.envDraws[i].draw < envOf.size()) envOf[frame.envDraws[i].draw] = int32_t(i);
            BufferHandle envBuf;
            if (!envOf.empty() && !frame.envUv.empty())
            {
                BufferCreateInfo bi{};
                bi.domain = BufferDomain::Device;
                bi.size = frame.envUv.size() * sizeof(float);
                bi.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
                envBuf = device.create_buffer(bi, frame.envUv.data()); // null: CPU env UVs skipped
            }
            for (size_t di = 0; di < frame.draws.size(); ++di)
            {
                const auto &d = frame.draws[di];
                auto e = cache.entries.find(d.mesh);
                if (!d.skinned) continue;
                ++stats().draws;
                if (e == cache.entries.end() || e->second.gen != d.gen || e->second.stride != 16)
                {
                    ++(e == cache.entries.end() ? stats().noMesh : stats().oldGen);
                    continue;
                }
                cmd->set_vertex_binding(0, *e->second.vbo, 0, 16 * sizeof(float));
                drawIndex = uint32_t(di);
                const uint32_t inst = bindColours(d);
                cmd->set_index_buffer(*e->second.ibo, 0, VK_INDEX_TYPE_UINT32);
                sp.info[0] = d.palBase;
                sp.scale[3] = d.palScale;
                cmd->push_constants(&sp, 0, sizeof(sp));
                if (di < envOf.size() && envOf[di] >= 0)
                {
                    const auto &ed = frame.envDraws[size_t(envOf[di])];
                    enginedraw::GpuFrame::Draw env = d;
                    env.tex = ed.tex;
                    const bool cpuUv = !inst && ed.uvBase != ~0u && envBuf; // else the shader's env UV
                    if (cpuUv)
                    {
                        cmd->set_vertex_attrib(2, 2, VK_FORMAT_R32G32_SFLOAT, 0);
                        cmd->set_vertex_binding(2, *envBuf, VkDeviceSize(ed.uvBase) * 8u, 8);
                    }
                    if ((cpuUv || inst) && bindDrawState(*cmd, cache, env))
                    {
                        cmd->set_depth_test(true, false); // the base pass draws over it at the same depth
                        cmd->draw_indexed(e->second.count, 1, 0, 0, inst ? inst + 1u : 0u);
                    }
                    if (cpuUv) cmd->set_vertex_attrib(2, 0, VK_FORMAT_R32G32_SFLOAT, 24);
                }
                if (texSkin && !bindDrawState(*cmd, cache, d)) { ++stats().noTex; continue; }
                cmd->draw_indexed(e->second.count, 1, 0, 0, inst);
            }
        }
        if (atlas.img) stats().shadows += drawShadows(device, *cmd, frame, atlas, pj.sx, pj.sy, opt.near, offX, offY);
        if (grabs)
        { // the game draws the distortion after the 3D and before the particles and water
            RenderPassInfo rl = rp;
            rl.clear_attachments = 0;
            rl.load_attachments = 1;
            rl.op_flags = RENDER_PASS_OP_LOAD_DEPTH_STENCIL_BIT | RENDER_PASS_OP_STORE_DEPTH_STENCIL_BIT;
            const uint32_t copies = drawDistort(device, *cmd, frame, *color, rl, pj.sx, pj.sy, opt.near, offX, offY);
            stats().grabs += frame.hud.grabs.size();
            stats().gpuCopies += copies;
            static uint64_t logged = 0;
            if (logged++ % 600u == 0u)
                std::fprintf(stderr, "[gpudraw] shimmer ef=%llu copies=%zu resolved on the GPU=%u prims=%zu\n",
                             static_cast<unsigned long long>(frame.frame), frame.hud.grabs.size(), copies,
                             frame.hud.distort.size());
        }
        // HALOGEN_GPU_DRAW_SPRITES=0: no EE-built 3D sprites (glows around fires and lamps)
        static const bool spr = [] { const char *v = std::getenv("HALOGEN_GPU_DRAW_SPRITES"); return !v || std::atoi(v) != 0; }();
        if (spr) stats().sprites3d += frame.hud.sprites3d.size();
        if (spr) drawSprites3d(device, *cmd, cache, frame, pj.sx, pj.sy, opt.near, offX, offY);
        static const bool fx = [] { const char *v = std::getenv("HALOGEN_GPU_DRAW_FX"); return !v || std::atoi(v) != 0; }();
        if (fx) drawFx(device, *cmd, cache, frame, pj.sx, pj.sy, opt.near, offX, offY); // HALOGEN_GPU_DRAW_FX=0: off
    }
    drawHud(device, *cmd, cache, frame.hud, opt);
    drawPost(device, *cmd, cache, frame.hud);
    cmd->end_render_pass();
    cmd->image_barrier(*color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                       VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    device.submit(cmd);
    return color;
}

void lightCheck(Device &device, const MeshCache &cache, const enginedraw::GpuFrame &frame, const Options &opt)
{
    Options cpu = opt;
    cpu.cpuLight = true;
    auto a = render(device, cache, frame, opt), b = render(device, cache, frame, cpu);
    std::vector<uint8_t> pa, pb;
    if (!a || !b || !readback(device, *a, pa) || !readback(device, *b, pb) || pa.size() != pb.size()) return;
    uint64_t px = 0, over2 = 0;
    int maxd = 0;
    for (size_t i = 0; i + 4u <= pa.size(); i += 4u)
    {
        int d = 0;
        for (int c = 0; c < 3; ++c) d = std::max(d, std::abs(int(pa[i + c]) - int(pb[i + c])));
        px += d != 0;
        over2 += d > 2;
        maxd = std::max(maxd, d);
    }
    size_t gpuLit = 0;
    for (const auto &d : frame.draws) gpuLit += d.lit == 2u;
    std::fprintf(stderr, "[gpudraw] lightcheck ef=%llu draws=%zu gpu-lit=%zu pixels=%zu differ=%llu (>2: %llu) max=%d\n",
                 static_cast<unsigned long long>(frame.frame), frame.draws.size(), gpuLit, pa.size() / 4u,
                 static_cast<unsigned long long>(px), static_cast<unsigned long long>(over2), maxd);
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
