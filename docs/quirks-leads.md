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
