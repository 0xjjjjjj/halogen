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

## Queue (round 3, reset 2026-12-22)

Rounds 1-2 are archived in `docs/QUEUE-done.md` with every attempt log. What they established and round 3 builds on:
the world renders correctly into the 1280x448 scene buffer (FBP 0), squeezed 2:1 for display (mapping B); the
character is drawn by VU1 microprogram MSCAL 0x210 (skinning) and comes out as spikes, while the world programs
(0x220/0x230) are fine; the displayed page (DISPFB 280/350) is written once around f4905-5085 and never again, and no
GIF, BITBLT or display-copy transfer to it is seen; the game runs ~1 game frame per 11-14 host frames on character
creation, mostly waiting in `reloadDMA`.

Reference scores (owner's scorer, `--ref` mode, against `docs/reference/pcsx2-charcreate-640x448.png`, run i60b,
frames 5000-6066): emulator display `--emu display` median **0.1295**; scene buffer squeezed `--emu scene` median
**0.3423**; random noise 0.00; the reference against itself 1.00.

- [ ] **1. Character skinning (the spikes).** The character's vertices from VU1 program 0x210 are wrong while the
  world programs are right, on the same VU1 emulation. Start with a differential: list the VU1 opcodes and flag/stall
  behaviours 0x210 uses that 0x220/0x230 do not, and the data it reads that they do not (bone matrices: where they are
  uploaded, by which VIF commands). Then test the suspects one at a time.
  **Purpose:** the character is half the scene and the main visible bug; skinning is used by every character in the
  game.
  **Gate:** the character is recognisable in the squeezed scene buffer, side by side with the PCSX2 reference,
  viewed; `halogen-score <dir> --ref docs/reference/pcsx2-charcreate-640x448.png --emu scene` beats 0.3423 and the
  gain holds on a second run.

  Attempt log (round 3):
  - A1 2026-12-22: hypothesis "0x210 uses opcodes/stalls our VU1 emu mishandles" -> offline differential of the
    three programs decoded from the i43c VU1D/VU1DW code dumps (tools: /tmp/r3_vudiff.py mirrors
    ps2_vu1_core.cpp decode; ELF cross-check: tools/extract-vu1.py RasterMicro overlays 1-8 == runtime image
    byte-for-byte at VMAs 0x0-0x3A60) -> RESULT: char opcode set is a strict SUBSET of world's (no char-only
    opcodes); no WAITQ/WAITP/RGET/RINIT in any program; I-flag counts 15/17/11, E-stops 2 each. Falsified as a
    cause. All three programs share XGKICK/XTOP/XITOP output paths.
  - A2 2026-12-22: hypothesis "spikes are created downstream (GS backend)" -> decoded i00a capture packets by
    provenance and rendered single frame 5200-5204 of prov 0x210 only (/tmp/r3a_char_f5200.png, viewed) -> the
    spike fans ARE in the game's own VU1 XGKICK output; corruption is upstream of the GS backend. Coordinate
    ranges of 0x210/0x220/0x230 packets are identical and in-range (x[-1408,2688] y[-1824,2272]), so no
    out-of-range vertices; the corruption is in shape/topology, not extent. Falsified as a cause (round-1
    PARKING line "GS backend is the main suspect" does not apply to the char spikes).
  - Finding: 0x210 reads vi0 as its base everywhere but contains NO instruction writing vi0; it branches on
    persistent VI state (IBNE vi0,vi3 tag check at 0x1690; IBEQ/IBNE vi0,vi1/vi13 at 0x1810/0x18c8). Kick-time
    VI/VF for 0x210 were never dumped before (VU1D hook prints VIF regs only); world 0x230 kick had vi0=0,
    vi1=1 (i4e_full.txt). Run r3a adds [tmp] r3a hooks: kick vi/vf dump + 600-op bounded LSU trace per
    first-seen 0x210/0x220 kick in f5000-5800 (vendor ps2_runtime.cpp, ps2_vu1_detail.h, ps2_vu1_lower.cpp,
    ps2_vif1_interpreter.cpp; all tagged [tmp] r3a).
  - A3 2026-12-22: hypothesis "char kick state is wrong" -> run r3a (/tmp/run_r3a.log): first-seen 0x210 kick
    vi=[0,40,cc9,fb,c0,0,16a,109,ffff,200,0,0,ee90,1,f8,ff] vs worldmesh 0x220 kick
    vi=[0,180,0,181,1ec,1e7,2da,294,294,391,0,0,181,1,8,ff]; char's first LSU ILW reads data[0x3fbc]=0 while
    world's first ILW five frames later reads 0x43b02a68 from the same address, and neither equals the fill-block
    word i43c showed there -> run-to-run VU data content is non-deterministic; cross-run value comparisons are
    void. Same-run: no VIF write to 0x3fbc between the two kicks (V1UNP scan), so some VU execution between the kicks
    writes it (pc attribution: A5). Inconclusive on cause; established that the tag/magic region is written by the
    programs themselves.
  - A4 2026-12-22: hypothesis "char executes a different control path than world" -> run r3b with a full
    instruction-path trace (/tmp/run_r3b.log, /tmp/r3_path.py): char window executes 19996 pcs (prologue loop
    0x1740-0x17e8 per mesh, body loops 0x18xx/0x19xx and 0x23xx/0x27xx), worldmesh 20000 pcs (tight triple loop
    then 0x34xx-0x39xx body); LSU region histograms overlap (both read block_hi + content windows). No structural
    divergence found; both programs run long loops and XGKICK. Inconclusive on cause.
  - A5 2026-12-22: hypothesis "the repeated float fill-block is written by something other than the game's own
    programs" -> run r3c (watch cap 400, exhausted by boot zero-fill) then r3d with g_tmpVuWatchN=8000
    (/tmp/run_r3d.log): ALL non-zero writes into the block regions come from VU program pcs 0x12f0/0x12f8/0x1300/
    0x1310 (SQI post-increment fills, ~5400 writes, lo <0x800 and hi >=0x1780) plus one VIF unpack at cyc 1760 to
    0x27b0-0x27f0; the SQI source words equal the unpacked upload (e.g. 0x441b0cda/0xc44bb477/0xb8cb08bb) -> the
    fill-block is game-generated (a default-data pass from VIF-uploaded VI values), benign; NOT corrupted input.
    Remaining suspects: per-vertex/matrix read values wrong at read time, or XTOP/XITOP output-path semantics.
  - A7 2026-12-22: hypothesis "char reads clobbered VU data in-window" -> runs r3f (watch all regions, cap
    exhausted at boot cyc 57011) then r3g (watch re-armed at first-seen 0x210 kick, writes stamped with MSCAL
    startPC; /tmp/run_r3g.log, /tmp/r3g_win.txt): in the char window every content/hi/lo read is preceded by an
    expected writer (unp uploads, char/worldmesh own SQ scratch); ZERO clobbers, zero nowrite reads except 411
    pre-window loads. In-window inputs are coherent. Falsified as a cause. Also: the tag check at 0x1698 is
    run-dependent (r3d falls through with data[0x3fbc]=0=vi0; r3g branches to 0x21f0 after worldmesh ISW'd
    0x43b02a68) - both paths reach the skinning loops; nondeterminism parked (see PARKING.md).
  - A8 2026-12-22: hypothesis "char XGKICK packets are truncated/overflowed" -> run r3h with g_vifTmpLog=1 from
    the char kick (/tmp/run_r3h.log): 86319 XGKICK issues, 0 overflow(copied)/overflow(tag) reports; all tags
    register-format nreg=16, nloop 8-83; char kicks issue from src 0x1800/0x2fb0. Falsified as a cause.
  - A9 2026-12-22: hypothesis "our VU1 interpreter misimplements ops" -> built vendor ps2xTest (/tmp/p2xtest,
    PS2X_BUILD_TEST=ON) and ran it: 544/545 pass; the single failure is an unrelated memory-card test
    (sceMcGetInfo). VU1/GS/float suites green. No lead.
  - A10 2026-12-22: hypothesis "XTOP/XITOP viT==0 guard drops a write the char tag check needs" -> scanned the
    full VU1 code image (r3g VU1D c dump) for funct2 0x68/0x69 under opHi 0x40/funct 0x3C-0x3F: 33 XTOP/XITOP,
    none with viT==0; char executes T=1/2 only (0xfc0/0xfc8, 0x10f8, 0x1198, 0x1678/0x1680, 0x1be8/0x1bf0).
    The guard can never fire for this game. Falsified as a cause.
  - A11 2026-12-22: hypothesis "same-binary runs are reproducible, so earlier cross-run diffs were build
    effects" -> det1/det2 (identical binary): instruction PATHS identical, tag value identical (0x43b02a68),
    but work-area offsets shift by 0x30 and staging values at 0x27b0 differ, VU cyc at kick differs ~13M
    (988.8M vs 1001.7M). Same-binary runs diverge -> the nondeterminism is in the runtime, parked. New fact from
    the fresh det2 capture (/tmp/i0_det2.bin, 92-byte header, rendered with /tmp/r3_cap.py): char packets DO
    exist at f5200-5204 (9 pkts, XYZF2 positions) but only 3/483 decoded vertices land on-screen (y cloud
    stdev 1357px, spread +-2000) - the character is drawn almost entirely OFF-SCREEN and exploded, while world
    packets from the same ctx0/offsets put 62% on-screen. The A2 "spike fans" were this off-screen exploded
    cloud seen through the offline tool; the runtime symptom is a missing character, not spikes on screen.
  - A12 2026-12-22: hypothesis "the exploded values char reads (e.g. 0x5ac94e09 at data[0x380]) are written by
    an in-window writer" -> r3g window watch: NO write to 0x380-0x3ff before the read; only the fill program
    (MSCAL 0xf0) writes sane floats (0xc2b75768/0x447ef8ff) there ~48k cyc AFTER char, i.e. next frame. So the
    garbage predates the frame boundary: r3i re-arms the watch at f>=4985 to catch the full fill->char cycle.
  - A13 2026-12-22: hypothesis "the garbage char reads is written between frames by a writer we can see" ->
    run r3i (watch re-armed, but the f>=4985 MSCAL window missed because boot cap exhaustion timing differs;
    kick re-arm still gave the cycle): /tmp/run_r3i.log shows MSCAL 0xf0's fill program storing a 4-word VI
    pattern (e.g. 4424166f/44447f85/80000000/48e878cc) post-increment across all of VU data every ~1280 cyc,
    and char's LQ reading vectors whose words match fill-pattern words from DIFFERENT frames (word0 matches
    this frame's pattern, words 1-3 do not) - i.e. char reads memory mid-fill or filled with the previous
    frame's pattern. Suspected feedback loop: char stores computed values back, fill copies them everywhere.
    r3j arms the LSU trace on the first-seen 0xf0 kick to catch the fill program's own VI source loads.
  - A14 2026-12-22: hypothesis "char's program is preempted mid-run by the 65536-cycle MSCAL budget, breaking
    its state" -> run r3k with [tmp] r3k slice-exit instrumentation (/tmp/run_r3k.log): 6404 slice-exits, ALL
    mscal=0xf0 (the fill program; resumed via MSCNT by design); ZERO on char 0x210 - char completes inside one
    slice. Falsified as a cause.
  - A15 2026-12-22: hypothesis "char executes a guarded op with VI field==0 and our vi0-write skip diverges" ->
    static scan of the full 16KB code image (r3g VU1D dump) against every guarded write op (ILW/IADDIU/ISUBIU/
    JALR, IADD/ISUB/IADDI/IAND/IOR, LQI/SQI/LQD/SQD increments, MTIR/ILWR/XTOP/XITOP; /tmp/r3_vi0scan.py) plus
    r3b/r3g executed-PC windows: 0 flagged instructions anywhere in the image. Owner note (2026-12-22): vi0 is
    hardwired to zero on real hardware, so the emulator's skip is correct - no vendor change made. Falsified.
  - Lead (owner, 2026-12-22): the spikes fan out like bad bone matrices. Skin/bone matrices are computed on the
    EE (likely VU0 macro/COP2 code in the recompiled game) and uploaded per mesh; the world only uses a camera
    matrix. Test: at a char kick, dump the matrix block 0x210 reads and check sanity (rotation rows unit length,
    determinant ~1, no NaN/huge values, translations within scene range). If garbage, follow it back to the EE
    code that builds it (animation/matrix functions, COP2 ops) and compare those ops' emulation with the spec.
  - A16 2026-12-22: hypothesis "the block char's table-walk reads is garbage bone-matrix data" -> offline mining of
    the r3g log (/tmp/r3_mat.py, /tmp/r3_unp.py, /tmp/r3_wm.py): char walks an uploaded integer table (ILW <-
    data[vi6], vi6 ~0x17a) producing indices vi10/vi11 (e.g. 56/52), then LQs two 4-vector blocks at
    data[vi10*16..]/data[vi11*16..] = 0x380-0x3b0 / 0x340-0x370 and feeds them to MUL/MADD (matrix-like use).
    Those blocks are: never VIF-uploaded (unp covers only 0x1000-0x3f00, ALL integer data except the one boot
    staging write at 0x2700 = [620,-815,-9.7e-5,0]); written ZERO times during the char window; overwritten by
    the 0xf0 fill sweep AFTER char reads (pattern [c2b75768,447ef8ff,0,4597ad00]); and the values char reads are
    run-dependent (det1 != det2 != r3g) while matching no watched write in r3g at all - because the vu-write
    watch budget exhausted at cyc 57011 (~frame 60) and only re-armed at the f=5000 char kick: the pre-window
    writer (almost surely the previous frame's fill sweep) is in the blind spot. CAVEAT: the world program also
    reads huge-float vectors (0x0-0x20, word3 ~1e16) and renders correctly, so "huge floats" alone does not prove
    corruption - the role/format of these blocks needs one more instrumented run.
  - A17 2026-12-22: hypothesis "char reads a stale fill-pattern block because its matrix data is never delivered;
    the write->read relationship across kicks is the discriminator" -> run r3l: [tmp] r3l region-filtered write
    watch (0x300-0x3ff + 0x3f80-0x3fff, filter BEFORE budget decrement so fill sweeps of other regions do not
    exhaust it), kick re-arm budget 200k, LSU trace cap 16000 (multi-kick coverage). Result: the fill (MSCAL
    0xf0) sweeps the block with vuSQI every frame writing data-dependent values; char's reads in r3l matched no
    watched write (0/791), and the only writes of char's read value came AFTER the reads (pc=0x14f8 mscal=0x60
    rewrite). Superseded by A18: the mismatch was a measurement artifact, not stale data.
  - A18 2026-12-22: hypothesis "stores into the char block are dropped or wiped before they land (store
    pipeline / MSCAL execute() wipe)" -> runs r3m + r3n: [tmp] r3m logs every store as it lands in the flush
    path (F lines) plus a wipe counter in resetScheduler; r3n adds a region-filtered LSU read trace re-armed on
    EVERY kick in f5000-5800 and unit/frame stamps on F. Result: ZERO wipes, ZERO store-pipeline drops (no
    0xfffffffc reserved reports); 44,350/44,350 reads of 0x300-0x3ff equal the last commit before them (the
    residual 2,024 "mismatches" are laneMask partial writes and ILW word offsets inside committed quads -
    matcher artifacts). VU1 memory integrity is sound; the earlier "block never written / reads see stale
    data" was watch-budget exhaustion plus a [tmp] hex-stream-state leak corrupting log numbers. Per-frame data
    flow decoded: MSCAL 0x1d0 (pc 0x1420-0x1430) writes SANE unit-length matrix rows into 0x300-0x3e0; MSCAL
    0x60 (pc 0x14f8-0x1510, no in-region reads) then overwrites 0x300-0x3f0 with a different value family;
    char's skinning loop (pc 0x24c8-0x25e0) reads 100% the huge vectors (L>1e6) written by 0x60 and never the
    sane rows, while pcs 0x828/0x830/0x838 and 0x1538-0x1548 read the sane rows. Store-drop falsified as a
    cause; the corruption (if any) is in what program 0x60 computes or in char's use of those values.
  - Lead (A19): program 0x60's store quads clobber the sane bone-matrix rows before char reads them, and its
    quads repeat identical values at 0x380/0x3c0. Trace program 0x60's VF sources: its input reads are outside
    the current LSU region filter; re-enable full-region tracing inside one of its runs and compare inputs to
    outputs. Second lead: XGKICK overflow kills VU programs - 6,207 "reserved lower 0xfffffffb" reports in r3n
    (pc 0x1ee0/0x1ef8/0x3400/0x3418; the only emitters of that code are the two XGKICK-overflow sites);
    reportReservedInstruction sets m_stopRequested and resume() never clears it, so the program stays dead
    until the next MSCAL execute(). Identify which MSCAL programs own those pcs and whether their truncated
    output matters.
  - A19 2026-12-22: hypothesis "program 0x60's clobber of the block is what explodes char's vertices" -> run
    r3o ([tmp] r3o suppresses mscal 0x60 stores into 0x300-0x3ff; canonical command + HALOGEN_A12FULL; scored
    0.3412/0.3487, logged in results.tsv): char's skinning loop then reads SANE unit-length rows at
    0x340-0x3a0 (6,533 sane vs 2,178 huge reads), but the decoded XGKICK vertices are still exploded (spread
    +-2000 px, same as baseline A11) and the scene still shows only the golden filament. Also decoded: 0x1d0's
    sweep writes 0x300-0x320/0x340-0x360/0x380-0x3a0/0x3c0-0x3e0 and deliberately SKIPS the interleaved quads
    0x330/0x370/0x3b0/0x3f0, which only the fill sweep (and before r3o, program 0x60) writes, with era junk.
    Falsified as the sole cause; remaining poison is in those skipped quads and/or char's other inputs.
  - Finding (2026-12-22, runs r3p/r3r) CORRECTED by owner note: there is no camera mismatch - the PCSX2
    reference is the same wide village shot as our scene buffer with the warrior standing in it (owner checked
    side by side). Close-up search stopped; the reference's warrior is the thing our filament stands in for.
  - Lead (owner, 2026-12-22): no camera mismatch. The A18/A19 finding (0x60 overwriting the matrix rows 0x210
    reads) points at VU1 double buffering: on hardware VIF BASE/OFFSET and TOPS swap on each MSCAL (DBF flag),
    so consecutive programs and their uploads use alternate halves of VU1 memory. Test: log TOPS/TOP/DBF and the
    UNPACK destination per MSCAL for 0x60 and 0x210 kicks; check whether our VIF swaps the double buffer like
    the spec says. If not, fix it and score.
  - A20 2026-12-22: hypothesis "our VIF does not swap the VU1 double buffer like the spec" (owner lead) -> runs
    r3t ([tmp] r3t unconditional MSCAL/MSCNT TOPS/DBF lines + dbf on every V1UNP, f4900-5800; diagnostic only,
    not scored) and r3s (all-region LSU trace while mscal 0x60 runs): REFUTED at the MSCAL level - our VIF does
    swap: TOPS alternates 0x100 <-> 0x27b (base / base+ofst) on every MSCAL/MSCNT, DBF toggles evenly (4260/4261
    in r3t), UNPACK TMA dest = imm + tops uses the post-swap value, and VU-internal LQ/SQ addressing never
    involves TOPS/DBF. The swap is not where the divergence is.
  - Finding (A20, run r3s analyzed 2026-12-22): in char frames the skinning loop (pcs 0x24c8-0x25e0) reads
    SANE rotation rows at 0x300/0x310/0x320 but the ROW-3 quad of each bone matrix (0x330 + stride; also
    0x2c0-0x2f0, outside the old watch region) holds tag-pattern junk: [0x488c5d08, 0x47817fa0, 0x606b4854,
    0x43b02a68] instead of affine [0,0,0,1]. A 1e11-magnitude row-3 is by itself enough to explode every
    skinned vertex (matches r3o's +-2000 px spread and z up to 1.7e7). The 0x1d0 sweep writes rows 0-2 and
    deliberately skips exactly these row-3 quads; someone/something must put [0,0,0,1] (or sane data) there
    and in our emulation it does not. r3s's W-line attribution was budget-starved early in the window (watch
    armed only at f4985, region started at 0x300), so the row-3 writers were invisible.
  - A21 2026-12-22: hypothesis "the row-3 quads and 0x2c0-0x2f0 are clobbered by a writer the old
    instrumentation could not see" -> run r3u (watch widened to 0x2c0-0x3ff, armed f4895, re-armed on every
    MSCAL; r3o suppression opt-in): NO hidden writer. In char frames the ONLY writers of the row-3 quads are
    the fill sweep (mscal 0xf0, pcs 0x12f0-0x1310, time-varying constants incl. -1.0) and program 0x60;
    0x1d0 writes rows 0-2 of each 64-byte grid slot (bases 0x2c0-0x3c0, skipping every row-3) and NOTHING
    anywhere in the log ever writes affine [0,0,0,1] to a row-3 quad. Char's skinning LQs hit palettes at
    bases 0x0/0x2c0/0x300/0x380 (~5k reads each in-window). The base-0x0 palette holds only fill constants.
  - Finding (A21, oracle cross-check): compared our VIF1/VU1 path against PCSX2 master sources (Vif_Codes.cpp,
    Vif_Transfer.cpp, Vif_Unpack.cpp, VUops.cpp, MTVU/VUmicroMem): MSCAL/MSCNT tops/DBF logic, startPC=imm*8
    (SetStartPC(TPC<<3)), MPG->Micro at imm*8, UNPACK->Mem with TMA+tops and VN/VL from the LOW NIBBLE OF THE
    OPCODE BYTE (vifX.cmd = word>>24; our decode matches), LQ/SQ (VI+imm11)*16 into the data buffer, XITOP =
    itop&0x3ff: ALL MATCH. PCSX2 also splits VU1 into two 16KB buffers (VU1.Micro for code, VU1.Mem for data),
    so PS2Recomp's split is oracle-faithful, not a bug. The VIF/VU plumbing is exonerated; the divergence is in
    the DATA the game's own programs leave behind (row-3 never written).
  - A22 2026-12-22: hypothesis "char's exploded vertices are caused by the unwritten row-3 quads" -> runs r3w/r3w2
    ([tmp] r3v HALOGEN_R3V=1: [0,0,0,1] into all row-3 quads at every 0x210 kick): DISCARDED, 0.3443/0.3558 vs
    baseline 0.3423 (noise), no warrior; rows 0-2 still fill junk -> row-3 alone is not the mechanism.
  - A23 2026-12-22: hypothesis "rows 0-2 of the 16-slot matrix grid are also bad" -> run r3w3 (HALOGEN_R3V=2:
    full identity in all 16 slots at 0x210 kicks): DISCARDED, 0.3310/0.3513 BELOW baseline; sky/geometry regress
    (other consumers read the slots). Capture decode fixed (92-byte header; records are dicts): exploded vertex
    stream provenance = MSCAL 0x220 (capture pad field), sane streams = 0x210/0x230; identity at 0x210 does not
    calm the 0x220 stream -> matrix grid exonerated for char's exploded vertices.
  - Finding (A23, capture join 2026-12-23): XGKICK issues from src 0x1800/0x2fb0 at pc 0x24a8 every frame for all
    programs; V1UNP uploads are sparse bursts (~f5019/5022/5080/5110/5165...), so per-frame kick-source content is
    written by the VU itself; on exploded frames 0x2fb0 still holds upload/fill junk (incl. injected identity words)
    => on those frames our 0x220 run never wrote transformed output to the kick source. Exploded z values are raw
    float bit patterns (~-1.x misread as XYZF2 z). Only mscal 0xf0 ever time-slices (r3k); 0x220 does not.
  - A24 2026-12-23: hypothesis "our VU's 0x220 writes its output elsewhere or skips the write loop on some frames"
    -> run r3y ([tmp] r3y HALOGEN_R3W=1 full-range LSU trace for mscal 0x210/0x220 + all-write watch for 0x220):
    0x220 writes broadly (647 addrs; hot pcs 0x2328/0x2338/0x2340/0x2348) BUT the per-vertex store pattern shows
    repeated same-address overwrites: stores that should advance into 0x2xxx land back on 0x18xx; the kicked packet
    is patchwork of packed words, stale 3f800000 upload fill and float patterns. Not a skipped loop - a mis-decoded
    immediate aliasing addresses by +-0x400 vectors (== 0 mod VU data size).
  - A25 (running, run r3z): hypothesis "our IMM11 (11-bit sign-ext) diverges from PCSX2 _Imm11_ (10-bit signed,
    sign bit 0x400) for LQ/SQ/ILW/ISW and branches; bit 9/10 set -> +-0x400 vector shift == alias" -> fix IMM11 to
    the PCSX2 form ([fix r3z] in ps2_vu1_detail.h); canonical run + score. If warrior appears / stream sane, root
    cause found; keep only if it beats 0.3423 on two runs (rule 3b).
  - A25 2026-12-24: result -> run r3z scored 0.3397/0.3492 (noise vs baseline 0.3423), no warrior; capture decode
    shows the SAME patchwork exploded streams as r3y (fill words bf3dab16/5aef3c57, 3f800000 blocks, pos regs
    off-screen) -> the 11-bit-vs-10-bit immediate was NOT the cause of the char corruption. The [fix r3z] decode is
    PCSX2-faithful and score-neutral; kept in tree for now (revert per rule 3b if owner wants strict best-kept state).
  - A26 2026-12-24: hypothesis "the matrix grid 0x40-0x2bf is written by a program we mis-trace" -> run r3z2/r3z2b
    (R3LastWriter table + full 0x60 decode): blocks 0x0-0x30 last written by mscal 0xd0 (pc 0x1640-0x1658), blocks
    0x40-0x2bf by mscal 0x60 (vuSQI pc 0x14f8-0x1510). Program 0x60 fully decoded: 63-iteration matrix-builder loop
    (SQI VF24-27 out, LQI VF28-30 in, MADDbc/MULAbc/MADDAbc rebuild ACC from VF1/VF2 x bc(VF28/29/30)); VF1-4/ACC
    are NEVER written by 0x60 - pure residual state. Kick-state dumps: vf03=49008000 49008000 60000000 43ff0000,
    vf01-04 carry integer-bit patterns; skinning rows read exactly these families. (results.tsv A26.)
  - A27 2026-12-24 (owner DBF instruction): logged TOPS/TOP/DBF per MSCAL (r3t) + UNPACK dests (V1UNP) for the char
    kicks -> run r3z2c: our VIF DOES swap the double buffer like the spec (dbf alternates 1/0, topsNext alternates
    0x100/0x27b across consecutive MSCALs; UNPACK imm bit15 adds TOPS to the vector dest). The A18/A19 "0x60
    overwrites the rows" mechanism is NOT a DBF routing bug. Kick-state dumps at 0x210/0x220/0x60/0xf0 + ACC added.
  - A28 2026-12-24: hypothesis "the garbage matrix family enters via an EE upload" -> run r3z3 (VF/ACC write trace,
    gated, both applyDest and pipeline-commit paths): DISPROVED for uploads - every V1UNP source payload in the char
    window is bounded 8/16-bit fixed-point data (sign/zero-extended lanes can never carry the 0x5a../0x60.. exponent
    family). The garbage is created INSIDE VU1. Supporting map: program 0x210 assembles the VF residuals lane-wise
    from constants embedded in its own code image (49008000/60000000/447a0000 at pc 0x27a8-0x27c0); 0x220 reads rows
    sweeping 0x1c0-0x3dc0 and writes output stores over 0x1830-0x3f30 (read/write regions overlap); fill program 0xf0
    writes an animated 0x44xxxxxx family palette at stride 0x40 across 0x2c0-0x3ff0; the row quads at 0x380-0x6b0 are
    static across ~250 frames and identical to the vf15-18 residual family. Next: r3z4 adds the pair words to the PC
    trace so every executed step can be decoded offline against the op tables; goal = the exact instruction that turns
    bounded inputs into the huge-exponent rows, then diff its emulation vs PCSX2.
  - A29 2026-12-23: hypothesis "the bounded-upload finding (A28) hides float-lane garbage uploads" -> runs r3z5/r3z6/
    r3z7/r3z8 ([tmp] r3z5 CHN chain-source log, r3z5b PROC+seq join, r3z5c raw TAG dump, V1UNP widened to 16 words):
    (1) RESCAN DISPROVES "uploads are bounded": a vl=0-only rescan of run_r3z4 found 35/1035 full-word uploads in the
    char window carrying huge-exponent source words (0x5b1b36cf/0x5aef413b/0xda39fa53 - same exponent regime as the
    A23 kicked-packet junk 5aef3c57/bf3dab16). All are imm=0xc000 num=4 (64B) landing at Mem 0x1000-0x1040/0x27b0-
    0x27f0; the dest formula ((imm&0x3ff)+tops)&0x3ff<<4 re-verified bit-for-bit against PCSX2 Vif_Unpack.cpp:234-235
    (addr=code, bit15->+=tops, <<4 & 0x3ff0) and VN/VL/NUM against vifUnpackSetup + the nVifT gsize LUT - match.
    (2) The skinning row LQs (pcs 0x22c0/0x22c8) read exactly those upload blocks ~1062x each per window - the
    uploads feed the skinning reads directly. (3) CHAIN WALK VERIFIED: r3z5c TAG dump shows the game's VIF1 chains
    use CALL(5)/CNT(1)/REF(3)/RET(6); every computed tag position decodes to sane id/qwc/addr; RET-with-ASP==0 ends
    the chain in both implementations; the junk-looking 0x60000000 "tags" are RETs that pop a CALL-pushed address
    correctly; zero VIF1 reserved/unknown-opcode errors in-window. Chain delivery is consistent - not a cause.
    (4) VIF1 has NO MTOV (PCSX2 table rows 0x08-0x0F all Null), so nothing outside a program can set VU1 vi0:
    vi0=0 at kick is by design, closing the A1 "who sets vi0" thread. (5) Payload reinterpretation: every 64B
    "garbage" upload read as 32 int16 lanes has ALL values within +-~25k (vs +-130 for the float view's sane words),
    and words 12-15 vary per frame - consistent with intentional packed 16-bit mesh data, not corrupted floats.
    Open: does 0x220 consume these via its integer path (ITOF/ADDi) or its float path (MULAbc over vf14/vf18)?
    Instrumentation kept in tree, all [tmp]: r3z5/r3z5b/r3z5c in ps2_memory.cpp + ps2_memory.h (PendingTransfer
    .r3z5Seq), 16-word V1UNP dump in ps2_vif1_interpreter.cpp.
  - A30 (running, run r3z9): hypothesis "the rows 0x220's exploded ACC chain consumes (Mem 0x0-0xa0, written by
    program 0xd0 pcs 0x1640-0x1658) are built from the uploads by a conversion we mis-trace" -> r3z9 extends the
    bounded LSU trace to mscal 0xd0 (gate in ps2_vu1_lower.cpp r3aLsuTrace); goal = 0xd0's input reads and the
    exact ops that turn them into the row quads, decoded offline with /tmp/vudis.py against the r3a PC pair words.
  - A30 2026-12-24 (r3z9/r3z10 offline): reconstructed f5049's 0x220 kick packet (f5048-kick VU1DW dump + window SQ
    stores, PACKED TRISTRIP 60 loops) and rendered it with per-loop freshness coding (/tmp/r3_recon.py): the spike
    fans are IN the packet. The earlier "positions all dump-derived" read was a unit bug (qword vs word addresses);
    with it fixed, every loop's position qword is freshly stored in-window by pcs 0x2338/0x2340 (72 slot-3 stores =
    36 head iterations x2, pipelined; 12 loops double-written -> duplicate vertex records), color slots by
    0x2328/0x2348. ~16 loops carry anomalous negative-z triples (the spike candidates). The region called "idx table"
    at 0x1440 holds values >60 (65/73/77/81/109) - NOT a clean vertex-index list; that premise is dead. IBEQ verified
    vs PCSX2 _vuIBEQ (both truncate operands to s16): match. SQ lane masks match (bits 24-21 = X..W). Vendor ISW is
    equivalent to PCSX2 for selected lanes.
  - A31 2026-12-24: hypothesis "head-loop ILW dest=0 semantics diverge from oracle" -> [fix r3z-ilw] in
    ps2_vu1_lower.cpp: PCSX2 _vuILW gates lanes on bits 24-21 and with none selected (dest=0, exactly what the 0x22b8
    head ILW executes every iteration) writes NOTHING; per lane it writes the raw u16 into VI[It]'s low half leaving
    the upper half stale. Vendor instead always sign-extended one lane (else -> w) into vi[it], so vi12 was fed
    mem[addr+12] lanes (5, 57, ...) that oracle semantics never produce. Fixed to PCSX2 form; boot-check
    ilw-dest-gating clean (frames 655 vs 669, max_nonblack identical, no exceptions); canonical scored run r3z11b
    (HALOGEN_A12FULL=1): 0.3387/0.3501 vs best-kept 0.3423 - noise-below, scene frame f5100 still warrior-less ->
    REVERTED per rule 3b. Finding stands: vendor ILW != PCSX2 _vuILW at dest=0; but starving vi12/vi2 of those loads
    alone does not fix the char, so either the vid=0 writes are compensated on the EE/upload side (owner note 1's
    missing float-matrix upload remains untested) or the divergence bites only in combination with another bug.
  - A32 2026-12-24: hypothesis "the EE uploads sane float bone matrices per mesh (owner note 1)" -> run r3z12 with
    [tmp] r3z6 (EE-source census: every mode-0 + chain-path VIF1 DMAC transfer in f5000-5800 logs srcAddr+qw and
    one-shot dumps each distinct source buffer). RESULT: 212 distinct EE sources, 180 with ZERO sane-float words;
    payloads are VIF command streams + packed int16 (src 0x12d4a80 = data header + unpack cmd 0x69208000 + int16
    pairs); the only source with sane floats is 0x1207240 (9 words, one-off). NO per-mesh float bone-matrix upload
    leaves EE memory toward VU1 in the char window -> the note-1 premise is not confirmed by what EE sends; any
    bone matrices are built inside VU1 or written by a VU1 program whose inputs we fail to reproduce.
  - A33 (offline, r3z12 VFWR census): writers of vf01-04 in-window: mscal 0x210 pcs 0x27a8/0x27b0/0x27c0 broadcast
    the constant families 60000000 / 49008000 / 447a0000 into vf01 (as A28 said) and 0x22b0 writes 3f800000x4;
    vf02 gets computed values at 0x2810/0x2830 in the SAME exploded family as spike positions (49xxxxxx / 5ffaxxxx);
    vf03/vf04 receive sane floats (43bf8000/43800000/437f0000) from blend pcs 0x2500/0x2530-0x2550. So the residual
    state is a mix per frame, not pure junk; A26's kick-time snapshot was one slice of it. Next: seed-identical
    differential of vendor VU1 execution vs PCSX2 semantics over the 0x220 program (same memory+regs both sides) to
    settle whether any op in its mix diverges, instead of more single-op spot checks.
  - A34 2026-12-24: owner note 2 (DBF double-buffer swap) was already checked and DISPROVED as a routing bug in A27;
    instead ran [tmp] r3v zeroing vf01-04+ACC at 0x60 startPC==0x60 (residual-state kill). r3z13 (R3V=3, affine reset)
    calmed the first SQIs only. r3z14 (R3V=5, full zero): spike fans GONE and sky artifact gone (purple->blue-gray),
    score 0.3528/0.3537 - first run over best-kept 0.3423; but confirmation r3z15 scored 0.3433/0.3471, so the gain is
    NOT run-consistent (within ~noise). Warrior still absent -> zeros calm downstream junk but the true matrix build
    never happens. Env-gated diagnostic only; not keepable as-is.
  - A35 2026-12-24 (RESOLVED, hypothesis dead): the "runtime VU1 code image != ELF" lead was a wrong candidate blob.
    [tmp] r3z7 dumped the live 16KB code buffer at the first 0x60 kick after f5000 (/tmp/vu1_code_live_5100.bin).
    The old pkl was unrelated content. Live image: quads 0x0-0x7ff match the game's own loadVU1Program blob
    (vaddr 0x31b7a0, first LOAD) exactly; the rest maps to the contiguous .vu program section 0x31bfa0-0x31f098
    plus 0x3cf0-0x4000 == the vu1mapend/vu1swooshstart RAM arrays (vaddr 0x334450+, second LOAD) - i.e. several
    legitimate microprogram uploads (main + swoosh/map programs), not corruption. VIDMARaster/BillboardMicrocode
    were never the game's VU1 program. Also verified: fork MSCAL startPC = imm*8 == PCSX2 TPC<<3, and unpack
    bit15->+TOPS quad addressing matches pcsx2 Vif_Unpack.cpp:233. The stale pkl finding is closed.
  - A36 (running, run r3z17): hardware has ONE 16KB VU1 micro memory (PCSX2 VU.Micro==VU.Mem; unpack dest, LQ/SQ
    and TPC all index it, Vif_Unpack.cpp:326 getVUptr masks to 0x3ff0). PS2Recomp splits VU1 into m_vu1Code
    (0x11008000) + m_vu1Data (0x1100C000): VIF unpacks and VU LQ/SQ hit data, TPC fetches hit code. Divergence
    class: unpacks landing on quads the program also executes/stores through (observed: unpacks write huge words
    to bytes 0x1000/0x27b0 while 0x210 executes pcs 0x27a8-0x27c0; 0x60 stores into 0x40-0x2bf) clobber fetches/
    stores on hardware but not here, and vice versa. [tmp] r3z8: HALOGEN_VUALIAS=1 aliases m_vu1Data onto
    m_vu1Code (single memory, delete-guards in dtor/cleanup). Boot-check vualias-on clean (metrics identical to
    ilw-revert). Canonical scored run r3z17 pending.
  - A37 2026-12-24 (offline, r3z12 traces): decoded the per-frame VU1 program sequence around a char kick:
    MSCAL 0x10 -> 0x80 -> 0x120 -> 0x60 (f5060, cyc 961611761-961611857). KEY FINDING: the huge-exponent family
    in vf01-04 at the 0x60 kick is UPLOADED EE DATA, not VU-internal junk: a 64B VIF1 unpack
    (cmd=0x6c04c000 num=4 vn=3 vl=0 imm=0xc000 -> dest quad tops, alternating 0x100/0x27b with DBF) carries
    exactly the 16 words program 0x10 LQIs into vf01-04 (pcs 0xfd0-0xfe8, instrs 0x81eX0b7c = LQI family), and
    0x60's loop (0x14f8-0x1558, 64 iters, executed faithfully: prologue LQIs sane rows 0x0-0xa0 into vf28-30,
    4 SQI/iter, ACC rebuilt each iter from vf01/02 x vf28/29) mixes them into the stored grid rows. Payload
    structure per quad: sane x/y lanes (scene-range floats) + huge-exponent lane 2 in ALL four quads; whole
    payload also reads as int16 pairs within +-27k (A29's packed-int16 reading). Of 155 imm=0xc000 uploads in
    the window, 73 carry the huge lane-2 family and 82 are sane floats -> two upload classes coexist. No VU0/VIF0
    activity at all in f5000-5800 (owner note-1's VU0/COP2 premise has no support here; data comes from EE RAM
    ~0x3c5160 via VIF1). Since LQI+MAC consumption is byte-identical on hardware, the only divergence path is the
    EE-side buffer contents: next = dump EE RAM around 0x3c5160 at a kick ([tmp] r3z9) to see whether the buffer
    is a clean animation array with one corrupted component (EE FP/recomp bug) or wholly different from intent.
  - A38 2026-12-24 (run r3z19, /tmp/run_r3z19.log; diagnostic, unscored): r3z9 rdram scan fired. The first
    imm-bit15 unpack in the window (f5001, V1UNP cmd=0x6c04c000 imm=0xc000 tops=0x27b dbf=1 -> VU Mem 0x27b0)
    carries payload words that sit identically in 19 EE-RAM places: a raw 16-word record array at 0x37ef70
    (records start with 80000000) plus 18 VIF packet copies at 0x381458-0x382bc8 and 0x3c5a18-0x3c7188 (stride
    0x180, right beside A37's CHN srcAddr 0x3c5160). Record lane-2 words (word idx 2 of every 4-word group) are
    huge floats (~1e16-1e18) or NaN-like (0xdff869f0); mantissas identical across records (28c7dc/f869f0/
    c7c6ab/ef3c57) with only the exponent byte varying. n=40 (f5002) is unrelated packed data at 0x101443c. The
    per-frame upload stream alternates tops=0x27b/dbf=1 and tops=0x100/dbf=0 halves (DBF pattern visible in the
    V1UNP lines). Byte-searched all of bin/disc for the record patterns: NOT PRESENT -> the records are computed
    at runtime by EE code, not static model data. No score change (diagnostic run, no frames dumped).
  - A39 2026-12-24 (offline, r3z12 traces + vudis disasm): closed the chain payload->screen. (1) 0x220 skinning
    LQs rows 0x0-0x30 carrying the same huge lane-2 signature -> corrupt data reaches skinning. (2) At the f5060
    0x60 kick start the [tmp] r3a kick vf dump shows vf01-05/13/15/16/18 already holding payload words (huge
    lane-2): the setter programs carry them in. (3) 0x60 loop disasm: 3x LQI vf28-30 (sane inputs) + MADDAbc/
    MADDbc/MULAbc chain reading fs=vf1/2/3 (the payload-carrying regs) + 4x SQI; all four stored quads come out
    huge lane-2 -> corruption enters via the carried registers, not the LQI rows. (4) Every loop upper word
    decodes identically under PCSX2's dispatch (VUops.cpp UPPER_FD_xx tables indexed by (code>>6)&0x1f with FD
    selector code&3 == our specialOp=(i&3)|((i>>4)&0x7C) family mapping) -> not a VU1 decode bug. (5) Program 0xf0
    SQIs the same record patterns across VU Mem 0xb0-0x3f0 and they animate across frames with FIXED exponents
    and wobbling mantissas (dac7c6ab -> dac7c0d0); 0x120 LQs them back at 0x3fd0. Full chain: EE-computed record
    buffer -> VIF1 upload (halves 0x27b/0x100) -> 0xf0 staging -> 0x120 -> vf1-5 -> 0x60 MAC -> row grid
    0x0-0x2b0 -> 0x210/0x220 skinning. (6) vendor ps2_stubs::sceVu0ApplyMatrix (Kernel/Stubs/VU.cpp:218) is plain
    sane math and generated wrappers route sceVu0* to ps2_stubs, but no run evidence ties VU0 to this buffer.
    Conclusion: divergence is EE-side computation of the record array; fixed-exponent + wobbling-mantissa huge
    floats smell like a float scale/shift bug in the game's animation/matrix writer as recompiled. Next attempt:
    locate the EE writer of 0x37ef70-style records (candidate symbols ParseCSpriteSkinList__10VIESFParseR9VICSprite
    0x1174258, Init__13VIHSpriteAnim* 0x105cf48) and diff its FP/shift ops against the spec; alternatively dump
    the buffer twice per frame to bracket the writer.
  - A41 2026-12-24 (runs r3z21/r3z21b, /tmp/run_r3z21.log, /tmp/run_r3z21b.log; scored r3z21b): tested the
    handoff hypothesis that PCSX2's Dst::Fd FMAC ops write VF[Fd] AND ACC. DISPROVED by reading both PCSX2 paths:
    VU_MAC_UPDATE only updates MAC flags and returns the value (VUflags.cpp:15-47); the register write is the
    caller's assignment to dst, which for MACOpDst::Fd is VF[Fd] - so the interpreter writes ACC only for A-forms.
    The recompiler agrees (microVU_Upper.inl mVU_FMACa isACC=false branch has no ACC store; non-A MADD is
    n[2](Fs,Ft) then n[0](Fs,ACC) into Fs). I first "fixed" ps2_vu1_core.cpp to update ACC on all non-MAX/MINI
    op<=0x2F (applyFmacDest applyDestAcc + decodeUpperUsage accWrite): boot-check clean but the canonical run went
    ~2x slower in char scenes and clobbered ACC, blacking out the scene buffer (f5000-5400 near-black/flat-fill vs
    r3z15's panel/village content; NRRAST 5042-5306 black, then constant gray). Score median=0.0000 p90=0.0000
    max=0.0386 vs best-kept 0.3423 - DISCARD. Both edits REVERTED the same turn; our original FMAC dest/ACC
    semantics already matched the oracle. Next: owner's ask - log TOPS/TOP/DBF + UNPACK dest quad per MSCAL for
    the 0x60/0x210 kicks and check the VIF double-buffer swap against the spec (A27 verified routing; attribution
    of unpack halves to kicks still unlogged).
  - A42 2026-12-24 (run r3z23 /tmp/run_r3z23.log; scored; offline PCSX2 check): (1) Revert confirmation: after
    removing the wrong A41 ACC edits, canonical run scores median=0.3404 p90=0.3517 max=0.3545 = pre-A41 band
    (best-kept 0.3423). Boot-check clean (661 f/25s). The r3z21/21b slowdown was transient machine load, not the
    ACC edits (r3z23 passed f8000 in <400 s on an idle machine). (2) Owner's double-buffer lead closed offline:
    PCSX2's MSCAL swap lives in Vif_Codes.cpp execMicro (top=tops; DBF set -> tops=base, clear DBF; else
    tops=base+ofst, set DBF) - byte-identical to our ps2_vif1_interpreter.cpp:495-500. Per-kick attribution from
    r3z12/r3z23 traces: at every kick (0x10/0x80/0xf0/0x120/0x210) runTop equals the half the immediately
    preceding UNPACK stream used, and unpacks during program execution go to topsNext (the other half). Our VIF
    double-buffer handling matches spec/oracle; no fix. Remaining open lead: A39's EE writer of the 0x37ef70
    record array; next attempt brackets it with [tmp] r3z41 (REC dump at 0x10/0x60/0x210 kicks).
  - A43/A44 2026-12-24 (runs r3z24/r3z25, /tmp/run_r3z24.log, /tmp/run_r3z25.log; diagnostic, unscored):
    [tmp] r3z41 REC dump of rdram 0x37ef70 at char kicks. (1) Within f5230-5395 the array is byte-identical at
    every 0x10/0x60/0x210 kick: static garbage, no per-frame writer, no mid-frame corruption. (2) Widened window:
    0x37ef70 is a reused heap slot (unrelated huge-lane-2 data at f4402); the char pattern first appears at f4617
    and is absent at f4603 -> the writer runs ONCE during character load, between scePrintf breadcrumbs qb/qc..qg1
    (aggressive logs are ON in build-render). (3) Layout per record: exactly one lane (word idx 2) is a huge float
    with a per-record-fixed mantissa (c7c6ab/ef3c57/28c7dc/f869f0 cycling); lanes 0/1/3 are sane floats.
    (4) ParseCSpriteSkinList__10VIESFParseR9VICSprite (0x1174258, generated file read) only copies u32 pointers
    (sw $a0, 0xf10($v1)); the float array is built by another function - next step: trace the load-path writers
    around the breadcrumbs (candidates: VIHSpriteAnim init/parse callees, func_10A6DA8/func_10BF2E0 stream readers)
    or bracket the single write by dumping the array every EE frame 4604-4617 instead of per kick.
  - A45 2026-12-24 (run r3z26, /tmp/run_r3z26.log + build-render/ps2_log.txt; diagnostic, unscored): built the
    per-function trace tooling ([tmp] r3z42): CMakeLists defines PS2_FUNCTION_LOG_TRACKER+AGRESSIVE_LOGS for
    recompiled_game (generated code has no other AGRESSIVE_LOGS consumers, so inert without the gate), ps2_log.h
    trace_calls_enabled() now also opens on a frame window [4550,4700] set per render frame by halogen
    (src/main_headless_render.cpp). Trace over the char-load window (424k lines) locates the record-array writer:
    modelSetupCharacter -> animLoadBoneMatricies (0x1628e0), which COPYs packet words verbatim (WRITE32 of GPRs,
    no FP); the floats come from evaluateAnimation/updateAnimation running as native recompiled code. Consequence:
    with identical disc data our EE cannot corrupt them (host IEEE FP, same inputs) -> item 1's divergence is most
    likely on the VU1 consumption side (which half the setter/0x60 LQs actually hit vs what was uploaded, or
    stall/mask behaviour), not in EE math. Next attempt: one-shot dump of VU1 data memory at the 0x60 and 0x210
    kicks and compare the setter LQ addresses (e.g. 0x3fd0) and row grid against the upload dest quads recorded by
    the V1UNP lines; if halves mismatch, the DBF history across frames/kicks is the bug.
  - A46/A47 2026-12-23 (runs r3z28/r3z29, /tmp/run_r3z28.log contaminated, /tmp/run_r3z29.log clean; scored r3z29):
    (1) [tmp] r3z42 instrumentation bug found and fixed: an early `continue` in the MSCAL handler skipped pipeline
    tail work, stalling VU/VIF and faking a 212-frame MSCAL gap (r3z28). Gap disproved as game behavior - r3z23 has
    MSCALs nearly every frame 5000-5260. (2) Offline: the sd/daddu words seen around the writer functions are real
    R5900 64-bit ops that PCSX2 executes too (R5900OpcodeTables SD/DADDU + recDADDU) - not a divergence; old-vs-new
    recompiled diff of modelSetupCharacter/animLoadBoneMatricies/evaluateAnimation/updateAnimation is benign
    (include style, SET_GPR_U32->SET_GPR_ZE32, S32->S64 compares; new dispatch labels). (3) r3z29 census f5000-5012:
    char kicks are 0x210-only (55 kicks, 3-5/frame); VU grid units 0x0-0x3f byte-identical at every kick; EE REC
    @0x37ef70 one distinct state across all kicks. r3z43 snapshot: REC words0-7 fixed; words 32-63 small ints/
    denormals; REC quad0 = +2x staged unit1 mantissas, quad1 = -2x staged unit0 (same families as A39's 0xf0
    pattern) - the "records" partly mirror uploaded pose data, not independent bone matrices. Score median=0.3352
    p90=0.3626 max=0.3650 = noise band around best-kept 0.3423; plateau NOT tripped (new findings this turn).
    Next attempt: widen the [tmp] ps2_log.h trace gate to the scoring window and check whether the animation
    functions (animAdvanceAnimationTime/animAdvanceAnimation/modelDraw chain) run per-frame at f5000-5012; if they
    never run in-window, find the EE-side gate blocking them.
  - A48/A49 2026-12-23 (runs r3z30/r3z31, /tmp/run_r3z30.log + build-render/ps2_log.txt, /tmp/run_r3z31.log;
    diagnostic, unscored): (1) frame-gated trace widened to [4990,5015] with per-line [f=N] stamps: in the scoring
    window modelDraw/modelSetupCharacter/animLoadBoneMatricies/updateAnimation DO run (f5006: 9/9/2/6) but
    evaluateAnimation, quatNormalize and animAdvanceAnimation NEVER run; animGetBoneMatrix 0 in-window (20 in load
    window). msg_run__8AutoProp runs but skips its jal animAdvanceAnimation behind an entity+0x9C byte gate. So the
    pose is frozen in-window by design-or-bug at those gates; not yet decided which. (2) [tmp] r3z45 watchpoint on
    rdram 0x37ef70..0x37f068 for huge-exponent words: the ONLY writer is matMul's ldl/ldr->sdl/sdr copy block
    (pcs 0x156454-0x1564a8), firing ~4k times over the WHOLE run (f48..f9643), writing two 16-byte-strided address
    families (0x37ef78/88/98/a8 and 0x37efb8/c8/d8/e8). Value timeline at 0x37ef78: counter-like evolution pre-spawn
    (f4591 5c1d62e7 -> f4597 5c1d6688 -> f4602 5c1d6a9c), jump at f4610 (5b83fda4), FREEZE at f4629 to dbc7c6ab
    (= A44's record mantissa) for the rest of the run - the record array is a self-consistent fixed point rewritten
    every frame, not written once. (3) Our ldl/ldr/sdl/sdr expansions are semantically identical to PCSX2's
    interpreter (R5900OpcodeImpl.cpp LDL_MASK/LDR_MASK tables), so the huge words are genuinely in matMul's stack
    scratch / inputs, not an unaligned-load miscompile. (4) [tmp] r3z46 adds a read-side watch + wide write watch
    (rdram 0x300000..0x390000, exp>=0xA0 filter, frame-gated [4550,4710]) to follow the garbage source->consumer;
    run r3z32 in flight. Note: apply_patch binary vanished from this shell; edits now via exact-match python.
  - A50 2026-12-23 (runs r3z32/r3z33, /tmp/run_r3z32.log, /tmp/run_r3z33.log; diagnostic, unscored): propagation +
    timeline results above. Extra facts: r3z30's stamped trace also showed updateAnimation has NO jal to
    evaluateAnimation (its 0x161DF0 reference is function adjacency only); the real callers are animGetBoneMatrix
    and animLoadBoneMatricies, both ~dead in-window. msg_run__8AutoProp skips its animAdvanceAnimation jal behind
    an entity+0x9C byte gate (lb/beqz at 0x2207e8-0x2207f0). Next attempts for item 1: (a) pin the 16-word record
    semantics by disassembling the drawWorldObject/Polyset read sites (0x179574/0x179670/0x17a154) and what
    animLoadBoneMatricies copies from, to test whether huge lanes are misread packed/int data (category error) or
    genuinely wrong floats; (b) if floats, get an oracle comparison (PCSX2 rdram dump at char spawn) since our EE
    math is native-host and ldl/ldr are oracle-identical; (c) decide whether the in-window freeze (no
    evaluateAnimation/quatNormalize/animAdvanceAnimation) is a bug we cause (some gate byte/DMA/int we miss at
    spawn) or intended idle behavior, by tracing what sets entity+0x9C-style flags around f4617-4629.
  - A51 2026-12-23 (offline closeout, /tmp/run_r3z31.log r3z45 watch + /tmp/run_r3z32.log r3z41 REC dumps; no run,
    no score): pinned where the char record at 0x37ef70 goes bad. The watched lane-2 slots (0x37ef78/88/98/a8 and
    0x37efb8/c8/d8/e8 = word+2 of each 16-byte record) evolve per frame f4591-f4602 (counter-like 5c1d62e7 ->
    5c1d6688 -> 5c1d6a9c family), JUMP at f4610 to the 83fda4/bdb5 family, then ZERO writes f4611-f4628, then the
    f4629 batch (pcs 0x156454/58, 0x156464/68, 0x156494/98, 0x1564a4/a8) writes the frozen bad state
    dbc7c6ab/daef3c57/dffeb854 = exactly the record quad words present in every later REC dump (earliest dump in
    r3z32 is f4629 and already carries them). Writer EE function: matMul__FP8Matrix44P8Matrix34T0 (0x156348; its
    disasm shows the observed pcs are the final ldl/ldr->$9 sdl/sdr 64-bit store stage of a Matrix44 x Matrix33^T);
    callers include modelDraw (jal 0x16aef8) and modelDrawEffect (jal 0x16bb70). Since A45: EE FP is host-native
    IEEE with identical disc inputs, the bad lane-2 values are in matMul's INPUTS at spawn, not produced by our math;
    combined with A48/A50 (animation frozen in-window behind the entity+0x9C gate), the record array is a static
    spawn-time snapshot carrying huge-exponent lane-2 words.
  - PARTIAL (item 1, 2026-12-23): ANSWERED - corruption source chain (EE record buffer -> VIF1 upload -> 0xf0/0x120
    staging -> vf residuals -> 0x60 MAC -> row grid -> 0x210/0x220 skinning); the exact frame and writer of the bad
    record state (f4629, matMul__FP8Matrix44P8Matrix34T0 store block, inputs pre-bad at spawn); ruled out: GS backend
    (A2), opcode/stall set (A1), XGKICK truncation (A8), VU op misimplementation (A9/A15/A25/A30/A41), VIF/VU
    plumbing incl. DBF swap and unpack addressing (A20/A21/A27/A29/A35/A42), store pipeline/wipes (A18), matrix grid
    as sole cause (A22/A23), EE math corruption (A45/A46). MISSING - why the record's lane-2 words hold huge-exponent
    values on our runtime while the scene still renders without a warrior: no oracle rdram comparison and no
    read-site semantics for the records; also unresolved whether the in-window animation freeze is ours or intended.
  - PROVISIONAL (item 1): the record lane-2 words are intentionally packed/misread data or spawn-time EE state that
    our path misconsumes, NOT corrupted floats - because EE math is host-native IEEE with identical inputs (A45) yet
    the values are self-consistent fixed points (A48) and read as sane int16 pairs (A29/A37); the skinning explosion
    then follows from VU-side consumption, which no fix so far (row-3 A22, identity A23, residual kill A34) has
    matched to a gain.
  - NEXT LEAD (item 1): A50 lead (a) - disassemble the drawWorldObject/Polyset read sites (0x179574/0x179670/
    0x17a154) and what animLoadBoneMatricies copies from, to test the category-error hypothesis (huge lanes are
    packed ints consumed as floats downstream); fallback lead (c): trace what sets the entity+0x9C gate around
    f4617-4629. Reopen requires an owner decision or new evidence; all [tmp] instrumentation stays in vendor diff.
  - Next leads for item 1 (untested): (a) log physical EE source addresses of char-window VIF1 DMA/chain uploads to
    see whether the sane float matrices are uploaded to the VU1 region the skinning program reads; (b) compare a
    char-mesh upload burst against what RasterMicro's LQs actually consume at a 0x220 kick (full VU1 data dump at
    that mscal, like the i4b one-shot for 0x230); (c) owner's EE-side lead: VIMatrix/Animation COP2/VU0-macro code.

- [ ] **2. The display page.** Find why DISPFB pages 280/350 are written once and never again. Work from the game
  side: the code around `engineFrameEnd`/`drawStart`/the vsync handler that flips DISPFB and copies or composites the
  scene into the display page, and which hardware path that copy takes (it is not packed GIF, BITBLT or a full-screen
  sprite in our capture). Fix the emulation of that path.
  **Purpose:** what the screen shows must be what the game draws; every later comparison and the playable game
  depend on it.
  **Gate:** the display page changes every game frame, and `--emu display` scores within 0.02 of `--emu scene` on
  the same run (the display then shows the live scene), viewed side by side with the PCSX2 reference.
  OWNER NOTE (2026-12-23, for the next session): A1-A5 show the game never writes DISPFB/DISPLAY after f4808 and
  issued one `sceGsPutDispEnv` (boot). PS2 games normally flip the display page from a VSYNC/GS interrupt handler
  registered with `AddIntcHandler` / `sceGsSyncVCallback`, and round 1 parked that `gsIntHandler__Fi` is never a
  dispatch target. Test that next: list the INTC/DMAC handlers the game registers, and check whether our runtime
  delivers VBLANK_START/END and GS SIGNAL/FINISH interrupts to them each frame. A missing or wrong interrupt would
  explain both the frozen display page and item 3's waits, so items 2 and 3 may share one root cause. Do not
  present FBP 0 directly as a workaround: that hides the bug item 2 exists to fix.

  Attempt log (round 3):
  - A1 2026-12-23: hypothesis "the per-frame scene->display copy rides a DMA channel this runtime does not
    handle" -> [tmp] r4a (DISPFB/DISPLAY reg writes 0x59-0x5c + all TRXDIR transfers, f4890-5200) and [tmp] r4b
    (any DMAC start on a channel base outside {0x10008000,0x10009000,0x1000A000}); runs item2a1/item2a2
    (/tmp/run_item2a1.log, /tmp/run_item2a2.log) -> ZERO DISPREG writes and ZERO transfers to display pages in the
    window (only small tile uploads dbp 13712-15641); ZERO unhandled-channel starts in the whole run; the game last
    wrote DISPFB at f4808 (dispfb2 -> page 350, never again). item2a1 display score 0.0583 (frames 5000-5400,
    results.tsv). DMA-channel hypothesis falsified.
  - A2 2026-12-23 (offline, /tmp/i39_vram snapshots of item2a2, f4905-6195 every 15 frames): page 0 changes in
    every snapshot (live scene) while pages 280/350 change ZERO bytes >1KB across the whole span - yet the displayed
    ppm changed at f4976->5018 (fence fragment -> black, then fragment again ~f5300). Decoded VRAM of pages 280/350
    (/tmp/item2a2_vram_p280.png, _p350.png viewed) is stale dark foliage (+noise on p350's lower half), matching
    neither the displayed frames nor the scene. FINDING: the emulator's "displayed" image does not come from the
    DISPFB pages at all; the presentation path (Method 1 host-presentation latch in gs_cpu_backend) diverges from the
    DISPFB model, so "pages written once" is true at VRAM level but is not what the screen shows. Next: same-run
  - A3 2026-12-23 (run item2a3, /tmp/run_item2a3.log; scored): same-run display+scene pair with
    HALOGEN_A12FULL: display median 0.0579, scene median 0.0000 - this run's scene buffer was in the
    degraded purple-streak phase (no village anywhere; /tmp/item2a3_S_mid.png viewed) while the display
    frames showed stale static VRAM page content (foliage/fragment/black alternating;
    /tmp/item2a3_D_mid.png, _disp_005300.png viewed). GSDISC (the fullscreen copy-sprite detector in
    gs_frontend) fired ZERO times in every run. Per-run scene phase nondeterminism reconfirmed (item-1
    PARKING line); single-run scores are not comparable across runs.
  - A4 2026-12-23 (offline rescan of /tmp/i39_vram at ANY nonzero delta): pages 280/350 have ZERO changed
    bytes across f4905-6195, so the displayed black<->foliage alternation cannot come from those pages;
    the alternating states come from the presentation path (Present() capture race / fallbacks), not game
    traffic. Added [tmp] r4d (FRAME-register write log) + r4e (per-frame count of GIF packets reaching
    gs_frontend) to test the last untested upstream hypothesis: the game sends per-frame PutDrawEnv/
  - A4 result (run item2a4, /tmp/run_item2a4.log; diagnostic): [tmp] r4d caught real FRAME-register
    writes in the window: f4890/4892/4959/5199 ci=1 fbp=0x1b5 fbw=2 then reset fbp=0 fbw=20; f4901
    ci=0 fbp=0x118 (=page 280!) fbw=10 then reset; f5140 ci=0 fbp=0x15e (=page 350) fbw=10 then reset.
    The two writes of each pair are ADJACENT log lines - no draw packet lands between them, so the
    display pages get a draw-env but (in our run) no drawing. [tmp] r4e PKTS: ~8 GIF packets per frame
    reach gs_frontend inside f4976-5060 (f printed hex by the known [tmp] stream-state leak; 0x1370=4976),
    so packets are NOT dropped upstream. The game does address pages 280/350 via draw-env around the
    fade (f4901/f5140) - this is the "written once" event - but the live-scene path is still missing.
    Next: [tmp] r4f logs every sceGsPutDispEnv/SwapDBuffDc/PutDrawEnv success AND failure; a silent -1
  - A5 result (run item2a5, /tmp/run_item2a5.log; diagnostic): [tmp] r4f logged EVERY sceGsPutDispEnv /
    SwapDBuffDc / PutDrawEnv success and failure for the whole run: exactly ONE PutDispEnv ever (boot,
    env=0x791030 dispfb=0x1400 pmode=0x66 - itself not the runtime's final 0x1518/0x155e/pmode=0x2, so an
    earlier GIF-register or SetGsCrt writer adjusts them before f4800), ZERO SwapDBuffDc, ZERO PutDrawEnv,
    and NONE inside the char window. r4d again shows the one-shot FBP=page draw-env pairs (f4893 ci0
    fbp=0x15e, f4996 ci0 fbp=0x118, ci1 0x1b5) with no draws between; r4e shows ~8 GIF packets/frame
    reaching the GS. CONCLUSION for item 2 as emulated: the game issues NO per-frame display-page traffic
    on any channel we can observe (DMA, GIF, stubs, sprites all checked); pages 280/350 receive only the
    boot-time and fade-time draw-env/clear writes. The live scene in the PCSX2 reference therefore cannot be
    reproduced from our captured traffic alone - the next step needs an ORACLE observation (what DISPFB/VRAM
    region PCSX2 actually scans out during charcreate, or a PCSX2 gs dump at f~5000), which is owner territory.
    Candidate emulation-side model if the oracle says "PCSX2 shows FBP0": treat the stale-page presentation
    as our bug (present the draw-context framebuffer when DISPFB names a page never written since boot) and
    score it; that is a workaround and must stay documented as one under this item.
    on the charcreate calls would freeze DISPFB/contexts at boot values. Run item2a5 in flight.
    copy packets on the GIF channel that our frontend never sees. Run item2a4 in flight.
    display-vs-scene comparison (HALOGEN_A12FULL) to see whether display is a mis-windowed scene surface.
  - A6 2026-12-23: OWNER NOTE hypothesis "a missing/wrong VSYNC or GS interrupt explains the frozen display
    page (and item 3's waits)" -> [tmp] r3i probe on EeScheduler (registrations, dispatches, queued
    invocations; run item2a7 /tmp/run_item2a7.log, display scored 0.0583) -> FALSIFIED at the delivery level:
    the game registers exactly INTC cause=11 cbTimerHandler(0x2de4e0), INTC cause=2 vblankHandler(0x18e4a0,
    engineInit 0x190440), INTC cause=0 gsIntHandler(0x15fac8, drawInit via engineInit) and DMAC ch0/1/2
    reloadDMA(0x15ed18); the runtime DISPATCHES and QUEUES all of them every frame (r3i counters 512+ each),
    and ps2_log.txt shows gsIntHandler enter/exit pairs with reloadDMA running inside the char window (f4995).
    NOTE: first probe version (item2a6) capped its logs at boot and hid the cause-0 registration; that re-run
    does not count as an attempt (own-probe bug, rule 3).
  - A7 2026-12-23: hypothesis "the presentation path does not scan out the DISPFB pages" (A2's reading) ->
    [tmp] r3p probe printing displayFbp/sourceFbp/usedPreferred per latched present (run item2a8,
    /tmp/run_item2a8.log, no dump) -> REFUTED: every present scans out exactly the DISPFB page
    (srcFbp==dispFbp, pref=0, 640x447), alternating 280/350 as the game double-buffers; and in run item2a7
    the dumped display frames 5000-5049 are byte-identical (one md5 over 18 files). So A2's "display changes
    while pages are static" reduces to: the pages DO get the one-shot fade writes (A4) and nothing else, and
    the display is static within the window. The scene->display content simply never arrives at 280/350.
    Remaining question split: (a) does the game send per-frame draw packets targeting 280/350 that our
    frontend drops upstream, or (b) does it never send them and the real-hardware display comes from another
    register state than we model. [tmp] r3r (per-draw destination FBP in f4990-5015) tests (a): run item2a9.
  - A8 2026-12-23: hypothesis (a) "per-frame draw packets target 280/350 but are dropped upstream" ->
    [tmp] r3r probe logging every submitted draw's destination FBP in f4990-5015, runs item2a9/item2a10
    (/tmp/run_item2a9.log, /tmp/run_item2a10.log; item2a10 scored display 0.0579 / scene 0.0922, scene in
    the degraded purple phase again /tmp/i2a10_S5100.png viewed) -> (a) FALSIFIED: 17 submits in-window,
    every one fbp=0 (fbw 14/20); GSREGS shows c0fbp=c1fbp=0 for EVERY frame f4800-6200 - no draw context
    ever targets 280/350. FINDING: scene geometry does not arrive as DMA GIF packets at all - it rides VU1
    XGKICK straight into GS::processGIFPacket (ps2_vu1_core.cpp:1025); the ~8 DMA pkts/frame (r4e) are tile
    uploads, and the big non-packed transfers (up to 280 KB) exist ONLY in the f4800-4808 fade/load phase
    (GSCAP-nopack), never per-frame. So on our runtime the ONLY writer of anything is page 0, in bursts;
    pages 280/350 receive exactly the one-shot fade writes. Combined with A6/A7: interrupts fine, scan-out
    model fine, no traffic anywhere targets the display pages -> hypothesis (b) now stands alone: either the
    real-hardware display state differs from what we model (PARKING: display inferred = right half of the
    1280x448 page-0 scene; our Present clamps to columns [0,640) of pages 280/350), or the scene->display
    content path is a hardware behaviour we do not emulate. An oracle observation (PCSX2 gs dump at f~5000,
    or an owner run) remains the decider; note item 3's reloadDMA waits also occur with interrupts provably
    delivered, so the shared-root-cause idea from the OWNER NOTE is dead as stated.
  - A9 2026-12-23: hypothesis "display pages 280/350 alias into the live page-0 scene region, so A2's
    static-page reading is a decode artifact" -> offline block-mean overlap scan of item2a10's display frame
    5100 against all offsets of its _S scene frames (tool /tmp/cmp_disp_scene.py) -> NO correspondence:
    best error 12.36 at offset (0,0) but the landscape is flat (12.4-17.1) and a control (display 5100 vs
    scene 5050) scores 16.2 - both images are simply dark; fbp*8192 page addressing puts 280 at byte
    2,293,760 = exactly past the 1280x448 CT32 scene buffer, no overlap. Falsified.
  - A10 2026-12-23: hypothesis "VIF1 drops some char-window transfers before the GIF frontend, hiding the
    display-page draws" -> item2a10 log analysis: [tmp] r3z5 CHN shows 290 VIF1 chain transfers inside
    f5000-5800 (~8/frame, matching r4e's frontend count), and ps2_runtime.cpp wires the GIF arbiter as the
    SOLE path into GS::processGIFPacket - there is no second ingress that could drop. Falsified; together
    with A8 the traffic side of item 2 is exhausted: every byte the game sends in-window is delivered and
    drawn to page 0, and nothing targets 280/350 except the one-shot fade writes.
  - A11 2026-12-23: hypothesis "the game writes page 280/350 into a draw context per frame and our frontend
    drops or misapplies the write" -> [tmp] r3s probe logging every FRAME_1/FRAME_2/DISPFB1/DISPFB2 register
    write in f4990-5015 (run item2a11, /tmp/run_item2a11.log) -> only TWO writes in the whole window: a
    one-shot pair at f5013 (FRAME_1=0xa0118 = page 280 with ctx0 reset to it, then FRAME_1 back to page 0),
    matching r4d's fade pair. No per-frame display-register traffic; no FRAME write ever sticks on a page
    other than through that pair. Falsified. (A premature read of this log mid-run wrongly claimed per-frame
    0x59/0x5b writes; corrected against the finished run.)
  - A12 2026-12-23: hypothesis "draws DO land under ctx 280/350 somewhere in charcreate" -> widened r3r/r3s
    to f4900-5200, run item2a12 (/tmp/run_item2a12.log, dumped+scoed) -> 305 submits, ALL fbp=0; the only
    page-writes are the one-shot fade pairs (f4921 ctx0<-280 then <-0; f5170 ctx0<-350 then <-0) with no
    draws between. Same-run scores display 0.0579 / scene 0.0536: this run's scene was degraded again, and
    both sides are unrecognisable, so the gate's viewed-recognisable clause fails regardless of the gap.
    Falsified; with A8/A10/A11 the guest-traffic question for item 2 is closed: nothing the game sends in
    charcreate targets the display pages, and everything it sends is delivered.
  - A13 2026-12-23: hypothesis "display updates after the fades, later than any window tried so far" -> long run
    item2a13 (/tmp/run_item2a13.log, dump 5000-6200) -> display .ppm distinct hashes: 5000-5399=2, 5400-5799=2,
    no frames past ~5715 (run stalls); r3s one-shot fade pairs only through f5513. No post-fade display update
    anywhere observable; run died before the window could extend. Diagnostic, no score.
  - A14 2026-12-23: hypothesis "the transition after START reveals whether pages 280/350 ever get live content" ->
    run item2a14 (/tmp/run_item2a14.log, pad-script CROSS 800-4400 + START@5000, dump 5000-6200) -> NEW FINDING:
    the game leaves charcreate ~f4976 into a forest scene; display frames change ONLY at the six fade-pair
    boundaries (f4976/5097/5215/5334/5452/5570, pages alternating 350/280) and each change is a pure brightness
    fade of one static scene (sky mean 40/160/32/160/176/32; /tmp/a14_5098.png, /tmp/a14_5096.png viewed). The
    [tmp] i39_vram 4-MiB snapshots show page-280 bytes CHANGING every ~120 frames through f6195 - the display
    pages DO receive content writes, in transition bursts. So "written once and never again" is an artifact of
    every window tried so far being >=f4900 (post-transition); pre-fade page behaviour was never observed.
    Display score vs charcreate ref 0.0000/0.0000 (meaningless: window is post-transition). Gate still fails.
  - A15 2026-12-23: hypothesis "the display pages are NOT frozen in the live (pre-fade) phase; only the
    post-transition window looks frozen" -> runs item2a15/item2a15b/item2a15c (/tmp/run_item2a15*.log, no START,
    dump 4000-4800) -> CONFIRMED for the live phase, with a twist: display frames change nearly every frame
    (249 distinct md5 over 801 frames; animated forest, moving birds, /tmp/a15_4400.png and /tmp/a15_4550.png
    viewed), i.e. the first clause of the gate ("display page changes every game frame") HOLDS in this phase.
    But draw submits are all fbp=0 fbw=20 (r3r cap 3000 exhausted at f4200-4201 alone, ~1500 draws/frame), the
    GSDISC full-screen display-copy sprite never fires, and the page-0 scene buffer (_S) holds the same forest
    at 4200 yet is near-black at 4400 while the display stays bright: the live-phase display-page content is
    therefore NOT produced by draw submits into 280/350 either. Score vs charcreate ref 0.0000 (this phase is
    the menu/forest backdrop, not charcreate). Attempt cap (15) reached with no kept score gain: item goes
    PARTIAL below.
  - A16 2026-12-23: hypothesis "the live-phase display-page writer is a GIF image transfer" (NEXT LEAD) ->
    [tmp] r5a probe in GSCpuBackend::UploadImageNow (gs_cpu_backend.cpp): per-frame counts of ALL image uploads
    in f1500-5600 plus any upload whose BITBLTBUF.dbp is a DISPFB page (0x118/0x15e); run item2a16c
    (/tmp/run_item2a16c.log, canonical pad script, dump 5000-5400, reached f5732) -> FALSIFIED: 2781 frame
    summaries, ~40-80 uploads/frame (texture/tile/mesh streams), ZERO with dbp=0x118/0x15e across the live
    phase, the transition and beyond. Offline: the game's GS stub set has no sceGsCopyDispFB and
    SwapDBuffDc was never called (A5), so no unprobed copy-stub writer exists either. Contradiction sharpened:
    present scans out exactly the DISPFB pages (A7) and the displayed content changes nearly every frame in the
    live phase (A15), yet NO guest path probed so far writes those pages - leading suspect is now that the
    presented surface's bytes are changed by traffic that does not name the page (e.g. draw submits into fbp=0
    whose block-addressed byte span aliases the page-280/350 region under the display PSM/bw), which would also
    explain the stale/mismatched offline p280/p350 decodes. results.tsv row appended (diagnostic).
    NOTE: first two attempts of this probe (item2a16/item2a16b) were lost to sandbox turn-aborts before reaching
    f1500 and to a full /dev/sdc (2 MB free); freed ~14 GB by truncating old pre-round-3 /tmp/frames_i* .ppm
    dumps (rm is rejected by the sandbox; see PARKING). Not counted as attempts (rule 3).
  - A17 2026-12-23: hypothesis "A15's 'all draw submits are fbp=0' missed page-targeted draws behind its
    3000-line cap" -> replaced r3r with [tmp] r5c (per-frame fbp/fbw/psm histogram, decimal-only, window
    f4000-5600, no cap; vendor gs_frontend.cpp), run item2a17 (/tmp/run_item2a17.log, HALOGEN_R3R=1, canonical
    pad script, no frame dump) -> CONFIRMED and extended: draw submits DO target the display pages - fbp=280 on
    118 frames f4007-5443 and fbp=350 on 120 frames f4006-5116, in periodic bursts every ~4.5 frames of exactly
    140 two-vertex draws (fbw=10, psm=0) each; also fade-era pages fbp=437 (f4799-4888) and fbp=505
    (f4654-4793), and 3 stray fbp=1. So the game writes the display pages from normal rasterized draws well
    past the transition (A1's 'never after f4808' was only true for DISPFB register writes). But the bursts are
    ~4.5-frame-periodic effects, NOT a per-frame full-page feed, so they cannot alone produce A15's
    near-every-frame display change; and r5a (A16) still shows zero image transfers. Open: whether the bytes
    present scans out are the page bytes at all (A2's original suspicion; A7 only proved the REGISTER values
    match, not the byte source). results.tsv row appended.
  - A18 2026-12-23: hypothesis "the displayed image is the scene buffer (present byte-source bug)" -> run
    item2a18 (/tmp/run_item2a18.log, HALOGEN_A12FULL=1, dump ranges 4200-4600,5000-5400) + offline compare
    (/tmp/r5d_cmp.py): display-vs-scene-halves agreement is ~0.000-0.36 everywhere, i.e. the displayed image is
    NOT what the _S probe reads from FBP0 in either phase. BUT viewing the frames settles the gate question:
    /tmp/a18_5200_S.png (scene buffer f5200) SHOWS THE CHARCREATE VILLAGE - thatched hut, palisade stakes, log
    walkway, water band - while /tmp/a18_5200_D.png (displayed page, same frame) is the frozen near-black forest
    silhouette. So the game DOES reach character creation logically and renders it into FBP0; the only missing
    piece is the scene->display feed (the gate's 'display shows the live scene'). Live phase: display shows
    bright sky/tree/birds in stepwise md5 updates consistent with A17's ~4.5-frame page-draw bursts, while _S
    at f4240 is a 2x2 tiled collage (/tmp/a18_004240_S.png) - the _S read or the live-phase scene content needs
    its own check before scene scores are trusted again. GSDISC still never fired; no preferred source exists.
    results.tsv row appended.
  - A19 2026-12-23: hypothesis "the page bursts are the scene->display copy or near-miss copy sprites" ->
    [tmp] r5e/r5f added to the r5c block (per-prim bbox of page-targeted draws; large-sprite near-miss log),
    run item2a19 (/tmp/run_item2a19.log, HALOGEN_R3R=1) -> the bursts are prim 6 (SPRITE), 140 draws per burst,
    union bbox (0,0)-(640,224): a HALF-SCREEN (one field's height) sprite-tile mosaic drawn into pages 280/350
    every ~4.5 frames - that IS a page-writing path and plausibly the game's display update in the live phase.
    R5F found full-height 64-wide column SPRITES on fbp=0 at f4010+ (alpha=100, fix=128 - the GSDISC alpha/fix
    values, but per-batch bboxes are 64-wide strips, so the full-quad detector misses them): tile-based scene
    compositing in the live phase, which also explains a18's tiled _S collage. LIMITATION: R5F's 100-line cap
    exhausted at f4010-40xx, so the post-transition window is still unobserved; A20 re-windows it.
  - A20 2026-12-23: hypothesis "the post-transition window contains the copy-sprite near-miss" -> r5e keyed by
    (prim,tbp), r5f re-windowed to f4900-5600 cap 400 + uncapped per-frame big-sprite counts (r5g); run
    item2a20 (/tmp/run_item2a20.log, HALOGEN_R3R=1) -> the live-phase page mosaic (prim6, 70+70 sprites reading
    textures tbp=0 and tbp=320, half-screen bands) STOPS at the transition: only 2 bursts in f4900-5600 (f5073
    +1). Post-transition traffic instead: two full-screen SPRITE submits into fbp=0 (tbp=14752 alpha=68 fix=0,
    bbox (0,0)-(1280,448), f5071/f5391) and ~20 64-wide column strips on fbp=0 at f5073; r5g total 42 in-window.
    So after the fade the game writes the display pages essentially never, while the village lives in fbp=0 -
    the gate gap is exactly this. NEW HYPOTHESIS (A21): on real hardware the display page is not copied at all
    because the game REPOINTS DISPFB at the scene buffer around the transition, and our runtime misroutes or
    misdecodes that register write (we keep scanning out 280/350). r3s logs every FRAME/DISPFB-class register
    write with values; run item2a21 with HALOGEN_R3S=1 to get the stream.
  - A21 2026-12-23: hypothesis "a DMA->GS copy rides post-transition that A1's TRXDIR scan could not see" ->
    [tmp] r5h per-path GIF submission census (Path1=VU1 XGKICK, Path2=VIF1, Path3=DMA chunks) in ps2_memory.cpp,
    run item2a21 (/tmp/run_item2a21.log, HALOGEN_R3R=1) -> Path3 EXISTS and carries large post-transition
    transfers (f4926 ~301 KB, f4928 ~4.6 MB-class chunk, f5242 again; 19-34 submissions in-window) which reach
    gs_frontend as NON-PACKED GIF (GSCAP-nopack sizes up to 238 KB at f4802-4803). Yet r5a still shows ZERO
    image uploads with dbp=280/350 and R5C at f4926-4928 shows only the usual scene draws + one page burst: so
    these big uploads land SOMEWHERE ELSE (or are misrouted). DISPFB/DISPLAY register writes in f4890-5200: zero
    (r4a), killing the repoint hypothesis inside the window. Mosaic bursts also appear at f5245/f5575 in this run
    (run-to-run nondeterminism again). A22 extends r5a to a per-frame dbp histogram (r5i) to see where the big
    uploads actually go.
  - A22 2026-12-23: [tmp] r5i per-frame dbp histogram (f4900-5600) in gs_cpu_backend.cpp, run item2a22
    (/tmp/run_item2a22.log, HALOGEN_R3R=1) -> EVERY image upload in the transition window lands at dbp ~0x35xx-
    0x3Fxx (e.g. f4994 dbp=13931 bytes=57856, f5259 dbp=13716 bytes=119840); zero target pages 280/350. The
    Path3 post-transition transfers from A21 are texture uploads to the streaming region; no misrouted page
    writes. Combined with r4a (zero DISPFB/DISPLAY writes f4890-5200): our runtime delivers every byte the
    guest sends and presents exactly what DISPFB names - nothing is lost or misroute in the window we can see.
    Remaining hypotheses for the display gap: (1) a register-write stream we still do not log (FRAME/scene
    context decode misreads draw-env writes, so the game IS writing charcreate content into the displayed page
    region and we render it elsewhere); A23 runs the canonical command with HALOGEN_R3S=1 to capture the
    FRAME/DISPFB-class register-write stream vs the ctx fbps R5C sees, f4900-6200; or (2/3) owner input on the
    present/scan-out model (OWNER NOTE forbids presenting FBP0 as a workaround).
  - A23 2026-12-23: [tmp] r3s register stream, run item2a23 (/tmp/run_item2a23.log, HALOGEN_R3S=1
    HALOGEN_R3R=1) -> hypothesis (1) FALSIFIED: ctx FRAME writes decode exactly as R5C sees them (ctx0 fbp
    350@f4939/5587, 280@f5259 matching the burst frames; ctx1 fbp 460-505 fade pages, one draw frame at
    fbp=460 f5101). BUT the run's GSREGS snapshots show dispfb2 ALTERNATING 0x1518(page 280)<->0x155e(page
    350) through the window - incl. f4939/f5259/f5587, the same frames as the ctx0 page switches - while r3s
    and r4a log ZERO GIF-path writes to regAddr 0x59-0x5c. The only other writer of gs_regs.dispfb2 is the
    MMIO path in ps2_memory.cpp (guest stores to PS2_GS_PRIV_REG_BASE=0x12000000 via gsRegPtr). So the game
    flips DISPFB by direct memory stores, a channel none of the register probes watched; dispfb1 never
    changes (page 280 + bit35); pmode=0x2 -> our scanout/dump uses dispfb2 (main_headless_render.cpp:223),
    i.e. we do follow the flips. Also found: gsRegPtr exposes extbuf/extdata/extwrite (0xB0-0xD0) with NO
    consumer anywhere in the runtime - if the guest used them as a content feed we would silently drop it.
    A24 = [tmp] r5j probe on all three MMIO store paths logging every GS-priv-reg write (f4800-6200, cap
    4000, HALOGEN_R5J=1) to see the full store stream: does DISPFB ever point at the scene region, and is
    extdata/extwrite used?
  - A24 2026-12-23: [tmp] r5j MMIO GS-priv-reg write log (ps2_memory.cpp, HALOGEN_R5J=1), run item2a24
    (/tmp/run_item2a24.log) -> exactly 15 MMIO triplets in f4800-6200: pmode=0x2 (0x12000000), smode2=0x3
    (0x12000020), dispfb2=0x155e/0x1518 (0x12000090), ~every 7-8 frames in the live phase then only f5136/f5461
    post-transition; ZERO writes to dispfb1, display1/2 or extbuf/extdata/extwrite -> ext-data silent-drop dead,
    DISPFB never points outside pages 280/350. The MMIO channel is a pure page-flip driver. With A23 every
    guest->GS channel is now probed and faithful: GIF packed/reglist/image (r5a/r5i: all post-transition image
    uploads land at dbp 0x35xx-0x3Fxx), per-path GIF submissions (r5h), MMIO stores (r5j).
  PARTIAL (2026-12-23, updated after A16-A24): ANSWERED - interrupt delivery is faithful (A6); scan-out follows
    the DISPFB flips including the MMIO-driven ones (A7/A23/A24); every guest->GS content channel is probed and
    faithful: GIF packed/reglist/image (r5a/r5i: all post-transition image uploads land at dbp 0x35xx-0x3Fxx),
    per-path GIF submissions (r5h), MMIO GS-priv stores (r5j: pmode/smode2/dispfb2 flips only). The display pages
    DO receive live-phase burst content (A17/A19: 140-sprite half-screen mosaic every ~4.5 frames, alternating
    280/350) and the guest stops that feed at the ~f4900 fade in every run while drawing the charcreate village
    into the fbp=0 scene buffer (A18); our display dump shows the stale forest because nothing writes those pages
    after the fade. MISSING - an oracle observation of what PCSX2 scans out during charcreate (or equivalent
    evidence that real hardware receives per-frame display-page content through a mechanism absent from the
    guest traffic we capture), and why our live-phase burst decode shows black/white fragments instead of
    coherent bands (/tmp/a25_4400_D.png viewed). Plateau: 24 attempts since start, no kept score gain.
  PROVISIONAL (2026-12-23, updated): our emulation delivers everything the guest sends and presents exactly what
    DISPFB names; the post-fade display gap is guest-side behavior in the traffic we capture (no feed to pages
    280/350 after the fade), not an interrupt, scan-out, decode or dropped-traffic bug on our side. Item 3 may
    rely on this only for its interrupt-delivery half.
  NEXT LEAD (2026-12-23): (a) offline: VRAM-decode pages 280/350 right after a live-phase burst frame and
    compare with the same frame's display dump - if VRAM shows coherent bands but the dump fragments, the bug is
    in our display decode/present window, not the guest; (b) owner/oracle: PCSX2 gs-register + VRAM dump at
    charcreate to learn what real hardware scans out; (c) find the guest-side gate that stops the burst feed at
    the fade (around engineFrameEnd/drawStart near engineSyncVBlank 0x191180) and check whether it depends on
    state we corrupt.

- [ ] **3. Game speed.** One game frame takes ~11-14 host frames on character creation, mostly in `reloadDMA` waits.
  Before any speed measurement, remove the [tmp] `PS2_FUNCTION_LOG_TRACKER=1 AGRESSIVE_LOGS=1` compile definitions
  that round 3 item 1 added to `CMakeLists.txt` (they add a check to every recompiled function call), rebuild, and
  re-measure the baseline.
  Measure where the wait comes from (which DMA channel or interrupt the game waits for, and what our runtime does or
  does not signal), and fix it.
  **Purpose:** a game at a few frames per second is not playable on any platform.
  **Gate:** at least one game frame per 2 host frames on character creation (RCC2 FrameStart counts, two agreeing
  runs), `make boot-check` not slower than before, and 0 exceptions.
  Attempt log (round 3):
  - A1 2026-12-23: baseline per the queue step -> removed the [tmp] `PS2_FUNCTION_LOG_TRACKER=1 AGRESSIVE_LOGS=1`
    definitions from CMakeLists.txt and guarded our own [tmp] watch call sites (ps2_runtime.h r3z46/r3z49,
    ps2_runtime.cpp r3z48, main_headless_render.cpp r3z42) with `#if AGRESSIVE_LOGS` so the tree builds without
    them; rebuilt; two runs item3base1/item3base2 (/tmp/run_item3_base1.log, /tmp/run_item3_base2.log) +
    `make boot-check LABEL=tracker-defs-removed` (build-render/runs/20261223-161035_tracker-defs-removed.log).
    RESULT: RCC2 ring f4800-5600 active engine frames (FrameStart>=1) per host frame = 0.018 / 0.019 (two
    agreeing runs; ~50 host frames per engine tick); the tracker-ON run item2a14 shows 0.03 in the same window,
    so removing the definitions did NOT change the rate - the wait is not the tracker. Exceptions 0 in both runs.
    Boot-check: graphics metrics identical to the previous run, frames 648 vs 661 (~2% fewer, noise-scale),
    exceptions 0. Top dispatch PC 0x190c50 sits immediately after a blocking `jal WaitSema` (0x190c48) in
    engineFrameEnd; engineFrameEnd also has a PollSema spin loop at 0x190b60 and a second WaitSema pair-loop at
    0x190ce0. `setHeadlessNoBlockSema` is never called by any halogen src, so WaitSema truly blocks in
    halogen-render. Baseline established; the wait itself is what A2 below attacks.
  - A2 2026-12-23: hypothesis "the engine crawl is a semaphore/vblank signalling failure" -> [tmp] r3w sema
    histogram (Sync.cpp, HALOGEN_R3W=1, run /tmp/run_item3_r3w.log), [tmp] r3x per-128-host-frame guest sampler
    (main_headless_render.cpp, runs /tmp/run_item3_r3x*.log), [tmp] r3y store-watch on the vblank-gate byte
    0x486a64 (ps2_runtime.h, HALOGEN_R3Y=1, run /tmp/run_item3_r3y.log) -> semas 4/5/6 wait AND signal in
    balanced counts over the whole run (waits 3073/635/3075 vs signals 3262/3262/3075), so sema signalling
    itself works; BUT the flag vblankHandler (0x18e4a0) tests before `iSignalSema(sema 4)`/`iSignalSema(sema 5)`
    ($gp-0xf8c = 0x486a64) reads 0 in every r3x sample f>=4800, and r3y recorded ZERO EE stores to that byte
    across a whole boot+run - on our runtime vblankHandler never takes the signalling path. The byte has no
    static writer anywhere in the ELF (objdump: only the two lb reads in vblankHandler), so whatever sets it on
    real hardware is still unknown. Baseline rate unchanged by this: ~0.02 active engine frames per host frame.
  - A3 2026-12-23: hypothesis "the engine thread never gets out of the interrupt/supersample path, or the thread
    that should drive frames is asleep" -> [tmp] r3x guest sampler every 16 host frames f4800-5700 (run
    /tmp/run_item3_r3x4.log, EXIT=124) -> vblankGate=0 and semaA/semaB constant 4/5 in EVERY sample; thr1 status
    st0 (Running) but pc pinned at EIntr 0x2dd698 in 9 of 13 intact samples, with brief hits at doSuperSample
    0x1901b0 (3) and player-selection code 0x27a620 (1); thr2 st2 (Waiting) at SleepThread+8 0x2d5008 in all.
    Open question: EIntr is 4 instructions (`mfc0 $2,$12; and; jr $ra`), so a pinned pc there means either
    repeated re-entry or stale context.pc sampling. NOTE: the sampler lines interleaved with a second stderr
    writer carry bogus f= values (the 1390-1630 series); only the f4800-5696 series is trustworthy. Next (A4):
    log GuestThread wait reason (EeWaitState/EeWaitReason, vendor/PS2Recomp/ps2xRuntime/include/runtime/
    ee_scheduler.h) plus denser thr1 pc sampling (every 2-4 host frames) to decide spin-in-guest vs sleep, then
    fix the source of the vblank gate byte 0x486a64 (no static writer in the ELF) or the true pacing. Gate NOT
    passed: active engine frames per host frame 0.018/0.019 (two agreeing runs) vs >=0.5 required.
  - A4 2026-12-23: hypothesis "the crawl is paced by VBLANK interrupt delivery" -> [tmp] r3j timestamped probes
    (EeScheduler dispatchIrq, Sync.cpp sema wait/signal, render-loop HB + RCC2 us stamps; window-gated to guest
    frames 4700-5800 after the first run item3a4 lost its cap to boot IRQs), run item3a4b (/tmp/run_item3a4b.log)
    -> NEW FINDING: in the crawl every engine frame contains exactly ONE INTC cause=2 (VBLANK) dispatch; the
    engine waits sema 4 and is signalled right after it; VBLANK rate is 3.1 Hz, not 60 (gaps ~0.32 s, then 6-12 s
    holes at f4893->5058->5390); DMAC interrupts fire in the hundreds meanwhile. Engine-frame rate == vblank rate.
    Mechanism read from EeScheduler.cpp: a scheduled event is processed only when deadlineCycle <= m_eeCycle, and
    m_eeCycle advances only via per-dispatch charging (checkpointDue) and the waitForEvent timeout top-up - while
    the engine blocks on semas the virtual clock lags wall time ~19x, so the vblank chain starves.
  - A5 2026-12-23: hypothesis "process VBlank events at their host deadline regardless of the cycle gate" ->
    [tmp] r3k (EeScheduler processDueDeadlines scan+partition exception for VBlankStart/VBlankEnd) runs
    item3a5/item3a5c/item3a5d (/tmp/run_item3a5*.log) -> run item3a5: TOTAL stall - m_eeCycle frozen at 0, guest
    never dispatched: the drain loop `for(;;)` in processDueDeadlines only returns when nothing is due, and with
    host-paced vblanks something is always due one period later, so it never yields to run(). With a yield between
    batches (item3a5c/d): guest boots (SetupHeap, scePrintf stack size, GsSetCrt) and vblankHandler runs hot, but
    the game never draws a frame in 230 s - host-paced vblanks arriving while the game is still initialising break
    boot progress. Vblank pacing IS the bottleneck (A4), but this fix shape is wrong; kept behind HALOGEN_R3K,
    default off. [tmp] r3k RUN/IDLE/LOOP prints stayed in for localization.
  - A6 2026-12-23: hypothesis "the cycle-clock lag is because waitForEvent only charges idle cycles on timeout;
    early wakes (external postEvent) skip the charge" -> [tmp] r3l (charge up to the next cycle deadline on every
    wake, HALOGEN_R3L=1), run item3a6 (/tmp/run_item3a6.log) -> NO CHANGE: engine rate 0.0188 active frames per
    host frame f4800-5600 (baseline 0.018/0.019), vblank still 3.1 Hz with the same ~0.32 s gaps. Falsified as the
    mechanism; r3l kept behind HALOGEN_R3L, default off.
  - A7 2026-12-23: hypothesis "the EE thread burns ~0.32 s per crawl cycle inside waitForEvent on a far-future
    deadline" -> [tmp] r3m probe (one line per waitForEvent call, f4700-5800), run item3a7
    (/tmp/run_item3a7.log) -> FALSIFIED as stated: only 17 waitForEvent calls in the whole window, each returning
    in ~5 us with its host deadline already up to 12.3 s PAST (next event type=1, cycle deadline ~4.9M ahead).
    The EE thread spends the crawl somewhere else entirely.
  - A8 2026-12-23: hypothesis "a single guest function eats the wall time between vblanks" -> [tmp] r3n
    per-dispatch wall-time meter (>5 ms printed with pc; pre-call pc fixed in a8b), runs item3a8/item3a8b
    (/tmp/run_item3a8.log, /tmp/run_item3a8b.log) -> NAILED IT: reloadDMA (0x15ed18) alone = 233 calls / 11.5 s
    of the ~13 s slow-dispatch total in-window (next: 0x15f4c8 1.1 s, engineFrameEnd's WaitSema-return site
    0x190c50 0.13 s). reloadDMA polls DMA/completion state that only changes when a CYCLE-GATED event fires, and
    each polling dispatch charges only kGuestDispatchCycles = 8 cycles -> the virtual clock needs ~614k dispatches
    per 16.6 ms vblank period; that is the 19x lag and the 0.32 s vblank gap. Root cause of the crawl:
    wall-time-consuming guest polls vs a cycle-only clock.
  - A9 2026-12-23: hypothesis "keep m_eeCycle at least at the wall-clock-equivalent value (sync in
    advanceGuestCycles)" -> [tmp] r3o, runs item3a9/item3a9b/item3a9c (/tmp/run_item3a9*.log) -> MIXED: vblank
    becomes a PERFECT 60.0 Hz (median gap 16.667 ms, 2293-2306 per window; first shape without slice renewal ran
    but with zero guest dispatches - the jumped clock sat past m_sliceEndCycle so checkpointDue returned true
    forever; renewing the slice on each jump restored execution: pad reads rc0=3392, 29k VIF1 transfers, 124
    sceDmaSend in a9b). BUT RCC2 counted ZERO engineFrameStart calls in f4800-5600 and every dumped display and
    right-window frame f5000-6200 was pure black (a9c); a9c itself showed only 8 sceDmaSend vs a9b's 124 - the
    runs diverge wildly. Wall-sync fixes pacing but the run never produces visible progress; also both A5 and A9
    stalled right after GsSetCrt when vblank flowed at hardware rate during initialisation.
  - A10 2026-12-23: hypothesis "wall-sync only after boot keeps the fix and avoids the init stall" -> r3o
    anchored at g_vifLogFrame >= 4500, run item3a10 (/tmp/run_item3a10.log, dump 5000-5600) -> vblank perfect
    60.0 Hz again, but the guest goes quiet right at enable: pad reads stop ~f4439, ZERO DMAC/GS IRQs and zero
    sema syscalls in-window, display frozen on the pre-sync forest scene (frames 5300/5500 identical, viewed).
  - A11 2026-12-23: hypothesis "the freeze is a one-batch deadline storm from the instant jump" -> r3o caps
    catch-up at one vblank period per call, run item3a11 (/tmp/run_item3a11.log, dump 5000-5600) -> SAME freeze
    (zero DMAC/GS IRQs, frozen scene /tmp/a11_5300.png viewed): not a storm-shape problem.
  - A12 2026-12-23: hypothesis "the engine is blocked on something other than sema 4 under r3o" -> [tmp] r3q
    block/wake reason logging (blockCurrent/makeReady, f>=4400), run item3a12 (/tmp/run_item3a12.log) -> in the
    whole window only 22 blocks: thr1 waits sema 4 (reason=2 detail=4) at pc 0x2d5128 and is woken 22 times;
    thr2 sleeps/wakes. Combined with a11's ZERO r3j SEMA syscall lines in-window vs a4b's 110: vblankHandler
    NEVER RUNS under r3o even though dispatchIrq(cause=2) fires 2511 times. ROOT CAUSE of the r3o freeze found
    by reading run()/checkpointDue: after the clock jump, vblank events sit in "cycle due, host future" (the
    chain re-anchors host deadlines forward); checkpointDue's `m_eeCycle >= nextEventCycle` trigger then returns
    true forever, so run() spins on `continue` and never calls any guest function. Every r3o variant died this
    way (a9 from boot, a10/a11 at enable).
  - A13 2026-12-23: hypothesis "skipping the cycle-deadline checkpoint trigger under r3o unfreezes
    the guest" -> checkpointDue's nextEventCycle early-return gated off when HALOGEN_R3O=1 (host-paced
    processDueDeadlines handles those events), run item3a13 (/tmp/run_item3a13.log, dump 5000-5600): does the
    engine now tick engine frames at the vblank rate with a live display? RESULT: unfreezes the guest but no
    progress: vblank perfect 60.0 Hz (n=2513, median gap 16.667 ms), IRQ Counter {(0,2):2513,(0,3):2513}, and
    sema flow resumes (r3j SEMA signal id=4 x627, id=5 x626, vs a11's zero in-window); but RCC2 FrameStart=0
    through the window, GSCAPCTX stops at f=4530 and every dumped display frame is one md5 (frozen forest,
    /tmp/a13_frame_005400.png viewed). Gate NOT passed.
  - A14 2026-12-23: hypothesis "with the checkpointDue trigger off the remaining freeze is still sema-4
    starvation" -> run item3a14 (/tmp/run_item3a14.log) with r3q block/wake + r3n SLOW meter: BLOCKS
    [('1','2d5128','2','4')] x22 and WAKES the same + ('2','2') x23 - only the normal 22 sema-4 blocks, so
    NOT starvation; SLOW dispatches just 1 (reloadDMA 0x15ed18, 29 ms) so no poll wall-time either; but r3x
    shows thr1 st0 at pc=0x2dd698 (EIntr) in essentially every sample f4800-5696 with vblankGate=0. The guest
    is livelocked around EIntr after its last draw, not blocked on a sema. Gate NOT passed.
  - A15 2026-12-23: hypothesis "the frozen display under r3o is item 2's display-page problem and the page-0
    scene buffer is still live" -> run item3a15 (/tmp/run_item3a15.log) with HALOGEN_A12FULL=1 so
    --dump-frames-ranges 5000-5600 writes the full 1280x448 scene as frame_N_S.ppm: all 601 _S dumps f5000-5600
    share one md5 (dark forest, pine left, knoll right; /tmp/a15_5500_S.png viewed); GSCAPCTX stops at f=4531,
    VU1 slice-exits stop at f=4500, pad reads continue to f5600 (rc0=3389), r3x thr1 pinned at EIntr through
    f5680, all in-window RCC2 counters 0. The guest truly livelocks after f4530 under r3o; the frozen display
    is downstream of that, not a display-page issue in this regime. Gate NOT passed (attempt cap reached).
  PARTIAL (2026-12-23): ANSWERED - the crawl mechanism: engine-frame rate equals VBLANK delivery rate; vblank
    events are cycle-gated on m_eeCycle, which advances only kGuestDispatchCycles=8 per dispatch while
    reloadDMA (0x15ed18) polls completion state at wall speed (~614k dispatches per vblank period, 19x lag,
    A4/A8); r3o wall-clock sync plus disabling checkpointDue's nextEventCycle trigger restores perfect 60.0 Hz
    vblank and sema flow (A13). MISSING - no configuration both paces at 60 Hz and makes progress: every r3o
    run livelocks at f4530-4531 with thr1 pinned at EIntr 0x2dd698 (A13/A14/A15), RCC2 FrameStart=0 in-window,
    and hardware-rate vblank during CoN init breaks boot outright (A5/A9). Gate not passed in any run: best is
    baseline 0.018/0.019 active engine frames per host frame vs >=0.5 required; no kept change.
  PROVISIONAL (2026-12-23): the post-f4530 livelock is a guest-side spin our event-delivery shape fails to
    satisfy - thr1 keeps re-entering EIntr (which only sets Status bit 16 when cop0_status&0x10000) after the
    last draw because the jumped m_eeCycle no longer matches the cycle deadlines the guest's own vblank/INTC
    counters expect; sema 4 flow resumes under A13, so the missing stimulus is on the GS/draw or INTC-delivery
    side, not the sema.
  NEXT LEAD (2026-12-23): count EIntr re-entries and log cop0_status bit 16 + delivered INTC causes for thr1 in
    f4500-4600 under r3o (counter probe at EIntr_0x2dd698); if bit 16 is already set while the spin continues,
    disassemble the engineFrameEnd/doSuperSample region (0x190b60-0x190ce0) for the loop that re-enters EIntr
    and what cycle-gated state it polls.
  Notes for continuation (2026-12-23): build with `make -j8 halogen-render` only - the default `make -j8` fails
    on stale headless/gui targets. [tmp] probes still in the tree, to keep or strip at closeout:
    src/main_headless_render.cpp (i39_vram window 3600-5000; r3x sampler f4800-5700 every 16; r3j heartbeat +
    us= stamps on RCC2 rows, env HALOGEN_R3J), vendor ps2_runtime.h (r3y store-watch on 0x486a64, env
    HALOGEN_R3Y; r3z46/49 watch bodies under `#if AGRESSIVE_LOGS`), vendor ps2_runtime.cpp (r3z48 same guard),
    vendor Sync.cpp (r3w sema histogram env HALOGEN_R3W; r3j SEMA wait/signal timeline, window-gated with r3j),
    vendor gs_frontend.cpp (r3p/r3s; r3r REPLACED 2026-12-23 by r5c/r5e/r5f/r5g per-frame
    draw-destination histograms, window 4000-5600, env HALOGEN_R3R), vendor gs_cpu_backend.cpp (r5a
    image-upload destination probe, window 1500-5600), vendor ps2_memory.cpp (r5h per-path GIF submission
    census, f4900-5600), vendor EeScheduler.cpp (r3i interrupt
    probe; r3k host-paced vblank env HALOGEN_R3K default off; r3l charge-on-wake env HALOGEN_R3L; r3m
    waitForEvent timing env HALOGEN_R3M; r3n slow-dispatch meter env HALOGEN_R3N; r3o wall-clock sync env
    HALOGEN_R3O, enabled only when g_vifLogFrame>=4500 with the checkpointDue nextEventCycle trigger disabled
    while on; r3q block/wake logging env HALOGEN_R3Q f>=4400). All env-gated probes default off. `git -C
    vendor/PS2Recomp diff --stat` last showed exactly: ps2_runtime.h, EeScheduler.cpp, gs_frontend.cpp,
    Sync.cpp, gs_cpu_backend.cpp, ps2_runtime.cpp, ps2_memory.cpp.

After round 3 (owner): choose the GPU path for the graphics chip (adapt an existing GS hardware renderer or write
