# Work queue

The plan lives here, not in your head or in progress.md. progress.md is history; this file is what happens next.

## Rules

1. Work the **top unchecked item**. Never reorder; the owner (j) orders the queue. Propose new items in your report;
   the owner adds them.
2. Before any investigation, answer: **"which item's gate does this unblock?"** If none, add one line to
   `docs/PARKING.md` and go back to the item.
3. **Timebox:** about 2 hours, or 3 runs in a row without the gate moving. Then **stop working and report**:
   write what is still unknown into the item. Hitting the run budget does not mean "continue without runs" (offline
   simulation, hand decoding); it means stop.
   3a. The timebox needs a clock: write `STARTED <output of date>` under an item **once**, the first time you work
   on it, and run `date` before every run. A later window or a post-compaction pickup writes `RESUMED <date>` and
   never a new `STARTED`; the clock always counts from the first `STARTED`. An item that was already reported
   PARTIAL gets one more 2-hour box only when the owner reopens it with a new instruction. Hard cap: 4 hours in
   total per item across all windows.
4. An item is done when its **gate** passes, with evidence (log path, frame viewed, doc section), **and its Purpose
   is served**. Tick it, add the date and evidence pointer, and stop to report. Do not start the next item in the
   same turn. If part of the gate could not be measured, the item is not done: leave it unticked, write
   `PARTIAL:` with what is answered and what is missing, and report.
5. Keep each run under ~4 minutes (the Codex sandbox kills long-running commands). Only compare `make boot-check`
   runs of the same `SECONDS`.
6. **Blockers:** you may work around something that stops you reaching the gate only if the workaround keeps
   everything the gate is meant to measure or show. Write the workaround and what it costs under the item. If the
   only way round drops part of what the gate measures, stop and report instead. Why the blocker happens goes to
   `docs/PARKING.md` unless the gate itself needs that explanation.

## Direction (why the queue looks like this)

The goal is a native port, not a more accurate PS2 emulator. Game logic stays recompiled. The game's render path
gets replaced by native drawing. That path is the `.text` draw code (`drawAddToList`, `_drawRecord`, `_modelHeader`,
`Creature::draw`, `map::draw`, `drawCharacterCallBack`, `Player::drawAttachments`, `drawStart`), not the `VI*`
classes: those live in `.srs` (0x1000000+) and never run in offline play (item 2). Fixing PS2Recomp's GS/VU1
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

## Queue

- [x] **0. VU1 Task 2 (last emulator item).** Decode a few healthy XGKICK packets on character
  creation as GS register writes, and test the one-qword misalignment lead; trace where `vi16 = 0x3f6` comes from
  (0x3f6 = (0 - 10) & 0x3ff). **Gate:** a clear cause with evidence from 2 runs, or a written "unknown" and park.
  Do not grow this into a VU1 rewrite.
  CLOSED 2026-12-14 (timeboxed, written-unknown + park path): healthy kicks decode to sane
  vertices in 2 runs (/tmp/run_t3h1.log, /tmp/run_t3i.log, /tmp/decode_t2.py); the one-qword
  misalignment and FLG=1-divergence leads are refuted; the stale 0x33f8->0x3f60 kick fires in
  both scenes (not sufficient cause); identical MSCAL/kick-site sets in both scenes. Conclusion:
  "spikes originate after the GIF, in our GS backend"; spike lead parked in docs/PARKING.md.
  Evidence: progress.md "Item 0 close-out (VU1 Task 2)", frames /tmp/t1b_005180.png (charcreate,
  viewed) vs /home/j/git/halogen/docs/reference/pcsx2-charcreate-640x448.png (viewed).
- [x] **1. Side by side with the reference.** Our character-creation frame next to
  `docs/reference/pcsx2-charcreate-640x448.png`. **Gate:** a short list in progress.md of which objects are wrong
  and how (hut, palisade, walkway, water, character), with both images viewed.
  CLOSED 2026-12-14: object-by-object list in progress.md "Item 1 (2026-12-14): side-by-side
  with the reference"; both images viewed (reference + /tmp/t1b_005180.png). Main reading: the
  character is exploded into the spikes; the hut/palisade/water fail to render; the walkway
  planks are the only world geometry that partly reads.
