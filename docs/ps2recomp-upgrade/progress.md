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

## 2026-12-09: Lump-Load / Black-Frame — Root Cause Found, VirtualDisc Fix In Progress

Status: boot is healthy (SP stable, GsSetCrt once) and the initSif/cdInit sequencer now
actually runs (no longer silently dropped). But cdInit still does not complete: it spins in
`sceCdReadDvdDualInfo` -> `_sceCd_scmd_prechk` *before* it reaches `sceCdSearchFile`, so the
CD directory (LMP list + LBNs) is never loaded and every frame stays black. Fix in flight:
make the EE-side `sceCd*` host stubs read from the same virtual-disc code the IOP already
has, so `sceCdSearchFile` returns real LSNs and `sceCdRead` returns real directory/file
sectors.

### What changed since this morning (each verified against nm / generated code)

**(A) Local-symbol recompiler guard** — `vendor/PS2Recomp` (KEEP)
`ps2xRecomp/include/ps2recomp/ps2_recompiler.h` + `ps2xRecomp/src/lib/ps2_recompiler.cpp`.
The recompiler now records every ELF symbol that is a locally-defined function
(`isFunction && !isImported && !isExported && size>0`) into `m_localFunctionStarts`, and
`isStubFunction()` returns **false** for any function whose start is in that set *before*
falling back to `ps2_runtime_calls::isStubName(name)`.
Why it was needed: the built-in runtime-call list is a *name* heuristic meant for SDK
imports (global/undefined symbols). A real game function that merely shares a call-list
name (e.g. the game's own `_sceFsSemInit`) was being stubbed out by name — its body dropped
and replaced by an empty runtime stub. The guard makes locally-defined functions always
recompile for real. Effect: previously name-collided real functions now compile instead of
becoming no-ops.

**(B) PowerOffThread / kbm starvation stubs** — halogen (KEEP; single-address `replace_range`)
Table in `src/main_headless_render.cpp`, stub functions in `src/main_headless_stubs.cpp`.
All four addresses verified as real function starts via `nm bin/disc/SLUS_205.65`:

| stub | addr | real symbol |
|---|---|---|
| `preparePowerOff_noop` | 0x2cc230 | `PreparePowerOff__Fv` |
| `unpreparePowerOff_noop` | 0x2cc2c0 | `UnpreparePowerOff__Fv` |
| `initialiseIopDriver_noop` | 0x2e8898 | `InitialiseIopDriver` |
| `lgKbMInit_noop` | 0x2e6ed0 | `lgKbMInit` |

Why: (1) `PreparePowerOff` spawns `PowerOffThread`, which busy-loops `sceCdPowerOff` with no
yields and starves the main thread under the non-preempting EE scheduler. (2)
`InitialiseIopDriver` issues a kbmman RPC and, on a status mismatch, enters a yield-less
infinite error loop. (3) `lgKbMInit` connects to IOP kbmman and spawns a `KbmReaderThread`
at priority 15 that polls `sceSifCallRpc`/`WaitSema`; headless `WaitSema` never blocks, so
that always-ready higher-prio thread preempts the priority-0 main thread. Stubbing the
*roots* (not the lower kbm calls) removes both the busy loops and the priority starvation;
each caller ignores the return value, so each stub just sets `$v0=0` and returns to `$ra`.

**(C) CMakeLists linker group** — halogen (KEEP)
`CMakeLists.txt`: `target_link_libraries(halogen PRIVATE -Wl,--start-group recompiled_game
ps2_runtime -Wl,--end-group raylib)`.
Why: static-library *circular* dependency. `recompiled_game` (~16k generated `.cpp`)
references `ps2_runtime` symbols (stubs/syscalls/dispatch) **and** `ps2_runtime` references
`recompiled_game` symbols (generated function pointers, `replace_function` registrations).
A single linker pass over two static archives resolves one direction and drops the
back-references; `--start-group/--end-group` makes `ld` rescan until the symbol set is
stable.

**(D) Root cause of the black screen: cdInit spins in sceCdReadDvdDualInfo**
`cdInit` (0x164E58) first `jal`s 0x2E3D90 = `sceCdReadDvdDualInfo` (REAL recompiled guest
code) with `a0=gp-0x39FC, a1=gp-0x39F8`. That calls `_sceCd_scmd_prechk` (0x2E2FE8), which
does `SifBindRpc(client=0x447C00, sid=0x80000593)`. The host `SifBindRpc` (RPC.cpp) only
sets `client->server` when a server is present, but there is **no IOP CDVDMAN server**, so
`client->server` stays 0. `prechk` reads `client->server` (offset 0x24 in
`t_SifRpcClientData`) and, when 0, loops back into a yield-less delay loop (0x2E30B0, v0
counting down + NOPs) and rebinds forever. cdInit never reaches `sceCdSearchFile`
(jal 0x2E2CB0) or `loadDirectory` (0x164C70); the LMP table is never built -> every lookup
fails -> nothing to draw -> black.

Two compounding facts that shape the fix:
- Guest sifman delivery is broken: the real `sceSifCallRpc` (0x2D8270) reaches the host
  `ps2_syscalls::sceSifSendCmd` (RPC.cpp:973), which is a **near-no-op** (copies "extra",
  `setReturnS32(1)`) and never routes to `IopRpcBridge::handleRpc`. So even a native IOP
  CDVDMAN server would not deliver the call.
- cdInit **ignores** the ReadDvdDualInfo return: after the call it does `lw v0,
  gp-0x39FC` then `beqz v0`. Both the taken branch (skip to 0x164EA0) and the fall-through
  (`sb zero, 0(s0)` with `s0=gp-0x10CF`, a valid global, then fall to 0x164EA0) reach the
  same `sceCdSearchFile` jal. So stubbing `sceCdReadDvdDualInfo` to zero the output slot and
  return 0 is safe and unblocks cdInit.

### The load path that must work (verified in generated code)
- `cdInit`: `sceCdSearchFile(a0=$sp, a1=0x4633E0="\BG\DATA")` -> on success reads lsn=$sp+0,
  size=$sp+4 -> `loadDirectory(0x6CC6A0, lsn, ceil(size/2048))` -> `sceSifAllocIopHeap(0x14800)`
  -> `sceCdStInit(0x28, 3)`.
- `loadDirectory` reads exactly `ceil(size/2048)` sectors from lsn, one sector at a time
  (`jal sceCdRead`, a1=1), and parses each record in-guest: `rec[0]`=recordSize (0=end),
  `+2`=LSN (LE), `+10`=size (LE), `[32]`=nameLen, `+33..`=name. So the search result must
  carry a real lsn **and** a directory `size` that is a whole number of sectors, and the
  directory page must contain exactly that many sectors of records.
- `lumpLoad` (0x165B30) / `cdDirectoryLookup` (0x164F00) build `"name;1"`, uppercase it, and
  `strcmp` against the loaded table; a miss prints `!!!!!!lump not found`.
- 376 LMP files live under `bin/disc/BG/DATA/`. The host file tree cannot supply the real
  directory-page LBNs the game feeds to `sceCdRead`; that is why the old `registerCdFile`
  host fallback (`is_regular_file`, which fails for a directory) and the pseudo-LBN scheme
  never worked for a directory search.

### 25-second run numbers (baseline, current tree before the VirtualDisc fix)

Command: `cd build-render && timeout 25 ./halogen-render ../bin/disc/SLUS_205.65 --max-calls
100000` (no `--cd-root`/`--cd-image`).

| Metric | before.log (Dec 8) | baseline_pre.log (Dec 9, current tree) |
|---|---|---|
| `!!!!!!lump not found` | 2 | 0 |
| frames with a non-black line | 689 | 697 |
| non-black frames (pixels > 0) | 0 | 0 |
| `sceCdSearchFile` lines | 0 | 0 |
| `[cdvd:search]` (IOP) | n/a (log added later) | 0 |
| `[seq] cdInit` | dropped (no line) | `checkpoint` (spins) |

Note on the "~134 lump-not-found" symptom: the recorded before.log baseline is **2**
(this table), not 134. With cdInit dropped/idling the game attempts only two gameInit
lookups then idles. The old ~134 count came from the gameLoop re-init bug (stub range
overlap, fixed 2026-12-09), not from the baseline state. The definitive "fixed" signal
is non-black pixels going from 0 to > 0.

### Vendor change inventory (vendor/PS2Recomp, uncommitted)

| File | Change | Keep / temporary |
|---|---|---|
| ps2xRecomp/include/ps2recomp/ps2_recompiler.h | `m_localFunctionStarts` + `isLocallyDefinedFunctionStart` decl | keep (fix A) |
| ps2xRecomp/src/lib/ps2_recompiler.cpp | collect local fn starts; `isStubFunction` guard | keep (fix A) |
| ps2xIOP/src/emulator/imports/iop_cdvd.cpp | `[cdvd:read]`/`[cdvd:search]` logs + inline VirtualDisc | logs: temporary (remove). VirtualDisc logic: keep, but moved to shared header |
| ps2xIOP/src/emulator/services/iop_rpc.cpp | `[halogen-ioprpc:noserver]` log | temporary — remove |
| ps2xRuntime/src/lib/Kernel/Syscalls/FileIO.cpp | `[fio:open]` log | temporary — remove |
| ps2xRuntime/src/lib/Kernel/Syscalls/RPC.cpp | `[halogen-rpc:bind]` log | temporary — remove |
| ps2xRuntime/src/lib/Kernel/Stubs/Helpers/Support.h | ISO9660 image parser + `fromImage` | **remove** (replaced by shared VirtualDisc) |

New (this change): `ps2xIOP/include/ps2x/iop/virtual_disc.h` (shared disc,
`std::ifstream`-based, no `IopHost`); `iop_cdvd.cpp` and `CD.cpp`/`Support.h` rewired to it.

Halogen side: `src/main_headless_render.cpp` (stub table incl. the four (B) stubs + new
`sceCdReadDvdDualInfo` stub; `--cd-image` flag removed), `src/main_headless_stubs.cpp`
(engineInit_stub sequencer — keep; `[seq]` TEMP logs removed), `CMakeLists.txt`
(`--start-group`, keep).

### Plan (completed 2026-12-10; see the 2026-12-10 section below)
1. Update progress.md (this section).
2. Extract the VirtualDisc from iop_cdvd.cpp into `ps2x/iop/virtual_disc.h`
   (`std::ifstream` + cd-root path; `ensureBuilt`/`search`/`readSector`/`hasLsn`/`volumeSectors`).
3. Rewire iop_cdvd.cpp to hold a `VirtualDisc` and delegate (one implementation).
4. Rewire `registerCdFile`/`readCdSectors`/`isResolvableCdLbn` in Support.h to a shared
   `VirtualDisc` built from `getCdRootPath()`; drop the ISO parser, pseudo-LBN, and image branches.
5. Add `sceCdReadDvdDualInfo_noop` stub @ 0x2E3D90 (single-address) to unblock cdInit.
6. Remove the `--cd-image` flag (unused after the switch).
7. Build (`make -j8`), run 25s, verify: `sceCdSearchFile` traces with real LSNs, lump-not-found < 2,
   non-black pixels > 0.
8. Remove temporary logging (vendor instrumentation diff + `[seq]` TEMP logs), rebuild, run once more,
   update the run table.

### Dead ends (do not re-litigate)
1. **EE fioOpen is the load path** — disproved: 0 `[fio:open]` lines in a full run.
2. **IOP CDVD calls (iop_cdvd.cpp) are the EE load path** — the EE `sceCd*` are host stubs
   (CD.cpp); 0 IOP search/read and 0 SIF RPC requests in a full run. The IOP cdvdman decode is
   correct but unused on this path (kept only to reuse its VirtualDisc).
3. **LOAD-segment address-mapping bug** (memory vs file offset, 0xFF000) — disproved: every LOAD
   segment maps memory = file offset + 0xFF000 (`readelf -lW`); recompiler and loader agree
   (0x165B30 − 0x66B30 = 0xFF000). Do hex math with `python3 -c`, not by hand.
4. **Missing CDVDMAN.IRX on the disc** — not an issue: cdvdman is ROM-resident.
5. **SifBindRpc always-return-0 is the CD blocker** — it is a symptom of the missing IOP server,
   but the EE CD path is host-side, so the fix is to stub the spin + use the shared disc, not to
   add an IOP server.
6. **Root-scan ISO heuristic** — the PVD at sector 16 is valid (CD001, root dir at LBA 261); the
   heuristic is dropped.
7. **Stubbing lower kbm fns instead of lgKbMInit** — priority starvation; stub-at-root is the fix.

## 2026-12-10: Heap-layout measurement (option B, step 1) and design proposal (step 2)

Run under measurement: `build-render/runs/20261210-152255_memprobe2.log` (25 s, `memprobe2`
label, probes active). No runtime code was changed this turn; all probes are still in the
tree (removal listed at the end).

### Boot state of that run (all measured)

The chain in the log: `[SetupHeap] base=0x8ec91c alignedBase=0x8ec920` (line 32) ->
`[probe:malloc] #0 size=0x16C36E4 ret=0x00000000` (line 102) -> `[probe:memInit] real entry
a0=0x0 a1=0x016C32E4 ra=0x190750` (line 103). So `SetupHeap` succeeded and the heap was
usable only `0x1F00000 - 0x8EC920 = 0x16136E0` bytes (python); the game's first malloc wants
`0x16C36E4` (shortfall `0xB0004`), gets NULL, and `memInit(NULL, 0x16C32E4)` byte-fills
guest RAM from address 0 (fill loop at `pc=0x144910` = `memInit__FPvi+0x28`, ring tail shows
it at `0x5028FD` ~ 22 % of the fill at 25 s). It would reach the first LOAD segment at
0x100000 shortly after the 25 s cutoff. There is no `[probe:cdInit]` line:
`initSif`/`cdInit`/renderer init never run. Log tail: frame 691 extracted,
`non-black pixels: 0/1048576`. `lump-not-found = 0` here means "no lookup ever attempted",
not "lookups succeed".

**Stale premise corrected on the record:** the "472-entry CD directory loaded" claim was
from a pre-reboot run whose log is gone. In the current tree the boot is stuck in `memInit`
before `cdInit`; that claim is not true of this tree.

### Instrumentation (temporary, still in tree)

`ps2xRuntime/include/ps2_memprobe_tmp.h` (new file, `[tmp]`) hooks the `READ*`/`WRITE*`
macros (`ps2_runtime_macros.h`), `ps2TraceGuestRangeWrite` (`ps2_runtime.h`),
`SetupThread`/`reserveAsyncCallbackStack`/`excludeAsyncCallbackStackRange`
(`System.cpp`, `ps2_runtime.cpp`). Windows: `fb = 0x1EE8000-0x1FF0000`,
`async = 0x1F00000-0x1FC0000`, `mainstack = 0x1FC0000-0x2000000`. Note: the fb and
mainstack windows overlap in `0x1FC0000-0x1FF0000`; the probe checks fb first, so that
overlap is attributed to fb (mainstack stats cover `0x1FF0000-0x2000000` only). Final dump
at log line 2397, byte-identical at 2519/2641/2763 -> stable, not still-moving numbers.

### Findings (all measured from the memprobe2 log unless marked)

| Region (measured window) | R | W | Address range touched | Who (symbol of pc, verified via nm) |
|---|---|---|---|---|
| fb slot `0x1EE8000-0x1FF0000` | 0 | 0x30000 (196608) | `0x1FC0000-0x1FEFFFF` only | `engineInit__Ff` (0x1902B0), write at +0x98, `ra`=+0x64 - one inline zero-fill loop, every byte from this single pc |
| - of which the actual slot `0x1EE8000-0x1FC0000` (0xD8000) | 0 | 0 | - | untouched |
| async zone `0x1F00000-0x1FC0000` | 0 | 0 | - | untouched |
| mainstack `0x1FF0000-0x2000000` | 7516 | 67944 | `0x1FF0000-0x1FFFFE8` | `setParticleDef__FP11ParticleDef...` (0x180820): top pcs 0x180894/0x180AB0/0x180AAC/0x180838/0x180828/0x180AA8, each x288; early `_InitSys` frames (pcs 0x2DD6B8-0x2DD8C8, log lines 33-57); `cbTimerHandler` (0x2DE4E0) using `0x1FFFF60-0x1FFFFF0` (ring tail, `ra=0`) |

- **`engineInit` zero-fills `0x1FC0000-0x1FF0000` - the bottom 0x30000 of the game's own
  main thread stack** (stack `0x1FC0000-0x2000000`, SP `0x1FFFFF0`, both measured).
  Observed deepest stack address is `0x1FF0000`, i.e. max usage `0xFFFF0` ~ 64 KB, so the
  game never uses the bottom 0x30000 and clears it early in `engineInit`. Measured order:
  the fill (log line 60+) happens before the big malloc (line 102). The fill is pure
  stack territory: `0x1FC0000` starts above `.loadScreenSection`'s end `0x1F18200`, so it
  touches no loaded section.
- **The async callback stack was reserved at `[0x1FFC000, 0x2000000)`**
  (`[memprobe:async-reserve] size=0x4000 base=0x1ffc000`, line 48, during `_InitSys`) -
  **inside the game's live stack region**, overlapping measured game stack usage
  `0x1FF0000-0x1FFFFE8` and the `cbTimerHandler` scratch at `0x1FFFF60-0x1FFFFF0`. It
  survives only because no async SIF callback ever fired. Root cause: `SetupThread` never
  ran (no `[memprobe:setup-thread]`/`[memprobe:async-exclude]` lines) -
  `start_skip_init` skips it and the EE scheduler sets `$sp` directly, so
  `excludeAsyncCallbackStackRange` never executed.
- **Heap/arena numbers (python-verified):** game arena end =
  `0x8EC91C + 0x16C36E4 = 0x1FB0000`. With the runtime's 16-byte-aligned heap base,
  `0x8EC920 + 0x16C36E4 = 0x1FB0004` - a limit of exactly `0x1FB0000` would be 4 bytes
  short. `0x1FF0000 - 0x1EE8000 = 0x108000` (the fb window is 1.03 MB).
- **ELF layout (readelf, measured):** a LOAD segment `.loadScreenSection` occupies
  `0x1E00000-0x1F18200` (off 0x6E3000, size 0x118200, RW). The game's requested heap arena
  fully covers it. On real hardware `SetupHeap(_end, -1)` yields a heap up to the stack
  base: `0x1FC0000 - 0x8EC91C = 0x16D36E4 >= 0x16C36E4`, so heap-over-loaded-section
  overlap is real-hardware behavior, not a runtime bug.

### Is the guest-RAM framebuffer used at all?

**No.** Measured: zero accesses to `0x1EE8000-0x1FC0000`; zero vendor code referencing any
guest-RAM framebuffer (no `0x1EE8000` hit anywhere in `vendor/PS2Recomp`); halogen's frame
extraction reads the GS's host-side emulated VRAM
(`runtime.gs().lockDisplaySnapshot()`, `gs_frontend.cpp:213`,
`src/main_headless_render.cpp:146`), not guest RAM. The only nearby activity is the
`engineInit` zero-fill at `0x1FC0000-0x1FF0000`, which is stack/section territory, not a
framebuffer. Caveat: boot is stuck before renderer init, so "unused" is proven up to this
boot stage, not for a healthy run.

### Design proposal: per-game heap/async layout via `game_overrides` (all values PROPOSED)

Mechanism (measured, existing): `ps2_game_overrides::Descriptor` + `ApplyFn(PS2Runtime&)`,
registered with `PS2_REGISTER_GAME_OVERRIDE`, applied in `PS2Runtime::loadElf`
(`ps2_runtime.cpp:1090`) - after the default heap/async init block (~lines 1040-1060;
ordering confirmed by inspection, re-verify when patching). With no matching descriptor,
every field stays at today's constants -> **zero behavior change for other games**.

Vendor changes (minimal, listed per file):

1. `ps2xRuntime/include/ps2_runtime.h` + `src/lib/ps2_runtime.cpp` - add a setter
   `void setGuestMemoryLayout(uint32_t heapHardLimit, uint32_t asyncFloor,
   uint32_t asyncTop)` plus an "override active" flag; route the hard-limit uses through
   it. The two spots that must become override-aware are the clamps
   `clampGuestHeapBase`/`clampGuestHeapLimit` (lines 1747/1753, they always clamp to
   `kGuestHeapHardLimit`); the constructor/loadElf assignments (582/585/1049/1058) may
   stay (the setter applied in `loadElf` overwrites them).
2. `ps2xRuntime/src/lib/Kernel/Syscalls/System.cpp` - `SetupHeap` caps the heap with a
   local `kDefaultGuestHeapEnd = PS2_RAM_SIZE - 0x10000` (= `0x1FF0000`, measured at
   ~line 553); a second independent cap (the *binding* one is `kGuestHeapHardLimit`
   `0x1F00000` in `ps2_runtime.cpp`, item 1 above). Make it use the runtime's effective
   limit instead.
3. New file `ps2xRuntime/src/lib/game_overrides_champions_of_norrath.cpp` - descriptor
   matching elfName `SLUS_205.65`, `ApplyFn` calling the setter with the CoN values below;
   add the file to the ps2xRuntime CMake source list.

CoN values (PROPOSED):

| Knob | Value | Rationale (measured anchors in parens) |
|---|---|---|
| heap hard limit | `0x1FB1000` | `0x1000` above the measured request end `0x1FB0000`; covers the 16-align edge (`0x8EC920 + 0x16C36E4 = 0x1FB0004`) plus up to `0x1000` of allocator overhead |
| async floor | `0x1FB1000` | adjacent to the heap wall; inside the measured-untouched zone (`async` window had R=0/W=0) |
| async top | `0x1FC0000` | game stack base (measured); pool = `0xF000` (60 KB) = 15x the single measured 0x4000 reservation; sits above `.loadScreenSection`'s end `0x1F18200` (measured) |

Framebuffer: **no knob proposed.** There is no guest-RAM framebuffer in the runtime to
relocate (measured above). If a future game needs a guest range carved out of the heap,
extend `setGuestMemoryLayout` with a reserved-range list rather than adding a dead knob
now.

Why it is safe: `heap [0x8EC920, 0x1FB1000)`, `async [0x1FB1000, 0x1FC0000)`,
`stack [0x1FC0000, 0x2000000)` are pairwise disjoint with every boundary measured. The
async pool moves out of the game's live stack (measured collision at `0x1FFC000`) into a
zone measured untouched; async SIF callbacks are non-functional in the current tree anyway
(no IOP RPC delivery - known). Residual risk: the "untouched" evidence is from a stuck
boot; re-verify on the first run after the fix.

Halogen-side companion fix (PROPOSED): `start_skip_init` (`src/main_headless_stubs.cpp`)
should call the real `SetupThread` syscall with `_start`'s actual args
(`a0 = 0x1FC0000`, `a1 = 0x40000`, measured at `_start` 0x1001C4) instead of setting
`$sp` by hand - reproducing `excludeAsyncCallbackStackRange` and the real boot order
`SetupThread -> SetupHeap -> _InitSys`. With the CoN override the exclusion of
`[0x1FC0000, 0x2000000)` is a no-op (base >= pool top); for other games it removes the
same latent collision. Verify at implementation: `SetupThread`'s
`scheduler.setupCurrentThread` is idempotent with the scheduler's initial `$sp` setup.

Verify at implementation (not assumed): `applyMatching` ordering in `loadElf`; allocator
per-block overhead <= `0x1000` (if not, raise the heap limit toward `0x1FC0000`, still
disjoint from the stack).

### Before finishing (pending, not done this turn)

Remove all TEMP instrumentation (`ps2_memprobe_tmp.h` + the five hook sites + the older
`[fio:open]`/`[halogen-rpc:bind]`/`[halogen-ioprpc:noserver]`/`[cdvd:...]` log lines),
rebuild, and `make boot-check LABEL=probes-removed` to confirm the baseline is unchanged
(expect the same stuck-in-memInit numbers minus probe lines). No runtime code is changed
yet - the design above awaits sign-off.

### 2026-12-10 (later): TEMP probes removed, baseline re-confirmed

- Removed all TEMP instrumentation: `ps2_memprobe_tmp.h` (deleted), probe hooks in
  `ps2_runtime.h`, `ps2_runtime_macros.h`, `ps2_runtime.cpp`, `System.cpp`, `iop_rpc.cpp`,
  `FileIO.cpp`, `RPC.cpp` (the `[cdvd:...]` lines in `iop_cdvd.cpp` were already gone), and the
  halogen-side probes in `src/main_headless_stubs.cpp` (memInit/calloc/wrap-malloc/cdDirectoryLookup
  probes, engineInit/cdInit entry markers, their forward decls and now-dead includes) and
  `src/main_headless_render.cpp` (six `replace_range ... PROBE` entries + frame-loop dump call).
- Vendor diff is now only the KEEP set: `iop_cdvd.cpp`, `CD.cpp`, `Support.h` (VirtualDisc rewiring)
  plus new `ps2xIOP/include/ps2x/iop/virtual_disc.h`. No runtime behavior changed.
- `make boot-check LABEL=probes-removed`: frames 694 (prev 691), frames_with_pixels 0, GsSetCrt 1,
  GsPutDispList 0, lump_not_found 0, sceCdSearchFile 0, exceptions 0, SP 0x1fffff0, top dispatch PC
  0x2de4e0 (cbTimerHandler). Same stuck-in-memInit state as `20261210-152255_memprobe2`, zero probe
  lines in the log. Log: `build-render/runs/20261210-170005_probes-removed.log`.
- Python re-verified the flagged number: 0x8EC920 + 0x16C36E4 = 0x1FB0004, i.e. a heap limit of
  exactly 0x1FB0000 is 4 bytes short once the base is 16-byte-aligned - the proposed CoN heap limit
  of 0x1FB1000 stands.
- Option B (configurable heap limit / async stack via game_overrides) still awaits sign-off; no
  runtime code has been changed.

### 2026-12-10 (later 2): real SetupThread from `start_skip_init` (sign-off item 2)

- `start_skip_init` (`src/main_headless_stubs.cpp`) now replicates `_start`'s syscall
  order before `_InitSys`: SetupThread (0x3C) with `_start`'s measured args
  (`a0 = 0x4879f0` gp, `a1 = 0x1FC0000` stack, `a2 = 0x40000`, `a3 = 0x5192c0` args,
  `t0 = 0x100250` root_func), then `move $sp, $v0`, then SetupHeap (0x3D) with
  `a0 = 0x8EC91C` (_end), `a1 = -1`. `$sp` now comes from the real syscall (0x2000000),
  not from the EE scheduler.
- Confirmed with temporary vendor logs (`ps2_runtime.cpp`, tagged `[tmp]`, removed
  afterwards; vendor diff back to the KEEP set): `excludeAsyncCallbackStackRange` ran
  with `base=0x1fc0000 end=0x2000000 -> newTop=0x1fc0000`, and the single async
  reservation during `_InitSys` landed at `base=0x1fbc000 ret=0x1fbfff0
  floor=0x1f19200` - the pool is now `[0x1FBC000, 0x1FC0000)`, **outside** the game's
  main stack `[0x1FC0000, 0x2000000)` (the pre-fix collision was at `0x1FFC000`).
- `make boot-check LABEL=setupthread` (log `build-render/runs/20261210-173010_setupthread.log`,
  previous `20261210-170005_probes-removed.log`): frames 690 (prev 694), frames_with_pixels 0,
  GsSetCrt 1, GsPutDispList 0, lump_not_found 0, exceptions 0, SP_min/SP_max
  0x1fffff0/0x1fbfff0 (prev single value 0x1fffff0), top dispatch PC 0x2de4e0 x23.
- Still stuck in `memInit` (same NULL `malloc(0x16C36E4)`) - expected: the binding cap
  `kGuestHeapHardLimit` 0x1F00000 is unchanged. Next: the `game_overrides` layout
  override (design above).

### 2026-12-10 (later 3): per-game memory layout override implemented — boot reaches game loop (sign-off item 3)

Implemented the override design as signed off. Boot **unsticks**: the game passes
`memInit`, runs `cdInit`, and cycles `gameLoop`/`engineFrameStart` for the whole 25 s.

Changes (all KEEP, no TEMP; vendor diff = the 3 pre-existing KEEP files plus the three
new ones; no commit):

- `ps2xRuntime/include/ps2_runtime.h` + `ps2xRuntime/src/lib/ps2_runtime.cpp` (KEEP):
  `setGuestMemoryLayout(heapHardLimit, asyncFloor, asyncTop)` + `guestHeapHardLimit()` +
  `hasGuestMemoryLayoutOverride()`. The setter stores the override and re-pins the async
  pool; `clampGuestHeapBase`/`clampGuestHeapLimit` now use `guestHeapHardLimit()`
  (override-aware) instead of the constant. Ordering verified as predicted:
  `applyMatching` (`ps2_runtime.cpp:1090`) runs in `loadElf` after the default
  heap/async init block (~1040-1060), so the override wins.
- `ps2xRuntime/src/lib/Kernel/Syscalls/System.cpp` (KEEP): `SetupHeap` caps at the
  runtime's effective `guestHeapHardLimit()` instead of the local
  `kDefaultGuestHeapEnd` (unchanged behavior without an override: the old 0x1FF0000
  candidate was clamped to 0x1F00000 anyway).
- NEW `ps2xRuntime/src/lib/game_overrides_champions_of_norrath.cpp` (KEEP): descriptor
  `champions-of-norrath-memory-layout`, elfName `SLUS_205.65`, values
  heapLimit=0x1FB1000, async=[0x1FB1000, 0x1FC0000).
- `CMakeLists.txt` (halogen, KEEP): the CoN override is compiled **directly into
  `halogen-render`** (source of the executable), not into `ps2_runtime`. First attempt
  put it in the static library (also tried an OBJECT library embedded in it): the linker
  drops archive members with no referenced symbols, so `AutoRegister` never ran
  (verified: no `[game_overrides] applying` line, string absent from the executable).
  Compiling the TU into the executable guarantees registration; other executables
  booting CoN can add the same source. Vendor CMakeLists is unchanged.

Run: `make boot-check LABEL=heap-override`, log
`build-render/runs/20261210-175634_heap-override.log` (previous
`20261210-175337_heap-override.log`, override not yet linked):

| metric | previous | this run |
|---|---|---|
| frames | 697 | 689 |
| frames_with_pixels | 0 | **277** |
| max_nonblack | 0 | **34813** |
| GsSetCrt | 1 | 1 (display now 640x447, was 1024x1024) |
| GsPutDispList | 0 | **0** (see below) |
| lump_not_found | 0 | 0 |
| sceCdSearchFile | 0 | **2** |
| exceptions | 0 | 0 |
| SP_min/SP_max | 0x1fbfff0/0x1fbfff0 | 0x1fffe80/0x1ffffc0 |
| top dispatch PCs | 0x2de4e0 x23 (cbTimerHandler) | 0x19123c x16 (engineFrameStart+0x3c), 0x2cf968 x4 (gameLoop+0x920), 0x1448f8 x2 (memInit+0x10, boot-only) |

Log evidence:
- `[game_overrides] applying 'champions-of-norrath-memory-layout'` ->
  `[guest-mem-layout] override: heapLimit=0x1fb1000 async=[0x1fb1000, 0x1fc0000)` ->
  `[game_overrides] applied 1 matching override(s)` (line 10).
- `[SetupHeap] base=0x8ec91c alignedBase=0x8ec920` (line 26); the game then runs past
  `memInit` — the two `memInit__FPvi+0x10` dispatch samples (lines 120/211, RA=0x190750
  = the real `engineInit` call site) are in the function entry region, not the `+0x28`
  byte-fill loop that previously pinned the boot at 22 % of the fill.
- `cdInit` runs: `[sceCdSearchFile] ... path="\BG\DATA"` -> `[sceCdSearchFile:ok]
  lsn=0x17 size=0x5800 sectors=0xb` (lines 375-376) — a real disc file is found.
- First non-black frame at FRAME 687 (34813 px of 286080), stable through FRAME 689
  (end of run); frame extraction now 640x447 (GsSetCrt applied the game's mode).
- `lump not found` = 0, exceptions = 0.

Success criteria: malloc non-NULL (memInit passed, no fill spin), memInit base non-zero
(implied: boot advanced past it; no direct log — the aggressive SetupHeap line only
covers the syscall), cdInit runs (search `\BG\DATA` ok). GsPutDispList is still 0 —
the visible pixels come from the early-screen path; the real display-list pipeline is
likely blocked by the render-internal stubs (`drawObjectsTask_internal`,
`textureClear`, `objectClear`, ...). That is the next investigation, not this step.

### 2026-12-11: EE CD stubs — restored raw-image and loose-file fallbacks (regression fix for 9afc0e8)

`vendor/PS2Recomp` 9afc0e8 moved the EE `sceCd*` stubs onto the shared `VirtualDisc` and dropped
two upstream features. Restored both, uncommitted (vendor working-tree diff = these two files):

- `ps2xRuntime/src/lib/Kernel/Stubs/Helpers/Support.h` (KEEP):
  - Back: `kCdPseudoLbnStart`, `g_cdLeafIndex`/`g_cdLoosePathIndex`/`g_cdLeafIndexRoot`/
    `g_cdLeafIndexBuilt`, `g_nextPseudoLbn`, `g_cdImageSize*`, `getCdImagePath()`,
    `tryGetCdImageTotalSectors()`, `resolveCaseInsensitivePath()`, `ensureCdLeafIndex()`,
    `readHostRange()`, and the loose-numeric-key helpers.
  - `registerCdFile`: VirtualDisc `search` first (real ISO LBN when the cd root folder resolves
    the path); otherwise the original loose-file chain (direct host path -> case-insensitive ->
    leaf index -> loose path index) with pseudo LBNs from `g_nextPseudoLbn`.
  - `readCdSectors`: (1) LSN in the VirtualDisc volume -> `readSector`; (2) registered entries
    (loose files, pseudo LBNs) -> `readHostRange`; (3) whenever `--cd-image` is configured -> raw
    image sectors with bounds check; (4) capped "unresolved LBN" error log.
  - `isResolvableCdLbn`: same three-way order.
- `ps2xRuntime/src/lib/Kernel/Stubs/CD.cpp` (KEEP): `getCdDebugSnapshot` reports the real globals
  again (nextPseudoLbn, imageSize*, cdImage, imageSizePath, leafIndex*, loosePathIndexCount).

Champions unaffected: `make boot-check LABEL=cd-fallbacks`
(`build-render/runs/20261211-142840_cd-fallbacks.log`, previous
`20261211-115305_pre-commit.log`):

| metric | previous | this run | 2nd run (cd-fallbacks-2) |
|---|---|---|---|
| frames | 691 | 657 | 668 |
| frames_with_pixels | 280 | 265 | 271 |
| max_nonblack | 34813 | 34813 | 34813 |
| GsSetCrt | 1 | 1 | 1 |
| GsPutDispList | 0 | 0 | 0 |
| lump_not_found | 0 | 0 | 0 |
| sceCdSearchFile | 2 | 2 | 2 |
| exceptions | 0 | 0 | 0 |
| SP_min/SP_max | 0x1fffe80/0x1ffffc0 | same | same |

`cdInit` still finds `\BG\DATA` (lsn=0x17, same as heap-override run); zero "unresolved LBN" lines
in both new logs. frames_with_pixels 265-271 vs 280 is 25 s-run timing jitter (total frames
657/668 vs 691; prior runs saw 277/280), not a regression. Not committed.

**Follow-up (same day): raw-image precedence fixed.** `readCdSectors`/`isResolvableCdLbn` were
originally restored with VirtualDisc checked first, which shadowed the `--cd-image` raw path for
games that configure an ISO (its LSNs overlap the VirtualDisc volume range). Final order: when
`getCdImagePath()` is non-empty, reads go to registered loose files first, then raw image sectors
(upstream behavior); the VirtualDisc is consulted only when no image is configured, followed by
the loose-file index. Champions unaffected: `make boot-check LABEL=cd-fallbacks-3`
(`build-render/runs/20261211-153031_cd-fallbacks-3.log`, previous
`20261211-152817_gif-measure.log`): frames 681 -> 666, frames_with_pixels 275 -> 265, max_nonblack
34813, GsSetCrt 1, GsPutDispList 0, lump_not_found 0, sceCdSearchFile 2, exceptions 0, zero
"unresolved LBN" lines. Still uncommitted.

### 2026-12-11 (later): real `main` runs — dropped the `ps2_main` stub

`ps2_main_noop` only replicated `engineInit` + a jump; the real `main` (0x2d0818) does far more
after it — the *InitNet funcs, picInit, MC_Init/MC_Configure, DLG_Init, gameobjInit, gameBoot,
gameInit, ~20 lumpLoad/lumpFindResource, `simpleDrawLoop` x3 (splash), initChars, frontEndInit,
frontEndStartInNetMenu, then gameLoop, and after gameLoop returns netFree + launchSRS. Let the
real `main` run (per AGENTS.md "halogen's stubs skip parts of the real boot"):

- `src/main_headless_render.cpp` (KEEP): removed
  `replace_range(0x2d0818u, 0x2d0c8cu, ps2_main_noop, "ps2_main")` from the active stub table.
  (The `ps2_main_noop` line still in `applyHeadlessStubs()` in main_headless_stubs.cpp is the dead
  table — never called — and is left as-is.)
- `src/main_headless_stubs.cpp` (KEEP): `start_skip_init` now hands off to the real `main` the way
  `_start` does. On the `pc==0x1001ec` re-entry (back from `_InitSys`): `a0 = *0x5192C0`,
  `a1 = 0x5192C4`, `$ra = 0x10023c`, `pc = 0x2d0818` (the real `_start` sequence at 0x10022c-0x10023c).
  On `pc >= 0x10023c` (main returned into the replaced range) follow the real `_start` tail: skip
  the dead a1-addiu and `j 0x2ffb08` (crt0 exit: global destructors, then _exit).

Result: full boot (net inits, splash, front end, gameLoop) now runs. It passes `engineInit` + the
whole init sequence and reaches the splash-screen `simpleDrawLoop` (0x2cfc68), where it idles
waiting for input (none in headless). Top dispatch PC 0x2cfca8 (simpleDrawLoop+0x40); display
alternates two splash frames (~95.6k / ~112.2k non-black px), fbp 280, GsSetCrt 1.

**ASan pass + one real fix (found while chasing a boot crash).**
- The "wild .bss write in Store64" ASan global-buffer-overflow that fired 100% on the first GS
  store in `engineInit` was a `[tmp]`-probe artifact: probe-free ASan build the Store64 overflow
  disappears entirely. (Which probe/mechanism carried it was not bisected.)
- Real (benign) guest bug: guest `memcpy` (0x301ffc) is called by `initLump__FPv_0x164338` ←
  `cdProcess__Fv_0x165238` ← `lumpLoad__FPc_0x165b30` with forward overlap (dst 0xf34580, src
  0xf35300, len 0x10c0, src−dst 0xd80) → ASan `memcpy-param-overlap`. Fixed: `ps2_stubs::memcpy`
  chunk loop `::memcpy` → `::memmove` (vendor LibC.cpp). KEEP — PS2-SDK-era guest code calls memcpy
  on overlapping ranges; affects other games. Clean ASan run is fully green (0 ASan errors over
  120 s; frame 2259 extracted, non-black 112234/286080).

Clean probe-free boot, `make boot-check LABEL=real-main`
(`build-render/runs/20261211-190507_real-main.log`, previous
`20261211-185055_real-main-clean-2`):

| metric | previous | this run |
|---|---|---|
| frames | 653 | 652 |
| frames_with_pixels | 564 | 564 |
| max_nonblack | 844305 | 844305 |
| GsSetCrt | 1 | 1 |
| gs_kick_lines | 96 | 96 |
| display_fbp | 280 | 280 |
| lump_not_found | 0 | 0 |
| sceCdSearchFile | 2 | 2 |
| exceptions | 0 | 0 |
| top dispatch PC | 0x2cfca8 | 0x2cfca8 |

**OPEN — fps split.** Probe-era runs hit ~60 fps (1492 / 1573 frames per 25 s); every clean run is
~26 fps (647 / 652 / 653), reproduced exactly on an idle machine (load 0.34) and steady from t+1 s
over a timestamped 30 s run. Mechanism unknown; the probes' own cost cannot explain a 2.3x gap. Not
chased further because re-adding the probes contradicts the "then remove them" instruction; left as
a logged follow-up.

**Dispositions.** KEEP: render.cpp stub-table change, main_headless_stubs.cpp `start_skip_init`
handoff, vendor LibC.cpp memmove. REMOVED (all TEMP): every `[tmp]` probe (Store64 / dispatch / irq /
GS / Support.h dispenv-regpair / …) — verified `grep '\[tmp'` in src + vendor runtime = 0 matches;
full probe diff backed up to `/tmp/vendor_diff_before_probe_strip.txt` (981 lines) if re-needed.
`build-asan/` scratch dir still on disk (sandbox blocks `rm -rf`); delete manually if wanted.
Not committed.

## 2026-12-12: memory-card check — boot now passes the MC screen (real MC path, no stubbing)

Boot previously sat on the "Searching for memory card (8MB) ... Accessing... Please do NOT remove"
screen (`mcProcess` 0x2d0ed0). Goal: make the existing MC support work so boot gets past it.

**Measured (which MC path the game uses).** The game's MC layer is the HLE `ps2_stubs::sceMc*`
family driven by `MCA_Process` (0x25c038) / `serviceResult` (0x25c350); the IOP mcserv/SIO2
path is NOT involved — `SifSetDma` is never called (count 0 in a run) and 0x2d46e0 is
`scePadGetSlotMax` (returns 1), not an MC slot-max SIF RPC. No SIF dispatch work was needed.

GetInfo result handler `0x25c488` (serviceResult jump table @0x475660 idx 8), disassembly-verified:
`Present[idx]=0` first; `type=[0x485C14]`, if `type!=2` jump 0x25c570 (Present stays 0); else
`slotMax=scePadGetSlotMax()`; if `slot>=slotMax` set `r=[0x485BFC]=-10`; else with
`a1=r=[0x485BFC]`: `r==-1` → `Formatted[idx]=1`; `r==-2` → `Formatted[idx]=0`; (else untouched);
if `r<-9` Present stays 0 (absent), else `Present[idx]=1`. So present+formatted needs
**type==2 AND slot<slotMax AND result==-1** (kMcResultChangedCard).

**Root cause + fix.** The old `sceMcGetInfo` reported *both* slots present (empty dir = "card"),
which sends `runConfigure` down the two-card path (state 2→3→4→5, stuck; pre-fix log showed
P0=1 P4=1, F0/F4 = 0xffffffff garbage). Fix in
`vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel/Stubs/MemoryCard.cpp` (KEEP): `sceMcGetInfo` now
models presence per slot — mc0 (port 0) is the PS2 slot: an existing directory is a present,
formatted 8 MB card (empty = valid card with no saves); mc1 (port 1) is present only when it
actually holds content. Present → `cardType=2, freeBlocks=0x2000 (kMcFreeClusters), format=1,
state.formatted=true, result=kMcResultChangedCard (-1)`.

**Wiring (KEEP).** `src/main_headless_render.cpp`: new `--mc-root DIR` option (dir holding
`mc0/`+`mc1/`); when omitted, auto-detects by walking up from cwd until an `mc0/` folder is
found (covers `build-render/`), and sets `IoPaths::mcRoot` to the `mc0/` path itself
(`getMcRootPath()` derives port 1 as the sibling). Prints `[render] MC root: ...`.

**Result.** Boot now moves past the MC screen. Post-fix state sequence: 0xffffffff → 1 → 2 → 7 → 8,
P0=1 P4=0 F0=1; `[MC] Chdir port=0 '/BASLUS-20565' -> result=-4` (save dir absent — expected on
the empty card); `PS2 scePrintf: postMC 0k 0k`. State 8 in `runConfigure` (0x252a08) is the steady
input-wait loop for the **no-save-data screen** (disassembly-verified: draws message keys
0x474EF0/0x474F08 — ELF rodata strings `Memcard2NoConfigFiles` / `MemcardContinueBack` — then
re-dispatches to itself, no timeout). Screen (OCR of a frame dump): "Memory card inserted or
PlayStation(R)2 in MEMORY CARD slot 1: / Champions of Norrath data is not present this [session]
/ (O) Continue  (X) Back", with a two-frame animated background (~45.8k / ~3.5k bright px,
steady). Frames: `--dump-frames /tmp/frames_mcfinal` (clean build), e.g.
`/tmp/mcfinal_hi.png` (converted from `frame_000869.ppm`). The empty-card "no save data /
create new" flow is exactly where it should be; continuing past it needs PAD input.

**Boot check (before/after).** Before = `build-render/runs/20261212-004940_mc-free512.log`
(pre-fix tree, LABEL=mc-free512); after = `build-render/runs/20261212-040258_mc-fix.log`
(LABEL=mc-fix):

| metric | before | after (mc-fix) |
|---|---|---|
| frames | 656 | 652 |
| frames_with_pixels | 566 | 562 |
| max_nonblack | 844305 | 844305 |
| GsSetCrt | 1 | 1 |
| gs_kick_lines | 96 | 96 |
| display_fbp | 280 | 280 |
| lump_not_found | 0 | 0 |
| sceCdSearchFile | 2 | 2 |
| exceptions | 0 | 0 |
| top dispatch PC | 0x2cfca8 | 0x2cfca8 |

Top PC 0x2cfca8 is `simpleDrawLoop__FPFv_i`+0x40 — the generic idle draw loop, which is also
where the pre-fix MC screen idled, so the counters are nearly identical by construction; the
discriminating evidence is the displayed screen (MC search screen → no-save-data screen) and the
MC call sequence in the logs, not the dispatch-PC metric.

**Dispositions.** KEEP (vendor, 24+/5- in `git -C vendor/PS2Recomp diff`): the `sceMcGetInfo`
presence-model hunk in MemoryCard.cpp. KEEP (halogen): `--mc-root` wiring in
main_headless_render.cpp. REMOVED (all TEMP): the `[MC-STATE]` probe in `sceMcSync` and the
enhanced `[MC] GetInfo`/`[MC] Sync` RUNTIME_LOG lines — restored to original text, verified the
vendor diff now contains only the GetInfo hunk. No `replace_range` stubs added or changed.
Not committed.

### 2026-12-12 (later): GetInfo latch fix, slot naming, and scripted pad input

**Fix 1 — `sceMcGetInfo` "-1 once, then 0".** Real hardware reports `kMcResultChangedCard`
(-1) once per port after boot, then `kMcResultSucceed` (0). The game's result handler
(`MCA_Process` helper at 0x25c488) sets the slot's `Formatted` flag **only** on -1 while
keeping `Present` set on 0, so the first GetInfo per port must be the -1 one. Added a
`reportedChanged` latch to `McPortState` in MemoryCard.cpp: first GetInfo for a present
port returns -1, all later ones return 0. Verified by run: log shows
`[MC] GetInfo port=0 ... result=-1` exactly once, then `result=0` x3; port 1
(type=0, absent) `result=-4` x3. Champions still reaches the "data is not present /
Initialize?" no-save screen (frames ~244-500, two-frame ~81.8k/~105.3k anim), screenshot
`/tmp/pad_mcscreen_nosave.png`.

**Fix 2 — slot naming.** Corrected the "PS2 slot / PC slot" comment: port 0 and port 1
are memory card **slots 1 and 2**. New presence model (MemoryCard.cpp): slot 1 (mc0/) is
present whenever its directory exists (an empty dir is a valid formatted 8 MB card with
no saves); slot 2 (mc1/) is present **only if its directory holds files**, so it reads as
empty unless mc1/ actually contains files. That is a deliberate default for **all**
games: reporting both slots present sends the game's `runConfigure` down the two-card
path where it stalls.

**Vendor Pad.cpp press-mode fix (real PS2Recomp bug).** The game's pad path is
padInit 0x167538 -> padProcess 0x167e68 -> padGetUnprocessedData 0x167708, which gates
button data on mode byte 0x79 (analog + press mode, after `scePadEnterPressMode`) at
0x167820. The stub reported 0x73 (analog only) in press mode and a zero connection byte,
so the game never saw any presses. Now: `data[0] = 0x01` (connection byte;
readPadPortData only runs for open ports) and `data[1] = 0x79` when analog + press mode
(0x73 analog-only, 0x41 digital unchanged).

**halogen: `--pad-script`.** Deterministic scripted pad input in
src/main_headless_render.cpp, e.g. `--pad-script "600:CROSS,900:START"`. Syntax:
comma-separated `FRAME:BUTTONS` entries, BUTTONS may combine names with `+` (libpad bit
names: SELECT L3 R3 START UP RIGHT DOWN LEFT L2 R2 L1 R1 TRIANGLE CIRCLE CROSS SQUARE).
FRAME is the PPM dump number (the frame first showing the press is `frame_F.ppm`); each
press is held for 10 frames. Feeds the existing pad path via
`ps2_stubs::setPadOverrideState` (active-low button mask, sticks centered) before each
frame's guest work — no stubs bypassed.

**MC-screen walkthrough with `--pad-script "500:CROSS,1400:CROSS"`**
(fresh card dir /tmp/mcfresh2, log /tmp/run_padcross.log, 2622 frames):
no-save screen (state 8) -> CROSS@500 -> init burst (Mkdir `/BASLUS-20565`, auto icon
files, 5 file opens) -> screen C "Data initialization is complete! / (O) Continue"
(state 25, frames 510-1401) -> CROSS@1400 -> state 29 -> state -1 -> MC config exits
(`preMainLoop`, `to level intro`), no further MC calls (18 `[MC]` lines total, all
before frame 500) -> full-screen intro (frames 1405-1815, ~844k bright px, not the SOE
splash) -> steady post-intro screen (frames 1816+, ~211k, large central panel
rows 57-350) with the game in the real engine loop (dispatch 0x19123c =
`engineFrameStart__FUib`+0x3c, 0x2cd900 = `loadThreadMain__FPv`+0x68). Post-intro screen
name unverified (no image viewer here); it is the first screen after the intro cutscene,
presumably the main menu. PNGs: `/tmp/pad_after_cross_screenC.png` (screen C),
`/tmp/pad_level_intro.png` (intro), `/tmp/pad_after_intro_main.png` (post-intro).

Note: on screen C, **CIRCLE is not accepted** — state 25 (0x2537a8) checks only mask A
(0x484054, the runtime-built button table), while state 8 uses both mask A (-> 12, init)
and mask B (0x484058, -> 3, back). Empirically CROSS is the "Continue" button on both
screens despite the "(O)" glyph.

**Boot check.** Before = `build-render/runs/20261212-040258_mc-fix.log` (652 frames /
562 with_pixels / max_nonblack 844305); after = `build-render/runs/20261212-124426_pad-script.log`
(629 / 540 / 844305). GsSetCrt 1, gs_kick 96, display_fbp 280, lump 0, searchFile 2,
exceptions 0, top PC 0x2cfca8 in both — no regression; the frame-count delta is run-to-run
drift at the idle no-save screen.

**Dispositions.** KEEP (vendor, `git -C vendor/PS2Recomp diff --stat` = MemoryCard.cpp
33 +, Pad.cpp 4 +-): the GetInfo latch + presence-model hunk and the press-mode hunk,
both real PS2Recomp gaps that would affect other games. KEEP (halogen): `--mc-root` and
`--pad-script` in main_headless_render.cpp, slot 1/2 comments. No TEMP instrumentation
left (`rg "\[tmp\]"` clean), no `replace_range` stubs added or changed. Game-side
side effects: 0-byte `mc0/BASLUS-20565/{icon.sys,icon.ico}` from runs. Not committed.

## Net-mode flag / boot args (2026-12-12)

**Measurement (before the change).** PS2Recomp zero-fills bss and never writes the
boot-args block `_args` @ 0x5192c0: measured `argc=0 argv=0x0` (log
`/tmp/run_printf_ra2.log`, `[tmp-ARGS] pre-install`). Real-hardware disc boot is
`argc=1, argv[0]="cdrom0:\SLUS_205.65;1"`.

**What main does with the block** (disassembled 0x2d0b10-0x2d0c54, real main runs in
the render build — no ps2_main/engineInit replaces in `main_headless_render.cpp`):
scan 1 (0x2d0b10-0x2d0b6c) strcmps `argv[1..argc-1]` (starts at i=1) against
`"--net"` (string @ 0x4867d8) and only on a match does `sb 1, -0x41c7($gp)` — the
net-mode flag at **0x483829** (gp = 0x4879f0). Scan 2 (0x2d0bb0-0x2d0c08) strcmps
argv against `"0"` (0x48b138, a net-play mode arg). The flag gates
`frontEndStartInNetMenu__Fv` (jal 0x2d0c48, guarded by `lb`+`bnez` at 0x2d0c0c/0x2d0c1c);
flag=0 takes the offline path: `frontEndInit(0)` (0x2d0c24) then straight to
`gameLoop` (0x2d0c54).

**Values after the install.** flag(0x483829)=0: pre-scan (CHECKSTACK ra=0x2d0874),
post-scan (ra=0x2d0ba0, 150 s run), and on every once-per-second sample (24 samples
in the 25 s run, 45+ in the 150 s run, all `argc=1`). Offline path taken; the boot
timeline is byte-identical to pre-install (splash ~58k px frames 89-337, MC screen
~212k frames 339-598, no-save "data is not present / Initialize?" 2-frame
81.8k/105.3k animation from ~679). Boot check
`build-render/runs/20261212-190148_netflag-offline.log`: 686 frames, GsSetCrt 1,
gs_kick 96, display_fbp 280, lump 0, exceptions 0, top PC 0x2d5128 — no regression
(max_nonblack 627235 vs previous 837984 is one mid-transition frame at the
splash->MC switch, ~frame 340, sampled at a different instant).

**Change (KEEP, halogen).** `start_skip_init` (src/main_headless_stubs.cpp, at the
0x1001ec handoff to real main) installs `argc=1, argv=0x5192d0` with the string
`"cdrom0:\SLUS_205.65;1"` in unowned bss at 0x5192d0 (next symbol dataBlock @
0x519440), exactly what the PS2 kernel leaves for a disc boot. argv[0] is never
read by either scan (both start at i=1), so the change is behaviorally neutral
today but is the faithful state.

**[tmp] instrumentation — remove before commit.** `tmpDumpBootArgs` pre/post-install
dumps in `start_skip_init`; caller traces in `_engineCheckStack_noop` and
`sceSifQueryMaxFreeMemSize_noop`; once-per-second `[tmp-NETFLAG]` sampler +
`[tmp-THREADS]` snapshot in main_headless_render.cpp; and in `ps2_main_noop` the
one-shot post-scan sample + entry trace (dead in the render build: ps2_main_noop is
only referenced from the never-called `applyHeadlessStubs()` table).

## Checkpoint review: INTC cause 0, probe cleanup, pad walkthrough (2026-12-12)

### INTC cause 0: comment fix + IMR measurement

The `dispatchIrq(false, 0u);` added at `VBlankStart` in EeScheduler.cpp carried a
comment with swapped INTC numbers. PS2 INTC causes are 0 = GS, 1 = SBUS,
2 = VBLANK_START, 3 = VBLANK_END (ps2sdk `INTC_GS=0`, `INTC_VBLANK_S=2`), matching
the game's own registration: `gsIntHandler__Fi` on cause 0, `vblankHandler__Fi` on
cause 2. So the dispatch raises a GS interrupt (cause 0) every vblank, not a
"vblank handler" interrupt. **Comment fixed** in
`vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel/EeScheduler.cpp` (VBlankStart case);
no behavior change (KEEP).

**Measurement of what the GS event is.** `gsIntHandler__Fi` @ 0x15fac8
(disassembled): `addiu $sp,-0x10; sd $ra; jal 0x15ed18 <reloadDMA__Fi>; addiu
$4,$zero,-0x2; sync; addiu $2,$zero,1; jr $ra`. It checks **no CSR bits** — it just
reloads DMA unconditionally, so the handler cannot discriminate the event.
The IMR decides: 20 s run with temporary IMR/SIGNAL/FINISH probes (log
`/tmp/run_imr_signal.log`, probes since removed): GS IMR @ 0x12001010 =
**0x7d00 constant** — bits 8 (signal), 10 (hsync), 11 (vsync), 12 (write), 13
(exhs), 14 (exvs) unmasked, **bit 9 (finish) masked** (bit defs per ps2sdk
`ee/libgs/include/libgs.h`). Probed GS register writes: **0 SIGNAL writes**
(0x1008), **128 FINISH writes** (0x1009, capped log, one per vsync tick).
Conclusion: for Champions the per-frame cause-0 source is the **VSYNC GS event**
(IMR bit 11); FINISH is masked and SIGNAL is never written.

**Proposal (not implemented):** raise cause 0 from the GS event itself, gated by
IMR — in `GS::writeRegisterUnlocked`, `GS_REG_SIGNAL` (0x1008) -> cause 0 if IMR
bit 8, `GS_REG_FINISH` (0x1009) -> cause 0 if IMR bit 9, plus the vsync edge ->
cause 0 if IMR bit 11; then drop the unconditional `dispatchIrq(false, 0u)` at
VBlankStart. Keep dispatching cause 2 as today. The current unconditional
approximation works (dispatching only cause 2 deadlocks games whose VBLANK/draw
handler sits on cause 0), so treat the refinement as correctness, not a bug fix.

### [tmp] probe cleanup

All `[tmp]` instrumentation removed: `gs_frontend.cpp` (3 probes), `Stubs/TTY.cpp`,
`ps2_runtime.cpp`, `main_headless_stubs.cpp` (6 sites incl. the boot-args dump),
`main_headless_render.cpp` (once-per-second net-flag/threads sampler). Cleanup also
restored an incidental `default: break;` drop in `gs_frontend.cpp`'s register
switch and a blank line in TTY.cpp that the probe removals had left behind.
`rg "\[tmp" src vendor/PS2Recomp/ps2xRuntime` clean;
`git -C vendor/PS2Recomp diff --stat` now = EeScheduler.cpp 14+ (comment),
MemoryCard.cpp 33+-, Pad.cpp 4+- only. The "[tmp] instrumentation — remove before
commit" note in the net-mode section above is done.

### Pad script through to the screen after LOADING

`./halogen-render ../bin/disc/SLUS_205.65 --max-calls 100000
--pad-script 500:CROSS,1400:CROSS,1650:CROSS --dump-frames /tmp/frames_pad4`
(fresh empty mc fixture, 25 s, 3721 frames). Screen timeline (max non-black px):
SOE splash 86-311; memory card screen 312-502; CROSS@500 -> no-save "data is not
present / Initialize?" 506-1407; CROSS@1400 -> "Battery initialization is
complete! (O) Continue" 1416-1657; CROSS@1650 -> 1658 black, 1659-1662
transition, 1663-1667 a 752k-px banded screen (identity unverified), 1668-1688
rising 163k->210k, **1689-3720: constant 210962 px = the main menu, drawn twice
vertically** (the known double-draw artifact). That is the screen after LOADING:
PPM `/tmp/frames_pad4/frame_002000.ppm` (PNG `/tmp/g_003000.png`); banded frame
`/tmp/frames_pad4/frame_001665.ppm` (PNG `/tmp/g_001665.png`).

**Open issues (documented, not fixed now):**
- The intro movie renders as garbage (IPU decode) — ~15 corrupted frames every
  ~150 during the "Battery initialization" screen (frames_pad3) and in the
  1659-1688 transitions.
- Menu screens are drawn twice vertically (two stacked copies of the same
  content) from ~frame 1689 onward.
- **NEW:** ~25 frames into the menu screen (right after frame 1693) the dispatch
  thread dies: `EXCEPTION in dispatch: EE invocation stack space exhausted`,
  PC=RA=0x17286c inside `texProcessDecompress__Fv` (0x172838), $sp 0x1ffff60,
  $gp normal. The display then freezes (frames 1700 and 3720 byte-identical).
  exceptions 0->1 vs previous runs. The only jal in the function is
  `WakeupThread` (0x2d5010) at 0x172864; 0x17286c is a `lui`, so no self
  recursion is visible — why the host EE invocation stack exhausts is
  unexplained. Top PCs of the run: 0x171760 (in `vqDecompress__FP8_texturei`
  0x1712f8) x68, 0x2d5128 x22, 0x190c50 x13.

**Boot checks.** Post-cleanup: this =
`build-render/runs/20261212-220205_post-cleanup.log` vs prev =
`build-render/runs/20261212-190148_netflag-offline.log`: frames 686->683,
with_pixels 598->593, max_nonblack 627235, GsSetCrt 1, gs_kick 96, display_fbp 280,
lump 0, exceptions 0, SP range 0x1fbfff0-0x1ffff60 — no regression.
Pad walkthrough: this = `build-render/runs/20261212-221039_pad-past-init.log` vs
prev = `build-render/runs/20261212-220326_pad-through-loading.log`: frames
2502->3721, with_pixels 2417->3634, max_nonblack 627235->752137, GsSetCrt 1,
gs_kick 96, display_fbp 280, lump 0, sceCdSearchFile 2, **exceptions 0->1** (the
new crash), dispatch_lines 83->124. (SP_max 0x6e59e0 in the table is a sampling
spike; the dump's $sp 0x1ffff60 is normal.)

Not committed.

## 2026-12-13: GS FINISH raises INTC cause 0; invocation-stack crash measured (not fixed)

### Corrections to 2026-12-12 findings

- **GS IMR bits are MASK bits (1 = masked).** The game's IMR is 0x7d00: bit 9
  (FINISHMSK) clear; bits 8 (SYNCS), 10 (SIGNALMSK), 11 (VSYNCMSK) set. FINISH is
  the only GS interrupt the game enables — matching its one-FINISH-per-frame
  write. (The 2026-12-12 session had treated the bits as enable bits.)
- **The frame called "main menu" (`/tmp/g_003000.png`) is a second LOADING
  screen** (map background, drawn twice vertically). Boot reaches it, then the
  dispatch thread dies with `EE invocation stack space exhausted`.
- **Frame counts are host-extraction speed, not game speed** (~27 frames/s busy
  loop after the EE blocks). 3721 (old run) vs 679 (new run) in 25 s is not a 5x
  regression; the old run's tail was a frozen post-crash display.

### What changed (vendor/PS2Recomp, all KEEP, not committed)

- `ps2xRuntime/include/runtime/gs/gs_frontend.h` + `src/lib/gs/gs_frontend.cpp`:
  `GS::setIntcCauseCallback(std::function<void(uint32_t)>)`; the `GS_REG_FINISH`
  case sets `csr.fetch_or(0x2)` and, when IMR bit 9 is clear, calls the callback
  with cause 0.
- `ps2xRuntime/src/lib/ps2_runtime.cpp`: `syncCoreSubsystems()` installs the
  callback forwarding to `m_eeScheduler->dispatchIrq(false, cause)`.
- `ps2xRuntime/src/lib/Kernel/EeScheduler.cpp`: VBlankStart no longer
  unconditionally dispatches cause 0. It dispatches cause 0 only when IMR bit 11
  (VSYNCMSK) is clear — an addition beyond the literal ask, inert here (IMR
  0x7d00 masks it) — then cause 2 as before. The comment block from the
  2026-12-12 session was rewritten to document the mask semantics.

Measured: FINISH writes reach `GS::writeRegisterUnlocked` with remapped reg
number `GS_REG_FINISH` 0x61, value 0x200000000 (95+ probe hits pre-change);
MMIO 0x12001009 and the gs32 path are never used. Post-change: ~1280 FINISH
writes in 25 s, each raising cause 0 with IMR constant 0x7d00 (bit 9 clear,
INTC mask enabled). Draw-complete is still signalled: `gsIntHandler__Fi`
0x15fac8 -> `reloadDMA__Fi` 0x15ed18 appears in dispatch samples, and the 25 s
boot-check shows 0 exceptions.

### Boot check (final, post-cleanup)

this = `build-render/runs/20261213-142727_gs-finish.log` vs prev =
`build-render/runs/20261213-135834_gs-finish.log` (instrumented build, same
behavior): frames 679->684, with_pixels 589->595, GsSetCrt 1, gs_kick 96,
display_fbp 280, lump 0, sceCdSearchFile 2, exceptions 0->0, dispatch_lines 22,
SP 0x1fbfff0-0x1ffff90, top PCs 0x2d5128 (WaitSema) x13, 0x15ed18 (reloadDMA) x3.
No exception in the 25 s window. (max_nonblack 733720->353001 is animation-phase
sampling, same screen.)

### The crash remains — and the measurement shows it is not recursion

60 s run (`/tmp/run_gsfinish5.log`, pad 400/800/1200/1600): reaches the second
LOADING screen (frames ~1685, ~210k px) then `EXCEPTION in dispatch: EE
invocation stack space exhausted`. Temporary instrumentation at the throw site
(`EeScheduler::invocationStackTop`) measured:

- **Invoking thread 2 (the main game thread), invocation depth = 0,
  pending = 0** — no nested invocations, no recursion.
- The failing allocation is the per-(thread, depth) *callback-stack* slot. The
  scheduler reserves one 0x4000 (16 KiB) slice of the async-callback-stack pool
  per distinct (guest-thread, invocation-depth) pair and never releases it. The
  champion-overrides file pins that pool to [0x1FB1000, 0x1FC0000) = 60 KiB =
  **exactly 3 slots**. Reserved at crash: (thread 3, depth 0), (thread -1,
  depth 0), (thread 1, depth 0). The 4th request — (thread 2, depth 0), the
  main game thread's base callback stack — cannot fit; throw.
- The dump PC/RA is just where the EE happened to be when the exception
  propagated to the dispatch thread: this run RA=0x17286c (the `jal
  WakeupThread` inside `texProcessDecompress__Fv` 0x172838), another run
  PC=RA=0x2cf4fc (inside `gameLoop__Fv` 0x2cf048). Same event, different
  sampling — the 2026-12-12 "mystery" of the texProcessDecompress crash site is
  explained.
- Note (verified against the CPU-dump labels and `SetupThread`): this
  recompiler's `R5900Context` uses **r[28] = $gp, r[29] = $sp** (off by one
  from the classic MIPS numbering). `invocationStackTop()` sets $sp for
  invocations that arrive with $sp == 0 (all IRQ invocations do).

So the crash predates the FINISH change (the 2026-12-12 unconditional per-vblank
cause 0 crashed the same way at the same LOADING-screen phase) and is not
caused by it: the 60 KiB pool simply cannot hold 4 threads' worth of callback
stacks, and the crash fires the first time thread 2 (the game loop) receives an
IRQ while running.

### Open issue (measured, deliberately not fixed this session)

The pool cannot grow down: the guest heap's first request ends at 0x1FB0004
(only 0xFFC below the 0x1FB1000 heap cap), and the main EE stack occupies
[0x1FC0000, 0x2000000). A 4-slot pool (64 KiB) needs 4 more KiB with nowhere to
take them. Real options, for a later session: (a) run (thread, depth 0)
invocations on the thread's own guest stack when it has one (real hardware runs
IRQ handlers on the current thread's stack), or (b) share slots between depths
of the same thread, or (c) shrink the slot size. Any of these is a scheduler
design change, not a game-specific patch.

All `[tmp]` instrumentation removed; `git -C vendor/PS2Recomp diff --stat` =
gs_frontend.h, EeScheduler.cpp, gs_frontend.cpp, ps2_runtime.cpp (this session)
plus pre-existing MemoryCard.cpp and Pad.cpp from 2026-12-12. Not committed.

## 2026-12-13 (evening): async-callback pool moved to 0x80000-0x100000, invocation-stack crash fixed

Closes the "Open issue" above. Both remaining options were measured; the pool
move won.

### Option (a): depth-0 invocations on the thread's own guest stack — tried, DISPROVED

Implemented registration `$sp` for IRQ/alarm/gsvsync invocations (handler used
the preempted thread's live stack, as on real hardware). Result: the IRQ
handler aliases the preempted thread's stack and clobbered `initVIF__Fv`
(0x18f118)'s saved `$ra`; the main thread then "reached pc=0 from
branch_pc=0x18f1f0" (the dead `jr $ra` at the end of `initVIF__Fv`) and the
boot died around frame 76: `20261213-164630` — 1717 frames, 0 with pixels,
gs_kick 0, 1 exception. Changes in `EeScheduler.cpp` / `ps2_runtime.cpp`
reverted via `git checkout --`; both files are clean. Do not retry.

### Option (b) as actually shipped: move the pool to kernel-memory space

Measured a full pad-script run for guest/runtime traffic in [0x80000, 0x100000)
(real hardware runs interrupt handlers on kernel memory below the game, which
loads at 0x100000): exactly **one** store — `Ps2FastWrite32` to 0x82000 during
boot — and no reads. The rest of the arena-low region is dead. (Caveat kept in
the code comment: the single 0x82000 store is unexplained but observed to be
harmless; if boot ever regresses, re-check that address first.)

Change (KEEP), `ps2xRuntime/src/lib/game_overrides_champions_of_norrath.cpp`:

- `kHeapHardLimit = 0x01FC0000u` (was 0x01FB1000 — heap now gets its full
  range up to the EE stack base; first malloc ends at 0x1FB0004 so nothing
  collides).
- `kAsyncFloor = 0x00080000u`, `kAsyncTop = 0x00100000u` (was
  0x01FB1000/0x01FC0000). Pool is now 0x80000 = 32 slots of 0x4000, versus
  the 3 slots that exhausted.

`git -C vendor/PS2Recomp diff --stat` after the session: only this file
(29 insertions, 10 deletions). No `replace_range` stubs changed, no `[tmp]`
instrumentation left.

### Boot check (60 s, the exact regression command)

`make boot-check LABEL=async-pool EXTRA="--pad-script
500:CROSS,1400:CROSS,1650:CROSS --mc-root <fresh copy of
tests/fixtures/mc-empty>"`, `build-render/runs/20261213-170534_async-pool.log`:
1651 frames, 1561 with pixels, max_nonblack 848884, GsSetCrt 1, gs_kick 96,
display_fbp 280, lump 0, sceCdSearchFile 2, **exceptions 0**, SP 0x1fffe30 -
0xffff0, top dispatch PCs 23x 0x2d5128 (WaitSema), 14x 0x15ed18
(reloadDMA), 8x 0x19123c. Baseline with the crash:
`20261213-161809_async-baseline.log` (1589 frames, exceptions 1: "EE
invocation stack space exhausted").

Note: with 1651 frames the 1650:CROSS press *does* fire in this run; earlier
60 s frame-dump runs produced only ~1511-1520 frames, so 1650 never fired
there. `--pad-script` takes **frame numbers** ("FRAME:BUTTONS"), not
milliseconds; each press is held 10 frames.

### Screen sequence and the answer to "what follows the second LOADING"

From `--dump-frames` runs at ~25 fps (60 s): frames 0-~86 black; **A**
(~87-211) LOADING #1; **B** (~213-337) LOADING #2; **C** (~339 onward) the
screen that follows the second LOADING.

- C is **interactive and waits indefinitely**: a 60 s control run with zero
  input stays on C for the entire run (`grep -c 'to level intro'` = 0). 1 Hz
  blink (frame-mean luminance 14.5 <-> 32.8), dark textured panel y75-175,
  dense art y230-360.
- **Two CROSS presses are needed**: press 1 (frame 500 / 1000 in T1/T2)
  selects — subtle change only (dark phase 14.5 -> 13.0, no transition,
  `to level intro` = 0). Press 2 (frame 1400 / 1200) confirms: transition 5
  frames later, then **D** (blink 29.5 <-> 48.7, ~120 frames) then **E**, a
  bright animated screen (frame means 66-77) — the **"level intro"
  cinematic**: in the official run `PS2 scePrintf: preMainLoop 0k 0k` and
  `PS2 scePrintf: to level intro` + `gameclear` print immediately after the
  last Method1 FRAME 1405, before FRAME 1406.
- From the transition onward the Gs snapshot switches to Method2 (4 MiB raw
  VRAM, `[debug] Method2: snapSize=4194304 outW=640 outH=448`), and the PPM
  writer emits only the first 860160 bytes — so dumps of D/E from frame ~1406
  on are garbled; E is identified by log prints + brightness profiles, not by
  a readable image. D frames (e.g. /tmp/frames-t2/frame_001250.ppm) are still
  Method1 640x447 and clean.
- Frame text is not machine-readable here (view_image unavailable; ASCII
  renders at any threshold are texture noise), so A/B/C/D/E are named by
  behavior, not by their on-screen text.

Scratch artifacts (disposable): logs /tmp/run_ctrl3.log, /tmp/run_t1.log,
/tmp/run_t2.log, /tmp/run_frames2.log; frame dumps /tmp/frames-{ctrl,t1,t2,
async}; mc copies /tmp/mc-*. Not committed.

### 2026-12-13 correction: screen identities (frames viewed by Claude)

The screen names above were inferred without viewing the frames and are wrong:
- frame 700 ("screen C") is the memory card prompt "Champions of Norrath data is not present ...
  Initialize? (X) Continue (O) Back", not a post-loading menu.
- frame 1250 ("screen D") is the "LOADING - PLEASE WAIT" screen (warrior artwork).
- frame 1405 and later are striped garbage: from the transition on, frame capture falls back to
  Method2 (raw VRAM), so these frames do not show what is displayed.
So the run went: memory card prompt -> CROSS at 1400 initialises the card -> LOADING -> "to level
intro" -> unknown (capture garbage). The "two presses needed" model is most likely a timing artefact
(the press at frame 500 lands before the prompt is up). PNGs: build-render/runs/halogen-screenC-700.png,
halogen-screenD-1250.png, halogen-pre-intro-1405.png. Next: fix frame capture after the transition,
then view the frames.

### 2026-12-13: Method-2 frame capture now decodes the displayed buffer

**Why capture switched to Method2 (measured, not assumed):** during every screen
switch the game turns both CRTs off (PMODE=0) for a few vsyncs while it swaps
display buffers (DISPFB2 toggles 0x1518 <-> 0x155e). While PMODE=0 the host
presentation is empty (no valid CRT), so `latchHostPresentationFrame()` returns
nothing and the dumper fell back to Method2, which at the time copied the raw
4 MiB VRAM snapshot linearly -> striped garbage. Transition vsyncs in
`/tmp/run_measure3.log`: 28, 39, 1196, 1428, 2287, 2296, 2977, 2980, 8895, 8926,
9540, 9710 (transition to level intro at 0xd5b->0xd63).

**Fix (`src/main_headless_render.cpp`, KEEP):** new `decodeDisplayBuffer()` reads
`runtime.memory().gs()` (PMODE/DISPFB/DISPLAY), picks the enabled CRT
(PMODE 0x2 = CRT2-only in this game), and decodes the named FBP
block-interleaved (PSM CT32 via GSPSMCT32, CT16 via GSPSMCT16, else black),
with the display size from the DISPLAY register (dw=2560/magh=3 -> 640,
dh=446 -> 447) and a static fallback. The Method-2 path calls it on the
display snapshot instead of `assign(snap, snap+snapSize)`.

**Verification:** 75 s run, fresh mc copy: `/tmp/run_fix1.log`,
`/tmp/frames-fix1/` (1900 PPMs, 1899 x P6 640x447; only frame 0 is 640x448).
18 Method-2 decodes, all real content (transition frames 1406-1410 non-black
55229 -> 105327 -> 210706, previously garbage). All temp vendor instrumentation
removed; `git -C vendor/PS2Recomp diff` is clean (async-pool override is
committed as af0e767). Re-runs with the final binary: `/tmp/run_fix2.log`
(killed at frame 751, 19 fps), `/tmp/run_fix3.log` (271 frames in 75 s -
environmentally slow, load spikes, not a regression), `/tmp/run_fix4.log`
(clean 75 s run).

**Screen sequence (viewed with view_image this session; PNGs /tmp/view_*.png):**
0 black; ~86 SOE (Sony Online Entertainment) splash; ~250 "developed by
snowblind studios" (blue field); ~340-500 memory-card prompt "Champions of
Norrath data is not present. This game requires 849KB of free space.
Initialize?" (X Continue / O Back); ~503+ "Data Initialization is complete!"
(X Continue); CROSS at frame 1400 -> "to level intro" print (frame ~1405) ->
~1406-1536 LOADING "PLEASE WAIT" (hand-drawn map background); ~1537 white
flash; ~1557+ **main title screen: "CHAMPIONS OF NORRATH - REALMS OF
EVERQUEST"** with menu Start New Game / Load Saved Game / Options / Credits and
X Accept, animated rocky background (orange ~1600, green ~1780). So the screen
after LOADING is the title screen, not a cinematic.

**Open finding (rendering, not capture):** the captured 640x447 frame contains
the composed 640x224 screen TWICE - top band rows 0-223 and bottom band rows
224-447, pixel-identical on static screens (row 120 vs 344 in frame 700: mean
diff 1.0/765) with the bottom band lagging ~1 frame or going stale on animated
ones (frames 1600, 1780; frame 1406 has only the top band filled). Both
independent decode paths (Method1 host presentation, Method2 raw-VRAM decode)
show the same doubling, so it is in the backend VRAM: the game writes the
screen to two 224-row bands of the FBP every frame (splashes write only the
top band). On real hardware the same primitive stream yields a normal
single-screen image, so the backend most likely mishandles a 2x-scale/tiled
blit or the display magnification (DISPLAY=0x1be9ff0183227c: dw 2560, magh 3,
dh 446; DISPFB1/2 fbp 0x118/0x15e, fbw 0xA, psm CT32, double-buffered per
frame; PMODE 0x2). Next: disassemble the game's screen-blit (find the
640x224 offscreen buffer and the primitives that write the FBP) and check the
backend texture-sampling/viewport handling. Not committed.

### 2026-12-14 note (Claude): cause of the doubled image

The two display buffers are FBP 280 and FBP 350 (DISPFB 0x1518 / 0x155e). 70 pages x 2048 pixels /
640 pixels per row = 224 rows, so the buffers are two 640x224 fields stored back to back (SMODE2 = 3,
interlaced field mode). Capture reads 447 rows starting at FBP 280, i.e. the current field plus the
other buffer underneath it, which is why the bottom half is identical on static screens and one frame
stale on animated ones. Likely fix: in field mode, read DH/2 + 1 = 224 rows from the displayed FBP and
line-double, instead of reading 447 rows. To verify before changing anything.

### 2026-12-13 (late; resolves the 2026-12-14 note): doubled image fixed in capture

**Premises verified before changing anything (runtime-logged, prior session):**
displayed buffers are FBP 280 and FBP 350 (DISPFB 0x1518 / 0x155e), exactly 70 pages apart =
224 rows at 640 px (70 x 2048 px / 640); SMODE2 = 3 (interlaced field mode), PMODE = 2,
dh = 446; capture was reading 447 rows from the displayed FBP, i.e. the current field plus
the other buffer underneath it.

**Fix (`src/main_headless_render.cpp`, KEEP, +67/-3):**
- `fieldCollapseFor()`: active when a CRT is enabled, SMODE2&1 (interlaced), and the shown
  FBP has fbw != 0 with PSM CT32. `fieldRows = dh/2 + 1` (dh from DISPLAY bits 44..50) =
  224 for dh 446. Derived from the DISPLAY register rather than the partner-FBP distance
  because the game moves the partner buffer (to FBP 29) a few minutes into the menus.
- `lineDoubleField()`: decode only the field rows, then line-double to 448.
- Applied in `decodeDisplayBuffer()` (Method-2 VRAM decode) and in `extractFrame()`
  (Method-1 host-presentation path).
- `kPadScriptHoldFrames` 10 -> 40 (pad-script presses; see below).

**Verification:** all captured frames now 640x448. Adjacent-row line-double consistency
(`dbl-bad`) = 0 at frames 5000/7000/10000/14000 of a 15,000-frame run
(/tmp/frames-task2d, /tmp/run_task2d.log), including after the FBP-29 partner move at
~frame 4200. Title screen viewed: appears once, full height (/tmp/t2d_2200.png).

### 2026-12-13 (late): Task 2 - Start New Game via --pad-script (fresh mc fixture copy)

**Pad-press mystery resolved.** The guest polls the pad ~2.3 reads/frame on menus
(readCount 60@f100, 295@f200) and saw every scripted press (btn0=0xbfff during each
40-frame hold; /tmp/run_task2c.log, /tmp/run_task2e.log). The earlier "missed presses"
were not misses: a fresh MC boots into a memory-card initialization dialog that consumes
the first presses.

**Screen chain** (task2d: fresh mc, script 1000/1600/2200/2800/3400/4000:CROSS, all six
presses seen by the guest, 0 exceptions, 43828 pre-existing "VU1 reserved lower" lines;
every screen below viewed with view_image, PNGs /tmp/t2c_*, /tmp/t2d_*, /tmp/t2e_*):
1. ~800: MC-init dialog "Champions of Norrath data is not present. This game requires
   849KB of free space. Initialize?" (X Continue / O Back)
2. ~1040: "memory card (8MB)(for PlayStation(2)) in MEMORY CARD slot 1: Data
   Initialization is complete!" (X Continue)
3. ~1600: LOADING - PLEASE WAIT (hand-drawn map background)
4. ~2200: title "CHAMPIONS OF NORRATH - REALMS OF EVERQUEST" (Start New Game /
   Load Saved Game / Options / Credits, X Accept)
5. ~2276: "Normal Game / Internet Game"
6. ~2876: "One Player / Two Player" (+ View/Repair, dimmed)
7. ~3476: difficulty "Adventurous / (Courageous) / (Challenging) - Recommended for
   the Beginner."
8. ~4076+: intro cinematic (3D): conifer forest and totems, sky fades day -> night,
   robed NPC with a glowing orb behind a fence, then a statue shot; narration crawl
   at the bottom: "Champions of Norrath, thank you for answering my call in what may
   be our darkest hour. The unthinkable has happened. Orcs and goblins, once mortal
   enemies, have now become allies and attacked our beloved home in Faulder" (text
   extended and camera changed by frame 14900). The crawl is extremely slow
   (~2400 frames/phrase). During it the guest polls the pad only ~134 times per
   1600 frames; all CROSS presses were still seen (btn0=0xbfff) but the intro does
   NOT advance on input - it is clock-driven, and lgAudInit is stubbed, so the
   audio clock it likely waits on never advances.

**Boot-check frame counts (corrected in review, 2026-12-14):** there is no slowdown.
The 1651-frame run (170534_async-pool) was `SECONDS=60`; the runs here are the default
25 s. Both are ~27.5 fps (1651/60, 688/25), and every 25 s boot-check since 12/12 gives
~680 frames (an idle-machine recheck gave 688). A 25 s run ends before the title (~frame
1557), which is why frames_with_pixels and max_nonblack are lower. Only compare
boot-check runs of the same length. (The earlier draft of this note blamed a VM/host
slowdown; that was a run-length mismatch.)

**Open findings (separate from the doubling, pre-existing):**
- Garbled/noisy texture artifacts in the title background and menu screens (visible
  in /tmp/t2d_2200.png, /tmp/t2d_2500.png; also present before this fix, e.g.
  /tmp/view_title_after2.png).
- At the very end of one run (task2b, ~frame 9915+) the game itself switches to a
  640x512 display (viewed, /tmp/t2b_9931.png) - not a capture bug.

Not committed (user: do not commit). `git -C vendor/PS2Recomp diff --stat` clean; no
replace_range stubs changed; no generated code touched.

## 2026-12-14: Task 1 — START skips the intro (lands on character creation)

**Setup:** fresh mc (default fixture copy), pad script
`1000/1600/2200/2800/3400/4000:CROSS, 4600:START, 5200:START`, 240 s run at ~25 fps
(6295 frames), `--dump-frames /tmp/frames_t1b`, log `/tmp/run_t1b.log`
(0 exceptions, 0 lump-not-found, 6354 pre-existing "VU1 reserved lower").

**Guest pad reads at each press** (new `[tmp]` per-frame pad logger in
`src/main_headless_render.cpp` — TEMP, halogen-side only, active only with --pad-script,
prints `[tmp] pad f=.. held=.. rc0=.. btn0=..` whenever a port's read count changes):
- START @4600 (held 4600–4640): guest read btn0=0xffff until f=4597; **btn0=0xfff7 at
  f=4602, 4614, 4638** (3 reads, bit3=START cleared); back to 0xffff at f=4645.
- START @5200 (held 5200–5240): **btn0=0xfff7 at f=5209, 5219, 5229, 5239** (4 reads);
  0xffff again at f=5250. Both ports read identically (rc0 == rc1 throughout).

**Frames (all viewed, PNGs /tmp/t1b_*.png):**
- 4580: intro forest, pale sky — matches no-press baseline t2d_4600.
- 4660: fully black (game transition); 4700: very dark scene.
- ~5020–5080: fades into the **character-creation screen**: "Race/Class: Barbarian
  Warrior / Sex: Male / Description: Primarily a tank that absorbs and deals damage. /
  Strengths: Regenerates mana by defeating enemies. Can wield any weapon type. /
  Weaknesses: Virtually no magic. Mana does not regenerate while idle." with footer
  "X Accept  O Back  Next".
- 6200 (end of run): still character creation, unchanged.
- Control: the no-START baseline (task2d, same script otherwise) was still in the intro
  forest at 5200 (/tmp/t2d_5200.png) — so the 4600 START press is what caused the skip.
- The 5200 press landed on character creation: no visible change (5180/5260/5400 show
  the same Race/Class panel).

**Conclusion:** START skips the intro. CROSS+START and SELECT were not needed.
Task 2 (find what the crawl waits on) was conditional on nothing skipping — not done.

Side findings moved to Parked. `git -C vendor/PS2Recomp diff --stat` clean; no
replace_range stubs changed; only TEMP edit this session is the [tmp] pad logger in
`src/main_headless_render.cpp` (keep until intro/char-creation work is done).

## 2026-12-14: 3D pipeline Task 1 — VIF1/VU1 measurement only (no fixes)

**Setup:** fresh mc fixture (default), pad script
`1000/1600/2200/2800/3400/4000:CROSS, 4600:START` (no 5200 START), 215 s
timeout runs. Logs: `/tmp/run_t3f.log` (54 MB, f=5893, frames
`/tmp/frames_t3f1` 4650-4690+5100-5220, PNGs `/tmp/t3f_*.png`, all viewed),
`/tmp/run_t3g.log` (127 MB, f=6120, no frames). Guest read START at
f=4604/4618 (t1b: 4602/4614).

**Frames (viewed):** 4650-4690 black (transition); 5100-5220 = the
character-creation 3D background as exploded spikes (jungle: pink trunks,
green fronds, white spike strands, dark stair structure). No Race/Class text
panel in this run's 5100-5220 window (t1b had it at 5180) — run-to-run
transition pacing drift; spikes confirmed at 5120/5160/5180/5200/5215/5220.

**Task 1a/1b — uploads and starts (t3f):** 445 VIF1 MPGs: 8 at f=73 covering
the whole 16 KB VU1 code space (dst 0x0/0x800/0x1000/0x1800/0x2000/0x2800/
0x3000 x2048 B + 0x3800 x608 B, all status=full), 437 re-patches to
dst=0x3cf0 (784 B, first word 0x800206bd, ~every 11 frames, 0x3cf0+784=0x4000).
**0x1ee0, 0x1ef8, 0x3400, 0x3418 all lie inside boot-uploaded ranges**
(0x1ee0 in [0x1800,0x2000), 0x3400/0x3418 in [0x3000,0x3800)). 446,257
MSCAL / 0 MSCNT, 23 distinct start PCs, all 0x10-0x240.
**Task 1c — units:** VIF1 MPG `destAddr = imm*8` (ps2_vif1_interpreter.cpp:496),
MSCAL `startPC = imm*8` (:411); 64-bit doubleword units, x8 present. No
missing-x8 bug.

**What the 0xfffffffb warnings actually are (t3f 5019, t3g 3657):** NOT
decoder-reserved (0 such reports). All are XGKICK tag overflows
(`reportReservedInstruction(false, 0xFFFFFFFBu)` synthetic code): the kick's
first qword is parsed as a GIF tag whose NLOOP (bits 14:0) is 0x114-0x7fff,
claiming 150-430 KB > 64 KB PATH1 buffer; packet is dropped, VU1 continues.
t3f report PCs 0x1ee0 x4173 + 0x1ef8 x45 = one kick site (~0x1ed8) with
detection jitter; 0x3400 x1836 + 0x3418 x18 = another (~0x33f8). The t3f
"constant nreg=12/fmt=0" was a coincidence: the tag slot holds vertex floats
(y ~ -380.2) whose exponent bits sit in the NREG/FMT positions.

**New evidence (t3g, XGKICK issue-time logging at startXgkick):** 474,333
issues, 8 distinct issue PCs: 0x2fd8 x288696, 0x2b48 x160007, 0x1900 x9330,
0x520 x8267, 0x33e0 x3672, 0x33f8 x3672, 0x700 x653, 0x3418 x36.
- **All 3,657 overflows come from the single XGKICK at pc=0x33f8, all with
  fixed vi16=0x03f6 (src byte 0x3f60)** — not one of the healthy transform
  buffers (0x1800/0x2fb0 ping-pong). 3636/3657: the 64-bit tag in memory at
  issue time exactly matches the pipeline parse; the 21 (report pc 0x3418,
  delayed detection) had the slot rewritten in between.
- Words at 0x3f60 look like a vertex stream, not a tag: w0 float ~ -1.1e-4
  (hi16 = 0xB8A4-0xB8CB, varies), w1 ~ -380.2 (smooth ramp between kicks),
  w2 ~ 2.75e16, w3 ~ -0.606. Same-frame VIF1 top/itop (e.g. 0x27b/0x29) are
  far from 0x3f6, so the VI is not the live DMA write pointer either — it is
  a stale/fixed value. Sibling site 0x33e0 (same microprogram, 16 B earlier)
  kicks the healthy 0x1800/0x2fb0 buffers with valid tags (PACKED, NREG=4,
  NLOOP 61-62) and never overflows.
- t3g overflows continue through character creation (207 in f5100-5400,
  900 in f5400-6120); t3f's stopped at f=4603. The 0x1ed8 site (t3f's
  dominant 0x1ee0 overflows) never fires in t3g. Run-to-run flow
  non-determinism (host-timing dependent); also boot MPGs at f=73 (t3f) vs
  f=74 (t3g).

**Hypotheses:** lead's two hypotheses are both DISPROVED (uploads land;
VU1 start addresses are correct; x8 units are correct). Supported instead:
the 0xfffffffb warnings are XGKICKs from stale VI addresses whose slot in
VU1 data memory holds a vertex stream, not a tag (tag never written or wrong
kick source) — a data-flow fault in the game's transform microprogram, not a
VIF/MSCAL unit bug. For the char-creation spikes specifically: t3f shows
spikes persist after overflows stop, and the healthy packets (43,330 kicks in
f5000-5400, NLOOP 3-83) are well-formed — so the spikes come from
successfully submitted packets (vertex content beyond the first two words is
unmeasured; first data qword after the tag is ~ (0,0) at every buffer,
possibly by design, possibly a 1-qword misalignment). Task 2: measure full
vertex qwords of healthy kicks in the scene + GS state.

