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

# Item 3: data behind the top draw paths

Status: **CLOSED 2026-12-16 13:51 EST (started 12-15 14:08, resumed 12-16
12:02).** All struct layouts confirmed against memory at runtime (runs i3b
`/tmp/run_i3b.log`, i3c `/tmp/run_i3c.log`, i3d `/tmp/run_i3d.log`, i3e
`/tmp/run_i3e.log`; `[tmp] arglog` at the rcc2 counter in
`dispatchGuestBranch`, samples in guest-frame window [5000,5800),
charcreate). The last gap is filled: the packet words at the `a0` cursor
are dumped (the alias mask is now `(v & 0xF0000000) == 0x30000000` - a0 is
the 0x30000000 UCAB mirror of RAM, `addr = a0 & 0x01FFFFFF`), `PolysetHeader
+0` is settled (pointer in all three headers), and the vertex-data location
before VIF is documented (section "Where the packet data sits before VIF").
Evidence greps: `grep -E "^\[tmp\] ARG" /tmp/run_i3{b,c,d,e}.log`,
`grep -E "^\[tmp\] ARGR" /tmp/run_i3e.log`.

Notation: **(R)** = value/layout confirmed against runtime memory in i3b/i3c;
**(D)** = disassembly-only (`/tmp/i3_drawAddToList.s`, `/tmp/i3_drawWorldPolyset.s`,
`/tmp/i3_modelDraw.s`); **(U)** = unverified.

## drawAddToList__FPviP8_textureP11_drawRecordi (0x15eb80)

~146/guest frame (item 2). Single submission point into the per-list draw
chains; the GS/VIF side consumes those chains. The packet words at the a0
cursor are dumped in "Where the packet data sits before VIF" (R, i3d/i3e).

Arguments (R, 8 samples across 4 caller PCs):

| reg | type | observed |
|---|---|---|
| a0 | `void*` | **caller-supplied cursor** in the 0x303xxxxx window (a0hist i3c: 12 distinct cursors x 7 each, 0x30380750..0x303c59b0). 0x303xxxxx is the 0x30000000 UCAB mirror of the same 32MB RAM (`addr = a0 & 0x01FFFFFF`, ps2_memory.h). `*0x4844c8` reads clean as **0x303c59b0** (i3e ARGR) = the top of that cursor window: the global is the packet-ring top, not a separate packet pointer (the earlier "holds 0x303" reading was a 16-char snprintf truncation in the `[tmp]` dumpGlobals line). |
| a1 | `int` | draw-list id: 0 world (from `drawWorldObject`), 1 character (from `modelDraw`, `modelDrawAttachment`), 6 UI rects (from `rectangleDraw` via `textureDrawSuperColor`). |
| a2 | `_texture*` | see `_texture` below; 0 only for the list-6 super-color path. |
| a3 | `_drawRecord*` | 0 in all samples **except** `modelDrawAttachment` (0x16c208) which passed 0x6042e0 (i3c f5220). See `_drawRecord`. |
| a4 | `int` | 0 in all samples. |

Callers (source PCs from the rcc2 log, resolved with `nm`): `drawWorldObject__FP12_worldHeaderP13PolysetHeaderi`
0x179248 (JAL 0x179b0c), `modelDraw` 0x16ae78 (JAL 0x16b5d4),
`modelDrawAttachment__FP12_modelHeaderP8_textureiT0P11_drawRecordUlii` 0x16c060
(JAL 0x16c208), `rectangleDraw__FiiiiiUi` 0x16ec08 (JAL 0x16ee30).

Slot / chain structure (D + R):

- 16B node in the 0x604xxx chain: +0 = `a0 & 0xFFFF` (cursor tag), +4 = a4,
  +8 = a2 (texture*), +0xC = next. The linked flag is **bit 1** of +4 (D;
  the earlier "bit 2" reading was wrong).
- Table at 0x614200: per-list chain heads, 16B entries indexed
  `(group*8 + list)*16`; first four = 0x604200/0x604210/0x604220/0x604230 (R, i3c).
- The per-list slot pointer is at `a2 + 0x20 + 4*list`: `sll $3,$5,2;
  addu $2,$3,$6; lw $4,0x20($2)` (load, 0x15ec0c) and `sw $9,0x20($2)`
  (store, 0x15ec48) use the same computed base, so the store target is
  `a2 + 0x20 + 4*a1` (D). The _texture rows above are the list-0 entries.
- Globals (R): 0x4844c8 = 0x303c59b0 (i3e clean read; the packet-ring top
  in the UCAB window - see a0 above), 0x4868e4 = 0x8 (plausibly the list
  count; ids 0..6 observed), 0x4840b0 = 0xa6f (texture id max), 0x4844a8 =
  texture stamp (grows ~1/guest draw cycle: 0x11b8 @ f5007 -> 0x11e5
  @ f5567).

