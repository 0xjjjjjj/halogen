# AGENTS.md: halogen (Champions of Norrath PS2 recompilation)

Read this first. It is re-read after every context compaction, so facts here never need to be rediscovered.
For project history, architecture, and past decisions, read `CLAUDE.md` before any large change.

## Work queue (read before doing anything)

**`docs/QUEUE.md` is the plan.** Work its top unchecked item, follow its rules, and keep going down the queue:
tick or PARTIAL+PROVISIONAL each item, then start the next one. Stop only for the reasons in rule 4a.
Rendering work is measured with the owner's scorer (`halogen-score`, rule 3a) and logged in `docs/results.tsv`;
never edit or reimplement the scorer. Side findings go in `docs/PARKING.md` as one line each, never into the current
task. After a compaction, re-read the queue's top item before continuing.

## Known facts (do not search for these again)

- **Never background a run** (`nohup`, `&`, `setsid`): the Codex sandbox kills it when the launching command
  ends, often seconds in, with a truncated log. Run it in the foreground with `timeout` and wait on it with
  `write_stdin`. Lost runs this way: i20 (2026-12-21), i43, i43b and a Python render (2026-12-22).
- **Poll runs with short waits** (`write_stdin` yield of 30 s or less). Several runs died at ~f1100 during
  long polls on 2026-12-22 while short-poll runs survived.
- **Game ELF:** `bin/disc/SLUS_205.65`. 32-bit MIPS ELF, not stripped. The rest of the disc is under `bin/disc/`.
  `bin/SLUS_205.65` (used by the recompiler configs) is the same file.
  Every LOAD segment maps **memory address = file offset + 0xFF000** (`readelf -lW`). Example: `lumpLoad__FPc` at
  0x165b30 is file offset 0x66b30. Do all hex arithmetic with `python3 -c`, never by hand. `addiu`/`lw`/`sw`
  immediates are sign-extended (`sx16 = lambda i: i - 0x10000 if i & 0x8000 else i`). Prefer logging the real
  value at runtime over computing it.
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
- **PGO Windows build (item 43):** `make winhost-pgo-gen` (instrumented, `build-winhost-pgogen`),
  `make winhost-pgo-train` (walks on the desktop, or `PGO_HOST=sleeperblade`; gcda files to the gitignored
  `pgo-data/profile`), `make winhost-pgo` (`build-winhost-pgo`). CMake switch `-DHALOGEN_PGO=gen|use`,
  `HALOGEN_PGO_DIR`; empty is the plain build. Never commit `pgo-data/` (game-derived). Retrain after large
  code changes: a stale profile is safe but loses gain. Each build is 35-50 min (long poles: unity_263 with
  the 8 MB sub_011ADC68, unity_239 with register_functions.cpp); training is ~22 min (two 600 s walks, pads
  keyed to engine frames because the instrumented EE runs ~18 efps). Code a training walk never reaches is
  size-optimized: if a new scene dips on the PGO exe only, train on it.
- **Runtime logs:** PS2Recomp's `RUNTIME_LOG` output (ELF loading lines, `Kernel/Stubs/CD.cpp` traces, DMA stub
  logs) only exists if the build was configured with
  `-DPS2X_ENABLE_RUNTIME_LOGS=ON`. Check `grep PS2X_ENABLE_RUNTIME_LOGS <builddir>/CMakeCache.txt` before
  concluding that something "never happens". Different build dirs may differ. The game's own debug text goes
  through `scePrintf` (`Kernel/Stubs/TTY.cpp`) and only prints with `-DPS2X_ENABLE_AGRESSIVE_LOGS=ON` (sic).
- **Boot check (use this for every before/after comparison):** `make boot-check LABEL=<what-changed>`.
  It builds with `-j8`, runs 25 s, and prints one table (frames, non-black, GsSetCrt, gs_kick_lines (capped log, a floor), display_fbp,
  lump-not-found, exceptions, SP range, top dispatch PCs) next to the previous run. Logs are kept in
  `build-render/runs/` (survives reboots; `/tmp` does not). `make render` only builds. Do not write your own
  grep pipelines for these metrics.
- **Run:** `cd build-render && ./halogen-render ../bin/disc/SLUS_205.65 --max-calls 100000`.
  Flags: `--cd-root`, `--dump-frames`, `--max-calls`, `--help`.
