# Render calls on character creation (queue item 2)

Status: **CLOSED 2026-12-14.** VI* half measured in two agreeing healthy runs; the .text
draw path is identified as the live renderer with its driver chain and caller, but its
per-frame counts are not measurable: the only counting mechanism (table wrappers) itself
stops the run (wrapper-stall artifact, `docs/PARKING.md`).

## Which render path is the target

CoN's actual renderer is the **.text draw path**, and it is the target for the native
port (not "legacy"): `drawAddToList`, `_drawRecord`, `_modelHeader`, `Creature::draw`,
`map::draw`, `drawCharacterCallBack`, `Player::drawAttachments`, driven per frame by
`simpleDrawLoop__FPFv_i` -> `engineFrameStart` -> `drawStart__Fv` -> `reloadDMA__Fi`.

The engine VI* subsystem (`VIRaster`, `VIScene`, `VIPrimBuffer`, `VISkinSprite`, ...)
lives in **.srs** (0x1000000 and up): 9,406 functions sit at >= 0x1000000, 3,037 of them
reference a VI* class token, and only 10 .text functions do. The recompiled dense
function table is **[0x100008, 0x1358BA0)** (`register_functions.cpp`), which **covers
.srs** (0x1358BA0 > 0x1000000; e.g. slot(0x1063788) = 4034016), so the all-zero VI*
counts below are a real measurement, not a coverage gap. The capped dispatch polls in
the healthy run t2k (198 samples) contain **zero** samples with PC >= 0x1000000.

## Method

Counter wrappers installed over the guest function table (`g_ps2RecompiledFunctionTable`)
in `src/main_headless_render.cpp` (`[tmp]` block, kept until item-3 decision). Every
guest transfer goes through `dispatchGuestBranch`, so a wrapper counts every entry.
Each target records whole-run totals, a per-frame row, and top-5 caller PCs (`ra - 4`).
Install read-back and a per-100-frames mismatch check guard against slot clobbering.

Runs (all: canonical command, fresh mc fixture, 7-entry pad script, `timeout 230`):

| run | build | reached | window |
|---|---|---|---|
| t2f | 66 VI* targets | 81,358 f | f4950-5350 (charcreate era) |
| t2d | 66 VI* targets | 212,766 f | same window |
| t2k | 66 VI* targets | charcreate viewed at f5940 (`/tmp/t2k_f5940.png`) | same |
| t2r / t2s | 78/79 (the 12 .text draw wrappers, reloadDMA idx 70 dropped) | wrapper-stalled, black throughout | n/a |

## Frame driver (measured, charcreate window f4950-5350, t2f/t2d)

| Function | addr | total | peak/frame | main callers (count) |
|---|---|---|---|---|
| `gameLoop__Fv` | 0x2cf048 | 1 | opens window at f4950 | `main` 0x2d0c58 (1) |
| `engineFrameStart__FUib` | 0x191200 | 3463 | 1 (from f4959) | `simpleDrawLoop__FPFv_i` 0x2cfc68 (3005), `gameLoop` (355), `loadThreadMain__FPv` 0x2cd898 (94), `coreStartLoadingScreen__Fv` 0x2cdb80 (9) |
| `engineFrameEnd__Fb` | 0x190a48 | 3462 | 1 | same as above (3005 / 354 / 94 / 9) |
| `engineRunTasks` | 0x191770 | 708 | 2 | `coreGameStep__Fii` 0x2cee28 (354), `gameLoop` (354) |
| `engineSyncVBlank` | 0x191180 | 50 | 0 in window | `cdLoad__FPcPvii` 0x165120 (48), `runFrontEnd` 0x1c8098 (1), `cutRunFrame__Fb` 0x18c8f8 (1) |

Reading: `gameLoop` is a one-shot ~355-iteration init phase called from `main`; the
ongoing per-frame driver is `simpleDrawLoop__FPFv_i`, calling `engineFrameStart`/
`engineFrameEnd` once per frame (3,005 of 3,463). `engineRunTasks` runs twice per frame
in steady state. Window scene: inside the 3,463-frame `engineFrameStart` session
(charcreate waits for input); cross-checks t1b f5180 = charcreate (viewed), t2a f5110 =
intro (viewed). t2f itself dumped no frames; its window scene is attributed indirectly
(parked, not a blocker).

