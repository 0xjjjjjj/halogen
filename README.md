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

## Status (2026-12-29)

| | |
|---|---|
| **Speed (desktop, Windows, enhanced mode)** | Kelethin and the orc cave hold **60 engine fps** (EE ~8 and ~12 ms per frame). Linux 60 in every loadable save. Laptop (i7-9750H) ~18-29 ms per frame in Kelethin, a steady 30. |
| **Gameplay** | All 26 loadable save slots reach play mode (the disc's second layer is merged into the virtual disc). |
| **Enhanced renderer (Vulkan)** | Textures, lighting, HUD, characters with skinning and env shine, fires and particles, water, heat shimmer done on the GPU, glow sprites, widescreen cull. Character blob shadows. F9 or holding SELECT switches to the original picture (paraLLEl-GS) with a short crossfade; paraLLEl keeps drawing while hidden on desktop GPUs, so the switch is instant. |
| **Sound** | Native SPU2-style mixer: music, ambience and sound effects (on by default on Windows). Cutscene music and dialogue play (CoN has no PSS movies). No reverb yet. |
| **Native layers** | VU1 (21 programs, exact), VU0 skinning, IOP services, engine draw lists, frame pacing and the engine's 30/60 mode switch, all checked against the interpreters. |
| **Engine portability** | Hooks are resolved from instruction signatures (`profiles/<ELF>.json`); a first cross-game scan of the Demon Stone prototype matched ~9%, fuzzy matching is next. |

Every native layer is gated on determinism: deterministic frames must be byte-identical to the interpreted path
(`tools/regress.sh` runs that, the replay tests, save-load smokes and a Windows smoke in one command).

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

Profile-guided Windows build (gcc, item 43). The profile is game-derived and lives in the gitignored
`pgo-data/`; regenerate it after code changes (stale functions fall back to the plain build's code):

```bash
make winhost-pgo-gen     # instrumented exe in build-winhost-pgogen
make winhost-pgo-train   # Kelethin and cave walks (tools/pgo_train.sh; desktop, or PGO_HOST=sleeperblade)
make winhost-pgo         # optimized exe in build-winhost-pgo (PGO_BUILD=... for another dir)
```

## Bring your own disc (release builds)

A public release holds only halogen's code; the recompiled game is built on the user's machine.

- **Game module.** `-DHALOGEN_GAME_MODULE=ON` builds the generated code as `halogen-game.dll` / `.so` /
  `.dylib` instead of linking it into each host. The module exports one C function,
  `halogen_game_module_info()` (`include/halogen_game_module.h`): ABI version, C++ library,
  `sizeof(R5900Context)` and `sizeof(PS2Runtime)`, and the dense function table. At startup the host
  (`src/game_module/loader.cpp`) loads the module from `$HALOGEN_GAME_MODULE`, else next to the exe,
  else the build directory, checks those fields and hands the table to the runtime; dispatch stays a
  table load and an indirect call. Generated code calls back into the runtime (about 360
  `PS2Runtime::`, `ps2_stubs::`, `ps2_syscalls::` functions) through symbols the exe exports:
  `-rdynamic` on Linux, and on Windows a `.def` generated from `libps2_runtime.a`
  (`tools/byod/gen_exports.py`) plus the exe's import library, which the module links. On Linux the
  module exports only its entry (version script), so calls between generated functions bind directly.
  The default (`OFF`) is the static build, unchanged. `halogen` and `halogen-headless` stay static-only.
- **Windows toolchain.** The release exe is built with llvm-mingw (libc++), and the module must use the
  same C++ library, so setup uses llvm-mingw only (pinned 20261215, SHA-256 checked); MSVC and gcc-mingw
  are rejected. `make winhost-mod-configure winhost-mod-build` builds both in `build-winhost-mod`.
- **Setup** (`tools/byod/halogen_setup.py`, Python standard library only; Windows releases carry the
  embeddable Python): extracts both layers of an ISO (or takes an extracted folder), checks the ELF
  against `tools/byod/games.json` (hashes only), runs the shipped `ps2_recomp` with the shipped config,
  compiles the module (same flags as CMake: `-O1 -fwrapv -fno-strict-aliasing`, `-ffp-contract=off`
  on ARM), and writes `play.bat` / `play.sh` and `cards/`.
- **Release.** `make release-windows` (and `release-linux`; `release-macos` is a stub) assembles the
  host, runtime headers, import library, recompiler, config, profile, setup and licences, then runs
  `tools/release_check.py`, which fails on generated code, objects, disc or save files, game symbol
  names, thousands of game function addresses (compiled game code) or byte runs shared with the ELF.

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
| `HALOGEN_CLASSIC_WARM=0\|1` | paraLLEl-GS draws every frame while the Vulkan picture is shown (instant switch). Default 1, 0 on laptop and integrated GPUs (it then idles and warms in a few frames). |
| `HALOGEN_CLASSIC_HOLD_MS` / `_FADE_MS` | Hold time of SELECT that switches pictures (500; 0: SELECT only reaches the game) and the crossfade length (200; 0: a cut). |
| `HALOGEN_HUD_UPSCALE=1` | Enhanced HUD textures upscaled 4x (Scale2x twice) and drawn bilinear. |

### Saves

With `--load-save CARD:SLOT` the game runs on a temp copy of the card and writes there. The
host mirrors every file the game writes into **`CARD-saved/`** next to the source card (same
`mc0/` layout) every 2 s and once more when the game stops, and prints that path once; the
source card itself is never modified (it may be a test oracle). On Windows and Linux alike.

The windowed Windows host without `--mc-root` / `--load-save` keeps its card in **`cards/`
next to the exe** (`cards/mc0`, seeded from the empty-card fixture when available), so saves
made while playing persist between sessions instead of vanishing with a temp folder.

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
