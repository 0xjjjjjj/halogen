# PS2 quirks: leads from other PS2Recomp ports (2026-12-25)

Owner research, checked against our vendor runtime where noted. Each lead names the item it may serve.

## Item 14 (wrong texture data at character creation)

1. **CD reads complete instantly (closed for item 14, 2026-12-25: sources match PCSX2; CoN streams via the paced sceCdStRead).** Our `sceCdRead` stub (`Stubs/CD.cpp`) copies sectors into RDRAM inside the
   call; a real drive takes milliseconds and completes later. Sub Rebellion's port found that unpaced CD reads
   "replaced 3D data while still in use" and made VU1 kick garbage packets; limiting CD requests to 4 per
   displayed frame fixed it. This fits our symptom: texture pages hold other Kelethin asset bytes, and PCSX2's
   blocks appear nowhere in our VRAM (the source buffer was overwritten before its upload). Test: does the
   EE-RAM buffer feeding the page-14144 PATH3 upload match PCSX2's `eeMemory.bin`, and does adding CD latency
   (complete reads on a later vblank, or N sectors per frame) fix the page?
2. **VIFcodes inside a split DIRECTHL image.** Sub Rebellion fix 5: VIFcodes between DIRECTHL pieces of an open
   GIF IMAGE were taken as pixel data, shifting a 4-bit texture by 8 bytes. Our `ps2_vif1_interpreter.cpp`
   carries a pending PATH2 image across DIRECT/DIRECTHL (`m_vif1PendingPath2DirectHl`); check the same case.
3. **CT32 upload, T8 sampling.** Normal practice (DownHill port notes): a PSMT8 texture of 2w x 2h is uploaded as
   PSMCT32 w x h pre-swizzled and read back with PSMT8 addressing. Correct only if VRAM is one shared swizzled
   store (write CT32 page/block/column, read T8). A per-format cache or a skipped swizzle garbles exactly these.

## Item 19 (gameplay runs ~1.5 vblanks/s)

4. **VBlank catch-up.** In PS2Recomp, a VBlank fires only when both its host time and its EE cycles have passed,
   so a slow EE means slow motion. miguel-apereira/PS2Recomp PR #17/#18/#31 add VBlank catch-up (fire at host
   time, drop frames) and clock catch-up (move the EE clock, timers and COP0 Count forward). Our fork has
   neither (no `CatchUp` in `EeScheduler`). This doesn't make work cheaper, but it shows which side limits us.
5. **IOP stepping.** Sub Rebellion found the IOP run for one cycle every 8 EE cycles, about 20% of the game thread.
   Ours already batches it (`kIopBatchEeCycles = 2048`), so this one is done.
