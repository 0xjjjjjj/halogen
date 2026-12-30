# Porting to ARM64 (Apple Silicon): x86-specific construct audit

Item 39a (round 6), 2026-12-29, Codex lane. Companion to `docs/QUEUE.md` item 39a;
machine-readable inputs regenerate with `tools/arm64_audit.py`.

**Gate:** the table covers every hit of a grep for
`_mm_|__asm|asm(|__cpuid|immintrin|xmmintrin|emmintrin|tmmintrin|smmintrin` outside build
dirs, with counts that add up. Section 9 reconciles the whole-repo grep line by line.

## 0. Verdict

- The build's x86 surface is **SSE2 + SSSE3 + SSE4.1 intrinsics only** (no AVX in
  PS2Recomp/src/hosts/generated code; paraLLEl-GS's audio DSP has an `__AVX__` path with a
  `__ARM_NEON` alternative). 105 distinct real intrinsics in the scoped trees, **all present
  in sse2neon v1.9.1** (the tag vendor/PS2Recomp already pins), name-verified against the
  fetched header; Granite adds 14 names of its own (section 4.1), also all present.
- Inline asm: **5 lines, all in `ps2_round.h`** (x87 control word `fnstcw/fldcw`, MXCSR
  `stmxcsr/ldmxcsr`), already behind a portable `std::fegetround/fesetround` fallback. No
  other `__asm`/`asm(`/`__cpuid` in any scoped tree. Granite's one `int $0x03` is x86-guarded
  with a clang fallback.
- **No FTZ/DAZ manipulation at audit time.** Rounding mode is touched only through
  `ps2round::set` (MXCSR RC bits) by `src/native/vu_world.cpp` and
  `vendor/.../vu/ps2_vu1_core.cpp`. Since item 44 (2026-12-30) `ps2fpenv::threadStart`
  (vendor `runtime/ps2_fpenv.h`) sets FTZ+DAZ per thread (`_mm_setcsr`; FPCR.FZ on aarch64).
- Generated code needs **no regeneration**: the emitter writes intrinsic *names* that sse2neon
  provides, and every generated file reaches them through `ps2_runtime.h` /
  `ps2_runtime_macros.h`, which already switch to `sse2neon.h` under `USE_SSE2NEON`.
- **Two real blockers for an Apple Silicon build of halogen itself** (both FIXED by item 39c,
  2026-12-29, see section 10):
  1. The vendor's sse2neon wiring lives in `vendor/PS2Recomp/CMakeLists.txt`, but halogen's
     root CMake adds `vendor/PS2Recomp/ps2xIOP` and `.../ps2xRuntime` directly, so that file
     (FetchContent sse2neon v1.9.1, `USE_SSE2NEON`, NEON flags, aarch64 detection) never runs
     in halogen's build graph. On arm64 the headers fall through to `#include <immintrin.h>`
     and the build fails.
  2. `src/native/vu_world.cpp:14` includes `<smmintrin.h>` unconditionally (halogen's own
     code, outside the vendor switch).
- Minor: the `_MSC_VER` include branch precedes `USE_SSE2NEON` in four headers, which would
  pick MSVC's `intrin.h` (no SSE on ARM64) on a Windows-ARM64 build; Apple Silicon clang is
  unaffected.
- `vendor/parallel-gs` (Granite) is **portable as-is**: its SIMD abstraction has
  `__ARM_NEON`/`__aarch64__` branches and every unguarded-looking hit is inside an
  `__SSE2__`/x86 `#ifdef`.

## 1. Method and reproduction

Scoped trees (item text): `vendor/PS2Recomp` (runtime, recompiler emitter, macros the
generated code uses), `src/`, `hosts/`, generated code under
`output/champions-of-norrath-stable` (counts only). Build dirs (`build*`, including
`vendor/PS2Recomp/build-recomp` and `vendor/parallel-gs/build-linux`) excluded.
`vendor/parallel-gs` is audited separately (section 7): it is outside the item's four trees
but inside a literal repo-wide grep, so it must reconcile.

Two counts are reported and kept distinct:
- **lines**: `rg -c '<gate patterns>' -g '!build*' <scope>` (the gate's own tool); a line
  matching two patterns counts once per pattern column.
- **tokens / types**: regex scan of `_mm_[A-Za-z0-9_]+` occurrences and `__m128i?` type
  mentions per file (`tools/arm64_audit.py`, which also dumps the intrinsic/asm/guard lists).

sse2neon coverage: header fetched from the tag vendor pins
(`https://raw.githubusercontent.com/DLTcollab/sse2neon/v1.9.1/sse2neon.h`, 11,222 lines);
each unique intrinsic name checked for a definition/macro (`name(` present). Presence is
verified; semantic equivalence is assessed per family in section 6 and must be confirmed by
the test ladder in section 8 before any byte-exactness claim.

## 2. Inventory by tree (gate patterns)

| tree | files | lines | `_mm_` | `__asm` | `asm(` | `__cpuid` | immintrin | xmmintrin | emmintrin | tmmintrin | smmintrin | `_mm_` tokens | `__m128` types |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| vendor/PS2Recomp | 26 | 527 | 516 | 5 | 0 | 0 | 4 | 0 | 0 | 0 | 2 | 707 | 447 |
| src | 6 | 102 | 101 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 1 | 133 | 43 |
| hosts | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| output/champions-of-norrath-stable | 252 | 2647 | 2647 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 3761 | 1012 |
| vendor/parallel-gs | 9 | 326 | 320 | 1 | 0 | 0 | 1 | 1 | 2 | 0 | 1 | 454 | 194 |
| **total** | 293 | 3602 | 3584 | 6 | 0 | 0 | 5 | 1 | 2 | 0 | 4 | 5055 | 1696 |

`asm(` and `__cpuid` are zero everywhere in scope. Note the two counting modes differ: e.g.
`src/` has 101 `_mm_` lines but 133 intrinsic tokens (lines with several calls). The
`__m128` type column includes one generated file (`_sce_dnas2_symbol10_0x124def8.cpp`) that
declares the type without any intrinsic call.

Per-file rows: appendix A (297 rows: the 293 files with gate hits plus 4 `__m128`-only
files that do not match the grep; token/type columns sum to the totals above).

## 3. Where the intrinsics come from

- **Generated code (252 files, 2,647 lines, 3,761 tokens):** emitted by the recompiler as
  string templates - e.g. `ps2xRecomp/src/lib/vu_translation_helpers.cpp` emits
  `_mm_shuffle_ps`/`_mm_set_epi32`/`_mm_blendv_ps`/`_mm_castsi128_ps` via `fmt::format`
  (VU0/VU1 float ops), `mmi_translation_helpers.cpp` the MMI ones. Every generated file
  includes `ps2_runtime_macros.h` + `ps2_runtime.h` and nothing else SIMD-related, so the
  header switch covers all of it. `output/champions-of-norrath-stable` and
  `output/champions-of-norrath-upstream` (what CMake builds by default) are **identical for
  every gate pattern** (per-file `rg -c` diff empty); `-lean` and `.pre-2026-12-20` carry the
  same 2,647/252 counts; the old July output has 1,578 lines/165 files.
- **Vendor runtime headers/macros (the `PS2_*` macro layer generated code calls):**
  `ps2_runtime_macros.h` 174 lines, `ps2_runtime.cpp` 39, `ps2_memory.cpp` 13,
  `ps2_runtime.h` 9, `ps2_debug_panel.cpp` 4, `ps2_vif1_interpreter.cpp` 2.
- **Recompiler emitter sources** (run at generation time, not in the shipped binary):
  `vu_translation_helpers.cpp` 210, `mmi_translation_helpers.cpp` 161, `vu_translator.cpp`
  27, `mmi_translator.cpp` 6, `instruction_translator.cpp` 2, `codegen_helpers.h` 2 lines.
- **halogen `src/` (133 tokens):** `vu_world.cpp` 71 (native VU0/VU1 world programs: the
  heaviest user, incl. two float compares (`cmpeq_ps`, `cmpge_ps`; the emitter also emits
  `cmpgt_ps`/`cmplt_ps`) and `ps2round`),
  `main_headless_stubs.cpp` 39, `main_headless.cpp` 9, `main_headless_render.cpp` 7,
  `main_gui.cpp` 4, `halogen_core.cpp` 3 - these use `__m128i` for register-file storage
  (`_mm_set_epi64x`, `_mm_setzero_si128`, extract/insert).
- **ps2xTest (58 lines, 11 files):** not built by halogen's root CMake (no
  `add_subdirectory(ps2xTest)`); test-only. Its float-semantics suite is still the right
  determinism harness for an ARM build (section 8).

