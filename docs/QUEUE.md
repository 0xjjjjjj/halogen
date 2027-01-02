# Work queue

The plan lives here, not in your head or in progress.md. progress.md is history; this file is what happens next.

## Rules

1. Work the **top item that is not ticked and not PARTIAL** (an item marked `REOPENED` by the owner counts as open).
   Never reorder; the owner (j) orders the queue. Propose new items in your report; the owner adds them.
2. Before any investigation, answer: **"which item's gate does this unblock?"** If none, add one line to
   `docs/PARKING.md` and go back to the item.
3. **Experiments, not time.** There is no timebox and no fixed attempt cap. Under each item keep an attempt log, one
   line per attempt (at most ~200 characters; the details go in the `results.tsv` note):
   `A<n> <date>: <hypothesis> -> <test: run name or offline check> -> <result> [score]`. Keep this file under 6000
   tokens: tool output is cut in the middle beyond that. An
   attempt is a **distinct hypothesis** tested to a result. These do not count as attempts: fixing a bug in your own
   probe or script and re-running it, a run lost to a crash or the sandbox, re-checking something already tested.
   3a. **Score.** For any item whose gate is a score (`--ref` mode against the PCSX2 reference) the
   measure is the owner's scorer, `~/.local/bin/halogen-score`: chance-corrected edge agreement, 1.0 = identical,
   0 = nothing in common. Round 3 uses `halogen-score <dump dir> --ref docs/reference/pcsx2-charcreate-640x448.png
   --emu display|scene|host --frames A-B` (our emulator's displayed page, its scene buffer squeezed to 640x448, or
   a platform host's `frame_N_H.png`, against PCSX2). The scorer lives outside the repo:
   **never edit, copy, reimplement or work around it**, and never tune a change to it on one frame only. Run it after
   every scored attempt and append one row to `docs/results.tsv`:
   `date<TAB>item<TAB>attempt<TAB>run<TAB>median<TAB>p90<TAB>keep|discard|crash<TAB>one-line description`, with item
   written as round.item (`r5.3`), since item numbers restart each round.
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
4a. **Only stop working** when: no open items are left; a decision needs the owner that blocks EVERY open item
   (deleting files, pushing, changing a rule); every remaining item depends on a PROVISIONAL that has just been
   contradicted; or a fresh start is due (rule 3d). Then report. If only the current item needs the owner, write
   `WAITS ON OWNER: <the decision>` under it and go on to the next open item; the owner answers there.
5. Keep each run under ~4 minutes (the Codex sandbox kills long-running commands). Only compare `make boot-check`
   runs of the same `SECONDS`.
6. **Blockers:** you may work around something that stops you reaching the gate only if the workaround keeps
   everything the gate is meant to measure or show. Write the workaround and what it costs under the item. If the
   only way round drops part of what the gate measures, that counts as a failed attempt. Why the blocker happens
   goes to `docs/PARKING.md` unless the gate itself needs that explanation.

## Direction (why the queue looks like this)

Endgame (owner 2026-12-28): a reusable native Snowblind engine layer. Any of the six Snowblind games, from the
player's own disc, runs natively at a locked 60 fps in its worst scenes (the caves, fires and big battles where the
PS2 and PCSX2 slow down), with an "original" mode (exact, paraLLEl-GS) and an "enhanced" mode (our Vulkan renderer,
any resolution, widescreen), on Windows and Linux. Champions of Norrath is the first vehicle, not the goal.
Milestones: (M1) CoN worst scenes locked at 60 with sound; (M2) engine hooks found by signature, no hard-coded
addresses; (M3) a second Snowblind game on the same layer with little game-specific code; (M4) the rest.
M2 status 2027-01-01 (item 56): every native-layer address is a profile entry resolved by signature at load,
0 hard-coded; grind override bodies and cross-build matching are M3 (see item 56).
Non-goals: a readable decompilation of the whole game (item 13b is stopped), online play, a feature race with
other projects. Why the games slow down (research 2026-12-28): on PS2 the engine drops to a 30/25 fps mode when a
frame does not fit (big battles, particles); under PCSX2 it is far worse in caves, near fires and chasms because
the game reads the render target back to the CPU (PCSX2 Q2 2016 report) and thrashes textures.
Lanes: the owner's agents do items 28-33; Codex does items 31a-31g, 36, 36b, 39a-39p.
Codex lane standing rule (owner, 2027-01-01): the owner runs `regress.sh --win` at merge. Do not wait on
  --win rows: finish the local gates (det, replay, sigdb, gclock, smoke), tick the item with "--win at merge",
  and move on.
  Codex works only on items marked (Codex); OWNER AGENTS items are not yours even if they look open. Any
  sleeperblade (laptop) run must hold `flock /tmp/halogen-blade.lock` for its whole duration; prefer Linux
  and the desktop via winbridge.
- **Oracles:** PCSX2 pictures (`docs/reference/`), save states and GS dumps in the gitignored `oracle/` and
  `output/`; our emulated path for vertex-exact checks.

References:
- `docs/reference/pcsx2-charcreate-640x448.png`: the correct character-creation scene (night village: thatched hut,
  wooden palisade, log walkway, water; Barbarian Warrior on the right).
- `docs/engine-architecture.md`: subsystem map and function classification (`tools/classify_functions.py`).
- `docs/demon-stone-types.json`: struct layouts from the Demon Stone prototype (`Cl*` maps to CoN `VI*`).
- Character creation (about frame 5000-5100) with the canonical run command. A fresh copy of
  `tests/fixtures/mc-empty` is the default `--mc-root`, so no copy step is needed. Change only `NAME` and the dump range:
  ```
  cd ~/git/halogen/build-render && timeout 1400 ./halogen-render ../bin/disc/SLUS_205.65 --det-every 1 \
    --pad-script "1000:CROSS,1600:CROSS,2200:CROSS,2800:CROSS,3400:CROSS,4000:CROSS,4600:START" \
    --dump-frames /tmp/frames_det_cc --dump-frames-ranges "4800-4850" > /tmp/run_det_cc.log 2>&1; echo EXIT=$?
  ```

  Det mode numbers frames by vblank: the character-creation wizard sits at ~4750-5410, the intro movie ~4050-4700.

- **HARD RULE (owner 2026-12-26): never write new menu or front-end pad scripts.** Existing fixed commands are
  allowed as they are: the det character-creation command and `tools/grind_trace.sh`. Reach a scene with
  `--load-save CARD:SLOT` (merged; see `docs/load-saved-game.md`) or a recording; pad input only for the feature under test (walk, attack).
- **Pad scripts (item 38, 2026-12-29):** `--pad-script "F:TOKEN[+TOKEN...][/HOLD],..."`, one parser
  (`hosts/shared/halogen_padscript.h`) for halogen-render, the reference host and the Windows host. TOKEN is a
  button (CROSS, START, L1, ...), a stick axis `LX=v` `LY=v` `RX=v` `RY=v` (0-255 or 0x hex, 0x80 centre, PS2
  bytes: LY=0 walks north/up the screen, LX=0 west) or `SUP` `SDOWN` `SLEFT` `SRIGHT` (left stick full tilt).
  `/HOLD` = frames held (default 40); first visible at F. Overlapping entries OR their buttons, the later entry
  wins an axis, a released axis returns to 0x80. `--pad-script-engine` keys F to GS vsyncTick (halogen-render)
  or engine frames (Windows host) instead of presents. E.g. `4000:LY=0+LX=0xa0/120,4130:CROSS/15`.
- **Defaults (2026-12-26):** native VU1 (exact program list) and native IOP are ON by default; det frames are
  byte-identical to the interpreters (`HALOGEN_NATIVE_VU=0`, `HALOGEN_NATIVE_IOP=0` turn them off).
- **Fast configuration (2026-12-26):** `HALOGEN_HOSTCLOCK=1 HALOGEN_NATIVE_IOP=1 HALOGEN_ENGINE_DRAW=replace
  HALOGEN_NATIVE_VU=0x230,0x220,0x210,0x3ce0,0xf0,0x20,0x10,0x180,0x1d0,0x60,0x3ff8,0x160,0xc0,0xb8,0x1c0,0x240,0x170,0x80,0x120,0x70,0xb0,0x1a0` (+ `HALOGEN_GS_NORASTER=1`
  headless, or paraLLEl-GS in the Windows host). 0x3ff8 is the engine-draw program: leave it out and the
  interpreter runs stale microcode there. `HALOGEN_FPLOG=1` prints engine fps.
- **CPU speed (2026-12-27):** generated code now builds at `-O1 -fwrapv -fno-strict-aliasing` (was `-O0`;
  `-DHALOGEN_RECOMP_OPT=-O0` restores it; full recompiled rebuild ~6.5 min). Kelethin fast config 22 -> 56
  engine fps with the vendor upload fix; det charcreate 124/124 identical; the det run takes ~10 min, not ~25.
- **Lean generated code (2026-12-27, agent/leancode, vendor d23c499):** headers: scalar low-lane GPR access,
  forced inlining, one-compare RAM check (no regeneration). Emitter: ctx->pc stored only where observable
  (memory ops store it in the READ/WRITE slow path; pure ALU/FPU and pure delay slots store nothing); pc
  stores 1.80M -> 0.82M. Needs regeneration of the stable output. Det charcreate 124/124 identical, replay
  351/351. Boot det to f1510: 31.2/31.9 s -> 28.1/28.9 s wall. Kelethin s10:0 fast config, EE CPU per engine
  frame over 90 s: 21.7/17.5 ms -> 16.0/17.1 ms (noisy: the engine flips between 30 and 60 fps).
- **Loading a saved game (2026-12-26):** `docs/load-saved-game.md`. 13 downloaded save cards are in the gitignored
  `oracle/saves/sNN/` (s10 slot0 Kelethin, s10 slot3 / s11 slot0 faydark1, s12 slot0 gnomehub, later acts too);
  always pass a `cp -rp` copy to `--mc-root`, the game writes to it. Prefer this over long pad scripts.
- Host flags (2026-12-25): `--warp F:ZONE[:ENTRY]` requests a level (faydark1 loads but takes very long),
  `--poke F:ADDR=HEX` writes EE RAM (`*PTR+OFF` allowed); game facts in `docs/game-knowledge.md`, readers in
  `tools/gob_reader.py`. Leads from other ports: `docs/quirks-leads.md`. The native-raster PNG writer is now
  off by default (`HALOGEN_NR_ON=1` turns it on).
- Display and scene dumps: `--dump-frames` writes the displayed page as `frame_N.ppm`; the [tmp] full-scene probe
  (`HALOGEN_A12FULL=1`) writes the 1280x448 GS scene buffer (FBP 0) as `frame_N_S.ppm`.

## Queue (round 6, 2026-12-28)

Round 5 (items 13a-27) is archived in `docs/QUEUE-done.md`. Item 13b (the grind) is STOPPED: its output was
assembly-shaped and does not serve the endgame; its rewrites stay installed and replay-tested.

- [x] **28. The cave test.** OWNER AGENTS. Find a save that loads into a cave with torches or fires (search the
  cards in `oracle/saves/`; zone names in `docs/game-knowledge.md`) and one with a big battle. In each, measure our
  port (Linux and Windows, fast config, `tools/bench.sh`) and PCSX2 on the same save (Windows, via winbridge PINE):
  engine fps, the share of frames the engine runs in its 30 fps mode, GS readbacks (local-to-host transfers) per
  frame and what issues them, per-light passes. **Gate:** a profile in `docs/native-render.md` naming the top
  causes with numbers, and the code path (function addresses) of the readbacks.
  - Done 2026-12-28 (agent/cave): `docs/native-render.md` "Cave test (item 28)", rows r6.28 in results.tsv.
    s04:1 = orccave1; warp to battle1 (fires, no crowd seen: not a proven big battle). Top causes: (1) VU1 water
    program 0x1c0 (`drawWater`) interpreted, ~100 ms/engine frame, cave 6.7 efps on Windows; (2) the 30 fps mode
    latches when busy > 16.7 ms (Windows Kelethin 20.5 ms: 100% at 30); (3) no local-to-host readbacks at all:
    the fire distortion does 19-20 TRXDIR=2 copies out of the render target per frame (drawDistortionParticles
    0x181758), the PCSX2 cost. Not done: live PCSX2 numbers (the bridge has only status and slot load); Windows
    battle1 stalls (docs/PARKING.md).
  - Cause (1) fixed 2026-12-28 (agent/water): native 0x1c0, exact (0 mismatches), default list. Cave Linux
    8.2 -> 29.8 efps (busy 120 -> 27 ms), Windows 6.5 -> 17.7 efps (139 -> 45 ms); rows r6.28w. Water in
    the GPU draw list not done (needs textured fx; native-render.md "Cave test").
  - 2026-12-28 (agent/vu1rest): native 0x240 (chunks), 0x170, 0x80, 0x120, 0x70, 0xb0, 0x1a0, exact (check 0
    mismatches in 5 scenes), default list. Linux busy cave 26.4 -> 22.1, gnome hub 24.4 -> 13.3 (back to 60),
    Kelethin 9.6 -> 8.9 ms; left interpreted: 0x3cd0 overlay, 0x130/0x140, 0x1b0 (native-render.md).
- [x] **29. Lighting without readbacks.** OWNER AGENTS. Do the engine's light / colour-buffer passes that read the
  render target natively (in the engine draw list and the Vulkan renderer) so no readback is needed. **Gate:** in
  item 28's cave, readbacks per frame go to 0 in enhanced mode, the picture matches original mode (halogen-score
  same present), det charcreate byte-identical with the feature off.
  - Session note 2026-12-29 23:10 (Codex, supervised): supervisor directed work past the lane notes; taking item
    29. The implementation (GPU-side heat shimmer, bb9fb90 + vkfx3) is in the tree; this session verifies the
    gate on the current tree. Clause 1 evidence so far: [gpudraw] totals in two winbridge cave captures,
    copies=44/44 and 39/39 resolved on the GPU (run-host-20261229-222125-287 / -220524-706).
  - A1 2026-12-29: clause 2 (picture matches original mode) on the two existing winbridge cave captures ->
    halogen-score G-vs-H same present p2600-2601 (G centre 4:3 crop scaled to 640x448) -> 0.9260/0.9265 and
    0.9318/0.9362; pictures viewed (cave, two fires, HUD); tsv rows r6.29 A1/A1b
  - A2 2026-12-29: clause 1 on a fresh enhanced-mode cave run (winbridge s04:1 p2600-2601, GPU_DRAW=1,
    FPLOG=cave, run-host-20261229-231151-725) -> [cave] trx1=0.00 per frame in every window (TRXDIR=1
    readbacks 0), trx2 up to 19.8/f in the cave view, [gpudraw] totals copies=42 resolved on the GPU=42;
    same-present score of this run 0.9388/0.9393; no shimmer failure lines in the log
  - A3 2026-12-29: clause 3 -> det charcreate (HALOGEN_GPU_DRAW_SHIMMER=0, canonical 4800-4850) on the
    current build -> 102/102 byte-identical to the r6-39c same-tree baseline; pre-shimmer grind hashes are
    identical across bb9fb90 (5f0ae084... at 22:39 and 00:20/00:59/03:52/11:27), so the feature moved no
    det frame at landing; tsv row r6.29 A3
  - Checkpoint: TICKED 2026-12-29. Clause 1: enhanced-mode cave run (winbridge s04:1, GPU_DRAW=1, FPLOG=cave,
    run-host-20261229-231151-725) shows [cave] trx1=0.00/f in every window and [gpudraw] totals copies=42
    resolved on the GPU=42 - the fire distortion's TRXDIR=2 copies (up to ~20/f) are vkCmdCopyImage image
    copies, never host memory; TRXDIR=1 was already 0 in item 28's survey. Clause 2: same-present
    halogen-score G-vs-H p2600-2601 over three cave captures 0.9260 / 0.9318 / 0.9388, pictures viewed
    (orccave1: fires, barrels, HUD match). Clause 3: det charcreate with SHIMMER=0 102/102 == r6-39c
    same-tree baseline, and the shimmer commit moved no det hash at landing. Rule-6 note: the Windows runs
    use the exe deployed at 22:19 by the owner's integ8 lane (this sandbox cannot write /mnt/c); that tree's
    hosts/+src/ equals HEAD's (only play.bat differs) and the uncommitted 39c edits are x86-inert, so the
    deployed exe is behaviourally the current build. Implementation: bb9fb90 + agent/vkfx3 (native-render.md
    "Effects round 3"), Cause-3 plan in native-render.md.
- [ ] **30. Never drop to the 30 fps mode.** OWNER AGENTS. Find how the engine decides to run at half rate and keep
  every frame inside the budget. **Gate:** item 28's cave and battle hold 60 engine fps on Windows for 150 s.
  - 2026-12-28 agent/pace: T0 under HOSTCLOCK = max(wall, guest), held at 0xFFFF for CoN (the cave no longer
    flips back to 60 on a wrapped T0); `HALOGEN_FPS_MODE=auto|60|30` (Linux Kelethin: =60 60.0 efps, =30 a steady
    30.0); Windows window pacing (vsync loop, even hold, guest vblanks locked to the refresh). Gate not met: the
    cave is 6-7.5 efps on both hosts (busy 124-153 ms) and Windows Kelethin busy is 22.7 ms. Details:
    `docs/native-render.md` "Frame pacing and the 30 fps mode". winbridge does not pass HALOGEN_FPS_MODE.
  - 2026-12-28 agent/cave60: cave EE profile (Linux perf, EE thread; native-render.md "EE cost of the
    cave after the VU1 work"). HALOGEN_CAVELOG's GS observer had been inflating the cave (21-22 ms, latched
    30); without it main's cave is 13.6 ms at 60. Cost vs Kelethin = VU1 water 0x1c0 + its GIF; game code
    (AI, particles, collision, lights) ~6% in all. Cuts in vu_world (exact-zero FMAC inline, memoized
    fingerprints, HUD 0x3ce0 in place, one GIF insert per tag) + ps2round asm on Linux -> Linux cave
    13.6 -> 11.0-12.0 ms; VU check 0 mismatches, det 102/102. Windows not measurable: local LLM held the
    GPU at 99-100% in every run (gs_wait 69-84%); EE-only estimate ~14-15 ms, unchanged within noise.
    Battle: no card loads into a crowd (s12:2 faydark3 2 players + fire, 8.4 ms; s09:0 desert hangs at
    ef 5314; s02:0 cloudt never leaves its load: C++ unwinds every frame, ~100 ms, a port bug;
    battle1 warp from s04:1: 8.8 ms at 60, DrvCreature 2, no crowd). Gate still open: a crowd scene
    needs a walk (stick input: pad scripts have buttons only) and a Windows run with the GPU free.
  - 2026-12-29 agent/wincave: cave EE on Windows (native-render.md "Cave EE on Windows: SIMD water,
    gpuFx"). Water 0x1c0 FMAC ops in SSE with exact flags (HALOGEN_VU_SIMD=0 scalar, =2 compare),
    gpuFx appends in place, tap batches not regrown. Linux cave 10.76 -> 8.32 ms (NORASTER), 20.39 ->
    16.51 ms with GPU_DRAW; Windows EE (busy x (1 - gs_wait)) 13.6-19.2 -> 10.0-11.0 ms, efps 45-51 -> 50-52 at
    FPS_MODE=60; the GS wait (43-46%) is now the limit.
    VU check 0 mismatches (cave, Kelethin, faydark1), det 102/102, cave G/H vs main unchanged.
    regress --win PASS. Open: 17-27K ZTST-ALWAYS PATH1 strips a frame from native 0x3ce0 (the
    automap) go one Prim per triangle through the HUD tap into hud.prims (~10% of the Windows EE).
  - A1 2026-12-29 (agent/pgsidle): paraLLEl draws the whole stream in enhanced mode -> compact the fed GIF on the
    EE (no kicks, geometry tags cut to 4 loops), no frame-end wait/scanout while idle -> Windows cave FPS_MODE=60
    old path 49.7-50.7 efps / 19.6 ms / gs_wait 23-30% -> 55.5-57.9 / 16.8-17.8 / 1%; G same; F9: 2nd whole frame right [keep]
    (native-render.md "paraLLEl-GS idle"). Gate still open: busy ~= Linux now, the rest is engine work.
  - A2 2026-12-29 (agent/spikes): FPLOG token `ftdist` (per engine frame dt/busy/vblanks/mode30, vblank lateness,
    waits, slowest frames). Lost frames = (1) mingw timed cv waits wake up to 15.6 ms late (avg 6): EE vblank waits
    now sleep in 0.5 ms high-res timer slices on Windows (vendor HostWait.cpp), vblank late max 15 -> 0.6 ms, frames
    of 2 vblanks 11% -> 0.1-0.5%; (2) vendor [tmp] probes (presents 4400-6200) spammed the last 5 s of load-save runs
    (39 efps): g_vifLogFrame offset there. Windows, GPU free, t >= 90 s: cave auto 59.99 / 60.00, =60 59.99 / 60.00;
    Kelethin auto 59.99 / 60.00, =60 59.99 / 60.00; busy p99 cave 14.1-14.7 ms, Kelethin 7.5-7.7 ms; mode30 0
    (native-render.md "Lost frames on Windows"). Not verified in a window (offscreen only).
    Det charcreate 102/102 == /tmp/vkperf_det4; regress --win 10/10 (win s04:1 smoke 59.99 efps, was 29.6-30.2). [keep]
  - A3 2026-12-29: cave 150 s hold on the deployed exe (winbridge s04:1, HOSTCLOCK=1, ENGINE_DRAW=replace,
    GPU_DRAW=1, FPLOG=cave, 220 s, run-host-20261229-232807-878) -> 57-60 efps only to t=40; 37 efps with
    mode30 flicker t=45-120; mode30=100 latch at t=125 (23 efps); 16.4 efps from t=180. Gate cave half
    FAIL; a second run on the same exe (231151) shows mode30=100 @ 30.00 efps at t=90-100. tsv r6.30 A3
  - A4 2026-12-29: battle1 half (run-host-20261229-232304-414, FPLOG=cave,1500,battle1) -> cave 57-60 to
    the warp at ef=1500 (t=26), then battle1 collapses to 0.34-0.41 efps, gs_wait 99.8%; identical with
    GPU_DRAW unset (run-host-20261229-231851-885) - PARKING:148 reconfirmed on the current exe.
    Gate battle half FAIL. tsv r6.30 A4
  - A5 2026-12-29: paraLLEl-only control, no GPU_DRAW and no ENGINE_DRAW=replace
    (run-host-20261229-233355-945) -> the engine latches 30 fps mode honestly (busy 21.5 ms > 16.7 budget)
    and holds a clean 30.00 efps, gs_wait 0.3%, tap images=0: no degradation on the original path; its
    busy conflates the slow VU1 mesh path (no replace). tsv r6.30 A5
  - Finding 2026-12-29 (Codex): enhanced-cave degradation narrowed. Onset t=40-45 (ef~2300-2500, lfvb
    switches to VB2/3): the forward/tap path saturates - queued 0 -> ~95 MB, capped counter 118 -> 3700 -
    and EE gs_wait goes 1 -> 70-90% while real EE work (busy x (1-gs_wait)) stays ~5-9 ms and hook counts
    stay flat (addToList 143->150, waterPatch 43->44); efps steps 60 -> 37 -> 23 -> 16.4 and the mode30
    latch at t=125 does not restore throughput. The engine's half-rate decision itself behaves as designed
    (A5: clean 30 latch when over budget). Regression window: spike A2 measured 59.99/60.00 at t>=90 on
    the pre-merge exe; the exe deployed 22:19 carries fxflare (20:52) + hudshimmer (21:36, font woven
    every frame) + stall-stats (22:08) and degrades from t=45. Item 29's shimmer is not a contributor: the
    Vulkan renderer drew 0 frames in these long runs ([gpudraw] totals frames=0, no capture reached frame
    9000) - the cost is the EE forward/tap machinery plus hidden-warm paraLLEl.
  - WAITS ON OWNER: bisecting the cave degradation needs a Windows exe this sandbox cannot produce: /mnt/c
    is read-only and winbridge has no deploy path. Deploy to C:\halogen-winhost either a pre-hudshimmer
    host exe or one with forward/tap-path logging around the cave onset (ef 1500-2500), then rerun A3's command (winbridge s04:1, HOSTCLOCK=1,
    ENGINE_DRAW=replace, GPU_DRAW=1, FPLOG=cave, 220 s). The battle half is separately blocked by the
    battle1 GS stall (PARKING:148), which has failed this gate on every build to date.
  - A6 2026-12-29: replace-without-GPU_DRAW control (run-host-20261229-233857-770) -> not a valid control:
    REGRESS_WIN_GPU_DRAW=0 is the regress fault config ("the G rows must FAIL"); the cave collapses at
    t=35-45 - the same onset window as A3 - to ~1.4 efps, gs_wait 98%+, busy to 2.3 s, tap images=0:
    tap saturation is not required for the replace-path collapse. tsv r6.30 A6
  - Finding addendum 2026-12-29 (Codex): the cave scene load itself grows around ef~1500-2500 (original-mode
    EE busy 6 -> 21 ms between t=20 and t=35, run 233355). Original mode absorbs it with a clean 30 latch;
    the replace fast path fails to absorb it in both GPU_DRAW settings (A3: partial collapse + forward/tap
    saturation; A6: total collapse). "Keep every frame inside the budget" reduces to making the replace /
    forward path absorb the heavy cave state, or keeping the engine in an honest 30 mode without stalling.