- **Python tests:** `python3 -m pytest tests -q` (88 tests). The `TestRealData` tests read `output/champions-of-norrath-upstream/`.
- **Upgrade history:** `docs/ps2recomp-upgrade/progress.md` (what changed, root causes found, current boot state).
- **Function grind:** hand-written replacements for generated functions live in `src/game/*.cpp`; the loop, tools
  and commands are in `docs/grind/README.md`. `HALOGEN_GENERATED_ONLY=1` runs without them.

## PS2Recomp (vendor/PS2Recomp)

- `vendor/` is not tracked by halogen's git. Required version: branch `halogen-upstream-2026-12-20` of the fork
  0xjjjjjj/PS2Recomp: upstream ran-j/PS2Recomp `main` as of 2026-12-20 merged into the halogen hooks
  (`replaceFunctionRange`, headless no-block `WaitSema`, VirtualDisc, CD fallbacks, GS FINISH, the CoN memory
  layout), plus one `[tmp]` commit with the queue instrumentation (rcc2 counter, arglog/alias/region dumps, VU1DW,
  GSVIEW) that halogen's `src/` links against. `halogen-upstream-2026-12` is kept for rollback. After a vendor
  update, regenerate the game code with `vendor/PS2Recomp/build-recomp/ps2xRecomp/ps2_recomp
  configs/champions-of-norrath-upstream.toml`. Prefer upstream APIs (EE scheduler, IOP emulator) over re-adding old
  halogen hacks.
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
- `!!!!!!lump not found`: 0 once `$gp` is set and `cdInit` runs (it was 2 before that; the old 134 came from the
  gameLoop re-init bug). If it comes back, check `$gp` and the CD directory table first.
- Network access is available: let CMake FetchContent download raylib/imgui. Do not create offline stubs.
- You cannot commit (`.git` is read-only in the sandbox). Leave work in the tree; the user or Claude commits it.

## Halogen's stubs skip parts of the real boot: check that first

Every major bug so far (`$gp`, constructors, renderer setup, the empty heap) was a step of the real boot that a
halogen stub replaced and never reproduced. **Before patching PS2Recomp runtime code, disassemble what the real
`_start` (0x100008), `main` (0x2d0818) or `engineInit` (0x1902b0) does at that point** (`llvm-objdump` + `nm`)
**and make the halogen stub do the same.** Change `vendor/` only for a real PS2Recomp bug that would affect other
games, and say why in progress.md.

What the real boot does, and how halogen covers it (`start_skip_init`, `ps2_main_noop` in `main_headless_stubs.cpp`):

| Real step | Where | Halogen |
|---|---|---|
| `$gp = 0x4879f0` (`_gp`) | `_start` 0x100198 | set by `start_skip_init` |
| `SetupThread` syscall 0x3c (stack 0x1fc0000, size 0x40000) | `_start` 0x1001c4 | EE scheduler sets `$sp` |
| `SetupHeap` syscall 0x3d (a0 = `_end` 0x8EC91C, a1 = -1) | `_start` 0x1001d0-0x1001e4 | must be done by the stub (runtime implements it in `System.cpp`) |
| `_InitSys` | `_start` 0x1001e8 | called by `start_skip_init` |
| static constructors (`__main` -> `__do_global_ctors`) | `main` 0x2d0854 | called by `ps2_main_noop` (the two calls in `_start` are dead code) |
| `engineInit`: `memInit` -> `initSif` -> `cdInit`, then renderer init | `main` 0x2d0860 | real `engineInit` runs; keep that order |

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

## Looking at frames

- You can see images: use the `view_image` tool. `--dump-frames DIR` writes `.ppm` files; convert one with
  `python3 -c "from PIL import Image; Image.open('IN.ppm').save('OUT.png')"` and view the PNG.
- **Never name or describe a screen without viewing it.** Guesses from brightness, pixel counts or OCR have
  been wrong several times ("main menu" that was a LOADING screen, "cutscene" that was capture garbage).
- **What correct looks like:** `docs/reference/` holds PCSX2 renders of the same scenes. Compare against them.

## When compacting

In the handoff, also keep verbatim: every guest address and symbol in play (with what it is), the last two
`make boot-check` tables and their log paths, each `replace_range` stub added or changed this session, and every
`vendor/` edit marked keep or TEMP. Keep the **exact command line** of the last run, and label every `/tmp` file
with the run it came from and what it shows (e.g. `/tmp/t1b_005180.png = run t1b, character creation, viewed`).

Your own past commands are **not** in `~/.zsh_history` (that is the user's shell). If a command is lost, use the
canonical run command in `docs/QUEUE.md` and the header of the run's log.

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
