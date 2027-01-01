# Native render: drawing at the engine level (queue item 25)

Goal: stop pushing every world vertex through VIF -> VU1 -> GS -> CPU raster (~70% of a frame).
Hook the engine's own draw calls, decode each stored mesh once, and draw a per-frame list of
(mesh, transform, material) on a GPU. The exact emulated path stays as the reference ("original").

Status (2026-12-26): step 1 (world polysets) recorded and validated geometrically. Code:
`src/native/engine_draw.cpp` (`HALOGEN_ENGINE_DRAW=record`), raster `tools/enginedraw/ed_raster.cpp`.

## 1. The world draw path

`drawWorldPolyset__FP12_worldHeaderP13PolysetHeaderi` (0x179b40-0x17a60c), one call per visible
chunk. a0 = `_worldHeader*`, a1 = `PolysetHeader*` (kept in $s0), a2 = int (sent as VIF ITOP).

### PolysetHeader (the chunk record)

| off | type | meaning (source) |
|---|---|---|
| +0x00 | u32 | address of the chunk's stored VIF packet (REF tag ADDR, 0x17a500) |
| +0x04 | u32 | its size in qwords (REF tag QWC, 0x17a508) |
| +0x08..+0x1c | 6 floats | bounding data, read by the caller's cull (render-calls-charcreate.md) |
| +0x20 | u32 | byte offset of the texture inside its cell's table (0x179c20) |
| +0x24 | u32 | flags, below |
| +0x28/2c/30 | s32 x3 | chunk translation, sent as STROW (0x17a4a8) |
| +0x34 | s16 | texture cell; 0 = nothing to draw (0x179c00) |
| +0x36 | s16 | cosine (Q15), or the quarter-turn code in bits 0-2 when flag 0x1 |
| +0x38 | s16 | sine (Q15) |

Flags (+0x24): 0x1 quarter turns, 0x10 environment map (6 matrix rows, ALPHA_2 set), 0x40
mirrored, 0x80/0x800/0x4000/0x8000 other draw paths (func_178ac0, drawWorldObject 0x179248, ...),
0x100/0x2000/0x200 light setup variants (func_13e160 with -0xe6/+0xe6/0), 0x200 late layer (list 4),
0x400 alpha tested (TEST_1 0x582f5 instead of 0x587f4).

Texture: `_texture* = *(0x355c70 + 4*cellIndex[cell]) + record[0x20]` where cellIndex is the
byte table at 0x34c030 (0x179c0c-0x179c30); if its +0x14 is 0 the texture is requested
(texCacheData 0x1727e0) and the chunk is skipped this frame.

### The chain it builds (recorded at drawAddToList, ra = 0x17a5f4)

drawWorldPolyset ends with `drawAddToList(chain, list, _texture*, 0, 0)` (0x15eb80, 0x17a5ec):
list = 4 for the late layer else 0. The chain, as recorded in Kelethin:

```
CNT  FLUSH, DIRECT 5: GIF A+D x4: TEXFLUSH, TEX0_1 = 0 (filled later by the texture cache),
                      ALPHA_1 (1 or 2), TEST_1 (0x582f5 alpha-tested / 0x587f4)
     ITOP a2
     UNPACK V4-32 x4 (x6 with env) to TOPS+0: the clip matrix rows vf1..vf4 (+ env rows)
     MSCAL 0x16; UNPACK V4-16 x4 (lights); MSCAL 0x0e; UNPACK V4-32 x6; MSCAL 0x04  (func_13e160/230)
     ITOP 0/1; MSCAL 0x34
     STROW tx, ty, tz, 0
REF  record[0], record[4]   -> the stored packet (per chunk, never rewritten)
[CNT MSCAL 0x3c when levelOptions & 1] END
```

Matrix rows 0-1 are the camera rows 0x37ef70 rotated by the chunk's cos/sin or quarter-turn
(0x179e40-0x17a128); rows 2-3 are copied (0x17a12c). Lane 2 is scaled to ~1e17 for the VU's
2^65 depth bias; lane 3 is w.

### The stored packet (VU1 program 0x230, MSCAL 0x46)

Head: 3 NOPs, DIRECT 3 (chunk A+D state). Then per batch (n vertices, typically 39-41):

| VIF op | VU address | content |
|---|---|---|
| ITOP n, STMOD 1 | | offset mode for the positions only |
| UNPACK V3-16 n | TOPS+0 | positions, s16 + STROW row; the VU divides by 16 |
| STMOD 0, UNPACK V3-8 n | TOPS+n | normals (s8) |
| UNPACK V3-16 n+2 | TOPS+2n | index rows (own slot, copy source, copy dest) |
| UNPACK V4-16 k | TOPS+3n+2 | stitch rows: count, then (a -> b, s -> d) copies |
| UNPACK V4-32 1 | after stitch | the GIF tag: TRISTRIP, NLOOP strip length, NREG 3 (UV, RGBAQ, XYZF2) |
| MSCAL 0x46 | | program 0x230 runs |
| STCYCL 3/1, UNPACK V2-16 NLOOP | other TOPS+0x81 | UVs (10.4 texels) straight into the running batch's output records |

The UVs follow the MSCAL: the TOPS swap makes TOPS+0x81 the output area (0x181 or 0x2fc) of the
program just started, as `vu_world.cpp` run230 computes `out` from `top`.

### How a chunk becomes triangles

Replay of the 0x230 loop (`vu_world.cpp` run230, unlit path): the loop is software-pipelined, so
index row k stores vertex k-2 into output record `own/3`, after copying record `src/3` to
`dst/3`; then the stitch rows copy a -> b and s -> d. Bit 15 of a slot value is the ADC bit of that
output vertex. The strip is the NLOOP output records in order: record r has position slot[r] and
UV r; a vertex without ADC closes triangle (r-2, r-1, r). Mesh vertices are deduplicated on
(position, UV).

Per vertex the VU computes `clip = vf1*x + vf2*y + vf3*z + vf4` with `x,y,z = (s16 + row)/16`,
then `s = clip.xyz / clip.w` and the GS gets `s + 2048` (12.4 via the 526336.0 float bias).
Colour: unlit = constant qword 1020 (0x80 grey); lit path = 4 point lights (vf5 != 0), optional
N.L; cull pass (vi11 != 0) sets ADC on vertices outside +-1000 (a GPU clips instead).

### State a shader needs

- transform: the 4 recorded rows (already camera * chunk rotation); translation via `row`.
- texture: TEX0 is 0 in the chain; the texture cache fills it at kick time. For a GPU path the
  `_texture*` (recorded) or the disc's .TEX lumps by (cell, offset) are the key; RAM decode is
  still open (docs/PARKING.md item 2).