**Parked:**
- VIF1 MPG lacks the VIF0-style `imm & 0x1FF` mask (line 496 vs 179); not
  triggered (all imm <= 0x700) but would silently drop an upload with bits
  15:10 set.
- The tag slot 0x3f60 is continuously rewritten (21/3657 issue/parse
  mismatches).
- First data qword after every kick tag ~ (0,0) floats (0x1800/0x2fb0/0x3f60).
- Run-to-run non-determinism: kick-site sets, boot frame, panel timing all
  drift; conclusions need >=2 agreeing runs.

**TEMP edits (all debug logging, no behavior change; keep for Task 2):**
`src/main_headless_render.cpp` (g_vifLogFrame + prior pad logger),
`vendor/.../ps2_vif1_interpreter.cpp` (MPG/MSCAL/MSCNT logs),
`vendor/.../vu/ps2_vu1_core.cpp` (XGKICK issue + overflow + decode-reserved
logs). `git -C vendor/PS2Recomp diff --stat`: only those 2 vendor files,
102 insertions. No replace_range stubs changed, no generated code touched,
nothing committed. Stopped at end of Task 1 as instructed.


## Item 0 close-out (VU1 Task 2) - 2026-12-14, timeboxed close

Gate was "clear cause with evidence from 2 runs, or a written 'unknown' and
park". Closing via the written-unknown + park path: the spike's exact origin
inside the GS backend is not yet identified, but the fault is located and one
suspect is cleared.

