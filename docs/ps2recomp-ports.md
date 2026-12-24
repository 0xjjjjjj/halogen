# Other PS2Recomp ports: what they changed, and what matches our bugs

Survey for round 5 item 1 (owner, 2026-12-23). Sources at the end.

## Matches for our open bugs

**Character spikes (round 3 item 1, round 4 item 2).** Two documented MotorStorm fixes match, and both gaps exist in
our runtime:

1. **VU float semantics.** The PS2's VU and FPU have no Inf or NaN: an exponent of 255 is a large finite number and
   results clamp to +-max. MotorStorm's "festival selection white/grey polygons" were padding `0xFFFFFFFF` qwords
   reaching `MADDAbc` and producing stretched triangles; the fix clamps non-`vf0` inputs and accumulators to
   `[-FLT_MAX, +FLT_MAX]` (`ps2_vu1_jit.cpp`). Our runtime has PS2-correct conversion helpers
   (`ps2_to_double` / `ps2_from_double` in `ps2xRuntime/include/ps2_runtime_macros.h`) but nothing under
   `ps2xRuntime/src/lib/vu/` uses them, so VU1 does host IEEE math. Round 3 found "huge-exponent" lane-2 words in the
   character record, and A34 saw the spike fans disappear when vf01-04 and ACC were zeroed at the 0x60 kick: both fit
   exponent-255 values turning into Inf/NaN on the host.
2. **Scratchpad DMA chain mode.** MotorStorm's "vanishing vehicles": `tryProcessScratchpadDma` ignored DMAC chain mode
   for fromSPR/toSPR, "dropping skinned positions and normals" (`ps2_memory.cpp`). Ours
   (`ps2xRuntime/src/lib/ps2_memory.cpp:1757`) handles chain mode only for toSPR (`processToScratchpadChain`); a
   fromSPR (channel 0x1000D000) transfer in chain mode returns `false` and is not performed.

MotorStorm also fixed a missing `vf[0]` guard in `VU1Interpreter::applyDest`; our core resets `vf[0]` to (0,0,0,1)
(`ps2_vu1_core.cpp:1922-1925`), and upstream's 2026-12-20 merge carried a vf0 fix, so this one is likely covered.

**Frozen display page / waits (round 3 items 2-3, round 4).** MotorStorm wired up synchronous `INTC_VIF1` (PATH3
upload) IRQ dispatch to fix a boot `SleepThread` deadlock and missing textures, and paces VBLANK at
`targetFps * vblanks-per-frame` with field flipping. MotorStorm runs a real-time timer at 147.456 MHz BUSCLK so game
physics run 1:1. None of the ports documents a DISPFB-specific fix; Saint Seiya runs the GS on its own thread and
records/replays GS work (`SSTHEH_GSREC`, `--gs-replay`).

## Per port

**MotorStorm: Arctic Edge** (PS2Recomp, customised runtime, Windows x64, GPL-3.0). GS: OpenGL 3.3 `GSGlBackend`, async
GIF ring buffers, 1-4x resolution, 16:9, CPU fallback. VU0/VU1: x64 JIT plus an SSE2 HLE of one VU1 overlay leg
(`ps2_vu1_hle.cpp`, differential-verified against the JIT) and native skinning hooks at `0x286078`/`0x288718`. Audio:
SPU2 with 48 voices, ADPCM, 48 kHz, through Raylib. Its `BUG-Notes.md` is the most useful single file: exact PS2
blend (`/128`, not `/255`), CT24->CT32 aliasing, coalesced VRAM mirrors, SPU2 STATX/DREQ gating, scratchpad DMA, VU
clamping.

**Saint Seiya: The Hades** (own recompiler, MIPS to C, 13,855 functions). GS on its own thread; renderer is Vulkan
through SDL3 GPU (Metal with SPIR-V-Cross on macOS), with a slow software GS (`SSTHEH_GS=sw`). VU1 programs are
translated to native code ahead of time (`generated/vu/`). IOP: the game's own sound driver runs on an IOP MIPS
interpreter with an emulated SPU2 including reverb (`port/iop/lle/`); some SDK functions replaced natively
(`port/hle.txt`). 60 Hz with frame interpolation.

**Spy vs. Spy** (PS2Recomp, `ps2recomp-svs.patch` on upstream e563698, OpenGL 3.3, rated playable). IOP fixes:
module argc/argv, ioman file I/O, `sceSifSetDmaIntr`, RPC handlers on real IOP threads, `sceSifGetOtherData` (sound
banks were uploaded empty), 8 MB IOP RAM, `sceSifFreeIopHeap`, batched EE/IOP sync (2.5x faster). SPU2 emulated
under the real LIBSD/IOMGR drivers; no reverb yet.

## Changes worth trying here, in order

1. PS2 float semantics in VU1 (clamp, or route upper/lower float ops through the PS2 conversion): spikes.
2. fromSPR chain mode in `tryProcessScratchpadDma`: spikes (skinned data dropped).
3. INTC_VIF1 / PATH3 IRQ dispatch and VBLANK pacing as MotorStorm does: display page, waits.
4. Later: SDL3 GPU as in Saint Seiya, if paraLLEl-GS does not cover macOS; Spy vs. Spy's IOP list for audio.

## Sources

- https://github.com/KushagraSingh78/MotorStormAEPS2Recomp and its `BUG-Notes.md`
- https://github.com/matpdev/SaintSeiyaRecomp
- https://github.com/BookerRues9/spy-vs.-spy-static-recomp (patch description via
  https://github.com/boburning/portcove/issues/4941)
