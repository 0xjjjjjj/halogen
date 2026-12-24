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
  cd ~/git/halogen/build-render && timeout 230 ./halogen-render ../bin/disc/SLUS_205.65 --max-calls 100000 \
    --pad-script "1000:CROSS,1600:CROSS,2200:CROSS,2800:CROSS,3400:CROSS,4000:CROSS,4600:START" \
    --dump-frames /tmp/frames_NAME --dump-frames-ranges "5000-5400" > /tmp/run_NAME.log 2>&1; echo EXIT=$?
  ```

- Past character creation (only when an item needs the game beyond it): after the class is accepted the game
  wants 20 attribute points spent before it continues. Put all 20 on the first attribute with D-pad `RIGHT`
  (20 separate presses; a script press is held 40 frames, so space them at least 60 frames apart), then accept
  with `CROSS`. View a frame after the last press to confirm the points went in before going further.
- Display and scene dumps: `--dump-frames` writes the displayed page as `frame_N.ppm`; the [tmp] full-scene probe
  (`HALOGEN_A12FULL=1`) writes the 1280x448 GS scene buffer (FBP 0) as `frame_N_S.ppm`.

## Queue (round 5, revised 2026-12-23)

Rounds 1-4 are archived in `docs/QUEUE-done.md`; read an item's predecessors there only when the item names them.
State carried over: the EE clock charges real instruction counts (round 4 item 1); the GS scene buffer holds the
world, the displayed page never updates, the character is spikes (round 4 item 2).

- [x] **1. Survey the working PS2Recomp ports.** Read the code and notes of the ports that render and play:
  Saint Seiya: The Hades (github.com/matpdev/SaintSeiyaRecomp: Vulkan, 16:9, 60 Hz, LLE IOP + SPU2), MotorStorm:
  Arctic Edge (github.com/KushagraSingh78/MotorStormAEPS2Recomp: GS renderer, VU0/VU1 JIT + HLE, SPU2), Spy vs. Spy
  (github.com/BookerRues9/spy-vs.-spy-static-recomp: SPU2, IOP fixes). For each: EE timing and cycle model, VSYNC
  and display flips (DISPFB), VU1 execution, GS backend, IOP/SPU2, and any fix that matches our open bugs (frozen
  display page, spikes from skinning, reloadDMA waits).
  **Purpose:** our three open bugs may already be solved upstream or in a sibling port; this is cheaper than
  another round of guessing.
  **Gate:** `docs/ps2recomp-ports.md`: one section per port with links to the exact files, and a list of
  concrete changes worth trying here, each tied to one of our bugs.
  DONE (owner, 2026-12-23): `docs/ps2recomp-ports.md`. Codex's survey replaced the owner's first draft; it corrected the owner's VU1-clamping claim
  (already handled by `normalizeOperand`). Leads for the spikes are item 1a.
- [x] **1a. Try the survey's spike leads.** (owner 2026-12-23; see `docs/ps2recomp-ports.md`, Codex's survey.) One at
  a time, each as its own scored attempt: (1) fromSPR (channel 0x1000D000) chain mode in `tryProcessScratchpadDma`
  (`ps2_memory.cpp:1757`), which returns `false` today; MotorStorm's version walks tags and payloads in SPR. First log
  whether the game starts fromSPR chain transfers at character creation. (2) If (1) is clean: Saint Seiya's VU1
  latency model (results of pipelined CLIP/Q/P read too early by a pair-at-a-time interpreter). Not a candidate:
  operand clamping, which VU1 already does (`normalizeOperand`, `ps2_vu1_core.cpp:135`).
  **Purpose:** the cheapest likely fix for the spikes, taken from ports that hit the same symptom.
  **Gate:** the character recognisable in the squeezed scene buffer beside PCSX2, viewed; `--emu scene` beats 0.3423
  on two runs. If neither change helps, write which was tested and move on to item 3.

  Probe result 2026-12-23 (run r7a, `[tmp] r7a` counters, HALOGEN_R7A=1): (1) from-SPR chain DMA on 0x1000D000:
  **0 starts** in the whole canonical run (boot + intro + charcreate), so the chain-mode port can never fire for
  CoN - ruled out with evidence, no code change. Operand clamping re-confirmed already handled (~50M exp-255
  operands seen by VU1 and all clamped by normalizeOperand). (2) The SS-style latency model is **already in our
  tree**: `queueQ` with 7/13-cycle DIV/SQRT/RSQRT latency (ps2_vu1_lower.cpp:620-651), the EFU scalar pipeline
  (`queueP`, throughput-tracked), `queueClip`/`queueFcset`, and `kFmacLatency = 4` with pending store/VF/VI/ACC
  writeback queues (ps2_vu1.h:194-215, ps2_vu1_core.cpp:660-740). All three survey leads are therefore moot for
  CoN; per the gate, noted and moving to item 3. Spikes are not VU1 float semantics or scheduling - the leads
  that remain are the bone-matrix/skinning data comparison (item 3's oracle) and the GS backend.

  A1 2026-12-23: CoN may start fromSPR chain transfers -> HALOGEN_R7A=1 canonical run r7a -> 0 starts, fix inapplicable;
  exp255 operands ~50M but clamped [no score]
  A2 2026-12-23: pair-at-a-time interpreter may read CLIP/Q/P too early (SS latency model absent) -> offline check
  of vendor scheduler -> already implemented (queueQ 7/13, queueP EFU, queueClip/Fcset, kFmacLatency=4) [no score]
- [x] **2. Clean the tree.** Strip or keep (with a one-line reason) every `[tmp]` probe from rounds 2-4, make the
  default `make -j8` build every target again (`halogen-headless` and `halogen-gui` fail today), and run the tests.
  **Gate:** `make -j8` builds all targets; `pytest` passes; `make boot-check` boots with 0 exceptions; the kept
  probes are listed under this item.

  Done 2026-12-23 (was round-5-rev1 item 1 when the work started). Build fixes: created `src/register_functions.h`
  and added the regenerated `src/register_functions_gen.cpp` (16148 functions, from upstream's
  ps2_recompiled_functions.h) to the halogen-headless target; updated `src/main_gui.cpp` to the current runtime API
  (`eeScheduler().reset(rdram, ctx)` + `run()` replaces `dispatchLoop`, `initializeGuestKernelState(rdram, &runtime)`,
  `GetCurrentVSyncTick(rt)`, dropped the dead `resetGsSyncVCallbackState`/`EnsureVSyncWorkerRunning` calls).
  `make -j8` builds all four binaries; `pytest` 88 passed; `make boot-check LABEL=r5-item1-final` matches the r4
  baseline (639 frames, GsSetCrt 1, display_fbp 280, lump 0, 0 exceptions).

  Kept probes (one line each; all env-gated and OFF by default unless noted):
  - vendor `[tmp]` instrumentation from the required halogen-upstream branch (rcc2 counters, arglog/alias/region
    dumps, VU1DW one-shot kick snapshots, GSVIEW): halogen's src links against these symbols; stripping breaks builds.
  - EE timing probes `HALOGEN_R4A/R4B/R4C`, `R3I/R3J/R3K/R3Q/R3N/R3M` (EeScheduler.cpp, ps2_runtime.cpp): the
    round-4 clock instrumentation, still the only way to measure charged MHz / engine-frame rate.
  - GS display-page probes `HALOGEN_R3P/R3S/R3R` (R5C/E/G draw histograms), `R5J` (MMIO reg writes), `R5A/R5I`
    (upload dbp histograms), GSCAP* per-frame register snapshots: kept for the deferred display-page item.
  - VU1 traces (r3a/r3m/r3n/r3z3/r3w/r3v/r3z40/r3z41, ps2_vu1_*.cpp, ps2_vif1_interpreter.cpp): CHANGED here -
    now opt-in via `HALOGEN_VU_TRACE=1`; they were armed by default and wrote ~700 MB of log per canonical run.
  - i6 GIF packet capture (gs_frontend.cpp sig-scan/ring/dump): CHANGED - opt-in via `HALOGEN_I6CAP=1`; it ran a
    register scan on every packed packet by default.
  - VRAM snapshots (i7/i38 one-shot + i39/r6a periodic, main_headless_render.cpp): CHANGED - opt-in via
    `HALOGEN_VRAMSNAP=1`; they wrote 4 MiB to /tmp on every run by default.
  - native rasteriser knobs `HALOGEN_NR_*`/`NR_OFF` (src/native_raster.cpp) and `HALOGEN_A12FULL` scene dumps
    (gs_cpu_backend.cpp): items 4-5 score against the scene buffer (`--emu scene`), these stay.
  - main_headless_render.cpp per-window logs (r3j etc.): env-gated, cheap, kept.
  Stripped: `[tmp] r6b` page-trigger packet capture (inert - the display-page bursts ride VU1 XGKICK and bypass the
  hook; insight in docs/PARKING.md). `git -C vendor/PS2Recomp diff --stat` shows only gs_frontend.cpp (i6 gate) and
  ps2_runtime.cpp (trace opt-in) beyond the branch's own instrumentation.
- [x] **3. PCSX2 memory oracle for the character.** (owner update 2026-12-23: no PINE needed.) The PCSX2 save state
  for slot 2 (character creation) is unpacked in `oracle/pcsx2-slot2/` (gitignored: copyrighted game memory, never
  commit it): `eeMemory.bin` (32 MB EE RAM, offset = EE address), `vu1Memory.bin` + `vu1MicroMem.bin`,
  `Scratchpad.bin`, `GS.bin` (GS state incl. 4 MB VRAM), `iopMemory.bin`, `Screenshot.png`. Compare the character's
  record (round 3 found it at 0x37ef70; follow the same pointer chain from the entity, the slot is reused heap) and
  the bone matrices it feeds against ours at the same game point, and VU1 data memory at a 0x210 kick.
  **Purpose:** one comparison settles whether the skinning bug is in our EE code path or in VU1 handling; 
  **Gate:** `docs/oracle-notes.md` (text only: addresses, decoded values side by side, how each was read; raw dumps
  stay in the gitignored `oracle/`) and a one-paragraph verdict.

  UNBLOCKED (owner, 2026-12-23): use `oracle/pcsx2-slot2/` above; the PINE route below is not needed.
  BLOCKED 2026-12-23: PINE does not answer from this sandbox, by two independent routes.
  (a) Windows interop is broken here: `powershell.exe -NoProfile -Command "Write-Output hello"` exits rc=1 with
  no output and WSL `UtilBindVsockAnyPort: socket failed 1` / `UtilGetPpid: Failed to parse /proc/1/stat (codex)`
  errors - the sandbox's PID/vsock setup prevents launching any Windows binary (this also blocks item 4's
  parallel-gs-replayer.exe). `.wslconfig` has `localhostForwarding=true`, but that forwards Windows->WSL only.
  (b) Direct TCP: 127.0.0.1:28011 refused; gateway 172.31.192.1 and nameserver 100.100.100.100 on 28011
  refused/timeout - PINE's Windows loopback is not routable from this WSL NAT namespace even if PCSX2 runs.
  Needs the owner: either run the PINE reads themselves (scripts are ready at C:\Users\j\Downloads\pine.ps1 /
  pine-load.ps1, slot 2) or give the sandbox a working Windows interop / a routed path to port 28011.

  A1 2026-12-23: PINE may answer over PowerShell interop -> ran pine.ps1 and a raw python PINE client from WSL ->
  interop rc=1 with vsock errors; 28011 unreachable on loopback/gateway/nameserver -> blocked, owner needed [no score]
  A2 2026-12-23: PINE not needed - the unpacked slot-2 save state is the oracle -> offline struct compare of
  eeMemory.bin @0x37ef70 vs our f5200 dumps (runs or8a/or8b, HALOGEN_ORA=1, [tmp] r8a probe) -> our two runs
  byte-identical; oracle has the same 64-word layout and the same huge lane-2 exponent family within LSB jitter;
  no pointer refs to the array on either side (reused heap, runtime-computed bases) [no score]
  A3 2026-12-23: if EE inputs match, divergence is VU-side -> compare VU1 data mem at the 0x210 kick vs oracle
  vu1Memory.bin -> our grid units 0x0-0x3f hold 64 huge MAC products; oracle's same region has 0 huge words,
  bounded bone-matrix rows + zeroed units; oracle's huge data confined to >=0xbc0 (totals 660 vs our 644/667) ->
  verdict: EE path exonerated, spikes come from VU1 consumption of genuine game data [no score]

  DONE (2026-12-23): `docs/oracle-notes.md` with side-by-side decoded values and the one-paragraph verdict:
  record array @0x37ef70 identical in structure/exponents to the oracle (huge lane-2 words are real game data
  PCSX2 holds while rendering the warrior correctly), our skinning grid instead of the oracle's sane rows is
  filled with their MAC products -> bug is VU1 handling, not the EE code path. Evidence: docs/oracle-notes.md,
  /tmp/run_or8a.log + /tmp/run_or8b.log (both `[tmp] r8a dump written f=5200`), oracle/pcsx2-slot2/.
- [x] **4. Our GS stream through paraLLEl-GS.** Write a GS dump (PCSX2 format, as `src/main_gui.cpp` did for the
  `C:\parallel-gs\dumps\halogen-*.gs` files) from a character-creation run, replay it with the Windows
  `parallel-gs-replayer.exe`, and turn its output into `frame_N_H.png`.
  The sandbox cannot run Windows programs, so use the owner's bridge: `~/.local/bin/winbridge replay DUMP.gs --out DIR`
  (also `pine-status`, `pine-load SLOT`, `rebuild-replayer`; see `winbridge --help`). It unloads the LLM, replays on
  the RTX 4090 with the PNG-dump patch (`tools/parallel-gs-replayer.md`) and blocks until done. Do not work around it;
  if it fails, stop with `STOP-REASON: owner needed: winbridge`.
  **Purpose:** the GPU renderer, driven from our build and measurable by the agent.
  **Gate:** the village rendered by paraLLEl-GS from our stream, viewed beside the PCSX2 reference;
  `halogen-score <dir> --ref docs/reference/pcsx2-charcreate-640x448.png --emu host` logged for two runs (no target;
  it is the baseline for the GPU path).

  A1 2026-12-23: PCSX2-format v9 dump writer (zero priv) via weak `gsGifTransferObserve` hook -> run r9a +
  `winbridge replay /tmp/cc_r9a.gs` -> rc=0 but every vsync logs "Unknown video format" and all 656 outputs are
  VRAM fallbacks (`/tmp/rb_test1/`): zero priv gives paraLLEl no scanout [no score]
  A2 2026-12-23: v2 priv (DISPFB1 from `getPreferredDisplaySource`/`getContextFrame(0)`, DISPLAY1 hardcoded
  1280x448) -> run r9b + replay -> the live read returned fbp=0 fbw=0 psm=0 at dump open (have=0), so DISPFB1 was
  still zero and scanout stayed null (`/tmp/rb_r9b/`, 140 vram fallbacks) [no score]
  A3 2026-12-23: v3 priv built from the live guest `GSRegisters` (15 raw u64 slots in paraLLEl order), SMODE1
  forced to CMOD_NTSC|LC_ANALOG because the guest's smode1=0 matches no paraLLEl video format, plus type-3
  per-frame priv updates tracking the game's DISPFB page flips -> run r9c + replay: 635 real scanouts f4900-5535;
  UI text crisp, village planks/huts present, warrior and scene as spike shards (the known VU1 skinning bug, now
  visible on the GPU path); viewed `/tmp/rb_r9c/frame_00634.png` and `frame_00300.png` beside the reference;
  score median 0.1284 p90 0.1471 (635 frames) [A3]
  A4 2026-12-23: same build, run r9d + replay -> 698 scanouts f4900-5598, identical look; viewed
  `/tmp/rb_r9d/frame_00697.png`; score median 0.1357 p90 0.1470 (698 frames) [A4]

  DONE (2026-12-23): gate passed. `HALOGEN_GSDUMP=path` on `build-render/halogen-render` writes a v9 dump in frames
  [4900,5600); priv v3 maps guest GS registers into paraLLEl's PrivRegisterState slots and re-emits them as type-3
  packets when the game flips DISPFB/DISPLAY (pmode=2/EN2, smode2=3 both runs); forced SMODE1 is a documented
  presentation-mapping choice (guest smode1=0 has no paraLLEl video format). Scored baseline for the GPU path:
  r9c 0.1284/0.1471, r9d 0.1357/0.1470 (`docs/results.tsv` A3/A4); scanouts show the charcreate UI and village
  planks with the warrior as spike shards - paraLLEl renders our stream faithfully, corruption is in the stream.
  Kept vendor edit: weak `gsGifTransferObserve` hook + call in `vendor/.../gs/gs_frontend.cpp` (TEMP `[tmp] item 4`,
  strong side in `src/main_headless_render.cpp`, env-gated, off by default). Frame->guest mapping via the ordered
  `[tmp] item 4 vs closed f=` log; note vendor logs leave std::hex sticky on stderr (vsync lines were hex/dec mixed
  in r9c/r9d; source now prints std::dec explicitly).
- [x] **5. Platform contract v1.** `include/halogen_platform.h` (`extern "C"`): each frame the host gives the core pad
  state and time; the core gives the host its GS stream, a present request, audio and file/save requests. The core
  includes no OS or graphics-API header. Two hosts: `hosts/reference/` (PS2Recomp's CPU GS backend, writes PNGs)
  and `hosts/windows/` (paraLLEl-GS in a Vulkan window, plus an offscreen PNG mode).
  **Purpose:** the shape the playable port grows from; new platforms are new hosts.
  **Gate:** the same character-creation frame through both hosts, scored against each other (0.9 or more) and
  viewed; a test that fails if a graphics-API header appears in the core.

  Attempt log (round 5 item 5):
  A1 2026-12-23: contract v1 + core + reference host can carry a real frame -> new `include/halogen_platform.h`
  (plain C), `src/core/halogen_core.cpp` (boot + stub table + per-step present), `src/core/halogen_display.cpp`
  (display decode moved out of main_headless_render.cpp), `hosts/reference/` (PNG per present) -> run rh_a3:
  charcreate reached, frame_005250_H.png viewed (Barbarian Warrior panel + spike shards + planks),
  score 0.1047/0.1355 over 501 frames [A1]
  A2 2026-12-23: same build, second run -> run rh_a4 -> 0.1021/0.1348; two-run agreement, keep [A2]
  Notes: an unpaced host runs ~900 presents/s and its frame stamps race ahead of the guest (run rh_a1 wrote the
  4900-5400 window before the guest left the intro) - hosts own pacing, so the reference host has `--fps`
  (default 30, matching halogen-render's EGL loop). Frame stamps are zero-padded `frame_NNNNNN_H.png`.
  Two fixes found on the way: the core's strong `gsGifTransferObserve`/`g_vifLogFrame` must live OUTSIDE the
  anonymous namespace or they do not override the vendor's weak definitions (run wh_a1 wrote a header-only
  dump); and the guest pad word is active-low, inverted in the core.
  A3 2026-12-23: strong GS observe hook linked -> run wh_a1 -> header-only dump, hooks were internal-linkage
  [no score]
  A4..A7 2026-12-24: dump windows 4300-8200 through paraLLEl (winbridge) all showed front-end menus
  (main menu / player count / difficulty), never character creation -> not a renderer problem: guest progress
  is wall-clock coupled, so `--fps` buys nothing, and the same pad script lands differently per run
  [no score]
  A8 2026-12-24: build-gui had no CMAKE_BUILD_TYPE, so the host+runtime were unoptimized while build-render is
  Release -> reconfigured `-DCMAKE_BUILD_TYPE=Release`, run wh_a10 -> paraLLEl scanouts of the character-creation
  scene (viewed /tmp/wh_a10_montage.png); score vs PCSX2 0.1178/0.1471 (694 frames), and host-vs-host against a
  reference-host frame 0.9114/0.9414 [A8]
  A9 2026-12-24: second windows-host run -> wh_a11, same scene, 0.1177/0.1471 vs PCSX2 and host-vs-host
  0.9201/0.9478 - the 0.9 gate holds on two runs [A9]

  DONE (2026-12-24): `include/halogen_platform.h` is the boundary (plain C: pad+time in; GS stream, present,
  audio, file/save requests out), implemented by `src/core/halogen_core.cpp` + `src/core/halogen_display.cpp`;
  hosts are `hosts/reference/` (CPU GS backend, one PNG per present) and `hosts/windows/` (paraLLEl-GS: SDL2 +
  Vulkan swapchain, or `--gs-dump` for an external renderer). `tests/test_platform_contract.py` (5 tests) fails if
  the contract header includes anything but stdint/stddef or if a core file pulls in an OS/graphics API.
  Both hosts render the same character-creation frame from one core: reference host 0.1047/0.1355 and
  0.1021/0.1348 vs PCSX2 (runs rh_a3/rh_a4), windows host 0.1178/0.1471 and 0.1177/0.1471 (wh_a10/wh_a11),
  host-vs-host 0.9114/0.9414 and 0.9201/0.9478 (>= 0.9 gate); side by side viewed in /tmp/host_pair_5250.png
  (identical spike-shard mesh + planks, paraLLEl's UI panel crisper than our display-page decode).
  Workarounds and costs, per rule 6: (a) the Windows host's picture comes from `winbridge replay` of a dump its
  dump mode writes, because WSL's Vulkan cannot run paraLLEl - it costs nothing the gate measures (same stream,
  same renderer, just on the 4090); (b) the two hosts are compared across two runs of one pad script, since a
  host cannot present and scan out the same guest frame in one process here - run-to-run variance is documented
  in PARKING and the numbers agree to <0.01 across runs.
  Also: the display decode moved out of `src/main_headless_render.cpp` into the shared core unit, so halogen-render
  and both hosts share one implementation (`make boot-check LABEL=r5-item5-shared-display`: GsSetCrt 1,
  display_fbp 280, lump 0, 0 exceptions, 647 frames vs the r5-item1 baseline's 639).
- [ ] **5a. Make the run to character creation fast.** (owner 2026-12-24.) `reloadDMA` takes 13.3 s of every
  14 s at character creation, so every attempt waits minutes for a run. Profile one canonical run (`perf record -g`
  or a counter per VIF/DMA/GS call) and fix the top cost first. Two leads from `docs/ps2recomp-ports.md`: no
  INTC_VIF1 (cause 5) completion interrupt is dispatched, so the guest may be busy-waiting on DMA it never hears
  finish; and DMAC completions are not buffered during in-flight chains. Keep each speedup only if the scorer and
  a viewed frame show the same picture as before.
  **Purpose:** every later item runs to character creation many times; this is the cheapest way to speed all of them.
  **Gate:** wall time from launch to frame 5250 on the canonical run, before and after, as a results row; the
  character-creation picture scores the same within noise (two runs); the profile's top five entries written here.
  Owner profile 2026-12-24 (`perf record -F 299 -g`, canonical run, reached f6712 in 280 s; perf is in
  `/usr/lib/linux-tools-6.8.0-149/perf`, not `/usr/bin/perf`): the main game thread holds 61% of samples and is the
  critical path. Of all samples, GS pixel work is ~47% (`WritePixelFor` 14.7%, `SampleTextureAxes` 5.9%,
  `DrawSprite`/`DrawTriangle` lambdas ~8%, texture fetch/combine ~5%) and it runs ON the main thread; the GS band
  worker threads sit nearly idle. VU1 interpreter ~34% (`commitReadyPipelines` 11.1%, `run` 6.1%,
  `normalizeOperand` 4.6%, `calculatePairReadyCycle` 2.7%, `execUpper` 2.3%, FMAC normalize ~3.8%). IOP ~5%,
  recompiled EE code small. Leads in order: rasterize only from a given frame (keep GS register, transfer and
  VRAM-upload handling; skip pixel writes before it), move rasterization onto the band workers, then trim the
  VU1 latency bookkeeping (`commitReadyPipelines` early-out when nothing is pending).

  Attempt log (round 5 item 5a, Codex 2026-12-24; metric = wall time from launch to the frame 5250 present of
  the canonical run, read off the dump dir's file mtimes against a `date +%s.%N` taken before launch):
  A1 baseline -> run b1 (`--dump-frames /tmp/frames_b1 --dump-frames-ranges 5000-5400`, log /tmp/run_b1.log):
  f5000 at 203.3 s, **f5250 at 221.4 s**, f5400 at 231.8 s, 6034 presents in the 280 s timeout; 24.6 f/s before
  frame 4900 and 14 f/s inside 5000-5400. Display score vs PCSX2 0.1284/0.1368 over 5000-5400;
  /tmp/b1_5250.png viewed = Barbarian Warrior panel + spike shards, i.e. the reference picture for every
  comparison below.
  A2 owner lead 1 (rasterise only from a given frame) -> [tmp] gate at the top of `GSCpuBackend::SubmitNow`
  (`HALOGEN_RASTER_FROM_FRAME`, vendor `ps2xRuntime/src/lib/gs/gs_cpu_backend.cpp`) -> run b2 with =5000: the
  gate fires (frames < 4900 go from 4896/4960 non-black, mean 177397 non-black pixels, to 67/4982, mean 812)
  but f5250 lands at **225.8 s** vs 221.4 s and the picture is unchanged (0.1286/0.1368) -> no gain, gate
  reverted. The pre-character-creation phase - 92% of the wall time to the target - is not bound by GS pixel
  work, however much of the profile it occupies.
  A3 where the 221 s goes -> `perf record -F 199 -g` (/usr/lib/linux-tools-6.8.0-149/perf) over 75 s of the
  canonical run, ungated (b3, /tmp/perf_b3.data) and gated (b4, /tmp/perf_b4.data). b3: 128.4 s of CPU in
  ~68 s of wall (1.9 cores of 28), 52% of samples in GS pixel work (`WritePixelFor` 30.2%, `DrawSprite` lambda
  10.8%, `SampleTextureAxes` 7.2%, GSMem fetch/offset ~9%), IOP ~11%. b4 with the gate on: **50.0 s of CPU**
  (0.74 cores) and only 5% more frames. Cutting 61% of the CPU for 5% more frames says the run is not
  CPU-bound; the limit is waiting or serialisation, not arithmetic. Top of b4: IOP `executeInstruction` 16.7%
  (+`Impl::step` 7.9%, `runCycles` 4.6%), VU1 ~14% (`commitReadyPipelines` 7.8%), `tolower` 4.2%.
  A4 halogen's own debug path -> `HALOGEN_NR_OFF=1` (the native-raster PNG writer, 5.4 GB per canonical run,
  frames 1739+): run b3nr reaches frame 4319 at 162 s where the baseline curve is at ~4050 (~6% faster) ->
  small, and it is our code rather than the vendor's.
  A5 `HALOGEN_R4A=1` on a 95 s canonical run (log /tmp/run_b6.log) splits the dispatch thread's time and names
  the hot guest site: engine frames per second equal vblanks per second in every interval (56.8/56.8, 50.5/50.5,
  ... 21.6/21.8), so the game emits exactly one frame per vblank and the run's speed IS the vblank rate;
  EE cycles run at 252-258 M/s early (86-88% of the 294.8 MHz hardware rate) and fall to ~177 M/s late;
  `waitForEvent` accounts for 0.15 s of 92 s, so the dispatch thread is not blocked on the event queue, and
  the single hottest guest site is **0x15ed18 = `reloadDMA__Fi`** (15.2 s of host time in one 16 s interval),
  which matches the owner's earlier "reloadDMA is 13.3 s of every 14 s at character creation".
  A6 (continued) the present loop is not the pacer either -> `HALOGEN_PRESENT_SLEEP_MS=1` (the 33 ms sleep in
  `src/platform_null.cpp::waitForFrame`) made presents race to 178/s (frame 5278 at 30 s) but stamp 5250 is the
  **title screen** (`/tmp/b7_5250.png` viewed, score 0.0000/0.0313 against the character-creation reference) and
  a r4a run of the same configuration (b8) shows the guest at 565 engine frames in 48.7 s (11.6/s) with one
  `reloadDMA` call taking 1.1 s: stamps count present-loop iterations, so removing the sleep only moves the
  landmark, and hammering the loop steals CPU/locks from the guest. Probe reverted; default stays 33 ms.
  A7 `PS2X_GS_THREADS=1` (rasterise inline instead of on band workers) -> run b9: 3257 presents at 151 s =
  21.6 f/s against the baseline curve's ~3769 at the same instant, i.e. 14% **slower**: the eight band workers
  are worth about 20%, so owner lead 2 (move rasterisation onto the band workers) is already in place.

  PARTIAL (2026-12-24): answered - what the 221 s is made of, and that none of the item's three leads moves it.
  Missing - a speedup that keeps the character-creation picture at frame 5250.
  PROVISIONAL: the run to character creation is bound by **guest engine-frame production**, not by host-side
  compute: the game emits exactly one engine frame per vblank (A5: fps == vblanks/s in every interval), vblanks
  are scheduled in EE cycles, and charged EE cycles run at 252-258 M/s early = 86-88% of the 294.8 MHz hardware
  rate. Character creation needs ~10.5k engine frames with this pad script, so ~200 s is the floor at 50 fps;
  the baseline's 221 s is within 15% of it. Every host-side lever measured is small or negative: skipping all
  pre-target pixel work +5% (A2), native-raster debug path off +6% (A4), inline rasterisation -14% (A7), and
  the run uses 0.74-1.9 of 28 cores (A3), so there is no compute headroom to reclaim.
  NEXT LEAD: raise the engine-frame rate rather than cut work per frame. Two candidates, in order: (1) why
  charged EE cycles run at 86-88% of the hardware rate instead of ~100% (round 4 item 1's instruction-count
  charging plus the synchronous VU1/GS/IOP work inside `reloadDMA`) - worth up to ~17%; (2) decoupling vblank
  delivery from real time so the guest runs faster than 60 Hz, which b7/b8 show changes which stamp is
  character creation and therefore needs the canonical pad script re-tuned (owner decision).

  REOPENED (owner 2026-12-24) with both NEXT LEAD decisions made:
  (a) **Turbo is allowed for headless runs:** deliver vblanks when the guest reaches them in EE cycles, not when
  real time does, behind a flag (default off in the hosts meant for play). Landmarks become engine frames (the
  vblank count), not present-loop stamps; retime the canonical pad script in engine frames if needed, and update
  the run command under References once the same character-creation picture is reached (scored, viewed).
  (b) **The pad script may be tightened:** earlier presses are fine if the same character-creation picture
  results. Lead (1), the 86-88% cycle rate, is allowed too but comes after (a).
  Gate unchanged: wall time to character creation before and after, picture the same within noise (two runs).

- [ ] **6. Split the spike bug: VU1 core or VU1 input.** (owner 2026-12-24.) Item 3 cleared the EE side: the
  record matches PCSX2, and the divergence is in VU1 memory at the 0x210 kick. Build a standalone harness that
  runs one VU1 program from a VU1 data + micro memory image (our `normalizeOperand` and FMAC paths, no game loop).
  Feed it the oracle's `vu1Memory.bin` / `vu1MicroMem.bin`, and our `/tmp/ora_vu1.bin`. The save state is not
  taken at a 0x210 kick, so first find which oracle region is 0x210 input; if none is usable, run the VIF1
  packets that feed 0x210 (EE RAM, equal on both sides) through our VIF1 unpack and diff the result against the
  oracle's VU1 memory instead.
  **Purpose:** one experiment decides where the spike fix goes.
  **Gate:** a verdict in `docs/oracle-notes.md`: "core" (correct input, our core makes huge output) or "input"
  (our VIF1 unpack writes values the oracle does not), with the harness command and the first diverging word.
- [ ] **7. Find the first wrong instruction or unpack.** If item 6 says core: step 0x210 one instruction at a
  time and report the first instruction whose result leaves the oracle-plausible range (flags, clamp path,
  register read, latency). If input: the first VIF1 command (unpack mode, mask, CL/WL, offset, TOPS/double
  buffering) whose output differs.
  **Purpose:** turns "spikes" into one line of code.
  **Gate:** the instruction or VIF command, its address, inputs and our vs expected output, written under this item.
- [ ] **8. Fix the spikes.** Fix what item 7 found, in the vendor fork with a unit test in the item 6 harness.
  **Purpose:** the character renders; this is the biggest visible gap to PCSX2.
  **Gate:** warrior whole in the reference host and in a paraLLEl-GS replay (both viewed), scene score clearly
  above the 0.147 baseline (two runs).
- [ ] **9. Check the other VU1 programs.** Run the item 6 harness (or the VU1 memory diff) for the world
  programs 0x220/0x230 and the others that run at character creation (0x60, 0xf0/0x120, 0x1d0, 0xb8/0xc0).
  **Purpose:** catch the same class of bug before levels show it on props and terrain.
  **Gate:** a table in `docs/oracle-notes.md`, one row per program: matches, diverges (first word), or not testable.
- [ ] **10. Start in the first level from a memory-card save.** WAITS ON OWNER: skip it until
  `oracle/mc-level1/` exists. The owner plays to the first level in PCSX2, saves in game to the memory card, and
  makes save state slot 3 at the same spot. Do not play the game with a long pad script: extract the save from
  the PCSX2 card into an `mc0/` folder under the gitignored `oracle/`, pass it with `--mc-root`, and use a short
  pad script that only loads the save from the main menu. List what breaks (crashes, hangs, missing screens,
  exceptions) with frame numbers, then repeat the item 3 comparison against slot 3 for the level's data.
  **Purpose:** shows how much of the game runs, and starts the next round from known-good data.
  **Gate:** a list under this item (how far it got, every failure with frame and log line) and a slot-3 section
  in `docs/oracle-notes.md`.
  Survey side items to fold in when a level needs them: INTC_VIF1 (cause 5) dispatch, texture cache invalidation.

Deferred (in order): the emulated display page (MotorStorm's display mirror, see `docs/ps2recomp-ports.md`),
full speed (60 fps at character creation, after item 5a), the Windows paraLLEl-GS host as a
playable window with pad input, audio (LLE IOP + SPU2), bring-your-own-disc packaging + CI, HLE of the VU1
programs (`docs/vu1-programs.md`), the Pi.
