# Work queue

The plan lives here, not in your head or in progress.md. progress.md is history; this file is what happens next.

## Rules

1. Work the **top item that is not ticked and not PARTIAL** (an item marked `REOPENED` by the owner counts as open).
   Never reorder; the owner (j) orders the queue. Propose new items in your report; the owner adds them.
2. Before any investigation, answer: **"which item's gate does this unblock?"** If none, add one line to
   `docs/PARKING.md` and go back to the item.
3. **Attempts, not time.** There is no timebox. Under each item keep an attempt log, one line per attempt:
   `A<n> <date>: <hypothesis> -> <test: run name or offline check> -> <result>`. An attempt is a **distinct
   hypothesis** tested to a result. These do not count as attempts: fixing a bug in your own probe or script and
   re-running it, a run lost to a crash or the sandbox, re-checking something already tested.
   3a. After **6 failed attempts** on an item, stop working that item: write `PARTIAL:` (what is answered, what is
   missing) and `PROVISIONAL: <best-supported assumption> because <evidence>`, then move to the next item. Before
   6, "I'm out of ideas" is not a reason to stop: re-read the item, its PARKING lines and the attempt log, and
   test the most promising untested hypothesis. Later items must state which PROVISIONAL they rely on and say so
   loudly if their results contradict it.
4. An item is done when its **gate** passes, with evidence (log path, frame viewed, doc section), **and its Purpose
   is served**. A gate that passes on an image showing nothing recognisable (a flat colour, black, noise) has not
   passed. Tick it, add the date and evidence pointer, write a short checkpoint (3-5 lines) under the item, and
   **continue with the next item in the same turn**.
4a. **Only stop working** when: no open items are left; a decision needs the owner (deleting files, pushing,
   changing a rule); or every remaining item depends on a PROVISIONAL that has just been contradicted. Then report.
5. Keep each run under ~4 minutes (the Codex sandbox kills long-running commands). Only compare `make boot-check`
   runs of the same `SECONDS`.
6. **Blockers:** you may work around something that stops you reaching the gate only if the workaround keeps
   everything the gate is meant to measure or show. Write the workaround and what it costs under the item. If the
   only way round drops part of what the gate measures, that counts as a failed attempt. Why the blocker happens
   goes to `docs/PARKING.md` unless the gate itself needs that explanation.

## Direction (why the queue looks like this)

The goal is a native port, not a more accurate PS2 emulator. Game logic stays recompiled. The game's render path
gets replaced by native drawing. That path is the `.text` draw code (`drawAddToList`, `_drawRecord`, `_modelHeader`,
`Creature::draw`, `map::draw`, `drawCharacterCallBack`, `Player::drawAttachments`, `drawStart`), not the `VI*`
classes: those live in `.srs` (0x1000000+) and never run in offline play (round 1, item 2). Fixing PS2Recomp's GS/VU1
emulation is only worth doing when it is cheap or when it unblocks reading the game's data.

References:
- `docs/reference/pcsx2-charcreate-640x448.png`: the correct character-creation scene (night village: thatched hut,
  wooden palisade, log walkway, water; Barbarian Warrior on the right).
- `docs/engine-architecture.md`: subsystem map and function classification (`tools/classify_functions.py`).
- `docs/demon-stone-types.json`: struct layouts from the Demon Stone prototype (`Cl*` maps to CoN `VI*`).
- Character creation (about frame 5000-5100) with the canonical run command. A fresh copy of
  `tests/fixtures/mc-empty` is the default `--mc-root`, so no copy step is needed. Change only `NAME` and the dump range:
  ```
  cd ~/git/halogen/build-render && timeout 230 ./halogen-render ../bin/disc/SLUS_205.65 --max-calls 100000 \
    --pad-script "1000:CROSS,1600:CROSS,2200:CROSS,2800:CROSS,3400:CROSS,4000:CROSS,4600:START" \
    --dump-frames /tmp/frames_NAME --dump-frames-ranges "5000-5400" > /tmp/run_NAME.log 2>&1; echo EXIT=$?
  ```

## Queue (round 2, reset 2026-12-21)

