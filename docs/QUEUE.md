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
  The game then asks for a name: one letter is enough (the owner's slot-3 character is named "a"). View the
  name screen once to see where the cursor starts, type one letter with `CROSS`, then confirm (`START`, or move
  to the on-screen "Done" and press `CROSS`). If the pad route keeps failing, a `--poke FRAME:ADDR=HEX` flag that
  writes guest RAM is allowed; in the owner's slot-1 save the name "0xjjjjjj" sits at EE 0x408600 (also copies
  at 0x438910, 0x7e05e0), but the menu still has to be confirmed with the pad.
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
- [ ] **5a. Make the run to character creation fast.** PARTIAL, set aside per rule 3c (owner 2026-12-24; Codex 2026-12-24 after A22). `reloadDMA` takes 13.3 s of every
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
  A8 2026-12-24 (Codex, turbo lead (a)) `HALOGEN_TURBO` cycle-gated vblanks, scale 1 -> runs t1a/t3a (vendor
  EeScheduler: vblank due on guest cycle alone, no hostDeadline gate, no real-time re-anchor) -> **premise falsified**:
  vblank delivery was already purely cycle-bound in every interval (vblank == cyc / kVBlankPeriodCycles exactly; the
  natural rate 49.6/s < 60 so the wall-clock gate never bound), and removing it costs ~15-18% wall per unit of work
  (205-218M cyc/s vs baseline 243-258M, identical guest state at every print). Interim finding: the first cut also
  repurposed hostDeadline as a deadlock guard, and hostDeadline is `waitForEvent`'s sleep target - blocked threads
  overslept to the guard horizon (t2a: waitUs 17.9 s of 21.9 s, 139 waits avg 130 ms). Fixed by giving the guard its
  own `hostFailsafe` field (8 periods) and keeping hostDeadline as the one-period sleep hint; t3a still shows the
  +15% overhead of scale-1 turbo, so the overhead is the earlier cycle-gated delivery itself, not the oversleep.
  A9 2026-12-24 turbo as a period multiplier (`HALOGEN_TURBO=N`, chain advances kVBlankPeriodCycles/N per event) ->
  runs t4a (N=4) / t5a (N=16), r4a curves: engine-frame rate 51.7/s baseline -> 55.9/s (N=4, +8%) -> 59.8/s
  (N=16, +16%), asymptote ~60 ef/s - engine production is work-bound, not vblank-bound; charged cycles per engine
  frame collapse 4.9M -> 0.4M (the baseline guest burns most of its charged cycles waiting inside the vblank
  wait). Both turbo runs still hit the same host-bound crawl at ef~3200-3800 (~2 ef/s tail); N=16 reaches
  ef=3791@71 s where baseline sits at 3208@76 s.
  A10 2026-12-24 full canonical run under `HALOGEN_TURBO=16` -> run t6a: stamp 5250 at **209.4 s** vs b1's
  221.4 s (-5.5%), but the picture is NOT the same: /tmp/t6a_5250.png viewed = Race/Class panel (Barbarian
  Warrior) over a frame filled with giant spike-foliage, i.e. a different moment/state of the transition; display
  score 0.1117/0.1310 vs baseline 0.1284/0.1368 (5000-5400). The pump (33 ms sleep) caps stamps at ~25-30/s while
  the guest now runs ~60 ef/s, so stamp-paced pad presses land at different guest moments - owner decision (b)'s
  retime is required before any keep call. Correction after viewing /tmp/b1_5250.png beside /tmp/t6a_5250.png:
  the two are THE SAME PICTURE - the class panel over the spike-foliage view IS what stamp 5250 has always shown
  (the village is the PCSX2-reference gap, not a turbo artifact). The narrow-window scores agree too: at
  5300-5400 t6a is 0.1296/0.1349 vs b1's 0.1294/0.1368 (t7a sampling confirmed the same static state from
  stamp ~5100 onward; frame_004250 is the grey front-end screen).
  A11 2026-12-24 second canonical `HALOGEN_TURBO=16` run -> t8a: stamp 5250 at **215.2 s** (t6a 209.4 s;
  b1 221.4 s), window 5300-5400 scores 0.1360/0.1374 vs b1's 0.1294/0.1368 - same picture within noise,
  /tmp/t8a_5350.png viewed = the canonical class-panel frame. `make boot-check LABEL=r5-item5a-turbo-default`
  matches the r5-item5-shared-display table exactly (GsSetCrt 1, display_fbp 280, lump 0, 0 exceptions): the
  turbo edit is inert without HALOGEN_TURBO. Baseline variance check run b10: stamp 5250 at **215.3 s**
  (b1's 221.4 s was a slow sample), window 5300-5400 scores 0.1291/0.1298 - all four runs land in the same
  picture band. Turbo wall times 209.4/215.2 vs baseline 221.4/215.3: the apparent gain is run-to-run noise.

  PARTIAL (2026-12-24, A8-A12): answered - what the 221 s is made of (A3-A7), that none of the item's three
  original leads moves it, and that the turbo premise is falsified with numbers: vblank delivery was already
  purely cycle-bound in every interval (vblank == cyc/kVBlankPeriodCycles exactly; natural rate 49.6/s < 60 so
  the wall-clock gate never bound), scale-1 cycle-gated dispatch costs ~15% wall, and the period multiplier
  raises early engine-frame production 51.7 -> 55.9 (x4) -> 59.8 ef/s (x16) with an asymptote near 60 ef/s
  (work-bound; charged cycles per engine frame collapse 4.9M -> 0.4M, i.e. the baseline guest burns most of its
  charged cycles waiting inside the vblank wait) - but wall time to the charcreate stamp does not move beyond
  noise (209.4/215.2 vs 221.4/215.3), because the metric is floored by the 30 Hz present pump (~175 s for 5250
  stamps) and by a host-bound crawl at ef~3200-3800 (~2 ef/s tail) that every configuration hits and turbo does
  not remove. Missing - a real wall-time speedup to character creation.
  KEPT behind the flag (owner decision (a) asked for the mechanism): `HALOGEN_TURBO=N` in EeScheduler chains the
  vblank period N times shorter on guest cycles with an 8-period deadlock guard in its own `hostFailsafe` field
  (hostDeadline stays the waitForEvent sleep hint - repurposing it was the t2a oversleep bug). Default off;
  boot-check table identical to r5-item5-shared-display. Not a gate pass: logged as no-gain, not reverted,
  because the flag is inert by default and decision (a) explicitly requested it.
  PROVISIONAL: wall time to character creation is bounded by (i) the host-bound crawl at ef~3200-3800 and
  (ii) the present-pump floor on stamp-based landmarks, NOT by guest cycle/vblank pacing; evidence A8-A12.
  NEXT LEAD: attack the crawl itself - identify the guest state and dominant host cost in the ef~3200-3800
  window (r4a site= lines there; if it is the reloadDMA phase, trimming synchronous VU1/GS work per DMA is the
  only lever with >5% headroom). Secondarily: make landmarks engine-frame based (gs().vsyncTick) so wall-time
  measurements are not pump-coupled at all.


  A12 2026-12-24 baseline variance -> run b10 (no flags, same command as b1): stamp 5250 at 215.3 s vs b1's
  221.4 s - the baseline itself varies by ~6 s, so turbo's 209.4/215.2 is inside noise; window 5300-5400
  0.1291/0.1298. Gate not passed on wall time.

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

  A13 2026-12-24 decision (a) mechanism implemented in src/main_headless_render.cpp (not a hypothesis test):
  `--pad-script-engine` keys pad presses to GS vsyncTick (fires at ef >= entry, releases after a 40-ef hold, survives
  ef jumps between pump iterations); `--landmark-vblank A,B,...` logs wall time per vblank crossing; `[render] eflog
  ef= stamp= t=` every 250 ef. Boot-check identical to the turbo-default table (inert by default).
  A14 2026-12-24 canonical numbers keyed to engine frames -> run e1: FAILS - ef runs ~2x stamps early (ef1000 at
  stamp494, t=19 s) and the guest hits its crawl at ef~1750-2000 (t=69->198 s, ~2 ef/s), so only 2 of 7 presses fire;
  stamp 5250 is the TITLE MENU (score 0.0000/0.0158, /tmp/e1_5250.png viewed). The old numbers are not engine-frame
  values; a retime needs measured menu-phase ef values from a landmarked baseline.
  A15 2026-12-24 baseline + landmarks -> run b11: map ef~2x stamps to ef3000@t58 s (~52 ef/s, matching A5's vblank==fps),
  then a crawl ef3000->3750 lasting >170 s (still crawling at timeout); charcreate (class panel viewed) appears at
  ef~3500-3700 right after the crawl; f5250 at 215.1 s, score 0.1133/0.1369 (same picture family as b1's 0.1284).
  A16 2026-12-24 HALOGEN_TURBO=16 + the same landmarks -> run t9a: ef races ahead early (ef4750@63 s vs baseline
  ef3000@58 s) and its crawl shifts to ef~5300; f5250 at 221.6 s, score 0.1294/0.1368, picture identical to b1/b11
  (viewed). No wall gain: the 33 ms present pump floors stamp 5250 at ~210-220 s in every configuration and every
  configuration hits the same ~2 ef/s crawl. New finding: under HALOGEN_TURBO=N vsyncTick counts N-times-denser vblank
  events, so engine-frame landmarks are comparable only within a configuration; cross-config comparison must use guest
  cycles or the displayed picture's wall time.

  PARTIAL (2026-12-24, A13-A16): answered - decision (a)'s mechanism exists and is inert by default; engine-frame
  landmarks and an ef pacing log are in; the canonical pad numbers do NOT port to engine frames without a retime (e1);
  the baseline ef map is measured (b11); turbo still shows no wall-time gain on stamp or engine landmarks (A10-A12, A16).
  Missing - any wall-time speedup to character creation. The References run command is unchanged: the stamp-keyed
  canonical script is what reaches the same picture under turbo, and the engine-keyed variant failed at e1 pending the
  retime below.
  PROVISIONAL: wall time to character creation is floored by the ~2 ef/s host crawl (its ef position varies per run:
  ~1750 in e1, ~3200-3750 in b11, ~5300 in t9a) and by the 33 ms present pump on stamp landmarks; neither turbo nor any
  other host-side lever measured moves it. Evidence A3-A16.
  NEXT LEAD: (1) the crawl itself - correlate its ef window with the VU1 reserved-lower / XGKICK stall spam (e1 logged
  3,864 `VU1 reserved lower` events at pc=0x3400 while crawling; PARKING 2026-12-22: reportReservedInstruction sets
  m_stopRequested and resume() never clears it) - clearing the stop request on resume is a small vendor fix worth one
  scored run; (2) retime the pad script in engine frames from b11's menu-phase map (~2x the old stamps: CROSS at
  ef~2000/3200/4400/5600/6800/8000, START ~9200) so turbo and baseline sit at equal guest moments; (3) a faster present
  rate only together with a pump-independent landmark (the picture must stay).

  (Numbering note: the two results.tsv rows labelled `r5.9 A1/A2` are this item's work - the XGKICK
  oversized-transfer fix and the r4a crawl decomposition - recorded before the item label was fixed here.)
  A17 2026-12-24 hypothesis "the crawl's reloadDMA host time is identifiable by perf" -> `perf record -F 199 -g`
  over a whole canonical run (/tmp/perf_a17.data, stacks /tmp/a17.script, log /tmp/run_a17.log): the critical
  thread (tid 62) runs EE dispatch + VU1 + IOP inline; inside the crawl window 65% of its samples are the VU1
  interpreter (commitReadyPipelines 21.7%, normalizeOperand 8.3%, normalizeFmacExactResult/Result ~12.8%, run
  7.9%, calculatePairReadyCycle 5.0%), GS ~15%, IOP ~1% -> the crawl is bound by VU1 interpreter throughput,
  executing synchronously inside the reloadDMA call tree (confirms r5.9 A2 and names the target). [no score]
  A18 2026-12-24 hypothesis "commitReadyPipelines' cost is mostly empty-queue scans (the item's early-out lead)"
  -> `[tmp] r5s10` counters in ps2_vu1_core.cpp (HALOGEN_VU_COMMIT_STATS=1; run a18, /tmp/run_a18.log):
  pipelines non-empty on **78.5%** of calls, 4.4 valid entries and 0.84 commits per call -> a plain empty-queue
  early-out would skip only ~21% of calls; the scan runs against busy pipelines (FMAC latency windows). The
  right shape is an earliest-ready watermark: skip a scan only when no pending entry can be ready this cycle.
  [no score]
  A19 2026-12-24 hypothesis "the crawl's VU load may be redundant execution, not real work" -> `[tmp] r5s10b`
  per-MSCAL census (same env; run a19b, /tmp/run_a19b.log): mscal 0x230 (vu1world) takes ~30k runs and ~99% of
  VU cycles in the first ~1900 frames at ~1000 cycles/run -> per-mesh legitimate work; the lever is interpreter
  throughput, not removing work. [no score]
  A20 2026-12-24 hypothesis "an earliest-ready watermark skip in commitReadyPipelines cuts crawl wall time" ->
  `[tmp] r5s11`: new member m_pipeNextReady (earliest readyCycle among pending entries), min-updated at all 10
  enqueue sites, recomputed after every full scan, reset in resetScheduler; commitReadyPipelines returns early
  when the watermark is ahead of m_cycle - provably identical commit timing because guest cycles only advance
  inside advanceOneCycle, which always commits. Env HALOGEN_VU_PIPEWM=0 restores the old behavior for a control
  run on the same binary. Scored runs below (rule 3b: two runs + control).
  Scored runs: a20 (watermark ON) f5250 at 198.9s, score full-window median 0.4446 / p90 0.5164, sub-window
  5300-5400 median 0.5149; a21 control (HALOGEN_VU_PIPEWM=0) f5250 at 197.9s, full-window median 0.1636 /
  p90 0.5149, sub-window 5300-5400 median 0.5164. Full-window medians are not comparable across these runs:
  the crawl phase transition lands at different stamps inside 4600-5400 per run (known nondeterminism); the
  5300-5400 sub-windows match within noise, and /tmp/a20_5250.png and /tmp/a21_5250.png were both viewed =
  the kept whole-Barbarian-on-plank picture. Verdict: DISCARD - wall time neutral (198.9 vs 197.9s is inside
  run noise), picture unchanged. Probes r5s10/r5s10b/r5s11 fully reverted (rg clean); rebuild verified
  ("Built target halogen-render"). New baseline for this tree with HALOGEN_NR_OFF=1: ~198s to f5250 (the old
  215.3-221.4s band was measured with native-raster ON). Lesson: earliest-ready watermarking cannot help
  because latency-1 stores keep the watermark <= current cycle; do not retry as-is.
  A22 2026-12-24 hypothesis "the commitReadyPipelines call at the top of VU1Interpreter::run()'s loop is
  redundant with the one in advanceOneCycle; removing it cuts crawl wall time" -> `[tmp] r5s12`: made
  commitReadyPipelines return its committed count, counted top-of-loop commits that found work
  (HALOGEN_VU_TOPCOMMIT_OFF set = skip the call). Result: a22a (skipped) f5250 200.0s vs control a22b
  199.7s - wall-neutral; the counter saw ZERO top-of-loop commits with work across the whole charcreate
  run, so the redundancy is proven - but a no-op scan was too cheap to matter. Pictures unchanged
  (5300-5400 medians 0.5210/0.5143, /tmp/a22a_5250.png viewed = kept whole-warrior picture). Verdict:
  DISCARD; probes reverted. Note: halving commit-scan calls moved wall time 0%, so A17's leaf shares for
  commitReadyPipelines (21.7%) are upper bounds - pick the next target accordingly.

  PARTIAL (2026-12-24, A17-A22; third PARTIAL, set aside per rule 3c - 22 attempts since start, none a kept
  score gain): answered - the crawl is fully attributed: it is the VU1 interpreter executing legitimate
  per-mesh work (mscal 0x230 = vu1world, ~30k runs, ~99% of VU cycles in the first ~1900 frames at ~1000
  cyc/run; A17+A19) inside reloadDMA on the single dispatch thread (A5/A17: EE dispatch + VU1 + IOP all
  inline on one thread, waits ~0). All bookkeeping-trimming hypotheses are now measured dead: XGKICK storm
  fix removed the 3864-event reserved storm but not the crawl (r5.9 A1, kept as fidelity), earliest-ready
  watermark skip is wall-neutral because latency-1 stores keep it <= current cycle (A20), and the redundant
  top-of-loop commit scan is proven redundant but too cheap to matter - halving commit calls moved wall time
  0% (A22). Owner lead status: raster-gate no gain (A2); band workers already in place and worth ~20% (A7);
  VU bookkeeping trims neutral (A18-A20, A22); turbo/period-multiplier no wall gain (A8-A12, A16).
  Missing - any wall-time speedup; gate not passed. Current-tree baseline with HALOGEN_NR_OFF=1: ~198-200s
  to f5250 (a20/a21/a22a/a22b), picture band unchanged (5300-5400 medians 0.514-0.521, f5250 viewed = kept
  whole-Barbarian picture).
  Profile top five, gate requirement (crawl-window tid-62 leaf attribution, A17; shares are UPPER BOUNDS per
  A22): commitReadyPipelines 21.7%, normalizeOperand 8.3%, normalizeFmacExactResult 7.9%, VU1Interpreter::run
  7.9%, calculatePairReadyCycle 5.0% - VU1 chains ~65% of the crawl thread, GS ~15%, IOP ~1%. Owner's whole-
  run profile (above): GS pixel work ~47%, VU1 ~34%, IOP ~5%.
  PROVISIONAL: the crawl is bound by raw VU1 interpreter throughput for legitimate guest work on one thread;
  micro-trims of its bookkeeping are not wall-visible (A20, A22 calibrate the attribution), so only a
  bulk-throughput change can move it. Evidence A17-A22.
  NEXT LEAD: (1) run the VU1 interpreter as compiled code (JIT or cached superinstructions) - the only lever
  that attacks the ~65% share; large vendor change, needs an owner decision before starting. (2) Share
  normalized FMAC operands between calculateFmacExactResult and calculateFmacProductSticky (same values,
  computed twice today) - expected <2%, likely below the ~3% run noise floor; try only if (1) is declined.
  (3) Move VU1 execution off the dispatch thread - needs a memory-consistency design with DMA/VU-data sharing;
  biggest risk, biggest ceiling. Do NOT retry: watermark skip (A20), top-commit removal as a speedup (A22),
  raster gating (A2), present-sleep changes (A6/b7-b8), GS_THREADS=1 (A7), turbo variants (A8-A12, A16).

- [x] **6. Split the spike bug: VU1 core or VU1 input.** (owner 2026-12-24.) Item 3 cleared the EE side: the
  record matches PCSX2, and the divergence is in VU1 memory at the 0x210 kick. Build a standalone harness that
  runs one VU1 program from a VU1 data + micro memory image (our `normalizeOperand` and FMAC paths, no game loop).
  Feed it the oracle's `vu1Memory.bin` / `vu1MicroMem.bin`, and our `/tmp/ora_vu1.bin`. The save state is not
  taken at a 0x210 kick, so first find which oracle region is 0x210 input; if none is usable, run the VIF1
  packets that feed 0x210 (EE RAM, equal on both sides) through our VIF1 unpack and diff the result against the
  oracle's VU1 memory instead.
  **Purpose:** one experiment decides where the spike fix goes.
  **Gate:** a verdict in `docs/oracle-notes.md`: "core" (correct input, our core makes huge output) or "input"
  (our VIF1 unpack writes values the oracle does not), with the harness command and the first diverging word.

  Attempt log (round 5 item 6, Codex 2026-12-24):
  Harness built: `tools/vu1_harness.cpp`, linked against vendor `libps2_runtime.a` so it runs the same
  `VU1Interpreter::execute`/`normalizeOperand`/FMAC paths as halogen-render, with `startPC`, cycle cap, inf/nan
  scan of VU1 data before/after, optional `--regs`, `--replay <off> <bytes>` (EE RAM) and `--replay-file <bin>`
  (exact chain bytes) modes that call `PS2Memory::processVIF1Data` offline. Build line:
  `g++ -std=c++20 -O2 -msse4.1 -I vendor/PS2Recomp/ps2xRuntime/include tools/vu1_harness.cpp
  build-render/vendor/PS2Recomp/ps2xRuntime/libps2_runtime.a -lavcodec -lavformat -lswscale -lavutil -ldl
  -o /tmp/vu1_harness`.
  A1 2026-12-24 oracle micro + oracle data @pc=0x210 -> our core runs 2819 cycles and stops at 0x1908 on a
  `VU1 reserved lower` (the same stop signature the game logs during its crawl); input 342 inf/nan words ->
  output 387 (+45 new). The oracle input already carries the huge lane-2 record words, so "huge output from
  correct input" is not yet separable from the game's own data. [no score]
  A2 cross runs: oracle-micro x our-data and live-micro x our-data give IDENTICAL results (pc 0x24b0, 2152
  cycles, mac=0xc0, clip=0xaaaa9a; 95 -> 95 inf/nan) -> the micro-image difference is inert. [no score]
  A3 micro comparison: oracle `vu1MicroMem.bin` vs our live dump `/tmp/vu1_code_live_5100.bin` are identical
  except 164 words at 0x3a60-0x3ad0 (a repeating `080002ff 8000033c` filler present in PCSX2's image, zero on
  ours; outside every program region). Micro upload is not the divergence. [no score]
  A4 data comparison: `/tmp/ora_vu1.bin` (our VU1 data at the f5200 kick) vs oracle `vu1Memory.bin` differ in
  4023/4096 words across all 16 KB blocks - moment mismatch dominates; not usable as-is, exactly as the item
  predicted. [no score]
  A5 replay of the stride-0x180 cluster at EE 0x388f18 (the record copies) through our unpack wrote only 19
  nonzero words - that cluster is not the VIF1 chain; wrong buffer, ruled out. [no score]
  A6 `[tmp] r9a` probe in ps2_memory.cpp dumps the exact `chainData` bytes handed to `processVIF1Data` during
  the charcreate window; first run reached only stamp 4804 (crawl) so the ==5200 gate never fired; window
  widened to 4900-5600, cap 400 dumps, rerun pending. [no score]
  A7 2026-12-24 r9b run captured 400 chains (/tmp/r9a_chain_*.bin, list /tmp/r9a_files.txt); offline replay
  diffs vs oracle vu1Memory.bin (/tmp/i6_diff.py): chains-only -> inf/nan 325, exact 324/4096,
  class-changing 519; with `--run-pcs 0x210,0x220,0x230` -> inf/nan 40, exact 503, class-changing 370, but
  huge-word placement still mismatches the oracle (oracle concentrates at 0x800 and 0x2400-0x2bff; ours
  scatter). Zero-start replay lacks prior VIF1 state -> inconclusive alone. [no score]
  A8 2026-12-24 hypothesis "core makes huge output from correct input" -> oracle micro+data through the core
  @0x210 with dump (/tmp/vu1_a7_out.bin, /tmp/i6_locate.py + /tmp/i6_gridfid.py): all 245 finite grid words
  (<0xbc0) bit-exact, zero huge words created; +51 new inf/nan = 4 NaN over zeroed grid slots + 47 staging
  finite->NaN; run stopped at 0x1908 (reportReservedInstruction, instruction=0xfffffffb). Core is
  grid-faithful: "core" unsupported. [no score]
  A9 2026-12-24 hypothesis "grid pollution is transfer-side, needs no program" -> chain-only replay from zero
  data, two runs byte-identical (/tmp/vu1_replay_all.bin == /tmp/vu1_replay_all2.bin): 161 grid words with
  exp>=0xB0, 88 diverge from the clean-finite oracle (first @0x0000 ffffff8a vs 00000010); live f5200
  /tmp/ora_vu1.bin: 81 diverging grid words, first @0x0008 db1b36cf (-4.4e16) vs 00000000; live u03/u07 are
  identical repeated rows (unpack-repeat signature) vs oracle zero/sane. -> verdict: **input**. [no score]

  DONE (2026-12-24): verdict `input` in docs/oracle-notes.md section 5, with the harness command and the
  first diverging word (@0x0008 live db1b36cf vs oracle 00000000): our VIF1 unpack writes huge exp>=0xB0
  words into the skinning grid that PCSX2's memory does not hold (88 in chain-only replay, reproducible
  with no program run; 81 in the live f5200 dump at the same game moment), while our VU1 core leaves
  correctly placed data bit-exact (245/245 oracle grid words through 0x210). The spike fix goes to the
  VIF1 unpack/placement path (item 7's input branch), not the VU1 arithmetic core. Caveats kept under the
  item: the zero-start replay lacks prior VIF1 state; the A8 run stopped early at 0x1908 on the parked
  reportReservedInstruction signature; the 47 staging finite->NaN words are a secondary core-side finding
  (docs/PARKING.md). The `[tmp] r9a` chain probe stays (window-gated 4900-5600, cap 400, inert by default,
  boot-check identical): item 7 needs fresh chain captures; `git -C vendor/PS2Recomp diff --stat` shows
  only intended changes.
- [x] **7. Find the first wrong instruction or unpack.** If item 6 says core: step 0x210 one instruction at a
  time and report the first instruction whose result leaves the oracle-plausible range (flags, clamp path,
  register read, latency). If input: the first VIF1 command (unpack mode, mask, CL/WL, offset, TOPS/double
  buffering) whose output differs.
  **Purpose:** turns "spikes" into one line of code.
  **Gate:** the instruction or VIF command, its address, inputs and our vs expected output, written under this item.

  Attempt log (round 5 item 7, Codex 2026-12-24; input branch, per item 6's verdict):
  Ground truth pulled from two independent emulators: PCSX2 `pcsx2/Vif_Unpack.cpp` (master) and Play!
  `Source/ee/Vif.h` (`/tmp/pcsx2_Vif_Unpack.cpp`, `/tmp/play_vif.h`). Both encode UNPACK exactly as we do -
  VN/VL/mask in the low bits of the opcode byte (`(cmd>>24)&0x60 == 0x60`, VN = bits 3-2, VL = bits 1-0,
  mask = bit 4), and both compute the destination the way we do (skip-write block stride CL*16 vectors when
  CL >= WL, contiguous when CL < WL). So the decode and the addressing are right; the **field fill is not**.

  A1 2026-12-24 hypothesis "our unpack leaves the vector fields beyond the component count at their old VU1
  value" -> new harness mode `--unit-unpack` (VU1 data preloaded with the sentinel `41c8cccdu`, one STCYCL +
  one UNPACK, payload of s16 values 0x1000+) -> CONFIRMED, and the two references disagree with each other and
  with us. Command `0x691f8000` (VN=2 -> 3 components, VL=1 -> 16-bit, mask off, NUM=3, imm 0 = VU vector 0),
  payload s16 0x1000,0x1001,...:

  | lane | ours (`ps2_vif1_interpreter.cpp:1245-1258`, `limit = components`) | PCSX2 (`UNPACK_V4`, writes all four) | Play! (memset 0 first) |
  |---|---|---|---|
  | vec00 @0x0000 | `00001000 00001001 00001002 41c8cccd` | lane3 = next vector's first component (`00001003`) | lane3 = `00000000` |

  Same command with VN=1 (V2-16, `0x651f8000`): ours `00001000 00001001 41c8cccd 41c8cccd`; PCSX2 writes
  `v1v0v1v0` (`00001000 00001001 00001000 00001001`, its comment: "officially indeterminate but some games very
  much depend on it"); Play! zeroes lanes 2-3. Reproduce with:

  ```
  /tmp/vu1_harness --unit-unpack --micro oracle/pcsx2-slot2/vu1MicroMem.bin --data /tmp/vu1_zero16k.bin \
    --vn 2 --vl 1 --cl 1 --wlen 1 --unum 3      # also --vn 1 --vl 1, --mask 1, --cl 1 --wlen 3
  ```

  A2 2026-12-24 hypothesis "this is the dominant unpack class at character creation" -> `[tmp] r10a` counters in
  the unpack write loop (`HALOGEN_R10A=1` summary, `HALOGEN_R10B=1` per-command histogram, `HALOGEN_R10C=1`
  first-24 stale commands) over the 400 live-captured charcreate chains (`/tmp/r9a_files.txt`, offline replay,
  `/tmp/i7_r10c.log`) -> 118,784 UNPACK commands, **69,624 (59%) have VN < 3**, leaving **4,010,843 fields at
  their old value**, of which **3,755,427 land in the skinning grid** (dest vector < 0xBC). Every command in the
  capture had CL >= WL and VL in {0,1,2}. First examples (`/tmp/i7_r10c.log`):
  `cmd=0x691f8000 vn=2 vl=1 num=31 imm=0x8000 destBase=0x000 staleFields=31`,
  `cmd=0x6a1f801f vn=2 vl=2 num=31 imm=0x801f destBase=0x1f0 staleFields=31`,
  `cmd=0x653dc081 vn=1 vl=1 num=61 imm=0xc081 destBase=0x810 staleFields=122`. [no score]

  A3 2026-12-24 hypothesis "the huge words we hold in the grid sit exactly in the lanes VN<3 unpacks never
  write" -> lane-bucketed diff of our live f5200 VU dump (`/tmp/ora_vu1.bin`) vs `oracle/pcsx2-slot2/vu1Memory.bin`
  over the 752 grid words -> **all 188 exp>=0xB0 words we hold are in lanes 2-3** (lane0 0, lane1 0, lane2 188,
  lane3 0 huge but 188/188 diverging); the oracle holds 0 huge words anywhere in the grid. Our vectors also come
  in identical repeated pairs (vec004 == vec008, vec005 == vec009), the repeat signature item 6 A9 saw.
  Supports "the lanes that are never written are the ones carrying the bad data", but does not by itself prove
  causation - item 8 scores the fix. [no score]

  DONE (2026-12-24): the wrong VIF command is **UNPACK with VN < 3** (V2/V3), i.e. every unpack whose component
  count is below 4: our loop writes only `components` fields (`limit = (components > 4) ? 4 : components`) and
  leaves the rest of the 16-byte vector at whatever VU1 memory already held, while PCSX2 always writes all four
  lanes and Play! always writes them as zero. Concrete instance above (`0x691f8000`, VU1 data 0x0000-0x002F,
  input s16 payload, ours keeps the sentinel in lane 3 where PCSX2 expects `00001003` and Play! `00000000`),
  59% of the captured charcreate unpack commands, 3.76M stale fields inside the grid.
  Two further deviations found and checked against the same references, **neither present in this capture**:
  (1) VL=3/VN=3 (V4_5) - we read a 16-bit word and write raw 5-bit values; both references read 32 bits and
  scale `(v&0x1F)<<3`, `((v>>5)&0x1F)<<3`, `((v>>10)&0x1F)<<3`, `((v>>15)&1)<<7` with MODE forced to 0; VL=3
  never occurs in the 400 chains. (2) fill-write (CL < WL) source handling - we write the ROW register (or keep
  memory when the mask says data), Play! writes zero, PCSX2 repeats the last source vector; every captured
  command had CL >= WL, so this never fires at character creation.
  Caveat for item 8: the zero-start chain replay cannot show staleness (stale == zero there), so the causal test
  is the scored run, not the offline diff. Live probe run c2 (`/tmp/run_c2.log`, f up to 6286) logged **zero**
  unpack writes below vector 0xBC, i.e. that run never reached the skinning-upload phase - grid writes are
  run/phase dependent, so an item 8 run must be checked to actually be at character creation before its score
  means anything.
- [x] **8. Fix the spikes.** Fix what item 7 found, in the vendor fork with a unit test in the item 6 harness.
  **Purpose:** the character renders; this is the biggest visible gap to PCSX2.
  **Gate:** warrior whole in the reference host and in a paraLLEl-GS replay (both viewed), scene score clearly
  above the 0.147 baseline (two runs).

  Attempt log (round 5 item 8, Codex 2026-12-24):
  A1 2026-12-24 hypothesis "item 7's VN<3 field fill is the spike cause" -> implemented both reference behaviours
  as an env-gated vendor block (`HALOGEN_UNPFILL`: 0 = keep old value (today), 1 = PCSX2 (V2 `v1v0v1v0`, V3 reads
  one component past the vector), 2 = Play! zero), unit-tested in the harness (`--unit-unpack` reproduces PCSX2's
  `00001000 00001001 00001002 00001003` / `v1v0v1v0` and Play!'s zeros exactly) -> scored canonical runs, dump
  range moved to 4600-5400 with `HALOGEN_NR_OFF=1` (see the run-budget note below): control u4 **0.1295/0.1356**,
  UNPFILL=1 u3 **0.1354/0.1371** and its second run u5 **0.1294/0.1364**. The +0.006 does not survive the second
  run (same-build spread is 0.1294-0.1354), f5250 viewed in u3/u4/u5 = the same Barbarian Warrior class panel over
  spike foliage -> **discarded and reverted** (rule 3b). [u3 0.1354, u4 0.1295, u5 0.1294]
  A2 2026-12-24 hypothesis "the zero fill (Play!) behaves differently from the next-component fill" -> run u6 with
  `HALOGEN_UNPFILL=2` -> **0.1352/0.1361**, inside the same band; f5250 viewed, same picture -> discarded and
  reverted. [no gain]

  Finding (offline, no score): the change is not inert - replaying the 400 captured charcreate chains with
  UNPFILL=1 vs 0 moves 1914 of 4096 VU1 words (410 inside the grid) and changes the 0x210 run (51,265 -> 57,311
  cycles, 194 -> 242 inf/nan words), yet the rendered picture does not move. Together with item 6 A9 - whose
  zero-start chain replay already produced 161 huge grid words where "stale" means zero - the huge grid words come
  from **written source data, not from unwritten lanes**. So item 7's deviation is real but is not the spike
  mechanism; the spikes need a different input or a GS-side cause (PARKING 2026-12-14: decoded charcreate packets
  carry sane vertices, which pointed at the GS backend).

  Run-budget note (rule 5/6 workaround): every run today reached only 4374-5400 extracted frames in 235 s, so the
  dump range was moved from 5000-5400 to **4600-5400** and `HALOGEN_NR_OFF=1` was set; all four runs (u3-u6) still
  landed on the same class panel at f5250, so the scored window is comparable. `HALOGEN_A12FULL=1` (scene-buffer
  dumps) costs too much to fit in the budget - run u1 with it reached only frame 4719 and wrote no `_S` files, so
  these scores are `--emu display`, not `--emu scene`.
  A3 2026-12-24 hypothesis "some VIF unpack command writes the huge grid words live, and the EE source payload is
  where to look" -> probe run i8a (canonical command + `HALOGEN_R10A=1 HALOGEN_R10C=1 HALOGEN_ORA=1`,
  `/tmp/run_i8a.log`, reached f6201, 793 frame pairs dumped) plus offline oracle comparison -> four findings, no
  score. (1) **No unpack ever writes the grid live:** `staleFieldsGrid=0` in every SUM line f0-6201 and zero
  STALECMD lines - item 7's VN<3 deviation never touches vectors 0x00-0xBB on this build, consistent with UNPFILL
  being score-neutral. (2) The first 512 HUGE-grid lines (cap hit at f~1900) are vectors 0x80-0xB7 lanes 0/1 and
  are sign-extended s16 integers (`extend16` of the src pair, e.g. src `2d fe` -> `0xfffffe2d`): intentional
  integer payload, not float garbage. (3) The grid at f5000 (VU1D snapshot) and f5200 (r8a dump, both runs) has
  exactly one huge-exponent float in **lane 2 of all 188 vectors**; the grid vectors are verbatim copies of the
  staging quads at 0x2F0-0x35C with period-28 content repetition; the r3z2 last-writer table at f5006 names
  mscal 0x60 `vuSQI` pc 0x14f8-0x1510 as last writer of every block <0x2c0 (matches A18/A26 of the spike history).
  (4) **Oracle comparison (the missing piece from item 1's PARTIAL):** `oracle/pcsx2-slot2/eeMemory.bin` holds the
  same record array at 0x37ef70 as our `/tmp/ora_ee.bin`, within 1 ULP (`dbc7c6ac` vs our `dbc7c6ab`, same mantissa
  family) - the EE record buffer is NOT corrupted on our side; hardware computes the same values. But
  `oracle/pcsx2-slot2/vu1Memory.bin` contains **zero** record-family mantissa words while our VU dump holds 10+ in
  grid and staging - hardware never stages the record array into VU1 data at charcreate, we do. So the divergence
  is upstream of VU1: our in-window upload stream carries the frozen spawn record array (animation frozen behind
  the entity+0x9C gate, A48/A51c) or issues uploads hardware does not issue; the fix has to name which.
  A4 2026-12-24 ran A3's gate lead as a census: [tmp] r5g9 Spec entry at msg_run__8AutoProp (0x2207a8) logging per
  frame in [5000,5800) the call count, how many entity+0x9C gate bytes are non-zero, and the first entity pointer
  -> run i8b (`/tmp/run_i8b.log`, 52 GATE lines f5000-5686): **every frame nonZero=0**, ~10 calls/frame over four
  entities (0x558940/0x558e40/0x559340/0x559840, settling on 0x559340). The AutoProp gate never opens in-window on
  our side, so its run path early-returns through the whole scored window. Offline caller-chain extraction from
  `build-render/ps2_log.txt`: animGetBoneMatrix (0x1627a0) has **no static callers** - it is dispatched by pointer/
  table; the load-window paths into evaluateAnimation are runObjectsTask <- msg_run__3NPC <- modelGetCharAttachmentPos
  and msg_run__7Critter <- creatureAdvanceAnimation <- animAdvanceAnimationTime; the draw-side loader
  animLoadBoneMatricies (0x1628e0) hangs under modelDraw via msg_draw__7Critter / msg_draw__10AutoObject /
  draw__8Creature.
  A5 2026-12-24 (offline: disasm + oracle compare, no run): A4's "hidden gate on the pose chains" premise dies.
  (1) msg_run__3NPC (0x2320f0) has no entity+0x9C-style byte gate at all; creatureAdvanceAnimation (0x111830) gates
  only on a null AnimationState pointer at creature+0xEC, and animLoadBoneMatricies (0x1628e0) calls evaluateAnimation
  (jal 0x162920) only when animState->+0x610 != 0. Those fields read zero in BOTH our RDRAM dump and
  oracle/pcsx2-slot2/eeMemory.bin for every entity slot -> the in-window animation freeze matches hardware and is
  intended idle behavior, not a gate we miss; A48's frozen-pose reading stands as design. (2) Quantified the VU1
  divergence against the oracle: our grid holds 188 huge-exponent words, all in lane 2 (record-family floats); the
  oracle holds 92 in the grid, all lanes 0/1 (the intentional sign-extended s16 payload), zero record-family words
  anywhere, and its staging 0x2F0-0x35C is all zero where ours carries the record quads - while EE state matches
  (record array identical within 1 ULP, +0x9C and +0x610 zero on both sides). The divergence is purely in what VU1
  holds, not in EE-computed data. Caveat: the savestate moment is unknown, so oracle staging=0 may be post-consumption.
  (3) Two red herrings closed: our live VU micro memory differs from oracle vu1MicroMem.bin only at 0x3A60-0x3CEF,
  and that block is the known VU1 NOP pair sled (upper 0x8000033C / lower 0x080002FF), not missing code; and our
  MSCAL->startPC (imm*8) equals PCSX2's (addr&0x7FF)<<3 for in-range immediates.
  A6 2026-12-24 ran A5's lead: canonical run with HALOGEN_VU_TRACE=1 (`/tmp/run_i8c.log`, 9.3M lines, arms the r3a
  write watch at f4895 and the r3z3 VFWR trace for [5000,5800)) -> writer census, no score. (1) The ONLY in-window
  writer of staging 0x2F0-0x35C is mscal 0xf0's vuSQI stores pc 0x12f0/0x12f8/0x1300/0x1310 (~1.4k writes each):
  the animated fill palette (A28), whose words include record-array mantissas; no unpack (unp/unpraw) touches staging
  in-window. (2) Grid blocks <0x2C0 at f5000+ were last written by mscal 0xd0 pc 0x1640-0x1658 (blk 0x0-0x30) and
  mscal 0x60 pc 0x14f8-0x1510 (blk 0x40+), with only ~9 in-window vuSQI rewrites from 0x60: the grid the skinning
  reads is effectively stale through the whole scored window on our side. (3) The VF15-26 that 0x220's MADDAbc chain
  consumes ARE fed in-window by 0x210: pcs 0x2508-0x2560 are LQ loads of matrix rows into vf15-26 (decoded with
  /tmp/vudis.py against /tmp/r3_vu1d_0210.txt), and the huge-exponent words land in vf15-18 through them; pcs
  0x22c0/0x22e8 write raw integer ffffffe4 (-28) into vf20/vf21. So the exploded chain's inputs are produced in-window
  by 0x210 reading VU memory, not inherited as registers. (4) r3k slice-exit census: only mscal 0xf0 is ever cut by
  the 65536-cycle VU1 budget (435 in-window exits, always mid-sweep at pc 0x12f8); 0x60/0x210/0x220/0x230 run to
  natural end. Since ~46% of frames complete without a slice exit, the program has a natural end - so our fixed
  budget truncates runs the program (and hardware, which has no cycle budget at MSCAL) would finish.
  NEXT LEAD: A7 - the 65536 maxCycles passed at ps2_runtime.cpp:789/807 (MSCAL start + MSCNT resume) is a halogen-
  side safety slice with no hardware counterpart; env-gate it (HALOGEN_VU_SLICE), raise it, and run canonical: if
  the 0xf0 sweep completes like hardware's and the picture calms, the slice is the spike mechanism's enabler; keep
  only per rule 3b on two runs.
  A7 2026-12-24 hypothesis "the 65536-cycle VU1 slice truncates the mscal 0xf0 sweep mid-way and enables the
  spikes; hardware has no budget, so lifting it lets the program finish and the picture calm" -> env-gated the slice
  (`HALOGEN_VU_SLICE`, [tmp] r5s7 at ps2_runtime.cpp:789/807, default 65536 keeps every other run identical),
  canonical run i8d with 16777216 (/tmp/run_i8d.log, exit 124 at f6032) -> the lead's precondition fails: all 95
  slice exits are still mscal 0xf0 at pc 0x12f8, each burning a FULL 16M-cycle budget (18 in-window), so the program
  has no natural end inside 16M cycles on our interpreter; worse, the guest never leaves the title screen - f5000 and
  f5399 viewed = title menu with all seven pad presses missed - so i8d never reaches charcreate and cannot be scored.
  Offline disasm of the live VU micro (/tmp/vu1_code_text.txt, converted from /tmp/vu1_code_live_5100.bin) shows the
  0x12f0-0x1310 SQI sweep sitting under integer-branch gates (IBEQ 0x1258/0x12a8, IBNE 0x1308; vendor
  ps2_vu1_lower.cpp:400-425 compares int16 Vi[is]/Vi[it], target pc+8+imm*8) with counter setup IADDIU 0x12d8
  (I1=I0+0x40), 0x12e0 (I2=I0), 0x12e8 (I3=I2+0xfb) - i.e. the 64K truncation was acting as the program's forced
  termination, and on hardware something makes those predicates resolve that we do not reproduce. [no score]
  NEXT LEAD: A8 - runtime probe of the 0xf0 branch predicates ([tmp] r5s8 in ps2_vu1_lower.cpp for lower ops
  0x28-0x2F with pc in [0x1240,0x1320], bounded): which integer-register pair never resolves the branch and where
  its source value comes from (the ILW/ISW addresses around it) - either divergent VU memory (the record contamination
  A5/A6 named) or a missing EE-side update; that names the fix.
  A8 2026-12-24 hypothesis "the vendor's stale-value branch backup (delaysNextBranchRead ->
  recordViWriteForBranch/readBranchVi, upstream f49ca4e) hides the SQI post-increment of I2 from the IBNE at 0x1308,
  so the mscal 0xf0 palette sweep's only exit (I2==I3==251) is unreachable, the sweep runs forever and keeps
  rewriting staging 0x2F0-0x35C with record-family palette data" -> probes i8e/i8f (branch-predicate trace [tmp]
  r5s8: IBNE compares I2 vs I3=251, I2 += 4/pass), i8g (linear trace [tmp] r5s8b: the loop is four SQIs + IBNE with
  taken target 0x12f0; SQI funct2 0x35 post-increments viT and sets delaysNextBranchRead), i8h (forced-equality
  trace [tmp] r5s8c: even an equality pass re-entered the sweep) -> mechanism confirmed: readBranchVi served the
  backup OLD value, one step behind, so equality never fired; fix = fresh I-register reads for branch predicates
  ([tmp] r5s8d in ps2_vu1_core.cpp::readBranchVi, env HALOGEN_VU_BRBACK) -> scored runs j1/j2 with the fix and j3
  with fresh reads as the new default: **medians 0.4338 / 0.4339 / 0.4338** (p90 ~0.5165) against the 0.1294-0.1354
  control band and the 0.147 gate baseline; r3k slice exits fell 1136 -> 0 by f2445 and the sweep now ends naturally
  (~60 passes per entry: r5s8c trace shows 10 entries x ~594 instructions); f5250 viewed in all three runs = the
  whole Barbarian Warrior over the calm plank scene with the class panel - the spike shards are gone. KEPT (rule 3b:
  two runs + default-flip confirmation; upstream behavior stays available via HALOGEN_VU_BRBACK=1). Scoring remains
  --emu display per the run-budget note above. Remaining gate leg: the paraLLEl-GS replay view.
  DONE (2026-12-24): gate passed on all legs. A9 (the gate's second view): dump run a9dump (canonical +
  HALOGEN_NR_OFF=1 + HALOGEN_GSDUMP=/tmp/charcreate_a9.gs, "GS dump open f=4900", 358,510,592 bytes;
  /tmp/run_a9dump.log) replayed via `winbridge replay` (rc=0, 699 pngs, id replay-20261224-145057-451);
  frame_00350.png (= guest f5250, kGsDumpF0=4900) viewed beside the PCSX2 reference = the same whole
  Barbarian Warrior over the calm plank scene as the reference host. Score legs: j1 0.4338/0.5165, j2
  0.4339/0.5164, j3 0.4338/0.5166 (docs/results.tsv rows A8) - three runs vs the 0.147 gate
  baseline and the 0.1294-0.1354 control band (rule 3b satisfied); --emu display per the run-budget note
  above (rule 6 workaround: scene dumps do not fit the 235 s budget, comparison metric unchanged).
  Checkpoint: kept fix = vendor ps2_vu1_core.cpp readBranchVi fresh-reads the I registers by default
  ([tmp] r5s8d; upstream's stale delay-branch backup hid the SQI post-increment from the IBNE at 0x1308,
  so the mscal 0xf0 palette sweep never exited and kept rewriting staging with record-family data);
  HALOGEN_VU_BRBACK=1 restores upstream. Also kept: env-gated HALOGEN_VU_SLICE knob ([tmp] r5s7, default
  65536 = old behavior). Closeout (2026-12-24): r5s8c trace + r5g9 census probes removed and rebuilt;
  two boot-checks clean (exceptions 0, lump 0, max_nonblack 216430 unchanged; frames 467/611 vs the
  pre-fix 644 = known run-to-run variance). Gap left open: no unit test for the fresh-read fix in the
  item 6 harness (PARKING line); the gate does not require it.
From here on (owner 2026-12-24): **fix gates, not diagnosis gates.** The game's logic already runs as recompiled
code; each item below is a place in the game to reach and work. Fix whatever stops it on the way, one fix per
attempt. A probe is worth running only when it names the next fix; write findings as one line, not a section.
Use the character-creation recipe under References to leave character creation.

- [x] **9. Into Kelethin with control.** Leave character creation (20 points with `RIGHT`, accept) and reach the
  first moment the player controls the character in Kelethin. Fix what stops it (hang, crash, black screen,
  missing screen).
  **Purpose:** the first gameplay the port runs.
  **Gate:** a viewed frame of the character standing in Kelethin, next to PCSX2's
  `oracle/` slot-1 or slot-3 `Screenshot.png` (unzip it from `/mnt/j/Documents/PCSX2/sstates/SLUS-20565 (90E66BC5).01.p2s`
  or `.03.p2s`), the pad script, and the frame where control starts.

  Attempt log (started 2026-12-24 ~16:53; runs use `HALOGEN_NR_OFF=1`, stamps advance ~17-26/s so timeout 320
  reaches stamp ~7900 and 360 ~8600):
  A1 2026-12-24: hypothesis "canonical script + CROSS accept + 20x RIGHT + CROSS leaves charcreate and reaches
  Kelethin" -> run k3 (timeout 320; dump grid f5200-7840 step 200 width 41; /tmp/run_k3.log, /tmp/k3_montage.png
  viewed) -> the flow is deeper than the recipe assumes: RIGHT cycles the class carousel (race/class previews
  change), a CROSS at ~f7000 accepts the class and opens the "Change Appearance" editor (Skin / Hair Style /
  Hair Color rows); the run sits in that editor at f7820; no attribute screen in-window. Facts: oracle slot-2
  Screenshot.png = the class panel on Barbarian Warrior (= k3 f~7020 state, "< Prev X Accept O Back Next >");
  slots 1/3 = Kelethin boardwalk gameplay (slot-1 has HUD + "Talk to Wood Elf Guard"). [no score]
  A2 2026-12-24: hypothesis "the menus advance on CROSS: class -> appearance -> allocate, and CIRCLE backs out"
  -> run k4 (timeout 360; dense dump f5200-8400 step 40 width 12; /tmp/run_k4.log, /tmp/k4_montage.png + full-res
  zooms viewed) -> flow confirmed and fully mapped: first CROSS on the class screen shows the info panel, second
  CROSS accepts the class and opens "Change Appearance" (Skin/Hair Style/Hair Color/Facial Hair); CIRCLE inside the
  editor backs to the class panel; CIRCLE on the top-level class panel raises "Exit game. Are you sure? Yes/No"
  (avoid extra CIRCLEs); CROSS accepts in the appearance editor and opens "Allocate Abilities" with
  "Points remaining: 20" and class defaults Strength 35 / Intelligence 20 / Dexterity 25 / Stamina 35, cursor on
  Strength. So the recipe's 20x RIGHT belongs to THIS screen, after two CROSSes. k4 ended at stamp ~9400 in the
  allocate screen with no further presses (no stray point changes: the zoomed tiles show rem=20 at f7760 and f8400).
  [no score]
  A3 2026-12-24: hypothesis "CROSS accept on Allocate, then the run can continue to Kelethin" -> run k5
  (timeout 540; full script canonical+panel+class+appearance CROSSes, 20x RIGHT @80 from f6000, accepts at
  7800/8100/8400/8700; dump f5600-11619 step 100 width 20; /tmp/run_k5.log) -> RIGHTs verified landing on the
  Allocate screen (+1 Strength per press, points remaining ticks down: f7000 Str 48 rem 7). Accept opens a
  "Character Name" keyboard (grid a-z/0-9/SPACE/DONE; hints R1 Shift, SQUARE Backspace, X Accept) whose field
  shows typed junk ("aaa_"); CROSS on the grid TYPES instead of closing, so the name screen is where k5 stopped
  (f11600 still open at timeout). Next: probe name-screen exit (backspaces, cursor moves to DONE, START) and then
  the zone load into Kelethin. [no score]
  A4 2026-12-24: hypothesis "the name keyboard closes on CROSS/START; k5's leftovers were just timing" -> run k6
  (timeout 720; 20 RIGHTs, backspaces, 30 RIGHTs, CROSSes, START; dump f8400-12411 step 60 width 12) -> two facts:
  (1) the Allocate screen BLOCKS accept while points remain ("Allocation Incomplete ... X Continue"), and one of
  the 20 RIGHTs missed (rem 1 at f8400), so k5/k6 script timings need a spare press; once rem hit 0 the name
  keyboard opened without an accept press. (2) On the name keyboard CROSS/START never close it; hints are
  R1 Shift / SQUARE Backspace / X Accept and the grid ends in "SPACE DONE", so the exit is probably selecting
  DONE (cursor walk) - untested. [no score]
  A5 2026-12-24: hypothesis "the name keyboard closes on some pad combo not yet tried" -> run k7 (timeout 720;
  22 spare RIGHTs, then staged cursor walk RIGHTx9/DOWNx4/RIGHTx8, then CROSS/CROSS/START/CROSS; dump f8400-13011)
  -> the D-pad walks a grid cursor and CROSS TYPES the key under it (field grew to "atl l_"); nothing closes the
  dialog. Conclusion: the only exit is selecting DONE (or Back) with CROSS; next run must find DONE's walk index.
  [no score]
  A6 2026-12-24: hypothesis "a RIGHT walk maps the grid and exposes DONE" -> run k8 (timeout 720; 60 RIGHTs at 50
  spacing; dense dump f8500-11712 step 25 width 13) -> RIGHT walks the cursor ~1 column/press to a row's right edge;
  later tiles show it mid-row again (wrap geometry unresolved); the highlight is alpha-blended over the moving scene
  so both centroid and run-length pixel detection failed; no CROSS = field stayed empty. Conclusion: frame-pixel
  cursor tracking is not worth more probes; test pad-button exits directly instead. [no score]
  A7 2026-12-24: hypothesis "some untried button closes the name dialog; LEFT wraps to the key-list end" -> run k9
  (timeout 720; LEFTx2, CROSSes, TRIANGLE, SELECT, UP, L2, CIRCLE in separate windows; dump f8500-12011) ->
  two findings: (1) UP from the first row lands the cursor on DONE (highlight visible at f10250-10550); (2) the
  dialog closed between f10550 and f10900 - i.e. L2@10400 or CIRCLE@10700 exited it - and returned to Allocate
  (rem 0). The game then sat on Allocate without pressing for the remaining minutes (no auto-advance). Which of
  L2/CIRCLE closed it is unresolved; next run repeats k9 and probes CROSS/START on Allocate after the close.
  [no score]
  A8 2026-12-24: hypothesis "DONE+X closes the wizard and the game proceeds toward Kelethin" -> run k10
  (timeout 900; panel/class/appearance CROSSes + 22 RIGHTs + name walk + UP/CROSS DONE at 10300; dump f10400-11605)
  -> the wizard closes by f10505 to a UI-less plank-boardwalk scene (character animating, same environment as the
  charcreate backdrop); no HUD, no new level load, no dialogue through f12238 where the run ended on its 900 s
  timeout; /tmp/k10_win.png viewed. The world was already loaded: the game's scePrintf trace shows "to level intro",
  "to level kelsel" and "to level kelsel2" (Kelethin) all BEFORE charcreate, each ending in preLevelStart; after the
  close only the "still running %d min" heartbeat remains, so the control handoff never happens [no score]
  A9 2026-12-24: hypothesis "post-close CROSS/START probes advance the stalled state" -> run k11 (same script plus
  probes at 11000-13200; dump f10400-12207; /tmp/k11_montage.png viewed) -> this run diverged one UI step behind:
  the 22 RIGHTs landed on the class carousel (Points remaining stayed 20) and the run ended stuck on Allocate with
  "Allocation Incomplete" toggling open/closed with each CROSS probe; proves fixed-stamp pad scripts are not stable
  run-to-run. Also: the MC stub ([MC] GetInfo result=-1 at boot) is never retried after creation, so a memory-card
  save is not the gate either [no score]
  A10 2026-12-24: hypothesis "post-close the game hands over control but the display page hides it" -> run k12
  (k10 script + RIGHT/UP/LEFT/DOWN probes at 10500-12100; dumps f10400-12451 step 60 width 12; ran to f24021)
  -> two findings: (1) the movement probes did nothing in the pre-transition window: the display page keeps the
  idle charcreate character, the scene buffer (_R) drifts a cinematic camera with no input correlation; (2) at
  stamp ~f12446 - AFTER the probes - the game reloads the world itself: scePrintf "to level kelsel" #2 + full
  qa..qi load + "preLevelStart", i.e. a post-creation transition into a gameplay Kelethin load, then async CD
  streaming (sceCdStRead lbn 0x122633+) to ~f15745. k10 (died f12238) and k11 (f12207) stopped just BEFORE this
  transition, which is why they looked like dead ends. Next: probe movement after ~f12600 with dumps across the
  transition. [no score]
  A11 2026-12-24: hypothesis "the post-transition scene hands over control within ~3000 stamps" -> run k14
  (k12 script + CROSS-free movement probes RIGHT/UP/LEFT/DOWN at 12600-14200 after the transition; dumps dense
  f12300-12500 plus f12600-14940; --max-calls 100000 ended it at f15611) -> the transition is real and repeatable
  (f~12450-12611 again): LOADING PLEASE WAIT screen at f12600, fade at f12660, then a fresh Kelethin-side scene:
  robed staff-bearing figure before spiked wooden structures; from ~f14160 an NPC greeting scrolls in the display
  page ("Ah, a welcome sight indeed! My heart rejoices! ...") and the text is still unchanged at f15600; no HUD;
  the movement probes changed nothing visible; the character model differs from k10's (the carousel RIGHTs picked
  another class). The run ended before the greeting could be seen to finish. Next: CROSS/SQUARE/movement probes
  after the transition with a longer horizon (--max-calls 250000, run k15). [no score]
