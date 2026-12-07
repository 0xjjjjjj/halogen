# AGENTS.md: halogen (Champions of Norrath PS2 recompilation)

Read this first. It is re-read after every context compaction, so facts here never need to be rediscovered.
For project history, architecture, and past decisions, read `CLAUDE.md` before any large change.

## Known facts (do not search for these again)

- **Game ELF:** `bin/disc/SLUS_205.65`. 32-bit MIPS ELF, not stripped. The rest of the disc is under `bin/disc/`.
- **Recompiled game code:** `output/champions-of-norrath/` (~14,500 generated `.cpp` files). Generated data: read it, never edit it.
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
- **Python tests:** `python3 -m pytest tests -q` (88 tests). The `TestRealData` tests read `output/champions-of-norrath/`.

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