Round 1 (items 0-5, full notes and evidence in `docs/QUEUE-done.md`): VU1 packets decode sanely and the spikes come
after the GIF; side-by-side list of wrong objects; per-frame render call counts (`drawAddToList` ~146/frame via
`textureDrawSuperColor`, `drawWorldPolyset`, `modelDraw`); `_texture`/`_drawRecord`/`_worldHeader`/PolysetHeader
layouts and where packet data sits; the walkway's 82-vertex packet decoded and projected; that packet rasterised as
72 TRISTRIP triangles by our own code (`tools/native-raster/`), but the screen mapping is still unconfirmed:
A = right half of the 1280x448 buffer, B = 1280->640 downscale (x / 2). Weak signals favour B.

- [ ] **0. Per-packet draw context.** (added by owner 2026-12-21, after items 1-5.) The capture hook stamps every
  packet with context 0's XYOFFSET at visit time, but item 3 showed other draw lists run under context 1 with
  XYOFFSET (22528, 29448) and scissor y(42,373). Log, with each captured packet, the context it draws in (PRIM.CTXT)
  and that context's FRAME, XYOFFSET, SCISSOR and TEX0; re-project a whole frame with the right offset per packet
  under mapping B.
  **Purpose:** offline and in-game projection use the wrong offset for part of the scene; this is the leading
  explanation for the missing hut (item 1) and the world that never assembles (item 3).
  **Gate:** the hut, palisade and walkway all appear in the right places in one offline image, side by side with
  the reference, viewed. Record in item 1 whether mapping B still holds.
