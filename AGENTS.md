# AGENTS.md: halogen (Champions of Norrath PS2 recompilation)

Read this first. It is re-read after every context compaction, so facts here never need to be rediscovered.
For project history, architecture, and past decisions, read `CLAUDE.md` before any large change.

## Known facts (do not search for these again)

- **Game ELF:** `bin/disc/SLUS_205.65`. 32-bit MIPS ELF, not stripped. The rest of the disc is under `bin/disc/`.
  `bin/SLUS_205.65` (used by the recompiler configs) is the same file.
  Every LOAD segment maps **memory address = file offset + 0xFF000** (`readelf -lW`). Example: `lumpLoad__FPc` at
  0x165b30 is file offset 0x66b30. Do all hex arithmetic with `python3 -c`, never by hand.
- **Tools:** `nm bin/disc/SLUS_205.65` gives real names for `func_XXXXXX` addresses (e.g. 0x164f00 is
  `cdDirectoryLookup__FPcPiT1i`). Disassemble with `llvm-objdump -d --triple=mipsel --start-address=0x... --stop-address=0x... bin/disc/SLUS_205.65`.
  Do not write your own MIPS decoder.
- **Recompiled game code:** `output/champions-of-norrath-upstream/` (~16,150 generated `.cpp` files, from the
  upgraded recompiler). This is what CMake builds by default. Generated data: read it, never edit it.
  `output/champions-of-norrath/` is the old July output, kept for comparison only.
- **Main checkout:** `~/git/halogen`. `/tmp/halogen-dev` is an old scratch clone; do not build or edit there.
- **Build directories (CMake):**
  | Dir | Target | Type |
  |---|---|---|
  | `build-render` | `halogen-render` | Release |
  | `build-headless` | `halogen-headless` | RelWithDebInfo |
  | `build-gui` | `halogen-gui` | default |
  | `build-mingw` | `halogen-gui.exe` (Windows cross-build) | Release |
- **Runtime logs:** PS2Recomp's `RUNTIME_LOG` output (ELF loading lines, `Kernel/Stubs/CD.cpp` traces, DMA stub
  logs) only exists if the build was configured with
  `-DPS2X_ENABLE_RUNTIME_LOGS=ON`. Check `grep PS2X_ENABLE_RUNTIME_LOGS <builddir>/CMakeCache.txt` before
  concluding that something "never happens". Different build dirs may differ. The game's own debug text goes
  through `scePrintf` (`Kernel/Stubs/TTY.cpp`) and only prints with `-DPS2X_ENABLE_AGRESSIVE_LOGS=ON` (sic).
- **Run:** `cd build-render && ./halogen-render ../bin/disc/SLUS_205.65 --max-calls 100000`.
  Flags: `--cd-root`, `--dump-frames`, `--max-calls`, `--help`.
- **Python tests:** `python3 -m pytest tests -q` (88 tests). The `TestRealData` tests read `output/champions-of-norrath-upstream/`.
- **Upgrade history:** `docs/ps2recomp-upgrade/progress.md` (what changed, root causes found, current boot state).

## PS2Recomp (vendor/PS2Recomp)

- `vendor/` is not tracked by halogen's git. Required version: branch `halogen-upstream-2026-12` of the fork
  0xjjjjjj/PS2Recomp (upstream ran-j/PS2Recomp `main` as of 2026-11-24 plus halogen hooks: `replaceFunctionRange`,
  headless no-block `WaitSema`). Prefer upstream APIs (EE scheduler, IOP emulator) over re-adding old halogen hacks.
- Halogen's pre-merge vendor patches are in `docs/ps2recomp-upgrade/`. Re-apply one only when a test or boot run
  shows it is still needed, and note why.
- Never hand-patch generated code. If the recompiler output is wrong, fix `ps2xRecomp` and regenerate with
  `configs/champions-of-norrath-upstream.toml`.
- Stub ranges passed to `replace_range` are inclusive at both ends. Never let one stub's end address equal another
  function's start (this caused the gameLoop recursion bug). Check ends against `nm bin/disc/SLUS_205.65`.