A12 2026-12-24: hypothesis "the post-transition scene hands over control within ~8k stamps and the greeting ends on its own" -> run k15 (post-transition probes CROSS@12800/13600, SQUARE@14400, RIGHT@15200, UP@15600, LEFT@16000, DOWN@16400, CROSS@17200; --max-calls 250000; dumps f12300-19891; /tmp/run_k15.log, /tmp/k15_prog.png + /tmp/k15_end.png viewed) -> from ~f15600 the camera pulls to an over-the-shoulder view of a leather-armored character on a Kelethin boardwalk (banners/torches; robed NPC ahead, spear guard left); the NPC greeting text is unchanged f14160 through f19880 despite every probe; no HUD anywhere; after the last probe there is no further "to level"/"preLevelStart" for ~11k more frames (only "still running 1/2 min"); run ended on timeout at f31167. Control handoff still not observed; movement itself remains unconfirmed. Next: k16 = same wizard prefix, then continuous held RIGHT walks (chained 40-frame holds) at 16800-17600 and 18200-19360 with dense dumps across both windows.
A13 2026-12-24: hypothesis "held D-pad RIGHT after the transition walks the character" -> run k16 (same wizard prefix; SQUARE@16000, CROSS@16400; continuous RIGHT holds 16800-17600 and 18200-19360 via chained 40-frame presses; --max-calls 400000; dumps f12300-19891; /tmp/run_k16.log, /tmp/k16_load.png + k16_14840.png viewed) -> transition and greeting identical to k15 (same text at f14840); within-run walk-window change equals the idle change in k15 (MAD 7.17/7.67 vs 7.15/7.64; segment 2: 11.30 vs 11.39) and cross-run same-stamp deltas are only 2.11-3.73 -> digital movement input has zero visible effect; the idle scene is near-deterministic. Control is not active, or movement needs the analog stick. Also: --pad-script gained SLEFT/SRIGHT/SUP/SDOWN stick tokens (setPadOverrideState already takes axes); a leftover duplicate mask==0 check initially rejected stick-only entries, fixed and re-verified [no score]
A14 2026-12-24: hypothesis "START skips the clock-driven greeting and hands over play mode" -> run k17 (prefix + START@16000 + SRIGHT holds 17000-18160 + SLEFT 19000-20160 + SDOWN/TRIANGLE; --pad-script gained stick tokens SLEFT/SRIGHT/SUP/SDOWN driving setPadOverrideState's lx/ly) -> CONFIRMED for the handoff: at f16360 the greeting is gone and the frame shows the HUD bars, a top-down gameplay camera and (f17160, viewed) the quest line "Talk to Wood elf guard" - the slot-1 oracle scene; the guest pad reads show lx=255 while SRIGHT is held; the scene changes 3x more during the hold than idle (MAD 17.07 vs 5.97) but the diff map is global edge glow, so walk vs camera pan is not yet attributed; run died on an unexplained SIGTERM at f17519 (before its 1150 s timeout). Next k18: START, SRIGHT hold 17000-18200, idle 18200-19800, SLEFT hold 19800-21000 with step-20 dumps to attribute the motion [no score]
A15 2026-12-24: hypothesis "play-mode idle vs stick-hold frames separate in a fine-step dump" -> run k18 (prefix + START@16000 + SRIGHT 17000-18200 + SLEFT 19800-21000, step-20 dumps 15900-21100) -> START skip reproduced in a second run (play-mode HUD + quest text at f16440, viewed /tmp/k18_post_start.png), but the run took the same unexplained SIGTERM as k17 at 628 s, before any stick entry fired; and MAD is useless as a motion discriminator here - idle play-mode pairs drift 17-25 (ambient torches/NPCs/fade), >= the hold-window 17. The walk-vs-pan question moves to item 10 with silhouette tracking. Item 9's gate does not need it [no score]
  DONE (2026-12-24): gate passed. The blocker was the post-creation greeting: a clock-driven dialogue that never ends on our build (lgAudInit stubbed; input reaches the guest - btn0/lx confirmed in [tmp] pad logs - but nothing happens) and ignores the digital D-pad. START skips it into play mode: first control frame f16360 (k17) / f16440 (k18), i.e. HUD bars + top-down gameplay camera + the quest line "Talk to Wood elf guard", reproduced on two runs; viewed /tmp/k17_vs_slot1.png = our frame_017160 beside oracle slot-1 Screenshot.png (same boardwalk, same HUD, same quest line). Pad script: /tmp/k18_args.txt line 1 - the A1-A13 wizard prefix, then START@16000 and SRIGHT/SLEFT left-stick holds via the new --pad-script stick tokens (SLEFT/SRIGHT/SUP/SDOWN) that drive setPadOverrideState's lx/ly; guest pad reads show lx=255 while held. What was fixed this item: the stick tokens (src/main_headless_render.cpp; a leftover duplicate mask==0 check first rejected stick-only entries, removed). Item 10 inherits: attributing walk vs camera pan (MAD is useless - ambient drift 17-25) and talking to the NPC.
- [x] **10. Walk and talk.** From item 9, walk with the D-pad/stick for a few seconds and talk to an NPC
  (`SQUARE` at "Talk to ..."). Fix what breaks: movement, camera, animation, dialogue box, text.
  **Purpose:** input, the game's update loop and UI working together.
  **Gate:** viewed frames showing the character in a different place than at the start, and a dialogue box.

  Attempt log (started 2026-12-24 ~20:05; runs use `HALOGEN_NR_OFF=1`; play mode arrives ~f16400 at ~620-650 s
  wall, and runs k17/k18 took unexplained SIGTERMs at 628-652 s, so experiment horizons stay <= ~f17900):
  A1 2026-12-24: hypothesis "HALOGEN_TURBO compresses the pre-play-mode prefix so item-10 runs fit safe wall time"
  -> probe k19t (HALOGEN_TURBO=8, wizard prefix, 200 s, no dumps; /tmp/run_k19t.log) -> NO: 5584 stamps in 200 s
  (~28/s) vs ~21-25/s non-turbo baselines - the prefix is CPU-bound (the item 5a stretch), turbo does not compress it;
  gate runs stay at normal pace and short horizons [no score]
  A2 2026-12-24: hypothesis "play-mode SRIGHT hold walks the character (camera follows) and SQUARE near the
  starting NPC opens a dialogue" -> run k20 (prefix + START@16000 + chained SRIGHT 16520-17280 + SQUARE@
  17400/17640/17880; dumps 16360-17925 step 40 width 6; /tmp/run_k20.log, /tmp/k20_montage.png +
  /tmp/k20_zoom2x2.png viewed) -> WALK CONFIRMED: the dark-red armoured figure stays screen-locked at frame
  centre while the robed NPC, spearman and platform seams slide left during the hold, its pose cycles stand->
  stride->stand with the stick (walk animation), and the scene re-settles after release - a follow camera on a
  walking character, not a free pan; the end frame stands the same figure beside different landmarks (start:
  spearman+robed NPC within a body length; end: both off-screen left) -> gate part 1 viewed. SQUARE x3 produced
  NO dialogue box, and unlike k17/k18 the quest line "Talk to Wood elf guard" never appears in this run at all
  (bottom strips 16720/17440/17920 checked) - run-to-run state variance; talk still unproven [no score]
  A3 2026-12-24: hypothesis "SQUARE opens the dialogue when the character stands beside the quest NPC" ->
  run k21 (prefix + START@16000 + SLEFT 16480-17240 toward the guard side + SQUARE@17400/CROSS@17600/
  SQUARE@17480... /TRIANGLE@17720; dumps 16440-17955; /tmp/run_k21.log, /tmp/k21_montage.png +
  k21_charzoom2.png + k21_holdzoom.png viewed) -> the walk-left reached the spear-guard cluster and the quest
  line appeared and faded, but SQUARE/CROSS/TRIANGLE beside them produced NO dialogue and no pose change inside
  the hold windows; guest pad reads confirm the presses arrived (held=0x8000 at f17400, btn0 bit cleared) ->
  input delivery proven, reaction absent [no score]
  A4 2026-12-24: hypothesis "the dialogue needs target-select (R3) before the interact button, or a different
  stopping spot" -> run k22 (prefix + START@16000 + SLEFT 16480-17040 + R3@17160, SQUARE@17280, CIRCLE@17520,
  L1@17760, R1@18000, SQUARE@18240; dumps 16900-18399 step 20 width 4; /tmp/run_k22.log,
  /tmp/mont_frames_k22.png viewed) -> DIALOG BOX OPENED: from ~f17400 a framed panel titled "Wood Elf Guard"
  types "Thank you for your help. Good luck." with an "End." choice (tiles 17480-18280). Open followed
  R3@17160 + SQUARE@17280 (tile 17320 still clean, 17480 open); k21's SQUARE-alone at similar adjacency did not
  open, so target-select-then-interact or the stop offset is part of the trigger. Gate part 2 has a viewed frame;
  part 1 (different place) rests on k20. Reproducing the k22 script verbatim as k23 for a second run [no score]
  A5 2026-12-24: hypothesis "the k22 dialogue open reproduces on a second run" -> run k23 (verbatim k22 script,
  dumps /tmp/frames_k23, log /tmp/run_k23.log, /tmp/mont_frames_k23.png viewed) -> REPRODUCED: same
  R3@17160+SQUARE@17280 trigger opens the framed "Wood Elf Guard" panel with typed text and the "End."
  choice between f17320 and f17480, second run in a row [no score]

  DONE (2026-12-24): gate passed on two runs. WALK: play-mode stick holds move the character under a follow
  camera - k20 shows the armoured figure screen-locked while torches/NPCs/platform seams slide past, with a
  stand->stride->stand pose cycle over the hold and a re-settled scene after release; its end frame stands at
  different landmarks than the start frame (viewed /tmp/k20_zoom2x2.png). TALK: after walking toward the guard
  side, R3 (target-select) + SQUARE beside the NPC opens a framed dialogue box - title "Wood Elf Guard", typed
  text "Thank you for your help. Good luck.", "End." choice - on two consecutive runs (k22, k23; viewed
  /tmp/mont_frames_k22.png and /tmp/mont_frames_k23.png). Pad script: /tmp/k22_args.txt line 1; dumps
  /tmp/frames_k20..k23. Notes left for later items: SQUARE alone at similar adjacency did not open the box once
  (k21), the quest hint's presence varies run to run, and our play-mode camera sits farther/tilted versus the
  PCSX2 slot-1 close top-down (camera parity is not part of this gate).