**Healthy kicks decode correctly (2 agreeing runs).** /tmp/decode_t2.py on
/tmp/run_t3h1.log (f=5166, src=0x2fb0) and /tmp/run_t3i.log (f=5174): PACKED
FLG=0, NREG=3, regs [FOG, RGBA, XYZF2]. XYZF2 values (12.4 fixed X/Y + Z24 +
F8): X 1528-2441, Y 1957-2364 in the 4096x4096 primitive space near the 2048
offset (character sits right of center in the reference), Z 1073-15738,
F 24/255, RGBA (111, 97, 87, 22). Vertices are sane vs the reference. The
one-qword-misalignment suspect is REFUTED: the "(0,0) first qword" is the
packed FOG slot (0, 0, F, 0), not shifted data.

**FLG=1 (REGLIST) divergence claim deleted.** Our GS matches PCSX2:
gs_frontend.cpp:713 REGLIST loop reads 8 bytes per register with odd
(nloop*nreg) padding; :1191 XYZF2 decodes (value&0xFFFF)/16,
((value>>16)&0xFFFF)/16, (value>>32)&0xFFFFFF, (value>>56)&0xFF. PCSX2
master: GIFReg XYZF = u16 X, u16 Y, u32 Z:24, u32 F:8 (64-bit); packed
XYZ2/XYZF2 bit layouts also match (verified against /tmp/pcsx2_GSState.cpp,
/tmp/pcsx2_GSRegs.h). No divergence.

