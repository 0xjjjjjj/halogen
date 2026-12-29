// HUD primitives out of one frame's GS list (no runtime dependency: offline tools use it too).
#include "engine_2d.h"

#include <algorithm>

namespace engine2d
{
void classify(const std::vector<Prim> &all, Frame &out)
{
    out.prims.clear();
    out.clear = 0;
    out.post = 0;
    // Kelethin: the HUD goes into the world target (FRAME fbw 20) with ZTST ALWAYS after the 3D
    uint32_t target = 0, fbw = 0;
    size_t first3d = all.size();
    for (size_t i = 0; i < all.size(); ++i)
    {
        const Prim &p = all[i];
        const bool zte = (p.test >> 16) & 1u, always = ((p.test >> 17) & 3u) == 1u;
        if (zte && !always && p.fbw > fbw)
        {
            target = p.fbp;
            fbw = p.fbw;
            if (first3d == all.size()) first3d = i;
        }
    }
    if (!fbw) return;
    out.fbp = target;
    const Prim &w = all[first3d]; // the 3D's scissor is the image; HUD prims may clip tighter
    out.width = w.scissor[1] - w.scissor[0] + 1u;
    out.height = w.scissor[3] - w.scissor[2] + 1u;
    for (size_t i = 0; i < first3d; ++i)
    { // Kelethin: 20 untextured sprites (fog colour 39,53,56) cover the target before the 3D
        const Prim &p = all[i];
        const uint32_t rgb = uint32_t(p.v[1].rgba[0]) | uint32_t(p.v[1].rgba[1]) << 8 | uint32_t(p.v[1].rgba[2]) << 16;
        if (p.fbp == target && p.fbw == fbw && p.type == 6u && !p.tme && p.nv >= 2u) out.clear = rgb | 0xFF000000u;
        // the previous frame's copy into the shown buffer, TFX MODULATE/HIGHLIGHT by 170 (1.33x, less in fades)
        if (p.fbp != target && p.tbw == fbw && p.type == 6u && p.tme && p.nv >= 2u && p.tfx != 1u && !out.post)
            out.post = rgb | 0xFF000000u;
    }
    out.prims.reserve(all.size() - first3d); // grown from empty it copied every prim ~log n times
    for (size_t i = first3d; i < all.size(); ++i)
    {
        const Prim &p = all[i];
        const bool zte = (p.test >> 16) & 1u, always = ((p.test >> 17) & 3u) == 1u;
        if (p.fbp != target || p.fbw != fbw || (zte && !always)) continue;
        Prim q = p;
        for (uint32_t k = 0; k < q.nv; ++k)
        {
            q.v[k].x -= p.ofx + w.scissor[0];
            q.v[k].y -= p.ofy + w.scissor[2];
        }
        q.scissor[0] = uint16_t(p.scissor[0] - std::min(p.scissor[0], w.scissor[0]));
        q.scissor[1] = uint16_t(p.scissor[1] - std::min(p.scissor[1], w.scissor[0]));
        q.scissor[2] = uint16_t(p.scissor[2] - std::min(p.scissor[2], w.scissor[2]));
        q.scissor[3] = uint16_t(p.scissor[3] - std::min(p.scissor[3], w.scissor[2]));
        out.prims.push_back(q);
    }
}
}
