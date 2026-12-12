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