**Stale 0x33f8 -> 0x3f60 kick.** First at f=1792/1793 (t3h1/t3i); vi16=0x3f6,
vi3=0x3f6, top=0x27b itop=0x1d, so the kick slot holds a vertex stream, not
a tag, and the VI is not the live write pointer. 0x3f6 = (0-10) & 0x3ff: a
base register that reads 0 where it should not, minus 10 qwords. It fires in
the intro too (2538x) where the scene renders coherently, so this is a real
fault but not sufficient to explain the charcreate spikes. WHICH register
holds the 0x3f6 base: unknown (VU1 disassembly timeboxed away, not done).

**Per-scene microprograms and kick sites (recomputed this session from the
t3f/t3g logs; windows boot<700, intro 700-5050, charcreate 5050+):** the sets
are IDENTICAL in both scenes. MSCAL start PCs (intro 341,040 issues /
charcreate 105,216): 0x10, 0x20, 0x60, 0x70, 0x80, 0xa0, 0xb0, 0xb8, 0xc0,
0xd0, 0xf0, 0x110, 0x120, 0x160, 0x180, 0x1a0, 0x1d0, 0x210, 0x220, 0x230,
0x240, 0x250. XGKICK sites in both: 0x2fd8, 0x2b48, 0x1900 (buffers
0x1800/0x2fb0 ping-pong), 0x0520 (0x1090/0x2c90), 0x33e0, 0x33f8 (stale),
0x0700 (0x2bf0/0x0ff0); 0x3418 intro-only (delayed detection of 0x33f8).
Mix differs: intro is 0x0230-MSCAL-dominant (221,716), charcreate
0x0210-dominant (35,991).

