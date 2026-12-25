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
  Attempt log (round 5 item 12; runs use `HALOGEN_NR_OFF=1`; play mode ~f16400 at ~630 s wall, post-handoff
  stamps ~50/s per k15, so experiment horizons stay <= ~f28000 within timeout 1000):
  Level-name strings in the ELF near `to level %s` (0x47ad60): kelethin, gnomehub, beachhub, faydark2, plus
  `warpMenu` - a zone table to interpret `to level X` lines (faydark = likely first combat zone).
  SIGTERM pattern (parked copy below): external kill hit k17/k18 at ~628-652 s, e1 at 753 s, e2 at 774 s;
  k15 survived >900 s; log size not correlated (k15 990 MB). Play-mode exploration must fit its probes in
  ~150 s after handoff (f16400-~f21000) or end by its own timeout before the kill window.
  A1 2026-12-24: hypothesis "the hub is walkable in a full circle and the platform-edge bridge (seen top-right
  in k20's SRIGHT walk) leads out of Kelethin" -> run e1 (prefix + START@16000 + SRIGHT 16480-19280, SUP
  19360-20560, SLEFT 20640-21840, SDOWN 21920-23120, SRIGHT 23200-25600; dumps 16400-26400 step 150 width 2;
  /tmp/run_e1.log) -> play mode + SRIGHT/SUP/SLEFT explored (f16400-21550, viewed /tmp/e1_m1.png,
  /tmp/e1_m3.png, /tmp/e1_021200.png): the hub is a multi-level wooden complex - octagon platform, diagonal
  bridges, an upper walkway with 3 NPCs, suspended green glowing orbs near two bridges (jumpgate candidates);
  NO zone transition fired (still 5 `to level` lines at death); run took the known unexplained SIGTERM at
  ~753 s / f21550 (log 702 MB; k15 survived 990 MB so not size-correlated). The SDOWN and 2nd-SRIGHT segments
  never ran. [no score]
  Finding (offline, KELETHIN.GOB in bin/disc/BG/DATA, object-table strings): the hub level defines NPC
  we_guard "thareil84fa" (dialogscript startDiad58a, TriggerParams ononly=1 - the quest guard), we_shopk
  (shop=1, startDiaf03c), we_king (startDia61b3, from=faydark1), we_sldr blocker/archer; a `PushTrigger
  icon=ladddown key=return2937 lockmessage="itisfa371c" message="takeele9814" action=newWorld` (the zone
  exit, possibly locked and possibly activated by a push/down input), a `Portal lump=jumpgate`, goblin spawn
  groups (`from=gate`), a Trigger with dialog startDia5b20, camPitch1/camZoom1, domeLump=d_keleth.lmp.
  A2 2026-12-24: hypothesis "a continuous SRIGHT hold reaches the diagonal bridge and something at its end
  triggers travel" -> run e2 (prefix + START@16000 + SRIGHT 16480-21280 chained; R3/SQUARE probes @21400/21520;
  dumps 16400-24000 step 100; /tmp/run_e2.log, /tmp/e2_m1.png + e2_m2.png viewed) -> the walker crosses the east
  platform and STOPS at the southeast edge (~f18800 onward near-static beside a torch); the diagonal bridge with
  the suspended green orb stays out of reach from the octagon rim; no dialogue, no trigger text, no `to level`
  gain; run took the unexplained SIGTERM at ~774 s / f21365, just before its R3/SQUARE probes. East rim is a
  dead end on foot [no score].
  A3 2026-12-24: hypothesis "the lift trigger is on the platform floor and DOWN activates it; R3+SQUARE talks
  to whoever is near" -> run e3 (prefix + START@16000 + compressed sweep SRIGHT/DOWN/R3/SQUARE, SLEFT, SUP/SDOWN,
  SRIGHT2; dumps 16400-21200 step 40; timeout 780 ended it cleanly, EXIT=124 - no external kill) ->
  /tmp/e3_m2.png + e3_m3.png + e3_m4.png viewed: DOWN@16920 showed nothing; R3@17000 opened a row-of-circles
  target UI (persists ~400 frames); the guard exclamation sprite appeared; SLEFT to the west cluster opened the
  Wood Elf Guard dialogue with a NEW line "On your way now, there is much to be done." + End. choice (first
  time this stage of the dialogue is seen; k22's run only ever got "Thank you for your help."); dialog stayed
  modal through the remaining probes (they were swallowed). A green ring pad was visible west of spawn at
  16960 (/tmp/e3_016960.png), near the seated NPC - lift-trigger candidate, never stood on. [no score]
  A4 2026-12-24: hypothesis "standing on the west green ring pad and pressing DOWN fires the lift PushTrigger;
  R3/SQUARE talks to the seated NPC" -> run e4 (prefix + START@16000 + SLEFT/DOWN/R3/SQUARE/SUP/SDOWN sweep;
  dumps 16400-21000 step 40; /tmp/run_e4.log, /tmp/frames_e4) -> DIVERGED before play mode: f16400-17000 show the
  Allocate Abilities screen with the modal "Allocation incomplete - You must allocate all points before
  continuing" (/tmp/e4_m_early.png viewed); same failure class as k11/A9 (fixed-stamp wizard not run-stable: the
  RIGHT presses landed off the Allocate screen, Points remaining stayed 20). Every probe was swallowed by the
  modal; no `to level kelethin`; run ended on its own timeout. [no score]
  Finding (offline, GTEXT.LMP UTF-16): the first fight is designed INSIDE Kelethin - guard quest "Vanquish
  Goblins: Kill all of the Goblin's inside of Kelethin and the elevator will once again be safe to use";
  "That's the all-clear. The lift is now ready for operation!"; "There are Goblins in the village. Until they've
  been repelled, we dare not open the way!"; KELETHIN.GOB carries goblin MSpawn groups (goblinrecruit/
  goblinsoldier frequency 5-10; goblinrecruit,goblinleader-ao from=gate chance=.75 count 3-5) with
  goblinInitScript/goblinDeathScript/showGoblinCount. Route to the gate: stable charcreate -> talk to the quest
  guard (accept Vanquish Goblins) -> fight the hub goblins with CROSS, or after the all-clear ride the lift down
  to Greater Faydark (faydark1) for the first combat area.
  A5 2026-12-25: hypothesis "the west-ring-pad sweep reaches play mode and the lift or a hub goblin fight is in
  view" -> run e5 (canonical prefix + START@16000 + rescue block CROSS/29xRIGHT/UP/CROSS + S* walk chains + late
  START/CROSSes; dumps 16400-25000 step 60; /tmp/run_e5.log, /tmp/frames_e5) -> NEW BLOCKER FOUND: at f16400 the
  screen is the memory-card prompt "memory card 18MB ... slot 1: Champions Of Norrath data is not present. This
  game requires 849KB of free space. Initialize?" (/tmp/e5_w16400.png viewed); CROSS@16500 starts init, f17000-17780
  show "Data initialization is complete!" modal (RIGHTs swallowed), and after CROSS@18600 the screen is the MAIN
  MENU "Start New Game / Load Saved Game / Options / Credits" at f19100 (/tmp/e5_w19100.png viewed) - i.e. in this
  run the MC prompt appeared late, after the wizard's early CROSSes had fired, so every wizard press was swallowed
  and charcreate never ran. e1-e4 show no trace of it (their early CROSS@1000/@1600 close Initialize/complete
  before the menu). The log never prints `to level kelsel` in e5 by f19127, matching a boot blocked pre-creation.
  Conclusion: the MC-init prompt is a nondeterministic early-boot gate; when it appears late the fixed-stamp
  wizard misses it and the run lands on the main menu. e6 must either catch it late (CROSS rescue timed to the
  prompt) or retry the canonical prefix. [no score]
  A6 2026-12-25: hypothesis "pre-creating /BASLUS-20565 on the card suppresses the MC Initialize prompt" -> probes
  mcprobe (canonical-less boot, --mc-root with empty BASLUS-20565, 240 s, /tmp/run_mcprobe.log) + p2 (wizard prefix
  + --mc-root, dumps 1500-11000, /tmp/run_p2.log, /tmp/frames_p2b) -> NOT suppressed: f1500 shows "Data
  initialization is complete!" after CROSS@1000 initialized it (/tmp/p2_w1500.png), f3000 the One/Two/Three/Four
  Player menu (/tmp/p2_w3000.png), f6000 Allocate rem=20 on track (/tmp/p2_w6000.png viewed). The init wrote
  icon.sys+icon.ico into /tmp/mcprobe/mc0/BASLUS-20565 - the card now holds data; p3 (next) tests whether icon.sys
  makes a later run skip the prompt. Oddity: mcprobe with no pad script logged NO Chdir/Mkdir at all by f~3.8k, so
  the early MC path is host-timing dependent in more ways than one. [no score]
  A7 2026-12-25: hypothesis "icon.sys on the card makes a later run skip the MC prompt" -> probe p3 (wizard prefix
  + --mc-root /tmp/mcprobe which now holds icon.sys/icon.ico, dumps 800-4000; /tmp/run_p3.log,
  /tmp/frames_p3) -> NO: f1600 shows a third variant, "Data corruption was found. All Data will be erased and
  re-initialized. Continue?" (/tmp/p3_w1600.png viewed) - the game validates its own save structure, so pre-made
  files do not suppress the gate; the early CROSSes (1000/1600) handle this form with the same press count as the
  absent form. Conclusion: the MC prompt is unavoidable at boot but always closable early by the canonical prefix;
  the only dangerous case is e5's late appearance, which no run can recover inside the ~750-800 s SIGTERM window
  (charcreate restart + transition + greeting would need ~f32000). Item-12 runs therefore keep the canonical
  prefix and accept the ~20% loss risk; a real save on the card (item 13) is the eventual permanent fix. [no score]
  A8 2026-12-25: hypothesis "the hub walk loop passes an enemy and R3+SQUARE talks to a near NPC" -> run e7
  (canonical prefix + START@16000 + SRIGHT/SDOWN/SLEFT/SUP loop + R3@23400/SQUARE@23600; dumps 16400-24000 step 40;
  timeout 950 ended it cleanly, EXIT=124 - first play-mode run past the old ~750-800 s kill window) -> play mode
  normal: `to level kelethin`, HUD bars + "Talk to Wood elf guard" at f16680 (/tmp/e7_w16680.png viewed); the walk
  loop crossed the octagon east/south/west and returned near spawn (/tmp/e7_m_walk2.png viewed); NO goblin or combat
  visible in any frame 16400-24000 (hub MSpawn groups look quest-gated or located off-path); R3 showed the red
  target arrow/marker beside a center NPC but SQUARE@23600 opened no dialogue by f24000 (/tmp/e7_w23960.png
  viewed). e3's guard dialogue had opened from a proximity walk (SLEFT), not a button, so e8 does a held SLEFT
  approach into the west cluster plus SQUARE holds and CROSS/UP/DOWN nav presses with step-40 dumps. [no score]
  Note: ELF data table at 0x37f220-0x37f420 lists menu names (menu_returntogame, menu_levelwarp,
  menu_invulnerability, menu_restartrace...) then level names kelethin, faydark1-3 and goblin spawn names -
  a developer/warp menu table; no code reference found via lui/addiu (likely indexed), trigger unknown.
  A9 2026-12-25: hypothesis "held SLEFT approach opens the guard dialogue; SQUARE/CROSS nav advances it" -> run e8
  (canonical prefix + START@16000 + SQUARE@16600/17000 + SLEFT 17400-19360 + SQUARE hold 19800-20520 + CROSS
  21000/21400/21800/22200 + UP@22600 + CROSS@22800 + DOWN@23200 + CROSS@23400; dumps 16400-25000 step 40;
  timeout 950 EXIT=124) -> the guard dialogue AUTO-opens at spawn ~f16750 (before any walk) showing the idle line
  "On your way now, there is much to be done." + End; it stays modal through the SLEFT walk and both SQUARE holds
  (all swallowed); CROSS@21000 closes it; a row-of-circles target ring then appears ~f21900-23600 with no R3 press
  (a CROSS press opens it), UP/DOWN/CROSS nav leaves no dialogue or shop behind; the player ends beside the seated
  NPC with "Talk to Wood elf guard" still up; no goblins, no combat, no zone change in f16400-25000
  (/tmp/e8_m1.png viewed; log carries only boot scePrintf). Finding (offline GTEXT): the quest-offer node is a
  separate one - "There are Goblins in the village..." + "Vanquish Goblins" choice, with tracker lines "There are
  15/10/5 Goblins left!"; the line e8 saw is an idle/farewell node, so the auto-open hid the manual talk that
  offers the quest, and SQUARE (the likely talk key per the prompt icon) was never tried after the modal closed.
  [no score]
  A10 2026-12-25: hypothesis "SQUARE is the talk key and repeated guard conversations eventually reach the quest
  offer node" -> run e9 (canonical prefix + SQUARE taps @17200/17600/18000 + UP/DOWN nav @18400-18800 + CROSS@19000
  + SQUARE@19400/19800 + R3@20200 + SQUARE@20600 + CROSS attacks 21000-23000 + SRIGHT hold 23400-25360; dumps
  16400-25200 step 40; ended by external SIGTERM at f~25000) -> SQUARE=talk CONFIRMED (the prompt icon is a square;
  dialogue opens ~150f after SQUARE@17200); first conversation = idle line "On your way now, there is much to be
  done." + End; CROSS@19000 closes it; second conversation (SQUARE@19400) shows a DIFFERENT idle line "Do not
  distract me..I must stand on guard" (/tmp/e9_m_mid.png viewed) - the guard rotates idle lines and the quest-offer
  node did not appear in two conversations; R3+SQUARE target select and the CROSS attacks produced no visible effect;
  the SRIGHT tail walk to the east rim still showed zero goblins in f16400-24760 (/tmp/e9_m_tail.png viewed).
  Conclusion: the offer node is further down the idle rotation or gated elsewhere; e10 cycles six conversations at
  ~1000f each (SQUARE tap, CROSS close after typing) with step-40 dumps over the whole window. [no score]
  A11 2026-12-25: hypothesis "cycling guard conversations reaches the quest-offer node" -> run e10 (canonical
  prefix + six SQUARE-tap/CROSS-close cycles ~1000f apart f16800-22700 + R3@23100/SQUARE@23500/CROSS@23900; dumps
  16400-25200 step 40; timeout 950 EXIT=124) -> four conversations completed, ALL idle-pool lines: "Thank you for
  your help. Good Luck." / "On your way now, there is much to be done." / "Do not distract me... I must stand on
  guard" (/tmp/e10_m_peek.png and /tmp/e10_m_tail.png viewed); the offer node never appears; still no goblins; R3
  shows the red target marker again. Conclusion: the offer is not in the guard's idle rotation; KELETHIN.GOB carries
  a separate Trigger with dialog startDia5b20 and the lift PushTrigger lockmessage="itisfa371c", so e11 tours the
  west-cluster NPCs (three SQUARE/CROSS pairs after a short SLEFT) and presses DOWN on the west green ring pad,
  ending with CROSS attacks in case anything spawns. [no score]
  A12 2026-12-25: hypothesis "talking to other west-cluster NPCs or pressing DOWN on the lift pad reaches the offer"
  -> run e11 (canonical prefix + SLEFT 16600-17000 + three SQUARE/CROSS pairs @+700 + SLEFT 20200-20600 + DOWN@20800
  + SQUARE@21500 pair + R3/SQUARE/CROSS + CROSS attacks; dumps 16400-25200 step 40; external SIGTERM ~f22500) ->
  TIMING BUG FOUND: CROSS at SQUARE+700 lands before the line finishes typing (~650f after open at SQUARE+150), so
  the box stays modal and swallows the SLEFT walk and the DOWN pad press; three guard conversations ran ("On your
  way now...", "Do not distract me..." twice, /tmp/e11_m_peek.png + /tmp/e11_m_mid.png viewed), no offer node, no
  goblins. Lesson: close with CROSS at SQUARE+1000 (e10's cadence) or wait for the End line. e12 walks NORTH first
  (SUP 16600-17400) toward the lone NPC near the banner - the GOB shows we_king "leithkore38f" (Leithkorias, the
  lift lockmessage's author) lives in this level with startDia61b3 - then talks with +1000 closes. [no score]
  A13 2026-12-25: hypothesis "the lone NPC at the north point is the quest giver (we_king leithkore38f) and his
  dialogue offers Vanquish Goblins" -> run e12 (canonical prefix + SUP 16600-17400 north walk + SQUARE@17600/
  CROSS@18600 + SQUARE@19000/CROSS@20000 + SDOWN 20400-21200 + SQUARE@21600/CROSS@22600 + R3@23000/SQUARE@23400/
  CROSS@23800 + CROSS attacks 24200-24800; dumps 16400-25200 step 40; timeout 950 EXIT=124) -> the SUP walk works:
  at f17000 the prompt flips to "Talk to Leithkorias" beside the lone NPC near the banner
  (/tmp/e12_m_walk.png viewed) - first confirmation that we_king is in the hub and reachable; but SQUARE@17600 opened
  no box (the talk prompt lapsed by ~17400 as the nearest target flipped back to the guard); after the SDOWN return
  the guard idle conversation resumed ("Thank you for your help. Good Luck." /tmp/e12_m_tail.png viewed); the R3
  marker appears beside the banner NPC; attacks hit nothing; still no goblins. Next: e13 taps SQUARE four times
  across the prompt window beside Leithkorias so the step-40 dumps show which tap opens his box. [no score]
  A14 2026-12-25: hypothesis "the king's dialogue chain reaches the Vanquish Goblins offer" -> run e13 (canonical
  prefix + SUP 16600-17000 + SQUARE taps @17200/17600/18000/18400 + CROSS@19000/SQUARE@19400/CROSS@20400/
  SQUARE@20800/CROSS@21800/R3@22200/SQUARE@22600/CROSS@23000 + CROSS attacks 23400-24900; dumps 16400-25200 step
  40; timeout 950 EXIT=124) -> PROMPT-TIMED TAPS WORK: the box header reads "Leithkorias" and the line types from
  ~f17350 (/tmp/e13_m_tap.png viewed); full line "You will need supplies and weapons for the coming battle. Visit
  our shopkeeper, Nenmar. ..." with a single green choice "Sure." at ~f19120 (/tmp/e13_m_k2.png viewed); CROSS@20400
  selects it (box closes f20600), SQUARE@20800 reopens the SAME node (choice again by 22000, /tmp/e13_m_k3.png and
  /tmp/e13_m_fin.png viewed), CROSS@23000 closes it; then ~20 CROSS swings at nothing - no offer node, no goblins.
  Conclusion: the king's first node loops; the GTEXT redirect names Nenmar the shopkeeper ("The store is just beyond
  the elevator"), so A15 walks WEST (SLEFT 16600-17400) toward the lift/store area and talks there with choice-
  timing CROSS at open+2200, twice, then attacks. This is the last attempt before the 15-attempt plateau. [no score]
  A15 2026-12-25: hypothesis "the shopkeeper Nenmar west of the lift pad offers Vanquish Goblins and is reachable on
  foot from spawn" -> run e14 (canonical prefix + SLEFT 16600-17400 west walk + SQUARE@17600/CROSS@19800/
  SQUARE@20200/CROSS@22400 + R3@22800/SQUARE@23200/CROSS@23600 + CROSS attacks 24000-25000 @300; dumps 16400-25200
  step 40 width 2; timeout 950 EXIT=124; /tmp/run_e14.log) -> play mode f16022 ("to level kelethin"); the guard talk
  prompt is visible at f16800/17200 but SQUARE@17600 lands after the prompt lapsed mid-walk, so no box ever opens;
  viewed /tmp/e14_m_all.png (step-400 overview) and /tmp/e14_m_zoom.png (full-res 17800/19800/20400/22400/23600/
  25200): no dialogue UI or prompt bar after 17200, no shopkeeper/Nenmar prompt, no store UI, no goblins anywhere,
  CROSS attacks swing at air (spark at 23600/25200), no zone change. 15th attempt: plateau cap reached; item closed
  PARTIAL below. [no score]
  PARTIAL (2026-12-25, rule 3c after 15 attempts, none kept). Answered: reliable play mode in Kelethin from the
  canonical prefix (f~16000 every run); hub walking in all four directions; SQUARE is talk and opens guard and king
  boxes when timed inside the prompt window (e9, e13); prompts name the NPCs ("Talk to Wood Elf Guard", "Talk to
  Leithkorias"); the king's node types out with a selectable "Sure." choice; attack animations play. Missing: the
  gate - no enemy ever took hits or went down (no goblin appeared anywhere on foot in 15 attempts), the Vanquish
  Goblins offer node is unlocated, no zone change into a combat area.
  PROVISIONAL: first combat is either the Vanquish Goblins hub quest (goblins spawn from=gate after accept;
  KELETHIN.GOB carries MSpawn groups goblinrecruit/goblinsoldier/goblinleader-ao) or the Kelethin lift to Greater
  Faydark after the all-clear, because GTEXT.LMP lines 4900-4937 tie both the lift unlock and the goblin quest to
  this hub. Evidence: GTEXT.LMP strings -el 4890-4937; KELETHIN.GOB MSpawn/Trigger/PushTrigger entries; run logs
  e1-e14.
  NEXT LEAD: shopkeeper Nenmar ("The store is just beyond the elevator", GTEXT 4907) likely offers Vanquish
  Goblins; e14's west walk never got past the cluster edge, so reach the lift pad first (walk further west/southwest
  or ride the PushTrigger at w=176 h=398) and watch for a shopkeeper talk prompt; untested also: accepting from the
  guard only after talking to Nenmar, and the warpMenu table as the zone-change route. Plateau-closed: no more
  item-12 runs this session unless the owner REOPENs it.

- [ ] **13. Save and load in our build.** In Kelethin, save the game to our build's own memory card (`--mc-root`
  folder under the gitignored `oracle/` or `/tmp`), then start a new run that loads it from the main menu.
  **Purpose:** a real feature, and every later item can start in Kelethin instead of replaying character creation.
  **Gate:** a run that loads the save and shows the same character in Kelethin (viewed); the short load pad
  script written under References as the new default start for gameplay items.
  Attempt log (round 5 item 13; runs use `HALOGEN_NR_OFF=1`, timeout 950, canonical prefix from /tmp/k22_args.txt):
  A1 2026-12-25: hypothesis "START in play mode opens the pause menu with Save Game / Load Game" -> run s1 (k22
  prefix including SQUARE@17280, then START@19000 + DOWN/UP sweeps + SQUARE/CROSS taps; dumps 16400-25200 step 40
  width 1; /tmp/run_s1.log EXIT=124) -> the prefix SQUARE@17280 opened the guard box at f~17350 (wizard stood beside
  the guard with the talk prompt active; /tmp/s1_m2.png viewed: prompt at 17200, box typing at 17400) and stayed
  modal: START@19000, the DOWN/UP taps and SQUARE@22200 were all swallowed (/tmp/s1_m1.png viewed); CROSS@23400
  closed it and the prompt returned; SQUARE@24600 reopened it (/tmp/s1_m3.png viewed). No pause-menu frame exists:
  START was only ever pressed inside an open dialogue. Confirmed again: dialogue is modal, CROSS closes/advances,
  SQUARE re-talks while the prompt is up. Pause menu still unmapped; A2 drops the trailing SQUARE taps and presses
  START@18000 in a clean hub. [no score]
  A2 2026-12-25: hypothesis "START in a clean hub opens the pause menu, and the menu offers Save Game" -> run s2
  (k22 prefix cut before SQUARE@17280 + START@18000 + DOWN/UP sweep + CROSS accept; dumps 16400-25200 step 40 width
  1; /tmp/run_s2.log EXIT=124) -> PAUSE MENU MAPPED: six entries (Return to Game / Use Gate Scroll [2] / Load Game /
  Options... / Add/Remove Players... / Exit to Menu), footer "X Accept O Exit", D-pad moves the highlight
  (/tmp/s2_m1.png, /tmp/s2_m2.png viewed); NO Save Game entry with the empty fixture card. CROSS on Load Game ->
  memory-card corruption box "Data corruption was found. All Data will be erased and re-initialized. Continue?"
  (/tmp/s2_f22800.png viewed); its Continue (CROSS@24800) -> "Data initialization is complete!" (/tmp/s2_m3.png,
  tiles 22800-25200 viewed). The stub's sceMcFormat only recreates an empty host dir, so a fresh run would see the
  same corruption verdict. Next: s3 with a persistent --mc-root presses Continue twice past initialization to see
  what an initialized card unlocks (Save Game entry? load screen?). [no score]
  A3 2026-12-25: hypothesis "a persistent --mc-root plus Continue past the corruption box yields a readable card and
  a working Load Game flow" -> run s3 (s2 taps plus CROSS@21600/22400 continues and CIRCLE backs; --mc-root
  /tmp/mc_s3; /tmp/run_s3.log EXIT=124) -> FULL LOAD FLOW ON AN EMPTY CARD: Load Game -> "Accessing..." -> corruption
  box -> Continue -> "Data initialization is complete!" - during which the game wrote BASLUS-20565/icon.sys+icon.ico
  into /tmp/mc_s3/mc0, so the stub's Mkdir/Write path works (sceMcFormat alone would only recreate an empty dir) ->
  Accessing... -> "No save data present on memory card (8MB)... in MEMORY CARD slot 1" with O Back
  (/tmp/s3_m2.png, /tmp/s3_m3.png viewed) -> hub. Next: s4 re-opens the pause menu on the initialized card to see
  whether Save Game appears (GTEXT order suggests entry 2) and tries to create a save. [no score]
  A4 2026-12-25: hypothesis "the initialized card unlocks the Save Game entry" -> run s4 (same persistent
  --mc-root /tmp/mc_s3; START@18000, DOWN@19600, CROSS@20400/21600/22800/24000; dumps 16400-25200 step 40 width 1;
  /tmp/run_s4.log EXIT=124) -> on the initialized card (BASLUS-20565 icons present) the pause menu STILL shows the
  same six entries (/tmp/s4_m1.png viewed); CROSS@20400 activated the highlighted "Use Gate Scroll [2]" and returned
  to the world with "No gate target set!" at top (f20400-25200, /tmp/s4_m2s.png viewed), later crosses inert. So the
  missing Save Game entry is not card-state dependent; something else gates it. Next: disassemble
  pauseMenuFrameRun__Fv (0x17e738) and find the condition around the menu_savegame string (mem 0x463d68). [no score]
  A5 2026-12-25: hypothesis "the k22 prefix plus a direction sweep with SQUARE pokes reaches the hub and can
  open the save browser somewhere" -> run s5 (k22 prefix + SRIGHT/SUP/SLEFT/SDOWN sweeps 17400-25800 with
  SQUARE every 600 frames; dumps 16400-25880 step 40; /tmp/run_s5.log ended on its timeout) -> the prefix ends
  NOT in the hub: from f16400 to the end of the run the screen is Allocate Abilities with "Points remaining 20"
  and the modal "Allocation Incomplete - You must allocate all points before continuing" (tiles 16400-21200
  viewed, /tmp/s5_m_all.png; f16400/17200/19600 individually viewed). The sweep contains no CROSS, so the modal
  is never dismissed and every tap lands on it: no hub, no save browser, no MC writes (mc_s3 still icons only).
  Statics while it ran: the pause table at 0x37f1a0 is read-only (savegame dispatch 0x17f074 dead in retail),
  mcHeartBeatRun's MC_SaveCheckPoint branch is unreachable, GTEXT 0x496ac: "Allocate your bonus ... points now
  using the left digital pad. Press %c when finished." with X = Accept on screen. Next: s6 spends the 20 points
  (UP/RIGHT pairs, either dpad semantics) then CROSS to finish, then walks and pokes. [no score]
  A6 2026-12-25: hypothesis "the documented RIGHT x20 + CROSS allocation clears the hub for a poke sweep" -> run s6b
  (k22 prefix cut before R3@17160, then RIGHT x20 @80 spacing, CROSS@19400/20600/21800, SRIGHT walk 22400-24200,
  SQUARE pokes 22600-25000, CROSS@25600; dumps 17400-25880 step 40 = 213 frames; /tmp/run_s6b.log EXIT=124) ->
  this run's creation left NO unallocated points (the allocation modal is run-dependent, s5 vs s6b), so f19000 was
  already play mode in the hub with the "Talk to Wood Elf Guard" prompt (/tmp/s6b_f19000.png viewed). But the
  wizard never left the spawn cluster: tiles 17400-24000 show the same position for 20 digital RIGHT presses and
  23 held SRIGHT taps alike (/tmp/s6b_m_all.png viewed) - movement did not happen at all, so the poke sweep never
  covered new ground. SQUARE pokes opened the Leithkorlas dialogue (~23600: "You will need supplies and weapons
  for the coming battle. Visit our shopkeeper, Nenmar...") which stayed modal to the end. No save browser, zero
  sceMc activity in the log (grep = 0), /tmp/mc_s3 unchanged (icons only). So hub coverage is still untested and
  the walk-input question (item 15 territory) now blocks item 13. Next A7: separate RIGHT-hold vs SRIGHT-hold vs
  SLEFT-hold segments to learn which input walks, poking once in whatever ground moves. [no score]
  A7 2026-12-25: hypothesis "separate RIGHT-hold vs SRIGHT-hold vs SLEFT-hold segments learn which input walks" -> run s7
  (k22 prefix ke[:57] ends 17040:SLEFT; digital RIGHT x25 @80 from 17400; SRIGHT x25 @80 from 19800; SLEFT x25
  @80 from 22200; SQUARE@24600/25200/25800; dumps 17400-26320 step 40 = 213 frames; /tmp/run_s7.log EXIT=124) ->
  no locomotion in any segment: every figure keeps its relative offset to the torches/banner across the whole
  window (/tmp/s7_m_all.png viewed; full-res 17400/18200/19200/20600/21000/24200 viewed) - SRIGHT/SLEFT only pan
  and restore the camera view, the wizard never moves relative to the NPCs. New UI: a radial slot wheel (~9 beige
  slots, green petal cursor, /tmp/s7_v018200.png viewed) opens under held digital RIGHT ~17800-19400 and reappears
  at 22200; SQUARE@24600+ opens the Wood Elf Guard elevator line ("The elevator will take you down to Greater
  Faydark. Go now...", frame_025200.ppm). Zero sceMc lines, /tmp/mc_s3 unchanged. Cross-check with item 12: every
  run that walked (e1/e3/e7/e8/e9/e12) chained S* tokens at 40-frame spacing = continuous hold; s6b/s7 tapped them
  at 80 (40 on / 40 off). The override feeds SRIGHT/SLEFT to the LEFT stick and keeps the right stick centered
  (setPadOverrideState(~mask, lx, ly, 0x80, 0x80) in src/main_headless_render.cpp); RIGHT is dpad 0x0020. Next A8:
  continuous 40-chain SRIGHT 17400-22360 + SQUARE taps + SLEFT chain, no digital RIGHT. [no score]
  A8 2026-12-25: hypothesis "continuous 40-frame S* chains walk; the 80-frame taps in s6b/s7 were the difference" -> run s8
  (k22 prefix ke[:57]; SRIGHT chain 17400-22360 @40; SQUARE@22800/23200/23600; SLEFT chain 24000-25800 @40;
  dumps 17400-26320 step 40 = 217 frames; /tmp/run_s8.log EXIT=124) -> WALKING WORKS: the wizard leaves the spawn
  cluster eastward on the SRIGHT chain (prompt bar lapses by ~18600; /tmp/s8_v018920.png viewed: lone figure
  center-frame, guard group left behind), stands at the east rim near a torch 19800-24200 (the three SQUARE taps
  open nothing there), and the SLEFT chain brings the view back to the spawn cluster by 25400 (/tmp/s8_m_all.png
  viewed). No savepoint prompt or browser anywhere in the window; zero sceMc lines; /tmp/mc_s3 unchanged.
  Spacing hypothesis confirmed: the same tokens at 80 spacing move nothing (s6b/s7), at 40-chain spacing they
  move the wizard. Next A9: e7-style loop with periodic SQUARE taps to hunt a savepoint prompt. [no score]
  A9 2026-12-25: hypothesis "the E-S-W loop with periodic SQUARE taps passes a savepoint and pokes open its browser" -> run s9
  (prefix + SRIGHT chain 17400-19560 + SQUARE@19800/20200 + SDOWN chain 20600-22360 + SQUARE@22600/23000 +
  SLEFT chain 23400-25160 + SQUARE@25400/25800; dumps 17400-26320 step 40 = 217 frames; /tmp/run_s9.log
  EXIT=124) -> the wizard walks the east rim, the south rim and back to spawn (/tmp/s9_m_all.png viewed); the six
  SQUARE taps open nothing (no prompt bar after ~18200, no dialogue, no browser); zero sceMc lines; /tmp/mc_s3
  unchanged. The on-foot octagon loop is now covered three times (e7, s8, s9) with no savepoint prompt anywhere:
  if a Kelethin savepoint exists it is off-loop (the upper walkway/bridges e1 saw, or the west lift pad).
  Next A10: SUP chain north to the upper walkway + pokes, then SRIGHT along the north rim. [no score]
  A10 2026-12-25: hypothesis "the SUP north route to the king cluster passes a savepoint" -> run s10 (prefix +
  SUP chain 17400-19960 + SQUARE@20200/20600 + SRIGHT chain 21000-23160 + SQUARE@23400/23800; dumps 17400-26320
  step 40 = 215 frames; /tmp/run_s10.log EXIT=124) -> the SUP chain walks north: the prompt flips to "Talk to
  Leithkorias" at ~17800 and again at ~21800 (/tmp/s10_m_all.png viewed); the two early SQUARE taps land outside
  the prompt window and open nothing; the SRIGHT chain then walks the wizard east along the north rim to a torch
  at the NE edge. No savepoint prompt, no browser, zero sceMc lines, /tmp/mc_s3 unchanged. On-foot coverage now:
  E rim, S rim, W return, N king cluster, NE rim - all with pokes, none with a save interaction. Also checked
  offline: the MC stub CAN persist (sceMcWrite fwrite's to the opened host file, MemoryCard.cpp:1290), so a
  triggered save would land in --mc-root; and KELETHIN.GOB holds "Savepoint" exactly once (template type name,
  no instance coords) - instance decoding stays parked. Next A11: from the E rim, tap one frame each of
  CROSS/CIRCLE/TRIANGLE/L1/R1/UP/DOWN to identify the jump or climb input, then try crossing to the bridges /
  upper walkway e1 saw. [no score]
  A11 2026-12-25: hypothesis "one of CROSS/CIRCLE/TRIANGLE/L1/R1/UP/DOWN is the jump or climb input that reaches
  the bridges / upper walkway" -> run s11 (prefix + SRIGHT chain 17400-20360 to the E rim + one 40-frame tap each:
  CROSS@20800 CIRCLE@21200 TRIANGLE@21600 L1@22000 R1@22400 UP@22800 DOWN@23200 + SRIGHT chain 23600-25160;
  dumps 17400-26320 step 40 = 216 frames; /tmp/run_s11.log EXIT=124) -> no jump or ledge crossing from any tap:
  the wizard stays at the E rim torch for the whole run (/tmp/s11_m_all.png viewed; CROSS shows only an attack
  slash at ~21400). One of L1/R1/UP/DOWN opens the radial slot wheel (visible 23000-23400, closed by 23800) -
  same wheel family as s7's RIGHT-hold opening; binding ambiguous within this burst. No save prompt, zero sceMc
  lines, /tmp/mc_s3 unchanged. The jump-via-button route to the bridges is dead; the lift PushTrigger (e12 lead)
  remains untested. Next A12: SUP north + SLEFT along the north rim toward the NW / lift pad, with pokes.
  [no score]
  A12 2026-12-25: hypothesis "the north rim west sweep reaches the lift pad / a savepoint" -> run s12 (prefix +
  SUP chain 17400-18760 + SLEFT chain 19200-22360 + SQUARE@22800/23200; dumps 17400-26320 step 40 = 217 frames;
  /tmp/run_s12.log EXIT=124) -> the SUP chain reaches the king cluster (prompt flips to "Talk to Leithkorias"
  ~17800-18200) but the SLEFT chain does NOT walk: every tile 19800-25800 shows the same north-cluster framing
  (/tmp/s12_m_all.png viewed) - the wizard is pinned by the cluster/banner colliders from this side; the two pokes
  open nothing (no prompt bar after ~18200). Zero sceMc lines, /tmp/mc_s3 unchanged. On-foot coverage now
  exhausted on the octagon: E rim, S rim, W return, N cluster, NE rim, N-rim-west (blocked). Untested remain:
  the SW / west lift-pad route and riding a PushTrigger pad. Next A13: SDOWN south rim + SLEFT along it toward
  the SW corner, with pokes. [no score]
  A13 2026-12-25: hypothesis "the SW corner past the south rim holds the lift pad or a savepoint" -> run s13
  (prefix + SDOWN chain 17400-19960 + SLEFT chain 20400-23560 + SQUARE@24000/24400; dumps 17400-26320 step 40 =
  216 frames; /tmp/run_s13.log EXIT=124) -> the SDOWN chain walks south and the SLEFT chain west (rows 1-3 of
  /tmp/s13_m_all.png differ), but the wizard is pinned again by ~22200: rows 3-4 are one static framing with a
  bright wedge-shaped pad-like object at the SW rim (/tmp/s13_v023800.png viewed); no prompt bar after ~18200,
  the two SQUARE pokes open nothing; zero sceMc lines, /tmp/mc_s3 unchanged (icons only). The wedge is the last
  untested interactable-looking object in Kelethin; it was never stepped on (pin point is NW of it). Next A14:
  SDOWN + SLEFT + a second SDOWN chain to stand on the wedge, poking SQUARE and CROSS. [no score]
  A14 2026-12-25: hypothesis "standing on the SW wedge pad opens it" -> run s14 (prefix + SDOWN chain
  17400-18760 + SLEFT chain 19200-21160 + SDOWN chain 21600-23960 + SQUARE@24200/24600 + CROSS@25000 +
  SQUARE@25400; dumps 17400-26320 step 40 = 213 frames; /tmp/run_s14.log EXIT=124) -> the wizard walks south and
  west but is pinned again by ~22200, NW of the wedge (rows 3-4 one static framing, /tmp/s14_m_all.png viewed);
  the four pokes (SQUARE x3 + CROSS) open nothing; zero sceMc lines; /tmp/mc_s3 unchanged. The SW wedge is
  unreachable on foot from every side tried (N via s13 pin, W/NW via s14 pin). Next A15 (last before the plateau
  write): sweep west along the south rim toward the west green ring pad e11 saw and stand on it - the PushTrigger
  ride test, which is also the only untested route to a zone transition (startNewWorld -> MC_SaveLevelEntities).
  [no score]
  A15 2026-12-25: hypothesis "the south-rim west sweep reaches the west green ring pad and standing on it fires
  the lift PushTrigger" -> run s15 (prefix + SLEFT 16480-17040 + SDOWN chain 17400-19160 + SLEFT chain
  19600-~22000; dumps 17400-26400 step 40 = 212 frames; timeout 950 EXIT=124; --mc-root /tmp/mc_s3) -> the SDOWN
  chain walks south and the SLEFT chain west but the wizard is pinned again by ~f22000 (MAD pairs: 11.6-16.0 until
  22000, then 1.7-3.5 static; /tmp/s15_m_all.png + /tmp/s15_v_zoom.png viewed) - same SW pin point as s13/s14,
  the wedge and the green ring pad never stepped on; no prompt bar after ~17400, no zone change (still 5 `to
  level` lines), zero sceMc lines, /tmp/mc_s3 unchanged. 15th attempt: plateau cap reached; item closed PARTIAL
  below. [no score]
  PARTIAL (2026-12-25, rule 3c after 15 attempts, none kept). Answered: the pause menu is mapped (six entries;
  no Save Game entry on either an empty or an initialized card - A4, and the menu_savegame dispatch branch
  0x17f074->MC_SaveGameBrowser is dead in retail per A5 statics); the full Load Game flow works on our build
  (Accessing -> corruption box -> init -> "No save data present", A2/A3) and the MC stub persists writes to a
  --mc-root host dir; walking is left-stick S* chains at 40-frame spacing (A8), digital-RIGHT-hold opens a radial
  slot wheel (A7); on-foot hub coverage exhausted (E/S/W/N rims, NE, N-west pinned s12, SW wedge pinned s13/
  s14/s15) with SQUARE/CROSS pokes everywhere - no savepoint prompt, no browser, no zone change, and zero guest
  sceMc traffic outside the boot MC-init. Missing: the gate itself - no save created and none loaded, and the
  default short-load pad script does not exist yet because there is no save to load.
  PROVISIONAL: retail saves happen at Savepoint pokes (msg_poke__9Savepointi 0x21c360) or amxSaveGame
  (0x13c040), not from the pause menu; KELETHIN.GOB holds a "Savepoint" template with no instance coords, so the
  savepoint's location is undecoded - likely an unreachable spot (upper walkway/bridges, the lift area past the
  SW pin) or quest-gated behind the Vanquish Goblins all-clear. Evidence: A5/A10 statics (heartbeat autosave
  unreachable, pause branch dead), s1-s15 run logs (no savepoint interaction anywhere reachable).
  NEXT LEAD: decode where the Savepoint template instance actually sits - grep the other hub/level GOBs (and
  faydark) for placed Savepoint instances with coords, or instrument msg_poke__9Savepointi to log calls; if a
  savepoint is quest-gated, item 12's offer-node hunt must run first. Alternatively reach faydark1 by the lift
  (item 16 territory) and look for its savepoints there. Plateau-closed: no more item-13 runs this session
  unless the owner REOPENs it.
