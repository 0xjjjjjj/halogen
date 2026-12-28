// HALOGEN_DRAW_DISTANCE=ps2|wide: world cull side planes for a GPU view wider than 4:3 (item 34)
#pragma once

class PS2Runtime;

namespace drawdist
{
    // wide (default with HALOGEN_GPU_DRAW=1): hook worldTransformFrustum; ps2: nothing installed
    void install(PS2Runtime &runtime);
    // Display aspect of the GPU view now (host, any thread); <= 4:3 or 0 keeps the PS2 planes
    void setViewAspect(float aspect);
    bool wide(); // the hook is installed
}
