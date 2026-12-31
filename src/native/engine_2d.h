// HALOGEN_GPU_DRAW 2D layer: the HUD's GS primitives (text, bars, map, prompts), per engine frame.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

class PS2Runtime;

namespace engine2d
{
    // One GS primitive as the game sent it (POD: dumped as-is to hud_N.bin)
    struct Prim
    {
        uint8_t type = 0, tme = 0, abe = 0, fst = 0; // PRIM type and flags
        uint8_t scanmsk = 0, pad[3] = {};            // SCANMSK MSK: 2 skips even rows, 3 odd rows
        uint32_t fbp = 0, fbw = 0, fpsm = 0, fbmsk = 0;
        uint32_t tbp0 = 0, tbw = 0, psm = 0, tw = 0, th = 0, tcc = 0, tfx = 0, cbp = 0, cpsm = 0, csa = 0;
        uint64_t alpha = 0, test = 0, clamp = 0, tex1 = 0;
        float ofx = 0, ofy = 0;   // XYOFFSET in pixels
        uint16_t scissor[4] = {}; // x0, x1, y0, y1
        uint32_t nv = 0, seq = 0; // vertex count; order within the frame
        uint64_t texId = 0;       // enginetex::TexImage id (0: none or not decoded)
        uint32_t texW = 0, texH = 0;
        struct V { float x, y, s, t, q; uint16_t u, v; uint8_t rgba[4]; } v[3] = {}; // x, y: GS pixels
    };
    // Prim::type of a TRXDIR=2 copy: tbp0/tbw/psm source, fbp (block)/fbw/fpsm destination,
    // scissor = ssax, ssay, dsax, dsay, tw x th = size (not GS PRIM fields)
    constexpr uint8_t kCopy = 0xF0;
    struct Frame
    {
        uint64_t frame = 0;
        uint32_t fbp = 0, width = 640, height = 448; // the display buffer the HUD is drawn into
        std::vector<Prim> prims;                     // HUD only, in draw order, x/y in buffer pixels
        uint32_t clear = 0; // RGBA of the game's clear (last flat sprite before the 3D); 0: none seen
        uint32_t post = 0;  // RGB of the downsample into the display buffer (0x80 = 1.0); 0: none seen
        // Heat shimmer: a TRXDIR=2 copy of a target rect (buffer pixels) to (dx, dy) of a buffer,
        // then the prims distort[first, first + count) that sample that buffer, in GS order
        struct Grab { uint16_t sx = 0, sy = 0, dx = 0, dy = 0, w = 0, h = 0; uint32_t first = 0, count = 0; };
        std::vector<Grab> grabs;
        std::vector<Prim> distort; // raw GS window x/y; z-tested, so v[k].q holds the GS Z (FST)
        // z-tested prims the EE sent (PATH2: face sprites, lamp and fire glows), raw like distort
        std::vector<Prim> sprites3d;
        std::vector<Prim> under; // 2D drawn into the target before the 3D (status-screen backdrop)
        // Blob shadows: sprites into a small target (x/y local pixels), then z-tested prims sample it
        struct Scratch { uint32_t fbp = 0, w = 0, h = 0, first = 0, count = 0; };
        std::vector<Scratch> scratch;
        std::vector<Prim> scratchPrims; // drawn into scratch[k] (first, count)
        std::vector<Prim> scratchDraws; // raw GS window x/y; STQ, so the GS Z is v[k].u | v[k].v << 16
        std::vector<uint32_t> scratchOf; // per scratchDraws entry: the scratch index it samples
    };
    // With HALOGEN_GPU_DRAW (and HALOGEN_GPU_2D unset or not 0): watch every GIF transfer
    void install(PS2Runtime &runtime);
    bool enabled();
    // Engine frame end (drawWaitFinished): closes the frame's list; dumps it when dir is non-empty
    void frameEnd(uint64_t frame, const std::string &dumpDir);
    // The newest closed frame's HUD primitives
    bool take(Frame &out);
    // HUD primitives out of one frame's raw list (the filter take() uses; for offline tools too)
    void classify(const std::vector<Prim> &all, Frame &out);
}
