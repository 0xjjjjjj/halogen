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
   3c. **Plateau.** Stop working an item only after **6 attempts in a row with no kept score gain and no new finding**
   (a cause identified, a hypothesis ruled out with evidence, a bug in the pipeline fixed, written under the item).
   Any kept gain or new finding resets the count. Then write `PARTIAL:` (what is answered, what is missing) and
   `PROVISIONAL: <best-supported assumption> because <evidence>`, and move to the next item. Before the plateau,
   "I'm out of ideas" is not a reason to stop: re-read the item, its PARKING lines, the attempt log and
   `docs/results.tsv`, and test the most promising untested hypothesis. Later items must state which PROVISIONAL
   they rely on and say so loudly if their results contradict it.
   3d. **Fresh start.** After an item is ticked or set aside, or after 2 compactions in one session, finish the
   current attempt, make sure the item notes are current, and end the turn with `STOP-REASON: fresh session`. The
   owner starts a new session that reads QUEUE.md, PARKING.md and results.tsv.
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

## Queue (round 3, reset 2026-12-22)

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
- [ ] **2. The display page.** Find why DISPFB pages 280/350 are written once and never again. Work from the game
  side: the code around `engineFrameEnd`/`drawStart`/the vsync handler that flips DISPFB and copies or composites the
  scene into the display page, and which hardware path that copy takes (it is not packed GIF, BITBLT or a full-screen
  sprite in our capture). Fix the emulation of that path.
  **Purpose:** what the screen shows must be what the game draws; every later comparison and the playable game
  depend on it.
  **Gate:** the display page changes every game frame, and `--emu display` scores within 0.02 of `--emu scene` on
  the same run (the display then shows the live scene), viewed side by side with the PCSX2 reference.
- [ ] **3. Game speed.** One game frame takes ~11-14 host frames on character creation, mostly in `reloadDMA` waits.
  Measure where the wait comes from (which DMA channel or interrupt the game waits for, and what our runtime does or
  does not signal), and fix it.
  **Purpose:** a game at a few frames per second is not playable on any platform.
  **Gate:** at least one game frame per 2 host frames on character creation (RCC2 FrameStart counts, two agreeing
  runs), `make boot-check` not slower than before, and 0 exceptions.

After round 3 (owner): choose the GPU path for the graphics chip (adapt an existing GS hardware renderer or write
one; licences first), then start native drawing at `drawWorldPolyset`.