**Scene-specific finding (frames viewed).** Intro conifers render coherently
(/tmp/ours_f5150.png: letterbox, grey sky, tree-shaped conifers) while
character creation spikes (/tmp/t1b_005180.png and /tmp/t1b_005400.png:
Race/Class panel + "X Accept O Back Next" bar with pink/green/white spikes;
/tmp/t3f_5160.png darker variant; reference
/home/j/git/halogen/docs/reference/pcsx2-charcreate-640x448.png). Same
microprograms and kick sites in both scenes, so the fault is scene- or
mesh-type-specific (suspect: skinned character via the vu1skin path vs world
meshes), not the whole 3D path.

**Conclusion (recorded):** the spikes originate after the GIF, in our GS
backend - healthy packets decode to sane vertices, yet the rendered output is
spikes. Parked in docs/PARKING.md.

**Still unknown:** which register holds the 0x3f6 base; the 0x0520 packet
format (PAYLOAD log capped at 3 entries); why the GS backend
vertex-to-raster produces spikes from sane vertices.

## Item 1 (2026-12-14): side-by-side with the reference

Images (both viewed): reference /home/j/git/halogen/docs/reference/pcsx2-charcreate-640x448.png;
ours /tmp/t1b_005180.png (t1b run, character creation: Race/Class panel + "X Accept O Back Next"
bar). /tmp/t3f_5160.png is the same scene, darker, same spike geometry.

