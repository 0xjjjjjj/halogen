# PS2Recomp port survey (queue round 5, item 1)

Date: 2026-12-23. Method: shallow clones of the two reachable repos into /tmp (ss-recomp, msae-recomp),
read directly; GitHub search API for the third. Clones are scratch; every link below is a permalink to the
GitHub repo.

Repo status at survey time:

| Port | Repo | Status |
|---|---|---|
| Saint Seiya: The Hades | github.com/matpdev/SaintSeiyaRecomp (branch `master`) | cloned, surveyed |
| MotorStorm: Arctic Edge | github.com/KushagraSingh78/MotorStormAEPS2Recomp (branch `main`) | cloned, surveyed |
| Spy vs. Spy | github.com/BookerRues9/spy-vs.-spy-static-recomp | **gone** - see section 3 |

Our open bugs the survey is filtered against: (a) frozen display page (scene buffer holds the world, the
displayed page never updates after the fade), (b) spikes from skinned meshes (charcreate character),
(c) reloadDMA/DMA-wait domination and the post-transition guest livelock.

---

## 1. Saint Seiya: The Hades (matpdev/SaintSeiyaRecomp)

Not PS2Recomp: a C static recompilation in the Tenkaichi3Decomp style (`generated/recomp`, 13,855 functions,
`tools/recomp/`), fully playable natively on Linux/Windows/macOS with music, voices and SFX.
Top-level status: [README.md](https://github.com/matpdev/SaintSeiyaRecomp/blob/master/README.md).

**EE timing and cycle model: none - wall clock.** COP0 Count is computed from `clock_gettime(CLOCK_MONOTONIC)`
scaled to 294.912 MHz ([port/runtime/cpu.c#L55-L70](https://github.com/matpdev/SaintSeiyaRecomp/blob/master/port/runtime/cpu.c#L55)).
A host timer thread fires vblank/hsync IRQs at real 59.94/50 Hz
([port/kernel/kernel.c#L310-L327](https://github.com/matpdev/SaintSeiyaRecomp/blob/master/port/kernel/kernel.c#L310),
`timer_main`); the recompiled code polls `rt_poll` at backward branches, which runs interrupts and a simple
priority preemption under one big lock (`maybe_preempt`,
[port/kernel/kernel.c#L215-L224](https://github.com/matpdev/SaintSeiyaRecomp/blob/master/port/kernel/kernel.c#L215)).
No instruction charging, no cycle budget: the guest either keeps up or runs at wall speed. Notable contrast
with our round-4 item 1 (instruction-count charging made the score worse and preceded the livelock).

**VSYNC and display flips (DISPFB): read GS memory once per vblank.** The display side never runs guest code;
it snapshots the enabled circuit's PMODE/DISPFB1/DISPLAY1/DISPLAY2/DISPFB2 registers at vblank into
`shown_priv[5]` ([port/gs/gpu_vk.c#L565](https://github.com/matpdev/SaintSeiyaRecomp/blob/master/port/gs/gpu_vk.c#L565))
and computes the presented rectangle from DISPFB FBP/DBX/DBY + DISPLAY size in `displayed()`
([port/gs/gpu_vk.c#L873-L944](https://github.com/matpdev/SaintSeiyaRecomp/blob/master/port/gs/gpu_vk.c#L873)).
Because the GS really rasterises into its own VRAM, whatever the game drew at DISPFB is on screen; there is no
separate scene-to-display feed problem of the kind we have. Screenshot path reads the same rectangle back
(`gpu_read_display`, [port/gs/gpu_vk.c#L1095-L1101](https://github.com/matpdev/SaintSeiyaRecomp/blob/master/port/gs/gpu_vk.c#L1095);
[port/gs/display.c](https://github.com/matpdev/SaintSeiyaRecomp/blob/master/port/gs/display.c)).

**VU1 execution: interpreter with hardware latency modelling + native translation.** The micro-mode
interpreter models FMAC result latency: Q (DIV/SQRT/RSQRT, 7 or 13 cycles), P (EFU, 11-54 cycles), and MAC/status/clip
flags visible 4 cycles after the FMAC that set them ("pipelined loops rely on that", e.g. FCAND reading the
previous vertex's CLIP); one cycle per pair, lower half before upper within a pair
([port/gs/vu_exec.c#L1-L19](https://github.com/matpdev/SaintSeiyaRecomp/blob/master/port/gs/vu_exec.c#L1)).
VU1 microprograms are additionally translated to C and compiled to cached shared objects (gcc/clang, keyed by a
hash of the reachable pairs; the game's own programs are pre-compiled at build time)
([port/gs/vu_jit.c#L1-L20](https://github.com/matpdev/SaintSeiyaRecomp/blob/master/port/gs/vu_jit.c#L1)).

**GS backend:** DMAC -> VIF -> GIF -> GS on its own host thread; a real Vulkan renderer via SDL3 GPU
([port/gs/gpu_vk.c](https://github.com/matpdev/SaintSeiyaRecomp/blob/master/port/gs/gpu_vk.c), shaders in
`port/gs/shaders/`) with texture-format expansion in `port/gs/texpack.c`, plus a software GS fallback
(`port/gs/gs.c`, `gs_display`). Widescreen is an HLE layer (`port/hle/widescreen.c`).

**IOP/SPU2:** LLE IOP MIPS interpreter (`port/iop/lle/`), CRI ADX music decoded in `port/iop/cri_adxi.c`, the
game's SSD/RSSD sound drivers interpreted and played on an emulated SPU2 with reverb
(`port/iop/lle/spu2.c`, `port/iop/rssd.c`), memory cards as folders (`port/hle/memcard.c`).

**Matches to our bugs:** nothing here fixes our frozen display page directly (their architecture does not have
that failure mode - the GS rasterises and the display is a vblank readback of VRAM, exactly the model our runtime
claims to implement). Two things are still relevant:
- Their VU1 latency model (Q/P result timing, CLIP-flag 4-cycle visibility) is a concrete hypothesis for the
  skinning spikes if CoN's vu1skin programs are pipelined loops - our interpreter executes pairs with no
  latency modelling at all.
- The wall-clock/no-charging + backward-branch poll scheduling is a working counterexample to cycle charging;
  it suggests our livelock class of bugs may be scheduler-timing-induced rather than guest-code-induced.

---

## 2. MotorStorm: Arctic Edge (KushagraSingh78/MotorStormAEPS2Recomp)

A PS2Recomp fork plus a hand-written runtime layer; the full game plays on Windows. The most useful artifact is
their bug knowledge base [BUG-Notes.md](https://github.com/KushagraSingh78/MotorStormAEPS2Recomp/blob/main/BUG-Notes.md)
(active bugs, unsafe flags, and 11 previously-fixed major bugs with root causes), plus
[docs/GRAPHICS_PIPELINE_SPEC.md](https://github.com/KushagraSingh78/MotorStormAEPS2Recomp/blob/main/docs/GRAPHICS_PIPELINE_SPEC.md),
[VU1_1C28_SPEC.md](https://github.com/KushagraSingh78/MotorStormAEPS2Recomp/blob/main/VU1_1C28_SPEC.md) and
[STATUS.md](https://github.com/KushagraSingh78/MotorStormAEPS2Recomp/blob/main/STATUS.md).

**EE timing and cycle model:** upstream PS2Recomp's EeScheduler cycle budget anchored to real time (their frame
pacing code comments say exactly this, [ps2_frame_pacing.cpp#L9-L12](https://github.com/KushagraSingh78/MotorStormAEPS2Recomp/blob/main/PS2Recomp/ps2xRuntime/src/lib/ps2_frame_pacing.cpp#L9)).
On top of it they unlock pacing: `vblankHz = targetFps * MSAE_VBLANKS_PER_FRAME` (default 2, PAL field flipping),
clamped 30-180 fps, and they moved `glDrainActiveOnRenderThread()` ahead of the `!capElapsed` check to fix a
render-thread pacer deadlock (BUG-Notes 3.8).

**VSYNC and display flips:** game side is a frame-end VSync/present orchestrator that polls D1/D2 CHCR, calls
`sceGsSyncV(0)` and the game's GS display-flip function
(GRAPHICS_PIPELINE_SPEC.md section 1 table). Runtime side ([gs_gl_backend.cpp](https://github.com/KushagraSingh78/MotorStormAEPS2Recomp/blob/main/PS2Recomp/ps2xRuntime/src/lib/gs/gs_gl_backend.cpp)):
- `MirrorVramWriteToFramebuffers` (#L5661) mirrors VRAM writes into framebuffer memory and flushes lazily at
  FBO bind (`BindFbo`/`resyncFboFromVram`), so GIF-path writes become visible on the display page; coalescing
  tiny transfers fixed FMV lag (BUG-Notes 3.7).
- `ResolveDisplayTexture` (#L8031) resolves the displayed page from DISPFB with a `freshGen` match - a stale
  generation no longer presents (part of the transition-ghosting/2x-split fix, BUG-Notes 3.5).

**VU1 execution:** JIT plus per-game HLE of specific microprograms with overlay handoffs
(`ps2_vu1_hle.cpp`, `ps2_vu1_hle_world.cpp`, `ps2_vu1_hle_veh.cpp`; VU1_1C28_SPEC.md documents one program in
full), differentially verified (`MSAE_VU1_HLE_DIFF=1`, millions of legs checked). An async VIF1 worker
(`MSAE_ASYNC_VIF1=1`) runs whole DMA chains (unpack + VU1 + XGKICK -> GS) off the EE thread with an explicit
ordering model and buffered DMAC completions flushed atomically at chain end
([ps2_memory.cpp#L143-L251](https://github.com/KushagraSingh78/MotorStormAEPS2Recomp/blob/main/PS2Recomp/ps2xRuntime/src/lib/ps2_memory.cpp#L143),
hooks declared in [Kernel/EeScheduler.cpp#L43-L45](https://github.com/KushagraSingh78/MotorStormAEPS2Recomp/blob/main/PS2Recomp/ps2xRuntime/src/lib/Kernel/EeScheduler.cpp#L43)).

**IOP/SPU2:** IOP emulator with `Spu2Synth` (dry stereo; reverb outstanding), SPU2 STATX DREQ gated on ATTR DMA
mode, IRXA/IRQINFO/ENDX guards (BUG-Notes 2 and 3.10).

**Matches to our bugs (their fixes, mapped):**
- **Skinning spikes / lost skinned data:** "Vanishing Vehicles" - `tryProcessScratchpadDma` ignored DMAC chain
  mode (`mode == 1`) for fromSPR/toSPR, dropping skinned vehicle positions/normals; and `VU1Interpreter::applyDest`
  lacked a `vf[0]` write guard so JIT fallback corrupted the hardwired (0,0,0,1) (BUG-Notes 3.3). Their fixed
  chain walker is at [ps2_memory.cpp#L2471](https://github.com/KushagraSingh78/MotorStormAEPS2Recomp/blob/main/PS2Recomp/ps2xRuntime/src/lib/ps2_memory.cpp#L2471).
  **Our tree differs:** `vendor/PS2Recomp/.../ps2_memory.cpp:1757` handles chain mode only for the *to*-SPR
  channel (`processToScratchpadChain`, :1861) and returns false for a from-SPR chain. If CoN streams skinning
  output through a from-SPR DMA chain, that path is silently unhandled here. (The NaN/Inf sanitisation they also
  cite - `fastNorm` on acc/vs/vt - our upstream merge already has as `normalizeOperand`,
  `vendor/.../vu/ps2_vu1_upper.cpp:39-44`; nothing to port there.)
- **Frozen display page:** their display pipeline never trusts one source of truth: VRAM writes are mirrored into
  framebuffer memory with lazy flush, and the display texture is resolved per-present with a generation match.
  Our runtime presents "what DISPFB names" from the scene buffer; A24 showed every guest->GS channel faithful, so
  the gap is in what our GS *does* with writes to/around the display pages during the transition - their
  `freshGen` + mirror design is the reference for closing it.
- **reloadDMA waits / livelock:** "Boot SleepThread Deadlock & Missing Textures" - they wired synchronous
  `INTC_VIF1` (cause 5) PATH3-upload IRQ dispatch and fixed IOP CDVD file search to walk the real ISO9660 PVD
  (BUG-Notes 3.11). **Our vendor has no `INTC_VIF1` string anywhere** (`rg -i INTC_VIF1 vendor/.../src/lib` = 0
  hits): VIF1-completion interrupts are not dispatched to the guest at all, which is exactly the class of
  missing-boot-step our AGENTS.md warns about. Also the pacer-deadlock fix (3.8) for any pacing work we do.
- **Garbled menu textures (PARKING):** their texture-cache correctness fix - VRAM writes invalidate the texture
  page cache and mark the CLUT dirty; indexed draws reload the CLUT when dirty (STATUS.md Run 2, GSCpuBackend).

Caveats: their fork's PS2Recomp base predates our `halogen-upstream-2026-12-20` branch; the VU1 HLE is
game-specific (MotorStorm's own programs) and only relevant to us as the pattern for the deferred
per-game-VU1-HLE item; several of their flags are documented as unsafe and default-off.

---

## 3. Spy vs. Spy (BookerRues9/spy-vs.-spy-static-recomp) - repo does not exist

`git clone https://github.com/BookerRues9/spy-vs.-spy-static-recomp` fails ("repository does not exist",
2026-12-23). `api.github.com/users/BookerRues9/repos` lists no such repository (their PS2 work is a PSP
framework, `PSPRecomp`), and GitHub repo search for "spy-vs.-spy-static-recomp" returns 0 results. The queue's
description ("SPU2, IOP fixes") could not be surveyed; if the owner has another location (fork, rename, local
copy), it can be added as a follow-up section.

---

## Concrete changes worth trying (each tied to one of our bugs)

1. **Spikes:** port MSAE's from-SPR DMA chain-mode handling into `vendor/.../ps2_memory.cpp:tryProcessScratchpadDma`
   (ours returns false for `mode==1` on 0x1000D000; theirs walks tags+payloads sequentially in SPR,
   ps2_memory.cpp#L2471ff). First step: log whether CoN ever starts a from-SPR chained DMA on charcreate.
2. **Spikes:** if (1) is clean, test the SS VU1 latency model - CoN's vu1skin programs may be pipelined loops
   whose CLIP/Q/P results our pair-at-a-time interpreter reads too early (port/gs/vu_exec.c header comment).
3. **Frozen display page:** study MSAE's `MirrorVramWriteToFramebuffers` + `ResolveDisplayTexture(freshGen)`
   design against our gs_cpu_backend presentation path; specifically what a real GS does with writes that land
   on the *other* DISPFB page while a scene is being built (our A20/A24 data: post-transition draws go to fbp0,
   dispfb flips between 280/350, display page never fed).
4. **reloadDMA/livelock:** add synchronous VIF1-completion (INTC_VIF1, cause 5) IRQ dispatch - our vendor has
   none; MSAE wired it for their boot deadlock (BUG-Notes 3.11) and buffers DMAC completions during in-flight
   chains (ps2_memory.cpp#L249-L251).
5. **Pacing (later, if we unlock fps):** MSAE's `ps2_frame_pacing.cpp` pattern - anchor the cycle budget to
   real time, derive vblankHz from target fps x vblanks-per-guest-frame, drain GS before the cap check.
6. **Garbled textures (PARKING):** MSAE texture-cache invalidation on VRAM writes + CLUT-dirty reload in the
   CPU GS backend.

Already in our tree (checked, no action): NaN/Inf operand sanitisation (`normalizeOperand` in
`vendor/.../vu/ps2_vu1_upper.cpp`), to-SPR chain mode (`processToScratchpadChain`).
