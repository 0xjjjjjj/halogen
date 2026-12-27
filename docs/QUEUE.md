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

End game: a native PC port in the style of the Ocarina of Time PC ports: the game's own code (recompiled now,
readable C++ over time) on top of a native library that replaces the PS2 hardware (host clock, draw lists from
the VU1 programs drawn on the GPU, native sound and files), with any resolution, widescreen and an enhanced
renderer. The emulated hardware path stays as the exact reference and the "original" mode.
Two lanes: Codex grinds readable C++ (item 13b); the owner's agents build the native layer (items 23-27).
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

- Past character creation (only when an item needs the game beyond it): after the class is accepted the game
  wants 20 attribute points spent before it continues. Put all 20 on the first attribute with D-pad `RIGHT`
  (20 separate presses; a script press is held 40 frames, so space them at least 60 frames apart), then accept
  with `CROSS`. View a frame after the last press to confirm the points went in before going further.
  The game then asks for a name: one letter is enough (the owner's slot-3 character is named "a"). View the
  name screen once to see where the cursor starts, type one letter with `CROSS`, then confirm (`START`, or move
  to the on-screen "Done" and press `CROSS`). If the pad route keeps failing, a `--poke FRAME:ADDR=HEX` flag that
  writes guest RAM is allowed; in the owner's slot-1 save the name "0xjjjjjj" sits at EE 0x408600 (also copies
  at 0x438910, 0x7e05e0), but the menu still has to be confirmed with the pad.
- **HARD RULE (owner 2026-12-26): never write new menu or front-end pad scripts.** Existing fixed commands are
  allowed as they are: the det character-creation command and `tools/grind_trace.sh`. Reach a scene with
  `--load-save CARD:SLOT` (merged; see `docs/load-saved-game.md`) or a recording; pad input only for the feature under test (walk, attack).
- **Defaults (2026-12-26):** native VU1 (exact program list) and native IOP are ON by default; det frames are
  byte-identical to the interpreters (`HALOGEN_NATIVE_VU=0`, `HALOGEN_NATIVE_IOP=0` turn them off).
- **Fast configuration (2026-12-26):** `HALOGEN_HOSTCLOCK=1 HALOGEN_NATIVE_IOP=1 HALOGEN_ENGINE_DRAW=replace
  HALOGEN_NATIVE_VU=0x230,0x220,0x210,0x3ce0,0xf0,0x20,0x10,0x180,0x1d0,0x60,0x3ff8,0x160,0xc0,0xb8` (+ `HALOGEN_GS_NORASTER=1`
  headless, or paraLLEl-GS in the Windows host). 0x3ff8 is the engine-draw program: leave it out and the
  interpreter runs stale microcode there. `HALOGEN_FPLOG=1` prints engine fps.
- **Loading a saved game (2026-12-26):** `docs/load-saved-game.md`. 13 downloaded save cards are in the gitignored
  `oracle/saves/sNN/` (s10 slot0 Kelethin, s10 slot3 / s11 slot0 faydark1, s12 slot0 gnomehub, later acts too);
  always pass a `cp -rp` copy to `--mc-root`, the game writes to it. Prefer this over long pad scripts.
- **Getting somewhere in the game (owner rule, 2026-12-25):** never write new menu or name-screen pad scripts.
  Character creation: the det command above. Kelethin: the script below in normal mode (verified twice), with
  `HALOGEN_HOSTCLOCK=1 HALOGEN_HOSTCLOCK_FROM=4500` to cut the waits. Anywhere else: `--warp F:ZONE` from Kelethin
  (zones in `docs/game-knowledge.md`), `--poke` for flags and player position (`*0x40db70+0x10`).