## .srs VI* subsystem (all 56 targets): 0 calls

All 56 VI-family targets: **total = 0 across the whole run in t2f and t2d** (and 0 in
t2k, which additionally viewed charcreate at f5940). The wrappers were installed and
read back clean, so these are real zero counts, not coverage:

| Group (all 0 calls) | Functions (addr) |
|---|---|
| SKINNED | `VISkinSprite::Raster` 0x116d4f0, `::SetMaterialPal` 0x116d600, `::GetMaterialPal` 0x116d5f8, `VIHSprite::AttachSkin` 0x1063788, `VIPrimBuffer::Bones` 0x1102dc0, `VIFloraSprite::Raster` 0x1006288 (wind-anim vegetation) |
| STATIC WORLD | `VIZone::RenderByVolume` 0x11192b8, `RenderByVolume(i)` 0x11155b0, `RenderRoom` 0x11164d8, `RenderLeaf` 0x1119330, `RenderThroughPortals` 0x11166e0, `VIZoneRoom::Begin/End` 0x111f488/0x111f540, `VIWorld::RenderByVolume` 0x10fe5b0, `RenderByVolume(i)` 0x10fbb48, `RenderByFrustum` 0x10fb910, `RenderByPortals` 0x10fb9d0, `VIGroupSprite::Raster` 0x101cb18, `VILODSprite::Raster` 0x10762e8 |
| SHARED | `VIScene::*` 0x113bb48/1144bf8/1144c60/11420c0/1142e80/1144ac0/113bed8, `VIPrimBuffer::Begin/BeginMaterial/End/CalcBVolumes/Allocate` 0x1101390/1102c48/1101ca0/1102140/1102e60, `VIMaterial::Process/ConstructDMAPacket/ConstructSolidFillPass/ConstructTextPass/ConstructWirePass/CopyLayer` 0x10ceb70/10cec78/10cf2a0/10cedf8/10cf5b0/10cea18, `VIRaster::*` 0x1112d98/1114388/110ad70/110b4b0/110dd08/110d2c0/1114718, `VIEESurfCache::Cache` 0x11320f0, remaining sprites `VISprite` 0x1008128, `VIHSprite::Raster` 0x1060548, `VICSprite` 0x10b2d90, `VINameSprite` 0x10a0938, `VIPointSprite` 0x10cb890, `VIPointLight` 0x10c3aa8, `VIParticleSprite` 0x10a9b98, `VISimpleSprite` 0x1166ff0, `VISoundSprite` 0x117bc58, `VIStreamAudioSprite` 0x1018fd8, `VIEffectVolumeSprite` 0x114e0a8 |
| SUBSYSTEM ENTRIES | `VISetup::MainLoop` 0x1150b48, `MainLoopBegin` 0x11500a8, `MainLoopEnd` 0x1150320, `VIStation::Process` 0x1017f90, `VIGUIPage::Render` 0x103b0b8 |

The skinned-character VI* paths (`VISkinSprite`, `VIHSprite::AttachSkin`,
`VIPrimBuffer::Bones`) are dead code in our build, including on character creation.

## .text draw path (the live renderer): driver measured, per-frame counts blocked

