// Native replacements for the world VU1 microprograms (QUEUE item 24).
//
// Both programs read a batch at TOP (ITOP = vertex count N): N positions (int xyz, 12.4 fixed),
// N normals (1.15 fixed), N+2 index entries (own slot, copy source, copy dest), then a stitch
// table and GIF tags. Output records sit at 0x181 (TOP 0x27b) or 0x2fc (other buffer), tag at -1.
// Matrices and lights are already in VF registers (set by earlier setter programs).
// 0x230: vf1-4 = clip matrix; XY/Z made GS-ready by adding 526336.0 / 2^65 (bits left in the
//   mantissa); colour = vf16 (2^23-biased) + up to 4 point lights (pos SoA vf6-8, colour vf9-12,
//   range vf5/vf15, optional clamp(N.L) when vi13 masks lanes); vi11 != 0 sets ADC on vertices
//   near or off the screen edge. Records: UV (from VIF), RGBA, XYZF2; one kick (TRISTRIP, FST).
// 0x220: matrix palette from a header list (1-4 bone weights, rows in VU memory), three
//   directional lights + ambient, env-map UV from the view normal; records NOP/UV, envUV, RGBA,
//   XYZF2; kicks the records twice (two tags) around a fixed state packet at qword 0x3f6.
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
