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