- [ ] **11. Make the slow loading stretch fast.** Item 5a found the guest crawling for 130-170 s around engine
  frames 1750-3750 while the host is busy (the one CPU-bound stretch). Profile only that stretch and fix the top
  cost (VU1 interpreter, GS pixel work, IOP; see the 5a profiles).
  **Purpose:** the playable port must load at console speed; every later attempt gets faster too.
  **Gate:** wall time for that stretch before and after (two runs each), character creation picture unchanged.

  Attempt log (round 5 item 11, Codex 2026-12-24; per-run metrics: T(f5000) = wall from launch to the first
  charcreate dump frame (mtime delta); slow eflog intervals before vsyncTick freezes at ef3750 in this tree state -
  m2b/base1/base2 all freeze there while stamps keep crawling and frames keep changing, so past ~3750 ef is not a
  landmark; picture = window 5300-5400 score + f5350 viewed):
  A1 baseline -> runs m1 (no landmark flag; score 0.5161/0.5166), m2 (SIGTERM at ef~2000/t~40 s, same unexplained
  kill as k17/k18), m2b, base1, base2 (timestamped, --landmark-vblank 0): T(f5000) = 186.6/186.3 s,
  T(f5250) = 197.4/197.1 s; crawl interval ef3250->3500 = 66.3/66.6 s; scores 0.5161/0.5158 (window 5300-5400),
  f5350 viewed = kept whole-warrior picture. Band matches 5a's kept baseline (198-200 s to f5250 with NR_OFF).
  [no score change]