- **halogen-render's stub table is the `replace_range` list in `src/main_headless_render.cpp`.**
  `applyHeadlessStubs()` in `src/main_headless_stubs.cpp` is never called; editing its table changes nothing.
  The stub *functions* in `main_headless_stubs.cpp` are used (the render file includes it).
- After a fix, verify with numbers from a run (`grep -c GsSetCrt`, SP values on `dispatch:` lines), and compare
  with the previous run. Do not explain away a metric that did not change.
- Game file access: `sceCd*` calls in the generated code go to `ps2_stubs::` in
  `vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel/Stubs/CD.cpp` (reads the host disc folder directly),
  not to the IOP emulator's `iop_cdvd.cpp`.
- `!!!!!!lump not found` prints about twice at boot in a healthy build (the 134 per run seen earlier came from the
  gameLoop re-init bug re-running init). It is a real open problem (likely related to the black frames), but it is
  not the cause of boot loops.
- Network access is available: let CMake FetchContent download raylib/imgui. Do not create offline stubs.
- You cannot commit (`.git` is read-only in the sandbox). Leave work in the tree; the user or Claude commits it.

## Traps (each of these has already cost a session time)

- **Finding code:** one generated function per file, `<symbol>_0x<addr>.cpp` (e.g. `ls output/champions-of-norrath-upstream | grep _0x165b30`).
  An address inside a function is a `label_<addr>` in the containing function's file.
- **Not game code:** calls to `ps2_stubs::` or `ps2_syscalls::` in generated code are PS2Recomp C++ in `vendor/`.
- **Strings:** the game builds string addresses at runtime ($gp-relative or split `lui`/`addiu`), so grepping
  generated code or the ELF for a string's address finds nothing. To find who prints a message, log `$ra` in the
  print stub (`scePrintf` in `Kernel/Stubs/TTY.cpp`) during a run.
- **Capped logs are not counts:** DMA stub logs stop after 64 lines, `scePrintf` after 200 ("suppressed").
- **Run logs are large** (MBs with logs on). Always `> /tmp/run_<name>.log 2>&1`, then `grep -c` / `head`. Keep
  the previous run's log for before/after comparison. Two threads write stderr, so lines can interleave: match by prefix.
- **Before chasing an error message,** check whether it also appears in a known-good run.
- **Stale premises:** if a run contradicts the prompt or this file, say so with the numbers and follow the evidence.
- **No lead without a run:** if a theory has not been confirmed by a run within about five steps, write down what
  would confirm it, and run that.
- **Temporary instrumentation in `vendor/`:** tag it `// [tmp]`, and before finishing confirm that
  `git -C vendor/PS2Recomp diff --stat` shows only intended changes.
- **zsh:** never pass `-r` to `rg` (it means *replace*; `rg` is already recursive). Quote tokens that start with `=`
  (`echo ===` fails). If the sandbox rejects a command, do not retry variants; write to a new filename instead.

## Building: keep the machine usable

- **Always build with `make -j8`, never `-j$(nproc)`.** This machine has 28 threads; a full-parallel build of the
  recompiled code exhausts RAM and freezes everything else, including this session.
- Pipe build output through `tail -30` (or `grep -E 'error|warning'`); full build logs flood your context.
- Prefer rebuilding one target in one build directory over reconfiguring or rebuilding all of them.

## Debugging inside the Codex sandbox

- **gdb does not work here.** The sandbox blocks `ptrace` (`ptrace: Operation not permitted`). This is the Codex
  sandbox, not WSL; do not retry gdb.
- Debug with logging, counters, and signal handlers instead. If a backtrace is essential, stop and ask the user to
  run gdb outside the sandbox.

## Working with large files

- Never `cat` large source or generated files. Use `rg`, `sed -n 'START,ENDp'`, or `head`/`tail` on the region you need.
- Keep command output short; large outputs trigger compaction and you lose working detail.
