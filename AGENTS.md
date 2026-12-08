# AGENTS.md: halogen (Champions of Norrath PS2 recompilation)

Read this first. It is re-read after every context compaction, so facts here never need to be rediscovered.
For project history, architecture, and past decisions, read `CLAUDE.md` before any large change.

## Known facts (do not search for these again)

- **Game ELF:** `bin/disc/SLUS_205.65`. 32-bit MIPS ELF, not stripped. The rest of the disc is under `bin/disc/`.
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
- `!!!!!!lump not found` (about 134 per run) also appears in runs where the game loop is healthy. It is a real
  open problem (likely related to the black frames), but it is not the cause of boot loops.
- Network access is available: let CMake FetchContent download raylib/imgui. Do not create offline stubs.
- You cannot commit (`.git` is read-only in the sandbox). Leave work in the tree; the user or Claude commits it.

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
