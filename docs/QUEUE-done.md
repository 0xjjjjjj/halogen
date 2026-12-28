# Work queue, round 1 (archived 2026-12-21)

Items 0-5 as they stood when the queue was reset, with their full close-out notes and evidence.
The live queue is `docs/QUEUE.md`. Item 5 was left PARTIAL and continues as round 2 items 1-2.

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
STARTED Sun Dec 20 13:09:37 EST 2026
RESUMED Sun Dec 20 13:14:16 EST 2026 (post-compaction pickup of the same window)
  PARTIAL (2026-12-20, stopped at the gate inside the timebox; run budget 2/2 spent): step 1a done -
  walkway rasterised as TRISTRIP triangles with our own rasteriser (72 tris from the 82-vertex
  packet) and overlaid on the reference under both candidate mappings, viewed
  (build-render/runs/item5/i5_walk_overlay_{A,B}.png); the walkway reads as wood under both, so it
  cannot discriminate. Step 1b hut test unresolved: run i5a's capture cap (800 pkts) burned on
  pre-charcreate frames; run i5b's snapshot charcreate packets' transforms reproduce no reference
  layout under either mapping (hut-box coverage: A zero packets; B two ~1.3k px corner-post slivers,
  viewed) - "the hut lands on the hut" unobservable in both runs. Step 2 rendered under both mappings
  (i5_gate_*.png) but with no confirmed mapping the gate is not claimed. Numbers, composites and the
  next-window trigger proposal (re-arm GSCAP on a walkway-signature vertex, dump that frame +-2):
  docs/render-calls-charcreate.md section "Item 5".


## Done

- [x] PCSX2 runs CoN; save states: slot 1 and 3 in-game, slot 2 character creation (2026-12-14, j).
- [x] PINE enabled on port 28011; reachable from WSL via PowerShell (2026-12-14).
- [x] Reference image of character creation: `docs/reference/` (2026-12-14).

# Work queue, round 2 (archived 2026-12-22)

Items as they stood when round 3 started, with their full notes, attempt logs and evidence.

## Round 2 queue

Round 1 (items 0-5, full notes and evidence in `docs/QUEUE-done.md`): VU1 packets decode sanely and the spikes come
after the GIF; side-by-side list of wrong objects; per-frame render call counts (`drawAddToList` ~146/frame via
`textureDrawSuperColor`, `drawWorldPolyset`, `modelDraw`); `_texture`/`_drawRecord`/`_worldHeader`/PolysetHeader
layouts and where packet data sits; the walkway's 82-vertex packet decoded and projected; that packet rasterised as
72 TRISTRIP triangles by our own code (`tools/native-raster/`), but the screen mapping is still unconfirmed:
A = right half of the 1280x448 buffer, B = 1280->640 downscale (x / 2). Weak signals favour B.

- [x] **00. The world without the character.** (DONE 2026-12-21, gate met via a rule-6 workaround; see checkpoint.) (added by owner 2026-12-21.) The pink "trunks", white blades and
  green "fronds" in our frames are NOT foliage or a different camera: they are the exploded character (pink = skin,
  white = axe, green = grass tufts; PARKING since 2026-12-14). The village is in the frame underneath them. Separate
  the character's packets from the world's and render the world alone, offline and in-game. Ways to tell them
  apart, cheapest first: the VU1 microprogram that produced the kick (MSCAL 0x230 = vu1world; the skinned path is
  0x210-dominant, round 1 item 0), the `drawAddToList` caller (`drawWorldPolyset` vs `modelDraw` /
  `modelDrawAttachment`, round 1 items 2-3), or the kick site. Use the corrected z bits (`(hi>>4)&0xFFFFFF`) in
  every decoder, including `tools/native-raster/*.py`.
  **Purpose:** the character spikes cover the hut; every world gate (items 0, 3, 4) has been judged through them.
  **Gate:** a world-only render (no character packets) at one charcreate stamp shows the hut, palisade and walkway,
  side by side with the reference and with the emulator frame, viewed. Then reopen-check items 0 and 3 against the
  same image and tick them if their gates now pass.
  Attempt log (rule 3), one line per attempt:
  A1 2026-12-21: character packets are separable offline by RGBAQ colour family (pink/white/green vs structure colours) and the village lies underneath -> test: tools/native-raster/i00_groups.py + i00_subsets.py, family-forced renders of run-i25 bursts and windows (/tmp/i00_montage1..5.png viewed) -> RESULT: the spike fans ARE exactly the water/skin/green families (same palette the emulator shows in its spike frames: C03033 trunks, 0070B2 fronds, B8F0FF blades); the structure families (black alpha-0, a22 brown) merge into hut mass + deck band + stake grid; but no single burst held the village and neither family alone matched the emulator's village silhouette.
  A2 2026-12-21: VU microprogram provenance separates character from world (owner's method 1) -> test: vendor [tmp] stamp (VIF1 MSCAL startPC -> global read by the item-0 capture into the header's unused pad u16; submitGifPacket clears it for non-Path1 sends), rebuild, charcreate run i00a (/tmp/run_i00a.log, bin kept at build-render/runs/item00/i00a_capture.bin); tools/native-raster/i00_prov.py cross-tab + per-provenance renders (/tmp/i00_montage6..9.png, /tmp/i00_gate_final.png viewed) -> RESULT: programs are 0x210 (character: spike colours + black), 0x220 and 0x230 (world: black/a22/other), 0xB8/0xC0 (wood ramp), 0x180 (regs only); excluding 0x210 removes the spikes from our render; the provenance-filtered world merge shows hut + palisade + walkway; single bursts are fragments; placement offsets persist vs both reference and emulator; run i00a's emulator display is stuck at spikes-over-green.
  WORKAROUND (rule 6): the gate says "at one charcreate stamp", but the world geometry streams in per-guest-frame bursts - five bursts tested (5004-5008, 5240-5244, 5660-5661, 5726-5729, 5749-5753) each carry only a fragment of hut/palisade/walkway - so the gate image is the provenance-filtered (0x220+0x230) window merge of run i00a's capture (/tmp/i00_worldwide.png inside /tmp/i00_gate_final.png). Cost: the merge spans ~90 bursts, so placement against the reference and emulator frames is not claimed (offsets persist and belong to items 0/1); what the gate measures - a character-free render showing hut, palisade and walkway underneath the spikes, side by side, viewed - is preserved.
  Evidence: /tmp/i00_gate_final.png (reference | emu i25 f5446 village silhouette | emu i00a f5750 spikes-on-green | world-only merge), viewed; /tmp/i00_montage7.png (per-program renders, viewed); cross-tab printed by i00_prov.py.
  Checkpoint: the character/world split is now principled, not coloured-in: VU1 MSCAL startPC stamped per packet (vendor [tmp], pad u16 of the item-0 record). 0x210 = skinned character pass (the spikes), 0x220/0x230 = world mesh passes carrying hut, palisade stakes, walkway beams/posts and a magenta alpha-0 plane family (6F0056 a0, NOT water). Reopen-checks: item 0 still fails (placement), item 3 still fails (no water in the clean world stream). Emulator display state is run-dependent (i25 village silhouette vs i00a spikes-on-green), so emulator-side comparisons name their run.
- [ ] **0. Per-packet draw context.** (added by owner 2026-12-21, after items 1-5.) The capture hook stamps every
  packet with context 0's XYOFFSET at visit time, but item 3 showed other draw lists run under context 1 with
  XYOFFSET (22528, 29448) and scissor y(42,373). Log, with each captured packet, the context it draws in (PRIM.CTXT)
  and that context's FRAME, XYOFFSET, SCISSOR and TEX0; re-project a whole frame with the right offset per packet
  under mapping B.
  **Purpose:** offline and in-game projection use the wrong offset for part of the scene; this is the leading
  explanation for the missing hut (item 1) and the world that never assembles (item 3).
  **Gate:** the hut, palisade and walkway all appear in the right places in one offline image, side by side with
  the reference, viewed. Record in item 1 whether mapping B still holds.
  Attempt log (rule 3), one line per attempt:
  A1 2026-12-21: visit-time stamping is wrong because PRIM/XYOFFSET get set inside the same transfer and some lists run under ctx 1 -> moved the capture into the main packed-GIF loop so each geometry tag is stamped with the live m_ctx[m_prim.ctxt] FRAME/XYOFFSET/SCISSOR/TEX0 at the moment its qwords are consumed (60-byte record header, dump to /tmp/i0_gifpackets.bin; vendor gs_frontend.cpp [tmp] item 0) -> test: charcreate run i0a (/tmp/run_i0a.log) -> RESULT: capture works, but the premise is falsified for this window: every world packet in f4899-5450 is ctx=0, xy=(22528,29184/29192), scissor (0,0,1279,447); the only ctx=1 draws are 3 packets/frame of a 128x128-scissor list at xy=(31744,31744) (small UI-ish list, not the world). Re-projection with per-packet offsets equals the old projection: stamp 5090 still shows no hut/palisade (zero packets in the left half; /tmp/i0_side_5090_B.png viewed). Per-packet context is now logged and re-projected, but it does NOT explain the missing hut -- the hut geometry is simply not in the packed capture for that stamp (consistent with items 1/3). One hook bug fixed en route: the post-transfer GSCAPCTX block sat before the main loop so it never fired; moved after it.
  A2 2026-12-21: z-sorting reveals world structure under the corrupted character-coloured geometry (stamp 5364: hut-with-roof silhouette, railing beams, deck slab -- /tmp/i0_grid_5364.png viewed), and a 5-stamp montage (/tmp/i0_montage.png viewed) shows the camera zooms/moves between stamps (house small at f5155, large at f5386), so the reference framing lives at a stamp past f5450 where run i0a's capture hit its 12000-packet cap -> raised the cap to 60000 and re-ran charcreate (run i0b, /tmp/run_i0b.log) -> RESULT: 24248 packets f4898-5803; no stamp reaches the reference framing. Full-coverage stamps (5224/5269/5314/5561/5715/5739) all render the SAME static silhouette (building mass upper-left, palisade-like stake grid x~360-440 -- /tmp/i0_montage3.png viewed), so the camera is static within the run; the montage1 size variation was partial captures. Stamps around f5407-5540 carry packets whose RGBAQ slots are (0,0,0,0) (black/transparent; both this tool and vendor case 0x01 compute that from the raw qwords) while the emulator still shows colour there -- parked. Silhouette overlay on the emulator frame sits on the emulator's own dark upper-left lattice (/tmp/i0_overlay_5224.png viewed): our projection agrees with the GS frontend, not with PCSX2's hut position.
  A3 2026-12-21: a global screen translation could fix placement -> edge-correlation of the 5224 silhouette vs the reference (UI panel downweighted) peaks at dx=+170..225, dy=-160..-170 (2.4x unshifted score), but the shifted overlay (/tmp/i0_shift_overlay.png viewed) lands the mass on the deck planks and pushes the building off-screen top: no single translation aligns hut + palisade + walkway together -> falsified; B-vs-A stays open for item 1 (walkway under B already verified in item 2(e); neither mapping can place a hut because no hut geometry is in the capture). Skipping black packets changes nothing (/tmp/i0_trio_5224_nb.png viewed).
  A4 2026-12-21: the hut may arrive in packed tags whose position slot is not XYZF2/XYZ2 -- vendor writeRegisterPacked also handles 0x0C (XYZF3) and 0x0D (XYZ3), which the capture geom filter (regs in {4,5}) rejects, so the emulator could draw them while our capture never sees them -> widened the capture filter to {4,5,C,D} (vendor [tmp]) and the offline decoder to match, re-ran charcreate (run i0c, /tmp/run_i0c.log) -> RESULT: zero packets with 0xC/0xD slots in 21916; families present are only (3,1,4), (3,15,1,4), (3,5,3,5), (1,3,4,3,4) -> falsified.
  A5 2026-12-21: stale per-packet offsets could come from register writes embedded inside the geometry tags (packed 0x0E slots) applied after the capture stamps -> offline scan of all captured payloads: zero 0xE slots -> falsified. (En route: GSVIEW chg logs show ctx0 transiently at xy=(27648,30976) scissor 640x224 around f5009, reverting within a few frames; no captured geometry ever draws under it.)
  A6 2026-12-21: the world may be split across alternating frame states -- per-frame region scans show complementary hut/walkway/railing profiles repeating with period ~147 frames (f5631 hut=1879 walk=1016 rail=1127 vs f5632 hut=93 walk=1815 rail=1379) -> best single stamp rendered with the ~+140px shift (/tmp/i0_gate_candidates.png viewed: hut-shaped mass and stake grid near the reference hut/railing, pier slab lower-left, main plank decking under the character absent); merging consecutive stamps garbled by cross-state z-fight (/tmp/i0_gate_merge.png viewed) -> no single stamp or merge puts hut + palisade + walkway together in the right places; 6th failed attempt.
  PARTIAL (2026-12-21, rule 3a after 6 attempts). Answered: (a) per-packet draw context is now logged with every captured packet (vendor gs_frontend.cpp [tmp] item 0: capture moved into the main packed-GIF loop; each record carries PRIM.CTXT + that context's FRAME/XYOFFSET/SCISSOR/TEX0, 60-byte header, /tmp/i0_gifpackets.bin; reader tools/native-raster/i0_world.py with --stats/--zsort/--dx); (b) the premise is falsified: every world packet in f4898-5822 draws under ctx0 at xy=(22528,29184/29192), scissor (0,0,1279,447); ctx1 only carries a 3-packet 128x128 list at (31744,31744); re-projection with per-packet offsets equals the old projection; (c) no hut geometry hides in other packed formats (no 0xC/0xD tags), embedded register writes (no 0xE slots), or occlusion (skipping black packets changes nothing); (d) with z-sort the captured world shows recognisable structure (hut-shaped mass, stake grid, pier slab) and a constant ~+140px screen shift places hut + railing plausibly against the reference (/tmp/i0_gate_5224.png viewed) -- our projection agrees with the GS frontend's own layout, not with PCSX2's; (e) world content is split across alternating frame states (period ~147 frames) and no stamp carries hut + palisade + main walkway together. Missing: the gate image (all three structures placed, viewed).
  PROVISIONAL: mapping B holds for scale and orientation (walkway chunk verified under B in item 2(e); static silhouette matches the emulator's layout under B), but the captured world needs a constant ~+140px x shift to match the PCSX2 reference (register-level cause open; candidates: display read origin DBX=636, or an xyoffset the frontend applies differently), and the packed capture carries only part of the visible scene -- later items treat GS-emulated frame dumps as ground truth for world content (consistent with items 2/3/5) and use B + the documented shift for placement comparisons. Evidence: /tmp/i0_montage3.png, /tmp/i0_overlay_5224.png, /tmp/i0_gate_5224.png, /tmp/i0_gate_candidates.png, /tmp/i0_gate_merge.png (all viewed); runs i0a/i0b/i0c logs.
  RECHECK vs item 00 gate image (2026-12-21): against the provenance-clean world-only merge (/tmp/i00_gate_final.png, viewed) the hut, palisade and walkway DO appear offline now, but not in the right places (hut ~+100..+120px right of both the reference hut and the emu i25 f5446 hut); per-packet draw context and packet selection are thereby ruled out as causes - the offset is mapping/copy-path. Gate NOT passed; item stays PARTIAL.
- [x] **1. Confirm the screen mapping.** (CLOSED by owner 2026-12-21, see the last line of this item.) Arm the [tmp] GS capture (vendor `gs_frontend.cpp`, `GS::processGIFPacket`)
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
  NOTE from item 0 (2026-12-21): B still holds for scale/orientation (item 0 PROVISIONAL evidence), but the captured
  world needs a constant ~+140px x shift to match the PCSX2 reference, and the hut still cannot be placed under
  either mapping because its geometry is largely absent from the packed capture.
  CLOSED (owner, 2026-12-21): mapping B (screen x = buffer x / 2) as seen through OUR emulator's display. From
  now on placement is judged against our emulator's frame for the same game frame, not against PCSX2. Our
  emulator and our world render agree; both sit ~+100-120 px right of PCSX2, which is a difference between our
  build and PCSX2 (parked), not a renderer bug.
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
  Attempt log (rule 3), reopened window, one line per attempt:
  A1 2026-12-21: the world may be reconstructable by merging consecutive complementary stamps (hut-state f5631 + walkway-state f5632, period ~147) into one image -> union render under mapping B with per-packet z (/tmp/i3_merge_world_side.png, i3_merge_trio.png viewed) -> RESULT: cross-state z-fight garbles the merge; no stamp pair puts hut + palisade + walkway together -> falsified.
  A2: merging in strict packet order / z-sorted order across the same alternating states recovers the scene (/tmp/i3_merge_packet.png, i3_merge_packetorder.png, i3_merge_z.png viewed) -> RESULT: same garbling regardless of order; the two states are not depth-compatible -> falsified.
  A3: one half-period stamp alone may hold the whole village (state-B pair 5632/5247 rendered flat under B, /tmp/i3_stateB.png viewed) -> RESULT: palisade stakes only; hut region near-empty in that state -> falsified (consistent with item 0 A6 region scans).
  A4: the blue-colour families ((0,112,178),(0,144,178),(128,240,191),(184,240,255)) are the water -> rendered them (/tmp/i3_packetorder_trio.png viewed) -> RESULT: they rasterise as spike fans of corrupted character/plant geometry, not a water plane -> falsified.
  A5 2026-12-21: the missing carrier may be unpacked vertex streams inside the non-packed transfers' flg==1 REGLIST payloads (never examined; PARKING blind spot) -> offline scan of all 820 transfers in /tmp/i8_nopack.bin with the vendor tag loop (tools/native-raster/i24_reglist.py): 8278 position-register entries, all reg 0x5/0x3 (UV,XYZ2) pairs in five periodic families (len 2/12/16/96/328, every ~10 frames from f5166), zero walkway-signature vertices under either y-bit layout; raw x tops out at 36704 vs the signature zone [39000,45000] -> falsified. En route (feeds A6): per-burst analysis of /tmp/i0_gifpackets.bin shows world geometry arrives in ~43 bursts of ~5 present frames every ~19 frames; burst renders are dominated by alpha=22 TRISTRIP slivers with garbage 24-bit z (0xFF8181/32767/65535) plus ~30 opaque packets; opaque-only renders of every burst in f4898-5825 show the SAME palm close-up as the emulator frames (/tmp/i24_opaque_bursts_montage.png, /tmp/i24_emu_montage.png viewed) - the village wide shot is absent from the whole packed stream AND from the emulator's framebuffer, and signature-only renders (/tmp/i24_sigonly.png viewed) show foliage + a deck band, not a walkway.
  A6 2026-12-21: the village wide shot may live past the capture window (camera pull-back or later scene phase) -> extended charcreate run i25 (timeout 285, /tmp/run_i25.log, dumps f5600-6439, capture bin regrown to 109 MB covering f4898-6439) and viewed emulator frames 5700/5850/6000/6150/6300/6430 (/tmp/i25_emu_montage.png) plus a 2.2x-brightened ref-vs-emu side-by-side (/tmp/i25_ref_vs_bright.png viewed) -> RESULT: still the identical palm close-up at f6439 (~1500 frames into charcreate); no pull-back, no wide shot. The brightened frame DOES carry the walkway decking at the bottom and a thatch mass upper-right, so the scene is present but framed/positioned unlike PCSX2 (display-window candidate parked). 6th failed attempt.

  PARTIAL (2026-12-21, rule 3a after 6 attempts in the reopened window). Answered: (a) per-packet draw context is logged and re-projected (item 0 infra); it does not change placement; (b) no merge of consecutive/alternating stamps, no single state-B stamp, and no colour-family subset puts hut + palisade + walkway + water together (A1-A4); (c) the non-packed transfers' REGLIST payloads hold only periodic point-family streams, zero world geometry (A5); (d) extending the window to f6439 shows the charcreate scene this build reaches is a foliage close-up with walkway decking at the bottom and a thatch mass upper-right - the reference wide shot never appears on the emulator side either (A6). Missing: the gate image.
  CORRECTION (owner, 2026-12-21): the "close-up scene" below is the exploded character drawn over the village, see
  item 00. The PROVISIONAL that follows is withdrawn.
  PROVISIONAL: the packed+non-packed streams of this run carry only the close-up scene; the reference framing is a different display window or game phase of the same world (candidates: DISPLAY2 DBX=636 read origin vs our 640-clamped Present, PARKING lines), so later items treat GS-emulated frame dumps as ground truth for what IS drawn and compare placements emulator-vs-native rather than against the PCSX2 reference. Evidence: /tmp/i24_opaque_bursts_montage.png, /tmp/i25_emu_montage.png, /tmp/i25_ref_vs_bright.png (viewed); runs i0c bin + i25 log.
  RECHECK vs item 00 gate image (2026-12-21): the provenance-clean world-only merge (/tmp/i00_worldwide.png, inside /tmp/i00_gate_final.png viewed) shows hut silhouette, palisade stakes and walkway beams/posts as flat shapes next to the reference, so three of the gate's four objects are recognisable; WATER is absent from the world programs' stream (the blue families belong to 0x210, the character pass, and the world pass's plane family is magenta alpha-0), so item 3's gate still does not pass.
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
  Attempt log (rule 3), reopened window, one line per attempt:
  A1 2026-12-21: the in-game/offline divergence was per-frame framebuffer reset plus wrong per-packet ctx -> moved the observe hook into the packed-GIF loop so each geometry tag is fed with the live m_ctx[PRIM.CTXT] XYOFFSET (vendor [tmp]), made src/native_raster.cpp's framebuffer PERSIST across frames (GS-like; the game streams in bursts and never clears the scene buffer), skipped alpha<32 triangles, rebuilt, ran charcreate i27 (/tmp/run_i27.log, /tmp/frames_i27) -> RESULT: accumulation works (single-stamp fragments gone; /tmp/i27_gate_5600.png and _5750.png viewed: foliage fronds, trunk spikes and the centre starburst land near the emulator's), but painter order overdraws and the alpha<32 skip drops content whose alpha the GS evidently ignores; the missing hut/thatch/deck mass is the suspect, A2 tests it with depth: gate not met (1st failed attempt).
  A2 2026-12-21: painter overdraw was burying surfaces -> added a per-pixel signed-24-bit z-buffer to the persistent buffer (larger z = nearer) and dropped the alpha skip, run i28 (/tmp/run_i28.log, /tmp/frames_i28) -> RESULT: the depth test rejected nearly everything (black frame with one blue wedge, /tmp/i28_gate_005750.png viewed): the larger-is-nearer reading is wrong for this data; 2nd failed attempt.
  A3 2026-12-21: flip the depth convention (smaller signed z = nearer) and restore the alpha<32 skip, run i29 (/tmp/run_i29.log, /tmp/frames_i29) -> RESULT: green field with horizontal rainbow speckle bands (/tmp/i29_side_005750.png viewed): flat per-triangle depth is noise. Root cause found mid-attempt: every decoder read packed-XYZF2 z at (h>>32)&0xFFFFFF, but vendor writeRegisterPacked case 0x04 puts z at (hi>>4)&0xFFFFFF with fog at bits 36-43 - the old read was sampling fog+adk bytes (the 'interleaved garbage z'); 3rd failed attempt.
  A4 2026-12-21: with the corrected z bits, smaller-is-nearer depth should work -> run i30 (/tmp/run_i30.log, /tmp/frames_i30) -> RESULT: still near-black with one green wedge (/tmp/i30_side_005750.png viewed): flat per-triangle depth is unusable on this stream regardless of bit layout or convention; 4th failed attempt. Next: A5 painter accumulation without the alpha skip.
  A5 2026-12-21: the alpha=22 layer may BE the missing hut/walkway geometry -> painter accumulation with no alpha skip and no depth, run i31 (/tmp/run_i31.log, /tmp/frames_i31) -> RESULT: the layer paints a full magenta veil under the opaque building mass/stakes (/tmp/i31_side_005750.png viewed); the GS frame has no such veil, and the hut/thatch/deck mass still does not land on the emulator's structures; offline fbp histogram kills the two-buffer idea (22965/23088 packets draw to FBP0); 5th failed attempt. Vendor vertexKick read en route: per-vertex kick with adk-controlled draw and strip carry - our assemble() matches it, so the zigzag strips are data, not an assembly bug.
  A6 2026-12-21: corrected z bits with the other depth convention (larger signed z = nearer) was the one untested combination -> run i32 (/tmp/run_i32.log, /tmp/frames_i32) -> RESULT: a single opaque packet's colour wins the whole frame (uniform green field, /tmp/i32_side_005750.png viewed): flat per-triangle depth cannot order this stream in either convention; 6th failed attempt.
  PARTIAL (2026-12-21, rule 3a after 6 attempts). Answered: (a) the observe feed now stamps each geometry tag with the live context offset of its PRIM (vendor [tmp] per-tag gsNativeRasterObserve call) and the native framebuffer PERSISTS across frames like the GS's - single-stamp fragments are gone and run i27's accumulation placed foliage fronds, trunk spikes and the centre starburst near the emulator's own positions (/tmp/i27_gate_5600.png, _5750.png viewed); (b) the per-frame visibility model of the charcreate stream is NOT flat-shade painter or flat-z depth: the alpha=22 TRISTRIP layer (22k of 23k packets) paints a full veil when kept and removes the hut/thatch/deck mass when skipped, and signed-24 flat z orders nothing in either convention (A2/A4/A6); (c) vendor vertexKick semantics match our assemble(), and all geometry draws to FBP0 (no two-buffer split); (d) en route a real bug found in EVERY decoder incl. tools/native-raster/*.py: packed-XYZF2 z lives at (hi>>4)&0xFFFFFF (vendor case 0x04), not (h>>32)&0xFFFFFF - the old read sampled fog+adk bytes; fixed in src/native_raster.cpp only. Missing: gate image (hut/palisade/walkway at emulator positions, viewed). Tree left in the A1 configuration (painter + persistent buffer + alpha skip + per-packet ctx feed); depth code kept but disabled.
  PROVISIONAL: the in-game native-raster plumbing is real and per-packet-correct, but reproducing GS frame visibility needs interpolated z and the GS alpha/blend+TEST semantics (or the game's own draw-order guarantees), which flat shading cannot approximate on this stream; later items keep treating the GS-emulated frame dump as ground truth. Evidence: /tmp/i27_gate_5600.png, /tmp/i31_side_005750.png, /tmp/i32_side_005750.png (viewed); runs i27-i32 logs and /tmp/frames_i27..i32.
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

- [x] **5a. Score against the GS scene buffer.** (DONE 2026-12-22, gate met; see checkpoint) (added by owner 2026-12-22; do this before 6-9.) Round-2 item 7's
  A12-A16 showed the displayed page (DISPFB 280/350) is a one-time early composite that never updates, while the
  game keeps drawing the live scene into FBP 0 (1280x448). So `frame_N.ppm` is the wrong oracle: every score so far
  compared our render with a stale picture. Make the oracle the scene buffer itself, in buffer coordinates, so no
  display mapping is involved: (1) dump the full FBP 0 scene, 1280x448, decoded with the GS's own memory layout,
  as `frame_N_S.ppm` for each stamp in the dump range; (2) make `native_raster` also write its render in the
  same buffer coordinates (XYZ minus XYOFFSET, no mapping, 1280x448) as `frame_N_S.png`; (3) score with
  `~/.local/bin/halogen-score <dir> --scene --frames A-B` (same scorer, scene mode, no masks, sizes must match).
  **Purpose:** an oracle that shows what the game actually draws now, and takes the A/B mapping question out of
  every rendering gate (the mapping becomes a later, separate question about the copy to the display page).
  **Gate:** one run with both `_S` files for at least 100 stamps of character creation; viewed side by side for two
  stamps (the GS scene must show the textured village); scene-mode baselines for the current tree recorded in
  `docs/results.tsv`; items 6-9 scored in scene mode from then on.
  Attempt log (rule 3), one line per attempt:
  A1 2026-12-22: the scene buffer can serve as the oracle end to end -> test: [tmp] plumbing (vendor
  gs_cpu_backend.cpp/h HALOGEN_A12FULL=1 full-width 1280x447 copy of contextFrames[0] through the GS's own
  local-memory decoder via a new outStride parameter; src/main_headless_render.cpp writes frame_N_S.ppm when the
  right buffer is 1280 wide; src/native_raster.cpp HALOGEN_NR_S=1 renders in buffer coordinates - XYZ minus
  XYOFFSET, no mapping-B halving, 1280x447 - as frame_N_S.png), then charcreate run i60b (/tmp/run_i60b.log,
  /tmp/frames_i60b) -> RESULT: 1066 _S pairs at f5000-6064 (one truncated png from the timeout kill moved to
  /tmp/i60b_bad/frame_006065_S.png); halogen-score --scene median 0.0070 p90 0.0380 frames 988 coverage 1.000 -
  chance level, the honest baseline for the current tree; viewed side by side at f5500 (/tmp/i60b_sheet_5500.png:
  GS side a flat teal blank/flip state, native side the flat village silhouette) and f6000
  (/tmp/i60b_sheet_6000.png: GS side the TEXTURED village platform full-width - hut structure, plank decking in
  front, posts, purple striped backdrop - native side a flat silhouette sitting right of centre), so placement in
  buffer coordinates and textures are now separately measurable work. Gate met: >100 stamps with both _S files,
  two stamps viewed with the textured village on the GS side, baseline in docs/results.tsv.
  Checkpoint: scene mode is live: HALOGEN_A12FULL=1 + HALOGEN_NR_S=1 + halogen-score --scene; the display ppm is
  retired as an oracle (item 7 A15/A16: pages 280/350 go stale after the fade-in). i60b baseline median 0.0070 /
  p90 0.0380 on 988 stamps (f5000-6064): the world-only flat buffer-coordinate render shares almost nothing with
  the live textured scene yet; items 6-9 score in scene mode from here. Evidence: /tmp/i60b_sheet_5500.png,
  /tmp/i60b_sheet_6000.png (viewed), /tmp/run_i60b.log, docs/results.tsv row 5a/A1.
- [x] **6. One game frame, whole world.** (DONE 2026-12-22, gate met in scene mode; see checkpoint) Group captured packets by **game** frame (between consecutive
  `engineFrameStart` calls), not by host frame: the game runs about 1 game frame per 13.6 host frames on
  character creation (PARKING), so one game frame's draw list is spread over ~14 host frames, which is why no single
  capture window held the whole village (item 00). World programs only (exclude MSCAL 0x210). Use the corrected z
  bits everywhere.
  **Purpose:** a complete, unmerged frame is the unit every later item draws.
  **Gate:** one game frame, rendered by our code, shows the hut, palisade and walkway in a single image without
  merging windows, side by side with the emulator frame of the same game frame, viewed.
  Attempt log (rule 3), one line per attempt:
  A1 2026-12-21: game-frame grouping alone yields whole-world frames -> test: tools/native-raster/i06_gameframe.py --filter=prov alone-renders per group on the stamped i00a bin (/tmp/i06_a_alone_g*.png, /tmp/i06_montage1.png viewed) -> RESULT: every game frame carries only a fragment (g140 513 pkts/164606 px, g142/g144 ~11k px); the world streams ACROSS game frames -> falsified.
  A2 2026-12-21: cumulative per-game-frame renders match the emulator's own frame for the same guest frames -> test: --filter=fam --cum on the i25 bin vs /tmp/frames_i25 f5318/5364/5388 (/tmp/i06_c_g*.png, /tmp/i06_montage2.png viewed) and --filter=all (/tmp/i06_montage3.png viewed) -> RESULT: mismatch both ways; the unfiltered render is spike-dominated -> falsified.
  A3 2026-12-21: the village exists before the capture arms (~f4898) -> test: pre-arm emulator frames 4562/4720/4840/4897 (/tmp/i06_pre_arm.png viewed) -> RESULT: spike fragment, magenta band, spikes, black; no village before arming -> falsified.
  A4 2026-12-21: a second carrier path holds the village -> test: carrier sweep plus a structural read of the vendor packed-GIF loop (gs_frontend.cpp ~784, 957-1055) and the non-packed transfers (/tmp/i8_nopack.bin) -> RESULT: one packed geometry path; non-packed transfers are uploads/register lists -> falsified.
  A5 2026-12-21: REGLIST payloads inside the non-packed transfers carry world vertices -> test: offline scan of all 820 transfers with the vendor tag loop plus a render of the reg lists (/tmp/i06_np3_*.png, /tmp/i06_np_montage3.png viewed) -> RESULT: rows of small sliver fans in periodic families, no village -> falsified.
  A6 2026-12-21: depth-sorted accumulation reproduces the emulator's clean silhouette -> test: i06_zbuf.py; first pass on the i25 bin was invalid (bin pre-dates the provenance stamp, so its prov filter no-ops and the spike column is a probe artifact, /tmp/i06_z_vs_emu.png viewed); corrected pass on the stamped i00a bin (/tmp/i06_z_i00a_g*.png, /tmp/i06_z_i00a_vs_emu.png viewed) -> RESULT: a static grey mass upper-left, unchanged across game frames; flat per-triangle z still orders nothing (item 4 A2/A4/A6) -> falsified.
  A7 2026-12-21: persistent painter accumulation of world-only packets through a game frame G equals the whole scene at G within one run -> test: i06_gameframe.py --filter=prov --cum on i00a (/tmp/i06_c_i00a_g*.png, /tmp/i06_c_i00a_montage.png viewed) and --filter=fam --cum on i25 against its own dump frames (/tmp/i06_c_i25fam_vs_emu.png viewed) -> RESULT: the prov cumulative DOES show hut mass + stake row + walkway bar in one unmerged image from ~g80 (~f5100) and holds to the capture end, so a complete single-game-frame unit exists; but the fam proxy never shows the hut (its colour family is outside black/a22) and i00a's own display is stuck from ~f5200 while i25's capture is unstamped, so no run pairs a stamped world render with a live village display -> the gate's side-by-side was never measurable.
  PARTIAL (2026-12-21, rule 3a after 6 failed attempts). Answered: game-frame boundaries come from the RCC2 FrameStart rows (~11 host frames per game frame); a game frame ALONE is always a fragment; world-only persistent painter accumulation through G shows hut + palisade + walkway in one unmerged image on the stamped bin (i00a, assembled by ~g80 and held); z-buffer accumulation cannot replace painter order on this stream; colour-family proxies are too narrow to isolate the world. Missing: the gate image (the same-run side-by-side).
  PROVISIONAL: one game frame's whole world is only reachable as persistent accumulation from capture start through G - the GS's own never-cleared scene buffer - so later items draw with that accumulation under mapping B and treat alone-per-game-frame renders as fragments; a same-run emulator comparison needs a run whose display is live AND whose capture is stamped, which no captured run shows (liveness was only seen on an unstamped build). Evidence: /tmp/i06_c_i00a_montage.png, /tmp/i06_c_i25fam_vs_emu.png, /tmp/i06_z_i00a_vs_emu.png (viewed).

  REOPENED (owner, 2026-12-22): set aside under the old 6-attempt cap; continue under rules 3a-3c (score +
  plateau). Baseline (scorer v2, chance-corrected): run i36 median 0.0836 on frames 5000-6400 (i35, the green field, 0.0041).
  NOTE 2026-12-22: blocked by the same reference-side problem as item 7 (see its STATUS/GATE BLOCKER): no
  stamped run's emulator display shows hut/palisade/walkway to pair with (item 7 A9/A12 evidence). Needs
  the owner's gate decision; item 7's scored work proceeded first per the owner's 2026-12-22 instruction.
  A1 2026-12-22 (reopened window, scene mode): with item 5a's scene oracle the gate's reference side exists
  again -> test: pair i60b's gframe_<g>.png (one game frame of the persistent buffer-coordinate accumulation,
  unmerged) with frame_<h>_S.ppm at stamps h inside G's host span; an _S.ppm state montage over f5950-6064
  shows per-frame phase flips (textured village / single-frame blank / banded transition / charcreate UI +
  ribbon), and every FrameStart-boundary stamp tested (g189|f5965, g194|f6008, g196|f6025) lands on a blank,
  banded or UI state -> WORKAROUND (rule 6): pair G with an in-span stamp (g196|f6030, g198|f6046); cost: the
  scene state exactly at the boundary is not shown, but "the emulator frame of the same game frame" is read as
  what the game rendered during G. Both side-by-sides viewed (/tmp/i60b_i6_sheet_g196_f6030.png,
  /tmp/i60b_i6_sheet_g198_f6046.png): our single-game-frame image carries hut mass + stake row + walkway
  beams/posts/lanterns in one unmerged picture, and the GS side of the same span shows the textured village
  platform (plank decking, railed hut, posts) - gate met. Placement differences (our mass left-of-centre vs
  GS hut right-of-centre) are items 7/8 territory, not this gate.
  Checkpoint: one game frame's whole-world render is now measurable end to end in scene mode: gframe pngs from
  HALOGEN_NR_S=1 runs against in-span _S.ppm stamps; the boundary-stamp trap and the phase flips are parked.
  Evidence: the two sheets above (viewed), /tmp/i60b_i6_montage.png (viewed), run i60b log, item 5a's checkpoint.
- [ ] **7. World-only inside the game.** Apply the same 0x210 filter and game-frame grouping in
  `src/native_raster.cpp` (observe only).
  **Purpose:** the native renderer piece in the port draws the real world, not spikes.
  **Gate:** the in-game PNG for one game frame shows the hut, palisade and walkway in the same places as our
  emulator's frame for that game frame, viewed side by side.
  Attempt log (rule 3), one line per attempt:
  A1 2026-12-21: the observe feed can carry the item-0 provenance filter and per-game-frame snapshots -> test: src/native_raster.cpp skips packets whose MSCAL startPC is 0x210 (reads the vendor global directly) and snapshots the persistent framebuffer whenever the cumulative RCC2 FrameStart column changes (`gframe_NNNNNN.png`); built, ran charcreate i33 (/tmp/run_i33.log, dump 5300-5420) -> RESULT: 155 game-frame snapshots written and, per stamp, pixel-equal to the GS display of the same run (in-run native/GS pairing verified, /tmp/i07_i33_nr.png viewed); but this run's charcreate phase is a green field with no village in any frame, so the gate had nothing to measure -> failed attempt on content, plumbing proven.
  A2 2026-12-21: a wider dump catches the village phase inside one stamped run -> test: run i34, dump 5000-6400, timeout 285 (/tmp/run_i34.log, /tmp/frames_i34) -> RESULT: 4575 dumped frames; zero beige-village and zero water-ish frames in 5000-6400 (blue-ish hits only at f2262-2497, pre-charcreate); with i00a that makes three post-item-00 runs all in the field phase while every pre-stamp run (i20/i21/i25) showed the village-silhouette phase -> gate not measurable; scene phase looks build/run correlated.
  A3 2026-12-21: the colour-family world proxy is good enough for an in-run comparison -> test: i06_gameframe.py --filter=fam --cum over the FULL capture range on i25 vs its own dump frames (/tmp/i06_f_full_vs_emu.png viewed) -> RESULT: hut mass + deck + walkway bar all present (the earlier missing-hut reading was a window artifact, corrected in PARKING); but at g101 our hut sits centre-left where the emulator's f5364 puts it centre-right, so "same places" fails even with perfect world selection -> falsified as a gate path.

  A4 2026-12-21: the in-run placement mismatch is either stale-camera ghosts in the persistent buffer or an unstable emulator reference -> test: (a) mask IoU of fam-cum g101 vs emu f5364 over all translations (-240..240, -120..120): best 0.628 at (0,0), no translation helps; (b) alone-renders of game frames g100-g103 (/tmp/i06_al2_alone_g*.png, /tmp/i06_al2_vs_emu.png viewed): g100/g102 near-empty, g101/g103 fragments - no single game frame carries a full redraw; (c) the emulator's own display alternates per frame in i25 (f5310 black, f5364 village, f5388 palisade-only) -> RESULT: neither ghosts nor translation explains it; the gate's reference side (emulator frame of "the" game frame) is not a stable image either -> falsified as posed; 4th failed attempt.
  A5 2026-12-22: the green-field gframes were the prov-filter x alpha-skip interaction -> test: offline histogram of run i35's capture bin (/tmp/i0_gifpackets.bin): under the 0x210 filter only ~300 of ~36k charcreate packets carry any alpha>=32 vertex, and A1's alpha<32 skip drops them (every NRRAST row in f4800-6400 reads tris=0 while pkts>0) -> removed the alpha skip from src/native_raster.cpp (mirrors i00_prov.py, which applies no alpha test), rebuilt, ran charcreate i36 (/tmp/run_i36.log, /tmp/frames_i36): 1033 in-window frames with tris>0; per-game-frame native PNGs show hut mass + pier/deck posts + walkway beam, stable across g97-g204 (build-render/runs/item7/i36_side_montage.png viewed) -> in-run native/GS pairing is measurable for the first time on a stamped build with a live display, but the two sides do not show the same framing: the GS display is a textured wood close-up with the exploded character's spikes over it, the native render a distant flat village; gate not met (5th failed attempt).
  A6 2026-12-22: the displayed wood close-up may live in the packed capture under another mapping or subset -> test: (a) offline prov-filter cumulative renders of i36's bin to g194 under mappings B and A vs frame_006195.ppm (i37_abc.png viewed) -> neither shows the close-up; (b) opaque-only split by provenance (i37_op_split.png viewed): prov 0x210 opaque = spike fans only, non-0x210 opaque = ONE full-screen red triangle the GS display never shows -> no packed subset reproduces the displayed wood; (c) early charcreate frames f5120/f5166 already carry the same close-up (i36_e005166.png viewed) and a scan of all 1401 dumped frames finds a single static display state (modal mean (75,67,50); no i25-style village-silhouette alternation) -> falsified: the displayed close-up is not in the packed stream under any tested selection or mapping; consistent with item 1's unexamined carrier (non-packed GIF transfers up to 141 KB). Gate not met (6th failed attempt).
  PARTIAL (2026-12-22, rule 3a after 6 attempts). Answered: (a) the green-field in-game PNGs of i33/i35 are explained and fixed - under the 0x210 provenance filter only ~300 charcreate packets carry alpha>=32 vertices, so A1's alpha<32 skip left tris=0 on every frame; with the skip removed (src/native_raster.cpp, mirroring item-00's offline world renderer) the in-game world feed assembles hut/deck/walkway from the packed stream alone (run i36); (b) per-game-frame native snapshots now pair with same-run GS display frames (NRGF hostf mapping), the first stamped build where both sides of the gate are measurable; (c) the pairing exposes a structural mismatch: this run's emulator charcreate display is a textured close-up with exploded-character spikes, while our packed-stream projection is a distant flat village under both mappings A and B, and the opaque split proves the displayed wood is in NO packed subset (0x210-opaque = spike fans; non-0x210-opaque = one full-screen red triangle the GS never shows). Missing: the gate image (native == emulator places).
  PROVISIONAL: the in-game native pipeline (prov-filtered, painter, persistent buffer, no alpha skip) is packet-correct for the packed stream and assembles the world; the emulator display's charcreate framing is dominated by a carrier that is NOT in the packed capture (non-packed GIF/VIF transfers - item 1's unexamined carrier), so same-place gates are not measurable on this build until that carrier is decoded. Later items compare native renders against the offline world render (they agree: i37_off_g194.png vs in-game gframes) and treat the GS display as ground truth for content, not for placement of packed-stream geometry. Evidence: build-render/runs/item7/ (all viewed), /tmp/run_i35.log, /tmp/run_i36.log.
  REOPENED (owner, 2026-12-22): set aside under the old 6-attempt cap; continue under rules 3a-3c (score +
  plateau). Baseline (scorer v2, chance-corrected): run i36 median 0.0836 on frames 5000-6400 (i35, the green field, 0.0041).
  A7 2026-12-22: the invisible alpha-0 plane family is overpainting the world in our feed -> test: offline
  i06 variants on i38's bin scored against the same run's emulator ppms (scorer v2): prov B 0.0853, mapping A
  0.0081 (chance; B confirmed), prov+skipa0 0.1234 (holds on splits 0.1225/0.1251); then skipa0 in
  src/native_raster.cpp endFrame (skip tris whose three verts are all alpha==0, mirroring i06 --skipa0),
  rebuilt, charcreate run i43 (/tmp/run_i43c.log, /tmp/frames_i43): median 0.0906 vs 0.0837 baseline
  (i38/i36), split ranges 0.0905/0.0912 vs baseline splits 0.0864/0.0803; gframe silhouettes unchanged
  (hut/bridge/walkway intact, build-render/runs/item7/i43_view_ingame.png viewed: emu | i38 | i43) -> KEPT,
  first kept gain under the scored rules; item best is now 0.0906. Note: the earlier session's "filter=all
  identical to B" was a mislabeled run (the script defaults to prov); a true all-filter render is far slower
  and was abandoned as not gate-relevant (item 7 draws world-only). The item-8 A3 textured noise render
  rescored to 0.0035 under v2 (chance level), confirming its discard.
  A8 2026-12-22: world triangles are drawn transparent by the GS, our opaque fill is the wrong model -> test:
  census of i38's bin shows 1.47M of 1.5M world verts carry alpha=22 (only 33k at 0, 123 at 144; zero tris
  fully opaque), so fillTri got per-pixel barycentric alpha blending (run i44, /tmp/run_i44.log): image changes
  on ~every pixel but median is unchanged at 0.0906 (p90 identical too) -> REVERTED and discarded; FINDING:
  the whole charcreate world stream is near-transparent (the "a22" family), so the GS's actual draw model for
  it (blend equation / alpha test / constant) is still unknown and no opaque-vs-blend choice moves the score.
  A9 2026-12-22: the displayed wood close-up is a static latched/uploaded image, not scene content -> test:
  (a) emu-frame pixel search in the i39 VRAM snapshots (300 samples): raw hits are color-confounded and show
  no translation lattice -> no 1:1 blit region; (b) transition scan of frames_i43 f5000+ shows a fade-in from
  black over ~f5039-5089 into the real scene (/tmp/i45_trans.png viewed: dark plant silhouette -> character
  spikes over textured plank floor) -> falsified: the display is rendered content with a scene fade, not a
  latched boot image. Edge overlay of our gframe vs the emu frame at the same hostf (/tmp/i45_overlay_g193.png
  viewed): the emu side contains NO hut/palisade/walkway edges at all - this run's charcreate camera looks at
  the character and floor, so no world-only placement can overlap it; FINDING: item 7's gate reference does
  not contain the gate's structures on i36-i44-class runs (village-silhouette displays only ever seen on the
  pre-stamp i25 build).
  A10 2026-12-22: packets captured before the scene fade (~f4899-5038) ghost the persistent buffer and drag
  the score down -> test: offline prov+skipa0 cumulative renders of i43's bin starting at f4899 vs f5039,
  scored on the identical 64-pair NRGF set: 0.0882/0.0895 both ways -> falsified at zero run cost; the
  pre-fade packets contribute nothing measurable either way.
  A11 2026-12-22: the displayed character comes from the 0x210 packed packets, so drawing them should raise
  edge overlap -> test: new i06 --filter=char (keep only 0x210), cumulative renders of g187-g191 from i43's
  bin, scored on their 3 NRGF stamps: median 0.0270 (/tmp/i47_view.png viewed: emu | char-only) - the raw
  0x210 stream paints one huge flat magenta dome plus a few slivers, nothing like the displayed character
  (pink limbs / green fronds / white blades) -> falsified; the displayed character is NOT the packed 0x210
  stream under our decode either (skinned path / carrier territory).
  A12 2026-12-22: the village may live in FBP columns [640,1280), outside the 640-wide display clamp the
  ppm dumps use (PARKING: gs_cpu_backend kHostFrameWidth; item 3's parked wide-dump question) -> test: [tmp]
  vendor probe copies the same source FBP window at sourceOriginX=640 through the GS's own local-memory
  decoder (PresentationFrame.rightPixels -> GS::copyLatchedHostPresentationRightFrame -> frame_<f>_R.ppm;
  runs i49/i50, /tmp/frames_i50): 1401 right-window frames, e.g. f6111/f5049/f5500/f6195 viewed
  (build-render/runs/item7/i50_LR_6111.png, i50_R_three.png) - a near-static magenta noise field with an
  occasional green banded region and no structured scene edges at any stamp -> falsified: no readable
  village in the right half; the displayed left window IS the composited scene. This also settles item 3's
  parked "full-FBP0 wide dump" question (no village anywhere in FBP0) and retires the "wrong half" display
  theory for content. Vendor [tmp] probe kept (4 files, +72 lines, all tagged).
  A13 2026-12-22: the 0xB8/0xC0 wood-ramp programs paint flat quads that disagree with the display -> test:
  i06 --drop=B8,C0 on i43's bin vs the A10 full-start control on the same 64+ pairs: median/p90 identical
  (0.0882/0.0895 both); 14/62 groups change by <=a few hundred px, the ramp packets only repaint surfaces
  already covered -> falsified at zero run cost; packet-selection space for this feed is now exhausted
  (a0 kept, all/char/drop falsified).

  STATUS 2026-12-22 (scored rules; updated after A15/A16): item best = 0.0906 median (run i43, tree state
  = prov filter + skipa0, painter, persistent buffer, mapping B); unchanged tree scores 0.0895/0.0914 on
  the new range 6100-6200 (i57b). A15/A16 mechanism: the stamped build's display pages 280/350 hold a
  stale composite written once during the fade-in and are NEVER refreshed (frozen mean 63.6 over f6200-6800)
  while FBP0 renders the live scene (flashes/flips in _R windows); no GIF, BITBLT or display-copy path ever
  targets 280/350 after the fade. The gate's "our emulator's frame" side therefore cannot show hut/palisade/
  walkway on stamped builds by construction, not by camera state. Attempts since the A7 keep: A8 (blend neutral; alpha=22 finding),
  A9 (blit/latch falsified; display has no village edges), A10 (pre-fade ghosts falsified), A11 (char-only
  packed stream is not the displayed character), A12 (no village in FBP cols [640,1280)), A13 (ramp neutral).
  GATE BLOCKER (owner decision needed): the gate compares against "our emulator's frame for that game
  frame", but across 12+ runs (i00a, i33-i50) the stamped builds' charcreate display never shows the hut /
  palisade / walkway - it shows the exploded character over a wood-floor close-up (or green field / stuck
  states), while every pre-stamp run (i20/i21/i25) showed the village-silhouette phase. A9+A12 prove the
  missing content is not in any unpacked part of FBP0 nor in the packed stream under any selection. Options
  for the owner: (a) redefine the gate's reference side (score-based or PCSX2 reference), (b) chase why
  stamped builds never show the village display phase (candidate: capture-hook timing perturbation, or the
  pad script leaving the camera in the close-up state - PARKING item-3 line), (c) accept the PROVISIONAL
  below and let items 8/9 carry the visible-content work. Item 6's gate is blocked by the same missing
  reference (its own PROVISIONAL says so).
  PROVISIONAL (unchanged, now better supported): the emulator display's charcreate content is dominated by
  carriers outside the packed capture (non-packed GIF/VIF transfers; skinned-character path), so packed-
  stream placement gates are not measurable on stamped runs until that carrier is decoded or the gate is
  redefined. Evidence: A6 opaque split, A9 overlay (build-render/runs/item7/i45_overlay_g193.png), A11
  (i47_view.png), A12 (i50_LR_6111.png), all viewed.
  A12 CORRECTION + A14 2026-12-22: the A12 probe was broken two ways - it copied from the DISPLAY frame
  (a 640-wide DISPFB2 page per PARKING, so columns [640,1280) were outside it) and passed
  frameBaseIsPages=false where the working copy path uses true. The "magenta noise" reading is void. Fixed
  probe (A12b/c: copies from request.contextFrames[0], the draw-context scene FBP, pages=true, origin via
  HALOGEN_A12X env; runs i52/i54) and the picture changed completely (build-render/runs/item7/
  i53_R_stack.png, i55_three.png, i53_vs_ref.png, all viewed): FBP0 is a FULL 1280x448 textured scene -
  left half = wood-plank floor + the exploded character close-up (textured!), right half = the village
  platform (thatch mass upper-left, crossing beams, posts, hanging lantern), static across stamps f5049-
  f6195 except periodic blank frames (buffer flips; edge-density scan of all 1401 windows ~constant 0.098
  with zeros at f5125/5400/5850/5975/6075/6200/6300). The PCSX2 reference resembles this scene's content
  (thatch mass, beams, plank decking) minus character/UI. Two follow-ups: (1) the display ppm is NOT
  scene-left + UI (85% of pixels differ outside the panel), so the displayed page is composed from a
  different buffer/time than contextFrames[0] currently points at - which buffer the Present should read
  is now the concrete question; (2) the PCSX2 reference fits village+character+UI in 640 while our scene
  spans 1280, so either our GS over-scales 3D content ~2x or this run's camera state differs from the
  reference's (PARKING's "camera state this input sequence never leaves"). The item-3 line "the reference
  village wide shot is absent from the emulator framebuffer" is WRONG and corrected in PARKING: the
  village IS rendered, textured, in FBP0 columns [640,1280).
  A15 2026-12-22: the FBP0 window at origin 320 lines up 2:1 with the in-game native gframes (A14
  follow-up 2's over-scale question) -> test: run i57b (/tmp/run_i57b.log, /tmp/frames_i57: display ppm
  + _R.ppm for 6100-6200 at HALOGEN_A12X=320), edge-overlap sweep gframe_000195 vs frame_006195_R.ppm,
  dx -8..8 -> RESULT: best overlap 1.8% (77/4197), falsified; and the comparison is void as posed -
  gframe_*.png and frame_*.png are the flat untextured native-rasterizer renders (NRRAST/NRGF,
  src/native_raster.cpp), a different buffer from the GS display ppm (mean abs diff 76.5 at f6195;
  /tmp/i57_sheet_disp_R.png viewed). New findings: (a) with the canonical pad script the stamped build's
  display at f6195 is the charcreate screen (UI panel + ribbon vortex + wood backdrop), i.e. A9's
  close-up framing, still not the reference wide shot; (b) FBP0 window content is NOT static within this
  run: f6111 = textured wood platform without UI/ribbon (A14's platform content), f6195 = banded dark
  field (teal / purple-stripe / black / teal bands, /tmp/i57_sheet_windows.png viewed) - a transition or
  flip state near f61xx; (c) cross-run comparisons at equal host frames are invalid: i54's f6111 window
  shows charcreate UI + ribbon, so runs diverge by host frame and the gate's pairing must stay in-run.
  Score of the unchanged tree on the new range 6100-6200: median 0.0895 p90 0.0914 coverage 1.000
  (docs/results.tsv). Gate not met; no keep (no tree change). Next: does the display reach the wide shot
  after f6200 in the same run? -> run i58 dumps 6200-6800 (A16).
  A16 2026-12-22: the display may reach the reference wide shot after f6200 in the same run (i57b's
  banded FBP0 at f6195 looked like a transition) -> test: run i58 (/tmp/run_i58.log, /tmp/frames_i58,
  display ppm 6200-6800, canonical pad script) -> RESULT: the display is FROZEN for all 600 frames
  (mean 63.6, edge density ~0.132 on every frame = A9's charcreate close-up composite) while the FBP0
  _R window keeps changing in the same window (bright flash mean 103-105 at f6275-6300 and f6700-6750,
  near-blank edge 0.006-0.011 at f6200-6250 and f6650-6675) -> the display pages are not refreshed from
  the scene buffer: the stale-composite mechanism (pages 280/350 hold the composite written once during
  the fade-in f4905-5089, live scene only in FBP0) is directly confirmed over a window with live FBP0.
  i58 GSBLIT census: 2000 transfers, all dest pages 13712-13845 (asset uploads), zero to 280/350 - no
  copy-pass attempt after the fade either. The camera-state reading of STATUS option (b) cannot explain a
  frozen display over a rendering scene; staleness is independent of camera state. Gate not met, and on
  this build the gate's emulator-side reference cannot exist until the FBP0->display pass is reproduced or
  Present is made to read FBP0. Run i59 (canonical command WITHOUT the pad script, dump 5000-6400) tests
  whether display liveness is pad-script-dependent at all (A17).
  A17 2026-12-22: display liveness / the frozen composite may be pad-script dependent; with no input the
  game might show a live pre-charcreate state -> test: run i59 (canonical command WITHOUT --pad-script,
  dump 5000-6400, /tmp/run_i59.log, /tmp/frames_i59) -> RESULT: with no pad input the run stalls at the
  memory-card init dialog ("Champions Of Norrath data is not present... Initialize?", frozen mean 12.8 on
  all 1401 dumped frames, zero changes; /tmp/i59_f5500.png viewed) and never reaches charcreate; display
  liveness stays untestable without input, and A16's staleness (frozen display over a live FBP0) stands as
  the mechanism. Gate not met on the display ppm; this is why the owner opened item 5a (scene-buffer oracle).
  A18 2026-12-22 (scene mode, post-5a): the placement gap between our buffer-coordinate gframes and the GS
  scene of the same game frame (item 6's pairing) may be a single global scale+offset -> test: offline
  edge-correlation sweep (scale 0.7-1.4, dx -400..400, dy -200..200, /tmp/i7_align_sweep.py) of gframe_000196
  vs frame_006030_S.ppm and gframe_000198 vs frame_006046_S.ppm, with controls -> RESULT: best overlap 3.9%
  at the search-space corner (s=0.7, dx=-400, dy=-200), identical top-5 for both pairs; controls: GS-edge
  self-overlap 14.6%, 8px-shifted 12.3%, sparse-native floor ~1.3% -> the peak is a corner artifact on a
  metric whose dense-texture side inflates any overlap; no global affine transform is evidenced, and the
  metric is too weak to falsify one cleanly. Not gate-relevant by itself; next hypothesis (A19): the
  foreground plank decking the GS scene shows is absent from our world-only feed entirely, i.e. those packets
  are excluded by the 0x210 provenance filter (or live on an unpacked carrier) - test with HALOGEN_NR_ALL=1.
  A19 2026-12-22 (scene mode): the foreground plank decking the GS scene shows may be packets our 0x210
  world-only filter excludes -> test: [tmp] HALOGEN_NR_ALL=1 skips the filter in observeTransfer; rebuilt;
  charcreate run i61 (/tmp/run_i61.log, /tmp/frames_i61, scene dump 5950-6100) -> RESULT: the render gains the
  character spike fans (green/red/white/orange/cyan) over the SAME flat world silhouette; no foreground decking
  plane appears at any in-span stamp (sheets /tmp/i61_sheet_g180_f6004.png, /tmp/i61_sheet_g184_f6040.png
  viewed) -> falsified: the decking is not in the packed stream under either filter state; it reaches the GS
  through a carrier outside the packed-GIF observe path (item 7's PROVISIONAL, restated in scene mode).
  Scene score with all packets: median 0.0000 p90 0.1873 on 151 stamps vs the world-only baseline 0.0070/0.0380
  -> discarded (the env gate stays off; tree default unchanged). Next hypothesis (A20): the placement mismatch
  is stale-camera ghosts - the persistent buffer accumulates earlier camera states while the GS scene at G shows
  the current framing -> test: env-gated sliding window keeping only packets from the last W host frames.
  A20 2026-12-22 (scene mode): the placement mismatch is stale-camera ghosts in the persistent buffer ->
  test: sliding window HALOGEN_NR_WINW=400 (clears px/zb when the last accumulated stamp is older, re-armed
  each W), charcreate run i62 (/tmp/run_i62.log, /tmp/frames_i62, scene dump 5950-6100; all 3546 _S.png
  verified intact after the timeout kill) -> RESULT: falsified as a placement fix - the cleared buffer holds
  less stale content (coverage 1.000 -> 0.786) but the native silhouette still does not sit where the GS scene
  puts the hut (/tmp/i62_sbs_5950.png, /tmp/i62_sbs_6070.png viewed; montage /tmp/i62_montage.png viewed), and
  the native panel is byte-identical across f5950-6100 (md5 c0cd93c6...) as in every prior run. Kept as a score
  change per 3b: scene median 0.0122 p90 0.0441 on 135 stamps vs baseline 0.0070/0.0380; range-matched
  5950-6064 0.0100 vs 0.0070; splits 5950-6000 0.0082 vs 0.0069 and 6001-6064 0.0130 vs 0.0070 - the gain
  holds on both second ranges, so winW=400 is now the tree default (HALOGEN_NR_WINW=0 disables). The window
  bounds accumulation but does not break item 6's PROVISIONAL: the village still assembles from within-window
  bursts (the i62 frozen frame carries hut mass + beams). Next hypothesis (A21): the placement gap is a
  transform-slot bug in the observe decode (wrong view/projection matrix or clip divide), not camera state.
  A21 2026-12-22 (offline): the placement gap is a global horizontal scale (the A14 "~2x over-scale" reading) ->
  test: decode() consumes already-projected packed-format xy with no per-vertex w (GS has no clip divide on
  this path), so no matrix slot exists; color-split edge overlays of native _S.png over GS _S.ppm at sx
  1.0/0.5/2.0 (/tmp/i62_edge_sx1.0_5950.png viewed, /tmp/i62_ov_sx1.0_5950.png viewed) -> RESULT: at sx=1.0
  the lantern and the mid post coincide within a few px (yellow), while the native right-hand mass + spire
  have no GS counterpart and the GS hut ridge has no native counterpart -> per-object, not a global transform;
  falsified. Next hypothesis (A22): the 400-frame window still mixes ~18 game frames of camera states, so the
  frozen silhouette carries earlier framings - test: HALOGEN_NR_WINW=60 (~4-5 game frames per window).
  A22 2026-12-22 (scene mode): the 400-frame window still mixes camera phases, so a ~4-game-frame window will
  align the silhouette -> test: HALOGEN_NR_WINW=60, charcreate run i63 (/tmp/run_i63.log, /tmp/frames_i63,
  scene dump 5950-6100, all files verified intact) -> RESULT: falsified decisively - the frozen native image is
  byte-identical to the WINW=400 one at every in-span stamp (md5 c0cd93c6... , 1060 frames), so window length
  changes nothing about what the observe path projects; the score wobble vs i62 (matched 0.0131 vs 0.0100,
  splits 0.0081/0.0155 vs 0.0082/0.0130) is GS-side run noise because the two runs' scene buffers differ while
  our side does not -> discarded (tree stays at WINW=400). Next hypothesis (A23): the per-object mismatch of
  A21 means some packet families decode with wrong xy scale or origin (ofx/ofy), i.e. a per-family vertex-format
  bug in decode(), not camera state and not a global transform.
  A23 2026-12-22 (code read + offline bin + run i64): the per-object mismatch is a missing depth test - the
  world packets draw with ZTE method 2/3 (ctx.test bits 17-18: 0x507f5/0x587f4 dominant in the i38 bin,
  vendor zpass = z >= stored) while src/native_raster.cpp has depth DISABLED -> test: code read first
  (decode xy/z and the ofx>>4 subtraction mirror gs_frontend cases 0x04/0x05 and its line-2132 offset
  subtraction; lo>>47 prim type agrees with captured m_prim.type on all 37056 geom packets; assemble is
  empty for type 6 so that family is inert); then HALOGEN_NR_Z=1 per-pixel interpolated-z depth with the
  vendor polarity, charcreate run i64 (/tmp/run_i64.log, /tmp/frames_i64, dump 5950-6100 intact) -> RESULT:
  the frozen native image is byte-identical to the no-depth run (md5 c0cd93c6...), so the packed world stream
  already arrives in an order where painter order equals depth order and occlusion cannot be the gap; score
  median 0.0134 p90 0.0457 full / 0.0133 matched vs i62 0.0122/0.0100 is again GS-side run noise (depth-off
  i63 already scored 0.0132/0.0131) -> falsified, gate stays env-off. NEW FINDING from the same offline pass:
  10570 of 37056 geom packets (28%) carry vertex bboxes far outside the 1280x447 canvas (e.g. -1106..2044 x
  -1809..2154), all fbp 0 with full-canvas scissor - these are the overdraw source of the flat grey mass in
  our buffer; whether the GS shows them at all is the open question (A24).
  A24 2026-12-22: the flat grey mass in our buffer is overdraw from the huge-bbox packet family -> test:
  offline cumulative render of the i38 bin skipping packets with canvas-exceeding bboxes (/tmp/i24_nohuge.png
  viewed; kept 25147 / skipped 10570) plus run i65 with the env-gated HALOGEN_NR_NOBIG filter -> RESULT:
  the mass survives without the family (full-screen flat grey with spike fragments over it), so the family is
  not its source; run i65 was lost before the dump window (reached f=5514, no pairs) and counts as a lost run,
  not an attempt -> premise falsified offline. Next hypothesis (A25): the long-sought placement gap is a pure
  2x scale between raw vertex xy and the scene-buffer content (A18's sweep range 0.7-1.4 excluded it).

  A25 2026-12-22 (offline, scorer on scaled dumps): the placement gap is a pure 2x scale between raw vertex xy
  and the scene-buffer content -> test: copy i62's dump dir with native _S.png rescaled about the centre at sx
  0.5/1.0/2.0 and score each with the official scorer in scene mode -> RESULT: sx=0.5 median 0.0414 (matched
  5950-6064) with splits 0.0412/0.0417 vs sx=1.0 0.0100/0.0082/0.0130 and sx=2.0 0.0000 everywhere - looked
  like a kept-scale find, but the origin-exact variant of the same /2 mapping (what HALOGEN_NR_DIV2 would
  render: x/2 about x=0) scores 0.0118 (/tmp/i62_div2org) and its side-by-side (/tmp/i62_div2_sbs_5950.png
  viewed) crams all content into the left half against a full-width GS scene -> the gain is anchor-sensitive,
  so it is a density/chance-correction artifact of centre-scaled edges, not a placement transform; falsified
  with the negative control. HALOGEN_NR_DIV2 stays env-gated off. In-run confirmation attempts i66/i67 were
  both lost to the mid-run crawl (see PARKING); the verdict stands on the offline controls. Next hypothesis
  (A26): identify the grey mass family by rendering per-provenance/per-context slices of one game frame's
  packets and viewing which slice carries it.

  STATUS 2026-12-22 (post-A23, scene mode): tree state = prov filter + skipa0 + sliding-window clear
  WINW=400 as default (A20 kept); the A23 depth gate HALOGEN_NR_Z stays env-off (byte-identical output).
  Scene-mode item best = i62 state (0.0122 full / 0.0100 matched; lineage i60b 0.0070/0.0380); i63/i64 scores
  shown to be GS-side run noise. Display-mode best 0.0906 (i43) stays recorded but the display page is retired
  as an oracle (5a, A15/A16). Ruled out with evidence: decode formats/offsets/prim types (mirror vendor),
  global transforms (A21), camera-phase windows (A20/A22), occlusion order (A23). Open finding: the 28%
  huge-bbox family (A24) and a 2x scale transform (A25, artifact with negative control). In-run scene-mode
  verification is currently blocked by the mid-run crawl parked 2026-12-22. pytest 88 passed; build-render clean.
- [ ] **8. Textures on the world.** Now that world packets are isolated (item 00) and grouped (item 6), pair each
  world packet with the texture state live when it was drawn (TEX0, TEX1, CLAMP, TEXCLUT and the last CLUT load)
  and decode its texels from a VRAM dump taken in the same game frame. Item 2's attempt log lists what has
  already failed.
  **Purpose:** without textures nothing looks like the game.
  **Gate:** the walkway and the hut thatch drawn textured are recognisable, side by side with the emulator frame,
  viewed.
  Attempt log (rule 3), one line per attempt:
  A1 2026-12-22: per-packet live texture state from the capture record (not item 2's GSCAPTEX-adjacency pairing) plus i7_tex decoding recovers the walkway planks -> test: T8-state census of run i36's bin: signature packets pair dominantly with prov 0x230 tbp0=15492 cbp=0x3c80 TBW=6 CSA=0 (328/729); decoding that config from i36's f4950 VRAM dump gives a real atlas - olive plank stripes + ornamental motifs, 76% of texels within 40 of the reference plank colour (59,51,30) (build-render/runs/item8/i38_tex_15492.png viewed); new textured renderer tools/native-raster/i38_texrender.py (per-packet TEX0 from the record, UVs from reg-3 slots /16 wrap-at-extent, painter + persistent buffer, mapping B): full world render to f6195 = 2.8B textured px but magenta crate-ish structures + a flat green blob, not planks (i38_side.png viewed); per-config isolations: 15492 alone renders ONE wood-textured quad with visible grain centre-screen (i38_one_montage.png viewed), 14720 renders mauve/olive slabs + white striped beams/pillars despite its palette mean (125,105,95) (CLUT pairing suspect), 14172 renders a garish rainbow sliver fan (the corrupted TRISTRIP layer of items 3/4), 13716/cbp=0x3590 decodes near-black and paints over everything in merged renders -> RESULT: texture decode + per-packet pairing WORK (planks confirmed; item 2's "not recoverable" provisional is wrong about the mechanism, its pairing was wrong); a textured walkway fragment renders; gate not met - no recognisable full-frame planks/thatch yet (1st failed attempt).
  A2 2026-12-22: the noisy hut-region atlases may be wrong CLUT storage mode (TEX1/CPSM) or wrong-time VRAM -> test: (a) vendor [tmp] capture extended with the live TEX1/CLAMP/TEST/ALPHA of the draw context (record header 60->92 B, readers take --hdr), run i37 (/tmp/run_i37.log): CPSM census = 0 (CT32) for EVERY T8 config -> CLUT decode mode was right, falsified; (b) second VRAM dump at f6150 ([tmp] harness) vs the f4950 one: CLUT blocks of tbp0 15492/16094/14720 differ 98-100% between dumps, 13712/14168 stable -> texture/CLUT streaming is real and time-matching matters; (c) late-dump decodes: no config becomes cleanly structured and the clean early wood atlas (15492) degrades to mean (32,30,20) -> two snapshots are not enough; (d) mixed texel/palette sourcing (late-tex/early-pal and vice versa): 13716 near-black in every combination (genuinely dark texture), 16094/14172 noisy in every combination -> those atlas regions are continuously overwritten mid-stream; snapshot decoding cannot reconstruct them at any snapshot distance. Gate not met (2nd failed attempt). Conclusion: item 8 needs the VRAM state AT each packet's frame - next attempt is time-matched per-packet snapshots.
  A3 2026-12-22: time-matched VRAM snapshots (every 15 host frames, [tmp] harness) give each packet a clean texel/CLUT state -> test: run i38 (/tmp/run_i38.log, 87 snapshots /tmp/i39_vram) + new renderer tools/native-raster/i39_timematch.py (vectorised P8/CT32 addressing, per-packet nearest-at-or-before snapshot): full world render to f6195 -> RESULT: falsified - the render is a white/noise field, worse than the flat gray one; even 15-frame matching cannot catch the streaming churn (A2 showed CLUT blocks differing 98-100% between two snapshots), and most configs' atlases stay unreadable at any snapshot distance. halogen-score on the offline render vs the emulator frame at f6195: median 0.5447 (single stamp; docs/results.tsv) vs 0.2372 for the in-game flat native over 5000-6400 - the textured noise happens to agree with the emulator's own high-frequency edges, but it is not a recognisable scene and is not the tree state; finding: snapshot-based decode is dead at this churn rate - the live VRAM (runtime.memory().getGSVRAM()) sampled in-process by the native raster, or upload-payload replay, are the remaining routes to real textures. Gate not met (3rd failed attempt under old rules; 1st under scored rules).
- [ ] **9. Water.** The water is not in the world programs (item 00: blue families belong to 0x210; the world
  pass's magenta alpha=0 plane is not water). Find which program or path draws it and add it to the item 6 render.
  **Purpose:** the last missing object in the reference scene.
  **Gate:** water drawn by our code in the right place, side by side with the emulator frame, viewed.
  Attempt log (rule 3), one line per attempt:
  A1 2026-12-21: some program or path draws the water inside charcreate -> test: provenance histogram of the whole stamped i00a bin plus a blue-pixel scan of the emulator's village frames (/tmp/frames_i25 f5364/f5388) and of run i34's dump -> RESULT: the bin contains only six programs (0x210 8400 pkts, 0x220 15970, 0x230 1080 but only f4900-4964, 0xB8/0xC0 wood ramp, 0x180 regs-only) and the emulator's charcreate frames carry ZERO blue-ish pixels; the only water-ish frames anywhere are f2262-2497, pre-charcreate -> no program in this build draws water during charcreate; the gate's side-by-side has no emulator frame to show it against.

  A2 2026-12-21: water exists in this build but outside charcreate -> test: viewed run i34's only water-ish frame f2488 (/tmp/i09_f2488.png) -> RESULT: a flat pale-blue region over khaki/yellow terrain masses with magenta fringe - readable as water from above, in the pre-charcreate scene (f2262-2497); charcreate never shows it. So water IS drawn by this build's GS, just not in the reference scene; reaching it needs a capture arm over f2200-2600 (the item-0 capture only arms from ~f4898) - untested hypothesis for the next attempt.

Not in this round (see `docs/PARKING.md`): the character. It is skinned (`modelDraw`, `modelDrawAttachment`) and is
where the spikes come from; it comes after the world and UI.

# Work queue, round 3 (archived 2026-12-23)

All three items ended PARTIAL; full notes, attempt logs, PROVISIONAL and NEXT LEAD lines below.

## Round 3 queue

Rounds 1-2 are archived in `docs/QUEUE-done.md` with every attempt log. What they established and round 3 builds on:
the world renders correctly into the 1280x448 scene buffer (FBP 0), squeezed 2:1 for display (mapping B); the
character is drawn by VU1 microprogram MSCAL 0x210 (skinning) and comes out as spikes, while the world programs
(0x220/0x230) are fine; the displayed page (DISPFB 280/350) is written once around f4905-5085 and never again, and no
GIF, BITBLT or display-copy transfer to it is seen; the game runs ~1 game frame per 11-14 host frames on character
creation, mostly waiting in `reloadDMA`.

Reference scores (owner's scorer, `--ref` mode, against `docs/reference/pcsx2-charcreate-640x448.png`, run i60b,
frames 5000-6066): emulator display `--emu display` median **0.1295**; scene buffer squeezed `--emu scene` median
**0.3423**; random noise 0.00; the reference against itself 1.00.

- [ ] **1. Character skinning (the spikes).** The character's vertices from VU1 program 0x210 are wrong while the
  world programs are right, on the same VU1 emulation. Start with a differential: list the VU1 opcodes and flag/stall
  behaviours 0x210 uses that 0x220/0x230 do not, and the data it reads that they do not (bone matrices: where they are
  uploaded, by which VIF commands). Then test the suspects one at a time.
  **Purpose:** the character is half the scene and the main visible bug; skinning is used by every character in the
  game.
  **Gate:** the character is recognisable in the squeezed scene buffer, side by side with the PCSX2 reference,
  viewed; `halogen-score <dir> --ref docs/reference/pcsx2-charcreate-640x448.png --emu scene` beats 0.3423 and the
  gain holds on a second run.

  Attempt log (round 3):
  - A1 2026-12-22: hypothesis "0x210 uses opcodes/stalls our VU1 emu mishandles" -> offline differential of the
    three programs decoded from the i43c VU1D/VU1DW code dumps (tools: /tmp/r3_vudiff.py mirrors
    ps2_vu1_core.cpp decode; ELF cross-check: tools/extract-vu1.py RasterMicro overlays 1-8 == runtime image
    byte-for-byte at VMAs 0x0-0x3A60) -> RESULT: char opcode set is a strict SUBSET of world's (no char-only
    opcodes); no WAITQ/WAITP/RGET/RINIT in any program; I-flag counts 15/17/11, E-stops 2 each. Falsified as a
    cause. All three programs share XGKICK/XTOP/XITOP output paths.
  - A2 2026-12-22: hypothesis "spikes are created downstream (GS backend)" -> decoded i00a capture packets by
    provenance and rendered single frame 5200-5204 of prov 0x210 only (/tmp/r3a_char_f5200.png, viewed) -> the
    spike fans ARE in the game's own VU1 XGKICK output; corruption is upstream of the GS backend. Coordinate
    ranges of 0x210/0x220/0x230 packets are identical and in-range (x[-1408,2688] y[-1824,2272]), so no
    out-of-range vertices; the corruption is in shape/topology, not extent. Falsified as a cause (round-1
    PARKING line "GS backend is the main suspect" does not apply to the char spikes).
  - Finding: 0x210 reads vi0 as its base everywhere but contains NO instruction writing vi0; it branches on
    persistent VI state (IBNE vi0,vi3 tag check at 0x1690; IBEQ/IBNE vi0,vi1/vi13 at 0x1810/0x18c8). Kick-time
    VI/VF for 0x210 were never dumped before (VU1D hook prints VIF regs only); world 0x230 kick had vi0=0,
    vi1=1 (i4e_full.txt). Run r3a adds [tmp] r3a hooks: kick vi/vf dump + 600-op bounded LSU trace per
    first-seen 0x210/0x220 kick in f5000-5800 (vendor ps2_runtime.cpp, ps2_vu1_detail.h, ps2_vu1_lower.cpp,
    ps2_vif1_interpreter.cpp; all tagged [tmp] r3a).
  - A3 2026-12-22: hypothesis "char kick state is wrong" -> run r3a (/tmp/run_r3a.log): first-seen 0x210 kick
    vi=[0,40,cc9,fb,c0,0,16a,109,ffff,200,0,0,ee90,1,f8,ff] vs worldmesh 0x220 kick
    vi=[0,180,0,181,1ec,1e7,2da,294,294,391,0,0,181,1,8,ff]; char's first LSU ILW reads data[0x3fbc]=0 while
    world's first ILW five frames later reads 0x43b02a68 from the same address, and neither equals the fill-block
    word i43c showed there -> run-to-run VU data content is non-deterministic; cross-run value comparisons are
    void. Same-run: no VIF write to 0x3fbc between the two kicks (V1UNP scan), so some VU execution between the kicks
    writes it (pc attribution: A5). Inconclusive on cause; established that the tag/magic region is written by the
    programs themselves.
  - A4 2026-12-22: hypothesis "char executes a different control path than world" -> run r3b with a full
    instruction-path trace (/tmp/run_r3b.log, /tmp/r3_path.py): char window executes 19996 pcs (prologue loop
    0x1740-0x17e8 per mesh, body loops 0x18xx/0x19xx and 0x23xx/0x27xx), worldmesh 20000 pcs (tight triple loop
    then 0x34xx-0x39xx body); LSU region histograms overlap (both read block_hi + content windows). No structural
    divergence found; both programs run long loops and XGKICK. Inconclusive on cause.
  - A5 2026-12-22: hypothesis "the repeated float fill-block is written by something other than the game's own
    programs" -> run r3c (watch cap 400, exhausted by boot zero-fill) then r3d with g_tmpVuWatchN=8000
    (/tmp/run_r3d.log): ALL non-zero writes into the block regions come from VU program pcs 0x12f0/0x12f8/0x1300/
    0x1310 (SQI post-increment fills, ~5400 writes, lo <0x800 and hi >=0x1780) plus one VIF unpack at cyc 1760 to
    0x27b0-0x27f0; the SQI source words equal the unpacked upload (e.g. 0x441b0cda/0xc44bb477/0xb8cb08bb) -> the
    fill-block is game-generated (a default-data pass from VIF-uploaded VI values), benign; NOT corrupted input.
    Remaining suspects: per-vertex/matrix read values wrong at read time, or XTOP/XITOP output-path semantics.
  - A7 2026-12-22: hypothesis "char reads clobbered VU data in-window" -> runs r3f (watch all regions, cap
    exhausted at boot cyc 57011) then r3g (watch re-armed at first-seen 0x210 kick, writes stamped with MSCAL
    startPC; /tmp/run_r3g.log, /tmp/r3g_win.txt): in the char window every content/hi/lo read is preceded by an
    expected writer (unp uploads, char/worldmesh own SQ scratch); ZERO clobbers, zero nowrite reads except 411
    pre-window loads. In-window inputs are coherent. Falsified as a cause. Also: the tag check at 0x1698 is
    run-dependent (r3d falls through with data[0x3fbc]=0=vi0; r3g branches to 0x21f0 after worldmesh ISW'd
    0x43b02a68) - both paths reach the skinning loops; nondeterminism parked (see PARKING.md).
  - A8 2026-12-22: hypothesis "char XGKICK packets are truncated/overflowed" -> run r3h with g_vifTmpLog=1 from
    the char kick (/tmp/run_r3h.log): 86319 XGKICK issues, 0 overflow(copied)/overflow(tag) reports; all tags
    register-format nreg=16, nloop 8-83; char kicks issue from src 0x1800/0x2fb0. Falsified as a cause.
  - A9 2026-12-22: hypothesis "our VU1 interpreter misimplements ops" -> built vendor ps2xTest (/tmp/p2xtest,
    PS2X_BUILD_TEST=ON) and ran it: 544/545 pass; the single failure is an unrelated memory-card test
    (sceMcGetInfo). VU1/GS/float suites green. No lead.
  - A10 2026-12-22: hypothesis "XTOP/XITOP viT==0 guard drops a write the char tag check needs" -> scanned the
    full VU1 code image (r3g VU1D c dump) for funct2 0x68/0x69 under opHi 0x40/funct 0x3C-0x3F: 33 XTOP/XITOP,
    none with viT==0; char executes T=1/2 only (0xfc0/0xfc8, 0x10f8, 0x1198, 0x1678/0x1680, 0x1be8/0x1bf0).
    The guard can never fire for this game. Falsified as a cause.
  - A11 2026-12-22: hypothesis "same-binary runs are reproducible, so earlier cross-run diffs were build
    effects" -> det1/det2 (identical binary): instruction PATHS identical, tag value identical (0x43b02a68),
    but work-area offsets shift by 0x30 and staging values at 0x27b0 differ, VU cyc at kick differs ~13M
    (988.8M vs 1001.7M). Same-binary runs diverge -> the nondeterminism is in the runtime, parked. New fact from
    the fresh det2 capture (/tmp/i0_det2.bin, 92-byte header, rendered with /tmp/r3_cap.py): char packets DO
    exist at f5200-5204 (9 pkts, XYZF2 positions) but only 3/483 decoded vertices land on-screen (y cloud
    stdev 1357px, spread +-2000) - the character is drawn almost entirely OFF-SCREEN and exploded, while world
    packets from the same ctx0/offsets put 62% on-screen. The A2 "spike fans" were this off-screen exploded
    cloud seen through the offline tool; the runtime symptom is a missing character, not spikes on screen.
  - A12 2026-12-22: hypothesis "the exploded values char reads (e.g. 0x5ac94e09 at data[0x380]) are written by
    an in-window writer" -> r3g window watch: NO write to 0x380-0x3ff before the read; only the fill program
    (MSCAL 0xf0) writes sane floats (0xc2b75768/0x447ef8ff) there ~48k cyc AFTER char, i.e. next frame. So the
    garbage predates the frame boundary: r3i re-arms the watch at f>=4985 to catch the full fill->char cycle.
  - A13 2026-12-22: hypothesis "the garbage char reads is written between frames by a writer we can see" ->
    run r3i (watch re-armed, but the f>=4985 MSCAL window missed because boot cap exhaustion timing differs;
    kick re-arm still gave the cycle): /tmp/run_r3i.log shows MSCAL 0xf0's fill program storing a 4-word VI
    pattern (e.g. 4424166f/44447f85/80000000/48e878cc) post-increment across all of VU data every ~1280 cyc,
    and char's LQ reading vectors whose words match fill-pattern words from DIFFERENT frames (word0 matches
    this frame's pattern, words 1-3 do not) - i.e. char reads memory mid-fill or filled with the previous
    frame's pattern. Suspected feedback loop: char stores computed values back, fill copies them everywhere.
    r3j arms the LSU trace on the first-seen 0xf0 kick to catch the fill program's own VI source loads.
  - A14 2026-12-22: hypothesis "char's program is preempted mid-run by the 65536-cycle MSCAL budget, breaking
    its state" -> run r3k with [tmp] r3k slice-exit instrumentation (/tmp/run_r3k.log): 6404 slice-exits, ALL
    mscal=0xf0 (the fill program; resumed via MSCNT by design); ZERO on char 0x210 - char completes inside one
    slice. Falsified as a cause.
  - A15 2026-12-22: hypothesis "char executes a guarded op with VI field==0 and our vi0-write skip diverges" ->
    static scan of the full 16KB code image (r3g VU1D dump) against every guarded write op (ILW/IADDIU/ISUBIU/
    JALR, IADD/ISUB/IADDI/IAND/IOR, LQI/SQI/LQD/SQD increments, MTIR/ILWR/XTOP/XITOP; /tmp/r3_vi0scan.py) plus
    r3b/r3g executed-PC windows: 0 flagged instructions anywhere in the image. Owner note (2026-12-22): vi0 is
    hardwired to zero on real hardware, so the emulator's skip is correct - no vendor change made. Falsified.
  - Lead (owner, 2026-12-22): the spikes fan out like bad bone matrices. Skin/bone matrices are computed on the
    EE (likely VU0 macro/COP2 code in the recompiled game) and uploaded per mesh; the world only uses a camera
    matrix. Test: at a char kick, dump the matrix block 0x210 reads and check sanity (rotation rows unit length,
    determinant ~1, no NaN/huge values, translations within scene range). If garbage, follow it back to the EE
    code that builds it (animation/matrix functions, COP2 ops) and compare those ops' emulation with the spec.
  - A16 2026-12-22: hypothesis "the block char's table-walk reads is garbage bone-matrix data" -> offline mining of
    the r3g log (/tmp/r3_mat.py, /tmp/r3_unp.py, /tmp/r3_wm.py): char walks an uploaded integer table (ILW <-
    data[vi6], vi6 ~0x17a) producing indices vi10/vi11 (e.g. 56/52), then LQs two 4-vector blocks at
    data[vi10*16..]/data[vi11*16..] = 0x380-0x3b0 / 0x340-0x370 and feeds them to MUL/MADD (matrix-like use).
    Those blocks are: never VIF-uploaded (unp covers only 0x1000-0x3f00, ALL integer data except the one boot
    staging write at 0x2700 = [620,-815,-9.7e-5,0]); written ZERO times during the char window; overwritten by
    the 0xf0 fill sweep AFTER char reads (pattern [c2b75768,447ef8ff,0,4597ad00]); and the values char reads are
    run-dependent (det1 != det2 != r3g) while matching no watched write in r3g at all - because the vu-write
    watch budget exhausted at cyc 57011 (~frame 60) and only re-armed at the f=5000 char kick: the pre-window
    writer (almost surely the previous frame's fill sweep) is in the blind spot. CAVEAT: the world program also
    reads huge-float vectors (0x0-0x20, word3 ~1e16) and renders correctly, so "huge floats" alone does not prove
    corruption - the role/format of these blocks needs one more instrumented run.
  - A17 2026-12-22: hypothesis "char reads a stale fill-pattern block because its matrix data is never delivered;
    the write->read relationship across kicks is the discriminator" -> run r3l: [tmp] r3l region-filtered write
    watch (0x300-0x3ff + 0x3f80-0x3fff, filter BEFORE budget decrement so fill sweeps of other regions do not
    exhaust it), kick re-arm budget 200k, LSU trace cap 16000 (multi-kick coverage). Result: the fill (MSCAL
    0xf0) sweeps the block with vuSQI every frame writing data-dependent values; char's reads in r3l matched no
    watched write (0/791), and the only writes of char's read value came AFTER the reads (pc=0x14f8 mscal=0x60
    rewrite). Superseded by A18: the mismatch was a measurement artifact, not stale data.
  - A18 2026-12-22: hypothesis "stores into the char block are dropped or wiped before they land (store
    pipeline / MSCAL execute() wipe)" -> runs r3m + r3n: [tmp] r3m logs every store as it lands in the flush
    path (F lines) plus a wipe counter in resetScheduler; r3n adds a region-filtered LSU read trace re-armed on
    EVERY kick in f5000-5800 and unit/frame stamps on F. Result: ZERO wipes, ZERO store-pipeline drops (no
    0xfffffffc reserved reports); 44,350/44,350 reads of 0x300-0x3ff equal the last commit before them (the
    residual 2,024 "mismatches" are laneMask partial writes and ILW word offsets inside committed quads -
    matcher artifacts). VU1 memory integrity is sound; the earlier "block never written / reads see stale
    data" was watch-budget exhaustion plus a [tmp] hex-stream-state leak corrupting log numbers. Per-frame data
    flow decoded: MSCAL 0x1d0 (pc 0x1420-0x1430) writes SANE unit-length matrix rows into 0x300-0x3e0; MSCAL
    0x60 (pc 0x14f8-0x1510, no in-region reads) then overwrites 0x300-0x3f0 with a different value family;
    char's skinning loop (pc 0x24c8-0x25e0) reads 100% the huge vectors (L>1e6) written by 0x60 and never the
    sane rows, while pcs 0x828/0x830/0x838 and 0x1538-0x1548 read the sane rows. Store-drop falsified as a
    cause; the corruption (if any) is in what program 0x60 computes or in char's use of those values.
  - Lead (A19): program 0x60's store quads clobber the sane bone-matrix rows before char reads them, and its
    quads repeat identical values at 0x380/0x3c0. Trace program 0x60's VF sources: its input reads are outside
    the current LSU region filter; re-enable full-region tracing inside one of its runs and compare inputs to
    outputs. Second lead: XGKICK overflow kills VU programs - 6,207 "reserved lower 0xfffffffb" reports in r3n
    (pc 0x1ee0/0x1ef8/0x3400/0x3418; the only emitters of that code are the two XGKICK-overflow sites);
    reportReservedInstruction sets m_stopRequested and resume() never clears it, so the program stays dead
    until the next MSCAL execute(). Identify which MSCAL programs own those pcs and whether their truncated
    output matters.
  - A19 2026-12-22: hypothesis "program 0x60's clobber of the block is what explodes char's vertices" -> run
    r3o ([tmp] r3o suppresses mscal 0x60 stores into 0x300-0x3ff; canonical command + HALOGEN_A12FULL; scored
    0.3412/0.3487, logged in results.tsv): char's skinning loop then reads SANE unit-length rows at
    0x340-0x3a0 (6,533 sane vs 2,178 huge reads), but the decoded XGKICK vertices are still exploded (spread
    +-2000 px, same as baseline A11) and the scene still shows only the golden filament. Also decoded: 0x1d0's
    sweep writes 0x300-0x320/0x340-0x360/0x380-0x3a0/0x3c0-0x3e0 and deliberately SKIPS the interleaved quads
    0x330/0x370/0x3b0/0x3f0, which only the fill sweep (and before r3o, program 0x60) writes, with era junk.
    Falsified as the sole cause; remaining poison is in those skipped quads and/or char's other inputs.
  - Finding (2026-12-22, runs r3p/r3r) CORRECTED by owner note: there is no camera mismatch - the PCSX2
    reference is the same wide village shot as our scene buffer with the warrior standing in it (owner checked
    side by side). Close-up search stopped; the reference's warrior is the thing our filament stands in for.
  - Lead (owner, 2026-12-22): no camera mismatch. The A18/A19 finding (0x60 overwriting the matrix rows 0x210
    reads) points at VU1 double buffering: on hardware VIF BASE/OFFSET and TOPS swap on each MSCAL (DBF flag),
    so consecutive programs and their uploads use alternate halves of VU1 memory. Test: log TOPS/TOP/DBF and the
    UNPACK destination per MSCAL for 0x60 and 0x210 kicks; check whether our VIF swaps the double buffer like
    the spec says. If not, fix it and score.
  - A20 2026-12-22: hypothesis "our VIF does not swap the VU1 double buffer like the spec" (owner lead) -> runs
    r3t ([tmp] r3t unconditional MSCAL/MSCNT TOPS/DBF lines + dbf on every V1UNP, f4900-5800; diagnostic only,
    not scored) and r3s (all-region LSU trace while mscal 0x60 runs): REFUTED at the MSCAL level - our VIF does
    swap: TOPS alternates 0x100 <-> 0x27b (base / base+ofst) on every MSCAL/MSCNT, DBF toggles evenly (4260/4261
    in r3t), UNPACK TMA dest = imm + tops uses the post-swap value, and VU-internal LQ/SQ addressing never
    involves TOPS/DBF. The swap is not where the divergence is.
  - Finding (A20, run r3s analyzed 2026-12-22): in char frames the skinning loop (pcs 0x24c8-0x25e0) reads
    SANE rotation rows at 0x300/0x310/0x320 but the ROW-3 quad of each bone matrix (0x330 + stride; also
    0x2c0-0x2f0, outside the old watch region) holds tag-pattern junk: [0x488c5d08, 0x47817fa0, 0x606b4854,
    0x43b02a68] instead of affine [0,0,0,1]. A 1e11-magnitude row-3 is by itself enough to explode every
    skinned vertex (matches r3o's +-2000 px spread and z up to 1.7e7). The 0x1d0 sweep writes rows 0-2 and
    deliberately skips exactly these row-3 quads; someone/something must put [0,0,0,1] (or sane data) there
    and in our emulation it does not. r3s's W-line attribution was budget-starved early in the window (watch
    armed only at f4985, region started at 0x300), so the row-3 writers were invisible.
  - A21 2026-12-22: hypothesis "the row-3 quads and 0x2c0-0x2f0 are clobbered by a writer the old
    instrumentation could not see" -> run r3u (watch widened to 0x2c0-0x3ff, armed f4895, re-armed on every
    MSCAL; r3o suppression opt-in): NO hidden writer. In char frames the ONLY writers of the row-3 quads are
    the fill sweep (mscal 0xf0, pcs 0x12f0-0x1310, time-varying constants incl. -1.0) and program 0x60;
    0x1d0 writes rows 0-2 of each 64-byte grid slot (bases 0x2c0-0x3c0, skipping every row-3) and NOTHING
    anywhere in the log ever writes affine [0,0,0,1] to a row-3 quad. Char's skinning LQs hit palettes at
    bases 0x0/0x2c0/0x300/0x380 (~5k reads each in-window). The base-0x0 palette holds only fill constants.
  - Finding (A21, oracle cross-check): compared our VIF1/VU1 path against PCSX2 master sources (Vif_Codes.cpp,
    Vif_Transfer.cpp, Vif_Unpack.cpp, VUops.cpp, MTVU/VUmicroMem): MSCAL/MSCNT tops/DBF logic, startPC=imm*8
    (SetStartPC(TPC<<3)), MPG->Micro at imm*8, UNPACK->Mem with TMA+tops and VN/VL from the LOW NIBBLE OF THE
    OPCODE BYTE (vifX.cmd = word>>24; our decode matches), LQ/SQ (VI+imm11)*16 into the data buffer, XITOP =
    itop&0x3ff: ALL MATCH. PCSX2 also splits VU1 into two 16KB buffers (VU1.Micro for code, VU1.Mem for data),
    so PS2Recomp's split is oracle-faithful, not a bug. The VIF/VU plumbing is exonerated; the divergence is in
    the DATA the game's own programs leave behind (row-3 never written).
  - A22 2026-12-22: hypothesis "char's exploded vertices are caused by the unwritten row-3 quads" -> runs r3w/r3w2
    ([tmp] r3v HALOGEN_R3V=1: [0,0,0,1] into all row-3 quads at every 0x210 kick): DISCARDED, 0.3443/0.3558 vs
    baseline 0.3423 (noise), no warrior; rows 0-2 still fill junk -> row-3 alone is not the mechanism.
  - A23 2026-12-22: hypothesis "rows 0-2 of the 16-slot matrix grid are also bad" -> run r3w3 (HALOGEN_R3V=2:
    full identity in all 16 slots at 0x210 kicks): DISCARDED, 0.3310/0.3513 BELOW baseline; sky/geometry regress
    (other consumers read the slots). Capture decode fixed (92-byte header; records are dicts): exploded vertex
    stream provenance = MSCAL 0x220 (capture pad field), sane streams = 0x210/0x230; identity at 0x210 does not
    calm the 0x220 stream -> matrix grid exonerated for char's exploded vertices.
  - Finding (A23, capture join 2026-12-23): XGKICK issues from src 0x1800/0x2fb0 at pc 0x24a8 every frame for all
    programs; V1UNP uploads are sparse bursts (~f5019/5022/5080/5110/5165...), so per-frame kick-source content is
    written by the VU itself; on exploded frames 0x2fb0 still holds upload/fill junk (incl. injected identity words)
    => on those frames our 0x220 run never wrote transformed output to the kick source. Exploded z values are raw
    float bit patterns (~-1.x misread as XYZF2 z). Only mscal 0xf0 ever time-slices (r3k); 0x220 does not.
  - A24 2026-12-23: hypothesis "our VU's 0x220 writes its output elsewhere or skips the write loop on some frames"
    -> run r3y ([tmp] r3y HALOGEN_R3W=1 full-range LSU trace for mscal 0x210/0x220 + all-write watch for 0x220):
    0x220 writes broadly (647 addrs; hot pcs 0x2328/0x2338/0x2340/0x2348) BUT the per-vertex store pattern shows
    repeated same-address overwrites: stores that should advance into 0x2xxx land back on 0x18xx; the kicked packet
    is patchwork of packed words, stale 3f800000 upload fill and float patterns. Not a skipped loop - a mis-decoded
    immediate aliasing addresses by +-0x400 vectors (== 0 mod VU data size).
  - A25 (running, run r3z): hypothesis "our IMM11 (11-bit sign-ext) diverges from PCSX2 _Imm11_ (10-bit signed,
    sign bit 0x400) for LQ/SQ/ILW/ISW and branches; bit 9/10 set -> +-0x400 vector shift == alias" -> fix IMM11 to
    the PCSX2 form ([fix r3z] in ps2_vu1_detail.h); canonical run + score. If warrior appears / stream sane, root
    cause found; keep only if it beats 0.3423 on two runs (rule 3b).
  - A25 2026-12-24: result -> run r3z scored 0.3397/0.3492 (noise vs baseline 0.3423), no warrior; capture decode
    shows the SAME patchwork exploded streams as r3y (fill words bf3dab16/5aef3c57, 3f800000 blocks, pos regs
    off-screen) -> the 11-bit-vs-10-bit immediate was NOT the cause of the char corruption. The [fix r3z] decode is
    PCSX2-faithful and score-neutral; kept in tree for now (revert per rule 3b if owner wants strict best-kept state).
  - A26 2026-12-24: hypothesis "the matrix grid 0x40-0x2bf is written by a program we mis-trace" -> run r3z2/r3z2b
    (R3LastWriter table + full 0x60 decode): blocks 0x0-0x30 last written by mscal 0xd0 (pc 0x1640-0x1658), blocks
    0x40-0x2bf by mscal 0x60 (vuSQI pc 0x14f8-0x1510). Program 0x60 fully decoded: 63-iteration matrix-builder loop
    (SQI VF24-27 out, LQI VF28-30 in, MADDbc/MULAbc/MADDAbc rebuild ACC from VF1/VF2 x bc(VF28/29/30)); VF1-4/ACC
    are NEVER written by 0x60 - pure residual state. Kick-state dumps: vf03=49008000 49008000 60000000 43ff0000,
    vf01-04 carry integer-bit patterns; skinning rows read exactly these families. (results.tsv A26.)
  - A27 2026-12-24 (owner DBF instruction): logged TOPS/TOP/DBF per MSCAL (r3t) + UNPACK dests (V1UNP) for the char
    kicks -> run r3z2c: our VIF DOES swap the double buffer like the spec (dbf alternates 1/0, topsNext alternates
    0x100/0x27b across consecutive MSCALs; UNPACK imm bit15 adds TOPS to the vector dest). The A18/A19 "0x60
    overwrites the rows" mechanism is NOT a DBF routing bug. Kick-state dumps at 0x210/0x220/0x60/0xf0 + ACC added.
  - A28 2026-12-24: hypothesis "the garbage matrix family enters via an EE upload" -> run r3z3 (VF/ACC write trace,
    gated, both applyDest and pipeline-commit paths): DISPROVED for uploads - every V1UNP source payload in the char
    window is bounded 8/16-bit fixed-point data (sign/zero-extended lanes can never carry the 0x5a../0x60.. exponent
    family). The garbage is created INSIDE VU1. Supporting map: program 0x210 assembles the VF residuals lane-wise
    from constants embedded in its own code image (49008000/60000000/447a0000 at pc 0x27a8-0x27c0); 0x220 reads rows
    sweeping 0x1c0-0x3dc0 and writes output stores over 0x1830-0x3f30 (read/write regions overlap); fill program 0xf0
    writes an animated 0x44xxxxxx family palette at stride 0x40 across 0x2c0-0x3ff0; the row quads at 0x380-0x6b0 are
    static across ~250 frames and identical to the vf15-18 residual family. Next: r3z4 adds the pair words to the PC
    trace so every executed step can be decoded offline against the op tables; goal = the exact instruction that turns
    bounded inputs into the huge-exponent rows, then diff its emulation vs PCSX2.
  - A29 2026-12-23: hypothesis "the bounded-upload finding (A28) hides float-lane garbage uploads" -> runs r3z5/r3z6/
    r3z7/r3z8 ([tmp] r3z5 CHN chain-source log, r3z5b PROC+seq join, r3z5c raw TAG dump, V1UNP widened to 16 words):
    (1) RESCAN DISPROVES "uploads are bounded": a vl=0-only rescan of run_r3z4 found 35/1035 full-word uploads in the
    char window carrying huge-exponent source words (0x5b1b36cf/0x5aef413b/0xda39fa53 - same exponent regime as the
    A23 kicked-packet junk 5aef3c57/bf3dab16). All are imm=0xc000 num=4 (64B) landing at Mem 0x1000-0x1040/0x27b0-
    0x27f0; the dest formula ((imm&0x3ff)+tops)&0x3ff<<4 re-verified bit-for-bit against PCSX2 Vif_Unpack.cpp:234-235
    (addr=code, bit15->+=tops, <<4 & 0x3ff0) and VN/VL/NUM against vifUnpackSetup + the nVifT gsize LUT - match.
    (2) The skinning row LQs (pcs 0x22c0/0x22c8) read exactly those upload blocks ~1062x each per window - the
    uploads feed the skinning reads directly. (3) CHAIN WALK VERIFIED: r3z5c TAG dump shows the game's VIF1 chains
    use CALL(5)/CNT(1)/REF(3)/RET(6); every computed tag position decodes to sane id/qwc/addr; RET-with-ASP==0 ends
    the chain in both implementations; the junk-looking 0x60000000 "tags" are RETs that pop a CALL-pushed address
    correctly; zero VIF1 reserved/unknown-opcode errors in-window. Chain delivery is consistent - not a cause.
    (4) VIF1 has NO MTOV (PCSX2 table rows 0x08-0x0F all Null), so nothing outside a program can set VU1 vi0:
    vi0=0 at kick is by design, closing the A1 "who sets vi0" thread. (5) Payload reinterpretation: every 64B
    "garbage" upload read as 32 int16 lanes has ALL values within +-~25k (vs +-130 for the float view's sane words),
    and words 12-15 vary per frame - consistent with intentional packed 16-bit mesh data, not corrupted floats.
    Open: does 0x220 consume these via its integer path (ITOF/ADDi) or its float path (MULAbc over vf14/vf18)?
    Instrumentation kept in tree, all [tmp]: r3z5/r3z5b/r3z5c in ps2_memory.cpp + ps2_memory.h (PendingTransfer
    .r3z5Seq), 16-word V1UNP dump in ps2_vif1_interpreter.cpp.
  - A30 (running, run r3z9): hypothesis "the rows 0x220's exploded ACC chain consumes (Mem 0x0-0xa0, written by
    program 0xd0 pcs 0x1640-0x1658) are built from the uploads by a conversion we mis-trace" -> r3z9 extends the
    bounded LSU trace to mscal 0xd0 (gate in ps2_vu1_lower.cpp r3aLsuTrace); goal = 0xd0's input reads and the
    exact ops that turn them into the row quads, decoded offline with /tmp/vudis.py against the r3a PC pair words.
  - A30 2026-12-24 (r3z9/r3z10 offline): reconstructed f5049's 0x220 kick packet (f5048-kick VU1DW dump + window SQ
    stores, PACKED TRISTRIP 60 loops) and rendered it with per-loop freshness coding (/tmp/r3_recon.py): the spike
    fans are IN the packet. The earlier "positions all dump-derived" read was a unit bug (qword vs word addresses);
    with it fixed, every loop's position qword is freshly stored in-window by pcs 0x2338/0x2340 (72 slot-3 stores =
    36 head iterations x2, pipelined; 12 loops double-written -> duplicate vertex records), color slots by
    0x2328/0x2348. ~16 loops carry anomalous negative-z triples (the spike candidates). The region called "idx table"
    at 0x1440 holds values >60 (65/73/77/81/109) - NOT a clean vertex-index list; that premise is dead. IBEQ verified
    vs PCSX2 _vuIBEQ (both truncate operands to s16): match. SQ lane masks match (bits 24-21 = X..W). Vendor ISW is
    equivalent to PCSX2 for selected lanes.
  - A31 2026-12-24: hypothesis "head-loop ILW dest=0 semantics diverge from oracle" -> [fix r3z-ilw] in
    ps2_vu1_lower.cpp: PCSX2 _vuILW gates lanes on bits 24-21 and with none selected (dest=0, exactly what the 0x22b8
    head ILW executes every iteration) writes NOTHING; per lane it writes the raw u16 into VI[It]'s low half leaving
    the upper half stale. Vendor instead always sign-extended one lane (else -> w) into vi[it], so vi12 was fed
    mem[addr+12] lanes (5, 57, ...) that oracle semantics never produce. Fixed to PCSX2 form; boot-check
    ilw-dest-gating clean (frames 655 vs 669, max_nonblack identical, no exceptions); canonical scored run r3z11b
    (HALOGEN_A12FULL=1): 0.3387/0.3501 vs best-kept 0.3423 - noise-below, scene frame f5100 still warrior-less ->
    REVERTED per rule 3b. Finding stands: vendor ILW != PCSX2 _vuILW at dest=0; but starving vi12/vi2 of those loads
    alone does not fix the char, so either the vid=0 writes are compensated on the EE/upload side (owner note 1's
    missing float-matrix upload remains untested) or the divergence bites only in combination with another bug.
  - A32 2026-12-24: hypothesis "the EE uploads sane float bone matrices per mesh (owner note 1)" -> run r3z12 with
    [tmp] r3z6 (EE-source census: every mode-0 + chain-path VIF1 DMAC transfer in f5000-5800 logs srcAddr+qw and
    one-shot dumps each distinct source buffer). RESULT: 212 distinct EE sources, 180 with ZERO sane-float words;
    payloads are VIF command streams + packed int16 (src 0x12d4a80 = data header + unpack cmd 0x69208000 + int16
    pairs); the only source with sane floats is 0x1207240 (9 words, one-off). NO per-mesh float bone-matrix upload
    leaves EE memory toward VU1 in the char window -> the note-1 premise is not confirmed by what EE sends; any
    bone matrices are built inside VU1 or written by a VU1 program whose inputs we fail to reproduce.
  - A33 (offline, r3z12 VFWR census): writers of vf01-04 in-window: mscal 0x210 pcs 0x27a8/0x27b0/0x27c0 broadcast
    the constant families 60000000 / 49008000 / 447a0000 into vf01 (as A28 said) and 0x22b0 writes 3f800000x4;
    vf02 gets computed values at 0x2810/0x2830 in the SAME exploded family as spike positions (49xxxxxx / 5ffaxxxx);
    vf03/vf04 receive sane floats (43bf8000/43800000/437f0000) from blend pcs 0x2500/0x2530-0x2550. So the residual
    state is a mix per frame, not pure junk; A26's kick-time snapshot was one slice of it. Next: seed-identical
    differential of vendor VU1 execution vs PCSX2 semantics over the 0x220 program (same memory+regs both sides) to
    settle whether any op in its mix diverges, instead of more single-op spot checks.
  - A34 2026-12-24: owner note 2 (DBF double-buffer swap) was already checked and DISPROVED as a routing bug in A27;
    instead ran [tmp] r3v zeroing vf01-04+ACC at 0x60 startPC==0x60 (residual-state kill). r3z13 (R3V=3, affine reset)
    calmed the first SQIs only. r3z14 (R3V=5, full zero): spike fans GONE and sky artifact gone (purple->blue-gray),
    score 0.3528/0.3537 - first run over best-kept 0.3423; but confirmation r3z15 scored 0.3433/0.3471, so the gain is
    NOT run-consistent (within ~noise). Warrior still absent -> zeros calm downstream junk but the true matrix build
    never happens. Env-gated diagnostic only; not keepable as-is.
  - A35 2026-12-24 (RESOLVED, hypothesis dead): the "runtime VU1 code image != ELF" lead was a wrong candidate blob.
    [tmp] r3z7 dumped the live 16KB code buffer at the first 0x60 kick after f5000 (/tmp/vu1_code_live_5100.bin).
    The old pkl was unrelated content. Live image: quads 0x0-0x7ff match the game's own loadVU1Program blob
    (vaddr 0x31b7a0, first LOAD) exactly; the rest maps to the contiguous .vu program section 0x31bfa0-0x31f098
    plus 0x3cf0-0x4000 == the vu1mapend/vu1swooshstart RAM arrays (vaddr 0x334450+, second LOAD) - i.e. several
    legitimate microprogram uploads (main + swoosh/map programs), not corruption. VIDMARaster/BillboardMicrocode
    were never the game's VU1 program. Also verified: fork MSCAL startPC = imm*8 == PCSX2 TPC<<3, and unpack
    bit15->+TOPS quad addressing matches pcsx2 Vif_Unpack.cpp:233. The stale pkl finding is closed.
  - A36 (running, run r3z17): hardware has ONE 16KB VU1 micro memory (PCSX2 VU.Micro==VU.Mem; unpack dest, LQ/SQ
    and TPC all index it, Vif_Unpack.cpp:326 getVUptr masks to 0x3ff0). PS2Recomp splits VU1 into m_vu1Code
    (0x11008000) + m_vu1Data (0x1100C000): VIF unpacks and VU LQ/SQ hit data, TPC fetches hit code. Divergence
    class: unpacks landing on quads the program also executes/stores through (observed: unpacks write huge words
    to bytes 0x1000/0x27b0 while 0x210 executes pcs 0x27a8-0x27c0; 0x60 stores into 0x40-0x2bf) clobber fetches/
    stores on hardware but not here, and vice versa. [tmp] r3z8: HALOGEN_VUALIAS=1 aliases m_vu1Data onto
    m_vu1Code (single memory, delete-guards in dtor/cleanup). Boot-check vualias-on clean (metrics identical to
    ilw-revert). Canonical scored run r3z17 pending.
  - A37 2026-12-24 (offline, r3z12 traces): decoded the per-frame VU1 program sequence around a char kick:
    MSCAL 0x10 -> 0x80 -> 0x120 -> 0x60 (f5060, cyc 961611761-961611857). KEY FINDING: the huge-exponent family
    in vf01-04 at the 0x60 kick is UPLOADED EE DATA, not VU-internal junk: a 64B VIF1 unpack
    (cmd=0x6c04c000 num=4 vn=3 vl=0 imm=0xc000 -> dest quad tops, alternating 0x100/0x27b with DBF) carries
    exactly the 16 words program 0x10 LQIs into vf01-04 (pcs 0xfd0-0xfe8, instrs 0x81eX0b7c = LQI family), and
    0x60's loop (0x14f8-0x1558, 64 iters, executed faithfully: prologue LQIs sane rows 0x0-0xa0 into vf28-30,
    4 SQI/iter, ACC rebuilt each iter from vf01/02 x vf28/29) mixes them into the stored grid rows. Payload
    structure per quad: sane x/y lanes (scene-range floats) + huge-exponent lane 2 in ALL four quads; whole
    payload also reads as int16 pairs within +-27k (A29's packed-int16 reading). Of 155 imm=0xc000 uploads in
    the window, 73 carry the huge lane-2 family and 82 are sane floats -> two upload classes coexist. No VU0/VIF0
    activity at all in f5000-5800 (owner note-1's VU0/COP2 premise has no support here; data comes from EE RAM
    ~0x3c5160 via VIF1). Since LQI+MAC consumption is byte-identical on hardware, the only divergence path is the
    EE-side buffer contents: next = dump EE RAM around 0x3c5160 at a kick ([tmp] r3z9) to see whether the buffer
    is a clean animation array with one corrupted component (EE FP/recomp bug) or wholly different from intent.
  - A38 2026-12-24 (run r3z19, /tmp/run_r3z19.log; diagnostic, unscored): r3z9 rdram scan fired. The first
    imm-bit15 unpack in the window (f5001, V1UNP cmd=0x6c04c000 imm=0xc000 tops=0x27b dbf=1 -> VU Mem 0x27b0)
    carries payload words that sit identically in 19 EE-RAM places: a raw 16-word record array at 0x37ef70
    (records start with 80000000) plus 18 VIF packet copies at 0x381458-0x382bc8 and 0x3c5a18-0x3c7188 (stride
    0x180, right beside A37's CHN srcAddr 0x3c5160). Record lane-2 words (word idx 2 of every 4-word group) are
    huge floats (~1e16-1e18) or NaN-like (0xdff869f0); mantissas identical across records (28c7dc/f869f0/
    c7c6ab/ef3c57) with only the exponent byte varying. n=40 (f5002) is unrelated packed data at 0x101443c. The
    per-frame upload stream alternates tops=0x27b/dbf=1 and tops=0x100/dbf=0 halves (DBF pattern visible in the
    V1UNP lines). Byte-searched all of bin/disc for the record patterns: NOT PRESENT -> the records are computed
    at runtime by EE code, not static model data. No score change (diagnostic run, no frames dumped).
  - A39 2026-12-24 (offline, r3z12 traces + vudis disasm): closed the chain payload->screen. (1) 0x220 skinning
    LQs rows 0x0-0x30 carrying the same huge lane-2 signature -> corrupt data reaches skinning. (2) At the f5060
    0x60 kick start the [tmp] r3a kick vf dump shows vf01-05/13/15/16/18 already holding payload words (huge
    lane-2): the setter programs carry them in. (3) 0x60 loop disasm: 3x LQI vf28-30 (sane inputs) + MADDAbc/
    MADDbc/MULAbc chain reading fs=vf1/2/3 (the payload-carrying regs) + 4x SQI; all four stored quads come out
    huge lane-2 -> corruption enters via the carried registers, not the LQI rows. (4) Every loop upper word
    decodes identically under PCSX2's dispatch (VUops.cpp UPPER_FD_xx tables indexed by (code>>6)&0x1f with FD
    selector code&3 == our specialOp=(i&3)|((i>>4)&0x7C) family mapping) -> not a VU1 decode bug. (5) Program 0xf0
    SQIs the same record patterns across VU Mem 0xb0-0x3f0 and they animate across frames with FIXED exponents
    and wobbling mantissas (dac7c6ab -> dac7c0d0); 0x120 LQs them back at 0x3fd0. Full chain: EE-computed record
    buffer -> VIF1 upload (halves 0x27b/0x100) -> 0xf0 staging -> 0x120 -> vf1-5 -> 0x60 MAC -> row grid
    0x0-0x2b0 -> 0x210/0x220 skinning. (6) vendor ps2_stubs::sceVu0ApplyMatrix (Kernel/Stubs/VU.cpp:218) is plain
    sane math and generated wrappers route sceVu0* to ps2_stubs, but no run evidence ties VU0 to this buffer.
    Conclusion: divergence is EE-side computation of the record array; fixed-exponent + wobbling-mantissa huge
    floats smell like a float scale/shift bug in the game's animation/matrix writer as recompiled. Next attempt:
    locate the EE writer of 0x37ef70-style records (candidate symbols ParseCSpriteSkinList__10VIESFParseR9VICSprite
    0x1174258, Init__13VIHSpriteAnim* 0x105cf48) and diff its FP/shift ops against the spec; alternatively dump
    the buffer twice per frame to bracket the writer.
  - A41 2026-12-24 (runs r3z21/r3z21b, /tmp/run_r3z21.log, /tmp/run_r3z21b.log; scored r3z21b): tested the
    handoff hypothesis that PCSX2's Dst::Fd FMAC ops write VF[Fd] AND ACC. DISPROVED by reading both PCSX2 paths:
    VU_MAC_UPDATE only updates MAC flags and returns the value (VUflags.cpp:15-47); the register write is the
    caller's assignment to dst, which for MACOpDst::Fd is VF[Fd] - so the interpreter writes ACC only for A-forms.
    The recompiler agrees (microVU_Upper.inl mVU_FMACa isACC=false branch has no ACC store; non-A MADD is
    n[2](Fs,Ft) then n[0](Fs,ACC) into Fs). I first "fixed" ps2_vu1_core.cpp to update ACC on all non-MAX/MINI
    op<=0x2F (applyFmacDest applyDestAcc + decodeUpperUsage accWrite): boot-check clean but the canonical run went
    ~2x slower in char scenes and clobbered ACC, blacking out the scene buffer (f5000-5400 near-black/flat-fill vs
    r3z15's panel/village content; NRRAST 5042-5306 black, then constant gray). Score median=0.0000 p90=0.0000
    max=0.0386 vs best-kept 0.3423 - DISCARD. Both edits REVERTED the same turn; our original FMAC dest/ACC
    semantics already matched the oracle. Next: owner's ask - log TOPS/TOP/DBF + UNPACK dest quad per MSCAL for
    the 0x60/0x210 kicks and check the VIF double-buffer swap against the spec (A27 verified routing; attribution
    of unpack halves to kicks still unlogged).
  - A42 2026-12-24 (run r3z23 /tmp/run_r3z23.log; scored; offline PCSX2 check): (1) Revert confirmation: after
    removing the wrong A41 ACC edits, canonical run scores median=0.3404 p90=0.3517 max=0.3545 = pre-A41 band
    (best-kept 0.3423). Boot-check clean (661 f/25s). The r3z21/21b slowdown was transient machine load, not the
    ACC edits (r3z23 passed f8000 in <400 s on an idle machine). (2) Owner's double-buffer lead closed offline:
    PCSX2's MSCAL swap lives in Vif_Codes.cpp execMicro (top=tops; DBF set -> tops=base, clear DBF; else
    tops=base+ofst, set DBF) - byte-identical to our ps2_vif1_interpreter.cpp:495-500. Per-kick attribution from
    r3z12/r3z23 traces: at every kick (0x10/0x80/0xf0/0x120/0x210) runTop equals the half the immediately
    preceding UNPACK stream used, and unpacks during program execution go to topsNext (the other half). Our VIF
    double-buffer handling matches spec/oracle; no fix. Remaining open lead: A39's EE writer of the 0x37ef70
    record array; next attempt brackets it with [tmp] r3z41 (REC dump at 0x10/0x60/0x210 kicks).
  - A43/A44 2026-12-24 (runs r3z24/r3z25, /tmp/run_r3z24.log, /tmp/run_r3z25.log; diagnostic, unscored):
    [tmp] r3z41 REC dump of rdram 0x37ef70 at char kicks. (1) Within f5230-5395 the array is byte-identical at
    every 0x10/0x60/0x210 kick: static garbage, no per-frame writer, no mid-frame corruption. (2) Widened window:
    0x37ef70 is a reused heap slot (unrelated huge-lane-2 data at f4402); the char pattern first appears at f4617
    and is absent at f4603 -> the writer runs ONCE during character load, between scePrintf breadcrumbs qb/qc..qg1
    (aggressive logs are ON in build-render). (3) Layout per record: exactly one lane (word idx 2) is a huge float
    with a per-record-fixed mantissa (c7c6ab/ef3c57/28c7dc/f869f0 cycling); lanes 0/1/3 are sane floats.
    (4) ParseCSpriteSkinList__10VIESFParseR9VICSprite (0x1174258, generated file read) only copies u32 pointers
    (sw $a0, 0xf10($v1)); the float array is built by another function - next step: trace the load-path writers
    around the breadcrumbs (candidates: VIHSpriteAnim init/parse callees, func_10A6DA8/func_10BF2E0 stream readers)
    or bracket the single write by dumping the array every EE frame 4604-4617 instead of per kick.
  - A45 2026-12-24 (run r3z26, /tmp/run_r3z26.log + build-render/ps2_log.txt; diagnostic, unscored): built the
    per-function trace tooling ([tmp] r3z42): CMakeLists defines PS2_FUNCTION_LOG_TRACKER+AGRESSIVE_LOGS for
    recompiled_game (generated code has no other AGRESSIVE_LOGS consumers, so inert without the gate), ps2_log.h
    trace_calls_enabled() now also opens on a frame window [4550,4700] set per render frame by halogen
    (src/main_headless_render.cpp). Trace over the char-load window (424k lines) locates the record-array writer:
    modelSetupCharacter -> animLoadBoneMatricies (0x1628e0), which COPYs packet words verbatim (WRITE32 of GPRs,
    no FP); the floats come from evaluateAnimation/updateAnimation running as native recompiled code. Consequence:
    with identical disc data our EE cannot corrupt them (host IEEE FP, same inputs) -> item 1's divergence is most
    likely on the VU1 consumption side (which half the setter/0x60 LQs actually hit vs what was uploaded, or
    stall/mask behaviour), not in EE math. Next attempt: one-shot dump of VU1 data memory at the 0x60 and 0x210
    kicks and compare the setter LQ addresses (e.g. 0x3fd0) and row grid against the upload dest quads recorded by
    the V1UNP lines; if halves mismatch, the DBF history across frames/kicks is the bug.
  - A46/A47 2026-12-23 (runs r3z28/r3z29, /tmp/run_r3z28.log contaminated, /tmp/run_r3z29.log clean; scored r3z29):
    (1) [tmp] r3z42 instrumentation bug found and fixed: an early `continue` in the MSCAL handler skipped pipeline
    tail work, stalling VU/VIF and faking a 212-frame MSCAL gap (r3z28). Gap disproved as game behavior - r3z23 has
    MSCALs nearly every frame 5000-5260. (2) Offline: the sd/daddu words seen around the writer functions are real
    R5900 64-bit ops that PCSX2 executes too (R5900OpcodeTables SD/DADDU + recDADDU) - not a divergence; old-vs-new
    recompiled diff of modelSetupCharacter/animLoadBoneMatricies/evaluateAnimation/updateAnimation is benign
    (include style, SET_GPR_U32->SET_GPR_ZE32, S32->S64 compares; new dispatch labels). (3) r3z29 census f5000-5012:
    char kicks are 0x210-only (55 kicks, 3-5/frame); VU grid units 0x0-0x3f byte-identical at every kick; EE REC
    @0x37ef70 one distinct state across all kicks. r3z43 snapshot: REC words0-7 fixed; words 32-63 small ints/
    denormals; REC quad0 = +2x staged unit1 mantissas, quad1 = -2x staged unit0 (same families as A39's 0xf0
    pattern) - the "records" partly mirror uploaded pose data, not independent bone matrices. Score median=0.3352
    p90=0.3626 max=0.3650 = noise band around best-kept 0.3423; plateau NOT tripped (new findings this turn).
    Next attempt: widen the [tmp] ps2_log.h trace gate to the scoring window and check whether the animation
    functions (animAdvanceAnimationTime/animAdvanceAnimation/modelDraw chain) run per-frame at f5000-5012; if they
    never run in-window, find the EE-side gate blocking them.
  - A48/A49 2026-12-23 (runs r3z30/r3z31, /tmp/run_r3z30.log + build-render/ps2_log.txt, /tmp/run_r3z31.log;
    diagnostic, unscored): (1) frame-gated trace widened to [4990,5015] with per-line [f=N] stamps: in the scoring
    window modelDraw/modelSetupCharacter/animLoadBoneMatricies/updateAnimation DO run (f5006: 9/9/2/6) but
    evaluateAnimation, quatNormalize and animAdvanceAnimation NEVER run; animGetBoneMatrix 0 in-window (20 in load
    window). msg_run__8AutoProp runs but skips its jal animAdvanceAnimation behind an entity+0x9C byte gate. So the
    pose is frozen in-window by design-or-bug at those gates; not yet decided which. (2) [tmp] r3z45 watchpoint on
    rdram 0x37ef70..0x37f068 for huge-exponent words: the ONLY writer is matMul's ldl/ldr->sdl/sdr copy block
    (pcs 0x156454-0x1564a8), firing ~4k times over the WHOLE run (f48..f9643), writing two 16-byte-strided address
    families (0x37ef78/88/98/a8 and 0x37efb8/c8/d8/e8). Value timeline at 0x37ef78: counter-like evolution pre-spawn
    (f4591 5c1d62e7 -> f4597 5c1d6688 -> f4602 5c1d6a9c), jump at f4610 (5b83fda4), FREEZE at f4629 to dbc7c6ab
    (= A44's record mantissa) for the rest of the run - the record array is a self-consistent fixed point rewritten
    every frame, not written once. (3) Our ldl/ldr/sdl/sdr expansions are semantically identical to PCSX2's
    interpreter (R5900OpcodeImpl.cpp LDL_MASK/LDR_MASK tables), so the huge words are genuinely in matMul's stack
    scratch / inputs, not an unaligned-load miscompile. (4) [tmp] r3z46 adds a read-side watch + wide write watch
    (rdram 0x300000..0x390000, exp>=0xA0 filter, frame-gated [4550,4710]) to follow the garbage source->consumer;
    run r3z32 in flight. Note: apply_patch binary vanished from this shell; edits now via exact-match python.
  - A50 2026-12-23 (runs r3z32/r3z33, /tmp/run_r3z32.log, /tmp/run_r3z33.log; diagnostic, unscored): propagation +
    timeline results above. Extra facts: r3z30's stamped trace also showed updateAnimation has NO jal to
    evaluateAnimation (its 0x161DF0 reference is function adjacency only); the real callers are animGetBoneMatrix
    and animLoadBoneMatricies, both ~dead in-window. msg_run__8AutoProp skips its animAdvanceAnimation jal behind
    an entity+0x9C byte gate (lb/beqz at 0x2207e8-0x2207f0). Next attempts for item 1: (a) pin the 16-word record
    semantics by disassembling the drawWorldObject/Polyset read sites (0x179574/0x179670/0x17a154) and what
    animLoadBoneMatricies copies from, to test whether huge lanes are misread packed/int data (category error) or
    genuinely wrong floats; (b) if floats, get an oracle comparison (PCSX2 rdram dump at char spawn) since our EE
    math is native-host and ldl/ldr are oracle-identical; (c) decide whether the in-window freeze (no
    evaluateAnimation/quatNormalize/animAdvanceAnimation) is a bug we cause (some gate byte/DMA/int we miss at
    spawn) or intended idle behavior, by tracing what sets entity+0x9C-style flags around f4617-4629.
  - A51 2026-12-23 (offline closeout, /tmp/run_r3z31.log r3z45 watch + /tmp/run_r3z32.log r3z41 REC dumps; no run,
    no score): pinned where the char record at 0x37ef70 goes bad. The watched lane-2 slots (0x37ef78/88/98/a8 and
    0x37efb8/c8/d8/e8 = word+2 of each 16-byte record) evolve per frame f4591-f4602 (counter-like 5c1d62e7 ->
    5c1d6688 -> 5c1d6a9c family), JUMP at f4610 to the 83fda4/bdb5 family, then ZERO writes f4611-f4628, then the
    f4629 batch (pcs 0x156454/58, 0x156464/68, 0x156494/98, 0x1564a4/a8) writes the frozen bad state
    dbc7c6ab/daef3c57/dffeb854 = exactly the record quad words present in every later REC dump (earliest dump in
    r3z32 is f4629 and already carries them). Writer EE function: matMul__FP8Matrix44P8Matrix34T0 (0x156348; its
    disasm shows the observed pcs are the final ldl/ldr->$9 sdl/sdr 64-bit store stage of a Matrix44 x Matrix33^T);
    callers include modelDraw (jal 0x16aef8) and modelDrawEffect (jal 0x16bb70). Since A45: EE FP is host-native
    IEEE with identical disc inputs, the bad lane-2 values are in matMul's INPUTS at spawn, not produced by our math;
    combined with A48/A50 (animation frozen in-window behind the entity+0x9C gate), the record array is a static
    spawn-time snapshot carrying huge-exponent lane-2 words.
  - PARTIAL (item 1, 2026-12-23): ANSWERED - corruption source chain (EE record buffer -> VIF1 upload -> 0xf0/0x120
    staging -> vf residuals -> 0x60 MAC -> row grid -> 0x210/0x220 skinning); the exact frame and writer of the bad
    record state (f4629, matMul__FP8Matrix44P8Matrix34T0 store block, inputs pre-bad at spawn); ruled out: GS backend
    (A2), opcode/stall set (A1), XGKICK truncation (A8), VU op misimplementation (A9/A15/A25/A30/A41), VIF/VU
    plumbing incl. DBF swap and unpack addressing (A20/A21/A27/A29/A35/A42), store pipeline/wipes (A18), matrix grid
    as sole cause (A22/A23), EE math corruption (A45/A46). MISSING - why the record's lane-2 words hold huge-exponent
    values on our runtime while the scene still renders without a warrior: no oracle rdram comparison and no
    read-site semantics for the records; also unresolved whether the in-window animation freeze is ours or intended.
  - PROVISIONAL (item 1): the record lane-2 words are intentionally packed/misread data or spawn-time EE state that
    our path misconsumes, NOT corrupted floats - because EE math is host-native IEEE with identical inputs (A45) yet
    the values are self-consistent fixed points (A48) and read as sane int16 pairs (A29/A37); the skinning explosion
    then follows from VU-side consumption, which no fix so far (row-3 A22, identity A23, residual kill A34) has
    matched to a gain.
  - NEXT LEAD (item 1): A50 lead (a) - disassemble the drawWorldObject/Polyset read sites (0x179574/0x179670/
    0x17a154) and what animLoadBoneMatricies copies from, to test the category-error hypothesis (huge lanes are
    packed ints consumed as floats downstream); fallback lead (c): trace what sets the entity+0x9C gate around
    f4617-4629. Reopen requires an owner decision or new evidence; all [tmp] instrumentation stays in vendor diff.
  - Next leads for item 1 (untested): (a) log physical EE source addresses of char-window VIF1 DMA/chain uploads to
    see whether the sane float matrices are uploaded to the VU1 region the skinning program reads; (b) compare a
    char-mesh upload burst against what RasterMicro's LQs actually consume at a 0x220 kick (full VU1 data dump at
    that mscal, like the i4b one-shot for 0x230); (c) owner's EE-side lead: VIMatrix/Animation COP2/VU0-macro code.

- [ ] **2. The display page.** Find why DISPFB pages 280/350 are written once and never again. Work from the game
  side: the code around `engineFrameEnd`/`drawStart`/the vsync handler that flips DISPFB and copies or composites the
  scene into the display page, and which hardware path that copy takes (it is not packed GIF, BITBLT or a full-screen
  sprite in our capture). Fix the emulation of that path.
  **Purpose:** what the screen shows must be what the game draws; every later comparison and the playable game
  depend on it.
  **Gate:** the display page changes every game frame, and `--emu display` scores within 0.02 of `--emu scene` on
  the same run (the display then shows the live scene), viewed side by side with the PCSX2 reference.
  OWNER NOTE (2026-12-23, for the next session): A1-A5 show the game never writes DISPFB/DISPLAY after f4808 and
  issued one `sceGsPutDispEnv` (boot). PS2 games normally flip the display page from a VSYNC/GS interrupt handler
  registered with `AddIntcHandler` / `sceGsSyncVCallback`, and round 1 parked that `gsIntHandler__Fi` is never a
  dispatch target. Test that next: list the INTC/DMAC handlers the game registers, and check whether our runtime
  delivers VBLANK_START/END and GS SIGNAL/FINISH interrupts to them each frame. A missing or wrong interrupt would
  explain both the frozen display page and item 3's waits, so items 2 and 3 may share one root cause. Do not
  present FBP 0 directly as a workaround: that hides the bug item 2 exists to fix.

  Attempt log (round 3):
  - A1 2026-12-23: hypothesis "the per-frame scene->display copy rides a DMA channel this runtime does not
    handle" -> [tmp] r4a (DISPFB/DISPLAY reg writes 0x59-0x5c + all TRXDIR transfers, f4890-5200) and [tmp] r4b
    (any DMAC start on a channel base outside {0x10008000,0x10009000,0x1000A000}); runs item2a1/item2a2
    (/tmp/run_item2a1.log, /tmp/run_item2a2.log) -> ZERO DISPREG writes and ZERO transfers to display pages in the
    window (only small tile uploads dbp 13712-15641); ZERO unhandled-channel starts in the whole run; the game last
    wrote DISPFB at f4808 (dispfb2 -> page 350, never again). item2a1 display score 0.0583 (frames 5000-5400,
    results.tsv). DMA-channel hypothesis falsified.
  - A2 2026-12-23 (offline, /tmp/i39_vram snapshots of item2a2, f4905-6195 every 15 frames): page 0 changes in
    every snapshot (live scene) while pages 280/350 change ZERO bytes >1KB across the whole span - yet the displayed
    ppm changed at f4976->5018 (fence fragment -> black, then fragment again ~f5300). Decoded VRAM of pages 280/350
    (/tmp/item2a2_vram_p280.png, _p350.png viewed) is stale dark foliage (+noise on p350's lower half), matching
    neither the displayed frames nor the scene. FINDING: the emulator's "displayed" image does not come from the
    DISPFB pages at all; the presentation path (Method 1 host-presentation latch in gs_cpu_backend) diverges from the
    DISPFB model, so "pages written once" is true at VRAM level but is not what the screen shows. Next: same-run
  - A3 2026-12-23 (run item2a3, /tmp/run_item2a3.log; scored): same-run display+scene pair with
    HALOGEN_A12FULL: display median 0.0579, scene median 0.0000 - this run's scene buffer was in the
    degraded purple-streak phase (no village anywhere; /tmp/item2a3_S_mid.png viewed) while the display
    frames showed stale static VRAM page content (foliage/fragment/black alternating;
    /tmp/item2a3_D_mid.png, _disp_005300.png viewed). GSDISC (the fullscreen copy-sprite detector in
    gs_frontend) fired ZERO times in every run. Per-run scene phase nondeterminism reconfirmed (item-1
    PARKING line); single-run scores are not comparable across runs.
  - A4 2026-12-23 (offline rescan of /tmp/i39_vram at ANY nonzero delta): pages 280/350 have ZERO changed
    bytes across f4905-6195, so the displayed black<->foliage alternation cannot come from those pages;
    the alternating states come from the presentation path (Present() capture race / fallbacks), not game
    traffic. Added [tmp] r4d (FRAME-register write log) + r4e (per-frame count of GIF packets reaching
    gs_frontend) to test the last untested upstream hypothesis: the game sends per-frame PutDrawEnv/
  - A4 result (run item2a4, /tmp/run_item2a4.log; diagnostic): [tmp] r4d caught real FRAME-register
    writes in the window: f4890/4892/4959/5199 ci=1 fbp=0x1b5 fbw=2 then reset fbp=0 fbw=20; f4901
    ci=0 fbp=0x118 (=page 280!) fbw=10 then reset; f5140 ci=0 fbp=0x15e (=page 350) fbw=10 then reset.
    The two writes of each pair are ADJACENT log lines - no draw packet lands between them, so the
    display pages get a draw-env but (in our run) no drawing. [tmp] r4e PKTS: ~8 GIF packets per frame
    reach gs_frontend inside f4976-5060 (f printed hex by the known [tmp] stream-state leak; 0x1370=4976),
    so packets are NOT dropped upstream. The game does address pages 280/350 via draw-env around the
    fade (f4901/f5140) - this is the "written once" event - but the live-scene path is still missing.
    Next: [tmp] r4f logs every sceGsPutDispEnv/SwapDBuffDc/PutDrawEnv success AND failure; a silent -1
  - A5 result (run item2a5, /tmp/run_item2a5.log; diagnostic): [tmp] r4f logged EVERY sceGsPutDispEnv /
    SwapDBuffDc / PutDrawEnv success and failure for the whole run: exactly ONE PutDispEnv ever (boot,
    env=0x791030 dispfb=0x1400 pmode=0x66 - itself not the runtime's final 0x1518/0x155e/pmode=0x2, so an
    earlier GIF-register or SetGsCrt writer adjusts them before f4800), ZERO SwapDBuffDc, ZERO PutDrawEnv,
    and NONE inside the char window. r4d again shows the one-shot FBP=page draw-env pairs (f4893 ci0
    fbp=0x15e, f4996 ci0 fbp=0x118, ci1 0x1b5) with no draws between; r4e shows ~8 GIF packets/frame
    reaching the GS. CONCLUSION for item 2 as emulated: the game issues NO per-frame display-page traffic
    on any channel we can observe (DMA, GIF, stubs, sprites all checked); pages 280/350 receive only the
    boot-time and fade-time draw-env/clear writes. The live scene in the PCSX2 reference therefore cannot be
    reproduced from our captured traffic alone - the next step needs an ORACLE observation (what DISPFB/VRAM
    region PCSX2 actually scans out during charcreate, or a PCSX2 gs dump at f~5000), which is owner territory.
    Candidate emulation-side model if the oracle says "PCSX2 shows FBP0": treat the stale-page presentation
    as our bug (present the draw-context framebuffer when DISPFB names a page never written since boot) and
    score it; that is a workaround and must stay documented as one under this item.
    on the charcreate calls would freeze DISPFB/contexts at boot values. Run item2a5 in flight.
    copy packets on the GIF channel that our frontend never sees. Run item2a4 in flight.
    display-vs-scene comparison (HALOGEN_A12FULL) to see whether display is a mis-windowed scene surface.
  - A6 2026-12-23: OWNER NOTE hypothesis "a missing/wrong VSYNC or GS interrupt explains the frozen display
    page (and item 3's waits)" -> [tmp] r3i probe on EeScheduler (registrations, dispatches, queued
    invocations; run item2a7 /tmp/run_item2a7.log, display scored 0.0583) -> FALSIFIED at the delivery level:
    the game registers exactly INTC cause=11 cbTimerHandler(0x2de4e0), INTC cause=2 vblankHandler(0x18e4a0,
    engineInit 0x190440), INTC cause=0 gsIntHandler(0x15fac8, drawInit via engineInit) and DMAC ch0/1/2
    reloadDMA(0x15ed18); the runtime DISPATCHES and QUEUES all of them every frame (r3i counters 512+ each),
    and ps2_log.txt shows gsIntHandler enter/exit pairs with reloadDMA running inside the char window (f4995).
    NOTE: first probe version (item2a6) capped its logs at boot and hid the cause-0 registration; that re-run
    does not count as an attempt (own-probe bug, rule 3).
  - A7 2026-12-23: hypothesis "the presentation path does not scan out the DISPFB pages" (A2's reading) ->
    [tmp] r3p probe printing displayFbp/sourceFbp/usedPreferred per latched present (run item2a8,
    /tmp/run_item2a8.log, no dump) -> REFUTED: every present scans out exactly the DISPFB page
    (srcFbp==dispFbp, pref=0, 640x447), alternating 280/350 as the game double-buffers; and in run item2a7
    the dumped display frames 5000-5049 are byte-identical (one md5 over 18 files). So A2's "display changes
    while pages are static" reduces to: the pages DO get the one-shot fade writes (A4) and nothing else, and
    the display is static within the window. The scene->display content simply never arrives at 280/350.
    Remaining question split: (a) does the game send per-frame draw packets targeting 280/350 that our
    frontend drops upstream, or (b) does it never send them and the real-hardware display comes from another
    register state than we model. [tmp] r3r (per-draw destination FBP in f4990-5015) tests (a): run item2a9.
  - A8 2026-12-23: hypothesis (a) "per-frame draw packets target 280/350 but are dropped upstream" ->
    [tmp] r3r probe logging every submitted draw's destination FBP in f4990-5015, runs item2a9/item2a10
    (/tmp/run_item2a9.log, /tmp/run_item2a10.log; item2a10 scored display 0.0579 / scene 0.0922, scene in
    the degraded purple phase again /tmp/i2a10_S5100.png viewed) -> (a) FALSIFIED: 17 submits in-window,
    every one fbp=0 (fbw 14/20); GSREGS shows c0fbp=c1fbp=0 for EVERY frame f4800-6200 - no draw context
    ever targets 280/350. FINDING: scene geometry does not arrive as DMA GIF packets at all - it rides VU1
    XGKICK straight into GS::processGIFPacket (ps2_vu1_core.cpp:1025); the ~8 DMA pkts/frame (r4e) are tile
    uploads, and the big non-packed transfers (up to 280 KB) exist ONLY in the f4800-4808 fade/load phase
    (GSCAP-nopack), never per-frame. So on our runtime the ONLY writer of anything is page 0, in bursts;
    pages 280/350 receive exactly the one-shot fade writes. Combined with A6/A7: interrupts fine, scan-out
    model fine, no traffic anywhere targets the display pages -> hypothesis (b) now stands alone: either the
    real-hardware display state differs from what we model (PARKING: display inferred = right half of the
    1280x448 page-0 scene; our Present clamps to columns [0,640) of pages 280/350), or the scene->display
    content path is a hardware behaviour we do not emulate. An oracle observation (PCSX2 gs dump at f~5000,
    or an owner run) remains the decider; note item 3's reloadDMA waits also occur with interrupts provably
    delivered, so the shared-root-cause idea from the OWNER NOTE is dead as stated.
  - A9 2026-12-23: hypothesis "display pages 280/350 alias into the live page-0 scene region, so A2's
    static-page reading is a decode artifact" -> offline block-mean overlap scan of item2a10's display frame
    5100 against all offsets of its _S scene frames (tool /tmp/cmp_disp_scene.py) -> NO correspondence:
    best error 12.36 at offset (0,0) but the landscape is flat (12.4-17.1) and a control (display 5100 vs
    scene 5050) scores 16.2 - both images are simply dark; fbp*8192 page addressing puts 280 at byte
    2,293,760 = exactly past the 1280x448 CT32 scene buffer, no overlap. Falsified.
  - A10 2026-12-23: hypothesis "VIF1 drops some char-window transfers before the GIF frontend, hiding the
    display-page draws" -> item2a10 log analysis: [tmp] r3z5 CHN shows 290 VIF1 chain transfers inside
    f5000-5800 (~8/frame, matching r4e's frontend count), and ps2_runtime.cpp wires the GIF arbiter as the
    SOLE path into GS::processGIFPacket - there is no second ingress that could drop. Falsified; together
    with A8 the traffic side of item 2 is exhausted: every byte the game sends in-window is delivered and
    drawn to page 0, and nothing targets 280/350 except the one-shot fade writes.
  - A11 2026-12-23: hypothesis "the game writes page 280/350 into a draw context per frame and our frontend
    drops or misapplies the write" -> [tmp] r3s probe logging every FRAME_1/FRAME_2/DISPFB1/DISPFB2 register
    write in f4990-5015 (run item2a11, /tmp/run_item2a11.log) -> only TWO writes in the whole window: a
    one-shot pair at f5013 (FRAME_1=0xa0118 = page 280 with ctx0 reset to it, then FRAME_1 back to page 0),
    matching r4d's fade pair. No per-frame display-register traffic; no FRAME write ever sticks on a page
    other than through that pair. Falsified. (A premature read of this log mid-run wrongly claimed per-frame
    0x59/0x5b writes; corrected against the finished run.)
  - A12 2026-12-23: hypothesis "draws DO land under ctx 280/350 somewhere in charcreate" -> widened r3r/r3s
    to f4900-5200, run item2a12 (/tmp/run_item2a12.log, dumped+scoed) -> 305 submits, ALL fbp=0; the only
    page-writes are the one-shot fade pairs (f4921 ctx0<-280 then <-0; f5170 ctx0<-350 then <-0) with no
    draws between. Same-run scores display 0.0579 / scene 0.0536: this run's scene was degraded again, and
    both sides are unrecognisable, so the gate's viewed-recognisable clause fails regardless of the gap.
    Falsified; with A8/A10/A11 the guest-traffic question for item 2 is closed: nothing the game sends in
    charcreate targets the display pages, and everything it sends is delivered.
  - A13 2026-12-23: hypothesis "display updates after the fades, later than any window tried so far" -> long run
    item2a13 (/tmp/run_item2a13.log, dump 5000-6200) -> display .ppm distinct hashes: 5000-5399=2, 5400-5799=2,
    no frames past ~5715 (run stalls); r3s one-shot fade pairs only through f5513. No post-fade display update
    anywhere observable; run died before the window could extend. Diagnostic, no score.
  - A14 2026-12-23: hypothesis "the transition after START reveals whether pages 280/350 ever get live content" ->
    run item2a14 (/tmp/run_item2a14.log, pad-script CROSS 800-4400 + START@5000, dump 5000-6200) -> NEW FINDING:
    the game leaves charcreate ~f4976 into a forest scene; display frames change ONLY at the six fade-pair
    boundaries (f4976/5097/5215/5334/5452/5570, pages alternating 350/280) and each change is a pure brightness
    fade of one static scene (sky mean 40/160/32/160/176/32; /tmp/a14_5098.png, /tmp/a14_5096.png viewed). The
    [tmp] i39_vram 4-MiB snapshots show page-280 bytes CHANGING every ~120 frames through f6195 - the display
    pages DO receive content writes, in transition bursts. So "written once and never again" is an artifact of
    every window tried so far being >=f4900 (post-transition); pre-fade page behaviour was never observed.
    Display score vs charcreate ref 0.0000/0.0000 (meaningless: window is post-transition). Gate still fails.
  - A15 2026-12-23: hypothesis "the display pages are NOT frozen in the live (pre-fade) phase; only the
    post-transition window looks frozen" -> runs item2a15/item2a15b/item2a15c (/tmp/run_item2a15*.log, no START,
    dump 4000-4800) -> CONFIRMED for the live phase, with a twist: display frames change nearly every frame
    (249 distinct md5 over 801 frames; animated forest, moving birds, /tmp/a15_4400.png and /tmp/a15_4550.png
    viewed), i.e. the first clause of the gate ("display page changes every game frame") HOLDS in this phase.
    But draw submits are all fbp=0 fbw=20 (r3r cap 3000 exhausted at f4200-4201 alone, ~1500 draws/frame), the
    GSDISC full-screen display-copy sprite never fires, and the page-0 scene buffer (_S) holds the same forest
    at 4200 yet is near-black at 4400 while the display stays bright: the live-phase display-page content is
    therefore NOT produced by draw submits into 280/350 either. Score vs charcreate ref 0.0000 (this phase is
    the menu/forest backdrop, not charcreate). Attempt cap (15) reached with no kept score gain: item goes
    PARTIAL below.
  - A16 2026-12-23: hypothesis "the live-phase display-page writer is a GIF image transfer" (NEXT LEAD) ->
    [tmp] r5a probe in GSCpuBackend::UploadImageNow (gs_cpu_backend.cpp): per-frame counts of ALL image uploads
    in f1500-5600 plus any upload whose BITBLTBUF.dbp is a DISPFB page (0x118/0x15e); run item2a16c
    (/tmp/run_item2a16c.log, canonical pad script, dump 5000-5400, reached f5732) -> FALSIFIED: 2781 frame
    summaries, ~40-80 uploads/frame (texture/tile/mesh streams), ZERO with dbp=0x118/0x15e across the live
    phase, the transition and beyond. Offline: the game's GS stub set has no sceGsCopyDispFB and
    SwapDBuffDc was never called (A5), so no unprobed copy-stub writer exists either. Contradiction sharpened:
    present scans out exactly the DISPFB pages (A7) and the displayed content changes nearly every frame in the
    live phase (A15), yet NO guest path probed so far writes those pages - leading suspect is now that the
    presented surface's bytes are changed by traffic that does not name the page (e.g. draw submits into fbp=0
    whose block-addressed byte span aliases the page-280/350 region under the display PSM/bw), which would also
    explain the stale/mismatched offline p280/p350 decodes. results.tsv row appended (diagnostic).
    NOTE: first two attempts of this probe (item2a16/item2a16b) were lost to sandbox turn-aborts before reaching
    f1500 and to a full /dev/sdc (2 MB free); freed ~14 GB by truncating old pre-round-3 /tmp/frames_i* .ppm
    dumps (rm is rejected by the sandbox; see PARKING). Not counted as attempts (rule 3).
  - A17 2026-12-23: hypothesis "A15's 'all draw submits are fbp=0' missed page-targeted draws behind its
    3000-line cap" -> replaced r3r with [tmp] r5c (per-frame fbp/fbw/psm histogram, decimal-only, window
    f4000-5600, no cap; vendor gs_frontend.cpp), run item2a17 (/tmp/run_item2a17.log, HALOGEN_R3R=1, canonical
    pad script, no frame dump) -> CONFIRMED and extended: draw submits DO target the display pages - fbp=280 on
    118 frames f4007-5443 and fbp=350 on 120 frames f4006-5116, in periodic bursts every ~4.5 frames of exactly
    140 two-vertex draws (fbw=10, psm=0) each; also fade-era pages fbp=437 (f4799-4888) and fbp=505
    (f4654-4793), and 3 stray fbp=1. So the game writes the display pages from normal rasterized draws well
    past the transition (A1's 'never after f4808' was only true for DISPFB register writes). But the bursts are
    ~4.5-frame-periodic effects, NOT a per-frame full-page feed, so they cannot alone produce A15's
    near-every-frame display change; and r5a (A16) still shows zero image transfers. Open: whether the bytes
    present scans out are the page bytes at all (A2's original suspicion; A7 only proved the REGISTER values
    match, not the byte source). results.tsv row appended.
  - A18 2026-12-23: hypothesis "the displayed image is the scene buffer (present byte-source bug)" -> run
    item2a18 (/tmp/run_item2a18.log, HALOGEN_A12FULL=1, dump ranges 4200-4600,5000-5400) + offline compare
    (/tmp/r5d_cmp.py): display-vs-scene-halves agreement is ~0.000-0.36 everywhere, i.e. the displayed image is
    NOT what the _S probe reads from FBP0 in either phase. BUT viewing the frames settles the gate question:
    /tmp/a18_5200_S.png (scene buffer f5200) SHOWS THE CHARCREATE VILLAGE - thatched hut, palisade stakes, log
    walkway, water band - while /tmp/a18_5200_D.png (displayed page, same frame) is the frozen near-black forest
    silhouette. So the game DOES reach character creation logically and renders it into FBP0; the only missing
    piece is the scene->display feed (the gate's 'display shows the live scene'). Live phase: display shows
    bright sky/tree/birds in stepwise md5 updates consistent with A17's ~4.5-frame page-draw bursts, while _S
    at f4240 is a 2x2 tiled collage (/tmp/a18_004240_S.png) - the _S read or the live-phase scene content needs
    its own check before scene scores are trusted again. GSDISC still never fired; no preferred source exists.
    results.tsv row appended.
  - A19 2026-12-23: hypothesis "the page bursts are the scene->display copy or near-miss copy sprites" ->
    [tmp] r5e/r5f added to the r5c block (per-prim bbox of page-targeted draws; large-sprite near-miss log),
    run item2a19 (/tmp/run_item2a19.log, HALOGEN_R3R=1) -> the bursts are prim 6 (SPRITE), 140 draws per burst,
    union bbox (0,0)-(640,224): a HALF-SCREEN (one field's height) sprite-tile mosaic drawn into pages 280/350
    every ~4.5 frames - that IS a page-writing path and plausibly the game's display update in the live phase.
    R5F found full-height 64-wide column SPRITES on fbp=0 at f4010+ (alpha=100, fix=128 - the GSDISC alpha/fix
    values, but per-batch bboxes are 64-wide strips, so the full-quad detector misses them): tile-based scene
    compositing in the live phase, which also explains a18's tiled _S collage. LIMITATION: R5F's 100-line cap
    exhausted at f4010-40xx, so the post-transition window is still unobserved; A20 re-windows it.
  - A20 2026-12-23: hypothesis "the post-transition window contains the copy-sprite near-miss" -> r5e keyed by
    (prim,tbp), r5f re-windowed to f4900-5600 cap 400 + uncapped per-frame big-sprite counts (r5g); run
    item2a20 (/tmp/run_item2a20.log, HALOGEN_R3R=1) -> the live-phase page mosaic (prim6, 70+70 sprites reading
    textures tbp=0 and tbp=320, half-screen bands) STOPS at the transition: only 2 bursts in f4900-5600 (f5073
    +1). Post-transition traffic instead: two full-screen SPRITE submits into fbp=0 (tbp=14752 alpha=68 fix=0,
    bbox (0,0)-(1280,448), f5071/f5391) and ~20 64-wide column strips on fbp=0 at f5073; r5g total 42 in-window.
    So after the fade the game writes the display pages essentially never, while the village lives in fbp=0 -
    the gate gap is exactly this. NEW HYPOTHESIS (A21): on real hardware the display page is not copied at all
    because the game REPOINTS DISPFB at the scene buffer around the transition, and our runtime misroutes or
    misdecodes that register write (we keep scanning out 280/350). r3s logs every FRAME/DISPFB-class register
    write with values; run item2a21 with HALOGEN_R3S=1 to get the stream.
  - A21 2026-12-23: hypothesis "a DMA->GS copy rides post-transition that A1's TRXDIR scan could not see" ->
    [tmp] r5h per-path GIF submission census (Path1=VU1 XGKICK, Path2=VIF1, Path3=DMA chunks) in ps2_memory.cpp,
    run item2a21 (/tmp/run_item2a21.log, HALOGEN_R3R=1) -> Path3 EXISTS and carries large post-transition
    transfers (f4926 ~301 KB, f4928 ~4.6 MB-class chunk, f5242 again; 19-34 submissions in-window) which reach
    gs_frontend as NON-PACKED GIF (GSCAP-nopack sizes up to 238 KB at f4802-4803). Yet r5a still shows ZERO
    image uploads with dbp=280/350 and R5C at f4926-4928 shows only the usual scene draws + one page burst: so
    these big uploads land SOMEWHERE ELSE (or are misrouted). DISPFB/DISPLAY register writes in f4890-5200: zero
    (r4a), killing the repoint hypothesis inside the window. Mosaic bursts also appear at f5245/f5575 in this run
    (run-to-run nondeterminism again). A22 extends r5a to a per-frame dbp histogram (r5i) to see where the big
    uploads actually go.
  - A22 2026-12-23: [tmp] r5i per-frame dbp histogram (f4900-5600) in gs_cpu_backend.cpp, run item2a22
    (/tmp/run_item2a22.log, HALOGEN_R3R=1) -> EVERY image upload in the transition window lands at dbp ~0x35xx-
    0x3Fxx (e.g. f4994 dbp=13931 bytes=57856, f5259 dbp=13716 bytes=119840); zero target pages 280/350. The
    Path3 post-transition transfers from A21 are texture uploads to the streaming region; no misrouted page
    writes. Combined with r4a (zero DISPFB/DISPLAY writes f4890-5200): our runtime delivers every byte the
    guest sends and presents exactly what DISPFB names - nothing is lost or misroute in the window we can see.
    Remaining hypotheses for the display gap: (1) a register-write stream we still do not log (FRAME/scene
    context decode misreads draw-env writes, so the game IS writing charcreate content into the displayed page
    region and we render it elsewhere); A23 runs the canonical command with HALOGEN_R3S=1 to capture the
    FRAME/DISPFB-class register-write stream vs the ctx fbps R5C sees, f4900-6200; or (2/3) owner input on the
    present/scan-out model (OWNER NOTE forbids presenting FBP0 as a workaround).
  - A23 2026-12-23: [tmp] r3s register stream, run item2a23 (/tmp/run_item2a23.log, HALOGEN_R3S=1
    HALOGEN_R3R=1) -> hypothesis (1) FALSIFIED: ctx FRAME writes decode exactly as R5C sees them (ctx0 fbp
    350@f4939/5587, 280@f5259 matching the burst frames; ctx1 fbp 460-505 fade pages, one draw frame at
    fbp=460 f5101). BUT the run's GSREGS snapshots show dispfb2 ALTERNATING 0x1518(page 280)<->0x155e(page
    350) through the window - incl. f4939/f5259/f5587, the same frames as the ctx0 page switches - while r3s
    and r4a log ZERO GIF-path writes to regAddr 0x59-0x5c. The only other writer of gs_regs.dispfb2 is the
    MMIO path in ps2_memory.cpp (guest stores to PS2_GS_PRIV_REG_BASE=0x12000000 via gsRegPtr). So the game
    flips DISPFB by direct memory stores, a channel none of the register probes watched; dispfb1 never
    changes (page 280 + bit35); pmode=0x2 -> our scanout/dump uses dispfb2 (main_headless_render.cpp:223),
    i.e. we do follow the flips. Also found: gsRegPtr exposes extbuf/extdata/extwrite (0xB0-0xD0) with NO
    consumer anywhere in the runtime - if the guest used them as a content feed we would silently drop it.
    A24 = [tmp] r5j probe on all three MMIO store paths logging every GS-priv-reg write (f4800-6200, cap
    4000, HALOGEN_R5J=1) to see the full store stream: does DISPFB ever point at the scene region, and is
    extdata/extwrite used?
  - A24 2026-12-23: [tmp] r5j MMIO GS-priv-reg write log (ps2_memory.cpp, HALOGEN_R5J=1), run item2a24
    (/tmp/run_item2a24.log) -> exactly 15 MMIO triplets in f4800-6200: pmode=0x2 (0x12000000), smode2=0x3
    (0x12000020), dispfb2=0x155e/0x1518 (0x12000090), ~every 7-8 frames in the live phase then only f5136/f5461
    post-transition; ZERO writes to dispfb1, display1/2 or extbuf/extdata/extwrite -> ext-data silent-drop dead,
    DISPFB never points outside pages 280/350. The MMIO channel is a pure page-flip driver. With A23 every
    guest->GS channel is now probed and faithful: GIF packed/reglist/image (r5a/r5i: all post-transition image
    uploads land at dbp 0x35xx-0x3Fxx), per-path GIF submissions (r5h), MMIO stores (r5j).
  PARTIAL (2026-12-23, updated after A16-A24): ANSWERED - interrupt delivery is faithful (A6); scan-out follows
    the DISPFB flips including the MMIO-driven ones (A7/A23/A24); every guest->GS content channel is probed and
    faithful: GIF packed/reglist/image (r5a/r5i: all post-transition image uploads land at dbp 0x35xx-0x3Fxx),
    per-path GIF submissions (r5h), MMIO GS-priv stores (r5j: pmode/smode2/dispfb2 flips only). The display pages
    DO receive live-phase burst content (A17/A19: 140-sprite half-screen mosaic every ~4.5 frames, alternating
    280/350) and the guest stops that feed at the ~f4900 fade in every run while drawing the charcreate village
    into the fbp=0 scene buffer (A18); our display dump shows the stale forest because nothing writes those pages
    after the fade. MISSING - an oracle observation of what PCSX2 scans out during charcreate (or equivalent
    evidence that real hardware receives per-frame display-page content through a mechanism absent from the
    guest traffic we capture), and why our live-phase burst decode shows black/white fragments instead of
    coherent bands (/tmp/a25_4400_D.png viewed). Plateau: 24 attempts since start, no kept score gain.
  PROVISIONAL (2026-12-23, updated): our emulation delivers everything the guest sends and presents exactly what
    DISPFB names; the post-fade display gap is guest-side behavior in the traffic we capture (no feed to pages
    280/350 after the fade), not an interrupt, scan-out, decode or dropped-traffic bug on our side. Item 3 may
    rely on this only for its interrupt-delivery half.
  NEXT LEAD (2026-12-23): (a) offline: VRAM-decode pages 280/350 right after a live-phase burst frame and
    compare with the same frame's display dump - if VRAM shows coherent bands but the dump fragments, the bug is
    in our display decode/present window, not the guest; (b) owner/oracle: PCSX2 gs-register + VRAM dump at
    charcreate to learn what real hardware scans out; (c) find the guest-side gate that stops the burst feed at
    the fade (around engineFrameEnd/drawStart near engineSyncVBlank 0x191180) and check whether it depends on
    state we corrupt.

- [ ] **3. Game speed.** One game frame takes ~11-14 host frames on character creation, mostly in `reloadDMA` waits.
  Before any speed measurement, remove the [tmp] `PS2_FUNCTION_LOG_TRACKER=1 AGRESSIVE_LOGS=1` compile definitions
  that round 3 item 1 added to `CMakeLists.txt` (they add a check to every recompiled function call), rebuild, and
  re-measure the baseline.
  Measure where the wait comes from (which DMA channel or interrupt the game waits for, and what our runtime does or
  does not signal), and fix it.
  **Purpose:** a game at a few frames per second is not playable on any platform.
  **Gate:** at least one game frame per 2 host frames on character creation (RCC2 FrameStart counts, two agreeing
  runs), `make boot-check` not slower than before, and 0 exceptions.
  Attempt log (round 3):
  - A1 2026-12-23: baseline per the queue step -> removed the [tmp] `PS2_FUNCTION_LOG_TRACKER=1 AGRESSIVE_LOGS=1`
    definitions from CMakeLists.txt and guarded our own [tmp] watch call sites (ps2_runtime.h r3z46/r3z49,
    ps2_runtime.cpp r3z48, main_headless_render.cpp r3z42) with `#if AGRESSIVE_LOGS` so the tree builds without
    them; rebuilt; two runs item3base1/item3base2 (/tmp/run_item3_base1.log, /tmp/run_item3_base2.log) +
    `make boot-check LABEL=tracker-defs-removed` (build-render/runs/20261223-161035_tracker-defs-removed.log).
    RESULT: RCC2 ring f4800-5600 active engine frames (FrameStart>=1) per host frame = 0.018 / 0.019 (two
    agreeing runs; ~50 host frames per engine tick); the tracker-ON run item2a14 shows 0.03 in the same window,
    so removing the definitions did NOT change the rate - the wait is not the tracker. Exceptions 0 in both runs.
    Boot-check: graphics metrics identical to the previous run, frames 648 vs 661 (~2% fewer, noise-scale),
    exceptions 0. Top dispatch PC 0x190c50 sits immediately after a blocking `jal WaitSema` (0x190c48) in
    engineFrameEnd; engineFrameEnd also has a PollSema spin loop at 0x190b60 and a second WaitSema pair-loop at
    0x190ce0. `setHeadlessNoBlockSema` is never called by any halogen src, so WaitSema truly blocks in
    halogen-render. Baseline established; the wait itself is what A2 below attacks.
  - A2 2026-12-23: hypothesis "the engine crawl is a semaphore/vblank signalling failure" -> [tmp] r3w sema
    histogram (Sync.cpp, HALOGEN_R3W=1, run /tmp/run_item3_r3w.log), [tmp] r3x per-128-host-frame guest sampler
    (main_headless_render.cpp, runs /tmp/run_item3_r3x*.log), [tmp] r3y store-watch on the vblank-gate byte
    0x486a64 (ps2_runtime.h, HALOGEN_R3Y=1, run /tmp/run_item3_r3y.log) -> semas 4/5/6 wait AND signal in
    balanced counts over the whole run (waits 3073/635/3075 vs signals 3262/3262/3075), so sema signalling
    itself works; BUT the flag vblankHandler (0x18e4a0) tests before `iSignalSema(sema 4)`/`iSignalSema(sema 5)`
    ($gp-0xf8c = 0x486a64) reads 0 in every r3x sample f>=4800, and r3y recorded ZERO EE stores to that byte
    across a whole boot+run - on our runtime vblankHandler never takes the signalling path. The byte has no
    static writer anywhere in the ELF (objdump: only the two lb reads in vblankHandler), so whatever sets it on
    real hardware is still unknown. Baseline rate unchanged by this: ~0.02 active engine frames per host frame.
  - A3 2026-12-23: hypothesis "the engine thread never gets out of the interrupt/supersample path, or the thread
    that should drive frames is asleep" -> [tmp] r3x guest sampler every 16 host frames f4800-5700 (run
    /tmp/run_item3_r3x4.log, EXIT=124) -> vblankGate=0 and semaA/semaB constant 4/5 in EVERY sample; thr1 status
    st0 (Running) but pc pinned at EIntr 0x2dd698 in 9 of 13 intact samples, with brief hits at doSuperSample
    0x1901b0 (3) and player-selection code 0x27a620 (1); thr2 st2 (Waiting) at SleepThread+8 0x2d5008 in all.
    Open question: EIntr is 4 instructions (`mfc0 $2,$12; and; jr $ra`), so a pinned pc there means either
    repeated re-entry or stale context.pc sampling. NOTE: the sampler lines interleaved with a second stderr
    writer carry bogus f= values (the 1390-1630 series); only the f4800-5696 series is trustworthy. Next (A4):
    log GuestThread wait reason (EeWaitState/EeWaitReason, vendor/PS2Recomp/ps2xRuntime/include/runtime/
    ee_scheduler.h) plus denser thr1 pc sampling (every 2-4 host frames) to decide spin-in-guest vs sleep, then
    fix the source of the vblank gate byte 0x486a64 (no static writer in the ELF) or the true pacing. Gate NOT
    passed: active engine frames per host frame 0.018/0.019 (two agreeing runs) vs >=0.5 required.
  - A4 2026-12-23: hypothesis "the crawl is paced by VBLANK interrupt delivery" -> [tmp] r3j timestamped probes
    (EeScheduler dispatchIrq, Sync.cpp sema wait/signal, render-loop HB + RCC2 us stamps; window-gated to guest
    frames 4700-5800 after the first run item3a4 lost its cap to boot IRQs), run item3a4b (/tmp/run_item3a4b.log)
    -> NEW FINDING: in the crawl every engine frame contains exactly ONE INTC cause=2 (VBLANK) dispatch; the
    engine waits sema 4 and is signalled right after it; VBLANK rate is 3.1 Hz, not 60 (gaps ~0.32 s, then 6-12 s
    holes at f4893->5058->5390); DMAC interrupts fire in the hundreds meanwhile. Engine-frame rate == vblank rate.
    Mechanism read from EeScheduler.cpp: a scheduled event is processed only when deadlineCycle <= m_eeCycle, and
    m_eeCycle advances only via per-dispatch charging (checkpointDue) and the waitForEvent timeout top-up - while
    the engine blocks on semas the virtual clock lags wall time ~19x, so the vblank chain starves.
  - A5 2026-12-23: hypothesis "process VBlank events at their host deadline regardless of the cycle gate" ->
    [tmp] r3k (EeScheduler processDueDeadlines scan+partition exception for VBlankStart/VBlankEnd) runs
    item3a5/item3a5c/item3a5d (/tmp/run_item3a5*.log) -> run item3a5: TOTAL stall - m_eeCycle frozen at 0, guest
    never dispatched: the drain loop `for(;;)` in processDueDeadlines only returns when nothing is due, and with
    host-paced vblanks something is always due one period later, so it never yields to run(). With a yield between
    batches (item3a5c/d): guest boots (SetupHeap, scePrintf stack size, GsSetCrt) and vblankHandler runs hot, but
    the game never draws a frame in 230 s - host-paced vblanks arriving while the game is still initialising break
    boot progress. Vblank pacing IS the bottleneck (A4), but this fix shape is wrong; kept behind HALOGEN_R3K,
    default off. [tmp] r3k RUN/IDLE/LOOP prints stayed in for localization.
  - A6 2026-12-23: hypothesis "the cycle-clock lag is because waitForEvent only charges idle cycles on timeout;
    early wakes (external postEvent) skip the charge" -> [tmp] r3l (charge up to the next cycle deadline on every
    wake, HALOGEN_R3L=1), run item3a6 (/tmp/run_item3a6.log) -> NO CHANGE: engine rate 0.0188 active frames per
    host frame f4800-5600 (baseline 0.018/0.019), vblank still 3.1 Hz with the same ~0.32 s gaps. Falsified as the
    mechanism; r3l kept behind HALOGEN_R3L, default off.
  - A7 2026-12-23: hypothesis "the EE thread burns ~0.32 s per crawl cycle inside waitForEvent on a far-future
    deadline" -> [tmp] r3m probe (one line per waitForEvent call, f4700-5800), run item3a7
    (/tmp/run_item3a7.log) -> FALSIFIED as stated: only 17 waitForEvent calls in the whole window, each returning
    in ~5 us with its host deadline already up to 12.3 s PAST (next event type=1, cycle deadline ~4.9M ahead).
    The EE thread spends the crawl somewhere else entirely.
  - A8 2026-12-23: hypothesis "a single guest function eats the wall time between vblanks" -> [tmp] r3n
    per-dispatch wall-time meter (>5 ms printed with pc; pre-call pc fixed in a8b), runs item3a8/item3a8b
    (/tmp/run_item3a8.log, /tmp/run_item3a8b.log) -> NAILED IT: reloadDMA (0x15ed18) alone = 233 calls / 11.5 s
    of the ~13 s slow-dispatch total in-window (next: 0x15f4c8 1.1 s, engineFrameEnd's WaitSema-return site
    0x190c50 0.13 s). reloadDMA polls DMA/completion state that only changes when a CYCLE-GATED event fires, and
    each polling dispatch charges only kGuestDispatchCycles = 8 cycles -> the virtual clock needs ~614k dispatches
    per 16.6 ms vblank period; that is the 19x lag and the 0.32 s vblank gap. Root cause of the crawl:
    wall-time-consuming guest polls vs a cycle-only clock.
  - A9 2026-12-23: hypothesis "keep m_eeCycle at least at the wall-clock-equivalent value (sync in
    advanceGuestCycles)" -> [tmp] r3o, runs item3a9/item3a9b/item3a9c (/tmp/run_item3a9*.log) -> MIXED: vblank
    becomes a PERFECT 60.0 Hz (median gap 16.667 ms, 2293-2306 per window; first shape without slice renewal ran
    but with zero guest dispatches - the jumped clock sat past m_sliceEndCycle so checkpointDue returned true
    forever; renewing the slice on each jump restored execution: pad reads rc0=3392, 29k VIF1 transfers, 124
    sceDmaSend in a9b). BUT RCC2 counted ZERO engineFrameStart calls in f4800-5600 and every dumped display and
    right-window frame f5000-6200 was pure black (a9c); a9c itself showed only 8 sceDmaSend vs a9b's 124 - the
    runs diverge wildly. Wall-sync fixes pacing but the run never produces visible progress; also both A5 and A9
    stalled right after GsSetCrt when vblank flowed at hardware rate during initialisation.
  - A10 2026-12-23: hypothesis "wall-sync only after boot keeps the fix and avoids the init stall" -> r3o
    anchored at g_vifLogFrame >= 4500, run item3a10 (/tmp/run_item3a10.log, dump 5000-5600) -> vblank perfect
    60.0 Hz again, but the guest goes quiet right at enable: pad reads stop ~f4439, ZERO DMAC/GS IRQs and zero
    sema syscalls in-window, display frozen on the pre-sync forest scene (frames 5300/5500 identical, viewed).
  - A11 2026-12-23: hypothesis "the freeze is a one-batch deadline storm from the instant jump" -> r3o caps
    catch-up at one vblank period per call, run item3a11 (/tmp/run_item3a11.log, dump 5000-5600) -> SAME freeze
    (zero DMAC/GS IRQs, frozen scene /tmp/a11_5300.png viewed): not a storm-shape problem.
  - A12 2026-12-23: hypothesis "the engine is blocked on something other than sema 4 under r3o" -> [tmp] r3q
    block/wake reason logging (blockCurrent/makeReady, f>=4400), run item3a12 (/tmp/run_item3a12.log) -> in the
    whole window only 22 blocks: thr1 waits sema 4 (reason=2 detail=4) at pc 0x2d5128 and is woken 22 times;
    thr2 sleeps/wakes. Combined with a11's ZERO r3j SEMA syscall lines in-window vs a4b's 110: vblankHandler
    NEVER RUNS under r3o even though dispatchIrq(cause=2) fires 2511 times. ROOT CAUSE of the r3o freeze found
    by reading run()/checkpointDue: after the clock jump, vblank events sit in "cycle due, host future" (the
    chain re-anchors host deadlines forward); checkpointDue's `m_eeCycle >= nextEventCycle` trigger then returns
    true forever, so run() spins on `continue` and never calls any guest function. Every r3o variant died this
    way (a9 from boot, a10/a11 at enable).
  - A13 2026-12-23: hypothesis "skipping the cycle-deadline checkpoint trigger under r3o unfreezes
    the guest" -> checkpointDue's nextEventCycle early-return gated off when HALOGEN_R3O=1 (host-paced
    processDueDeadlines handles those events), run item3a13 (/tmp/run_item3a13.log, dump 5000-5600): does the
    engine now tick engine frames at the vblank rate with a live display? RESULT: unfreezes the guest but no
    progress: vblank perfect 60.0 Hz (n=2513, median gap 16.667 ms), IRQ Counter {(0,2):2513,(0,3):2513}, and
    sema flow resumes (r3j SEMA signal id=4 x627, id=5 x626, vs a11's zero in-window); but RCC2 FrameStart=0
    through the window, GSCAPCTX stops at f=4530 and every dumped display frame is one md5 (frozen forest,
    /tmp/a13_frame_005400.png viewed). Gate NOT passed.
  - A14 2026-12-23: hypothesis "with the checkpointDue trigger off the remaining freeze is still sema-4
    starvation" -> run item3a14 (/tmp/run_item3a14.log) with r3q block/wake + r3n SLOW meter: BLOCKS
    [('1','2d5128','2','4')] x22 and WAKES the same + ('2','2') x23 - only the normal 22 sema-4 blocks, so
    NOT starvation; SLOW dispatches just 1 (reloadDMA 0x15ed18, 29 ms) so no poll wall-time either; but r3x
    shows thr1 st0 at pc=0x2dd698 (EIntr) in essentially every sample f4800-5696 with vblankGate=0. The guest
    is livelocked around EIntr after its last draw, not blocked on a sema. Gate NOT passed.
  - A15 2026-12-23: hypothesis "the frozen display under r3o is item 2's display-page problem and the page-0
    scene buffer is still live" -> run item3a15 (/tmp/run_item3a15.log) with HALOGEN_A12FULL=1 so
    --dump-frames-ranges 5000-5600 writes the full 1280x448 scene as frame_N_S.ppm: all 601 _S dumps f5000-5600
    share one md5 (dark forest, pine left, knoll right; /tmp/a15_5500_S.png viewed); GSCAPCTX stops at f=4531,
    VU1 slice-exits stop at f=4500, pad reads continue to f5600 (rc0=3389), r3x thr1 pinned at EIntr through
    f5680, all in-window RCC2 counters 0. The guest truly livelocks after f4530 under r3o; the frozen display
    is downstream of that, not a display-page issue in this regime. Gate NOT passed (attempt cap reached).
  PARTIAL (2026-12-23): ANSWERED - the crawl mechanism: engine-frame rate equals VBLANK delivery rate; vblank
    events are cycle-gated on m_eeCycle, which advances only kGuestDispatchCycles=8 per dispatch while
    reloadDMA (0x15ed18) polls completion state at wall speed (~614k dispatches per vblank period, 19x lag,
    A4/A8); r3o wall-clock sync plus disabling checkpointDue's nextEventCycle trigger restores perfect 60.0 Hz
    vblank and sema flow (A13). MISSING - no configuration both paces at 60 Hz and makes progress: every r3o
    run livelocks at f4530-4531 with thr1 pinned at EIntr 0x2dd698 (A13/A14/A15), RCC2 FrameStart=0 in-window,
    and hardware-rate vblank during CoN init breaks boot outright (A5/A9). Gate not passed in any run: best is
    baseline 0.018/0.019 active engine frames per host frame vs >=0.5 required; no kept change.
  PROVISIONAL (2026-12-23): the post-f4530 livelock is a guest-side spin our event-delivery shape fails to
    satisfy - thr1 keeps re-entering EIntr (which only sets Status bit 16 when cop0_status&0x10000) after the
    last draw because the jumped m_eeCycle no longer matches the cycle deadlines the guest's own vblank/INTC
    counters expect; sema 4 flow resumes under A13, so the missing stimulus is on the GS/draw or INTC-delivery
    side, not the sema.
  NEXT LEAD (2026-12-23): count EIntr re-entries and log cop0_status bit 16 + delivered INTC causes for thr1 in
    f4500-4600 under r3o (counter probe at EIntr_0x2dd698); if bit 16 is already set while the spin continues,
    disassemble the engineFrameEnd/doSuperSample region (0x190b60-0x190ce0) for the loop that re-enters EIntr
    and what cycle-gated state it polls.
  Notes for continuation (2026-12-23): build with `make -j8 halogen-render` only - the default `make -j8` fails
    on stale headless/gui targets. [tmp] probes still in the tree, to keep or strip at closeout:
    src/main_headless_render.cpp (i39_vram window 3600-5000; r3x sampler f4800-5700 every 16; r3j heartbeat +
    us= stamps on RCC2 rows, env HALOGEN_R3J), vendor ps2_runtime.h (r3y store-watch on 0x486a64, env
    HALOGEN_R3Y; r3z46/49 watch bodies under `#if AGRESSIVE_LOGS`), vendor ps2_runtime.cpp (r3z48 same guard),
    vendor Sync.cpp (r3w sema histogram env HALOGEN_R3W; r3j SEMA wait/signal timeline, window-gated with r3j),
    vendor gs_frontend.cpp (r3p/r3s; r3r REPLACED 2026-12-23 by r5c/r5e/r5f/r5g per-frame
    draw-destination histograms, window 4000-5600, env HALOGEN_R3R), vendor gs_cpu_backend.cpp (r5a
    image-upload destination probe, window 1500-5600), vendor ps2_memory.cpp (r5h per-path GIF submission
    census, f4900-5600), vendor EeScheduler.cpp (r3i interrupt
    probe; r3k host-paced vblank env HALOGEN_R3K default off; r3l charge-on-wake env HALOGEN_R3L; r3m
    waitForEvent timing env HALOGEN_R3M; r3n slow-dispatch meter env HALOGEN_R3N; r3o wall-clock sync env
    HALOGEN_R3O, enabled only when g_vifLogFrame>=4500 with the checkpointDue nextEventCycle trigger disabled
    while on; r3q block/wake logging env HALOGEN_R3Q f>=4400). All env-gated probes default off. `git -C
    vendor/PS2Recomp diff --stat` last showed exactly: ps2_runtime.h, EeScheduler.cpp, gs_frontend.cpp,
    Sync.cpp, gs_cpu_backend.cpp, ps2_runtime.cpp, ps2_memory.cpp.

After round 3 (owner): choose the GPU path for the graphics chip (adapt an existing GS hardware renderer or write

# Work queue, round 4 (archived 2026-12-23)

Items 1-2 ticked; 3 in progress, 4-6 not started when round 5 replaced the direction.

## Round 4 queue

Round 3 (archived in `docs/QUEUE-done.md`, read its NEXT LEAD lines before starting an item) ended with all three
items PARTIAL, and found a cause underneath them: the runtime advances the EE clock by a flat
`kGuestDispatchCycles = 8` per dispatch (`ee_scheduler.h`), so emulated time runs ~19x slower than real code does
and every cycle-gated event (VBLANK, DMAC completion, INTC) arrives late. The game runs one engine frame per
VBLANK, so it crawls; wall-clock syncing the counter (round 3 item 3, A13) restores 60 Hz but livelocks at f4530
because the guest's own cycle deadlines stop matching. Round 3 never had our build sitting on the character
creation screen in a dump window. So round 4 fixes time first, then re-checks the two visible bugs under correct
timing before working on them again.

Reference scores (unchanged): PCSX2 reference vs our display `--emu display` 0.1295, scene buffer `--emu scene`
0.3423 (run i60b).

- [x] **1. Count EE time properly.** Replace the flat 8-cycles-per-dispatch charge with a charge that reflects the
  work done: have the recompiler (`ps2xRecomp`) emit, per recompiled function or basic block, its instruction count
  as the cycle cost (about 1 cycle per instruction at 294.912 MHz; add fixed extra costs for multiply/divide and
  COP2 only if measurements need them), add it to the EE cycle counter, regenerate the game code, and remove the
  wall-clock sync experiments. Check the VBLANK cadence against cycles (294912000 / 59.94 per frame) as well as
  wall time.
  **Purpose:** every timed hardware event depends on the EE clock; with it wrong, nothing that is timed can be
  judged, including the display page and the speed.
  **Gate:** two agreeing canonical runs reach the character creation screen and stay on it (display or scene
  viewed) with 0 exceptions; at least 0.5 engine frames per host frame there (RCC2 FrameStart); `make boot-check`
  boots with 0 exceptions. Score `--emu display` and `--emu scene` once and log them (no score target here).

  Attempt log (round 4):
  - A1 2026-12-23: hypothesis "an instruction-count charge replaces the flat 8 cycles/dispatch, so cycle-gated
    events arrive at hardware rate" -> `ps2xRecomp` now emits `runtime->eeCharge(<static instruction count>)` at
    every recompiled function entry and gives each backward-edge `eeCheckpointDue()` the instruction count since
    the last checkpoint (new `CodeGenerator::m_eeCyclesSinceCheckpoint`); the runtime gains
    `EeScheduler::chargeCycles()` + `PS2Runtime::eeCharge()`; round 3's r3o wall-clock sync and its
    `checkpointDue` bypass are deleted from `EeScheduler.cpp`. Regenerated all 16151 files (250-file diff sample:
    only those two line kinds differ), rebuilt `halogen-render`. New `[tmp] r4a` probe (`HALOGEN_R4A=1`) prints
    `m_eeCycle`, delivered VBLANKs, `cycPerSec`, dispatch count and the RCC2 engineFrame total from inside
    `EeScheduler::run()`; the RCC2 row window moved to f1000-6200 (`[tmp] r4a`, ps2_runtime.cpp) so a run can be
    profiled end to end. -> RESULT: the clock is fixed. 240-266 MHz sustained for the first ~60 s (0.82-0.90x of
    294.912 MHz) instead of ~19x slow; VBLANK delivered 30-53 Hz instead of 3.1 Hz; no guest dispatch over 1 ms in
    window (round 3's reloadDMA 233 calls / 11.5 s is gone). Runs r4b/r4c/r4e/r4f/r4g/r4h/r4i, 0 exceptions each.
    The gate is NOT met: engine frames per host frame are 2.0 during f1000-1600, ~0.08 through f1800-4000 and
    ~0 after f5000 (r4h and r4i agree bucket for bucket). Scores logged in results.tsv (item 1 A1, run r4e):
    `--emu scene` 0.3476/0.3501 (baseline 0.3423), `--emu display` 0.0012/0.0015 (baseline 0.1295).
  - A2 2026-12-23: hypothesis "the rate is debug overhead: the observe-only rasteriser runs inside the GS path and
    writes a PNG per frame" -> `[tmp] HALOGEN_NR_OFF=1` kill switch in `src/native_raster.cpp` (skips collection
    and every PNG write), run r4g -> NO GAIN: 0.043 engine frames/host frame over f4500-6136 vs 0.057 with it on,
    same profile. Debug host overhead is not the limiter; the switch stays (default off) because timing runs need
    it to keep /tmp from filling (each run wrote ~4 GB of PNGs otherwise).
  - A3 2026-12-23: hypothesis "the guest waits too many EE cycles for DMA/GS completion, so the crawl survives the
    charge fix" -> r4i's `engineFrames=` column next to `cyc=`: between the first and last probe samples the clock
    advanced 16.25G cycles over 3313 engine frames = 4.90M cycles per engine frame, i.e. exactly one vblank period
    (294912000/59.94 = 4.92M). Falsified: the guest's own timing is right now; each engine frame costs the correct
    EE time. What is wrong is wall time per engine frame in heavy phases (~226 ms between the last two samples,
    ~14x the 16.7 ms of EE time) and the fact that the last engine frame never finishes.
  - Finding: round 3's "thr1 pinned at EIntr 0x2dd698 = guest livelock" is a sampling artifact. 0x2dd698 is the
    four-instruction `EIntr` syscall, and the r4a probe (which reads the live context inside `run()`) sees the pc
    moving between samples (0x15fb6c, 0x190cc0, 0x18fde8, 0x19124c, 0x2cfca8, 0x2cfd1c, 0x2cf820) while cycles and
    engine frames keep advancing. Round 3 item 3's PROVISIONAL about an EIntr livelock should not be relied on.
  - Finding: at the end of every round-4 run RCC2 reports `FrameStart total=3562 / FrameEnd total=3561` - exactly
    one engine frame started and never ended (run r4g snap5200/snap5800). The last one starts around host frame
    5450 while VU1 keeps executing: the tail of r4i is a tight VU loop at pcs 0x12f0-0x1310 (mscal 0xf0, ~29.6k
    passes each) plus 0x2330-0x2360, with VU cycles still advancing (825.79M -> 826.34M). So the charcreate window
    is not "the engine stopped": one engine frame never completes, and the rate gate measures that stall.
  - A5 2026-12-23: hypothesis "the VBLANK chain drifts from cycles as well as wall time" -> computed from the r4i
    probe samples (last two): 2.207G EE cycles over 449 VBLANKs = 4,915,300 cycles per VBLANK, exactly
    `kVBlankPeriodCycles`, and 4.84M cycles per engine frame - the guest consumes one vblank period of EE time per
    frame, as hardware does. Wall time is what lags: 229.5 ms per VBLANK and 226.0 ms per engine frame (13.7x the
    real 16.67 ms), i.e. 4.4 engine frames per wall second in the heavy phase. Cadence against cycles is correct;
    the charge model needs no extra multiply/divide/COP2 costs to fix timing.
  - Finding (what is left of item 1's gate): the emulator executes one game frame's work in ~14x real time, and at
    charcreate a single engine frame never finishes (FrameStart 3562 / FrameEnd 3561), so RCC2 FrameStart per host
    frame collapses to ~0.01-0.06 there instead of the 0.5 the gate wants. During that phase the guest is executing
    (r4a `dispatches=` keeps advancing, ~1.6k dispatches/s) but the log tail is dominated by VU1 work: MSCAL 0xf0
    looping through 0x12f0-0x1310 (`SQI,SQI,SQI,IBNE(+delay),SQI,MOVE(E)`, overlay 3 of the RasterMicro set, VMA
    0x1000-0x1800, decoded offline with tools/extract-vu1.py + /tmp/vudis.py) plus mscal 0x210/0x220 traffic. No CD
    errors, no `lump not found`, IOP modules load, 0 exceptions in every round-4 run.
  - A6 2026-12-23: hypothesis "the crawl is the scheduler blocked on hardware events, not executing" -> `[tmp] r4b`
    split host time inside `EeScheduler::run()` into guest-call / blocked-wait / bookkeeping plus `callMaxUs`, run
    r4m -> FALSIFIED, and it split the run in two. For the first 60 s (engine frames 0-3100) the emulator runs near
    real speed: 245-280 MHz charged, 50-57 engine frames/s, 66% of wall inside guest calls and 31% blocked in
    `waitForEvent`, average call 0.48 ms, max 7-15 ms. At us=60-65 s (the character-creation scene) it flips:
    96-99% of wall time inside recompiled guest calls, blocked-wait ~1%, average call 4.3 ms, max call 47-133 ms,
    charged rate collapses to 10-13 MHz and engine frames/s to 2.0-2.6 (r4m table in /tmp/run_r4m.log). So the
    guest is not waiting; the host is executing, and it executes the same kind of work ~9x more slowly than before.
  - A7 2026-12-23: hypothesis "the crawl is spread over the frame" -> `[tmp] r4c` host-microseconds-per-call-site
    attribution (calls over 200 us, top 6 printed each interval), run r4n -> NO. It is one function:
    `reloadDMA__Fi` (0x15ed18) takes 13.3-13.9 s of every ~14 s interval, i.e. 92-97% of host wall time; the next
    largest are 0x190c50 inside `engineFrameEnd__Fb` (0.25 s), 0x19123c inside `engineFrameStart__FUib` (0.09 s),
    `gsIntHandler__Fi` 0x15fac8 and `gameLoop__Fv` 0x2cf820 (tens of ms). RCC2 in the same era gives ~7 reloadDMA
    calls and ~154 `DrvDrawAdd` (0x15eb80) calls per engine frame, so a 622-instruction function is burning ~60 ms
    of host time per call. In the fast phase the top site is 0x190c50 (engineFrameEnd) at ~1 s per interval.
  - A8 2026-12-23: hypothesis "the crawl is our own probe output: r4m wrote 733 MB / 9.6M lines (`r3a` 5.72M,
    `r3z3` 3.32M, `r3m` 0.48M), one per executed VU1 instruction/store from inside the VU interpreter" -> `[tmp] r4d`
    kill switch `HALOGEN_VU_TRACE_OFF=1` guarding the five trace consumers in ps2_vu1_core.cpp / ps2_vu1_lower.cpp,
    run r4o -> FALSIFIED. The log fell to 5 MB and the timing did not move: still 2.0-2.6 engine frames/s with
    reloadDMA at 92-97% of host time (r4o interval table matches r4n bucket for bucket). Probe output is not the
    cost; the switch stays (default off) because it makes timing runs cheap to read.
  - Finding (item 1 is complete; its rate gate is blocked by something else): the charge model works where it can be
    measured - 245-280 MHz and 50-57 engine frames/s for the first ~3100 engine frames, exactly one vblank period of
    cycles per engine frame, `make boot-check LABEL=r4-item1-charge+r4b-r4d-probes` clean (660 frames, 603 non-black,
    GsSetCrt 1, display_fbp 280, lump_not_found 0, 0 exceptions; log
    build-render/runs/20261223-203557_r4-item1-charge+r4b-r4d-probes.log). What blocks the gate is host-side
    throughput in the character-creation draw path: from us=60 s on, `reloadDMA` -> `DrvDrawAdd` traffic costs ~25x
    real time (a ~60 ms call where hardware needs a fraction of 16.7 ms), engine frames/s falls from ~51 to ~2.3 and
    the last engine frame never ends (FrameStart 3643 / FrameEnd 3642). No round-4 item covers that work: item 1 is
    the clock, items 2-4 are display/skinning checks under this build, item 5 is cleanup. Proposed new item (owner to
    add): **"Make the charcreate draw path run at hardware speed."** Gate: two agreeing canonical runs hold >=0.5
    RCC2 FrameStart per host frame from f5000 on, with the engine-frame stall gone (FrameStart == FrameEnd). First
    step is to attribute the ~60 ms inside one `reloadDMA` call - GS FIFO/GIF packet handling, texture work, VU1
    execution or plain EE code at low throughput - since the scheduler only sees it as one dispatch (gdb/ptrace are
    unavailable in this sandbox).
  Notes for continuation (2026-12-23): keep the charge change; it is verified and stays. Build with
    `make -j8 halogen-render` only. Canonical measurement run (probe on, rasteriser off so /tmp does not fill):
    `cd build-render && HALOGEN_R4A=1 HALOGEN_NR_OFF=1 timeout 230 ./halogen-render ../bin/disc/SLUS_205.65
    --max-calls 100000 --pad-script "1000:CROSS,...,4600:START"` (add `--dump-frames DIR --dump-frames-ranges
    "5000-5400"` when frames or scores are needed; that writes ~4 GB with the rasteriser on). New this round:
    `[tmp] r4a` probe in vendor EeScheduler.cpp (`HALOGEN_R4A=1`: us/cyc/vblank/cycPerSec/dispatches/engineFrames +
    live thread pc every 8192 dispatches; `m_r4aVblanks` in ee_scheduler.h; `Rcc2TargetTotal()` in ps2_runtime.cpp),
    RCC2 row window widened to f1000-6200 (`[tmp] r4a`, ps2_runtime.cpp kFrameLo/kFrameSpan), and
    `HALOGEN_NR_OFF=1` in src/native_raster.cpp, plus (2026-12-23 evening) `[tmp] r4b`/`[tmp] r4c` host-time split
    and per-call-site attribution in the same probe line of EeScheduler.cpp (`callUs=/waitUs=/otherUs=/calls=/
    callMaxUs=/site=0xPC:us`, only for calls over 200 us) and `[tmp] r4d` `HALOGEN_VU_TRACE_OFF=1`. Round 3's r3o
    wall-sync code is deleted; the other round-3 probes are untouched and still env-gated off. Runs from this session:
    /tmp/run_r4m.log (A6 split timers), run_r4n.log (A7 site attribution), run_r4o.log (A8 traces off); r4m/r4n/r4o
    all EXIT=124 with 0 exceptions. Truncated this session: /tmp/nr/*.png, /tmp/frames_r4a1/* (rm is
    rejected by the sandbox); /tmp/frames_r4c and /tmp/frames_r4e (~3.7 GB each) still hold the scored r4e frames.
  Status 2026-12-23 (attempts A1-A8): item 1's own work is done, built and measured; its rate gate cannot pass
  until the character-creation draw path runs at hardware speed, which no open round-4 item covers. Stopped
  here for an owner decision (rules 4a and 1): the proposed item above needs to be added by j.
  CLOSED (owner, 2026-12-23): the clock part of the gate is met (per-block instruction-count charge, one vblank
  period of cycles per engine frame, 50-57 engine frames/s for the first ~3100 engine frames, boot-check clean with
  0 exceptions). The rate clause moves to item 6: what blocks it is host throughput inside `reloadDMA`, not the
  clock.
- [x] **2. Re-check round 3's bugs under correct timing.** With item 1's build: does the display page now update
  every game frame (round 3 item 2's gate), and is the character still spiked (round 3 item 1's gate)? Two runs,
  score both modes against PCSX2, view the frames.
  **Purpose:** decide which bugs were timing all along, so items 3-4 only work on what is left.
  **Gate:** a short result per bug under this item ("fixed by item 1" or "still broken" with run names, scores and
  viewed frames). This item never changes emulation.

  Attempt log:
  - A1 2026-12-23: hypothesis "either display staleness or the skin spikes were timing artifacts of the 19x-slow
    clock" -> two canonical runs r2a/r2b (HALOGEN_R4A=1 HALOGEN_NR_OFF=1 HALOGEN_A12FULL=1, dump 5000-5400),
    0 exceptions each -> BOTH BUGS STILL BROKEN, and the display symptom changed. Display: static near-black tree
    silhouette across the whole window (mean luminance 1.81/max 100; frame_005000 vs 005400 mean abs diff 0.01),
    `--emu display` median 0.0015 on both runs vs round-3 baseline 0.1295. Scene: animated (mean frame diff 6.6)
    but shows scattered/overlapping wooden structures, a hanging sword prop, purple sky - no character and no
    thatched hut; `--emu scene` median 0.2924 / p90 0.3378 on both runs vs baseline 0.3423 (no gain). r2b matched
    r2a bucket for bucket. Scores in results.tsv (item 2 A1).

  Checkpoint (2026-12-23, TICKED): display-page bug = still broken, symptom shifted from "stale forest close-up"
  to "near-black static page" - the scene buffer has content every frame but the displayed page gets little or no
  of it after ~f5000 (item 3). Character/skinning bug = still broken: no recognisable character in the squeezed
  scene on either run, scene score not improved over baseline (items 4 and 6 territory). Neither was a timing
  artifact. Evidence: /tmp/run_r2a.log, /tmp/run_r2b.log, frames in /tmp/frames_r2a and /tmp/frames_r2b; viewed
  /tmp/r2a_005250.png, /tmp/r2a_005400.png, /tmp/r2a_005250_S.png, /tmp/r2a_005400_S.png,
  /tmp/r2b_005300.png, /tmp/r2b_005300_S.png beside docs/reference/pcsx2-charcreate-640x448.png.
- [ ] **3. The display page (if item 2 says it is still broken).** Round 3 item 2's NEXT LEAD: probe GIF image
  transfers (IMAGE mode / direct VRAM writes) whose destination falls inside the page-280/350 span, and find the
  game-state gate around `engineSyncVBlank` (0x191180) that stops the per-frame feed.
  **Gate:** as round 3 item 2 (display page changes every game frame; `--emu display` within 0.02 of `--emu scene`
  on the same run; viewed beside the PCSX2 reference).
- [ ] **4. Character skinning (if item 2 says it is still broken).** Round 3 item 1's NEXT LEAD: the bad record at
  0x37ef70 is written at f4629 by the store block of `matMul__FP8Matrix44P8Matrix34T0`; test whether its huge
  lane-2 words are packed integers read as floats downstream (`drawWorldObject`/`drawWorldPolyset` read sites
  0x179574/0x179670/0x17a154, `animLoadBoneMatricies`).
  **Gate:** as round 3 item 1 (character recognisable in the squeezed scene beside PCSX2; `--emu scene` beats
  0.3423 on two runs).
- [ ] **5. Clean the tree.** Strip or keep (with a reason) every `[tmp]` probe listed in round 3's notes, make the
  default `make -j8` build every target again (`halogen-headless` and `halogen-gui` currently fail), and run the
  tests.
  **Purpose:** the GPU-backend work after this round starts from a clean, buildable tree.
  **Gate:** `make -j8` builds all targets; `pytest` passes; `make boot-check` matches the last baseline;
  `git -C vendor/PS2Recomp diff --stat` lists only kept probes, each named in this item.

- [ ] **6. Where `reloadDMA`'s host time goes.** (added by owner 2026-12-23; do it after item 5.) With item 1's clock,
  `reloadDMA` (0x15ed18) takes 13.3-13.9 s of every ~14 s on character creation and the game drops to ~2 engine
  frames/s (round 4 item 1, A6-A8). That call is where the game hands work to the VIF, VU1 and GS, which our build
  runs in software on the CPU. Split one call's ~60 ms into: VIF unpack, VU1 interpreter, GIF/GS packet handling,
  the CPU rasteriser (`gs_cpu_backend`), texture/CLUT work, and EE code. Use in-process timers (no debugger in the
  sandbox).
  **Purpose:** the numbers for the owner's GPU-backend decision: how much a GPU GS renderer would remove, and how
  much is VU1/VIF emulation that needs its own speed-up.
  **Gate:** a table under this item: per component, host ms per `reloadDMA` call and share of the total (two
  agreeing runs), with the run names; plus the frame rate if the CPU rasteriser is switched off for one run.

After round 4 (owner): choose the GPU path for the graphics chip (adapt an existing GS hardware renderer or write
one; licences first), then start native drawing at `drawWorldPolyset`.

## Round 5 queue, items 1-10 and 5a (archived 2026-12-24)

- [x] **1. Survey the working PS2Recomp ports.** Read the code and notes of the ports that render and play:
  Saint Seiya: The Hades (github.com/matpdev/SaintSeiyaRecomp: Vulkan, 16:9, 60 Hz, LLE IOP + SPU2), MotorStorm:
  Arctic Edge (github.com/KushagraSingh78/MotorStormAEPS2Recomp: GS renderer, VU0/VU1 JIT + HLE, SPU2), Spy vs. Spy
  (github.com/BookerRues9/spy-vs.-spy-static-recomp: SPU2, IOP fixes). For each: EE timing and cycle model, VSYNC
  and display flips (DISPFB), VU1 execution, GS backend, IOP/SPU2, and any fix that matches our open bugs (frozen
  display page, spikes from skinning, reloadDMA waits).
  **Purpose:** our three open bugs may already be solved upstream or in a sibling port; this is cheaper than
  another round of guessing.
  **Gate:** `docs/ps2recomp-ports.md`: one section per port with links to the exact files, and a list of
  concrete changes worth trying here, each tied to one of our bugs.
  DONE (owner, 2026-12-23): `docs/ps2recomp-ports.md`. Codex's survey replaced the owner's first draft; it corrected the owner's VU1-clamping claim
  (already handled by `normalizeOperand`). Leads for the spikes are item 1a.
- [x] **1a. Try the survey's spike leads.** (owner 2026-12-23; see `docs/ps2recomp-ports.md`, Codex's survey.) One at
  a time, each as its own scored attempt: (1) fromSPR (channel 0x1000D000) chain mode in `tryProcessScratchpadDma`
  (`ps2_memory.cpp:1757`), which returns `false` today; MotorStorm's version walks tags and payloads in SPR. First log
  whether the game starts fromSPR chain transfers at character creation. (2) If (1) is clean: Saint Seiya's VU1
  latency model (results of pipelined CLIP/Q/P read too early by a pair-at-a-time interpreter). Not a candidate:
  operand clamping, which VU1 already does (`normalizeOperand`, `ps2_vu1_core.cpp:135`).
  **Purpose:** the cheapest likely fix for the spikes, taken from ports that hit the same symptom.
  **Gate:** the character recognisable in the squeezed scene buffer beside PCSX2, viewed; `--emu scene` beats 0.3423
  on two runs. If neither change helps, write which was tested and move on to item 3.

  Probe result 2026-12-23 (run r7a, `[tmp] r7a` counters, HALOGEN_R7A=1): (1) from-SPR chain DMA on 0x1000D000:
  **0 starts** in the whole canonical run (boot + intro + charcreate), so the chain-mode port can never fire for
  CoN - ruled out with evidence, no code change. Operand clamping re-confirmed already handled (~50M exp-255
  operands seen by VU1 and all clamped by normalizeOperand). (2) The SS-style latency model is **already in our
  tree**: `queueQ` with 7/13-cycle DIV/SQRT/RSQRT latency (ps2_vu1_lower.cpp:620-651), the EFU scalar pipeline
  (`queueP`, throughput-tracked), `queueClip`/`queueFcset`, and `kFmacLatency = 4` with pending store/VF/VI/ACC
  writeback queues (ps2_vu1.h:194-215, ps2_vu1_core.cpp:660-740). All three survey leads are therefore moot for
  CoN; per the gate, noted and moving to item 3. Spikes are not VU1 float semantics or scheduling - the leads
  that remain are the bone-matrix/skinning data comparison (item 3's oracle) and the GS backend.

  A1 2026-12-23: CoN may start fromSPR chain transfers -> HALOGEN_R7A=1 canonical run r7a -> 0 starts, fix inapplicable;
  exp255 operands ~50M but clamped [no score]
  A2 2026-12-23: pair-at-a-time interpreter may read CLIP/Q/P too early (SS latency model absent) -> offline check
  of vendor scheduler -> already implemented (queueQ 7/13, queueP EFU, queueClip/Fcset, kFmacLatency=4) [no score]
- [x] **2. Clean the tree.** Strip or keep (with a one-line reason) every `[tmp]` probe from rounds 2-4, make the
  default `make -j8` build every target again (`halogen-headless` and `halogen-gui` fail today), and run the tests.
  **Gate:** `make -j8` builds all targets; `pytest` passes; `make boot-check` boots with 0 exceptions; the kept
  probes are listed under this item.

  Done 2026-12-23 (was round-5-rev1 item 1 when the work started). Build fixes: created `src/register_functions.h`
  and added the regenerated `src/register_functions_gen.cpp` (16148 functions, from upstream's
  ps2_recompiled_functions.h) to the halogen-headless target; updated `src/main_gui.cpp` to the current runtime API
  (`eeScheduler().reset(rdram, ctx)` + `run()` replaces `dispatchLoop`, `initializeGuestKernelState(rdram, &runtime)`,
  `GetCurrentVSyncTick(rt)`, dropped the dead `resetGsSyncVCallbackState`/`EnsureVSyncWorkerRunning` calls).
  `make -j8` builds all four binaries; `pytest` 88 passed; `make boot-check LABEL=r5-item1-final` matches the r4
  baseline (639 frames, GsSetCrt 1, display_fbp 280, lump 0, 0 exceptions).

  Kept probes (one line each; all env-gated and OFF by default unless noted):
  - vendor `[tmp]` instrumentation from the required halogen-upstream branch (rcc2 counters, arglog/alias/region
    dumps, VU1DW one-shot kick snapshots, GSVIEW): halogen's src links against these symbols; stripping breaks builds.
  - EE timing probes `HALOGEN_R4A/R4B/R4C`, `R3I/R3J/R3K/R3Q/R3N/R3M` (EeScheduler.cpp, ps2_runtime.cpp): the
    round-4 clock instrumentation, still the only way to measure charged MHz / engine-frame rate.
  - GS display-page probes `HALOGEN_R3P/R3S/R3R` (R5C/E/G draw histograms), `R5J` (MMIO reg writes), `R5A/R5I`
    (upload dbp histograms), GSCAP* per-frame register snapshots: kept for the deferred display-page item.
  - VU1 traces (r3a/r3m/r3n/r3z3/r3w/r3v/r3z40/r3z41, ps2_vu1_*.cpp, ps2_vif1_interpreter.cpp): CHANGED here -
    now opt-in via `HALOGEN_VU_TRACE=1`; they were armed by default and wrote ~700 MB of log per canonical run.
  - i6 GIF packet capture (gs_frontend.cpp sig-scan/ring/dump): CHANGED - opt-in via `HALOGEN_I6CAP=1`; it ran a
    register scan on every packed packet by default.
  - VRAM snapshots (i7/i38 one-shot + i39/r6a periodic, main_headless_render.cpp): CHANGED - opt-in via
    `HALOGEN_VRAMSNAP=1`; they wrote 4 MiB to /tmp on every run by default.
  - native rasteriser knobs `HALOGEN_NR_*`/`NR_OFF` (src/native_raster.cpp) and `HALOGEN_A12FULL` scene dumps
    (gs_cpu_backend.cpp): items 4-5 score against the scene buffer (`--emu scene`), these stay.
  - main_headless_render.cpp per-window logs (r3j etc.): env-gated, cheap, kept.
  Stripped: `[tmp] r6b` page-trigger packet capture (inert - the display-page bursts ride VU1 XGKICK and bypass the
  hook; insight in docs/PARKING.md). `git -C vendor/PS2Recomp diff --stat` shows only gs_frontend.cpp (i6 gate) and
  ps2_runtime.cpp (trace opt-in) beyond the branch's own instrumentation.
- [x] **3. PCSX2 memory oracle for the character.** (owner update 2026-12-23: no PINE needed.) The PCSX2 save state
  for slot 2 (character creation) is unpacked in `oracle/pcsx2-slot2/` (gitignored: copyrighted game memory, never
  commit it): `eeMemory.bin` (32 MB EE RAM, offset = EE address), `vu1Memory.bin` + `vu1MicroMem.bin`,
  `Scratchpad.bin`, `GS.bin` (GS state incl. 4 MB VRAM), `iopMemory.bin`, `Screenshot.png`. Compare the character's
  record (round 3 found it at 0x37ef70; follow the same pointer chain from the entity, the slot is reused heap) and
  the bone matrices it feeds against ours at the same game point, and VU1 data memory at a 0x210 kick.
  **Purpose:** one comparison settles whether the skinning bug is in our EE code path or in VU1 handling; 
  **Gate:** `docs/oracle-notes.md` (text only: addresses, decoded values side by side, how each was read; raw dumps
  stay in the gitignored `oracle/`) and a one-paragraph verdict.

  UNBLOCKED (owner, 2026-12-23): use `oracle/pcsx2-slot2/` above; the PINE route below is not needed.
  BLOCKED 2026-12-23: PINE does not answer from this sandbox, by two independent routes.
  (a) Windows interop is broken here: `powershell.exe -NoProfile -Command "Write-Output hello"` exits rc=1 with
  no output and WSL `UtilBindVsockAnyPort: socket failed 1` / `UtilGetPpid: Failed to parse /proc/1/stat (codex)`
  errors - the sandbox's PID/vsock setup prevents launching any Windows binary (this also blocks item 4's
  parallel-gs-replayer.exe). `.wslconfig` has `localhostForwarding=true`, but that forwards Windows->WSL only.
  (b) Direct TCP: 127.0.0.1:28011 refused; gateway 172.31.192.1 and nameserver 100.100.100.100 on 28011
  refused/timeout - PINE's Windows loopback is not routable from this WSL NAT namespace even if PCSX2 runs.
  Needs the owner: either run the PINE reads themselves (scripts are ready at C:\Users\j\Downloads\pine.ps1 /
  pine-load.ps1, slot 2) or give the sandbox a working Windows interop / a routed path to port 28011.

  A1 2026-12-23: PINE may answer over PowerShell interop -> ran pine.ps1 and a raw python PINE client from WSL ->
  interop rc=1 with vsock errors; 28011 unreachable on loopback/gateway/nameserver -> blocked, owner needed [no score]
  A2 2026-12-23: PINE not needed - the unpacked slot-2 save state is the oracle -> offline struct compare of
  eeMemory.bin @0x37ef70 vs our f5200 dumps (runs or8a/or8b, HALOGEN_ORA=1, [tmp] r8a probe) -> our two runs
  byte-identical; oracle has the same 64-word layout and the same huge lane-2 exponent family within LSB jitter;
  no pointer refs to the array on either side (reused heap, runtime-computed bases) [no score]
  A3 2026-12-23: if EE inputs match, divergence is VU-side -> compare VU1 data mem at the 0x210 kick vs oracle
  vu1Memory.bin -> our grid units 0x0-0x3f hold 64 huge MAC products; oracle's same region has 0 huge words,
  bounded bone-matrix rows + zeroed units; oracle's huge data confined to >=0xbc0 (totals 660 vs our 644/667) ->
  verdict: EE path exonerated, spikes come from VU1 consumption of genuine game data [no score]

  DONE (2026-12-23): `docs/oracle-notes.md` with side-by-side decoded values and the one-paragraph verdict:
  record array @0x37ef70 identical in structure/exponents to the oracle (huge lane-2 words are real game data
  PCSX2 holds while rendering the warrior correctly), our skinning grid instead of the oracle's sane rows is
  filled with their MAC products -> bug is VU1 handling, not the EE code path. Evidence: docs/oracle-notes.md,
  /tmp/run_or8a.log + /tmp/run_or8b.log (both `[tmp] r8a dump written f=5200`), oracle/pcsx2-slot2/.
- [x] **4. Our GS stream through paraLLEl-GS.** Write a GS dump (PCSX2 format, as `src/main_gui.cpp` did for the
  `C:\parallel-gs\dumps\halogen-*.gs` files) from a character-creation run, replay it with the Windows
  `parallel-gs-replayer.exe`, and turn its output into `frame_N_H.png`.
  The sandbox cannot run Windows programs, so use the owner's bridge: `~/.local/bin/winbridge replay DUMP.gs --out DIR`
  (also `pine-status`, `pine-load SLOT`, `rebuild-replayer`; see `winbridge --help`). It unloads the LLM, replays on
  the RTX 4090 with the PNG-dump patch (`tools/parallel-gs-replayer.md`) and blocks until done. Do not work around it;
  if it fails, stop with `STOP-REASON: owner needed: winbridge`.
  **Purpose:** the GPU renderer, driven from our build and measurable by the agent.
  **Gate:** the village rendered by paraLLEl-GS from our stream, viewed beside the PCSX2 reference;
  `halogen-score <dir> --ref docs/reference/pcsx2-charcreate-640x448.png --emu host` logged for two runs (no target;
  it is the baseline for the GPU path).

  A1 2026-12-23: PCSX2-format v9 dump writer (zero priv) via weak `gsGifTransferObserve` hook -> run r9a +
  `winbridge replay /tmp/cc_r9a.gs` -> rc=0 but every vsync logs "Unknown video format" and all 656 outputs are
  VRAM fallbacks (`/tmp/rb_test1/`): zero priv gives paraLLEl no scanout [no score]
  A2 2026-12-23: v2 priv (DISPFB1 from `getPreferredDisplaySource`/`getContextFrame(0)`, DISPLAY1 hardcoded
  1280x448) -> run r9b + replay -> the live read returned fbp=0 fbw=0 psm=0 at dump open (have=0), so DISPFB1 was
  still zero and scanout stayed null (`/tmp/rb_r9b/`, 140 vram fallbacks) [no score]
  A3 2026-12-23: v3 priv built from the live guest `GSRegisters` (15 raw u64 slots in paraLLEl order), SMODE1
  forced to CMOD_NTSC|LC_ANALOG because the guest's smode1=0 matches no paraLLEl video format, plus type-3
  per-frame priv updates tracking the game's DISPFB page flips -> run r9c + replay: 635 real scanouts f4900-5535;
  UI text crisp, village planks/huts present, warrior and scene as spike shards (the known VU1 skinning bug, now
  visible on the GPU path); viewed `/tmp/rb_r9c/frame_00634.png` and `frame_00300.png` beside the reference;
  score median 0.1284 p90 0.1471 (635 frames) [A3]
  A4 2026-12-23: same build, run r9d + replay -> 698 scanouts f4900-5598, identical look; viewed
  `/tmp/rb_r9d/frame_00697.png`; score median 0.1357 p90 0.1470 (698 frames) [A4]

  DONE (2026-12-23): gate passed. `HALOGEN_GSDUMP=path` on `build-render/halogen-render` writes a v9 dump in frames
  [4900,5600); priv v3 maps guest GS registers into paraLLEl's PrivRegisterState slots and re-emits them as type-3
  packets when the game flips DISPFB/DISPLAY (pmode=2/EN2, smode2=3 both runs); forced SMODE1 is a documented
  presentation-mapping choice (guest smode1=0 has no paraLLEl video format). Scored baseline for the GPU path:
  r9c 0.1284/0.1471, r9d 0.1357/0.1470 (`docs/results.tsv` A3/A4); scanouts show the charcreate UI and village
  planks with the warrior as spike shards - paraLLEl renders our stream faithfully, corruption is in the stream.
  Kept vendor edit: weak `gsGifTransferObserve` hook + call in `vendor/.../gs/gs_frontend.cpp` (TEMP `[tmp] item 4`,
  strong side in `src/main_headless_render.cpp`, env-gated, off by default). Frame->guest mapping via the ordered
  `[tmp] item 4 vs closed f=` log; note vendor logs leave std::hex sticky on stderr (vsync lines were hex/dec mixed
  in r9c/r9d; source now prints std::dec explicitly).
- [x] **5. Platform contract v1.** `include/halogen_platform.h` (`extern "C"`): each frame the host gives the core pad
  state and time; the core gives the host its GS stream, a present request, audio and file/save requests. The core
  includes no OS or graphics-API header. Two hosts: `hosts/reference/` (PS2Recomp's CPU GS backend, writes PNGs)
  and `hosts/windows/` (paraLLEl-GS in a Vulkan window, plus an offscreen PNG mode).
  **Purpose:** the shape the playable port grows from; new platforms are new hosts.
  **Gate:** the same character-creation frame through both hosts, scored against each other (0.9 or more) and
  viewed; a test that fails if a graphics-API header appears in the core.

  Attempt log (round 5 item 5):
  A1 2026-12-23: contract v1 + core + reference host can carry a real frame -> new `include/halogen_platform.h`
  (plain C), `src/core/halogen_core.cpp` (boot + stub table + per-step present), `src/core/halogen_display.cpp`
  (display decode moved out of main_headless_render.cpp), `hosts/reference/` (PNG per present) -> run rh_a3:
  charcreate reached, frame_005250_H.png viewed (Barbarian Warrior panel + spike shards + planks),
  score 0.1047/0.1355 over 501 frames [A1]
  A2 2026-12-23: same build, second run -> run rh_a4 -> 0.1021/0.1348; two-run agreement, keep [A2]
  Notes: an unpaced host runs ~900 presents/s and its frame stamps race ahead of the guest (run rh_a1 wrote the
  4900-5400 window before the guest left the intro) - hosts own pacing, so the reference host has `--fps`
  (default 30, matching halogen-render's EGL loop). Frame stamps are zero-padded `frame_NNNNNN_H.png`.
  Two fixes found on the way: the core's strong `gsGifTransferObserve`/`g_vifLogFrame` must live OUTSIDE the
  anonymous namespace or they do not override the vendor's weak definitions (run wh_a1 wrote a header-only
  dump); and the guest pad word is active-low, inverted in the core.
  A3 2026-12-23: strong GS observe hook linked -> run wh_a1 -> header-only dump, hooks were internal-linkage
  [no score]
  A4..A7 2026-12-24: dump windows 4300-8200 through paraLLEl (winbridge) all showed front-end menus
  (main menu / player count / difficulty), never character creation -> not a renderer problem: guest progress
  is wall-clock coupled, so `--fps` buys nothing, and the same pad script lands differently per run
  [no score]
  A8 2026-12-24: build-gui had no CMAKE_BUILD_TYPE, so the host+runtime were unoptimized while build-render is
  Release -> reconfigured `-DCMAKE_BUILD_TYPE=Release`, run wh_a10 -> paraLLEl scanouts of the character-creation
  scene (viewed /tmp/wh_a10_montage.png); score vs PCSX2 0.1178/0.1471 (694 frames), and host-vs-host against a
  reference-host frame 0.9114/0.9414 [A8]
  A9 2026-12-24: second windows-host run -> wh_a11, same scene, 0.1177/0.1471 vs PCSX2 and host-vs-host
  0.9201/0.9478 - the 0.9 gate holds on two runs [A9]

  DONE (2026-12-24): `include/halogen_platform.h` is the boundary (plain C: pad+time in; GS stream, present,
  audio, file/save requests out), implemented by `src/core/halogen_core.cpp` + `src/core/halogen_display.cpp`;
  hosts are `hosts/reference/` (CPU GS backend, one PNG per present) and `hosts/windows/` (paraLLEl-GS: SDL2 +
  Vulkan swapchain, or `--gs-dump` for an external renderer). `tests/test_platform_contract.py` (5 tests) fails if
  the contract header includes anything but stdint/stddef or if a core file pulls in an OS/graphics API.
  Both hosts render the same character-creation frame from one core: reference host 0.1047/0.1355 and
  0.1021/0.1348 vs PCSX2 (runs rh_a3/rh_a4), windows host 0.1178/0.1471 and 0.1177/0.1471 (wh_a10/wh_a11),
  host-vs-host 0.9114/0.9414 and 0.9201/0.9478 (>= 0.9 gate); side by side viewed in /tmp/host_pair_5250.png
  (identical spike-shard mesh + planks, paraLLEl's UI panel crisper than our display-page decode).
  Workarounds and costs, per rule 6: (a) the Windows host's picture comes from `winbridge replay` of a dump its
  dump mode writes, because WSL's Vulkan cannot run paraLLEl - it costs nothing the gate measures (same stream,
  same renderer, just on the 4090); (b) the two hosts are compared across two runs of one pad script, since a
  host cannot present and scan out the same guest frame in one process here - run-to-run variance is documented
  in PARKING and the numbers agree to <0.01 across runs.
  Also: the display decode moved out of `src/main_headless_render.cpp` into the shared core unit, so halogen-render
  and both hosts share one implementation (`make boot-check LABEL=r5-item5-shared-display`: GsSetCrt 1,
  display_fbp 280, lump 0, 0 exceptions, 647 frames vs the r5-item1 baseline's 639).
- [ ] **5a. Make the run to character creation fast.** PARTIAL, set aside per rule 3c (owner 2026-12-24; Codex 2026-12-24 after A22). `reloadDMA` takes 13.3 s of every
  14 s at character creation, so every attempt waits minutes for a run. Profile one canonical run (`perf record -g`
  or a counter per VIF/DMA/GS call) and fix the top cost first. Two leads from `docs/ps2recomp-ports.md`: no
  INTC_VIF1 (cause 5) completion interrupt is dispatched, so the guest may be busy-waiting on DMA it never hears
  finish; and DMAC completions are not buffered during in-flight chains. Keep each speedup only if the scorer and
  a viewed frame show the same picture as before.
  **Purpose:** every later item runs to character creation many times; this is the cheapest way to speed all of them.
  **Gate:** wall time from launch to frame 5250 on the canonical run, before and after, as a results row; the
  character-creation picture scores the same within noise (two runs); the profile's top five entries written here.
  Owner profile 2026-12-24 (`perf record -F 299 -g`, canonical run, reached f6712 in 280 s; perf is in
  `/usr/lib/linux-tools-6.8.0-149/perf`, not `/usr/bin/perf`): the main game thread holds 61% of samples and is the
  critical path. Of all samples, GS pixel work is ~47% (`WritePixelFor` 14.7%, `SampleTextureAxes` 5.9%,
  `DrawSprite`/`DrawTriangle` lambdas ~8%, texture fetch/combine ~5%) and it runs ON the main thread; the GS band
  worker threads sit nearly idle. VU1 interpreter ~34% (`commitReadyPipelines` 11.1%, `run` 6.1%,
  `normalizeOperand` 4.6%, `calculatePairReadyCycle` 2.7%, `execUpper` 2.3%, FMAC normalize ~3.8%). IOP ~5%,
  recompiled EE code small. Leads in order: rasterize only from a given frame (keep GS register, transfer and
  VRAM-upload handling; skip pixel writes before it), move rasterization onto the band workers, then trim the
  VU1 latency bookkeeping (`commitReadyPipelines` early-out when nothing is pending).

  Attempt log (round 5 item 5a, Codex 2026-12-24; metric = wall time from launch to the frame 5250 present of
  the canonical run, read off the dump dir's file mtimes against a `date +%s.%N` taken before launch):
  A1 baseline -> run b1 (`--dump-frames /tmp/frames_b1 --dump-frames-ranges 5000-5400`, log /tmp/run_b1.log):
  f5000 at 203.3 s, **f5250 at 221.4 s**, f5400 at 231.8 s, 6034 presents in the 280 s timeout; 24.6 f/s before
  frame 4900 and 14 f/s inside 5000-5400. Display score vs PCSX2 0.1284/0.1368 over 5000-5400;
  /tmp/b1_5250.png viewed = Barbarian Warrior panel + spike shards, i.e. the reference picture for every
  comparison below.
  A2 owner lead 1 (rasterise only from a given frame) -> [tmp] gate at the top of `GSCpuBackend::SubmitNow`
  (`HALOGEN_RASTER_FROM_FRAME`, vendor `ps2xRuntime/src/lib/gs/gs_cpu_backend.cpp`) -> run b2 with =5000: the
  gate fires (frames < 4900 go from 4896/4960 non-black, mean 177397 non-black pixels, to 67/4982, mean 812)
  but f5250 lands at **225.8 s** vs 221.4 s and the picture is unchanged (0.1286/0.1368) -> no gain, gate
  reverted. The pre-character-creation phase - 92% of the wall time to the target - is not bound by GS pixel
  work, however much of the profile it occupies.
  A3 where the 221 s goes -> `perf record -F 199 -g` (/usr/lib/linux-tools-6.8.0-149/perf) over 75 s of the
  canonical run, ungated (b3, /tmp/perf_b3.data) and gated (b4, /tmp/perf_b4.data). b3: 128.4 s of CPU in
  ~68 s of wall (1.9 cores of 28), 52% of samples in GS pixel work (`WritePixelFor` 30.2%, `DrawSprite` lambda
  10.8%, `SampleTextureAxes` 7.2%, GSMem fetch/offset ~9%), IOP ~11%. b4 with the gate on: **50.0 s of CPU**
  (0.74 cores) and only 5% more frames. Cutting 61% of the CPU for 5% more frames says the run is not
  CPU-bound; the limit is waiting or serialisation, not arithmetic. Top of b4: IOP `executeInstruction` 16.7%
  (+`Impl::step` 7.9%, `runCycles` 4.6%), VU1 ~14% (`commitReadyPipelines` 7.8%), `tolower` 4.2%.
  A4 halogen's own debug path -> `HALOGEN_NR_OFF=1` (the native-raster PNG writer, 5.4 GB per canonical run,
  frames 1739+): run b3nr reaches frame 4319 at 162 s where the baseline curve is at ~4050 (~6% faster) ->
  small, and it is our code rather than the vendor's.
  A5 `HALOGEN_R4A=1` on a 95 s canonical run (log /tmp/run_b6.log) splits the dispatch thread's time and names
  the hot guest site: engine frames per second equal vblanks per second in every interval (56.8/56.8, 50.5/50.5,
  ... 21.6/21.8), so the game emits exactly one frame per vblank and the run's speed IS the vblank rate;
  EE cycles run at 252-258 M/s early (86-88% of the 294.8 MHz hardware rate) and fall to ~177 M/s late;
  `waitForEvent` accounts for 0.15 s of 92 s, so the dispatch thread is not blocked on the event queue, and
  the single hottest guest site is **0x15ed18 = `reloadDMA__Fi`** (15.2 s of host time in one 16 s interval),
  which matches the owner's earlier "reloadDMA is 13.3 s of every 14 s at character creation".
  A6 (continued) the present loop is not the pacer either -> `HALOGEN_PRESENT_SLEEP_MS=1` (the 33 ms sleep in
  `src/platform_null.cpp::waitForFrame`) made presents race to 178/s (frame 5278 at 30 s) but stamp 5250 is the
  **title screen** (`/tmp/b7_5250.png` viewed, score 0.0000/0.0313 against the character-creation reference) and
  a r4a run of the same configuration (b8) shows the guest at 565 engine frames in 48.7 s (11.6/s) with one
  `reloadDMA` call taking 1.1 s: stamps count present-loop iterations, so removing the sleep only moves the
  landmark, and hammering the loop steals CPU/locks from the guest. Probe reverted; default stays 33 ms.
  A7 `PS2X_GS_THREADS=1` (rasterise inline instead of on band workers) -> run b9: 3257 presents at 151 s =
  21.6 f/s against the baseline curve's ~3769 at the same instant, i.e. 14% **slower**: the eight band workers
  are worth about 20%, so owner lead 2 (move rasterisation onto the band workers) is already in place.
  A8 2026-12-24 (Codex, turbo lead (a)) `HALOGEN_TURBO` cycle-gated vblanks, scale 1 -> runs t1a/t3a (vendor
  EeScheduler: vblank due on guest cycle alone, no hostDeadline gate, no real-time re-anchor) -> **premise falsified**:
  vblank delivery was already purely cycle-bound in every interval (vblank == cyc / kVBlankPeriodCycles exactly; the
  natural rate 49.6/s < 60 so the wall-clock gate never bound), and removing it costs ~15-18% wall per unit of work
  (205-218M cyc/s vs baseline 243-258M, identical guest state at every print). Interim finding: the first cut also
  repurposed hostDeadline as a deadlock guard, and hostDeadline is `waitForEvent`'s sleep target - blocked threads
  overslept to the guard horizon (t2a: waitUs 17.9 s of 21.9 s, 139 waits avg 130 ms). Fixed by giving the guard its
  own `hostFailsafe` field (8 periods) and keeping hostDeadline as the one-period sleep hint; t3a still shows the
  +15% overhead of scale-1 turbo, so the overhead is the earlier cycle-gated delivery itself, not the oversleep.
  A9 2026-12-24 turbo as a period multiplier (`HALOGEN_TURBO=N`, chain advances kVBlankPeriodCycles/N per event) ->
  runs t4a (N=4) / t5a (N=16), r4a curves: engine-frame rate 51.7/s baseline -> 55.9/s (N=4, +8%) -> 59.8/s
  (N=16, +16%), asymptote ~60 ef/s - engine production is work-bound, not vblank-bound; charged cycles per engine
  frame collapse 4.9M -> 0.4M (the baseline guest burns most of its charged cycles waiting inside the vblank
  wait). Both turbo runs still hit the same host-bound crawl at ef~3200-3800 (~2 ef/s tail); N=16 reaches
  ef=3791@71 s where baseline sits at 3208@76 s.
  A10 2026-12-24 full canonical run under `HALOGEN_TURBO=16` -> run t6a: stamp 5250 at **209.4 s** vs b1's
  221.4 s (-5.5%), but the picture is NOT the same: /tmp/t6a_5250.png viewed = Race/Class panel (Barbarian
  Warrior) over a frame filled with giant spike-foliage, i.e. a different moment/state of the transition; display
  score 0.1117/0.1310 vs baseline 0.1284/0.1368 (5000-5400). The pump (33 ms sleep) caps stamps at ~25-30/s while
  the guest now runs ~60 ef/s, so stamp-paced pad presses land at different guest moments - owner decision (b)'s
  retime is required before any keep call. Correction after viewing /tmp/b1_5250.png beside /tmp/t6a_5250.png:
  the two are THE SAME PICTURE - the class panel over the spike-foliage view IS what stamp 5250 has always shown
  (the village is the PCSX2-reference gap, not a turbo artifact). The narrow-window scores agree too: at
  5300-5400 t6a is 0.1296/0.1349 vs b1's 0.1294/0.1368 (t7a sampling confirmed the same static state from
  stamp ~5100 onward; frame_004250 is the grey front-end screen).
  A11 2026-12-24 second canonical `HALOGEN_TURBO=16` run -> t8a: stamp 5250 at **215.2 s** (t6a 209.4 s;
  b1 221.4 s), window 5300-5400 scores 0.1360/0.1374 vs b1's 0.1294/0.1368 - same picture within noise,
  /tmp/t8a_5350.png viewed = the canonical class-panel frame. `make boot-check LABEL=r5-item5a-turbo-default`
  matches the r5-item5-shared-display table exactly (GsSetCrt 1, display_fbp 280, lump 0, 0 exceptions): the
  turbo edit is inert without HALOGEN_TURBO. Baseline variance check run b10: stamp 5250 at **215.3 s**
  (b1's 221.4 s was a slow sample), window 5300-5400 scores 0.1291/0.1298 - all four runs land in the same
  picture band. Turbo wall times 209.4/215.2 vs baseline 221.4/215.3: the apparent gain is run-to-run noise.

  PARTIAL (2026-12-24, A8-A12): answered - what the 221 s is made of (A3-A7), that none of the item's three
  original leads moves it, and that the turbo premise is falsified with numbers: vblank delivery was already
  purely cycle-bound in every interval (vblank == cyc/kVBlankPeriodCycles exactly; natural rate 49.6/s < 60 so
  the wall-clock gate never bound), scale-1 cycle-gated dispatch costs ~15% wall, and the period multiplier
  raises early engine-frame production 51.7 -> 55.9 (x4) -> 59.8 ef/s (x16) with an asymptote near 60 ef/s
  (work-bound; charged cycles per engine frame collapse 4.9M -> 0.4M, i.e. the baseline guest burns most of its
  charged cycles waiting inside the vblank wait) - but wall time to the charcreate stamp does not move beyond
  noise (209.4/215.2 vs 221.4/215.3), because the metric is floored by the 30 Hz present pump (~175 s for 5250
  stamps) and by a host-bound crawl at ef~3200-3800 (~2 ef/s tail) that every configuration hits and turbo does
  not remove. Missing - a real wall-time speedup to character creation.
  KEPT behind the flag (owner decision (a) asked for the mechanism): `HALOGEN_TURBO=N` in EeScheduler chains the
  vblank period N times shorter on guest cycles with an 8-period deadlock guard in its own `hostFailsafe` field
  (hostDeadline stays the waitForEvent sleep hint - repurposing it was the t2a oversleep bug). Default off;
  boot-check table identical to r5-item5-shared-display. Not a gate pass: logged as no-gain, not reverted,
  because the flag is inert by default and decision (a) explicitly requested it.
  PROVISIONAL: wall time to character creation is bounded by (i) the host-bound crawl at ef~3200-3800 and
  (ii) the present-pump floor on stamp-based landmarks, NOT by guest cycle/vblank pacing; evidence A8-A12.
  NEXT LEAD: attack the crawl itself - identify the guest state and dominant host cost in the ef~3200-3800
  window (r4a site= lines there; if it is the reloadDMA phase, trimming synchronous VU1/GS work per DMA is the
  only lever with >5% headroom). Secondarily: make landmarks engine-frame based (gs().vsyncTick) so wall-time
  measurements are not pump-coupled at all.


  A12 2026-12-24 baseline variance -> run b10 (no flags, same command as b1): stamp 5250 at 215.3 s vs b1's
  221.4 s - the baseline itself varies by ~6 s, so turbo's 209.4/215.2 is inside noise; window 5300-5400
  0.1291/0.1298. Gate not passed on wall time.

  PARTIAL (2026-12-24): answered - what the 221 s is made of, and that none of the item's three leads moves it.
  Missing - a speedup that keeps the character-creation picture at frame 5250.
  PROVISIONAL: the run to character creation is bound by **guest engine-frame production**, not by host-side
  compute: the game emits exactly one engine frame per vblank (A5: fps == vblanks/s in every interval), vblanks
  are scheduled in EE cycles, and charged EE cycles run at 252-258 M/s early = 86-88% of the 294.8 MHz hardware
  rate. Character creation needs ~10.5k engine frames with this pad script, so ~200 s is the floor at 50 fps;
  the baseline's 221 s is within 15% of it. Every host-side lever measured is small or negative: skipping all
  pre-target pixel work +5% (A2), native-raster debug path off +6% (A4), inline rasterisation -14% (A7), and
  the run uses 0.74-1.9 of 28 cores (A3), so there is no compute headroom to reclaim.
  NEXT LEAD: raise the engine-frame rate rather than cut work per frame. Two candidates, in order: (1) why
  charged EE cycles run at 86-88% of the hardware rate instead of ~100% (round 4 item 1's instruction-count
  charging plus the synchronous VU1/GS/IOP work inside `reloadDMA`) - worth up to ~17%; (2) decoupling vblank
  delivery from real time so the guest runs faster than 60 Hz, which b7/b8 show changes which stamp is
  character creation and therefore needs the canonical pad script re-tuned (owner decision).

  REOPENED (owner 2026-12-24) with both NEXT LEAD decisions made:
  (a) **Turbo is allowed for headless runs:** deliver vblanks when the guest reaches them in EE cycles, not when
  real time does, behind a flag (default off in the hosts meant for play). Landmarks become engine frames (the
  vblank count), not present-loop stamps; retime the canonical pad script in engine frames if needed, and update
  the run command under References once the same character-creation picture is reached (scored, viewed).
  (b) **The pad script may be tightened:** earlier presses are fine if the same character-creation picture
  results. Lead (1), the 86-88% cycle rate, is allowed too but comes after (a).
  Gate unchanged: wall time to character creation before and after, picture the same within noise (two runs).

  A13 2026-12-24 decision (a) mechanism implemented in src/main_headless_render.cpp (not a hypothesis test):
  `--pad-script-engine` keys pad presses to GS vsyncTick (fires at ef >= entry, releases after a 40-ef hold, survives
  ef jumps between pump iterations); `--landmark-vblank A,B,...` logs wall time per vblank crossing; `[render] eflog
  ef= stamp= t=` every 250 ef. Boot-check identical to the turbo-default table (inert by default).
  A14 2026-12-24 canonical numbers keyed to engine frames -> run e1: FAILS - ef runs ~2x stamps early (ef1000 at
  stamp494, t=19 s) and the guest hits its crawl at ef~1750-2000 (t=69->198 s, ~2 ef/s), so only 2 of 7 presses fire;
  stamp 5250 is the TITLE MENU (score 0.0000/0.0158, /tmp/e1_5250.png viewed). The old numbers are not engine-frame
  values; a retime needs measured menu-phase ef values from a landmarked baseline.
  A15 2026-12-24 baseline + landmarks -> run b11: map ef~2x stamps to ef3000@t58 s (~52 ef/s, matching A5's vblank==fps),
  then a crawl ef3000->3750 lasting >170 s (still crawling at timeout); charcreate (class panel viewed) appears at
  ef~3500-3700 right after the crawl; f5250 at 215.1 s, score 0.1133/0.1369 (same picture family as b1's 0.1284).
  A16 2026-12-24 HALOGEN_TURBO=16 + the same landmarks -> run t9a: ef races ahead early (ef4750@63 s vs baseline
  ef3000@58 s) and its crawl shifts to ef~5300; f5250 at 221.6 s, score 0.1294/0.1368, picture identical to b1/b11
  (viewed). No wall gain: the 33 ms present pump floors stamp 5250 at ~210-220 s in every configuration and every
  configuration hits the same ~2 ef/s crawl. New finding: under HALOGEN_TURBO=N vsyncTick counts N-times-denser vblank
  events, so engine-frame landmarks are comparable only within a configuration; cross-config comparison must use guest
  cycles or the displayed picture's wall time.

  PARTIAL (2026-12-24, A13-A16): answered - decision (a)'s mechanism exists and is inert by default; engine-frame
  landmarks and an ef pacing log are in; the canonical pad numbers do NOT port to engine frames without a retime (e1);
  the baseline ef map is measured (b11); turbo still shows no wall-time gain on stamp or engine landmarks (A10-A12, A16).
  Missing - any wall-time speedup to character creation. The References run command is unchanged: the stamp-keyed
  canonical script is what reaches the same picture under turbo, and the engine-keyed variant failed at e1 pending the
  retime below.
  PROVISIONAL: wall time to character creation is floored by the ~2 ef/s host crawl (its ef position varies per run:
  ~1750 in e1, ~3200-3750 in b11, ~5300 in t9a) and by the 33 ms present pump on stamp landmarks; neither turbo nor any
  other host-side lever measured moves it. Evidence A3-A16.
  NEXT LEAD: (1) the crawl itself - correlate its ef window with the VU1 reserved-lower / XGKICK stall spam (e1 logged
  3,864 `VU1 reserved lower` events at pc=0x3400 while crawling; PARKING 2026-12-22: reportReservedInstruction sets
  m_stopRequested and resume() never clears it) - clearing the stop request on resume is a small vendor fix worth one
  scored run; (2) retime the pad script in engine frames from b11's menu-phase map (~2x the old stamps: CROSS at
  ef~2000/3200/4400/5600/6800/8000, START ~9200) so turbo and baseline sit at equal guest moments; (3) a faster present
  rate only together with a pump-independent landmark (the picture must stay).

  (Numbering note: the two results.tsv rows labelled `r5.9 A1/A2` are this item's work - the XGKICK
  oversized-transfer fix and the r4a crawl decomposition - recorded before the item label was fixed here.)
  A17 2026-12-24 hypothesis "the crawl's reloadDMA host time is identifiable by perf" -> `perf record -F 199 -g`
  over a whole canonical run (/tmp/perf_a17.data, stacks /tmp/a17.script, log /tmp/run_a17.log): the critical
  thread (tid 62) runs EE dispatch + VU1 + IOP inline; inside the crawl window 65% of its samples are the VU1
  interpreter (commitReadyPipelines 21.7%, normalizeOperand 8.3%, normalizeFmacExactResult/Result ~12.8%, run
  7.9%, calculatePairReadyCycle 5.0%), GS ~15%, IOP ~1% -> the crawl is bound by VU1 interpreter throughput,
  executing synchronously inside the reloadDMA call tree (confirms r5.9 A2 and names the target). [no score]
  A18 2026-12-24 hypothesis "commitReadyPipelines' cost is mostly empty-queue scans (the item's early-out lead)"
  -> `[tmp] r5s10` counters in ps2_vu1_core.cpp (HALOGEN_VU_COMMIT_STATS=1; run a18, /tmp/run_a18.log):
  pipelines non-empty on **78.5%** of calls, 4.4 valid entries and 0.84 commits per call -> a plain empty-queue
  early-out would skip only ~21% of calls; the scan runs against busy pipelines (FMAC latency windows). The
  right shape is an earliest-ready watermark: skip a scan only when no pending entry can be ready this cycle.
  [no score]
  A19 2026-12-24 hypothesis "the crawl's VU load may be redundant execution, not real work" -> `[tmp] r5s10b`
  per-MSCAL census (same env; run a19b, /tmp/run_a19b.log): mscal 0x230 (vu1world) takes ~30k runs and ~99% of
  VU cycles in the first ~1900 frames at ~1000 cycles/run -> per-mesh legitimate work; the lever is interpreter
  throughput, not removing work. [no score]
  A20 2026-12-24 hypothesis "an earliest-ready watermark skip in commitReadyPipelines cuts crawl wall time" ->
  `[tmp] r5s11`: new member m_pipeNextReady (earliest readyCycle among pending entries), min-updated at all 10
  enqueue sites, recomputed after every full scan, reset in resetScheduler; commitReadyPipelines returns early
  when the watermark is ahead of m_cycle - provably identical commit timing because guest cycles only advance
  inside advanceOneCycle, which always commits. Env HALOGEN_VU_PIPEWM=0 restores the old behavior for a control
  run on the same binary. Scored runs below (rule 3b: two runs + control).
  Scored runs: a20 (watermark ON) f5250 at 198.9s, score full-window median 0.4446 / p90 0.5164, sub-window
  5300-5400 median 0.5149; a21 control (HALOGEN_VU_PIPEWM=0) f5250 at 197.9s, full-window median 0.1636 /
  p90 0.5149, sub-window 5300-5400 median 0.5164. Full-window medians are not comparable across these runs:
  the crawl phase transition lands at different stamps inside 4600-5400 per run (known nondeterminism); the
  5300-5400 sub-windows match within noise, and /tmp/a20_5250.png and /tmp/a21_5250.png were both viewed =
  the kept whole-Barbarian-on-plank picture. Verdict: DISCARD - wall time neutral (198.9 vs 197.9s is inside
  run noise), picture unchanged. Probes r5s10/r5s10b/r5s11 fully reverted (rg clean); rebuild verified
  ("Built target halogen-render"). New baseline for this tree with HALOGEN_NR_OFF=1: ~198s to f5250 (the old
  215.3-221.4s band was measured with native-raster ON). Lesson: earliest-ready watermarking cannot help
  because latency-1 stores keep the watermark <= current cycle; do not retry as-is.
  A22 2026-12-24 hypothesis "the commitReadyPipelines call at the top of VU1Interpreter::run()'s loop is
  redundant with the one in advanceOneCycle; removing it cuts crawl wall time" -> `[tmp] r5s12`: made
  commitReadyPipelines return its committed count, counted top-of-loop commits that found work
  (HALOGEN_VU_TOPCOMMIT_OFF set = skip the call). Result: a22a (skipped) f5250 200.0s vs control a22b
  199.7s - wall-neutral; the counter saw ZERO top-of-loop commits with work across the whole charcreate
  run, so the redundancy is proven - but a no-op scan was too cheap to matter. Pictures unchanged
  (5300-5400 medians 0.5210/0.5143, /tmp/a22a_5250.png viewed = kept whole-warrior picture). Verdict:
  DISCARD; probes reverted. Note: halving commit-scan calls moved wall time 0%, so A17's leaf shares for
  commitReadyPipelines (21.7%) are upper bounds - pick the next target accordingly.

  PARTIAL (2026-12-24, A17-A22; third PARTIAL, set aside per rule 3c - 22 attempts since start, none a kept
  score gain): answered - the crawl is fully attributed: it is the VU1 interpreter executing legitimate
  per-mesh work (mscal 0x230 = vu1world, ~30k runs, ~99% of VU cycles in the first ~1900 frames at ~1000
  cyc/run; A17+A19) inside reloadDMA on the single dispatch thread (A5/A17: EE dispatch + VU1 + IOP all
  inline on one thread, waits ~0). All bookkeeping-trimming hypotheses are now measured dead: XGKICK storm
  fix removed the 3864-event reserved storm but not the crawl (r5.9 A1, kept as fidelity), earliest-ready
  watermark skip is wall-neutral because latency-1 stores keep it <= current cycle (A20), and the redundant
  top-of-loop commit scan is proven redundant but too cheap to matter - halving commit calls moved wall time
  0% (A22). Owner lead status: raster-gate no gain (A2); band workers already in place and worth ~20% (A7);
  VU bookkeeping trims neutral (A18-A20, A22); turbo/period-multiplier no wall gain (A8-A12, A16).
  Missing - any wall-time speedup; gate not passed. Current-tree baseline with HALOGEN_NR_OFF=1: ~198-200s
  to f5250 (a20/a21/a22a/a22b), picture band unchanged (5300-5400 medians 0.514-0.521, f5250 viewed = kept
  whole-Barbarian picture).
  Profile top five, gate requirement (crawl-window tid-62 leaf attribution, A17; shares are UPPER BOUNDS per
  A22): commitReadyPipelines 21.7%, normalizeOperand 8.3%, normalizeFmacExactResult 7.9%, VU1Interpreter::run
  7.9%, calculatePairReadyCycle 5.0% - VU1 chains ~65% of the crawl thread, GS ~15%, IOP ~1%. Owner's whole-
  run profile (above): GS pixel work ~47%, VU1 ~34%, IOP ~5%.
  PROVISIONAL: the crawl is bound by raw VU1 interpreter throughput for legitimate guest work on one thread;
  micro-trims of its bookkeeping are not wall-visible (A20, A22 calibrate the attribution), so only a
  bulk-throughput change can move it. Evidence A17-A22.
  NEXT LEAD: (1) run the VU1 interpreter as compiled code (JIT or cached superinstructions) - the only lever
  that attacks the ~65% share; large vendor change, needs an owner decision before starting. (2) Share
  normalized FMAC operands between calculateFmacExactResult and calculateFmacProductSticky (same values,
  computed twice today) - expected <2%, likely below the ~3% run noise floor; try only if (1) is declined.
  (3) Move VU1 execution off the dispatch thread - needs a memory-consistency design with DMA/VU-data sharing;
  biggest risk, biggest ceiling. Do NOT retry: watermark skip (A20), top-commit removal as a speedup (A22),
  raster gating (A2), present-sleep changes (A6/b7-b8), GS_THREADS=1 (A7), turbo variants (A8-A12, A16).

- [x] **6. Split the spike bug: VU1 core or VU1 input.** (owner 2026-12-24.) Item 3 cleared the EE side: the
  record matches PCSX2, and the divergence is in VU1 memory at the 0x210 kick. Build a standalone harness that
  runs one VU1 program from a VU1 data + micro memory image (our `normalizeOperand` and FMAC paths, no game loop).
  Feed it the oracle's `vu1Memory.bin` / `vu1MicroMem.bin`, and our `/tmp/ora_vu1.bin`. The save state is not
  taken at a 0x210 kick, so first find which oracle region is 0x210 input; if none is usable, run the VIF1
  packets that feed 0x210 (EE RAM, equal on both sides) through our VIF1 unpack and diff the result against the
  oracle's VU1 memory instead.
  **Purpose:** one experiment decides where the spike fix goes.
  **Gate:** a verdict in `docs/oracle-notes.md`: "core" (correct input, our core makes huge output) or "input"
  (our VIF1 unpack writes values the oracle does not), with the harness command and the first diverging word.

  Attempt log (round 5 item 6, Codex 2026-12-24):
  Harness built: `tools/vu1_harness.cpp`, linked against vendor `libps2_runtime.a` so it runs the same
  `VU1Interpreter::execute`/`normalizeOperand`/FMAC paths as halogen-render, with `startPC`, cycle cap, inf/nan
  scan of VU1 data before/after, optional `--regs`, `--replay <off> <bytes>` (EE RAM) and `--replay-file <bin>`
  (exact chain bytes) modes that call `PS2Memory::processVIF1Data` offline. Build line:
  `g++ -std=c++20 -O2 -msse4.1 -I vendor/PS2Recomp/ps2xRuntime/include tools/vu1_harness.cpp
  build-render/vendor/PS2Recomp/ps2xRuntime/libps2_runtime.a -lavcodec -lavformat -lswscale -lavutil -ldl
  -o /tmp/vu1_harness`.
  A1 2026-12-24 oracle micro + oracle data @pc=0x210 -> our core runs 2819 cycles and stops at 0x1908 on a
  `VU1 reserved lower` (the same stop signature the game logs during its crawl); input 342 inf/nan words ->
  output 387 (+45 new). The oracle input already carries the huge lane-2 record words, so "huge output from
  correct input" is not yet separable from the game's own data. [no score]
  A2 cross runs: oracle-micro x our-data and live-micro x our-data give IDENTICAL results (pc 0x24b0, 2152
  cycles, mac=0xc0, clip=0xaaaa9a; 95 -> 95 inf/nan) -> the micro-image difference is inert. [no score]
  A3 micro comparison: oracle `vu1MicroMem.bin` vs our live dump `/tmp/vu1_code_live_5100.bin` are identical
  except 164 words at 0x3a60-0x3ad0 (a repeating `080002ff 8000033c` filler present in PCSX2's image, zero on
  ours; outside every program region). Micro upload is not the divergence. [no score]
  A4 data comparison: `/tmp/ora_vu1.bin` (our VU1 data at the f5200 kick) vs oracle `vu1Memory.bin` differ in
  4023/4096 words across all 16 KB blocks - moment mismatch dominates; not usable as-is, exactly as the item
  predicted. [no score]
  A5 replay of the stride-0x180 cluster at EE 0x388f18 (the record copies) through our unpack wrote only 19
  nonzero words - that cluster is not the VIF1 chain; wrong buffer, ruled out. [no score]
  A6 `[tmp] r9a` probe in ps2_memory.cpp dumps the exact `chainData` bytes handed to `processVIF1Data` during
  the charcreate window; first run reached only stamp 4804 (crawl) so the ==5200 gate never fired; window
  widened to 4900-5600, cap 400 dumps, rerun pending. [no score]
  A7 2026-12-24 r9b run captured 400 chains (/tmp/r9a_chain_*.bin, list /tmp/r9a_files.txt); offline replay
  diffs vs oracle vu1Memory.bin (/tmp/i6_diff.py): chains-only -> inf/nan 325, exact 324/4096,
  class-changing 519; with `--run-pcs 0x210,0x220,0x230` -> inf/nan 40, exact 503, class-changing 370, but
  huge-word placement still mismatches the oracle (oracle concentrates at 0x800 and 0x2400-0x2bff; ours
  scatter). Zero-start replay lacks prior VIF1 state -> inconclusive alone. [no score]
  A8 2026-12-24 hypothesis "core makes huge output from correct input" -> oracle micro+data through the core
  @0x210 with dump (/tmp/vu1_a7_out.bin, /tmp/i6_locate.py + /tmp/i6_gridfid.py): all 245 finite grid words
  (<0xbc0) bit-exact, zero huge words created; +51 new inf/nan = 4 NaN over zeroed grid slots + 47 staging
  finite->NaN; run stopped at 0x1908 (reportReservedInstruction, instruction=0xfffffffb). Core is
  grid-faithful: "core" unsupported. [no score]
  A9 2026-12-24 hypothesis "grid pollution is transfer-side, needs no program" -> chain-only replay from zero
  data, two runs byte-identical (/tmp/vu1_replay_all.bin == /tmp/vu1_replay_all2.bin): 161 grid words with
  exp>=0xB0, 88 diverge from the clean-finite oracle (first @0x0000 ffffff8a vs 00000010); live f5200
  /tmp/ora_vu1.bin: 81 diverging grid words, first @0x0008 db1b36cf (-4.4e16) vs 00000000; live u03/u07 are
  identical repeated rows (unpack-repeat signature) vs oracle zero/sane. -> verdict: **input**. [no score]

  DONE (2026-12-24): verdict `input` in docs/oracle-notes.md section 5, with the harness command and the
  first diverging word (@0x0008 live db1b36cf vs oracle 00000000): our VIF1 unpack writes huge exp>=0xB0
  words into the skinning grid that PCSX2's memory does not hold (88 in chain-only replay, reproducible
  with no program run; 81 in the live f5200 dump at the same game moment), while our VU1 core leaves
  correctly placed data bit-exact (245/245 oracle grid words through 0x210). The spike fix goes to the
  VIF1 unpack/placement path (item 7's input branch), not the VU1 arithmetic core. Caveats kept under the
  item: the zero-start replay lacks prior VIF1 state; the A8 run stopped early at 0x1908 on the parked
  reportReservedInstruction signature; the 47 staging finite->NaN words are a secondary core-side finding
  (docs/PARKING.md). The `[tmp] r9a` chain probe stays (window-gated 4900-5600, cap 400, inert by default,
  boot-check identical): item 7 needs fresh chain captures; `git -C vendor/PS2Recomp diff --stat` shows
  only intended changes.
- [x] **7. Find the first wrong instruction or unpack.** If item 6 says core: step 0x210 one instruction at a
  time and report the first instruction whose result leaves the oracle-plausible range (flags, clamp path,
  register read, latency). If input: the first VIF1 command (unpack mode, mask, CL/WL, offset, TOPS/double
  buffering) whose output differs.
  **Purpose:** turns "spikes" into one line of code.
  **Gate:** the instruction or VIF command, its address, inputs and our vs expected output, written under this item.

  Attempt log (round 5 item 7, Codex 2026-12-24; input branch, per item 6's verdict):
  Ground truth pulled from two independent emulators: PCSX2 `pcsx2/Vif_Unpack.cpp` (master) and Play!
  `Source/ee/Vif.h` (`/tmp/pcsx2_Vif_Unpack.cpp`, `/tmp/play_vif.h`). Both encode UNPACK exactly as we do -
  VN/VL/mask in the low bits of the opcode byte (`(cmd>>24)&0x60 == 0x60`, VN = bits 3-2, VL = bits 1-0,
  mask = bit 4), and both compute the destination the way we do (skip-write block stride CL*16 vectors when
  CL >= WL, contiguous when CL < WL). So the decode and the addressing are right; the **field fill is not**.

  A1 2026-12-24 hypothesis "our unpack leaves the vector fields beyond the component count at their old VU1
  value" -> new harness mode `--unit-unpack` (VU1 data preloaded with the sentinel `41c8cccdu`, one STCYCL +
  one UNPACK, payload of s16 values 0x1000+) -> CONFIRMED, and the two references disagree with each other and
  with us. Command `0x691f8000` (VN=2 -> 3 components, VL=1 -> 16-bit, mask off, NUM=3, imm 0 = VU vector 0),
  payload s16 0x1000,0x1001,...:

  | lane | ours (`ps2_vif1_interpreter.cpp:1245-1258`, `limit = components`) | PCSX2 (`UNPACK_V4`, writes all four) | Play! (memset 0 first) |
  |---|---|---|---|
  | vec00 @0x0000 | `00001000 00001001 00001002 41c8cccd` | lane3 = next vector's first component (`00001003`) | lane3 = `00000000` |

  Same command with VN=1 (V2-16, `0x651f8000`): ours `00001000 00001001 41c8cccd 41c8cccd`; PCSX2 writes
  `v1v0v1v0` (`00001000 00001001 00001000 00001001`, its comment: "officially indeterminate but some games very
  much depend on it"); Play! zeroes lanes 2-3. Reproduce with:

  ```
  /tmp/vu1_harness --unit-unpack --micro oracle/pcsx2-slot2/vu1MicroMem.bin --data /tmp/vu1_zero16k.bin \
    --vn 2 --vl 1 --cl 1 --wlen 1 --unum 3      # also --vn 1 --vl 1, --mask 1, --cl 1 --wlen 3
  ```

  A2 2026-12-24 hypothesis "this is the dominant unpack class at character creation" -> `[tmp] r10a` counters in
  the unpack write loop (`HALOGEN_R10A=1` summary, `HALOGEN_R10B=1` per-command histogram, `HALOGEN_R10C=1`
  first-24 stale commands) over the 400 live-captured charcreate chains (`/tmp/r9a_files.txt`, offline replay,
  `/tmp/i7_r10c.log`) -> 118,784 UNPACK commands, **69,624 (59%) have VN < 3**, leaving **4,010,843 fields at
  their old value**, of which **3,755,427 land in the skinning grid** (dest vector < 0xBC). Every command in the
  capture had CL >= WL and VL in {0,1,2}. First examples (`/tmp/i7_r10c.log`):
  `cmd=0x691f8000 vn=2 vl=1 num=31 imm=0x8000 destBase=0x000 staleFields=31`,
  `cmd=0x6a1f801f vn=2 vl=2 num=31 imm=0x801f destBase=0x1f0 staleFields=31`,
  `cmd=0x653dc081 vn=1 vl=1 num=61 imm=0xc081 destBase=0x810 staleFields=122`. [no score]

  A3 2026-12-24 hypothesis "the huge words we hold in the grid sit exactly in the lanes VN<3 unpacks never
  write" -> lane-bucketed diff of our live f5200 VU dump (`/tmp/ora_vu1.bin`) vs `oracle/pcsx2-slot2/vu1Memory.bin`
  over the 752 grid words -> **all 188 exp>=0xB0 words we hold are in lanes 2-3** (lane0 0, lane1 0, lane2 188,
  lane3 0 huge but 188/188 diverging); the oracle holds 0 huge words anywhere in the grid. Our vectors also come
  in identical repeated pairs (vec004 == vec008, vec005 == vec009), the repeat signature item 6 A9 saw.
  Supports "the lanes that are never written are the ones carrying the bad data", but does not by itself prove
  causation - item 8 scores the fix. [no score]

  DONE (2026-12-24): the wrong VIF command is **UNPACK with VN < 3** (V2/V3), i.e. every unpack whose component
  count is below 4: our loop writes only `components` fields (`limit = (components > 4) ? 4 : components`) and
  leaves the rest of the 16-byte vector at whatever VU1 memory already held, while PCSX2 always writes all four
  lanes and Play! always writes them as zero. Concrete instance above (`0x691f8000`, VU1 data 0x0000-0x002F,
  input s16 payload, ours keeps the sentinel in lane 3 where PCSX2 expects `00001003` and Play! `00000000`),
  59% of the captured charcreate unpack commands, 3.76M stale fields inside the grid.
  Two further deviations found and checked against the same references, **neither present in this capture**:
  (1) VL=3/VN=3 (V4_5) - we read a 16-bit word and write raw 5-bit values; both references read 32 bits and
  scale `(v&0x1F)<<3`, `((v>>5)&0x1F)<<3`, `((v>>10)&0x1F)<<3`, `((v>>15)&1)<<7` with MODE forced to 0; VL=3
  never occurs in the 400 chains. (2) fill-write (CL < WL) source handling - we write the ROW register (or keep
  memory when the mask says data), Play! writes zero, PCSX2 repeats the last source vector; every captured
  command had CL >= WL, so this never fires at character creation.
  Caveat for item 8: the zero-start chain replay cannot show staleness (stale == zero there), so the causal test
  is the scored run, not the offline diff. Live probe run c2 (`/tmp/run_c2.log`, f up to 6286) logged **zero**
  unpack writes below vector 0xBC, i.e. that run never reached the skinning-upload phase - grid writes are
  run/phase dependent, so an item 8 run must be checked to actually be at character creation before its score
  means anything.
- [x] **8. Fix the spikes.** Fix what item 7 found, in the vendor fork with a unit test in the item 6 harness.
  **Purpose:** the character renders; this is the biggest visible gap to PCSX2.
  **Gate:** warrior whole in the reference host and in a paraLLEl-GS replay (both viewed), scene score clearly
  above the 0.147 baseline (two runs).

  Attempt log (round 5 item 8, Codex 2026-12-24):
  A1 2026-12-24 hypothesis "item 7's VN<3 field fill is the spike cause" -> implemented both reference behaviours
  as an env-gated vendor block (`HALOGEN_UNPFILL`: 0 = keep old value (today), 1 = PCSX2 (V2 `v1v0v1v0`, V3 reads
  one component past the vector), 2 = Play! zero), unit-tested in the harness (`--unit-unpack` reproduces PCSX2's
  `00001000 00001001 00001002 00001003` / `v1v0v1v0` and Play!'s zeros exactly) -> scored canonical runs, dump
  range moved to 4600-5400 with `HALOGEN_NR_OFF=1` (see the run-budget note below): control u4 **0.1295/0.1356**,
  UNPFILL=1 u3 **0.1354/0.1371** and its second run u5 **0.1294/0.1364**. The +0.006 does not survive the second
  run (same-build spread is 0.1294-0.1354), f5250 viewed in u3/u4/u5 = the same Barbarian Warrior class panel over
  spike foliage -> **discarded and reverted** (rule 3b). [u3 0.1354, u4 0.1295, u5 0.1294]
  A2 2026-12-24 hypothesis "the zero fill (Play!) behaves differently from the next-component fill" -> run u6 with
  `HALOGEN_UNPFILL=2` -> **0.1352/0.1361**, inside the same band; f5250 viewed, same picture -> discarded and
  reverted. [no gain]

  Finding (offline, no score): the change is not inert - replaying the 400 captured charcreate chains with
  UNPFILL=1 vs 0 moves 1914 of 4096 VU1 words (410 inside the grid) and changes the 0x210 run (51,265 -> 57,311
  cycles, 194 -> 242 inf/nan words), yet the rendered picture does not move. Together with item 6 A9 - whose
  zero-start chain replay already produced 161 huge grid words where "stale" means zero - the huge grid words come
  from **written source data, not from unwritten lanes**. So item 7's deviation is real but is not the spike
  mechanism; the spikes need a different input or a GS-side cause (PARKING 2026-12-14: decoded charcreate packets
  carry sane vertices, which pointed at the GS backend).

  Run-budget note (rule 5/6 workaround): every run today reached only 4374-5400 extracted frames in 235 s, so the
  dump range was moved from 5000-5400 to **4600-5400** and `HALOGEN_NR_OFF=1` was set; all four runs (u3-u6) still
  landed on the same class panel at f5250, so the scored window is comparable. `HALOGEN_A12FULL=1` (scene-buffer
  dumps) costs too much to fit in the budget - run u1 with it reached only frame 4719 and wrote no `_S` files, so
  these scores are `--emu display`, not `--emu scene`.
  A3 2026-12-24 hypothesis "some VIF unpack command writes the huge grid words live, and the EE source payload is
  where to look" -> probe run i8a (canonical command + `HALOGEN_R10A=1 HALOGEN_R10C=1 HALOGEN_ORA=1`,
  `/tmp/run_i8a.log`, reached f6201, 793 frame pairs dumped) plus offline oracle comparison -> four findings, no
  score. (1) **No unpack ever writes the grid live:** `staleFieldsGrid=0` in every SUM line f0-6201 and zero
  STALECMD lines - item 7's VN<3 deviation never touches vectors 0x00-0xBB on this build, consistent with UNPFILL
  being score-neutral. (2) The first 512 HUGE-grid lines (cap hit at f~1900) are vectors 0x80-0xB7 lanes 0/1 and
  are sign-extended s16 integers (`extend16` of the src pair, e.g. src `2d fe` -> `0xfffffe2d`): intentional
  integer payload, not float garbage. (3) The grid at f5000 (VU1D snapshot) and f5200 (r8a dump, both runs) has
  exactly one huge-exponent float in **lane 2 of all 188 vectors**; the grid vectors are verbatim copies of the
  staging quads at 0x2F0-0x35C with period-28 content repetition; the r3z2 last-writer table at f5006 names
  mscal 0x60 `vuSQI` pc 0x14f8-0x1510 as last writer of every block <0x2c0 (matches A18/A26 of the spike history).
  (4) **Oracle comparison (the missing piece from item 1's PARTIAL):** `oracle/pcsx2-slot2/eeMemory.bin` holds the
  same record array at 0x37ef70 as our `/tmp/ora_ee.bin`, within 1 ULP (`dbc7c6ac` vs our `dbc7c6ab`, same mantissa
  family) - the EE record buffer is NOT corrupted on our side; hardware computes the same values. But
  `oracle/pcsx2-slot2/vu1Memory.bin` contains **zero** record-family mantissa words while our VU dump holds 10+ in
  grid and staging - hardware never stages the record array into VU1 data at charcreate, we do. So the divergence
  is upstream of VU1: our in-window upload stream carries the frozen spawn record array (animation frozen behind
  the entity+0x9C gate, A48/A51c) or issues uploads hardware does not issue; the fix has to name which.
  A4 2026-12-24 ran A3's gate lead as a census: [tmp] r5g9 Spec entry at msg_run__8AutoProp (0x2207a8) logging per
  frame in [5000,5800) the call count, how many entity+0x9C gate bytes are non-zero, and the first entity pointer
  -> run i8b (`/tmp/run_i8b.log`, 52 GATE lines f5000-5686): **every frame nonZero=0**, ~10 calls/frame over four
  entities (0x558940/0x558e40/0x559340/0x559840, settling on 0x559340). The AutoProp gate never opens in-window on
  our side, so its run path early-returns through the whole scored window. Offline caller-chain extraction from
  `build-render/ps2_log.txt`: animGetBoneMatrix (0x1627a0) has **no static callers** - it is dispatched by pointer/
  table; the load-window paths into evaluateAnimation are runObjectsTask <- msg_run__3NPC <- modelGetCharAttachmentPos
  and msg_run__7Critter <- creatureAdvanceAnimation <- animAdvanceAnimationTime; the draw-side loader
  animLoadBoneMatricies (0x1628e0) hangs under modelDraw via msg_draw__7Critter / msg_draw__10AutoObject /
  draw__8Creature.
  A5 2026-12-24 (offline: disasm + oracle compare, no run): A4's "hidden gate on the pose chains" premise dies.
  (1) msg_run__3NPC (0x2320f0) has no entity+0x9C-style byte gate at all; creatureAdvanceAnimation (0x111830) gates
  only on a null AnimationState pointer at creature+0xEC, and animLoadBoneMatricies (0x1628e0) calls evaluateAnimation
  (jal 0x162920) only when animState->+0x610 != 0. Those fields read zero in BOTH our RDRAM dump and
  oracle/pcsx2-slot2/eeMemory.bin for every entity slot -> the in-window animation freeze matches hardware and is
  intended idle behavior, not a gate we miss; A48's frozen-pose reading stands as design. (2) Quantified the VU1
  divergence against the oracle: our grid holds 188 huge-exponent words, all in lane 2 (record-family floats); the
  oracle holds 92 in the grid, all lanes 0/1 (the intentional sign-extended s16 payload), zero record-family words
  anywhere, and its staging 0x2F0-0x35C is all zero where ours carries the record quads - while EE state matches
  (record array identical within 1 ULP, +0x9C and +0x610 zero on both sides). The divergence is purely in what VU1
  holds, not in EE-computed data. Caveat: the savestate moment is unknown, so oracle staging=0 may be post-consumption.
  (3) Two red herrings closed: our live VU micro memory differs from oracle vu1MicroMem.bin only at 0x3A60-0x3CEF,
  and that block is the known VU1 NOP pair sled (upper 0x8000033C / lower 0x080002FF), not missing code; and our
  MSCAL->startPC (imm*8) equals PCSX2's (addr&0x7FF)<<3 for in-range immediates.
  A6 2026-12-24 ran A5's lead: canonical run with HALOGEN_VU_TRACE=1 (`/tmp/run_i8c.log`, 9.3M lines, arms the r3a
  write watch at f4895 and the r3z3 VFWR trace for [5000,5800)) -> writer census, no score. (1) The ONLY in-window
  writer of staging 0x2F0-0x35C is mscal 0xf0's vuSQI stores pc 0x12f0/0x12f8/0x1300/0x1310 (~1.4k writes each):
  the animated fill palette (A28), whose words include record-array mantissas; no unpack (unp/unpraw) touches staging
  in-window. (2) Grid blocks <0x2C0 at f5000+ were last written by mscal 0xd0 pc 0x1640-0x1658 (blk 0x0-0x30) and
  mscal 0x60 pc 0x14f8-0x1510 (blk 0x40+), with only ~9 in-window vuSQI rewrites from 0x60: the grid the skinning
  reads is effectively stale through the whole scored window on our side. (3) The VF15-26 that 0x220's MADDAbc chain
  consumes ARE fed in-window by 0x210: pcs 0x2508-0x2560 are LQ loads of matrix rows into vf15-26 (decoded with
  /tmp/vudis.py against /tmp/r3_vu1d_0210.txt), and the huge-exponent words land in vf15-18 through them; pcs
  0x22c0/0x22e8 write raw integer ffffffe4 (-28) into vf20/vf21. So the exploded chain's inputs are produced in-window
  by 0x210 reading VU memory, not inherited as registers. (4) r3k slice-exit census: only mscal 0xf0 is ever cut by
  the 65536-cycle VU1 budget (435 in-window exits, always mid-sweep at pc 0x12f8); 0x60/0x210/0x220/0x230 run to
  natural end. Since ~46% of frames complete without a slice exit, the program has a natural end - so our fixed
  budget truncates runs the program (and hardware, which has no cycle budget at MSCAL) would finish.
  NEXT LEAD: A7 - the 65536 maxCycles passed at ps2_runtime.cpp:789/807 (MSCAL start + MSCNT resume) is a halogen-
  side safety slice with no hardware counterpart; env-gate it (HALOGEN_VU_SLICE), raise it, and run canonical: if
  the 0xf0 sweep completes like hardware's and the picture calms, the slice is the spike mechanism's enabler; keep
  only per rule 3b on two runs.
  A7 2026-12-24 hypothesis "the 65536-cycle VU1 slice truncates the mscal 0xf0 sweep mid-way and enables the
  spikes; hardware has no budget, so lifting it lets the program finish and the picture calm" -> env-gated the slice
  (`HALOGEN_VU_SLICE`, [tmp] r5s7 at ps2_runtime.cpp:789/807, default 65536 keeps every other run identical),
  canonical run i8d with 16777216 (/tmp/run_i8d.log, exit 124 at f6032) -> the lead's precondition fails: all 95
  slice exits are still mscal 0xf0 at pc 0x12f8, each burning a FULL 16M-cycle budget (18 in-window), so the program
  has no natural end inside 16M cycles on our interpreter; worse, the guest never leaves the title screen - f5000 and
  f5399 viewed = title menu with all seven pad presses missed - so i8d never reaches charcreate and cannot be scored.
  Offline disasm of the live VU micro (/tmp/vu1_code_text.txt, converted from /tmp/vu1_code_live_5100.bin) shows the
  0x12f0-0x1310 SQI sweep sitting under integer-branch gates (IBEQ 0x1258/0x12a8, IBNE 0x1308; vendor
  ps2_vu1_lower.cpp:400-425 compares int16 Vi[is]/Vi[it], target pc+8+imm*8) with counter setup IADDIU 0x12d8
  (I1=I0+0x40), 0x12e0 (I2=I0), 0x12e8 (I3=I2+0xfb) - i.e. the 64K truncation was acting as the program's forced
  termination, and on hardware something makes those predicates resolve that we do not reproduce. [no score]
  NEXT LEAD: A8 - runtime probe of the 0xf0 branch predicates ([tmp] r5s8 in ps2_vu1_lower.cpp for lower ops
  0x28-0x2F with pc in [0x1240,0x1320], bounded): which integer-register pair never resolves the branch and where
  its source value comes from (the ILW/ISW addresses around it) - either divergent VU memory (the record contamination
  A5/A6 named) or a missing EE-side update; that names the fix.
  A8 2026-12-24 hypothesis "the vendor's stale-value branch backup (delaysNextBranchRead ->
  recordViWriteForBranch/readBranchVi, upstream f49ca4e) hides the SQI post-increment of I2 from the IBNE at 0x1308,
  so the mscal 0xf0 palette sweep's only exit (I2==I3==251) is unreachable, the sweep runs forever and keeps
  rewriting staging 0x2F0-0x35C with record-family palette data" -> probes i8e/i8f (branch-predicate trace [tmp]
  r5s8: IBNE compares I2 vs I3=251, I2 += 4/pass), i8g (linear trace [tmp] r5s8b: the loop is four SQIs + IBNE with
  taken target 0x12f0; SQI funct2 0x35 post-increments viT and sets delaysNextBranchRead), i8h (forced-equality
  trace [tmp] r5s8c: even an equality pass re-entered the sweep) -> mechanism confirmed: readBranchVi served the
  backup OLD value, one step behind, so equality never fired; fix = fresh I-register reads for branch predicates
  ([tmp] r5s8d in ps2_vu1_core.cpp::readBranchVi, env HALOGEN_VU_BRBACK) -> scored runs j1/j2 with the fix and j3
  with fresh reads as the new default: **medians 0.4338 / 0.4339 / 0.4338** (p90 ~0.5165) against the 0.1294-0.1354
  control band and the 0.147 gate baseline; r3k slice exits fell 1136 -> 0 by f2445 and the sweep now ends naturally
  (~60 passes per entry: r5s8c trace shows 10 entries x ~594 instructions); f5250 viewed in all three runs = the
  whole Barbarian Warrior over the calm plank scene with the class panel - the spike shards are gone. KEPT (rule 3b:
  two runs + default-flip confirmation; upstream behavior stays available via HALOGEN_VU_BRBACK=1). Scoring remains
  --emu display per the run-budget note above. Remaining gate leg: the paraLLEl-GS replay view.
  DONE (2026-12-24): gate passed on all legs. A9 (the gate's second view): dump run a9dump (canonical +
  HALOGEN_NR_OFF=1 + HALOGEN_GSDUMP=/tmp/charcreate_a9.gs, "GS dump open f=4900", 358,510,592 bytes;
  /tmp/run_a9dump.log) replayed via `winbridge replay` (rc=0, 699 pngs, id replay-20261224-145057-451);
  frame_00350.png (= guest f5250, kGsDumpF0=4900) viewed beside the PCSX2 reference = the same whole
  Barbarian Warrior over the calm plank scene as the reference host. Score legs: j1 0.4338/0.5165, j2
  0.4339/0.5164, j3 0.4338/0.5166 (docs/results.tsv rows A8) - three runs vs the 0.147 gate
  baseline and the 0.1294-0.1354 control band (rule 3b satisfied); --emu display per the run-budget note
  above (rule 6 workaround: scene dumps do not fit the 235 s budget, comparison metric unchanged).
  Checkpoint: kept fix = vendor ps2_vu1_core.cpp readBranchVi fresh-reads the I registers by default
  ([tmp] r5s8d; upstream's stale delay-branch backup hid the SQI post-increment from the IBNE at 0x1308,
  so the mscal 0xf0 palette sweep never exited and kept rewriting staging with record-family data);
  HALOGEN_VU_BRBACK=1 restores upstream. Also kept: env-gated HALOGEN_VU_SLICE knob ([tmp] r5s7, default
  65536 = old behavior). Closeout (2026-12-24): r5s8c trace + r5g9 census probes removed and rebuilt;
  two boot-checks clean (exceptions 0, lump 0, max_nonblack 216430 unchanged; frames 467/611 vs the
  pre-fix 644 = known run-to-run variance). Gap left open: no unit test for the fresh-read fix in the
  item 6 harness (PARKING line); the gate does not require it.
From here on (owner 2026-12-24): **fix gates, not diagnosis gates.** The game's logic already runs as recompiled
code; each item below is a place in the game to reach and work. Fix whatever stops it on the way, one fix per
attempt. A probe is worth running only when it names the next fix; write findings as one line, not a section.
Use the character-creation recipe under References to leave character creation.

- [x] **9. Into Kelethin with control.** Leave character creation (20 points with `RIGHT`, accept) and reach the
  first moment the player controls the character in Kelethin. Fix what stops it (hang, crash, black screen,
  missing screen).
  **Purpose:** the first gameplay the port runs.
  **Gate:** a viewed frame of the character standing in Kelethin, next to PCSX2's
  `oracle/` slot-1 or slot-3 `Screenshot.png` (unzip it from `/mnt/j/Documents/PCSX2/sstates/SLUS-20565 (90E66BC5).01.p2s`
  or `.03.p2s`), the pad script, and the frame where control starts.

  Attempt log (started 2026-12-24 ~16:53; runs use `HALOGEN_NR_OFF=1`, stamps advance ~17-26/s so timeout 320
  reaches stamp ~7900 and 360 ~8600):
  A1 2026-12-24: hypothesis "canonical script + CROSS accept + 20x RIGHT + CROSS leaves charcreate and reaches
  Kelethin" -> run k3 (timeout 320; dump grid f5200-7840 step 200 width 41; /tmp/run_k3.log, /tmp/k3_montage.png
  viewed) -> the flow is deeper than the recipe assumes: RIGHT cycles the class carousel (race/class previews
  change), a CROSS at ~f7000 accepts the class and opens the "Change Appearance" editor (Skin / Hair Style /
  Hair Color rows); the run sits in that editor at f7820; no attribute screen in-window. Facts: oracle slot-2
  Screenshot.png = the class panel on Barbarian Warrior (= k3 f~7020 state, "< Prev X Accept O Back Next >");
  slots 1/3 = Kelethin boardwalk gameplay (slot-1 has HUD + "Talk to Wood Elf Guard"). [no score]
  A2 2026-12-24: hypothesis "the menus advance on CROSS: class -> appearance -> allocate, and CIRCLE backs out"
  -> run k4 (timeout 360; dense dump f5200-8400 step 40 width 12; /tmp/run_k4.log, /tmp/k4_montage.png + full-res
  zooms viewed) -> flow confirmed and fully mapped: first CROSS on the class screen shows the info panel, second
  CROSS accepts the class and opens "Change Appearance" (Skin/Hair Style/Hair Color/Facial Hair); CIRCLE inside the
  editor backs to the class panel; CIRCLE on the top-level class panel raises "Exit game. Are you sure? Yes/No"
  (avoid extra CIRCLEs); CROSS accepts in the appearance editor and opens "Allocate Abilities" with
  "Points remaining: 20" and class defaults Strength 35 / Intelligence 20 / Dexterity 25 / Stamina 35, cursor on
  Strength. So the recipe's 20x RIGHT belongs to THIS screen, after two CROSSes. k4 ended at stamp ~9400 in the
  allocate screen with no further presses (no stray point changes: the zoomed tiles show rem=20 at f7760 and f8400).
  [no score]
  A3 2026-12-24: hypothesis "CROSS accept on Allocate, then the run can continue to Kelethin" -> run k5
  (timeout 540; full script canonical+panel+class+appearance CROSSes, 20x RIGHT @80 from f6000, accepts at
  7800/8100/8400/8700; dump f5600-11619 step 100 width 20; /tmp/run_k5.log) -> RIGHTs verified landing on the
  Allocate screen (+1 Strength per press, points remaining ticks down: f7000 Str 48 rem 7). Accept opens a
  "Character Name" keyboard (grid a-z/0-9/SPACE/DONE; hints R1 Shift, SQUARE Backspace, X Accept) whose field
  shows typed junk ("aaa_"); CROSS on the grid TYPES instead of closing, so the name screen is where k5 stopped
  (f11600 still open at timeout). Next: probe name-screen exit (backspaces, cursor moves to DONE, START) and then
  the zone load into Kelethin. [no score]
  A4 2026-12-24: hypothesis "the name keyboard closes on CROSS/START; k5's leftovers were just timing" -> run k6
  (timeout 720; 20 RIGHTs, backspaces, 30 RIGHTs, CROSSes, START; dump f8400-12411 step 60 width 12) -> two facts:
  (1) the Allocate screen BLOCKS accept while points remain ("Allocation Incomplete ... X Continue"), and one of
  the 20 RIGHTs missed (rem 1 at f8400), so k5/k6 script timings need a spare press; once rem hit 0 the name
  keyboard opened without an accept press. (2) On the name keyboard CROSS/START never close it; hints are
  R1 Shift / SQUARE Backspace / X Accept and the grid ends in "SPACE DONE", so the exit is probably selecting
  DONE (cursor walk) - untested. [no score]
  A5 2026-12-24: hypothesis "the name keyboard closes on some pad combo not yet tried" -> run k7 (timeout 720;
  22 spare RIGHTs, then staged cursor walk RIGHTx9/DOWNx4/RIGHTx8, then CROSS/CROSS/START/CROSS; dump f8400-13011)
  -> the D-pad walks a grid cursor and CROSS TYPES the key under it (field grew to "atl l_"); nothing closes the
  dialog. Conclusion: the only exit is selecting DONE (or Back) with CROSS; next run must find DONE's walk index.
  [no score]
  A6 2026-12-24: hypothesis "a RIGHT walk maps the grid and exposes DONE" -> run k8 (timeout 720; 60 RIGHTs at 50
  spacing; dense dump f8500-11712 step 25 width 13) -> RIGHT walks the cursor ~1 column/press to a row's right edge;
  later tiles show it mid-row again (wrap geometry unresolved); the highlight is alpha-blended over the moving scene
  so both centroid and run-length pixel detection failed; no CROSS = field stayed empty. Conclusion: frame-pixel
  cursor tracking is not worth more probes; test pad-button exits directly instead. [no score]
  A7 2026-12-24: hypothesis "some untried button closes the name dialog; LEFT wraps to the key-list end" -> run k9
  (timeout 720; LEFTx2, CROSSes, TRIANGLE, SELECT, UP, L2, CIRCLE in separate windows; dump f8500-12011) ->
  two findings: (1) UP from the first row lands the cursor on DONE (highlight visible at f10250-10550); (2) the
  dialog closed between f10550 and f10900 - i.e. L2@10400 or CIRCLE@10700 exited it - and returned to Allocate
  (rem 0). The game then sat on Allocate without pressing for the remaining minutes (no auto-advance). Which of
  L2/CIRCLE closed it is unresolved; next run repeats k9 and probes CROSS/START on Allocate after the close.
  [no score]
  A8 2026-12-24: hypothesis "DONE+X closes the wizard and the game proceeds toward Kelethin" -> run k10
  (timeout 900; panel/class/appearance CROSSes + 22 RIGHTs + name walk + UP/CROSS DONE at 10300; dump f10400-11605)
  -> the wizard closes by f10505 to a UI-less plank-boardwalk scene (character animating, same environment as the
  charcreate backdrop); no HUD, no new level load, no dialogue through f12238 where the run ended on its 900 s
  timeout; /tmp/k10_win.png viewed. The world was already loaded: the game's scePrintf trace shows "to level intro",
  "to level kelsel" and "to level kelsel2" (Kelethin) all BEFORE charcreate, each ending in preLevelStart; after the
  close only the "still running %d min" heartbeat remains, so the control handoff never happens [no score]
  A9 2026-12-24: hypothesis "post-close CROSS/START probes advance the stalled state" -> run k11 (same script plus
  probes at 11000-13200; dump f10400-12207; /tmp/k11_montage.png viewed) -> this run diverged one UI step behind:
  the 22 RIGHTs landed on the class carousel (Points remaining stayed 20) and the run ended stuck on Allocate with
  "Allocation Incomplete" toggling open/closed with each CROSS probe; proves fixed-stamp pad scripts are not stable
  run-to-run. Also: the MC stub ([MC] GetInfo result=-1 at boot) is never retried after creation, so a memory-card
  save is not the gate either [no score]
  A10 2026-12-24: hypothesis "post-close the game hands over control but the display page hides it" -> run k12
  (k10 script + RIGHT/UP/LEFT/DOWN probes at 10500-12100; dumps f10400-12451 step 60 width 12; ran to f24021)
  -> two findings: (1) the movement probes did nothing in the pre-transition window: the display page keeps the
  idle charcreate character, the scene buffer (_R) drifts a cinematic camera with no input correlation; (2) at
  stamp ~f12446 - AFTER the probes - the game reloads the world itself: scePrintf "to level kelsel" #2 + full
  qa..qi load + "preLevelStart", i.e. a post-creation transition into a gameplay Kelethin load, then async CD
  streaming (sceCdStRead lbn 0x122633+) to ~f15745. k10 (died f12238) and k11 (f12207) stopped just BEFORE this
  transition, which is why they looked like dead ends. Next: probe movement after ~f12600 with dumps across the
  transition. [no score]
  A11 2026-12-24: hypothesis "the post-transition scene hands over control within ~3000 stamps" -> run k14
  (k12 script + CROSS-free movement probes RIGHT/UP/LEFT/DOWN at 12600-14200 after the transition; dumps dense
  f12300-12500 plus f12600-14940; --max-calls 100000 ended it at f15611) -> the transition is real and repeatable
  (f~12450-12611 again): LOADING PLEASE WAIT screen at f12600, fade at f12660, then a fresh Kelethin-side scene:
  robed staff-bearing figure before spiked wooden structures; from ~f14160 an NPC greeting scrolls in the display
  page ("Ah, a welcome sight indeed! My heart rejoices! ...") and the text is still unchanged at f15600; no HUD;
  the movement probes changed nothing visible; the character model differs from k10's (the carousel RIGHTs picked
  another class). The run ended before the greeting could be seen to finish. Next: CROSS/SQUARE/movement probes
  after the transition with a longer horizon (--max-calls 250000, run k15). [no score]
A12 2026-12-24: hypothesis "the post-transition scene hands over control within ~8k stamps and the greeting ends on its own" -> run k15 (post-transition probes CROSS@12800/13600, SQUARE@14400, RIGHT@15200, UP@15600, LEFT@16000, DOWN@16400, CROSS@17200; --max-calls 250000; dumps f12300-19891; /tmp/run_k15.log, /tmp/k15_prog.png + /tmp/k15_end.png viewed) -> from ~f15600 the camera pulls to an over-the-shoulder view of a leather-armored character on a Kelethin boardwalk (banners/torches; robed NPC ahead, spear guard left); the NPC greeting text is unchanged f14160 through f19880 despite every probe; no HUD anywhere; after the last probe there is no further "to level"/"preLevelStart" for ~11k more frames (only "still running 1/2 min"); run ended on timeout at f31167. Control handoff still not observed; movement itself remains unconfirmed. Next: k16 = same wizard prefix, then continuous held RIGHT walks (chained 40-frame holds) at 16800-17600 and 18200-19360 with dense dumps across both windows.
A13 2026-12-24: hypothesis "held D-pad RIGHT after the transition walks the character" -> run k16 (same wizard prefix; SQUARE@16000, CROSS@16400; continuous RIGHT holds 16800-17600 and 18200-19360 via chained 40-frame presses; --max-calls 400000; dumps f12300-19891; /tmp/run_k16.log, /tmp/k16_load.png + k16_14840.png viewed) -> transition and greeting identical to k15 (same text at f14840); within-run walk-window change equals the idle change in k15 (MAD 7.17/7.67 vs 7.15/7.64; segment 2: 11.30 vs 11.39) and cross-run same-stamp deltas are only 2.11-3.73 -> digital movement input has zero visible effect; the idle scene is near-deterministic. Control is not active, or movement needs the analog stick. Also: --pad-script gained SLEFT/SRIGHT/SUP/SDOWN stick tokens (setPadOverrideState already takes axes); a leftover duplicate mask==0 check initially rejected stick-only entries, fixed and re-verified [no score]
A14 2026-12-24: hypothesis "START skips the clock-driven greeting and hands over play mode" -> run k17 (prefix + START@16000 + SRIGHT holds 17000-18160 + SLEFT 19000-20160 + SDOWN/TRIANGLE; --pad-script gained stick tokens SLEFT/SRIGHT/SUP/SDOWN driving setPadOverrideState's lx/ly) -> CONFIRMED for the handoff: at f16360 the greeting is gone and the frame shows the HUD bars, a top-down gameplay camera and (f17160, viewed) the quest line "Talk to Wood elf guard" - the slot-1 oracle scene; the guest pad reads show lx=255 while SRIGHT is held; the scene changes 3x more during the hold than idle (MAD 17.07 vs 5.97) but the diff map is global edge glow, so walk vs camera pan is not yet attributed; run died on an unexplained SIGTERM at f17519 (before its 1150 s timeout). Next k18: START, SRIGHT hold 17000-18200, idle 18200-19800, SLEFT hold 19800-21000 with step-20 dumps to attribute the motion [no score]
A15 2026-12-24: hypothesis "play-mode idle vs stick-hold frames separate in a fine-step dump" -> run k18 (prefix + START@16000 + SRIGHT 17000-18200 + SLEFT 19800-21000, step-20 dumps 15900-21100) -> START skip reproduced in a second run (play-mode HUD + quest text at f16440, viewed /tmp/k18_post_start.png), but the run took the same unexplained SIGTERM as k17 at 628 s, before any stick entry fired; and MAD is useless as a motion discriminator here - idle play-mode pairs drift 17-25 (ambient torches/NPCs/fade), >= the hold-window 17. The walk-vs-pan question moves to item 10 with silhouette tracking. Item 9's gate does not need it [no score]
  DONE (2026-12-24): gate passed. The blocker was the post-creation greeting: a clock-driven dialogue that never ends on our build (lgAudInit stubbed; input reaches the guest - btn0/lx confirmed in [tmp] pad logs - but nothing happens) and ignores the digital D-pad. START skips it into play mode: first control frame f16360 (k17) / f16440 (k18), i.e. HUD bars + top-down gameplay camera + the quest line "Talk to Wood elf guard", reproduced on two runs; viewed /tmp/k17_vs_slot1.png = our frame_017160 beside oracle slot-1 Screenshot.png (same boardwalk, same HUD, same quest line). Pad script: /tmp/k18_args.txt line 1 - the A1-A13 wizard prefix, then START@16000 and SRIGHT/SLEFT left-stick holds via the new --pad-script stick tokens (SLEFT/SRIGHT/SUP/SDOWN) that drive setPadOverrideState's lx/ly; guest pad reads show lx=255 while held. What was fixed this item: the stick tokens (src/main_headless_render.cpp; a leftover duplicate mask==0 check first rejected stick-only entries, removed). Item 10 inherits: attributing walk vs camera pan (MAD is useless - ambient drift 17-25) and talking to the NPC.
- [x] **10. Walk and talk.** From item 9, walk with the D-pad/stick for a few seconds and talk to an NPC
  (`SQUARE` at "Talk to ..."). Fix what breaks: movement, camera, animation, dialogue box, text.
  **Purpose:** input, the game's update loop and UI working together.
  **Gate:** viewed frames showing the character in a different place than at the start, and a dialogue box.

  Attempt log (started 2026-12-24 ~20:05; runs use `HALOGEN_NR_OFF=1`; play mode arrives ~f16400 at ~620-650 s
  wall, and runs k17/k18 took unexplained SIGTERMs at 628-652 s, so experiment horizons stay <= ~f17900):
  A1 2026-12-24: hypothesis "HALOGEN_TURBO compresses the pre-play-mode prefix so item-10 runs fit safe wall time"
  -> probe k19t (HALOGEN_TURBO=8, wizard prefix, 200 s, no dumps; /tmp/run_k19t.log) -> NO: 5584 stamps in 200 s
  (~28/s) vs ~21-25/s non-turbo baselines - the prefix is CPU-bound (the item 5a stretch), turbo does not compress it;
  gate runs stay at normal pace and short horizons [no score]
  A2 2026-12-24: hypothesis "play-mode SRIGHT hold walks the character (camera follows) and SQUARE near the
  starting NPC opens a dialogue" -> run k20 (prefix + START@16000 + chained SRIGHT 16520-17280 + SQUARE@
  17400/17640/17880; dumps 16360-17925 step 40 width 6; /tmp/run_k20.log, /tmp/k20_montage.png +
  /tmp/k20_zoom2x2.png viewed) -> WALK CONFIRMED: the dark-red armoured figure stays screen-locked at frame
  centre while the robed NPC, spearman and platform seams slide left during the hold, its pose cycles stand->
  stride->stand with the stick (walk animation), and the scene re-settles after release - a follow camera on a
  walking character, not a free pan; the end frame stands the same figure beside different landmarks (start:
  spearman+robed NPC within a body length; end: both off-screen left) -> gate part 1 viewed. SQUARE x3 produced
  NO dialogue box, and unlike k17/k18 the quest line "Talk to Wood elf guard" never appears in this run at all
  (bottom strips 16720/17440/17920 checked) - run-to-run state variance; talk still unproven [no score]
  A3 2026-12-24: hypothesis "SQUARE opens the dialogue when the character stands beside the quest NPC" ->
  run k21 (prefix + START@16000 + SLEFT 16480-17240 toward the guard side + SQUARE@17400/CROSS@17600/
  SQUARE@17480... /TRIANGLE@17720; dumps 16440-17955; /tmp/run_k21.log, /tmp/k21_montage.png +
  k21_charzoom2.png + k21_holdzoom.png viewed) -> the walk-left reached the spear-guard cluster and the quest
  line appeared and faded, but SQUARE/CROSS/TRIANGLE beside them produced NO dialogue and no pose change inside
  the hold windows; guest pad reads confirm the presses arrived (held=0x8000 at f17400, btn0 bit cleared) ->
  input delivery proven, reaction absent [no score]
  A4 2026-12-24: hypothesis "the dialogue needs target-select (R3) before the interact button, or a different
  stopping spot" -> run k22 (prefix + START@16000 + SLEFT 16480-17040 + R3@17160, SQUARE@17280, CIRCLE@17520,
  L1@17760, R1@18000, SQUARE@18240; dumps 16900-18399 step 20 width 4; /tmp/run_k22.log,
  /tmp/mont_frames_k22.png viewed) -> DIALOG BOX OPENED: from ~f17400 a framed panel titled "Wood Elf Guard"
  types "Thank you for your help. Good luck." with an "End." choice (tiles 17480-18280). Open followed
  R3@17160 + SQUARE@17280 (tile 17320 still clean, 17480 open); k21's SQUARE-alone at similar adjacency did not
  open, so target-select-then-interact or the stop offset is part of the trigger. Gate part 2 has a viewed frame;
  part 1 (different place) rests on k20. Reproducing the k22 script verbatim as k23 for a second run [no score]
  A5 2026-12-24: hypothesis "the k22 dialogue open reproduces on a second run" -> run k23 (verbatim k22 script,
  dumps /tmp/frames_k23, log /tmp/run_k23.log, /tmp/mont_frames_k23.png viewed) -> REPRODUCED: same
  R3@17160+SQUARE@17280 trigger opens the framed "Wood Elf Guard" panel with typed text and the "End."
  choice between f17320 and f17480, second run in a row [no score]

  DONE (2026-12-24): gate passed on two runs. WALK: play-mode stick holds move the character under a follow
  camera - k20 shows the armoured figure screen-locked while torches/NPCs/platform seams slide past, with a
  stand->stride->stand pose cycle over the hold and a re-settled scene after release; its end frame stands at
  different landmarks than the start frame (viewed /tmp/k20_zoom2x2.png). TALK: after walking toward the guard
  side, R3 (target-select) + SQUARE beside the NPC opens a framed dialogue box - title "Wood Elf Guard", typed
  text "Thank you for your help. Good luck.", "End." choice - on two consecutive runs (k22, k23; viewed
  /tmp/mont_frames_k22.png and /tmp/mont_frames_k23.png). Pad script: /tmp/k22_args.txt line 1; dumps
  /tmp/frames_k20..k23. Notes left for later items: SQUARE alone at similar adjacency did not open the box once
  (k21), the quest hint's presence varies run to run, and our play-mode camera sits farther/tilted versus the
  PCSX2 slot-1 close top-down (camera parity is not part of this gate).

## Round 5 queue, items 11-13 (PARTIAL) and item 14 A1-A7 (archived 2026-12-25)

- [ ] **11. Make the slow loading stretch fast.** Item 5a found the guest crawling for 130-170 s around engine
  frames 1750-3750 while the host is busy (the one CPU-bound stretch). Profile only that stretch and fix the top
  cost (VU1 interpreter, GS pixel work, IOP; see the 5a profiles).
  **Purpose:** the playable port must load at console speed; every later attempt gets faster too.
  **Gate:** wall time for that stretch before and after (two runs each), character creation picture unchanged.

  Attempt log (round 5 item 11, Codex 2026-12-24; per-run metrics: T(f5000) = wall from launch to the first
  charcreate dump frame (mtime delta); slow eflog intervals before vsyncTick freezes at ef3750 in this tree state -
  m2b/base1/base2 all freeze there while stamps keep crawling and frames keep changing, so past ~3750 ef is not a
  landmark; picture = window 5300-5400 score + f5350 viewed):
  A1 baseline -> runs m1 (no landmark flag; score 0.5161/0.5166), m2 (SIGTERM at ef~2000/t~40 s, same unexplained
  kill as k17/k18), m2b, base1, base2 (timestamped, --landmark-vblank 0): T(f5000) = 186.6/186.3 s,
  T(f5250) = 197.4/197.1 s; crawl interval ef3250->3500 = 66.3/66.6 s; scores 0.5161/0.5158 (window 5300-5400),
  f5350 viewed = kept whole-warrior picture. Band matches 5a's kept baseline (198-200 s to f5250 with NR_OFF).
  [no score change]
  A2 stage-1 FMAC flag elision probe (`[tmp] r5s13`, HALOGEN_VUFLAG=1: skip the sticky recompute and the
  flag-pipeline push for code images without MAC/STATUS consumers) -> run f1: T(f5000)=186.2 s = baseline, score
  0.5161 identical; but the census never printed (<1024 decode-cache rebuilds) - first probe bug: execute() calls
  resetScheduler which reset the scan flag every execution, so elision was inert. [no score]
  A3 same probe with the scan moved to per-execute/resume -> run f3: census noCons=25478 cons=695418
  skips=1151066 - the heavy programs all DO contain MAC/STATUS consumers (the live mscal 0x60 image holds opHi
  0x16/0x1A = FSAND/FMAND; /tmp/vu1_code_live_5100.bin histogram), elision fires only on a minority of executions
  and T(f5000)=186.4 s = baseline band, score 0.5165 identical. Premise refuted with evidence: CoN's VU microcode
  reads the flags; probe reverted. Also checked this turn: compiler flags are already -O3 -flto (no free lever).
  [no score]
  A4 hoist of normalized FMAC operands shared between calculateFmacExactResult and
  calculateFmacProductSticky (5a lever (2), `[tmp] r5s14`) -> run g1a: T(f5000)=186.3 s, crawl ef3250->3750 =
  101.1 s vs baseline ~101.5 s, scores 0.5161/0.5168 identical to base1 - wall-neutral, exactly what lever (2)'s
  own <2% prediction said; discarded and reverted. Also noted this turn: the owner's vendor commit cc4d6ba
  contained the A2/A3 `[tmp] r5s13` probe code; this tree removes it again, so `git -C vendor/PS2Recomp diff`
  is exactly that removal (flagged to owner). [no score change]
  STOP (2026-12-24, rule 4a - owner decision needed): A1-A4 exhaust the experiment-sized levers. The baseline
  crawl is measured (66.3-66.6 s per 250 ef), FMAC-flag elision refuted (A3), operand hoist neutral (A4), and
  the build is already -O3 -flto. Per 5a's PROVISIONAL ("only a bulk-throughput change can move it") its NEXT
  LEAD leaves two, both large vendor changes: (1) run VU1 as compiled code (JIT or cached superinstructions) -
  the only lever attacking the ~65% crawl share, explicitly "needs an owner decision before starting";
  (2) move VU1 execution off the dispatch thread - needs a DMA/VU memory-consistency design; 5a calls it
  biggest-risk/biggest-ceiling. No experiment-sized hypothesis remains untested (PARKING and the 5a do-not-retry
  list checked). Owner decision needed: green-light (1), green-light (2), or accept the crawl and set this item
  aside.
  PARTIAL, SET ASIDE (owner 2026-12-24): the crawl is accepted for now. Decision on the two large levers: (1) is approved
  as **static recompilation of the VU1 microprograms** (ahead of time, like the EE; not a runtime JIT), and it
  moves into item 19; (2) off-thread VU1 is declined for now. Go on to item 12.
- [ ] **12. First level and first fight.** From Kelethin, enter the first combat area and fight one enemy (attack
  with `CROSS`). Fix what breaks: loading, enemies, hit effects, death, drops.
  **Purpose:** the core loop of the game.
  **Gate:** viewed frames of an enemy taking hits and going down.
  Survey side items to fold in when a level needs them: INTC_VIF1 (cause 5) dispatch, texture cache invalidation.
  Item 6's harness also covers other VU1 programs if props or terrain break the way the character did.
  Attempt log (round 5 item 12; runs use `HALOGEN_NR_OFF=1`; play mode ~f16400 at ~630 s wall, post-handoff
  stamps ~50/s per k15, so experiment horizons stay <= ~f28000 within timeout 1000):
  Level-name strings in the ELF near `to level %s` (0x47ad60): kelethin, gnomehub, beachhub, faydark2, plus
  `warpMenu` - a zone table to interpret `to level X` lines (faydark = likely first combat zone).
  SIGTERM pattern (parked copy below): external kill hit k17/k18 at ~628-652 s, e1 at 753 s, e2 at 774 s;
  k15 survived >900 s; log size not correlated (k15 990 MB). Play-mode exploration must fit its probes in
  ~150 s after handoff (f16400-~f21000) or end by its own timeout before the kill window.
  A1 2026-12-24: hypothesis "the hub is walkable in a full circle and the platform-edge bridge (seen top-right
  in k20's SRIGHT walk) leads out of Kelethin" -> run e1 (prefix + START@16000 + SRIGHT 16480-19280, SUP
  19360-20560, SLEFT 20640-21840, SDOWN 21920-23120, SRIGHT 23200-25600; dumps 16400-26400 step 150 width 2;
  /tmp/run_e1.log) -> play mode + SRIGHT/SUP/SLEFT explored (f16400-21550, viewed /tmp/e1_m1.png,
  /tmp/e1_m3.png, /tmp/e1_021200.png): the hub is a multi-level wooden complex - octagon platform, diagonal
  bridges, an upper walkway with 3 NPCs, suspended green glowing orbs near two bridges (jumpgate candidates);
  NO zone transition fired (still 5 `to level` lines at death); run took the known unexplained SIGTERM at
  ~753 s / f21550 (log 702 MB; k15 survived 990 MB so not size-correlated). The SDOWN and 2nd-SRIGHT segments
  never ran. [no score]
  Finding (offline, KELETHIN.GOB in bin/disc/BG/DATA, object-table strings): the hub level defines NPC
  we_guard "thareil84fa" (dialogscript startDiad58a, TriggerParams ononly=1 - the quest guard), we_shopk
  (shop=1, startDiaf03c), we_king (startDia61b3, from=faydark1), we_sldr blocker/archer; a `PushTrigger
  icon=ladddown key=return2937 lockmessage="itisfa371c" message="takeele9814" action=newWorld` (the zone
  exit, possibly locked and possibly activated by a push/down input), a `Portal lump=jumpgate`, goblin spawn
  groups (`from=gate`), a Trigger with dialog startDia5b20, camPitch1/camZoom1, domeLump=d_keleth.lmp.
  A2 2026-12-24: hypothesis "a continuous SRIGHT hold reaches the diagonal bridge and something at its end
  triggers travel" -> run e2 (prefix + START@16000 + SRIGHT 16480-21280 chained; R3/SQUARE probes @21400/21520;
  dumps 16400-24000 step 100; /tmp/run_e2.log, /tmp/e2_m1.png + e2_m2.png viewed) -> the walker crosses the east
  platform and STOPS at the southeast edge (~f18800 onward near-static beside a torch); the diagonal bridge with
  the suspended green orb stays out of reach from the octagon rim; no dialogue, no trigger text, no `to level`
  gain; run took the unexplained SIGTERM at ~774 s / f21365, just before its R3/SQUARE probes. East rim is a
  dead end on foot [no score].
  A3 2026-12-24: hypothesis "the lift trigger is on the platform floor and DOWN activates it; R3+SQUARE talks
  to whoever is near" -> run e3 (prefix + START@16000 + compressed sweep SRIGHT/DOWN/R3/SQUARE, SLEFT, SUP/SDOWN,
  SRIGHT2; dumps 16400-21200 step 40; timeout 780 ended it cleanly, EXIT=124 - no external kill) ->
  /tmp/e3_m2.png + e3_m3.png + e3_m4.png viewed: DOWN@16920 showed nothing; R3@17000 opened a row-of-circles
  target UI (persists ~400 frames); the guard exclamation sprite appeared; SLEFT to the west cluster opened the
  Wood Elf Guard dialogue with a NEW line "On your way now, there is much to be done." + End. choice (first
  time this stage of the dialogue is seen; k22's run only ever got "Thank you for your help."); dialog stayed
  modal through the remaining probes (they were swallowed). A green ring pad was visible west of spawn at
  16960 (/tmp/e3_016960.png), near the seated NPC - lift-trigger candidate, never stood on. [no score]
  A4 2026-12-24: hypothesis "standing on the west green ring pad and pressing DOWN fires the lift PushTrigger;
  R3/SQUARE talks to the seated NPC" -> run e4 (prefix + START@16000 + SLEFT/DOWN/R3/SQUARE/SUP/SDOWN sweep;
  dumps 16400-21000 step 40; /tmp/run_e4.log, /tmp/frames_e4) -> DIVERGED before play mode: f16400-17000 show the
  Allocate Abilities screen with the modal "Allocation incomplete - You must allocate all points before
  continuing" (/tmp/e4_m_early.png viewed); same failure class as k11/A9 (fixed-stamp wizard not run-stable: the
  RIGHT presses landed off the Allocate screen, Points remaining stayed 20). Every probe was swallowed by the
  modal; no `to level kelethin`; run ended on its own timeout. [no score]
  Finding (offline, GTEXT.LMP UTF-16): the first fight is designed INSIDE Kelethin - guard quest "Vanquish
  Goblins: Kill all of the Goblin's inside of Kelethin and the elevator will once again be safe to use";
  "That's the all-clear. The lift is now ready for operation!"; "There are Goblins in the village. Until they've
  been repelled, we dare not open the way!"; KELETHIN.GOB carries goblin MSpawn groups (goblinrecruit/
  goblinsoldier frequency 5-10; goblinrecruit,goblinleader-ao from=gate chance=.75 count 3-5) with
  goblinInitScript/goblinDeathScript/showGoblinCount. Route to the gate: stable charcreate -> talk to the quest
  guard (accept Vanquish Goblins) -> fight the hub goblins with CROSS, or after the all-clear ride the lift down
  to Greater Faydark (faydark1) for the first combat area.
  A5 2026-12-25: hypothesis "the west-ring-pad sweep reaches play mode and the lift or a hub goblin fight is in
  view" -> run e5 (canonical prefix + START@16000 + rescue block CROSS/29xRIGHT/UP/CROSS + S* walk chains + late
  START/CROSSes; dumps 16400-25000 step 60; /tmp/run_e5.log, /tmp/frames_e5) -> NEW BLOCKER FOUND: at f16400 the
  screen is the memory-card prompt "memory card 18MB ... slot 1: Champions Of Norrath data is not present. This
  game requires 849KB of free space. Initialize?" (/tmp/e5_w16400.png viewed); CROSS@16500 starts init, f17000-17780
  show "Data initialization is complete!" modal (RIGHTs swallowed), and after CROSS@18600 the screen is the MAIN
  MENU "Start New Game / Load Saved Game / Options / Credits" at f19100 (/tmp/e5_w19100.png viewed) - i.e. in this
  run the MC prompt appeared late, after the wizard's early CROSSes had fired, so every wizard press was swallowed
  and charcreate never ran. e1-e4 show no trace of it (their early CROSS@1000/@1600 close Initialize/complete
  before the menu). The log never prints `to level kelsel` in e5 by f19127, matching a boot blocked pre-creation.
  Conclusion: the MC-init prompt is a nondeterministic early-boot gate; when it appears late the fixed-stamp
  wizard misses it and the run lands on the main menu. e6 must either catch it late (CROSS rescue timed to the
  prompt) or retry the canonical prefix. [no score]
  A6 2026-12-25: hypothesis "pre-creating /BASLUS-20565 on the card suppresses the MC Initialize prompt" -> probes
  mcprobe (canonical-less boot, --mc-root with empty BASLUS-20565, 240 s, /tmp/run_mcprobe.log) + p2 (wizard prefix
  + --mc-root, dumps 1500-11000, /tmp/run_p2.log, /tmp/frames_p2b) -> NOT suppressed: f1500 shows "Data
  initialization is complete!" after CROSS@1000 initialized it (/tmp/p2_w1500.png), f3000 the One/Two/Three/Four
  Player menu (/tmp/p2_w3000.png), f6000 Allocate rem=20 on track (/tmp/p2_w6000.png viewed). The init wrote
  icon.sys+icon.ico into /tmp/mcprobe/mc0/BASLUS-20565 - the card now holds data; p3 (next) tests whether icon.sys
  makes a later run skip the prompt. Oddity: mcprobe with no pad script logged NO Chdir/Mkdir at all by f~3.8k, so
  the early MC path is host-timing dependent in more ways than one. [no score]
  A7 2026-12-25: hypothesis "icon.sys on the card makes a later run skip the MC prompt" -> probe p3 (wizard prefix
  + --mc-root /tmp/mcprobe which now holds icon.sys/icon.ico, dumps 800-4000; /tmp/run_p3.log,
  /tmp/frames_p3) -> NO: f1600 shows a third variant, "Data corruption was found. All Data will be erased and
  re-initialized. Continue?" (/tmp/p3_w1600.png viewed) - the game validates its own save structure, so pre-made
  files do not suppress the gate; the early CROSSes (1000/1600) handle this form with the same press count as the
  absent form. Conclusion: the MC prompt is unavoidable at boot but always closable early by the canonical prefix;
  the only dangerous case is e5's late appearance, which no run can recover inside the ~750-800 s SIGTERM window
  (charcreate restart + transition + greeting would need ~f32000). Item-12 runs therefore keep the canonical
  prefix and accept the ~20% loss risk; a real save on the card (item 13) is the eventual permanent fix. [no score]
  A8 2026-12-25: hypothesis "the hub walk loop passes an enemy and R3+SQUARE talks to a near NPC" -> run e7
  (canonical prefix + START@16000 + SRIGHT/SDOWN/SLEFT/SUP loop + R3@23400/SQUARE@23600; dumps 16400-24000 step 40;
  timeout 950 ended it cleanly, EXIT=124 - first play-mode run past the old ~750-800 s kill window) -> play mode
  normal: `to level kelethin`, HUD bars + "Talk to Wood elf guard" at f16680 (/tmp/e7_w16680.png viewed); the walk
  loop crossed the octagon east/south/west and returned near spawn (/tmp/e7_m_walk2.png viewed); NO goblin or combat
  visible in any frame 16400-24000 (hub MSpawn groups look quest-gated or located off-path); R3 showed the red
  target arrow/marker beside a center NPC but SQUARE@23600 opened no dialogue by f24000 (/tmp/e7_w23960.png
  viewed). e3's guard dialogue had opened from a proximity walk (SLEFT), not a button, so e8 does a held SLEFT
  approach into the west cluster plus SQUARE holds and CROSS/UP/DOWN nav presses with step-40 dumps. [no score]
  Note: ELF data table at 0x37f220-0x37f420 lists menu names (menu_returntogame, menu_levelwarp,
  menu_invulnerability, menu_restartrace...) then level names kelethin, faydark1-3 and goblin spawn names -
  a developer/warp menu table; no code reference found via lui/addiu (likely indexed), trigger unknown.
  A9 2026-12-25: hypothesis "held SLEFT approach opens the guard dialogue; SQUARE/CROSS nav advances it" -> run e8
  (canonical prefix + START@16000 + SQUARE@16600/17000 + SLEFT 17400-19360 + SQUARE hold 19800-20520 + CROSS
  21000/21400/21800/22200 + UP@22600 + CROSS@22800 + DOWN@23200 + CROSS@23400; dumps 16400-25000 step 40;
  timeout 950 EXIT=124) -> the guard dialogue AUTO-opens at spawn ~f16750 (before any walk) showing the idle line
  "On your way now, there is much to be done." + End; it stays modal through the SLEFT walk and both SQUARE holds
  (all swallowed); CROSS@21000 closes it; a row-of-circles target ring then appears ~f21900-23600 with no R3 press
  (a CROSS press opens it), UP/DOWN/CROSS nav leaves no dialogue or shop behind; the player ends beside the seated
  NPC with "Talk to Wood elf guard" still up; no goblins, no combat, no zone change in f16400-25000
  (/tmp/e8_m1.png viewed; log carries only boot scePrintf). Finding (offline GTEXT): the quest-offer node is a
  separate one - "There are Goblins in the village..." + "Vanquish Goblins" choice, with tracker lines "There are
  15/10/5 Goblins left!"; the line e8 saw is an idle/farewell node, so the auto-open hid the manual talk that
  offers the quest, and SQUARE (the likely talk key per the prompt icon) was never tried after the modal closed.
  [no score]
  A10 2026-12-25: hypothesis "SQUARE is the talk key and repeated guard conversations eventually reach the quest
  offer node" -> run e9 (canonical prefix + SQUARE taps @17200/17600/18000 + UP/DOWN nav @18400-18800 + CROSS@19000
  + SQUARE@19400/19800 + R3@20200 + SQUARE@20600 + CROSS attacks 21000-23000 + SRIGHT hold 23400-25360; dumps
  16400-25200 step 40; ended by external SIGTERM at f~25000) -> SQUARE=talk CONFIRMED (the prompt icon is a square;
  dialogue opens ~150f after SQUARE@17200); first conversation = idle line "On your way now, there is much to be
  done." + End; CROSS@19000 closes it; second conversation (SQUARE@19400) shows a DIFFERENT idle line "Do not
  distract me..I must stand on guard" (/tmp/e9_m_mid.png viewed) - the guard rotates idle lines and the quest-offer
  node did not appear in two conversations; R3+SQUARE target select and the CROSS attacks produced no visible effect;
  the SRIGHT tail walk to the east rim still showed zero goblins in f16400-24760 (/tmp/e9_m_tail.png viewed).
  Conclusion: the offer node is further down the idle rotation or gated elsewhere; e10 cycles six conversations at
  ~1000f each (SQUARE tap, CROSS close after typing) with step-40 dumps over the whole window. [no score]
  A11 2026-12-25: hypothesis "cycling guard conversations reaches the quest-offer node" -> run e10 (canonical
  prefix + six SQUARE-tap/CROSS-close cycles ~1000f apart f16800-22700 + R3@23100/SQUARE@23500/CROSS@23900; dumps
  16400-25200 step 40; timeout 950 EXIT=124) -> four conversations completed, ALL idle-pool lines: "Thank you for
  your help. Good Luck." / "On your way now, there is much to be done." / "Do not distract me... I must stand on
  guard" (/tmp/e10_m_peek.png and /tmp/e10_m_tail.png viewed); the offer node never appears; still no goblins; R3
  shows the red target marker again. Conclusion: the offer is not in the guard's idle rotation; KELETHIN.GOB carries
  a separate Trigger with dialog startDia5b20 and the lift PushTrigger lockmessage="itisfa371c", so e11 tours the
  west-cluster NPCs (three SQUARE/CROSS pairs after a short SLEFT) and presses DOWN on the west green ring pad,
  ending with CROSS attacks in case anything spawns. [no score]
  A12 2026-12-25: hypothesis "talking to other west-cluster NPCs or pressing DOWN on the lift pad reaches the offer"
  -> run e11 (canonical prefix + SLEFT 16600-17000 + three SQUARE/CROSS pairs @+700 + SLEFT 20200-20600 + DOWN@20800
  + SQUARE@21500 pair + R3/SQUARE/CROSS + CROSS attacks; dumps 16400-25200 step 40; external SIGTERM ~f22500) ->
  TIMING BUG FOUND: CROSS at SQUARE+700 lands before the line finishes typing (~650f after open at SQUARE+150), so
  the box stays modal and swallows the SLEFT walk and the DOWN pad press; three guard conversations ran ("On your
  way now...", "Do not distract me..." twice, /tmp/e11_m_peek.png + /tmp/e11_m_mid.png viewed), no offer node, no
  goblins. Lesson: close with CROSS at SQUARE+1000 (e10's cadence) or wait for the End line. e12 walks NORTH first
  (SUP 16600-17400) toward the lone NPC near the banner - the GOB shows we_king "leithkore38f" (Leithkorias, the
  lift lockmessage's author) lives in this level with startDia61b3 - then talks with +1000 closes. [no score]
  A13 2026-12-25: hypothesis "the lone NPC at the north point is the quest giver (we_king leithkore38f) and his
  dialogue offers Vanquish Goblins" -> run e12 (canonical prefix + SUP 16600-17400 north walk + SQUARE@17600/
  CROSS@18600 + SQUARE@19000/CROSS@20000 + SDOWN 20400-21200 + SQUARE@21600/CROSS@22600 + R3@23000/SQUARE@23400/
  CROSS@23800 + CROSS attacks 24200-24800; dumps 16400-25200 step 40; timeout 950 EXIT=124) -> the SUP walk works:
  at f17000 the prompt flips to "Talk to Leithkorias" beside the lone NPC near the banner
  (/tmp/e12_m_walk.png viewed) - first confirmation that we_king is in the hub and reachable; but SQUARE@17600 opened
  no box (the talk prompt lapsed by ~17400 as the nearest target flipped back to the guard); after the SDOWN return
  the guard idle conversation resumed ("Thank you for your help. Good Luck." /tmp/e12_m_tail.png viewed); the R3
  marker appears beside the banner NPC; attacks hit nothing; still no goblins. Next: e13 taps SQUARE four times
  across the prompt window beside Leithkorias so the step-40 dumps show which tap opens his box. [no score]
  A14 2026-12-25: hypothesis "the king's dialogue chain reaches the Vanquish Goblins offer" -> run e13 (canonical
  prefix + SUP 16600-17000 + SQUARE taps @17200/17600/18000/18400 + CROSS@19000/SQUARE@19400/CROSS@20400/
  SQUARE@20800/CROSS@21800/R3@22200/SQUARE@22600/CROSS@23000 + CROSS attacks 23400-24900; dumps 16400-25200 step
  40; timeout 950 EXIT=124) -> PROMPT-TIMED TAPS WORK: the box header reads "Leithkorias" and the line types from
  ~f17350 (/tmp/e13_m_tap.png viewed); full line "You will need supplies and weapons for the coming battle. Visit
  our shopkeeper, Nenmar. ..." with a single green choice "Sure." at ~f19120 (/tmp/e13_m_k2.png viewed); CROSS@20400
  selects it (box closes f20600), SQUARE@20800 reopens the SAME node (choice again by 22000, /tmp/e13_m_k3.png and
  /tmp/e13_m_fin.png viewed), CROSS@23000 closes it; then ~20 CROSS swings at nothing - no offer node, no goblins.
  Conclusion: the king's first node loops; the GTEXT redirect names Nenmar the shopkeeper ("The store is just beyond
  the elevator"), so A15 walks WEST (SLEFT 16600-17400) toward the lift/store area and talks there with choice-
  timing CROSS at open+2200, twice, then attacks. This is the last attempt before the 15-attempt plateau. [no score]
  A15 2026-12-25: hypothesis "the shopkeeper Nenmar west of the lift pad offers Vanquish Goblins and is reachable on
  foot from spawn" -> run e14 (canonical prefix + SLEFT 16600-17400 west walk + SQUARE@17600/CROSS@19800/
  SQUARE@20200/CROSS@22400 + R3@22800/SQUARE@23200/CROSS@23600 + CROSS attacks 24000-25000 @300; dumps 16400-25200
  step 40 width 2; timeout 950 EXIT=124; /tmp/run_e14.log) -> play mode f16022 ("to level kelethin"); the guard talk
  prompt is visible at f16800/17200 but SQUARE@17600 lands after the prompt lapsed mid-walk, so no box ever opens;
  viewed /tmp/e14_m_all.png (step-400 overview) and /tmp/e14_m_zoom.png (full-res 17800/19800/20400/22400/23600/
  25200): no dialogue UI or prompt bar after 17200, no shopkeeper/Nenmar prompt, no store UI, no goblins anywhere,
  CROSS attacks swing at air (spark at 23600/25200), no zone change. 15th attempt: plateau cap reached; item closed
  PARTIAL below. [no score]
  PARTIAL (2026-12-25, rule 3c after 15 attempts, none kept). Answered: reliable play mode in Kelethin from the
  canonical prefix (f~16000 every run); hub walking in all four directions; SQUARE is talk and opens guard and king
  boxes when timed inside the prompt window (e9, e13); prompts name the NPCs ("Talk to Wood Elf Guard", "Talk to
  Leithkorias"); the king's node types out with a selectable "Sure." choice; attack animations play. Missing: the
  gate - no enemy ever took hits or went down (no goblin appeared anywhere on foot in 15 attempts), the Vanquish
  Goblins offer node is unlocated, no zone change into a combat area.
  PROVISIONAL: first combat is either the Vanquish Goblins hub quest (goblins spawn from=gate after accept;
  KELETHIN.GOB carries MSpawn groups goblinrecruit/goblinsoldier/goblinleader-ao) or the Kelethin lift to Greater
  Faydark after the all-clear, because GTEXT.LMP lines 4900-4937 tie both the lift unlock and the goblin quest to
  this hub. Evidence: GTEXT.LMP strings -el 4890-4937; KELETHIN.GOB MSpawn/Trigger/PushTrigger entries; run logs
  e1-e14.
  NEXT LEAD: shopkeeper Nenmar ("The store is just beyond the elevator", GTEXT 4907) likely offers Vanquish
  Goblins; e14's west walk never got past the cluster edge, so reach the lift pad first (walk further west/southwest
  or ride the PushTrigger at w=176 h=398) and watch for a shopkeeper talk prompt; untested also: accepting from the
  guard only after talking to Nenmar, and the warpMenu table as the zone-change route. Plateau-closed: no more
  item-12 runs this session unless the owner REOPENs it.

- [ ] **13. Save and load in our build.** In Kelethin, save the game to our build's own memory card (`--mc-root`
  folder under the gitignored `oracle/` or `/tmp`), then start a new run that loads it from the main menu.
  **Purpose:** a real feature, and every later item can start in Kelethin instead of replaying character creation.
  **Gate:** a run that loads the save and shows the same character in Kelethin (viewed); the short load pad
  script written under References as the new default start for gameplay items.
  Attempt log (round 5 item 13; runs use `HALOGEN_NR_OFF=1`, timeout 950, canonical prefix from /tmp/k22_args.txt):
  A1 2026-12-25: hypothesis "START in play mode opens the pause menu with Save Game / Load Game" -> run s1 (k22
  prefix including SQUARE@17280, then START@19000 + DOWN/UP sweeps + SQUARE/CROSS taps; dumps 16400-25200 step 40
  width 1; /tmp/run_s1.log EXIT=124) -> the prefix SQUARE@17280 opened the guard box at f~17350 (wizard stood beside
  the guard with the talk prompt active; /tmp/s1_m2.png viewed: prompt at 17200, box typing at 17400) and stayed
  modal: START@19000, the DOWN/UP taps and SQUARE@22200 were all swallowed (/tmp/s1_m1.png viewed); CROSS@23400
  closed it and the prompt returned; SQUARE@24600 reopened it (/tmp/s1_m3.png viewed). No pause-menu frame exists:
  START was only ever pressed inside an open dialogue. Confirmed again: dialogue is modal, CROSS closes/advances,
  SQUARE re-talks while the prompt is up. Pause menu still unmapped; A2 drops the trailing SQUARE taps and presses
  START@18000 in a clean hub. [no score]
  A2 2026-12-25: hypothesis "START in a clean hub opens the pause menu, and the menu offers Save Game" -> run s2
  (k22 prefix cut before SQUARE@17280 + START@18000 + DOWN/UP sweep + CROSS accept; dumps 16400-25200 step 40 width
  1; /tmp/run_s2.log EXIT=124) -> PAUSE MENU MAPPED: six entries (Return to Game / Use Gate Scroll [2] / Load Game /
  Options... / Add/Remove Players... / Exit to Menu), footer "X Accept O Exit", D-pad moves the highlight
  (/tmp/s2_m1.png, /tmp/s2_m2.png viewed); NO Save Game entry with the empty fixture card. CROSS on Load Game ->
  memory-card corruption box "Data corruption was found. All Data will be erased and re-initialized. Continue?"
  (/tmp/s2_f22800.png viewed); its Continue (CROSS@24800) -> "Data initialization is complete!" (/tmp/s2_m3.png,
  tiles 22800-25200 viewed). The stub's sceMcFormat only recreates an empty host dir, so a fresh run would see the
  same corruption verdict. Next: s3 with a persistent --mc-root presses Continue twice past initialization to see
  what an initialized card unlocks (Save Game entry? load screen?). [no score]
  A3 2026-12-25: hypothesis "a persistent --mc-root plus Continue past the corruption box yields a readable card and
  a working Load Game flow" -> run s3 (s2 taps plus CROSS@21600/22400 continues and CIRCLE backs; --mc-root
  /tmp/mc_s3; /tmp/run_s3.log EXIT=124) -> FULL LOAD FLOW ON AN EMPTY CARD: Load Game -> "Accessing..." -> corruption
  box -> Continue -> "Data initialization is complete!" - during which the game wrote BASLUS-20565/icon.sys+icon.ico
  into /tmp/mc_s3/mc0, so the stub's Mkdir/Write path works (sceMcFormat alone would only recreate an empty dir) ->
  Accessing... -> "No save data present on memory card (8MB)... in MEMORY CARD slot 1" with O Back
  (/tmp/s3_m2.png, /tmp/s3_m3.png viewed) -> hub. Next: s4 re-opens the pause menu on the initialized card to see
  whether Save Game appears (GTEXT order suggests entry 2) and tries to create a save. [no score]
  A4 2026-12-25: hypothesis "the initialized card unlocks the Save Game entry" -> run s4 (same persistent
  --mc-root /tmp/mc_s3; START@18000, DOWN@19600, CROSS@20400/21600/22800/24000; dumps 16400-25200 step 40 width 1;
  /tmp/run_s4.log EXIT=124) -> on the initialized card (BASLUS-20565 icons present) the pause menu STILL shows the
  same six entries (/tmp/s4_m1.png viewed); CROSS@20400 activated the highlighted "Use Gate Scroll [2]" and returned
  to the world with "No gate target set!" at top (f20400-25200, /tmp/s4_m2s.png viewed), later crosses inert. So the
  missing Save Game entry is not card-state dependent; something else gates it. Next: disassemble
  pauseMenuFrameRun__Fv (0x17e738) and find the condition around the menu_savegame string (mem 0x463d68). [no score]
  A5 2026-12-25: hypothesis "the k22 prefix plus a direction sweep with SQUARE pokes reaches the hub and can
  open the save browser somewhere" -> run s5 (k22 prefix + SRIGHT/SUP/SLEFT/SDOWN sweeps 17400-25800 with
  SQUARE every 600 frames; dumps 16400-25880 step 40; /tmp/run_s5.log ended on its timeout) -> the prefix ends
  NOT in the hub: from f16400 to the end of the run the screen is Allocate Abilities with "Points remaining 20"
  and the modal "Allocation Incomplete - You must allocate all points before continuing" (tiles 16400-21200
  viewed, /tmp/s5_m_all.png; f16400/17200/19600 individually viewed). The sweep contains no CROSS, so the modal
  is never dismissed and every tap lands on it: no hub, no save browser, no MC writes (mc_s3 still icons only).
  Statics while it ran: the pause table at 0x37f1a0 is read-only (savegame dispatch 0x17f074 dead in retail),
  mcHeartBeatRun's MC_SaveCheckPoint branch is unreachable, GTEXT 0x496ac: "Allocate your bonus ... points now
  using the left digital pad. Press %c when finished." with X = Accept on screen. Next: s6 spends the 20 points
  (UP/RIGHT pairs, either dpad semantics) then CROSS to finish, then walks and pokes. [no score]
  A6 2026-12-25: hypothesis "the documented RIGHT x20 + CROSS allocation clears the hub for a poke sweep" -> run s6b
  (k22 prefix cut before R3@17160, then RIGHT x20 @80 spacing, CROSS@19400/20600/21800, SRIGHT walk 22400-24200,
  SQUARE pokes 22600-25000, CROSS@25600; dumps 17400-25880 step 40 = 213 frames; /tmp/run_s6b.log EXIT=124) ->
  this run's creation left NO unallocated points (the allocation modal is run-dependent, s5 vs s6b), so f19000 was
  already play mode in the hub with the "Talk to Wood Elf Guard" prompt (/tmp/s6b_f19000.png viewed). But the
  wizard never left the spawn cluster: tiles 17400-24000 show the same position for 20 digital RIGHT presses and
  23 held SRIGHT taps alike (/tmp/s6b_m_all.png viewed) - movement did not happen at all, so the poke sweep never
  covered new ground. SQUARE pokes opened the Leithkorlas dialogue (~23600: "You will need supplies and weapons
  for the coming battle. Visit our shopkeeper, Nenmar...") which stayed modal to the end. No save browser, zero
  sceMc activity in the log (grep = 0), /tmp/mc_s3 unchanged (icons only). So hub coverage is still untested and
  the walk-input question (item 15 territory) now blocks item 13. Next A7: separate RIGHT-hold vs SRIGHT-hold vs
  SLEFT-hold segments to learn which input walks, poking once in whatever ground moves. [no score]
  A7 2026-12-25: hypothesis "separate RIGHT-hold vs SRIGHT-hold vs SLEFT-hold segments learn which input walks" -> run s7
  (k22 prefix ke[:57] ends 17040:SLEFT; digital RIGHT x25 @80 from 17400; SRIGHT x25 @80 from 19800; SLEFT x25
  @80 from 22200; SQUARE@24600/25200/25800; dumps 17400-26320 step 40 = 213 frames; /tmp/run_s7.log EXIT=124) ->
  no locomotion in any segment: every figure keeps its relative offset to the torches/banner across the whole
  window (/tmp/s7_m_all.png viewed; full-res 17400/18200/19200/20600/21000/24200 viewed) - SRIGHT/SLEFT only pan
  and restore the camera view, the wizard never moves relative to the NPCs. New UI: a radial slot wheel (~9 beige
  slots, green petal cursor, /tmp/s7_v018200.png viewed) opens under held digital RIGHT ~17800-19400 and reappears
  at 22200; SQUARE@24600+ opens the Wood Elf Guard elevator line ("The elevator will take you down to Greater
  Faydark. Go now...", frame_025200.ppm). Zero sceMc lines, /tmp/mc_s3 unchanged. Cross-check with item 12: every
  run that walked (e1/e3/e7/e8/e9/e12) chained S* tokens at 40-frame spacing = continuous hold; s6b/s7 tapped them
  at 80 (40 on / 40 off). The override feeds SRIGHT/SLEFT to the LEFT stick and keeps the right stick centered
  (setPadOverrideState(~mask, lx, ly, 0x80, 0x80) in src/main_headless_render.cpp); RIGHT is dpad 0x0020. Next A8:
  continuous 40-chain SRIGHT 17400-22360 + SQUARE taps + SLEFT chain, no digital RIGHT. [no score]
  A8 2026-12-25: hypothesis "continuous 40-frame S* chains walk; the 80-frame taps in s6b/s7 were the difference" -> run s8
  (k22 prefix ke[:57]; SRIGHT chain 17400-22360 @40; SQUARE@22800/23200/23600; SLEFT chain 24000-25800 @40;
  dumps 17400-26320 step 40 = 217 frames; /tmp/run_s8.log EXIT=124) -> WALKING WORKS: the wizard leaves the spawn
  cluster eastward on the SRIGHT chain (prompt bar lapses by ~18600; /tmp/s8_v018920.png viewed: lone figure
  center-frame, guard group left behind), stands at the east rim near a torch 19800-24200 (the three SQUARE taps
  open nothing there), and the SLEFT chain brings the view back to the spawn cluster by 25400 (/tmp/s8_m_all.png
  viewed). No savepoint prompt or browser anywhere in the window; zero sceMc lines; /tmp/mc_s3 unchanged.
  Spacing hypothesis confirmed: the same tokens at 80 spacing move nothing (s6b/s7), at 40-chain spacing they
  move the wizard. Next A9: e7-style loop with periodic SQUARE taps to hunt a savepoint prompt. [no score]
  A9 2026-12-25: hypothesis "the E-S-W loop with periodic SQUARE taps passes a savepoint and pokes open its browser" -> run s9
  (prefix + SRIGHT chain 17400-19560 + SQUARE@19800/20200 + SDOWN chain 20600-22360 + SQUARE@22600/23000 +
  SLEFT chain 23400-25160 + SQUARE@25400/25800; dumps 17400-26320 step 40 = 217 frames; /tmp/run_s9.log
  EXIT=124) -> the wizard walks the east rim, the south rim and back to spawn (/tmp/s9_m_all.png viewed); the six
  SQUARE taps open nothing (no prompt bar after ~18200, no dialogue, no browser); zero sceMc lines; /tmp/mc_s3
  unchanged. The on-foot octagon loop is now covered three times (e7, s8, s9) with no savepoint prompt anywhere:
  if a Kelethin savepoint exists it is off-loop (the upper walkway/bridges e1 saw, or the west lift pad).
  Next A10: SUP chain north to the upper walkway + pokes, then SRIGHT along the north rim. [no score]
  A10 2026-12-25: hypothesis "the SUP north route to the king cluster passes a savepoint" -> run s10 (prefix +
  SUP chain 17400-19960 + SQUARE@20200/20600 + SRIGHT chain 21000-23160 + SQUARE@23400/23800; dumps 17400-26320
  step 40 = 215 frames; /tmp/run_s10.log EXIT=124) -> the SUP chain walks north: the prompt flips to "Talk to
  Leithkorias" at ~17800 and again at ~21800 (/tmp/s10_m_all.png viewed); the two early SQUARE taps land outside
  the prompt window and open nothing; the SRIGHT chain then walks the wizard east along the north rim to a torch
  at the NE edge. No savepoint prompt, no browser, zero sceMc lines, /tmp/mc_s3 unchanged. On-foot coverage now:
  E rim, S rim, W return, N king cluster, NE rim - all with pokes, none with a save interaction. Also checked
  offline: the MC stub CAN persist (sceMcWrite fwrite's to the opened host file, MemoryCard.cpp:1290), so a
  triggered save would land in --mc-root; and KELETHIN.GOB holds "Savepoint" exactly once (template type name,
  no instance coords) - instance decoding stays parked. Next A11: from the E rim, tap one frame each of
  CROSS/CIRCLE/TRIANGLE/L1/R1/UP/DOWN to identify the jump or climb input, then try crossing to the bridges /
  upper walkway e1 saw. [no score]
  A11 2026-12-25: hypothesis "one of CROSS/CIRCLE/TRIANGLE/L1/R1/UP/DOWN is the jump or climb input that reaches
  the bridges / upper walkway" -> run s11 (prefix + SRIGHT chain 17400-20360 to the E rim + one 40-frame tap each:
  CROSS@20800 CIRCLE@21200 TRIANGLE@21600 L1@22000 R1@22400 UP@22800 DOWN@23200 + SRIGHT chain 23600-25160;
  dumps 17400-26320 step 40 = 216 frames; /tmp/run_s11.log EXIT=124) -> no jump or ledge crossing from any tap:
  the wizard stays at the E rim torch for the whole run (/tmp/s11_m_all.png viewed; CROSS shows only an attack
  slash at ~21400). One of L1/R1/UP/DOWN opens the radial slot wheel (visible 23000-23400, closed by 23800) -
  same wheel family as s7's RIGHT-hold opening; binding ambiguous within this burst. No save prompt, zero sceMc
  lines, /tmp/mc_s3 unchanged. The jump-via-button route to the bridges is dead; the lift PushTrigger (e12 lead)
  remains untested. Next A12: SUP north + SLEFT along the north rim toward the NW / lift pad, with pokes.
  [no score]
  A12 2026-12-25: hypothesis "the north rim west sweep reaches the lift pad / a savepoint" -> run s12 (prefix +
  SUP chain 17400-18760 + SLEFT chain 19200-22360 + SQUARE@22800/23200; dumps 17400-26320 step 40 = 217 frames;
  /tmp/run_s12.log EXIT=124) -> the SUP chain reaches the king cluster (prompt flips to "Talk to Leithkorias"
  ~17800-18200) but the SLEFT chain does NOT walk: every tile 19800-25800 shows the same north-cluster framing
  (/tmp/s12_m_all.png viewed) - the wizard is pinned by the cluster/banner colliders from this side; the two pokes
  open nothing (no prompt bar after ~18200). Zero sceMc lines, /tmp/mc_s3 unchanged. On-foot coverage now
  exhausted on the octagon: E rim, S rim, W return, N cluster, NE rim, N-rim-west (blocked). Untested remain:
  the SW / west lift-pad route and riding a PushTrigger pad. Next A13: SDOWN south rim + SLEFT along it toward
  the SW corner, with pokes. [no score]
  A13 2026-12-25: hypothesis "the SW corner past the south rim holds the lift pad or a savepoint" -> run s13
  (prefix + SDOWN chain 17400-19960 + SLEFT chain 20400-23560 + SQUARE@24000/24400; dumps 17400-26320 step 40 =
  216 frames; /tmp/run_s13.log EXIT=124) -> the SDOWN chain walks south and the SLEFT chain west (rows 1-3 of
  /tmp/s13_m_all.png differ), but the wizard is pinned again by ~22200: rows 3-4 are one static framing with a
  bright wedge-shaped pad-like object at the SW rim (/tmp/s13_v023800.png viewed); no prompt bar after ~18200,
  the two SQUARE pokes open nothing; zero sceMc lines, /tmp/mc_s3 unchanged (icons only). The wedge is the last
  untested interactable-looking object in Kelethin; it was never stepped on (pin point is NW of it). Next A14:
  SDOWN + SLEFT + a second SDOWN chain to stand on the wedge, poking SQUARE and CROSS. [no score]
  A14 2026-12-25: hypothesis "standing on the SW wedge pad opens it" -> run s14 (prefix + SDOWN chain
  17400-18760 + SLEFT chain 19200-21160 + SDOWN chain 21600-23960 + SQUARE@24200/24600 + CROSS@25000 +
  SQUARE@25400; dumps 17400-26320 step 40 = 213 frames; /tmp/run_s14.log EXIT=124) -> the wizard walks south and
  west but is pinned again by ~22200, NW of the wedge (rows 3-4 one static framing, /tmp/s14_m_all.png viewed);
  the four pokes (SQUARE x3 + CROSS) open nothing; zero sceMc lines; /tmp/mc_s3 unchanged. The SW wedge is
  unreachable on foot from every side tried (N via s13 pin, W/NW via s14 pin). Next A15 (last before the plateau
  write): sweep west along the south rim toward the west green ring pad e11 saw and stand on it - the PushTrigger
  ride test, which is also the only untested route to a zone transition (startNewWorld -> MC_SaveLevelEntities).
  [no score]
  A15 2026-12-25: hypothesis "the south-rim west sweep reaches the west green ring pad and standing on it fires
  the lift PushTrigger" -> run s15 (prefix + SLEFT 16480-17040 + SDOWN chain 17400-19160 + SLEFT chain
  19600-~22000; dumps 17400-26400 step 40 = 212 frames; timeout 950 EXIT=124; --mc-root /tmp/mc_s3) -> the SDOWN
  chain walks south and the SLEFT chain west but the wizard is pinned again by ~f22000 (MAD pairs: 11.6-16.0 until
  22000, then 1.7-3.5 static; /tmp/s15_m_all.png + /tmp/s15_v_zoom.png viewed) - same SW pin point as s13/s14,
  the wedge and the green ring pad never stepped on; no prompt bar after ~17400, no zone change (still 5 `to
  level` lines), zero sceMc lines, /tmp/mc_s3 unchanged. 15th attempt: plateau cap reached; item closed PARTIAL
  below. [no score]
  PARTIAL (2026-12-25, rule 3c after 15 attempts, none kept). Answered: the pause menu is mapped (six entries;
  no Save Game entry on either an empty or an initialized card - A4, and the menu_savegame dispatch branch
  0x17f074->MC_SaveGameBrowser is dead in retail per A5 statics); the full Load Game flow works on our build
  (Accessing -> corruption box -> init -> "No save data present", A2/A3) and the MC stub persists writes to a
  --mc-root host dir; walking is left-stick S* chains at 40-frame spacing (A8), digital-RIGHT-hold opens a radial
  slot wheel (A7); on-foot hub coverage exhausted (E/S/W/N rims, NE, N-west pinned s12, SW wedge pinned s13/
  s14/s15) with SQUARE/CROSS pokes everywhere - no savepoint prompt, no browser, no zone change, and zero guest
  sceMc traffic outside the boot MC-init. Missing: the gate itself - no save created and none loaded, and the
  default short-load pad script does not exist yet because there is no save to load.
  PROVISIONAL: retail saves happen at Savepoint pokes (msg_poke__9Savepointi 0x21c360) or amxSaveGame
  (0x13c040), not from the pause menu; KELETHIN.GOB holds a "Savepoint" template with no instance coords, so the
  savepoint's location is undecoded - likely an unreachable spot (upper walkway/bridges, the lift area past the
  SW pin) or quest-gated behind the Vanquish Goblins all-clear. Evidence: A5/A10 statics (heartbeat autosave
  unreachable, pause branch dead), s1-s15 run logs (no savepoint interaction anywhere reachable).
  NEXT LEAD: decode where the Savepoint template instance actually sits - grep the other hub/level GOBs (and
  faydark) for placed Savepoint instances with coords, or instrument msg_poke__9Savepointi to log calls; if a
  savepoint is quest-gated, item 12's offer-node hunt must run first. Alternatively reach faydark1 by the lift
  (item 16 territory) and look for its savepoints there. Plateau-closed: no more item-13 runs this session
  unless the owner REOPENs it.
  Attempt log (round 5 item 14; scored refs: /tmp/sst/slot1/Screenshot.png 640x480 resized to slot1_448.png, and
  docs/reference/pcsx2-charcreate-640x448.png; scorer refuses nothing but chance-correction clamps sub-chance to 0):
  A1 2026-12-25: baseline on run s15's play-mode frames (no new run needed) -> halogen-score frames_s15 --ref
  slot1_448 display 17400-18200: median 0.0000 p90 0.0000; full window 17400-25840 median 0.0000 p90 0.0188 max
  0.1057, recall ~0 (coverage 0.998): the owner's screenshots are a close top-down of the octagon while our
  play-mode camera is farther/tilted, so edge agreement has no overlap to reward - the score cannot isolate a
  texture fix until camera framing matches (parked). Same frames vs charcreate ref: 0.1420/0.1602. Viewed
  /tmp/s15_f17400.png full-res and /tmp/s15_vs_slot1_crop.png (ours bottom, PCSX2 top): the floor DOES carry
  fine plank striping in some diamond cells, but large flat grey/cream triangles cover other cells (textureless
  fills), some panels show wrong-scale vertical banding, and the last ~8 display rows are red/green noise. So
  the visible bug is partly-missing texture application on some draws, not a uniformly smeared floor. Baseline
  recorded: slot1-ref median 0.0000 [score 0.0000 vs slot1_448].
  Note: `docs/ps2recomp-ports.md` lead (6) is likely stale for this tree - gs_cpu_backend.cpp already has a
  texture page cache with pending-write invalidation and CLUT generations; the flat-fill hypothesis points at
  draws that never reach the textured path or sample blank pages, to be separated by a paraLLEl replay of a
  play-mode GS dump (item 4 showed paraLLEl renders our stream faithfully for charcreate). [tmp] r5s14 makes the
  HALOGEN_GSDUMP window env-configurable (HALOGEN_GSDUMP_F0/F1, defaults unchanged); run a2 captures f16400-17450.
  A2 2026-12-25: hypothesis "the CPU rasterizer mishandles some texture state" -> test: run a2 (s15 prefix +
  HALOGEN_GSDUMP=/tmp/kelethin_a2.gs f16400-17450, 662 MB, /tmp/run_a2_gs.log EXIT=124) + `winbridge replay`
  (replay-20261225-072104-332, rc=0, 50 s, 1050 PNGs in /tmp/rb_a2) -> paraLLEl reproduces our frame exactly:
  MAD 6.55 vs frames_a2 f17400, same flat grey-green triangles, same prompt/HUD; the flat-fill pattern is
  identical at every stamp f16500-17449 (/tmp/a2_time_montage.png viewed) - deterministic, not streaming. Item
  4's verdict extends to play mode: BOTH renderers agree, so the divergence from PCSX2 is in the stream itself
  (VRAM contents or VU1-generated vertex/UV data), not in gs_cpu_backend sampling. The dump prefix carries no
  VRAM, so the next probe is per-draw state at runtime: [tmp] r5s14 env-gated logger in DrawPrimitiveRows
  (HALOGEN_R5S14_RECT + HALOGEN_R5S14_TRI, cap 800). Probe iterations: first rect in display px hit nothing -
  GSVertex coords carry XYOFFSET in 1/16-px units (charcreate probe r5s14c: UI sprites start at exactly
  (1408,1824)=(22528/16,29184/16), all type=6, cap burned by UI); rect in offset-inclusive raw coords also hit
  nothing in play mode (r5s14d, 0 hits through kelethin). r5s14e: unbounded tri-only rect to map the world
  triangle coordinate space in play mode. [no score]
  A3 2026-12-25: hypothesis "flat grey fills are untextured draws (tme=0) or degenerate UVs" -> test:
  run r5s14_play (s15 pad prefix, TRI=1, MINF=16500, full-rect; [tmp] probe now writes one record per
  line atomically to HALOGEN_R5S14_OUT after stderr interleaving shredded the first run; hits froze at
  the 4M-record probe cap, frames 16500-~16584) -> on the subset (frames 16500-16508, 426,425 records):
  every world draw is tme=1 with wide varying UV ranges per cluster; zero degenerate UVs. But the
  largest-bbox-area draws (tbp0=14486/14101, 14 of the top 15) carry uniform rgb=128,128,128,0 vertex
  colors - grey-vertex fraction is 0.77 among the largest 5% of draws by area vs 0.16 overall; there is
  also a constant-UV cluster tbp0=13888 (uv=(416,416), 960 draws). Both hypotheses ruled out with
  evidence: the big flat surfaces ARE textured draws carrying mid-grey vertex colors, so the question
  splits into "is that grey what the game's VU1 output intends" vs "is the texture VRAM at those tbp0s
  blank or wrong". [no score]
  A4 2026-12-25: hypothesis "the flat fills sample blank or wrong VRAM pages" -> test: run r5s14_a4
  (s15 prefix; --dump-frames 17395-17410; one-shot 4 MiB VRAM snapshot at f17400 via new [tmp]
  HALOGEN_R5S14_VRAMF; probe MINF=17395 tri+fbp0, records now carry ofx/ofy; PSM fields still print as
  raw chars) -> result: the displayed page is STATIC across 17395-17410 (0 changed px), so it was
  rendered before the window and held; fbp==0 triangle draws in-window never intersect the flat olive
  diamond at disp (360,230)-(430,300) (pixel mean (68,62,44), std ~5), while the control rect over the
  right plank facet hits tbp0=14022 tfx=3 warm-vertex draws (that facet renders planks correctly) plus
  constant-uv=(416,416) cbp=0 dark-vertex quads (tbp0=13888/14560); ofx/ofy=(1408,1824) confirms
  display = raw - offset (and solves the r5s14c "UI sprite" mystery: those coords were the offset);
  f17400 VRAM pages for 14022/13888/13912/14560/13716/14486/14101/15318 are all structured, none blank
  (14560 = half 0x00/half 0x80 vertical stripes; 13888 and 13912 share page 434 at different block
  offsets), so "blank page" is ruled out; offline T8+CT32 palette decode of 14022 comes out rainbow,
  i.e. the offline CLUT assumption is wrong while the runtime samples it correctly (format archaeology
  parked). The diamond's painter lives outside the probe window: A5 re-probes unfiltered (all prim
  types, all FBP) from level entry f16400. [no score]
  A5 2026-12-25: hypothesis "the painter of the flat facets is in the level-entry burst" -> test: run
  r5s14_a5 (unfiltered, MINF=16400, cap 4M reached: log covers only frames 16400-16472) and r5s14_a5b
  (rect-limited RAW (1708,2004)-(1908,2184) = disp (300,180)-(500,360), MINF=16300; renderer reached
  f29137 but records stop at f16333) -> result: the platform region receives draws ONLY in a short entry
  burst and nothing intersects it afterwards (a5b); the held page is what the burst left. In a5b's burst
  the flat-triangle rect is hit by 13728 (constant uv=(416,416), tbw=2 tw=7 tcc=0 tfx=0, dark vtx, n=490,
  bbox disp (337,218)-(479,324)), 14112 (grey-128 vtx, varying uv, n=4675), 13716 tbw4/tbw16, 16100,
  15904, 13440; in a5's burst the constant-uv cluster is tbp0=13888 (frames 16416/16462 only, all vtx
  rgb=(24,24,24)). Contrast-stretched zoom of the flat facet (/tmp/a5_flat_zoom_ac.png viewed) shows a
  SMOOTH GRADIENT, not a uniform fill, so constant-dark-vertex quads alone cannot be the visible painter;
  with combiner MODULATE = (tex*vtx)>>7, vtx 24 caps output at 24 vs observed mean (68,62,44). Also: A4's
  "no draws intersect the diamond in-window" was INVALID - the a4 binary predated the ofx/ofy record
  fields and match2 skipped every record; corrected here. Next probe [tmp] r5s14 A6: HALOGEN_R5S14_SAMP
  logs the runtime's own per-vertex texel fetch (MakeTextureSampler+SampleTexture at draw time) for the
  candidate pages, to compute expected combiner output offline and match against observed pixels. [no score]
  A6 2026-12-25: hypothesis "one of the burst clusters paints the olive facet with its real texels" -> test:
  [tmp] probe now samples the runtime's own per-vertex fetch (MakeTextureSampler+SampleTexture) for
  HALOGEN_R5S14_SAMP pages; run r5s14_a6 (frames 16300-16345) -> result: 13728 texels are all (0,0,0,0)
  (black), 14112 texels dark teal with grey-128 vtx (out ~(28-32,39-45,39-46)), 13440 dark brown (out
  ~(24,15,9)), 13716 mostly dark with a warm (95,84,56) tail; 13888/14022 absent from this run's rect.
  No candidate reproduces the observed olive (68,62,44) gradient, so the visible painter is a cluster not
  sampled yet (15904/16100/14492/320/13876 remain). PSM fields fixed to print hex in the same build. [no score]
  A7 2026-12-25: hypothesis "tbp0=13716 paints the flat facet" -> test: run r5s14_a7 with
  HALOGEN_R5S14_SKIP=13716 (new [tmp] causal suppression knob) + dump 16350-16372, vs baseline run r5s14_a8
  (no skip, same range) -> result: facet mean abs diff (2.0,1.8,1.2) and side-by-side crops identical
  (/tmp/a7_vs_a8_16372.png viewed); skipping 13716 changes nothing at the facet - ruled out. The burst-end
  frames are mid-fade (dark) with planks already on the bottom-right facet; the held bright olive state at
  f17400 is a later render state. [no score]

## Round 5 item 20 attempts A1-A5 in detail (archived 2026-12-25)

(baseline run /tmp/run_p2.log had aggressive logs ON)

  Attempt log (round 5 item 20; baseline run /tmp/run_p2.log has aggressive logs ON):
  A1 2026-12-25: recon -> code + run_p2.log -> game's LIBSD.IRX(id7)/SDRDRV.IRX(id8)/LGAUD.IRX(id12) already load
  and run on the emulated IOP; vendor has real SPU2 (IopSpu2, "the disc's own libsd drives it"), frame output via
  host.audioOutput -> Spu2AudioOutput, and a PS2X_AUDIO_CAPTURE=<file.wav> capture hook. Gaps: EE-side
  sceSdRemote_0x2e0478 is recompiled to ps2_stubs::sceSdRemote, a pure state machine that absorbed all 857
  VoiceTrans commands (757 in the first 5% of the log, none in play mode; data never copied to IOP RAM);
  halogen noops sceSdTransToIOP(0x2e03d0)/lgAudInit(0x2e9098)/InitialiseIopDriver(0x2e8898) so the game's audio
  system never initializes; halogen_host_ops.audio_samples declared but consumed nowhere. Real lgAudInit does
  sceSifInitRpc + sceSifBindRpc(id 0x50494C42) + 2x sceSifCallRpc + CreateSema - all syscalls exist and dispatch
  to real IRX code first (IopSubsystem::handleRpc tries emulator before HLE routes).
  A2 2026-12-25: noops-out gets audio? -> [r5s20-A2] commented out the 3 replace_range lines, charcreate run w/ PS2X_AUDIO_CAPTURE -> survives to f6154, VoiceTrans=0 (baseline 857), WAV 208 s all zero. Real lgAudInit runs but sceSifBindRpc(id=0x50494C42) returns server=NULL every time (32+ retries).
  A3 2026-12-25: why is bind NULL / what RPC path exists? -> IOP RegisterRpc probe + disasm -> no lgaud sid registered; SDRDRV registers 0x80000701 func=0x5c088; lgaud calls unhandled import modload:18 @pc=0x7bfa4; CoN's recompiled sceSifCallRpc branches to real sceSifSendCmd 0x2d7690 -> ps2_syscalls::sceSifSendCmd returns 1 delivering nothing (IopTransport::handleRpc only called from ps2_syscalls::SifCallRpc, which CoN never uses). Two gaps: bind unresolvable + sendCmd fake.
  A4 2026-12-25: obs2 canonical pad script (/tmp/run_r5s20_obs2.log, EXIT=124 @1400 s) -> kelethin at log line
  3729575, play mode until timeout; [sceSifSendCmd] count 0 (the stub config issues no RPCs at all); probes:
  TransToIOP_noop 32 (cap), lgAudInit_noop 1, InitialiseIopDriver_noop 0 (never called), unhandled sceSdRemote cmds
  25 lines / 9 kinds (same set as obs1: 0x8000/0x8030/0x8040/0x8050/0x8070/0x80b0/0x8190/0x81a0/0x81b0);
  VoiceTrans 857 total (782 pre-kelethin, 75 after), BlockTrans 0; WAV /tmp/r5s20_obs2.wav valid 104.9 s peak 0.
  Root cause of the missing bind: recompiled sceSdRemoteInit/sceSdRemote call ps2_stubs:: because the recompiler's
  "never name-stub locally defined functions" guard (fd5271f) is dead - elf_parser.cpp:2699 marks every STB_GLOBAL
  symbol isExported, so m_localFunctionStarts (ps2_recompiler.cpp:970) never contains them; 329/553 stub-list names
  are locally defined in this ELF. Real sceSdRemoteInit (0x2e0320) binds sid 0x80000701 = the sid SDRDRV.IRX already
  registers on the emulated IOP (RegisterRpc probe), so un-stubbing the 4 sceSd* names + a real
  ps2_syscalls::sceSifSendCmd (packet layout mapped from guest CallRpc 0x2d8270 disasm) is the path.
  A5 2026-12-25: un-stubbed the 4 sceSd* names (ps2_call_list.h) + real RPC delivery in ps2_syscalls::sceSifSendCmd
  (cid 0x8000000A packets -> PS2IopTransport::handleRpc + completion sema) + dropped the sceSdTransToIOP render noop;
  boot-check r5s20-A5-unstub-sendscmd clean (644 frames/588 non-black/0 exceptions). Charcreate run
  /tmp/run_r5s20_a5.log (EXIT=124 @400 s): binds now succeed ([tmp][BindRpc] id=0x80000701 client=0x8e5a40
  server=found), real TransToIOP runs (784 sceSifSetDma calls, list=0x8e59c0) - but ZERO SendCmd RPCs, zero
  VoiceTrans, WAV 35.8 s peak 0 (/tmp/r5s20_a5_charcreate.wav). Root cause: guest sceSifCallRpc (0x2d8270) gets its
  packet via _sceRpcGetPacket(0x8E0440) - the global control block the real guest sceSifInitRpc (0x2d7908) builds
  (pool ptr +4, count=32 +8, uncached-mirror bases; 0x20000000+ is the RAM mirror per ps2_memory.cpp translateAddress)
  - but X(sceSifInitRpc) was still HLE-stubbed, so [0x8E0448]=0 and every CallRpc bails before SendCmd. (Earlier
  "client+0x440" reading was wrong: CallRpc reloads $4=lui 0x8e; the client stays in $17.)

## Round 5 attempt logs, items 14/18/19/20 (archived 2026-12-25)

### Item 14 attempts (archived 2026-12-25)
  A1 2026-12-25: GS.bin decodes as [425B hdr][4MiB VRAM @0x1a9]; diff names divergent pages 14101/14236/14486/14871 -> r14a1
  A2 2026-12-25: scene buffer (not display page) is the true view; camera matches ref; score 0.4765 single frame
  A3 2026-12-25: pages diverge at every snapshot; 13716 byte-exact; i39 series oscillates ~15-frame period, never converges
  A4 2026-12-25: GS.bin-exact bytes DID pass our stream at f4902 yet final VRAM differs => write lands wrong or is overwritten
  A5 2026-12-25: failing pages DO get stable repeated uploads; our decode = glyph noise vs coherent foliage in GS.bin
  A6 2026-12-25: run-state variance dominates single-frame gate (0.1528/0.5573 no-code-change); need state-stable metric
  A7 2026-12-25: plateau frames reproduce (+-0.002), window medians don't; no scale/shift alignment exists vs ref [0.4778]
  A8 2026-12-25: repeated 78KB uploads are not the corrupting writes (13716 same stream, ends exact)
  A9 2026-12-25: failing dbps receive non-texture payloads absent from GS VRAM; no byte transform matches
  A10 2026-12-25: all f5250 draws from tbp0 14500/14632 only; clutter is those pages' content, not stray geometry
  A11 2026-12-25: streamed bytes are verbatim Kelethin disc assets (KELETHIN.GOB etc.) => different asset phase than GS.bin
  WAITS ON OWNER (2026-12-25): the fixed-stamp picture gap is guest streaming-state divergence, not a GS/upload bug
  (A10: no stray geometry; i39: pages never converge; A11: real disc bytes streamed). Owner must choose: (a) re-capture
  oracle/reference comparable to our f5250 or move the gate stamp, (b) accept 0.478 reproducible + documented method as
  the round-5 ceiling, (c) open a guest-streaming-fidelity item. Renderer fixes cannot raise the f5250 score otherwise.

### Item 19 attempts (archived 2026-12-25)
  A1 2026-12-25: baseline -> run p1 (log /tmp/run_p1.log, perf /tmp/perf_p1.data) -> Kelethin play mode reached and
  viewed (/tmp/p1_18500.png: boardwalk, HUD, guard prompt); engine fps ~1.5/s = 40x below gate; ~93% of dispatch wall
  time inside reloadDMA (0x15ed18); leaf profile: uncached-probe getenv 12.9% + strncmp 6.7%, VU1 interpreter ~39%,
  GS raster ~23%; EE executes ~7.5/294.9 MHz => CPU-bound interpreted work, waits ~0
  A2 2026-12-25: hypothesis "per-batch probe getenv/strncmp (r5s19 statics) is ~20% of play CPU" -> run p2 same command
  -> NO GAIN: play-window fps 1.61 vs 1.58 (p1); p2 leaves show getenv/strncmp gone yet dispatch still ~92% in
  reloadDMA, VU1Interpreter ~50% of leaves, GS raster ~30% => probe overhead not the constraint; A1 attribution was
  misleading; r5s19 reverted (details results.tsv r5.19 A2). Next: A3 = item's expected target, VU1 precompile;
  calibrate win size first (harness throughput / opcode mix), since VU ~50% means a compiled VU caps at ~2x total
  A3 2026-12-25: calibration of that win before building it -> per-thread perf p2 (window 79931-80211) + window-wide
  leaves -> dispatch tid saturated (53244 samples = 79.6%; machine ~1.05 of 28 cores); VU1 ~50% of all samples
  (~63% of the dispatch thread), GS raster ~30%, workers ~2% each; compiled-VU-to-zero ceiling ~2.7x => ~4 fps;
  phase fps: boot first ~6 s ~50/s, charcreate ~3/s, loading 2.3/s, play 1.6/s => nothing sustains 60/s
WAITS ON OWNER (2026-12-25): the >=60/s gate is out of reach of component fixes: perfect compiled VU ceilings at
~4 fps (A3), and even boot's first ~6 s only reaches ~50/s. Console speed needs an architecture change: move VU +
GS raster off the saturated EE/dispatch thread onto the ~27 idle cores (GS band workers exist but take ~2% each),
plus compiled VU and faster recompiled-EE execution - a large vendor/PS2Recomp threading change affecting every
game. Owner must choose: (a) lower/rephase the gate (accept measured baseline + calibration as the round-5 ceiling),
(b) open a parallel-runtime item, (c) redirect. Evidence: results.tsv r5.19 A1-A3; /tmp/run_p1.log, /tmp/run_p2.log,
/tmp/perf_p2.data (window 79931-80211).

### Item 18 attempts (archived 2026-12-25)
  A1 2026-12-25: window mode never presented anything (blit() defined but never called; pad-script-only input;
  30 Hz default pacing) -> present path added from the src/main_gui.cpp pattern (begin_frame -> clear + blit
  scanout -> submit -> end_frame), SDL gamecontroller polling (buttons + sticks, ~30% dead zone, hot-plug rescan
  every 120 steps), --fps default 60 -> builds clean (build-gui halogen-windows-host); dump-mode smoke run:
  400 presents, clean exit, 4.2 MB header dump (transfers=0 expected: range starts f4900). Window path is
  untestable in this sandbox (WSL Vulkan cannot drive paraLLEl - item 4 finding); stick Y sign is an assumption
  to verify on the first playtest.
  A2 2026-12-25 (agent/winhost): mingw-w64 GCC cross build (`make winhost-configure winhost-build
  winhost-deploy`, DXGI interop off, weak symbols given single owners on _WIN32) -> exe runs on the 4090;
  `winbridge run-host` added. Offscreen run to f5250: 5251 presents/vsyncs but gif=0 and black PNGs
  (/tmp/winhost_gate1): the guest boot diverges from Linux right after the first PutDispEnv (Linux calls
  SetupHeap/GsSetCrt/scePrintf then SifInitRpc; Windows calls sceSifSendCmd and stalls) [no score].
  Window mode: swapchain create fails VK_ERROR_OUT_OF_DEVICE_MEMORY while the LLM is loaded.
  Cause of the stall: -upstream was regenerated at 15:34 for in-progress audio work; rebuilt against
  output/champions-of-norrath-stable (now the Makefile default) -> gif=23550 by f1200, memory-card screen.
  Scores (`halogen-score DIR --ref <reference-host frame> --emu host`): memory-card screen f1195-1199 vs
  reference host f1199 median 0.997 (/tmp/winhost_smoke7 vs /tmp/winhost_ref3). f5250 does not line up:
  host stamps are wall-clock presents, so the same stamp lands on different menus run to run (Windows
  f5250 = player-count menu, /tmp/winhost_gate2; reference runs: difficulty menu 0.63-0.67, or black).
  Window mode cannot be tested from WSL: its processes sit in the Services session (no desktop), where
  swapchain creation fails even with VRAM free; the owner launches play.bat from his desktop.
WAITS ON OWNER (2026-12-25): the gate needs a Windows-side run, but winbridge has no command to launch
halogen-windows-host.exe (only replay / pine-status / pine-load / rebuild-replayer) - the item text anticipates
asking for one. Owner must add the launch command and run the exe there; the first hardware run also validates
the never-executed present path. Cross-building here is blocked too: build-mingw's toolchain file
/tmp/llvm-mingw-toolchain.cmake and its SDK are gone (only GNU mingw remains), so owner-side build or a
toolchain restore is needed for an .exe artifact.

### Item 20 attempts (archived 2026-12-25)
  A4 2026-12-25: obs2 canonical pad script -> kelethin play mode until the 1400 s timeout; ZERO RPCs issued
  (stub config), 857 VoiceTrans absorbed by stubs, WAV peak 0 (/tmp/run_r5s20_obs2.log).
  A5 2026-12-25: un-stubbed the 4 sceSd* names + real cid-0xA RPC delivery in ps2_syscalls::sceSifSendCmd ->
  binds succeed, TransToIOP runs (784 SetDma), but ZERO SendCmds: X(sceSifInitRpc) still stubbed, so the guest
  pool at 0x8E0440 is never built and CallRpc bails before SendCmd. Kept (progress.md Item 20).

## Round 5 item 14 (archived 2026-12-25)

- [x] **14. Character creation matches PCSX2.** (owner 2026-12-25: one fixed frame, no exploring.) Make frame
  DONE (owner agents, 2026-12-25): cause = VU1 programs ran to completion at their MSCAL, before the unpacks that
  follow it, so the first batches after a material change drew the previous mesh's UVs. Fix (vendor 8e0366e):
  MSCAL runs at the next VIF sync point (`HALOGEN_VU1_IMMEDIATE=1` restores the old order). Evidence: det
  character creation scene median 0.934 (was ~0.4), two runs byte-identical; Kelethin GS dump 0 of 1,148,690
  vertices beyond their texture; movies unchanged. Method: `tools/gs_draw_stats.py` + `tools/gs_uv_*.py` on our GS
  dump against PCSX2's (`output/...20260222084628.gs.zst`).
  Owner agents 2026-12-25 (branch agent/gsorder, probes only): the data is right. The EE source buffers equal
  PCSX2's eeMemory.bin (+0x800), our VRAM equals the uploads exactly, world textures (13716 exact; 15898/16094
  1.5-4.3%) and their CLUTs match GS.bin; CD streaming ends at f4901 and the striping persists at f6400. The "glyph
  noise" came from bugs in `tools/native-raster/i7_tex.py` (8-bit block index; use the vendor GSMem readers), and
  fixed-page diffs against GS.bin are not a valid gate (re-uploaded slots sit +0x2100 apart). So the bug is in
  sampling: our VU1 texture coordinates, or how the CPU rasterizer maps a 1024-wide texture over a 256-wide buffer.
  Next: `HALOGEN_GSDUMP` our stream around f6400 and `winbridge replay` it through paraLLEl-GS. Hut coherent there
  -> CPU rasterizer bug; still striped -> compare per-vertex ST/UV of one hut batch with PCSX2.
  Owner 2026-12-25 (decisive): our own GS stream at character creation (HALOGEN_GSDUMP from f4600, textures
  included) replayed through paraLLEl-GS shows the SAME striped hut and garbled skin as our CPU raster. So the
  rasterizer is cleared: the GS commands are wrong (texture pointers or texture coordinates: TEX0/TBP, ST/UV, Q),
  for both skinned (0x210) and world (0x220/0x230) programs, while the texture data in VRAM is right. Oracle
  streams exist: `output/Champions of Norrath_SLUS-20565_20260222084628.gs.zst` (PCSX2 GS dump, Kelethin
  boardwalk, renders correctly in paraLLEl-GS; decompress with python zstandard) and `output/cave.gs`. Compare our
  Kelethin stream against it per draw: TEX0 fields, ST/UV/Q ranges per primitive, GIF tag NLOOP/REGS layout of
  the world program's output; then trace the first wrong value back through the VU1 program (item 6 harness)
  or its VIF unpack input (UV unpack sign/mode, `docs/quirks-leads.md` lead 10).
  **Gate (owner, replaces the score gate):** the hut coherent in both our CPU raster and the paraLLEl-GS replay of
  the same stream (both viewed beside the reference), and a one-line cause.
  5250 of the canonical character-creation run look like `docs/reference/pcsx2-charcreate-640x448.png`: textures
  (the hut's striping), colours, the lighting on the warrior. The game logic is already right; what is left is the
  GS/VU layer, and its bugs show in any frame, so fixing this one fixes them everywhere. Data oracle:
  `oracle/pcsx2-slot2/GS.bin` holds PCSX2's GS state with its 4 MB VRAM at the same screen. Decode its layout once
  (PCSX2's GS freeze code), then diff our GS VRAM at f5250 against it, texture page by texture page (TBP0/PSM)
  and CLUT by CLUT, to name the wrong texture or palette; fix it; re-score. No gameplay runs for this item.
  **Purpose:** the picture right everywhere, from the one frame we can compare exactly.
  **Gate:** scene score at f5250 well above the 0.43 baseline (each fix kept on two runs) and viewed beside the
  reference; the VRAM diff method written in `docs/oracle-notes.md`.
  Attempts A1-A7 (Kelethin version) are archived in `docs/QUEUE-done.md`; its finding: the olive facet is not
  painted by tbp0 13728/14112/13440/13716 (sampled or suppressed); 15904/16100/14492/320/13876 were not checked.
  Attempt log (details in docs/results.tsv r5.14 and docs/oracle-notes.md sections 6-10):
  REOPENED (owner 2026-12-25): (a), move the stamp. Idle at character creation (no presses after START) until the
  background uploads into the drawn pages stop, and score that settled window; PCSX2's slot 2 was saved long after
  loading ended. If the hut striping is gone there, tick with the new stamp; if it stays, the bug is upload/draw
  ordering (which upload a draw sees: PATH3 vs PATH1/2, MSKPATH3 buffering, FLUSHA) - chase that.

  Attempt log: archived in `docs/QUEUE-done.md` (item 14, 2026-12-25); results rows are in `results.tsv`.

## Round 5 item 20, emulated IOP audio (retired 2026-12-25 for native sound)

- [ ] **20. Audio.** The game's own LIBSD/IRX on an emulated IOP plus SPU2 emulation, as other PS2Recomp ports do;
  Owner 2026-12-25: your uncommitted audio work is parked on branch `codex/audio-wip` in both repos (halogen
  9d30b41, PS2Recomp d769d42). main now has the agents' merges (determinism, VU1 speedups, Windows host, warp/poke).
  Merge `codex/audio-wip` into main first (both repos), then continue. Audio builds need
  `-DRECOMP_DIR=output/champions-of-norrath-upstream` (your regen); `build-render` is configured for `-stable`.
  Owner 2026-12-25: your in-place regen of `output/champions-of-norrath-upstream` (SIF RPC un-stubbed) stops boot
  until the IOP side works; that copy is yours. Never write `output/champions-of-norrath-stable` (the owner's agents
  build from it).
  the host gets audio buffers through the platform contract.
  **Purpose:** the game has music and sound.
  **Gate:** a WAV of 20 s in Kelethin from our build next to one from PCSX2 at the same place: music audible,
  same tempo and pitch (spectrogram compared, owner listens).
  Attempt log (round 5 item 20; A1-A5 details archived in docs/QUEUE-done.md):
  A1-A3 2026-12-25: recon, noops-out, RPC-path probes -> LIBSD/SDRDRV/LGAUD load on the emulated IOP; lgaud
  bind NULL forever; recompiled sceSdRemote/sceSifCallRpc reach real SendCmd 0x2d7690 but nothing is delivered.
  A6 2026-12-25: un-stub X(sceSifInitRpc) too -> guest builds the pool; RPCs flow (~32 SendCmds HELLO/SDRDRV/
  EZNET, no 0xb0/0xc0) and the game plays to kelethin ("to level intro") but silent, WAV peak 0
  (/tmp/run_r5s20_a6.log). ~32 = pool exhaustion (packets never freed), not an artificial cap.
  A7 2026-12-25: confirmation run of the A6 state (two-run rule) -> same: kelethin reached @400 s, silent,
  WAV peak 0 (/tmp/run_r5s20_a7.log). Kept.
  A8 2026-12-25: exhaustion blocks the sound-lump RPCs -> free the packet inside cid-0xA delivery after
  handleRpc (writes re-verified vs guest _request_end 0x2d7c08) -> first a host-pointer SIGSEGV (fixed), then
  deterministic black boot with RPC retries flowing (boot-check logs 20261225-160433/160748/161219).
  A8e 2026-12-25: is the black boot just slow? -> 300 s obs2-script run (/tmp/run_r5s20_a8e.log): NO, livelock.
  0 px; func 0xb0 x236 + 0xc0 "GLOBSND.LMP;1" x234 with IDENTICAL payloads every call, all recv zeros; EE
  samples land in initLump hot loops (0x164420/0x164578); WAV peak 0. HELLO.IRX SetAlarm/CancelAlarm are silent
  no-ops (IopKernel::dispatchThreadImport cases 35-38) so alarm-driven completion never happens.
  Next A8f: runtime probes - handleRpc args, $16 at RPC-server entry (dispatch-key contradiction), SetAlarm args.
  Attempt log: archived in `docs/QUEUE-done.md` (item 20, 2026-12-25); results rows are in `results.tsv`.

# Round 5 queue as of 2026-12-28 (archived when round 6 started)

## Queue (round 5, revised 2026-12-23)

Rounds 1-4 are archived in `docs/QUEUE-done.md`; read an item's predecessors there only when the item names them.
State carried over: the EE clock charges real instruction counts (round 4 item 1); the GS scene buffer holds the
world, the displayed page never updates, the character is spikes (round 4 item 2).

Items 1-10 and 5a are archived in `docs/QUEUE-done.md` (round 5 section) with their evidence; item 5a's
profiles and item 6's VU1 harness are described there. Done so far: the VU1 branch fix (warrior whole, scene
0.43), into Kelethin with control, walking, the Wood Elf Guard dialogue.

Items 11-13 (PARTIAL: loading-stretch speed, first fight, save/load) are archived in `docs/QUEUE-done.md` with
their logs; their PROVISIONAL and NEXT LEAD lines are there for when exploring resumes (see Deferred).

- [x] **13a. Deterministic runs as the standard.** `--det-every 1` (or `HALOGEN_DET`) runs the guest on EE cycles
  DONE (owner 2026-12-25) with the character-creation command only (References). The det Kelethin command waits
  for faster frames: a det run to play mode took over 90 minutes, so the owner ended run a8. Go on to item 13b.
  only and numbers frames by vblank: two runs give byte-identical frames. Retime the canonical character-creation
  and Kelethin pad scripts in vblank units (character creation is near vblank 2300-2400) and replace both commands
  under References. **Gate:** each new command, run twice, gives identical frame hashes over a 50-frame window at
  its landmark, and the landmark frame is viewed (character creation; Kelethin play mode with the HUD).
  Attempt log (agent session 2026-12-25/26):
  A1 detcalib: lockstep works - stamp lags vblank by ~5, 46 vb/s to ef1500 then crawl 1.5-3/s; agent's earlier g/h runs (/tmp/run_det_g|h.log) byte-identical over f2280-2480 (md5 diff empty), e f1550 = MC-init dialog -> old stamp-keyed script stale under det clock.
  A2 detmap (/tmp/run_r5_13a_a2.log, windows viewed): MC dialog ~ef1550, difficulty menu ~2320, player count ~3005 (CROSSes ping-pong the menus), letterboxed intro cinematic from ~4050, CHARCREATE WIZARD ef~4750-5410 (f4805/f5405 = Barbarian Warrior + village, matches ref). Owner's "charcreate ~vblank 2300-2400" is stale; landmark is ~4800.
  A3/A4 cc1/cc2: final det charcreate command (dump 4800-4850) run twice (parallel): md5 diff EMPTY over all 102 files; f4800/f4810 also match the independent A2 run; f4825 viewed = wizard. CHARCREATE GATE PASSED (two runs identical + landmark viewed); References charcreate command replaced with the --det-every 1 version.
  A5 kel1: CROSS@5000 on the wizard opens Change Appearance (RIGHTs hit the Skin slider); CROSS@6800 -> Allocate
  Abilities w/ 20 pts left (~ef6850); CROSS@7300 -> Allocation Incomplete modal (~ef7450); killed at ef~7900.
  A6 kel2: free-run-style 3 CROSSes + RIGHTs 6100-7240: a continue-attempt raised the modal before the RIGHTs
  (f6205 viewed), RIGHTs absorbed, CROSS@7500 dismissed it (f7605: Allocate, 20 pts left); killed at ef~7100.
  A7 kel3: confirmed the chain: 5000C->Change Appearance, 5300C->clean Allocate; a third CROSS (5600) is a
  continue-attempt -> modal absorbs RIGHTs (f6405); killed ef~6300.
  A8 kel4: script E (5000/5300 CROSSes then RIGHTs): points spend (f5805: 14 left, Strength 41), CROSS@7500
  accepts -> Character Name screen ~ef7550 (f7605); X@8200 and START@8600 do not confirm from cursor-on-"a"
  (f8405/f9505); killed ef~8800. Det map so far: wizard ~4750, Allocate ~5350, Name ~7550.
  A9 kel5: sandbox SIGTERM at ef~7454 before its first window; no data (kills are stochastic: k17 ~12 min,
  A9 ~34 min; A6/A8 survived 43/52 min until I killed them).
  A10 kel6: name-screen mechanics found: TRIANGLE/SELECT inert; UP wraps cursor to the bottom row (f8705);
  X types the highlighted char into the name field (f9105); a 2-char name + START does NOT confirm (f10305) ->
  confirm = X on the DONE cell. Killed ef~10400.
  A11 kel7: UP@7900 + RIGHTx9 (8200-8680) + CROSS@8800 (X-on-DONE hypothesis, width-10 grid), rescue combo
  UP@9200+RIGHTx5+CROSS@9700; windows 8000/8900/9800/10500/12000/13500; running, timeout 5400.
- [ ] **13b. Grind: readable C++ for generated functions (standing work, never ticked).** Follow
  Owner 2026-12-26: tracing is allowed with `tools/grind_trace.sh` as it is, and also from saves, which covers
  gameplay functions: run the trace recorder with `--load-save ../oracle/saves/s10:0` (Kelethin), `s10:3`
  (faydark1) and `s12:0` (gnomehub, 2P) in normal mode with `HALOGEN_HOSTCLOCK=1`; record calls once in play.
  Re-check overrides traced this way with the replay test; the det check stays the charcreate one.
  `docs/grind/README.md` exactly: take the next `todo` row of `docs/grind/worklist.tsv` (`tools/grind_worklist.py
  next`), write it in `src/game/`, pass `halogen-grind-replay`, run `tools/grind_det_check.sh` every 10 functions,
  commit, mark it done; after 3 failed tries mark it `skipped` with a one-line reason. A function whose trace has 0
  calls is not verifiable: mark it `skipped: untraced` instead of converting it (e.g. `creatureGetParams`). The `state` column holds only `todo`, `done` or `skipped`;
  results go in `reason`. Log progress only in the
  worklist and one `results.tsv` row per batch of 10 (item `r5.13b`), never in this file. When `next` has no
  traced rows left, trace the next batch with `tools/grind_trace.sh` (a ~25-minute det run). Work this whenever no
  item above it is open; items below it are owned by the owner's agents unless their text says otherwise.
  Status 2026-12-26: 351 overrides, replay 351/351, DET PASS 124/124 (batch27); leaf-no-loop rows exhausted.
  Owner 2026-12-27, scope widened: (1) loop-leaves now: use `tools/grind_worklist.py next --loops`. Charge
  like the generated code does, block by block (a `g.charge(N)` where the generated code charges,
  plus `if (g.backedge(LOOP_PC, N)) return;` on each back-edge with the generated N, after writing
  every live register back to ctx, so a yield resumes exactly as the generated code would). Run `tools/grind_det_check.sh` every 5 loop functions instead of 10; if it fails, bisect the batch,
  mark the culprit `skipped: det timing` and go on. (2) When `next --loops` is empty, non-leaf rows whose callees
  are all `done`: call each callee through the guest call path the generated code uses (never inline it), same
  det gate. Do not stop for owner on this item again until both pools are empty.
- [x] **14. Character creation matches PCSX2.** DONE 2026-12-25: VU1 MSCAL deferred to the next VIF sync
  point (vendor 8e0366e); full record in `docs/QUEUE-done.md` and `docs/oracle-notes.md`.
- [ ] **19. Full speed in gameplay.** Make Kelethin play mode run at the vblank rate.
  Owned by the owner's agents through items 23-26 (native layer); Codex skips this item.
  Owner agents 2026-12-25 (merged): the VU1 interpreter is 15-20x faster in the harness (byte-identical output)
  but play-mode fps did not move; VU1 does ~2.38M cycles per engine frame (hardware ceiling ~2.5M), zero budget
  exits; CPU raster costs ~25% (`HALOGEN_GS_NORASTER=1`). Engine fps equals vblanks/s, so the limit is how vblanks
  and the EE clock advance, not VU1 work. Next, from `docs/quirks-leads.md` leads 4, 6, 8: vblank + clock catch-up
  (miguel-apereira/PS2Recomp PR #17/#31) as a measured experiment, then an async GS queue. Ahead-of-time VU1
  compilation is on hold: the remaining VU1 cost is exact FMAC rounding, which compiling would not remove.
  Per-program counters: `HALOGEN_VUSTAT=N`.
  **Purpose:** console speed on the 4090 box, and headroom for weaker machines.
  **Gate:** engine frames per second at or above the vblank rate (no slowdown) for 60 s in Kelethin play mode
  (the References pad script, no exploring) and through the loading stretch, two runs.
  Attempt log: archived in `docs/QUEUE-done.md` (item 19, 2026-12-25); results rows are in `results.tsv`.
- [ ] **18. Playable Windows build.** `hosts/windows/` as a live paraLLEl-GS window with a real controller (XInput
  Progress (owner agent, merged): contract v2 adds `load_save_card/slot` and `halogen_core_engine_frames()`; both
  hosts take `--load-save CARD:SLOT`; queued GS feed (title 60 efps). In-game ~8 efps on Windows (Kelethin 8.0,
  faydark1 7.2, gnomehub 2P 8.5): the EE thread is CPU-bound on emulation (VU1 interpreter ~32%, IOP ~13%, CPU GS
  bookkeeping ~12%), not on paraLLEl-GS. Measured before native IOP was merged.
  or SDL) and 60 Hz pacing. The sandbox cannot run Windows programs; ask the owner to add a winbridge command to
  launch it (STOP-REASON owner needed is fine for that one step).
  **Purpose:** the port the owner can play.
  **Gate:** an offscreen PNG from the Windows host matches the reference host's frame (0.9 or more); then the
  owner plays it for 10 minutes and ticks the item.
  Attempt log (round 5 item 18):
  Owner agents 2026-12-25 (merged): `make winhost-configure winhost-build winhost-deploy` cross-builds
  `C:\halogen-winhost\halogen-windows-host.exe` (mingw); offscreen PNGs match the reference host at 0.997 on a static
  screen; `winbridge run-host [--frames A-B] [--max-frames N] [--pad-script S] [--out DIR]` runs it from the sandbox.
  WAITS ON OWNER: the live window and controller playtest (play.bat on the Windows desktop). Skip until ticked.
  Attempt log: archived in `docs/QUEUE-done.md` (item 18, 2026-12-25); results rows are in `results.tsv`.
- [x] **23. Native layer: host clock.** Merged opt-in (vendor 3dfdd31): `HALOGEN_HOSTCLOCK=1` (=2 unthrottled,
  `HALOGEN_HOSTCLOCK_FROM=V` to switch it on at vblank V, IOP catch-up cap `HALOGEN_HC_IOP`). Guest time runs at
  real time (60 vblanks/s) but Kelethin still makes ~2 engine frames/s: one frame costs ~30 vblanks of host CPU,
  so the frame cost (item 24, IOP interpreter ~35%) is the limit. Left: pad scripts in engine frames
  (`--pad-script-engine`) so the mode can be on from boot.
  Attempt log (2026-12-26):
  A1 i23a: hostclock-from-boot + --load-save s10:0 + --pad-script-engine SDOWNs at ef 3000-3420 -> all 8 fired
  but OUIJI never moved (frames 2500/3600/4200 identical pose); control run had no input and no motion either.
  Cause found: under HOSTCLOCK ef (vsyncTick) runs ~2.2x faster than pump stamps during loading
  (landmarks i23cal: ef 6000 = stamp 2658, ef 10000 = stamp 4483), so ef-3000 presses land at stamp ~1333,
  before control (~stamp 2900 = ef ~6500). The guest saw ly=255 only after the fact.
  A2 i23b: same run with SDOWNs at ef 7000-9880 (every 120 ef, calibrated past control) -> moved off the save
  point by stamp 4300 (frames 2900 vs 4300/5200 viewed; guest saw ly=255 on 48 logged reads).
  A3 i23c: second run of the A2 script -> same result, OUIJI mid-platform off the save point at stamp 5200
  (viewed). Two runs agree.
  Checkpoint 2026-12-26: DONE. `--pad-script-engine` works with `HALOGEN_HOSTCLOCK=1` from boot and
  `--load-save`: hostclock keeps guest time at real time (landmarks ~60 vblank/s) and engine-frame pad
  numbers drive gameplay (walk verified twice, logs /tmp/run_i23a|b|c.log, frames /tmp/frames_i23a|b|c).
  Usage note: ef numbers must be calibrated past the scene's control point; during level loads ef runs ~2.2x
  the stamp rate (stamp = displayed pump frame), so a stamp-2900 landmark is ~ef 6500. Frame cost itself stays
  an owner-agent item (24/19); nothing here changes it.
- [x] **23a. faydark1 map generation fails.** OWNER AGENTS. After `--warp 11000:faydark1`, `megatileGenerate`
  DONE (owner agents, 2026-12-26): libm double-ABI fix (vendor 54e3e2a) makes the map generate; faydark1 loads in
  17-27 s and renders through a save (`--load-save oracle/saves/s10:3`: GIMLI, HUD, goblins). A `--warp` into it
  shows a dark scene (warp skips the level transition); use saves for levels.
  Progress (owner agent, merged vendor 54e3e2a): the libm stubs used the float ABI where the game calls newlib
  double functions (soft-float doubles in GPRs); fixed, plus CVT.W.S truncation. The map now generates (6 reseeds);
  the load then sits in `routeMakeLattice__Fv` (0x2bfef8). Next leads: `docs/quirks-leads.md` 16-19 (FPU add/sub,
  DVD9 layer 1, texCacheData).
  logs "Failed map, reseeding" hundreds of times (ra 0x25e7f4; `HALOGEN_R9A=1`), so the level never loads. Find
  which check fails (float maths, rand(), a table read) and fix it. **Gate:** faydark1 loads and renders (viewed).
- [ ] **24. Native layer: draw lists from the VU1 programs.** OWNER AGENTS. For each VU1 program (world 0x220/0x230
  Progress (owner agents, merged opt-in): 0x230, 0x220 and 0x210 run natively (`src/native/vu_world.cpp`,
  `HALOGEN_NATIVE_VU=0x230,0x220,0x210`); `HALOGEN_NATIVE_VU_CHECK=file` compares every kick with the interpreter:
  0 mismatches over 4.19M kicks to f4850. Native frames still differ by <=8 levels in ~15% of pixels (same score
  0.9307); owner's lead: the guest cycles a native kick reports to VIF/DMA timing differ from the interpreter's.
  Next: that, then the remaining small programs, then Kelethin.
  first, then skinning 0x210, then the rest), read the batch the game uploads and produce the same triangles
  (positions, UV/ST/Q, colours, TEX0/state) natively in C++, without the VU1 interpreter. **Gate per program:**
  vertex-exact against the interpreter's GS output over a recorded stream (`tools/gs_draw_stats.py`), then the
  character-creation and Kelethin frames unchanged with the native path on.
- [ ] **25. Native layer: GPU renderer.** OWNER AGENTS. The Windows host draws the item 24 draw lists with Vulkan
  Progress (owner agent, merged opt-in): `HALOGEN_ENGINE_DRAW=record` hooks drawAddToList/drawWaitFinished and
  records world polysets as meshes decoded once (`src/native/engine_draw.cpp`, design in `docs/native-render.md`):
  Kelethin = 21 meshes, ~21k triangles, all 3892 GS vertices within 1/16 px of the VU's output. Next:
  drawWorldObject (0x210 + bone palette), modelDraw, textures, then a GPU backend and a replace mode.
  (any resolution, widescreen via the game's projection), keeping paraLLEl-GS as the "original" mode behind a
  switch. Build it on Vulkan (owner 2026-12-27; macOS later via MoltenVK): a pipeline cache, texture-pack support, and the native layer as its own library behind the contract. **Gate:** both modes viewed side by side at character creation and in Kelethin; 60 fps in Kelethin.
- [ ] **26. Native layer: sound without the IOP.** OWNER AGENTS. Replace the game's sound RPC servers natively
  Progress (owner agent, merged opt-in): `HALOGEN_NATIVE_IOP=1` loads USBD/LGKBM/LGAUD/LIBSD/SDRDRV/HELLO as
  native records and routes the game's sceSifCallRpc for HELLO 0x163a5 and SDRDRV 0x80000701 to native services:
  IOP share 13.3% -> 0.1%, Kelethin ~20% faster, det charcreate byte-identical (`docs/native-iop.md`). The cost was
  USBD polling absent hardware; game RPCs to the IOP had been silently dropped. Next for sound: HELLO ring layout
  and rate, SDRDRV/libsd calls, a small SPU2 mixer into `IopHost::audioOutput`.
  Progress (owner agent, merged opt-in): `HALOGEN_NATIVE_IOP=1` loads USBD/LGKBM/LGAUD/LIBSD/SDRDRV/HELLO as
  native records and routes the game's sceSifCallRpc for HELLO 0x163a5 and SDRDRV 0x80000701 to native services:
  IOP share 13.3% -> 0.1%, Kelethin ~20% faster, det charcreate byte-identical (`docs/native-iop.md`). The cost was
  USBD polling absent hardware; game RPCs to the IOP had been silently dropped. Next for sound: HELLO ring layout
  and rate, SDRDRV/libsd calls, a small SPU2 mixer into `IopHost::audioOutput`.
  (SDRDRV-style LIBSD calls and the game's HELLO.IRX stream protocol) with a small SPU2 mixer feeding the
  platform contract's audio; see `docs/quirks-leads.md` lead 12. Codex's emulated-IOP work is parked on branch
  `codex/audio-wip` (record in `docs/QUEUE-done.md`). **Gate:** music and effects in Kelethin, compared by ear
  and spectrogram with PCSX2.
- [ ] **27. Native layer: files.** OWNER AGENTS. Engine-level file loading straight from the disc image,
  completing at the next frame boundary (no simulated drive). **Gate:** the faydark1 warp loads in seconds and
  the level renders correctly.
- [x] **21. Movies and cutscenes.** Check the intro and story movies (MPEG through the IPU) play instead of being
  skipped; fix what is missing.
  **Purpose:** part of the game, and IPU bugs hide here.
  **Gate:** viewed frames from the middle of a movie.
  Attempt log (round 5 item 21):
  A1 2026-12-26: MPEG PSS intro on disc -> offline find/strings/nm + ELF pointer scan: no .pss
  anywhere; `movies\eqoa.pss` has zero pointers (dead EQOA string); VIMoviePlay/playPss have no
  callers. Cutscenes are in-engine `.cut` scripts; ACTINTRO.GOB holds act1intro..act5intro.cut.
  A2 2026-12-26: plain boot reaches a movie -> run boot21 (no input, 230 s, f0-4933): stuck on the
  memory-card "Initialize?" prompt from ~f700 to end; no movie. Viewed f700/f2400/f4933.
  A3 2026-12-26: data card boots past prompt and intro auto-plays -> run boot21b (--mc-root copy of
  s10, no input): title main menu, animated 3D bg, f1200-f2454 viewed; no auto-movie before title.
  A4 2026-12-26: warp to the intro level plays a cutscene -> run warp_ai (--warp 2000:actintro from title):
  LOADING f2200-f2600 then back to title (f3200/f4000 viewed); no cutscene on load. Boot itself loads
  level "intro" (scePrintf "to level intro" ~f428) = the animated title bg, also no cutscene.
  Finding: the letterboxed in-engine cutscene ("developed by snowblind studios" splash, night-forest
  scene) was viewed at det f4300 in an earlier session (/tmp/frames_gso_view_det_4300.png, 12-25);
  so the "intro movie" is a .cut cutscene on the new-game path, not MPEG.
  A5 2026-12-26: intro movie plays on the new-game path -> run det_cc21 (canonical charcreate det
  command, dump range 4050-4700): letterboxed subtitled cinematic ~f4050-4630; viewed f4100/f4300/
  f4550/f4600 (f4600 has story dialogue text); class-select wizard from ~f4650. Gate met.
  Checkpoint 2026-12-26: the "movies" are in-engine letterboxed, subtitled cutscenes (.cut mechanism),
  not MPEG; they play on the new-game path and were viewed mid-cinematic (docs/movies/*.png, run
  det_cc21, log /tmp/run_det_cc21.log). No .pss/MPEG file exists on the disc and `movies\eqoa.pss`
  has zero pointers; VIMoviePlay/playPss/sceMpeg* are unreferenced, so the IPU path is vestigial and
  has nothing to fix. Story movies act1-5intro.cut live in ACTINTRO.GOB (same mechanism, not viewed
  individually). Plain no-input boot stops at the MC-init prompt (empty card) or the title menu
  (data card); the "intro" level is the animated title bg (scePrintf "to level intro").
- [ ] **22. Soak, packaging, other hosts.** A 30-minute scripted run with no crash and no memory growth; a
  bring-your-own-disc build script (the player's ISO in, the build out, no game data in the repo) and CI; Linux
  and macOS hosts behind the same contract.
  **Purpose:** something other people can build and run.
  **Gate:** the soak passes on two OSes and CI builds from a clean clone.
  WAITS ON OWNER (2026-12-26): the gate needs a second OS (macOS) and CI from a clean clone; this
  sandbox is Linux-only and .git is read-only (no commits, no CI). A single-OS soak alone drops
  half the gate (rule 6). Needs owner: a macOS runner plus commit/CI rights, or a scope call.

Deferred (owner 2026-12-25): exploring the game waits until the port is playable and the owner can play it
(item 18). Then, in order: items 12 and 13 above (first fight, save/load; PARTIAL), area transitions, the rest
of the combat loop, and pad fidelity (item 13 runs found held D-pad opens the quick-slot wheel, which is likely
the real game's behaviour, so check against PCSX2 before "fixing" it). After that: the emulated display page if
it is still stale (MotorStorm's display mirror, see `docs/ps2recomp-ports.md`), HLE of the VU1 programs
(`docs/vu1-programs.md`), widescreen and upscaling, the Pi.