Object by object (reference -> ours):
- Character (recognisable Barbarian Warrior, right of centre, standing on the walkway):
  NO humanoid. The centre-right is dominated by fans of elongated salmon/green/white quads
  radiating from roughly the character's position - the character mesh is exploded into the
  spikes (skinning/vu1skin suspect, per the item-0 scene-specific finding).
- Hut (thatched roof, upper-centre-left, warm lantern glow): an unlit dark mass with a
  planked texture in the upper left - the plank walls/roof partly read, but there is no thatch,
  no recognisable silhouette and no lantern light; partly occluded by spikes.
- Palisade (wooden post fence across the mid-scene): not recognisable; only dark vertical
  structures at left-centre.
- Walkway (foreground log planks): the one world element that partially renders - brown plank
  texture in the lower half, but darker than the reference and continuing diagonally into the
  frame centre rather than stopping at the walkway edge.
- Water (dark water visible through a gap, lower left): absent; plain dark.
- Also: the warm lantern lighting is missing overall; the distant treeline and the small bushes
  at lower left are absent; spike colours (salmon/green/white) look like vertex-colour or
  untextured rendering rather than lit textured surfaces.

## Item 2 timebox (2026-12-14): which render functions run

Function-table counters (79 wrappers, `[tmp]` in src/main_headless_render.cpp) confirm the
engine's VI* render subsystem is never called in our build: in the two windowed runs (t2f,
81,358 frames; t2d, 212,766 frames; both window f4950-5350, opened by the one-shot gameLoop call)
all 56 VI*/skin/zone/world targets plus VISetup/VIStation/VIGUIPage total 0. The per-frame driver
is the legacy system: simpleDrawLoop__FPFv_i (0x2cfc68) -> engineFrameStart (0x191200) /
engineFrameEnd (0x190a48) 1/frame; engineRunTasks 2/frame (coreGameStep + gameLoop); gameLoop
itself is a one-shot ~355-iteration init called from main. The running renderer is the legacy draw
system (drawStart 0x15faf0 -> reloadDMA 0x15ed18); per-frame counts for its 13 entry points
(including the skinned vs static draw paths) are not yet measured - the 79-counter build never
opened the window in three runs (t2g/t2h/t2i stalled pre-intro, black; /tmp/t2i_004400/005180/005800
viewed), so the item is timeboxed per the queue rules. Gap cause parked: boot/panel pacing
non-determinism. Doc: docs/render-calls-charcreate.md. Item 2 annotated (not ticked) in QUEUE.md.