- [ ] **31. Engine hooks by signature.** OWNER AGENTS, with 31a by Codex. Replace hard-coded CoN addresses
  (draw hooks, load-save, VU1 program slots, IOP services) with a per-game profile resolved by signature at start-up.
  **Gate:** CoN runs with every hook resolved by signature; det charcreate byte-identical.
  - Session note 2027-01-01 04:40 (Codex, supervised): item 56 (M2, every hook found by signature) was TICKED
    today with stronger evidence than this note's (profile ok 1012/1012 on Linux and the built-in Windows exe,
    regress sigs --win 11/11, det 336/336 identical byte-equal to the integ26 baseline; results.tsv r6.56 A1-A3).
    This parent's gate ("CoN runs with every hook resolved by signature; det charcreate byte-identical") reads
    as covered by that; still WAITS ON OWNER for the tick confirmation.
  - Session note 2026-12-29 23:50 (Codex, supervised): gate evidence re-verified on the current tree:
    `tools/sigdb.py selftest` 7/7 hooks exactly once (23:44 local); runtime profile `ok 23/23` from
    profiles/SLUS_205.65.json (item 29 A3 det log /tmp/r6_29/run_det_a3.log); det charcreate 102/102
    byte-identical same-tree (r6.29 A3) and regress det PASS 336/336 (build-render/runs/regress/
    20261229-225255_r6-39c). The absolute pre-hudshimmer baseline has drifted since (hudshimmer's intended
    render change, documented in r6.29 A3); hook resolution itself moved no det frame at landing (31f:
    102/102 == vkperf_det4). WAITS ON OWNER: this parent is the OWNER AGENTS reservation - confirm the
    tick on that evidence, or state what more you want before it is ticked.
  - Session note 2026-12-28 17:28 (Codex, supervised): Codex lane done, nothing open here. 31a/31b/31c ticked; re-verified at 17:28 local: `tools/sigdb.py selftest` 7/7 hooks exactly once, `git -C vendor/PS2Recomp diff --stat` = only the intended `[tmp] r6.31c` VU dump (`ps2_vu1_core.cpp`, +28, env-gated off by default), `docs/engine-signatures.md` present (77 lines). Remaining open items 29, 30, this parent, 34, 35, 33 are OWNER AGENTS lane and 32 WAITS ON OWNER, so no queue item is available to this worker.
  - Session note 2026-12-28 18:45 (Codex, supervised): Codex lane done. 31e TICKED (profile-applied hooks; all gate clauses: boot ok 10/10 via default discovery, det charcreate 102/102 identical x3 incl. the final binary, --load-save s10:0 kelethin HUD viewed, bad-profile logs "not found"/stays off). See 31e checkpoint and results.tsv r6.31e A1-A5. Remaining open items 29, 30, this parent, 34, 35, 33 are OWNER AGENTS lane and 32 WAITS ON OWNER; nothing for this worker. Note: tests/test_gen_recomp_stubs.py TestRealData fails 2/97 on a pinned stub count (PARKING) - not from this lane.
  - Session note 2026-12-28 18:52 (Codex, supervised): Codex lane done; `sigdb.py selftest` 7/7 at 18:47 local. Item 35's WAITS ON LAPTOP verified actionable-but-blocked: ssh sleeperblade OK, both exes staged (`halogen-windows-host.laptop.exe` / `.laptop0.exe`, 12-28 17:14), but the owner's `halogen-windows-host.exe` was running (PID 11140, checked 18:46) so `tools/laptop_run.sh` would skip; the gate requires measuring while the owner is not playing. Tree carries active uncommitted edits from other lanes (profile.cpp 18:13, draw_distance.cpp 18:30, QUEUE/results 18:44): do not build or edit over them.
  - Session note 2026-12-28 18:06 (Codex, supervised): re-verified; Codex lane still done. `sigdb.py selftest` 7/7 at 18:05 local, `[tmp] r6.31c` vendor dump now committed (`0cbbb6f`, merged via `agent/laptop`), 31d code committed at `ea0e412` (uncommitted tree edits are other lanes', left untouched). No REOPENED items; open items 29, 30, this parent, 34, 35, 33 are OWNER AGENTS and 32 WAITS ON OWNER.
  - Session note 2026-12-28 20:16 (Codex, supervised): 31f TICKED - the last Codex-lane item; all of 31a-31f are done. `sigdb.py profile` now writes 23 entries (9 hooks + 11 decoded data addresses + _gp/_end + water constant), runtime `[profile] ok 23/23`, det charcreate 102/102 x2 == /tmp/vkperf_det4, load-save s10:0 kelethin frame viewed. Parent gate ("CoN runs with every hook resolved by signature; det byte-identical") is met by that evidence but the parent stays for the owner (OWNER lane). No open item left in the Codex lane; 29/30/34/35/33 are OWNER AGENTS, 32 WAITS ON OWNER.
  - Session note 2026-12-28 20:35 (Codex, supervised): Codex lane still done (31a-31f ticked; `sigdb.py selftest`
    7/7 at 20:19 local). Cleared item 35's WAITS ON LAPTOP action: laptop idle from 20:20, ran .laptop0/.laptop
    twice each with FPLOG=1,samp (results.tsv r6.35 A2-lap{,-base}); A2 busy-gswait lower on both pairs, gate <33
    still unmet. The uncommitted tree edits are 31f's own output (mtimes 19:42-20:16), left in place; the .offthread/
    .combo exes staged on the laptop at 19:59/20:08 belong to another lane and were not touched. No open item is
    available to this worker: 29/30/31/34/35/33 are OWNER AGENTS, 32 WAITS ON OWNER.
  - Session note 2026-12-28 22:29 (Codex, supervised): Codex lane still done; no REOPENED items. `sigdb.py selftest`
    re-verified 7/7 at 22:28 local. Open items 29/30/this parent/34/35/33 are OWNER AGENTS lane and 32 WAITS ON
    OWNER; nothing is available to this worker. Uncommitted tree edits are item 36's output (tools/regress.sh,
    grind.cpp/grind_replay.cpp replay fixes, docs) plus other lanes', left untouched. STOP-REASON: no open items in
    the Codex lane.
  - Session note 2026-12-28 23:59 (Codex, supervised): Codex lane still done; no REOPENED items. Open items
    29/30/this parent/34/35/33 are OWNER AGENTS lane and 32 WAITS ON OWNER - nothing available to this worker.
    Tree carries other lanes' uncommitted edits (docs, tools/regress.sh); left untouched. results.tsv last rows
    r6.36 A6 (PASS 8/8) and r6.36b A8 (win PASS 3/3) close out items 36/36b, both ticked.
  - Session note 2026-12-29 04:23 (Codex, supervised): Codex lane still done (31a-31g, 36, 36b all ticked); no
    REOPENED items. Re-verified at 04:22 local: `sigdb.py selftest` 7/7 hooks exactly once on the current tree
    (which carries 31g's uncommitted fuzzy-matcher edits in tools/sigdb.py + docs; left untouched), vendor diff
    clean. Open items 29/30/this parent/34/35/37/38/33 are OWNER AGENTS lane and 32 WAITS ON OWNER; nothing is
    available to this worker. STOP-REASON: no open items in the Codex lane.
  - Session note 2026-12-29 09:35 (Codex, supervised): Codex lane still done (31a-31g, 36, 36b all ticked); no
    REOPENED items. Re-verified at 09:35 local: `sigdb.py selftest` 7/7 hooks exactly once on the current
    tree (uncommitted edits are 31g's fuzzy-matcher output in tools/sigdb.py + docs; left untouched),
    vendor diff clean. Open items 29/30/this parent/34/35/37/38/33 are OWNER AGENTS lane and 32 WAITS ON
    OWNER; nothing is available to this worker.
  - Session note 2026-12-29 09:45 (Codex, supervised): Codex lane still done (31a-31g, 36, 36b, 39a all ticked);
    no REOPENED items. Re-verified at 09:45 local: `tools/sigdb.py selftest` 7/7 hooks exactly once on the current
    tree (rc=0), `git -C vendor/PS2Recomp diff --stat` clean. Uncommitted tree state is 39a's own output (the
    QUEUE.md tick + notes, untracked docs/port-arm64.md and tools/arm64_audit.py); left in place, cannot commit in
    the sandbox. Open items 29/30/this parent/34/35/37/38/33 are OWNER AGENTS lane and 32 WAITS ON OWNER; nothing
    is available to this worker. STOP-REASON: no open items in the Codex lane.
  - Session note 2026-12-29 12:10 (Codex, supervised): Codex lane still done (31a-31g, 36, 36b, 39a, 39b all
    ticked); no REOPENED items; 38 is PARTIAL (rule 1 skips it). Re-verified at 12:10 local: `tools/sigdb.py
    selftest` 7/7 hooks exactly once (rc=0), `git -C vendor/PS2Recomp diff --stat` clean. Uncommitted tree state
    is 39a/39b's own output (Makefile winhost-llvm targets, cmake/toolchain-llvm-mingw.cmake, QUEUE/results/PARKING
    edits); left in place, cannot commit in the sandbox. Open items 29/30/this parent/34/35/37/38/33 are OWNER
    AGENTS lane; 37 and 32 WAITS ON OWNER (extract_layer1.py run, sibling-game disc). Supervisor prompt said
    "round 5" but the queue file is round 6 (2026-12-28); followed the file. Nothing is available to this worker.
  - Session note 2026-12-30 04:05 (Codex, supervised): Codex lane still done (31a-31g, 36, 36b, 39a-39e all
    ticked); no REOPENED items; 38 is PARTIAL (rule 1 skips it). Re-verified at 04:02 local: `tools/sigdb.py
    selftest` 7/7 hooks exactly once (rc=0), `git -C vendor/PS2Recomp diff --stat` clean. Uncommitted tree state
    is this lane's own recent output (39d: src/native/ee_sampler.{cpp,h} + main_headless_render.cpp wiring,
    tools/ee_samp_sym.py; 39e: tools/hot_order.py + CMakeLists/Makefile ordering support) plus item 37's queue/
    results edits; left in place, cannot commit in the sandbox. Open items 30/this parent/34/38/40/41/42/43/33 are
    OWNER AGENTS lane; 34 and 32 WAITS ON OWNER. Nothing is available to this worker. Supervisor prompt said
    "round 5" but the queue file is round 6 (2026-12-28); followed the file, as in earlier sessions.
  - Session note 2026-12-30 04:02 (Codex, supervised): Codex lane still done (31a-31g, 36, 36b, 39a-39e all
    ticked); no REOPENED items; 38 is PARTIAL (rule 1 skips it). Re-verified at 04:02 local: `tools/sigdb.py
    selftest` 7/7 hooks exactly once (rc=0), `git -C vendor/PS2Recomp diff --stat` clean. Uncommitted tree state
    is this lane's own recent output (39d: src/native/ee_sampler.{cpp,h} + main_headless_render.cpp wiring,
    tools/ee_samp_sym.py; 39e: tools/hot_order.py + CMakeLists/Makefile ordering support) plus item 37's queue/
    results edits; left in place, cannot commit in the sandbox. Open items 30/this parent/34/38/40/41/42/43/33 are
    OWNER AGENTS lane; 34, this parent and 32 WAITS ON OWNER. Nothing is available to this worker. Supervisor
    prompt said "round 5" but the queue file is round 6 (2026-12-28); followed the file, as in earlier sessions.
  - Session note 2026-12-30 18:35 (Codex, supervised): Codex lane still done (31a-31g, 36, 36b, 39a-39g all
    ticked); no REOPENED items; 38 and 40 are PARTIAL (rule 1 skips them). Re-verified at 18:31 local:
    `tools/sigdb.py selftest` 7/7 hooks exactly once (rc=0), `git -C vendor/PS2Recomp diff --stat` clean at
    0a6aad6. Uncommitted tree state is 39f/39g's own output (commit 950b205 carried only the queue/results docs;
    the code edits - lighting.cpp delay slots, test_godmode.{cpp,h}, load_save sync, halogen_core wiring,
    main_headless_render, hosts/windows/main.cpp, tests/test_save_sync.py - are still uncommitted); left in
    place, cannot commit in the sandbox. Open items 30/this parent/34/42/43/44/45/33 are OWNER AGENTS lane;
    38/40 PARTIAL; 34 and 32 WAITS ON OWNER. Nothing is available to this worker. Supervisor prompt said
    "round 5" but the queue file is round 6 (2026-12-28); followed the file, as in earlier sessions.
  - Session note 2026-12-31 01:54 (Codex, supervised): Codex lane still done (31a-31g, 36, 36b, 39a-39g all
    ticked); no REOPENED items; 38/40/42/43 are PARTIAL and 39h is PARTIAL with two WAITS ON OWNER decisions
    (rule 1 skips them). Re-verified at 01:53 local: `tools/sigdb.py selftest` 7/7 hooks exactly once,
    `git -C vendor/PS2Recomp diff --stat` clean at 21dd795. Uncommitted tree state is the previous 39h
    session's own output (gvh stage: tools/gvh_score.py + tools/regress.sh, gs_dump/engine_draw/main_
    headless_render/hosts-windows wiring, QUEUE/results/PARKING docs; det re-verified PASS 336/336 at 01:46,
    results.tsv r6.39h A20); left in place, cannot commit in the sandbox. Open items 30/this parent/34/38/40/
    42/43/46/47/33 are OWNER AGENTS lane; 34/32 and 39h's two decisions WAITS ON OWNER. Nothing is available
    to this worker. Supervisor prompt said "round 5" but the queue file is round 6 (2026-12-28); followed the
    file, as in earlier sessions.
  - Session note 2027-01-01 06:20 (Codex, supervised): Codex lane still done (31a-31g, 36, 36b, 39a-39l all
    ticked); no REOPENED items. Re-verified at 06:18 local: `tools/sigdb.py selftest` 7/7 hooks exactly once,
    check 934/934 + 78 anchors, profile current, 0 hard-coded native-layer addresses. Open items 30/this
    parent/32/33/34/38/40/42/43/46/47/48/51/52/53 are OWNER AGENTS lane; 32 is WAITS ON OWNER. Uncommitted
    tree edits (hosts/desktop/ee_sampler.h, src/native/ee_sampler.{cpp,h}, hosts/shared/eesamp.h,
    tools/regress.sh, docs) are another lane's sampvu work, left untouched. Supervisor prompt said "round 5";
    the queue file is round 6 (2026-12-28); followed the file, as in earlier sessions. STOP-REASON: no open
    items in the Codex lane.
  - Session note 2027-01-02 02:16 (Codex, supervised): Codex lane still done (31a-31g, 36, 36b, 39a-39n all
    ticked); no REOPENED items. Re-verified at 02:15 local: `tools/sigdb.py selftest` 7/7 hooks exactly once,
    check 938/938 + 78 anchors, profile current, 0 hard-coded native-layer addresses. All 17 open queue items
    (30/this parent/32/33/34/38/40/42/43/48/51/52/53/55/57/58/59) are OWNER AGENTS lane; 32 and this parent
    WAITS ON OWNER. Uncommitted tree edits (src/savestate.{cpp,h}, src/main_headless_render.cpp,
    hosts/desktop/main.cpp, CMakeLists.txt, the 39m/39n queue+results+PARKING notes, vendor PS2Recomp diff of
    +886 lines in gs_frontend/gif_arbiter/ps2_runtime/Pad.h) are other lanes' live work (item 57/58 parallel-gs
    and savestate phase 2), left untouched; nothing was built or scored this session. Supervisor prompt said
    "round 5"; the queue file is round 6 (2026-12-28); followed the file, as in earlier sessions.
    STOP-REASON: no open items in the Codex lane.
  - Session note 2027-01-02 11:49 (Codex, supervised): Codex lane still done (31a-31g, 36, 36b, 39a-39o all
    ticked); no REOPENED items. Re-verified at 11:48 local: `tools/sigdb.py selftest` 7/7 hooks exactly once,
    check 938/938 + 78 anchors, profile current, 0 hard-coded native-layer addresses (rc=0). All 17 open queue
    items (30/this parent/32/33/34/38/40/42/43/48/51/52/53/55/57/58/59) are OWNER AGENTS lane; 32 WAITS ON
    OWNER (sibling-game disc). Uncommitted tree edits are this lane's 39o fuzzy-layer output (tools/sigdb.py,
    tools/sigreg.py, docs/engine-signatures.md, QUEUE/results/PARKING notes on top of committed 806bbd6); left
    in place, cannot commit in the sandbox. Nothing was built or scored this session. Supervisor prompt said
    "round 5"; the queue file is round 6 (2026-12-28); followed the file, as in earlier sessions.
    STOP-REASON: no open items in the Codex lane.
  - [x] **31a. Signature database (Codex).** TICKED 2026-12-28. Write `tools/sigdb.py`: for each address in a list, a signature of
    the function (instruction words with relocated fields masked), and a finder that scans an ELF and reports
    each match. Self-test on `bin/disc/SLUS_205.65`: every hooked function (list them from `src/native/` and
    `src/load_save.cpp`) is found exactly once at its known address. Log results in `docs/results.tsv`.
    - A1 2026-12-28: mask j/jal targets + lui immediates, keep $gp-relative and branch offsets, 6-word window -> `tools/sigdb.py selftest` -> 7/7 hooks matched exactly once at known addresses; sigs->find round-trip OK; windows of 4-8 words all unique.
    - Checkpoint: the hook list is 7 function entries (drawAddToList 0x15eb80, drawWaitFinished 0x15faa0, runFrontEnd 0x1c8098, runBrowser 0x253f40, MC_LoadGameBrowser 0x25ad38, sceSifBindRpc 0x2d80a0, sceSifCallRpc 0x2d8270). The four `kRet*` constants in engine_draw.cpp are mid-function return addresses compared against `$ra`, not entries, so they have no signature of their own (noted in the tool docstring). Evidence: `/tmp/sigdb_con_sigs.txt` (CoN signatures) and the selftest output; results.tsv row r6.31a A1. Item 32 should re-run `sigdb.py find` on a second disc; masked lui/jal may lose matches where the engine recompiled differently - that is what item 32 measures.
  - [x] **31b. Signatures for the whole engine (Codex).** TICKED 2026-12-28. Extend `tools/sigdb.py` from the 7 hooks to every
    function in `nm bin/disc/SLUS_205.65` (text symbols), plus the VU1 microcode programs (find the VU1 program
    blobs the game uploads: `docs/native-render.md` names their slots, e.g. 0x230, 0x210, 0x1c0 water). Write
    `docs/engine-signatures.tsv` (address, name, size, signature, unique-in-CoN yes/no) and a summary in
    `docs/results.tsv`: how many functions have a unique signature at 6, 8, 12 words, and which engine subsystems
    (`docs/engine-map.json`) they belong to. Then make `find` report, for another ELF, matched names per
    subsystem. **Gate:** the self-test still finds 7/7 hooks; at least 80% of functions over 16 instructions are
    unique in CoN at the chosen length; running `find` on CoN itself reports each unique function at its own
    address. No game data in the TSV beyond addresses, names, sizes and masked instruction words.
    - A1 2026-12-28: sigdb.py gains funcs/gensigs/scan (first-word index, symtab reader, `.DVP.ovlytab` VU blobs) -> gensigs --words 12 -> 14370 functions + 17 VU blobs in docs/engine-signatures.tsv; unique over >16-insn functions 67.5% (6w) / 77.2% (8w) / **83.4% (12w)**, so 12 words is the chosen length and clears the 80% gate.
    - A2 2026-12-28: `scan ... --self` on CoN -> exit 0, 10890/10890 claimed-unique rows match only their own address, 0 false claims; selftest still 7/7.
    - A3 2026-12-28: relayout control ELF (code segments at +0x20000/+0x100000) -> 14387/14387 signatures match at addr+shift (100% in every subsystem, all 17 VU blobs), 3497 ambiguous = exactly the non-unique set; one flipped bit -> 0 hits.
    - Checkpoint: table `docs/engine-signatures.tsv` (2.3 MB, untracked) columns addr/name/size/subsystem/words/masked words/unique/hits; subsystems from `tools/classify_functions.py --json` (`readelf -sW` dump), so `docs/engine-map.json` is not re-parsed. Weakest subsystems at 12 words: Engine other VI* 1740/2651, Online/DNAS 995/1460; strongest C++ Runtime 322/372. Non-unique rows are tiny shared prologues (190 functions share `move $a0,$zero; nop`), and uniqueness grows with size (>=256 B: 87.3%). **VU half is partial:** the 17 blobs come from `.DVP.ovlytab` (rows {source addr, VU offset, word count}; sources in `.vutext` and `.srs`, all unique and stable under re-layout), but which MSCAL slot each lands in is not established - native-render's slots are VU start PCs (`startPC = MSCAL imm * 8`), the ovlytab offsets are 0x800-multiples, and row 3's unit is unconfirmed. Names are `vu_blob<N>_vuoff<off>` because no symbol lies inside a blob. Evidence: /tmp/r6_scan_self.txt, /tmp/r6_scan_relayout.txt, /tmp/r6_relayout.elf, results.tsv rows r6.31b A1-A3; regeneration byte-identical across two gensigs runs. Suggested follow-up for the owner: a VU-blob-to-slot item (dump VU1 microprogram memory at runtime with a [tmp] hook and match the blobs), needed only for naming, not for finding.
    - Session note 2026-12-28 (supervised, non-interactively): no open item in the Codex lane. 31a/31b are ticked; `sigdb.py selftest` re-verified 7/7 at 14:59 local. Remaining open items (29, 30, 31, 32, 33) are all OWNER AGENTS lane; 32 WAITS ON OWNER. Nothing for this worker to do.