## 4. The 105 scoped-tree intrinsics vs sse2neon v1.9.1

| intrinsic | tokens | files | where | gen | sse2neon v1.9.1 | note |
|---|---|---|---|---|---|---|
| `_mm_castps_si128` | 1212 | 149 | genx142,recompx3,runtimex2,srcx1,testx1 | SSE2 | present | union pun, zero-cost, bit-exact |
| `_mm_castsi128_ps` | 1160 | 183 | genx175,recompx4,runtimex2,srcx1,testx1 | SSE2 | present | union pun, zero-cost, bit-exact |
| `_mm_set_epi32` | 514 | 135 | genx128,recompx4,runtimex1,testx2 | SSE2 | present | macro chain of loads/inserts: exact |
| `_mm_blendv_ps` | 350 | 45 | genx40,recompx2,runtimex1,srcx1,testx1 | SSE4.1 | present | sign-bit select: exact by construction |
| `_mm_shuffle_ps` | 264 | 38 | genx35,recompx2,runtimex1 | SSE1 | present |  |
| `_mm_slli_epi16` | 139 | 45 | genx43,recompx1,testx1 | SSE2 | present |  |
| `_mm_set1_ps` | 83 | 15 | genx11,recompx1,runtimex1,srcx1,testx1 | SSE1 | present |  |
| `_mm_srli_epi16` | 60 | 19 | genx17,recompx1,testx1 | SSE2 | present |  |
| `_mm_adds_epi16` | 59 | 3 | genx2,recompx1 | SSE2 | present |  |
| `_mm_set_epi64x` | 54 | 17 | runtimex3,srcx5,testx9 | SSE2-era ext name | present | macro chain: exact |
| `_mm_srli_si128` | 43 | 4 | genx3,recompx1 | SSE2 | present |  |
| `_mm_set1_epi32` | 41 | 8 | genx1,recompx3,runtimex2,srcx1,testx1 | SSE2 | present |  |
| `_mm_extract_epi32` | 38 | 6 | runtimex4,srcx2 | SSE4.1 | present | sse2neon store+load: correct, slower |
| `_mm_cvtsi128_si64` | 35 | 5 | genx1,recompx1,runtimex2,srcx1 | SSE4.1 | present | sse2neon lane extract: correct, slower |
| `_mm_max_ps` | 32 | 8 | genx7,recompx1 | SSE1 | present | same as _mm_min_ps |
| `_mm_setzero_si128` | 30 | 10 | runtimex3,srcx6,testx1 | SSE2 | present |  |
| `_mm_srai_epi16` | 28 | 11 | genx9,recompx1,testx1 | SSE2 | present |  |
| `_mm_min_ps` | 24 | 6 | genx5,recompx1 | SSE1 | present | NaN operand pick (Intel: src2; NEON FMIN: non-NaN); sse2neon implements Intel semantics - verify |
| `_mm_and_si128` | 21 | 3 | recompx1,runtimex1,srcx1 | SSE2 | present |  |
| `_mm_cvtsi128_si32` | 21 | 4 | genx2,recompx2 | SSE2 | present |  |
| `_mm_slli_epi32` | 21 | 9 | genx5,recompx3,testx1 | SSE2 | present |  |
| `_mm_shuffle_epi32` | 20 | 2 | recompx1,runtimex1 | SSE2 | present |  |
| `_mm_extract_epi16` | 18 | 1 | recompx1 | SSE4.1 | present | sse2neon via memory round-trip: correct, slower |
| `_mm_storeu_si128` | 18 | 8 | recompx1,runtimex4,testx3 | SSE2 | present |  |
| `_mm_srli_epi32` | 16 | 8 | genx4,recompx3,testx1 | SSE2 | present |  |
| `_mm_or_si128` | 15 | 3 | recompx1,runtimex1,srcx1 | SSE2 | present |  |
| `_mm_subs_epi16` | 15 | 4 | genx3,recompx1 | SSE2 | present |  |
| `_mm_mul_epu32` | 14 | 2 | genx1,recompx1 | SSE2 | present |  |
| `_mm_xor_si128` | 13 | 2 | recompx1,runtimex1 | SSE2 | present |  |
| `_mm_srai_epi32` | 12 | 8 | genx5,recompx1,runtimex1,testx1 | SSE2 | present |  |
| `_mm_store_si128` | 12 | 3 | recompx1,runtimex1,testx1 | SSE2 | present |  |
| `_mm_extract_epi64` | 11 | 4 | runtimex3,testx1 | SSE4.1 | present | sse2neon store+lane: correct, slower |
| `_mm_movemask_ps` | 11 | 2 | recompx1,srcx1 | SSE2 | present |  |
| `_mm_cvtss_f32` | 10 | 3 | genx2,recompx1 | SSE2 | present |  |
| `_mm_loadu_si128` | 9 | 5 | recompx1,runtimex3,testx1 | SSE2 | present |  |
| `_mm_sub_epi16` | 8 | 6 | genx4,recompx1,runtimex1 | SSE2 | present |  |
| `_mm_blendv_epi8` | 7 | 2 | runtimex1,srcx1 | SSE4.1 | present | sign-bit select: exact by construction |
| `_mm_cmpeq_ps` | 7 | 1 | srcx1 | SSE1 | present | NaN/unordered predicate: verify vs x86 (ps2_float_semantics_tests) |
| `_mm_mul_ps` | 7 | 3 | recompx1,runtimex1,srcx1 | SSE1 | present |  |
| `_mm_andnot_si128` | 6 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_set_ps` | 6 | 2 | runtimex1,testx1 | SSE1 | present |  |
| `_mm_storeu_ps` | 6 | 4 | runtimex1,srcx1,testx2 | SSE2 | present |  |
| `_mm_cmpeq_epi32` | 5 | 2 | runtimex1,srcx1 | SSE2 | present |  |
| `_mm_madd_epi16` | 5 | 3 | genx2,recompx1 | SSE2 | present |  |
| `_mm_shuffle_epi8` | 5 | 1 | runtimex1 | SSSE3 | present |  |
| `_mm_store_ps` | 5 | 2 | runtimex1,srcx1 | SSE1 | present |  |
| `_mm_add_epi16` | 4 | 2 | recompx1,runtimex1 | SSE2 | present |  |
| `_mm_add_epi32` | 4 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_cmpgt_epi32` | 4 | 2 | runtimex1,srcx1 | SSE2 | present |  |
| `_mm_loadu_ps` | 4 | 2 | runtimex1,srcx1 | SSE2 | present |  |
| `_mm_mullo_epi16` | 4 | 1 | recompx1 | SSE2 | present |  |
| `_mm_shufflehi_epi16` | 4 | 3 | genx1,recompx1,runtimex1 | SSE2 | present |  |
| `_mm_shufflelo_epi16` | 4 | 3 | genx1,recompx1,runtimex1 | SSE2 | present |  |
| `_mm_unpacklo_epi64` | 4 | 2 | recompx1,runtimex1 | SSE2 | present |  |
| `_mm_add_ps` | 3 | 2 | runtimex1,srcx1 | SSE1 | present |  |
| `_mm_or_ps` | 3 | 1 | srcx1 | SSE1 | present |  |
| `_mm_set_epi16` | 3 | 2 | recompx1,runtimex1 | SSE2 | present |  |
| `_mm_setr_epi8` | 3 | 2 | recompx1,runtimex1 | SSE2 | present |  |
| `_mm_sub_epi32` | 3 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_adds_epu8` | 2 | 2 | genx1,recompx1 | SSE2 | present |  |
| `_mm_cvttps_epi32` | 2 | 2 | recompx1,srcx1 | SSE2 | present | follows current rounding mode (MXCSR.RC / ARM FPCR.RM); ps2round covers both |
| `_mm_load_si128` | 2 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_mullo_epi32` | 2 | 1 | runtimex1 | SSE4.1 | present |  |
| `_mm_setzero_ps` | 2 | 1 | srcx1 | SSE1 | present |  |
| `_mm_sub_ps` | 2 | 2 | runtimex1,srcx1 | SSE1 | present |  |
| `_mm_subs_epi8` | 2 | 2 | genx1,recompx1 | SSE2 | present |  |
| `_mm_subs_epu8` | 2 | 2 | genx1,recompx1 | SSE2 | present |  |
| `_mm_unpackhi_epi16` | 2 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_unpackhi_epi64` | 2 | 1 | recompx1 | SSE2 | present |  |
| `_mm_unpacklo_epi16` | 2 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_xor_ps` | 2 | 2 | recompx1,srcx1 | SSE1 | present |  |
| `_mm_abs_epi16` | 1 | 1 | runtimex1 | SSSE3 | present |  |
| `_mm_abs_epi32` | 1 | 1 | runtimex1 | SSSE3 | present |  |
| `_mm_abs_epi8` | 1 | 1 | runtimex1 | SSSE3 | present |  |
| `_mm_add_epi8` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_adds_epi8` | 1 | 1 | recompx1 | SSE2 | present |  |
| `_mm_and_ps` | 1 | 1 | recompx1 | SSE1 | present |  |
| `_mm_andnot_ps` | 1 | 1 | srcx1 | SSE2 | present |  |
| `_mm_blend_ps` | 1 | 1 | srcx1 | ext (maps to blendv) | present |  |
| `_mm_bsrli_si128` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_cmpeq_epi16` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_cmpeq_epi8` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_cmpge_ps` | 1 | 1 | srcx1 | SSE1 | present | verify NaN semantics |
| `_mm_cmpgt_epi16` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_cmpgt_epi8` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_cmpgt_ps` | 1 | 1 | recompx1 | SSE1 | present | verify NaN semantics |
| `_mm_cmplt_epi32` | 1 | 1 | srcx1 | SSE2 | present |  |
| `_mm_cmplt_ps` | 1 | 1 | recompx1 | SSE1 | present | verify NaN semantics |
| `_mm_cvtepi32_ps` | 1 | 1 | recompx1 | SSE1 | present |  |
| `_mm_div_ps` | 1 | 1 | runtimex1 | SSE1 | present | IEEE exact under same rounding mode |
| `_mm_insert_epi8` | 1 | 1 | runtimex1 | SSE4.1 | present |  |
| `_mm_load_ps` | 1 | 1 | runtimex1 | SSE1 | present |  |
| `_mm_max_epi16` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_max_epi32` | 1 | 1 | runtimex1 | SSE4.1 | present |  |
| `_mm_min_epi16` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_min_epi32` | 1 | 1 | runtimex1 | SSE4.1 | present |  |
| `_mm_movemask_epi8` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_set1_epi64x` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_slli_epi64` | 1 | 1 | runtimex1 | SSE2 (PSLLQ, ext name) | present |  |
| `_mm_srli_epi64` | 1 | 1 | runtimex1 | SSE2 (PSRLQ, ext name) | present |  |
| `_mm_sub_epi8` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_unpackhi_epi32` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_unpackhi_epi8` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_unpacklo_epi32` | 1 | 1 | runtimex1 | SSE2 | present |  |
| `_mm_unpacklo_epi8` | 1 | 1 | runtimex1 | SSE2 | present |  |

Total tokens (real intrinsics): 4595. All 105 names resolve to a definition or macro in the fetched v1.9.1 header (script check: `name(` present for each). `_mm_custom_sllv/srlv/srav_epi32` (ps2_runtime_macros.h, 2 tokens each) are **not Intel intrinsics**: locally defined variable-shift helpers implemented as scalar memcpy loops over `_mm_loadu/storeu_si128` - portable already, they only match the `_mm_` pattern by name.

### 4.1 parallel-gs (Granite) intrinsic names

Granite's 320 `_mm_` lines use 30 names; 16 are already in the table above (`mul_ps`,
`loadu_ps`, `shuffle_ps`, `add_ps`, `storeu_ps`, `set1_ps`, `or_ps`, `and_ps`, `andnot_ps`,
`load_ps`, `setzero_ps`, `set_ps`, `cmpgt_ps`, `min_ps`, `max_ps`, `movemask_ps`). The 14
names unique to Granite, all present in sse2neon v1.9.1:

| intrinsic | tokens | gen | note |
|---|---|---|---|
| `_mm_store_ss` / `_mm_load_ss` / `_mm_set_ss` | 6 / 4 / 2 | SSE | scalar load/store/move |
| `_mm_add_ss` / `_mm_mul_ss` | 6 / 2 | SSE | scalar float ops |
| `_mm_hadd_ps` | 5 | SSE3 | horizontal add; sse2neon implements it |
| `_mm_addsub_ps` | 3 | SSE3 | |
| `_mm_movehl_ps` | 2 | SSE3 | |
| `_mm_dp_ps` | 3 | SSE4.1 | dot product |
| `_mm_insert_ps` | 1 | ext name | |
| `_mm_rcp_ps` / `_mm_rsqrt_ps` | 1 / 1 | SSE | approximate reciprocal; used only in the `__AVX__`/NEON-split audio DSP paths |
| `_mm_unpacklo_ps` / `_mm_unpackhi_ps` | 1 / 1 | SSE2 | |
| `_mm_pause` | 3 | - | spin hint; sse2neon provides it (maps to a yield-family hint) |

Most of these sit inside Granite's own `__SSE2__`/`__AVX__`/`__ARM_NEON` branches
(section 7), so on ARM they are not even compiled; the list matters only if sse2neon is ever
pointed at Granite code directly.
## 5. Inline asm, rounding mode, CSR (the item's specific asks)

- All 5 `__asm` lines: `vendor/PS2Recomp/ps2xRuntime/include/runtime/ps2_round.h` -
  `fnstcw`/`fldcw` (x87 control word RC bits) and `stmxcsr`/`ldmxcsr` (MXCSR RC bits 13-14),
  inside `#if (defined(__x86_64__) || defined(_M_X64)) && defined(__GNUC__)`. The `#else`
  branch is `std::fegetround()/std::fesetround()` - already portable. The header comment says
  why the asm exists: mingw's `fesetround` ran CPUID per call (~9% of the EE thread), glibc's
  ~2%.
- `_mm_getcsr/_mm_setcsr`: not used at audit time. Item 44 added them in `ps2_fpenv.cpp`:
  FTZ+DAZ on by default (HALOGEN_FTZ=0 restores gradual underflow). On aarch64 the same file
  sets FPCR.FZ (bit 24), which flushes both inputs and results, as x86 FTZ+DAZ together do.
  One difference remains: x86 detects tininess after rounding and ARM before, so a result
  that rounds up to exactly 2^-126 is kept on x86 and flushed on ARM.
- `__cpuid`: **not used in any source file.** The only mentions are prose (ps2_round.h
  comment about mingw, notes/ps2recomp-build.md).
- ARM64 rounding plan: on aarch64 `std::fesetround` sets FPCR.RMode, and NEON arithmetic and
  fixed-point converts honour RMode exactly as SSE honours MXCSR.RC - so the existing
  fallback is semantically right for the VU directed-rounding paths (`vu_world.cpp`,
  `ps2_vu1_core.cpp`). If Darwin's `fesetround` proves hot (measure with HALOGEN_FPLOG on
  device), add an `__aarch64__` fast path mirroring the x86 one (`mrs`/`msr` on FPCR, RC
  field bits 22-23) - same trick, no CPUID involved.

