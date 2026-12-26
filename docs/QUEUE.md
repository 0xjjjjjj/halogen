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

End game: a native port that runs on Windows, macOS, Linux and the Pi. Round 5 (revised 2026-12-23 after a
pre-mortem) takes the known-good route first and keeps the bets small:

- **Renderer: paraLLEl-GS** (Vulkan compute GS, LGPL-3.0+, compatible with the GPL-3 runtime). `docs/parallel-gs-eval.md`
  (Feb 2026) rendered every CoN scene it was given; a Windows build and ten GS dumps from our own build are in
  `C:\parallel-gs\` (`build\tools\Release\parallel-gs-replayer.exe`, `dumps\halogen-*.gs`, `dumps\pngs*`).
  WSL's Vulkan drivers cannot run it (Dozen lacks 8-bit storage, lavapipe has subgroup size 8); Windows programs
  run from WSL (`/mnt/c/...exe`), so the agent drives the Windows build.
- **Platform layer** (kalash / Handmade Hero pattern): one `extern "C"` contract; the host receives the GS stream
  plus present, input, audio and file requests. Hosts: a reference host (PS2Recomp's CPU GS backend) and a Windows
  host (paraLLEl-GS in a Vulkan window). HLE of the VU1 programs into a draw list is deferred: only where it buys
  something the GS cannot (widescreen, resolution, speed on the Pi).
- **PCSX2 is the oracle** for pictures (`docs/reference/`) and for data (save states unpacked in the gitignored `oracle/`).
- Later rounds: audio (the game's own LIBSD/IRX on an emulated IOP plus SPU2 emulation, as other PS2Recomp ports
  do), playing past character creation, packaging (bring your own disc), the Pi.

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

  Det-mode charcreate (item 13a, 2026-12-25): `--det-every 1` numbers frames by vblank; the landmark is the
  character-creation wizard at vblank ~4750-5410 (the owner's older "near vblank 2300-2400" note measured the
  menu, not the wizard: under det the difficulty/player-count menus sit at ~2300-3000 and a letterboxed intro
  cinematic runs ~4050-4700). Two parallel runs gave byte-identical dumps over 4800-4850 (102 files), matching a
  third independent run at the overlap (f4800/f4810); f4825 viewed = Barbarian Warrior + village. Adjust the
  dump range as needed; the run stops itself once the last dumped frame is written.

- Past character creation (only when an item needs the game beyond it): after the class is accepted the game
  wants 20 attribute points spent before it continues. Put all 20 on the first attribute with D-pad `RIGHT`
  (20 separate presses; a script press is held 40 frames, so space them at least 60 frames apart), then accept
  with `CROSS`. View a frame after the last press to confirm the points went in before going further.
  The game then asks for a name: one letter is enough (the owner's slot-3 character is named "a"). View the
  name screen once to see where the cursor starts, type one letter with `CROSS`, then confirm (`START`, or move
  to the on-screen "Done" and press `CROSS`). If the pad route keeps failing, a `--poke FRAME:ADDR=HEX` flag that
  writes guest RAM is allowed; in the owner's slot-1 save the name "0xjjjjjj" sits at EE 0x408600 (also copies
  at 0x438910, 0x7e05e0), but the menu still has to be confirmed with the pad.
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

- [ ] **13a. Deterministic runs as the standard.** `--det-every 1` (or `HALOGEN_DET`) runs the guest on EE cycles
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
  A7 kel3: script D - 5000/5300/5600 CROSSes to reach Allocate, RIGHTs 6000-7520 (80 apart), CROSS@7800 accept,
  name guesses 8300/8700, START@12500; windows 6400/7900/8500/10000/12000/13500; running, timeout 5400.
- [ ] **13b. Grind: readable C++ for generated functions (standing work, never ticked).** Follow
  `docs/grind/README.md` exactly: take the next `todo` row of `docs/grind/worklist.tsv` (`tools/grind_worklist.py
  next`), write it in `src/game/`, pass `halogen-grind-replay`, run `tools/grind_det_check.sh` every 10 functions,
  commit, mark it done; after 3 failed tries mark it `skipped` with a one-line reason. Log progress only in the
  worklist and one `results.tsv` row per batch of 10 (item `r5.13b`), never in this file. When `next` has no
  traced rows left, trace the next batch with `tools/grind_trace.sh` (a ~25-minute det run). Work this whenever no
  item above it is open; items below it are owned by the owner's agents unless their text says otherwise.
- [ ] **14. Character creation matches PCSX2.** (owner 2026-12-25: one fixed frame, no exploring.) Make frame
  OWNER AGENTS (2026-12-25): an owner agent is doing the stream diff; skip this item until this line is removed.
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
- [ ] **19. Full speed in gameplay.** Make Kelethin play mode run at the vblank rate.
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
- [ ] **21. Movies and cutscenes.** Check the intro and story movies (MPEG through the IPU) play instead of being
  skipped; fix what is missing.
  **Purpose:** part of the game, and IPU bugs hide here.
  **Gate:** viewed frames from the middle of a movie.
- [ ] **22. Soak, packaging, other hosts.** A 30-minute scripted run with no crash and no memory growth; a
  bring-your-own-disc build script (the player's ISO in, the build out, no game data in the repo) and CI; Linux
  and macOS hosts behind the same contract.
  **Purpose:** something other people can build and run.
  **Gate:** the soak passes on two OSes and CI builds from a clean clone.

Deferred (owner 2026-12-25): exploring the game waits until the port is playable and the owner can play it
(item 18). Then, in order: items 12 and 13 above (first fight, save/load; PARTIAL), area transitions, the rest
of the combat loop, and pad fidelity (item 13 runs found held D-pad opens the quick-slot wheel, which is likely
the real game's behaviour, so check against PCSX2 before "fixing" it). After that: the emulated display page if
it is still stale (MotorStorm's display mirror, see `docs/ps2recomp-ports.md`), HLE of the VU1 programs
(`docs/vu1-programs.md`), widescreen and upscaling, the Pi.
