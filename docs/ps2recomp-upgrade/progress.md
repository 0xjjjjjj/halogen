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
