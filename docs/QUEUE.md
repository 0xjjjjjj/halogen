# Work queue

The plan lives here, not in your head or in progress.md. progress.md is history; this file is what happens next.

## Rules

1. Work the **top item that is not ticked and not PARTIAL** (an item marked `REOPENED` by the owner counts as open).
   Never reorder; the owner (j) orders the queue. Propose new items in your report; the owner adds them.
2. Before any investigation, answer: **"which item's gate does this unblock?"** If none, add one line to
   `docs/PARKING.md` and go back to the item.
3. **Experiments, not time.** There is no timebox and no fixed attempt cap. Under each item keep an attempt log, one
   line per attempt: `A<n> <date>: <hypothesis> -> <test: run name or offline check> -> <result> [score]`. An
   attempt is a **distinct hypothesis** tested to a result. These do not count as attempts: fixing a bug in your own
   probe or script and re-running it, a run lost to a crash or the sandbox, re-checking something already tested.
   3a. **Score.** For any item whose gate is a score (round 3: `--ref` mode against the PCSX2 reference) the
   measure is the owner's scorer, `~/.local/bin/halogen-score`: chance-corrected edge agreement, 1.0 = identical,
   0 = nothing in common. Round 3 uses `halogen-score <dump dir> --ref docs/reference/pcsx2-charcreate-640x448.png
   --emu display|scene --frames A-B` (our emulator's displayed page, or its scene buffer squeezed to 640x448, against
   PCSX2). Item 3's gate is a frame-rate count instead. The scorer lives outside the repo:
   **never edit, copy, reimplement or work around it**, and never tune a change to it on one frame only. Run it after
   every scored attempt and append one row to `docs/results.tsv`:
   `date<TAB>item<TAB>attempt<TAB>run<TAB>median<TAB>p90<TAB>keep|discard|crash<TAB>one-line description`.
   3b. **Keep or discard.** A change is kept only if its median score beats the item's best so far **and** the gain
   holds on a second run or a second frame range (one lucky range is not a gain). Otherwise revert it and log it as
   discarded. The best kept state is always what is in the tree.
   3c. **Plateau.** Stop working an item when either comes first: **6 attempts in a row with no kept score gain and
   no new finding** (a cause identified, a hypothesis ruled out with evidence, a bug in the pipeline fixed, written
   under the item), or **15 attempts in total since the item's last kept score gain** (or since it started, if it
   has none), however many findings they produced. Findings still go under the item; they do not extend the
   15. Then write `PARTIAL:` (what is answered, what is missing), `PROVISIONAL: <best-supported assumption> because
   <evidence>` and `NEXT LEAD: <the most promising untested hypothesis>`, and move to the next item. Before the
   plateau, "I'm out of ideas" is not a reason to stop: re-read the item, its PARKING lines, the attempt log and
   `docs/results.tsv`, and test the most promising untested hypothesis. Later items must state which PROVISIONAL
   they rely on and say so loudly if their results contradict it. Dates in notes and `results.tsv` come from `date`
   (local time), never from memory.
   3d. **Fresh start.** After an item is ticked or set aside, or after 2 compactions in one session, finish the
   current attempt, make sure the item notes are current, mark the session goal complete (`update_goal` with
   status complete; this only ends the session's loop, the queue stays open), and end the turn with
   `STOP-REASON: fresh session`. A supervisor (or the owner) then starts a new session that reads QUEUE.md,
   PARKING.md and results.tsv. In a supervised session there is no goal to mark; the STOP-REASON line is enough. Do not keep working after a fresh start is due, even if a goal continuation arrives.
4. An item is done when its **gate** passes, with evidence (log path, frame viewed, doc section), **and its Purpose
   is served**. A gate that passes on an image showing nothing recognisable (a flat colour, black, noise) has not
   passed. Tick it, add the date and evidence pointer, write a short checkpoint (3-5 lines) under the item, and
   **continue with the next item in the same turn**.
4a. **Only stop working** when: no open items are left; a decision needs the owner (deleting files, pushing,
   changing a rule); every remaining item depends on a PROVISIONAL that has just been contradicted; or a fresh start is due
   (rule 3d). Then report.
5. Keep each run under ~4 minutes (the Codex sandbox kills long-running commands). Only compare `make boot-check`
   runs of the same `SECONDS`.
6. **Blockers:** you may work around something that stops you reaching the gate only if the workaround keeps
   everything the gate is meant to measure or show. Write the workaround and what it costs under the item. If the
   only way round drops part of what the gate measures, that counts as a failed attempt. Why the blocker happens
   goes to `docs/PARKING.md` unless the gate itself needs that explanation.

## Direction (why the queue looks like this)

End game: a native port. The recompiled game logic stays; the PS2-specific layers (rendering, display, input,
audio) are replaced by native code that runs on Windows, macOS, Linux and the Pi. Round 3 (2026-12-22) changes the
order of getting there:

1. **Make the game run correctly on the existing PS2Recomp runtime** by fixing the emulation bugs rounds 1-2 found
   (character skinning spikes, a display page that never updates, a game that runs at ~1/13 speed). The oracle is
   **PCSX2** (real hardware behaviour), not our own emulator. These fixes also belong upstream.
2. **A fast GPU backend for the graphics chip** (owner decision, licence check first).
3. **Native drawing one game draw path at a time** (`drawWorldPolyset`, `modelDraw`, ...) from the game's own meshes,
   matrices and textures, with the now-correct emulator as the oracle. That is the `.text` draw code (`drawAddToList`,
   `_drawRecord`, `_modelHeader`, ...), not the `VI*` classes in `.srs`, which never run offline (round 1, item 2).

Re-rasterising captured GS packets ourselves (round 2) only re-implements the emulator's GS renderer and inherits its
input bugs; `tools/native-raster/` and `src/native_raster.cpp` stay as debugging tools, not the destination.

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

- Display and scene dumps: `--dump-frames` writes the displayed page as `frame_N.ppm`; the [tmp] full-scene probe
  (`HALOGEN_A12FULL=1`) writes the 1280x448 GS scene buffer (FBP 0) as `frame_N_S.ppm`.

## Queue (round 4, reset 2026-12-23)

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

- [ ] **1. Count EE time properly.** Replace the flat 8-cycles-per-dispatch charge with a charge that reflects the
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
- [ ] **2. Re-check round 3's bugs under correct timing.** With item 1's build: does the display page now update
  every game frame (round 3 item 2's gate), and is the character still spiked (round 3 item 1's gate)? Two runs,
  score both modes against PCSX2, view the frames.
  **Purpose:** decide which bugs were timing all along, so items 3-4 only work on what is left.
  **Gate:** a short result per bug under this item ("fixed by item 1" or "still broken" with run names, scores and
  viewed frames). This item never changes emulation.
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

After round 4 (owner): choose the GPU path for the graphics chip (adapt an existing GS hardware renderer or write
one; licences first), then start native drawing at `drawWorldPolyset`.
