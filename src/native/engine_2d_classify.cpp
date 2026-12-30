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
    out.grabs.clear();
    out.distort.clear();
    out.sprites3d.clear();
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
    uint32_t grabDst = ~0u; // destination block of the last copy out of the target
    std::vector<uint32_t> drawnTo; // blocks of other targets drawn this frame (scratch: not decodable)
    auto drawn = [&](uint32_t tbp) { return std::find(drawnTo.begin(), drawnTo.end(), tbp) != drawnTo.end(); };
    for (size_t i = first3d; i < all.size(); ++i)
    {
        const Prim &p = all[i];
        const bool zte = (p.test >> 16) & 1u, always = ((p.test >> 17) & 3u) == 1u;
        if (p.type == kCopy)
        { // heat shimmer (drawDistortionParticles): a rect of the target into a small buffer
            grabDst = ~0u;
            if (p.tbp0 != target * 32u || p.tbw != fbw || !p.tw || !p.th) continue;
            grabDst = p.fbp;
            if (!drawn(p.fbp)) drawnTo.push_back(p.fbp);
            Frame::Grab g;
            g.sx = p.scissor[0];
            g.sy = p.scissor[1];
            g.dx = p.scissor[2];
            g.dy = p.scissor[3];
            g.w = static_cast<uint16_t>(p.tw);
            g.h = static_cast<uint16_t>(p.th);
            g.first = static_cast<uint32_t>(out.distort.size());
            out.grabs.push_back(g);
            continue;
        }
        if (grabDst != ~0u && p.tme && p.fst && p.tbp0 == grabDst && p.fbp == target && p.nv == 3u)
        {
            out.distort.push_back(p);
            ++out.grabs.back().count;
            continue;
        }
        if (p.fbp != target && !drawn(p.fbp * 32u)) drawnTo.push_back(p.fbp * 32u);
        if (zte && !always && p.fbp == target && p.fbw == fbw && p.fst && p.nv >= 2u && (!p.tme || !drawn(p.tbp0)))
        { // only z-tested prims the tap kept reach here besides the first 3D one (no texture: skip it)
            if (p.tme && i != first3d) out.sprites3d.push_back(p);
            continue;
        }
        if (p.fbp != target || p.fbw != fbw || (zte && !always)) continue;
        Prim q = p;
        for (uint32_t k = 0; k < q.nv; ++k)
        {
            q.v[k].x -= p.ofx + w.scissor[0];
            q.v[k].y -= p.ofy + w.scissor[2];
        }
        if (q.scanmsk >= 2u && (w.scissor[2] & 1u)) q.scanmsk ^= 1u; // SCANMSK parity is of the window row
        q.scissor[0] = uint16_t(p.scissor[0] - std::min(p.scissor[0], w.scissor[0]));
        q.scissor[1] = uint16_t(p.scissor[1] - std::min(p.scissor[1], w.scissor[0]));
        q.scissor[2] = uint16_t(p.scissor[2] - std::min(p.scissor[2], w.scissor[2]));
        q.scissor[3] = uint16_t(p.scissor[3] - std::min(p.scissor[3], w.scissor[2]));
        out.prims.push_back(q);
    }
}
}