- Into Kelethin with control (items 9-10, runs k22/k23): play mode from about frame 16360. Pad script up to
  that point, then append the item's own presses (walk: held `SLEFT`/`SRIGHT` every 40 frames; talk: `R3` then
  `SQUARE` 120 frames later beside the NPC). Needs a longer `timeout`/`--max-calls` than the character-creation run.
  ```
  --pad-script "1000:CROSS,1600:CROSS,2200:CROSS,2800:CROSS,3400:CROSS,4000:CROSS,4600:START,5000:CROSS,5300:CROSS,5700:CROSS,6000:RIGHT,6080:RIGHT,6160:RIGHT,6240:RIGHT,6320:RIGHT,6400:RIGHT,6480:RIGHT,6560:RIGHT,6640:RIGHT,6720:RIGHT,6800:RIGHT,6880:RIGHT,6960:RIGHT,7040:RIGHT,7120:RIGHT,7200:RIGHT,7280:RIGHT,7360:RIGHT,7440:RIGHT,7520:RIGHT,7600:RIGHT,7680:RIGHT,7900:CROSS,8600:LEFT,8700:LEFT,8900:CROSS,9200:CROSS,9500:TRIANGLE,9800:SELECT,10100:UP,10300:CROSS,16000:START"
  ```
- Host flags (2026-12-25): `--warp F:ZONE[:ENTRY]` requests a level (faydark1 loads but takes very long),
  `--poke F:ADDR=HEX` writes EE RAM (`*PTR+OFF` allowed); game facts in `docs/game-knowledge.md`, readers in
  `tools/gob_reader.py`. Leads from other ports: `docs/quirks-leads.md`. The native-raster PNG writer is now
  off by default (`HALOGEN_NR_ON=1` turns it on).
- Display and scene dumps: `--dump-frames` writes the displayed page as `frame_N.ppm`; the [tmp] full-scene probe
  (`HALOGEN_A12FULL=1`) writes the 1280x448 GS scene buffer (FBP 0) as `frame_N_S.ppm`.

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
  RESOLVED 2026-12-26 (owner commit 767e59f): the det charcreate command and `tools/grind_trace.sh` are
  allowed as they are, and save-based tracing (`--load-save s10:0`/`s10:3`/`s12:0`, normal mode,
  `HALOGEN_HOSTCLOCK=1`) covers gameplay functions; `grind_det_check.sh`'s 7-press script is the det
  charcreate command itself. Smoke run gt1 (12 addrs, s10:0): 6/12 traces filled - route works.
  Retried the 4,572 leaf-no-loop "not called in det charcreate" rows from saves (A17-A23): Kelethin
  idle+SDOWN walk filled 52, faydark1 idle 28, gnomehub 15 before a stochastic SIGTERM cut it short;
  merged into oracle/traces and marked todo. Scene pools are thin (PARKING 2026-12-26). Six new
  overrides converted from save traces (matIdent33, texPrepareToLockCacheBuffer, texReleaseCacheBuffer,
  mapIsRevealed, modelGetNmShadowPoints, playerPrintPaperDoll), replay ALL 268/268; det PASS 124/124
  twice (batch17 at 267 overrides, batch18 at all 268: runs/grind/20261226-185509 and -191401).
  Codex 2026-12-26 (batch27): 351 overrides installed; replay ALL 351/351; DET PASS 124/124
  (runs/grind/20261226-230948_grind-13b-batch27). The worklist is exhausted inside the current
  rules: 0 todo leaf-no-loop rows remain (all done or skipped with reasons); what is left is 243
  loop-leaves and 3,630 non-leaf rows, both excluded by the grind README's leaf-only/no-loop rule.
  The save-trace retries (A17-A23) already consumed every row the s10/s12 scenes could fill.
  WAITS ON OWNER: scope decision for 13b - extend to loop-leaves (`grind_worklist.py next --loops`;
  an override would run the whole loop atomically, skipping the scheduler's mid-function yield, so
  det timing could change), extend to non-leaf rows, or pause/close the item. All other open items
  are owner-owned or already WAITS ON OWNER (18, 22) / Codex-skips (19, 24-27).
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
  switch. Build it like Aurora (Dusklight's layer): WebGPU via Dawn for D3D12/Vulkan/Metal from one
  backend, a pipeline cache, texture-pack support, and the native layer as its own library behind the contract. **Gate:** both modes viewed side by side at character creation and in Kelethin; 60 fps in Kelethin.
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
