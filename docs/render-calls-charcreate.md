# Render calls on character creation (queue item 2)

Status: **CLOSED 2026-12-15.** Both halves measured. VI* subsystem: 0 calls
(t2f/t2d/t2k). .text draw path: per-frame counts and main callers measured in run
t2u with a dispatcher-side counter (nothing replaced, no stall); character
creation viewed in this run at f5500 (`/tmp/t2u_005500.png`).

## Which render path is the target

CoN's actual renderer is the **.text draw path**, and it is the target for the
native port (not "legacy"): `drawAddToList`, `_drawRecord`, `_modelHeader`,
`Creature::draw`, `map::draw`, `drawCharacterCallBack`, `Player::drawAttachments`,
driven per frame (on character creation, t2u) by `gameLoop` -> `engineFrameStart`
-> `drawStart__Fv` -> `reloadDMA__Fi`. `simpleDrawLoop__FPFv_i` is the per-frame
driver of the pre-charcreate era (intro/loading screens); in t2u every
`engineFrameStart` inside the charcreate window is called from `gameLoop`
(JAL at 0x2cf818), none from `simpleDrawLoop`.

The engine VI* subsystem (`VIRaster`, `VIScene`, `VIPrimBuffer`, `VISkinSprite`,
...) lives in **.srs** (0x1000000 and up): 9,406 functions sit at >= 0x1000000,
3,037 of them reference a VI* class token, and only 10 .text functions do. The
recompiled dense function table is **[0x100008, 0x1358BA0)**
(`register_functions.cpp`), which **covers .srs** (0x1358BA0 > 0x1000000;
e.g. slot(0x1063788) = 4034016), so the all-zero VI* counts below are a real
measurement, not a coverage gap.

## Method

1. (History) Table wrappers over `g_ps2RecompiledFunctionTable`: worked for the
   VI*/driver functions (t2f/t2d/t2k) but stall the game with any .text draw
   wrapper installed (t2g-t2o, t2r/t2s; `docs/PARKING.md`).
2. (This measurement) **Dispatcher counter**: `[tmp]` counter in
   `PS2Runtime::dispatchGuestBranch` (vendor `ps2_runtime.cpp`, `rcc2::note`),
   keyed by target address, on the DirectCall/IndirectCall path. Per-frame rows
   for render frames [4500, 6200), whole-run and window [5000, 6000) top-16
   caller JAL addresses (sourcePc), dumped at f5200/f5800 by the render loop
   (`Rcc2*` accessors, declared in `src/main_headless_render.cpp`). Nothing in
   the function table is replaced, so it cannot stall. Caller PCs resolved with
   `nm` containment.

Frame units: the counter's "frame" is the **render** frame (60 fps host loop);
the guest runs ~10x slower (t2u: 44 guest frames per 600 render frames).
"calls/guest frame" below = count in the window / `engineFrameStart` count in
the same window.

Runs (all: canonical command, fresh mc fixture, 7-entry pad script, `timeout 230`):

| run | counters | reached | charcreate |
|---|---|---|---|
| t2f | 66 VI*/driver | 81,358 f | window f4950-5350 was the pre-transition era (no frame dump) |
| t2d | 66 VI*/driver | 212,766 f | same |
| t2k | 66 VI*/driver | 6,046 f | viewed at f5940 (`/tmp/t2k_f5940.png`) |
| t2r / t2s | 78/79 incl. .text wrappers | wrapper-stalled, black | n/a |
| t2u | 16 .text (dispatcher) | 6,082 f | transition ~f4617 (`gameClear`), bright at f5300, panel + "X Accept O Back Next" bar viewed at f5500 (`/tmp/t2u_005500.png`) |

## .srs VI* subsystem (all 56 targets): 0 calls

All 56 VI-family targets: **total = 0 across the whole run in t2f and t2d**
(and 0 in t2k, which additionally viewed charcreate at f5940). The wrappers were
installed and read back clean, so these are real zero counts, not coverage:

| Group (all 0 calls) | Functions (addr) |
|---|---|
| SKINNED | `VISkinSprite::Raster` 0x116d4f0, `::SetMaterialPal` 0x116d600, `::GetMaterialPal` 0x116d5f8, `VIHSprite::AttachSkin` 0x1063788, `VIPrimBuffer::Bones` 0x1102dc0, `VIFloraSprite::Raster` 0x1006288 (wind-anim vegetation) |
| STATIC WORLD | `VIZone::RenderByVolume` 0x11192b8, `RenderByVolume(i)` 0x11155b0, `RenderRoom` 0x11164d8, `RenderLeaf` 0x1119330, `RenderThroughPortals` 0x11166e0, `VIZoneRoom::Begin/End` 0x111f488/0x111f540, `VIWorld::RenderByVolume` 0x10fe5b0, `RenderByVolume(i)` 0x10fbb48, `RenderByFrustum` 0x10fb910, `RenderByPortals` 0x10fb9d0, `VIGroupSprite::Raster` 0x101cb18, `VILODSprite::Raster` 0x10762e8 |
| SHARED | `VIScene::*` 0x113bb48/1144bf8/1144c60/11420c0/1142e80/1144ac0/113bed8, `VIPrimBuffer::Begin/BeginMaterial/End/CalcBVolumes/Allocate` 0x1101390/1102c48/1101ca0/1102140/1102e60, `VIMaterial::Process/ConstructDMAPacket/ConstructSolidFillPass/ConstructTextPass/ConstructWirePass/CopyLayer` 0x10ceb70/10cec78/10cf2a0/10cedf8/10cf5b0/10cea18, `VIRaster::*` 0x1112d98/1114388/110ad70/110b4b0/110dd08/110d2c0/1114718, `VIEESurfCache::Cache` 0x11320f0, remaining sprites `VISprite` 0x1008128, `VIHSprite::Raster` 0x1060548, `VICSprite` 0x10b2d90, `VINameSprite` 0x10a0938, `VIPointSprite` 0x10cb890, `VIPointLight` 0x10c3aa8, `VIParticleSprite` 0x10a9b98, `VISimpleSprite` 0x1166ff0, `VISoundSprite` 0x117bc58, `VIStreamAudioSprite` 0x1018fd8, `VIEffectVolumeSprite` 0x114e0a8 |
| SUBSYSTEM ENTRIES | `VISetup::MainLoop` 0x1150b48, `MainLoopBegin` 0x11500a8, `MainLoopEnd` 0x1150320, `VIStation::Process` 0x1017f90, `VIGUIPage::Render` 0x103b0b8 |

The skinned-character VI* paths (`VISkinSprite`, `VIHSprite::AttachSkin`,
`VIPrimBuffer::Bones`) are dead code in our build, including on character creation.

## Driver chain (t2u, measured)

| Function | addr | per guest frame | main caller |
|---|---|---|---|
| `gameLoop__Fv` (caller) | 0x2cf048 | 1 (opens each charcreate guest frame) | `main` 0x2d0858 era |
| `engineFrameStart__FUib` | 0x191200 | 1.00 | `gameLoop` JAL at 0x2cf818 (58/58 in window [5000,5800)); `simpleDrawLoop` JAL 0x2cfca0 drove the pre-transition era (3,204 calls, all before ~f5000) |
| `engineFrameEnd__Fb` | 0x190a48 | 1.00 | `gameLoop` JAL at 0x2cfa0c |
| `drawStart__Fv` | 0x15faf0 | 1.00 | `engineFrameStart` JAL at 0x191244 |
| `drawWaitFinished__Fv` | 0x15faa0 | 1.00 | `engineFrameEnd` JAL at 0x190abc |
| `drawListClear__Fv` | 0x15fa40 | 0 (6 calls during the `gameClear` transition at ~f4607) | `gameClear` JAL at 0x1cb74c |
| `gsIntHandler__Fi` | 0x15fac8 | **0 as a dispatch call target**, but its body runs (see reloadDMA row) | entered via a non-call branch (parked) |
| `reloadDMA__Fi` | 0x15ed18 | 7.00 | `gsIntHandler` body JAL at 0x15fad0 (349 in window), `drawStart` JAL at 0x15fb5c (58) |
| `engineRunTasks` | 0x191770 | 2.00 | `coreGameStep` / `gameLoop` (t2f) |

## .text draw path on character creation (t2u, measured)

Window: charcreate steady state [5250, 5850) render frames = 44 guest frames
(bust/creature counters come on at the transition ~f4617; the first half
[4650, 5250) is the dark transition, e.g. drawAddToList 46.9 there vs 145.7 in
steady state). Caller counts are the top-16 JAL source addresses in window
[5000, 5800) from the f5800 snapshot.

