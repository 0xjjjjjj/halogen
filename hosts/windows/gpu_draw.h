// HALOGEN_GPU_DRAW: the engine draw list drawn with Vulkan at any size (native-render.md 5).
#pragma once
#include "device.hpp"
#include "engine_draw.h"

#include <unordered_map>

namespace gpudraw
{
    struct Options
    {
        unsigned width = 1920, height = 1080;
        float gsHalfX = 640.0f, gsHalfY = 224.0f; // GS pixels at the 4:3 frame's edges (section 3)
        float near = 1.0f;                        // reverse Z: depth = near / w
        bool fromRegs = true; // window from XYOFFSET_1 and SCISSOR_1 (HALOGEN_GPU_DRAW_SX turns it off)
        float aspect = 0.0f;  // display aspect of the target; 0 = width / height (square pixels)
        bool vtxCheck = true; // per-vertex projection check of the first frames (HALOGEN_GPU_DRAW_VTXCHECK=0: off)
        bool skinned = true;     // HALOGEN_GPU_DRAW_SKIN=0: polysets only
        bool light = true;       // HALOGEN_GPU_DRAW_LIGHT=0: vertex colour 0x80 (unlit) instead of the VU's
        uint32_t evictAge = 600; // drop GPU meshes not drawn in this many handed-over frames (0 = never)
        bool cpuLight = false;   // the EE's colours for GPU-lit draws (HALOGEN_GPU_LIGHT_CHECK's second pass)
    };
    // HALOGEN_GPU_DRAW_SIZE=WxH[,A,B], _ASPECT=A:B or float, _SX / _SY override the GS half extents
    Options optionsFromEnv();
    // GPU copies of the engine's meshes, uploaded once per build (a rebuild replaces the entry)
    struct MeshCache
    {
        struct Entry
        {
            uint32_t gen = 0, count = 0, stride = 8, bytes = 0;
            uint64_t used = 0;
            Vulkan::BufferHandle vbo, ibo;
        };
        std::unordered_map<uint64_t, Entry> entries; // never holds a null buffer
        uint64_t uploads = 0, evicted = 0, taken = 0, meshBytes = 0, texBytes = 0, upBytes = 0;
        uint64_t texDropped = 0, meshFailed = 0, texFailed = 0;
        std::vector<uint64_t> failedMeshes, failedTex; // creation failed: the engine resends them
        std::unordered_map<uint64_t, Vulkan::ImageHandle> textures; // TexImage::id; 0 = white; never null
        std::unordered_map<uint64_t, Vulkan::ImageHandle> hudUp;    // HALOGEN_HUD_UPSCALE: 4x HUD textures
        // Every handed-over frame must pass through here, rendered or not
        void upload(Vulkan::Device &device, const enginedraw::GpuFrame &frame);
        // Keys of meshes not drawn in maxAge handed-over frames, removed (tell the engine to resend them)
        std::vector<uint64_t> evict(uint64_t maxAge);
    };
    // Shader projection vs the VU's (clip / w + 2048 - XYOFFSET, ed_vtxcheck): max target-pixel error
    void vertexCheck(const Options &opt, const enginedraw::GpuFrame &frame);
    // Draws the frame; the returned image is in TRANSFER_SRC_OPTIMAL, ready to read back
    Vulkan::ImageHandle render(Vulkan::Device &device, const MeshCache &cache, const enginedraw::GpuFrame &frame,
                               const Options &opt);
    // Textures (gpu_draw_tex.cpp, HALOGEN_GPU_DRAW_TEX=0 turns them off): upload, program, per-draw state
    void uploadTextures(Vulkan::Device &device, MeshCache &cache, const enginedraw::GpuFrame &frame);
    Vulkan::Program *texturedProgram(Vulkan::Device &device, bool skinned);
    bool envEnabled(); // the 0x220 env pass and its base blend (HALOGEN_GPU_DRAW_ENV=0: off)
    // False: no texture to bind (not even white), skip the draw
    bool bindDrawState(Vulkan::CommandBuffer &cmd, const MeshCache &cache, const enginedraw::GpuFrame::Draw &d);
    // Effects pass inside render()'s render pass (gpu_draw_fx.cpp)
    void drawFx(Vulkan::Device &device, Vulkan::CommandBuffer &cmd, const MeshCache &cache,
                const enginedraw::GpuFrame &frame, float sx, float sy, float near, float offX, float offY);
    // Heat shimmer: GPU copies of the colour target sampled by the distortion prims (gpu_draw_fx.cpp);
    // ends and restarts the pass (rpLoad: load colour and depth); returns the copies resolved
    uint32_t drawDistort(Vulkan::Device &device, Vulkan::CommandBuffer &cmd, const enginedraw::GpuFrame &frame,
                         const Vulkan::Image &color, const Vulkan::RenderPassInfo &rpLoad, float sx, float sy,
                         float near, float offX, float offY);
    // Blob shadows: the game's small targets (engine2d::Frame::scratch) drawn into one atlas, outside a pass
    struct ScratchAtlas { Vulkan::ImageHandle img; uint32_t grid = 0, cell = 0, tiles = 0; };
    ScratchAtlas drawScratch(Vulkan::Device &device, Vulkan::CommandBuffer &cmd, const MeshCache &cache,
                             const enginedraw::GpuFrame &frame);
    // Then the z-tested prims that sample them (subtractive quads on the floor); returns the triangles drawn
    uint32_t drawShadows(Vulkan::Device &device, Vulkan::CommandBuffer &cmd, const enginedraw::GpuFrame &frame,
                         const ScratchAtlas &atlas, float sx, float sy, float near, float offX, float offY);
    // z-tested prims the EE built (engine2d::Frame::sprites3d: face sprites, glows), gpu_draw_fx.cpp
    void drawSprites3d(Vulkan::Device &device, Vulkan::CommandBuffer &cmd, const MeshCache &cache,
                       const enginedraw::GpuFrame &frame, float sx, float sy, float near, float offX, float offY);
    // The frame's HUD primitives over the 3D, inside render()'s pass (gpu_draw_2d.cpp)
    // The game's display copy brightness (engine2d::Frame::post) over the finished picture
    void drawPost(Vulkan::Device &device, Vulkan::CommandBuffer &cmd, const MeshCache &cache,
                  const engine2d::Frame &hud);
    // Inside a render pass: `under` opaque, then `over` blended at `alpha` (classic switch crossfade)
    void drawFade(Vulkan::Device &device, Vulkan::CommandBuffer &cmd, const Vulkan::ImageView &under,
                  const Vulkan::ImageView &over, float alpha);
    // `list`: the prims to draw (default hud.prims; hud.under before the 3D)
    void drawHud(Vulkan::Device &device, Vulkan::CommandBuffer &cmd, const MeshCache &cache,
                 const engine2d::Frame &hud, const Options &opt, const std::vector<engine2d::Prim> *list = nullptr);
    // Totals over the run (printed at exit): heat-shimmer copies resolved on the GPU, 3D sprites drawn
    struct Stats { uint64_t frames = 0, grabs = 0, gpuCopies = 0, sprites3d = 0, shadows = 0;
                   uint64_t draws = 0, noMesh = 0, oldGen = 0, noTex = 0, fxBatches = 0, fxNoTex = 0, fxDraws = 0;
                   uint64_t white = 0, untex = 0; }; // white: texture not on the host yet; untex: no state
    Stats &stats();
    // RGBA8 copy of a TRANSFER_SRC image (waits for the GPU)
    bool readback(Vulkan::Device &device, const Vulkan::Image &img, std::vector<uint8_t> &rgba);
    // HALOGEN_GPU_LIGHT_CHECK: the frame with the shader's lighting and with the EE's; prints the pixel diff
    void lightCheck(Vulkan::Device &device, const MeshCache &cache, const enginedraw::GpuFrame &frame, const Options &opt);
}