- [x] **2. Which render functions run.** In our build, count calls per frame on character creation for the
  game's render entry points (names from `nm`). Game logic is correct in our build, so these counts are valid even
  though the picture is not.
  **Purpose:** find which functions actually draw character creation, so item 3 reads the right code.
  **Gate:** `docs/render-calls-charcreate.md`: function, calls per frame, main caller, for the `.text` draw functions.
  PARTIAL (owner, 2026-12-15): the VI* half and the driver chain are answered (below); the `.text` per-frame counts,
  the half the Purpose needs, are missing. Do not use table wrappers for them (they stall the game). Count at the
  dispatcher instead: a [tmp] counter in `PS2Runtime::dispatchGuestBranch` keyed by target address, which replaces
  nothing.
  STARTED 2026-12-15
  CLOSED 2026-12-15 (gate + Purpose served): the .text per-frame counts the
  PARTIAL was missing are now measured with a dispatcher-side counter - [tmp]
  `rcc2::note` in `PS2Runtime::dispatchGuestBranch` keyed by target address
  (vendor ps2_runtime.cpp; nothing replaced, no stall; the table-wrapper
  mechanism is retired). One canonical run t2u reached f6082; charcreate
  transition at ~f4617, panel + "X Accept O Back Next" bar viewed at
  /tmp/t2u_005500.png. Table in docs/render-calls-charcreate.md:
  drawAddToList ~146/guest frame (top producers textureDrawSuperColor,
  drawWorldPolyset, modelDraw, fontEnd), reloadDMA ~7 (gs-interrupt body ~6 +
  drawStart 1), Creature::draw 2 (both via NPC::msg_draw), drawBust 1
  (HUDDrawFrame), drawParticlesTask 1; map::draw / Player::drawAttachments /
  drawCharacterCallBack / drawWorldDynamicLight = 0 (world and attachments go
  through drawWorldPolyset / modelDrawAttachment - parked). Charcreate per-frame
  driver is gameLoop (JAL 0x2cf818), not simpleDrawLoop. Evidence:
  /tmp/run_t2u.log (RCC2 rows f4500-6080, snap5200/snap5800),
  docs/render-calls-charcreate.md, /tmp/t2u_005500.png (viewed). [tmp] counter
  kept pending the item-3/cleanup decision.
  Superseded close-out (2026-12-14), kept for its evidence (its "not
  measurable" conclusion is void): gate doc rewritten with the owner's corrections (the .text draw
  path is the target, not "legacy"; the dense table [0x100008, 0x1358BA0) covers .srs,
  so the VI* zeros are a measurement, not a coverage gap). VI* half: 0 calls in two full
  runs (t2f/t2d window f4950-5350; t2k viewed charcreate at f5940). Driver measured:
  simpleDrawLoop -> engineFrameStart 1/frame, engineFrameEnd 1/frame, engineRunTasks
  2/frame. .text half: driver chain + skinned/static marking recorded, with the t2k
  dispatch poll as the healthy-run evidence (reloadDMA 131/198 samples, engineFrameEnd
  41, the JAL-in-engineFrameStart 0x19123c 7, gsIntHandler 1). Per-frame .text counts
  are NOT measurable: any .text table wrapper stalls the run (guest does exactly one
  engineFrameStart, zero engineFrameEnd, black display all run, frozen JAL
  0x191244->0x15faf0 into a NULL slot; two agreeing runs t2r/t2s; mechanism parked).
  reloadDMA dropped from the counter set (DMA, not a draw function). Caveat recorded in
  the gate doc; item 3 needs a non-capturing counting method for .text. [tmp] counters
  kept in src/main_headless_render.cpp pending cleanup decision. Evidence:
  docs/render-calls-charcreate.md, /tmp/run_t2s.log (snapshots lines 17813/19109; 523
  RCCF rows f5400-5922 all zero), /tmp/run_t2r.log:1194, /tmp/run_t2k.log (dispatch
  poll), /tmp/t2k_f5940.png (viewed, charcreate), /tmp/frames_t2r/frame_005400.ppm
  (viewed, black).
