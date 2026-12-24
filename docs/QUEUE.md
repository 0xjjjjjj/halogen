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
   3a. **Score.** For any item whose gate is a score (`--ref` mode against the PCSX2 reference) the
   measure is the owner's scorer, `~/.local/bin/halogen-score`: chance-corrected edge agreement, 1.0 = identical,
   0 = nothing in common. Round 3 uses `halogen-score <dump dir> --ref docs/reference/pcsx2-charcreate-640x448.png
   --emu display|scene|host --frames A-B` (our emulator's displayed page, its scene buffer squeezed to 640x448, or
   a platform host's `frame_N_H.png`, against PCSX2). The scorer lives outside the repo:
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

End game: a native port that runs on Windows, macOS, Linux and the Pi. Round 5 (2026-12-23) sets the route:

- **Platform layer** (Handmade Hero pattern, as in the owner's kalash project): one plain `extern "C"` contract,
  `include/halogen_platform.h`. Each frame the host gives the core input and time; the core returns a draw list,
  texture uploads, audio and file requests. The core (recompiled game, runtime, HLE layer) has no OS or graphics-API
  headers. Hosts: `hosts/reference/` (software, writes PNGs; what the scorer and headless runs use) and
  `hosts/vulkan/` (Windows, Linux, Pi; macOS through MoltenVK).
- **HLE the VU1 microprograms** instead of emulating the GS: the game draws through a handful of VU1 programs (world
  0x220/0x230, skinning 0x210, fills and others); each becomes a core function that emits draw-list entries. This is
  how the N64 recompilation ports render (RT64 replaces the console's graphics microcode). The emulated GS, its
  display page and its speed are then off the drawing path, and stay only as a debugging comparison.
- **PCSX2 is the oracle** for pictures (`docs/reference/`) and for data: PINE reads EE memory from a running PCSX2.
- Bugs in the game's own EE code paths (round 3: the character record written badly by `matMul`) still need fixing,
  because game logic runs through them too.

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

## Queue (round 5, reset 2026-12-23)

Rounds 1-4 are archived in `docs/QUEUE-done.md`; read an item's predecessors there only when the item names them.
State carried over: the EE clock charges real instruction counts (round 4 item 1); the GS scene buffer holds the
world, the displayed page never updates, the character is spikes (round 4 item 2).

- [ ] **1. Clean the tree.** Strip or keep (with a one-line reason) every `[tmp]` probe from rounds 2-4, make the
  default `make -j8` build every target again (`halogen-headless` and `halogen-gui` fail today), and run the tests.
  **Purpose:** the new layout (items 3-6) starts from a tree that builds.
  **Gate:** `make -j8` builds all targets; `pytest` passes; `make boot-check` boots with 0 exceptions; the kept
  probes are listed under this item.
- [ ] **2. PCSX2 memory oracle for the character.** With PCSX2 running on save-state slot 2 (character creation),
  read EE memory over PINE (port 28011; helpers `C:\Users\j\Downloads\pine.ps1` and `pine-load.ps1`, run through
  Windows PowerShell from WSL): the character's record that round 3 found at 0x37ef70 (follow the same pointer chain
  rather than trusting the address) and the bone matrices it feeds. Compare with ours at the same game point. If
  PCSX2 is not running or PINE does not answer, stop with `STOP-REASON: owner needed: start PCSX2 on slot 2`.
  **Purpose:** settles in one comparison whether the skinning bug is in our EE code path (fix it) or in VU1 handling
  (which item 5 replaces anyway).
  **Gate:** both dumps saved under `docs/oracle/` with how they were read, and a one-paragraph verdict.
- [ ] **3. The platform contract and the reference host.** Write `include/halogen_platform.h` (frame in: pad state,
  time; frame out: draw list of triangles with transforms, texture references and blend/depth state; texture
  uploads; audio buffer; save/file requests) and `hosts/reference/`, which renders a draw list in software and writes
  `frame_N_H.png`. The core must not include any OS or graphics-API header.
  **Purpose:** the shape every later piece plugs into.
  **Gate:** a test draw list (a few triangles, one textured) goes core -> reference host -> PNG, viewed; a test that
  fails if a graphics-API header appears in the core.
- [ ] **4. Catalogue the VU1 programs.** For each microprogram the game kicks (0x60, 0xb8/0xc0, 0xf0/0x120, 0x1d0,
  0x210, 0x220/0x230, and any others): what it draws, its inputs (VIF unpack layout, constants, matrices), its
  outputs (GIF tag/register set), and which game functions use it. Earlier decodes are in `tools/native-raster/`
  and the round 1-3 archive.
  **Purpose:** the specification for each HLE function.
  **Gate:** `docs/vu1-programs.md`, one section per program, each input/output layout checked against a runtime dump.
- [ ] **5. HLE the world program.** Implement 0x230 (and 0x220 if they share a format) as a core function that turns
  its inputs into draw-list entries instead of running the VU1 interpreter, and render with the reference host.
  **Purpose:** the first piece of the native renderer.
  **Gate:** the village (hut, palisade, walkway) rendered by the reference host, viewed beside the PCSX2 reference;
  `halogen-score <dir> --ref docs/reference/pcsx2-charcreate-640x448.png --emu host` beats the emulated scene's
  0.3423 on two runs.
- [ ] **6. The Vulkan host.** `hosts/vulkan/` renders the same draw list in a window; also add an offscreen mode that
  writes PNGs for comparison.
  **Purpose:** the port on a real GPU, on every target platform.
  **Gate:** the Vulkan host's offscreen PNG for the item 5 frame matches the reference host's PNG (score 0.9 or more,
  `--emu host` against the reference host's frame), viewed; builds on Linux.

Parked (round 4, see the archive): the emulated display page and `reloadDMA` profiling; the native path does not use
either.