## _texture (>= 0x48 bytes)

(R) four textures sampled: 0x10d4d80 (character), 0x12f4a00 (attachment),
0x1bbb800 / 0x1bfa800 (world). Dumps: i3b f5137/f5242/f5353, i3c f5220/f5309.

| off | meaning | evidence |
|---|---|---|
| +0x00 | u32 packed (0x22000e char, 0x7001e4 world, 0xa10276) | R (U: semantics) |
| +0x04 | u16 texture id < 0x4840b0 (0x010d, 0x0276, 0x01e4, 0x0100) | R |
| +0x08 | u32 0xa7fb0014 / 0xa7fb010d | R (U) |
| +0x0c | u32 0x7644c2 / 0x7794c8 / 0x78a4ca / 0x1aa4c4 | R (U) |
| +0x10 | ptr: self+0x80 for char/attachment and 0x1bbb800; 0x1bfa800 -> 0x1c15ee4 | R - not a uniform self-offset (U) |
| +0x14 | u32, 0 (0x1bfa800 alone: 0x9a1670) | R (U) |
| +0x18 | u32 changes with use (0x636a5 -> 0xe36a5 on 0x10d4d80) | R (U) |
| +0x1c | u32 stamp == global 0x4844a8 at every use; tracked 0x11c8 -> 0x11de -> 0x11e5. On mismatch the renderer writes the global in and zeroes the 6 words at +0x3c (D; the per-use equality is R) | R + D |
| +0x20 | ptr to the current 16B slot (0x6042b0 / 0x6043c0 / 0x604430 / 0x604510); written by drawAddToList (D `sw $9,0x20($2)`) | R + D |
| +0x24 | ptr, slot-like values at modelDraw entry (0x6043d0, 0x60c3b0) while +0x20 is 0 | R (U: semantics; the per-list slot array is +0x20 + 4*list per the disasm above) |
| +0x3c..+0x48 | 6-word payload, all zero in every entry sample (zeroed on stamp mismatch, D) | R + D |

## _drawRecord

Single non-null sample (R): 0x6042e0, i3c f5220, passed by
`modelDrawAttachment`:
`0x380360 0x2 0x11fe200 0x604320 0x380520 0x0 0x194ea00 0x604290`

| off | reading |
|---|---|
| +0x00 | u32 0x380360 (cursor-like; same 0x380xxx region as `a0 & 0x1FFFFFFF` low parts) |
| +0x04 | flags; bit 1 (0x2) set = linked (D says bit 1, not bit 2) |
| +0x08 | ptr 0x11fe200 (U) |
| +0x0c | next = 0x604320 (chain in the same 0x604xxx region as the draw-list nodes) |
| +0x10 | u32 0x380520 (cursor-like, U) |
| +0x18 | ptr 0x194ea00 (U) |
| +0x1c | prev = 0x604290 |

Consistent with a doubly-linked chain node; single sample, so not confirmed
across values. `modelDraw`'s own a7 (`_drawRecord*`) was 0 in all samples.

## drawWorldPolyset__FP12_worldHeaderP13PolysetHeaderi (0x179b40)

448 calls with a0 = 0xff1200 in the i3c window.

- a0 `_worldHeader*` (R, stable across all dumps): +0=0x3d, +4=0xffd27e,
  +8=0xfffffff5, +0xc=0xffffffeb, +0x10=0xb, +0x14=0xe, +0x18=0x10540b4 (ptr),
  +0x1c=0x36, +0x20=0x1054340 (ptr), **+0x24=0x1054b00 (ptr = first
  PolysetHeader)**, +0x28..+0x38=0, +0x3c=0xffffff70.