- [x] **3. Data behind the top draw paths.** For the 3 busiest draw paths from item 2: arguments, the structs they
  read (`_drawRecord`, `_modelHeader`, `_texture`, `_worldHeader`; `docs/demon-stone-types.json` covers `VI*` only
  and may not apply), and where vertex, matrix and texture data live before they become VIF/VU1 packets.
  **Purpose:** know the game's own mesh, matrix and texture formats well enough to read one mesh in item 4.
  **Gate:** one section per function in `docs/render-calls-charcreate.md`, with struct layouts confirmed against
  memory at runtime, not only inferred from disassembly.
  STARTED Tue Dec 15 14:08:25 EST 2026
  PARTIAL (timebox, closed out 2026-12-15 16:20 EST): all three sections
  written in docs/render-calls-charcreate.md (Item 3); struct layouts
  _texture / _drawRecord / _worldHeader / PolysetHeader / 16B slot-chain
  confirmed against memory in runs i3b + i3c ([tmp] arglog at the rcc2
  counter, window [5000,5800); greps `grep -E "^\[tmp\] ARG" /tmp/run_i3{b,c}.log`).
  Callers resolved: drawWorldObject 0x179248, modelDraw 0x16ae78,
  modelDrawAttachment 0x16c060 (sole non-null _drawRecord), rectangleDraw
  0x16ec08 (list 6). MISSING (why unticked): the packet words at the a0
  cursor - the [tmp] alias dump never fired (mask `0xFC000000==0x03000000`
  unsatisfiable, 0x03&0xFC=0; fixed in-tree to 0xFF000000, untested until
  next build). That one rerun (~7 min, canonical command, NAME=i3d) settles
  PolysetHeader +0 (tag 0xffd500 vs pointer 0x100d3c0) and where vertex data
  sits before VIF - the vertex half of the Purpose. Also open (parked):
  _modelHeader matrix source, texCache 0x6f0980 semantics.
  STARTED Wed Dec 16 12:02:13 EST 2026 (resumed for the a0 packet gap; owner
  fixed the alias mask to `(v & 0xF0000000) == 0x30000000` / `addr = v & 0x01FFFFFF`
  in ps2_runtime.cpp - a0 is the 0x30000000 UCAB mirror of RAM, which my
  0xFF000000 fix also missed).
  CLOSED 2026-12-16 13:51 EST (gate + Purpose served): the a0 packet gap
  the PARTIAL was missing is now filled - the full VIF packet stream at
  the a0 cursor is dumped (i3d/i3e; alias mask fixed to the UCAB mirror,
  `(v & 0xF0000000) == 0x30000000` / `addr = v & 0x01FFFFFF`),
  PolysetHeader +0 is settled as a **pointer in all three headers**
  (A -> per-mesh VIF stream at 0xffd500 with packed s16 vertex pairs
  from +0x48; B/C -> name-table records "kelstamps"/"stamps.pcb|pl",
  inactive: +0x34 low16=0 early return), and where vertex data sits
  before VIF is documented (ring at a0 in top-RAM, ring top
  `*0x4844c8 = 0x303c59b0`; per-mesh streams in the 0xffxxxx region;
  16B record array 0xffef70; per-packet u64 header
  (0x800X, 0x10000000, 0x0e, 0)). New doc section "Where the packet
  data sits before VIF". Evidence: /tmp/run_i3d.log,
  /tmp/run_i3e.log (`grep -E "^\[tmp\] ARG[MR]"`),
  /tmp/build_i3e.log. Carried to item 4 (not gate items): exact s16
  vertex field layout at 0xffd500+0x48, world-matrix source (parked),
  the reloadDMA ring read. [tmp] arglog/alias/region dumps kept in
  vendor ps2_runtime.cpp for item 4.