| Function | addr | marking | calls/frame on charcreate | main caller |
|---|---|---|---|---|
| `drawStart__Fv` | 0x15faf0 | driver | not measurable (wrapper-stall); dispatch poll: active | `engineFrameStart` (JAL at 0x191244) |
| `drawWaitFinished__Fv` | 0x15faa0 | driver | not measurable | `engineFrameStart` era |
| `drawListClear__Fv` | 0x15fa40 | driver | not measurable | `engineFrameStart` era |
| `drawAddToList` | 0x15eb80 | driver (every draw record) | not measurable | draw-record producers below |
| `reloadDMA__Fi` | 0x15ed18 | driver (dropped from counters; DMA, not a draw function) | dispatch poll: **131 of 198 samples** inside it (hot spot, DMA spin) | `drawStart` (JAL at 0x15fb5c), `gsIntHandler` (JAL at 0x15fad0) |
| `map::draw` | 0x15c628 | STATIC WORLD | not measurable | not captured |
| `Creature::draw` | 0x109808 | SKINNED (character model) | not measurable | not captured |
| `Player::drawAttachments` | 0x1960f0 | SKINNED (weapon/attachments) | not measurable | not captured |
| `drawBust` | 0x1c6da8 | SKINNED (menu portrait) | not measurable | not captured |
| `drawCharacterCallBack` | 0x1caa40 | SKINNED (per-vertex skin callback) | not measurable | not captured |
| `drawWorldParticleEmitter` | 0x17c930 | static world | not measurable | not captured |
| `drawWorldDynamicLight` | 0x17cb18 | static world | not measurable | not captured |
| `drawParticlesTask` | 0x180018 | shared | not measurable | not captured |

Why the counts are blocked (wrapper-stall artifact, confirmed on two runs):

- With **any** of the .text draw wrappers installed (7/7 builds, bisected to idx 70
  alone as well as the 12-wrapper set), the guest does exactly **one**
  `engineFrameStart` (t2s snapshot: total=1 @ render-f84, sole caller
  `simpleDrawLoop` JAL at 0x2cfca4), **never** an `engineFrameEnd`, and the display is
  black for every frame (all 6,046 sampled 0/286720 non-black; t2s f5400 viewed, black).
  In the same builds the render thread keeps running to the timeout, so the 523
  per-frame rows f5400-5922 are all zero (t2s) and a frozen
  `JAL 0x191244 -> 0x15faf0 (drawStart)` eventually hits a NULL table slot and the Stop
  policy exits the EE scheduler (`/tmp/run_t2r.log:1194`, `/tmp/run_t2s.log:1194`,
  identical line; t2m/t2n froze on `0x15fb5c -> 0x15ed18 (reloadDMA)`).
- Without the .text wrappers the run is healthy (t2k reached charcreate, viewed f5940),
  but then the .text draw functions are uninstrumented, so their totals being 0 in t2k
  proves nothing. The t2k dispatch poll (198 samples, capped) is the healthy-run
  evidence for the .text side: 131 samples inside `reloadDMA__Fi` 0x15ed18, 41 at
  0x190c50 (`engineFrameEnd`), 7 at 0x19123c (the JAL in `engineFrameStart`), 1 at
  `gsIntHandler` 0x15fac8, 3 each at 0x2cfca8/0x2cf820/0x2cf4fc (`simpleDrawLoop`
  region) - the CPU overwhelmingly sits in the DMA spin of the draw driver.
- Mechanism of the stall (what nulls the slot / kills the first `engineFrameEnd`):
  unknown, parked in `docs/PARKING.md`.

## Conclusion

- On character creation the live renderer is the **.text draw path**: per-frame
  `simpleDrawLoop` -> `engineFrameStart` (1x, plus `engineRunTasks` 2x) -> `drawStart`
  -> `reloadDMA` DMA spin; `map::draw` / `Creature::draw` / `Player::drawAttachments` /
  `drawBust` / `drawCharacterCallBack` are the draw-record producers (skinned vs static
  marking above). The **.srs VI* subsystem is dead code** in this build (0 calls, two
  full runs, table covers .srs).
- Item 3 must target the .text draw paths. Per-frame counts for them are a measurement
  gap (wrapper-stall artifact), not a game unknown; a non-capturing counting method
  (e.g. sampling `ctx->pc` at draw-list record addresses, or instrumenting `drawAddToList`
  from a game-side override like item 4) is the open question for item 3.

## Parked (one-liners in docs/PARKING.md)

- Wrapper-stall mechanism (whole .text set, not just reloadDMA).
- t2f window scene not directly viewed (no frame dump in that run).