- a1 `PolysetHeader*` - three distinct headers, values stable across frames (R):
  - A @0x1054b00 (the one at `_worldHeader+0x24`): +0=0xffd500, +4=0x247,
    +8..+0x1c = 6 floats, +0x20=0x40, +0x24=0x401, +0x28=0xe10, +0x2c=0x1d10,
    +0x30=0x1e0, +0x34=0x312f1.
  - B @0x1054f38: +0=**0x100d3c0 (a pointer)**, +4=0x0, 6 floats at +8..,
    +0x20=0x0, +0x24=0x803, +0x28=0xfffff3d0, +0x2c=0xffffdd50,
    +0x30=0xffffff60, +0x34=0x50000.
  - C @0x1054e84: +0=0x100d310 (ptr), +4=0x0, 6 floats, +0x24=0x803,
    +0x28=0xfffff1f0, +0x2c=0xffffd990, +0x30=0xffffff60, +0x34=0x50000.
  - D: the function loads floats straight from a1+0x0c (0x179f5c/0x179fa8),
    so +8..+0x1c is consumed directly (bounding-box-like, U: exact meaning);
    a 0x20..0x3c float copy loop (0x17a134-0x17a17c) works on a second base
    (U: which struct).
  - **+0 is a pointer in all three (settled, R i3e).** The region each
    points at was dumped at the first in-window call (i3e ARGM lines):
    - A -> 0xffd500: starts `0x0 0x0 0x0 0x50000003 0x8002 0x10000000 0xe
      0x0 ...` - a stored VIF packet stream (DIRECT imm=3 at +0x0c, same
      (0x800X, 0x10000000, 0xe, 0) u64 header as the ring packets) with a
      vertex-like packed 16-bit run from +0x48 (0x8000 0x6921 0x005a 0xff64
      0x0311 0x0393 ... - clamped s16 pairs). "0xffd500 looks like a tag"
      is refuted: it is the top of a per-mesh VIF stream in the top-RAM
      data region.
    - B (0x100d3c0) and C (0x100d310): ASCII name-table records:
      "kelstamps\0" at +0, "stamps.pcb" (B) / "stamps.pl" (C) at +0x50.
      Pointers into a string table, not tags or vertex data.
    - The earlier "2-qword VIF tag at +0..+8" reading stays refuted by the
      floats at +8..+0x1c.
  - B/C are inactive: +0x34 is loaded with `lh`; low16 = 0 in B/C (0x50000)
    -> drawWorldPolyset returns early (0x179c00/0x179c04, D). A's low16 =
    0x2f1 (753) proceeds; the high16 gates the float copy (0x31 vs 0x50,
    both odd/even-checked in the disasm). B/C's name-table +0 is consistent
    with placeholder/inactive entries.
- a2 `int`: 0 for A, 1 for B and C in the samples (U: flag vs index).

## modelDraw__FP12_modelHeaderP8_textureiG6Point3P8Matrix34P14AnimationStateUlP11_drawRecordi (0x16ae78)

9 args (R). Call counts in the i3c window: player 98, seven NPCs 14 each
(0x10c2880 / 0x10aea00 / 0x109ab80 / 0x1086d00 / 0x1070f00 / 0x10e5200 /
0x1206a00).

- a0 `_modelHeader*` (R, player 0x10d5580, 16-word dump): +0..+0xf = 0 -
  the world matrix is **not** pre-written into the header at entry (the
  "matMul 0x156348 writes a0" claim is unconfirmed). +0x10 word 0xff010000
  (bytes: +0x10 u16 = 0, +0x12 u8 = 1, +0x13 u8 = 0xff), +0x18 word 0x10400,
  +0x20 word 0x0. Pointer array at +0x28: 0x10d5600 (= a0+0x80),
  0x10d6c00 (= a0+0x1680), then 0x9fff4f6 / 0xa05 / 0x104 (not pointers).
  Where the character's world matrix actually comes from: **open**.
- a1 `_texture*` = 0x10d4d80 (character; layout above).
- a2 `int` = 1.
- a3: 4-byte by-value `G6Point3` = pointer to a 3-float position on the
  caller's stack (R: 0x1fffa80 -> floats -1283.3 / -2304.7 / 79.8 at i3c
  f5000; values change per sample).
- a4 `Matrix34*`: stack pointer to an 8-word block (R: 0x1fffa20 ->
  `0x3f6c835e 0x3ec3ef14 0 0xbec3ef14 0x3f6c835e 0 0 0` at f5413; a different
  -1.5/1.5 pattern at f5000). Per-call, looks like a partially filled 2D
  transform; element mapping U.
- a5 `AnimationState*` = 0 (all samples). a6 `unsigned long` = 0xffffffff
  (all samples). a7 `_drawRecord*` = 0 (all samples).
- a8 `int`: 0xc4976e55 / 0xc491bbd3 (float bit patterns, ~ -1283 / -1150),
  changes per sample; meaning U.

## Where the packet data sits before VIF (R, i3d/i3e)

The a0 cursor writes a stream of VIF packets into the top-RAM ring (cursors
0x30380750..0x303c59b0; ring top = `*0x4844c8` = 0x303c59b0, i3e ARGR).
Full-packet dumps (i3d f5008..f5180, i3e f5006 + ring base) give this
repeating shape:

    [marker u32, 0]  0x11000000 (VIF_FLUSH)  0x5000000X (VIF_DIRECT,
    imm = X qwords)  GIF packet (X qwords)  [extra data]  next packet ...

- Markers seen: 0x10000005, 0x10000011, 0x10000015, 0x60000007,
  0x6000000e, 0x14000016 (U: per-producer tag; the samples do not tie to
  caller PCs - the alias dump fires on the cursor, not the producer).