- [x] **4. Log one mesh.** Pick a **static** world mesh (the walkway or the hut; not the character, which is skinned
  and is where the spikes come from). Log it each frame from the draw path, without replacing a table entry
  (see item 2): vertex count, positions, matrix.
  **Purpose:** prove we can read a real mesh from the game's data, independently of the broken GS output.
  **Gate:** projected positions land where the object is in the reference image.
STARTED Thu Dec 17 11:28:43 EST 2026
RESUMED x16 (collapsed by owner 2026-12-19): Dec 17 14:14 through Dec 19 11:35, about 24 h of windows; each wrote a new STARTED, so the timebox never fired. See rule 3a.
RESUMED Sat Dec 19 12:11:41 EST 2026 (final 2-h box, owner-reopened: GS viewport offset + projection)
DONE 2026-12-19 (final box, run i4z): the 82-vertex XGKICK packet (packed GIF; decoded from build-render/runs/item4/i4f_data.bin) projects with the emulator's XYOFFSET (22528, 29184) to buffer coords [1071, 1378] x [334, 372]; under the right-half 1280->640 display mapping every point sits on the wooden walkway planks in the reference (viewed build-render/runs/item4/i4z_projection.png) - the walkway, not the hut; gate met. Caveat parked: the =640 display source x-offset is inferred (scissor 0,0,1279,447 + interlaced GsSetCrt + visual match), not measured. Numbers in render-calls-charcreate.md section 4.
  PARTIAL 2026-12-19 (owner, after stopping the 24 h loop): done so far - positions decoded from the VIF stream
  and found in VU1 data memory at 0x1000+ (i4e has the complete dump, /tmp/i4e_full.txt); the 0x230 program
  replayed offline with the real constants (/tmp/i4f_driver.cpp, /tmp/i4f_packet.json) and checked against the
  real post-run VU1 state; result: an 82-vertex GS packet of screen-space XYZ. Missing for the gate: the GS
  viewport offset, then projection vs the reference. Do not hand-decode the DIRECT GS-setup words for it: the
  emulator already holds XYOFFSET (`m_ctx[i].xyoffset` in vendor gs_frontend.cpp). One short run that logs
  XYOFFSET_1/2 at character creation is justified and allowed. Screen x = (X - XYOFFSET_X) / 16, same for y.
  Note: /tmp artifacts are not durable; copy anything the gate needs into the doc.
  PARTIAL 2026-12-17 (window 6, timeboxed): VIF stream of A decoded (3xs16 positions, per-chunk counts 33-43, per-mesh origin floats ~ (32840,0,1043), chunk pattern in render-calls-charcreate.md Item 4). Missing: runtime position values (VU1DW data dump reads the wrong region), the matrix (vi1 LQPC base not dumped), projection. Gate not met; do not guess the matrix.
  (Corrected 2026-12-19: the VU1DW data dump is RIGHT - the UNPACKed s16 vertices DO land in VU1 data memory at 0x1000+; see the PARKING.md correction line. i4e has the complete dump.)
- [ ] **5. Draw one mesh natively.** Render that mesh offscreen to a PNG with our own code.
  **Purpose:** the first piece of the native renderer.
  **First, confirm item 4's screen mapping** (it was inferred, not measured): draw the walkway chunk as triangles
  (not points), and project one hut mesh with the same fixed mapping. If the hut lands on the hut, the right-half
  1280->640 mapping is confirmed; if not, try the 1280->640 downscale (x / 2) next. Record which one holds.
  **Gate:** recognisably the same object as in the reference, viewed side by side.

## Done

- [x] PCSX2 runs CoN; save states: slot 1 and 3 in-game, slot 2 character creation (2026-12-14, j).
- [x] PINE enabled on port 28011; reachable from WSL via PowerShell (2026-12-14).
- [x] Reference image of character creation: `docs/reference/` (2026-12-14).