| Function | addr | marking | calls/guest frame | main caller (count in [5000,5800)) |
|---|---|---|---|---|
| `drawAddToList` | 0x15eb80 | driver (every draw record) | **145.7** (6,411 in 44 f) | `textureDrawSuperColor`+0x370 0x16ebd0 (2838), `drawWorldPolyset`+0xaac 0x17a5ec (1454), `modelDraw`+0x75c 0x16b5d4 (812), `_textureDrawColor`+0x1e4 0x16e83c (580), `drawWorldObject`+0x8c4 0x179b0c (290), `fontEnd`+0xec 0x173074 (264), `modelDrawAttachment`+0x1a8 0x16c208 (155), `drawSingleParticles`+0x794 0x18288c (116), `modelDrawShadow`+0x15cc 0x16ae14 (116), `P_DrawParticles`+0x92c 0x18699c (58), `drawTrails`+0x92c 0x185bfc (58), `drawDistortionParticles`+0x95c 0x1820b4 (58), `_textureDrawFloat`+0x2b0 0x16dc28 (58), `rectangleDraw`+0x228 0x16ee30 (26) - these 15 are 100% of callers |
| `Creature::draw` | 0x109808 | SKINNED (character model) | 2.00 | `msg_draw__3NPC`+0x40c 0x231ecc (116); `msg_draw__7Critter`+0xac 0x1f18bc (0 in window, 316 pre-transition) |
| `drawBust` | 0x1c6da8 | SKINNED (menu portrait) | 1.00 | `HUDDrawFrame`+0x40 0x1c3f00 (58) |
| `drawParticlesTask` | 0x180018 | shared | 1.00 | `engineRunTasks`+0x78 0x1917e8 (58) |
| `map::draw` | 0x15c628 | STATIC WORLD | 0 | - (world goes through `drawWorldPolyset`/`drawWorldObject` instead; parked) |
| `Player::drawAttachments` | 0x1960f0 | SKINNED (weapon/attachments) | 0 | - (`modelDrawAttachment` 0x16c208 is active, ~2.7/f; parked) |
| `drawCharacterCallBack` | 0x1caa40 | SKINNED (per-vertex skin callback) | 0 | - |
| `drawWorldParticleEmitter` | 0x17c930 | static world | 0 (36 total, pre-transition) | `drawWorldPolyset`+0x78 0x179bb8 |
| `drawWorldDynamicLight` | 0x17cb18 | static world | 0 | - |

Reading: the character is drawn by `Creature::draw` twice per guest frame, both
via `NPC::msg_draw` (the character-creation model is an NPC); the portrait bust
once per frame from the HUD; the world through `drawWorldPolyset`/
`drawWorldObject`; the panel/UI quads and text are the single busiest draw-record
producer (`textureDrawSuperColor`, ~49 records/frame) with `fontEnd` second for
text. `map::draw`, `Player::drawAttachments`, `drawCharacterCallBack` and
`drawWorldDynamicLight` are not the live paths despite appearing in the symbol
list.

## Conclusion

- On character creation the live renderer is the **.text draw path**: per-frame
  `gameLoop` -> `engineFrameStart` (1x, plus `engineRunTasks` 2x) -> `drawStart`
  -> `reloadDMA` DMA spin (~7/frame, mostly from the gs interrupt body); the
  draw-record producers are the table above. The **.srs VI* subsystem is dead
  code** in this build (0 calls, two full runs, table covers .srs).
- Item 3 (data behind the top draw paths) targets, by call volume:
  1. `drawAddToList` ~146/guest frame, top producers `textureDrawSuperColor`
     (UI/HUD quads), `drawWorldPolyset` (world), `modelDraw` (character model),
     `fontEnd` (text);
  2. `Creature::draw` 2/frame (skinned character, via `NPC::msg_draw`);
  3. `drawBust` 1/frame (portrait, via `HUDDrawFrame`).
- `[tmp]` counter pieces: vendor `ps2_runtime.cpp` (`rcc2` namespace +
  `Rcc2*` accessors + the `rcc2::note` hook in `dispatchGuestBranch`) and
  `src/main_headless_render.cpp` (decls, per-frame row emission, f5200/f5800
  dumps, `--dump-frames-ranges`). Kept pending the item-3/cleanup decision.

## Parked (one-liners in docs/PARKING.md)

- gsIntHandler entered via non-call branch (0 call dispatches, body runs).
- map::draw / Player::drawAttachments / drawCharacterCallBack /
  drawWorldDynamicLight = 0; world and attachments go through other producers
  whose callers were not measured.
- Wrapper-stall mechanism (whole .text set, not just reloadDMA).