## Item 8 (2026-12-24): the spike fix - fresh I-register reads for VU1 branch predicates

Round 5 item 8 kept one vendor change: `ps2_vu1_core.cpp::readBranchVi` now reads the live I registers
for branch predicates by default (`[tmp] r5s8d`; env `HALOGEN_VU_BRBACK=1` restores upstream). Upstream's
stale delay-branch backup served the IBxx predicates the pre-increment value, so the SQI post-increment of
I2 in the mscal 0xf0 palette sweep stayed invisible to the IBNE at pc 0x1308: the loop's only exit
(I2==I3==251) was unreachable, the sweep ran forever and kept rewriting VU staging 0x2F0-0x35C with
record-family palette words - the spike shards. With fresh reads the sweep ends naturally (~60 passes per
entry), r3k slice exits fell 1136 -> 0, and character creation renders whole: medians 0.4338/0.4339/
0.4338 (p90 ~0.5165) over three runs vs the 0.1294-0.1354 control band, in both the reference host and a
paraLLEl-GS replay (frame_00350.png of replay-20261224-145057-451). Also kept: the env-gated
HALOGEN_VU_SLICE knob (`[tmp] r5s7`) replacing the hard-coded 65536-cycle VU1 slice; default unchanged.
Item ticked in docs/QUEUE.md; scored rows j1-j3 in docs/results.tsv; probes r5s8c/r5g9 removed at close.