6. **Async GS.** Sub Rebellion moved GIF packets and uploads to a queue drained by a GS thread (operations that
   need results wait; CSR polls don't). Vblank rate went from 4/s to 10-35/s on 2 cores. Our CPU GS rasterizes
   on the game thread (band workers help big primitives only).
7. **VU1 pipeline scan.** Same fix as the vu1speed agent's commit gate (Sub Rebellion fix 12). Remaining cost
   is FMAC exact rounding in `long double`, the same as ours.
8. **Cycle budget per vblank.** Rogue Galaxy's port: scenes need 1.1-1.3 vblanks of EE cycles at 60 fps; the game
   times frames from EE timer 0, so the clock model decides game speed. Worth checking which timer CoN reads.

## Correctness (VU1 branch rule, item 8 follow-up)

9. **Old-VI rule with exceptions.** Hardware: a conditional branch right after an integer op that writes its VI
   sees the old value. PCSX2 exempts writes by flag instructions (FCAND, FCOR, FCGET, FMAND and similar) and
   branches whose own pair stalled; JR/JALR never use the old value. Our item 8 fix turned the rule off for all
   branches (`HALOGEN_VU_BRBACK`); the exact rule with these exemptions is likely the correct form. Racjin's
   port saw JR with the old rule run the wrong routine; the SotC decomp saw FCOR then IBNE take the wrong path.

## VIF unpack (item 7 follow-up)

10. Reported console behaviour (ARMSX2fi PR #1, unverified): mode 1 (offset) writes the result back to ROW like
    mode 3; fill writes (CL < WL) apply mode and mask; MASK applies only when the UNPACK m bit is set; V4-5 has
    its own path in offset/difference modes. WL = 0 means 256 (PCSX2).

## Sources

- Sub Rebellion recomp: https://github.com/zmitani17-sbd/sub-rebellion-underwater-unit-recomp
- VBlank / clock catch-up: https://github.com/miguel-apereira/PS2Recomp/pull/17 and /pull/31
- Rogue Galaxy cycle budget: https://github.com/victor-takai/rogue-galaxy-recomp/pull/139
- Old-VI exemptions: https://github.com/TheRealestNwah/sotc-decomp/issues/4967
- VU docs (old-VI rule): https://wiki.pcsx2.net/PCSX2_Documentation/PS2_VU_(Vector_Unit)_Documentation_Part_1
- CT32 upload / T8 read: https://github.com/Pedroj-64/DownHill-Port-PC/blob/master/docs/en/formats.md
- VIF unpack console notes: https://github.com/Thalyson42/ARMSX2fi/pull/1
- PCSX2 unpack: https://github.com/PCSX2/pcsx2/blob/master/pcsx2/Vif_Unpack.h

## From Open-Champions' Return to Arms port (read-only evaluation, 2026-12-25)

Same engine family (Snowblind), MIT-licensed, agent-written; checked against the Play! emulator only, not PCSX2.
Nothing copied; leads only.
11. **MSCAL ordering, failure case to test.** They also defer MSCAL, but only let STCYCL and FLG UNPACKs aimed at
    the output strip (+0x80 and up) go ahead of the program; letting every double-buffer UNPACK pass broke set-up
    programs (the next packet overwrote input not yet read). Check our sync-point rule for that case.
12. **Audio without IOP emulation (item 20).** They replace SIF RPC with native services: SDRDRV (0x80000701, one
    RPC per LIBSD call), a native rewrite of the game's HELLO.IRX stream driver (commands 0x10-0xC0, 6 ms timer,
    three stream rings) and a small SPU2 (48 voices, ADPCM, ADSR, Gaussian, no reverb). HELLO.IRX is the module
    our item 20 stalls on; diff CoN's HELLO.IRX command table against theirs first.
13. **VU1 number model.** Host float with round-toward-zero and flush-to-zero, clamp on input, flush on output (no
    long double) matched Play! for this engine family; if PCSX2 agrees, our exact FMAC path can go and ahead-of-time
    VU1 translation (theirs: flag-liveness pruning, 9 ms to 3.5 ms a frame) is worth reopening.
14. **Timing.** A virtual clock (4 EE cycles per call or backward branch, vblank every 4,920,115 virtual cycles,
    IOP replies on the same clock) with real-time pacing only in the video sink: deterministic, and game speed
    equals host speed up to the cap. An alternative to catch-up.
15. **Their own MPEG-2 decoder** (a fallback for item 21) and an HLE of the game's DMA frame-send.

## From ai-recomps/ChampionsOfNorrath_Recomp + BozoEngine (read-only evaluation, 2026-12-25)

A native CoN port (MIT), far ahead on playability; its reference is a PS2Recomp-fork build, not PCSX2, so treat
these as leads to verify. Nothing copied.
16. **FPU add.s/sub.s:** one guard bit, then truncate; denormal operands are zero in every op and compare. Ours
    (`ps2_fadd`/`ps2_fsub`, `ps2_runtime_macros.h`) round to nearest and keep denormals.
17. **libm:** they replace only sqrt (soft double) and the float kernels (`__kernel_sinf/cosf`,
    `__ieee754_rem_pio2f`); pow, atan2, sin, cos, exp, log, floor, ceil run as the game's own newlib. Our stubs now
    use the right ABI (vendor 54e3e2a); running the game's own code instead is the more faithful option.
18. **DVD9 layer 1:** 103 of 744 files (levels in BG/DATA, e.g. FAYDARK1.TEX) are only on layer 1; a plain search
    must return layer 0's copy. Our `sceCdLayerSearchFile` treats the disc as single-layer (`main_headless_stubs.cpp`).
19. **Loading:** `texCacheData` (0x1727e0) waits on a cache only a real GS frees; `waterStep` (0x187798) keeps data
    in $sp across interrupts; `smoothPatch` (0x178840) costs ~10 ms on lava fields.
20. **Memory card:** `sceMcOpen` must return fd 0 or saves fail with "data corruption"; report one card only.
21. **Pacing:** virtual clock, real time charged at `drawWaitFinished` (0x15faa0) so the vblank comes due.
22. **Native draw hooks** (fast mode): drawWorldPolyset 0x179c00, drawWorldObject 0x1793b8, modelDraw 0x16b21c,
    modelDrawEffect 0x16bc34, modelDrawShadow 0x16ab70, drawWaterPatch 0x179010, drawTrails 0x185424, drawPS
    0x185c38, fontPrint 0x173958; meshes decoded once from the stored VIF packets; textures from the .TEX lumps.
23. **Sound:** the disc's SDRDRV/LIBSD/HELLO IRX statically translated (R3000 to C++), libsd bound to a native mixer.
24. **VU1 test:** program at 0x12D8-0x1320, four `SQI (vi2++)` then `IBNE vi3, vi2` with vi3 = 251 must end with
    vi2 = 256 (exoteric33/ps2-native-recomp tests/test_vu_regression.cpp).