- GIF tag q0 = (0x800X, 0x10000000) LE64, X in {2,4,6,d} with X = imm-1 in
  every sample. The low word 0x800X is the game's [data|cmd_id] and the
  high word 0x10000000 the constant marker - the same u64 GS-command
  convention as `Kernel/Stubs/Font.cpp`. Tag q1 = (0x0e, 0x0): the upper
  64 bits carry 16 four-bit register numbers per the emulator's GS parser
  (`gs/gs_frontend.cpp` processGIFPacket); only slot 0 is set, 0x0e =
  indirect GS-register write (writeRegisterPacked case 0x0E, line 1049).
  flg reads 0 (packed) from the duplicate bits; each packed register then
  consumes one 16B qword (e.g. 0x04 XYZF = u16 x, u16 y, 24-bit z,
  8-bit fog - that is the game's on-the-wire vertex encoding).
- The DIRECT payload in the observed samples is state, not vertices
  (indirect write + PRIM writes; no XYZF qwords), so world vertices do not
  ride in the ring packets.
- Extra data after the DIRECT payload in the same ring words: a 16-float
  run (i3e f5125: ... 0x80000000 = -inf ...) - bbox/matrix-like (U: exact
  role), plus (float, u32, u32, 0)-like records (0x9130bc81 0x40078fbd
  0x6 0x0 pattern).
- Vertex data before VIF, per path:
  - world (drawWorldPolyset): per-mesh VIF streams in the top-RAM data
    region - A's PolysetHeader +0 = 0xffd500 (dumped above; packed s16
    vertex pairs from +0x48). The header's own +8..+0x1c floats are copied
    straight into the packet (lwc1 at 0x179f5c/0x179fa8, D), and the 16B
    records at 0xffef70 (dumped i3e: (0x4x, 0x0xxxxx)-like pairs, 40
    records) feed the ring packet at a0+0x0c..+0x18 conditionally (D:
    neg.s, gated on +0x24&0x1 and (u32(+0x34)>>16)&1).
  - character (modelDraw / modelDrawAttachment): the matrix is not
    pre-written into _modelHeader at entry (+0..+0xf = 0, R); the per-call
    Matrix34 is a stack 8-word block (R). World-matrix source: open
    (parked).
- Hand-off to the VIF: the 16B chain nodes (0x604xxx) reference cursors
  (node +0 = a0 & 0xFFFF); `reloadDMA` (gs-interrupt body) is where the
  ring bytes reach the VIF. The DMA read itself is unexamined - item 4.

# Item 4: one static world mesh, logged from the game's VIF/VU1 path

Window 6, 2026-12-17 (runs i4a/i4b/i4c; i4c log = /tmp/run_i4c.log, 5989 frames,
VU1DW one-shot fired at f=5007 startPC=0x230, i.e. character creation confirmed;
disasm+data /tmp/i4c_dis.txt; stream walk /tmp/i4_walk2.out; probe /tmp/i4_probe.py).
Candidate: PolysetHeader A 0x1054b00 (from _worldHeader 0xff1200 +0x24), +0 ->
per-mesh stream 0xffd500.

## 1. The per-mesh stream is a VIF command ring (decoded, not GS data)

V1UNP trace (f=5000, 60+ lines) + the i4a walk decode one repeating per-chunk
pattern (8 UNPACKs + control; the stream holds 8 chunks in the 0x2000-byte
window at 0xffd500, and continues past it):

1. UNPACK 0x69288000, num=39-40, vn=2 vl=1 (6 B/vec) -> dst 0: **positions, 3xs16**
2. UNPACK 0x6a288028, num=39-40, vn=2 vl=2 (3 B/vec) -> dst 40: second attribute
   set, format undecided
3. UNPACK 0x692ac050/0x6929c04e, num=41-42, vn=2 vl=1 (6 B) -> dst 80: third 3xs16
   set (normals?)
4. UNPACK 0x6e01c077/7a, num=1, vn=3 vl=2 (4 B) -> dst 119/122
5. UNPACK 0x6d01c078/7b, num=1, vn=3 vl=1 (8 B) -> dst 120/123
6. UNPACK 0x6c02c079/7c, num=2, vn=3 vl=0 (16 B/vec = 4xf32) -> dst 121/124:
   carries the per-mesh **origin floats ~ (32834-32851, ~0, 1042-1043, 0)** (i4a)
7. UNPACK 0x652cc081..0x6533c081, num=44-51, vn=1 vl=1 (4 B = 2xs16) -> dst 129
8. MSCAL 0x230 (kicks the vu1world program), STCYCL 0x0103, UNPACK 2xs16 -> dst 0x81,
   STCYCL 0x0101

