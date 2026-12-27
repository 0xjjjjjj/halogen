# halogen

A native PC port of *Champions of Norrath* (PS2, NTSC-U `SLUS-20565`, Snowblind Engine), built on
[PS2Recomp](https://github.com/ran-j/PS2Recomp) static recompilation. The game's own MIPS code is
translated to C++ and compiled; the PS2 hardware around it is replaced piece by piece with native code,
each piece checked against the original before it becomes the default.

No game files are included. You need your own disc.

## Goal

The game at any resolution and frame rate, with two renderers you can switch between live:

- **Original:** the PS2's graphics path, reproduced exactly (paraLLEl-GS on Vulkan).
- **Enhanced:** a native Vulkan renderer that draws the engine's own draw lists: any resolution,
  widescreen, and room for modern features (texture packs, DLSS).

The PS2 version slows to a crawl in busy areas. Fixing that is the first priority.

## Status (2026-12-27)

| | |
|---|---|
| **Gameplay** | Boots straight into saved games (`--load-save`); Kelethin, Faydark and Gnomehub tested, 1 and 2 players. |
| **Speed** | Kelethin: about 2 engine fps at the start of round 5, now at the 60 fps cap on Linux with the CPU rasterizer off. The Windows host is about 5 fps; its GS feed is the next fix. |
| **Picture** | Character creation and the tested levels match PCSX2 (charcreate score 0.93). |
| **Enhanced renderer** | First steps: level geometry, objects and skinned characters draw on the GPU at any resolution and line up with the original to 0.000 px. No textures yet. F9 switches the live window (not yet tried by hand). |
| **Native layers** | VU1 microprograms (13 programs, exact), IOP modules and engine-level drawing run natively by default; the interpreters stay one switch away. |
| **Sound** | Not yet. |
| **Readable code** | 351 game functions rewritten as readable C++, each replay-tested against the generated code. |

Every native layer is gated on determinism: in deterministic mode its frames must be byte-identical to
the interpreted path before it becomes the default.

## How it fits together

```
SLUS_205.65 (your disc)
   |  ps2xRecomp (vendor/PS2Recomp fork)
   v
generated C++ (output/, not committed)  +  src/game/  readable rewrites of game functions
   |
   v
runtime (vendor/PS2Recomp/ps2xRuntime)
   EE scheduler, host clock (HALOGEN_HOSTCLOCK)
   VU1: native C++ per microprogram, interpreter fallback
   IOP: native module services (USBD, SDRDRV, HELLO, ...)
   GS:  CPU backend or paraLLEl-GS
   |
   +-- engine draw hooks (src/native/engine_draw.cpp): meshes decoded once from the game's packets
   |       |
   |       v
   |   enhanced Vulkan renderer (hosts/windows/gpu_draw.cpp)
   v
hosts: halogen-render (Linux reference, offscreen)  |  halogen-windows-host (window, controller)
```

## Build

Linux (Ubuntu 24.04):

```bash
git clone https://github.com/0xjjjjjj/halogen.git && cd halogen
git clone -b halogen-upstream-2026-12-20 https://github.com/0xjjjjjj/PS2Recomp.git vendor/PS2Recomp
# extract your disc to bin/disc/, build ps2xRecomp, then generate the game code:
vendor/PS2Recomp/build-recomp/ps2xRecomp/ps2_recomp configs/champions-of-norrath-upstream.toml
cmake -S . -B build-render -DCMAKE_BUILD_TYPE=Release -DRECOMP_DIR=$PWD/output/<generated dir>
make render
```

The generated code builds at `-O1` (`HALOGEN_RECOMP_OPT`). Use ccache: a full rebuild of the
generated code takes several minutes.

Windows (cross-built with mingw-w64 from Ubuntu, deployed to `C:\halogen-winhost`):

```bash
make winhost-configure winhost-build winhost-deploy
```

## Play

Windows: `play.bat` in the deploy folder (live window, controller, fast path). `play-original.bat`
runs the exact original path. Arguments pass through, e.g. `play.bat --load-save CARD:SLOT`.

Linux reference host:

```bash
build-render/halogen-render bin/disc/SLUS_205.65 --cd-root bin/disc --load-save SAVES:0
```

| Switch | Effect |
|---|---|
| `--load-save CARD:SLOT` | Boot into save SLOT (0-3) of a folder card CARD (holds `mc0/`), on a temp copy. |
| `--warp F:ZONE` | At frame F, request level ZONE (e.g. `faydark1`), as the debug warp menu does. |
| `--det-every N` / `HALOGEN_DET` | Deterministic mode: guest-cycle clock, byte-identical frames run to run. |
| `--dump-frames DIR` | Write frames as PPM. |
| `HALOGEN_HOSTCLOCK=1` | Guest time follows real time (60 vblanks/s); `=2` unthrottled. |
| `HALOGEN_ENGINE_DRAW=record\|replace` | Engine-level drawing: record meshes, or draw them natively instead of VU1. |
| `HALOGEN_GPU_DRAW=1` | Enhanced Vulkan renderer (Windows host); `HALOGEN_GPU_PRESENT=1` or F9 shows it. |
| `HALOGEN_GPU_DRAW_SIZE=WxH[,A,B]` | Enhanced render size, optional display aspect A:B. |
| `HALOGEN_NATIVE_VU=0` / `HALOGEN_NATIVE_IOP=0` | Fall back to the VU1 / IOP interpreters. |
| `HALOGEN_GS_NORASTER=1` | Skip the CPU rasterizer (speed measurements). |

## Verification

- **PCSX2 reference frames** (`docs/reference/`) score the picture.
- **Determinism checks** (`tools/grind_det_check.sh`): every native layer and rewrite must leave
  deterministic frames byte-identical.
- **Replay tests** (`halogen-grind-replay`): each readable rewrite in `src/game/` replays recorded calls
  of the original function and must match memory, registers and cycle charges exactly.

## Repository

```
src/            hosts' shared core, native layers (src/native/), readable rewrites (src/game/)
hosts/windows/  Windows host: SDL window, controller, paraLLEl-GS, enhanced renderer
include/        halogen_grind.h (rewrite helpers) and shared headers
tools/          grind pipeline, frame scoring, trace and draw-list tools
configs/        ps2xRecomp configs
docs/           engine research, native-layer designs (native-render.md, native-iop.md), work queue
vendor/         PS2Recomp fork (separate clone), paraLLEl-GS
```

Engine research from earlier phases (subsystem maps, Demon Stone debug types, VU1 extraction, GS dump
analysis) is in `docs/`; the previous README is kept at `docs/history/README-2026-12-11.md`.

## Licence

halogen's own code is MIT (`LICENSE`). Builds link the PS2Recomp runtime (GPL-3.0), so distributed
binaries are GPL-3.0. No game data is ever committed.

## References

- [PS2Recomp](https://github.com/ran-j/PS2Recomp): static recompiler (upstream)
- [paraLLEl-GS](https://github.com/Arntzen-Software/parallel-gs): Vulkan GS
- [ghidra-emotionengine-reloaded](https://github.com/chaoticgd/ghidra-emotionengine-reloaded): Ghidra EE extension
- [ps2tek](https://psi-rockin.github.io/ps2tek/): PS2 hardware documentation
- [N64 Recompiled](https://github.com/N64Recomp/N64Recomp): the pattern this follows
