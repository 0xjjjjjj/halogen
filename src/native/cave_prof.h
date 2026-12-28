// HALOGEN_CAVELOG=1 (item 28): 30 fps mode, lights, GS transfers, VU1 every 5 s; HALOGEN_CAVE_WARP
#pragma once
#include <cstdint>

class PS2Runtime;

namespace caveprof
{
    // Chains hooks over whatever is registered, so install it after the other hook layers
    void install(PS2Runtime &runtime);
    // Native VU1 outcome per kick: reason 0 = native, else vuworld::Fallback (interpreted)
    void noteVu1(uint32_t startPC, uint32_t reason);
}