The DIRECT imm=3 qwords (4 qwords) at chunk +0x0c and +0x12fc are GS setup, as
suspected; item 0's packet machinery can decode them as register writes.
Per-chunk vertex count = UNPACK #1 num: 33-43 across meshes (i4a); 40 in the
f=5000 sample. Window total: 146 UNPACKs, 636 3xs16 position vectors.
Sample first vertex of i4a chunk 1: (0x8021, 0x6921, 0x005a) = (-32747, 26913, 90).
V1UNP's "tops=" (the VIF TOP at fetch) alternates 0x100 / 0x27b between chunks:
two VIF substreams (VIF0/VIF1) interleave in the ring; UNPACK VU destination =
(TOP + dst) * 16.

## 2. Where the data sits at kick time (VU1DW, f=5007)

Code: the 0x230 program (128 pairs disassembled) keeps all its constants in VU
vector memory, loaded by 16 LQPCs from vi1 (0x2F0-0x370 -> VF1..VF8, VF11,
VF28-31 = 48 floats). vi1's base is SQPC(VF31.15) at 0x278, with
VF31.15 = ITOF(vi0) at 0x270 and vi0 set by the BRANCH/IADDI prologue
(0x230-0x288). Vertex loop (0x448-0x538): LQPC vi3 -> VF31/VF30 (per-vertex,
auto-inc), LQ vi12 -> VF20/19/29/28 (four vectors from one source), VMUL, DIV,
QCLIP, SQ of 7 vectors -> vi2 (the GS packet), then **XGKICK vi7 at 0x520**.

Data (VU1 data 0x0000-0x3FFC): the vertices DO land in VU1 data memory -
correction 2026-12-19 (run i4c/i4e), the old "hold zeros or the same 64B
pattern, not the vertex data / parked" paragraph is wrong. The UNPACK
destinations at the TOPs hold the chunk's sign-extended s16 triples, e.g.
(396, 848, 445), (396, 848, -515), (258, 364, 445) at 0x1040-0x3580:
mesh-space positions written by the UNPACKs (0x1000 = TOP 0x100 * 16; the
TOP=0x27b set lands at 0x27B0+). Only 0x0000-0x0FFF and the region above the
tops (0x27B0+) are the repeated 64-byte block (16 s16 pairs; vec0 = 5743,
17444, -18079, 17087, 15447, 23279, -21738, -16579) that the program reads as
its constants. Caveat: i4c's VU1DW lines held only 15 of 16 words (160-byte
line buffer in ps2_vif1_interpreter.cpp cut the 16th word); the buffer is now
256 bytes and i4e's dump (/tmp/i4e_full.txt) is the complete one.

## 3. Matrix and projection: BLOCKED (recorded, not guessed)

The VU program's constant source (the world/camera transform) is the LQPC block
via vi1; vi1's value at kick is not dumped, and the 64B block is not a decodable
matrix. Per the item's rule, projection is not attempted on a guessed matrix.
What a next window needs: (a) full-payload dump of one chunk's UNPACKs (or the
ring bytes) for the complete position list; (b) VI/VF register dump at the
VU1DW kick (the hook already exists) to get vi1 and the 16 LQPC vectors; (c)
decode the DIRECT imm=3 qwords for the GS viewport; then project in python3
against docs/reference/pcsx2-charcreate-640x448.png (viewed first).

**Gate: not met. PARTIAL:** mesh format (3xs16 positions, per-chunk counts,
per-mesh origin floats), stream structure and the VU program's shape are
established independently of the GS output; the runtime position values, the
matrix, and the projection are missing.

## 4. Projection vs the reference (run i4z, 2026-12-19)

The 0x230 program's XGKICK output (replayed offline, i4f) is a complete packed GIF
packet, now decoded and projected.

**Packet** (VU1 data 0x2FB0; dump `build-render/runs/item4/i4f_data.bin`): 16-byte tag:
lo = 0x30AE400000008052 (nloop = 82, flg = 0 packed, nreg = 3), hi =
0x0000000000000413 (register list, 4-bit entries from tag.hi per
`visitPackedGifPacket`, gs_frontend.cpp:119; values [0x03, 0x01, 0x04]). Payload:
82 x 48-byte units at 0x2FC0-0x3F20. Per unit: words 0-1 a 14-bit UV pair
(v0: 0x6AF/0x1C8), words 4-5 a 2xf32 depth pair (v0: 173.9/41.0), words 8-9 the
packed 24-bit X/Y with hi8 = 0x49 flags, words 10-11 FOG/ADK. Worked example,
vertex 0: words 8-9 = 0x4900A60A / 0x49008849 -> X = 42506, Y = 34889 (1/16 px).

**Ranges:** X in [39664, 44569] (41 unique), Y in [34529, 35144] (38 unique). FOG = 255
for all 82 vertices; ADK bit set at indices {1, 38, 39, 64, 65, 68, 69, 74, 75}.