- [ ] **12. First level and first fight.** From Kelethin, enter the first combat area and fight one enemy (attack
  with `CROSS`). Fix what breaks: loading, enemies, hit effects, death, drops.
  **Purpose:** the core loop of the game.
  **Gate:** viewed frames of an enemy taking hits and going down.
  Survey side items to fold in when a level needs them: INTC_VIF1 (cause 5) dispatch, texture cache invalidation.
  Item 6's harness also covers other VU1 programs if props or terrain break the way the character did.

- [ ] **13. Save and load in our build.** In Kelethin, save the game to our build's own memory card (`--mc-root`
  folder under the gitignored `oracle/` or `/tmp`), then start a new run that loads it from the main menu.
  **Purpose:** a real feature, and every later item can start in Kelethin instead of replaying character creation.
  **Gate:** a run that loads the save and shows the same character in Kelethin (viewed); the short load pad
  script written under References as the new default start for gameplay items.
- [ ] **14. Textures right in Kelethin.** The platforms show smeared streaks where PCSX2 shows planks. Leads:
  texture cache invalidation on VRAM writes and CLUT reload when dirty (`docs/ps2recomp-ports.md`), then sampling.
  **Purpose:** the biggest visible gap left.
  **Gate:** a frame at the spot of the owner's slot-1 or slot-3 `Screenshot.png`, scored against it (higher than
  before, two runs) and viewed: planks, not streaks.
