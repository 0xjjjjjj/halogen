// Native replacements for the world VU1 microprograms (QUEUE item 24).
#pragma once
#include <atomic>
#include <cstdint>
#include <utility>
#include <vector>

struct VU1State;

// 0x220: 1-4 bone matrix palette, 3 directional lights, env UVs; two kicks around qword 0x3f6

namespace vuworld
{
    extern std::atomic<void (*)()> g_workerKickHook; // [tmp] run once on the VU1 worker's first kick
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

    // 0x230: clip matrix vf1-4, 4 point lights, optional N.L and ADC cull; one TRISTRIP kick
    // Run startPC natively; on kHandled, gif holds the PATH1 bytes its XGKICKs would send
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
        std::vector<std::pair<uint8_t, uint64_t>> state; // A+D register writes before this list
    };
    // Decode every tag of a kick sequence: A+D writes go into the next list's state
    bool decodeAll(const uint8_t *gif, size_t bytes, std::vector<DrawList> &out);
    extern uint64_t g_paths[8]; // matrix switches 1/2/3+/4 bones: 0x220 in 0-3, 0x210 in 4-7
    // Decode the first packed GIF tag of a kick (UV, RGBAQ, XYZF2) into a draw list.
    bool decode(const uint8_t *gif, size_t bytes, DrawList &out);
}