- [ ] **14. Textures right in Kelethin.** The platforms show smeared streaks where PCSX2 shows planks. Leads:
  texture cache invalidation on VRAM writes and CLUT reload when dirty (`docs/ps2recomp-ports.md`), then sampling.
  **Purpose:** the biggest visible gap left.
  **Gate:** a frame at the spot of the owner's slot-1 or slot-3 `Screenshot.png`, scored against it (higher than
  before, two runs) and viewed: planks, not streaks.
  Attempt log (round 5 item 14; scored refs: /tmp/sst/slot1/Screenshot.png 640x480 resized to slot1_448.png, and
  docs/reference/pcsx2-charcreate-640x448.png; scorer refuses nothing but chance-correction clamps sub-chance to 0):
  A1 2026-12-25: baseline on run s15's play-mode frames (no new run needed) -> halogen-score frames_s15 --ref
  slot1_448 display 17400-18200: median 0.0000 p90 0.0000; full window 17400-25840 median 0.0000 p90 0.0188 max
  0.1057, recall ~0 (coverage 0.998): the owner's screenshots are a close top-down of the octagon while our
  play-mode camera is farther/tilted, so edge agreement has no overlap to reward - the score cannot isolate a
  texture fix until camera framing matches (parked). Same frames vs charcreate ref: 0.1420/0.1602. Viewed
  /tmp/s15_f17400.png full-res and /tmp/s15_vs_slot1_crop.png (ours bottom, PCSX2 top): the floor DOES carry
  fine plank striping in some diamond cells, but large flat grey/cream triangles cover other cells (textureless
  fills), some panels show wrong-scale vertical banding, and the last ~8 display rows are red/green noise. So
  the visible bug is partly-missing texture application on some draws, not a uniformly smeared floor. Baseline
  recorded: slot1-ref median 0.0000 [score 0.0000 vs slot1_448].
  Note: `docs/ps2recomp-ports.md` lead (6) is likely stale for this tree - gs_cpu_backend.cpp already has a
  texture page cache with pending-write invalidation and CLUT generations; the flat-fill hypothesis points at
  draws that never reach the textured path or sample blank pages, to be separated by a paraLLEl replay of a
  play-mode GS dump (item 4 showed paraLLEl renders our stream faithfully for charcreate). [tmp] r5s14 makes the
  HALOGEN_GSDUMP window env-configurable (HALOGEN_GSDUMP_F0/F1, defaults unchanged); run a2 captures f16400-17450.
  A2 2026-12-25: hypothesis "the CPU rasterizer mishandles some texture state" -> test: run a2 (s15 prefix +
  HALOGEN_GSDUMP=/tmp/kelethin_a2.gs f16400-17450, 662 MB, /tmp/run_a2_gs.log EXIT=124) + `winbridge replay`
  (replay-20261225-072104-332, rc=0, 50 s, 1050 PNGs in /tmp/rb_a2) -> paraLLEl reproduces our frame exactly:
  MAD 6.55 vs frames_a2 f17400, same flat grey-green triangles, same prompt/HUD; the flat-fill pattern is
  identical at every stamp f16500-17449 (/tmp/a2_time_montage.png viewed) - deterministic, not streaming. Item
  4's verdict extends to play mode: BOTH renderers agree, so the divergence from PCSX2 is in the stream itself
  (VRAM contents or VU1-generated vertex/UV data), not in gs_cpu_backend sampling. The dump prefix carries no
  VRAM, so the next probe is per-draw state at runtime: [tmp] r5s14 env-gated logger in DrawPrimitiveRows
  (HALOGEN_R5S14_RECT + HALOGEN_R5S14_TRI, cap 800). Probe iterations: first rect in display px hit nothing -
  GSVertex coords carry XYOFFSET in 1/16-px units (charcreate probe r5s14c: UI sprites start at exactly
  (1408,1824)=(22528/16,29184/16), all type=6, cap burned by UI); rect in offset-inclusive raw coords also hit
  nothing in play mode (r5s14d, 0 hits through kelethin). r5s14e: unbounded tri-only rect to map the world
  triangle coordinate space in play mode. [no score]
  A3 2026-12-25: hypothesis "flat grey fills are untextured draws (tme=0) or degenerate UVs" -> test:
  run r5s14_play (s15 pad prefix, TRI=1, MINF=16500, full-rect; [tmp] probe now writes one record per
  line atomically to HALOGEN_R5S14_OUT after stderr interleaving shredded the first run; hits froze at
  the 4M-record probe cap, frames 16500-~16584) -> on the subset (frames 16500-16508, 426,425 records):
  every world draw is tme=1 with wide varying UV ranges per cluster; zero degenerate UVs. But the
  largest-bbox-area draws (tbp0=14486/14101, 14 of the top 15) carry uniform rgb=128,128,128,0 vertex
  colors - grey-vertex fraction is 0.77 among the largest 5% of draws by area vs 0.16 overall; there is
  also a constant-UV cluster tbp0=13888 (uv=(416,416), 960 draws). Both hypotheses ruled out with
  evidence: the big flat surfaces ARE textured draws carrying mid-grey vertex colors, so the question
  splits into "is that grey what the game's VU1 output intends" vs "is the texture VRAM at those tbp0s
  blank or wrong". [no score]
  A4 2026-12-25: hypothesis "the flat fills sample blank or wrong VRAM pages" -> test: run r5s14_a4
  (s15 prefix; --dump-frames 17395-17410; one-shot 4 MiB VRAM snapshot at f17400 via new [tmp]
  HALOGEN_R5S14_VRAMF; probe MINF=17395 tri+fbp0, records now carry ofx/ofy; PSM fields still print as
  raw chars) -> result: the displayed page is STATIC across 17395-17410 (0 changed px), so it was
  rendered before the window and held; fbp==0 triangle draws in-window never intersect the flat olive
  diamond at disp (360,230)-(430,300) (pixel mean (68,62,44), std ~5), while the control rect over the
  right plank facet hits tbp0=14022 tfx=3 warm-vertex draws (that facet renders planks correctly) plus
  constant-uv=(416,416) cbp=0 dark-vertex quads (tbp0=13888/14560); ofx/ofy=(1408,1824) confirms
  display = raw - offset (and solves the r5s14c "UI sprite" mystery: those coords were the offset);
  f17400 VRAM pages for 14022/13888/13912/14560/13716/14486/14101/15318 are all structured, none blank
  (14560 = half 0x00/half 0x80 vertical stripes; 13888 and 13912 share page 434 at different block
  offsets), so "blank page" is ruled out; offline T8+CT32 palette decode of 14022 comes out rainbow,
  i.e. the offline CLUT assumption is wrong while the runtime samples it correctly (format archaeology
  parked). The diamond's painter lives outside the probe window: A5 re-probes unfiltered (all prim
  types, all FBP) from level entry f16400. [no score]
  A5 2026-12-25: hypothesis "the painter of the flat facets is in the level-entry burst" -> test: run
  r5s14_a5 (unfiltered, MINF=16400, cap 4M reached: log covers only frames 16400-16472) and r5s14_a5b
  (rect-limited RAW (1708,2004)-(1908,2184) = disp (300,180)-(500,360), MINF=16300; renderer reached
  f29137 but records stop at f16333) -> result: the platform region receives draws ONLY in a short entry
  burst and nothing intersects it afterwards (a5b); the held page is what the burst left. In a5b's burst
  the flat-triangle rect is hit by 13728 (constant uv=(416,416), tbw=2 tw=7 tcc=0 tfx=0, dark vtx, n=490,
  bbox disp (337,218)-(479,324)), 14112 (grey-128 vtx, varying uv, n=4675), 13716 tbw4/tbw16, 16100,
  15904, 13440; in a5's burst the constant-uv cluster is tbp0=13888 (frames 16416/16462 only, all vtx
  rgb=(24,24,24)). Contrast-stretched zoom of the flat facet (/tmp/a5_flat_zoom_ac.png viewed) shows a
  SMOOTH GRADIENT, not a uniform fill, so constant-dark-vertex quads alone cannot be the visible painter;
  with combiner MODULATE = (tex*vtx)>>7, vtx 24 caps output at 24 vs observed mean (68,62,44). Also: A4's
  "no draws intersect the diamond in-window" was INVALID - the a4 binary predated the ofx/ofy record
  fields and match2 skipped every record; corrected here. Next probe [tmp] r5s14 A6: HALOGEN_R5S14_SAMP
  logs the runtime's own per-vertex texel fetch (MakeTextureSampler+SampleTexture at draw time) for the
  candidate pages, to compute expected combiner output offline and match against observed pixels. [no score]
  A6 2026-12-25: hypothesis "one of the burst clusters paints the olive facet with its real texels" -> test:
  [tmp] probe now samples the runtime's own per-vertex fetch (MakeTextureSampler+SampleTexture) for
  HALOGEN_R5S14_SAMP pages; run r5s14_a6 (frames 16300-16345) -> result: 13728 texels are all (0,0,0,0)
  (black), 14112 texels dark teal with grey-128 vtx (out ~(28-32,39-45,39-46)), 13440 dark brown (out
  ~(24,15,9)), 13716 mostly dark with a warm (95,84,56) tail; 13888/14022 absent from this run's rect.
  No candidate reproduces the observed olive (68,62,44) gradient, so the visible painter is a cluster not
  sampled yet (15904/16100/14492/320/13876 remain). PSM fields fixed to print hex in the same build. [no score]
  A7 2026-12-25: hypothesis "tbp0=13716 paints the flat facet" -> test: run r5s14_a7 with
  HALOGEN_R5S14_SKIP=13716 (new [tmp] causal suppression knob) + dump 16350-16372, vs baseline run r5s14_a8
  (no skip, same range) -> result: facet mean abs diff (2.0,1.8,1.2) and side-by-side crops identical
  (/tmp/a7_vs_a8_16372.png viewed); skipping 13716 changes nothing at the facet - ruled out. The burst-end
  frames are mid-fade (dark) with planks already on the bottom-right facet; the held bright olive state at
  f17400 is a later render state. [no score]
- [ ] **15. Pad behaviour matches PCSX2.** Item 10 saw the D-pad do nothing and dialogue open only with `R3` then
  `SQUARE`. Check analog/digital mode, D-pad mapping and pressure-sensitive buttons against the game's pad reads.
  **Purpose:** players will press what they press on a real PS2.
    Note (2026-12-25, from item 13 runs s7/s8): held digital RIGHT in play mode opens a radial slot-wheel UI and
  does NOT walk (/tmp/s7_v018200.png); left-stick S* tokens chained at 40-frame spacing walk (run s8), the same
  tokens tapped at 80-frame spacing do not. The gate's "D-pad walks" premise may need revisiting against PCSX2.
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