- [ ] **34. Widescreen draw distance.** OWNER AGENTS. In widescreen / maximized Vulkan views the engine's
  chunk cull (a radius around the camera sized for 4:3) shows as a visible arc where the world stops (owner
  screenshot 2026-12-28, Kelethin 1920x1080). Find the cull in the world draw path (which polysets reach
  drawAddToList) and widen it by the view's extra width, behind HALOGEN_DRAW_DISTANCE=ps2|wide (default wide
  in enhanced mode, ps2 in original). **Gate:** no arc at 1920x1080 in Kelethin; det charcreate identical with
  the option unset; CPU cost per frame reported.
  - 2026-12-28 (agent/widecull): cull = 6-plane frustum (worldSetFrustum 50 deg, aspect 1.33, far 1800,
    near 18) on tree/polyset AABBs, no radius. HALOGEN_DRAW_DISTANCE=wide widens the side planes by
    aspect/(4/3) in worldTransformFrustum (native-render.md "Widescreen world cull"); det identical unset.
    Owner's top-centre arc not reproduced yet (see Open there); winbridge needs HALOGEN_DRAW_DISTANCE listed.
  - A1/A2 2026-12-29/30 (Codex, supervised): arc-repro walks on the Windows host. s10:0 + chained SUP presses
    (present 3100-4260; the bridge rejects a `/HOLD` suffix, so 40-frame presses are chained), enhanced
    (HOSTCLOCK=1 ENGINE_DRAW=replace GPU_DRAW=1). The wide hook IS in the Windows exe: host.log line 203
    `[drawdist] wide: side planes x1.333 (view aspect 1.7778)` - the earlier "winbridge needs
    HALOGEN_DRAW_DISTANCE listed" note was wrong, --env forwards freely. The walk went one node north of
    save point 163 (minimap arrow vs recon2 f3060), then pinned at the railing in front of the hut with a
    goblin fight locking movement (same as widecull's "fell into a fight"). Dumps /tmp/r6_34/walk1
    (4200-4300) and walk2 (3500-3800, bridge caps a dump at 301 frames); viewed G 4200/4250/4300/3560/3760
    + H 4250: mist and far tree silhouettes fade gradually to the top edge; no top-centre arc, no side bands.
    results.tsv r6.34 A1/A2. det-identical-unset and CPU cost stand from the 2026-12-28 note above.
  - WAITS ON OWNER: the gate's "no arc" clause is about the owner's 2026-12-28 screenshot, which is not on
    this machine, and blind pad-script walks cannot reach that view (pinned at the railing + fight lock).
    Evidence in hand: wide cull live on the exe; no arc at 1920x1080 in every Kelethin viewpoint produced
    (save platform, north boardwalk at the hut). Owner: confirm the gate on that evidence, or supply the
    screenshot / the walk route to it.
- [x] **35. Laptop budget.** TICKED 2026-12-29: Kelethin 10 ms, cave 17 ms per engine frame on the laptop at the 60
  setting (round 6b: GS skip in enhanced mode, cavefx, memcrash, fxflare); 40 carries on to a locked 60. OWNER AGENTS. On sleeperblade (i7-9750H, RTX 2070 Max-Q; reach it with `ssh
  sleeperblade`, builds in C:\halogen-winhost) Kelethin needs ~48 ms of EE time per engine frame (desktop
  Windows ~20, desktop Linux ~11.5). Move the Windows-only work off the EE thread (paraLLEl-GS packet hand-off,
  Vulkan capture, texture decode) and cut what remains. **Gate:** Kelethin under 33 ms per engine frame on the
  laptop (a steady 30 with even pacing), measured offscreen over ssh while the owner is not playing.
  - [x] **31c. VU1 blobs to program slots (Codex).** 31b found 17 VU microcode blobs in `.DVP.ovlytab` but not
  A1 12-28: Windows EE cost unknown -> EE sampler (HALOGEN_FPLOG=..samp.., tools/ee_samp_sym.py), desktop -> busy
    samples: mingw fesetround CPUID 9%, VU1 XGKICK 64 KB clear 5%, malloc 4%, tap image 5.5%, CPU-GS upload 8%
  A2 12-28: rounding w/o CPUID + no XGKICK clear + reused buffers -> desktop 2+2 runs -> busy minus GPU wait
    16.70/17.66 -> 14.44/14.60 ms (-15%) [keep]; det 102/102 identical; p2900 G/H unchanged; laptop busy (owner)
  A3 12-28: CPU GS async (its VRAM work on the GS thread) -> desktop 1 run -> tap decode runaway, 0.2-1 efps [discard]
  A4 12-28 (agent/offthread): tap worker + host GS queue filled on it + takeNew moves texels + CPU GS
    skips VRAM uploads/CLUT with the raster off -> laptop 1 run, desktop 1 run -> laptop busy 45.9 -> 34.6 ms,
    desktop 16.0/16.4 -> 14.0 ms [keep]
  A5 12-28: + flat EE I/O registers + no batch for prims the HUD tap drops -> 2 runs each -> laptop 31.9/33.6,
    desktop 12.0/13.5 [keep]; toggles on the laptop (C build): noasync 45.5, nofwd 34.1, noskip 40.0
  A6 12-28: + no mingw emulated TLS in vu_world flags / dispatch history -> laptop 31.6 (sampler 33.0),
    desktop 12.1-12.3 (t 60-90, LLM on the GPU) [keep]; one laptop run exited at present 2843: VRAM full
  A7 12-28: host frames carry only the textures their draws use -> laptop 34.4/33.9, no VRAM warnings
    (the first capture carried ~1700 images since boot) [keep]
  A8 12-28: GifArbiter processes a lone packet in place (no copy) -> laptop 31.1/31.9 efps 23.3/22.8,
    desktop 12.1 (t>=90) / 11.6-12.3 (t 60-90) [keep]
  Checks: det charcreate 102/102 byte-identical (builds B, D, F); vertex check x max 0 in every run;
    p2900 G/H pixel diffs vs base 0.6-0.9% / 0.8-1.8% (base vs base 0.6% / 1.2%: orb, pose, lamps, HUD
    liquid); Linux HALOGEN_GPU_TEX_VERIFY=16 with the worker: 601170 textures checked, 0 differ, VRAM same.
  Laptop gate (< 33 ms busy) met: 31.1/31.9 ms; efps 23 in FPS_MODE=30 because 3-vblank frames remain.
  LEFT on the laptop EE (F sampler, % of busy samples): VU0 bone programs in the interpreter 18 (other
    agent); CPU GS GIF parse 22 incl (writeRegisterPacked 4, vertexKick 10 incl, HUD tap 4, tap append 4);
    native VU1 8 + emit 10; msvcrt 9 (copies: emit's GIF 2, arbiter 1.6), ntdll 5; EE timers 2.7, SPU2 1.
  NEXT LEAD: VU0 bone programs in the interpreter (other agent); CPU GS register/vertex path with the raster
    off (writeRegisterPacked + vertexKick + processGIFPacket); emit's GIF building copies; malloc.
  A9 12-28 (agent/gsparse): raster off, geometry tags nobody reads (tap drops the context, no observer, no
    display pick pending) advance the vertex count and run only their last 4 loops (=2 check: 7.2M tags, 0
    differ) + DMA chain buffers reused + tap append without zero-fill + emit without per-batch vector or
    emulated TLS -> Linux pair 11.32 -> 9.97; laptop fast state 22.1/22.3/22.1 -> 17.9/19.7 [keep]
  A10 12-28: HUD TEX0 decode ticket reused when no tap op came between + classify reserves -> Linux pair
    10.31 -> 10.23 (noise) [keep]
  A11 12-28: EE timer steps wait while no count can reach compare/overflow (exact: remainder carried; =2
    shadow check 460K steps 0 differ) + lockless HUD tap push + VU1 GIF buffer / arbiter spares plain
    statics -> Linux pair 9.57 -> 9.30; laptop slow state base 27.7/27.1/27.2 -> 22.3/24.8/23.2 [keep]
  Checks A9-A11: det charcreate 102/102 byte-identical (A10, A11 and final builds); Linux final pairs
    12.27 -> 10.05, 11.78 -> 9.91; vertex check x max 0 in every
    run; p2900 G/H vs base 0.59-0.89% / 1.12-1.99% (base vs base 0.66-0.84% / 1.01-2.48%).
    Original mode (GPU_DRAW=0): H vs base 1.57% / 1.31% (p2900/2901), viewed; busy 28.5 -> 19.9 (states differ).
  LEFT (laptop sampler, busy %): CPU GS parse 14 incl (HUD tap 5.5, buildDrawBatch 1.4, tap copy 2.5),
    emit 12, native VU1 12 (3ce0 HUD 4), interpreted VU1 ~20, IPU+FQC per advance 1.8, mutex 2.3, SPU2 1.6.
  NEXT LEAD: emit's record loop on the tap worker (OpEmit with transformed data; the CPU GS gets the same
    layout with only each tag's last 4 records): only paraLLEl reads those bytes (docs/native-render.md 5).
  A4 12-28: native VU0 bone micro (VCALLMS 0x10 identity root, 0x20 quat->rows x parent, both from
    evaluateAnimation 0x161df0; Kelethin 116+6 calls/engine frame, cave 126+2) in vu_world.cpp, default on,
    HALOGEN_NATIVE_VU0=0 off, HALOGEN_NATIVE_VU0_CHECK=1 compare -> 786k Kelethin + 393k cave calls 0 mismatch;
    Linux fast busy 11.36 -> 10.20 ms; laptop busy 41.0/41.2 -> 36.0/36.4 ms (efps ~18.1 -> ~19.3); det 102/102 [keep]
  WAITS ON LAPTOP: run tools/laptop_run.sh NAME EXE FPLOG (exe staged as C:\halogen-winhost\halogen-windows-host.laptop.exe,
    baseline .laptop0.exe) twice each; FPLOG=1,samp gives the laptop's own busy breakdown.
    Status 2026-12-28 18:52 (Codex): ssh OK and both exes staged (17:14); runs blocked while the owner's halogen-windows-host.exe is up (PID 11140 at 18:46) - retry when idle.
    Status 2026-12-28 20:30 (Codex): DONE - laptop idle from 20:20; ran the staged pair twice each interleaved
    (base/new/base/new) with FPLOG=1,samp: efps 15.7/17.2 -> 18.5/17.9, busy-gswait 61.8/48.1 -> 43.5/44.0 ms
    (A2 lower on both pairs), but absolute busy drifted above the 19:14 vu0bones batch (36-41 ms) so the <33 ms
    gate is still unmet; results.tsv r6.35 A2-lap{,-base}, logs /tmp/lap/lap_runs/.
  NEXT LEAD: enginetex feed + paraLLEl queue copy on one worker (fence at drawState); VU0 bone micro 10%.
  NEXT LEAD: enginetex feed + paraLLEl queue copy on one worker (fence at drawState).
  - [x] **31d. Hook profile from signatures (Codex).** TICKED 2026-12-28. Make `tools/sigdb.py profile ELF` write
    `profiles/<ELF name>.json` (hook name -> address, resolved by the 31b signatures; game data rule: names and
    addresses only). Add a C++ loader (`src/native/profile.cpp`, off unless `HALOGEN_PROFILE=path`) that reads it at
    start-up and compares every entry with the hard-coded constant it would replace (draw hooks, load-save, IOP
    services, fps_mode, draw_distance, water), logging `profile ok N/N` or each mismatch; no behaviour change yet.
    **Gate:** `profile ok` for all hooks on CoN; det charcreate identical with it set and unset.
  - A1 2026-12-28: sigdb.py `profile` (9 EE hooks by 12-word signature + water slot 0x1c0 constant, page-0 blob checked) + src/native/profile.cpp loader -> `profile ok 10/10` on CoN; bad JSON logs mismatch+missing; unset logs nothing [offline]
  - A2 2026-12-28: two det charcreate runs (4800-4850), HALOGEN_PROFILE set (`[profile] ok 10/10`) vs unset -> all 102 frames byte-identical, and the profiled run also matches the pre-change baseline /tmp/vkperf_det4.
  - Checkpoint: `sigdb.py profile ELF` -> `profiles/<ELF>.json` (names+addresses only): 9 EE hooks (31a's 7 + engineFrameEnd 0x190a48 + worldTransformFrustum 0x177a48) by unique 12-word signature; unresolved reported and omitted. Water slot 0x1c0 is a constant (13 slots share page-0 blob vu_blob1_vuoff0: no one-to-one signature), blob presence checked. `src/native/profile.cpp` (`HALOGEN_PROFILE=path`, log-only, called after grind::install) compares all 10 with the hard-coded constants; PROFILE_HOOKS and its kEntries must stay in sync. Evidence: ok 10/10, det 102/102 set=unset=baseline /tmp/vkperf_det4; results.tsv r6.31d.
  - [x] **31e. Hooks use the profile (Codex).** TICKED 2026-12-28. When `HALOGEN_PROFILE` is set, every hook in 31d's list takes its
    address from the profile instead of its hard-coded constant (one lookup helper in `src/native/profile.cpp`
    used by engine_draw, load_save, the IOP services, fps_mode, draw_distance and the water slot); unset keeps
    today's constants. Then make the Windows host and halogen-render load `profiles/<ELF name>.json` by default
    when it exists next to the binary or in `profiles/`. **Gate:** CoN boots, loads a save (`--load-save
    oracle/saves/s10:0`) and det charcreate is identical with the profile in use; a profile with one address
    deliberately wrong makes that hook log "not found" and stay off instead of crashing.
  - A1 2026-12-28: profile-applied hooks implemented (profile::addr helper, default profiles/<ELF>.json search cwd-upward, HALOGEN_PROFILE=off kill, water-slot env rewrite) -> boot-check r6-31e-profile-hooks -> clean boot, `[profile] using .../SLUS_205.65.json: ok 10/10`, native-iop wrapped via profile, 0 exceptions
  - A2 2026-12-28: det charcreate x2 with the profile in use (default discovery) -> md5 vs pre-change baseline /tmp/vkperf_det4 -> 102/102 byte-identical, both runs equal to each other [det]
  - A3 2026-12-28: bad profile (drawAddToList=0x12345 + sceSifCallRpc deleted), HALOGEN_ENGINE_DRAW=replace -> 45 s run -> first attempt installed anyway: lookupFunction never returns null (missing-function stub), fixed with runtime.hasFunction guards -> "[enginedraw] ... not found in ELF; engine draw stays off" + "[profile] sceSifCallRpc not found in profile; hook stays off", no crash; HALOGEN_PROFILE=off logs nothing, constants used
  - A4 2026-12-28: --load-save ../oracle/saves/s10:0 with the profile -> title menu driven, slot0 picked, levelName 'kelethin' f=751, HUD frame 2250 viewed (/tmp/31e_ls_2250.png) [keep]
  - A5 2026-12-28: det charcreate run 3 on the final binary (after the hasFunction change) -> 102/102 identical to baseline and runs 1-2 [det]
  - Checkpoint: `profile::addr(name, fallback)` in src/native/profile.cpp is the one lookup helper; HALOGEN_PROFILE unset searches profiles/<ELF name>.json from the cwd upward (build-render reaches the repo root), "off"/"0" disables. engine_draw, load_save, native_iop, fps_mode, draw_distance and both drawWaitFinished counters (render fplog, halogen_core) take their addresses from it; a missing entry or an address with no function (`runtime.hasFunction`, since lookupFunction returns a stub for unknown PCs) logs "not found" and keeps that hook off. A vuWaterProgram differing from 0x1c0 rewrites HALOGEN_NATIVE_VU before the first XGKICK (never fires on CoN). halogen_core now loads the profile by default for the Windows host; profile.cpp added to the halogen_core library. Evidence: boot-check build-render/runs/20261228-181453_r6-31e-profile-hooks.log (`ok 10/10`, 0 exceptions); det /tmp/frames_det_cc_31e{,_b,_c} == /tmp/vkperf_det4; load-save /tmp/run_31e_ls.log + /tmp/31e_ls_2250.png; bad profile /tmp/run_31e_bad2.log; results.tsv r6.31e.
  - [x] **31f. Data addresses in the profile (Codex).** TICKED 2026-12-28. The native layers also use fixed guest DATA addresses
    (e.g. fps_mode: fullFrameMode 0x4843e4, engineDisable30fps 0x48441c, switch counters; draw_distance: the frustum
    planes; load_save: browserSlot 0x486c48, sortedDir 0x7f7d40; the `$gp` value 0x4879f0). Signatures cannot find
    data, so derive each from code: for every such address, record an anchor function (already in the profile) and
    the instruction offset whose `lui/addiu/lw/sw` or `$gp`-relative operand yields it, have `sigdb.py profile`
    resolve them by decoding that instruction, and use them through the same `profile::addr` helper. List every
    remaining hard-coded guest address in `src/native/` and `src/*.cpp` in `docs/engine-signatures.md` with its
    status. **Gate:** profile `ok` for all entries on CoN; det charcreate identical; Kelethin save loads; a grep
    shows no unlisted guest address constants left in those files.
    - A1 2026-12-28: reference scan of CoN -> every data address except switchTo30Counter/titleMenu/levelName/debugByte is a gp-relative lw/sw or an absolute lui/addiu pair inside an anchor function (/tmp/r6_31f_refs*.txt) [offline]
    - A2 2026-12-28: sigdb.py profile decodes the anchor instruction (gp form: target _gp + sx16(imm); abs form: lui+addiu/ori) + symtab _gp/_end; new anchors engineSetVideoMode/worldSetFrustum (unique); CoN self-check: 9/9 hooks, 11/11 data, 2/2 symbols [offline]
    - A3/A5 2026-12-28: det charcreate x2 with the profile in use -> 102/102 byte-identical each to the other and to the pre-change baseline /tmp/vkperf_det4 [det]
    - A4 2026-12-28: boot-check -> clean, `[profile] ok 23/23` (first run printed ok 2/2: report loop took sizeof through a pointer; fixed)
    - A6 2026-12-28: --load-save s10:0 -> title menu via profile menuNm/menu, slot0 picked via browserSlot/sortedDir, kelethin f=745, frame 2250 viewed (/tmp/31f_ls_2250.png)
    - Checkpoint: 13 data entries (11 decoded + _gp/_end symbols) in profiles/SLUS_205.65.json; `profile::addrOr(name, fallback)` in src/native/profile.cpp keeps the constant when no profile is loaded; fps_mode (5), draw_distance (frustumPlanes), load_save (5) and start_skip_init (_gp/_end) resolve at install; fplog/core pc counters compare against the installed address. Constants kept with reasons and the full per-file inventory: docs/engine-signatures.md "Guest data addresses in the profile". Evidence: results.tsv r6.31f A1-A6; boot logs build-render/runs/20261228-1945*.log.
- [x] **36. One-command regression suite (Codex).** TICKED 2026-12-28. Write `tools/regress.sh` that builds halogen-render and
  runs, in parallel where safe, and prints one PASS/FAIL table: det charcreate (overrides vs generated, as
  `tools/grind_det_check.sh`); `halogen-grind-replay --all oracle/traces`; `--load-save` smoke for s10:0, s04:1,
  s10:3 and s12:0 in fast config (60 s each, pass = engine fps > 0 at the end, no freeze longer than 10 s in the
  fplog lines, `[profile] ok` present); `tools/sigdb.py selftest`; and a wall-clock budget (target < 20 min).
  Log each run's numbers (efps, busy ms) as one results.tsv row. **Gate:** two consecutive runs on current main
  both PASS, and a deliberately broken build (e.g. HALOGEN_PROFILE pointing at a bad profile) FAILs the right row.
  - A1 2026-12-28: suite written; first run -> det PASS 336/336, sigdb 7/7, 4 smokes PASS but efps 4.5-9.6 /
    busy 140-207 ms (4-way parallel inflates ~3x; solo s10:0 tail efps ~30, busy 28 ms) -> smokes made serial;
    replay FAIL 712/783: --all shares one PS2Runtime, and charged-cycle/timer scheduler state makes
    eeCheckpointDue() end loops mid-call, poisoning every later trace (proved by bisect: prefix up to
    0x2ddf20 alone flips worldCanPass 0x176e88 fail; all 10 sampled fails PASS solo). Fixed in tools/grind_replay.cpp:
    fresh PS2Runtime per trace -> 776/776 pass in 7 s. Remaining 7 FAILs are header-only traces (clobbered by
    later re-recording batches; grind.cpp now refuses to truncate non-empty traces, HALOGEN_TRACE_OVERWRITE=1 to
    re-record) -> --all now reports them as loud SKIPs and rc reflects real failures only (rule 6 workaround: the
    7 overrides lumpInitNames/creatureMsgMoveCollision/netClearContact/strcpyUShort/gameIlog2/memInit/gameBacktrace
    have no replay coverage until re-traced; PARKING). results-row writer crashed on empty grep -c (fixed). [FAIL 7/8]
  - A2 2026-12-28: serial smokes + fixed row writer -> 7/8: det/replay/sigdb PASS (776/776+7 SKIP), smokes PASS
    except s04:1 "gap 10.1s" at t=10-20 (level load): ef advanced 524->890 across it, so the engine never
    stopped - the gap criterion now requires <30 engine frames across a >10s gap to count as a freeze
    (a real hang shows frozen ef). Smoke numbers are load-phase (60s window): efps 5-7, busy 123-175ms even
    solo; machine is shared, so treat them as reference, not gate. [FAIL 7/8]
  - A3 2026-12-28: fault injection HALOGEN_PROFILE=/tmp/badprofile_r6_36.json (drawAddToList=0x12345), full
    suite -> det/replay/sigdb PASS (profile-independent), all four smoke rows FAIL(profile) on "22/23 ok,
    1 problem(s)" + "[profile] mismatch drawAddToList", exit 1: the right rows fail. [FAIL as designed]
  - A4 2026-12-28: clean run 1 with the freeze criterion fixed -> 8/8 PASS, wall 744 s, exit 0
    (build-render/runs/regress/20261228-220214_r6-36-A4).
  - A5 2026-12-28: clean run 2 -> 8/8 PASS, wall 755 s, exit 0 (build-render/runs/regress/20261228-221440_r6-36-A5).
    Gate met: two consecutive PASS runs on current main + A3's bad profile FAILs exactly the four smoke rows.
  - Checkpoint: `tools/regress.sh [LABEL] [--only det,replay,sigdb,smoke]` builds halogen-render +
    halogen-grind-replay (ccache /tmp fallback), runs det check + `halogen-grind-replay --all` + sigdb
    selftest in parallel, then four 60 s `--load-save` smokes serially (parallel inflates busy ~3x), prints
    one table and appends a results.tsv row. Replay fixes that made the suite pass: fresh PS2Runtime per
    trace in --all (shared scheduler state made eeCheckpointDue end loops mid-call and poisoned later
    traces: 712/783 -> 776/776), empty traces reported as loud SKIPs (7 overrides lack coverage until
    re-traced, PARKING), and grind.cpp no longer truncates non-empty traces on re-record. Smoke pass =
    `[profile] ok`, tail-15s efps > 0, and no >10 s gap with <30 engine frames across it. Evidence: A4/A5
    rows in results.tsv; logs above; bad-profile fixture /tmp/badprofile_r6_36.json.
- [x] **36b. Windows smoke in the regression suite (Codex).** TICKED 2026-12-28. Add `--win` to `tools/regress.sh`: build the Windows
  host (`ninja -C build-winhost2 halogen-windows-host`), copy it to the desktop with the launchers
  (`make winhost-deploy WINHOST_BUILD=build-winhost2` or the same copy), and run `winbridge run-host --load-save
  /home/j/git/halogen/oracle/saves/s10:0 --frames 2900-2901 --env HALOGEN_HOSTCLOCK=1 --env
  HALOGEN_ENGINE_DRAW=replace --env HALOGEN_GPU_DRAW=1 --env HALOGEN_FPLOG=1 --max-seconds 200 --out DIR` and the
  same for s04:1 (--frames 2600-2601). Pass = both frame_N_G.png and frame_N_H.png exist, engine fps > 0 at the end,
  and the G picture is not blank (more than 20% of pixels differ from the clear colour). Rows in the PASS/FAIL table.
  **Gate:** two PASS runs on current main; a run with `--env HALOGEN_GPU_DRAW=0` FAILs the G row.
  - A1 2026-12-28 (results.tsv row A2; rows A1/A3 were harness bugs, not attempts): `--win` implemented in tools/regress.sh (ninja build-winhost2 + winhost-deploy, two winbridge run-host smokes, pass = rc 0 + frame_N_G/H.png + tail efps>0 + G >20% off modal colour) -> suite --only win -> s10:0 PASS (efps 21.12, gmode-diff 82.9%, present 2902 @140 s); s04:1 FAIL(png): cave ran gs_wait 58-75% and reached only presents=2464 at the --max-seconds 200 cap, never presented 2600 [FAIL 1/2]
  - Probe fix (not an attempt): s04:1 cave needs more than the queue's --max-seconds 200 (A1 hit the cap at presents=2464; a manual run at 300 reached 2602 @ ~180 s host time, efps 5.2 tail, gs_wait 90% -> item 28's cave weight); caps now s10:0/s04:1 = 300 s. /mnt/c is a read-only 9p mount in this sandbox, so winhost-deploy cannot copy; fallback continues when the deployed exe is byte-identical OR no source file is newer than the fresh build (rule 6 workaround; another lane redeployed a same-tree exe at 23:08).
  - A2 2026-12-28 (tsv A4): suite --only win -> PASS 3/3: s10:0 efps 60.0 gmode-diff 82.9%, s04:1 efps 28.99 gmode-diff 99.4%, wall 715 s [PASS] (results.tsv A4, logs build-render/runs/regress/20261228-231515_r6-36b-A2)
  - A3 2026-12-28 (tsv A5): fault injection REGRESS_WIN_GPU_DRAW=0 --only win -> both win rows FAIL(png): s04:1 kept frame_N_H.png but lost frame_N_G.png (exactly the G row failing, as the gate wants); s10:0 missed present 2900 within 200 s under machine contention -> cap raised to 300 (results.tsv A3, logs .../20261228-232717_r6-36b-A3-badgpu)
  - Probe fix (tsv A6/A7, not attempts): two runs died rc=2 "Text file busy" on the s04:1 launch (a concurrent session runs the same captures; the exe is also briefly held by the previous host's shutdown). regress.sh now retries a busy launch once after 30 s.
  - A4 2026-12-28 (tsv A8): suite --only win -> PASS 3/3: s10:0 efps 17.39 gmode-diff 83.2%, s04:1 efps 11.82 gmode-diff 99.6%, wall 339 s [PASS] (logs build-render/runs/regress/20261228-234855_r6-36b-A4c)
  - Checkpoint: `tools/regress.sh [LABEL] [--win | --only ...,win]` builds build-winhost2 (ninja) + winhost-deploy, then two serial `winbridge run-host` smokes (s10:0 frames 2900-2901, s04:1 frames 2600-2601, fast-config envs, --max-seconds 300 each) with one busy-retry; a win row passes on rc 0 + frame_N_G/H.png present + tail efps > 0 + G >20% off its modal colour (blank test). REGRESS_WIN_GPU_DRAW=0 injects the fault (gate: G rows FAIL, H survive - tsv A5). Deploy caveat: /mnt/c is read-only 9p here, so deploy continues when the deployed exe is byte-identical to the fresh build or no source file is newer than it; if another lane's exe genuinely diverges the row fails (rule 6 workaround, win-build.log records which case fired). Gate evidence: two PASS runs on current main (tsv A4 20261228-231515_r6-36b-A2 wall 715 s; tsv A8 20261228-234855_r6-36b-A4c wall 339 s) + the GPU_DRAW=0 fault run (tsv A5). Caveat: a concurrent session issues the same s04:1 captures; runs interleaving with it can hit Text-file-busy (now retried) or slow under contention (efps swings 5-60).
- [x] **37. Levels that do not load.** OWNER AGENTS. `--load-save oracle/saves/s02:0` (cloudt) never leaves its
  load screen: the EE runs C++ exception unwinding every frame (`_Unwind_Find_FDE`, `animMapAnimationSounds`,
  ~100 ms per frame). `--load-save oracle/saves/s09:0` (desert) hangs at engine frame 5314. Find and fix both;
  then load every slot of every card in `oracle/saves/` once and list any other failure. **Gate:** all slots
  reach play mode; det charcreate identical.
  - 2026-12-29 (agent/levels): one cause for both: the zones live on the DVD-9's layer 1, which
    `bin/disc` (7z, layer 0 only) lacks (103 files); cdDirectoryLookup logs `'cloudt.gob' not
    found` and the EE spins in animMapAnimationSounds on the never-loaded level (dispatch PCs
    0x15fdf4/0x15fef8; the `_Unwind_Find_FDE` samples were not chased, they go with it). Desert's
    "hang" is the same spin. Fix: tools/extract_layer1.py +
    the virtual disc merges `<cd root>-layer1` / `$PS2X_CD_LAYER1` (vendor 8f36851). End-of-game
    saves (level `gameComplete`) are refused like the game's browser does. Result: 26/26 loadable
    slots reach play mode, 60 efps (table: game-knowledge.md section 5). `[load-save] play mode`
    log + tools/all_slots.sh. pc=$ra audit: live stubs/overrides all return; the 6 dead
    applyHeadlessStubs noops fixed too. Det charcreate 102/102 identical to /tmp/vkperf_det4 with
    and without layer 1. WAITS ON OWNER: `python3 tools/extract_layer1.py "bin/Champions of Norrath
    (USA).iso" bin/disc-layer1` in the main tree (game data; agents may not write there).
  - A1 2026-12-30 (Codex, supervised): the WAITS ON OWNER extraction is already in place and complete:
    bin/disc-layer1 has 530/530 files with sizes matching the ISO layer-1 list (created Dec 29 00:04), and
    vendor 8f36851 is in the main vendor HEAD, so the auto <cd root>-layer1 merge needs no env -> cloudt s02:0
    "to level cloudt" + play mode v=1430, 60 efps busy 5.2 ms (/tmp/r6_37/cloudt_s020.log). tsv r6.37 A1
  - A2 2026-12-30: all_slots.sh sweep on this tree (120 s x5) -> 26/26 loadable slots reach play mode,
    s01:1/s06:0/s08:0 refused gameComplete as the browser does, zones == the agent/levels table; a cloudt
    frame viewed: sky platform, HUD, playable character (/tmp/r6_37/all_slots_table.txt, cloudt_mid.png).
    tsv r6.37 A2
  - A3 2026-12-30: det charcreate canonical (4800-4850) with layer-1 present -> 102/102 frame hashes identical
    to the r6-39c same-tree baseline (/tmp/r6_37/md5_det.txt). tsv r6.37 A3
  - Checkpoint: TICKED 2026-12-30 (Codex, supervised). Gate on the main tree: all slots reach play mode
    (29-row table) + det charcreate identical; layer 1 = bin/disc-layer1 (530 files, 3.8 GiB) auto-merged by
    vendor 8f36851 (<cd root>-layer1 / $PS2X_CD_LAYER1). No owner action remains on this item.
  - Session note 2026-12-30 03:57 (Codex, supervised): queue state at tick time - open items 30/31/34 each carry
    a WAITS ON OWNER line (owner decisions pending), 32 WAITS ON OWNER (sibling-game disc), 38 PARTIAL; 40/41/42/43
    are OWNER AGENTS and the owner's vu1thread lane was actively working the perf cluster when this session started
    (novu1thread exe deployed to C:\halogen-winhost 02:49, cave/Kelethin winbridge runs to 02:51, laptop A/B in its
    native-render.md). Codex-lane items (31a-g, 36, 36b, 39a-e) are all ticked. This session took 37 because its
    blocker was a mechanical extraction any sandbox with bin/ write access can do, and the tree already had it.
- [ ] **38. Stick input in pad scripts.** OWNER AGENTS. `--pad-script` only presses buttons; in-game test
  scenes (a crowd, walking into a fight) need the analog sticks. Add `F:LX=v,LY=v` (held like buttons, 0-255,
  0x80 centre) to the pad-script grammar in halogen-render and the Windows host, docs in docs/QUEUE.md References.
  Then find a crowd: walk from a loaded save into enemies (s10:3 faydark1 or a battle1 warp) and record the
  route as a fixed command. **Gate:** a documented command that reaches a fight with 8+ creatures drawn.
  - [x] **31g. Fuzzy signatures across engine forks (Codex).** Exact 12-word signatures match only ~9% of CoN in
    the Demon Stone prototype (bin/SLUS_208.04). Add to `tools/sigdb.py` a second matcher: shorter windows (6-8
    words) combined with anchors that survive forks: the referenced string literals (`lui/addiu` pairs into
    .rodata strings), call-graph neighbours (callers/callees already matched), and function size within 25%.
    Report per subsystem how many CoN functions get a unique fuzzy match in Demon Stone, and resolve the profile
    hooks there (drawAddToList, drawWaitFinished, engineFrameEnd, worldTransformFrustum, ...). Use Demon Stone's own
    DWARF names (docs/demon-stone-types.json, tools/parse-dwarf1-types.py) to score precision: a match is correct
    when the Demon Stone symbol is the `Cl*`/`VI*` counterpart. **Gate:** precision >= 90% on the scored subset,
    and the CoN self-scan still exact.
  - A1 2026-12-29: fork diffs are mostly address immediates -> fixed mask_word (lui immediates were NEVER masked:
    rs==0x1F test, should be rs==0) + pair low-half masking; table regenerated (12w unique 83.4->81.7%); fuzzy W6 on
    DS -> 673 matches strict 71.5% [gate FAIL]; also found `profile` searched the target's own bytes at CoN addrs
  - A2 2026-12-29: noise = sub-16B stubs (5% precise) + bare single-candidate window matches -> W8 default, min-size
    16 in both stages -> 475 unique matches strict 95.2% [gate PASS]; scan --self 10603/10603 rc=0; selftest 7/7;
    CoN profile JSON byte-identical (tsv r6.31g A1-A2)
  - A3 2026-12-29: hooks resolvable on DS with anchors -> profile 0/9 hooks with honest CoN sigs; engine hooks have
    0 hits even at 4 words; 0 hook names in the DS symtab -> negative result: this prototype's engine shares no
    instruction sequence with CoN; resolution needs a real sibling game (item 32)
  - Checkpoint: `tools/sigdb.py fuzzy TARGET [--words 8] [--min-size 16] [--out F.tsv]`: stage 1 exact-12, stage 2
    8-word windows restricted to function entries within 25% size, anchors = referenced string literals + matched
    call-graph neighbours; precision scored against the target's mangled names (VI*/Cl* counterpart rule). DS:
    475 matches (405 exact / 28 anchor / 42 window), strict 95.2%; Sony SDK 252, newlib 70, DMA/GIF 44, C++ Runtime
    25; engine/game subsystems ~0 (see A3). Method + numbers: docs/engine-signatures.md "Fuzzy matching" section.
    TICKED 2026-12-29. Suggested owner follow-up: rerun on a Return to Arms / Justice League Heroes disc (item 32),
    where the engine fork should be far closer than this licensed preview build.
  - 2026-12-29 (agent/crowd): PARTIAL. Stick grammar done (References "Pad scripts"). HALOGEN_FPLOG now prints
    `creatures=avg/max`: Creature::draw (0x109808) calls per engine frame; corpses count too. Crowd command:
    ```
    cd build-render && HALOGEN_HOSTCLOCK=1 HALOGEN_ENGINE_DRAW=replace HALOGEN_GS_NORASTER=1 HALOGEN_FPLOG=1 \
      HALOGEN_FPS_MODE=60 timeout 150 ./halogen-render ../bin/disc/SLUS_205.65 --max-calls 8000000000 \
      --load-save ../oracle/saves/s10:3
    ```
    From vb ~2700: 11-13 creature draws per frame at the faydark1 save point (8 runs, all 11+). They are goblin
    corpses from the saved fight plus camp NPCs (raster run picture /tmp/vk_out/crowd_s103_3200.png); nothing
    attacks, so this is a crowd, not a fight. Walking N/E/S/W/SW with the stick (+CROSS taps) leaves the corpses:
    1-8. s11:0: 9-11, corpses too; s12:2: 7; battle1 (s04:1, `--warp 5000:battle1`, 70 s walking north): 1.
    Cost (2 runs): busy 6.5-7.4 ms per engine frame, 60 efps, FPS_MODE=60 or auto: fits 16.7 ms twice over.
    EE perf, 40 s: enginedraw::emit 15.5%, memmove 5.3%, skinning boneXform 4.7%, GS vertexKick/packed 5%,
    HUD 0x3ce0 3.4%, scheduler 2.8%, VIF1 1.7%; game code small (modelDrawShadow 1.3%). With the CPU GS
    rasteriser (no NORASTER) the same view costs 120-140 ms per frame and 50 ms once the corpses leave view.
    Tried once: `--poke '2500:*40db70+10=00409c45000016c40000dcc2'` (x 5000, y -600, z -110, beside MSpawn
    245-254, goblins vs wood elves): the player moves (count 1, sometimes 0: maybe below the ground), no spawn.
    NEXT LEAD: live enemies: --poke the player (game-knowledge.md 4) next to an unvisited faydark1 MSpawn group
    (`gob_reader.py objects FAYDARK1.GOB --type MSpawn`), or a card saved before a fight.
- [x] **39a. x86 intrinsics audit for an ARM64 (Apple Silicon) build (Codex).** List every x86-specific construct the
  build uses: SSE/SSE2/SSSE3/SSE4 intrinsics (`_mm_*`), `<immintrin.h>`/`<xmmintrin.h>`/`<emmintrin.h>` includes,
  inline asm (x87 control word, MXCSR in `ps2_round.h` and friends), `__cpuid`, `_mm_getcsr/_mm_setcsr` (FTZ/DAZ),
  and any `#ifdef _WIN32`/`__x86_64__` paths, across vendor/PS2Recomp (runtime, recompiler emitter and the macros
  the generated code uses), src/, hosts/ and the generated code under output/champions-of-norrath-stable (count
  only, no copying). For each: file, count, and whether `sse2neon.h` (github.com/DLTcollab/sse2neon, MIT) covers
  it exactly, approximately (note rounding/denormal/NaN differences that could break byte-exact determinism) or not
  at all. Write `docs/port-arm64.md` with the table and a proposed plan (sse2neon shim vs native NEON paths;
  rounding-mode control on ARM via FPCR). **Gate:** the table covers every hit of a grep for `_mm_|__asm|asm(|
  __cpuid|immintrin|xmmintrin|emmintrin|tmmintrin|smmintrin` outside build dirs, with counts that add up.
  - A1 2026-12-29: audit the x86 surface -> tools/arm64_audit.py scan + sse2neon v1.9.1 (the tag vendor pins) name check -> docs/port-arm64.md: all 105 scoped intrinsics (+15 Granite names) covered; blockers found, see checkpoint
  - Checkpoint: TICKED 2026-12-29. docs/port-arm64.md meets the gate: whole-repo grep reconciled to 13,134 lines (scoped 3,602 in 293 files + unbuilt output/* copies 12,166 + prose/tool residuals 13; command and exclusions in its section 9). Findings: vendor already ships an sse2neon v1.9.1 ARM path but halogen's root CMake adds ps2xIOP/ps2xRuntime directly, bypassing it (blocker 1); src/native/vu_world.cpp:14 includes <smmintrin.h> unguarded (blocker 2); _MSC_VER is tested before USE_SSE2NEON (Windows-ARM64 MSVC only). Generated code needs no regeneration; asm is ps2_round.h-only with a portable fallback; no __cpuid/CSR/FTZ use; Granite is arch-guarded and portable as-is. Plan + on-device verification ladder in sections 6/8. Data regenerates with tools/arm64_audit.py (new). No scored gate: results.tsv untouched.
- [x] **39b. llvm-mingw build of the Windows host (Codex).** The laptop profile spends ~4.5% of EE time in
  `__emutls_get_address`/`pthread_getspecific` (gcc-mingw emulates `thread_local`) and ~10% in msvcrt.dll. llvm-mingw
  (clang, native TLS, UCRT) is unpacked at `~/opt/llvm-mingw-20261215-ucrt-ubuntu-22.04-x86_64` (no download needed).
  Add a CMake toolchain file `cmake/toolchain-llvm-mingw.cmake` and make targets `winhost-llvm-configure` /
  `winhost-llvm-build` building into `build-winhost-llvm` with the same flags as the gcc build (`-O1 -fwrapv
  -fno-strict-aliasing` for generated code, as `HALOGEN_RECOMP_OPT`). Fix only what clang rejects; guard each fix so
  the gcc-mingw and Linux builds are unchanged. Do not change the default build or the deployed exe. **Gate:**
  `build-winhost-llvm/halogen-windows-host.exe` links, needs no DLL beyond what the gcc exe ships (list `objdump -p`
  DLL imports for both), `x86_64-w64-mingw32-nm` on it shows no `__emutls_get_address`, and the gcc build plus Linux
  det (`tools/regress.sh` without --win) still pass. Timing on Windows is the owner agents' job afterwards.
  - A1 2026-12-29: cmake/toolchain-llvm-mingw.cmake (clang 23.1.8 UCRT from ~/opt, full -static) + Makefile
    winhost-llvm-{configure,build} -> build-winhost-llvm linked first try, 519/519, zero clang rejections
    (generated code keeps -O1 -fwrapv -fno-strict-aliasing via HALOGEN_RECOMP_OPT). Gate checks:
    llvm-mingw nm shows 0 __emutls_get_address / 0 pthread_getspecific (gcc exe build-win has 1 emutls);
    objdump -p imports = SDL2.dll + KERNEL32/USER32/SHELL32/GDI32/WINMM + UCRT api-ms-win-crt-* sets
    (gcc list is the same minus api-sets, plus msvcrt.dll). The api-sets are in-box on Win10+ and are not
    shippable files, so deployment still needs only SDL2.dll; a truly static-CRT import list would need the
    msvcrt llvm-mingw variant (not unpacked here). No source changes were needed at all.
  - A2 2026-12-29: gate regression -> tools/regress.sh r6-39b (no --win) 8/8 PASS exit 0: det 336/336 frames
    identical, replay 776/776, sigdb 7/7, 4 load-save smokes PASS, wall 803 s (logs
    build-render/runs/regress/20261229-112749_r6-39b; regress appended its own results.tsv row).
  - A3 2026-12-29: gcc-build gate -> build-win relinked from the current tree (ninja 408/408, exe 12:09),
    objdump -p import list unchanged (SDL2 + GDI32/KERNEL32/msvcrt/SHELL32/USER32/WINMM), emutls still 1
    there. A from-scratch dir (build-win-gcccheck, same flags) compiled 516/519 before the sandbox stopped
    reaping long build sessions mid-archive; not a source failure (inputs untouched by this item). Scratch
    dir left in place (rm -rf rejected in sandbox), 198 MB, safe to delete.
  - Checkpoint: TICKED 2026-12-29. cmake/toolchain-llvm-mingw.cmake + make winhost-llvm-{configure,build}
    build halogen-windows-host.exe into build-winhost-llvm with zero source changes (clang 23.1.8 accepted
    everything; generated code keeps -O1 -fwrapv -fno-strict-aliasing). Native TLS confirmed: 0
    __emutls_get_address / 0 pthread_getspecific vs gcc's 1 emutls. Deployed DLL need unchanged (only
    SDL2.dll); the exe imports in-box UCRT api-ms-win-crt-* sets instead of msvcrt.dll (PARKING; msvcrt
    llvm-mingw variant would match literally). regress r6-39b 8/8 (det 336/336, replay 776/776, sigdb 7/7,
    4 smokes) and the gcc build-win relink both pass. Windows timing is the owner agents' job; winbridge
    run-host only runs the deployed exe, so the llvm exe was not smoke-run on Windows.
- [x] **39c. ARM64 build blockers from 39a (Codex).** Fix the two blockers in `docs/port-arm64.md`: (1) halogen's root
  CMake adds `vendor/PS2Recomp/ps2xIOP` and `ps2xRuntime` directly, bypassing the vendor CMake that fetches sse2neon
  v1.9.1, defines `USE_SSE2NEON` and sets NEON flags on aarch64: bring that wiring into halogen's root CMake for
  `CMAKE_SYSTEM_PROCESSOR` aarch64/arm64 (Apple and Linux), x86 unchanged; (2) guard the unguarded `<smmintrin.h>` in
  `src/native/vu_world.cpp` (and any other unguarded x86 include the audit lists) behind the same switch. No Mac is
  available: prove the arm64 path by configuring and compiling the runtime, IOP and `src/native` (not the generated
  code) with clang `--target=aarch64-linux-gnu` (or `arm64-apple-macos` with `-fsyntax-only` if no sysroot), and list
  what still fails. **Gate:** x86 Linux det (`tools/regress.sh` without --win) and the gcc Windows build pass unchanged;
  the arm64 compile of those targets has zero x86-intrinsic errors; remaining failures (if any) are listed in
  `docs/port-arm64.md`.
  - A1 2026-12-29: both blockers fixed -> offline compile proof, aarch64-w64-mingw32 clang (no aarch64-linux sysroot here) -> 93/93 sources (53 ps2xRuntime src/lib incl. Kernel, 27 ps2_iop, 13 src/native) compile with zero errors; control: vu_world.cpp without USE_SSE2NEON still hits the smmintrin error
  - A2 2026-12-29: x86 gate regress r6-39c (det,replay,sigdb,smoke) -> 8/8 PASS wall 710s (det 336/336, replay 776/776, sigdb 7/7; tsv row appended by regress); gcc Windows build-win re-configured + relinked OK, no sse2neon touched on x86
  - Checkpoint: TICKED 2026-12-29. Blocker 1: root CMakeLists.txt now reproduces the vendor ARM block (FetchContent sse2neon v1.9.1 shallow, include dir, USE_SSE2NEON, -march=armv8-a+fp+simd +crypto/crc when supported; Apple/MSVC use defaults) guarded on CMAKE_SYSTEM_PROCESSOR arm64/aarch64, so x86 is byte-identical (regress build + winhost reconfigure confirm). Blocker 2: vu_world.cpp include switched to USE_SSE2NEON ? "sse2neon.h" : <smmintrin.h>; audit lists no other unguarded x86 include in halogen trees. Proof detail, controls and the remaining-failures list (generated code not compiled here by design; _WIN32 target exercises Windows paths only; no aarch64-linux-gnu sysroot on this machine so target was aarch64-w64-mingw32 from llvm-mingw) in docs/port-arm64.md section 10. Not scored: gate is regress/build/compile, results.tsv only has regress's own row.
- [ ] **40. Locked 60 on the laptop.** OWNER AGENTS. Walking (pad-script loop, `HALOGEN_FPLOG=1,gpulive`,
  FPS_MODE=60, DRAW_DISTANCE=ps2) the laptop averages 53-58 efps with dips to 42-48 in Kelethin and ~32 in the cave
  (15-22 ms busy). Leads from the sampler: (a) cave water strips are expanded to triangle lists on the EE in
  `enginedraw::gpuFx` (~7.5 MB of vertices per frame): keep strips and expand on the host thread in gpuTake
  (changes the GpuFrame/.gpf contract); (b) the HUD VU1 program run3ce0Hud, ~1.3 ms/frame in the cave: the same
  register-held step as water 0x1c0; (c) `enginedraw::emit` per-vertex lighting, ~12% in Kelethin. (d) per-draw
  cache lookups use `std::unordered_map` (node-based buckets, a pointer chase into cold memory per lookup; Carruth,
  CppCon 2014): move the texture and mesh caches to a flat open-addressing table. Profile the dip
  frames (worst 1%), not averages. **Gate:** minimum efps 60 over a 10-minute walk in Kelethin and the cave on the
  laptop, regress --win 10/10.
  - PARTIAL 2026-12-30 (agent/lap60, PROVISIONAL): dips were texture decode bursts (EE in captureGpu's sync for
    30-95 ms, 40-110 decodes: ~17 overlapping crops of the 1024 atlas per change, a third duplicates). Fixes:
    merged crops + source-block key + templated/threaded decode, capture resolved on the tap worker (finishGpu),
    water strips expanded off the EE (40a), SSE run3ce0Hud (40b), host frame freed off the EE; sampler gained
    slow-frame buckets (sself/sincl). Laptop walk efps mean/min per 5 s: Kelethin 55.6/44.4 -> 10 min 59.91/59.20;
    cave 50.0/36.3 -> 10 min 59.29/48.1 (two windows 48-54 at a texture/streaming burst near ef 22000: 100 ->
    1500 images, EE frames of 40 ms with no GS/decode work). regress --win 10/10; host pps (presents) is now the
    next laptop limit in the cave (52-53 vs main's 55 at efps 59 vs 51). 40(c) emit not done (7% of cave busy).
    Details: docs/native-render.md "Laptop dips".
- [x] **41. M1 extras: blob shadows and movie audio.** OWNER AGENTS. (a) Character blob shadows are missing in the
  enhanced picture (present in the original): draw them. (b) PSS movies play silent (IOP 0x80E0 / the movie audio
  stream): route it to the native mixer. **Gate:** shadows match the original picture in crops; the intro movie has
  sound; regress --win 10/10.
  - 2026-12-30 (agent/m1extras): (a) modelDrawShadow draws blob sprites into a 128x128 CT16 target, then a
    subtractive STQ quad (ALPHA 0xa1) samples it onto the floor; the tap dropped the quad and classify skipped
    both. Now captured (`Frame::scratch*`) and drawn: targets into an atlas before the main pass, quads after
    the skinned draws (`HALOGEN_GPU_DRAW_SHADOWS=0` off). Crops off | on | H: /tmp/m1extras/shadow_s10_2901_off_on_H.png,
    /tmp/m1extras/shadow_s04_2601_off_on_H.png. (b) Stale premise: CoN has no PSS movies (0x80E0/0x8100 never
    called); the intro is a .cut cutscene and its track (stream 0, vb 4195) and dialogue (stream 2, vb 4599)
    already play through HELLO (native-iop.md "Cutscene audio", /tmp/m1extras/intro_cutscene_vb4000_4800.wav).
    Regress: build-render/runs/regress/20261230-015840_m1extras 9/10 (win-s04:1 hit the 300 s cap: the Windows
    GPU was stalling for every lane then, other lanes' cave runs 186-277 s vs 87 s the day before); win-only
    rerun 20261230-022206_m1extras-win2 3/3 (cave 22.2 efps). Det 336/336 identical.
- [x] **39d. EE sampler on Linux (Codex).** Port the stack sampler in `hosts/windows/ee_sampler.cpp` (HALOGEN_FPLOG
  token `samp`) to the Linux headless/render build (signal-based or ptrace-free `pthread_kill` + `ucontext`, with
  libunwind or frame-pointer unwinding), same report format so `tools/ee_samp_sym.py` works (adapt it for ELF).
  **Gate:** a `--load-save oracle/saves/s10:0` run of halogen-render with `HALOGEN_FPLOG=samp` prints the report and
  the symbolized top 20 is plausible (game code, VU, GS); det unchanged.
  - A1 2026-12-30: port design probe -> /tmp pthread_kill(SIGRTMIN)+ucontext test: handler-side
    _Unwind_Backtrace gives leaf->callers once the two trampoline frames are skipped, RAX==-4 marks
    blocked-in-wait samples. libunwind is unusable here (libunwind.so.8 exports only unw_backtrace,
    no headers); per-thread SIGEV_THREAD_ID timer signals never fire in this sandbox (PARKING), so
    the Windows SuspendThread design maps to a pthread_kill sampler thread.
  - A2 2026-12-30: src/native/ee_sampler.cpp + main_headless_render wiring + ELF mode for
    tools/ee_samp_sym.py -> smokes printed 18462/18474 samples with correct exe names. Two report
    flaws found and fixed: size-aware readelf attribution (top libc self was misnamed
    [__nptl_death_event]; it is an internal futex path) and a zero-IP frame filter (a 8000...0 key
    showed at incl 100%).
  - A3 2026-12-30: gate run (load-save s10:0, delay 45 s) -> samples=0. Temporary /proc dbg
    counters showed the EE thread exits at t~17 s: guest jumps to missing target 0x19c, halogen's
    MissingFunctionPolicy::Stop ends the scheduler, and pthread_kill on the gone-but-unjoined
    thread keeps returning 0. Reproduces without the sampler (repro7) and not on plain boot
    (repro5: EE alive 45 s+, 19434 samples); PARKING'd. Sampler hardened: a 1 Hz /proc liveness
    check stops it with "[eesamp] EE thread N exited" instead of sampling a zombie forever.
  - A4 2026-12-30: gate reruns (load-save s10:0, delay 5 s, 60 s) x2 -> samples=5668/5666
    busy=4205/4269, exit note at t=18 s both times; symbolized top 20 plausible in both
    (/tmp/r6_39d/gate2.log gate3.log: GSCpuBackend::SampleTextureAxes self ~6-7%,
    engineFrameEnd/doSuperSample/sceDmaSend incl ~36%, vuworld::* VU entries; libs honest as
    libc.so.6+0x...). regress r6-39d (--only det,replay,sigdb) 4/4 PASS: det 336/336
    identical, replay 776/776, sigdb 7/7 (build-render/runs/regress/20261230-020841_r6-39d).
  - Checkpoint: TICKED 2026-12-30. src/native/ee_sampler.cpp (pthread_kill SIGRTMIN at ~1 ms on
    the EE thread, sigaltstack handler, libgcc _Unwind_Backtrace with the two-frame trampoline
    skip, sampler-thread aggregation, Windows-parity [eesamp] report; blocked = library leaf +
    RAX==-EINTR counts in samples/self/incl only) wired into main_headless_render (attach in
    dispatchThread, report after join and in signalHandler) + ELF/PE modes for ee_samp_sym.py.
    Gate evidence: /tmp/r6_39d/gate2.log gate3.log (load-save s10:0, delay 5 s: 5668/5666 samples,
    plausible symbolized top 20) and regress r6-39d det 336/336. The load-save run's EE thread
    exits at t~18 s (missing-target 0x19c + Stop policy, PARKING); the sampler detects that via a
    1 Hz /proc check and stops with a note instead of sampling a zombie. tools/hot_order.py
    (39e) consumes the same logs.
- [ ] **42. Guest time steps (Ladavac's "heartbeat").** OWNER AGENTS. With `HALOGEN_HOSTCLOCK=1` the game's timers
  follow the host clock, which jitters; the engine measures its own frame time (and picks the 30/60 mode in
  `engineFrameEnd` 0x190a48 from it), so even with even presents (fxflare) the per-frame animation step may wobble,
  which reads as shaking (Croteam, GDC 2018 "The Elusive Frame Timing"; notes in ~/notes/research/talks/). Log the
  engine's per-frame time step and mode decision next to present timestamps over a walk; if the step varies while
  presents are even, advance guest time in exact display-locked quanta (one 60 Hz step per presented engine frame,
  re-synced only on a real overrun). **Gate:** per-frame step sd near 0 on the laptop walk at 60 with presents even;
  no mode flips in Kelethin at 60; det unchanged; regress --win 10/10.
  - A1 2026-12-30: the engine step is wall-clock dependent -> FPLOG `tstep` on laptop/Linux walks and the
    intro cutscene -> no: n = 1 AI tick per frame at 60 (sd 0), 2 in 30 mode; integer, from no wall delta
    (native-render.md "Guest time steps"). What varies is display time per tick (overruns, late host passes).
  - PARTIAL: step constancy answered (sd 0 in every run, 0 flips at 60); "presents even" not re-measured: a
    foreign halogen-windows-host.exe (started 9:28, ~1.8 cores) loaded the laptop, EE busy 18-20 ms.
    PROVISIONAL: guest time quanta would change nothing because the step is an integer tick count.
    NEXT LEAD: the shaking is per-field picture (60 mode field offsets, SCANMSK; agent/hudgauge) or held
    frames from overruns; auto 30->60 needs busy < 16.96 ms, so on a slow laptop auto holds 30.
- [ ] **43. Profile-guided build of the recompiled code.** OWNER AGENTS. Instrument the Windows host (gcc
  `-fprofile-generate`, or clang `-fprofile-instr-generate` with llvm-mingw), run the Kelethin and cave walks
  (`HALOGEN_FPLOG=1,gpulive`, the pad-script loop) on the laptop, rebuild with the profile (generated code and
  src/native). Keep the profile data out of git (game-derived); add make targets to regenerate it. **Gate:** laptop
  walk A/B against the plain build, back to back: busy ms and min efps better in both scenes; det and regress --win
  10/10 on the PGO build.
  - PARKED 2026-12-31 (owner): laptop A/B vs current main showed no gain (busy 11.2-13.0 vs 11.5-11.8 ms, base
    moved 1.5 ms); releases must use llvm-mingw (item 47), so a gcc PGO win would not ship. Redo on llvm-mingw if wanted.
- [x] **39e. Hot-function link order (Codex).** The exe is ~155 MB of recompiled code; instruction-cache and iTLB
  - PARTIAL + PROVISIONAL 2026-12-30 (agent/pgo): gcc mingw PGO (`make winhost-pgo-gen winhost-pgo-train
    winhost-pgo`, see AGENTS). Profile lap2 (present-keyed training), laptop ABBA vs main 05:54: busy Kelethin
    13.15/12.37 vs 13.55/13.70 ms, cave 12.21/12.14 vs 13.04/12.97; min efps cave 53.8/55.3 vs 55.0/54.6, Kelethin
    43.9/42.6 vs 55.6/55.7: the training walk had not reached that area (instrumented EE ~18 efps), so its GS-feed
    blocks were size-optimized. Retrained engine-keyed (lap3): Kelethin vs main 17:39, busy 11.93 vs 12.74, min
    56.19 vs 55.78. Cave on lap3 and the second pairs still to run (owner was playing); -O2 generated code under
    PGO built (`.text.hot` 1.1 MB, exe .text 146 MB vs 165 MB at -O1) but not yet timed on the laptop.
    regress --win 10/10 on both PGO exes (det 336/336 identical).
- [x] **39e. Hot-function link order (Codex).** The exe is ~155 MB of recompiled code; instruction-cache and iTLB
  misses are likely (Meyers, code::dive 2014). Write `tools/hot_order.py`: from `[eesamp]` sampler reports
  (HALOGEN_FPLOG=samp logs, symbolized as in tools/ee_samp_sym.py) emit a symbol-ordering file, hottest inclusive
  functions first. Wire it into the llvm-mingw build (`-ffunction-sections` and lld `--symbol-ordering-file`, or
  `/ORDER`-style for lld-link) behind a make variable, default off; the gcc build unchanged. **Gate:** the ordered
  exe links, `nm -n` shows the listed functions contiguous in list order, Linux det passes. Timing on the laptop is
  the owner agents' job.
  - A1 2026-12-30: tools/hot_order.py EXE LOG [-o OUT] [--kind incl|self|bself|bincl|bcaller]:
    parses [eesamp] b?self/b?incl/bcaller lines, maps PCs to mangled exe symbols (resolution
    as in ee_samp_sym.py; bit62/63 library/vdso keys skipped, unresolved counted on stderr),
    sums pct per symbol, hottest first. gcc clone suffixes (.isra/.constprop/.part/.lto_priv/
    .cold) are stripped: those clones do not exist in the clang-built PE, so the base function
    is ordered instead. gate2.log (39d) incl -> 38 symbols (7 lib/vdso skipped, 0 unresolved).
  - A2 2026-12-30: the COFF-mode ordering flag is /order:@FILE -- the '@' is mandatory
    ("malformed /order option: '@' missing" without it; lld/COFF/Driver.cpp parseOrderFile)
    and --symbol-ordering-file is ELF-only (lld rejects it under -m i386pep). A toy link
    proved -ffunction-sections makes each function a COMDAT section that /order reorders.
    CMake: HALOGEN_SYMBOL_ORDERING cache var (default off) -> -ffunction-sections on
    recompiled_game/ps2_runtime/halogen_core, -Wl,/order:@file on halogen-windows-host, and
    LINK_DEPENDS on the order file so regenerating it relinks; the Makefile passes it only
    through winhost-llvm-configure. Linux and gcc-mingw builds unchanged. The ordered exe
    links (EXIT=0, 199,072,256 bytes): 30 of the 38 listed symbols resolve as COMDAT sections
    and form an exact contiguous prefix of .text in list order (0x140001000..0x140035830,
    CRT code right after); the 8 misses are genuinely absent from this exe (Linux-main
    std::thread invoker, two _Function_handler::_M_invoke and a DrawSprite lambda operator()
    clang inlined, static non-COMDAT anyPage, HalogenNativeVu1/vuworld::run not in the win
    build). Evidence: /tmp/r6_39e/link_ordered3.log (8 LNK4037 = exactly the misses),
    check_order.py monotonic=True, contiguous-prefix nm -n check.
  - A3 2026-12-30: Linux det regress x2 (keep decision): r6-39e PASS 336/336 identical, 439 s
    (results.tsv A30, build-render/runs/regress/20261230-024356_r6-39e); r6-39e2 PASS
    336/336 identical, 431 s (results.tsv A31, build-render/runs/regress/20261230-025120_r6-39e2).
  - Checkpoint: TICKED 2026-12-30. Gate met: ordered exe links, nm -n lists the resolved
    symbols contiguous in list order (30/38; the rest are not COMDAT sections in the PE),
    Linux det passes x2. Per profiling session: regenerate from a fresh [eesamp] log
    (python3 tools/hot_order.py build-render/halogen-render LOG --kind incl -o FILE) and build
    with make winhost-llvm-configure HALOGEN_SYMBOL_ORDERING=/abs/FILE && make
    winhost-llvm-build. Laptop timing is the owner agents' job per the item.
- [x] **44. Denormals: flush to zero like the PS2.** OWNER AGENTS. TICKED 2026-12-30 (agent/fpcold). The PS2 EE FPU and VUs have no denormals (they
  flush to zero); the 39a audit found no FTZ/DAZ setting anywhere, so host math runs IEEE denormals, up to ~30x
  slower per op (Doumler, Meeting C++ 2016). Decaying values (particle fades, easing, the native mixer's reverb and
  filter tails in src/native/snd/) are the usual spike source. First check whether the runtime's float helpers
  (ps2_runtime_macros.h, ps2_round.h, the VU float paths) already flush; then set FTZ+DAZ (MXCSR bits 15 and 6; FPCR
  FZ on ARM64) on the EE thread, the VU1 worker and the audio thread at start. **Gate:** det and replay still pass
  (or any hash change is shown to be denormal flushing that matches PS2 semantics); laptop walk A/B, busy ms and
  min efps no worse; a count of denormal operands seen before the change, from a probe, in the report.
  - 2026-12-30 (agent/fpcold): FTZ+DAZ on by default at thread start (`ps2fpenv::threadStart`, vendor
    runtime/ps2_fpenv.h: ee, vu1, tap, texpool, host/main; FPCR.FZ on aarch64; HALOGEN_FTZ=0 or FPLOG noftz:
    IEEE). The runtime already flushed: ps2_f*/ps2_v* helpers zero exponent-0 results, VU1 interpreter and
    vu_world clamp operands and results; only the fast paths let a denormal operand count with its tiny value.
    ps2round::set keeps bits 6/15; the VU1 worker copies the EE's MXCSR. The mixer (spu2) is integer on the EE
    vblank hook; SDL's queue thread does no math.
  - Probe HALOGEN_DENORM=1 (FPLOG token denorm): DE/UE unmasked per thread, each trapping SSE op counted once,
    top PCs at exit. Only the EE thread ever traps: boot/menus 0; Linux cave still ~60 DE/s, Kelethin ~95/s;
    laptop cave walk up to 2400 DE + 1800 UE per 5 s (~14 per frame, under 1 us per frame). Sources:
    vuworld run1c0T (water 0x1c0), sv::slow, divq; evaluateAnimation (0x161df0) muls into ps2_fmul_slow.
  - Det 336/336 frames identical FTZ on vs off (runs/grind/20261230-094435_fpcold-noftz vs
    20261230-094436_regress-fpcold-ftz); regress 10/10 --win with it on (runs/regress/20261230-105916_fpcold).
    Laptop cave walk t>=60 busy ms: main 13.27/13.41, fpcold FTZ 13.94/14.07, same exe noftz 13.98 (min efps
    58.1-58.6 either way): FTZ itself is neutral; that series overlapped other lanes' laptop runs. Idle-gated
    rerun with 39e52fc rebuilt the same way: busy base 14.07/13.72, final 13.09/13.47, main 13.64; min efps
    t>=30 base 32.3/53.1, final 55.4/54.1, main 52.5. Logs /tmp/fpcold/lap/fc_*.log.
    Final build (with bignew): regress 8/8 (runs/regress/20261230-124902_fpcold-final-lin); --win 3/3 on it
    (runs/regress/20261230-145004_fpcold-final-win; full 10/10 before bignew: 20261230-105916_fpcold).
- [x] **45. Cold code pages on first use.** OWNER AGENTS. TICKED 2026-12-30 (agent/fpcold): not code pages. The exe is ~155 MB of recompiled code; the first call
  into a function never run before can fault its page in from disk on top of cold caches (Cook, CppCon 2017: rare
  paths are slow because they are cold). Test: HALOGEN_PREFAULT=1 touches every page of the exe's .text once at
  start (read one byte per 4 KB page; or VirtualLock / PrefetchVirtualMemory on Windows), then compare dips on a
  fresh walk against a second pass over the same route with and without it; report page-fault counts per frame
  (GetProcessMemoryInfo PageFaultCount delta in the FPLOG mem line). **Gate:** a measured answer: dip frames with
  faults vs without; keep the switch on if it cuts dips; pairs with 39e (hot-function order).
- [x] **46. Keep per-frame buffers' capacity.** OWNER AGENTS. TICKED 2027-01-01 (Codex, supervised). PROVISIONAL 2026-12-30 (agent/bufreuse). Item 45 found
  ~1 GB/s of fresh >= 256 KB allocations on the laptop (Windows faults each one in). Now reused: engine2d rotates three
  prim lists (close/take); the GpuFrame HUD vectors go back through reuseBuffers; drawHud's vertex run, the line-double
  scratch, halogen_core_step's present pixels and finishGpu's id list persist; the vendor Present takes the replaced
  frame's buffer back (gsPresentSpareGive/Take); the tap worker keeps batch buffers and big-op buffers in two pools
  (big: powers of two, <= 64 MB); decodes go through a kept buffer and only a new image allocates. The counting
  operator new is opt-in at build time (`-DPS2X_BIGNEW=ON`; FPLOG bignew prints "not built in" otherwise).
  - Laptop, FPS_MODE=60, t>=30, fpcold exe (same base) vs bufreuse, back to back: page faults per 5 s cave
    1.43-1.53M -> 86-128k, Kelethin 582-584k -> 48-74k, fight 286-303k -> 31-92k; bignew cave 6.6-7.0 GB/5 s ->
    0.13-0.42, Kelethin 2.9 -> 0.06-0.09, fight 1.5-1.7 -> 0.25-0.27 (left: new textures in decodeImpl, a few
    fresh big tap buffers). Host step 8-10% -> 3%. Cave busy 17.4-18.4 vs 17.4-18.7 ms, efps and min alike.
    Kelethin and the fight do not take the same route twice (HOSTCLOCK; even --pad-script-engine): runs that drew
    the same (draws ~285) match base (busy 14.88 vs 14.84-15.56, efps 59.5/55.6 vs 59.6/56.0, dt>20 158 vs
    259-395); runs that drew ~430 draws per frame were 17-18.6 ms. No same-route A/B for those yet.
  - Regress 10/10 --win (runs/regress/20261230-190046_bufreuse4); det 336/336 identical to integ9c.
  - Final code (big pool bounded by bytes, 91f90c7) passed regress but was not laptop-timed: the laptop was busy.
  - A1 2027-01-01 (Codex, supervised): final-code laptop timing. Built HEAD 09726c8 (+ the uncommitted 39l
    tree edits) in build-winhost2 (exe md5 6c95ed2ae39fe40d9135086a326d3715, staged on the laptop as
    halogen-windows-host.r46.exe) and walked cave s04:1 twice (FPS_MODE=60, HOSTCLOCK=1, ENGINE_DRAW=replace,
    GPU_DRAW=1, FPLOG=1,gpulive,bignew,ftdist, 150 s, 4-leg pad walk): pagefaults/5 s at t>=30 143,970 and
    138,898 (pre-bufreuse 1.43-1.53M; bufreuse band 86-128k), busy 14.71/15.31 ms, efps mean/min
    58.54/42.34 and 58.62/31.75. bignew counter not in this exe (PS2X_BIGNEW=OFF in build-winhost2's cache);
    a second exe with -DPS2X_BIGNEW=ON (r46b) is staged for the Kelethin + cave bignew numbers.
    Logs /tmp/r46/logs/r46_cave{1,2}.log; runner /tmp/r46/lap.sh (from /tmp/bufreuse/lap.sh).
    r46b runs (laptop idle-gated, the pgscost lane's runs waited out): Kelethin s10:0 efps 59.01/41.37,
    busy 10.48 ms, faults 72,374/5 s (band 48-74k), bignew 0.055 GB/5 s (band 0.06-0.09); cave s04:1
    efps 58.58/31.04, busy 14.88 ms, faults 141,847/5 s, bignew 0.195 GB/5 s (band 0.13-0.42).
    Logs /tmp/r46/logs/r46_kel1.log, r46_cave3.log; tsv r6.46 A1.
  - Checkpoint: TICKED 2027-01-01 (Codex, supervised). The final bufreuse code (91f90c7, in HEAD 09726c8)
    holds the effect on the laptop in both scenes: page faults per 5 s cave 139-144k and Kelethin 72k
    (pre-bufreuse 1.43-1.53M / 582-584k), bignew cave 0.195 and Kelethin 0.055 GB/5 s (bands 0.13-0.42 /
    0.06-0.09), busy 14.7-15.3 / 10.5 ms. Regress 10/10 --win and det 336/336 were already on the final
    code (runs/regress/20261230-190046_bufreuse4). The same-route Kelethin/fight busy A/B stays undone:
    HOSTCLOCK runs do not repeat a route, and the same-draw runs already matched base (busy 14.88 vs
    14.84-15.56 ms); owner may want it as a refinement, it is not needed for the buffer-reuse claim.
- [x] **39f. In-game saves persist (Codex).** TICKED 2026-12-30. With `--load-save CARD:SLOT` the host copies the card to a temp dir
  (`copyCard` in src/load_save.cpp) and the game writes there; the owner's in-game save on 2026-12-30 was only kept
  because it was copied out by hand before the game exited. Make saves persist: when the game writes a card file,
  copy the changed files to a sibling card next to the source (`<card>-saved/`, same mc0 layout; never overwrite the
  source card, which may be a test oracle) and print the path once. Same on Windows and Linux. Also make the
  windowed Windows host without --load-save keep its card in a fixed folder (e.g. next to the exe, `cards/mc0`)
  instead of a fresh temp one. **Gate:** a test that runs the copy-back on a fake temp card (changed + unchanged
  files) passes; det unchanged; README "Saves" section says where saves go.
  - A1 2026-12-30: `load_save::syncSaved(card, copy)` byte-compares every file of the temp folder and copies the
    differing ones to `<card>-saved/` (dirs created, source never written); prints the path once. Wired into
    halogen_core_step (every 2 s) + destroy (final sync; temp copy kept if the sync fails), and into
    halogen-render's loop (2 s) + after dispatchThread.join + a standalone `--sync-saves SRC TMP` mode.
    Windows host without --mc-root/--load-save now uses `<exe dir>/cards/mc0` (seeded from the empty-card
    fixture when found) instead of a fresh temp copy. README gained a "Saves" section.
  - Checkpoint: TICKED 2026-12-30. Gate evidence: tests/test_save_sync.py 3/3 (changed+new files copied,
    source digests unchanged, idempotent; runs the real binary); regress r6-39f det/replay/sigdb 4/4 PASS,
    det 336/336 identical (build-render/runs/regress/20261230-101645_r6-39f); live `--load-save ../oracle/saves/s10:0`
    100 s printed "[load-save] saves persist: ../oracle/saves/s10-saved (8/8 files)" and the folder matches the
    source layout with the source untouched. Windows-side behavior verified by -fsyntax-only under llvm-mingw
    (main.cpp, halogen_core.cpp, load_save.cpp clean); a winbridge play-through with an actual in-game save is
    still the owner's to confirm on the laptop. Env fix needed to build at all: the main checkout's vendor was
    stale (halogen-upstream-2026-12-20 @ 805792f, missing runtime/ps2_vu1_thread.h that src/ includes); detached
    it to 0a6aad6 (= integ/round7 tip, a strict descendant) - see PARKING.
- [x] **39g. Test switch: the player does not die (Codex).** TICKED 2026-12-30: The owner's fight save (oracle/saves/s14, slot 3) starts
  in a battle the player loses in 2-3 minutes. Add `HALOGEN_TEST_GODMODE=1`: each engine frame, set the player's
  current health to its maximum (find the player object and its health fields from docs/game-knowledge.md, the
  existing `--poke` notes and the HUD gauge values; use the profile/signature mechanism for addresses, as the
  other hooks do). Test-only, default off, never in launchers. **Gate:** a Linux headless run of
  `--load-save oracle/saves/s14:3` with the switch survives 6 minutes in play (health never 0, the HUD gauge stays
  full), and without it the player dies as before; det unchanged.
  - A1 2026-12-30: godmode switch implemented -> src/native/test_godmode.cpp (HUDRunFrame 0x1c3bc0 hook via
    profile::addr; player array 0x408600 stride 0x5db0, cur health float +0xac / max +0xb0;
    HALOGEN_TEST_GODMODE=1 heals cur->max every engine frame; FPLOG containing "health" = passive logger)
    -> build OK; live s14:3 probe run confirms the hook fires and reads the player
    (`[godmode] v=2607 calls=1 heals=0 p0=1217.6/1516.0`); gate still unmeasurable - the scene stalls first (A2).
  - A2 2026-12-30: what stalls s14:3 -> ruled out godmode, ENGINE_DRAW=replace, native VU1, audio/SIF RPC
    (controls stall identically); [tmp] probes (HALOGEN_STALLPROBE dumps, eewait/eepulse logs, all-elem ring
    dumps, eeiter ring) -> scheduler alive (~334 dispatch/s, eeCycle wall-locked), thread 1 pinned at pc=0x184158
    (updateTrails 0x1840c0 spin loop, yields at eeCheckpointDue), vblank IRQs keep arriving; trail ring 0x780b00
    frozen hd!=tl with zero/stale entries - producer never refills. Writer unidentified = the gap; full
    characterization + next lead in PARKING (r6.39g). ef freeze nondet 1422-1562. Logs build-render/runs/r6-39g/.
  - A3 2026-12-30: freeze mechanics from the disasm (/tmp/r6_39g_updtrails.asm, updateTrails 0x1840c0). Elem35
    ring at 0x789930 (cnt 0x789d30, fr 0x789d32, hd 0x789d34, tl 0x789d35, fl 0x789d37, th 0x789d38, entries
    0x789936+i*8). Spin = loop A: gate `beq $v0,$t5`@0x184160 -> clear cnt @0x184228; spacing `fr>=th`@0x184190
    skips an elem; hd advances +2/pass (&0x7f). With ent[hd]=0, fr=23, th=11: 23>=11 forever and t5 never
    matches, so hd wraps forever - on real hardware t5=tl=2 fires within <=64 iters (self-recovery), so the
    freeze needs BOTH a stale producer AND a clobbered t5. In guest code r13($t5) is written ONLY at 0x184120
    (`move $13,$10`, delay slot of the beq@0x18411c) and r10($t2) ONLY at 0x184114 (`lbu` tl) - always together,
    so r13==r10<=255 is guaranteed; the frozen t5=0x6eb9bc (a .bss pointer) proves re-entry into the spin without
    the move OR an external clobber of ctx->gpr[13]. No static reading explains it; A6 probes will name it.
  - A4 2026-12-30: rwatch (every guest store in [0x780000,0x790000), run a4): after early init (n~4398-4410)
    NOTHING ever writes elem35 entries/tl/th again (whole-run counts cnt=17, fr=8, hd=246544, tl=3 [pcs
    0x1829b8/0x184010/0x184070], th=1); hd stores: 246371x pc=0x184164, 5x 0x184158, 1x 0x1829bc (P_StartTrail
    init). Producer death and consumer spin are separate phenomena; why the producer stops is UNVERIFIED.
  - A5 2026-12-30: gate probe at 0x789d34 (run a5, EXIT=124 timeout): n=1 pc=0x1829bc (init, t5=0x80); n=2-12
    pc=0x1840d8 with t1==t2 incrementing 0x10->0x1a per store - NOT genuine loop A (genuine t1 reloads =th=0xb
    each pass); n=13 t2=0x1b, t1 drops to 0xb; n>=14 pc=0x184158/0x184164, hd advances, ent[hd]=0, t5 frozen at
    0x6eb9bc. Stale-pc mystery: a size=1 store to 0x789d34 can only come from the WRITE8 fast path (never
    special/slow), yet early lines show yield-point pcs - unresolved; A6 (HALOGEN_UTPROBE: scheduler utgap/utcc/
    utpre/utpost/utbad around updateTrails dispatches + caller-side utdpre/utdpost in dispatchGuestBranch;
    gate probe extended with t0/r15/insn_count/branch_pc/size/value) discriminates inter-call vs intra-call
    clobber and names the base register of the early stores.
  - A6 2026-12-30: ROOT CAUSE found. The hand-written updateTrails override (src/game/lighting.cpp) ran
    plain-branch delay slots only on taken paths; the generated code runs their side effects unconditionally.
    Six branches fixed (0x1840f8 bnez, 0x184110 beqz, 0x18411c beq, 0x18414c bnez, 0x1841a8 beq, 0x184234
    bgez). The freeze bug: on loop A's fall-through path `move $t5,$t2`@0x184120 never executed, so $t5 kept
    P_Update's caller garbage 0x6eb9bc and the gate beq $v0,$t5 @0x184160 could not fire. Fix verified (run
    a7, probes build, EXIT=124): utbad=0 (a6 hit its 400 cap), utdpre==utdpost==2000, zero th=1 pc=0x184158
    spins, utdpost r13 now set (r13=0x1 vs a6's constant 0x6eb9bc). All [tmp] probes removed afterwards:
    vendor/PS2Recomp diff empty; STALLPROBE/STALLFAST blocks gone from src/main_headless_render.cpp.
  - Side finding (not a 39g regression): s14:3 without HALOGEN_HOSTCLOCK=1 stalls at ef~851 (vb frozen 929,
    repeated dispatch PC=0x19c) WITH and WITHOUT godmode -> PARKING (r6.39g). All gates use HOSTCLOCK=1.
  - G1b 2026-12-30: gate run 1, godmode ON + HOSTCLOCK=1, 480 s timeout (EXIT=124 = survived): heals=857,
    final fplog t=476.9 vb=28610 p0=1516.0/1516.0; only 6/86 samples below max (min 1217.6 = initial load;
    transient hits >=1436.0, each healed by the next engine frame), never near 0. G2 (second keep run, same
    command): survived 480 s, heals=845, all 87 samples >=1217.6/1516.0, zero p0=0. Logs:
    build-render/runs/r6-39g/run_r6_39g_g1b.log, run_r6_39g_g2.log.
  - G3 2026-12-30: gate run without the switch (same command, no HALOGEN_TEST_GODMODE): "dies as before"
    confirmed twice over - p0 decays 1217.6 -> 0.0 between v=4497 and v=4801 (death), stays 0 through
    v=5716, the game reloads the player to 1217.6 at v=6548, and it dies again in the second life
    (p0=0.0 at v=9924); heals=0 throughout (hook installed, inert). Log: build-render/runs/r6-39g/
    run_r6_39g_g3.log.
  - DET 2026-12-30: tools/grind_det_check.sh r6-39g PASS: 336/336 frame hashes identical, overrides vs
    HALOGEN_GENERATED_ONLY=1 (build-render/runs/grind/20261230-175851_r6-39g) - the delay-slot fixes match
    generated semantics, det unchanged. Scored sanity check: halogen-score --ref display F1 on frames 4800-4850
    of the same dump: median 0.9307 p90 0.9343 (class-select screen visually matches the PCSX2 ref; range
    differs from i60b's 5000-6066 baseline); logged in results.tsv.
  - Checkpoint 2026-12-30: HALOGEN_TEST_GODMODE=1 heals player cur->max each engine frame (HUDRunFrame
    0x1c3bc0 hook, src/native/test_godmode.cpp; inert unless the env is set). Two 480 s keep runs with the
    switch never dropped below p0=1217.6/1516.0 (heals 857/845); without it p0 hits 0.0 twice and the game
    reloads (runs/r6-39g/run_r6_39g_g1b/_g2/_g3.log). The s14:3 stall that blocked the gate was a hand-written
    updateTrails bug (six plain-branch delay slots, src/game/lighting.cpp); det PASS 336/336. The no-hostclock
    ef~851 stall is unrelated and parked.
  - 2026-12-30 (agent/fpcold): page faults on the FPLOG mem line (`pagefaults=N (+5 s delta)`), per engine frame
    with token ftdist (`ftslow pf=`, `ftpf` line: dips = dt > 20 ms, bursts = 64+ faults); HALOGEN_PREFAULT=1
    reads one byte per 4 KB of the exe's code sections (PrefetchVirtualMemory first), default off.
  - Laptop, cave loop walked twice, 2 runs each: ~1.53M faults per 5 s (~5000 per frame) in both passes with or
    without prefault; code faults are ~33k once (prefault: 132 MB, 204 ms cold / 54 ms warm, +32,940 faults).
    Slow frames carry 5.2-7.1k faults vs ~5.0k others; prefault did not cut them (pass-1 dips 179/130 off,
    233/131 on). Kept off. Linux shows ~0 faults per 5 s in play.
  - The faults are data: FPLOG token bignew counts operator new >= 256 KB: ~1 GB/s on the laptop cave walk.
    Top sites over 100 s: engine2d close 20 GB, gpudraw::drawHud 19 GB, engine2d classify 8 GB / record 7 GB,
    present copies (lineDoubleField, PresentFromLocalMemory, copyLatchedHostPresentationFrame) 5.8 GB each,
    enginetex append/decode 5 GB. Windows hands each one fresh VirtualAlloc pages; glibc reuses them.
    NEXT LEAD: keep those buffers' capacity across frames (owner to queue).
- [x] **39h. Regress check: original vs enhanced frames in the fight and boss scenes (Codex).** The owner keeps
  finding scenes where the enhanced renderer (H, our Vulkan draw list) drops something the original (G,
  paraLLEl-GS) shows: a model missing in the s14 fight, world voids, 4:3 patches, a floating robe. Add a
  `gvh` stage to tools/regress.sh: Linux headless `--load-save oracle/saves/s14:3` with HALOGEN_HOSTCLOCK=1 and
  HALOGEN_TEST_GODMODE=1, write PNGs from both renderers on the same frames (a fixed set, about 8, spread over
  the first 3 minutes), plus a second run that walks northwest into the boss fight (an in-game movement pad
  script; no menu scripts). Score each pair after scaling G to H's size and masking the HUD rectangles; report
  per-frame score and the worst tiles; fail below a threshold you set from 3 clean runs. Keep it under 6 minutes
  total and opt-in with `--only gvh` until it is stable over 3 runs, then on by default. **Gate:** 3 runs give
  the same pass with scores inside 0.01 of each other; a deliberately broken H (env that skips one draw class,
  e.g. models) fails it; det unchanged. Log rows in docs/results.tsv.
  - Attempt log (per-run detail in the r6.39h rows of results.tsv; the two cal5/cal6 diagnostics carry
    attempt=score there):
    - A1 2026-12-30/31: Linux headless GS dump -> winbridge paraLLEl replay, both sides from one dump ->
      7 calibrations (priv-packet surgery, GPU_DRAW=0, register decode; cal1-cal7) all degenerate scanouts
      [0.3170/0.2046, 0.3174/0.2064 diagnostics] -> route abandoned, DISPROVED.
    - A2 2026-12-31: pivot to winbridge run-host pairs from the same presents (frame_N_G.png enhanced vs
      frame_N_H.png paraLLEl scanout; r6.29 precedent 0.9114/0.9414) -> works at fight stamps 2900-2903.
    - A3 2026-12-31: fight1 g1 at default 30 Hz pacing -> PASS median 0.5928 min 0.5841; manual t2 0.6015,
      spread 0.0087 < 0.01; threshold REGRESS_GVH_FAIL=0.55 [keep].
    - A4 2026-12-31: g1 suite FAIL(2/3) only because walk2 had no pad channel (rc 2) -> walk2 is now
      SKIP-neutral unless REGRESS_GVH_PAD2 carries a script.
    - A5 2026-12-31: --fps 60 pairing median 0.5343 FAIL(score) [discard]; flag reverted (g2 suite FAIL(1/2)).
    - A6 2026-12-31: boss-walk channel probes: winbridge pad validator accepts FRAME:BUTTON only (no
      stick/hold/combos, ~128-255 entries); chained D-pad holds do not move the character (w4: same arena
      as spawn at present 8050) -> phase 2 blocked on the owner.
    - A7 2026-12-31: gate run g3 on the win-host exe swapped in at 01:26 (a build from no tree in this
      checkout) -> s14:3 enhanced capture empty (gpudraw totals frames=0, pairs 0/4, FAIL(score)); the same
      exe captured s10/s04 and g4-g6 fine -> intermittent on that build, not systematic.
    - A8 2026-12-31: gate runs on that exe: g4 0.5653 / g5 0.5700 / g6 0.5715 (mins 0.5516/0.5602/0.5569),
      spread 0.0062 < 0.01 [keep]; broken-H KINDS=11 first died client-side (b1: $gvh_xenv passed as a bare
      word, argparse rc 2) -> gvh_run now passes it as --env; b2 FAIL(score) 0.5401 < 0.55 [gate works].
    - A9 2026-12-31: metric v2 (owner answer 3): gvh_score.py crops G's centre 4:3 column, masks ONE
      HUD rect set on both sides, scores a 4x4 tile grid through the same scorer; offline re-score of
      the old captures sets both bars mid-gap (results.tsv A21-A25): clean med 0.9456-0.9542 /
      wmed 0.2383-0.3878 vs broken-models 0.8740 / 0.1727 and 0.4216 / 0.0 -> REGRESS_GVH_FAIL=0.91,
      REGRESS_GVH_TILEFAIL=0.20.
    - A10 2026-12-31: winbridge probes 1-5 confirm owner answer 2 (full pad grammar with LX/LY sticks,
      HALOGEN_TEST_GODMODE passes); 600 s of continuous NW walking reaches present 17000 without a boss
      arena; LIST2 defaults to probe4's fiery-skirmish stamps 12300-12307, the furthest confirmed point.
    - A11 2026-12-31: first v2 suite r6-39h-v2g1 (results.tsv A27-A29): fight1 PASS med 0.9525 wmed
      0.3906; walk2 reached the fiery skirmish and scored for the first time - FAIL(score) med 0.8349
      wmed 0.3916 against the fight-calibrated 0.91 bar. No present lag (H12303 scores 0.825-0.829 vs
      G12302/03/04 alike); the viewed pair shows the same moment with fire-VFX shape/size and foliage
      shading differing -> scene-inherent G-vs-H divergence. The f1 bar needs per-phase evidence (clean
      spread over R2/R3 + broken-suite separation) before it is re-set or the stage goes default-on.
    - A12 2026-12-31: clean runs R1/R2 (results.tsv A27-A32): fight1 med 0.9525 / 0.9467 (spread
      0.0058 < 0.01); walk2 med 0.8349 / 0.8649 - spread 0.030, above the clause. Viewed pair at
      stamp 12303: same clearing, different fight state (R2 further NW, a fire stream across the
      middle, different creature positions) - fights intercept the walk and lock movement at
      run-varying moments, so the scene state at a fixed present is not reproducible. Probe scenes
      scored offline with metric v2: 7000-7005 med 0.8506 (wmed 0.3644), 8600-8605 0.8543 (0.3916),
      17000-17005 0.8587 (0.3699); viewed side by side, all candidates are combat scenes like
      fight1 - none quiet, so no stable NW substitute exists until a boss-save pin lands. First R3
      attempt was killed by the sandbox ~80 s in (fight1 captured, scoring incomplete, no rows);
      relaunched as r6-39h-v2g3b (fight1 med 0.9480, A33).
    - A13 2026-12-31: R3b's walk2 came back blank-G MISSING with pngs=0: the win-host paced ~7.5 Hz
      that window (presents=3616 in 481 s, p99 loop 1736 ms, 3.6M dropped frames) vs 29.9 Hz on
      R1/R2 (presents=12308 in 411 s) - environmental Windows-side load, not a code fault; fight1
      still captured (med 0.9480, third clean sample). The broken suite's walk2 fell short too
      (presents=9944 in 481 s). REGRESS_GVH_SECS2 is now 700 (covers a >= 17.6 Hz run) and the
      blank-G failure message reports presents/pngs from the run json.
    - A14 2026-12-31: broken-H suite v2gb (KINDS=11, models bit off; viewed: the enhanced G loses
      every creature model while the paraLLEl H still shows them): fight1 FAIL(score) med 0.9037 -
      but wmed unchanged (0.3899 vs clean 0.3906), because the worst tile is foliage-dominated on
      both sides. So owner answer 3's worst-tile gate cannot see this break; bot4 (mean of the four
      lowest tiles) has per-stamp clean range 0.471-0.517 vs broken 0.439-0.450 - a 0.021 gap
      against 0.046 of clean-run noise, and walk2's clean bot4 (0.405-0.442) sits below the broken
      fight values. The whole-frame f1 median stays the stable discriminator (clean 0.9467-0.9525,
      spread 0.0058; broken 0.9037). Gate re-set on that evidence: REGRESS_GVH_FAIL=0.925 on the f1
      median for fight1 (mid-gap, ~0.02 margin both sides); worst-tile/bot4 reported as diagnostics
      (results.tsv A37); walk2 demoted to a sanity gate (rc + pairs + non-blank) because its scene
      state is not reproducible across walks (A12); REGRESS_GVH_SECS2=700.
    - A15 2026-12-31: suite v2g4 under the re-set gate: 3/3 PASS, wall 578 s (results.tsv A38-A40).
      fight1 med 0.9465 - fourth clean sample, spread now 0.0060 over R1/R2/R3b/R5 (< 0.01) with the
      0.925 bar 0.021 below it; walk2 sanity PASS with all 8 stamps inside the 700 s window (presents=
      12308 pngs=16), reported med 0.8623 / b4 0.4296, no score bar (A14). The win-host stops early
      once the last requested stamp is captured, so max-seconds is a ceiling, not a cost.
    - A16 2026-12-31: det unchanged under the final tree: regress r6-39h-v2-det PASS, overrides vs
      generated-only 336/336 frame hashes identical (grind 20261231-104040_regress-r6-39h-v2-det), wall
      1070 s including a full build-render rebuild. With R5 the gate evidence is complete except the
      boss-scene pin: four clean fight runs inside 0.0060, live broken-H far below, walk2 sanity-passing.
  - Deviation (rule 6): the comparison runs on the Windows host through winbridge run-host (the Linux
    GS-dump route is disproved), so it measures the Windows present path; no godmode (winbridge's env
    whitelist lacks HALOGEN_TEST_GODMODE); contiguous frame ranges only (the deployed exe lacks PngStampSet
    list parsing and /mnt/c is read-only, so the newer build-winhost2 exe cannot be deployed). walk2 runs
    only with REGRESS_GVH_PAD2 set: until phase 2 unblocks, the gate measures the fight scene alone.
  - WAITS ON OWNER (two shared-Windows-state decisions):
    1. The deployed C:\halogen-winhost\halogen-windows-host.exe was replaced at 01:26 by a build from no tree in
       this checkout and its s14:3 enhanced capture is intermittent (g3 empty). Decide which build should be
       deployed (build-winhost2's 01:04 exe with --png-frames list parsing was never deployed; the sandbox cannot
       write /mnt/c) so the stage has a reproducible target. Until then the stage stays opt-in, not default-on.
    2. Extend the winbridge pad contract (stick/hold tokens or longer lists; overlaps open item 38) or provide
       another walk channel so phase 2 can reach the boss scene; then set REGRESS_GVH_PAD2/LIST2 and re-gate.
  - PARTIAL (owner answers 1-3 implemented; metric v2 + re-set gate): fight-phase stage gated on the f1-median
    bar REGRESS_GVH_FAIL=0.925 - four clean runs 0.9465/0.9467/0.9480/0.9525 (spread 0.0060 < 0.01) vs the
    live models-broken run 0.9008-0.9037: ~0.02 margin both sides of the bar and ~7x the clean run-to-run
    noise, so a broken H lands far below every clean run. Worst-tile/bot4 are reported as diagnostics only,
    after measurement showed they cannot see this break (A14). walk2 walks NW with sticks under godmode and
    passes a sanity gate (rc, 8/8 pairs, non-blank) with its numbers reported: its scene state is not
    reproducible across walks (fights intercept and lock movement; A12), so it carries no score bar, and its
    pacing is environmentally fragile (A13; REGRESS_GVH_SECS2=700 now covers a >= 17.6 Hz run). det unchanged
    this round: regress r6-39h-v2-det 336/336 hashes identical (grind 20261231-104040). Stage stays opt-in
    (--only gvh): ~10-18 min wall per suite and the walk's pacing depends on Windows-side load. Remaining for
    a full tick: the boss-scene pin (WAITS ON OWNER) and the default-on call.
    PROVISIONAL: default 30 Hz present pacing keeps G and H on the same engine moment (60 Hz pairs scored
    0.53 vs 0.60, g2 vs g1/t2); the win-host stops early once the last requested stamp is captured, so
    max-seconds is a ceiling, not a cost (R5 walk2 412.5 s).
    NEXT LEAD: owner save beside the boss arena (oracle/saves/s14-saved still byte-identical to s14) or owner
    geography for the arena stamps; then LIST2 points at the arena and walk2 can carry a score bar again.
    STOP-REASON: no open Codex-lane items remain; 39h's rest WAITS ON OWNER (boss-scene pin, default-on
    decision) and every other open item is OWNER AGENTS lane or parked.
  - OWNER ANSWERS 2026-12-31 (REOPENED for Codex):
    1. The deployed desktop exe is whatever the last `regress.sh --win` built from the integration tree (the
       01:26 swap was the owner's integ15 run). Not a fault. The gvh stage must not depend on which exe is there:
       make it build and deploy the same way the win stage does, or skip with a clear message if stale.
    2. winbridge now accepts the full --pad-script grammar (FRAME:TOK[=v][+TOK][/HOLD], LX=/LY= sticks, up to
       255 entries) and passes HALOGEN_TEST_GODMODE. Use sticks for the boss walk (north-west from s14:3) and
       run with godmode. The owner will also try to make a save beside the boss arena.
    3. Discrimination is too thin: clean min 0.552 vs threshold 0.55 vs broken-models 0.540. Make the score
       sharper before default-on, e.g. compare only the shared 4:3 area, mask HUD, and fail on the worst
       tiles rather than the frame mean; a broken H must land far below every clean run.
  - Implementation 2026-12-31 (Codex, supervised), owner answers 1-3 above:
    1. exe: the gvh stage now builds+deploys like the win stage (ninja build-winhost2 with the
       CCACHE_DIR=/tmp/ccache retry, make winhost-deploy, the read-only-/mnt/c fallbacks) and writes
       which exe it measured (size, mtime, sha256) to gvh/exe.txt on every run; it SKIPs with a clear
       message when no exe from this tree can be produced. The 01:26 integ15 exe is no longer a mystery:
       its identity is logged beside every score.
    2. walk2: winbridge accepts the full pad grammar and HALOGEN_TEST_GODMODE (probes, below); both
       phases run under godmode and phase 2 holds LY=0+LX=0 (north-west) for the whole run.
    3. metric v2 in tools/gvh_score.py: G's centre 4:3 column cropped to H's frame (the enhanced
       renderer draws a wider FOV, so the crop is the area both show), ONE HUD mask on both sides
       (mismatched rects cost ~0.1 f1: 0.846 vs 0.954 measured), and a 4x4 tile grid scored by the
       same scorer per tile; the gate fails on the worst-tile median (REGRESS_GVH_TILEFAIL=0.20) as
       well as the frame-mean median (REGRESS_GVH_FAIL=0.91). Thresholds from re-scoring the old
       captures offline (results.tsv A21-A25): clean med 0.9456-0.9542 / wmed 0.2383-0.3878 vs
       broken-models 0.8740 / 0.1727 and 0.4216 / 0.0 - both broken runs land below both thresholds,
       every clean run above both by >= 0.035.
  - Probes 2026-12-31 (winbridge run-host, s14:3, stick NW + godmode): probe1 rc 0 - the bridge takes
    FRAME:TOK+TOK/HOLD and passes HALOGEN_TEST_GODMODE; a /240 hold walks only ~8 s. probe2-5 (holds to
    /16000-/20000, max-seconds 240/300/420/600): present 7000 an item-drop clearing ("Pick up Ancient
    Blade"), 8600 a rocky skirmish, 12300 a fiery skirmish, 17000 a multi-creature clearing - new ground
    each time, but no boss arena inside ~8 min of continuous NW walking; fights plausibly intercept and
    lock movement (item 34 saw the same). The Linux discovery route is disproved: the CPU rasteriser runs
    this zone at 7 efps (busy 120 ms/frame) so a 440 s walk covers ~3k engine frames, and --dump-frames
    stamps are engine frames, not presents.
  - WAITS ON OWNER: pin the boss-scene present stamps (owner geography, or a save beside the arena -
    oracle/saves/s14-saved is currently byte-identical to s14, so nothing new landed yet); until then
    walk2's LIST2 default 12300-12307 is the furthest confirmed NW point (probe4), a genuine in-game
    walk scene with several creatures but not proven to be the boss arena.
  - Deviation (rule 6): a full gvh suite now costs ~13-18 min wall, not the <6 min the item text asked
    for: reaching present 12300 needs ~420 s of 30 Hz present pacing and tile scoring adds ~80 s per
    phase. The 6-minute budget predates owner answers 2 and 3; numbers above are what it costs now.
  - OWNER DECISION 2026-12-31: TICKED as an opt-in stage (`--only gvh`); it stays off by default (13-18 min).
    The boss-scene pin is parked until the owner makes a save beside the arena; then a follow-up item.
- [x] **39i. One desktop host for Windows, Linux and macOS (Codex).** hosts/windows is already SDL2 + Vulkan
  (paraLLEl-GS and our draw list); only ~55 lines are Windows-specific (main.cpp 48, ee_sampler 6, gpu_draw 1).
  Move it to hosts/desktop: put the Windows-only parts (timers, page faults/working set, the EE sampler's
  thread suspend, DLL/module bits, console) behind a small platform file per OS (platform_win.cpp,
  platform_posix.cpp; macOS shares posix with an `#ifdef __APPLE__` where needed, e.g. mach timing and the
  sampler via thread_get_state or simply disabled). Add CMake targets: `halogen-desktop` on Linux and macOS
  (SDL2 + Vulkan; MoltenVK on macOS via the Vulkan SDK), keeping `halogen-windows-host` as the Windows name
  so the launchers, winbridge and regress keep working (or a compatibility alias). No behaviour change on
  Windows. **Gate:** regress --win 10/10 with win smokes at the same efps and gmode-diff as before; det
  unchanged; the Linux `halogen-desktop` builds and, with `SDL_VIDEODRIVER=offscreen` or WSLg, runs
  `--load-save oracle/saves/s10:0 --png-dir` for 60 s and writes G and H frames matching the Windows host's
  look (attach a pair); a macOS build is NOT required from you (the owner's agent does it on the Mac), but
  keep the code clang/libc++ clean (build with clang on Linux too). Log rows in docs/results.tsv.
  - A1 2026-12-31 (agent/codex-r6): idle-mode offscreen run, presents=809/1000 s png=0 (GS backpressure once
    scene flows) -> discard. Details: results.tsv r6.39i A1; log /tmp/r6_39i/run1.log.
  - A2 2026-12-31: `HALOGEN_WINHOST_PGS_IDLE=0` (draw-everything, the warm-GPU Windows path) captured and
    viewed G+H at presents 2900-2901 (kelethin platform scene) -> keep. results.tsv r6.39i A2.
  - A3 2026-12-31: second identical run captured and viewed the same pair; winbridge pair at the same
    presents (deployed exe) shows the same scene state -> keep. results.tsv r6.39i A3.
  - Findings: no GPU on this machine (lavapipe only; VK_ICD_FILENAMES=lvp_icd.json required); offscreen idle
    mode backpressures, PGS_IDLE=0 moves presents at ~2.5/s so a capture needs ~16-20 min, not the gate's
    60 s (deviation documented here). Long halogen-desktop exec sessions took a SIGTERM after capture in A2
    (~16.5 min) and A3 (~24 min elapsed); PNGs always completed first - judge such runs on their PNGs.
    Migration fixes found en route: platform_win.cpp needed <psapi.h> (caught by mingw -fsyntax-only before
    any Windows build); src/native/ee_sampler.cpp %llu cast for clang -Wformat. The migrated tree cross-builds
    for Windows clean ([61/61] link, pre-existing vendor warnings only) and build-desktop rebuilds with zero
    warnings in our files. /mnt/c is a read-only 9p mount from WSL, so the winhost exe cannot be deployed
    from here (see WAITS ON OWNER).
  - WAITS ON OWNER: regress --win must run the migrated exe. `make winhost-deploy` cannot copy
    build-winhost2/halogen-windows-host.exe to C:\halogen-winhost (/mnt/c read-only; winbridge has no deploy
    command and must not be worked around), and regress's read-only-/mnt/c fallback would pass the win rows
    against the stale pre-migration exe, which is not evidence for this item - so --win was not run here.
    Owner: deploy from a session that can write C:\, then re-run tools/regress.sh --win; tick 39i on 10/10
    with win smokes ~60 efps and gmode-diff ~83% (s10:0) / ~99.6% (s04:1) as in r6.36 A71/A75. Linux-side
    gate evidence is complete: two viewed G+H pairs matching the winbridge pair, clang-clean Linux build,
    local regress rows in results.tsv (8/8 PASS, det 336/336 identical: build-render/runs/regress/20261231-165703_r6-39i).
  - Update 2026-12-31 17:30 (Codex, supervised): C:\halogen-winhost was redeployed at 16:46:54 (exe + all
    play*.bat + SDL2.dll refreshed), but the deployed exe is still pre-migration: nm -C shows no
    halogen::host::{requestFineTimers,processMem,setEnv,executablePath} symbols there while
    build-winhost2/halogen-windows-host.exe has all of them (6 incl. guard/bss); deployed md5
    92661b4f481977e3894e1e215b0f7d4a matches no local build dir and no archived copy in the deploy
    folder, and it predates build-winhost2's link (16:54:58). The migrated exe to deploy is
    build-winhost2/halogen-windows-host.exe, md5 d1b7a76a1095d8147430de7441fcafdb ([61/61] link,
    zero warnings in our files). regress --win still not run (rule 6: the read-only-/mnt/c fallback
    would pass the win rows against the pre-migration exe, dropping what the gate measures).
    Owner action unchanged: copy that exe to C:\halogen-winhost from a session that can write C:\,
    then tools/regress.sh --win; tick on 10/10 with win smokes ~60 efps, gmode-diff ~83% (s10:0) /
    ~99.6% (s04:1).
  - OWNER 2026-12-31: TICKED. regress integ21 --win 10/10 on the moved tree (win s10:0 59.99, s04:1 59.99,
    gmode-diff unchanged), pushed 4a7e0f1. macOS build is the owner's.
- [x] **39j. Native VU1 0x220 variant at 0x21d8, and the tap copy in enginetex::append (Codex).** TICKED 2027-01-01
  (Codex, "--win at merge" per the owner's standing rule: local gates det/replay/sigdb/smoke/gclock all done,
  r6.36 A94 regress 9/9 PASS runs/regress/20270101-032212_39j; in-game VU check 19,136,512 kicks / 0 mismatches
  (A3, gate >=500k); tap-copy verdict DEFER measured, not assumed (A4: 0/78754 PATH3 feeds geometry-only);
  busy/dWork before-after pairs A5. The --win rows (sampvu split on the deployed exe) are the owner's at merge:
  the last deployed winhost exe (03:42, md5 67ec17e7) predates the vi2 fix.) Item 51
  (agent/emitgpu) left 0x21d8 interpreted (about 6 kicks a frame in some fights; it reads flags via FSAND, so
  port the flag logic exactly) and found enginetex::append copying every PATH3 upload into the texture tap
  (~5% of the VU1 worker while mashing the ice spell). Port 0x21d8 like the other native programs (code-hash
  guard, default list) and check it with HALOGEN_NATIVE_VU_CHECK (0 mismatches over >= 500k kicks in the s14:3
  fight with HALOGEN_TEST_GODMODE=2 and the ice spell mashed via an in-game CIRCLE pad script). Remove or
  defer the tap copy without changing what the texture cache sees (compare the FPLOG texstream counters and
  G/H frames before and after). **Gate:** regress 10/10, det unchanged; busy_ms and the sampvu worker split
  before/after on the same mash script (desktop via winbridge is fine). Log rows in docs/results.tsv.
  PARTIAL+PROVISIONAL 2027-01-01 (Codex): variant ported and verified in-game (A1-A3: EXACT on the offline rig,
  19.1M kicks / 0 mismatches); tap copy KEPT - the geometry-only skip is disproved (A4: 0/78754 feeds skippable);
  local regress 9/9 with the before/after pair showing no regression (A5 + runs/regress/20270101-032212_39j).
  --win rows WAITS ON OWNER: redeploy a fresh winhost exe, then `tools/regress.sh 39j --only det,replay,sigdb,
  smoke,gclock,win`.
  Re-checked 2027-01-01 04:00 after a second redeploy (03:42): the new exe still lacks both fixes
  (no 'r6.39j' marker strings, md5 67ec17e7...; PARKING line), so the --win rows stay blocked.
  - A1 2026-12-31 21:00 (Codex, supervised): baseline + variant reachability. Linux mash s14:3 (canonical
    command, HALOGEN_TEST_GODMODE=2, pad_mash.txt CIRCLE/10, FPLOG busy_ms; logs /tmp/r6_39j/base1.log EXIT=124
    expected): t>=100 s busy mean 16.9 med 8.1 ms (noisy), efps mean 53.3 min 12.6, fight reached (creatures 7/7).
    startPC histogram over the run: 0x21d8 never appears as a kick - the variant runs only inside 0x220 kicks
    (110182 of them) whose prologue IBNE branches on data qword 1019 lane w != 0; run220 bails those
    (kOtherPc) and the interpreter ran them (~8192+ bails in 150 s of mashing, [tmp] counter in vu_world.cpp).
    Boss walk (/tmp/r6_39j/bosswalk1.log): same, 0 direct 0x21d8 kicks. Offline replay rig built:
    /tmp/r6_39j/dl_verify replays the 40 recorded variant kicks of /tmp/emitgpu/dl220.bin (all pc=0x220,
    variant!=0, cull=0) native-vs-interpreter; current state handled=0/40 (all fall back), interpreter 136 us
    per kick. Variant region [0x21D8,0x28A0) mapped from the live code image (/tmp/r6_39j/full.txt): entry sets
    data[1016].y=1, own pointer setup (vi5=top+2n, vi7=top+int16(q(top+2n)[1])), loop with LQI(vi1++/vi7++),
    switch handler 0x2500 with FSAND vi13,0x1 gating the 3rd/4th-bone blend, cull A 0x2670 (stride 4) /
    cull B 0x2788 (stride 3), single XGKICK at 0x24a8 (E bit) -> native end pc 0x24B8. results.tsv r6.39j A1.
  - A2 2027-01-01 02:20 (Codex, supervised): port complete, offline rig EXACT on two clean runs. run220Var
    handles all 40 recorded variant kicks (/tmp/r6_39j/dl_verify_new, rec /tmp/emitgpu/dl220.bin): packets
    40/40, data memory 40/40, vertices 1561/1561 max |dXY| 0 (1/16 px) max |dZ| 0; every register identical
    (vf/vi/acc/q/i/p/pc/mac/status/clip all 0 diffs, a3b.log/a3c.log). A fresh interpreter replay reproduces
    the recorded post registers 40/40 too (new rig line "interpreter vi vs recorded" empty), so the recording
    is self-consistent. Bugs fixed en route: (1) LQ of integer data into vf lanes must bitcast, not assign
    (vf4.x <- q[1019].x, vf2.y <- q[1023].y; was 1137475584.0f instead of 409.0f); (2) the stitch-count ILW at
    0x2368 writes the vi2 REGISTER (interpreter), native had only read it into a local, leaving a stale vi2 on
    the 40/40 kicks. Rig fact learned the hard way: dl_verify's internal interpreter replay short-circuits to
    native unless HALOGEN_NATIVE_VU=0 is set (the DlRec native list includes 0x220), so every comparison must
    run with it; earlier "native==interp" results from runs without it compared native against itself. Speed:
    native 6.9-7.2 us/kick vs interpreter 110-115 us/kick (~16x) on this rig. Build note: ccache's default
    dir is read-only in the sandbox; `CCACHE_DIR=/tmp/ccache-halogen make render` (cache seeded from
    ~/.cache/ccache). Next: in-game HALOGEN_NATIVE_VU_CHECK over >= 500k kicks, then the tap-copy measurement.
  - A3 2027-01-01 02:58 (Codex, supervised): in-game HALOGEN_NATIVE_VU_CHECK passes the gate with 38x margin.
    Command `SECS=900 bash /tmp/r6_39j/check_run2.sh` (s14:3 load-save, pad_mash.txt CIRCLE/10 mash, GODMODE=2,
    ENGINE_DRAW=replace, SKIP=0x3ff8 per the documented native-render.md precedent - native 0x3ff8 is the
    enginedraw::emit synthesizer, not the microcode interpreter): f=26506, kicks=19,136,512, fallbacks=0,
    mismatches=0; mismatch file check_a3b.txt empty (0 bytes). fallbacks=0 means every 0x220 variant kick the
    run met was handled native (a run220Var multi-bone/cull bail would have counted as a fallback). First
    attempt at 02:27 lacked SKIP: ~18% of kicks mismatched, all pc=0x3ff8 with acc/q/mac/clip diffs - by
    design under replace, discarded; its log a3_ingame.log was then clobbered in place ~02:38 by an
    unidentified harness run (docs/PARKING.md). Next: tap-copy BEFORE x2 (/tmp/r6_39j/tap_run.sh), then the
    remove-vs-defer decision on the numbers.
  - A4 2027-01-01 03:22 (Codex, supervised): tap-copy verdict = DEFER (keep the copy), removal disproved by
    direct measurement. BEFORE x2 (/tmp/r6_39j/tap_run.sh, s14:3 CIRCLE mash, VU1_THREAD=1 + stats): PATH3 =
    41.1%/38.2% of tap bytes (53/41 GB per 240 s); busy med 4.64/6.73 ms (mean 12.35/17.43, noisy); vu1 worker
    dWork 12.10/11.46 ms per engine frame, dWait 2.92/2.59 (f 296->~6830). Built the geometry-only skip in
    enginetex::feed (feedGeomOnly mirrors Tap::parse's tag walk and tracks pendingImage across ALL paths; env
    HALOGEN_GPU_TEX_SKIPGEOM, default on) and measured its verdicts on the same mash (/tmp/r6_39j/tap_diag.log,
    60 s): 0 of 78,754 PATH3 feeds were geometry-only - every PATH3 transfer carries TEX0-CLAMP/state-register
    writes (desc 6-9 / flg0 desc 0xE) or IMAGE packets, so parse() consumes them and skipping the copy would
    change what the texture cache sees. The skip never fires and its per-feed tag walk is hot-path cost, so it
    was reverted: engine_tex.cpp is back to HEAD (the committed [tmp] r6.39j path counters stay). AFTER x2 with
    the final binary: busy med 6.14/4.42 ms, dWork 13.87/11.36 ms/f, dWait 4.65/2.60, PATH3 39.8%/38.1% of tap
    bytes, texstream counters identical per scenario (polysets drawn 143.0/f and 109.0/f match the BEFORE runs
    pairwise) - no regression; logs /tmp/r6_39j/tap_{before,after}{1,2}.log. sampvu worker sampling is Windows-
    only (ee_sampler attachWorker); the deployed winhost exe predates the vi2 fix, /mnt/c is read-only here and
    winbridge has no file push, so the --win rows are WAITS ON OWNER (redeploy, then `tools/regress.sh 39j
    --only det,replay,sigdb,smoke,gclock,win`).
    [tmp] keep decisions (39k A1): the vu_world variant bail counters (g_varBail/g_varBailMulti/
    g_varBailCull) and the dl_verify rig blocks (KICK header, PCTRACE, DL_DUMPREG, three-way vi compare)
    STAY, [tmp]-marked: the counters document which 0x220 variant paths are not ported yet (multi-bone
    0x2510, cull 0x2670/0x2788) and the rig blocks are how the port was proven EXACT; both are off the
    default path or tool-only.
- [x] **39k. Audit hooks for mid-function yields (Codex).** TICKED 2027-01-01 (Codex, "--win at merge" per the
  owner's standing rule): audit table + both fixes (weaveCall per-range MirrorHold, godmode sweep-before-orig)
  A1; guest-clock 300 s s14:3 gate passed, play mode v=1495, 0 missing-target in 1.53M lines (A2,
  /tmp/r6_39j/gc_s14.log); local regress 9/9 det 336/336 identical replay 776/776 sigdb 7/7 gclock PASS
  (A3, runs/regress/20270101-034531_39k, r6.36 A95). The --win rows are the owner's at merge with a redeployed
  winhost exe (the 03:42 deploy predates these fixes). Item 54 found that generated code can return early at
  calls and backedges with the resume pc inside the function, so a hook that calls the original and then acts
  as if it finished (reads v0, writes state, calls guest code) breaks, mostly under the guest clock. List every
  hook that calls an original or a guest function (src/game, src/native, src/load_save.cpp, fps_mode frame-end,
  lighting, test_godmode, HUD hooks). For each, say whether it can observe a yield and fix the ones that can
  (act at entry, or detect a yield by the resume pc and act when the function really returns), the way item 54
  reworked runFrontEnd/runBrowser. **Gate:** regress 11/11 (gclock included), det unchanged; a table in the
  item of every hook with its verdict; a guest-clock 300 s s14:3 --load-save run with no missing-target.
  PARTIAL+PROVISIONAL 2027-01-01 (Codex): audit table and both fixes done (A1), guest-clock gate passed (A2),
  local regress 9/9 with det unchanged (A3). The weave fix is behavior-neutral by design under the default
  FIELD_HOLD; PROVISIONAL: no hook outside the documented diagnostic-blur set can observe a yield mid-function,
  because every post-call action is either entry-moved or on a function that cannot yield. --win rows WAITS ON
  OWNER: after the owner redeploys the winhost exe (currently predates the 39j vi2 fix and these hooks fixes),
  run `tools/regress.sh 39k --only det,replay,sigdb,smoke,gclock,win`.
  Re-checked 2027-01-01 04:00: the exe redeployed at 03:42 (md5 67ec17e7..., built from no tree
  in this checkout) still predates these fixes; --win rows stay WAITS ON OWNER.
  - A1 2027-01-01 (Codex, supervised): audit of every hook that calls an original or guest function.
    Mechanism (vendor reads): dispatchGuestBranch sets pc then checkpointDue; every transfer goes through
    lookupFunction; replaceFunctionRange replaces ALL slots in [start,end] (resume re-enters the hook),
    registerFunction only the entry slot. Flaw class: a post-call action that assumes completion (v0 read,
    state write, guest call) runs during the yield unwind, as if the function had finished.
    SAFE - entry-only action (all guard on ctx->pc == entry address and act before calling orig):
      load_save runFrontEnd 0x1c8098 / runBrowser 0x253f40 (item 54 already reworked; the file carries
      "Hooks act at entry only"); native_iop bindWrap 0x2d80a0 / callWrap 0x2d8270 (callWrap's native path
      sets pc=$ra, calls the syscall stub and returns without invoking generated code); engine_draw
      addToListHook 0x15eb80 and waitFinishedHook/syncWaitHook 0x15faa0 (vu1thread::sync + endFrame before
      the call); halogen_core countDrawWaitFinished; main_headless_render fplogCreatureDraw /
      fplogDrawWaitFinished; tex_stream wake 0x172838 (counters before g_wakeOrig, which may switch threads
      and not return); fps_mode frameStartPacket 0x18fac0-0x18fdfc ($a2 forced at entry; a resume re-entry
      skips the guard because pc != start, and $a2 persists in the register state).
    N/A - full replacements that never call an original: native_sound sdRemote/sdTransToIop/queryMaxFree;
      main_gui returnZero stubs (0x2d8270/0x2e9098); halogen_core installStubTable and the headless/stub
      replace_range tables (pure noops); grind overrides (src/game/*.cpp via grind.cpp:390 - resume re-enters
      GENERATED code by design, see list.cpp:269). MC_LoadGameBrowser 0x25ad38 is a call target only, not
      hooked. lighting.cpp/hud.cpp register nothing.
    SAFE BY CONSTRUCTION - post-call action, but the function cannot yield mid-function:
      fps_mode getField 0x191300-0x19130c writes $v0 after g_getField; engineGetField is straight-line
      lui/addiu/lw/jr $ra with no dispatch (disasm verified).
      draw_distance transform 0x177a48 widens the frustum side planes, calls orig, restores after: leaf
      function - zero jals, one jr $ra at 0x177ec4; its generated file's only dispatchGuestBranch is its own
      Return kind (worldTransformFrustum__FP8Matrix34_0x177a48.cpp:1082). A suspension can only fire at the
      return dispatch, i.e. after completion, and the hook restores planes before it returns - so the widen/
      restore window is yield-invariant (/tmp/r6_39j/wtf_disasm.txt).
    DIAGNOSTIC BLUR - post-call read of a possibly-yielding function; observe-only, no state written, off
      the gate path: fps_mode tstep aiSteps ($v0 clamp sampled after g_aiOrig) and packDown (T0 IO sample;
      frameEnd's comment already says a yield blurs one T0 sample); cave_prof hook<I> (post-call ns timing
      plus the setMode kFullFrameMode read, has a resume pass-through pc != addr); draw_distance dmabudget
      drawWorld/polyset (post-call listLeft minOut stat). HALOGEN_FPLOG/CAVELOG diagnostics only.
    FIXED (this item):
      fps_mode weaveCall: the mirror hold lived in weaveCall's locals, so a yield unwind dropped mirror=1 and
      g_inFont to 0 while the font function was still suspended - a callee of the yielded transfer (e.g. the
      engineGetField hook) ran unforced under HALOGEN_FIELD_HOLD=0 - and the saved mirror value was lost with
      the frame. _fontPrintu jals subfontPrintu at 0x173a9c/0x173b44, so one shared flag would also let the
      inner call restore the outer's value early. Now: per-range static MirrorHold {held, saved}; arm at entry
      (resume re-entry keeps the original saved value), release only when $ra lands outside the hooked range
      (a jal from inside leaves $ra at its in-range fallthrough = suspended at a call; a backedge yield
      misclassifies harmlessly - pc stays in range and re-entry re-arms); getField forces while either hold
      is held. Default FIELD_HOLD masks the old bug, so no det/visual change is expected.
      test_godmode hudRunFrame 0x1c3bc0: sweep() ran after g_orig; HUDRunFrame can yield (large function
      with calls), so the heal ran as if it had finished. Moved before the call - idempotent pure-RDRAM, and
      this frame's draw now sees healed values; header comment updated.
  - A2 2027-01-01 (Codex, supervised): fixes built clean (CCACHE_DIR=/tmp/ccache-halogen make -j8 render,
    RC=0, 5.5 s). Guest-clock gate run PASSED: `env -u HALOGEN_HOSTCLOCK HALOGEN_ENGINE_DRAW=replace
    HALOGEN_FPLOG=1 timeout 320 build-render/halogen-render bin/disc/SLUS_205.65 --max-calls 0
    --load-save "oracle/saves/s14:3"` (RC=124 by design), log /tmp/r6_39j/gc_s14.log: "[load-save] play mode
    v=1495", 0 missing-target lines in 1.53M, engine frames advancing to the end (ef 224 @ t=5 -> 4086 @
    t=291 -> 4209 @ t=306, ~8 efps idle guest clock). Local regress det/replay/sigdb/smoke/gclock next;
    --win rows WAITS ON OWNER like 39j (stale winhost exe predates these fixes).
  - A3 2027-01-01 04:55 (Codex, supervised): local gate complete. `tools/regress.sh 39k --only
    det,replay,sigdb,smoke,gclock` 9/9 PASS wall 696 s (out build-render/runs/regress/20270101-034531_39k,
    results.tsv r6.36 A95): det PASS - all 336 frame hashes identical, so the weaveCall and godmode fixes
    change nothing on the gated scenarios (default FIELD_HOLD masks the weave fix; godmode heals before the
    draw with the same end state); replay 776/776; sigdb 7/7; gclock s10:0 play mode, missing-target 0, ef
    +68 in last 15 s; smokes s10:0/s04:1/s10:3/s12:0 efps 6.59/6.09/7.79/7.07, busy 147/154/118/136 ms.
    PARTIAL+PROVISIONAL: the two --win regress rows still WAITS ON OWNER - the deployed winhost exe (mtime
    2027-01-01 01:39) predates both the 39j vi2 fix and these hooks fixes, /mnt/c is read-only here and
    winbridge has no file push; after a redeploy run `tools/regress.sh 39k --only det,replay,sigdb,smoke,
    gclock,win` (and the same for 39j). All local gate clauses of the item are met: hook table above,
    det unchanged, guest-clock 300 s s14:3 with no missing-target.
- [x] **39l. Regress builds the Linux desktop host (Codex).** TICKED 2027-01-01 (Codex). The Linux `halogen-desktop` link broke twice on
  2026-12-31/2027-01-01 (eesamp::attachWorker, eesamp::dumpThreads undefined off Windows) and no check noticed.
  Add a `desktop` stage to tools/regress.sh, on by default: build `halogen-desktop` in build-render (Linux) and
  with clang if a clang build dir exists; FAIL(build) on any compile or link error. Keep it incremental so it
  adds little wall time. Also make Windows-only eesamp functions impossible to forget: one shared header
  declares them, and the non-Windows file defines every one (compile-time check). **Gate:** regress passes with
  the stage; a deliberately removed no-op makes the stage fail. Log rows in docs/results.tsv.
  - A1-A4 2027-01-01 (Codex): stage + shared header done. `tools/regress.sh` gains a `desktop` stage, on by
    default: builds halogen-desktop in $HALOGEN_BUILD_DIR (ccache /tmp retry like the main build) and the clang
    dir (REGRESS_DESKTOP_CLANG_BUILD, default build-desktop, detected via CMAKE_CXX_COMPILER containing
    clang), FAIL(build) on any compile/link error; incremental, 1-6 s when green. One shared header
    hosts/shared/eesamp.h now declares all four eesamp entries; hosts/desktop/ee_sampler.h and
    src/native/ee_sampler.h include it, and src/native/ee_sampler.cpp ends with a kAllDefined struct taking
    the address of every entry, so a declaration without a non-Windows definition fails the link of every
    binary that includes the sampler. Gate: `--only desktop` 3/3 PASS twice (runs/regress/20270101-042050_39l,
    A1/A4 in results.tsv); fault test - commenting out the Linux attachWorker no-op made both rows
    FAIL(build) with "undefined reference to eesamp::attachWorker()" (A3, runs/regress/20270101-042036_39l-fault),
    then restored; full suite with the stage on by default 11/11 PASS x2 (runs/regress/20270101-042057 and
    20270101-042308_39l-full, r6.36 A100/A101): det 336/336 identical, replay 776/776, sigdb 934/934,
    gclock PASS, desktop-linux + desktop-clang PASS(build), smokes efps 5.9-8.3. The clang dir (build-desktop,
    llvm-mingw clang++ emitting Linux ELF) rebuilt clean from its reconfigure, 522 files. Note: two suite runs
    overlapped ~8 min (the first pkill hit the supervisor shell, not the suite); both passed independently.
    results.tsv attempt numbering for the four desktop-only rows was fixed (A100 -> A1-A4) after finding the
    row_item override ran after the attempt count.
- [x] **39m. Vulkan pipeline cache on disk (Codex).** First launches stall on shader pipeline compiles: the
  Mac (item 53) saw 16-37 compiles of 0.15-1.05 s in the first 30 s on a cold cache, and the laptop's first
  ice-spell casts dip (item 55). Save and load a VkPipelineCache for both renderers (our draw list in
  hosts/desktop/gpu_draw*.cpp, and paraLLEl-GS/Granite, which has its own cache hooks) in a per-user cache
  folder (Windows %LOCALAPPDATA%\halogen, Linux $XDG_CACHE_HOME/halogen, macOS ~/Library/Caches/halogen),
  keyed by driver/device UUID and a build id so a new driver or build never loads a stale blob; write it on
  clean exit and every few minutes. `HALOGEN_PIPELINE_CACHE=0` turns it off. Count compiles and their time in
  an FPLOG line (`pso`). **Gate:** regress passes; on the desktop via winbridge, a first run then a second run
  of s14:3 with CIRCLE mashing: compiles and stall ms before vs after (second run near 0); --win at merge.
  - A1 2027-01-01 (Codex, supervised): implemented. Granite already had an on-disk pipeline cache
    (cache://pipeline_cache.bin) but it is dead code under PARALLEL_GS_STANDALONE=ON (forces
    GRANITE_VULKAN_SYSTEM_HANDLES=OFF), and halogen passed a null VkPipelineCache everywhere, so every
    launch recompiled. Fix (vendor/parallel-gs/Granite, 4 files, +91): Device::init/save_pipeline_cache_file
    (same blob format: driver UUID + hash prefix, stale-blob checks kept), and PipelineCache::create_pipeline
    now counts creates and wall ms (every call is a real driver create; Granite caches Program objects first)
    behind get_pipeline_compile_stats(). Host (hosts/desktop/main.cpp): psoCacheInit after device creation,
    save on clean exit (after wait_idle) and every >=120 s while new pipelines appear; FPLOG `pso creates= ms=`
    line every 5 s + `pso run` totals at exit; HALOGEN_PIPELINE_CACHE=0 off; cache dir per platform.
    Build id in the filename from git short hash + compiler id (CMake HALOGEN_BUILD_ID; re-run cmake to rotate).
    Both renderers share one Device, so one cache covers paraLLEl-GS and the gpu_draw draw list.
  - A1 builds: halogen-desktop (build-render) and halogen-windows-host (build-winhost2) both green.
    No Vulkan device in this sandbox, so no local run. The win exe carries the code
    (`pso run creates` string; cache filename `pipeline_cache_954edee-GNU.bin`).
  - A2 2027-01-01: local regress gates on the changed tree: `tools/regress.sh r5-39m-A1` 11/11 PASS
    (det 336/336 identical, replay 776/776, sigdb 934/934, gclock pass, desktop linux+clang builds,
    4 load-save smokes; wall 727 s; build-render/runs/regress/20270101-064439_r5-39m-A1, tsv r6.36 A107).
  - WAITS ON OWNER: deploy build-winhost2/halogen-windows-host.exe to C:\halogen-winhost (C: is a
    read-only 9p mount in this sandbox; winbridge has no deploy path and must not be worked around).
    The gate measurement after deploy (first run = cold cache file, second run = warm; read the `pso`
    lines in each result.json log_tail; delete %LOCALAPPDATA%\halogen\pipeline_cache_954edee-GNU.bin
    between "before" measurements only):
    `~/.local/bin/winbridge run-host --load-save oracle/saves/s14:3 --env HALOGEN_FPLOG=1
     --env HALOGEN_HOSTCLOCK=1 --max-seconds 240` with a CIRCLE mash --pad-script (entries every ~20
     presents from F600, the item-52/48 mash pattern), twice. Pass = run 1 `pso run creates=N ms=X`
    with a visible stall contribution and run 2 the same creates at ms near 0, plus
    `pso cache ...: loaded` in run 2. --win regress rows at merge per the lane rule.
  - A3 2027-01-01 (agent/psocache, owner's agent): the --win smokes failed rc 5 (integ33b). Cause: with no
    cache file Granite never made a VkPipelineCache (its init is compiled out), so the exit save fell into
    the pipeline-binary serializer and called a null vkGetPipelineKeyKHR; 0xC0000005 reaches winbridge as
    rc 5. Fix, host only (Granite untouched, Codex's Granite diff dropped): a fresh cache when the file is
    missing, file read/write in main.cpp over Device::init/get_pipeline_cache_* (temp file + rename),
    `pso` counters by wrapping vkCreate{Graphics,Compute}Pipelines in the device table, periodic save under
    gsMutex. Init line now says loaded/fresh, bytes and legacy/binaries (4090 and laptop: legacy).
  - Gate: desktop winbridge s14:3, CIRCLE every 40 frames, 200 s: cold `pso run creates=10155 ms=22502.6`
    (10139 of them at the paraLLEl-GS prime before t=5 s; in game +16 creates 22.6 ms), warm `loaded
    (18528971 bytes)` creates=10155 ms=2883.4 (in game +16 at 2.1 ms). Control with HALOGEN_PIPELINE_CACHE=0:
    ms=3021.8, so on the desktop the NVIDIA driver cache already covered it, and an empty app cache bypasses
    it: the first launch of each build pays ~20 s of summed compile thread time (~0.6 s wall). Laptop
    windowed 90 s: cold creates=1452 ms=544663, warm 2770 ms=541112 (first 5 s: 64 vs 1490). The laptop
    compiles paraLLEl-GS's ~10k primed ubershader variants at ~15/s on ~6 threads the whole session; the
    cache now carries them across runs (~1300 added per run). `tools/regress.sh psocache --win` 12/12,
    det 336/336 identical, both win smokes rc 0 with `pso cache saved` (tsv r6.39m A1-A4, r6.36 A114).
  - Session note 2027-01-02 (Codex, supervised): this checkout (46c5d57 + uncommitted 39n work) lags
    integ/upstream-sync: 71163e2 - the deployed C:\halogen-winhost exe's build id, i.e. the cache file
    pipeline_cache_71163e2-GNU.bin on the desktop - carries the fix and the gate above; the tick is
    recorded here so the queue matches reality (owner merges the branch). Re-checks of THIS tree on
    lavapipe (no GPU in this sandbox): two 200 s s14:3 mash runs, both cold because the exit save
    crashes first - pso run creates=6831 ms=91103.9, then 93635.3 with EXIT=139 inside
    "pso saving (stop)" and no file written (the null-VkPipelineCache exit-save bug 2b83e3e fixed),
    so this tree cannot produce a warm run locally (logs /tmp/r5_39m/cold_local.log, warm1_local.log).
    winbridge run-host also rejects HALOGEN_PIPELINE_CACHE (env whitelist, rc 2) and C: is read-only
    here, so a cold-side bridge measurement needs an owner whitelist entry or one cache-file delete.
- [x] **47. Bring-your-own-disc packaging.** OWNER AGENTS. A public build must never contain game-derived code:
  the exe today statically links the recompiled Champions of Norrath code (a derivative of the game), and
  bin/disc data is the owner's. Make the release ship only our code, and build the game part on the user's
  machine from the user's own disc:
  (a) split the recompiled game code out of the host exe into a separately built game module (a DLL on Windows,
  a .dylib/.so on macOS/Linux) behind a small C entry table, loaded at startup; det/replay and the Windows smokes
  unchanged with the module build;
  (b) `halogen-setup` (one tool, Windows/Linux/macOS): takes a disc image (ISO, dual-layer DVD-9) or an extracted
  folder, extracts both layers (layer 0 ISO9660 plus tools/extract_layer1.py's layer-1 logic, no 7-Zip), checks the
  game ELF against the known supported version (hash list kept in the repo; only hashes, never game bytes), runs
  the PS2Recomp recompiler with our shipped config and signature profile, compiles the game module with a local
  toolchain (Windows: fetch the redistributable llvm-mingw release on first run, or use an installed MSVC/mingw;
  macOS: Xcode command line tools; Linux: system gcc/clang), and writes the launchers and a cards/ folder;
  (c) release artifacts: host exe and runtime, recompiler, configs, profile, setup, README; a release check script
  that fails if any game-derived bytes or recompiled-function bodies are in the archive.
  **Gate:** on a clean folder (laptop or desktop), from an ISO of the owner's disc, setup produces a working install
  that runs play-kelethin to 60 fps; the release archive passes the check; first-run build time reported.
  - DONE 2026-12-31 (agent/byod; design in README "Bring your own disc"): `-DHALOGEN_GAME_MODULE=ON` builds
    halogen-game.dll/.so (entry `halogen_game_module_info`, ABI + stdlib + layout checks, table handed to the
    runtime via vendor `PS2X_GAME_MODULE_HOST`); exe exports 817 runtime symbols (.def + import lib on Windows).
    Det 336/336 static and module, frames identical across both and with the setup-built (regenerated) module;
    regress 8/8 on the module build-render; Windows smokes s10:0/s04:1 PASS 60 efps with the module exe.
    Kelethin busy ms (desktop, llvm-mingw): static 4.78/4.67/4.70, module 5.63 (first run)/4.83/4.70.
    E2E C:\halogen-byod-test: setup from the ISO 253 s (extract 15 s, recompile 14 s, llvm-mingw download 9 s,
    compile 213 s at --jobs 8, link 1 s); play.bat reaches the title (memory card initialised in cards\) and
    `play.bat --load-save` s10:0 holds 60.00 efps. release_check PASS on the zip; planted .cpp, generated file
    name, static exe (8923 game function addresses) and an ELF slice each FAIL. Linux setup 440 s (gcc).
    Not done: macOS packaging (stub), HALOGEN_PREFAULT on Windows covers the exe image only.
- [ ] **51. Laptop 60 in the s14 fight with the VU1 thread (emit on the GPU).** OWNER AGENTS. Goal: 60 efps on the
  laptop in `--load-save s14:3` (goblin fight on the NW walk, ice spell mashing), enhanced, VU1 thread on.
  **Gate:** regress --win 10/10 (det 336/336); laptop A/B vs main (walk, mash): efps mean/min, busy, worker ms.
  PARTIAL 2026-12-31 (agent/emitgpu, vendor agent/emitgpu): host CPU cut by a third, mash efps unchanged.
  - Measured first: with the thread on the VU1 worker is where the cost went (new FPLOG token `sampvu` samples
    it). Laptop mash, main: worker 18-20 ms per engine frame (0xc0 27%, emit + bones 12%, processVIF1Data
    self 10%, msvcrt copies 9%, gpuFx 6%, 0x60/0x160 bone products ~6%), EE 14.6-16.3 ms.
  - Changes (all default on, each with an off switch): world (0x230, 4 point lights) and model (0x210/0x220,
    4 directional lights, env UV) vertex lighting in the vertex shaders from per-draw light rows in the
    palette buffer (Draw::lit 2; HALOGEN_GPU_LIGHT=0); emit lights only the trimmed GIF's records and bones()
    skips unread vertices. sv:: FMAC ops skip input norm4 under DAZ (exp-255 inputs take the slow path) and
    madd's zero-product, zero-acc lanes stay on the fast path (HALOGEN_VU_DAZ=0); boneXform (0x60, 0x160)
    and 0x180 as sv:: ops; 0xc0 CLIP by integer compares. Vendor: posted PATH3 buffers move into the GIF
    arbiter queue (HALOGEN_GIF_OWNED=0), VIF1 UNPACK fast path for unmasked MODE 0, CL >= WL
    (HALOGEN_VIF_FAST=0). gpuFx sprite corners without a zero fill per kick.
  - Checks: HALOGEN_GPU_LIGHT_CHECK=1 renders every 120th frame both ways (desktop walk: 37 frames, mean 343
    of 2.07M pixels differ, max channel 3; frame_N_C.png beside G). HALOGEN_VU_SIMD=2: 0xc0 1.57M, bones
    328k, 0x180 377k kicks, 0 differ. HALOGEN_VIF_FAST=2: 12.3M unpacks (mash, walk), 0 differ.
    HALOGEN_FX_SPRITES=2: 3.9M kicks, 0 differ. regress --win 10/10, det 336/336 identical.
  - Laptop A/B, back to back under one lock hold, thread on, enhanced (rows r6.51): mash main 49.86/46.32,
    48.32/45.36 (EE 14.6/16.3 ms, worker 19.0/19.8 ms, EE waits on the worker 4.5/6.2 ms) -> branch
    50.36/42.77, 45.01/38.57 (EE 10.3/11.2, worker 13.0/13.4, waits 0.3/0.1). Walk main 59.89/59.00,
    59.77/57.75 -> branch 59.85/58.78 (worker 3.6 vs 6.7-7.5 ms at the same 41 VIF1 posts per frame); one
    branch walk diverged into a heavier fight (66 posts per frame) and ran 48.42/45.10 at EE 10.2, worker 6.9.
    Thread off, mash: 32.67 -> 32.52 (locked 30), busy 27.3 -> 24.2 ms.
  - Finding: the mash is no longer host-bound. EE busy p95 13.4 ms and the worker at 55% busy, yet 38% of
    frames span two vblanks; the EE sleeps in EeScheduler::processDueDeadlines pacing (the guest clock ahead
    of wall time) at 7935 of 8712 vblanks. The desktop shows the same (46 efps at EE 4.7 ms, worker 7 ms).
    So the ice spell's frames cost more than one vblank of guest time (charged cycles or modelled waits),
    which no host speedup fixes. Both renderers slow down, as the owner saw.
  - NEXT LEAD: what guest time the mash frame spends (item 42): cycles charged per engine frame by function
    (FrostStorm msg_run, P_AddParticle, VU0 programs) versus the 4.9M budget, and whether the VU1/DMA waits
    are charged as EE cycles. Then: native 0x220 variant 0x21d8 (interpreted, ~6 kicks a frame in some
    fights; uses FSAND), the tap copy in enginetex::append (~5% of the worker), gpuFx on another thread.
  - 2026-12-31: the guest-time lead is done in item 52 (EE cycle rate, 50% in host-clock mode): mash 60 on the
    laptop with the thread on.
- [ ] **52. Guest time in the ice spell mash (EE cycle rate).** OWNER AGENTS. Goal: mashing the ice spell in
  s14:3 holds 60 efps on the laptop in both renderers without changing game speed elsewhere. **Gate:** regress
  --win 10/10 (det 336/336); laptop A/B vs main (mash, both renderers: efps mean/min, busy, vblanks per frame);
  Kelethin and cave walks cover the same ground in the same wall time; audio and cutscenes in sync.
  PROVISIONAL 2026-12-31 (agent/guesttime, vendor agent/guesttime).
  - Measured (FPLOG token `gtime`: guest cycles per engine frame split into generated code, idle skips,
    catch-up jumps and pace waits, plus the top charged guest pcs; `ppos`: player 1 position each second).
    No VU1/DMA/VIF/GS wait is charged as EE cycles: every guest cycle comes from the generated code's
    instruction counts (eeCharge of the whole function at entry, loop bodies at back edges) or from idle
    skips. Laptop mash at the old rate: 5.2-7.2M generated cycles per engine frame against the 4.9M vblank
    (100% of frames over), idle 0, 1.3-1.6 pace waits and 8-12 ms asleep per frame, 1.26-1.49 vblanks per
    frame, 41-48 efps. The cost is world collision and drawing for the ice chunks and particles, not the
    spell's own code: worldFindHeight 12%, drawWorldPolyset 12%, worldFindPointHeight 9%, vqDecompress 8%,
    worldClipCubeToFrustum 7%, drawSingleParticles 3%, P_AddParticle 2%, reloadDMA 2% (a 622-instruction
    function charged in full on each of ~96 calls a frame). Kelethin idle fight: 2.7M per frame.
  - Fix: `HALOGEN_EE_CYCLE_RATE=P` (vendor EeScheduler): in host-clock mode generated code is charged P% of
    its instruction count (an EE overclock, as PCSX2's EE cycle rate), default 50, 100 = old behaviour.
    Det mode (HALOGEN_DET) and runs without HOSTCLOCK never scale. Guest time per vblank stays one vblank
    (idle skips and catch-up fill it), so the IOP, timers and T0 (max of wall and guest) keep wall time;
    the engine's 60 fps mode steps the AI once per engine frame, so game speed follows efps.
  - Laptop at 50%: mash 2.6-2.75M per frame (p95 3.1M), 0 pace waits, 1.00 vblanks per frame, 59.99/59.81
    even with gtime on (rows r6.52).
  - A/B, laptop, back to back under one lock hold (main = halogen-windows-host.emitgpu-main.exe): mash
    enhanced main 51.20/49.33, 47.50/36.19 (busy p50 10.3/13.1 ms, vb 1/2 = 2173/571, 1308/1005, 322/335
    pace waits per 300 vblanks) -> branch 59.99/59.86, 59.99/59.82 (busy 11.4/12.4, vb 1/2 = 3310/2,
    3275/22, 0 pace waits). Original renderer main 43.35/36.67 (vb 1/2 = 1267/1025) -> 51.47/47.86
    (2290/514, 0 pace waits): what is left there is host cost (EE busy p50 19.2 ms), not guest time.
  - Game speed: Kelethin s10:0 walk (present-keyed pad) rate 100 vs 50: same route at the same 2 s marks,
    path 2337 vs 2365 units, 59.8/60.0 efps; cave s04:1: path 1749 vs 1748, same endpoints at the same
    seconds. Audio: 150.0 s of samples in 150 s wall in every run, underruns 3-10 per run on both sides.
    Boss cutscene (s14:3 pad_walk): 1472 engine frames over wall 65-90.1 s, as main's 1473 over 65-90.2 s.
  - Gates: regress --win 10/10, det 336/336 identical (r6.36 A82). Not checked: FMV movies (they pace on
    vblanks, which stay wall-clock) and menus at 50%.
  - NEXT: the original renderer's host cost in the mash (EE busy 19 ms); an owner playtest of the 50%
    default (menus, movies).
  - WAITS ON OWNER (2027-01-01, Codex, supervised): the owner playtest of the 50% EE cycle-rate default
    (menus at 50%, movie pacing). Every gate clause above is measured; the FMV clause is vacuous for CoN
    (no PSS movies are ever called, item 41); det/replay/sigdb/smoke/gclock re-passed on the current tree
    (r6.36 A100/A101), and --win is at merge per the standing rule.
- [x] **50. paraLLEl stall with the VU1 thread.** OWNER AGENTS. TICKED 2027-01-01 (Codex, supervised). With `HALOGEN_VU1_THREAD=1` (on in play.bat since
  8edb24e) the original renderer (GPU_DRAW=0, or the window after F9 / a held SELECT) froze for good on the laptop
  (gs_wait 98%, item 49 A3). **Gate:** laptop, thread on, s14:3 and s04:1, original mode and a run that switches
  renderer mid-run, 10 minutes each, no permanent stall, 3 repeats; regress --win 10/10, det 336/336.
  - A1 2026-12-31 (agent/vu1pgs): cause and fix (native-render.md "paraLLEl stall with the VU1 thread"). The GS
    producer (EE, VU1 worker or tap worker) waited up to 200 ms per transfer over the 24 MB host queue cap while
    holding the GS state mutex; the host thread, the only one draining, was blocked on that mutex in its core step
    (`latchHostPresentationFrame`): a livelock, permanent with the thread (the worker retakes the mutex at once),
    10-60 s without it (the t 15-30 stall in A3). After 20 ms over the cap the producer now drains the queue into
    paraLLEl itself (51c432e; `HALOGEN_WINHOST_SELFDRAIN=0` old). Laptop s14:3 GPU_DRAW=0 thread on, same exe:
    9.28/0.10 efps (frozen from t 17) -> 59.59/56.36. Vendor a53f45c: `vu1thread::waitDrained` counts its waiters
    (one bool let a second waiter sleep forever); one EE freeze in 1 of 6 runs of GPU_DRAW=1 GPU_PRESENT=0 with the
    thread before it, 0 of 4 after (not proven to be that bug; FPLOG `stalldump` prints all stacks if it recurs).
    FPLOG token `f9everyN` is the offscreen F9 test (switch every N presents).
  - Gate runs (laptop, final exe, 600 s each, efps mean/min over t >= 30 s; F9 runs switch every 30 s, s14 casts
    every 2 s with GODMODE=2): s14:3 original (GPU_DRAW=0) 59.91/53.16, 59.88/54.44, 59.91/55.37;
    s14:3 F9 switch 59.50/36.53, 48.82/38.97, 59.66/35.71; s04:1 original 53.09/35.62, 43.84/29.82, 55.80/34.89;
    s04:1 F9 switch 51.73/32.40, 28.75/15.37, 34.04/15.77. 12/12 with no paraLLEl stall (gs_wait max 63.7%,
    recovers); the cave original runs self-drained 979-3568 times each. After merging origin/main
    a6c4242, one repeat: s14 original 59.88/55.76, s14 F9 59.56/35.58, s04 original 53.37/35.50, s04 F9 29.31/20.72.
  - Regress --win 10/10, det 336/336 identical: build-render/runs/regress/20261231-190851_vu1pgs2, and after
    merging origin/main a6c4242 (emitgpu) 20261231-205034_vu1pgs3.
  - OPEN: the cave with GPU_DRAW=1 and the thread (F9-switch runs) settles into 3-4 vblanks per engine frame
    (pace ef_int 1.0 -> 3.8, efps 12-20) after t 240-550 and never recovers, EE busy 14-20 ms, gs_wait ~1%,
    FINISH late 0, VU1 frame-end waits flat: the EE idles, so not the GS feed. Seen in 5 of 6 such runs (two of the
    gate's three, the merged repeat, two earlier), 1 of 1 thread-off control did not. GPU_DRAW=0 runs
    with the thread and the thread-off F9 control (44.25/31.31, EE-bound 23 ms) stay at ef_int 1.0-1.9. Next:
    FPLOG `ftdist` / `[tstep]` (fps_mode.cpp) on such a run to see whether T0 (HOSTCLOCK max(wall, guest)) or
    lfvb drifts; compare item 30's cave degradation and item 51's finding (EE sleeping in pacing, guest
    clock ahead of wall time).
  - A2 2027-01-01 (agent/cavef9): re-run on main ebee53e (cycle rate 50%), FPLOG gtime/ftdist/tstep/ppos:
    s04:1 F9 switch 55.02/36.16, 55.72/36.91, 35.47/24.07 (the third degraded: 24 efps from t ~300 to the
    end); plain GPU walk 60.00/59.73; s04 original 39.99/31.18; s14:3 F9 59.78/37.95. Not a pacing latch:
    in the degraded run the pad walk pins the player at (2400, 780) facing a lava field, and gtime shows
    11.7M generated guest cycles per engine frame (2M elsewhere), 100% of frames over the 4.9M vblank,
    2.8 pace waits (20 ms asleep) per frame, 2.44 vblanks per frame. 1.87G of the 2.89G guest cycles per
    10 s are `smoothPatch` 0x178840's inner loop. The level has 48 water sim buffers; `drawWaterPatch`
    keeps them in an LRU and re-inits a patch that has none with smoothPatch (~134K charged cycles); with
    ~120 patches in that view nearly every draw missed. At the old 100% rate that is the 3-4 vblanks per
    frame above; which runs reach the spot is pad timing, not renderer or thread (native-render.md "Cave
    slowdown: water sim buffer thrash").
  - Fix (46c12db): smoothPatch in C++ (`src/native/water.cpp`) with the PS2 float helpers, charged 2000
    cycles; on with HALOGEN_HOSTCLOCK, off with HALOGEN_DET; `HALOGEN_NATIVE_WATER=0` old, `=check`
    compares each call: 34260/34260 identical in a forced thrash (Linux). FPLOG `water` logs draws and
    misses per frame; `HALOGEN_WATER_POOL=N` caps the pool (test). Laptop pool-16 A/B, s04 F9, 300 s:
    original 4.6-5.8M cycles per frame at 38-47 misses, up to 100% of frames over, 0.9-1.3 pace waits;
    native 1.0-1.9M at the same misses, 0 over, 0 pace waits.
  - Gate runs (laptop, native exe, 600 s): s04:1 F9 switch 52.67/35.57, 53.63/35.61, 50.79/35.31 (ef_int
    max 1.37 / 1.35 / 6.44 at the first switch's shader compiles, frames over the vblank max 9%); plain
    GPU walk 60.00/59.81; s04 original 37.75/29.33; s14:3 F9 59.78/39.18. None of the three F9 runs walked
    into the lava view (misses 0.1 per frame max), so the gate shows no regression; the heavy view itself
    is covered by the pool-16 A/B. Regress --win 10/10, det 336/336 identical:
    build-render/runs/regress/20270101-003554_cavef9.
  - Left: the min ~35 in F9 runs and the s04 original mean 38-40 are the original renderer's host cost in
    the cave (EE gs_wait 57-59%, host step 52-54%, paraLLEl), not guest time.
  - A3 2027-01-01 (Codex, supervised): current-tree confirmation on HEAD 09726c8 + uncommitted 39l edits
    (exe md5 6c95ed2ae39fe40d9135086a326d3715, staged as halogen-windows-host.r46.exe), VU1 thread on,
    HOSTCLOCK=1, FPS_MODE=60, 600 s each, logs /tmp/r50/. s04:1 F9 switch (GODMODE=1): 42.73/17.31 busy 24.67,
    gsw max 90.5%, capwaits 7983 selfdrains 134 -- the walk reached the lava view this time (ppos
    2354.2,772.8,39.0), water misses 0.0/frame, gtime gen mean/p95/max 1.91/2.01/2.45M, over-4.9M 0%,
    0 pace waits: host cost of the heavy view under enhanced+F9, no stall and no thrash (the old tree's gate
    refs never entered that view; this tree walked into it with the native water fix and stayed guest-paced).
    s04:1 original: 36.57/28.17 busy 27.03 gsw max 68.4% (gate ref 37.75/29.33 busy 26.07, matches).
    s14:3 F9 GODMODE=2: 59.79/37.50 busy 11.88 selfdrains 0 (gate ref 59.78/39.18, matches). s14:3 original:
    59.92/57.33 busy 11.61 gsw max 6.0% capwaits 25 selfdrains 21 (gate refs 59.91/53.16, 59.88/54.44,
    59.91/55.37 -- min is better than every ref). No permanent stall in any of the four (capwaits recover,
    gs_wait never pinned). regress det PASS on the current tree twice (r6.36 A100/A101, 11/11); --win at
    merge per the standing rule.
  - Checkpoint: TICKED 2027-01-01 (Codex, supervised). The stall fix (51c432e) and the native-water fix
    (46c12db) are both in HEAD; the four gate configs re-run on the current tree match the old tree's
    numbers or better (above). The OPEN item's 3-4 vblanks/frame degradation is explained by A2 (lava-view
    water thrash) and does not appear here (over-4.9M 0%, 0 pace waits in the run that reached the view).
    Remaining host-cost observation (the "Left" note above) stands: original-renderer efps in the cave is
    paraLLEl-bound, ~36-40 mean, not a stall. A second confirmation set was queued behind the owner's
    pgscost lane and cancelled before it started (a sleeperblade run must hold /tmp/halogen-blade.lock for
    its whole duration and the queued script did not); the gate refs above are from the same fix on the
    pre-merge tree, and runs are nondeterministic.
- [x] **49. Boss cutscene slowdown and ground tile shading.** OWNER AGENTS. TICKED 2027-01-01 (Codex, supervised). Owner laptop playtest 2026-12-31
  (play-fight.bat, enhanced): (1) walking NW from the s14:3 save stone into the boss cutscene slows down a lot;
  the original renderer runs well there; (2) the lighting of the square ground tiles is inconsistent from tile
  to tile and changes over time in the enhanced picture. **Gate:** regress --win 10/10 (det 336/336); laptop
  A/B through the cutscene (main vs branch, same script): efps mean/min and busy_ms; G/H ground pairs before
  and after.
  - A1 2026-12-31 (agent/bossground): tile shading. World polysets share meshes (Faydark ground tiles: one mesh
    key drawn 2-9 times per frame with different STROW). captureGpu picked each draw's kick (colours, texture
    state) by exact clip rows + STROW, else the key's LAST kick. Linux probe (s14:3 boss walk, GPU_PROF=2):
    while the camera moves 100% of draws missed (45900/45900 per 300 captures) and took another tile's
    lighting; static camera 0 misses. Cause: the kicks at a frame end are the PREVIOUS frame's list (kick
    clip rows == last frame's item rows in 99.6% of moving draws, 31538/31712), so this frame's items never
    match. Fix (ac68be7): GPU world draws use the previous frame's items (the list the VU1 ran; the same
    frame as the skinned models, fx and HUD, which already came from kicks), kick chosen by STROW then
    nearest clip rows. Probe after: 52500/52500 exact matches per 300 captures, 0 fallbacks.
    HALOGEN_GPU_DRAW_PREV=0 restores this-frame items. Pairs (desktop winbridge, s14:3 walk2 pad
    `2900:LY=0+LX=0/16000`, stamps 12300-12307): before (main, Codex r6-39h-v2g2) shows square light patches
    in H, after none (owner's frame_N_H = paraLLEl, _G = enhanced). gvh_score walk2 median 0.4363 -> 0.4450
    (different fight moments; not a discriminating score). regress bossground --win 10/10, det 336/336.
  - A2 2026-12-31: cutscene EE cost. Linux NORASTER through the cutscene (t 60-85 s): busy 6.4-9.1 ms
    enhanced (capture every frame) vs 4.3-5.8 ms original; desktop Windows (winbridge, fps 60, no cutscene
    fired) 7.5 vs 5.5 ms per frame, sampler: native VU1 + emit 5050 vs 2515 samples (the wide world:
    HALOGEN_DRAW_DISTANCE widens the cull with GPU_DRAW), tap feed 6%. The laptop is ~2.5x the desktop, so
    enhanced sits near or over 16.7 ms there. The cutscene fires in about half the runs of the pad_nw6 walk.
  - WAITS ON LAPTOP: the laptop A/B (main vs branch exe through the cutscene) and a laptop sampler profile of
    the cutscene in enhanced mode; the owner's session (one halogen-windows-host.exe) ran all through
    2026-12-31 09:55-11:30, so no laptop run was made. Script: /tmp/bossground/blade_run.sh (private card copy).
  - NEXT LEAD: a laptop profile with FPLOG=1,gpulive,texstream,samp; worldpop measured 51-60 efps in the
    cutscene offscreen WITHOUT gpulive, so the window's per-frame render/handover is unmeasured. A save beside
    the boss arena would make the cutscene fire every run.
  - Checkpoint: TICKED 2027-01-01 (Codex, supervised). Both playtest points have evidence: tile shading fixed
    by ac68be7 (probe: 45900/45900 moving-camera mismatches -> 52500/52500 exact, winbridge G/H pairs at
    stamps 12300-12307 with no square light patches; A1), cutscene cost quantified by A2 (enhanced busy
    6.4-9.1 ms vs original 4.3-5.8 on Linux, ~2.5x on the laptop), and the laptop A/B through the cutscene
    was run by agent/icespell on 2026-12-31 (rows r6.49 A3 under item 48: main 58.96/54.87, branch
    59.73/59.08, VU1 thread on 59.89/59.09 busy 6.8 -- play.bat default since 8edb24e), so the WAITS ON
    LAPTOP note above is superseded. regress bossground --win 10/10 det 336/336 on the fix; current tree
    det PASS twice (r6.36 A100/A101); --win at merge. The NEXT LEAD stands as an optional profile, not a
    gate: per-frame window render/handover through the cutscene on the laptop, and a save beside the boss
    arena to make the cutscene fire every run.
- [ ] **48. Ice spell slowdown.** OWNER AGENTS. Owner playtest 2026-12-31 (laptop, s14:3): mashing the ice spell
  (O / CIRCLE, keyboard F; FrostStorm) slows both pictures. **Gate:** mashing holds 60 efps on the laptop in both
  renderers, VU1 thread off; regress --win 10/10. PARTIAL 2026-12-31 (agent/icespell): busy -20%, gate not met:
  laptop mashing still runs 39-46 efps (busy 21-25 ms), about 2x the desktop's cost per frame.
  - Measured (desktop Windows, offscreen, HOSTCLOCK replace FPS_MODE=60 wide, CLASSIC_WARM=0 as on the laptop,
    thread off; pad: CIRCLE every 40 host frames, HALOGEN_TEST_GODMODE=2 keeps energy full): ~1000 kicks of 0xc0
    per engine frame, 58k fx triangles. Main-branch profile: 0xc0 11%, emit 8%, gpuFx 10%, msvcrt copies 9%,
    interpreted VU1 programs ~12% (the weapon swoosh overlay 0x3cf0: 36 kicks a frame at ~75 us each on Linux, 2.7
    ms per frame), resetScheduler per kick ~1%. A third of the tap feed is PATH3 texture uploads (~42 a frame).
  - Changes (all default on): PATH1 particle trim while the Vulkan picture is shown (gpuFxTrim, HALOGEN_FX_TRIM);
    sprite corners expanded on the host (HALOGEN_FX_SPRITES=2 checks: 983k kicks, 0 differ); GS::getContextRgbaq
    instead of the debug snapshot per kick; emit skips unread model screen positions under the trim; no gpuFx /
    emit GPU copies while the host takes no frames (F9 original in the window); native VU1 0x3cf0, 0x130, 0xd0,
    0x140, 0xa0 (NATIVE_VU_CHECK 1.57M + 1.05M kicks, 0 mismatches); VU1 resetScheduler only before
    interpreting; SSE sticky flags in a local. Test switch HALOGEN_TEST_GODMODE=2 also refills energy (+0xc4/+0xc8).
  - Desktop A/B, main exe vs this branch, back to back, GODMODE=1 (finite energy), casting window t 30-55 s
    (efps mean/min, busy ms): enhanced (gpulive) 52.66/47.54 12.20 -> 55.09/49.89 10.32; original (GPU_PRESENT=0,
    no takes, as the window after F9) 53.22/49.03 12.10 -> 53.68/50.49 10.90, whole 150 s busy 11.30 -> 8.83.
    Sustained casting (GODMODE=2) busy 14.24 (trim only) -> 12.04. Desktop efps is GPU-bound (LLM in VRAM).
  - Laptop A/B (i7-9750H), main exe vs halogen-windows-host.icespell.exe (5cd1b14), back to back, same pad, GODMODE=1,
    150 s; casting never stopped in these runs (~830 0xc0 kicks per frame throughout). efps mean/min, busy ms:
    enhanced (gpulive) t 30-55 36.72/29.37 27.23 -> 39.63/29.62 22.76; t >= 30 37.75/29.37 26.53 -> 45.72/29.62
    21.27. Original (GPU_PRESENT=0, no takes) t 30-55 34.45/24.98 29.56 -> 42.18/29.73 23.66; t >= 30 35.42/24.98
    28.31 -> 39.04/29.53 25.25. Logs /tmp/icespell/lap_ab2_*.log.
  - Regress --win 10/10 (build-render/runs/regress/20261231-124418_icespell); det 336/336 identical to integ16.
  - Left: 60 needs another ~8-10 ms per frame on the laptop. 0xc0 itself (exact VU flags, ~13% of busy), emit
    lighting (~9%), the PATH3 texture copies (arbiter queue + tap batch, ~42 uploads a frame), interpreted 0x3cd0
    and 0x210 fallbacks; the VU1 thread (off, fire smears) remains the larger lever.
  - 2026-12-31 (item 51): with the thread on the host side is a third cheaper (EE 14.6-16.3 -> 10.3-11.2 ms,
    worker 19-20 -> 13 ms) but mashing still runs 45-50 efps: the frames now wait on guest time (EE pacing
    waits at 91% of vblanks), not on the host. Thread off stays at 30.
  - A3 2026-12-31: laptop A/B (offscreen, FPLOG=1,gpulive,texstream[,samp], s14:3 pad_nw6, 140-170 s,
    efps mean/min over t >= 30 s; rows r6.49 A3). The cutscene fired in 3 of 16 runs; inside it main enhanced
    ran 58.96/54.87 (busy 10.4), the branch 59.73/59.08 and with the VU1 thread 59.89/59.09 (busy 6.8): the slow part is
    the fight on the way there (Goblins, busy 20-22 ms in both renderers; original mode 44-48 efps where
    paraLLEl did not stall). Branch enhanced, thread off: 43.84/39.39, 54.52/39.49, 56.48/40.55, 56.39/44.67 (busy
    13.9-20.8); thread on (HALOGEN_VU1_THREAD=1): 59.82/57.63, 59.88/59.26, 57.13/46.25, 59.77/56.92,
    59.00/50.64, 59.62/53.20, 59.71/56.42 (busy 9.4-12.9). Laptop sampler, thread off: emit self 13.5% of busy, native
    VU1 18% incl, interpreted VU1 12% (0x3cf0 overlay most of it). No smear: thread-on G/H pairs at stamps
    2900-2903/6000-6003 score 0.4486 vs 0.4542 thread off, pictures aligned (/tmp/bossground/blade/pT_*).
    Fix: play.bat turns the VU1 thread on in the fast path (8edb24e). Original mode (GPU_DRAW=0) with the
    thread stalled paraLLEl for good at t 65 (gs_wait 98%, the known desktop-cave stall); without it
    paraLLEl also stalled at t 15-30 but recovered, so play-original.bat stays off and F9 in a thread-on
    window may hit that stall (open).
  - A4 2026-12-31 (agent/vu1pgs): mashing with the VU1 thread on, laptop, s14:3 pad CIRCLE every 40 frames,
    GODMODE=2, 150 s, efps mean/min over t >= 30 s, busy ms: enhanced (gpulive) 49.11/42.92 15.39; original
    after F9 (GPU_DRAW=1, GPU_PRESENT=0) 48.50/46.31 12.36; GPU_DRAW=0 53.98/44.05 12.70. Same exe, thread off:
    enhanced 35.05/29.83 23.56, original after F9 32.63/29.51 28.38. Logs /tmp/vu1pgs/ice_*.log. The first
    thread-on F9 run froze the EE (item 50).
  - NEXT LEAD: the paraLLEl feed stall with the VU1 thread (needed before F9 is safe); per-vertex lighting
    of world polysets on the GPU (emit's biggest leaf); native 0x3cf0. A save beside the boss arena would
    make the cutscene fire every run (3 of 16 here).
  - 2026-12-31 (item 51): per-vertex lighting of world polysets and models now runs in the vertex shaders;
    laptop walk with the thread on 59.85/58.78, worker 3.6 ms per engine frame (main 6.7-7.5).
- [ ] **53. macOS windowed host.** OWNER AGENTS. hosts/desktop (SDL2 + Vulkan) native on the MacBook (M1 Pro,
  macOS 15.8, Apple clang 17) in a window through MoltenVK (LunarG SDK 1.4.370.0), 60 engine fps in Kelethin
  enhanced. PARTIAL 2026-12-31 (agent/macwin, vendor agent/macwin): enhanced and the paraLLEl-GS picture both
  run and hold 60; the guest-clock (original) path crashes the guest at ef 851.
  - Build: `cmake -S . -B build-desktop -G Ninja -DCMAKE_BUILD_TYPE=Release -DRECOMP_DIR=... -DCMAKE_PREFIX_PATH=
    $VULKAN_SDK` plus the desktop-configure flags; `ninja halogen-desktop` (SDL2 from Homebrew was picked up).
    Fixes: Granite util/timer.cpp uses clock_nanosleep (absent on macOS): hosts/desktop/macos_granite_compat.h
    is force-included into granite-util on APPLE only; vendor ps2_fpenv.cpp includes <ucontext.h> only for the
    x86 trap handlers; vendor ps2_prefault.cpp finds the exe's __TEXT via getsegmentdata on Apple (no link.h /
    dl_iterate_phdr); src/native/ee_sampler.cpp's non-Linux arm gains the attachWorker no-op (the sampvu hook
    from item 51). platform_posix.cpp: processMem from task_vm_info (phys_footprint, resident_size).
  - Run: hosts/desktop/play-mac.sh (play.bat settings, FPS_MODE=60, `kelethin` / `cave` shortcuts). The SDK is
    not system-installed, so the launcher sets DYLD_LIBRARY_PATH and VK_ICD_FILENAMES=MoltenVK_icd.json
    (HALOGEN_MAC_ICD=kosmickrisp picks Mesa's ICD, untested). A window opens from an ssh session while the
    owner is logged in. Retina: SDL_WINDOW_ALLOW_HIGHDPI on APPLE (HALOGEN_MAC_HIDPI=0 off), swapchain and
    Vulkan renderer at 2560x1792 for the 1280x896 window.
  - MoltenVK: Granite already sets portability enumeration/subset; paraLLEl-GS needed no change. First run
    showed 16-37 "Stalled compile" pipelines of 0.15-1.05 s each in the first 30 s (MSL + Metal compile); later
    runs 0 (Metal's shader cache). A persistent VkPipelineCache would cover a cold cache.
  - Numbers (window, Kelethin s10:0, FPLOG 5 s rows t=35-96): enhanced 2560x1792 efps mean 59.87 min 59.57,
    busy_ms 4.05 (max 4.18); enhanced repeat 59.93/59.66, busy 4.03; paraLLEl-GS picture (HALOGEN_GPU_DRAW=0)
    efps 60.00/59.80, busy 3.39, pps ~54. Audio via SDL 48 kHz: underruns only during the load.
  - Pictures: screencapture from ssh has no Screen Recording permission (wallpaper only), so correctness is from
    an offscreen run (`--png-dir`, HALOGEN_WINHOST_PGS_IDLE=0): G (enhanced, 1920x1080) and H (paraLLEl-GS,
    640x448) at presents 2900-2901 viewed, both the Kelethin platform scene, matching the Windows pair.
  - OPEN: HALOGEN_HOSTCLOCK=0 (play-original settings, and guest clock alone on the fast path) crashes the guest
    right after the load-save title menu (MC_LoadGameBrowser): `[guest-branch:missing-target] DirectJump
    target=0x19c` at ef 851/852 every run; HOSTCLOCK=1 never does. Not checked off the Mac (regress has no
    guest-clock desktop smoke). FIXED by item 54 (load-save hook, not the Mac). OPEN: the window's picture itself wants an owner glance; keyboard/pad input
    not exercised by the agent.
  - Linux note: hosts/desktop/main.cpp references eesamp::attachWorker (sampvu) but src/native/ee_sampler.cpp's
    Linux arm does not define it either, so the Linux halogen-desktop link is expected to fail at main.
- [x] **54. Guest-clock --load-save crash at 0x19c.** OWNER AGENTS. TICKED 2026-12-31 (agent/guestclock). Without
  HALOGEN_HOSTCLOCK (the guest clock, play-original.bat), every `--load-save` run jumped to missing target 0x19c
  right after the title menu (ef ~851, every save, Linux/macOS/Windows; PARKING r6.39d and r6.39g side finding).
  - Root cause: src/load_save.cpp, not the clock. The runFrontEnd hook called the original and then acted as if
    it had returned, but generated code yields at calls and backedges and returns early with the resume pc
    inside. On the guest clock every hooked call yielded (5 of 5 probed: pc 0x165e10, 0x193538, 0x3044fc,
    0x191300), and the host's nested MC_LoadGameBrowser call yielded too (at pushPause 0x25b970); callGuest then
    restored pc, leaving MC_LoadGameBrowser's frame on the stack and runFrontEnd's epilogue loading $ra from
    the wrong slot (0x19c, sp 0x1fffc40, crash reached via drawTexture's return). The host clock only made the
    first segment finish more often. runBrowser's "force v0 after the original" had the same flaw.
  - Fix: both hooks act at entry only. runFrontEnd: after 30 stable title entries the guest is sent into
    MC_LoadGameBrowser(0, 1) with $ra = runFrontEnd's entry; the return lands in the hook, which restores the
    caller's $ra, sets attemptLoadGame and runs the frame (the game's own order at 0x1c8ed8). runBrowser:
    once the slot lists, return 1 with browserSlot set without running that frame.
  - Gate: 5 min guest clock, no missing-target. Linux headless plain config: s10:0 play mode v1310, ef 2154 at
    t 281; s04:1 v1498, ef 2264; s14:3 v1489, ef 2648 (plain config is ~4 efps there); plain boot ef 13674
    (51 efps) (/tmp/gc/f_*.log). Windows desktop (winbridge, FPLOG only): s10:0 ef 17146 at t 296 (58 efps),
    s04:1 ef 10436 (31), s14:3 ef 14556 (43) (/tmp/gc/win_gc_*.host.log). Pre-fix binary on the new smoke:
    missing-target 1, no play mode (/tmp/gc/old_gclock.log).
  - Regress: new `gclock` check (default on, runs beside det): s10:0 guest clock 120 s, pass = play mode,
    no missing-target, engine frames advancing over the last 15 s. `tools/regress.sh guestclock --win` 11/11
    (the usual 10 plus gclock), det 336/336 identical, replay 776/776, win s10:0/s04:1 60.0 efps.
- [ ] **58. Original renderer widescreen.** OWNER AGENTS. Owner, 2027-01-01: the original renderer only outputs
  4:3 and a maximized 16:9 window stretches the whole picture. Goal: never stretch (pillarbox 4:3), and real 16:9 in
  the original renderer the way PCSX2's widescreen patches do it (the game renders a wider view, anamorphic, shown
  stretched), HUD and 2D kept 4:3-correct; default on when the window is wider than 4:3, HALOGEN_PGS_WIDESCREEN=0 off.
  **Gate:** regress --win all pass, det 336/336; frame pairs in s10:0, s04:1, s14:3 (sides are scene content, HUD
  correct); the 4:3 path identical with the setting off. PROVISIONAL 2027-01-01 (agent/pgswide; vendor parallel-gs
  agent/pgswide, PS2Recomp unchanged).
  - Projection: hooks on worldSetViewMatricies and P_DrawParticles scale the two x-scale floats PCSX2's patch
    rewrites (viewScaleX gp-0x797c, particleScaleX gp-0x790c) by (4/3) / aspect for the call; the item-34 side-plane
    hook widens the cull (now also for paraLLEl). HUD: paraLLEl squeezes the non-z-tested primitives drawn into the
    3D target after its first z-tested one (not full-width sprites, clears, or shimmer copies); a list with a
    textured backdrop before the 3D (status screen) stays 4:3. ScanoutResult::anamorphic tells the host which
    frames are wide; every window blit fits 4:3 or the wide aspect, never stretched. Details: native-render.md
    "Original renderer widescreen".
  - Frames (desktop offscreen, /tmp/pgsw/view): sbs_s10_2900.png, sbs_s04_2600b.png, sbs_s14_12300.png (enhanced G |
    original wide H shown 16:9 | original 4:3); status screen wide run shown 4:3: /tmp/pgsw/win_wst2/frame_003410_S.png.
  - 4:3 path: Linux feed replay of a Kelethin recording, main vs branch with the setting off, 11/11 PNGs identical.
  - Regress --win 12/12, det 336/336 identical (build-render/runs/regress/20270101-132140_pgswide, row A108).
  - Left: the laptop windowed check (owner, or agent/livewin's recipe); floating 2D drawn at projected places
    after the 3D would be squeezed twice (none seen); SSAA and backbuffer promotion do not raise the scanout
    resolution for this game (it downsamples 1280 -> 640 with sprites), so the stretch stays as soft as 4:3 upscaled.
    The enhanced renderer's 4:3 status screen is unchanged (its backdrop is a 4:3 picture; a wide one needs art).
- [x] **56. M2: every hook found by signature.** OWNER AGENTS. TICKED 2027-01-01 (agent/sigs). The native layer
  writes no guest address: 151 named entries (hooks, stub ranges, return addresses, range ends, data, struct
  offsets; 126 were constants) plus the 783 live grind overrides are the registry in `tools/sigreg.py`; `sigdb.py
  profile` derives a recipe per entry on CoN (masked-window hash, jal anchor, gp/lui decode from a signed anchor,
  immediate, context hash) into profiles/SLUS_205.65.json (names, offsets, addresses, 64-bit hashes; no code words).
  `src/native/profile.cpp` re-finds all 1012 recipes (934 + 78 anchors) in the ELF at load (37-45 ms; the JSON is
  also compiled in for hosts without profiles/) and logs `ok 1012/1012 (...; hard-coded 0; ...)`; no fallback
  constants. Grind overrides install only where signature and exact body hash verify. Details, inventory and the
  robustness report: docs/engine-signatures.md "Every address by signature".
  - A1 2027-01-01: registry + recipes -> `sigdb.py check` 934/934 exactly once at the reference address, 0 literals
    of registry addresses in native sources (the check also fails on a stale profile).
  - A2 2027-01-01: `tools/regress.sh sigs --win` 11/11 (results.tsv r6.36 A96); det 336/336 identical and byte-equal
    to the integ26 baseline; replay 776/776; win host `built-in ... ok 1012/1012`, s10:0 60.0 / s04:1 60.17 efps.
  - A3 2027-01-01: `sigdb.py robust`: shift 1010/1012, datashift 1011, gpoff 1012, relink 869 (141 span sigs +
    3 raw fragile); beta 8-20-03 483/1012, demo 793/1012, Demon Stone 51 (SDK only); 1 false positive (demo memFree).
  - Left for M3: grind bodies (7897 CoN literals; body-gated), struct offsets inside native rewrites, vendor probe
    tables, game-id strings; cross-build matching needs fuzzy anchors plus a call-graph check at load (struct
    layouts differ between builds); after a merge that adds a grind override run `python3 tools/sigdb.py profile`.
- [ ] **55. Original renderer cost on the laptop.** OWNER AGENTS. Goal: the original renderer (paraLLEl-GS) holds
  60 efps on the laptop in the cave (s04:1 walk, was 38-46 mean, lows 30-37) and in the s14:3 ice mash, VU1 thread
  on, HOSTCLOCK. **Gate:** regress --win 11/11 (det 336/336); laptop A/B back to back vs main, cave and mash, GPU_DRAW=0
  and F9-style (GPU_DRAW=1 GPU_PRESENT=0): efps mean/min, gs_wait, host step; paraLLEl frames identical.
  PROVISIONAL 2027-01-01 (agent/pgscost; vendor parallel-gs agent/pgscost, PS2Recomp unchanged).
  - Measured (FPLOG token samphost: the sampler on the thread that feeds paraLLEl): the default feed (GSLOCK 2,
    the host thread drains each step) was a lock convoy. The EE waits for gsQueue space inside
    GS::processGIFPacket, holding the GS state mutex; the host thread, the only drainer, blocks on that mutex in
    halogen_core_step (latchHostPresentationFrame) 27-50% of the time, until the EE self-drains after 20 ms.
    Slow phases: host step 53%, gif 33%, sleep 12%; EE gs_wait 58%. The old feed thread (GSLOCK=3) lifted the
    cave to 57.7/50.7 but starved presents (pps 14: the feeder holds gsMutex for a whole 24 MB batch).
  - Fix 1 (host, default GSLOCK 4): a feed thread is paraLLEl's only feeder. A present queues its vsync (regs +
    stamp) in gsQueue and the feeder scans out at that point of the stream (the packets before the present, as
    drain-then-vsync did); it hands gsMutex to the host between packets; no EE self-drain; offscreen the feeder
    advances the frame context after each vsync, a window flushes paraLLEl before begin_frame (Granite's
    next_frame_context waits for open command buffers: an early build deadlocked there). GSLOCK=2/3 as before.
  - Fix 2 (paraLLEl, fed stream 700 MB/s, ~100K primitives a frame): CoN's tristrip layouts UV+XYZF2,
    RGBAQ+UV+XYZ2 x4, UV/NOP/RGBAQ/XYZF2 went through the per-qword dispatch: a generic PACKED vertex handler
    plus four fixed-list handlers (PGS_FAST_VERTEX=0 off); pressure flush at 32K primitives, not 4096
    (PGS_FLUSH_PRIMS=N); the per-primitive clean-state checks inlined. The optimized-handler loop count now uses
    the qwords left in the transfer (size / nreg could run past it).
  - Tools: HALOGEN_FEEDREC=PATH,A,B records paraLLEl's state and the fed stream, `--feed-replay PATH --png-dir D`
    replays it deterministically (HALOGEN_REPLAY_PASSES); FPLOG token feedtime restores per-packet feed timing
    (now off: ~1% of the feeder); HALOGEN_SAMP_DELAY / HALOGEN_SAMP_US / HALOGEN_SAMP_NPC for the sampler.
  - Frames: two laptop recordings (cave presents 2000-2240, 2.5 GB; the heaviest view 8800-9040, 2.6 GB)
    replayed with upstream paraLLEl and each change: all scanout PNGs md5-identical. Feed time, median of 6
    passes: 3863 -> 3278 ms (cave), 6902 -> 4493 ms (heavy view). The host change does not alter the stream.
  - Laptop A/B (rows r6.55 A4, main = pgscost-base, branch = pgscost-r5): cave original 300 s 52.08/37.16
    (gs_wait 22.4%, host step 21%, pps 39) -> 60.00/59.80 (gs_wait 1.7%, step 4%, pps 60); mash original
    59.79/57.60 pps 47 -> 59.89/57.68 pps 60; cave F9-style 52.19/47.12 pps 32 -> 59.94/58.64; mash F9-style
    59.28/54.23 pps 42 -> 59.33/56.63 pps 60. Regress --win 11/11, det 336/336 identical
    (build-render/runs/regress/20270101-051908_pgscost). F9 switch test (f9every600, 300 s): 29 switches,
    59.53/51.33, no stall; live PNGs (H and G) written.
  - Left: the F9-style mash is EE-bound (busy 16 ms with the tap and emit, gs_wait 2.4%); the mash's one dip is its
    first casts (t 35, busy 8.7 ms: paraLLEl pipeline compiles). Window mode with GSLOCK 4 is untested (ssh runs are
    offscreen): the shown scanout may trail the newest present by the feeder's backlog; owner playtest. Linux
    halogen-desktop links again (no-op dumpThreads), see item 53's note.
- [x] **39n. Savestates phase 1: Linux headless (Codex).** The first, Linux-only slice of item 59. In
  halogen-render (src/main_headless_render.cpp), add `--save-state FILE@EF` (save when engine frame EF ends)
  and `--load-state FILE`. Save at the frame boundary after all guest threads are parked at known waits:
  EE RAM and scratchpad, every guest thread's context and kernel objects (threads, semas, alarms, the
  scheduler), VU0/VU1 memory and registers, DMA/VIF/GIF/GS registers and GS VRAM, IOP RAM and state, SPU2,
  timers, and the native layer's caches (or drop and rebuild them on load). Document what each piece is and
  where it lives. Start with a single-threaded moment if the runtime makes that easier (e.g. at vsync with
  every thread waiting), and say what cannot be captured yet. **Gate:** save s14:3 at ef 1500 (HOSTCLOCK=1,
  HALOGEN_TEST_GODMODE=1), load it 5 times: each load runs 600 engine frames without a crash, and with a fixed
  pad script the frame hashes after load match a straight run from the same save point as closely as the
  runtime's determinism allows (report the match); det unchanged. Windows hotkeys come later (owner lane).
  - Design 2027-01-01 (Codex, supervised), A1: capture list and where each piece lives.
    File format: TLV sections (u32 tag, u64 len, bytes), magic "HLGS", version, save-time vsyncTick.
    Sections: EE RAM 32MB + scratchpad 16KB + IOP RAM 2MB + GS VRAM 4MB (PS2Memory public ptrs);
    VU0/VU1 code+data; VU1State (public state()) for vu0()/vu1(); GSRegisters, VIF0/1 regs, DMA regs x10,
    io-register map, TLB entries, EE timers, PATH3 FIFO + pending GIF/VIF transfers (PS2Memory public);
    GS frontend draw state (private -> new vendor save/load on GS); GIF arbiter queue (private -> new
    vendor accessor); EeScheduler kernel state (threads with full R5900Context, wait reason+payload,
    semaphores, event flags, alarms, INTC/DMAC handlers, ready queues, cycles, vsync fields, deadlines
    rescheduled by cycle, pending invocations; std::function payloads dropped and counted) via new vendor
    save/load; guest heap blocks + layout (new PS2Runtime accessor). Save point: a new scheduler hook runs
    the capture callback on the EE executor thread at the top of EeScheduler::run()'s loop (after
    processPendingEvents, before the next dispatch) once vsyncTick >= target - there no guest function is
    executing and every other thread is parked. NOT captured in phase 1 (documented gaps): IOP CPU/kernel/
    SPU2/module-runtime state (ps2xIOP is a pimpl composite; only its 2MB RAM is saved), VU in-flight
    latency pipeline queues, GSCpuBackend/raster internals (rebuilt from VRAM+regs), audio backend queues
    (audio may glitch after load), HALOGEN_VU1_THREAD worker queue (thread off for these runs).
    Native-layer caches: process-fresh on load and keyed to guest RAM which is restored exactly, so they
    rebuild correctly with no action. Trigger: --save-state FILE@EF (vsyncTick anchor) or FILE@+N (N engine
    frames after [load-save] play mode); --load-state FILE restores before EeScheduler::run(). Gate hashes:
    new --frame-hash mode prints one FNV hash of the 4MB GS VRAM per engine frame (drawWaitFinished hook)
    keyed by vsyncTick; compare loaded runs vs a reference run that saves-and-continues at the same point.
  - Implementation 2027-01-01 (Codex), A2: first pass, anchor corrected vs A1; the load path was still
    broken after it (two gaps fixed in A3 below). Trigger/hash anchor is the
    FPLOG engine-frame counter (drawWaitFinished entries at 0x15faa0), NOT vsyncTick: recon showed vb 1500 at
    t=25 s is pre-fight while ef 1500 (t~84 s) is mid-fight, and the gate says ef 1500. --save-state FILE@EF
    re-arms a scheduler quiescent callback until g_engineFrames >= EF, then writes; --save-continue keeps the
    run going. --load-state FILE is applied on the dispatch thread after EeScheduler::reset() and before
    run() (EeScheduler::readState asserts the executor thread); the file's save-time engine-frame count is
    restored into g_engineFrames so hash keys line up between the saving and loaded runs. --frame-hash-from/to
    EF prints "[framehash] ef=N hash=0x..." per engine frame in the window (FNV-1a over 4MB GS VRAM, computed
    at drawWaitFinished entry on the EE thread) and stops the run after the window. Vendor edits: new
    ps2_savestate.h (TLV writer/reader), EeScheduler writeState/readState/requestQuiescentCallback (+522),
    GS::writeState/readState (guest-visible draw state under m_stateMutex), GifArbiter queue save/load,
    PS2Memory EE-timer hooks, PS2Runtime write/readSavestateExtras (guest heap blocks, layout scalars,
    syscall overrides/mirrors, exit handlers - all POD). Host: src/savestate.{h,cpp} (file format + driver),
    main wiring, CMakeLists. Known phase-1 gaps as in A1 (IOP internals beyond RAM, std::function payloads
    dropped and counted, audio queues may glitch after load). Build note: ccache's dir is outside the
    sandbox write roots - build with CCACHE_DISABLE=1.
  - Findings and fixes 2027-01-01 (Codex, supervised), A3: load ran but froze at ef 1533 in the s14 fight with
    the game dialog "There is no controller in controller port 1" (WORDS.TXT 1862). Two gaps found and fixed.
    (1) Arbiter bind: in a load run m_gifArbiter/m_gifPacketCallback are NULL, so autoProcessTransfers=false
    and a direct guest CHCR store (orphan chain) is pushed to m_pendingGifTransfers but never drained -> no
    DMAC cause 2 -> reloadDMA never signals sema 6 -> thread 1 parks in WaitSema(6) forever. Fix: call
    runtime.syncCoreSubsystems() right after memory().initialize() in main_headless_render.cpp (mirrors
    PS2Runtime::initialize(), ps2_runtime.cpp:866). After it, a load of a clean probe save matched its
    straight run 100% (282/282, window ef 200..500). (2) Pad ports: the host-side libpad port state
    (open/analogMode/dmaAddr...) lives in Kernel/Stubs/Pad.cpp globals; a load process never executes the
    boot-time scePadPortOpen, so every port read came back CLOSED and the game halted asking for a pad. Fix:
    new ps2_stubs::writePadPortSavestate/readPadPortSavestate (Pad.{h,cpp}), captured in PS2Runtime extras
    (format version 2; v1 still loads with ports left closed). Vendor diff after removing every [tmp] 39n
    probe: 11 files, 888 insertions, 0 deletions (savestate capture + pad accessors only).
  - Gate run 2027-01-01 (Codex), A4: HOSTCLOCK=1 without HALOGEN_DET is wall-paced by design (vblanks at
    60 Hz wall time, EeScheduler.cpp:103; CoN T0 counts max(wall,guest), ps2_memory.cpp), so straight runs
    in the fight do not reproduce each other across processes (measured 0% hash match, save-point vsyncTick
    4168..4222) and load-vs-ref hashes are meaningless there. With --deterministic the two straight runs
    matched 46/46 and loads matched their own save source 45/45 (windows ef 1500..1545; two loads per the
    two-run rule). Full gate on the cleaned binary's save format: save s14:3 at ef 1500 (HOSTCLOCK=1,
    GODMODE=1, --deterministic), reference 601 hashes ef 1500..2100 all unique; five loads each ran 600
    engine frames EXIT=0 and matched 600/600 (100%) - logs /tmp/r6_39n_gate_ref.log, /tmp/r6_39n_gate_load1..5.log.
    Post-cleanup re-verification: straight+two loads again 100%/identical (/tmp/r6_39n_v5ref.log, v5load,
    v5load2). boot-check 39n-pad-port-savestate: 685 frames, 681 non-black, 0 exceptions, 0 lump-not-found.
    pytest: 98 passed, 2 failed (test_gen_recomp_stubs stub-count, pre-existing, see PARKING). Known phase-1
    gaps remain as in A1 (IOP internals beyond RAM, VU in-flight queues, audio queues). [keep]
  - Scope + attribution 2027-01-01 (Codex, supervised), A5: the A3(1) bind call is scoped under
    --load-state (g_haveLoadState) in main_headless_render.cpp; normal boots keep the lazy boot-stub bind.
    Gate re-verified on the scoped binary with a fresh save (/tmp/ss39n/v6ref, ef=1500 vb=1598): two
    loads 600/600 (100%) vs the straight ref and identical to each other (/tmp/r6_39n_v6ref.log, v6load,
    v6load2). det charcreate attribution: the scoped run is md5-identical 51/51 with the unconditional-call
    run (/tmp/r6_39n/frames_det vs frames_det2), so the bind call is neutral for normal boots; both differ
    from the 2026-12-30 r6.37 baseline (/tmp/r6_37/frames_det) as a consistent +2-engine-frame phase shift
    (49/51 frames best-match at +2, residual ~2e-5; levelName log f=54 vs f=58) - environmental tree drift
    since Dec 30 (profiles 23 -> 1016 signature-resolved overrides, items 56 M2/58 committed 01-01 15:23;
    Dec-31 vendor EE/VIF/GIF commits), not the savestate work: every other 39n path is flag-gated and inert
    in normal runs (vendor diff 886 insertions, 0 deletions; run-loop quiescent block guarded by
    m_quiescentCallback). Parked in PARKING.md. boot-check on the final binary (39n-scoped-bind, -r2):
    frames 659/664, non-black 624/629, GsSetCrt 1, gs_kick_lines 96, display_fbp 280, lump 0, exceptions 0
    - within the historical family (frames 660-686). Untracked new files to git-add when committing:
    src/savestate.{h,cpp}, vendor ps2xRuntime/include/runtime/ps2_savestate.h.
  - Checkpoint: TICKED 2027-01-01. Gate met on the cleaned binary: save s14:3 at ef 1500 (HOSTCLOCK=1,
    GODMODE=1, --deterministic), five loads x 600 engine frames EXIT=0, each 600/600 (100%) frame-hash
    match vs the straight ref (/tmp/r6_39n_gate_ref.log, gate_load1..5.log); re-verified after scoping the
    bind call (v6ref + two loads, 600/600 and identical). The ef 1533 freeze (arbiter bind) and the "no
    controller" halt (pad-port capture, extras v2) are fixed; det unchanged by 39n (charcreate byte-identical
    across the scoping change; the +2-ef drift vs the Dec-30 baseline is environmental, see A5). Known
    phase-1 gaps as in A1 (IOP internals beyond RAM, VU in-flight queues, audio queues). [keep]
- [x] **39o. Cross-build signature matching (Codex).** Toward M3. Item 56's registry resolves 1012/1012 in CoN
  but only 793/1012 in the US demo (CORE_DEMO.ELF) and 483/1012 in the 8-20-03 beta (bin/SLPS_251.39), because
  struct layouts and stack frames differ (player stride 0x5db0 vs 0x5da8) and a few anchors match 2-3 times;
  one false positive (demo memFree) was only caught by the call-graph check. Add to tools/sigdb.py + sigreg.py
  a fuzzy layer: anchors by call-graph shape (callers/callees already resolved), string references, and
  masked windows that also wildcard small stack/struct offsets, scored and accepted only when unique and
  consistent with the call graph; struct offsets re-derived per build from the instructions that use them.
  Report per build: resolved exact / fuzzy / refused / wrong (verify wrong = 0 with the call-graph check).
  Linux-only, offline tooling; the CoN profile and the runtime loader stay exact. **Gate:** CoN still
  1012/1012 exact and `sigdb check` passes; demo and beta counts up with 0 wrong; regress passes (--win at
  merge). Log rows in docs/results.tsv.
  - A1 2027-01-02: baseline `robust` re-run on the current tree (registry grown to 1016): beta 485/1016,
    demo 796/1016; the 1 demo call-graph disagree is g_279c60 (memFree false positive, 8-word prologue)
    -> /tmp/r6_39o/base.log, rows r6.39o A1
  - A2 2027-01-02: fuzzy layer v1 (`sigreg.cross_match`: rare weak-window candidates, string + callee
    anchors, strict zero-mismatch) -> demo 813, beta 517, wrong left 0 (g_279c60 caught) -> tsv r6.39o A2
  - A3 2027-01-02: caller-side anchors, string tie-break, context hash relaxed for fuzzy anchors, strict
    call-consistency at acceptance -> demo 818, beta 518 -> tsv r6.39o A3
  - A4 2027-01-02: drift budget 2+window/20 (struct offsets re-derived within 5%): demo 825 (+29 over
    A1), beta 526 (+41), wrong 0; identical across two runs -> tsv r6.39o A4, both_a5b.log/tsv
  - Design + numbers in docs/engine-signatures.md "Cross-build fuzzy layer (`sigdb.py xmatch`)";
    CoN self-xmatch 1016/1016 exact, `sigdb check` 938/938 + profile current, selftest 7/7.
  - Checkpoint: TICKED 2027-01-02. `sigdb.py xmatch` (sigreg.cross_match) adds the fuzzy layer:
    candidates from rare weak-window keys (stripped ELFs need no symtab), scored by loose word
    comparison (immediate drift <= 0x80 counts as a re-derived struct offset), string refs and
    two-sided call-graph edges; accepted only strict-best with zero call mismatches and bounded
    structural drift; rounds re-decode the anchored recipes as anchors resolve. The closing
    call-graph check refuses misplaced matches: demo 796 -> 825/1016, beta 485 -> 526/1016, 0 wrong
    (the 1 caught in demo is the known g_279c60 memFree false positive, now refused by the tool);
    CoN self 1016/1016 exact (registry grown from 1012), check 938/938 + profile current,
    selftest 7/7. Local regress 11/11 PASS (det 336/336, replay 776/776), "--win at merge".
    Evidence: build-render/runs/regress/20270102-112329_r6-39o-A1, /tmp/r6_39o/both_a5b.log +
    both_a5b.tsv, rows r6.39o A1-A5 in results.tsv. Residual scope (recompiled bodies with no
    candidate window) parked in docs/PARKING.md.
- [ ] **39p. Savestates phase 2: the desktop host (Codex).** Bring 39n's capture/restore into hosts/desktop
  (the Windows, Linux and macOS host): F5 saves to the per-user cache folder (states/<card>-<slot>-N.hst, keep
  the last 5), F7 loads the newest, `--load-state FILE` loads at start; a short on-screen or log notice. Also
  capture what the desktop host adds on top of the headless core: the enhanced renderer's caches can be dropped
  and rebuilt on load, paraLLEl-GS state must be re-synced from GS registers and VRAM, audio queues flushed.
  Pad hotkeys: hold Select and press L1/R1 = save/load (check they do not clash with the Select field-hold
  toggle). Test on Linux `halogen-desktop` offscreen (lavapipe is slow but fine) with a pad script that saves,
  walks, loads: frames after load must match frames after the save point as 39n showed headless. **Gate:**
  regress passes (--win at merge); the Linux desktop save/load test above; det unchanged.
- [ ] **59. Savestates.** OWNER AGENTS. Owner, 2027-01-01: tests cannot reliably reach scenes (the s14:3 walk
  to the mini-boss cutscene gets blocked by goblins). Save and load a full state at a frame boundary like
  PCSX2: EE RAM, scratchpad, CPU context of every guest thread (they run on host threads, so park all of them
  at known waits first), kernel/scheduler objects, VU0/VU1 memory and registers, DMA/VIF/GIF/GS state, IOP and
  SPU2 state, timers, the native layer's own state (meshes, texture cache, water, fps mode), and the card.
  Hotkeys in the window (e.g. F5 save, F7 load) plus `--load-state FILE` for tests. Gate: save in the s14 fight,
  load it 10 times, every load reaches the same frame hash within N frames on Linux headless; det unchanged.
- [ ] **57. Enhanced renderer in the live window: stop-motion in the cutscene, ice mash and camera turns.** OWNER
  AGENTS. Owner laptop playtest 2027-01-01 (play-fight.bat, live window, often maximized): the original renderer runs
  fine; the enhanced one "starts off great", then from the mini-boss cutscene on, mashing the ice spell and turning
  the camera, drops to "sub 10 fps", the character jumping between positions. Our offscreen runs held ~60 efps.
  **Gate:** regress --win all pass (det 336/336); laptop WINDOWED A/B vs main through the cutscene, ice mash and a
  walk: efps mean/min, pictures shown per second, presents/s, busy, gs_wait, GPU load. PROVISIONAL 2027-01-01
  (agent/livewin; vendor parallel-gs at 7f7fd6c for the item 58 merge, PS2Recomp unchanged).
  - Windowed runs on the laptop: `tools/blade_window.sh` (scheduled task in the owner's session, `/it`; maximize,
    display wake, nvidia-smi, pad file; docs/native-render.md "Windowed runs on the laptop"), `tools/blade_summ.py`.
    `HALOGEN_TEST_TELEPORT=142.4,4140.2,-116.0` + stick west fires the cutscene every run. play.bat keeps
    `logs\last.log` / `prev.log` of every owner run (FPLOG 1,ppos).
  - Cause (owner's own log and ours): efps stayed 53-60 while the window showed 2-10 new pictures per second. Each
    Vulkan picture is finished on the texture tap worker behind the frame's GS stream, one capture at a time; when
    the worker fell behind (queue at its 96 MB cap, host textures thrashing the 512 MB cap) the picture rate became
    1 / backlog. The worker was behind because world draws re-decode 2.5-3.8 GB of texels per 300 frames in these
    scenes (crops of T8 atlas pages whose content changes as tiles stream in), plus re-decodes of textures moved to
    another slot. Not the GPU (16-25% busy), not the swapchain, GSLOCK 4, lighting or the pacer.
  - Fixes (default on): captures pipelined (`HALOGEN_GPU_PIPE=4`); a backlogged tap (> 16 MB) reuses a key's image
    from <= 8 tap frames ago (`HALOGEN_GPU_TEX_STALE`); slot-free source key (`_SRCKEY`) and image id from it
    (`_SRCID`); CLUT reload memo (`_CLUTMEMO`). FPLOG: `gfps`/`tapq` on the fplog line, `tapstat`, `samptap`.
  - Laptop windowed A/B (rows r6.57), one merged exe, the five switches off (main's behaviour) vs on, same teleport
    and pads, shown pictures per second mean/min at t >= 30 s: cutscene + mash 55.73/5.60 -> 60.12/59.35; camera
    sweep + mash 22.89/2.00 -> 58.60/51.96 (efps 52.85/43.97 -> 60.13/59.93); the same maximized (1920 x 1027)
    19.58/2.00 -> 57.25/40.59 (efps 50.56/39.37 -> 60.16/59.79); walk 59.81/56.76 -> 60.15/59.95. Pipeline depth
    1 / 2 / 4 (camera sweep): 39.45 / 49.41 / 58.12 shown. GPU 13-24% busy throughout.
  - Left: (1) the pipeline adds latency while the tap is behind (G/H agreement in the offscreen sweep 0.922 main,
    0.858 branch, 0.946 with PIPE=1): the G picture lags by the backlog (<= 17-33 MB here); lowering the 16 MB
    stale threshold or a cheaper tap (texel decode 15%, hashing 14%, image uploads 15-22%) would cut it. (2) The
    grey-ground flash between loading/death screens was not reproduced (offscreen s14:3 load: G and H fade in the
    same; white/untextured draws 0 in every log); needs a death or area change with FPLOG in the owner's log.
    (3) With the laptop display asleep (vblank waits stop blocking, refresh 16 ms) both main and branch stall the
    window pipeline (0 pictures, gs_wait 60%): the host holds gsMutex across a blocking present; only seen with the
    display off (blade_window.sh wakes it first).

- [x] **60. No paraLLEl-GS shader priming load during play.** OWNER AGENTS. TICKED 2027-01-02 (agent/pgsprime;
  vendor parallel-gs agent/pgsprime df65ed2 on 7f7fd6c, PS2Recomp unchanged). Item 39m found paraLLEl-GS primes
  ~10k ubershader variants at init, which the laptop compiles on 6 threads all session in both renderers.
  - Measured (laptop windowed, s14:3 teleport, west + CIRCLE mash, camera sweeps; private LOCALAPPDATA per exe):
    main burns ~180 s of compile time per 30 s of play (+85 creates per 5 s) cold and warm, classic too; a per-build
    cache only ends it after ~5 sessions (~10k creates), and every new build id starts over. None of the primed
    variants is used: the game binds 4 ubershader variants (6 with classic), and on NVIDIA the dispatch asks for
    subgroup [0,6] at 1x while the prime enumerates [2-4,6]. Upstream (to e687f14) only adds
    PGS_SKIP_COMPILATION_TASKS=1 (skip all); nothing cherry-picked.
  - Fix: GSOptions::prime All (upstream) / List / Off and record_variants in paraLLEl-GS (the small vram_copy,
    upload and binning sets are always primed; the task split rounds up). The host primes a built-in seed (the 6
    variants) plus `pgs_variants.txt` in the cache dir (program, subgroup, spec 0-7; stable across builds), adds
    each new variant the dispatches bind and saves when it grows and at exit. `HALOGEN_PGS_PRIME=all` restores the
    upstream prime, `0` primes none. FPLOG `pso` line: `pgsvar=` (variants used so far).
  - Laptop A/B warm, cam: compile ms over the run 720791 -> 94, sync (render thread) stalls 3/167 ms -> 0, shown
    pictures/s mean/min 54.02/26.80 -> 59.28/54.77, busy 11.03 -> 8.52 ms, flip p99 39.1 -> 27.6 ms. Classic: efps
    46.95/38.58 -> 51.64/40.70, busy 20.30 -> 17.51. F9 (15 switches) and first-use stalls: the same hashes and
    sizes as main (non-ubershader paraLLEl and gpu_draw pipelines). Fresh app cache with the seed: 966 ms, no
    stalls. Rows r6.60 A1-A7.
  - Gate: regress pgsprime --win 12/12, det 336/336 identical (r6.36 A117; s10:0 tail efps 7.74 was the PNG
    capture window, --only win rerun 59.99, r6.36b A21). Byte identity of live frames is not testable (two main-mode
    laptop runs already differ); primed pipelines carry the hash the dispatch looks up, so the same create info.
  - Left: the first use of non-ubershader paraLLEl shaders (up to ~270 ms, classic start / first F9 on a cold
    driver) and gpu_draw pipelines still compile on the render thread, as on main; a recorded list for those or
    compile-on-a-worker with a fallback would cover them. Classic on the laptop is still 40-52 efps (item 55).
- [ ] **32. Second game scan.** OWNER AGENTS. WAITS ON OWNER: a disc image of Champions: Return to Arms or Justice
  League Heroes. Run 31a's finder on it and report how many engine functions and VU1 programs match.
  Partial run 2026-12-29 on the Demon Stone prototype already in `bin/` (SLUS_208.04, Stormfront's licensed
  build): `sigdb.py scan` matched ~1,300 of 14,387 CoN signatures (engine VI* 206/2651, Sony SDK 289/815,
  DMA/GIF 49/131); `profile` leaves most hooks unresolved or ambiguous (drawAddToList 3 hits). Exact 12-word
  signatures are too strict across engine forks: next, fuzzier matching (shorter windows, call-graph and
  string-reference anchors). A Snowblind sibling (Return to Arms / Justice League Heroes) is still the real test.
- [ ] **33. Sound.** OWNER AGENTS. Native sound from the game's sound driver calls (HELLO ring, SDRDRV/libsd) into
  a small SPU2-style mixer on the host. **Gate:** Kelethin ambience and a spell sound audible on Windows.
  - 2026-12-28 (agent/sound): native sound behind `HALOGEN_AUDIO=1` (protocol in docs/native-iop.md
    "Native sound"). Kelethin s10:0 on Linux: music/loading track then forest ambience (bird chirps in the
    spectrogram), 0 clicks; Windows SDL queue plays it (67 s, 5 underruns, efps unchanged). Not done: no
    sound effect confirmed (Kelethin idle keys none; title run keys 5 more voices, unverified), reverb, PSS
    movie audio, default-on. Det charcreate with audio off: 102/102 identical to the branch base. Title music
    (det run) is tonal, flatness 0.09, 0 clicks. Next: trace the KONs in a menu/combat run, then default on.
  - 2026-12-28 (agent/sndfix): sound RPC freeze fixed (replaced sceSifCallRpc left pc at entry; squeezed
    stress 8/24 -> 0/24 frozen). Effects: ENDX was never set, so channels leaked and nothing keyed on;
    now footsteps and attacks key on, WAV onsets 12-88 ms after each attack key-on. Windows host: sound
    default on (=0 off). Not done: PSS movie audio (0x80E0), reverb. Details: native-iop.md.
    Gates: det charcreate (audio off) 102/102 identical to branch base and /tmp/vkperf_det4; Kelethin fast
    busy 9.29/8.96 -> 9.47/8.98 ms (60 efps, noise).