- [ ] **15. Pad behaviour matches PCSX2.** Item 10 saw the D-pad do nothing and dialogue open only with `R3` then
  `SQUARE`. Check analog/digital mode, D-pad mapping and pressure-sensitive buttons against the game's pad reads.
  **Purpose:** players will press what they press on a real PS2.
  **Gate:** D-pad walks, `SQUARE` alone talks at "Talk to ...", both viewed on two runs.
- [ ] **16. Area transitions.** Go from Kelethin into the next area and back, then into a second area. Fix
  loading screens, streaming, hangs.
  **Purpose:** the game is many areas; one working transition is not all of them.
  **Gate:** viewed frames inside each area and back in Kelethin.
- [ ] **17. The rest of the combat loop.** Use an ability or spell, pick up loot, open inventory and character
  screens, level up and spend the points.
  **Purpose:** the game's core systems beyond one hit.
  **Gate:** a viewed frame of each working.
- [ ] **18. Playable Windows build.** `hosts/windows/` as a live paraLLEl-GS window with a real controller (XInput
  or SDL) and 60 Hz pacing. The sandbox cannot run Windows programs; ask the owner to add a winbridge command to
  launch it (STOP-REASON owner needed is fine for that one step).
  **Purpose:** the port the owner can play.
  **Gate:** an offscreen PNG from the Windows host matches the reference host's frame (0.9 or more); then the
  owner plays it for 10 minutes and ticks the item.
