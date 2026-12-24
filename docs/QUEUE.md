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
