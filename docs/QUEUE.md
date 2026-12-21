# Work queue

The plan lives here, not in your head or in progress.md. progress.md is history; this file is what happens next.

## Rules

1. Work the **top unchecked item**. Never reorder; the owner (j) orders the queue. Propose new items in your report;
   the owner adds them.
2. Before any investigation, answer: **"which item's gate does this unblock?"** If none, add one line to
   `docs/PARKING.md` and go back to the item.
3. **Timebox:** about 2 hours of wall clock per item (no run-count limit). When it runs out and the gate is not
   met: write `PARTIAL:` (what is answered, what is missing), then pick the best-supported answer to what is
   missing, write it as `PROVISIONAL: <assumption> because <evidence>`, and **move to the next item**. Later items
   must state which PROVISIONAL they rely on and say so loudly if their results contradict it.
   3a. The timebox needs a clock: write `STARTED <output of date>` under an item **once**, the first time you work
   on it, and run `date` before every run. A later window or a post-compaction pickup writes `RESUMED <date>` and
   never a new `STARTED`; the clock always counts from the first `STARTED`. An item that was already reported
   PARTIAL is not resumed unless the owner reopens it. Hard cap: 4 hours in total per item across all windows.
4. An item is done when its **gate** passes, with evidence (log path, frame viewed, doc section), **and its Purpose
   is served**. Tick it, add the date and evidence pointer, write a short checkpoint (3-5 lines) under the item,
   and **continue with the next item in the same turn**. If part of the gate could not be measured, the item is not
   done: leave it unticked and follow rule 3 (PARTIAL + PROVISIONAL, then move on).
4a. **Only stop working** when: the queue has no unchecked items left; a decision needs the owner (deleting
   files, pushing, changing a rule, or every remaining item depends on a PROVISIONAL that has just been
   contradicted). Then report.
5. Keep each run under ~4 minutes (the Codex sandbox kills long-running commands). Only compare `make boot-check`
   runs of the same `SECONDS`.
6. **Blockers:** you may work around something that stops you reaching the gate only if the workaround keeps
   everything the gate is meant to measure or show. Write the workaround and what it costs under the item. If the
   only way round drops part of what the gate measures, treat the item as timed out (rule 3). Why the blocker happens goes to
   `docs/PARKING.md` unless the gate itself needs that explanation.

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
- [ ] **3. The whole static world for one frame.** Every `drawWorldPolyset` mesh of one character-creation frame,
  drawn with our rasteriser into one PNG with the confirmed mapping and textures.
  **Purpose:** proves the world draw path end to end, outside the game.
  **Gate:** hut, palisade, walkway and water recognisable against the reference, side by side, viewed.
- [ ] **4. Draw from inside the running game.** Port the rasteriser to C++ in the port (`src/`), fed from the draw
  path while the game runs (observe only: no table entry replaced, see round 1 item 2), writing one PNG per frame
  next to the GS output.
  **Purpose:** the first native-renderer piece that lives in the port rather than in offline scripts.
  **Gate:** the in-game PNG for the item 3 frame matches item 3's offline image, viewed.
- [ ] **5. UI panel.** Draw the left-hand text panel natively from the UI calls (`textureDrawSuperColor`, `fontEnd`).
  **Purpose:** the second big producer of `drawAddToList` calls; text is easy to judge by eye.
  **Gate:** the panel text is readable and placed as in the reference, viewed.

Not in this round (see `docs/PARKING.md`): the character. It is skinned (`modelDraw`, `modelDrawAttachment`) and is
where the spikes come from; it comes after the world and UI.