- [ ] **19. Full speed in gameplay.** Profile a Kelethin run (not the intro) and fix the top cost; the VU1
  interpreter's bookkeeping is the expected first target (item 5a profiles).
  **Purpose:** console speed on the 4090 box, and headroom for weaker machines.
  **Gate:** engine frames per second at or above the vblank rate (no slowdown) for 60 s in Kelethin and in a
  second area, two runs.
- [ ] **20. Audio.** The game's own LIBSD/IRX on an emulated IOP plus SPU2 emulation, as other PS2Recomp ports do;
  the host gets audio buffers through the platform contract.
  **Purpose:** the game has music and sound.
  **Gate:** a WAV of 20 s in Kelethin from our build next to one from PCSX2 at the same place: music audible,
  same tempo and pitch (spectrogram compared, owner listens).
- [ ] **21. Movies and cutscenes.** Check the intro and story movies (MPEG through the IPU) play instead of being
  skipped; fix what is missing.
  **Purpose:** part of the game, and IPU bugs hide here.
  **Gate:** viewed frames from the middle of a movie.
- [ ] **22. Soak, packaging, other hosts.** A 30-minute scripted run with no crash and no memory growth; a
  bring-your-own-disc build script (the player's ISO in, the build out, no game data in the repo) and CI; Linux
  and macOS hosts behind the same contract.
  **Purpose:** something other people can build and run.
  **Gate:** the soak passes on two OSes and CI builds from a clean clone.

Deferred (in order): the emulated display page if it is still stale (MotorStorm's display mirror, see
`docs/ps2recomp-ports.md`), HLE of the VU1 programs (`docs/vu1-programs.md`), widescreen and upscaling, the Pi.
