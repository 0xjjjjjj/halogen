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
    };
    // HALOGEN_GPU_DRAW_SIZE=WxH, HALOGEN_GPU_DRAW_SX / _SY override the GS half extents
    Options optionsFromEnv();
    // GPU copies of the engine's meshes, uploaded once per build (a rebuild replaces the entry)
    struct MeshCache
    {
        struct Entry { uint32_t gen = 0, count = 0; Vulkan::BufferHandle vbo, ibo; };
        std::unordered_map<uint64_t, Entry> entries;
        uint64_t uploads = 0;
        // Every handed-over frame must pass through here, rendered or not
        void upload(Vulkan::Device &device, const enginedraw::GpuFrame &frame);
    };
    // Draws the frame; the returned image is in TRANSFER_SRC_OPTIMAL, ready to read back
    Vulkan::ImageHandle render(Vulkan::Device &device, const MeshCache &cache, const enginedraw::GpuFrame &frame,
                               const Options &opt);
    // RGBA8 copy of a TRANSFER_SRC image (waits for the GPU)
    bool readback(Vulkan::Device &device, const Vulkan::Image &img, std::vector<uint8_t> &rgba);
}