## 6. Determinism risks to verify (not known blockers)

sse2neon presence is verified; these are the families where x86 and NEON semantics could
diverge, in descending risk:

1. **Float compares** `_mm_cmpeq_ps`(7)/`_mm_cmpge_ps`(1)/`_mm_cmpgt_ps`(1)/`_mm_cmplt_ps`(1)
   (vu_world + emitter templates): x86 SSE's unordered/NaN result bits vs AArch64 FCMP
   flags. sse2neon maps them to NEON compares; confirm with `ps2xTest/src/ps2_float_semantics_tests.cpp`.
2. **`_mm_min_ps`(24)/`_mm_max_ps`(32):** Intel MINPS/MAXPS return the *second* operand when
   either is NaN; NEON FMIN/FMAX return the non-NaN operand. sse2neon implements the Intel
   rule - verify on device rather than trust the comment.
3. **Rounding-mode plumbing** (`_mm_cvttps_epi32`, any floor/ceil-style convert): correct
   only while ps2round's FPCR.RMode matches what the x86 build's MXCSR.RC did - covered by
   the VU exactness checks (item 30's "0 mismatches" criterion on cave/Kelethin/faydark1).
4. **Everything else is bit-exact by construction:** integer ops map to NEON integer
   instructions; `_mm_castps_si128`/`_mm_castsi128_ps` (2,372 tokens, ~62% of generated
   usage) are union puns; blendv is a sign-bit select; `set*`/load/store are data movement.
   Perf-only caveats: sse2neon implements the extract/insert family
   (`_mm_extract_epi16/32/64`, `_mm_cvtsi128_si64`) via store/lane tricks - correct but
   slower than native SSE; `_mm_set_epi32` is a macro chain.

No AVX exists in the scoped trees, so there is no FMA-contraction or 256-bit-lane hazard;
Granite's `_mm256_*` audio paths have their own `__ARM_NEON` branches (section 7).

## 7. vendor/parallel-gs (paraLLEl-GS / Granite) - outside the item's trees, inside the grep

9 source files, 326 gate lines (the earlier 53-file/414-line figure included
`build-linux/*.o.d` dependency files; build dirs are excluded). Its SIMD lives behind
`Granite/math/simd.hpp` + `simd_headers.hpp`, which branch on `__ARM_NEON`/`__aarch64__`
(simd.hpp:61,77,139,190,253,347,421; simd_headers.hpp:46-47) and even borrow implementations
"From sse2neon.h" (simd.hpp:146). The three files without NEON mentions are fully guarded by
other arch ifdefs:

| file | lines | guard | ARM behaviour |
|---|---|---|---|
| `Granite/audio/dsp/tone_filter.cpp` | 31+ (`_mm256_*`) | `#if defined(__AVX__)` ... `#elif defined(__ARM_NEON)` (line 189) | NEON path exists |
| `Granite/util/read_write_lock.hpp` | 3 (`<emmintrin.h>`, `_mm_pause`) | `#ifdef __SSE2__` | spins without a pause hint (correct, marginally less efficient; optional `yield` under `__ARM_NEON`) |
| `Granite/util/timer.cpp` | 2 (`<emmintrin.h>`, `_mm_pause`) | `#ifdef __SSE2__` | same |
| `Granite/util/logging.hpp` | 1 (`__asm__ "int $0x03"`) | x86-only `#if` with `__builtin_debugtrap()` clang fallback | portable |

Verdict: **no changes needed for correctness.** Whether parallel-gs *runs* on Apple Silicon
(Vulkan via MoltenVK) is outside this audit's scope; the endgame's "original mode" on macOS
would need its own check. Note halogen's root CMake adds parallel-gs unconditionally when
`vendor/parallel-gs/CMakeLists.txt` exists (with `find_package(SDL2 REQUIRED)`), so an ARM
build of halogen-render links it too.

## 8. Proposed plan

1. **Make the sse2neon path reachable from halogen's graph** (blocker 1). Either
   `add_subdirectory(vendor/PS2Recomp)` at top level, or hoist its ARM block (lines 30-81:
   aarch64 detection already covers `CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64"`,
   FetchContent sse2neon v1.9.1, `add_compile_definitions(USE_SSE2NEON)`, NEON flags) into
   the root CMakeLists. Keep x86 behaviour byte-identical: verify with `make boot-check` +
   det charcreate on this machine before/after.
2. **Fix `src/native/vu_world.cpp:14`** (blocker 2): replace the bare `#include <smmintrin.h>`
   with the same three-way switch used by the vendor headers (or include
   `ps2_runtime_macros.h`, which vu_world's dependency chain already pulls in - check which
   symbols it needs: `_mm_blend_ps` is a Clang/GCC/sse2neon extension name, fine on all three
   paths).
3. **Reorder the include switch** (minor): test `USE_SSE2NEON` before `_MSC_VER` in
   `ps2_runtime.h`, `ps2_runtime_macros.h`, `runtime/ps2_memory.h`,
   `ps2xTest/src/code_generator_tests.cpp`. No-op on Apple Silicon; required for a future
   Windows-ARM64 MSVC build.
4. **No emitter or generated-code changes, no regeneration**: every emitted name is covered
   by sse2neon v1.9.1 (section 4). Optionally, later, have the emitter emit `PS2_*` macro
   names for uniformity - not required for the port.
5. **Optional Granite polish:** `yield` instead of nothing in the two `__SSE2__`-guarded spin
   sites under `__ARM_NEON` (perf only).
6. **Verification ladder on Apple Silicon** (each step has an existing x86 baseline):
   configure log shows "ARM target detected, fetching sse2neon"; build halogen-render;
   `make boot-check`; det charcreate 102/102 byte-identical to the x86 baseline
   (`/tmp/vkperf_det4` convention); VU exactness 0 mismatches on cave/Kelethin/faydark1
   (item 30 criterion); build+run `ps2xTest` float-semantics suite standalone;
   `tools/regress.sh` det/replay/sigdb/smoke rows; replay 351/351. Then measure: engine fps,
   and the cost of `fesetround` on Darwin (HALOGEN_FPLOG); if hot, add the FPCR asm fast path
   (section 5).
7. Effort: steps 1-3 are a handful of lines; the risk is concentrated in the section 6
   float-compare/min-max families, which the ladder catches before any frame is trusted.

## 9. Gate reconciliation (whole-repo grep, counts add up)

Command (this is the gate's grep, repo-wide, build dirs and .git excluded; `*.tsv` data
tables excluded and verified to contain no `_mm_` text - `docs/engine-signatures.tsv`
checked):

```
rg -c --no-ignore -g '!build*' -g '!.git' -g '!*.tsv' \
   -g '!docs/port-arm64.md' -g '!tools/arm64_audit.py' \
   '_mm_|__asm|asm\(|__cpuid|immintrin|xmmintrin|emmintrin|tmmintrin|smmintrin' .
```

The two audit artifacts are excluded so the total stays stable: `tools/arm64_audit.py`
quotes the patterns on 15 lines, and this document quotes them throughout. Both are
documentation/tooling about the patterns, not build input; a literal unexcluded re-run adds
exactly those lines.

Result: **13,134 lines in 1,220 files**, by top-level dir:

- `CMakeLists.txt`: 1 files, 1 lines
- `docs`: 2 files, 8 lines
- `notes`: 1 files, 2 lines
- `output`: 1173 files, 12166 lines
- `src`: 6 files, 102 lines
- `thoughts`: 1 files, 1 lines
- `tools`: 1 files, 1 lines
- `vendor`: 35 files, 853 lines

Adding up:

- scoped trees (section 2): vendor/PS2Recomp 527 + src 102 + hosts 0 +
  output/champions-of-norrath-stable 2,647 + vendor/parallel-gs 326 = **3,602**.
- `output` residual beyond stable: upstream 2,647 (252 files, per-file identical to stable),
  -lean 2,647, .pre-2026-12-20 2,647, July `champions-of-norrath` 1,578 (165 files),
  `decompiled` 0 = **12,166**. None of these are built (root CMake globs only
  `$RECOMP_DIR`, default `output/champions-of-norrath-upstream`).
- `docs` 8: QUEUE.md 4 lines (the item/gate text itself) +
  `ps2recomp-upgrade/dropped-halogen-patches.diff` 4 (archived patch text). Prose, not build
  input.
- `notes/ps2recomp-build.md` 2 (prose about -msse4.1), `thoughts/.../vu1-interpreter/plan.md`
  1 (prose), root `CMakeLists.txt:8` 1 (comment naming `_mm_extract_epi32`).
- `tools/grind_replay.cpp:70` 1: real code - `_mm_cvtsi128_si64` in the grind-replay tool,
  types via its header chain; covered by sse2neon like the rest.
- `bin/` is binary game data (rg skips binaries); `oracle/` has no matches.

3,602 + 12,166 + 8 + 2 + 1 + 1 + 1 = **13,134** = the grep total. Every hit is
accounted for: build input (sections 2-7), other generated-code copies (not built), prose,
and one tool file.

## 10. Item 39c: blockers fixed and the arm64 compile proof (2026-12-29)

Both section-0 blockers are fixed; x86 behaviour is untouched (the new CMake block only
fires when `CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64|ARM64"`).

1. **Blocker 1 (CMake wiring):** the root `CMakeLists.txt` now reproduces the vendor ARM
   block for ARM targets: FetchContent sse2neon v1.9.1 (shallow), `include_directories`,
   `add_compile_definitions(USE_SSE2NEON)`, and `-march=armv8-a+fp+simd` (+ crypto/crc when
   the compiler supports it) on non-Apple/non-MSVC; Apple and Windows-ARM64 use compiler
   defaults, same as `vendor/PS2Recomp/CMakeLists.txt`. Note: an arm64 configure with
   `FETCHCONTENT_FULLY_DISCONNECTED=ON` (as the winhost make targets use on x86) needs
   `-DFETCHCONTENT_SOURCE_DIR_SSE2NEON=<dir>`.
2. **Blocker 2 (`vu_world.cpp`):** the bare `#include <smmintrin.h>` became the same switch
   the vendor headers use: `USE_SSE2NEON` -> `"sse2neon.h"`, else `<smmintrin.h>`. The audit
   lists no other unguarded x86 include in halogen's own trees (section 2: src smmintrin
   count 1; hosts 0).

