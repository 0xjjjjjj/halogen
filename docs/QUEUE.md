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
  A2 stage-1 FMAC flag elision probe (`[tmp] r5s13`, HALOGEN_VUFLAG=1: skip the sticky recompute and the
  flag-pipeline push for code images without MAC/STATUS consumers) -> run f1: T(f5000)=186.2 s = baseline, score
  0.5161 identical; but the census never printed (<1024 decode-cache rebuilds) - first probe bug: execute() calls
  resetScheduler which reset the scan flag every execution, so elision was inert. [no score]
  A3 same probe with the scan moved to per-execute/resume -> run f3: census noCons=25478 cons=695418
  skips=1151066 - the heavy programs all DO contain MAC/STATUS consumers (the live mscal 0x60 image holds opHi
  0x16/0x1A = FSAND/FMAND; /tmp/vu1_code_live_5100.bin histogram), elision fires only on a minority of executions
  and T(f5000)=186.4 s = baseline band, score 0.5165 identical. Premise refuted with evidence: CoN's VU microcode
  reads the flags; probe reverted. Also checked this turn: compiler flags are already -O3 -flto (no free lever).
  [no score]
  A4 hoist of normalized FMAC operands shared between calculateFmacExactResult and
  calculateFmacProductSticky (5a lever (2), `[tmp] r5s14`) -> run g1a: T(f5000)=186.3 s, crawl ef3250->3750 =
  101.1 s vs baseline ~101.5 s, scores 0.5161/0.5168 identical to base1 - wall-neutral, exactly what lever (2)'s
  own <2% prediction said; discarded and reverted. Also noted this turn: the owner's vendor commit cc4d6ba
  contained the A2/A3 `[tmp] r5s13` probe code; this tree removes it again, so `git -C vendor/PS2Recomp diff`
  is exactly that removal (flagged to owner). [no score change]
  STOP (2026-12-24, rule 4a - owner decision needed): A1-A4 exhaust the experiment-sized levers. The baseline
  crawl is measured (66.3-66.6 s per 250 ef), FMAC-flag elision refuted (A3), operand hoist neutral (A4), and
  the build is already -O3 -flto. Per 5a's PROVISIONAL ("only a bulk-throughput change can move it") its NEXT
  LEAD leaves two, both large vendor changes: (1) run VU1 as compiled code (JIT or cached superinstructions) -
  the only lever attacking the ~65% crawl share, explicitly "needs an owner decision before starting";
  (2) move VU1 execution off the dispatch thread - needs a DMA/VU memory-consistency design; 5a calls it
  biggest-risk/biggest-ceiling. No experiment-sized hypothesis remains untested (PARKING and the 5a do-not-retry
  list checked). Owner decision needed: green-light (1), green-light (2), or accept the crawl and set this item
  aside.
  PARTIAL, SET ASIDE (owner 2026-12-24): the crawl is accepted for now. Decision on the two large levers: (1) is approved
  as **static recompilation of the VU1 microprograms** (ahead of time, like the EE; not a runtime JIT), and it
  moves into item 19; (2) off-thread VU1 is declined for now. Go on to item 12.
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
- [ ] **19. Full speed in gameplay.** Profile a Kelethin run (not the intro) and fix the top cost. Expected
  first target: recompile the VU1 microprograms ahead of time into C++ (one function per program and entry point,
  keeping the interpreter as fallback and as the reference: same VU1 memory and GS output per kick, checked with the
  item 6 harness). Start with 0x210 and the world programs; item 5a/11 profiles are in `docs/QUEUE-done.md` and above.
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
