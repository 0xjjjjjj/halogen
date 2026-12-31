# halogen: Champions of Norrath, native (bring your own disc)

This archive holds only halogen's own code: the host program, the PS2Recomp runtime and recompiler,
configuration and the setup tool. It contains no game code and no game data. Setup builds the game
part on your machine, from your own disc.

Supported disc: Champions of Norrath (USA), SLUS-20565. Setup checks the game's ELF against a hash
list and stops with a message for any other disc.

## Setup (Windows)

1. Unzip this folder somewhere with about 15 GB free (the disc is extracted next to the program).
2. Make an ISO of your disc (a dual-layer DVD-9 image is fine), or extract it to a folder.
3. Run, in this folder:

   ```
   setup.bat "D:\path\to\Champions of Norrath (USA).iso"
   ```

Setup then:

- extracts both disc layers to `disc\` and `disc-layer1\`;
- verifies the game ELF (SLUS_205.65) by SHA-1;
- recompiles it with `recomp\ps2_recomp.exe` and `recomp\champions-of-norrath.toml`;
- compiles the result into `halogen-game.dll` with llvm-mingw. If no llvm-mingw clang++ is installed,
  setup downloads the pinned release (llvm-mingw 20261215, about 190 MB) from GitHub once, checks
  its SHA-256 and keeps it in `toolchain\`. MSVC and gcc-mingw cannot build the module: it must use
  the same C++ library (libc++) as the host exe;
- writes `play.bat`, `play-original.bat` and a `cards\` folder for memory card saves.

Setup prints how long each step took. Building takes several minutes on a desktop CPU.
Options: `--jobs N` (parallel compiles), `--cxx PATH` (an llvm-mingw clang++), `--no-download`,
`--keep-build` (keep the generated code in `build\`), `--install DIR` (install elsewhere).

## Play

`play.bat` opens a window and boots to the title screen (controller supported; F9 or holding SELECT
switches between the enhanced and the original picture). `play-original.bat` runs the exact
original graphics path. Saves are written to `cards\mc0\`. Arguments pass through, e.g.
`play.bat --load-save CARD:SLOT` for a folder card holding `mc0\`.

## Linux and macOS

`setup.sh` does the same with the system compiler (g++ or clang++; on macOS the Xcode command line
tools) and writes `play.sh` / `play.command`.

## Licences

halogen's code is MIT; the PS2Recomp runtime is GPL-3.0, so this program as distributed is GPL-3.0.
paraLLEl-GS is LGPL-3.0. See `licenses\`. The embedded Python (`python\`) is under the PSF licence.
