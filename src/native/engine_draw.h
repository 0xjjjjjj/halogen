// Engine-level draw recording (queue item 25): meshes decoded once, a per-frame draw list.
#pragma once
#include <cstdint>
#include <vector>

class PS2Runtime;
struct VU1State;

namespace enginedraw
{
    // HALOGEN_ENGINE_DRAW=record: hook drawAddToList and drawWaitFinished; the game draws as before
    void install(PS2Runtime &runtime);
    // HALOGEN_ENGINE_DRAW=replace: VU1 start PC of the native mesh program (MSCAL 0x7ff)
    constexpr uint32_t kNativePc = 0x3FF8u;
    // Called by the native VU1 hook for kNativePc: GIF bytes of the mesh in slot ITOP
    bool emit(VU1State &st, const uint8_t *data, std::vector<uint8_t> &gif);
}