**Compile proof (no aarch64-linux-gnu sysroot or cross-gcc exists on this machine, so the
target is `aarch64-w64-mingw32` from the llvm-mingw 2026-12-15 UCRT toolchain already in
`~/opt`; clang 23.1.8, real AArch64 codegen - objects verify as "AArch64 COFF"):**
93/93 sources compile with zero errors and zero x86-intrinsic errors under
`-DUSE_SSE2NEON` + the fetched sse2neon v1.9.1 (fresh clone, byte-equal line count to the
audit's copy): all 53 `ps2xRuntime/src/lib/*.cpp` incl. the 29 Kernel stubs and
`game_overrides_champions_of_norrath.cpp`, all 27 `ps2_iop` sources (the CMake target list;
tests excluded), and all 13 `src/native/*.cpp` (incl. `snd/`). Script: the session's
`/tmp/arm64_proof/compile.sh` (flags mirror halogen's target includes/defines plus the
raylib include dir from `build-render/_deps`).
Control: the same `vu_world.cpp` without `-DUSE_SSE2NEON` still fails on ARM with
"smmintrin.h ... only meant to be used on x86 and x64" - the old blocker-2 failure mode,
confirming the guard is what fixed it.

**What still is not proven (remaining-failures list):**
- The generated code (~9,400 files) was deliberately not compiled here (the item scopes the
  proof to runtime, IOP and `src/native`); section 3/0 argue it needs no regeneration and
  compiles through the same header switch, but that is inference, not a compile.
- The mingw target defines `_WIN32`, so Windows-only paths in the runtime/IOP are the ones
  exercised; POSIX-only paths (Linux `#else` branches, `unistd.h`-style code paths) are
  untested. An Apple Silicon build additionally needs the section-8 step-6 ladder on real
  hardware (no Mac available), and the `_MSC_VER`-before-`USE_SSE2NEON` include order
  (section 0 minor item; step 3 of section 8) stays open for a future Windows-ARM64 MSVC
  build - clang targets are unaffected.
- `ps2EntryRunner`, ps2xTest and parallel-gs were not in scope (parallel-gs is portable per
  section 7).

## 11. Native macOS build and det on Apple Silicon (2026-12-30)

MacBook Pro M1 Pro, macOS 15.8.2, Apple clang 17, cmake 4.5.2 + ninja 1.13.2. Configure:
`cmake -S . -B build-render -G Ninja -DCMAKE_BUILD_TYPE=Release
-DRECOMP_DIR=$PWD/output/champions-of-norrath-stable -DCMAKE_PREFIX_PATH=$VULKAN_SDK`
(the LunarG SDK supplies SDL2 for the parallel-gs part of the graph). halogen-render and
halogen-grind-replay build in about 3.5 minutes at -j7 (generated code at -O1 -fwrapv
-fno-strict-aliasing, as on Linux).

What macOS needed (Linux and Windows builds unchanged):
- `-ffp-contract=off` on ARM. Apple clang fuses `a*b+c` into FMA by default; gcc on x86 has
  no FMA without `-mfma`. Without it the Mac passes its own det check but differs from Linux
  in 160 of 336 frames, from frame 1677 on. With it: 0 of 336 differ.
- `SSE2NEON_PRECISE_MINMAX=1`: sse2neon's default `_mm_min_ps`/`_mm_max_ps` are NEON
  FMIN/FMAX, which differ from MINPS/MAXPS on NaN and signed zero. The det windows match
  without it (checked), but it is the x86 rule, so it stays on.
- halogen-render on Darwin uses `src/platform_cpu.cpp` (no EGL/GL; `--dump-frames` already
  writes the CPU frame), and no GNU `--start-group` (ld64 rejects it and does not need it).
- `ps2_vu1_thread.cpp` `tid()`: Darwin's `pthread_t` is a pointer.
- `src/native/ee_sampler.cpp` (SIGRTMIN, /proc, gettid) is a warning no-op off Linux.
- grind ShadowMemory: Apple Silicon pages are 16 KB, so mprotect works per 16 KB host
  page (four trace pages open together) and PROT_NONE touches arrive as SIGBUS. On
  16 KB hosts an override touching a 4 KB page that shares a host page with a traced page
  is not reported as "outside" (it reads zeros).
- halogen-grind-replay: ld64 needs `-U` for the weak `HalogenNativeVu0/1` references.
- tools/grind_det_check.sh and regress.sh: perl stand-in for `timeout` when it is missing;
  hash lists sorted with `LC_ALL=C` so Mac and Linux lists compare byte for byte.

Rounding and denormals: Darwin's `fesetround` writes FPCR.RMode (FE_TOWARDZERO =
0xc00000) and scalar and NEON arithmetic honour it; FPCR starts at 0 on every thread
(FZ off, gradual underflow), the same as x86's default MXCSR, so the `ps2round` fallback
path is right and nothing sets FTZ on either side.

