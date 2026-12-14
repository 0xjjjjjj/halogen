# Work queue

The plan lives here, not in your head or in progress.md. progress.md is history; this file is what happens next.

## Rules

1. Work the **top unchecked item**. Never reorder; the owner (j) orders the queue. Propose new items in your report;
   the owner adds them.
2. Before any investigation, answer: **"which item's gate does this unblock?"** If none, add one line to
   `docs/PARKING.md` and go back to the item.
3. **Timebox:** about 2 hours, or 3 runs in a row without the gate moving. Then stop: write what is still unknown
   into the item, and report.
4. An item is done when its **gate** passes, with evidence (log path, frame viewed, doc section). Tick it, add the
   date and evidence pointer, and stop to report. Do not start the next item in the same turn.
5. Keep each run under ~4 minutes (the Codex sandbox kills long-running commands). Only compare `make boot-check`
   runs of the same `SECONDS`.

## Direction (why the queue looks like this)

The goal is a native port, not a more accurate PS2 emulator. Game logic stays recompiled. The engine's render path
(`VIRaster`, `VIPrimBuffer`, the `vu1world`/`vu1skin` microcode) gets replaced by native drawing. Fixing PS2Recomp's
GS/VU1 emulation is only worth doing when it is cheap or when it unblocks reading the engine's data.

References:
- `docs/reference/pcsx2-charcreate-640x448.png`: the correct character-creation scene (night village: thatched hut,
  wooden palisade, log walkway, water; Barbarian Warrior on the right).
- `docs/engine-architecture.md`: subsystem map and function classification (`tools/classify_functions.py`).
- `docs/demon-stone-types.json`: struct layouts from the Demon Stone prototype (`Cl*` maps to CoN `VI*`).
- Character creation is reached with `--pad-script 1000:CROSS,1600:CROSS,2200:CROSS,2800:CROSS,3400:CROSS,4000:CROSS,4600:START`
  and a fresh copy of `tests/fixtures/mc-empty` (about frame 5100).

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
- [ ] **2. Which render functions run.** In our build, count calls per frame on character creation for the
  engine's render entry points (`VIRaster::*`, `VIPrimBuffer::*`, `VIMaterial::*`, sprite and mesh draw methods;
  names from `nm`). Game logic is correct in our build, so these counts are valid even though the picture is not.
  **Gate:** `docs/render-calls-charcreate.md`: function, calls per frame, main caller.
- [ ] **3. Data behind the top draw paths.** For the 3 busiest draw paths from item 2: arguments, the structs they
  read (map through `docs/demon-stone-types.json`), and where vertex, matrix and texture data live before they
  become VIF/VU1 packets. **Gate:** one section per function in `docs/render-calls-charcreate.md`.
- [ ] **4. Log one mesh.** Override one draw path (game override, not generated code) to log its mesh each frame:
  vertex count, positions, matrix. **Gate:** projected positions land where the object is in the reference image.
- [ ] **5. Draw one mesh natively.** Render that mesh offscreen to a PNG with our own code. **Gate:** recognisably
  the same object as in the reference, viewed side by side.

## Done

- [x] PCSX2 runs CoN; save states: slot 1 and 3 in-game, slot 2 character creation (2026-12-14, j).
- [x] PINE enabled on port 28011; reachable from WSL via PowerShell (2026-12-14).
- [x] Reference image of character creation: `docs/reference/` (2026-12-14).
