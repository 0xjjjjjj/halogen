// Engine-level draw recording (queue item 25): meshes decoded once, a per-frame draw list.
#pragma once
#include "engine_2d.h"

#include <cstdint>
#include <vector>

#include "engine_tex.h"

class PS2Runtime;
struct VU1State;

// g_vifLogFrame minus this is the present. --load-save runs make it negative: the vendor's [tmp]
// probe windows (presents 4400-6200) belong to the boot timeline and slowed the EE there.
inline int g_vifLogBias = 0;

namespace enginedraw
{
    // HALOGEN_ENGINE_DRAW=record: hook drawAddToList and drawWaitFinished; the game draws as before
    void install(PS2Runtime &runtime);
    // HALOGEN_ENGINE_DRAW=replace: VU1 start PC of the native mesh program (MSCAL 0x7ff)
    constexpr uint32_t kNativePc = 0x3FF8u;
    // Called by the native VU1 hook for kNativePc: GIF bytes of the mesh in slot ITOP
    bool emit(VU1State &st, const uint8_t *data, std::vector<uint8_t> &gif);

    // HALOGEN_GPU_DRAW: one engine frame's world polysets as GPU-ready buffers (docs/native-render.md 5)
    struct GpuFrame
    {
        uint64_t frame = 0; // engine frame (drawWaitFinished count)
        float ofx = 0, ofy = 0;      // XYOFFSET_1 in pixels (GS frontend state at capture)
        uint16_t scissor[4] = {};    // SCISSOR_1 x0, x1, y0, y1
        uint32_t fbp = 0, fbw = 0;   // FRAME_1 base (2048-word pages) and width (64-pixel units)
        struct MeshData // sent once per mesh build; the GPU keeps it until the key is rebuilt
        {
            uint64_t key = 0;          // (qwc << 32) | packet address
            uint32_t gen = 0;          // build number: a rebuilt mesh replaces the GPU copy
            uint32_t stride = 8;       // floats per vertex: 8, or 16 for skinned (0x210) meshes
            std::vector<float> vtx;    // x y z (raw s16), nx ny nz (s8), u v (texels) [, 4 rows, 4 weights]
            std::vector<uint32_t> idx; // triangle list
        };
        std::vector<MeshData> meshes; // new or rebuilt since the last frame handed over
        struct Draw
        {
            float m[4][4];   // clip rows vf1-vf4: clip = m0*x + m1*y + m2*z + m3
            float row[4];    // STROW added before the VU's divide by 16 (0 when not offset mode)
            uint64_t mesh;   // MeshData::key
            uint32_t gen, flags;
            uint32_t skinned = 0;  // 1: bone palette rows from `palette`, m and row unused
            int32_t palBase = 0;   // palette index of VU row 0 (vertex rows are VU data rows)
            float palScale = 0;    // blend weight scale (VU qword 1023.y)
            enginetex::DrawState tex; // GS texture/test/blend state at the kick (HALOGEN_GPU_DRAW_TEX)
            uint32_t colBase = 0;     // first RGBA of this draw in `colors` (one per mesh vertex)
            uint32_t lit = 0;         // 1: colours are the VU's per-vertex output at the kick
                                      // 2: the GPU lights it, colBase = its light rows in `palette`
        };
        std::vector<Draw> draws;
        std::vector<float> palette; // VU rows (vec4) of every skinned draw, copied at the kick
        std::vector<uint8_t> colors; // RGBAQ bytes (0x80 = 1.0) per draw and mesh vertex: the VU lighting
        std::vector<uint32_t> cpuCol; // HALOGEN_GPU_LIGHT_CHECK: per draw, its CPU colBase (~0u: none)
        std::vector<enginetex::TexImage> textures; // decoded since the last frame handed over
        std::vector<uint64_t> texDropped; // texture ids the tap dropped: free before adding `textures`
        // Effects (particles, shadows, water, trails): GS-window vertices, Q = 1/w (native-render.md 5)
        struct FxVertex { float x, y, z, q; uint8_t rgba[4]; float u, v; };
        struct FxBatch { uint32_t first, count, kind, prim; uint64_t alpha, test; }; // kind: FxKind
        std::vector<FxVertex> fx;         // triangle list
        std::vector<FxBatch> fxBatches;
        // Per fx batch (parallel to fxBatches): texture at the kick; texId 0 = untextured or not decoded
        struct FxTex { uint64_t texId = 0, tex0 = 0, tex1 = 0, clamp = 0; uint32_t w = 0, h = 0; };
        std::vector<FxTex> fxTex;
        // Strip batches (kind | kFxStrip) index these strip vertices; gpuTake expands them into fx
        static constexpr uint32_t kFxStrip = 0x80000000u;
        static constexpr uint32_t kFxSprite = 0x40000000u; // fxStrip pairs: the 2 corners of each sprite
        std::vector<FxVertex> fxStrip;
        std::vector<uint8_t> fxStripAdc; // per strip vertex: 1 = ADC (no triangle ends at it)
        // 0x220 env-map pass of a skinned draw: drawn before it with envUv (texels) as its UV
        struct EnvDraw { uint32_t draw = 0, uvBase = 0; enginetex::DrawState tex; };
        std::vector<EnvDraw> envDraws;
        std::vector<float> envUv; // 2 per mesh vertex of each env draw
        // GS Z (XYZF2, 24 bit) to 1/w: invw = (Z - zA) / zB, from a polyset's clip rows (0: no depth)
        float zA = 0.0f, zB = 0.0f;
        engine2d::Frame hud;        // the 2D layer (HUD primitives) of the same engine frame
    };
    bool gpuEnabled();
    // Ask the EE thread to capture the next engine frame; true once a captured frame is handed over
    bool gpuTake(GpuFrame &out);
    // Effects: GIF output of a native effect kick (engine_fx.cpp); kind 1 particles, 2 water
    void gpuFx(uint32_t kind, const uint8_t *gif, size_t bytes);
    void gpuKick240(const uint8_t *gif, size_t bytes); // native 0x240 kick: GS state for its mesh
    void gpuFxTake(GpuFrame *f); // moves the effects since the last frame end into f (null: drop)
    void gpuFxExpand(GpuFrame &f); // strip batches into fx triangles (host thread; before a dump)
    // Host GS idle: drop the loops of a particle kick's geometry tags that only gpuFx reads
    void gpuFxTrim(std::vector<uint8_t> &gif);
    // gpuFx records only while the host takes frames (latched at engine frame ends, engine_draw.cpp)
    void setFxLive(bool live);
    bool fxLive();
    const PS2Runtime *gpuRuntime();
    // The host dropped these GPU meshes (MeshCache::evict): hand them over again when next drawn
    void gpuForget(const std::vector<uint64_t> &keys);
    // The host could not create these textures: hand them over again when next drawn
    void gpuForgetTex(const std::vector<uint64_t> &ids);
    // FPLOG mem line: decoded meshes (EE side, as of the last 256-frame stats line)
    struct MemStats { uint64_t meshes = 0, meshBytes = 0, sent = 0; };
    MemStats memStats();
    // HALOGEN_GPU_DRAW_DUMP_AT=K: dump window (0 off/not yet, 1 open: write scanouts, 2 done: stop)
    int gpuDumpWindow();
}
