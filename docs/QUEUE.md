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
- Into Kelethin with control (items 9-10, runs k22/k23): play mode from about frame 16360. Pad script up to
  that point, then append the item's own presses (walk: held `SLEFT`/`SRIGHT` every 40 frames; talk: `R3` then
  `SQUARE` 120 frames later beside the NPC). Needs a longer `timeout`/`--max-calls` than the character-creation run.
  ```
  --pad-script "1000:CROSS,1600:CROSS,2200:CROSS,2800:CROSS,3400:CROSS,4000:CROSS,4600:START,5000:CROSS,5300:CROSS,5700:CROSS,6000:RIGHT,6080:RIGHT,6160:RIGHT,6240:RIGHT,6320:RIGHT,6400:RIGHT,6480:RIGHT,6560:RIGHT,6640:RIGHT,6720:RIGHT,6800:RIGHT,6880:RIGHT,6960:RIGHT,7040:RIGHT,7120:RIGHT,7200:RIGHT,7280:RIGHT,7360:RIGHT,7440:RIGHT,7520:RIGHT,7600:RIGHT,7680:RIGHT,7900:CROSS,8600:LEFT,8700:LEFT,8900:CROSS,9200:CROSS,9500:TRIANGLE,9800:SELECT,10100:UP,10300:CROSS,16000:START"
  ```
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

- [ ] **14. Character creation matches PCSX2.** (owner 2026-12-25: one fixed frame, no exploring.) Make frame
  OWNER AGENTS (2026-12-25): the owner's agents are working this item in separate worktrees; skip it until this
  line is removed. Work items 20 and 21 meanwhile.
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
  A1 2026-12-25: GS.bin decodes as [425B hdr][4MiB VRAM @0x1a9]; diff names divergent pages 14101/14236/14486/14871 -> r14a1
  A2 2026-12-25: scene buffer (not display page) is the true view; camera matches ref; score 0.4765 single frame
  A3 2026-12-25: pages diverge at every snapshot; 13716 byte-exact; i39 series oscillates ~15-frame period, never converges
  A4 2026-12-25: GS.bin-exact bytes DID pass our stream at f4902 yet final VRAM differs => write lands wrong or is overwritten
  A5 2026-12-25: failing pages DO get stable repeated uploads; our decode = glyph noise vs coherent foliage in GS.bin
  A6 2026-12-25: run-state variance dominates single-frame gate (0.1528/0.5573 no-code-change); need state-stable metric
  A7 2026-12-25: plateau frames reproduce (+-0.002), window medians don't; no scale/shift alignment exists vs ref [0.4778]
  A8 2026-12-25: repeated 78KB uploads are not the corrupting writes (13716 same stream, ends exact)
  A9 2026-12-25: failing dbps receive non-texture payloads absent from GS VRAM; no byte transform matches
  A10 2026-12-25: all f5250 draws from tbp0 14500/14632 only; clutter is those pages' content, not stray geometry
  A11 2026-12-25: streamed bytes are verbatim Kelethin disc assets (KELETHIN.GOB etc.) => different asset phase than GS.bin
  WAITS ON OWNER (2026-12-25): the fixed-stamp picture gap is guest streaming-state divergence, not a GS/upload bug
  (A10: no stray geometry; i39: pages never converge; A11: real disc bytes streamed). Owner must choose: (a) re-capture
  oracle/reference comparable to our f5250 or move the gate stamp, (b) accept 0.478 reproducible + documented method as
  the round-5 ceiling, (c) open a guest-streaming-fidelity item. Renderer fixes cannot raise the f5250 score otherwise.
  REOPENED (owner 2026-12-25): (a), move the stamp. Idle at character creation (no presses after START) until the
  background uploads into the drawn pages stop, and score that settled window; PCSX2's slot 2 was saved long after
  loading ended. If the hut striping is gone there, tick with the new stamp; if it stays, the bug is upload/draw
  ordering (which upload a draw sees: PATH3 vs PATH1/2, MSKPATH3 buffering, FLUSHA) - chase that.