**XYOFFSET** ([tmp] GSVIEW log in vendor gs_frontend.cpp; 35 lines,
`build-render/runs/item4/i4z_gsview.txt`): dominant xy0 = xy1 = (22528, 29184) at
f5001, (22528, 29192) at f5400/f5799; transient (27648, 30976) at f5004/f5019 only
(640x224 scissor subpass) and brief (31744, 31744) on ctx1. Scissor mostly
(0, 0, 1279, 447): the scene FBP is 1280x448. Corroborated in /tmp/run_i4z.log:
"PS2 GsSetCrt: interlaced=1, videoMode=2, frameMode=1" and
"[render] FRAME 5000 extracted: 640x448" - the 1280x448 interlaced scene FBP is
displayed as 640x448.

**Projection** (owner formula = emulator backend, gs_frontend.cpp:1791:
x = X - (ofx >> 4)): x = (X - 22528)/16 in [1071.0, 1377.6], y = (Y - 29184)/16 in
[334.1, 372.5] buffer coords. The 640x448 reference is half the buffer width; under
the mapping reference = right half of the buffer (screen_x = buffer_x - 640), the 82
points land at [431, 640] x [334, 372] (x > 1280 buffer coords fall past the buffer
edge; the walkway continues off-frame). Plotted over
docs/reference/pcsx2-charcreate-640x448.png (`build-render/runs/item4/i4z_projection.png`,
viewed): every point sits on the wooden walkway planks to the right of the
character's feet - the WALKWAY, not the hut (the hut occupies the top of the frame,
y < 250). The left-half or full-640-buffer mapping put all points off-frame; only the
right-half mapping is coherent.

**Gate: met.** Projected positions land where the object (the walkway) is in the
reference image.

**Caveat (unverified):** the display source x-offset (= 640) is inferred from the
scissor (0, 0, 1279, 447), the interlaced GsSetCrt, the 640x448 display size and the
visual match - not directly measured. The PCSX2 GS dump
(`J:\Documents\PCSX2\snaps\...20260222084628.gs.zst`, `tools/parse-gs-dump.py`) would
settle it. Parked.

# Item 5: draw one mesh natively (PARTIAL, stopped at the gate 2026-12-20)

Scripts and evidence live in `build-render/runs/item5/`: `i5_decode.py` (re-decodes
the item-4 packet, reproduces `i5_walk_verts.json` byte-identically), `i5_raster.py`
(TRISTRIP assembly per `GS::vertexKick`, vendor gs_frontend.cpp:1603: every vertex
queues; a triangle submits at count>=3 with ADK==0; carry-over keeps the last two
vertices regardless of ADK; flat fill, 640x448), `i5_captures.py` + `i5_hut.py` +
`i5_composite.py` (capture parsing / metrics / composites), `i5_gate.py` (step-2
renders). Captures: `i5_gifpackets.bin` (run i5a), `i5b_gifpackets.bin` (run i5b),
tables `i5_capture_table.txt`, `i5b_capture_table.txt`.

## Step 1a: walkway as triangles, both mappings

82 vertices -> 72 triangles (ADK set {1,38,39,64,65,68,69,74,75} kick without
drawing but carry over). `i5_walk_overlay_A.png` / `_B.png` viewed: mapping A
(sx = bx - 640) puts the chunk at sx[431,737.6] clipped to 640, sy[334.1,372.5],
on the plank platform in front of the character (same placement as item 4's point
projection); mapping B (sx = bx / 2) puts it at sx[535.5,688.8], on the right-hand
planks. Both read as wood; the walkway cannot discriminate the mappings, as item 4
already implied.

## Step 1b: the hut test - unresolved

Capture hook: `[tmp]` block in `GS::processGIFPacket` (vendor gs_frontend.cpp), the
single entry for packed-GIF geometry packets from both XGKICK (ps2_vu1_core.cpp:954)
and the VIF/DMA paths; records tag lo/hi, frame, xyoffset(ctx0), payload to
/tmp/i5_gifpackets.bin. Run i5a used window f[5000,5800) with an 800-packet cap:
the cap was exhausted on f5000-5006, which in that run is pre-charcreate (the
charcreate panel appears at ~f5398 there; frame_005001.ppm viewed = dark foliage).
One packet there (f=5001, lo=0x30ae400000008052) IS item 4's walkway packet exactly
(v0 x=42506 y=34889; bx[1071,1378] by[334,372]) - proof the capture+decode pipeline
reproduces item 4 - but its sibling packets' hut-box coverage is 0 under A.
Run i5b switched to snapshot frames {5200,5300,...,5800}, cap 4000: packets per
frame 18/6/26/96/144/37/141; charcreate is running in those frames (spiked
character + village planks in frame_005200.ppm, viewed) but no frame contains a
packet with majority vertices in the walkway raw zone x[39000,45000]
y[34000,35500], i.e. no frame is in item 4's verified reference space.
Hut-box coverage (box x[180,460] y[0,230], i5a f5001, 101 packets): under A zero
packets cover it; under B two packets reach ~1.3k px each (rec7 lo=...803d hut=1338
char=0; rec8 lo=...8053 hut=1309 char=376) but their overlays
(`i5_hutcand_803d_B_rec7.png`, `i5_hutcand_8053_B_rec8.png`, viewed) are 10-20 px
wide vertical slivers at x~345/375, y~120-295 - the hut's right corner post / torch
region, not the hut body. i5b f5500: max hut coverage 17 px (B), 0 (A). No packet
under either mapping lands on the hut body => "the hut lands on the hut" could not
be observed in either run. Run budget 2/2 spent (canonical commands; logs
/tmp/run_i5a.log, /tmp/run_i5b.log, not durable - key greps in `i5_gscap_log.txt`,
`i5b_gscap_log.txt`).
Weak signals favouring B, recorded but NOT gate-grade: i5b f5500 on-screen packet
counts 74/96 (B) vs 13/96 (A); character-attachment fragments land on the character
silhouette only under B (`i5_comp_5500_B.png` viewed); palisade posts/rails align
with the visible right-hand fence line under B (`i5_comp_5001_B.png`), while under A
they land inside the opaque text-panel region where the reference cannot show them
(`i5_comp_5001_A.png`). `i5_comp_5600_*`: 0/144 packets on-screen under A - that
frame's transforms match neither mapping.

