// HALOGEN_GPU_DRAW: the engine draw list drawn with Vulkan at any size (native-render.md 5).
#pragma once
#include "device.hpp"
#include "engine_draw.h"

namespace gpudraw
{
    struct Options
    {
        unsigned width = 1920, height = 1080;
        float gsHalfX = 640.0f, gsHalfY = 224.0f; // GS pixels at the 4:3 frame's edges (section 3)
        float near = 1.0f;                        // reverse Z: depth = near / w
    };
    // HALOGEN_GPU_DRAW_SIZE=WxH, HALOGEN_GPU_DRAW_SX / _SY override the GS half extents
    Options optionsFromEnv();
    // Draws the frame; the returned image is in TRANSFER_SRC_OPTIMAL, ready to read back
    Vulkan::ImageHandle render(Vulkan::Device &device, const enginedraw::GpuFrame &frame, const Options &opt);
    // RGBA8 copy of a TRANSFER_SRC image (waits for the GPU)
    bool readback(Vulkan::Device &device, const Vulkan::Image &img, std::vector<uint8_t> &rgba);
}