- blend: ALPHA_1 = 1 (opaque-ish) or 2; late layer (flag 0x200) draws after the rest.
- alpha test: TEST_1 0x582f5 (flag 0x400) vs 0x587f4.
- lighting: the light UNPACKs (V4-16 x4, V4-32 x6) and lightVU0 state; approximate first.
- fog: not yet located in this chain (the chunk's DIRECT 3 head may carry FOGCOL/TEX1).

## 2. Mesh cache and draw list (`HALOGEN_ENGINE_DRAW=record`)

- Hooks: drawAddToList (0x15eb80), recording only calls whose $ra is 0x17a5f4; drawWaitFinished
  (0x15faa0) ends the frame. Both call the original: the game draws exactly as before. Without
  the variable nothing is registered (default and deterministic modes unchanged).
- Cache: keyed by the stored packet address; an entry is kept while qwc and an FNV hash of the
  first and last 64 bytes match, else rebuilt (level change). Each mesh holds s16 positions, s8
  normals, (position, u, v) vertices and a u32 triangle list. Batches that are not the 6-unpack
  0x230 shape are counted as skipped (9 batches in all of Kelethin's 21 meshes).
- Draw item (232 bytes): packet, qwc, record, flags, `_texture*`, list, record +0x34 and +0x20,
  STROW row, 4-6 matrix rows, up to 8 A+D writes.
- Files in `HALOGEN_ENGINE_DRAW_DIR` (default /tmp/enginedraw) for present frames in
  `HALOGEN_ENGINE_DRAW_FRAMES=a-b`: `frame_N.edf` ("EDF1", frame, count, item size, items) and
  `meshes.bin` (each mesh once: "EDM1", key, qwc, check, offset mode, counts, arrays).
- Kelethin (s10:0, f3000): 36 world draws per frame, 21 meshes built once, ~21k triangles;
  7990 cache hits and 0 rebuilds over the run.

### Every engine draw goes through drawAddToList

drawAddToList is the single submission point, so one hook plus a dispatch on $ra covers the
frame. Kelethin s10:0, one engine frame near f2930 (calls by caller):

| calls | caller ($ra) | | calls | caller ($ra) |
|---|---|---|---|---|
| 144 | drawWorldObject (0x179b14) | | 4 | _textureDrawColor (0x16e844) |
| 36 | drawWorldPolyset (0x17a5f4) | | 4 | fontEnd (0x17307c) |
| 23 | textureDrawSuperColor (0x16ebd8) | | 4 | draw (0x15d4a8) |
| 13 | modelDraw (0x16b5dc) | | 3 | modelDrawShadow (0x16ae1c) |
| 7 | modelDrawAttachment (0x16c210) | | 2 | draw (0x15dcbc) |
| 5 | drawSingleParticles (0x182894) | | 1 each | P_DrawParticles, drawTrails, drawDistortionParticles, floorDraw, draw (0x15cf3c) |

Placed scenery (drawWorldObject) outnumbers the polysets 4:1. Its chain (recorded as kind 2,
not decoded yet): DIRECT 5 state, UNPACK V4-32 x4 to 0 (clip matrix), MSCAL 0x02, UNPACK V4-32 x3
(bone/object matrix), MSCAL 0x10, UNPACK V4-16 x5 (lights), MSCAL 0x24, then REF to the model
packet. That packet is program 0x210 (MSCAL 0x42): per batch pos V3-16, nrm V3-8, idx V3-16 n+2,
**V4-8 k (matrix switches)**, stitch V4-16, GIF tag, MSCAL 0x42, then STCYCL 3/1 UVs. The same
replay applies, with the bone palette from the V4-8 rows (vu_world.cpp run210).

The 9 skipped polyset batches all call MSCAL 0x48 (program 0x240), not 0x230.

## 3. Reference raster and comparison

`g++ -O2 -std=c++17 -o /tmp/ed_raster tools/enginedraw/ed_raster.cpp`, then
`ed_raster meshes.bin frame_003000.edf OUT frame_003001_S.ppm 0.5 320 224`: depth-tested
triangles with a 16-texel UV checker and N.L shade, an edge overlay on the scene buffer, and a
score (mean scene gradient under our edges).

Result, s10:0 f3000 against the HALOGEN_A12FULL scene buffer: the platform, rails, posts, stairs,
upper walkways and trunks line up with the left 640 px page of the 1280 px scene dump at
`x = s/2 + 320, y = s.y + 224`; best edge shift (-2, 0) px, score 23.0 at 0,0 vs 20.1 shifted.
Vertex-exact check (`tools/enginedraw/ed_vtxcheck.py`, with `HALOGEN_DL_REC` of the first 60
0x230 kicks of f2940): the recorded rows equal the VU's vf1-vf4 exactly in all 60 kicks, and all
3892 XYZF2 vertices the VU sent match a vertex projected from the cache within 1/16 px (994
bit-exact, the rest one 12.4 unit off: float rounding of the 526336.0 bias add).
Open: why x needs the factor 1/2 (s.x spans about +-640 on screen, y +-224): the scene dump's
layout or a 1280-wide draw window; it does not affect the decode
(the matrix and GS X agree, so it is the scene dump's layout).

## 3b. Replace mode (`HALOGEN_ENGINE_DRAW=replace`, 2026-12-26)

- At drawAddToList the chunk's REF tag (the stored packet) is rewritten in place to CNT qwc 0
  with VIF codes ITOP slot, MSCAL 0x7ff. The setup (DIRECT state, matrix, lights, STROW, setup
  programs 0x16/0x0e/0x04/0x34) still runs; the packet's unpacks and program 0x230 do not.
- The vendor adds PC 0x3ff8 to the native list when the variable is set; `HalogenNativeVu1`
  hands it to `enginedraw::emit`, which returns the GIF bytes 0x230 would send: the packet's
  DIRECT state, then per batch the stored GIF tag and NLOOP records (UV; colour qword 1020 or
  4 point lights; XYZF2 from vf1-vf4 with the 526336.0 / 2^65 float bias; slot value with ADC;
  the cull guard band when vi11 != 0). They go to the GS as PATH1, in chain order, so TEX0 from
  the texture cache, ALPHA, TEST and the textures are the game's own on both hosts.
- Meshes with a non-0x230 batch (program 0x240) keep their REF. Slot ring: 1024 entries.
- Lights: falloff `clamp((d^2 - vf5) * vf15, 0, 1)` per light, colours vf9-12 added to the
  base, clamped to the biased 0-255 range. N.L is not applied (the lit path's optional pass).
- Not done: fog (no FGE seen in these chunks), N.L, program 0x240, world objects (0x210).

Gate results, Kelethin s10:0, HOSTCLOCK (frames not deterministic, so two exact runs give the
noise floor):

| pair at f3000 | mean abs | pixels > 16 | pixels > 48 |
|---|---|---|---|
| exact vs replace | 1.16 | 1.60% | 0.53% |
| exact vs exact | 1.03 | 1.73% | 0.65% |

Visible differences beyond the noise: one-level speckle (rounding) and a small patch at the top
of the stairs. VU1 (HALOGEN_VUSTAT, no NATIVE_VU): program 0x230 runs per ~55 engine frames
15290 -> 0; cycles per engine frame 1.58M -> 1.36M; 0x210/0x220 unchanged (objects, characters).
Engine fps, HOSTCLOCK + NATIVE_IOP + NATIVE_VU=0x230,0x220,0x210 + GS_NORASTER, two runs each:
t 100-145 s 12.6/13.1 -> 14.1/13.7; t 215-300 s 8.1/8.4 -> 8.8/8.7 (the scene slows after
~160 s in all four runs). About +6-8%: with NATIVE_VU the 0x230 kicks were already native, so
the gain is the VIF unpacks and the per-kick work; world objects are the next, larger share.

## 3c. World objects (0x210) in replace mode (2026-12-26)

- drawWorldObject chains (setup: DIRECT, 4 rows to 0, MSCAL 0x02, 3 rows, MSCAL 0x10, 5 light
  rows, MSCAL 0x24) end in one REF per model packet (Kelethin: 1 REF; faydark1: some have 2).
  Each REF to an all-0x210 packet is rewritten like the polysets' (slot + MSCAL 0x7ff).
- Batch: pos V3-16, nrm V3-8, idx V3-16 (n+2), V4-8 header (USN bytes), stitch V4-16, tag,
  MSCAL 0x42, uv. Index rows store the copy before the own vertex (own wins, unlike 0x230).
- Header walk (run210): entry (m0, w0, m1, n). m1 = 0xff: palette rows m0..m0+3 for the next n
  vertices. Otherwise one vertex blends rows m0 * w0 + m1 * w1 (weights * qword 1023.y); if
  w0 + w1 != 255 the next entry adds bones 3 and 4. Palette rows are already clip space.
- Colour: vf5 + sum over lights l of vf(9+l) * max(vf6..8[l] . (M3x3 * n/32768), 0), capped
  at qword 1023.w. Cull guard band when qword 1022.w != 0. The 0x21f0 variant (1019.w) never
  occurred in these runs (counter `variant`).

Gate (HOSTCLOCK; frames at present 5000 with both runs in play mode):

| pair | mean abs | pixels > 16 | pixels > 48 |
|---|---|---|---|
| Kelethin exact vs exact (noise) | 0.59 | 1.01% | 0.38% |
| Kelethin exact vs replace | 1.59 | 2.20% | 0.34% |
| faydark1 exact vs replace (f5000) | 1.61 | 1.91% | 0.29% |
| faydark1 exact vs replace (f4000) | 1.10 | 0.76% | 0.21% |

Large differences stay at the noise floor; the extra small ones are 1-3 level colour rounding
across lit geometry and the point-light pool by the player (no N.L on lit polysets). In
faydark1 the moving NPCs differ between runs, as in the noise pair.

VU1 interpreter (HALOGEN_VUSTAT, no NATIVE_VU, Kelethin): per engine frame 0x230 278 -> 0 and
0x210 672 -> 219 runs (all world-object REFs replaced: 36721 of 36722; the rest are modelDraw
and attachments), 0x220 unchanged; VU1 cycles per engine frame 1.52M -> 0.74M; engine frames per
500 present frames 47-55 -> 81-96 in that interpreter configuration. faydark1: 74 of 586 object
REFs stay (packets with non-0x210 batches), 198 of 12233 polyset REFs stay (program 0x240).

Engine fps (HOSTCLOCK + NATIVE_IOP + NATIVE_VU=0x230,0x220,0x210 + GS_NORASTER, Kelethin,
two runs each): t 80-160 s 13.85 / 13.00 -> 14.64 / 14.63; t 225-300 s 9.47 / 9.42 ->
11.09 / 11.33 (+18% in the slower phase).

Default path: the det charcreate command (QUEUE References) with HALOGEN_ENGINE_DRAW unset gives
102 frames (4800-4850) byte-identical to the native-IOP agent's det baseline /tmp/frames_io_detbase.

## 3d. Characters, N.L, program 0x240 (2026-12-26)

- modelDraw (drawAddToList $ra 0x16b5dc) and modelDrawAttachment (0x16c210) chains are handled
  like world objects: each REF to an all-0x210 packet is answered from the cache, with the pose
  palette the chain's setup left in VU memory, so no pose decoding is needed. Kelethin (one run):
  models 6786 of 8600 REFs replaced, attachments 255 of 1780; the rest hold 0x220 (env-mapped)
  batches and stay on the exact path. `HALOGEN_ENGINE_DRAW_KINDS` bits: 1 polysets, 2 objects,
  4 models, 8 attachments (default 15).
- Lit 0x230 N.L (run230Lit 0x2c90): for the lights in vi13's lane mask, the light vector is
  scaled to length 255 (RSQRT 255), dotted with the s8/32768 normal, clamped to [vf18, 1] and
  multiplied into the falloff before the final min 1. The light pool by the player now matches.
- Program 0x240 (B 0x3100, read with tools/vudis.py): the lit 0x230 loop plus UVs computed
  per vertex (FTOI4 of rows vf14/vf17 times the position, plus 0.07 * position.xy) and a second
  pass: XGKICK of the records, XGKICK of a stored packet at 0x3f6, then the same records again
  with a second tag (two-layer chunks). Not native yet.

Gate (HOSTCLOCK, present f5000, both runs in play mode):

| pair | mean abs | pixels > 16 | pixels > 48 |
|---|---|---|---|
| Kelethin exact vs exact (noise) | 0.52 | 1.04% | 0.41% |
| Kelethin exact vs replace | 1.38 | 1.65% | 0.50% |
| faydark1 exact vs replace | 1.50 | 1.75% | 0.63% |

Remaining differences: 1-3 level rounding, NPCs that moved (an NPC on the Kelethin stairs, the
faydark1 orcs), the HUD bars. VU1 interpreter per engine frame (Kelethin, HALOGEN_VUSTAT):
0x230 280 -> 0, 0x210 710 -> 12.5, 0x220 171 -> 167; cycles 1.59M -> 0.49M; engine frames per
500 present frames 43-49 -> 135-154.

Engine fps (HOSTCLOCK + NATIVE_IOP + NATIVE_VU=0x230,0x220,0x210,0x3ce0,0xf0,0x20,0x10,0x180,
0x1d0,0x60 + GS_NORASTER, Kelethin, two runs each): t 80-160 s 14.72 / 14.51 -> 18.63 / 18.54;
t 225-300 s 10.23 / 10.28 -> 14.54 / 14.54 (+42% in the slower phase).
Det charcreate with replace unset (ff660b5): 4800-4850 byte-identical to /tmp/frames_io_detbase.
Open: character packets fail the cache's identity check often (9906 builds for 211 live meshes
in 300 s): their packets are rewritten in place, so they are decoded again; a cheaper key
(model header + LOD) would avoid the rebuilds.

## 3e. Cache key and 0x220 in replace mode (2026-12-26, round 4)

- Cache key is now (address, qwc). The 9906 rebuilds of round 3 were one packet sent at
  several lengths (LODs) evicting itself. What still rebuilds (about 1300 in 300 s, logged with
  HALOGEN_ENGINE_DRAW_LIST) are small packets (qwc 16-18 at 0x6a0000-0x6d0000) whose vertex
  bytes the CPU rewrites every frame; they are re-decoded, which is correct and cheap.
- 0x220 batches (MSCAL 0x44) take the 0x210 decode with a 2-qword tag unpack and 4-qword
  records [UV, env UV, RGBAQ, XYZF2] (UV unpack STCYCL 4/1; slot values 4r+1). They may mix
  with 0x210 batches in one packet. Index-row copies land after the own store (0x230 order).
  The env UV is the rotated normal's xy times qword 1022.xy * 64 through the 524480.0 bias.
  Output: second tag, records, the state packet at VU qword 0x3f6, first tag, records again
  (run220). The cull guard band uses the same rule. HALOGEN_ENGINE_DRAW_ENV=0 disables it.
- Kelethin replaced/refs by kind (300 s): polysets 27013/27144, objects 73873/73874, models
  13517/15569, attachments 3586/3586 (round 3: 255/1780). faydark1: polysets 25260/25706
  (0x240), objects 2199/2514, models 27075/27086, attachments 2183/2183.

Gate (HOSTCLOCK, present f5000):

| pair | mean abs | pixels > 16 | pixels > 48 |
|---|---|---|---|
| Kelethin exact vs exact (noise) | 0.59 | 1.27% | 0.36% |
| Kelethin exact vs replace | 1.43 | 1.41% | 0.46% |
| faydark1 exact vs replace | 1.87 | 3.42% | 0.69% |

faydark1's extra is the moving orcs and the glow ring under the player. VU1 interpreter per
engine frame (Kelethin, HALOGEN_VUSTAT): 0x210 656 -> 0, 0x220 168 -> 0, 0x230 283 -> 0; VU1
cycles 1.52M -> 0.22M (what is left: 0x3ce0, 0xf0, the setup programs); engine frames per 500
present frames 37-43 -> 129-165.

Engine fps, fast configuration (QUEUE References, with 0x3ff8 and 0x160) + GS_NORASTER,
Kelethin, two runs each, machine shared with grind runs:

| mode | t 80-160 s | t 225-300 s |
|---|---|---|
| exact (no replace) | 12.83 / 12.85 | 9.36 / 9.45 |
| replace without 0x220 (ENV=0) | 17.48 / 17.97 | 13.69 / 14.03 |
| replace | 17.31 / 17.01 | 14.72 / 14.68 |

Det charcreate with replace unset (9a7e5e6): 4800-4850 byte-identical to /tmp/frames_io_detbase.

## 4. Next

- GPU backend: section 5, "Next".
- Fire heat-shimmer on the GPU: done (section 5, "Effects round 3"). The character blob
  shadows (128x128 scratch targets) are drawn since item 41 ("Blob shadows" below).
- Cave black edge gaps (item c of the same round): not reproduced at presents 2600/2601.

- Characters: modelDraw (0x16ae78; Bozos hook 0x16b21c after the pose is built). The 0x210/0x220
  layouts are known byte-exact in vu_world.cpp; record the pose palette and the model's packet,
  skin on the GPU (palette of 1-4 bones per batch).
- drawWorldObject (0x179248) placed scenery first (4x the polysets; decoder = 0x230 + V4-8
  block), then program 0x240 batches, then effects: modelDrawEffect 0x16bc34, shadows
  0x16ab70, water 0x179010, trails 0x185424, particles (drawPS 0x185c38), 2D text and rectangles.
- Textures: decode `_texture` texels/CLUT from RAM, or read the disc's .TEX lumps.
- Replace mode: skip the REF (or the whole drawAddToList call) for recorded items and draw them
  natively; the exact path stays as `original`.

## 5. GPU backend (`HALOGEN_GPU_DRAW=1`, 2026-12-27, first step)

API: Vulkan (owner decision). The prototype reuses the Granite device that paraLLEl-GS already
creates in the Windows host; the renderer (`hosts/windows/gpu_draw.cpp`) uses only Granite and
core Vulkan, so the same file builds on Linux (`halogen-ed-gpu`). macOS would go through MoltenVK.

- Engine side (`engine_draw.cpp`): with HALOGEN_GPU_DRAW=1 the draw list is recorded even without
  HALOGEN_ENGINE_DRAW (record mode then). `gpuTake` asks the EE thread to pack the next engine
  frame's polysets: each mesh once (raw s16 position, s8 normal, UV in texels; triangle list) plus
  per draw the 4 clip rows, STROW and flags. The host takes it at the next present.
- Shader (`hosts/windows/shaders/gpu_draw.vert`): `clip = M * ((pos + row) / 16, 1)`, exactly the
  0x230 transform. `gl_Position = (clip.x * kx, clip.y * ky, near, clip.w)`: x and y divide by w
  as on the VU; depth is reverse Z (near / w, GREATER, cleared to 0), so the 2^65-scaled lane 2 is
  not needed. kx = (4/3) / (aspect * 640), ky = 1 / 224 (GS pixels at the frame edge, section 3);
  Hor+ widescreen: the vertical extent stays, x widens with the target aspect. No culling.
- Fragment: untextured, normal shade times a 16-texel UV checker. SPIR-V is embedded
  (`gpu_draw_spv.h`, `make gpudraw-shaders`); the standalone Granite build has no reflection, so
  the resource layouts are given by hand.
- Windows host, offscreen: for presents in --png-frames it writes `frame_N_G.png` (size from
  HALOGEN_GPU_DRAW_SIZE, default 1920x1080) next to the scanout `frame_N_H.png`. Presents outpace
  engine frames, so the host keeps the newest handed-over frame (taken from 60 presents early).
- The winhost and reference host did not link before this change (vu_world.cpp calls
  `enginedraw::emit`, engine_draw.cpp was not in them); the core now installs enginedraw, which
  does nothing without the variables.
- Mesh cache on the GPU (round 2): `GpuFrame::meshes` carries a mesh only when its build number
  (`Mesh::gen`) was not handed over yet; draws refer to it by (key, gen). `gpudraw::MeshCache`
  uploads each into its own vertex/index buffer once; a rebuild replaces the entry. Not evicted.

Offline (Linux, Dozen on the 4090 and llvmpipe): `halogen-ed-gpu meshes.bin frame.edf out.ppm
WxH` renders record-mode files (`HALOGEN_ENGINE_DRAW=record`) with the same renderer.

### Projection from the GS registers (round 2)

Logged at capture (GS frontend context 1, Kelethin s10:0): XYOFFSET_1 = (1408, 1824), SCISSOR_1 =
0-1279 x 0-447, FRAME_1 FBP 0 FBW 20 (1280 wide); DISPFB2 = FBP 280, FBW 10 (640), DBX = DBY = 0;
DISPLAY2 DW 2560 MAGH 4 (640 pixels), DH 447; SMODE2 = 1 (interlaced, frame mode). So the world
is drawn into a 1280x448 target and the game itself halves it into the 640-wide display buffer:
window = s + 2048 - XYOFFSET = (s.x + 640, s.y + 224), and the scissor rect is the image. The
renderer now takes centre and half extents from SCISSOR_1 and XYOFFSET_1 (fromRegs; setting
HALOGEN_GPU_DRAW_SX falls back to fixed 640/224). For this frame that equals section 3's values.

Side by side (present 3000, 640x448, `/tmp/gpudraw_out`): stairs, rails, posts and the walkway
line up with the scanout; an edge-correlation search finds no vertical error (scale 1.00, shift
0-3 px) and leaves a horizontal fit within about 13 px / 6% that the plank textures make
ambiguous. The Linux halogen-render dump of round 1 does not show the same view as the Windows
scanout at a matching frame, which is why round 1 looked off; compare against the H scanout.

### Round 3 (2026-12-27): residual settled, eviction, skinned draws, live switch

- Vertex check (`gpudraw::vertexCheck`, on for the first 3 handed-over frames with meshes; off
  with HALOGEN_GPU_DRAW_VTXCHECK=0): every vertex of the frame's new meshes is projected the VU's
  way (clip / w + 2048 - XYOFFSET, which ed_vtxcheck matched to the 12.4 XYZF2 of the kicks) and
  through the shader's NDC mapping; the error is printed in target pixels. Present 2600, Kelethin
  s10:0, 640x448, 36 draws, 6730 vertices: display aspect 4:3 gives x 0.000 / y 0.000; the
  square-pixel rule (aspect = 640/448) gives x max 21.3 px, mean 8.9 px, y 0. So the round-2
  residual was the Hor+ rule applied to a 640x448 target as if its pixels were square; the
  scanout is 4:3 with non-square pixels. `HALOGEN_GPU_DRAW_SIZE=640x448,4,3` sets the display
  aspect (default: width / height, right for square-pixel windows). Half-pixel centre offset
  (GS samples at integer coordinates) is below 0.25 target px and not corrected.
- Eviction: `MeshCache::evict` drops meshes not drawn in 600 handed-over frames
  (HALOGEN_GPU_DRAW_EVICT, 0 = never); `enginedraw::gpuForget` makes the engine send them again.
- World objects and characters (replace mode only): each 0x210/0x220 kick copies the VU palette
  rows its headers use (rows lo..hi+3) and qword 1023.y; skinned meshes carry 4 rows + 4 weights
  per vertex (skinOf, the bones() header walk; w0 < 0 = one bone, weight 1).
  `gpu_draw_skin.vert` blends up to 4 palette matrices from one storage buffer per frame
  (HALOGEN_GPU_DRAW_SKIN=0: polysets only). Present 2600: 206 draws (36 polysets, 170 skinned).
  Railings, posts, stairs and the player line up with the scanout in the blend
  (`/tmp/gpudraw_out/r3_f2600_H_G_blend.png`). The kicks of an engine frame end are the DMA the
  game sent since the previous frame end, so objects may lag polysets by a frame (not seen here).
  Leaf cards are alpha-tested on the GS; untextured they draw as solid quads over the background.
- Live window: HALOGEN_GPU_PRESENT=1 or F9 shows the GPU image (rendered at the swapchain size)
  instead of the paraLLEl-GS scanout; default is the scanout. Not tried in a window yet (the bridge
  runs offscreen).
- The winbridge env whitelist has no HALOGEN_GPU_DRAW_ASPECT/_VTXCHECK/_PRESENT/_SKIN/_EVICT, and
  values allow only letters, digits and commas, hence the `WxH,A,B` form and the check on by default.
- Det charcreate with all of this off (this build, two parallel runs): 102 frames 4800-4850
  identical to each other, f4825 is the wizard. /tmp/frames_io_detbase no longer exists, so no
  comparison against the older baseline.

Next: (1) textures from `_texture*` (PARKING item 2) with alpha test, so leaf cards and HUD-less
world look right; (2) try the F9 switch in a window and widen the engine's chunk cull for
widescreen; (3) program 0x240 chunks and the frame lag check (objects vs polysets while moving).


### Textures, alpha test, blend (round 4, 2026-12-27, branch agent/vktex)

- No `_texture` RAM decode (PARKING item 2 stays open): the textures are taken from the GS side.
  `src/native/engine_tex.cpp` taps every GIF transfer (the strong `gsGifTransferObserve` in
  halogen_core.cpp and main_headless_render.cpp call `enginetex::feed`) and keeps a shadow 4 MB
  VRAM (host-to-local IMAGE transfers, all PSMs through the runtime's swizzle tables), the CLUT
  buffer (CSM1, CLD 0-5, CT32/CT16 entries) and per context TEX0/TEX2/CLAMP/TEX1/TEST/ALPHA, TEXA.
- Each replaced kick (`emit`, replace mode only) takes that state plus the A+D writes of the
  packet's DIRECT head and PRIM of its GIF tag (`enginetex::drawState`), and decodes the texture
  if PRIM.TME is set. Identity = FNV of the decoded texels (+ size): the host uploads each id once
  (`gpu_draw_tex.cpp`, `MeshCache::textures`). Decode cache keyed by TEX0/TEXA/CLUT hash and
  valid while the texture's VRAM pages are unchanged; in Kelethin the game re-uploads every
  texture each frame, so the page check never hits (decodes ~ draws per frame, ~160 distinct ids).
- Shader `gpu_draw_tex.frag` (own SPIR-V header `gpu_draw_tex_spv.h`, `make gpudraw-shaders`):
  texel UV / 2^TW,TH, CLAMP 1/2 = clamp per axis, TEX1.MMAG linear/nearest, TCC, vertex colour
  taken as 0x80 (lighting is not on the GPU yet), GS alpha test (ATST, AREF, AFAIL KEEP/ZB_ONLY
  discard), output alpha = As / 128 or FIX. Blend (PRIM.ABE): (Cs-Cd)As+Cd, Cs*As+Cd, (Cd-Cs)As+Cs,
  Cs*As, Cd-Cs*As mapped to Vulkan factors; blended draws do not write depth.
- Kelethin s10:0 frame state (engine frame at present 2699, 205 draws): 144 skinned PSMT8 draws
  TEST 0x7f5 ALPHA 1, 35 polysets TEST 0x87f4 ALPHA 2 ABE, 7 PSMCT32 context-2 draws with FIX blend
  (ALPHA 0x64), a few PSMT4. All 205 draws found a texture.
- Offline check on Linux (paraLLEl-GS does not initialise on Dozen/llvmpipe, so the Windows host
  cannot run here): the GPF dumps below (HALOGEN_GPU_DRAW_DUMP=DIR, _DUMP_FRAMES=a-b) carry every
  texture the frame's draws use; `halogen-ed-gpu DIR/gpu_N.gpf out.ppm` renders them.
  HALOGEN_GPU_DRAW_TEX=0: the untextured path.
- Result (HOSTCLOCK, machine shared with 4 agents): `/tmp/vk_out/tex_side.png`, scanout present
  2600 (left) vs GPU engine frame at present 2699 (right): the plank platform, rails, posts,
  stairs, lamps, tree trunks and the textured player match in look; the camera moved between the
  two frames, so halogen-score (--ref GPU, display) is only 0.16 (round-4 one-shot dump, since
  replaced by the per-present GPF dumps). The first in-level frame (fade-in) carries polysets
  without kick state (untextured), so dump presents well after the HUD appears.
- Det charcreate (feature off, this branch): two runs, 102 frames 4800-4850 identical to each
  other and to the round-3 det run /tmp/gpudraw_det_a.
- Next: (1) a dump trigger that writes the scanout of the same present (same-frame score);
  (2) hash the source pages instead of decoding each re-upload (decode cost on the EE thread);
  (3) vertex colour (lit polysets, 0x210 lights) into the shaders for MODULATE.

### Effects round (2026-12-27, agent/vkfx): 0x240 chunks, particles, Linux GPU-frame dumps

- Linux dumps: `HALOGEN_GPU_DRAW=1 HALOGEN_GPU_DRAW_DUMP=DIR HALOGEN_GPU_DRAW_DUMP_FRAMES=a-b` makes
  halogen-render write whole GpuFrames (every mesh, `DIR/gpu_PRESENT.gpf`, `src/native/gpu_frame_io.h`)
  at engine frame ends inside that present range; `halogen-ed-gpu f.gpf out.ppm WxH` renders them (and
  runs vertexCheck). Pick a range of a few presents: not every present ends an engine frame.
- Program 0x240 (polyset batches with MSCAL 0x48): the VIF shape is 0x230's (pos V3-16, nrm V3-8, idx
  V3-16, stitch V4-16, two GIF tags, MSCAL 0x48, then the UV V2-16 with STCYCL 4/1). With HALOGEN_GPU_DRAW
  the batches go into the mesh (HALOGEN_GPU_DRAW_240=0: off); `replaceable()` rejects meshes holding one, so
  replace mode still sends their REF to the interpreter. Second-layer UVs (vf14/vf17 rows) not decoded.
  Gate: `tools/enginedraw/ed_vtxcheck_gpf.py` with `HALOGEN_DL_REC` + `HALOGEN_DL_PCS=0x240` from present
  3000, faydark1 s10:3: 400 kicks, 21380 of 21380 XYZF2 within 1/16 px of the GPF's projected vertices (4408
  bit-exact, the rest the 526336.0 bias rounding, as for 0x230). Picture `/tmp/vk_out/fx_240_f3000.png`.
- Particles (0xc0/0xb8, native): with HALOGEN_GPU_DRAW the handled kick's GIF output goes to
  `enginedraw::gpuFx` (`src/native/engine_fx.cpp`): PRIM / A+D ALPHA_1 and TEST_1 tracked, ALPHA_1 and
  TEST_1 before the kick from the GS frontend snapshot, triangles / strips / fans / sprites into
  `GpuFrame::fx` + `fxBatches`. `hosts/windows/gpu_draw_fx.cpp` draws them after the meshes in the same
  pass: GS blend (A-B)*C+D mapped to lerp / additive / reverse-subtract, FIX alpha, alpha test GEQUAL /
  GREATER, depth near*Q only when Q is sent (shaders `gpu_draw_fx.*`, `tools/gpudraw_fx_shaders.sh`, run
  by `make gpudraw-shaders`). Kelethin s10:0: sprites, PRIM 0x156 (sprite, TME, ABE, FST: UV, so no Q),
  ALPHA 0x48 (Cs*As + Cd), TEST 0x71001; 11 batches / 330 sprites in the frame at present 2601, all of them
  outside the scissor in that frame, so nothing visible yet. Not gated: no UV-only depth (GS Z vs our
  near/w is not mapped), and the program's 3-stage pipeline may send last kick's quads first.
- Not started: shadows (modelDrawShadow 0x16ab70), water (0x179010), trails (0x185424), modelDrawEffect.
- Det charcreate with all of this off (build c6e4081's code, two parallel runs): 102 frames 4800-4850
  identical to each other; f4825 is the wizard.
### HUD / 2D layer (2026-12-27, `HALOGEN_GPU_DRAW`, off with `HALOGEN_GPU_2D=0`)

- Capture: a GS submit tap (`g_gsSubmitTap`, PS2Recomp gs_frontend, null = off) copies every
  primitive into `engine2d` (src/native/engine_2d.cpp); drawWaitFinished closes the frame's list
  and `captureGpu` puts the HUD part in `GpuFrame::hud`. Record-mode dumps add `hud_N.bin` next to
  `frame_N.edf`; `halogen-ed-gpu` loads it when present.
- What the HUD is (Kelethin s10:0, ef 1366, 65k primitives): each list starts with the previous
  frame's downsample (140 sprites 1280 -> FBP 280); then the clear, the 3D (ZTST GEQUAL/GREATER),
  particles (ZTST GREATER), and last the HUD, drawn into the same 1280x448 world target (FBP 0,
  FBW 20) with ZTST ALWAYS and ALPHA 0x44: name text (14782), bar frame (15148), bars
  (15196/15233/15270), level ring, minimap (7200 tristrip triangles, 14968, own SCISSOR), map
  markers, "Save Game" box (15503-15799) and glyphs (15836). Nothing is drawn into FBP 280 after
  the downsample. `classify` (engine_2d_classify.cpp) = target-FBW prims with ZTST ALWAYS after
  the first z-tested one, coordinates minus XYOFFSET and the 3D's scissor origin.
- Draw (`gpudraw::drawHud`, hosts/windows/gpu_draw_2d.cpp, in render()'s pass): sprites, triangles
  and lines in a 4:3 rect (pillarbox centred on wide targets), per-primitive GS scissor, GS ALPHA
  mapped to opaque / alpha / add / multiply. No textures yet: a textured primitive draws as its
  vertex colour times a white, half-alpha placeholder texel. Shaders: tools/gpudraw_2d_shaders.sh.
- Result: `/tmp/vk_out/hud_ef1366_G_vs_winH2600_blend.png` (Linux ef 1366 GPU frame over the Windows
  paraLLEl-GS scanout of present 2600): bar box, name, minimap and the "Save Game" prompt sit on
  the scanout's; the map marker is ~10 px off (different run, the player moved).
  1920x1080: `/tmp/vk_out/hud_ef1366_G_1920x1080.png`.
- After the merge with main (vktex, vkfx): the HUD rides in the GPF dumps (header word 3 =
  sizeof(engine2d::Prim), then fbp/width/height and the primitives; older files still read) and
  the hud_N.bin record-mode dumps stay. Each textured HUD primitive decodes its TEX0 through
  `enginetex::decodeTex0` at the submit tap (`Prim::texId`); whole-frame dumps add those textures.
  gpu_draw_2d.frag applies TFX (modulate / decode) and TCC with the GS alpha scale; no alpha test.
  Without a decode the placeholder stays. With HALOGEN_GPU_DRAW_TEX=0 there is no white texture
  in the cache, so the HUD is not drawn.
- Caveat: the texture tap parses a whole GIF transfer before the GS draws it, so a HUD element
  whose CLUT is replaced later in the same transfer would decode with the later CLUT (not seen
  in Kelethin: name, bars, ring, minimap and prompt look like the scanout).
- Next: alpha test (TEST 0x3001d: ATST GREATER, AREF 1); anchor the map to the right edge and
  the bars to the left on wide targets; check menus (inventory, pause) use the same ZTST rule.
- Det charcreate with HALOGEN_GPU_DRAW unset (f865d2c's binary, two parallel runs): 102 frames
  4800-4850 identical to each other and to the agent/vkfx det run of the same day.

### Lighting and the same-present comparison (2026-12-27, agent/vklight)

- Vertex colours: `emit` keeps, per stored vertex, the RGBAQ bytes the GS reads (low byte of each
  lane: lit 0x230 point lights with N.L, the 0x210/0x220 lights, or colour qword 1020).
  `captureGpu` expands them per draw and mesh vertex into `GpuFrame::colors` (`Draw::colBase`,
  `Draw::lit`); draws without a kick (record mode, 0x240 meshes) get 0x80. The shaders read them as
  a second vertex stream (location 5, R8G8B8A8_UNORM). `gpu_draw_tex.frag` applies the GS TFX:
  MODULATE Ct*Cf>>7, DECAL, HIGHLIGHT / HIGHLIGHT2 (+Af), alpha At*Af>>7 or Af without TCC.
  HALOGEN_GPU_DRAW_LIGHT=0 gives the previous shader (texel as is, alpha 0x80). GPF files carry the
  colours at the end; files with the older Draw size still read.
- Polysets keep one colour set per mesh key per frame (last kick wins); a mesh drawn twice in a
  frame with different lights gets the last one's colours.
- Kelethin s10:0 frame state: all 36 polysets unlit (colour 0x80), the 0x210 world objects at the
  cap (0x80), characters lit (mean ~55-118). Most skinned draws are TFX HIGHLIGHT2 with Af = 0.
- Comparison fix: the Linux scanout (`extractFrame`) line-doubled the top 224 rows (field
  collapse for interlaced SMODE2), but the shown FBP 280 holds the whole 448-row frame (the game's
  downsample), so the "scanout" was the top half stretched. HALOGEN_SCANOUT_FIELD=0 keeps all rows
  (default unchanged, det frames identical). Same present: `HALOGEN_GPU_DRAW_DUMP_AT=K` (with
  `_N`, `_MIN`) dumps N engine frames K frames into the first >= 50-draw run that starts at present
  MIN or later, as `gpu_eE.gpf`, while halogen-render writes the scanout of every present in that
  window; `tools/enginedraw/gpu_pair.py DUMP LOG OUT` renders them, finds the engine-frame lag
  (scanout P shows the frame captured K frame ends before P) and writes OUT/frame_P.png next to
  that present's frame_P.ppm for `halogen-score OUT`.
- Scores (Kelethin s10:0, HOSTCLOCK, replace, 68 presents 4665-4732, player standing still, so the
  lag search is flat: 0.8723-0.8724 for lags 0-3):

| comparison | halogen-score median |
|---|---|
| texture round (other run's Windows scanout, round 4) | 0.16 |
| field-collapsed scanout, same run, lit | 0.27 |
| full scanout, same present, previous shader (LIGHT=0) | 0.866 |
| full scanout, same present, lit | 0.873 |

  The jump is the comparison; lighting adds little to an edge score here because the world is unlit.
  Pictures: `/tmp/vk_out/light_p4700_H_unlit_lit_side.png` (scanout, previous, lit),
  `light_p4700_H_G_player_zoom.png`, HUD with HALOGEN_GPU_DRAW_TEX=0 `light_hud_notex_e1432.png`.
- Still wrong: the player. The scanout shows a white robe and tall hat, the GPU frame a dark
  armoured figure: not lighting (colours are the VU's) but texture/CLUT or the 0x220 second pass
  (env map from the state packet at qword 0x3f6, additive), which the GPU does not draw yet.
- HUD with HALOGEN_GPU_DRAW_TEX=0: texture 0 (white) is created before the TEX switch, so the HUD
  draws with placeholders.
- Windows host: with HALOGEN_GPU_DRAW=1 the live window shows the Vulkan image by default (F9 or
  HALOGEN_GPU_PRESENT=0: paraLLEl-GS); play.bat sets HALOGEN_GPU_DRAW=1, play-original.bat does
  not, so it stays on paraLLEl-GS. Compiled (mingw, prebuilt recompiled lib), not run.
- Det charcreate with all of this off (this build): 102 frames 4800-4850 byte-identical to the
  agent/vkhud det runs a and b (/tmp/vkhud_det2).
- Next: (1) the player: check its texture/CLUT against the scanout and draw the 0x220 env pass;
  (2) a moving-camera same-present run (pad walk) to pin the lag; (3) GS flat shading (PRIM.IIP=0)
  and per-instance polyset colours.

### Windows: character, lamps, background, outfit (2026-12-27, agent/vkwin)

- Characters, lamps, ropes and leaf cards were missing on Windows (native NVIDIA driver) because
  `gpu_draw_tex.frag`'s push block ran from byte 96 to 144, past Granite's 128-byte
  `VULKAN_PUSH_CONSTANT_SIZE`: the GS TEST fields (bytes 128-143) were never pushed, so every
  alpha-tested draw read ATST 0 (NEVER) and was discarded. On Linux (Dozen) the stale bytes happened
  to pass. ATST/AREF/AFAIL now ride in `mode.yzw` (32 bytes at 96).
- Background: each frame list starts with 20 flat sprites into the world target before the 3D
  (Kelethin: 39,53,56, the fog colour); `classify` records it as `Frame::clear` and render() clears to
  it. The distant tree cards are alpha-tested 0x210 objects, so they came back with the fix above.
  The game's 0x220 PRIMs seen have FGE 0; no GS fog was added.
- Brightness: the downsample into the shown buffer is TFX HIGHLIGHT with vertex colour 170 (1.33x)
  and lower during fades; `Frame::post` keeps it and `drawPost` scales the finished picture
  (HALOGEN_GPU_POST=0: off). Plank mean G/H at present 2600: 41/53 before, 38/37 after (a fade run).
- Outfit: a 0x220 packet kicks the second tag first (regs NOP, UV, RGBAQ, XYZF2, PRIM 0x35c = CTXT 2):
  that is the env map (context-2 TEX0 128x128 CT32, env UV, ALPHA FIX 0x80) under the base pass
  (first tag, regs UV, NOP, RGBAQ, XYZF2, context 1). The GPU mesh carries the base UV but took the
  env pass's state, hence the dark purple armour. It now takes the first tag's state; the state
  packet at 0x3f6 was empty in Kelethin. The env pass itself is still not drawn (needs the per-frame
  env UV per vertex as a second stream).
- Windows, same run, G (centre 4:3 crop of 1920x1080, scaled to 640x448) vs H, halogen-score median:

| build | present | score |
|---|---|---|
| main 3484b7f (/tmp/smoke1) | 2600-2601 | 0.882 |
| push fix only | 2600-2601 | 0.838 |
| + clear, post (fade frame) | 2600-2601 | 0.876 |
| + 0x220 base state | 2600-2601 | 0.876 |
| + 0x220 base state | 2900-2902 | 0.873 |

  The edge score does not reward the added player, lamps and trees (it fell with the push fix, which
  added correct objects in the wrong colours). Pictures: `/tmp/vk_out/win_before_p2600_G_H.png`,
  `win_pushfix_p2600_G_H.png`, `win_post_p2600_G_H.png`, `win_outfit_p2600_G_H.png`,
  `win_final_p2900_G_H.png` (G left, H right).
- Det charcreate with all of this off (6901930's code, two parallel runs): 102 frames 4800-4850
  identical to each other and to the agent/vkhud det runs (/tmp/vkhud_det2 frames_a, frames_b).
- Next: the 0x220 env pass (env UV stream, context-2 state, drawn before the base pass); the orb glow
  and other effects; the [gpudraw] host line (clear, FGE count) is not in winbridge's log tail.
### EE-thread cost of the GPU path (2026-12-27, agent/vkperf)

- Measured with `HALOGEN_GPU_PROF=1` (src/native/gpu_prof.h: ms per engine frame per stage, every
  64 frames; `=2` also captures every engine frame the way the host's gpuTake does, since
  halogen-render has no GPU host; `=3` captures without timing). Kelethin s10:0, HOSTCLOCK, replace,
  Linux halogen-render, main 3484b7f's code: texture decode 192 ms per engine frame (68 decodes of
  ~2.8 ms, one per draw that found a re-uploaded texture; per-texel swizzle plus a byte-wise FNV of
  the result), tap feed 4.5 ms (image writes 4.5 of it), HUD tap ~1.5, capture 0.6-0.8,
  drawState parse 0.5. So the 230 ms the Windows host showed was the decode.
- Fixes (engine_tex.cpp): (1) content key: when a cached texture's pages were written since, the
  key is (TEX0 bits, CLUT hash, TEXA) mixed with a hash of each page it covers (pages hashed lazily,
  only when written); same bytes give the decoded id without decoding. (2) GIF tags with no A+D and
  no TEX0/CLAMP descriptor are skipped whole (geometry). (3) Uploads and decodes use one swizzle
  address per block run (base + in-block offset table, checked against the per-pixel address at
  first use per PSM), CT32 block rows as 8-byte pixel pairs. (4) Id hash 4-lane instead of FNV,
  last-hit memo for consecutive draws with the same TEX0. HUD tap: lock-free 3D early-out, take
  moves the closed list instead of copying it; capture fills colours with memcpy.
- Not kept: skipping an upload that repeats the last one to the same place: 0.4% of uploads repeat
  (the game streams textures through a rotating area), so the hash cost more than it saved.
- Check: `HALOGEN_GPU_TEX_VERIFY=N` keeps a second VRAM written the original per-pixel way and on
  every Nth captured frame re-decodes every texture a draw or HUD primitive gets from it the
  original way and compares, plus a memcmp of the two VRAMs. Kelethin s10:0 (N=16, into the level,
  ef 2322): 547442 textures checked, 0 differ, VRAM identical every checked frame. The renderer is
  unchanged, so a GPF renders the same; only texture ids (cache keys) changed hash.
- After (Linux, NORASTER, 2 runs each, PROF=3 so every engine frame is captured): GPU_DRAW=0
  11.72 ms busy, GPU_DRAW=1 14.52 ms (+2.8 ms; main: 269 ms with the CPU raster, ~200 of it
  decode). Stages: feed 1.8 (image writes 0.95), HUD tap ~1 (the timer itself is most of the 1.35
  it shows), capture 0.4, take2d 0.25, drawState 0.2.
- Windows (deployed agent/vkperf 70c8ff1, bench.sh win, 2 runs, t>=90 of 150 s): HALOGEN_GPU_DRAW=1
  29.09 efps (29.29/28.89), 19.66 ms busy, pps 30 (main 3484b7f: ~4 efps, ~230 ms). GPU_DRAW=0 in
  the same session: 8.92 efps, 103.7 ms busy, pps 4-6, but the LLM was resident (23 GB, GPU 85%),
  so that paraLLEl-GS baseline is contended and not comparable.
- Picture: GPF dumps (DUMP_AT=40, MIN=2600) from main's binary (ef 1337) and this one (ef 3853):
  205 draws, 36 polysets, 6730 vertices, vertex check identical (x max 21.287 / mean 8.911 at the
  square-pixel aspect, y 0, as in round 3); renders look the same apart from animation (orb, lamps,
  player pose), `/tmp/vk_out/perf_base_vs_new_side.png`.
- Open: (1) one Linux run of five went a different way (load-save through the title menu) and then
  decoded ~60 new images per engine frame in the level (images grow without bound, decode ~6 ms
  each, capture 58 ms copying them); not reproduced in later runs; `images` has no eviction.
  (2) The tap (feed ~1.8 ms) still writes every upload into the shadow VRAM on the EE thread.
- Det charcreate with HALOGEN_GPU_DRAW unset (this build, one run): 102 frames 4800-4850
  byte-identical to /tmp/vkwin_det_a.
- Merge check (main 6e8d4ad = vkperf + vkwin + Codex 33df433): the deployed build that drew no 3D
  had meshes=0 uploads=0 on the host (no mesh or texture ever handed over). A fresh build of the same
  commit (build-win, prebuilt recompiled lib) draws correctly in two Windows runs at present 2900
  (meshes 68 / 64 uploaded, G matches H: `/tmp/vk_out/perf_merge_win_p2900_G_H.png`), 29.4-29.8 efps,
  pps 30, busy 18.8 ms. Not a build problem after all: the same exe failed in other runs.
- Cause (all builds since the mesh handover): gpuTake set g_gpuWant after releasing the lock, so
  endFrame could capture between the host's not-ready check and that store, then capture again and
  overwrite the untaken first frame, which carried every mesh and texture once ([tmpcap] log: ef
  3287 meshes=62 tex=1379, ef 3288 overwrite=1, the host then got only empty frames). It shows when
  engine frames reach ~1 per present (30 efps, this round). Fix: want is set under the lock and
  endFrame captures only after the last frame was taken (gpuWanted).
- On Linux the merged tree breaks the game: det charcreate dies at f 1673 (JALR to 0 after
  preLevelStart) and every load-save run stalls at vblank ~900. Without 33df433's src/game changes
  (same tree otherwise, /tmp/vkperf_iso) det gives 102 frames 4800-4850 byte-identical to
  /tmp/vkwin_det_a; 33df433's grind overrides are the cause.
- Proof (0125192, deployed md5 a153e129): 4 consecutive Windows runs with the --frames 2900-2901
  command that failed 3 of 3 before: meshes 63/64/63/62 uploaded, G matches H in all four
  (`/tmp/vk_out/perf_fix_4runs_p2900_G_H.png`); 29.2-29.7 efps, pps 30, busy 19.3-19.5 ms (run 1:
  22.5 efps while the det run shared the CPU). Det charcreate, features off: 102 frames 4800-4850
  byte-identical to /tmp/vkwin_det_a.

### Bounded texture memory and the bindDrawState crash (2026-12-29, agent/memcrash)

- **Crash:** APPCRASH c0000005 at exe+0x113bc is `mov 0x28(%rax)` in `bindDrawState`: `t->second`
  null, a texture whose `create_image` had failed (VRAM full) stored in `MeshCache::textures`.
- **Why VRAM filled:** the tap never dropped anything and the host kept every id it was handed. The
  game declares TW=TH=10 (1024x1024) for small T8 textures in its 256-wide texture cache and for its
  1024-wide atlas, so each texture streamed into a neighbouring page gave a new 4 MB decode, a new
  id and a new host image (laptop: +150 MB/s, 4945 textures / 14 GB at 125 s, then failed creations;
  decoded-but-never-handed texels also stayed in RAM, 19 GB commit at 205 s; 9-13 efps).
- **Crop:** a mesh draw decodes only its UV rectangle (`Mesh::uvRect`, `drawState(..., uvRect)`);
  `DrawState::ox/oy` is the crop origin, which the textured fragment shader subtracts (push
  `blend.zw`). HUD and fx (ST coordinates) decode the declared size. `HALOGEN_GPU_TEX_CROP=0`: off.
- **Sweep** (tap thread, every 30 frames): texels still in RAM go after 2 s unused or past 64 MB,
  host copies after 10 s or past 256 MB (oldest first, never the last two frames; 512 MB measured
  the same efps on the laptop, 55.4 vs 55.3); dropped ids go to
  the host in `GpuFrame::texDropped`, freed before that frame's new textures. `HALOGEN_GPU_TEX_KEEP=1`:
  never drop.
- **Robust host:** no null handle enters `textures`/`hudUp`/`entries`; a failed texture or mesh is
  handed back to the engine (`gpuForgetTex`, `gpuForget`) and resent when next drawn; draws without
  a texture or buffers are skipped.
- **FPLOG mem line** (`[windows-host] mem`): private/working set, device-local VRAM, host meshes and
  textures, the tap's images/held/host bytes/drops, EE meshes. FPLOG token `gpulive`: offscreen runs
  hand over and draw every engine frame like the window (otherwise only near `--png-frames`).

### Windows-host work off the EE thread (item 35, 2026-12-28, agent/offthread)

- **Tap worker** (`src/native/engine_tex.cpp`, `HALOGEN_GPU_TEX_ASYNC=0` turns it off): the EE thread
  only appends ops to 64 KB batches (feed = the GIF bytes; draw state = ticket + direct bytes + tag;
  HUD decode = ticket + TEX0; frame reset); one worker runs them in order (shadow VRAM writes, CLUT,
  page hashes, decodes). `drawState`/`decodeTex0` return an even ticket in `texId` (decoded ids are
  odd); `captureGpu` calls `sync()` and `resolve()`s each draw and HUD prim; `frameDone()` drops the
  frame's results. One ordered stream on one thread, so the A3 runaway (observer on the GS thread
  racing drawState on the EE) cannot happen; the shadow VRAM is touched only by the worker and,
  after `sync()`, by the capture (takeNew/find).
- **Host GS queue on the worker** (`HALOGEN_GPU_TEX_FWD=0` turns it off): the core passes every
  transfer to `ops.gs_transfer` from the worker after the tap (one copy instead of two on the EE),
  and `frameDone()` waits for the worker at drawWaitFinished so paraLLEl has the whole frame before
  the game flips. The EE thread announces itself with one empty `gs_transfer` (EE sampler attach).
  Wait at frame end: 0.06-0.3 ms per engine frame in the level (5 ms while loading).
- **takeNew moves texels** to the host frame (kept in the map only with HALOGEN_GPU_DRAW_DUMP or
  verify mode): the laptop sampler had takeNew's copies at 2.9% of EE busy.
- **CPU GS with the raster off** (vendor `gs_cpu_backend.cpp`, `HALOGEN_GS_SKIP_VRAM=0` keeps it):
  host-to-local uploads only advance the transfer cursor and CLUT loads return, since only the
  rasterizer reads that VRAM. Local-to-host (dir 1) and local-to-local (dir 2) transfers still run
  and are logged: Kelethin shows dir 2 copies (8 logged lines), never dir 1, so nothing the game
  reads back changes. With the raster off, prims whose context the HUD tap drops (z-tested 3D
  after the first per target width, `g_gsSubmitTapWants`) build no batch; sprites always do (the
  display-source pick reads them).
- **Smaller cuts**: EE I/O registers 0x10000000-0x1000FFFF in a flat table with the unordered_map's
  semantics (vendor `ps2_memory.cpp`; the hash lookups were ~6% of the laptop's EE busy);
  mingw `thread_local` is emulated TLS (`__emutls_get_address` -> `pthread_getspecific` and a spin
  lock, ~6% on the laptop), so vu_world's flag accumulators and the dispatch history (Windows)
  are plain statics.
- Through winbridge (env whitelist) the switches also work as HALOGEN_FPLOG tokens: `noasync`,
  `nofwd`, `noskip`.
- **GifArbiter in place** (vendor): a packet submitted with drainImmediately and nothing queued is
  processed from the caller's buffer (drain's sort is a no-op for one packet); nested submits keep
  the queue. The per-packet copy was ~3% of the laptop's EE busy.
- **Textures per host frame**: only the ids the frame's draws and HUD prims use, each once. The first
  offscreen capture used to carry every image since boot (~1700 at the faster engine rate) and filled
  the laptop's 8 GB of VRAM (Granite "failed to allocate", the run exited at present ~2843).

Numbers (Kelethin s10:0, HOSTCLOCK replace GPU_DRAW=1 FPS_MODE=30 DRAW_DISTANCE=ps2, offscreen,
EE busy ms per engine frame, fplog lines t >= 90 s of 170 s without the PNG-capture window):

| build | laptop (i7-9750H) | desktop Windows |
|---|---|---|
| base 8e2abda | 45.9 (17.0 efps); 44.1 with the sampler | 16.0 / 16.4 |
| worker + GS queue on it + skip VRAM | 34.6 | 14.0 |
| + I/O table + no unread batches | 31.9 / 33.6 | 12.0 / 13.5 |
| + no emulated TLS | 31.6 | 12.1-12.3 (t 60-90) |
| + textures per frame | 34.4 / 33.9 | 12.5 / 13.1 |
| + arbiter in place | **31.1 / 31.9** (23.3 / 22.8 efps) | **12.1** (11.6 / 12.3 at t 60-90) |

Laptop toggles on the third row's build: HALOGEN_GPU_TEX_ASYNC=0 45.5, HALOGEN_GPU_TEX_FWD=0 34.1,
HALOGEN_GS_SKIP_VRAM=0 40.0 (the worker and the skip are the big steps; the forwarding about 1 ms).
Desktop runs from row 4 on had the local LLM resident (23 GB, GPU 50-80%), so paraLLEl stalled
the host in parts of them; lines with gs_wait >= 5% or pps < 29 are left out. Laptop run-to-run
noise is about 2 ms. Checks: det charcreate 102/102 byte-identical; vertex check x max 0 in every
run; p2900 G/H differ from a base run by 0.6-0.9% / 0.8-1.8% of pixels (base vs base 0.6% / 1.2%:
orb, pose, lamps, the HUD bars' liquid); Linux HALOGEN_GPU_TEX_VERIFY=16 with the worker: 601170
textures checked, 0 differ, shadow VRAM identical.

### CPU GS parse and EE copies with the raster off (item 35, 2026-12-28, agent/gsparse)

- **Idle geometry tags** (vendor `gs_frontend.cpp` processGIFPacket, `HALOGEN_GS_IDLE_GEOM=0` or
  FPLOG token `noidle` turns it off): with the CPU raster off, a PACKED tag whose registers are only
  RGBAQ/ST/UV/FOG/XYZ*/NOP, prim type point..tristrip (not trifan, not sprite), and whose context
  the HUD tap does not want (`g_gsSubmitTapWants` false), with no event observer, debug history
  paused and no display-source pick pending on its target, has no consumer for its kicks: Submit
  drops them (raster off), the tap drops them, nothing else reads them. Such a tag only advances the
  vertex count for all but its last 4 loops (closed form per prim type), then the last 4 loops run
  as before. Loops of a tag are uniform, so those 4 (>= 3 kicks) leave the same registers and the
  same vertex queue. `HALOGEN_GS_IDLE_GEOM=2` runs every idle tag both ways from the same state and
  compares queue, count and current registers: Kelethin 7.2M tags, 0 differ. With the raster on
  (det, original CPU-raster picture) nothing changes.
- **Copies and allocations**: DMA chains reuse their gather buffers (a fresh vector grew by
  doubling and was freed per kick, `ps2_memory.cpp`); the tap worker's append inserts instead of
  resize + memcpy (resize zero-filled the GIF bytes first: memset was 2% of the Linux EE); emit
  keeps the 0x220 records in a reused buffer instead of a vector per batch, and its scratch arrays
  are plain statics (mingw `thread_local` is emulated TLS) and are not zero-filled for 0x230 meshes,
  whose loop writes every entry; the same for the native VU1 GIF buffer and the GifArbiter spares;
  classify reserves the HUD list; the HUD tap pushes without a lock (tap, frameEnd and take all run
  on the EE thread); a TEX0 decoded again with no tap op in between reuses its ticket.
- **EE timers** (vendor `ps2_memory.cpp`, `HALOGEN_EE_TIMER_DEFER=0` off): advanceEeTimers ran the
  timer step on every guest function charge. The step now waits while no active count can reach
  its compare or overflow value (`eeTimerRoom`: fewest EE cycles to the next such tick); the tick
  math carries its remainder, so one step over the summed cycles equals the steps it replaces, and
  the interrupt comes at the same advance. Timer register reads and writes and the scheduler's
  next-interrupt query step the pending cycles first. `=2` steps a shadow copy on every advance and
  compares at each real step: Kelethin 460K steps, 0 differ, no missed interrupt. IPU and the GIF
  FQC clear still run on every advance.
- Not done (next lead): native engine draws build GIF bytes that the CPU GS now mostly skips and
  the tap skips (geometry); only paraLLEl (H) reads them, through the worker's forward. Emitting
  the records on the tap worker (an OpEmit with the transformed positions/colours, the EE handing
  the CPU GS a packet of the same layout with only the last 4 records of each tag filled) would take
  emit's record loop (~half of emit, ~5% of the laptop's EE) and the feed copy off the EE thread;
  needs a byte-compare check mode against the EE-built GIF for the H gate.

Numbers (EE busy ms per engine frame, t >= 90 s, lines with gs_wait >= 5 left out). Linux:
halogen-render, HOSTCLOCK replace GPU_DRAW=1 GS_NORASTER=1 GPU_PROF=3 DRAW_DISTANCE=ps2, the two
builds side by side (other agents shared the machine, so only same-time pairs compare). Laptop:
the item's offscreen command, FPS_MODE=30; the laptop alternates between a fast and a slow state
(host step 4% vs 5.5-6% of the host loop for the same exe), so runs pair with a base in the same state.

| Linux pair (same time) | base 757ad68 | new |
|---|---|---|
| idle tags + copies (load ~6) | 11.32 | 9.97 |
| final (load ~7 / ~5) | 12.27 / 11.78 | 10.05 / 9.91 |
| timers + lockless tap vs the build before (load ~6) | 9.57 | 9.30 |
| separate (load ~10): base / idle tags only | 11.00 / 10.57 | 8.79 / 9.29 |

| laptop | base 757ad68 (.gsbase.exe) | new (.gsparse.exe) |
|---|---|---|
| fast state (host step 4%) | 22.13 / 22.34 / 22.10 | idle tags + copies: 17.88 / 19.72; + memo, reserve: 19.75 (sampler on) |
| slow state (host step 5.5-6%) | 27.66 / 27.10 / 27.23 | final: 22.33 / 24.76 / 23.17; timers not deferred: 23.17 |

So about -3.5 to -4 ms on the laptop in either state (-15%), -1.4 to -2.2 ms on Linux (-16%). efps (FPS_MODE=30):
fast 28.0 -> 28.7-29.4, slow 24.5-24.8 -> 25.6-26.2. Checks: det charcreate 102/102 byte-identical to
/tmp/vkperf_det4 (builds after the memo, after the timers, and the final one); vertex check x max 0 in every run;
p2900 G/H vs a base run 0.59-0.89% / 1.12-1.99% of pixels (base vs base 0.66-0.84% / 1.01-2.48%);
pictures viewed (/tmp/gsp/side_c2.png). Original mode (HALOGEN_GPU_DRAW=0, paraLLEl draws; there no tap,
so every non-sprite geometry tag is idle): p2900/2901 H vs a base run 1.57% / 1.31%, viewed
(/tmp/gsp/side_orig.png); busy base 28.49 (slow state) vs new 19.91 (host step 4.4%), not a clean pair. One Linux run of each build stalled for good in the level
(EE at 0x2d8270, base at ef 1229, new at ef 6885) while other agents loaded the machine (load 20+).

Left on the laptop EE (sampler, build with the memo, busy samples; mingw unwinds of emit land in
KERNELBASE, so emit's own samples count as waits and these shares are ~5% high): CPU GS parse 14.4
incl (vertexKick 8.3 incl: HUD tap 5.5, buildDrawBatch 1.4; tap append copy 2.5), emit 12.4 incl,
native VU1 programs 11.7 incl (3ce0 HUD 4.1), interpreted VU1 ~20 incl (commitReadyPipelines 3.1),
EE timers 5.9 incl before the deferral (IPU 1.8 of it stays), pthread mutex 2.3, SPU2 1.6, DMA chain
gather copy ~1.5, GifArbiter queue copy 1.5.
### Effects round 2 (2026-12-28, agent/vkfx2): particles on, braziers, water

Cave s04:1 and Kelethin s10:0, Windows offscreen, same present G (centre 4:3 crop of 1920x1080) | H.

- **(a) Particles, now on by default** (`HALOGEN_GPU_DRAW_FX=0` turns them off). Wrong before: the fx
  pass was untextured (sprites PRIM 0x156: TME, ABE, FST), so each flame drew as a flat white/orange
  quad stack, and it had no depth test. Now: per fx batch the kick's TEX0_1 / TEX1_1 / CLAMP_1 (GS
  snapshot, then the packet's A+D) decode through `enginetex::decodeTex0` (`GpuFrame::fxTex`, one
  ticket per TEX0 per engine frame); `gpu_draw_fx.frag` applies TFX/TCC, the GS alpha test only for
  AFAIL KEEP/ZB_ONLY (the particles' TEST 0x71001 is ATST NEVER + FB_ONLY = colour, no Z), blend as before.
  Depth: GS Z (XYZF2) is the mantissa of clip.z / w + 2^65 shifted right 4, i.e. clip.z / (w 2^46);
  the clip rows give clip.z = A w + B (z column = A * w column + B in the translation row), so
  1/w = (Z - A') / B' with A' = A / 2^46, B' = B / 2^46 taken from the frame's first polyset
  (`GpuFrame::zA/zB`; cave and Kelethin: -645.8 / 1191254.5) and depth = near / w as for meshes, ZTST
  GEQUAL/GREATER from TEST. A batch whose texture did not decode is skipped. Vertex positions come
  from the VU's GIF output, so they are exact by construction; mesh vertex check: x 0.000 / y 0.000
  (4:3) in every run. Pictures: `/tmp/vk_out/fx2_a_before_linux_nofx_fx.png` (old untextured pass,
  right half), `fx2_ab_after_p2600_G_H.png`; Kelethin with the pass on: `fx2_kel_p2600_G_H.png`.
- **(b) "White smoke blobs" at the braziers** were the braziers themselves: a 0x240 polyset (flags
  0x11, 9 batches) that replace mode leaves to the VU (native 0x240), so the GPU draw had no kick
  state and drew untextured white. The setup DIRECT writes TEX0_1 = 0 (filled in later), so the
  state cannot come from the record. Now each native 0x240 kick queues `drawState` for its base tag
  (PRE, TME, context 1; `gpuKick240`) and `captureGpu` hands those states to the frame's 0x240
  polysets in list order when the kick count equals their batch count. Picture before:
  `fx2_b_before_p2600_G_H.png`; after: `fx2_ab_after_p2600_G_H.png` (bowl with coals, legs).
- **(c) Black gaps at the cave's screen edges: not reproduced.** At presents 2600/2601 (FX on and off,
  1920x1080) no pixel is black in G where H is lit apart from HUD text; the edges are drawn to the
  1920 border. Needs the owner's view (camera position) or a walk; candidates are the same as for
  the Kelethin arc (far plane 1800 on tree AABBs, the 3000-qword DMA budget).
- **(d) Water** (native 0x1c0 kicks, kind 2 in `gpuFx`): UV + XYZF2 strips, ADC-culled triangles
  dropped, the kick's TEX0 decoded as for particles, vertex colour from the RGBAQ the EE left in the
  GS (vendor: `GSDebugSnapshot::rgba/q`, not used by recompiled code, so the prebuilt library
  stays valid), ALPHA 0x1e00000064 (FIX 30/128 lerp), ZTST GREATER through the Z mapping above. Cave
  frame: 1303 water batches, 26 particle batches. The floor gets the bluish water film H shows:
  `fx2_d_before_p2600_G_H.png` (no water) vs `fx2_d_water_p2600_G_H.png`.
- **(e) Fire heat-shimmer**: done in round 3 (below).
- **(f) 0x220 env pass** (on since round 3, `HALOGEN_GPU_DRAW_ENV=0` turns it off). emit keeps the env UV
  it already computes (texels = value - 524288.0, 10.4 through the 524480 bias) and a drawState for
  the second tag (context 2); `GpuFrame::envDraws/envUv` (GPF tail); the host draws it before the
  base pass with the env UV bound as attribute 2, no Z write. Kelethin s10:0: 7 env draws per frame,
  but the rendered frame does not change (0 pixels differ), so the base pass covers it; the base's
  ALPHA 1 ((Cd - Cs) As + Cs) should let the env show where the texel alpha is high: check the
  blend mapping and the base texel alpha before turning it on.
- Not in the picture yet (seen in G vs H): the warm floor halo around each brazier
  (`drawWorldDynamicLight`) and the Kelethin lamp/orb glow sprites (both done in round 3).
- Gates: det charcreate (GPU draw off, this branch with the vendor change) 102 frames 4800-4850
  byte-identical to /tmp/vkwin_det_a. Windows cave s04:1, fast config + GPU_DRAW, fplog lines t >= 40 s
  with gs_wait < 5%: main b5ef64ad (fx off) 28.65 ms busy / 24.4 efps (7 lines); this branch with
  particles + water on (326a679's code) 27.24 ms / 25.4 efps (7 lines), so no added cost seen. Two
  more runs of the final exe were stalled by the shared GPU (pps 5-8, gs_wait 60%) and are left out.
- GPF files gain fxTex, zA/zB, envDraws, envUv at the end (older files still read).

### Effects round 3 (2026-12-29, agent/vkfx3): heat shimmer, glow sprites, floor lights, env shine

Cave s04:1 present 2600 and Kelethin s10:0 present 2900, Windows offscreen, fast config + GPU_DRAW,
G (centre 4:3 crop of 1920x1080) | H. Before = main's exe (build-winhost2), after = this branch.

- **(1) Fire heat shimmer, GPU-side** (`HALOGEN_GPU_DRAW_SHIMMER=0`: off). What the game does (cave,
  raw GS list of one frame): after the 3D and before the particles and water, per distortion particle
  one TRXDIR=2 copy of a 24x12..32x16 rect of the world target (FBP 0, PSMCT16, 1280 wide) to (0, 0) of
  a 128-wide buffer (block 15594), then a 4-triangle fan into FBP 0 with TEX0 on that buffer (128x64
  CT16, UV/FST), ALPHA 0x44 (lerp), TEST 0x71001 (ZTST GREATER, colour only): centre alpha 72/128,
  edges 0, the centre's UV a few pixels off its position, so the fire's background wobbles. 18 copies
  and 72 prims per frame here. Capture: the vendor's `g_gsCopyTap` (gs_frontend, at the TRXDIR write)
  puts each copy into engine2d's raw list as an `engine2d::kCopy` prim, in GS order with the submit
  tap; the tap keeps the z-tested prims whose TEX0 is a copy destination (GS Z in Q, FST) and
  `classify` groups them as `Frame::grabs` / `Frame::distort` (GPF tail). Draw
  (`gpudraw::drawDistort`, after the skinned draws, before the fx): the source rects are mapped
  through the fx projection into our pixels, copied out of the colour target into a grab image with
  `vkCmdCopyImage` (the pass ends and restarts with load ops around it; one copy batch per run of
  grabs whose sources no earlier fan of the run touches), and the fans sample it with UVs
  pre-mapped to target pixels. Nothing goes through host memory; gate: copies resolved on the GPU =
  copies seen (18 of 18 per cave frame, `[gpudraw] shimmer ... resolved on the GPU=`; the exit line
  `[gpudraw] totals` sums them). Same engine frame on Linux, off | on | diff x4:
  `/tmp/vk_out/fx3_shimmer_linux_e1782_off_on_diff.png` (bowl rim and barrel edge displaced).
- **(2) Warm floor glow around each brazier.** drawWorldDynamicLight (0x17cb18, polysets with flag
  0x8000) does two things: lightAdd (0x13d230) puts a point light into the 256-unit light grid that
  the VU's lit 0x230/0x210 paths use, and P_FaceSprite (0x1815c8) queues a face sprite (type 2 at
  +0x1e) that drawSingleParticles (0x1820f8) sends as a DIRECT (PATH2) packet: z-tested sprites /
  strips with a 32x32 or 64x64 PSMT4 glow, ALPHA 0x44 or 0x48 (additive). The tap dropped them as 3D.
  Now (a) the vendor's `g_gsGifPath` (set by the GIF arbiter) lets the tap keep z-tested PATH2 prims;
  classify puts those into the target that sample a decodable texture into `Frame::sprites3d`
  (scratch targets are skipped), drawn by `gpudraw::drawSprites3d` after the shimmer
  (`HALOGEN_GPU_DRAW_SPRITES=0`: off); (b) the point light itself: a polyset mesh is drawn many times
  a frame (cave floor tiles share mesh and clip rows, STROW differs) and its VU colours were kept per
  mesh key, last kick wins, so every tile took one instance's colours (mostly an unlit 0x80). Each
  kick now keeps its colours with its clip rows and STROW, and each draw takes the matching kick.
  Mean brightness in rings around the right brazier (40-70 / 110-160 px, 640x448): before G
  21.6 / 24.5 (no falloff), H 25.1 / 18.6; after G 29.3 / 22.1. Linux, same kind of frame, rows-only
  match (hard-edged lit tiles) vs rows + STROW: `fx3_floorlight_linux_rows_vs_rows_strow.png`.
  Pictures: `fx3_cave_before_p2600_G_H.png`, `fx3_cave_after_p2600_G_H.png`, zooms
  `fx3_fire_before_p2600_G_H_zoom.png`, `fx3_fire_after_p2600_G_H_zoom.png`.
- **(3) Kelethin lamp and orb glows**: the same PATH2 face sprites (3 per frame at present 3903 on
  Linux: 32x32 PSMT4, ALPHA 0x48); now drawn. `fx3_kel_before_p2900_G_H.png`,
  `fx3_kel_after_p2900_G_H.png` (yellow lamps and the blue orb get their halos); Linux, sprites off |
  on: `fx3_kel_linux_p3903_sprites_off_on.png`.
- **(4) 0x220 env shine, now on** (`HALOGEN_GPU_DRAW_ENV=0`: off). The base pass is PRIM 0x15c (ABE)
  with ALPHA 0x9 = (Cd - 0) * As + Cs, TCC 1, TFX HIGHLIGHT2: the env colour the env pass wrote
  (ALPHA 0x8000000064, FIX 0x80 = replace) is added scaled by the base texel alpha (Kelethin: mean
  5-38 of 128). That form was unmapped in `bindDrawState`, so the base drew opaque over the env. It
  maps to ONE / SRC_ALPHA, Z writes kept (GS ZMSK, not ABE, decides them). Linux, Kelethin frame
  at present 3901, env off | on: shine on the player's shoulder pads and hood (4210 pixels differ),
  `fx3_env_kel_linux_p3901_off_on_zoom.png`. Not checked against H on Windows (the bridge's env
  whitelist has no HALOGEN_GPU_DRAW_ENV, so only the default could be run there).
- Not drawn yet: z-tested PATH2 prims without FST (Q holds the real Q there, no Z kept). The blob
  shadows are drawn since item 41 (next section).
- Gates: vertex check x 0.000 / y 0.000 (4:3) in every Windows run (geometry unchanged; the new
  draws take the GS's own vertices). Det charcreate with GPU draw off: 102 frames 4800-4850
  byte-identical to /tmp/vkperf_det4 (two runs: after the shimmer/sprite commit and on the final
  Linux build). Windows cave EE busy, fplog lines t 65-85 s, gs_wait < 2%: main 22.36 ms / 28.2 efps,
  this branch 22.23 ms / 28.5 efps (5 lines each, back to back, 29d9c25's code); Kelethin
  7.94 ms / 60.0 efps. The near-fire GS stalls seen in other runs (gs_wait 35-80% from present ~2400)
  hit main's exe too: paraLLEl-GS resolving the same copies, not the GPU draw.
- engine2d: `HALOGEN_GPU_2D_ALL=1` (debug) keeps every prim in the raw list (`hud_N.bin`).

### Blob shadows (item 41, 2026-12-30, agent/m1extras)

- What the game does (Kelethin s10:0, `HALOGEN_GPU_2D_ALL=1` raw list of engine frame 3000):
  modelDrawShadow (0x169848) builds a packet per character and sends it through drawAddToList.
  Per shadow, in GS order: 2 untextured sprites clear a 128x128 CT16 target (FBP 503 here, 439/479
  in other scenes; FBW 2, ZTST ALWAYS), then 9-121 sprites of a 32x32 blob texture (TBP 13696, FST,
  ALPHA 0x68 = Cs + Cd) one per shadow bone, then 2 z-tested STQ triangles into the world target
  with TEX0 on that target (CT16, 128x128, bilinear), vertex colour 19/128, ALPHA 0x80000000a1 =
  (Cd - Cs) * 0x80 (subtractive), TEST 0x51001 (ZTST GEQUAL, colour only). 5 shadows per frame here.
- Why they were missing: the tap dropped z-tested VU prims (only the first per target is kept), and
  classify skipped prims into other targets and anything sampling a target drawn this frame.
- Now: engine2d records which small targets (FBW <= 4) are drawn this frame and keeps the z-tested
  prims that sample them; for STQ prims the GS Z goes into the unused U/V (no texture decode, the
  texels are GS-drawn). classify groups them: `Frame::scratch` (one entry per target use, a new one
  after the previous use was sampled), `scratchPrims` (local pixels), `scratchDraws` + `scratchOf`
  (GPF tail). The renderer draws every target use into one atlas (cell 128 x
  `HALOGEN_GPU_DRAW_SHADOW_SCALE`, default 2) in its own pass before the main pass, with the fx
  program and the prims' own blend, then after the skinned draws the quads sample their cell
  (fx shader: m.zw atlas tile, bit 5 = clip w 1/Q so S/T divide by Q per pixel as on the GS).
  `setGsBlend` maps (Cd - Cs) * C to REVERSE_SUBTRACT with SRC_ALPHA on both sides.
  `HALOGEN_GPU_DRAW_SHADOWS=0` turns it off (winbridge allowlist has it).
- Pictures (Windows, fast config + GPU_DRAW, centre 4:3 crop of 1920x1080; off | on | H):
  `/tmp/m1extras/shadow_s10_2901_off_on_H.png` (Kelethin present 2901), cave:
  `/tmp/m1extras/shadow_s04_2601_off_on_H.png`. Linux GPF, off | on: `/tmp/m1extras/lin_shadow_off_on_2901.png`.
- Cost (2026-12-30): the atlas is kept across frames and same-state scratch prims share a draw. Desktop
  cave smoke (run-host s04:1 2600-2601, fast config + GPU_DRAW), interleaved SHADOWS 0/1/0/1: 60.0 / 59.9
  / 60.0 / 60.0 efps, all 87.6 s with 4 PNGs; the first-cut exe 1 / 0: 60.0 / 60.0. Offscreen run-host
  only renders the PNG presents, so the toggle cannot move efps there; the earlier 18-vs-42 pair and
  the slow cave smokes were the desktop's GPU-stall state that night (all lanes). Laptop cave walk
  (`HALOGEN_FPLOG=1,gpulive`, FPS_MODE=60, DRAW_DISTANCE=ps2, 150 s, t >= 30) 0/1/0/1: 39.53 / 39.66 /
  38.86 / 38.76 efps (51514 shadow tris drawn in a run).

## Cave test (item 28, 2026-12-28, agent/cave)

Profile of a cave with fires, Kelethin and a bigger fight, measured in our port with the new
`HALOGEN_CAVELOG=1` counters (`src/native/cave_prof.cpp`, one `[cave]` line per 5 s; on winbridge,
which passes only whitelisted env keys, `HALOGEN_FPLOG=cave[,EF,ZONE]`), plus the three PCSX2 GS
dumps. Scripts used: `/tmp/cave_scripts/` (run_lin.sh, run_win.sh, summ.py, gsrb.py).

### Scenes

- **Cave: `s04:1`** loads straight into `orccave1` (the slot's first string is the level; every other
  card loads into a town or a hub). Two fire braziers on screen, HUD up by engine frame ~1400.
  Pictures: `/tmp/vk_out/cave_orccave1_linux.png` (CPU raster), `/tmp/vk_out/cave_orccave1_win.png`.
- **Town baseline: `s10:0`** Kelethin (the bench scene).
- **battle1: `s04:1` + warp to `battle1`** (Linux `--warp 3000:battle1`; Windows
  `HALOGEN_FPLOG=cave,1500,battle1`, the new engine-frame warp). No card loads into a battle, and
  the dumped frame shows a dark fort with three braziers and no crowd, so this is not a proven big
  battle; a crowd scene still needs a save or a walk. Picture: `/tmp/vk_out/cave_battle1_linux.png`.
- **PCSX2**: it is running on the Windows side (pine-status: v2.7.136, Champions of Norrath), but the
  bridge exposes only status and slot load, no fps or memory reads, so no live PCSX2 numbers. The
  PCSX2 side comes from its GS dumps (`output/goblin-cave.gs`, `cave.gs`, `town.gs`).

### Numbers (fast config: HOSTCLOCK=1, ENGINE_DRAW=replace; t >= 90 s, battle t >= 200/260 s)

| scene | host | efps | busy ms/ef | 30 fps mode | kicks/f | uploads/f (Mpx) | L->L copies/f | L->H/f | FINISH/f | GPU |
|---|---|---|---|---|---|---|---|---|---|---|
| orccave1 | Linux CPU raster | 3.57 | 270 | 100% | 175.8K | 602 (1.23) | 19.4 | 0 | 7.0 | - |
| orccave1 | Linux NORASTER | 8.25 | 118.6 | 25% (11 switches each way) | 176.6K | 605 (1.23) | 19.8 | 0 | 7.0 | - |
| orccave1 | Windows play.bat | 6.73 | 134.9 | 100% | 176.6K | 605 (1.23) | 19.3 | 0 | 7.0 | 25%, 2.3 GB |
| Kelethin | Linux NORASTER | 59.98 | 11.5 | 0% | 65.0K | 317 (0.94) | 0 | 0 | 8.0 | - |
| Kelethin | Windows play.bat | 28.58 | 20.5 | 100% | 65.2K | 317 (0.94) | 0 | 0 | 8.0 | 25%, 2.9 GB |
| battle1 | Linux CPU raster | 7.23 | 133 | 63% (5-6 switches each way) | 100.2K | 393 (0.83) | 21.6 | 0 | 7.0 | - |
| battle1 | Linux NORASTER | 30.00 | 18.0 | 100% | 100.2K | 393 (0.83) | 22.8 | 0 | 7.0 | - |
| battle1 | Windows play.bat | 0.38 | stall | - | 95.4K | 389 (0.76) | 26-28 | 0 | 7.0 | 10% |
| goblin-cave.gs | PCSX2 dump | - | - | - | 92.3K | 621 (4.3 MB) | 12 | 0 | 7 | - |
| cave.gs / town.gs | PCSX2 dump | - | - | - | 50.5K / 62.0K | 242 / 300 | 6 / 6-8 | 0 | 7 | - |

GPU = nvidia-smi.exe during the run (the bridge unloads the local LLM first, so the GPU was not
shared). Windows battle1: the host loop stalls once battle1 is loaded (host gif 95-97%, EE gs_wait
98-99%, 0.13 presents/s), with HALOGEN_GPU_DRAW=1 and =0 alike; not analysed here.

Per frame in the cave (all hosts): `drawWaterPatch` 40 calls, `drawWorldDynamicLight` 2, `lightAdd`
2, `drawDistortionParticles` 1, polysets 94, drawAddToList 132. `VIPointLight::Raster` and
`VIColorBuffer::Lock` 0: the old "N lights = N colour-buffer passes" theory
(`docs/history/README-2026-12-11.md`) is about the `.srs` VI library, which is dead code in this
game (`docs/render-calls-charcreate.md`). There are no per-light passes; the cave has 2 dynamic lights.

### Cause 1 (our port): the water program 0x1c0 runs in the VU1 interpreter

`HALOGEN_VUSTAT=600`, cave, NORASTER: VU1 program 0x1c0 runs 1276 times per engine frame,
845K VU cycles per frame, **16.3 s of host time in 10 s of wall time** (~100 ms per engine frame,
84% of the EE thread); Kelethin never runs it (VU1 interpreter 4% there). 0x1c0 is a jump-table
slot (`B 0xa88`); the code at 0xa88 is the VU symbol `drawWater` (`nm`: `drawWater` 0xa88,
`waterLoop`, `waterClip`, `backFromWaterClip`), a 17-vertex strip loop with a clip pass. The EE side:
`waterInit__Fv` (0x178188) builds the patch packets with MSCAL 0x38 (`0x14000038`, 0x178260), and
`drawWaterPatch__FP12_worldHeaderP13PolysetHeaderi` (0x178ac0, polyset flag 0x80) sends them, 40 per
frame here. Other interpreted programs in the cave are small (0x240 ~3.3 ms, 0x170 ~0.2 ms per frame).
Fix: a native `drawWater` in `vu_world.cpp` (as 0x180/0x1d0 were done) checked with
HALOGEN_NATIVE_VU_CHECK, then the patches in the engine draw list for HALOGEN_GPU_DRAW. Expected: the
cave's EE busy drops by ~100 ms to the Kelethin range (12-20 ms).

Done 2026-12-28 (agent/water): `run1c0` in `src/native/vu_world.cpp`, code fingerprint 0xa88-0xcb8,
0x1c0 in the default exact list (vendor `ps2_vu1_core.cpp`).

- The program: prologue (vf15 = 526336/526336/2^65/526337, vf31.y = -vf14.w), then 33 steps of a
  2-stage software pipeline (one LQI.x height from ITOP+1.., one 4-qword vertex pair out at ITOP+0x80..:
  last step's FTOI4 UV and projected XYZ, this step's two qwords from the previous row at vi4+0x80..).
  vi9 > 0 (the first two rows of a patch): no XGKICK. Else SQ tag vf14 at ITOP+0x87, and with vi13 != 0
  the cull pass 0xbb0 (the 0x230 cull core: 62 two-qword vertices, ADC from CLIP of the last 3 vs
  1000), XGKICK ITOP+0x87 (62 vertices, tri strip PRIM 0x15c, UV + XYZF2). Every path ends with vi9 -= 1
  and vf31.z += vf14.w (next row). VU timing checked on an interpreter PC/cycle trace: 18 cycles a step,
  the DIV's Q is ready 13 cycles before its MULq and the cull FCAND reads CLIP 4 cycles after it, so
  plain sequential order is exact.
- Exactness: offline (`tools/dl_verify.cpp` built with link stubs, records of `HALOGEN_DL_REC`
  `HALOGEN_DL_PCS=0x1c0`): 2500/2500 cave kicks, all 4 paths (main 2162, cull 180, no-kick 158), GIF,
  memory and every register (VF, VI, ACC, Q, I, MAC, status, clip, PC) equal. In game
  `HALOGEN_NATIVE_VU=0x1c0 HALOGEN_NATIVE_VU_CHECK=f HALOGEN_NATIVE_VU_CHECK_SKIP=0x3ff8`, cave 170 s:
  786,432+ kicks compared, 0 mismatches, 0 fallbacks (the default list with the check: 1.31M kicks, 0).
  Host time per kick 6 us native vs 115 us interpreted. Det charcreate (default list, 102 frames
  4800-4850): byte-identical to the 2026-12-27 vkperf det run (charcreate never runs 0x1c0) and to
  the same build's HALOGEN_NATIVE_VU=0 run (interpreter only).
- Cave, fast config (+NORASTER on Linux, GPU_DRAW=1 on Windows), t >= 90 of 150 s:

| host | before efps / busy ms | after efps / busy ms |
|---|---|---|
| Linux (2 runs each) | 8.33 / 117.8, 8.08 / 121.3 | 29.78 / 26.9, 29.74 / 26.8 |
| Windows (1 run each) | 6.52 / 139.2 | 17.74 / 44.6 |

  Kelethin s10:0 Linux: 59.97 / 12.0 (old list) and 59.99 / 11.9 (new). The cave now sits in the 30 fps
  mode all the time (busy > 16.7 ms); Windows busy is still ~2x Linux (Kelethin is too: 20.5 ms).
- Not done: the water in the GPU draw list. Feeding the handled kick into `enginedraw::gpuFx` (as the
  particles do) gives the geometry vertex-exact by construction, but the fx pass is untextured and the
  water has TME with UV and takes RGBAQ from the EE's earlier A+D (not in the GS snapshot), so it would
  draw as flat quads. Needs: TEX0_1 (+CLUT) at the kick through `enginetex::decodeTex0` per fx batch,
  RGBAQ in the GS debug snapshot (vendor), and a textured fx shader.

### The remaining VU1 programs (agent/vu1rest, 2026-12-28)

Interpreted kicks per engine frame (`HALOGEN_VUSTAT=600`, fast config + NORASTER, t 30-90 s; host ms
from four runs in parallel, so inflated):

| program | Kelethin s10:0 | cave s04:1 | faydark1 s10:3 | gnome hub s12:0 | what it is |
|---|---|---|---|---|---|
| 0x240 (B 0x3100) | - | 18 / 3.8 ms | 7 / 1.25 ms | 39 / 8.7 ms | terrain / model chunks |
| 0x170 (0x870) | - | 8 / 0.24 ms | - | - | matrix repeated into 0x100.. |
| 0x80, 0x120 | 158 + 158 / 0.44 ms | 9 + 9 | 44 + 44 / 0.19 ms | 3 + 3 | light rows, int rows |
| 0x70, 0xb0, 0x1a0 | 36 each / 0.12 ms | 46 each / 0.18 ms | 54 each / 0.19 ms | 66 each / 0.25 ms | setup: rows, bias, count |
| 0x3cd0 (overlay 0x3cf0) | 3 / 0.14 ms | 3 / 0.13 ms | 4 / 0.18 ms | 3 / 0.13 ms | HUD tiles, overlay code |
| 0x130, 0x140 | - | - | - | 1 + 1 / 0.25 ms | not looked at |
| 0x1b0, 0xa0, 0xd0, 0x110, 0x250 | <= 0.04 ms each | 0x1b0 40 / 0.09 ms | small | small | not looked at |

faydark1 alt slot s11:0 also runs 0x220 with fallback reason 3 (4 kicks per frame; an 0x220 variant run220
does not cover; pre-existing).

Native now (`src/native/vu_world.cpp`, all in the default list, vendor `ps2_vu1_core.cpp` list grown to 31
entries so engine draw's 0x3ff8 still fits): 0x240, 0x170, 0x80, 0x120, 0x70, 0xb0, 0x1a0.

- `run240` is a literal transcription of 0x3100-0x3a58 (380 pairs): prologue, lit loop 0x31a0 (with the
  0x3560 light lanes, same scheme as 0x230's 0x2c90) or unlit loop 0x3720, stitch, the CLIP pass over
  4-qword records (cullCore with stride 4 from out+3), then three XGKICKs: records with the tag at
  idx+1, the stored packet at 0x3f6, records with the tag at idx+0. UV = rows vf14/vf17 times the
  normal-stream vector (ITOF4) plus 0.07 * the previous vertex's screen xy. In a pair both halves read
  the old registers (the half that reads goes first). Timing: the FMAND reads the SUB vf27 4 cycles
  earlier, MULq.xyz reads the DIV 7 cycles earlier (ready), the lane RSQRTs are 13 apart (as 0x230).
  The MAC/status left at the end come from the last MULq.xyz vf20 result, saved before the stitch
  loop overwrites vf20 (first cut used vf20 itself: 668 of 1200 cave kicks had MAC/status wrong).
- Exactness: offline `tools/dl_verify.cpp` (link stubs) on `HALOGEN_DL_REC` records from frame 1500:
  0x240 1200 cave kicks (all lit) + 1200 gnome kicks (766 lit + cull, 434 unlit): packets, memory,
  every register (incl. I, P, Q, MAC, status, clip, PC) equal; 0x170/0x80/0x120/0x70/0xb0/0x1a0
  1200 kicks each in Kelethin and the cave, equal. In game, `HALOGEN_NATIVE_VU_CHECK` +
  `HALOGEN_NATIVE_VU_CHECK_SKIP=0x3ff8`, 200 s per scene with the full new list: Kelethin 2.88M+,
  cave 1.31M+, faydark1 s10:3 1.57M+, s11:0 1.31M+ (5890 fallbacks: the 0x220 variant), gnome 1.31M+
  kicks compared, 0 mismatches. Host time per 0x240 kick 16-18 us native vs 200-216 us interpreted.
- Not done: replace mode still sends meshes holding a 0x240 batch through the VIF (now to native 0x240,
  not the interpreter). Doing them in `enginedraw::emit` needs the per-vertex UV (rows + 0.07 * screen
  xy, view dependent, so not cacheable), the two tags and the 0x3f6 packet kick.
- Busy ms per engine frame, fast config + NORASTER, same binary, `HALOGEN_NATIVE_VU` = old list vs
  default, runs in parallel pairs, t >= 90 of 150 s:

| scene | before | after |
|---|---|---|
| Kelethin s10:0 | 9.64 / 9.47 | 8.93 / 8.89 |
| cave s04:1 (30 fps mode) | 26.43 / 26.46 | 22.06 / 22.10 |
| faydark1 s10:3 | 14.12 / 14.16, 11.95 / 11.85 | 12.23, 10.52 / 10.43 |
| gnome hub s12:0 | 24.41 / 24.47 (30 fps mode) | 13.34 / 13.18 (60 fps) |

  Laptop cave s04:1 (GPU_DRAW, FPS_MODE=30, 170 s, `halogen-windows-host.vu1rest.exe`, the same
  env toggle), t >= 90 without gs_wait >= 5: busy 54.39 / 55.81 -> 46.20 / 49.66 ms, efps 14.6 / 14.3 ->
  16.9 / 16.2 (one more after run, overlapped by another agent's laptop job, dropped).
- Hang seen while measuring (pre-existing, parked): in some faydark1 runs the engine stops in
  sceSifCallRpc called from the sound code (ra 0x24ae04 / 0x24a844); 3 of 8 runs with the new list,
  1 of 7 with the old one, all under heavy machine load; the same hang is in a 2026-12-27 cpuperf
  Kelethin run (`/tmp/cpuperf/run_o7.log`).

### EE cost of the cave after the VU1 work (agent/cave60, 2026-12-28)

Linux profile: `perf record -e cpu-clock -F 999` (the 6.8 perf in /usr/lib/linux-tools; WSL has no
PMU), EE thread only, last 40% of a 150 s run, fast config (HOSTCLOCK, replace, NORASTER). Measuring
note: `HALOGEN_CAVELOG=1` installs a GS event observer, which turns off the idle-geometry skip, so
the GS parse grows from 6% to 29% and the cave latches into the 30 fps mode (busy 21-22 ms, two AI
steps a frame). Without it the cave was already at 60: busy 13.65 / 13.52 ms (main's code).

| EE share (cave s04:1) | before (13.6 ms) | after (11.0-12.0 ms) |
|---|---|---|
| VU1 native, water 0x1c0 (`run1c0`, 1280 kicks/frame) | 30% (incl. the hash) | 35% (~4 ms) |
| `fin` (exact FMAC rule, called for every zero result) | 18% | 0.6% |
| VU1 native other (dispatch, fingerprints, 0x240, 0x0c0) | 7% | 10% |
| HUD 0x3ce0 + its 32 KB scratch round trip (memmove) | 2.5% + ~2% | 3.3% |
| engine draw emit / record | 5.8% | 7.4% |
| CPU GS parse (idle tags skipped) | 5.8% | 7.0% |
| VIF / DMA / IPU | 4.3% | 5.8% |
| VU1 interpreter (0x1b0, 0x3cd0, 0xa0...) | 3.5% | 4.6% |
| scheduler, timers, dispatch | 3.1% | 3.6% |
| game code, all of it (AI 0.8, water 1.0, models 1.2, map 1.6, rest 2.3) | ~6% | ~7% |

So what makes the cave cost more than Kelethin (9.4 ms) is the water: VU1 `drawWater` and the
80K GIF vertices it produces. Game-side subsystems (AI, particles, collision, lights, distortion
copies) are each under 1.5% of the EE; no game function is worth a native replacement here.

Cuts (all in `src/native/vu_world.cpp`, plus vendor `ps2_round.h`):
- add/sub/mul/madd: an exact zero result (a == -b, a == b, a zero factor) returns inline with the
  sticky Z/S bits `fin` would set; x87 and MXCSR share the rounding mode (ps2round), so the host
  zero's sign is the long double one. `fin` stays for underflow and overflow.
- `codeKnown`: the microcode fingerprint (FNV over 0.5-2 KB per kick) is memoized on the bytes
  (memcmp against the last bytes hashed, per entry): same result for the same bytes.
- 0x3ce0 HUD variant (`run3ce0Hud`) has no fallback path, so it runs on VU memory in place, not
  on a 16 KB scratch copy copied back after every kick.
- `gifBytes`: one insert per GIF tag instead of one per qword (unless the tag wraps).
- `ps2round` uses the CW+MXCSR asm on Linux too (glibc fesetround was 1-2% of the EE).

Checks: `HALOGEN_NATIVE_VU_CHECK=f HALOGEN_NATIVE_VU_CHECK_SKIP=0x3ff8` 200 s, cave 1.31M kicks and
Kelethin 2.6M / 3.9M kicks, 0 mismatches, 0 fallbacks (after each step); det charcreate 4800-4850
102/102 byte-identical to /tmp/vkperf_det4.

Busy ms per engine frame, cave s04:1, Linux, t >= 90 s: 13.65 / 13.52 -> 12.10 / 12.17 (zero
paths) -> 11.00 / 11.96 (fingerprints, HUD in place; the second run shared the CPU with three
others). 60 efps throughout (auto mode). Windows (FPS_MODE=60, GPU_DRAW, sampler): not measurable
cleanly: the local LLM held the GPU at 99-100% in every run (llama-server, 23 GB), gs_wait 69-84%,
11-21 efps. EE time without the waits (busy x (1 - gs_wait)) base 13.9, after 14.7-15.5 ms: noise
of the contention, not a regression (`fin` 11% of busy samples -> gone, `run1c0` 21%, msvcrt 15%,
HUD tap 7.6%, gpuFx 4.5%, emit 3%). Next on Windows: msvcrt copies (15% of busy) and the HUD tap.

### Cave EE on Windows: SIMD water, gpuFx (agent/wincave, 2026-12-29)

Windows sampler, main 517da6a, cave s04:1, GPU_DRAW, FPS_MODE=60 (% of EE busy samples): `run1c0`
22.3 self, msvcrt 13.5 (callers: tap feed 5.3, operator new 4.8, gpuFx 2.6, FxVertex inserts 2.5,
endFrame 2.0, gif inserts 1.9, arbiter 1.0), ntdll 9.3, gpuFx 14.2 incl, HUD tap 7.1 incl.

- **Water 0x1c0 in SSE** (`vu_world.cpp` `sv::` ops, `run1c0T<true>`): each FMAC op of the row loop is
  one 4-lane SSE op on normalized operands (same IEEE op and MXCSR as the scalar code, so the same
  bits per lane). Sticky Z/S come from movemasks of the same results; a lane the fast rules do not
  cover (under/overflow, a zero sum, a zero product with acc 0) reruns the whole op through the
  scalar functions, so `fin` keeps the exact rule. FTOI4 is `cvttps` with the saturation of `ftoiS`
  (v * 16 is exact in float). `HALOGEN_VU_SIMD=0` runs the scalar loop, `=2` runs both from the same
  state and compares memory, GIF, registers and the flag accumulators.
- **gpuFx** (`engine_fx.cpp`): appends straight into the frame lists under one lock (no per-kick
  vectors), a 3-slot vertex queue for strips/fans (the old queue grew by one vertex per kick), and
  the lists keep the last frame's size reserved.
- captureGpu read the GS snapshot through a reference into a temporary (dangling); now a copy.

Checks: `HALOGEN_VU_SIMD=2` cave 200 s 9.7M kicks, 0 differ; `HALOGEN_NATIVE_VU_CHECK=f
HALOGEN_NATIVE_VU_CHECK_SKIP=0x3ff8` 200 s: cave 1.31M, Kelethin 3.67M, faydark1 s10:3 1.57M kicks,
0 mismatches, 0 fallbacks; det charcreate 102/102 byte-identical to /tmp/vkperf_det4; Windows
same-present cave p2600/2601 vs main's exe: G 0.35-0.37%, H 0.35-0.36% of pixels differ by > 15
(animation; base vs base is 0.6-1.2%), pictures viewed; Kelethin p2900/2901 vs main's exe in the
same session: G 1.75%, H 1.67-1.88%, main vs main (its regress run) G 1.46-1.48%, H 1.82-1.89%.
`tools/regress.sh --win`: 8/8 Linux checks + win s10:0 / s04:1 PASS (results.tsv r6.36 A9 rows).

| EE ms per engine frame, cave s04:1, t >= 90 s | main 517da6a | this branch |
|---|---|---|
| Linux fast + NORASTER (4 runs in parallel) | 10.76 | 8.32 |
| Linux fast + NORASTER, perf on (pair) | 12.86 | 9.97 |
| Linux + GPU_DRAW=1 GPU_PROF=3 (pair; efps) | 20.39 (49.0) | 16.51 (59.8) |
| Windows busy x (1 - gs_wait), sampler on, 3 runs each | 19.2 / 15.5 / 13.6 | 11.0 / 9.95 / 10.5 |
| Windows efps (FPS_MODE=60), same runs | 45.4 / 49.9 / 51.1 | 50.1 / 52.0 / 52.3 |
| Windows sampler non-wait share x frame time | 20.4 / 18.0 / 16.9 | 14.9 / 13.8 / 14.4 |

Windows base runs: main's exe (517da6a, then main 00bc9d8 whose changes are outside the EE paths);
new: 8236031+gpuFx (two runs) and the final cedb126. Runs alternate with other agents' Windows
runs and Linux load, so the spread is wide; the GS wait share rises from 11-29% to 43-46%.

On Windows the GS wait grows as the EE shrinks (gs_wait 11% -> 43%): paraLLEl is now the limit
(agent pgsidle's lane). Left on the Windows EE (% of busy, this branch): `run1c0` 12 incl, HUD tap 8.2
self + buildDrawBatch 2.5, gpuFx 8.5 self (230K FxVertex a frame: the strips become a triangle
list), tap feed copy 7.4, emit 5.6, `run3ce0Hud` 3.9, VIF 3.5.

Open: in the cave 17-27K textured PATH1 tristrips a frame (TEX0 tbp 14567, ALPHA 0x44, TEST
0x3001c = ZTE with ZTST ALWAYS, FRAME fbp 0 fbw 20, PRIM 0x15c) come out of native 0x3ce0 kicks
(the automap: Kelethin p2900 G shows it top right; drawAutoMap 0x1cabd0) and pass the HUD tap as 2D, so classify keeps them in
`hud.prims` and the host's 2D pass draws them. They are not the water (gpuFx's water: tbp 16111,
ALPHA 0x1e00000064, TEST 0x71001). Tap, batch build and the classify copies for them are ~10% of the
Windows EE; the cave's map is a big mesh. Cheaper: a per-kick 2D capture of the 0x3ce0 GIF (as
gpuFx does for fx) instead of one tap call and one Prim per triangle.

### Cause 2 (engine): the 30 fps mode latches once a frame is over budget

The decision is in `engineFrameEnd__Fb` (0x190a48), every engine frame:

- `fullFrameMode` (0x4843e4) = 1 is the 30 fps mode (`trippleBufferMode` 0x4843e0 = its inverse);
  only `engineSetVideoMode__Fb` (0x1913a0) changes it, and it does nothing while `engineDisable30fps`
  (0x48441c) is set or `compositeAlpha` (0x484428) < 0x80.
- To 30: when the frame's flip was missed (inferred from the state block at 0x790ff0 read at
  0x190b7c-0x190bc8), the
  static `switchTo30Counter` (0x484470) counts up; at 31 the engine calls engineSetVideoMode(1)
  (0x190c74). A frame that makes its flip waits on the vblank semaphore (WaitSema 0x190c48) and resets it.
- Back to 60: only in 30 mode, from T0 (0x10000000, reset each frame at 0x190ca0): a frame shorter than
  0x2627 ticks (one field) adds its slack (0x2626 - T0) to `switchToHalfCounter` (0x48446c); a longer
  one zeroes it; at 0x7273 (~3 fields of slack) engineSetVideoMode(0) (0x190b14).
- `lastFrameVBlankCount` (0x486a38) = (T0 + 0x1314) / 0x2626, the fields a frame took, sets the AI
  steps per frame in 30 mode (`engineGetAIStepCount__Fv` 0x1913d8, clamped 1-2).

So a frame over 16.7 ms for 31 frames running puts the game at 30 fps, and it comes back only after
frames well under one field. Measured: Windows Kelethin, busy 20.5 ms, is in 30 fps mode 100% of the
time (lastFrameVBlankCount 2 on 148 of 149 frames); Linux Kelethin at 11.5 ms never leaves 60;
Linux battle1 at 18.0 ms is 100% at 30. Under HOSTCLOCK the T0 read is not wall time (Linux NORASTER
cave: lastFrameVBlankCount 1 on ~80% of frames that each took >= 3 vblanks), so the cave there
flips between modes (11 switches each way in 60 s). Fix for item 30: keep EE busy under ~14 ms
on Windows (Kelethin is 20.5 ms; GPU_DRAW capture and feed, VU1 0x240 interpretation and 300-600
texture uploads per frame are the next items after cause 1), and/or set `engineDisable30fps` so a
slow frame costs one frame, not a latched half rate.

### Cause 3 (PCSX2, and item 29): fire distortion copies out of the render target

There are **no local-to-host transfers**: TRXDIR=1 is 0 in every scene in our port and there is no
ReadFIFO2 packet in any of the three PCSX2 dumps. What the fires do is copy small rectangles of the
live render target inside GS memory: 19-20 TRXDIR=2 per frame in orccave1 (sizes 28x14, 32x16,
20x10, 24x12, 44x22, 48x24; 0 in Kelethin), 12 in goblin-cave.gs (source FBP 0, the 1280-wide
PSMCT16 world target, into a small buffer at block 14255), then a 128x128 scratch target (FRAME page
475) is drawn into and sampled as a texture ~10 times per frame (28 FRAME switches per frame there).
The packets are built by `drawDistortionParticles__Fv` (0x181758; BITBLTBUF/TRXPOS/TRXREG/TRXDIR A+D
at 0x181c68-0x181de0) and queued with drawAddToList (0x15eb80, call at 0x1820b4); `doSuperSample`
(0x18fe00, from engineFrameEnd 0x190cb8) holds the only other TRXDIR=2 builder in the frame path
(640x224); Kelethin shows 0 copies, so it is off there. The GS FINISH writes (7-8 per frame) are
list ends; the EE waits on them in drawWaitFinished (0x15faa0) for 0.1-0.2 ms per frame on Windows,
and sceGsSyncPath (3 per frame) costs ~0. In our CPU GS the copies are memory moves
(drawDistortionParticles 0.02 ms on the EE). On a hardware renderer each copy from a render target
that lives on the GPU forces a sync and a download of that target, which is the PCSX2 slowdown near
fires and torches. Item 29: in the Vulkan renderer do the copy as a GPU image copy of the world
target region into the scratch target's texture (and draw the distortion sprites there), so no copy
ever goes through host memory; the gate should count TRXDIR=2 copies resolved on the GPU, since
TRXDIR=1 is already 0.

## Frame pacing and the 30 fps mode (item 30, 2026-12-28, agent/pace)

Three changes, all inert with `HALOGEN_HOSTCLOCK` off and `HALOGEN_FPS_MODE` unset (det charcreate
4800-4850: 102/102 frame hashes identical to the parent commit's build).

### T0 under HOSTCLOCK (vendor `ps2_memory.cpp`)

`engineFrameEnd` reads T0 twice: at 0x190aec, before its vblank waits (the frame's busy time, for
the slack that returns to 60), and at 0x190c98, after them, then resets it at 0x190ca0
(`lastFrameVBlankCount` = whole frame in fields, the AI steps per frame, clamped 1-2). Under
HOSTCLOCK an EE timer with no compare/overflow interrupt now reads max(wall time, guest-clock time)
since its last COUNT write: wall time so busy reflects the host, guest time where repaid vblanks ran
ahead. The old reading was the guest cycle estimate plus vblank catch-up, close to wall on Windows
Kelethin but wrapping at 16 bits: a 113+ ms frame read as almost no busy time, so the cave flipped
back to 60 every few seconds with `lastFrameVBlankCount` 0/1 (one AI step per frame, the game at half
speed). `fpsmode::install` sets `g_eeHostTimerSaturate` for CoN, so the reset-every-frame T0 holds at
0xFFFF instead of wrapping.

| scene (fast config, t >= 100 s) | before | after |
|---|---|---|
| Linux NORASTER cave s04:1 | 8.0-8.2 efps, mode30 10-25%, 1 switch each way per 5 s, lfvb 0/1 | 7.4 efps, mode30 100%, 0 switches, lfvb = vbpf = 3+ |
| Linux NORASTER Kelethin s10:0 | 60 efps, mode 60 | 60 efps, mode 60 (busy 11.5 ms) |
| Windows Kelethin s10:0 (GPU_DRAW) | 28 efps, mode30 100%, busy 22.8 ms | 28 efps, mode30 100%, busy 22.7 ms |
| Windows cave s04:1 (GPU_DRAW) | 6.7 efps (cave test) | 6.0 efps, busy 153 ms: two AI steps per frame now, not one |

### HALOGEN_FPS_MODE=auto|60|30 (`src/native/fps_mode.cpp`)

Unset or `auto`: nothing is installed (the game's own logic). `60` or `30`: a hook on
`engineFrameEnd` sets `engineDisable30fps` (0x48441c, so `engineSetVideoMode` never runs) and writes
the three mode words as `engineSetVideoMode` would (`fullFrameMode` 0x4843e4, `trippleBufferMode`
0x4843e0, the mirror 0x484474) plus both switch counters, before every frame. The game sets and
clears `engineDisable30fps` itself (`init` 0x27dda4, `allDone` 0x27de14); the hook overrides that.
Linux NORASTER Kelethin, 130 s runs: `=60` 60.0 efps, mode30 0%, every frame 1 vblank (busy
11.8 ms); `=30` 30.0 efps, mode30 100%, `lastFrameVBlankCount` 2 on every frame, vbpf 2 on 97-100%.
winbridge does not pass `HALOGEN_FPS_MODE`, so it is untested on Windows; there Kelethin busy is
22.7 ms, above the 16 ms the =60 gate assumes.

### Windows host pacing (`hosts/windows/frame_pacer.h`, `main.cpp`)

Before, the window loop slept to 60 Hz and presented the newest frame each pass, on its own clock
next to the guest's wall-clock vblanks and the display's refresh, so a 30 fps engine showed as
1/2/3 repeats and a 16 fps one as 3/4. Now, in window mode (`HALOGEN_PACE=0` restores the old loop):

- the loop runs once per FIFO present (no `--fps`; `play.bat` no longer passes `--fps 60`); if
  presents do not block (median under 4 ms) it falls back to the 60 Hz sleep;
- `FramePacer` holds each engine frame for the nearest whole number of refreshes to the engine's
  frame interval (EMA, 0.6 hysteresis): a frame that comes early waits, a late one is shown when
  it lands, the newest replaces an unshown one (2.2 refreshes holds 2 with no drops; 3.75 holds 4,
  a frame in 16 dropped); enhanced mode renders a frame once and re-blits it while held;
- under HOSTCLOCK the guest vblank period follows the measured refresh when it is within 1.5% of
  60 Hz (or half of 120 Hz), via `g_eeHostVblankPeriodNs`, so guest and display do not drift.

Offscreen runs the same pacer on a simulated 60 Hz vsync (wall-time ticks; engine frames placed by
the core's own stamp, `halogen_core_engine_frame_ns`), and FPLOG prints a `pace` line every 5 s and
a `pace run` line at exit: `naive` = flip at the first refresh after each frame (the old window),
`paced` = the pacer. A synthetic check (`tools/pace_sim.cpp`, 2 min per case at 16.683 ms):

| engine | naive p50/p99, irregular | paced p50/p99, irregular, drops |
|---|---|---|
| 30 fps, 3 ms finish jitter | 33/50 ms, 31% | 33/33 ms, 0.1%, 0 |
| 16 fps (62 ms, the laptop 3/4 case) | 67/83 ms, 60% | 67/67 ms, 2.4%, 138 of 1938 |
| 27 fps (frames of 2 and 3 vblanks) | 33/50 ms, 49% | 33/50 ms, 44%, 0 |

Windows Kelethin offscreen (GPU_DRAW, 150 s): naive p50/p99 33.3/100 ms, 48% irregular; paced
33.3/100 ms, 26-28% irregular, 76-81 drops. What is left is the engine itself: 15-20% of its frames
take 3 vblanks (vbpf 2:3 about 120:20 per 5 s at busy 22.7 ms), and no hold turns that into an even
cadence without dropping a frame in five. `HALOGEN_FPS_MODE=30` does not change that on Windows
(it is already 100% in the 30 fps mode); lower busy does.

Not verified (no window through winbridge): that FIFO presents block on the owner's displays, the
refresh measurement and the vblank lock on a real panel, the hold on the laptop's panel (if it is
120/144 Hz, a 30 fps engine is 4-4.8 refreshes per frame and cannot be even), and the minimized /
F9 paths. Tried and dropped: stretching the guest vblanks so a slow 30 fps-mode frame always takes
exactly two (cave: frames took 3+ stretched vblanks anyway, efps fell to 1-5).

### paraLLEl-GS idle while the Vulkan picture is shown (item 30, 2026-12-29, agent/pgsidle)

Before, enhanced mode (Windows host, `HALOGEN_GPU_DRAW=1`) still fed paraLLEl the whole GS stream
so F9 could show the original picture. Cave s04:1, FPS_MODE=60, offscreen, main 517da6a, per 5 s:
25.5M primitives, ~9.9k render passes, ~4.0k pressure flushes (4096-primitive limit), stalls
submit 2.6k / 210-300 ms and pressure 2.3k / 230-330 ms; host thread 45% in the feed. The stream is
14.3 MB per engine frame (~700 MB/s at 47 efps); the host drains it once per loop pass (30 Hz
offscreen), so the 24 MB queue cap was reached between passes and the tap worker, then the EE
(frameDone waits for the forward), waited: gs_wait 12-14%.

Now, while the Vulkan picture is shown (window: enhanced and a G frame exists; offscreen: from the
start, except from present `pgsorigN` (HALOGEN_FPLOG token, default 30 presents before
`--png-frames`) to the last PNG):

- **Compaction on the EE** (`enginetex::forwardCompact`, in `feed()`, before the tap append and the
  forward): every XYZ2/XYZF2 becomes its no-kick form (PACKED: the ADC bit 111; A+D and REGLIST:
  address 0x04/0x05 -> 0x0c/0x0d), so paraLLEl moves its vertex queue but appends no primitive. A
  PACKED tag that sets PRIM (PRE, not a fan) and writes only RGBAQ/ST/UV/FOG/XYZ*/NOP keeps its last
  4 loops (same registers and vertex queue after it). IMAGE data, A+D state (TEX0 with CLUT loads,
  TRXREG/TRXDIR, FRAME, ...), REGLIST and partial tags pass unchanged; IMAGE data continued from the
  last transfer passes by count. The tap skips geometry tags anyway, so G is unchanged. 8.58 GB ->
  3.38 GB per 600 engine frames; what is left is mostly uploads (Linux count over 20000 transfers:
  IMAGE 25-27 MB, cut geometry tags 4 MB, A+D tags 0.5 MB).
- The EE latches the host's request (`enginetex::setForwardIdle`) at frameDone, where no transfer
  is half done, and then skips the frame-end wait for the forward. No scanout (`iface.vsync`) while
  idle; the per-present flush still submits the uploads.
- Idle paraLLEl per 5 s: 0 primitives, 0 passes, 0 pressure flushes, ~186k copies, ~6.3k palette
  updates; host thread 8% in the feed. `pgsfull` (FPLOG token) or `HALOGEN_WINHOST_PGS_IDLE=0`
  keeps the old path; with `HALOGEN_GPU_TEX_FWD=0` (EE forwards directly) nothing is compacted.
- Tried first: the same kick rewrite on the host thread at drain (no compaction): host feed 46% ->
  20% but gs_wait 22-26%, since the queue still carried every byte between 30 Hz drains.

F9 / switch back: the engine frame in flight when paraLLEl stops idling was fed without draws, and
the first whole frame lacks its previous frame (a full-screen pass, bloom-like, reads it). Offscreen
`pgsorig2600`, H vs a `pgsfull` run of the same build at the same presents: 2601 black, 2602 8%
darker (mean 19.7 vs 21.4), 2603-2610 0.7-1.3% of pixels differ by > 24 (original-mode base vs
base at 2601/2602: 0.6-0.9%). So the second whole frame is right. The window keeps the last Vulkan
frame until 4 engine frames after F9, so the black and dark frames are not shown (not verified in
a window: winbridge runs offscreen only).

Numbers (offscreen, t >= 90 of 170 s, `--frames 2600-2601 --max-frames 6000`, GPU free):

| build | efps | EE busy ms | gs_wait |
|---|---|---|---|
| main 517da6a | 46.25 / 43.81 (other agents loading the CPU) | 21.41 / 22.58 | 13.8 / 11.6% |
| main 00bc9d8 | 49.45 | 19.80 | 23.3% |
| kick rewrite at drain, no scanout | 48.11 | 20.61 | 21.9% |
| + no frame-end wait | 49.20 | 20.03 | 26.1% |
| compaction on the host (onGsTransfer) | 54.19 | 18.30 | 1.0% |
| compaction on the EE feed (kept) | 56.45 | 17.46 | 1.0% |
| final, token `pgsfull` (old path), 2 runs | 49.71 / 50.68 | 19.67 / 19.55 | 22.7 / 29.6% |
| final, idle, 3 runs | 57.89 / 55.46 / 49.38 (another agent's det run) | 16.75 / 17.78 / 19.83 | 1.0 / 1.3 / 0.8% |

G picture: idle for the whole run (`pgsorig99999`), G 2600/2601 vs main runs 0.5-1.4% of pixels
(main vs main 0.4-1.4%). Linux cave GPU_DRAW=1 (no paraLLEl, same day) is 17.2-17.4 ms, so the
Windows EE now costs what Linux does; what is left is the engine's own work (water 0x1c0 ~25% of
the EE, gpuFx, the 2D tap, emit), not paraLLEl.

### Lost frames on Windows: late vblanks and probe spam (item 30, 2026-12-29, agent/spikes)

`HALOGEN_FPLOG=1,ftdist` records every engine frame (drawWaitFinished to drawWaitFinished, EE
thread, `src/native/frame_stats.h`): interval `dt`, EE `busy` (dt minus scheduler idle), guest
vblanks in it (`vb`), `fullFrameMode` / `lastFrameVBlankCount`, the worst vblank lateness and
pacing-wait oversleep (vendor EeScheduler probes), and per-frame sums of tap sync / tap queue /
host GS queue waits, GS MB, texture decodes, captureGpu and enginedraw frame-end time. Every 5 s
it prints a `ftdist 5s` line (p50/p95/p99/max of dt and busy, counts dt > 16.7 / > 33, busy >
16.7, vb 0/1/2/3+, mode30), the 3 slowest frames in full (`ftslow`), and `fthost` (vblank late
avg/max, pacing waits and oversleep, host loop pass p50/p99/max); at exit `ftdist run` and 12
`ftslow run` lines cover t >= 90 s.

Cause 1, late vblanks: mingw's timed condition waits (`m_eventCv.wait_until`) convert the steady
deadline through the system clock, which advances in 15.6 ms steps, so the EE's host-clock vblank
waits woke 6 ms late on average, 11-16 ms at worst; `timeBeginPeriod(1)` did not change it. The
guest then saw vblanks in pairs: 11% of engine frames spanned 2 vblanks and 11% none (cave, busy
12.5 ms), and a frame already near 14 ms that lost a few ms to a late wake missed its flip (the
lost frames on a loaded machine). Fix (vendor `HostWait.cpp`, `_WIN32` only): the three timed
waits sleep in <= 0.5 ms high-resolution waitable-timer slices and recheck the event queue, so
an event posted meanwhile waits at most 0.5 ms; Linux keeps `wait_until`. The host also asks for
1 ms timers (FPLOG token `coarsetimer` skips it). After: vblank late avg 0.26-0.29 ms, max 0.6 ms.

Cause 2, probe spam: the vendor's `[tmp]` probes (r3t, V1UNP, VIF1, r3z5, ... 101 sites) log in
present windows 4400-6200 of the boot timeline. A `--load-save` cave run reaches present 4900 at
t ~163 s, and ~500K stderr lines cut the last 5 s window to 39-40 efps (busy 21 ms, frames of 60-80
ms, mode30 on). With a load-save card the core now keeps `g_vifLogFrame` at present - 2^30
(`g_vifLogBias`; enginedraw and the observed-transfer stamps subtract it), so no probe window
matches. Boot runs and halogen-render are unchanged.

No other slow-frame source showed up: tap sync, tap queue and GS queue waits are 0-0.1 ms on every
slowest frame, no decodes, frame end 0.2-0.3 ms; the few frames over 16.7 ms busy (7-23 of 4530)
are EE work spikes of 17-24 ms.

Cave s04:1 offscreen, GPU free, t >= 90 of 170 s (dt is measured at drawWaitFinished, whose place
in the frame moves with the work, so its p99 is ~19 ms even when every frame takes one vblank):

| run | efps avg / min 5 s | busy p50/p99 ms | dt p95/p99 ms | frames vb 0/1/2/3+ | mode30 |
|---|---|---|---|---|---|
| before (auto) | 58.71 / 39.30 | 12.53 / 22.77 | 28.38 / 31.40 | 491 / 3411 / 498 / 34 | 16 |
| 1 ms timers only | 58.68 / 39.33 | 12.56 / 24.22 | 28.52 / 31.83 | 461 / 3469 / 468 / 34 | 14 |
| + precise waits | 58.75 / 40.05 | 12.34 / 23.45 | 18.46 / 23.70 | 5 / 4389 / 12 / 35 | 17 |
| + quiet probes, auto | 59.99 / 59.79 | 11.98 / 14.22 | 18.16 / 18.95 | 6 / 4518 / 6 / 0 | 0 |
| auto, run 2 | 60.00 / 59.83 | 12.29 / 14.74 | 18.16 / 18.99 | 21 / 4492 / 21 / 0 | 0 |
| FPS_MODE=60 | 59.99 / 59.84 | 12.37 / 14.64 | 18.23 / 19.00 | 7 / 4516 / 7 / 0 | 0 |
| FPS_MODE=60, run 2 | 60.00 / 59.81 | 11.92 / 14.08 | 18.05 / 18.81 | 9 / 4513 / 9 / 0 | 0 |

Kelethin s10:0, same setup and build:

| run | efps avg / min 5 s | busy p50/p99 ms | dt p95/p99 ms | frames vb 0/1/2/3+ |
|---|---|---|---|---|
| auto | 59.99 / 59.84 | 6.16 / 7.68 | 17.55 / 18.20 | 0 / 4538 / 0 / 0 |
| auto, run 2 | 60.00 / 59.84 | 6.17 / 7.61 | 17.60 / 18.21 | 4 / 4537 / 4 / 0 |
| FPS_MODE=60 | 59.99 / 59.76 | 6.19 / 7.71 | 17.53 / 18.23 | 4 / 4522 / 3 / 1 |
| FPS_MODE=60, run 2 | 60.00 / 59.80 | 6.24 / 7.51 | 17.56 / 18.02 | 1 / 4535 / 1 / 0 |

The one 3-vblank frame (52.8 ms, busy 6.9 ms) is a 35.7 ms late wake of the whole EE thread, an OS
stall, not engine work. The "before" runs were on a quiet machine (busy 12.5 ms), so they lost
little besides the probe window; with other load (busy 13.3-13.9 ms, the 55.6-56.8 efps of main
2ccb523) the late wakes are what pushed frames past their flip.

### Laptop dips: texture decode bursts at capture (item 40, 2026-12-30, agent/lap60)

`HALOGEN_FPLOG=..samp..` now also buckets busy samples by engine frame: `sself`/`sincl` are the
samples of frames whose EE busy was over 16.7 ms (needs `ftdist`; `ftstat::g_seq`/`g_busyRing`),
printed after `slow frames=N of M`. `tools/ee_samp_sym.py` names them like the other lists.

Cause of the laptop dips (deployed main exe, `ftslow` lines, Kelethin s10:0 and cave s04:1 walks): frames
of 40-110 ms with `texsync` 30-95 ms and 40-110 `decodes`, for tens of seconds while walking. The
EE waited in captureGpu's `sync()` for the tap worker's decodes. `FPLOG dectrace` ([tmp], one line
per decode) on a Linux Kelethin walk: 12958 decodes, 1.59 s; one TEX0 (T8 1024x1024 at TBP 0x3594,
the game's atlas) was 37% of it: ~17 overlapping crops of up to 1016x509, all decoded again
whenever any page of the atlas changed; a third of all decodes produced an image already held.
`HALOGEN_GPU_TEX_KEEP=1` changed nothing (9491 distinct images in 95 s): not the sweep.

- **Merged crops** (`mergeCrop`, `HALOGEN_GPU_TEX_MERGE=0` off): crops of >= 16K texels of one TEX0
  share one image of their bounding box while it stays under 1.5x the larger of the two.
- **Source-block key** (`srcKey`, `Tap::bySrc`): before a decode, a hash of the 256-byte blocks it
  reads (in order) plus PSM/TBW/CSA, crop, CLUT and TEXA, without TBP; a hit reuses the image.
- **Decode** (`decodeBand<P>`): templated per PSM, one block base per run, row bands on 3 helper
  threads for >= 16K texels (`HALOGEN_GPU_TEX_THREADS`, 0 = worker only).
  Linux walk: 12958 -> 7824 decodes, 1588 -> 905 ms; `HALOGEN_GPU_TEX_VERIFY=8` 272K textures, 0 differ.
- **Late resolve** (`finishGpu`, `HALOGEN_GPU_TEX_LATE=0` off): captureGpu no longer syncs. It
  builds the frame with tickets and posts `finishGpu` to the worker (after the frame's ops, before
  frameDone's reset): forget, resolve draws/env/fx, engine2d::take, takeNew/takeDropped, publish.
  `g_gpuPending` keeps a second capture from replacing an unfinished one. `sync()` is a no-op on
  the worker. GPU dumps still finish inline.
- **Water strips** (`HALOGEN_FX_STRIPS=0` off, `=2` checks): a PRE strip tag in the UV+XYZF2 fast
  path is kept as strip vertices + ADC bytes (`GpuFrame::fxStrip`, batch kind | `kFxStrip`);
  `gpuFxExpand` makes the triangle list in gpuTake on the host thread (and before a .gpf write, so
  the dump contract is unchanged). Cave 3600 frames, 0 differ.
- **HUD 0x3ce0 in SSE** (`run3ce0HudT<true>`, `HALOGEN_VU_SIMD=0/2` as for 0x1c0): the tile loop's
  ADD/MUL/FTOI4/ITOF through `sv::`; cave 1.16M kicks vs scalar 0 differ; native check cave 1.57M,
  Kelethin 3.93M kicks, 0 mismatches. Laptop cave share 11.6% -> 4.3% of EE busy.
- gpuTake frees the host's previous frame (textures, meshes) on the host thread; the EE's
  `reuseBuffers` used to (GpuFrame move-assign, 2% of cave busy in msvcrt).

Laptop, FPLOG=1,gpulive(,ftdist), FPS_MODE=60, DRAW_DISTANCE=ps2, walk, efps per 5 s for t >= 30:

| run | Kelethin mean / min | cave mean / min |
|---|---|---|
| main exe, 100 s | 55.61 / 44.39 | 50.01 / 36.26 |
| decode + strips, 100 s | 58.03 / 43.50 (PNG window) | 58.62 / 54.23 |
| all, 150 s, sampler on | 59.82 / 59.35 | 60.00 / 59.84 |
| all, 10 min varied walk (`HALOGEN_FPLOG=1,gpulive,ftdist`) | 59.91 / 59.20 | 59.29 / 48.08 |
| + worker frees/strips, 512 MB cap, 10 min, sampler on | - | 59.46 / 52.31 |
| main exe, same cave walk, first 430 s | - | 50.90 / 27.32 |

The 43.5 of the second row is the PNG capture (`pgsorig`: paraLLEl full for the PNG, a 1.5 s host GS
queue stall); gate runs pass `--png-frames` past the end. Left on the laptop EE (cave, % of busy):
msvcrt 9.6 (tap append copies 3.3, vector inserts 2.2), run1c0T 8.8, emit 7.3, VIF1 6.9, gpuFx 4.8,
run3ce0Hud 4.3. Over the 10 min cave walk 3524 of 33817 frames were over 16.7 ms busy (the water-heavy
part around ef 20000-30000) and their samples match the average (msvcrt 10.2, run1c0T 9.8, emit 7.8,
VIF1 7.3, gpuFx 5.2): no single cause, the steady cost there. Host presents (pps) are the next laptop
limit: cave 52.6 per s at efps 59.2 vs main's 55.1 at efps 51 (host pass p50 11.1 ms both). The mesh
`unordered_map` is 0.3% of busy: a flat table would not show.

### Guest time steps: no heartbeat in the engine (item 42, 2026-12-30, agent/timestep)

How CoN steps time: `gameLoop` (0x2cf048) calls `engineGetAIStepCount` (0x1913d8) once per engine
frame and runs `coreGameStep(n)` (0x2cee28), n fixed AI ticks (AI, animation, physics). In the 60
fps mode n = clamp(`nextFrameDrop` + 1, 1, 2), and `nextFrameDrop` (0x4843f0) is never written, so
n = 1 always. In the 30 fps mode n = clamp(`lastFrameVBlankCount`, 1, 2), the previous frame's T0
(576 kHz, mode 0x82 set in engineInit) rounded to fields of 0x2626 ticks; a 30 mode frame is at
least 2 fields, so n = 2. No wall-clock delta reaches the simulation: the step is an integer and
the T0 rounding has half a field of margin, so host jitter cannot make it wobble. The other
time reads (COP0 Count in gameLoop and save code, `VITimer::GetTime` in splash fx, VIStation
and UI text) are not in the frame step. `engineLastAITime` (0x4843e8) is a T0 delta written and never read.

FPLOG token `tstep` (`fps_mode.cpp`): per engine frame the n the game used, the mode, the fields
its picture follows the previous one (flip at the first vblank after the frame end, one field
after the previous flip, two in 30 mode), T0 at the busy read (after `texturePackDown`, as
0x190aec reads it), `lastFrameVBlankCount`, and each mode flip with its cause; a `5s` and a
`run` line. `HALOGEN_TSTEP_CSV=path` writes the frames there and, in the window host, the
paced flips (`path.flips.csv`: flip time, stamp of the engine frame shown), joined by stamp.

Laptop, Kelethin s10:0 walk (item pad script), 150 s, HOSTCLOCK replace GPU_DRAW ps2 distance,
another `halogen-windows-host.exe` (not ours, started 9:28) using ~1.8 cores all the while:

| run | n per frame | fields per frame | mode flips | efps, EE busy |
|---|---|---|---|---|
| offscreen FPS_MODE=60 | 1 on 100%, sd 0 | 1: 87-91%, 2: 9-13% | 0 | 54, 18.3 ms |
| offscreen auto | 2 on 100%, sd 0 | 2 on 99-100% | 1 (60->30 at vb 1381) | 30 |
| window FPS_MODE=60 | 1 tick per flip on 5698 of 5703 | holds 3-7 refreshes (4: 29%) | 0 | 51, 19.5 ms |
| window auto | 2 ticks per flip on 3527 of 3527 | holds 2-9 refreshes (8: 50%) | 1 (60->30 at vb 1390) | 30 |
| offscreen intro cutscene (boot, auto, vb 4050-4800) | 1 on 743 of 743 | 1 on 742 (one 7-field load) | 0 (60 mode) | 59.5 |

Linux NORASTER: Kelethin walk auto n = 1 on every play frame, 0 flips; the intro cutscene in the
60 mode, n = 1, 648 of 649 frames 1 field. So the step never wobbles; what varies is how long
each step stays on screen: a frame over a field (EE busy 18-20 ms here) shows one tick for two
fields, and in the window the host loop also ran late (759-763 passes per 5 s without a wait, so
holds of 3/5/6 refreshes around the 4). That is the opposite of Croteam's heartbeat (constant
display, variable step) and exact guest quanta cannot fix it: there is no measured step to make
exact, and a missed field is a real overrun. `HALOGEN_TIME_QUANTA` was not added.

Mode flips (auto): 60->30 needs 31 frames in a row that found the flip queue free
(`switchTo30Counter`, i.e. each ended after the vblank its predecessor flipped at); on the laptop
that is the first half second of play (T0 busy p50 17-24 ms over the last 32 frames). 30->60
needs T0 busy under one 16.96 ms field (0x2626), the slack summed past 0x7273 (about 3 fields)
with no slower frame between; at a busy p50 of 18 ms that never happens, so auto holds 30. In the
boot run the flips (vb 4950/5799, 9369/10050) are outside the cutscene: loads (busy p50 49-56 ms)
and then a 17.4 ms stretch. The cutscene shaking and the HUD gauges are therefore not time
steps; the per-field picture (field offsets in the 60 mode, SCANMSK) is agent/hudgauge's lead.

## Widescreen world cull (item 34, 2026-12-28, agent/widecull)

The cull is a 6-plane frustum test, no radius. `worldInit` calls `worldSetFrustum(50, 1.33, 80, 1)`
(0x177810; 1.33 is the float at 0x4800c4) and stores 1800.0 at gp-0x1018. worldSetFrustum builds
camera-space plane normals at 0x6eb9b0 (6 x vec3): sides (+-1, 0, tan(25.5 deg) * 1.33), top/bottom
(0, +-1, tan(25.5 deg)), back/front (0, 0, -+1); a second set for the 80 deg guard-band frustum at
0x6eba58. `worldTransformFrustum` (0x177a48, from worldSetViewMatricies 0x17b4e8 every frame and
worldPrecacheWorld) turns both into world planes (0x37eea0 and 0x6eb9f8, vec4), adds 1800 to plane 4's
d (far) and takes 18 off plane 5's (near), and keeps the p-vertex sign tables at 0x6ec790. Split-screen
half-frustum mode (gp-0x38bc) swaps the side planes for (+-1, 0, 0) inside the same call.
`worldDrawWorld` (0x17ab38) walks the world tree; each node and each polyset AABB (record +0x08..+0x1c)
goes through `worldClipCubeToFrustum` (0x177ed0, mask of planes already passed, 0 = outside); a
polyset inside it is drawn (`drawWorldPolyset` 0x179b40, which dispatches the 0x80/0x800/0x4000/0x8000
kinds to drawWorldObject etc.), and `worldClipCubeToClipFrustum` (0x178008) against the 80 deg set only
decides the VU clip pass (a2/ITOP). drawWorldPolyset is skipped once the DMA list has fewer than 3000
qwords left (0x17b014). Objects (drawObjectsTask 0x13f930) test the same world planes.

`HALOGEN_DRAW_DISTANCE=ps2|wide` (`src/native/draw_distance.cpp`): wide hooks worldTransformFrustum and,
for that call only, multiplies the side planes' z by (GPU view aspect) / (4/3) and renormalises, so the
world planes cover the hor+ view; the camera-space planes are restored afterwards (cutscene re-inits of
worldSetFrustum stay the game's). Default wide with HALOGEN_GPU_DRAW=1, else ps2 (nothing installed).
Aspect: HALOGEN_GPU_DRAW_ASPECT / HALOGEN_GPU_DRAW_SIZE (default 1920x1080) at start; the Windows window
sets it from the swapchain every shown frame, and to 0 (PS2 planes) while F9 shows paraLLEl-GS. At or
below 4:3 the hook calls the original unchanged. Top, bottom, near and far are not touched.

- Kelethin s10:0 at load, 1920x1080: polyset draws 36 -> 40, all draws 205 -> 248 (Windows, main
  c3a890c vs this branch, present 2600) / 208 -> 251 (Linux GPF). Pictures: `/tmp/vk_out/wide_win_before_G.png`,
  `wide_win_after_G.png` (H scanout `wide_win_after_H.png`), Linux `wide_before.png` / `wide_after.png`,
  and after a walk north (`--pad-script` SUP 2700-3060) `wide_walk_before.png` / `wide_walk_after.png`:
  with ps2 the upper walkway stops short of the right edge, with wide it runs to the edge (the two runs
  walked different distances, so the views differ).
- CPU (Windows, one run each, HOSTCLOCK + replace, t >= 60 s before the PNG window): main 23.0 ms busy /
  27.7 efps, wide 30.4 ms / 22.9 (a second wide run: 25.9 ms / 25.9). The hook itself is two 24-byte
  copies per frame; the cost is the ~20% more draws. Shared machine (other agents' runs), so +3-7 ms.
- Det charcreate, option unset (nothing installed): 102 frames 4800-4850 byte-identical to the branch
  base binary and to /tmp/vkwin_det_a.
- Open: the owner's arc (top of a 1920x1027 window in front of the hut north of the save point) was not
  reproduced; the walk that should reach it fell into a fight. The vertical extent is the same as 4:3,
  so a cut at the top centre is not from the side planes; next look: the far plane (1800) on the tree
  AABBs and the 3000-qword DMA budget stop above, both of which drop whole chunks.

## Original renderer widescreen (item 58, 2027-01-01, agent/pgswide)

The original renderer (paraLLEl-GS) shows a true 16:9 view the way PCSX2's widescreen patch for
SLUS-20565 does: the game renders a wider field of view squeezed into its 640x448 frame
(anamorphic) and the host shows that frame stretched to the window. 4:3 frames are never stretched.

- Projection (`src/native/draw_distance.cpp`, core hosts only): `worldSetViewMatricies` (0x17b4e8)
  builds the view, char-view and world-view matrices with `matMake*Matrix(f12 = x scale 1.0 at
  gp-0x797c, f13 = y scale 0.4667, f14 = focal 1024)`; `P_DrawParticles` (0x186070) builds its own
  from the x scale at gp-0x790c. Those are the two floats PCSX2's patch rewrites (0x480074 and
  0x4800e4, 1.0 -> 0.75). Hooks on both functions multiply the float by s = (4/3) / aspect for the
  call only and restore it (profile entries worldSetViewMatricies, P_DrawParticles, viewScaleX,
  particleScaleX). The patch's other six words (1.33 -> 1.77 at 0x4800c4 and the cutscene copies)
  are the frustum aspect; the item-34 side-plane hook covers them, now also installed for paraLLEl
  (aspect 0 = PS2 planes until the host widens them). `modelDrawNoCamera` (status screen model)
  is left alone: its screens are shown 4:3.
- HUD (`vendor/parallel-gs` gs_interface.cpp `hud_squeeze_kick`, called from drawing_kick_append):
  per list, the widest z-tested buffer (FBW >= 8) is the picture; after its first z-tested
  primitive, every non-z-tested primitive into it is squeezed by s about the scissor centre
  (vertex x and the primitive's scissor), except sprites spanning the full width (letterbox bars,
  fades), untextured sprites at least 3/4 of the height (clears) and primitives sampling a
  local-to-local copy (heat shimmer, already at projected places). A list starts at the
  downsample of the target into the half-width display buffer. A list whose textured
  primitives before the 3D cover 1/4 of the target (status screen backdrop) is a 4:3 screen: no
  squeeze. `ScanoutResult::anamorphic` = squeeze on, 3D within the last 4 vsyncs, and neither
  this nor the last list is a 4:3 screen. FPLOG token pgshud (or PGS_HUD_LOG) logs per vsync.
- Host (`hosts/desktop/main.cpp`): HALOGEN_PGS_WIDESCREEN unset = on in a window wider than 4:3
  (aspect = the window's, so F9 from a 16:9 enhanced picture keeps 16:9), 0 = off, 1 = on (offscreen
  16:9), W:H = fixed. Offscreen it is off unless set (FPLOG token pgswide through winbridge). The
  squeeze is 1 while the enhanced picture is shown. Every window blit of the scanout fits it: an
  anamorphic frame at the squeeze's aspect, any other at 4:3, pillarboxed or letterboxed (also in
  the F9 crossfade). Offscreen `frame_N_S.png` is the window's picture at 1280x720 (with pgswide or
  FPLOG token pgsshown); `frame_N_H.png` stays the raw scanout (squeezed when wide). `--feed-replay`
  applies the HUD squeeze with HALOGEN_PGS_WIDESCREEN=1.
- Pictures (desktop, winbridge offscreen, HOSTCLOCK + replace; each
  `/tmp/pgsw/view/sbs_*.png` = enhanced G | original wide H shown 16:9 | original 4:3 H):
  Kelethin `sbs_s10_2900.png`, cave `sbs_s04_2600b.png`, fight `sbs_s14_12300.png`; as shown
  `/tmp/pgsw/win_w10b/frame_002900_S.png` (wide), `/tmp/pgsw/win_o10s/frame_002900_S.png` (off,
  pillarbox), status screen 4:3 while wide `/tmp/pgsw/win_wst2/frame_003410_S.png`
  (before the 4:3-screen rule it was stretched: `/tmp/pgsw/view/wst.png`); the memory card
  load screen (present 500, no 3D) is anamorphic=0, shown 4:3. The sides are scene
  content and line up with the enhanced view; HUD, minimap and prompts sit where the 4:3 frame
  has them. First cave run: black voids at the sides while the offscreen cull aspect was set
  before the hook existed (fixed: the value is kept across install).
- 4:3 path unchanged: a Linux feed recording of Kelethin (presents 2895-2905, projection squeezed)
  replayed with main's halogen-desktop and this branch with HALOGEN_PGS_WIDESCREEN=0: 11/11 PNGs
  byte-identical. Live runs differ run to run anyway (animation), so the replay is the check.
- Tried, no effect here: paraLLEl SSAA with high_resolution_scanout and backbuffer promotion both
  left the scanout 640x448 (the game downsamples its 1280x448 target by sprites), so the stretch
  stays soft; not kept.
- Open: 2D drawn at projected places after the 3D with ZTST ALWAYS (floating text over monsters,
  if any) is squeezed twice (x toward the centre by s); none seen in the three scenes. Window
  mode not run here (offscreen only); the laptop windowed check is the owner's.

## HUD text shimmer: field-specific font halves and SCANMSK (2026-12-29, agent/hudshimmer)

- Not an EE bug. The font atlas in `BG/DATA/FONT.LMP` (texels at 0x19ad0, CLUT at the texture +0xdc,
  T8 256x142 uploaded as CT32 128x71) holds every glyph twice: rows 0-70 and 71-141 are the master
  glyph sampled on the two field rows. The EE copy matched the disc byte for byte, and a CT32 write +
  T8 read of the disc bytes reproduces both halves exactly (the "U without its bottom stroke" is in
  the art of one half).
- 30 fps mode (`engineFullFrameMode` 0x484474 = 1, 448-row frame): `_fontPrintu` 0x173958 draws each
  string twice, SCANMSK=2 with one half and SCANMSK=3 with the other (state at 0x4869ac picks the
  half in `drawTexture` 0x1732d8), so the frame holds the full-resolution glyph woven.
- 60 fps mode (field rendering, 224-row buffers): `subfontPrintu` 0x173408 draws one half per field
  (`engineGetField` 0x191300) with a one-row y adjust; only a weave of two fields is crisp.
- Fixes: the CPU GS backend never applied SCANMSK (vendor `gs_cpu_backend.cpp`, last pass won on
  every row); the Vulkan HUD (`engine_2d` Prim::scanmsk, `gpu_draw_2d.frag`) now discards the masked
  rows and samples one texel row per GS row (`HALOGEN_HUD_SCANMSK=0`: old pass); the Windows host
  alternates paraLLEl's interlace phase every scanout instead of 0 (`HALOGEN_PGS_PHASE=0`: old).
- 60 fps mode (`fps_mode.cpp` font weave, `HALOGEN_FONT_WEAVE=0`: off): inside `_fontPrintu` and
  `subfontPrintu` the mode mirror 0x484474 reads 1 and `engineGetField` reads 1 (field 0 adds a
  second half-atlas v offset and samples the next glyph row), so text is woven every frame as in
  the 30 fps mode. The G captures drop the field's half-line XYOFFSET (1824.5 vs 1824), which was
  the one-pixel bob of the world and HUD.
- Result, s10:0 frames 2900-2907, `HALOGEN_FPS_MODE=60` and `=30`: the G name crop is identical
  frame to frame (60: only a passing world particle differs), the U whole, no vertical shift in the
  world or HUD; H is crisp in both modes (identical at 30, small deinterlacer residue at 60).

## VU1 thread (2026-12-30, agent/vu1thread)

- **What runs where** (vendor `ps2_vu1_thread.cpp`, `ps2_memory.cpp` processPendingTransfersImpl,
  off by default; `HALOGEN_VU1_THREAD=1` or FPLOG token `vu1thread` turns it on): a
  D1 (VIF1) or D2 (GIF) kick still gathers its chain on the EE (normal-mode kicks copy their source
  bytes), sets the DMAC registers and queues the completion as before; the bytes go to a 1024-kick
  SPSC ring and one worker runs them in kick order: PATH3 submits, VIF1 unpack, VU1 (native and
  interpreter), XGKICK/DIRECT, the GifArbiter, the GS frontend, the CPU GS, the enginetex tap feed,
  engine-draw emit and the HUD tap. So PATH1/2/3 keep today's order and so do the paraLLEl feed,
  the tap and the HUD capture. VIF0 stays on the EE. The worker spins briefly, then sleeps on a
  condition variable; the EE wakes it only when it sleeps.
- **Where CoN observes VU1/GIF work** (HALOGEN_VU1_THREAD_STATS=1 counts each and the waits;
  Kelethin s10:0, 4760 engine frames): FINISH only through PATH2 (VIF1 DIRECT, ~6 per frame, all
  with FINISHMSK clear: the engine's reloadDMA(-2) chain), LABEL only through PATH3 (~94 per frame),
  no SIGNAL anywhere, nothing through PATH1, no MSKPATH3. The engine never reads VPU_STAT (no CFC2
  vi29 in the game code). EE touches of VU1 memory, GS privileged reads, GIF_STAT and VIF1 register
  writes happen with the worker idle in the level.
- **Sync points** (the EE waits until the ring is empty): drawWaitFinished (frame end, also without
  engine draw), the det vblank park, GS IMR/SIGLBLID/BUSDIR writes and every GS privileged read,
  EE access to VU1 memory, VIF1 register writes, VIF1 FIFO, GIF_STAT reads, the kernel GS/DMA stubs
  that call processPendingTransfers (sceGsSyncPath: ~2 per frame), syncCoreSubsystems, and any
  GS/arbiter entry from another thread. Display register writes do not wait (only the display
  reads them). A CSR write merges its other bits at once and posts its SIGNAL/FINISH clear, so it
  runs after the kicks before it (the FINISH ack in reloadDMA was ~6 full waits per frame).
- **FINISH interrupts stay on the EE**: at the post the EE walks the bytes (PATH3 GIF tags; the VIF1
  stream with the interpreter's own sizing, STCYCL and IMAGE continuation carried across posts) and
  raises one INTC GS interrupt per FINISH A+D write at the same point as inline; the worker only
  sets CSR and counts it off (`finLate`: one the EE did not predict, raised at the next EE sync;
  0 in every run, `finCredit` 0).
- **engine_draw**: a mesh is rebuilt only after its own queued emits ran (`Mesh::inFlight`), a slot
  is reused only after its last emit (`g_slotTaken`); vu_world's flag accumulators are thread_local
  (VU0 programs run on the EE meanwhile). The VU1 MSCAL callback takes FBRST from the kick and no
  longer writes the EE context from the worker.
- **Checks**: det charcreate with the thread on: 336 frame hashes identical to main's det
  (/home/j/git/halogen/build-render/runs/grind/20261229-225317_regress-r6-39c).
- **Laptop** (i7-9750H, the 60 fps offscreen walk with `gpulive`, t >= 40 s of 100 s, base = the
  deployed main exe, run back to back; busy ms / efps mean / efps min):

  | scene | base | VU1 thread |
  |---|---|---|
  | Kelethin s10:0 (4 pairs) | 15.0-15.5 / 56.9-57.1 / 45.9-47.7 | 11.9-12.7 / 55.6-57.5 / 43.1-48.3 |
  | cave s04:1 (last 2 pairs, CSR shadow) | 19.3, 17.7 / 52.9, 54.8 / 32.6, 31.1 | 17.5, 19.2 / 54.1, 52.8 / 33.9, 33.5 |

  Kelethin moves ~6.4 ms per engine frame to the worker and the EE waits 1.7 ms at frame end. The
  cave is worker-bound: 8.9 ms of worker time and 5.8 ms of frame-end wait per frame (stats run),
  so heavy stretches gain nothing; the EE's own time also grows (two busy cores clock lower on
  the laptop). efps is capped by the 60 fps pacing in most stretches.
- **Why off by default**: desktop Windows cave (s04:1) with the GPU shared with the local LLM
  (2026-12-30 night): with the thread on, paraLLEl feed stalls at t=30 and the run stays at 18-23
  efps (2 of 2 runs, frame 2600 not reached in 300 s); with it off the same stalls clear (35 efps;
  60 in a run minutes earlier). Not understood yet; Kelethin was unaffected. Explained 2026-12-31
  (agent/vu1pgs, next section): a GS queue livelock, fixed in the Windows host.
- **Next lead**: split the worker into a VU1 stage and a GS stage (GS frontend, tap feed, HUD tap)
  with a second ordered ring; gpuFx reads the GS state at its kick, so that read needs the GS
  stage to have reached the kick.

## paraLLEl stall with the VU1 thread (2026-12-31, agent/vu1pgs)

- **Cause: a livelock between the GS producer and the host thread.** The core hands each GS
  transfer to `onGsTransfer` (hosts/windows/main.cpp) from the thread that runs the GS frontend
  (the EE, the VU1 worker with `HALOGEN_VU1_THREAD=1`, or the tap worker with GPU_DRAW), inside
  `GS::processGIFPacket`, so with the GS state mutex held. Over the 24 MB queue cap it waited up
  to 200 ms per transfer for the host thread to drain. The host thread drains only between core
  steps, and `halogen_core_step` -> `extractFrame` -> `latchHostPresentationFrame` takes that same
  mutex: the host blocked in its step (host% step 88-100) while the producer waited out 200 ms per
  packet (EE gs_wait 98-99.9%). With the thread on the worker runs kicks back to back and retakes
  the mutex at once, so the host almost never got it: permanent. Without the thread the EE runs
  game code between kicks, so the same stall cleared after 10-60 s (bossground bO1: t 15-50).
- **Fix**: after 20 ms over the cap the producer takes `gsMutex` (try_lock) and drains the queue
  into paraLLEl itself (Granite thread index 0, as the feed thread). `HALOGEN_WINHOST_SELFDRAIN=0`
  restores the old wait; the 5 s `feed` line counts `capwaits` and `selfdrains`.
- **A/B** (laptop, s14:3 pad_nw6, GPU_DRAW=0, thread on, same exe, 170 s, t >= 30 s; efps
  mean/min): SELFDRAIN=0 9.28/0.10 (frozen from t 17, 805 cap waits); default 59.59/56.36
  (10 cap waits, all self-drained).
- **Second fix (vendor `ps2_vu1_thread.cpp`)**: `waitDrained` marked its waiter with one bool; the
  first of two waiters to leave cleared it and the worker stopped notifying the other, which then
  slept forever. Now a count. A run with GPU_DRAW=1, GPU_PRESENT=0 (the picture after F9, no
  takes) and the thread froze the EE for good at ef 855 (t 18, host still presenting, EE busy 0)
  in 1 of 6 runs before this fix, 0 of 4 after (plus 6 F9-switch runs of 600 s); the freeze was not caught with a stack, so the
  link is not proven. FPLOG token `stalldump` prints every thread's stack (exe RVAs) when engine
  frames stop.
- **F9 test offscreen**: FPLOG token `f9everyN` switches pictures every N presents (no takes while
  the original shows), as F9 or a held SELECT does in the window.
- **Cave 3-vblank latch with the thread**: not a latch and not the thread; see "Cave slowdown: water
  sim buffer thrash" below (agent/cavef9).

## Cave slowdown: water sim buffer thrash (item 50, 2027-01-01, agent/cavef9)

- **What the "latch" was.** The pad-scripted cave walk (pad_cave_10m, engine-frame keyed) sometimes
  pins the player against the rock near (2400, 780), in view of a lava field. FPLOG `gtime` there
  (current main, cycle rate 50%): generated guest cycles 11.7M per engine frame (2M elsewhere),
  100% of frames over the 4.9M vblank, 2.8 pace waits and 20 ms asleep per frame, 2.44 vblanks per
  frame, 24 efps, EE busy 20 ms. The top charged pc is 0x178960, the inner loop of `smoothPatch`
  (0x178840): 1.87G of the 2.89G guest cycles per 10 s. At the old 100% rate that is 23M per frame,
  the 3-4 vblanks per frame of the vu1pgs runs. It is permanent only because the player stays
  there; which runs reach that spot is down to pad timing, so renderer and thread only changed the
  route (the thread-off control walked elsewhere).
- **Mechanism.** Each water/lava polyset needs a 0x12b0-byte sim buffer from a pool of 48
  (`worldAllocateWaterPatches`, count at gp-0x38c0). `drawWaterPatch` (0x178ac0) keeps them in an
  LRU; a patch without one takes the oldest and calls `smoothPatch`, which builds a fresh 32x32
  height grid ramped from the four neighbours' edges (1024 iterations, ~134K charged cycles). With
  more patches in view than the pool holds, every draw evicts one drawn later the same frame: in
  the pinned view ~120 patches a frame were drawn and ~115 missed (estimated from the charged pcs).
  A capped pool (`HALOGEN_WATER_POOL=16`, test only) reproduces it anywhere in the cave: every draw
  misses (FPLOG `water`: draws = misses = 35-48 a frame).
- **Fix: `smoothPatch` in C++** (`src/native/water.cpp`), the same operations through the
  runtime's PS2 float helpers (FPU_MUL_S / ADD_S / DIV_S / CVT), charged 2000 guest cycles a call.
  On by default with HALOGEN_HOSTCLOCK set and HALOGEN_DET unset; `HALOGEN_NATIVE_WATER=0` runs
  the game's own code, `=check` runs both on each call and compares the buffer: 34260 of 34260
  calls identical in the pool-16 thrash on Linux (1 in 450 yielded mid-loop and was skipped).
  The thrash itself stays (the game resets those patches' ripples, as on the PS2); only its cost
  goes.
- **A/B** (laptop, s04:1 F9 switch, pool 16, 300 s): original smoothPatch 4.6-5.8M guest cycles
  per frame at 38-47 misses, up to 100% of frames over the vblank, 0.9-1.3 pace waits per frame;
  native 1.0-1.9M at the same miss counts, 0 over, 0 pace waits.

## HUD gauge shake and cutscene HUD (2026-12-30, agent/hudgauge)

- Gauge shake, 60 fps mode: `engineGetField` 0x191300 has four callers, all HUD drawers
  (`textureDrawSuperColor` 0x16e860, `drawTexture` 0x16dc60, `textureDrawColorSpecialHalo`
  0x16e050, `subfontPrintu`). With the field flag at 0x4844ac set (always, from `gameLoop`) they
  snap y to the field's row parity: in s10:0 dumps a gauge layer (T4 sprite, tbp 14738) sat at
  y 62..70 and 64..72 on alternate frames. `frameStartPacket` 0x18fac0 gets the field as its third
  argument and sets XYOFFSET 1824 or 1824.5. `fps_mode.cpp` now holds both (field 1 for the HUD,
  field 0 for the frame start), the values the 30 fps mode draws with. `HALOGEN_FIELD_HOLD=0`: off.
- Cutscene letterbox and subtitles missing in G: the intro cutscene clips the 3D to scissor rows
  42-373 and draws the black bars (y -16..42, 374..464) and the subtitles (rows 376-434) into the
  same target outside that band. `classify` took the HUD window from the 3D's scissor (1280x332)
  and cut them off; it now uses the union of the target's scissors (1280x448; Kelethin unchanged).
## Spell slowdown and Lesser Faydark voids (2026-12-30, agent/spellpop)

Laptop (i7-9750H, RTX 2070 Max-Q), offscreen with `HALOGEN_FPLOG=1,gpulive`, FPS_MODE=60, efps per 5 s for
t >= 30 s of 150 s. Casting is keyboard F (CIRCLE). The host's pad-script frame counter runs about twice
the fplog present count, so 240 script frames are about 2 s.

- **What the spell costs.** The cast is FrostStorm (`msg_run__15FrostStormSpell`, ice shards drawn as
  models): one cast is about 5300 particles over about 8 s, so a cast every 2 s keeps about 30k alive,
  about 1000 kicks of program 0xc0 (32 particles each) per engine frame. G and H agree on the picture
  (`/tmp/spellpop/png_k1_m.png`). On main the 0xc0 loop took 18-20 us per kick on the laptop and 1.7-6.6
  on the desktop under Linux.
- **Cause: emulated TLS.** vu_world's flag accumulators (`g_sticky`, `g_di`, `g_diSticky`) became
  `thread_local` with the VU1 thread; mingw GCC emulates TLS, so every scalar FMAC op called
  `__emutls_get_address` and winpthreads (`pthread_getspecific`, a spin lock, `pthread_once`). The
  sampler's new `samppc` token (leaf PCs) shows those functions on top. Now one gs-relative read of a
  Windows TLS slot (`vuFlags()`); Linux keeps `thread_local`. 0xc0: 19.3 -> 5.7 us per kick. Every
  native VU program on Windows gains (cave walk busy 13.2 -> 12.4 ms).
- **0xc0 in SSE** (`run0c0Simd`, `sv::` ops; `HALOGEN_VU_SIMD=0` scalar, `=2` both and compared):
  Linux 6.6 -> 1.7 us per kick; on Windows it only shows after the TLS fix. Checks: `HALOGEN_VU_SIMD=2`
  196608 kicks, 0 differ; `HALOGEN_NATIVE_VU_CHECK` (skip 0x3ff8) on a casting run 4.72M kicks,
  0 fallbacks, 0 mismatches.
- **VU1 thread** (`HALOGEN_VU1_THREAD=1`, off by default since the desktop cave stalls) moves the
  particle work off the EE thread and is the larger lever for casting and the fight.

| run (s10:0 Kelethin unless noted) | main | TLS fix | TLS fix + VU1 thread |
|---|---|---|---|
| cast every 2 s, walking between | 28.06 / 21.56 | 54.88 / 41.98 | 59.61 / 58.40 |
| mashing (CIRCLE every ~0.33 s, 15 s bursts, standing and walking) | 26.04 / 15.97 | 35.97 / 18.98 | 44.05 / 24.53 |
| s14:3 fight, no input (wide) | 43.02 / 29.73 | 52.85 / 44.75 | 59.17 / 56.84 |
| s14:3 fight, mashing (wide) | 29.77 / 19.57 | - | 52.55 / 38.10 |
| s04:1 cave walk | 59.86 / 57.00 | 59.97 / 59.56 | 60.00 / 59.83 |

efps mean / min. Rows 1, 2 and 5 use DRAW_DISTANCE=ps2. Wide on the laptop (TLS fix, thread off / on):
Kelethin walk 59.72 / 59.00 (busy 12.6 ms); cave walk 59.90 / 57.75 (14.9 ms) / 59.81 / 58.40 (12.1 ms);
the fight row above. Launcher advice: default wide plus `HALOGEN_VU1_THREAD=1` on the laptop.
agent/fpcold's FTZ+DAZ exe on the 2 s casting run: 32.25 / 26.11 (denormals are not the
cause). Mashing still misses the 55 gate: with the VU1 thread the worker is the limit. In a mashing
profile (thread off, % of EE busy) 0xc0 is 11.6, `emit` 11.3 (the ice shard models), gpuFx 6.5, VIF1
4.6, and about 17% sits between `VU1Interpreter::execute` and the native program: PATH1 submission of
each kick's GIF output (arbiter, GS frontend, texture tap, HUD tap). No program falls back.

**Lesser Faydark voids** (owner's screenshots, s14:3 fight; G shows the clear colour where H has ground):

- Not the 4:3 cull: the voids happen with `HALOGEN_DRAW_DISTANCE=wide` too.
- Not the engine's DMA budget: FPLOG token `dmabudget` hooks worldDrawWorld (0x17ab38), whose test at
  +0x4dc stops the whole world walk when fewer than 3000 of the 35000 list units (8 bytes, buffers of
  0x445c0 at 0x37f9e0, cap at gp-0x3588) are left. Over every fight and walk run it never stopped (at
  least 22292 left).
- Not the renderer's handover: the fplog `skips` line counts draws skipped for a missing or old mesh,
  missing texture state, or drawn white for a texture not on the host yet: 0 in every run (window and
  offscreen); the tap and mesh caches never failed an allocation (VRAM 1.65 of 7.3 GB).
- Reproduced in the live window on a Faydark walk (screenshots `/tmp/spellpop/shots_w/`): the void
  frames hold only a few polysets. Captured frames carry 4-12 polysets where normal ones carry about
  104 (`edskip`), and worldDrawWorld itself drew 0 polysets for runs of 300-600 walks (`dmabudget`
  polysets/under30 fields), at about twice the frame rate in those stretches, roughly every 30 s
  along the walk. So the world chunks are missing from the engine's own draw list there, not lost in
  our renderer. The deaths in the fight (HUD empty, fade to black, respawn) and zone changes fall in
  those stretches; why the engine walks the world twice with nothing in it, and whether H shows the
  same or keeps the previous frame (the GS framebuffer is not cleared by G's rules), is open.
- Kelethin walk: no pop-in seen in G vs H over 300 consecutive desktop frames; on the laptop 0 white
  draws and 0 mesh misses, 0-10 untextured draws per 5 s of about 60k.

## Player face and dump hand-over (2026-12-30, agent/playerbody)

- **Face**: the player's skin mesh (OUIJI 0x1130500: qwc 4816 is the head-only LOD of normal play,
  qwc 14440 the full body of close views) draws with ABE and ALPHA 1, (Cd-Cs)*As+Cs, texel alpha 0,
  so it is opaque and the GS writes its Z (ZMSK 0). `bindDrawState` wrote depth only for unblended
  draws and the 0x220 shine form, so the turban and collar backs drawn after it covered the face
  (status screen front view: purple turban inside where the face is; cutscene; play). The tap now
  keeps ZBUF_1/2 and `DrawState::prim` carries `kZKnown`/`kZMask`; depth writes follow ZMSK.
  Status screen (s10:0, `--pad-script 3000:SELECT/8`, present 3410): `/tmp/playerbody/face_before_after_H.png`.
- **Dumps**: a whole-frame dump took the frame the host had not taken yet and marked its meshes and
  textures handed over, so the live picture lost them for the run (clothes and floors missing in the
  first cutscene capture). Dumps now wait for a free frame and re-send what they took.
  `HALOGEN_GPU_DRAW_DUMP_EVERY=N` dumps every Nth engine frame.
- `halogen-ed-gpu`: `HALOGEN_ED_LIST=1` (draws, textures, GS state, alpha-test pass share),
  `HALOGEN_ED_DRAWS=a-b`, `HALOGEN_ED_TEXOUT=dir`, `HALOGEN_ED_MESH=key` (CPU skinning of one mesh).
- Chain walk in `recordWorld`: 64 DMA tags (was 16). Not seen truncating in Kelethin or faydark1.
## World pop-in: the texture decompress thread starved (2026-12-30, agent/worldpop)

The Lesser Faydark voids were world polysets the engine skipped because their texture was not in
the texture cache yet. Our renderer and the cull were not involved; H shows the same holes
(`/tmp/worldpop/pair_before.png`, laptop present 6500-6502: black triangles in both G and H).

- **How the engine streams world textures.** `drawWorldPolyset` (0x179b40) draws a polyset only
  if its texture's data (`+0x14`) is resident; otherwise it calls `texCacheData` (0x1727e0), which
  pushes {texture, index} on a 64-entry ring (0x6e9180, write gp-0x1078, read gp-0x1074), and
  draws nothing. `texProcessDecompress` (0x172838, once per frame in gameLoop) wakes
  `texDecompressThread` (0x16f8b8, priority 6), which allocates cache pages (0x500 pages of 4 KB at
  0x6e5e80; pages used in the last 3 frames stay) and runs `vqDecompress` or the uncompressed path
  (`putBlock` via SPR DMA). It only runs while the main thread blocks, and before each texture
  (0x16f964) and inside one (0x1702bc, 0x1702f4) it goes back to sleep once T0, the time since the
  frame start, passes 0x2048 (14.35 ms; 0x44f6 in the 30 fps mode, gp-0x357c). On a PS2 that is
  the slack between a short frame and its vblank.
- **Why it starved here.** Under HOSTCLOCK, T0 is wall time, which includes our host's own work
  (draw capture, taps). On the laptop T0 at the wake point averages 20 ms and the thread found T0
  over the limit on every wake: `thread sleeps 300 ... with work left 300`, 0 decompressed, the ring
  full, for up to 4253 frames in a row (75 s). With FPS_MODE=60 the 30 fps limit never applies.
  Linux NORASTER (busy 5 ms) never starves; a slow Linux config (GPU_DRAW on this machine, 9 efps)
  starved for 133 frames.
- **spellpop's empty world walks** (0 polysets, twice per frame) are the level load loops
  (gameLoop 0x2cf40c clears gp-0x38c4, so worldDrawWorld only precaches textures at 0x17af78):
  respawns after the fight deaths and zone changes. They are not the voids.
- **Fix** (`src/native/tex_stream.cpp`, `HALOGEN_TEX_SLICE=us`, default 2000 under HOSTCLOCK,
  0 = off, never on in det/exact runs). When the ring holds work at the wake, the thread is raised
  one priority above the main thread and T0 is set to (limit - slice) (or left if lower), so the
  thread's own test sends it back to sleep after the slice. When it sleeps or a slice deadline
  check fires (after each `vqDecompress` / `putBlock`) its priority goes back to 6 and T0 gets
  its own value plus the time spent. Cost on the 400 s walk: 2319 slices, 5.1 s (1.3%).
- FPLOG token `texstream`: per 300 play frames polysets drawn, polysets skipped for a texture
  not resident (frames, longest run), ring depth and drops, textures taken, vq time, the thread's
  sleeps with work left and T0 there, T0 at the wake, pinned cache pages; a cumulative histogram;
  slices; cutscene on/off.

Laptop (another `halogen-windows-host.exe` s14:3 session, not ours, ran all the while), s14:3,
HOSTCLOCK replace GPU_DRAW VU1_THREAD FPS_MODE=60 wide, 400 s looping walk (`/tmp/worldpop/pad_loop.txt`):

| per play frame | before (TEX_SLICE=0) | after |
|---|---|---|
| frames | 17100 | 19800 |
| polysets drawn 0 / 1-9 / 10-29 / 30-59 | 16 / 8 / 507 / 4125 | 16 / 5 / 1 / 0 |
| polysets drawn 60-89 / 90-119 / 120-159 / 160+ | 2788 / 6715 / 2941 / 0 | 1438 / 6692 / 7854 / 3794 |
| skipped 0 / 1-9 / 10-29 / 30-59 / 60+ | 3922 / 706 / 2491 / 4654 / 5327 | 17532 / 2210 / 55 / 3 / 0 |
| longest run of frames with a skip | 4253 | 75 |
| efps mean / min | 52.35 / 37.51 | 56.21 / 38.11 |

With HALOGEN_VU1_THREAD off (launchers since 2026-12-30), final exe, 340 s, slice 0 vs default:

| per play frame | before (TEX_SLICE=0) | after |
|---|---|---|
| frames | 14400 | 11100 |
| drawn 0 / 1-9 / 10-29 / 30-59 | 16 / 22 / 1927 / 523 | 16 / 7 / 0 / 45 |
| drawn 60-89 / 90-119 / 120-159 / 160+ | 3929 / 3940 / 4043 / 0 | 526 / 3063 / 6338 / 1105 |
| skipped 0 / 1-9 / 10-29 / 30-59 / 60+ | 5039 / 2266 / 2585 / 2026 / 2484 | 9813 / 1265 / 17 / 5 / 0 |
| longest run with a skip | 3072 | 52 |
| efps mean / min, EE busy | 49.36 / 30.77, 18.9 ms | 40.34 / 28.87, 22.3 ms |

The efps drop is the world being drawn (slices cost 3.0 s of 340 s): with the VU1 programs back on
the EE thread the full wide world costs about 3.4 ms more per frame and the laptop holds two
fields often. `HALOGEN_DRAW_DISTANCE=ps2` (VU1 thread on) ran 57.96 / 50.32 with the slice.

The 0 and 1-9 drawn frames are load and respawn frames (both runs). The remaining skips are
textures that come into view and are decompressed by the next frame's slice. Pinned cache pages
peaked at 996 of 1280 (wide) and 643 (ps2): the cache is not the limit.

### Boss cutscene (s14:3, northwest of the save stone)

Trigger: `/tmp/worldpop/pad_nw6.txt` (`2800:LY=0/600,3430:LX=0/500,3960:LY=0+LX=0/6000,9960:LY=0/4000`)
with `--pad-script-engine`; the fight at the stone makes it fire in about half the runs (FPLOG
`texstream` prints `cutscene on/off`, gp-0x36d8, which gates cutRunFrame). The cutscene runs ~25 s
from t 65-80 s.

- **Profile** (laptop, VU1 thread on, sampler on, 278 slow frames of 2140; `/tmp/worldpop/bossP5.sym`).
  Slow-frame inclusive: VIF1 chain flattening in `writeIORegister` (reloadDMA's kick, the
  `chainBuf` copies, msvcrt memcpy) 16.7%; the scheduler's per-charge work 14.7% (advanceEeTimers
  9.4%: IPU advance and service, a GIF_STAT map lookup; the IOP's runCycles 5.5%); the texture
  slices 5.8% (the camera pans show new ground); the store-trace call 2.4%.
- **EE sampler fix**: with HALOGEN_VU1_THREAD=1 it attached to the tap worker (the worker's
  forwarded GS transfers came before the EE's announce at its first frame end); the announce now
  retargets it. `ee_samp_sym.py` printed no sself/sincl lists; it does now.
- **Fixes (vendor)**: `ps2TraceGuestWrite` (every guest store) is inline with its watch body cold;
  advanceEeTimers and serviceIpuDma keep the GIF_STAT and fromIPU CHCR map nodes instead of two
  lookups per charge. Left: the chain flattening (per-frame buffers are agent/bufreuse's area).

Cutscene efps (5 s windows inside it; one run each, the other s14:3 session running; noisy):

| run | VU1 thread | efps mean / min |
|---|---|---|
| main code (TEX_SLICE=0), `bossW0_4` | off | 58.95 / 56.91 |
| final exe, `bossW1_2` | off | 57.00 / 51.25 |
| TEX_SLICE=0, `bossB3` | on | 58.08 / 53.18 |
| slice on, before the vendor fixes, `bossP2` | on | 57.36 / 51.87 |

Without the slice the end of the cutscene skipped 2175 polysets in 112 frames (`bossW0_4`, t 95-100);
with it 47-659 per 5 s while the slices took 38-108 ms per 5 s. So the cutscene's dips are the
world it now draws plus its streaming; the vendor fixes are general (the 2.4% store call plus part of the 9.4% timer work) and did
not measurably lift these single runs.

## Live window: pictures shown vs engine frames (item 57, 2027-01-01, agent/livewin)

Owner laptop playtest 2027-01-01 (play-fight.bat, enhanced, live window, often maximized): fine at first, then
from the mini-boss cutscene on, with the ice spell mashed and the camera turned, "sub 10 fps", stop-motion. All our
offscreen laptop runs of those scenes held ~60 efps, because efps counts engine frames, not the pictures the window
shows.

### Windowed runs on the laptop

ssh sessions on sleeperblade are session 0 (no desktop), so `--png-dir`-less runs there never open a window.
`tools/blade_window.sh NAME EXE SECS [ARGS]` writes `C:\halogen-winhost\runs\lw\NAME.bat` (play.bat's fast-path
env plus `LW_ENV`, the exe on the private card copy `runs\lw_card\s14` with `--max-seconds`), registers it as
`schtasks /create /tn halogen-agent /tr ...\NAME.bat /sc once /st 23:59 /it /f` and starts it with
`schtasks /run /tn halogen-agent`: `/it` runs it in the logged-on owner's session, so the window opens on his
desktop. The script holds `/tmp/halogen-blade.lock` for the whole run, waits for a running game (or closes the
owner's exe with `LW_KILL=1`), polls `NAME.done` over ssh and copies `NAME.log` to `/tmp/livewin/blade/`.
Options: `LW_PAD` (engine-frame pad script file), `LW_MAX=1` (maximize 10 s after start through user32
ShowWindow, `tools/blade_maxwin.ps1`, the same as the owner's maximize button), `LW_GPU=1` (nvidia-smi
utilization and clocks each second to `NAME.gpu.csv`), `LW_SAVE`. F9 switches in a window: FPLOG token
`f9everyN` (now window too). The log shows `Created swapchain 1280 x 896` (1920 x 1027 maximized) and
`pace: refresh clock DXGI vblank`, `refresh 4.167 ms, guest vblank 16.668 ms (4 refreshes)` on the 240 Hz panel.
`tools/blade_summ.py LOG...` prints efps, shown pictures (`gfps`, or the `skips frames=` render count for older
exes), paced flips, flip p99, pps, busy, gs_wait, tap queue and GPU utilization.

Test switches for the scenes: `HALOGEN_TEST_TELEPORT=x,y,z` (player 1 moved there at HUD frames 60-62; test
only, never in launchers) with `142.4,4140.2,-116.0` and the stick west (`LX=0`) fires the mini-boss cutscene
in every run (the old pad_nw6 walk: about half); `HALOGEN_TEST_GODMODE=2` keeps health and mana full. The owner's
scenario: CIRCLE every 40 engine frames while walking west, and the right stick swept (`RX=0` / `RX=255` every
90 frames). play.bat now keeps every owner run's log (`logs\last.log`, `prev.log`, FPLOG `1,ppos`).

### Measured

- Owner's own log (`logs\last.log`, 1280 x 896): t 35-50 s efps 53-57 but 20-46 pictures per 5 s
  (`skips frames=20`, pacer `holds[9:20]`, flip p50 216 ms): the stop-motion. At the same time the texture tap
  worker's queue filled to its 96 MB cap (`queued=28.5 -> 96.0MB`) and its host copies hit the 512 MB cap
  (`capped` +3000 per 5 s, evicting images used 3-6 frames before). The GPU was not the limit (16-25% busy).
- The picture of an engine frame is finished on the tap worker (`finishGpu`, posted behind the frame's GS
  stream) and only one capture was in flight, so a worker backlog of L ms divides the picture rate to 1/L.
  Offscreen runs show the same once the new FPLOG fields `gfps` (Vulkan pictures per second) and `tapq`
  (tap queue MB) are read; efps alone never showed it.
- Tap worker profile (FPLOG token `samptap`, the sampler on the tap thread; `tapstat`: per 300 frames image
  upload MB by PSM, CLUT loads, decodes, hashed MB, draw states, stale reuses, decoded MB by source): the
  camera sweep uploads ~1 GB of CT32 image data per 300 frames (400 IMAGE transfers a frame) and decodes
  2.5-3.8 GB of texels, all of it world draws (`draw=`; 2D and fx decodes are < 5%): 17-30 decodes a frame
  of 0.3-1 MB crops of T8 atlas pages (e.g. TBW 8, 512 x 1024 declared, crop 506 x 546) whose content changes
  as the game streams tiles into them. Busy split: decode 52% (texel decode 15%, hashing 14%), imageData
  15-22%, copies 15-22%, forward to the paraLLEl queue 11%. With `HALOGEN_GPU_TEX_KEEP=1` the host copies grow
  without bound (5 GB in 100 s): new texel images, not a working set over the cap.

### Fixes (all default on, each with an off switch)

- Captures in flight (`HALOGEN_GPU_PIPE=N`, default 4; 1 = the old one at a time): finished captures queue,
  the host draws the newest and hands over the older ones' textures, meshes and drops in order. A busy tap
  now delays the picture instead of dividing its rate.
- Stale reuse under load (`HALOGEN_GPU_TEX_STALE=K`, default 8; 0 off): while more than 16 MB of GS stream
  wait behind the batch the worker runs, a cache key (TEX0, crop, CLUT, TEXA) whose pages changed keeps its
  image from at most K tap frames ago instead of a re-decode. The worker sheds load and catches up (queue
  <= 17-33 MB instead of 96 MB); exact decodes resume as soon as it keeps up.
- Source key without the slot (`HALOGEN_GPU_TEX_SRCKEY=0`: old): the key of a decode's source blocks no
  longer holds TBP, CBP or TW/TH, so a texture streamed into another slot (its CLUT beside it) hits instead of
  decoding again (decodes that produced existing texels: 25752 -> 4092 in 75 s).
- Image id from the source key (`HALOGEN_GPU_TEX_SRCID=0`: texel hash): the source key fixes the texels, so
  the id no longer hashes the decoded texels (a quarter of the bytes for T8).
- CLUT loads skip when the same CLUT was loaded with no image upload since (`HALOGEN_GPU_TEX_CLUTMEMO=0`:
  off); the CLUT hash uses hashBytes, not a byte-wise FNV (loadClut 7% -> 1% of the worker).

### Laptop A/B, windowed (1280 x 896 unless noted), back to back, t >= 30 s, 150 s each

One exe (this branch merged with main 40bab75) with the five switches off (`HALOGEN_GPU_PIPE=1
HALOGEN_GPU_TEX_STALE=0 _SRCKEY=0 _SRCID=0 _CLUTMEMO=0`, main's behaviour) and on, the same teleport and pads:
west walk with CIRCLE every 40 frames into the cutscene (cut), the same with right-stick sweeps every 90 frames
(cam), and the pad_nw6 walk from the save stone (walk); rows r6.57. (An earlier A/B against main's exe started
main at the save stone: main has no teleport, so those main rows are a different, lighter scene.)

| scene | fixes | efps mean / min | shown / s mean / min | flip p99 | busy ms | tap queue max |
|---|---|---|---|---|---|---|
| cut | off | 60.07 / 57.39 | 55.73 / 5.60 | 46 ms | 9.50 | 26.9 MB |
| cut | on | 60.16 / 59.95 | 60.12 / 59.35 | 23 ms | 9.27 | 12.2 MB |
| cam | off | 52.85 / 43.97 | 22.89 / 2.00 | 352 ms | 14.45 | 96.2 MB |
| cam | on | 60.13 / 59.93 | 58.60 / 51.96 | 30 ms | 8.74 | 18.7 MB |
| cam, maximized 1920 x 1027 | off | 50.56 / 39.37 | 19.58 / 2.00 | 367 ms | 16.51 | 96.1 MB |
| cam, maximized 1920 x 1027 | on | 60.16 / 59.79 | 57.25 / 40.59 | 34 ms | 8.24 | 52.8 MB |
| walk | off | 60.18 / 59.95 | 59.81 / 56.76 | 22 ms | 6.07 | 2.3 MB |
| walk | on | 60.14 / 59.95 | 60.15 / 59.95 | 20 ms | 7.39 | 2.0 MB |
| cam | main 40bab75 + teleport only | 56.08 / 47.36 | 26.43 / 2.00 | 300 ms | 12.56 | - |
| cut | main 40bab75 + teleport only | 59.93 / 52.78 | 54.33 / 6.40 | 64 ms | 10.82 | - |

pps 237-245 (core presents at the 240 Hz refresh) and GPU utilization 13-24% in every run.

G/H check (offscreen, same teleport + sweep, 20 pairs at presents 2400-5250): main median 0.922; branch 0.858;
branch with `HALOGEN_GPU_PIPE=1` 0.946; branch with `HALOGEN_GPU_TEX_STALE=0` 0.871. The stale reuse does not cost
picture agreement; the pipeline does: the G picture lags the scanout by the tap backlog while the camera turns
(the worst pair shows the same view shifted, no wrong textures).

Pipeline depth, windowed camera sweep (shown per second mean / min): `HALOGEN_GPU_PIPE=1` 39.45 / 14.19, 2 49.41 /
29.19, 4 (default) 58.12 / 51.16.

### Left

- Latency while the tap is behind (the G/H lag above); a lower stale threshold or a cheaper tap (texel decode
  15%, hashing 14%, image uploads 15-22% of the worker) would cut it.
- The grey ground flash between loading or death screens: not reproduced (offscreen s14:3 load, G and H fade in
  alike; no white or untextured draws in any log). Needs a death or area change in the owner's FPLOG log.
- With the laptop display asleep the DXGI vblank wait stops blocking (refresh reads 16 ms) and main and this
  branch both stall the window (0 pictures, gs_wait 60%): the host holds gsMutex across a blocking present.
  Seen only with the display off; `tools/blade_window.sh` nudges the mouse first (`tools/blade_wake.ps1`).
