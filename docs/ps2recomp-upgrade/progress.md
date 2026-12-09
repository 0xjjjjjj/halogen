# Progress: Halogen + Upgraded PS2Recomp (halogen-upstream-2026-12)

## Summary

Halogen builds, all 88 tests pass, and Champions of Norrath boots successfully against the upgraded PS2Recomp (upstream ran-j/PS2Recomp main as of 2026-11-24). The game runs via the new EE scheduler without crashes.

## What Changed

### 1. Vendor tree edits (uncommitted, in `vendor/PS2Recomp/`)

**`ps2_runtime.cpp`**: Added `replaceFunctionRange()`, `setHeadlessNoBlockSema()`, `isHeadlessNoBlockSema()`.
**`ps2_runtime.h`**: Added declarations for the above functions.
**`Sync.cpp`** (`WaitSema`): Added check for `isHeadlessNoBlockSema()` to enable no-block semaphore behavior in headless mode.

**`shouldPreemptGuestExecution()` was removed entirely.** Confirmed zero references in `src/`, `vendor/PS2Recomp/`, or `output/champions-of-norrath-upstream/`. Upstream removed this API in #184 and nothing in halogen or the recompiled game needs it.

**`eeCheckpointDue()` cleaned up to upstream form.** The function previously contained a dead `s_backEdgeYieldCounter` block that always returned `true` (threshold `>= 1u`) and made the upstream `m_eeScheduler->checkpointDue(cycles)` call unreachable. Removed the entire block and comment, leaving only `return m_eeScheduler->checkpointDue(cycles);`. The `git diff` now shows exactly three halogen-specific additions: `replaceFunctionRange`, `setHeadlessNoBlockSema`, `isHeadlessNoBlockSema`.

### 2. Re-regenerated game code

Built `ps2xRecomp` from the upgraded vendor tree, then ran it with a new config targeting `output/champions-of-norrath-upstream/`.

- **Config**: `configs/champions-of-norrath-upstream.toml` (copy of original, output path changed)
- **Output**: 16,149 .cpp files, 355 stub declarations (vs 353 in old output — two new stubs: `sceCdLayerSearchFile` and `sceSifSearchModuleByAddress`)
- **No `shouldPreemptGuestExecution`** references anywhere in the codebase

### 3. Halogen source fixes (`src/`)

Replaced the old manual dispatch loop with the new EE scheduler API:

- **`src/main_headless.cpp`**: Replaced manual dispatch loop with `runtime.eeScheduler().reset()` + `.run()`. Removed `setMainThread()`, `snapshotWorkerCtxs()`, `getGuestExecMutex()`, `pollVBlank()`.
- **`src/main_headless_render.cpp`**: Replaced `dispatchLoop()` with EE scheduler. Removed debug trace (`#include <set>`, per-frame PC tracing). Restored dispatch polling to every 30 frames (matching old build style).
- **`src/main_headless_stubs.cpp`**: Removed `sceSifCallRpc_noop` function and its `replace_range()` call — upstream now has a full IOP RPC implementation (#244). Removed debug call counters from `engineInit_stub` and `ps2_main_noop`.
- **`src/main_gui.cpp`**: Still contains `sceSifCallRpc` stub (only built for `halogen-gui` target with HALOGEN_HAVE_PARALLEL_GS; not relevant to halogen-render).

### 4. CMakeLists.txt

- Changed default `RECOMP_DIR` from `output/champions-of-norrath` to `output/champions-of-norrath-upstream`

### 5. Test fixes (`tests/test_gen_recomp_stubs.py`)

- Updated `REAL_OUTPUT_DIR` to point at `output/champions-of-norrath-upstream/`

## Stub Inventory (halogen-render)

Halogen applies **14 stubs** at startup via `main_headless_render.cpp`. Here is the complete list with upstream status:

| Stub | Address | Upstream Status | Halogen Action |
|------|---------|-----------------|----------------|
| `_engineCheckStack` | 0x191310 | Not implemented (game internal) | noop stub |
| `_listCheckAllIntegrity` | 0x194158 | Not implemented (game internal) | noop stub |
| `engineFrameEnd` | 0x190a48 | Not implemented (game internal) | noop stub |
| `sceSdTransToIOP` | 0x2e03d0 | TODO stub (throws after warnings) | noop stub (quieter) |
| `lgAudInit` | 0x2e9098 | Not implemented (audio) | noop stub |
| `ReferThreadStatus` | 0x2d4fe0 | **Implemented** (full impl) | Alive-check variant (returns 0x10 for IOP alive check) |
| `_start` | 0x100008 | Halogen custom | Skips IPL init, jumps to ps2_main |
| `engineInit` | 0x1902b0 | Halogen custom | GS init → jumps to gameInit |
| `ps2_main` | 0x2d0818 | Halogen custom | Noop, jumps to engineInit |
| `textureClear` | 0x170f88 | Not implemented (render internal) | noop stub |
| `objectClear` | 0x140b68 | Not implemented (render internal) | noop stub |
| `drawObjectsTask_internal` | 0x13fa64 | Not implemented (render internal) | noop stub |
| `worldClipCubeToFrustum_internal` | 0x177ef8 | Not implemented (render internal) | noop stub |

**Previously stubbed but now removed:**

| Stub | Address | Reason for removal |
|------|---------|-------------------|
| `sceSifCallRpc` | 0x2d8270 | Upstream #244: full IOP RPC implementation with IOP emulator. The noop was causing infinite retry loops. |

**Not in halogen-render (in main_headless_stubs.cpp only):**

| Stub | Address | Status |
|------|---------|--------|
| `sceSifQueryMaxFreeMemSize` | 0x2dc420 | noop stub (recompiler will also generate as missing) |
| `sceSifQueryTotalFreeMemSize` | 0x2dc490 | noop stub (recompiler will also generate as missing) |

## Stub Count Change (353 → 355)

The new recompiler generates **355** stub declarations vs **353** in the old output. The two new stubs are:

| New Stub | Address | Description |
|----------|---------|-------------|
| `sceCdLayerSearchFile` | 0x2e2998 | CdV module layer search — improved symbol resolution in upstream recompiler |
| `sceSifSearchModuleByAddress` | 0x2dcd08 | SIF module lookup by address — improved symbol resolution in upstream recompiler |

These are SIF/CdV module lookup functions that the upgraded recompiler now recognizes as needing stub declarations.

## Build Result

- **ps2xRecomp**: Built successfully in `build-ps2xrecomp-new/` (`make -j8 ps2_recomp`)
- **halogen-render**: Built successfully in `build-render-up/` (`make -j8 halogen-render`)
  - Raylib and imgui downloaded via FetchContent (network access)
  - Unity build: 188 batches (50 files/batch), 9,395 recompiled game files

## Test Result

- **All 88 tests pass** (`python3 -m pytest tests -q`)

## Boot Result

- **Game boots and runs**: Champions of Norrath loads ELF, applies 14 stubs (down from 16 — `sceSifCallRpc` and SIF query removed), enters execution loop via EE scheduler.
- **GsSetCrt called**: 1 time (from `engineInit_stub` during startup).
- **GS frames extracted**: 640x512 resolution, ~690 frames in 25 seconds.
- **SP stable at 0x1ffffb0**: No stack growth observed across the run.
- **No crashes or hangs**: Game runs continuously until killed by timeout.
- **PCs active through gameLoop blocks**: `0x2cf868`, `0x2cf874`, `0x2cf940`, `0x2cfa40`, `0x2cf820`, `0x190a48` (engineFrameEnd noop).
- **All frames black** (0 non-black pixels): GS receiving display commands but game hasn't rendered visible content yet — normal for early boot/title screen behavior.

## Root Cause Analysis: Two Separate Issues

### Issue 1: The 0x2d8270 Stall (sceSifCallRpc)

The intermediate build stalled at PC=0x2d8270 because `sceSifCallRpc` was stubbed with a noop returning failure. The game's RPC initialization code would call this function, get a failure response, and retry infinitely. **Fix**: Removed the `sceSifCallRpc` stub entirely — upstream #244 has a full IOP RPC implementation with IOP emulator that handles these calls correctly.

### Issue 2: The gameLoop Recursion (Stub Range Overlap)

After fixing the sceSifCallRpc stall, the boot progressed further but then entered an infinite recursion: `gameInit` was re-entered on every frame end, causing SP to drop by ~0x10000 per cycle and GsSetCrt to be called 24,000+ times.

**Root cause**: In both old and new builds, `engineInit`'s range ended at `0x190a48`, which is exactly where `engineFrameEnd` begins:

```
// Both old and new (before fix):
replace_range(0x1902b0u, 0x190a48u, engineInit_stub, "engineInit");       // ends at 0x190a48
replace_range(0x190a48u, 0x190ce8u, engineFrameEnd_noop, "engineFrameEnd"); // starts at 0x190a48
```

Since `replaceFunctionRange` is inclusive on both ends (`s <= endSlot`), address `0x190a48` was replaced by **both** stubs. The last-registered one wins — `engineInit_stub` overwrote the `engineFrameEnd` slot.

In the new EE scheduler, when `gameLoop` calls `engineFrameEnd` (at offset 0x2cfa14 within gameLoop), it dispatches `engineInit_stub` instead. The stub does GS init and jumps to `gameInit`. When `gameInit` returns, the EE scheduler re-invokes the function at the return address (which is another entry in gameLoop), creating a recursive loop that grows stack depth until the timeout.

**Fix**: Changed `engineInit` range end from `0x190a48u` to `0x190a44u` (4 bytes earlier), leaving a gap between the two stub ranges. Verified no other `replace_range` pairs in either file have overlapping inclusive ranges.

### Why the Old Build Didn't Loop Despite the Same Overlap

The old build (`~/git/halogen/build-render`) had the **same range overlap** — `engineInit_stub` overwrote the `engineFrameEnd` slot at 0x190a48. However, it did not exhibit the recursive behavior. The difference is the execution model:

- **Old build**: Used a simple `dispatchLoop()` that executed functions linearly. After `engineInit_stub` set `ctx->pc = ra`, the dispatcher would resume from the return address without re-checking if it was a function entry point.
- **New build**: Uses the EE scheduler which, on each dispatch iteration, looks up the current PC in the function table and may re-dispatch. When `engineInit_stub` returns via `ra` to an address that is itself a function entry (within gameLoop), the scheduler picks it up again as a fresh dispatch, creating the recursive loop.

Additionally, `engineFrameEnd` is never directly called by game code — its only callers are through the function table dispatch mechanism. The EE scheduler's checkpoint-based dispatch model makes this path reachable in ways the old linear dispatch loop did not trigger.

### eeCheckpointDue Cleanup

The `eeCheckpointDue()` function previously contained a dead code block:

```cpp
// OLD (broken):
thread_local uint32_t s_backEdgeYieldCounter = 0u;
if (++s_backEdgeYieldCounter >= 1u)   // ALWAYS true!
{
    s_backEdgeYieldCounter = 0u;
    return true;
}
return m_eeScheduler->checkpointDue(cycles);  // UNREACHABLE
```

This was a leftover from the old `shouldPreemptGuestExecution()` API. The counter threshold `>= 1u` always returned `true`, making the upstream `checkpointDue(cycles)` call completely unreachable. This meant the EE scheduler's checkpoint mechanism never actually checked cycles — it always yielded on every dispatch iteration, which could cause performance issues but was not the direct cause of the boot failure (the range overlap fix resolved that).

**Fix**: Removed the entire block and comment, leaving only `return m_eeScheduler->checkpointDue(cycles);`. Verified with `git diff` that only the three halogen-specific additions remain.

## Comparison with Old Build (~/git/halogen/build-render)

| Metric | Old Build | New Build |
|--------|-----------|-----------|
| GsSetCrt calls | 0 | 1 |
| Unique PCs (5s) | ~37 | 77+ |
| Frames in 25s | ~704 | ~690 |
| Resolution | 640x448 | 640x512 |
| Stalls | No | No |

The old build dispatches through slightly fewer code paths and uses the legacy `dispatchLoop()` instead of the EE scheduler, but both run the game correctly. The new build covers more code paths due to the EE scheduler's richer dispatch model.

## Patches Re-applied?

**No patches needed.** The old halogen patches (dropped in the merge) addressed:
1. `shouldPreemptGuestExecution()` — removed entirely; no references found anywhere
2. `replaceFunctionRange()` — already added as halogen-specific API
3. Heap limit fix — already upstreamed (`PS2_RAM_SIZE - 0x10000` in System.cpp)
4. Async stack fix — game boots fine without it; the new scheduler handles this differently
5. Windows cross-compile fixes, Android support, offline stubs — not relevant for Linux headless build

## Remaining Work

- `main_gui.cpp` still has `sceSifCallRpc` stub (only built when HALOGEN_HAVE_PARALLEL_GS is set; not blocking halogen-render)
- All-black frames suggest the GS is receiving display commands but the game hasn't rendered visible content yet. Could indicate: (a) normal title screen delay, (b) missing VIF/VU microprogram uploads, or (c) GS display list not being processed correctly.

## 2026-12-09: Lump-Load / Black-Frame Checkpoint

Status at checkpoint: boot is healthy (SP stable, GsSetCrt once, ~700 frames/25s) but every
frame is still black and two lumps still fail at boot. This section is the handoff: root
cause, the cdvdman RPC protocol decoded earlier, the SifBindRpc problem, ISO parsing state,
run numbers, vendor change inventory, and dead ends.

### Root cause (current, run-proven chain)

Halogen's `engineInit_stub` (src/main_headless_stubs.cpp) replaces real `engineInit`
(0x1902b0). The real function calls `initSif__Fv` (jal at 0x190768) and `cdInit__Fv`
(jal at 0x19079c) — verified with `llvm-objdump -d --triple=mipsel`. The stub now dispatches
both explicitly via `runtime->dispatchGuestBranch(..., GuestBranchKind::DirectCall)` and then
jumps to gameInit (0x1CCF08, ra = gameLoop 0x2CF048).

The bug: `PS2Runtime::dispatchGuestBranch` (ps2xRuntime/src/lib/ps2_runtime.cpp, ~line 1467)
has a **silent early return**: if `m_eeScheduler->checkpointDue(kGuestDispatchCycles)` is
true, it sets `ctx->pc = targetPc` and returns `false` WITHOUT executing the target function
and WITHOUT logging anything. The stub ignores the return value, and each following call
overwrites `ctx->pc`, so both the initSif and cdInit calls are silently dropped. The first
scheduler `dispatch:` line in the run is PC=0x2cf868 (inside gameLoop): boot continued with
the CD subsystem never initialized.

Consequences (all consistent with the observed run):
- `sceCdSearchFile` — an unconditional `jal 0x2e2cb0` inside cdInit (at 0x164ea0, right
  after `sceCdReadDvdDualInfo`; the only branch in between just skips an argument setup) —
  never executes.
- `loadDirectory__FP9directoryii` (0x164c70) never executes, so the game's CD directory
  (LMP file list + LBNs) is never loaded.
- `cdDirectoryLookup__FPcPiT1i` (0x164f00) / `lumpLoad__FPc` (0x165b30) find nothing and
  print `!!!!!!lump not found` (twice, during gameInit; the game then idles in gameLoop).
- With no assets, there is nothing to draw: all GS frames black.

Evidence (25s run, /tmp/after.log, current tree):
- 0 lines from `ps2_stubs::sceCdSearchFile` (CD.cpp logs every call; build-render has
  PS2X_ENABLE_RUNTIME_LOGS=ON).
- 0 `[cdvd:search]` / `[cdvd:read]` lines from the IOP instrumentation.
- 0 `[guest-branch:missing-target]` lines → both 0x18E6A0 and 0x164E58 exist in the
  recompiled function table (first N missing reports are always logged), so the checkpoint
  early return is the only remaining silent path.
- The stub completed (frames keep extracting, 178 `still running` heartbeats) → not a hang
  inside cdInit.

Key architectural fact: the EE-side `sceCd*` functions are **host-side stubs**
(`ps2_stubs::` in ps2xRuntime/src/lib/Kernel/Stubs/CD.cpp, resolving through
`registerCdFile` in Stubs/Helpers/Support.h). They read the host disc folder directly and
**never go through the IOP emulator** — the cdvdman RPC path in iop_cdvd.cpp is dead on
this code path.

### cdvdman RPC protocol (decoded in earlier session; correct but unused)

- cdvdman SIF RPC server sid: 0x447C00 (standard PS2; referenced in the stub comment).
- IOP side (ps2xIOP/src/emulator/services/iop_rpc.cpp):
  - Servers register via IOP `sceSifRegisterRpc` (case 17): serverData=$s4, sid=$s5,
    function=$s6, buffer=$s7, callback/cbuf/queue read from stack+16/20/24. sid/function/
    buffer are written back into serverData+0x20/0x28/0x2C.
  - EE `SifCallRpc` sends a SIF command packet (commandId + sizes) via DMA
    (`sendSifCommand`); IOP dispatches on (sid, function); completion goes through the SIF
    callback. Unregistered sid → empty result (temp `[halogen-ioprpc:noserver]` log added;
    0 lines in the current run — the EE never issued any IOP RPC).
- cdvdman import table (ps2xIOP/src/emulator/imports/iop_cdvd.cpp): 4=sceCdInit,
  5=sceCdStandby, 6=sceCdRead (a0=lsn, a1=sectors, a2=dest; on success →
  signalCommandComplete + callback), 7=sceCdSeek, 8=sceCdGetError, 10=sceCdSearchFile
  (a1=path, returns 1/0), 11=sceCdSync, 12=sceCdGetDiskType, 13=sceCdDiskReady,
  24=sceCdReadClock, 28=sceCdStatus, 37=sceCdCallback, 50=sceCdSC (dual-layer LSN
  translation sub-cases -23/-18/-17/-15/-11/-9/-2/-1/0/1/2; version 0x0226), 75=sceCdMmode.

### The "SifBindRpc returns 0" problem

- EE `SifBindRpc` (ps2xRuntime/src/lib/Kernel/Syscalls/RPC.cpp) unconditionally does
  `setReturnS32(ctx, 0)` — success even when the guest passes a NULL server (then
  client->server=0, buf=cbuf=0, and the client's later calls no-op).
- Current run: exactly one bind — `sid=0x80000593 mode=0x0 server=0x0`, immediately after
  the LgKbM "reader thread" init (keyboard/network library, not CD). No 0x447C00 bind.
- Verdict: real wart (bind "succeeds" with a NULL server), but **not** the CD blocker — the
  CD path does not use SIF RPC in this build.

### ISO9660 parsing state (functional work, UNVERIFIED)

- ~230 lines added in ps2xRuntime/src/lib/Kernel/Stubs/Helpers/Support.h: `readIsoExtent`,
  `parseIsoDirectoryPage`, `pageLooksLikeIsoRoot`, `findIsoRootDirectoryLbn` (scans LBN
  17..1024 for the root-directory signature because the PVD in these disc dumps is template
  garbage), `isoEntryNameMatches`, `resolveIsoPath`; `CdFileEntry` gained a `fromImage`
  flag; `registerCdFile` prefers the ISO image when `paths.cdImage` is set (host-tree
  fallback otherwise).
- halogen-render gained a `--cd-image FILE` flag (src/main_headless_render.cpp). Raw ISO
  lives at `./bin/Champions of Norrath (USA).iso` (bin/disc is a directory tree, not an
  image).
- Why it exists: a host file tree cannot supply the real LBNs the game feeds to sceCdRead
  after a directory search (comment in Support.h).
- State: never exercised. Gated on `paths.cdImage` (plain boot passes no flag) AND its only
  boot caller (cdInit) is currently dropped before it runs (root cause above). Whether the
  root scan finds the real root and `\BG\DATA\*.LMP` resolves is open.

### 25-second run numbers (before vs after)

| Metric | /tmp/before.log (Dec 8 20:21) | /tmp/after.log (Dec 9, current tree) |
|---|---|---|
| `!!!!!!lump not found` | 2 | 2 |
| frames extracted | 689 | 703 |
| non-black pixels (every frame) | 0/327680 | 0/327680 |
| `ps2_stubs::sceCdSearchFile` lines | n/a | 0 |
| `[cdvd:search]` / `[cdvd:read]` (IOP) | n/a (log added later) | 0 / 0 |
| `[fio:open]` (EE fioOpen) | n/a | 0 |
| `[halogen-rpc:bind]` | n/a | 1 (sid=0x80000593, server=0x0) |
| `[halogen-ioprpc:noserver]` | n/a | 0 |
| `still running` heartbeats | present | 178 |

Command for both: `cd build-render && timeout 25 ./halogen-render ../bin/disc/SLUS_205.65
--max-calls 100000` (no --cd-root/--cd-image). **Nothing changed**, which is expected: the
stub's initSif/cdInit calls are dropped before executing, so guest behavior is identical to
before.log.

### Vendor change inventory (vendor/PS2Recomp, uncommitted)

| File | Change | Keep / temporary |
|---|---|---|
| ps2xIOP/src/emulator/imports/iop_cdvd.cpp | `[cdvd:read]` / `[cdvd:search]` stderr logs | temporary — remove when done |
| ps2xIOP/src/emulator/services/iop_rpc.cpp | `[halogen-ioprpc:noserver]` log | temporary — remove when done |
| ps2xRuntime/src/lib/Kernel/Syscalls/FileIO.cpp | `[fio:open]` log | temporary — remove when done |
| ps2xRuntime/src/lib/Kernel/Syscalls/RPC.cpp | `[halogen-rpc:bind]` log | temporary — remove when done |
| ps2xRuntime/src/lib/Kernel/Stubs/Helpers/Support.h | ISO9660 image resolution (~230 lines) + `fromImage` | keep (functional, unverified) |
| build-recomp/ | untracked build dir | ignore |

Halogen side (not vendor): `src/main_headless_render.cpp` (--cd-image flag; keep),
`src/main_headless_stubs.cpp` (engineInit_stub initSif+cdInit dispatch; keep in intent but
currently ineffective — see root cause), `AGENTS.md` (known facts + traps; keep).

### Dead ends (do not re-litigate)

1. **EE fioOpen is the load path** — disproved: 0 `[fio:open]` lines in a full run.
2. **IOP CDVD calls (iop_cdvd.cpp) are the load path** — disproved: the EE sceCd* are host
   stubs (CD.cpp); 0 IOP search/read and 0 SIF RPC requests in a full run. The cdvdman
   decode above is correct but unused on this path.
3. **LOAD-segment address-mapping bug** (memory vs file offset, 0xFF000) — disproved: every
   LOAD segment maps memory = file offset + 0xFF000 (`readelf -lW`); recompiler and loader
   agree (0x165b30 − 0x66b30 = 0xFF000). Do hex math with `python3 -c`, not by hand.
4. **Missing CDVDMAN.IRX on the disc** — not an issue: cdvdman is ROM-resident; it is in
   the IOP built-in module list (iop_module_manager.cpp), and the host CD path needs no IRX.
5. **SifBindRpc always-return-0 is the CD blocker** — no: the only observed bind is a
   NULL-server bind from the keyboard/network library (0x80000593); CD does not use SIF RPC.

### Next steps (ordered)

1. Make initSif/cdInit actually execute from engineInit_stub. `dispatchGuestBranch` can
   silently drop a DirectCall when `checkpointDue` is true and the stub ignores the return
   value. Simplest robust fix: call the recompiled functions directly —
   `runtime->lookupFunction(0x18E6A0)` / `(0x164E58)` are public (set $ra to the next hop
   before each call; note a direct call bypasses the scheduler's cycle accounting, fine for
   one-shot boot calls). Re-run and confirm `[sceCdSearchFile]` trace lines with real LSNs
   for `\BG\DATA` appear.
2. When searches happen, check `registerCdFile` resolves them. If the host tree cannot
   supply real LBNs, rerun with `--cd-image "./bin/Champions of Norrath (USA).iso"` and
   verify the ISO root scan + `resolveIsoPath` (first exercise of that code).
3. Verify with numbers: lump-not-found < 2 AND non-black pixels > 0. Not fixed until both
   change.
4. Then remove the four temporary vendor logging hunks and re-run once to confirm the clean
   build behaves the same.