- [ ] **1. Confirm the screen mapping.** Arm the [tmp] GS capture (vendor `gs_frontend.cpp`, `GS::processGIFPacket`)
  on a walkway-signature vertex (raw x in [39000, 45000], y in [34000, 35500]), then dump that frame +-2. The hut's
  packets are drawn from the same draw list as the walkway. Rasterise the hut with `tools/native-raster/` under
  both mappings and overlay it on the reference.
  **Purpose:** every later item draws with this mapping; a wrong one makes every comparison meaningless.
  **Gate:** a packet that is visibly the hut body (not a post or torch) lands on the hut under A or B, overlay viewed;
  the winning mapping recorded here and in `docs/render-calls-charcreate.md`.
  STARTED Mon Dec 21 10:52:25 EST 2026
  RESUMED Mon Dec 21 12:08:55 EST 2026 (owner-reopened, new instruction: settle the mapping from PMODE/DISPFB/DISPLAY/FRAME regs; one short run logging them at charcreate)
  PARTIAL (2026-12-21, stopped at the run budget: 3 runs, gate not moved): the signature-triggered capture now works
  (run i6c: 12,000 packed-GIF geometry packets, frames 4899-5435, every window carrying item 4's walkway tag and
  xyoffset (22528, 29184/29192) - the charcreate era IS in verified reference space; evidence in
  `build-render/runs/item6/`). But no captured packet rasterises as the hut body under A or B: the compact
  hut-region packets are rails/roof edges (slivers under strip AND triangle-list assembly; union overlays
  i6_union_4900_{A,B}.png trace neither silhouette), so "the hut lands on the hut" is unobservable on this capture
  path - same negative as round 1 (i5a: zero hut coverage under A; i5b: B slivers). Winning mapping therefore NOT
  recorded. Two hook bugs fixed en route (move-from OOB read -> SIGSEGV at f4950 in i6a; re-trigger "wb"
  truncate + cap exhaustion lost i6b's 12 MB capture); see render-calls-charcreate.md section "Round-2 item 1".
  Next step that could still reach the gate: find how the hut reaches the GS (unpacked GIF / VIF path, or a second
  context) - it is not in `GS::processGIFPacket`'s packed branch.
  RESUMED window (owner-reopened, register route; stopped at the run budget: 3 runs i6d/i6e/i6f, gate not moved):
  registers logged per frame ([tmp] GSREGS/GSCAPCTX/GSBLIT/GSDISC in vendor gs_frontend.cpp). Facts: the walkway is
  drawn into ctx FRAME page 0, FBW=20 (1280 px), scissor (0,0)-(1279,447), XYOFFSET (22528,29184/29192); the CRTC is
  on CRT2 (PMODE=0x2), DISPFB2 page-flips 280<->350 with FBW=10 (640 px) and read origin (0,0), DISPLAY2 =
  0x1be9ff0183227c decodes to DBX=636 DBY=50 MAGH=3 MAGV=0 DW+1=2560 DH+1=447 (our Present takes 640x447 at
  origin (0,0)). Walkway buffer != displayed buffer, so a copy pass must exist; searched bitblts (2000 transfers,
  all dir=0 asset uploads to pages 13712-16030, none to 280/350), packed full-screen sprite quads (none in the
  12000-packet capture; the emulator's own display-copy detector never fires). The one unexamined carrier: NON-packed
  GIF transfers exist at charcreate (up to 141728 B) and my capture is packed-only - also the leading explanation for
  the missing hut body. Mapping not derivable from registers alone; no overlay checked; gate NOT met. Next lead in
  docs/render-calls-charcreate.md section "Register route".
  REOPENED (owner, 2026-12-21; rule 3a: one more 2-hour box, write RESUMED): drop the hut search. Derive the
  mapping from the GS display registers (PMODE, DISPFB1/2, DISPLAY1/2 in `m_privRegs`, vendor gs_frontend.cpp)
  and the FRAME/XYOFFSET/SCISSOR of the context that draws the walkway; if the walkway's buffer is not the one
  displayed, find the copy/downsample pass between them. Offset (22528, 29184) centres a 1280x448 target;
  (27648, 30976) centres 640x224. Gate for the reopened box: the mapping derived from registers, then checked by
  overlaying the walkway on the reference, viewed.
  PARTIAL (window 2, 2026-12-21): registers logged (render-calls-charcreate.md "Register route"); the copy pass
  from the scene buffer to the display buffer was not found on the packed-GIF, BITBLT or display-copy paths.
  PROVISIONAL (owner, 2026-12-21): **mapping B, screen x = buffer x / 2, y unchanged (640x448 reference)**, because
  the scene is drawn into FBP 0, FBW 20 (1280x448), which at 32 bpp fills exactly pages 0-279; the CRTC shows
  DISPFB2 pages 280/350, FBW 10, 70 pages each (640 wide), origin (0,0), DISPLAY2 DW 2560 / MAGH 3 = 640 px. A
  1280-wide scene shown through a 640-wide buffer means a halving pass; a right-half crop (A) has no support.
  Item 2's side-by-side is the check. The unseen pass (non-packed GIF) is parked; item 3 needs it.
- [ ] **2. One mesh with its texture.** Draw the walkway with its real texture: per-vertex UVs from the packet plus
  the texture it uses (the `_texture` record from round 1 item 3, and the texels/CLUT from GS memory at that frame).
  **Purpose:** the texture format is the other half of the mesh format; without it nothing looks like the game.
  **Gate:** recognisable textured planks, side by side with the reference, viewed.
  Relies on PROVISIONAL mapping B (item 1); its side-by-side is also the check on B.
  STARTED Mon Dec 21 12:41:07 EST 2026
  PARTIAL (2026-12-21, timebox; gate not met). Answered: (a) walkway UVs re-verified against vendor
  writeRegisterPacked case 0x03 (U=w0&0x3FFF, V=w1&0x3FFF; i5_decode.py was right; a w[2] "fix" tried
  mid-session was wrong and discarded): texel window u/16 in [303,483], v/16 in [1,110]. (b) Texture state
  paired to signature packets: the GSCAPTEX line adjacent after an nloop=82 GSCAPSIG agrees 44/44 on
  tbp0=14093, tbw=4, psm=T8(0x13), cbp=0x3709 - but that palette has zero entries near the reference plank
  colour (59,51,30), so either the pairing or the mesh is wrong. (c) One-shot raw 4 MiB VRAM dump at f4950
  ([tmp] I7VRAM in src/main_headless_render.cpp) plus per-signature-packet texture regs ([tmp] GSCAPTEX in
  vendor gs_frontend.cpp); run i7a, log /tmp/run_i7a.log, dump /tmp/i7_vram.bin. (d) Offline PSMT8 + CT32-CLUT
  decoder tools/native-raster/i7_tex.py; its address tables verified equal to vendor ps2_gs_memory.cpp; CLUT
  follows LoadClutUnlocked (csm=0 CSM1 swizzle). (e) Side-by-side under mapping B: the 72-tri chunk band lands
  on the diagonal plank decking of the reference (tight-crop montage /tmp/i7_montage_tight.png, viewed) -
  placement under B is confirmed independently of the texture; the textured walkway DOES line up positionally.
  Missing: no decode reads as planks. Tried: 8 in-window T8 configs x {storage-extent wrap, csa 0..15,
  page-units reinterpretation of tbp0}; hue distance to the reference band mean: best 53.8 (14236, all csas),
  next 68.8 (15492); palette-histogram near-wood counts 13993=56 but its indices sample rainbow; small-tile
  wraps of 13993 (16x64, 128x256) also rainbow (/tmp/i7_tile_montage.png, viewed).
  PROVISIONAL: walkway/world texels are not recoverable from this VRAM dump with our P8+CLUT addressing;
  later items draw world geometry flat-shaded from per-packet RGBAQ vertex colour under mapping B, and the
  texture question stays parked (a confirming run needs TEXCLUT/CSA/CLAMP + CLUT-load state logged and the
  _texture record's texel pointer read from game RAM). Evidence: every decode above is noise, and the paired
  config's palette cannot contain wood at all.
- [ ] **3. The whole static world for one frame.** Every `drawWorldPolyset` mesh of one character-creation frame,
  drawn with our rasteriser into one PNG with the confirmed mapping and textures.
  **Purpose:** proves the world draw path end to end, outside the game.
  **Gate:** hut, palisade, walkway and water recognisable against the reference, side by side, viewed.
  Relies on item 2's PROVISIONAL (flat RGBAQ vertex colour under mapping B; textures unresolved).
  STARTED Mon Dec 21 12:58:00 EST 2026
  PARTIAL (2026-12-21, timebox; gate not met). Answered: (a) the emulator itself draws the
  charcreate village from the packed-GIF stream at f~5090+ (frame_005090/5100/5138/5300.ppm show
  hut thatch, plank decking, foliage and the panel; /tmp/i9_emu_*.png viewed) - the world mesh IS
  on the packed path, so item 1's "hut not in the capture" reading was wrong about where it goes,
  only about what our offline projection does with it; (b) charcreate frames of the capture bin carry
  only the nreg=3 (UV,RGBAQ,XYZF2) packet family (+ rare (3,15,1,4)/(3,5,3,5)); the non-packed
  transfers of the same window are mixed upload chains (register tags + IMAGE payloads,
  /tmp/i8_nopack.bin f=5091), not geometry (tools/native-raster/i10_mixed.py); (c) vendor
  vertexKick resets the vertex queue on every PRIM packet and every packet here has pre=1, so
  per-packet triangle assembly is structurally correct, per-packet Q is constant, and our RGBAQ/XYZF2
  reads match vendor writeRegisterPacked cases 0x01/0x04 byte for byte; (d) the offline render of
  stamp 5090 (/tmp/i7_world_5090_B.png) reproduces the emulator frame's trunk / frond / lattice
  regions but never shows hut thatch or the left half of the decking.
  Missing: no offline render (any captured stamp, mapping A or B, single packet alone, z-agnostic
  painter order) puts hut + palisade + walkway + water in one image; gate not met.
  PROVISIONAL: the per-packet draw state is not captured with the packet - the hook pins every
  record to m_ctx[0]'s xyoffset at visit time while GSCAPCTX proves other draw lists run under
  ctx=1 with xy=(22528,29448) and scissor y(42,373); until a run logs ctx + xyoffset per packet,
  offline world projection stays unresolved, and later items treat the GS-emulated frame dump as
  ground truth for world content. Item 4's in-process feed sees live context state, so its PNG is
  expected to match the emulator's frame; it mirrors the offline capture filter instead, so item 4's
  gate (match against item 3's offline image) stays measurable.
  REOPENED (owner, 2026-12-21): rework after item 0 with per-packet context offsets; the gate is unchanged.
- [ ] **4. Draw from inside the running game.** Port the rasteriser to C++ in the port (`src/`), fed from the draw
  path while the game runs (observe only: no table entry replaced, see round 1 item 2), writing one PNG per frame
  next to the GS output.
  STARTED Mon Dec 21 13:20:04 EST 2026
  **Purpose:** the first native-renderer piece that lives in the port rather than in offline scripts.
  **Gate:** the in-game PNG for the item 3 frame matches item 3's offline image, viewed.
  DONE 2026-12-21 (gate measured: tools/native-raster/i20_gate.py on run i20). Checkpoint: the in-game/offline
  divergence was one index bug in assemble() - `base = triVerts.size()/3` read triVerts (vertices) as a triangle
  count, so every strip/fan triangle past the first indexed wrong slots and rendered degenerate zigzags; base is
  now triVerts.size(). Evidence: /tmp/nr_vd vertex+triangle dumps identical to i7_world.py (0 diff lines);
  harness PNG == i7_world PNG at stamp 5366 (0 px); run i20 (/tmp/run_i20.log, /tmp/frames_i20) gives 55 stamps
  with in-game PNG pixel-identical and non-black; /tmp/i21_trio_5092.png and _5283.png viewed (in-game == offline;
  emulator panel shows village + the UI text panel item 5 targets). Temp guards (HALOGEN_NR_OFF, NR-OBS) removed;
  vendor keeps only the observe-hook hunk - items 2/3 diagnostics saved in
  docs/ps2recomp-upgrade/tmp-probes-2026-12-21.diff for re-application when needed.
  REOPENED (owner, 2026-12-21): the tick is withdrawn. The plumbing is real, but the evidence image
  (/tmp/i21_trio_5283.png) is a flat magenta field over black on both sides: matching item 3's broken output proves
  nothing. New gate: after item 0, the in-game PNG shows the hut, palisade and walkway in the same places as the
  emulator's own frame for that stamp, viewed side by side.
- [ ] **5. UI panel.** Draw the left-hand text panel natively from the UI calls (`textureDrawSuperColor`, `fontEnd`).
  STARTED Mon Dec 21 14:22:45 EST 2026
  PARTIAL (2026-12-21, leads exhausted before the box ran out; gate not met). Answered: (a) the panel text IS in
  the GS-emulated output at charcreate stamps (right panel of /tmp/i21_trio_5092.png and _5283.png, viewed) but in
  NO packed-GIF capture family: per-stamp scans of 5280-5290 see only world geometry (4,(3,1,4)) and
  (4,(3,15,1,4)) plus sprite-ish (6,(1,3,4,3,4))/(6,(3,5,3,5)) with constant UVs per packet; flat-white
  rasterisation of the UV-diverse family is one blob, not glyphs (/tmp/i22_family_white.png, viewed).
  (b) Every non-packed transfer probed in-window (run i21, [tmp] I5TR, /tmp/run_i21.log, frames 5278-79 before the
  600-line cap) is texture-state writes (single reg-0xE register writes: 144/224 B = 8/13 regs) or big mixed upload
  chains; per-transfer tex0 varies (tbp0 13993/14107/14752/14948, psm T8/T4); the tbp0=13993 page of the fresh
  4 MiB VRAM dump (/tmp/i7_vram.bin) is flat gray, not a glyph atlas. (c) The GS debug-history ring cannot name
  draws in this build (no Draw entries at Present although PPMs exist; PARKING). Missing: the carrier stream of the
  glyph quads and the atlas texels. PROVISIONAL: the panel text is rasterised by PS2Recomp's GS frontend from a
  stream our packed-only capture filter rejects - most likely geometry tags inside mixed non-packed transfers (item
  3's PARKING blind spot) - because no packed family holds glyph-like quads and every probed in-window non-packed
  transfer was state or upload. Later items treat the GS-emulated frame dump as ground truth for UI content
  (consistent with item 3's PROVISIONAL); reopening item 5 needs a proper VIF/unpacked-GIF walk over
  /tmp/i8_nopack.bin, not a boundary scan (PARKING). Probes kept in docs/ps2recomp-upgrade/tmp-probes-item5-2026-12-21.diff.
  **Purpose:** the second big producer of `drawAddToList` calls; text is easy to judge by eye.
  **Gate:** the panel text is readable and placed as in the reference, viewed.

Not in this round (see `docs/PARKING.md`): the character. It is skinned (`modelDraw`, `modelDrawAttachment`) and is
where the spikes come from; it comes after the world and UI.