- [ ] **19. Full speed in gameplay.** Profile a Kelethin run (not the intro) and fix the top cost. Expected
  OWNER AGENTS (2026-12-25): the owner's agents are working this item in separate worktrees; skip it until this
  line is removed. Work items 20 and 21 meanwhile.
  first target: recompile the VU1 microprograms ahead of time into C++ (one function per program and entry point,
  keeping the interpreter as fallback and as the reference: same VU1 memory and GS output per kick, checked with the
  item 6 harness). Start with 0x210 and the world programs; item 5a/11 profiles are in `docs/QUEUE-done.md` and above.
  **Purpose:** console speed on the 4090 box, and headroom for weaker machines.
  **Gate:** engine frames per second at or above the vblank rate (no slowdown) for 60 s in Kelethin play mode
  (the References pad script, no exploring) and through the loading stretch, two runs.
  Attempt log (round 5 item 19; metric = engine fps = VBlankStart/s from HALOGEN_R4A lines inside the play-mode
  window; runs: reference pad script, HALOGEN_NR_OFF=1, timeout 950, foreground+short polls; perf -F 199 -g on A1/A2
  for apples-to-apples; gate vblank rate = 60/s):
  A1 2026-12-25: baseline -> run p1 (log /tmp/run_p1.log, perf /tmp/perf_p1.data) -> Kelethin play mode reached and
  viewed (/tmp/p1_18500.png: boardwalk, HUD, guard prompt); engine fps ~1.5/s = 40x below gate; ~93% of dispatch wall
  time inside reloadDMA (0x15ed18); leaf profile: uncached-probe getenv 12.9% + strncmp 6.7%, VU1 interpreter ~39%,
  GS raster ~23%; EE executes ~7.5/294.9 MHz => CPU-bound interpreted work, waits ~0
  A2 2026-12-25: hypothesis "per-batch probe getenv/strncmp (r5s19 statics) is ~20% of play CPU" -> run p2 same command
  -> NO GAIN: play-window fps 1.61 vs 1.58 (p1); p2 leaves show getenv/strncmp gone yet dispatch still ~92% in
  reloadDMA, VU1Interpreter ~50% of leaves, GS raster ~30% => probe overhead not the constraint; A1 attribution was
  misleading; r5s19 reverted (details results.tsv r5.19 A2). Next: A3 = item's expected target, VU1 precompile;
  calibrate win size first (harness throughput / opcode mix), since VU ~50% means a compiled VU caps at ~2x total
  A3 2026-12-25: calibration of that win before building it -> per-thread perf p2 (window 79931-80211) + window-wide
  leaves -> dispatch tid saturated (53244 samples = 79.6%; machine ~1.05 of 28 cores); VU1 ~50% of all samples
  (~63% of the dispatch thread), GS raster ~30%, workers ~2% each; compiled-VU-to-zero ceiling ~2.7x => ~4 fps;
  phase fps: boot first ~6 s ~50/s, charcreate ~3/s, loading 2.3/s, play 1.6/s => nothing sustains 60/s