## Item 20 (2026-12-25): audio RPC path - un-stub sceSd*, deliver SIF SendCmd RPCs

Round 5 item 20 (audio). Two vendor changes, verified by regeneration + boot-check
(`r5s20-A5-unstub-sendscmd`: 644 frames / 588 non-black / 0 exceptions / 0 lump-not-found,
dispatch profile identical to the previous run):

1. **ps2_call_list.h:** removed `sceSdCallBack`, `sceSdRemote`, `sceSdRemoteInit`,
   `sceSdTransToIOP` from PS2_STUB_LIST. Champions of Norrath defines all four locally
   (0x2e0320 / 0x2e03d0 / 0x2e0458 / 0x2e0478), so the stub list replaced real game code
   with no-ops: `sceSdRemoteInit` never bound sid 0x80000701 (SDRDRV) and every
   `sceSdRemote` command died in the stub ("unhandled cmd", 9 kinds in the obs2 run).
   The recompiler's guard against stubbing locally defined functions
   (ps2_recompiler.cpp:970 builds m_localFunctionStarts with `!sym.isExported`) never
   fires for these, because elf_parser.cpp:2699 sets
   `isExported = !isImported && bind == STB_GLOBAL` - every global T symbol counts as
   "exported", including locally defined ones like memcpy/sceGs*/sceCd*. 329 of the 553
   stub-list names are locally defined in this ELF; a general guard fix would un-stub all
   of them at once (boot-regression risk - candidate for its own future item), so these
   four were removed surgically. **Caveat for other games:** a game that imports these
   names without defining them would now lose its HLE audio stubs; revisit with the proper
   guard fix or a config exclusion list. The ps2xTest tests call ps2_stubs::sceSdRemote
   directly and are unaffected (implementations remain in Kernel/Stubs/Audio.cpp).

2. **RPC.cpp (`ps2_syscalls::sceSifSendCmd`):** now delivers SIF RPC packets. For
   cid==0x8000000A with a valid packet it parses the RPC header the guest
   `sceSifCallRpc` (0x2d8270) builds - client ptr +0x1c, rpcNum +0x20, sendSize +0x24,
   recvBuf +0x28, recvSize +0x2c - resolves the bound sid via g_rpc_clients, builds a
   `ps2x::iop::RpcRequest` (endFunction/endParameter from the client descriptor) and calls
   `PS2IopTransport::handleRpc`, then signals the completion sema when the client asked
   for it. Previously the syscall only copied extras and logged; RPCs never reached the
   IOP. This is a real PS2Recomp gap (the EE-side RPC entry point had no delivery), not a
   CoN hack - CoN's guest code reaches this path because its `sceSifCallRpc` ends in
   `sceSifSendCmd`. Non-RPC cids keep the old extras-copy+log path. The IOP side already
   works: SDRDRV.IRX registers func 0x5c088 on sid 0x80000701 in the emulated IOP and
   IopRpcBridge executes guest functions against its server buffer.

Halogen side (not vendor): src/main_headless_render.cpp no longer replace_range's
sceSdTransToIOP to a noop (the address now runs recompiled game code). The lgAudInit
(0x2e9098-0x2e9548) and InitialiseIopDriver (0x2e8898) noops STAY: an earlier attempt (A2)
showed real lgAudInit binds NULL forever and drops Audio:VoiceTrans to 0, and
InitialiseIopDriver was never called in the obs2 run (inert either way).

Continuation (same day, later attempts - A6 through A8e):

3. **ps2_call_list.h:** removed `X(sceSifInitRpc)`. The guest `sceSifInitRpc` (0x2d7908)
   builds the RPC control block at 0x8E0440 (pool ptr +4, count 32 at +8, uncached mirrors);
   with it stubbed, `[0x8E0448]=0` and every `sceSifCallRpc` bailed before SendCmd.

A6/A7 (kept, two runs): with the pool live, RPCs flow (~32 SendCmds: HELLO funcs
0x20/0x30/0x50/0x80, SDRDRV 0x8000/0x8010/0x8030, EZNET 0x1) and the obs2 pad-script run
reaches kelethin play mode ("to level intro") - but silent, WAV peak 0. The ~32 ceiling is
pool exhaustion: our cid-0xA delivery never freed the packet, so `_sceRpcGetPacket` ran dry.
Logs /tmp/run_r5s20_a6.log, /tmp/run_r5s20_a7.log.

A8: free the packet after handleRpc in the cid-0xA path (clear busy bit at packet+0x10,
zero packet+0x18, `client->hdr.pkt_addr = 0`; writes re-verified against the guest's own
`_request_end` 0x2d7c08: sema signal then `_sceRpcFreePacket`). First version wrote a host
pointer into guest memory -> SIGSEGV; fixed. Result: deterministic BLACK boot (boot-check
logs 20261225-160433/160748/161219) with RPC retries flowing.

A8e: the black boot is NOT slow - a 300 s obs2-script run (/tmp/run_r5s20_a8e.log, EXIT=124)
showed a livelock: 0 non-black frames, and two HELLO RPC funcs retried endlessly with
IDENTICAL payloads and zero-filled responses - func 0xb0 x236 (payload
`00000080 00000080 00000080 7c49d13f`, handler = CancelAlarm(0,0) no-op) and func 0xc0 x234
(payload "GLOBSND.LMP;1", handler schedules an alarm via USec2SysClock+SetAlarm then returns
the zeroed ret table at 0x1640). EE dispatch samples land in initLump's bounded loops
(0x164420/0x164578) - the retry is game-level, one attempt per lump iteration.

Root cause candidate: HELLO.IRX's SetAlarm/CancelAlarm/DelayThread-style thread imports are
intercepted by `IopKernel::dispatchThreadImport` and cases 35-38 (SetAlarm/CancelAlarm) are
SILENT no-ops (`setV0(0); return true;`) - that is why no "unhandled import" log appears.
Seven disc IRXs import these ords (ATAD, EZNETCTL, HELLO, INET, LGKBM, SMAP, SPDUART), so a
real IOP alarm implementation would be a cross-game vendor fix. The 0xc0 handler's alarm is
presumably what eventually fills the sound-lump state the EE waits for; with the no-op, the
game polls/retries forever.

Open contradiction to resolve with runtime probes (A8f): the HELLO RPC handler (vaddr 0x9d8)
dispatches on `$3 = $16 & 0xfff0`, but `callFunction` zero-initializes CpuState and sets only
gpr[4..7],[28],[29],[31], so $16 should be 0 (dispatch key 0) - yet the right cases execute.
Probes: handleRpc args, gpr[16] at RPC-server entry, SetAlarm call args.

## Savestates phase 1 (item 39n), round 6 (2027-01-01, Codex)

Load path fixed and gated. Vendor state after cleanup: 11 files, 888 insertions, 0 deletions - all
functional (ps2_savestate.h TLV helper, EeScheduler writeState/readState + quiescent hook, GS frontend
and GifArbiter queue save/load, PS2Memory EE-timer hooks, PS2Runtime extras incl. guest heap, host src/
savestate.{h,cpp} + main wiring). Every [tmp] 39n probe (EeScheduler LOOP/STATE/PICK/NEST/WAKE/IRQ/MATCH/
COMPLETE + save/load summaries, Sync.cpp SIG, ps2_memory CHAIN/AUTO/IMPL/PPT/QCAUSE, Pad PADLOG) removed;
the pre-existing r3k/r3i/r3w/r4b [tmp] prints belong to other rounds and stay.

Two load bugs fixed this round:
1. Headless load never bound the GIF arbiter (m_gifArbiter null -> autoProcessTransfers=false), so a bare
   guest CHCR store orphaned its pending GIF transfer, no DMAC cause 2 fired, reloadDMA never signalled
   sema 6 and thread 1 parked forever. Fixed host-side: syncCoreSubsystems() after memory().initialize()
   in src/main_headless_render.cpp (mirrors PS2Runtime::initialize()). No vendor change needed.
2. libpad port state is host-global in Kernel/Stubs/Pad.cpp; a load process never runs boot-time
   scePadPortOpen, so the game saw "no controller" and halted at ef 1533. Fixed in vendor:
   ps2_stubs::writePadPortSavestate/readPadPortSavestate, captured in PS2Runtime extras (version 2; v1
   loads with ports closed). This is host-input state, not IOP state - the documented IOP gap remains.

Determinism note for anyone comparing runs: HALOGEN_HOSTCLOCK=1 without HALOGEN_DET paces vblanks on wall
time by design (EeScheduler eeHostClockMode), so fight-window straight runs do not reproduce across
processes (0% hash match, save vsyncTick 4168..4222). Use --deterministic for savestate comparisons;
then straight-vs-straight is 100% and loaded runs match their save source 100% over ef 1500..2100 (five
loads, gate logs /tmp/r6_39n_gate_load1..5.log).

Round 6 close-out (A5): the A3(1) bind call is now scoped under --load-state (g_haveLoadState) in
src/main_headless_render.cpp - normal boots keep the lazy boot-stub bind. Gate re-verified on the scoped
binary with a fresh save (/tmp/ss39n/v6ref, ef=1500 vb=1598): two loads 600/600 (100%) vs the straight
ref and identical to each other. det charcreate attribution: the scoped run is md5-identical 51/51 with
the unconditional-call run (frames_det vs frames_det2), so the bind call is neutral for normal boots.
Both differ from the 2026-12-30 r6.37 baseline as a consistent +2-engine-frame phase shift (49/51 frames
best-match at +2, residual ~2e-5), i.e. environmental drift since Dec 30: profiles/SLUS_205.65.json grew
23 -> 1016 signature-resolved overrides (items 56 M2 / 58, committed 01-01 15:23) plus the Dec-31 vendor
EE/VIF/GIF commits; every other 39n code path is flag-gated and inert in normal runs (vendor diff is
886 insertions, 0 deletions; the run-loop quiescent block is guarded by m_quiescentCallback). Parked in
docs/PARKING.md. boot-check on the final binary: frames 659/664, non-black 624/629, GsSetCrt 1,
gs_kick_lines 96, display_fbp 280, 0 lump-not-found, 0 exceptions - within the historical family.