Results. Linux column: the integ7s regress (39e52fc), which differs from this branch base (950b205) only by the EE sampler, off unless HALOGEN_FPLOG has samp:

| check | Mac M1 Pro | Linux desktop |
|---|---|---|
| det, overrides vs generated | PASS 336/336 | PASS 336/336 |
| det, Mac vs Linux hashes | md5 lists byte-identical, both modes | integ7s run 20261230-053908 |
| sigdb | 7/7 | 7/7 |
| det wall (both runs in parallel) | 338 s | 379 s |
| replay | 776/776, 4.4 s | 776/776, 4.0 s |
| smoke s10:0 efps / busy ms | 8.56 / 112.0 | 6.67 / 143.4 |
| smoke s04:1 | 6.69 / 137.6 | 5.97 / 154.1 |
| smoke s10:3 | 9.93 / 95.4 | 8.57 / 112.6 |
| smoke s12:0 | 8.57 / 101.6 | 7.57 / 123.5 |

## Appendix A: per-file rows

Columns: gate lines (`rg -c`, all nine patterns), `_mm_` tokens, `__m128` types. Pattern
detail beyond `_mm_` is noted in the last column. Token/type columns are 0 for files whose
hits are asm/include-only.

| file | gate lines | `_mm_` tokens | `__m128` | other patterns |
|---|---|---|---|---|
| `output/champions-of-norrath-stable/Add__t8VIVector1Z10VIMatrix44_0x1202930.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Add__t8VIVector1Z13VIHSpriteNode_0x1202710.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/Allocate__t7VIArray1Z17VIRadialFloraInst_0x120f2e8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Apply__14VICameraEffectR7VIVect3T1_0x1079760.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Begin2D__8VIRaster_0x110d2c0.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/BeginBillboards__8VIRasterPP11VIBillboardi_0x110cb90.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/BlendAccum__C10VIMatrix44RC7VIVect3fR7VIVect4_0x109b0e0.cpp` | 24 | 40 | 16 |  |
| `output/champions-of-norrath-stable/BlendAccum__C10VIMatrix44RC7VIVect4fR7VIVect4_0x109b038.cpp` | 24 | 40 | 16 |  |
| `output/champions-of-norrath-stable/CalcNodeTransform__9VIHSpriteiR10VIMatrix44R7VISceneT2_0x105fca0.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/CalcPickFrustum__C8VICameraRC8VIRasterRC6VIRectfR9VIFrustum_0x1085ea8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/CalcPick__C8VICameraRC8VIRasterRC8VIVect2IfR7VIVect3T4_0x1085a98.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/CalcSlotWorldTransform__9VICSprite15VICSpriteNodeIDiR7VISceneR10VIMatrix44_0x10b2c98.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Collide__13VIGroupSpriteR12VICollSphereR13VISceneFilterR7VISceneR9VICollide_0x101cd30.cpp` | 15 | 18 | 6 |  |
| `output/champions-of-norrath-stable/Collide__13VIGroupSpriteR9VICollRayR13VISceneFilterR7VISceneR9VICollide_0x101cfa0.cpp` | 15 | 18 | 6 |  |
| `output/champions-of-norrath-stable/Collide__9VIHSpriteR12VICollSphereR13VISceneFilterR7VISceneR9VICollide_0x10607c0.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/Collide__9VIHSpriteR9VICollRayR13VISceneFilterR7VISceneR9VICollide_0x10609f8.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/ConvertTo__C6VIQuatR7VIVect3_0x10d04c8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/GetLastImpactTime__13VISpellEffectR7VISceneUiiiiPiT6_0x10002c0.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/GlobalInit__14VIEffectVolumeP7VIScene_0x11466f8.cpp` | 15 | 18 | 6 |  |
| `output/champions-of-norrath-stable/Identity__10VIMatrix44_0x10d0818.cpp` | 9 | 20 | 10 |  |
| `output/champions-of-norrath-stable/Init__12VIAtmospherelR8VIRasteri_0x1066780.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Init__8VICameraR8VIRasterRC7VIVect3T2ffff_0x10858d8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Init__8VIRaster_0x110a250.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/InvertAffine__10VIMatrix44RC10VIMatrix44_0x10d0ab0.cpp` | 39 | 136 | 72 |  |
| `output/champions-of-norrath-stable/Invert__10VIMatrix44RC10VIMatrix44_0x10d0558.cpp` | 29 | 54 | 22 |  |
| `output/champions-of-norrath-stable/Mul__10VIMatrix44RC10VIMatrix44T1_0x10d0848.cpp` | 28 | 76 | 32 |  |
| `output/champions-of-norrath-stable/Mul__10VIMatrix44RC10VIMatrix44f_0x109afc8.cpp` | 16 | 28 | 8 |  |
| `output/champions-of-norrath-stable/Mul__C10VIMatrix44RC7VIVect3R7VIVect3_0x10d09a8.cpp` | 10 | 22 | 8 |  |
| `output/champions-of-norrath-stable/Mul__C10VIMatrix44RC7VIVect3R7VIVect4_0x10d0950.cpp` | 10 | 22 | 8 |  |
| `output/champions-of-norrath-stable/Mul__C10VIMatrix44RC7VIVect4R7VIVect3_0x10d08f0.cpp` | 10 | 22 | 8 |  |
| `output/champions-of-norrath-stable/Mul__C10VIMatrix44RC7VIVect4R7VIVect4_0x10d08c0.cpp` | 10 | 22 | 8 |  |
| `output/champions-of-norrath-stable/NewPlayTargetProjectile__18VISpellEventDriverP12VISpellEvent_0x117dc50.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/Normalize__7VIVect4_0x1066378.cpp` | 4 | 7 | 2 |  |
| `output/champions-of-norrath-stable/Pick__12VIPointLightR13VIPickSegmentR13VISceneFilterR7VISceneR8VIRaster_0x10c3bb0.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Pick__13VIGroupSpriteR13VIPickSegmentR13VISceneFilterR7VISceneR8VIRaster_0x101d210.cpp` | 15 | 18 | 6 |  |
| `output/champions-of-norrath-stable/Pick__13VIPointSpriteR13VIPickSegmentR13VISceneFilterR7VISceneR8VIRaster_0x10cb9a0.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Pick__13VISoundSpriteR13VIPickSegmentR13VISceneFilterR7VISceneR8VIRaster_0x117bf10.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Pick__16VIParticleSpriteR13VIPickSegmentR13VISceneFilterR7VISceneR8VIRaster_0x10aa210.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Pick__19VIStreamAudioSpriteR13VIPickSegmentR13VISceneFilterR7VISceneR8VIRaster_0x10190e8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Pick__20VIEffectVolumeSpriteR13VIPickSegmentR13VISceneFilterR7VISceneR8VIRaster_0x114e780.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Pick__9VIHSpriteR13VIPickSegmentR13VISceneFilterR7VISceneR8VIRaster_0x1060c30.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/PrepareBillboardTransform__14VIEffectVolumeRC10VIMatrix44T1P10VIMatrix44_0x1149d98.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ProcessCreateEmitter__18VISpellEventDriverP18VISpellActiveEventb_0x117ec78.cpp` | 15 | 18 | 6 |  |
| `output/champions-of-norrath-stable/ProcessCreateSound__18VISpellEventDriverP18VISpellActiveEventb_0x117f330.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ProcessCreateSprite__18VISpellEventDriverP18VISpellActiveEventb_0x117f5e8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ProcessHierarchy__9VIHSprite_0x1064598.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ProcessHierarchy__9VIHSpriteiR10VIMatrix44_0x1062bd0.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ProcessLightningEvent__18VISpellEventDriver_0x117fca8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ProcessProjectileEvent__18VISpellEventDriver_0x1180470.cpp` | 15 | 18 | 6 |  |
| `output/champions-of-norrath-stable/ProcessUpHierarchy__9VIHSpritei_0x1062d58.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ProcessWeaponTrails__9VICSpriteR8VICameraR7VISceneR10VIMatrix44_0x10afbe8.cpp` | 20 | 24 | 8 |  |
| `output/champions-of-norrath-stable/QueryEmitters__13VIGroupSpriteR7VISceneRC10VIMatrix44R14VIEmitterQuery_0x101d480.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/QueryEmitters__19VIStreamAudioSpriteR7VISceneRC10VIMatrix44R14VIEmitterQuery_0x1018a20.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/QueryEmitters__8VISpriteR7VISceneRC10VIMatrix44R14VIEmitterQuery_0x1007f50.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/QueryEmitters__9VIHSpriteR7VISceneRC10VIMatrix44R14VIEmitterQuery_0x1060ef8.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/QueryIntersection__13VIGroupSpriteRC6VIBBoxR14VIQueryTriListRC10VIMatrix44R7VIScene_0x101d658.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/QueryIntersection__9VIHSpriteRC6VIBBoxR14VIQueryTriListRC10VIMatrix44R7VIScene_0x1061110.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/Raster__12VIPointLightR8VICameraR7VISceneR8VIRasterUi_0x10c3aa8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Raster__13VIGroupSpriteR8VICameraR7VISceneR8VIRasterUi_0x101cb18.cpp` | 15 | 18 | 6 |  |
| `output/champions-of-norrath-stable/Raster__13VIPointSpriteR8VICameraR7VISceneR8VIRasterUi_0x10cb890.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Raster__13VISoundSpriteR8VICameraR7VISceneR8VIRasterUi_0x117bc58.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Raster__16VIParticleSpriteR8VICameraR7VISceneR8VIRasterUi_0x10a9b98.cpp` | 20 | 24 | 8 |  |
| `output/champions-of-norrath-stable/Raster__19VIStreamAudioSpriteR8VICameraR7VISceneR8VIRasterUi_0x1018fd8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Raster__20VIEffectVolumeSpriteR8VICameraR7VISceneR8VIRasterUi_0x114e0a8.cpp` | 20 | 24 | 8 |  |
| `output/champions-of-norrath-stable/Raster__9VICSpriteR8VICameraR7VISceneR8VIRasterUi_0x10b2d90.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Raster__9VIHSpriteR8VICameraR7VISceneR8VIRasterUi_0x1060548.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/RecomputeLightningPatches__12VIAtmosphere_0x106a020.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/RecomputeStaticBBox__17VIParticleEmitter_0x10b7530.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/RenderDeferredList__7VISceneR8VICameraii_0x1142e80.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/RenderDustStorm__14VIEffectVolumeR8VICameraR10VIMatrix44_0x1149800.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/RenderGroundFog__14VIEffectVolumeR8VICameraR10VIMatrix44_0x1148f30.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/RenderLightShafts__14VIEffectVolumeR8VICameraR10VIMatrix44_0x11484d8.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/RenderShadow__7VIScenei_0x113bed8.cpp` | 15 | 18 | 6 |  |
| `output/champions-of-norrath-stable/RenderSky__12VIAtmosphereR7VISceneR8VICamera_0x1067f38.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/Render__14VIEffectVolumeR8VICameraR10VIMatrix44_0x1147368.cpp` | 15 | 18 | 6 |  |
| `output/champions-of-norrath-stable/Render__19VIRadialFloraSystemR8VICamera_0x10d4658.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/Render__7VISceneR8VICamera_0x113bb48.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/SetBlendMatrices__9VIHSpriteR8VIRaster_0x1062ee0.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/SetNodeBindPose__9VIHSpriteiRC6VIQuatfRC7VIVect3_0x105fa90.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/SetPersonalLight__7VISceneifRC10VIColor32F_0x113cfe8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/SubMatrixMul__C10VIMatrix44RC7VIVect3R7VIVect3_0x10d0a30.cpp` | 10 | 22 | 8 |  |
| `output/champions-of-norrath-stable/UpdateCenterTransform__9VIHSpriteR7VIScene_0x10618c8.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/UpdateParticleEmitters__9VICSpriteR8VICameraR7VISceneR8VIRasterR10VIMatrix44_0x10b0280.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/Update__12VIAtmosphereR7VISceneR8VICameralff_0x1067d28.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Update__17VIParticleEmitter_0x10b66f0.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Update__8VICameraRC7VIVect3R7VIVect3N22R10VIMatrix44_0x10869e0.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/Zero__10VIMatrix44_0x10d07f8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/_ri0_001_0x1340650.cpp` | 3 | 3 | 0 |  |
| `output/champions-of-norrath-stable/_ri0_010_0x13407d0.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/_ri0_011_0x1340980.cpp` | 4 | 4 | 0 |  |
| `output/champions-of-norrath-stable/_ri0_100_0x1340b20.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/_ri0_101_0x1340cb0.cpp` | 5 | 5 | 0 |  |
| `output/champions-of-norrath-stable/_ri0_110_0x1340e70.cpp` | 4 | 4 | 0 |  |
| `output/champions-of-norrath-stable/_ri0_111_0x1341060.cpp` | 6 | 6 | 0 |  |
| `output/champions-of-norrath-stable/_rix_001_0x1340598.cpp` | 3 | 3 | 0 |  |
| `output/champions-of-norrath-stable/_rix_010_0x1340720.cpp` | 3 | 3 | 0 |  |
| `output/champions-of-norrath-stable/_rix_011_0x1340888.cpp` | 4 | 4 | 0 |  |
| `output/champions-of-norrath-stable/_rix_100_0x1340a80.cpp` | 3 | 3 | 0 |  |
| `output/champions-of-norrath-stable/_rix_101_0x1340bd0.cpp` | 6 | 6 | 0 |  |
| `output/champions-of-norrath-stable/_rix_110_0x1340d98.cpp` | 6 | 6 | 0 |  |
| `output/champions-of-norrath-stable/_rix_111_0x1340f40.cpp` | 7 | 7 | 0 |  |
| `output/champions-of-norrath-stable/_sceVu0ecossin_0x1348e80.cpp` | 22 | 77 | 40 |  |
| `output/champions-of-norrath-stable/_sce_dnas2_symbol26_0x124d660.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/_sce_dnas2_symbol39_0x124e0e0.cpp` | 2 | 6 | 2 |  |
| `output/champions-of-norrath-stable/_sce_dnas2_symbol41_0x124e658.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/_sce_dnas2_symbol44_0x124d460.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/evaluateAnimation__FP14AnimationStateb_0x161df0.cpp` | 7 | 7 | 0 |  |
| `output/champions-of-norrath-stable/ps2___11VILightning_0x106ed58.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ps2___12VIAtmosphere_0x1066538.cpp` | 15 | 18 | 6 |  |
| `output/champions-of-norrath-stable/ps2___17VIParticleEmitter_0x10b6010.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ps2___6VIBolt_0x106e358.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ps2___6VIZone_0x1115120.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ps2___7VIActor_0x10658e8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ps2___7VIScene_0x113a890.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/ps2___7VISetup_0x114f3b8.cpp` | 20 | 24 | 8 |  |
| `output/champions-of-norrath-stable/ps2___8VIRaster_0x11098e8.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/ps2___9VICollide_0x1092608.cpp` | 10 | 12 | 4 |  |
| `output/champions-of-norrath-stable/ps2___9VIHSprite_0x105f7d8.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ps2___9VIStation_0x1017618.cpp` | 20 | 24 | 8 |  |
| `output/champions-of-norrath-stable/ps2___ml__FRC7VIVect4RC10VIMatrix44_0x10d0b58.cpp` | 10 | 22 | 8 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11062_0x1326d38.cpp` | 35 | 35 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11063_0x1328320.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11065_0x1328108.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11066_0x131f0b8.cpp` | 1 | 4 | 2 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11067_0x1338e68.cpp` | 8 | 11 | 2 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11068_0x131cf60.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11071_0x131c6e8.cpp` | 1 | 4 | 2 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11075_0x131bdc8.cpp` | 4 | 4 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11076_0x131cd90.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11129_0x1327648.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11131_0x13273a0.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11132_0x13278b8.cpp` | 5 | 5 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11142_0x1338bb0.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11145_0x13286b8.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11164_0x1339d78.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11167_0x1339620.cpp` | 3 | 3 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol11168_0x13394d8.cpp` | 8 | 14 | 4 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol80002_0x1254488.cpp` | 8 | 8 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol80003_0x12547c0.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/ps2___sce_dnas2_symbol80004_0x1254960.cpp` | 3 | 3 | 0 |  |
| `output/champions-of-norrath-stable/ps2___static_initialization_and_destruction_0_0x10a0ee0.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/ps2___static_initialization_and_destruction_0_0x1119220.cpp` | 5 | 6 | 2 |  |
| `output/champions-of-norrath-stable/sub_00187798_0x187798.cpp` | 88 | 88 | 0 |  |
| `output/champions-of-norrath-stable/sub_011ADC68_0x11adc68.cpp` | 719 | 1049 | 249 |  |
| `output/champions-of-norrath-stable/sub_011C4518_0x11c4518.cpp` | 2 | 5 | 3 |  |
| `output/champions-of-norrath-stable/sub_011C4AA0_0x11c4aa0.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011C4B00_0x11c4b00.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/sub_011C4C50_0x11c4c50.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011C4DF0_0x11c4df0.cpp` | 14 | 17 | 2 |  |
| `output/champions-of-norrath-stable/sub_011C6000_0x11c6000.cpp` | 12 | 18 | 4 |  |
| `output/champions-of-norrath-stable/sub_011C9308_0x11c9308.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011C98F8_0x11c98f8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011C9FA0_0x11c9fa0.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011CA088_0x11ca088.cpp` | 4 | 4 | 0 |  |
| `output/champions-of-norrath-stable/sub_011CA640_0x11ca640.cpp` | 9 | 21 | 6 |  |
| `output/champions-of-norrath-stable/sub_011CBA28_0x11cba28.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011CBA70_0x11cba70.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/sub_011CC508_0x11cc508.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011CC710_0x11cc710.cpp` | 6 | 6 | 0 |  |
| `output/champions-of-norrath-stable/sub_011CE760_0x11ce760.cpp` | 67 | 67 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D1E80_0x11d1e80.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D1FA8_0x11d1fa8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D2A00_0x11d2a00.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D35A8_0x11d35a8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D3E30_0x11d3e30.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D4570_0x11d4570.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D4B48_0x11d4b48.cpp` | 3 | 3 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D4E68_0x11d4e68.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D4E90_0x11d4e90.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D5548_0x11d5548.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D57B0_0x11d57b0.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D6798_0x11d6798.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D67B0_0x11d67b0.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D68D8_0x11d68d8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D75C8_0x11d75c8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D80B0_0x11d80b0.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D8120_0x11d8120.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D81B0_0x11d81b0.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011D8EA8_0x11d8ea8.cpp` | 12 | 20 | 4 |  |
| `output/champions-of-norrath-stable/sub_011D9130_0x11d9130.cpp` | 5 | 8 | 1 |  |
| `output/champions-of-norrath-stable/sub_011D9148_0x11d9148.cpp` | 5 | 8 | 1 |  |
| `output/champions-of-norrath-stable/sub_011D91F8_0x11d91f8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011DA170_0x11da170.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011DA940_0x11da940.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011DB6C8_0x11db6c8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011DBBF8_0x11dbbf8.cpp` | 3 | 3 | 0 |  |
| `output/champions-of-norrath-stable/sub_011DCD20_0x11dcd20.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011DD2A8_0x11dd2a8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011DD818_0x11dd818.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011DDA60_0x11dda60.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011DE160_0x11de160.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011DE170_0x11de170.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_011DE1A8_0x11de1a8.cpp` | 113 | 176 | 52 |  |
| `output/champions-of-norrath-stable/sub_011E2390_0x11e2390.cpp` | 1 | 4 | 2 |  |
| `output/champions-of-norrath-stable/sub_011EE2D0_0x11ee2d0.cpp` | 1 | 4 | 2 |  |
| `output/champions-of-norrath-stable/sub_011EE950_0x11ee950.cpp` | 8 | 32 | 16 |  |
| `output/champions-of-norrath-stable/sub_0122A008_0x122a008.cpp` | 1 | 5 | 2 |  |
| `output/champions-of-norrath-stable/sub_0124EDF8_0x124edf8.cpp` | 12 | 12 | 0 |  |
| `output/champions-of-norrath-stable/sub_01250D88_0x1250d88.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/sub_01251154_0x1251154.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01251A80_0x1251a80.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/sub_01251B88_0x1251b88.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/sub_01252054_0x1252054.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01252ED0_0x1252ed0.cpp` | 17 | 17 | 0 |  |
| `output/champions-of-norrath-stable/sub_01252F50_0x1252f50.cpp` | 3 | 3 | 0 |  |
| `output/champions-of-norrath-stable/sub_01253074_0x1253074.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/sub_012531E4_0x12531e4.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/sub_012532F8_0x12532f8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01253580_0x1253580.cpp` | 7 | 26 | 16 |  |
| `output/champions-of-norrath-stable/sub_012539C8_0x12539c8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01253CE0_0x1253ce0.cpp` | 4 | 4 | 0 |  |
| `output/champions-of-norrath-stable/sub_01253CF0_0x1253cf0.cpp` | 3 | 6 | 2 |  |
| `output/champions-of-norrath-stable/sub_012B3878_0x12b3878.cpp` | 1 | 4 | 2 |  |
| `output/champions-of-norrath-stable/sub_012B60D8_0x12b60d8.cpp` | 34 | 60 | 17 |  |
| `output/champions-of-norrath-stable/sub_012D5C50_0x12d5c50.cpp` | 8 | 17 | 9 |  |
| `output/champions-of-norrath-stable/sub_012E5A58_0x12e5a58.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_012F64F0_0x12f64f0.cpp` | 3 | 6 | 3 |  |
| `output/champions-of-norrath-stable/sub_012FB260_0x12fb260.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_0131D4E0_0x131d4e0.cpp` | 18 | 18 | 0 |  |
| `output/champions-of-norrath-stable/sub_0131D6B4_0x131d6b4.cpp` | 15 | 15 | 0 |  |
| `output/champions-of-norrath-stable/sub_0131DC08_0x131dc08.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_0131E148_0x131e148.cpp` | 2 | 4 | 2 |  |
| `output/champions-of-norrath-stable/sub_0131E360_0x131e360.cpp` | 5 | 5 | 0 |  |
| `output/champions-of-norrath-stable/sub_0131E690_0x131e690.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/sub_0131E71C_0x131e71c.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_0131E964_0x131e964.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_0131EA90_0x131ea90.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/sub_0131F024_0x131f024.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_0131FD14_0x131fd14.cpp` | 1 | 4 | 1 |  |
| `output/champions-of-norrath-stable/sub_0131FDF0_0x131fdf0.cpp` | 209 | 269 | 46 |  |
| `output/champions-of-norrath-stable/sub_01323FC8_0x1323fc8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01324008_0x1324008.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01324028_0x1324028.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01324098_0x1324098.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_013240C8_0x13240c8.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/sub_013243B0_0x13243b0.cpp` | 1 | 4 | 2 |  |
| `output/champions-of-norrath-stable/sub_01327250_0x1327250.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_013272C8_0x13272c8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01327334_0x1327334.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01327DD0_0x1327dd0.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01327E60_0x1327e60.cpp` | 4 | 4 | 0 |  |
| `output/champions-of-norrath-stable/sub_01328084_0x1328084.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01328A08_0x1328a08.cpp` | 3 | 3 | 0 |  |
| `output/champions-of-norrath-stable/sub_01328AD8_0x1328ad8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01339448_0x1339448.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01339468_0x1339468.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_013399F8_0x13399f8.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01339B44_0x1339b44.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01339BC0_0x1339bc0.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_01339D00_0x1339d00.cpp` | 1 | 1 | 0 |  |
| `output/champions-of-norrath-stable/sub_0133A2F8_0x133a2f8.cpp` | 2 | 2 | 0 |  |
| `output/champions-of-norrath-stable/sub_01357538_0x1357538.cpp` | 1 | 1 | 0 |  |
| `src/core/halogen_core.cpp` | 3 | 3 | 0 |  |
| `src/main_gui.cpp` | 4 | 4 | 0 |  |
| `src/main_headless.cpp` | 9 | 9 | 0 |  |
| `src/main_headless_render.cpp` | 7 | 7 | 0 |  |
| `src/main_headless_stubs.cpp` | 39 | 39 | 0 |  |
| `src/native/vu_world.cpp` | 40 | 71 | 42 | smmintrin x1 |
| `vendor/PS2Recomp/CMakeLists.txt` | 1 | 1 | 0 |  |
| `vendor/PS2Recomp/ps2xRecomp/include/ps2recomp/codegen_helpers.h` | 1 | 2 | 0 |  |
| `vendor/PS2Recomp/ps2xRecomp/src/lib/instruction_translator.cpp` | 2 | 2 | 1 |  |
| `vendor/PS2Recomp/ps2xRecomp/src/lib/mmi_translation_helpers.cpp` | 102 | 161 | 51 |  |
| `vendor/PS2Recomp/ps2xRecomp/src/lib/mmi_translator.cpp` | 6 | 6 | 0 |  |
| `vendor/PS2Recomp/ps2xRecomp/src/lib/vu_translation_helpers.cpp` | 135 | 210 | 121 |  |
| `vendor/PS2Recomp/ps2xRecomp/src/lib/vu_translator.cpp` | 18 | 27 | 10 |  |
| `vendor/PS2Recomp/ps2xRuntime/include/ps2_runtime.h` | 11 | 9 | 6 | immintrin x1, smmintrin x1 |
| `vendor/PS2Recomp/ps2xRuntime/include/ps2_runtime_macros.h` | 132 | 174 | 199 | immintrin x1 |
| `vendor/PS2Recomp/ps2xRuntime/include/runtime/ps2_memory.h` | 2 | 0 | 2 | immintrin x1, smmintrin x1 |
| `vendor/PS2Recomp/ps2xRuntime/include/runtime/ps2_round.h` | 5 | 0 | 0 | __asm x5 |
| `vendor/PS2Recomp/ps2xRuntime/src/lib/ps2_debug_panel.cpp` | 4 | 4 | 0 |  |
| `vendor/PS2Recomp/ps2xRuntime/src/lib/ps2_memory.cpp` | 13 | 13 | 20 |  |
| `vendor/PS2Recomp/ps2xRuntime/src/lib/ps2_runtime.cpp` | 35 | 39 | 4 |  |
| `vendor/PS2Recomp/ps2xRuntime/src/lib/ps2_vif1_interpreter.cpp` | 1 | 2 | 2 |  |
| `vendor/PS2Recomp/ps2xTest/src/code_generator_tests.cpp` | 11 | 9 | 6 | immintrin x1 |
| `vendor/PS2Recomp/ps2xTest/src/pad_input_tests.cpp` | 1 | 1 | 0 |  |
| `vendor/PS2Recomp/ps2xTest/src/ps2_float_semantics_tests.cpp` | 6 | 6 | 9 |  |
| `vendor/PS2Recomp/ps2xTest/src/ps2_gs_tests.cpp` | 4 | 4 | 0 |  |
| `vendor/PS2Recomp/ps2xTest/src/ps2_memory_tests.cpp` | 5 | 5 | 5 |  |
| `vendor/PS2Recomp/ps2xTest/src/ps2_runtime_expansion_tests.cpp` | 18 | 18 | 8 |  |
| `vendor/PS2Recomp/ps2xTest/src/ps2_runtime_interrupt_tests.cpp` | 1 | 1 | 0 |  |
| `vendor/PS2Recomp/ps2xTest/src/ps2_runtime_io_tests.cpp` | 1 | 1 | 0 |  |
| `vendor/PS2Recomp/ps2xTest/src/ps2_runtime_kernel_tests.cpp` | 10 | 10 | 0 |  |
| `vendor/PS2Recomp/ps2xTest/src/ps2_sif_dma_tests.cpp` | 1 | 1 | 0 |  |
| `vendor/PS2Recomp/ps2xTest/src/ps2_sif_rpc_tests.cpp` | 1 | 1 | 0 |  |
| `vendor/parallel-gs/Granite/audio/dsp/dsp.hpp` | 37 | 40 | 23 |  |
| `vendor/parallel-gs/Granite/audio/dsp/sinc_resampler.cpp` | 10 | 17 | 5 |  |
| `vendor/parallel-gs/Granite/audio/dsp/tone_filter.cpp` | 45 | 67 | 19 |  |
| `vendor/parallel-gs/Granite/math/muglm/muglm.cpp` | 23 | 23 | 12 |  |
| `vendor/parallel-gs/Granite/math/simd.hpp` | 202 | 304 | 135 |  |
| `vendor/parallel-gs/Granite/math/simd_headers.hpp` | 3 | 0 | 0 | immintrin x1, xmmintrin x1, smmintrin x1 |
| `vendor/parallel-gs/Granite/util/logging.hpp` | 1 | 0 | 0 | __asm x1 |
| `vendor/parallel-gs/Granite/util/read_write_lock.hpp` | 3 | 2 | 0 | emmintrin x1 |
| `vendor/parallel-gs/Granite/util/timer.cpp` | 2 | 1 | 0 | emmintrin x1 |
| `output/champions-of-norrath-stable/_sce_dnas2_symbol10_0x124def8.cpp` | 0 | 0 | 2 | no gate-pattern hit (`__m128` types only) |
| `src/load_save.cpp` | 0 | 0 | 1 | no gate-pattern hit (`__m128` types only) |
| `vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel/Stubs/GS.cpp` | 0 | 0 | 2 | no gate-pattern hit (`__m128` types only) |
| `vendor/PS2Recomp/ps2xRuntime/src/lib/Kernel/Stubs/IPU.cpp` | 0 | 0 | 1 | no gate-pattern hit (`__m128` types only) |
| **total (297 rows: 293 gate files + 4 type-only)** | 3602 | 5055 | 1696 | |
