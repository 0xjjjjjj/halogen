// Native replacements for the world VU1 microprograms (QUEUE item 24).
#pragma once
#include <cstdint>
#include <vector>

struct VU1State;

namespace vuworld
{
    // Why a kick fell back to the interpreter (counted per reason).
    enum Fallback : uint32_t
    {
        kHandled = 0,
        kLit,      // 0x230 with point lights (vf5 != 0): not native yet
        kCull,     // 0x230 with vi11 != 0 (CLIP/ADC pass): not native yet
        kOtherPc,  // program or variant without a native version
        kUnverified, // native code exists but no recording has exercised it yet
        kFallbackCount
    };

    // 0x230: clip matrix vf1-4, 4 point lights, optional N.L and ADC cull; one TRISTRIP kick.
    // 0x220: 1-4 bone matrix palette, 3 directional lights, env UVs; two kicks around qword 0x3f6.
    // Run program startPC natively on VU1 data memory and registers; on success append the
    // PATH1 bytes the program's XGKICK would send to gif and return kHandled.
    Fallback run(uint32_t startPC, VU1State &st, uint8_t *data, uint32_t dataSize, std::vector<uint8_t> &gif);

    // One GS vertex as the GIF packet carries it (packed UV, RGBAQ, XYZF2).
    struct Vertex
    {
        uint16_t u, v;             // UV in 10.4 texel units (FST=1)
        uint8_t r, g, b, a;
        uint16_t x, y;             // 12.4 fixed screen coordinates (GS primitive space)
        uint32_t z;                // 24-bit depth as XYZF2 carries it
        bool adc;                  // drawing kick disabled (strip restart)
    };
    struct DrawList
    {
        uint32_t prim = 0;         // GIF tag PRIM field (type, IIP, TME, ABE, FST...)
        std::vector<Vertex> verts;
    };
    extern uint64_t g_paths[8]; // 0x220 matrix switches: one bone, two, three or more, four
    // Decode the first packed GIF tag of a kick (UV, RGBAQ, XYZF2) into a draw list.
    bool decode(const uint8_t *gif, size_t bytes, DrawList &out);
}
