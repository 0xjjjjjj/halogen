// Engine-level draw recording (queue item 25): meshes decoded once, a per-frame draw list.
#pragma once
#include <cstdint>

class PS2Runtime;

namespace enginedraw
{
    // HALOGEN_ENGINE_DRAW=record: hook drawAddToList and drawWaitFinished; the game draws as before
    void install(PS2Runtime &runtime);
}
