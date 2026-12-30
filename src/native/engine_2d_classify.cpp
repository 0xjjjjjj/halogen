// HUD primitives out of one frame's GS list (no runtime dependency: offline tools use it too).
#include "engine_2d.h"

#include <algorithm>
#include <cmath>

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
    out.under.clear();
    out.scratch.clear();
    out.scratchPrims.clear();
    out.scratchDraws.clear();
    out.scratchOf.clear();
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
    // The image is the union of the target's scissors: in cutscenes the 3D is clipped to the
    // letterbox band (42-373) and the bars and subtitles are drawn outside it, full height
    struct { uint16_t scissor[4]; } w{{all[first3d].scissor[0], all[first3d].scissor[1], all[first3d].scissor[2],
                                       all[first3d].scissor[3]}};
    // Clamped to the displayed frame: dialog windows set a scissor far past it, which shrank the HUD
    const uint16_t maxX = uint16_t(std::max<uint32_t>(w.scissor[1], fbw * 64u - 1u));
    const uint16_t maxY = std::max<uint16_t>(w.scissor[3], 447u);
    for (const Prim &p : all)
        if (p.fbp == target && p.fbw == fbw)
        {
            w.scissor[0] = std::min(w.scissor[0], p.scissor[0]);
            w.scissor[1] = std::min(maxX, std::max(w.scissor[1], p.scissor[1]));
            w.scissor[2] = std::min(w.scissor[2], p.scissor[2]);
            w.scissor[3] = std::min(maxY, std::max(w.scissor[3], p.scissor[3]));
        }
    out.width = w.scissor[1] - w.scissor[0] + 1u;
    out.height = w.scissor[3] - w.scissor[2] + 1u;
    auto toWindow = [&w](const Prim &p) { // buffer pixels relative to the window, scissor likewise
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
        return q;
    };
    for (size_t i = 0; i < first3d; ++i)
    { // Kelethin: 20 untextured sprites (fog colour 39,53,56) cover the target before the 3D
        const Prim &p = all[i];
        const uint32_t rgb = uint32_t(p.v[1].rgba[0]) | uint32_t(p.v[1].rgba[1]) << 8 | uint32_t(p.v[1].rgba[2]) << 16;
        const bool tall = p.nv >= 2u && std::fabs(p.v[1].y - p.v[0].y) * 4.0f >= float(out.height) * 3.0f;
        // only a full-height flat sprite is the clear (the status screen's green slot highlight is not)
        if (p.fbp == target && p.fbw == fbw && p.type == 6u && !p.tme && tall) out.clear = rgb | 0xFF000000u;
        // status screen: the backdrop, panels and grid go into the target before the 3D model
        const bool z = ((p.test >> 16) & 1u) && ((p.test >> 17) & 3u) != 1u;
        if (p.fbp == target && p.fbw == fbw && (p.tme || !tall) && p.nv >= 2u && !z && p.type != kCopy)
            out.under.push_back(toWindow(p));
        // the previous frame's copy into the shown buffer, TFX MODULATE/HIGHLIGHT by 170 (1.33x, less in fades)
        if (p.fbp != target && p.tbw == fbw && p.type == 6u && p.tme && p.nv >= 2u && p.tfx != 1u && !out.post)
            out.post = rgb | 0xFF000000u;
    }
    out.prims.reserve(all.size() - first3d); // grown from empty it copied every prim ~log n times
    uint32_t grabDst = ~0u; // destination block of the last copy out of the target
    std::vector<uint32_t> drawnTo; // blocks of other targets drawn this frame (scratch: not decodable)
    auto drawn = [&](uint32_t tbp) { return std::find(drawnTo.begin(), drawnTo.end(), tbp) != drawnTo.end(); };
    std::vector<uint8_t> sampled; // per scratch: a draw has sampled it (the next prim into it starts a new one)
    auto lastScratch = [&](uint32_t fbp) {
        for (size_t k = out.scratch.size(); k-- > 0;)
            if (out.scratch[k].fbp == fbp) return int(k);
        return -1;
    };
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
        if (p.fbp != target && p.fbw <= 4u && p.nv >= 2u)
        { // blob shadows (modelDrawShadow): a clear and blob sprites into a 128x128 target
            int k = lastScratch(p.fbp);
            if (k < 0 || sampled[size_t(k)])
            {
                Frame::Scratch sc;
                sc.fbp = p.fbp;
                sc.w = p.scissor[1] + 1u;
                sc.h = p.scissor[3] + 1u;
                sc.first = static_cast<uint32_t>(out.scratchPrims.size());
                k = int(out.scratch.size());
                out.scratch.push_back(sc);
                sampled.push_back(0);
            }
            Prim q = p;
            for (uint32_t j = 0; j < q.nv; ++j)
            {
                q.v[j].x -= p.ofx;
                q.v[j].y -= p.ofy;
            }
            out.scratchPrims.push_back(q);
            ++out.scratch[size_t(k)].count;
        }
        if (zte && !always && p.tme && p.fbp == target && !p.fst && p.nv == 3u && (p.tbp0 & 31u) == 0u)
        { // then a z-tested STQ quad samples it onto the floor (ALPHA 0xa1: subtractive)
            const int k = lastScratch(p.tbp0 / 32u);
            if (k >= 0 && out.scratch[size_t(k)].count)
            {
                out.scratchDraws.push_back(p);
                out.scratchOf.push_back(uint32_t(k));
                sampled[size_t(k)] = 1;
                continue;
            }
        }
        if (p.fbp != target && !drawn(p.fbp * 32u)) drawnTo.push_back(p.fbp * 32u);
        if (zte && !always && p.fbp == target && p.fbw == fbw && p.fst && p.nv >= 2u && (!p.tme || !drawn(p.tbp0)))
        { // only z-tested prims the tap kept reach here besides the first 3D one (no texture: skip it)
            if (p.tme && i != first3d) out.sprites3d.push_back(p);
            continue;
        }
        if (p.fbp != target || p.fbw != fbw || (zte && !always)) continue;
        out.prims.push_back(toWindow(p));
    }
}
}
