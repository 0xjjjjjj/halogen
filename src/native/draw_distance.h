// HALOGEN_DRAW_DISTANCE=ps2|wide: world cull side planes for a GPU view wider than 4:3 (item 34)
#pragma once

class PS2Runtime;

namespace drawdist
{
    // wide (default with GPU_DRAW=1): hook worldTransformFrustum; pgsWide (core): also the projection
    void install(PS2Runtime &runtime, bool pgsWide = false);
    // Display aspect of the GPU view now (host, any thread); <= 4:3 or 0 keeps the PS2 planes
    void setViewAspect(float aspect);
    bool wide(); // the hook is installed
    // HALOGEN_PGS_WIDESCREEN: view and particle x focal times s (4:3 / aspect); 1 = the PS2's
    void setSqueeze(float s);
}
