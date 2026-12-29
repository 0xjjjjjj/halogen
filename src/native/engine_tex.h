// HALOGEN_GPU_DRAW textures: a GS tap (texture uploads, TEX0/CLAMP/TEST/ALPHA) and decode to RGBA.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace enginetex
{
    // What a GPU draw needs from the GS state the game set up before the mesh's kick
    struct DrawState
    {
        uint64_t texId = 0; // TexImage::id (0: untextured or not decodable)
        uint64_t tex0 = 0, tex1 = 0, clamp = 0, alpha = 0, test = 0, texa = 0;
        uint32_t prim = 0; // PRIM of the batch's GIF tag (TME bit 4, ABE bit 6, CTXT bit 9)
        uint32_t w = 0, h = 0;
    };
    struct TexImage
    {
        uint64_t id = 0; // hash of the decoded texels: the GPU cache key
        uint32_t w = 0, h = 0;
        std::vector<uint32_t> rgba; // R | G << 8 | B << 16 | A << 24, GS alpha (0x80 = 1.0)
    };
    // HALOGEN_GPU_DRAW=1 and HALOGEN_GPU_DRAW_TEX not 0
    bool enabled();
    // Every GIF transfer (gsGifTransferObserve); returns at once when disabled
    void feed(const uint8_t *data, uint32_t size, uint32_t frame = 0);
    // With the worker: `fn` gets every fed transfer, in order, on the worker (the host's GS queue);
    // frameDone() then waits for the worker. False (fn unused) without the worker or with
    // HALOGEN_GPU_TEX_FWD=0
    bool setForward(void (*fn)(const uint8_t *data, uint32_t size, uint32_t frame));
    // GS state plus the A+D writes of `direct` (GIF bytes) and PRIM of `tag` (16 bytes or null).
    // With the worker (HALOGEN_GPU_TEX_ASYNC, default on) only texId is set, to an even ticket:
    // sync() then resolve() before use, in the same engine frame (frameDone() drops the results)
    DrawState drawState(const uint8_t *direct, size_t n, const uint8_t *tag);
    // Waits until the worker has run everything queued so far (no-op without the worker)
    void sync();
    // After sync(): replaces a pending state (even texId) by the worker's result
    void resolve(DrawState &s);
    void resolveTex(uint64_t &texId, uint32_t &w, uint32_t &h);
    // Engine frame end, after any capture: results of this frame's tickets are dropped
    void frameDone();
    // The textures of `used` (ids) not handed over yet (each id once)
    void takeNew(const std::vector<uint64_t> &used, std::vector<TexImage> &out);
    // Decode TEX0 with the tap's current CLUT/TEXA (HUD sprites); 0 when not decodable; a ticket with
    // the worker (resolveTex)
    uint64_t decodeTex0(uint64_t tex0, uint32_t &w, uint32_t &h);
    // Appends texture `id` to `out` unless it is already there (whole-frame dumps)
    bool find(uint64_t id, std::vector<TexImage> &out);
}