WAITS ON OWNER (2026-12-25): the >=60/s gate is out of reach of component fixes: perfect compiled VU ceilings at
~4 fps (A3), and even boot's first ~6 s only reaches ~50/s. Console speed needs an architecture change: move VU +
GS raster off the saturated EE/dispatch thread onto the ~27 idle cores (GS band workers exist but take ~2% each),
plus compiled VU and faster recompiled-EE execution - a large vendor/PS2Recomp threading change affecting every
game. Owner must choose: (a) lower/rephase the gate (accept measured baseline + calibration as the round-5 ceiling),
(b) open a parallel-runtime item, (c) redirect. Evidence: results.tsv r5.19 A1-A3; /tmp/run_p1.log, /tmp/run_p2.log,
/tmp/perf_p2.data (window 79931-80211).
REOPENED (owner 2026-12-25): neither (a) nor the threading change yet. First two measurements: (1) VU1 cycles
executed per engine frame in play mode vs the hardware ceiling (~2.5M at 150 MHz/60 Hz; more means a program spins
or runs to its budget, as 0xf0 did in item 8 - find and fix it); (2) play-mode fps with the CPU GS rasterizer off
(the playable host rasterizes on the GPU via paraLLEl-GS). Strip the per-batch [tmp] probe costs from timing runs.
- [ ] **18. Playable Windows build.** `hosts/windows/` as a live paraLLEl-GS window with a real controller (XInput
  or SDL) and 60 Hz pacing. The sandbox cannot run Windows programs; ask the owner to add a winbridge command to
  launch it (STOP-REASON owner needed is fine for that one step).
  **Purpose:** the port the owner can play.
  **Gate:** an offscreen PNG from the Windows host matches the reference host's frame (0.9 or more); then the
  owner plays it for 10 minutes and ticks the item.
  Attempt log (round 5 item 18):
  A1 2026-12-25: window mode never presented anything (blit() defined but never called; pad-script-only input;
  30 Hz default pacing) -> present path added from the src/main_gui.cpp pattern (begin_frame -> clear + blit
  scanout -> submit -> end_frame), SDL gamecontroller polling (buttons + sticks, ~30% dead zone, hot-plug rescan
  every 120 steps), --fps default 60 -> builds clean (build-gui halogen-windows-host); dump-mode smoke run:
  400 presents, clean exit, 4.2 MB header dump (transfers=0 expected: range starts f4900). Window path is
  untestable in this sandbox (WSL Vulkan cannot drive paraLLEl - item 4 finding); stick Y sign is an assumption
  to verify on the first playtest.
WAITS ON OWNER (2026-12-25): the gate needs a Windows-side run, but winbridge has no command to launch
halogen-windows-host.exe (only replay / pine-status / pine-load / rebuild-replayer) - the item text anticipates
asking for one. Owner must add the launch command and run the exe there; the first hardware run also validates
the never-executed present path. Cross-building here is blocked too: build-mingw's toolchain file
/tmp/llvm-mingw-toolchain.cmake and its SDK are gone (only GNU mingw remains), so owner-side build or a
toolchain restore is needed for an .exe artifact.
  Owner 2026-12-25: the owner is adding the winbridge launch command and a Windows build; skip this item until
  this note says it is ready.