## Step 2: gate renders (both mappings, unconfirmed)

`i5_gate_{A,B}_{rgbaq,uv}.png` + side-by-sides vs the reference crop x[150,640]
y[260,448]. RGBAQ is flat (111,97,87,22) for all 82 vertices, so the vertex-colour
render is one flat wedge; the UV-debug variant colours by (u>>6, v>>6). The wedge
overlaps the plank field in both mappings; "recognisably the same object" is met
positionally but the mapping itself is unconfirmed, so the gate is NOT claimed.

## What would settle the mapping next window

Re-arm GSCAP with a trigger instead of a frame window: start dumping when a packed
geometry packet shows >=1 vertex at raw x in [39000,45000] and y in [34000,35500]
(the walkway signature), then dump that frame and the two around it. The hut's
packets are siblings of the walkway in the same draw list, so they would then be in
reference space and the hut overlay becomes a direct check. Alternative, no run:
measure the display-window origin from the backend Present/DISPFB path (the
1280x448 FBP -> 640x448 extraction in `copyLatchedHostPresentationFrame` copies the
backend's presentation as-is; the window origin lives in the Present implementation).

# Round-2 item 1: confirm the screen mapping (PARTIAL, 2026-12-21)

Goal: re-arm the [tmp] GS capture on the walkway signature (raw x [39000,45000],
y [34000,35500]), dump that frame +-2, rasterise a hut-body sibling packet under
mapping A (sx = bx - 640) and B (sx = bx / 2), overlay on the reference, view.

## Capture pipeline (now trustworthy)

The hook became signature-triggered: an in-memory ring of the last 3 frames of
packed geometry packets; on a signature vertex it flushes ring frames [F-2,F]
plus live packets to F+2, re-arm after 20 frames, `fflush` at window end. Two
bugs of mine first: (1) `push_back(std::move(pkt))` then `fwrite(pkt.payload…)`
in the dump branch read a moved-from vector -> SIGSEGV at f4950 (run i6a);
(2) every re-trigger reopened `"wb"`, so once the packet cap exhausted, empty
windows truncated the file to 0 bytes (run i6b lost its 12 MB capture). Fixed:
copy on push, single `"wb"` open kept across windows, caps 12000 pkts / 384 MiB.

Run i6c (canonical command, dump range 4900-5600): 12,000 packets, frames
4899-5435 in ~21-frame windows; every window contains item 4's walkway tag
(lo=0x30ae400000008052 / raw x [39664,44569]) and xyoffset (22528, 29184) or
(22528, 29192) - the same two dominant offsets item 4 measured. The signature
zone is alive continuously from ~f4900 to at least f6470 (and during the intro
f1763-3373), so round 1's "no signature at f5200-5800" was an artefact of the
majority-vertices test and that run's pacing, not of the era. Evidence:
`build-render/runs/item6/i6c_gifpackets.bin`, `i6c_gscap_log.txt`; scripts
`tools/native-raster/i6_hut.py`, `i6_tri.py`, `i6_union.py`.

## Hut test: negative under both mappings

f4900 (117 packets, 45 with a signature vertex). The compact packets whose bbox
lands in the reference hut box under A - ...8033 bx-display [190,359] y[62,164],
...8032, ...802d, ...802f, ...8045, ...8047, 0x308e...8010 - rasterise as thin
horizontal slivers (rails / roof edges) under strip assembly AND under triangle-
list grouping (`i6_tri_4900_*.png`); the same packets under B sit in a ~95 px
vertical strip at the hut's right edge. Union overlays of all hut-zone packets
(`i6_union_4900_A.png`, `_B.png`, viewed) trace jagged masses, neither the thatch
roof nor the wall silhouette; the reference hut stays untouched in both. Round 1
agrees from the other side (i5a: zero hut-box coverage under A; i5b: B corner-post
slivers). Conclusion: **the hut body is not among the packed-GIF geometry packets
that `GS::processGIFPacket` captures**, under either mapping - the gate's object
does not exist on this capture path.

## Mapping still unconfirmed

Contradicting weak signals, neither gate-grade: round 1's character-attachment
fragments and fence alignment favoured B; this window's compact hut-region cluster
favours A (its bboxes cover the hut's left two-thirds under A, a sky-straddling
strip under B). The walkway discriminates nothing (item 4/round 1). Note also
`gs_cpu_backend.cpp` clips the host frame at 640 px wide (`kHostFrameWidth`), so
every halogen-render frame dump shows only buffer columns [0,640) - dumped frames
cannot arbitrate either while that clamp stands (parked).

## What could still reach the gate

Find how the hut reaches the GS: unpacked GIF / VIF transfer path (the hook only
notes non-packed transfers), a second render context, or a pass whose packets
carry different xyoffsets (GSVIEW shows transient ctx0 (27648,30976) with scissor
(0,0,639,223) at f5006 and ctx1 (31744,31744) blips). Then the same overlay test
applies to those packets.

## Register route (resumed window, 2026-12-21): mapping from PMODE/DISPFB/DISPLAY/FRAME

Owner instruction: settle the mapping from the display registers instead of hunting
the hut. [tmp] logs added to vendor gs_frontend.cpp: `GSREGS` (once per frame,
4800-6200: pmode, dispfb1/2, display1/2, both ctx frame regs), `GSCAPCTX` (the
post-processing context's FRAME/XYOFFSET/SCISSOR for signature packets), `GSBLIT`
(every TRXDIR transfer, capped 2000), `GSDISC` (display-copy detector) and a
`GSCAP-nopack` note. Runs i6d/i6e/i6f (canonical command); logs /tmp/run_i6*.log
(not durable; key lines quoted here).

**What the registers say (stable across f4935-f5900):**

| thing | value | source |
|---|---|---|
| scene draw buffer | ctx FRAME page 0, FBW=20 (=1280 px), scissor (0,0)-(1279,447), XYOFFSET (22528,29184) or (22528,29192) | GSREGS c0fbp/c0fbw + GSCAPCTX |
| CRTC output | PMODE=0x2 -> CRT2 only; DISPFB2 page-flips 280 <-> 350, FBW=10 (=640 px), read origin (0,0) | GSREGS dispfb2 |
| display window | DISPLAY2=0x1be9ff0183227c: DBX=636, DBY=50, MAGH=3, MAGV=0, DW+1=2560, DH+1=447; our Present derives 640x447 at origin (0,0) (`decodeDisplaySize`: (dw+1)/(magh+1)) | GSREGS display2 |
| walkway buffer vs displayed buffer | page 0 @1280 px != pages 280/350 @640 px -> a copy or downsample pass must exist between them | above |

**Search for the copy pass (all negative):**

1. Bitblts: 2000 TRXDIR transfers logged in f4800-4932 (cap hit before charcreate;
   the pipeline was identical afterwards): every one dir=0 host->VRAM, sbp=0/sbw=0,
   dbp in 13712-16030 (asset uploads). None targets page 280 or 350.
2. Packed-GIF full-screen sprite quad: none among the 12,000 captured packets
   (scan for bboxes spanning ~[0,640]x[0,448] and for wide ptype=6 sprites; only
   small torch/effect sprites at ptype=6). The emulator's own display-copy
   detector (`updatePreferredDisplaySourceForDraw`: SPRITE quad covering the frame
   with TEX0 tbp0 != ctx frame) never fired in any run (`GSDISC` = 0 lines,
   `preferred=0` in every presentation debug line).
3. Non-packed GIF transfers: they exist (40 logged in-window, sizes 144 B to
   141,728 B from f4801 on) and halogen's capture is packed-only - the one carrier
   never examined. If the scene->display copy (or the whole world draw list) travels
   there, neither the mapping nor the hut body is visible to this pipeline; that is
   also the leading candidate explanation for round-2 item 1's first half finding no
   hut-body packet.

**Gate status: NOT met.** The mapping cannot be derived from registers alone -
the scene-buffer -> display-surface link lives in a transfer type nothing logs yet -
and no overlay was checked, so nothing is recorded as the winning mapping.
Next lead (needs one run with payload capture): log the non-packed GIF/VIF reglist
streams at charcreate and decode their FRAME/TEX0/PRIM writes offline; the display-surface
draws and any copy quad will name the transform explicitly. Parked in docs/PARKING.md.