- [ ] **20. Audio.** The game's own LIBSD/IRX on an emulated IOP plus SPU2 emulation, as other PS2Recomp ports do;
  Owner 2026-12-25: your in-place regen of `output/champions-of-norrath-upstream` (SIF RPC un-stubbed) stops boot
  until the IOP side works; that copy is yours. Never write `output/champions-of-norrath-stable` (the owner's agents
  build from it).
  the host gets audio buffers through the platform contract.
  **Purpose:** the game has music and sound.
  **Gate:** a WAV of 20 s in Kelethin from our build next to one from PCSX2 at the same place: music audible,
  same tempo and pitch (spectrogram compared, owner listens).
  Attempt log (round 5 item 20; baseline run /tmp/run_p2.log has aggressive logs ON):
  A1 2026-12-25: recon -> code + run_p2.log -> game's LIBSD.IRX(id7)/SDRDRV.IRX(id8)/LGAUD.IRX(id12) already load
  and run on the emulated IOP; vendor has real SPU2 (IopSpu2, "the disc's own libsd drives it"), frame output via
  host.audioOutput -> Spu2AudioOutput, and a PS2X_AUDIO_CAPTURE=<file.wav> capture hook. Gaps: EE-side
  sceSdRemote_0x2e0478 is recompiled to ps2_stubs::sceSdRemote, a pure state machine that absorbed all 857
  VoiceTrans commands (757 in the first 5% of the log, none in play mode; data never copied to IOP RAM);
  halogen noops sceSdTransToIOP(0x2e03d0)/lgAudInit(0x2e9098)/InitialiseIopDriver(0x2e8898) so the game's audio
  system never initializes; halogen_host_ops.audio_samples declared but consumed nowhere. Real lgAudInit does
  sceSifInitRpc + sceSifBindRpc(id 0x50494C42) + 2x sceSifCallRpc + CreateSema - all syscalls exist and dispatch
  to real IRX code first (IopSubsystem::handleRpc tries emulator before HLE routes).
  A2 2026-12-25: noops-out gets audio? -> [r5s20-A2] commented out the 3 replace_range lines, charcreate run w/ PS2X_AUDIO_CAPTURE -> survives to f6154, VoiceTrans=0 (baseline 857), WAV 208 s all zero. Real lgAudInit runs but sceSifBindRpc(id=0x50494C42) returns server=NULL every time (32+ retries).
  A3 2026-12-25: why is bind NULL / what RPC path exists? -> IOP RegisterRpc probe + disasm -> no lgaud sid registered; SDRDRV registers 0x80000701 func=0x5c088; lgaud calls unhandled import modload:18 @pc=0x7bfa4; CoN's recompiled sceSifCallRpc branches to real sceSifSendCmd 0x2d7690 -> ps2_syscalls::sceSifSendCmd returns 1 delivering nothing (IopTransport::handleRpc only called from ps2_syscalls::SifCallRpc, which CoN never uses). Two gaps: bind unresolvable + sendCmd fake.
  A4 2026-12-25: obs2 canonical pad script (/tmp/run_r5s20_obs2.log, EXIT=124 @1400 s) -> kelethin at log line
  3729575, play mode until timeout; [sceSifSendCmd] count 0 (the stub config issues no RPCs at all); probes:
  TransToIOP_noop 32 (cap), lgAudInit_noop 1, InitialiseIopDriver_noop 0 (never called), unhandled sceSdRemote cmds
  25 lines / 9 kinds (same set as obs1: 0x8000/0x8030/0x8040/0x8050/0x8070/0x80b0/0x8190/0x81a0/0x81b0);
  VoiceTrans 857 total (782 pre-kelethin, 75 after), BlockTrans 0; WAV /tmp/r5s20_obs2.wav valid 104.9 s peak 0.
  Root cause of the missing bind: recompiled sceSdRemoteInit/sceSdRemote call ps2_stubs:: because the recompiler's
  "never name-stub locally defined functions" guard (fd5271f) is dead - elf_parser.cpp:2699 marks every STB_GLOBAL
  symbol isExported, so m_localFunctionStarts (ps2_recompiler.cpp:970) never contains them; 329/553 stub-list names
  are locally defined in this ELF. Real sceSdRemoteInit (0x2e0320) binds sid 0x80000701 = the sid SDRDRV.IRX already
  registers on the emulated IOP (RegisterRpc probe), so un-stubbing the 4 sceSd* names + a real
  ps2_syscalls::sceSifSendCmd (packet layout mapped from guest CallRpc 0x2d8270 disasm) is the path.
  A5 2026-12-25: un-stubbed the 4 sceSd* names (ps2_call_list.h) + real RPC delivery in ps2_syscalls::sceSifSendCmd
  (cid 0x8000000A packets -> PS2IopTransport::handleRpc + completion sema) + dropped the sceSdTransToIOP render noop;
  boot-check r5s20-A5-unstub-sendscmd clean (644 frames/588 non-black/0 exceptions). Charcreate run
  /tmp/run_r5s20_a5.log (EXIT=124 @400 s): binds now succeed ([tmp][BindRpc] id=0x80000701 client=0x8e5a40
  server=found), real TransToIOP runs (784 sceSifSetDma calls, list=0x8e59c0) - but ZERO SendCmd RPCs, zero
  VoiceTrans, WAV 35.8 s peak 0 (/tmp/r5s20_a5_charcreate.wav). Root cause: guest sceSifCallRpc (0x2d8270) gets its
  packet via _sceRpcGetPacket(0x8E0440) - the global control block the real guest sceSifInitRpc (0x2d7908) builds
  (pool ptr +4, count=32 +8, uncached-mirror bases; 0x20000000+ is the RAM mirror per ps2_memory.cpp translateAddress)
  - but X(sceSifInitRpc) was still HLE-stubbed, so [0x8E0448]=0 and every CallRpc bails before SendCmd. (Earlier
  "client+0x440" reading was wrong: CallRpc reloads $4=lui 0x8e; the client stays in $17.)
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
