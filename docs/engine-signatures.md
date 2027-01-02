# Engine signatures: VU1 program slots (item 31c, round 6)

Companion to the local `docs/engine-signatures.tsv` (derived game code, stays untracked).
This file carries names, addresses and the slot mapping only.

## Method

`[tmp] r6.31c` in vendor `ps2xRuntime/src/lib/vu/ps2_vu1_core.cpp` (`VU1Interpreter::execute`):
with `HALOGEN_VUDUMP=<prefix>` set, the first kick of each unique VU1 start PC writes the whole
16 KB live micro-code image to `<prefix>_pc<XXXX>.bin` (cap 64 PCs; off by default; det
charcreate byte-identical with it off - see results.tsv r6.31c). Runs: Kelethin `--load-save
s10:0`, cave `s04:1` (150 s each, HOSTCLOCK + GS_NORASTER), charcreate probe (canonical det
command + dump env; 23 dumps f=45..4621, no 0x3cd0/0x3ce0 kick there). Evidence: `build-render/runs/r6-31c/` (dumps, matcher output, run keylines);
matcher `/tmp/r6_vumatch.py`, analyses `/tmp/r6_vuanalyze.py`, `/tmp/r6_ccanalyze2.py`
(re-creatable; outputs saved beside the dumps).

## Verified layout of VU1 micro memory (byte-exact, stable across scenes and phases)

Pages 0-6 (`[0x000, 0x3800)`) = ovlytab family A rows 1-7 sources (`.vutext`), at the table's
`off` column offsets. The loader strips an 8-byte marker between consecutive source pages
(source stride 0x808, page stride 0x800), so the image is a contiguous copy of the `.vutext`
stream from 0x31b7a0 (row 1 src) minus markers. Marker format: `00 00 00 00 00 NN XX 4a`,
NN = page index (00 before row-1 src ... 07 before row-8 src), XX = 00 except marker 07 (XX = 4c).

Page 7 (`[0x3800, 0x4000)`) has three regions:
- `[0x000, 0x261)`: row 8 source (`vu_blob8_vuoff3800`, `.vutext` 0x31efd8); the match ends
  0x261 B in (0x31f239, 23 B before `.vutext` ends), not at the segment edge.
- `[0x261, 0x4d0)`: zero in every scene and phase observed.
- `[0x4d0, 0x800)`: the **tail block** - written at runtime, never an ovlytab blob. It starts
  zero, and charcreate keeps it zero throughout (23 dumps f=45..4621; 0x3cd0/0x3ce0 are never
  kicked there). In Kelethin/cave it first holds a shared boot block (kels f=440 / cave f=445:
  identical 816 B in both scenes, slots 0-1 zero, matches no ELF content), then - just-in-time,
  before the first 0x3cd0/0x3ce0 kick (cave: shared block at f=783, per-level block at f=784),
  not at level load - a per-level block copied verbatim (0x330 B) from `.data`: Kelethin vaddr
  0x333df0, orccave1 0x334120 (adjacent blocks). PCs 0x3cd0 and 0x3ce0 are entries into it;
  scene-specific (50 of 51 slots differ Kelethin vs cave, first differing slot at 0x3ce0).
  Write mechanism unknown (PARKING).

## Mapping: default `HALOGEN_NATIVE_VU` list -> blob

Default list (vendor `DlRec` ctor): 0x230,0x220,0x210,0x3ce0,0xf0,0x20,0x10,0x180,0x1d0,0x60,
0x160,0xc0,0xb8,0x1c0 (+ 0x3ff8 when `HALOGEN_ENGINE_DRAW=replace`).

| start PC(s) | blob / source | evidence |
|---|---|---|
| 0x10, 0x20, 0x60, 0xb8, 0xc0, 0xf0, 0x160, 0x180, 0x1d0, 0x210, 0x220, 0x230, 0x1c0 (water) | page 0 = `vu_blob1_vuoff0` (ovlytab row 1, `.vutext` 0x31b7a0) | byte-exact in Kelethin, cave, charcreate; pages 0-6 identical across all 76 dumps |
| 0x3ce0 (and 0x3cd0) | **no ovlytab blob**: per-level `.data` overlay block copied to page-7 tail (0x333df0 kels / 0x334120 cave) | contiguous 51/51 slots from one `.data` base each; appears just-in-time before the first kick (cave f783->f784) |
| 0x3ff8 | halogen engine-draw native (`enginedraw::emit`, `kNativePc`); replace mode only, never executed from game micro-code | src/native/engine_draw.cpp |

Other PCs kicked (not in the default list), all page 0 unless noted: 0x00, 0x70, 0x80, 0xa0,
0xb0, 0xd0, 0x110, 0x120, 0x170, 0x1a0, 0x1b0, 0x240, 0x250; 0x3cd0 (overlay).

Consequence: the 13 game-native programs below 0x800 are entry points into ONE page-0 program
image (row 1's source window), not separate blobs.

## Unresolved (PARKING)

- Row 0 (`vu_blob0`, `.vutext` 0x31b520 = +0x10, off 0, size 0x23): a page-0 variant whose first
  instruction differs (0x40000005 vs row 1's 0x4000004b); never present in VU1 memory. Rows 0/1
  and 9/16-style pairs share `off` values - if rows are applied in order, row 0 is overwritten.
- Family B (rows 9-16 + a dangling 18th row {0x11f21a0, 0x3800}, sources in `.srs`
  [0x1000000+)): never appears in VU1 micro memory in any scene/phase dumped (Kelethin,
  orccave1, charcreate; 76 images). Role unknown; not needed for finding (31b A3), relevant
  to naming.
- Tail-block writes (shared boot block, then just-in-time per-level `.data` copy) have an
  unknown mechanism; the shared block matches no ELF content. charcreate never writes the tail.
  (docs/PARKING.md)
- ovlytab third word ("size"; family deltas 0x22-0x29): not a copy length (pages always copy
  0x800 regardless), not a nonzero-instruction count (every full source block has 128 nonzero
  16-B slots). Unknown.
- `.DVP.overlay.*` sections (file metadata at 0x7fb58f+, ~0x800 each, names
  `<name>.<hash>.<n>.<idx>`, strings in `.DVP.ovlystrtab`): do not contain the page sources or
  the overlay blocks; relation to ovlytab rows unestablished. 9 sections per family vs 9 rows -
  suggestive, not proven.
- First-kick caveat: a PC first kicked before a level load dumps the pre-overlay image (page-7
  tail zero). Observed 0x3cd0/0x3ce0 dumps are all post-load; pages 0-6 do not change, so the
  mapping is unaffected.

# Guest data addresses in the profile (item 31f, round 6)

Superseded by item 56 (below): the profile format, the entry list and the inventory changed.

`tools/sigdb.py profile ELF` now writes guest DATA addresses next to the hook
addresses: for each one it decodes the instruction inside an anchor function
(also resolved by signature) that materialises the address in the target ELF.
Two forms:

- `gp`: a `$gp`-relative load/store; address = the target ELF's `_gp` symbol +
  the decoded sign-extended immediate.
- `abs`: `lui rt,hi` at the anchor offset with `addiu/addi/ori rt,lo` at +4;
  the pair is the absolute address (survives any re-layout, no `_gp` needed).

When generating from CoN itself every decoded value must equal the hard-coded
constant it replaces (built-in self-check; a failure marks the entry UNRESOLVED).
C++ reads them through `profile::addrOr(name, fallback)` (src/native/profile.cpp),
which keeps the constant when no profile is loaded or the entry is missing.

## Derived entries (profiles/SLUS_205.65.json)

| name | CoN address | anchor + offset | form | user |
|---|---|---|---|---|
| engineDisable30fps | 0x48441c | engineSetVideoMode+0x00 (lw) | gp | fps_mode.cpp |
| fullFrameMode | 0x4843e4 | engineFrameEnd+0x98 (lw) | gp | fps_mode.cpp |
| trippleBufferMode | 0x4843e0 | engineSetVideoMode+0x28 (sw) | gp | fps_mode.cpp |
| videoModeMirror | 0x484474 | engineSetVideoMode+0x20 (sw) | gp | fps_mode.cpp |
| switchToHalfCounter | 0x48446c | engineFrameEnd+0xb0 (sw) | gp | fps_mode.cpp |
| menuNm | 0x484ba0 | runFrontEnd+0x120 (lw) | gp | load_save.cpp |
| menu | 0x484ba4 | runFrontEnd+0x604 (lw) | gp | load_save.cpp |
| attemptLoadGame | 0x486af0 | runFrontEnd+0xe50 (sb) | gp | load_save.cpp |
| browserSlot | 0x486c48 | runBrowser+0x394 (lw) | gp | load_save.cpp |
| sortedDir | 0x7f7d40 | runBrowser+0x1740 (lui/addiu) | abs | load_save.cpp |
| frustumPlanes | 0x6eb9b0 | worldSetFrustum+0x88 (lui/addiu) | abs | draw_distance.cpp |
| _gp | 0x4879f0 | ELF symtab symbol | - | main_headless_stubs.cpp ($gp, SetupThread a0) |
| _end | 0x8ec91c | ELF symtab symbol | - | main_headless_stubs.cpp (SetupHeap a0) |

Anchors resolved by signature like hooks (12 words, unique in CoN): the nine
PROFILE_HOOKS plus `engineSetVideoMode` 0x1913a0 and `worldSetFrustum` 0x177810
(PROFILE_ANCHORS; resolution anchors only, installed by nothing). The water VU
slot 0x1c0 stays a constant (31b: 13 slots share one page-0 blob).

## Inventory of every remaining guest address constant in src/native/ and src/*.cpp

Superseded by item 56: every group below is now a profile entry, except the grind override
bodies, the generated files and the non-address constants (see "Out of scope" there).

Gate grep: `rg -o '0x[0-9a-fA-F]{6,7}' src/native/*.cpp src/load_save.cpp
src/main_gui.cpp src/main_headless*.cpp src/missing_stubs.cpp
src/native_raster.cpp src/platform_*.cpp src/raylib_stubs_headless.cpp`
(plus the two generated files below). Every hit falls in one of these groups:

- **profile.cpp kEntries/kDataEntries** - the fallback constants of the 23
  profile entries above; `profile::addrOr`/`addr` replace them at runtime.
- **fps_mode.cpp kSwitchTo30 0x484470** - kept: no code reference in CoN (no
  gp-relative -0x3580 access and no lui 0x43 materialisation anywhere in the
  executable segments; scan /tmp/r6_31f_refs2.txt). The HALOGEN_FPS_MODE hook
  only clears it; a foreign profile without a derivable address keeps this.
- **load_save.cpp kTitleMenu 0x4286e0** - kept: no code reference; the value
  occurs only as a data word (file offset 0x808678, a menu-definition table),
  so there is no instruction to decode. Title-menu detection compares against
  it after runFrontEnd's own reads of menuNm/menu (profiled).
- **main_headless_render.cpp kLevelNameAddr 0x34b660** - kept: the level-name
  string address is built by the game at runtime (no materialisation); halogen
  only reads it for a log line.
- **main_headless_render.cpp 0x486a5c/0x486a60/0x486a64** - kept: [tmp] debug
  probe reads of the vendor vblank gate semaphores; not part of any hook.
- **main_headless.cpp 0x17FA04** - kept: HALOGEN_DEBUG_MENU patch target, a
  halogen-invented write, not game data with a code reference.
- **main_headless_stubs.cpp boot constants** - kept: the whole `_start`
  emulation stub is CoN-specific by nature (it replicates one function's
  instruction sequence): `_args/_argv` 0x5192c0/0x5192c4, argv0 string 0x5192d0,
  root_func 0x100250, _InitSys 0x2dd8e8, main 0x2d0818, pc checkpoints
  0x1001ec/0x10023c, and the hardware scratchpad stack 0x1fc0000 + size
  0x40000 (PS2 constants, not game data). Only `_gp`/`_end` are profiled.
- **replace_range stub tables** (main_headless_stubs.cpp ~29 ranges,
  main_headless_render.cpp stub list) - CoN *code* addresses for PS2Recomp
  stubs; item 31 covers hooks, not the stub table. Out of scope, listed here.
- **cave_prof.cpp hook address table** (25 code addresses incl. 0x190a48,
  0x15faa0) - HALOGEN_CAVELOG instrumentation targets; counters only. The two
  that are profile entries resolve through the profile elsewhere.
- **engine_draw.cpp kRetWorldPolyset 0x17a5f4 / kRetWorldObject 0x179b14** -
  mid-function return addresses compared against `$ra` (31a: no signature of
  their own); code, kept.
- **main_gui.cpp 0x2d8270/0x2e9098** - `replaceFunction` stubs (sceSifCallRpc
  returns 0, lgAudInit gone) for the GUI front-end build; code addresses. The
  first is a profile entry name but the GUI never runs the game's EE loop.
- **native_iop.cpp 0x2d80a0/0x2d8270** - profiled hooks (sceSifBindRpc/
  sceSifCallRpc). 0x000163a5/0x80000701 are SIF service ids, not addresses.
- **Generated files** (`register_functions_gen.cpp`, `linker_stubs_gen.cpp`,
  `missing_stubs.cpp` - the last two marked auto-generated): tables of CoN code
  addresses written by the recompiler flow; never hand-edited, out of scope.
- **Non-address constants** (the large majority of hits): RAM/VRAM masks
  (0x1ffffff, 0xffffff, 0x7fffff...), float bit patterns and VU microcode
  immediates in vu_world.cpp, FNV/hash constants in engine_tex.cpp, ASCII tag
  words ("EDM1"/"EDF1"/"HUD1" 0x314d4445/0x31464445/0x31445548) in
  engine_draw.cpp/engine_2d.cpp, CRC tables in native_raster.cpp. Verified by
  reading each hit's context; none is a guest address.

Evidence: /tmp/r6_31f_refs.txt and /tmp/r6_31f_refs2.txt (reference scans),
`python3 tools/sigdb.py profile bin/disc/SLUS_205.65` (9/9 hooks, 11/11 data,
2/2 symbols, 2/2 anchors; self-check passes), results.tsv r6.31f.

# Fuzzy matching across engine forks (item 31g, round 6)

## Mask fix (2026-12-29)

`mask_word` claimed to mask `lui rt, imm` but tested the rs field for 0x1F; a
`lui` encoding has rs == 0, so **lui immediates were never masked** (and the
`addiu/addi/ori` low half of an address pair was never masked either). That is
harmless for same-ELF relayout checks - data addresses do not move there - but
every absolute-address materialisation leaked into cross-game signatures.
Fixed, plus `mask_window` masks the pair low half when it immediately follows
the lui writing the same register. The table was regenerated: uniqueness over
>16-instruction functions at 12 words moved 83.4% -> 81.7% (the old number was
measured with a mask that kept data). `scan --self` on the new table: 10603/
10603 unique rows match only their own address, 0 false claims; `selftest`
still 7/7; `profile bin/disc/SLUS_205.65` output byte-identical to before.

## The `fuzzy` command

    python3 tools/sigdb.py fuzzy TARGET.ELF [--con CON.ELF] [--table TSV]
                                            [--words 8] [--min-size 16] [--out F.tsv]

Stage 1: the full 12-word signature, unique hit (functions under --min-size are
skipped in both stages: an 8-byte stub's "signature" is two words and collides
everywhere - measured 5% precision below 16 bytes). Stage 2: a short window
(default 8 words) restricted to candidate *function entries* whose size is
within 25% of the CoN function, ranked by anchors that survive recompilation:
string literals the body materialises (lui/addiu pairs into printable data) and
call-graph neighbours already matched (direct j/jal edges). A match is kept
when one candidate remains or the top strictly beats the rest on anchors.
Precision is scored against the target's own symbol names: a match is correct
when the method name is equal and the class is equal or the VI*/Cl* prefix is
swapped with an equal remainder (`mangle_parts`/`counterpart`; loose scoring,
any VI*<->Cl* pair, reported alongside).

## Measurement on the Demon Stone prototype (bin/SLUS_208.04)

    matched 475: 405 exact-12, 28 anchor, 42 window-only
    precision (572 -> 475 scored after the size floor): strict 95.2%, loose 95.2%

Per subsystem the matches are Sony SDK/kernel 252, newlib libc 70, Other 69,
DMA/GIF 44, C++ Runtime 25 - stable vendor/runtime code. Engine and game
subsystems are ~0 (Engine VI* 3): the prototype's engine code shares **no
instruction sequence with CoN, not even a masked 4-word window** (checked for
drawAddToList, drawWaitFinished, engineFrameEnd, worldTransformFrustum), and
none of the nine hook names appears in its symtab. The earlier "3 hits" for
drawAddToList were an artifact: `profile` used to build signatures from the
*target's* code at the CoN addresses; it now reads them from --con (default
CoN) and reports 0/9 hooks on the prototype honestly. Consequence for item 32:
signature-based hook resolution needs a genuinely close fork (Return to Arms /
Justice League Heroes); instruction-level matching cannot cross to this
preview build's engine at all.

Attempt history and numbers: results.tsv rows r6.31g A1-A3; queue notes under
item 31g. Matches list of the kept configuration: regenerate with the command
above (--out /tmp/fuzzy_ds_final.tsv at measurement time).

# Every address by signature (item 56, M2, 2027-01-01)

The native layer no longer writes a guest address in code. Every hook, replacement, stub range,
return address, data word, struct size and offset it needs is a named entry in the registry
(`tools/sigreg.py` `NATIVE`, plus every live `HALOGEN_GAME_FUNC` override parsed from `src/game/`),
with its SLUS_205.65 value as the reference key. `tools/sigdb.py profile` derives a recipe for each
entry on CoN and writes `profiles/SLUS_205.65.json`; `src/native/profile.cpp` reads it (or the copy
CMake compiles in, `build*/generated/profile_embed.inc`, for hosts without `profiles/`), re-finds
every entry in the loaded ELF's executable segments and logs one line:

    [profile] .../profiles/SLUS_205.65.json: ok 1012/1012 (signature 776, call 154, derived 81,
      vu slot 1; hard-coded 0; 0 moved from cache; 37 ms)
    [profile] lookups: 79 entries used, 0 unresolved, 0 unknown, 0 hard-coded

Modules call `profile::addr("name")` at install time; 0 (unresolved) keeps that feature off. There
is no fallback constant any more. Grind overrides install through `profile::overrideAt(ref)`: only
when the signature resolves to the reference address and a 64-bit hash of the exact function body
matches (their bodies are CoN-exact code). `HALOGEN_PROFILE=<path>` picks a profile,
`HALOGEN_PROFILE=off` trusts the cached addresses without the scan.

## Recipes

| how | finds | used for |
|---|---|---|
| sig | a masked window of N words at the entry, unique in CoN (N = 8..128, shortest unique inside the function, else a window that runs past its end: `span`) | functions |
| call | the jal/j target at anchor+off, anchor a signed function | tiny or cloned functions (ctors, stubs, accessors) |
| raw | an unmasked window (3 grind clones with no other way) | last resort |
| rel | anchor + byte delta; `ret` also checks a jal/jalr at -8 | return addresses, range ends, labels |
| gp / abs / gpadd | the `$gp` load/store, the lui + low-half pair (register-tracked, any distance), or `addiu rX,$gp` + `lw k(rX)` at anchor+off | data |
| imm | the 16-bit immediate at anchor+off | struct sizes and offsets |
| slot | the VU1 entry PC; content-checked at run time by the native-VU fingerprints (`vu_world.cpp` kKnown) | water program |

Anchored recipes also carry a context hash (`c`, `cs`, `cn`): the masked code from the anchor
start through the decoded instruction(s) for range ends, a few words around the site otherwise. A
target whose code differs there is refused instead of decoded. `_gp` itself is decoded from
`_start`'s `lui/addiu` pair, so stripped ELFs (no symtab) resolve too.

Mask v2 (profile signatures only; `gensigs`/`scan`/`fuzzy` keep the 31g mask): j/jal targets,
lui immediates, `$gp`-relative immediates, and the immediate of any load/store/addiu/ori whose base
register holds a lui value earlier in the window are wildcards. Branch, stack and struct offsets
are kept. The C++ scan filters on a weak key (first 4 words, all immediates wildcarded) and then
compares the FNV-1a 64 hash of the masked window. Game-data rule: the profile holds names, offsets,
addresses and 64-bit hashes only, never code words (the same kind of digest as the native-VU
fingerprints); `engine-signatures.tsv` stays untracked.

Commands: `profile [ELF] [--con CON]` (a non-CoN ELF gets its resolved addresses written as the
cache), `check` (the gate: every entry exactly once at its reference address, the committed profile
current, and no registry address written as a literal in the native-layer sources), `robust`,
`inventory`. `selftest` (the regress `sigdb` row) now runs `check` too, so a stale profile after a
merge that adds or moves a grind override fails regress: run `python3 tools/sigdb.py profile`.

## Inventory (native layer; 151 entries, 126 of them constants in code before item 56)

| name | CoN address | kind | found now (recipe) | before | users |
|---|---|---|---|---|---|
| drawAddToList | 0x15eb80 | func | sig 8w | profile (31d-31f) | engine_draw |
| drawWaitFinished | 0x15faa0 | func | call engineFrameEnd+0x74 | profile (31d-31f) | engine_draw halogen_core render |
| runFrontEnd | 0x1c8098 | func | sig 8w | profile (31d-31f) | load_save |
| runBrowser | 0x253f40 | func | sig 8w | profile (31d-31f) | load_save |
| MC_LoadGameBrowser | 0x25ad38 | func | sig 8w | profile (31d-31f) | load_save |
| sceSifBindRpc | 0x2d80a0 | func | sig 8w | profile (31d-31f) | native_iop |
| sceSifCallRpc | 0x2d8270 | func | sig 8w | profile (31d-31f) | native_iop main_gui |
| engineFrameEnd | 0x190a48 | func | sig 8w | profile (31d-31f) | fps_mode cave_prof stubs |
| worldTransformFrustum | 0x177a48 | func | sig 8w | profile (31d-31f) | draw_distance |
| HUDRunFrame | 0x1c3bc0 | func | sig 10w | profile (31d-31f) | test_godmode |
| engineSetVideoMode | 0x1913a0 | func | sig 8w | constant | cave_prof (anchor) |
| worldSetFrustum | 0x177810 | func | sig 8w | constant | (anchor) |
| worldDrawWorld | 0x17ab38 | func | sig 8w | constant | draw_distance |
| drawWorldPolyset | 0x179b40 | func | sig 8w | constant | draw_distance tex_stream cave_prof |
| engineGetAIStepCount | 0x1913d8 | func | sig 8w | constant | fps_mode |
| texturePackDown | 0x172690 | func | sig 8w | constant | fps_mode |
| fontPrintu | 0x173958 | func | sig 8w | constant | fps_mode |
| subfontPrintu | 0x173408 | func | sig 8w | constant | fps_mode |
| engineGetField | 0x191300 | func | sig 4w | constant | fps_mode |
| frameStartPacket | 0x18fac0 | func | sig 8w | constant | fps_mode |
| smoothPatch | 0x178840 | func | sig 8w | constant | water |
| drawWaterPatch | 0x178ac0 | func | sig 8w | constant | water cave_prof |
| worldAllocateWaterPatches | 0x17da40 | func | sig 8w | constant | water |
| texCacheData | 0x1727e0 | func | sig 8w | constant | tex_stream |
| vqDecompress | 0x1712f8 | func | sig 8w | constant | tex_stream cave_prof |
| texProcessDecompress | 0x172838 | func | sig 8w | constant | tex_stream |
| SleepThread | 0x2d5000 | func | sig 4w | constant | tex_stream |
| putBlock | 0x16f5e8 | func | sig 8w | constant | tex_stream |
| sceSdRemote | 0x2e0478 | func | sig 8w | constant | native_sound |
| sceSdTransToIOP | 0x2e03d0 | func | sig 8w | constant | native_sound stubs |
| sceSifQueryMaxFreeMemSize | 0x2dc420 | func | sig 16w | constant | native_sound stubs |
| sceSifQueryTotalFreeMemSize | 0x2dc490 | func | sig 16w | constant | stubs (halogen-headless) |
| creatureDraw | 0x109808 | func | sig 8w | constant | render fplog |
| engineSyncVBlank | 0x191180 | func | sig 8w | constant | cave_prof |
| sceGsSyncPath | 0x2d1f38 | func | sig 8w | constant | cave_prof |
| doSuperSample | 0x18fe00 | func | sig 8w | constant | cave_prof |
| drawDistortionParticles | 0x181758 | func | sig 8w | constant | cave_prof |
| drawParticlesTask | 0x180018 | func | sig 10w span | constant | cave_prof |
| drawPS | 0x185c38 | func | sig 8w | constant | cave_prof |
| drawWorldDynamicLight | 0x17cb18 | func | sig 8w | constant | cave_prof |
| lightAdd | 0x13d230 | func | call @clone_116388+0x7b4 | constant | cave_prof |
| waveMakerRun | 0x151658 | func | sig 8w | constant | cave_prof |
| viPointLight | 0x10c3aa8 | func | sig 96w span | constant | cave_prof |
| viColorBufLock | 0x10c0728 | func | sig 8w | constant | cave_prof |
| engineCheckStack | 0x191310 | func | sig 8w | constant | stubs |
| listCheckAllIntegrity | 0x194158 | func | sig 8w | constant | stubs |
| lgAudInit | 0x2e9098 | func | sig 8w | constant | stubs main_gui |
| ReferThreadStatus | 0x2d4fe0 | func | sig 4w | constant | stubs |
| PreparePowerOff | 0x2cc230 | func | sig 8w | constant | stubs |
| UnpreparePowerOff | 0x2cc2c0 | func | sig 8w | constant | stubs |
| InitialiseIopDriver | 0x2e8898 | func | sig 8w | constant | stubs |
| lgKbMInit | 0x2e6ed0 | func | sig 8w | constant | stubs |
| sceCdReadDvdDualInfo | 0x2e3d90 | func | sig 8w | constant | stubs |
| _start | 0x100008 | func | sig 8w | constant | stubs boot |
| textureSmoothBorder | 0x16efd8 | func | sig 8w | constant | stubs (halogen-headless) |
| engineInit | 0x1902b0 | func | sig 8w | constant | stubs boot |
| main | 0x2d0818 | func | sig 8w | constant | stubs boot |
| textureClear | 0x170f88 | func | sig 8w | constant | stubs (halogen-headless) |
| objectClear | 0x140b68 | func | sig 8w | constant | stubs (halogen-headless) |
| _InitSys | 0x2dd8e8 | func | sig 10w | constant | stubs boot |
| __main | 0x2f9fa8 | func | sig 8w | constant | stubs boot (halogen-headless) |
| crt0Exit | 0x2ffb08 | func | sig 8w | constant | stubs boot |
| gameInit | 0x1ccf08 | func | sig 8w | constant | stubs boot (halogen-headless) |
| sceGsResetGraph | 0x2d16e8 | func | sig 8w | constant | stubs engineInit (halogen-headless) |
| sceGsSetDefDispEnv | 0x2d19a0 | func | sig 8w | constant | stubs engineInit (halogen-headless) |
| sceGsPutDispEnv | 0x2d1d18 | func | sig 8w | constant | stubs engineInit (halogen-headless) |
| initSif | 0x18e6a0 | func | sig 8w | constant | stubs engineInit (halogen-headless) |
| cdInit | 0x164e58 | func | sig 8w | constant | stubs engineInit (halogen-headless) |
| memInit | 0x1448e8 | func | sig 8w | constant | stubs engineInit (halogen-headless) |
| retWorldPolyset | 0x17a5f4 | ret | rel drawWorldPolyset+0xab4 | constant | engine_draw |
| retWorldObject | 0x179b14 | ret | rel @drawWorldObject_179248+0x8cc | constant | engine_draw |
| retModelDraw | 0x16b5dc | ret | rel @modelDraw_16ae78+0x764 | constant | engine_draw |
| retAttachment | 0x16c210 | ret | rel @modelDrawAttachment_16c060+0x1b0 | constant | engine_draw |
| retPolysetTexMiss | 0x179c48 | ret | rel drawWorldPolyset+0x108 | constant | tex_stream |
| retPutBlockUpload | 0x16f940 | ret | rel @texDecompressThread_16f8b8+0x88 | constant | tex_stream |
| gameBootGameInitRa | 0x2cf048 | code | rel @gameLoop_2cf048+0x0 | constant | stubs boot (halogen-headless) |
| fontPrintuEnd | 0x173c04 | code | rel fontPrintu+0x2ac | constant | fps_mode |
| subfontPrintuEnd | 0x173954 | code | rel subfontPrintu+0x54c | constant | fps_mode |
| engineGetFieldEnd | 0x19130c | code | rel engineGetField+0xc | constant | fps_mode |
| frameStartPacketEnd | 0x18fdfc | code | rel frameStartPacket+0x33c | constant | fps_mode |
| engineCheckStackEnd | 0x19136c | code | rel engineCheckStack+0x5c | constant | stubs |
| listCheckAllIntegrityEnd | 0x1942b8 | code | rel listCheckAllIntegrity+0x160 | constant | stubs |
| lgAudInitEnd | 0x2e9548 | code | rel lgAudInit+0x4b0 | constant | stubs |
| _startEnd | 0x100244 | code | rel _start+0x23c | constant | stubs |
| startAfterInitSys | 0x1001ec | code | rel _start+0x1e4 | constant | stubs boot |
| startAfterMain | 0x10023c | code | rel _start+0x234 | constant | stubs boot |
| mainAfterCtors | 0x2d085c | ret | rel main+0x44 | constant | stubs boot (halogen-headless) |
| mainAfterEngineInit | 0x2d0868 | ret | rel main+0x50 | constant | stubs boot (halogen-headless) |
| textureSmoothBorderEnd | 0x16f594 | code | rel textureSmoothBorder+0x5bc | constant | stubs (halogen-headless) |
| engineFrameEndEnd | 0x190ce8 | code | rel engineFrameEnd+0x2a0 | constant | stubs (halogen-headless) |
| engineInitEnd | 0x190a44 | code | rel engineInit+0x794 | constant | stubs (halogen-headless) |
| mainEnd | 0x2d0c8c | code | rel main+0x474 | constant | stubs (halogen-headless) |
| textureClearEnd | 0x171134 | code | rel textureClear+0x1ac | constant | stubs (halogen-headless) |
| objectClearEnd | 0x140e0c | code | rel objectClear+0x2a4 | constant | stubs (halogen-headless) |
| drawObjectsTaskLabel | 0x13fa64 | code | rel @drawObjectsTask_13f930+0x134 | constant | stubs (halogen-headless) |
| worldClipCubeLabel | 0x177ef8 | code | rel g_177ed0+0x28 | constant | stubs (halogen-headless) |
| debugMenuPatch | 0x17fa04 | code | rel @debugCheckForPauseMenuStart_17f800+0x204 | constant | main_headless HALOGEN_DEBUG_MENU |
| _gp | 0x4879f0 | data | abs _start+0x190 /+0x1a4 | profile (31d-31f) | stubs boot tex_stream |
| _end | 0x8ec91c | data | abs _start+0x1c8 /+0x1d0 | profile (31d-31f) | stubs boot |
| _args | 0x5192c0 | data | abs _start+0x19c /+0x1b0 | constant | stubs boot |
| _stack | 0x1fc0000 | data | abs _start+0x194 /+0x1a8 | constant | stubs boot |
| _stack_size | 0x40000 | data | abs _start+0x198 /+0x1ac | constant | stubs boot |
| rootFunc | 0x100250 | data | abs _start+0x1a0 /+0x1b4 | constant | stubs boot |
| engineInitArg | 0x483198 | data | gp main+0x44 | constant | stubs boot (halogen-headless) |
| engineDisable30fps | 0x48441c | data | gp engineSetVideoMode+0x0 | profile (31d-31f) | fps_mode |
| fullFrameMode | 0x4843e4 | data | gp engineFrameEnd+0x98 | profile (31d-31f) | fps_mode halogen_core cave_prof |
| trippleBufferMode | 0x4843e0 | data | gp doSuperSample+0x5c | profile (31d-31f) | fps_mode |
| videoModeMirror | 0x484474 | data | gp g_16dc60+0x0 | profile (31d-31f) | fps_mode tex_stream |
| switchToHalfCounter | 0x48446c | data | gp engineFrameEnd+0xb0 | profile (31d-31f) | fps_mode cave_prof |
| switchTo30Counter | 0x484470 | data | gp engineFrameEnd+0x20c | constant | fps_mode cave_prof |
| lastFrameVBlankCount | 0x486a38 | data | gp engineFrameEnd+0x274 | constant | fps_mode halogen_core cave_prof |
| vblankField | 0x48443c | data | gp engineInit+0x1cc | constant | fps_mode |
| vblankCount | 0x484438 | data | gp engineInit+0x1a4 | constant | cave_prof |
| player1Object | 0x40db70 | data | abs @amxSetBestActivePlayer_13c308+0x0 /+0x4 | constant | fps_mode |
| menuNm | 0x484ba0 | data | gp runFrontEnd+0x120 | profile (31d-31f) | load_save |
| menu | 0x484ba4 | data | gp runFrontEnd+0x2f0 | profile (31d-31f) | load_save |
| attemptLoadGame | 0x486af0 | data | gp runFrontEnd+0xe50 | profile (31d-31f) | load_save |
| browserSlot | 0x486c48 | data | gp runBrowser+0x1d0 | profile (31d-31f) | load_save |
| sortedDir | 0x7f7d40 | data | abs runBrowser+0x1740 /+0x1744 | profile (31d-31f) | load_save |
| slotInfoHeaders | 0x8d0c08 | data | abs runBrowser+0x3a8 /+0x3ac | constant | load_save |
| titleMenu | 0x4286e0 | data | abs runFrontEnd+0x3d0 /+0x3d8 | constant | load_save |
| frontEndRunning | 0x483f30 | data | gp runBrowser+0x0 | constant | load_save |
| gameLevelLoading | 0x484cd4 | data | gp @gameLoadWorld_1cbc48+0x48 | constant | load_save |
| coreLoadingScreenRunning | 0x4866cc | data | gp engineFrameEnd+0x0 | constant | load_save |
| levelName | 0x34b660 | data | abs runFrontEnd+0x294 /+0x2a0 | constant | load_save cave_prof render |
| frustumPlanes | 0x6eb9b0 | data | abs worldSetFrustum+0x88 /+0x8c | profile (31d-31f) | draw_distance |
| drawListCap | 0x484468 | data | gp g_15e140+0x20 | constant | draw_distance |
| drawListBase | 0x4844c4 | data | gp g_15e140+0x1c | constant | draw_distance |
| drawListCur | 0x4844c8 | data | gp g_15e140+0x8 | constant | draw_distance |
| player | 0x408600 | data | abs g_1a4a90+0x20 /+0x24 | symtab (39g) | test_godmode |
| texRingW | 0x486978 | data | gp textureClear+0x24 | constant | tex_stream |
| texRingR | 0x48697c | data | gp textureClear+0x0 | constant | tex_stream |
| texDrawFlag | 0x48412c | data | gp worldDrawWorld+0x440 | constant | tex_stream |
| texThreadId | 0x486968 | data | gp textureClear+0x160 | constant | tex_stream |
| cutsceneRunning | 0x484318 | data | gp g_1cb4e8+0x6c | constant | tex_stream |
| texPages | 0x6e5e80 | data | abs putBlock+0xc /+0x34 | constant | tex_stream |
| engineFrameCount | 0x4844a8 | data | gp g_2d0d98+0x0 | constant | tex_stream |
| waterScale | 0x48004c | data | gp smoothPatch+0xcc | constant | water |
| waterBufferCount | 0x484130 | data | gp worldAllocateWaterPatches+0x28 | constant | water |
| waterFrameCount | 0x4844a4 | data | gp creatureDraw+0x1e0 | constant | water |
| vblankSemaA | 0x486a5c | data | gp engineInit+0x12c | constant | render [tmp] r3x probe |
| vblankSemaB | 0x486a60 | data | gp engineInit+0x178 | constant | render [tmp] r3x probe |
| vblankGate | 0x486a64 | data | gp @vblankHandler_18e4a0+0x1c | constant | render [tmp] r3x probe |
| playerStride | 0x5db0 | imm | imm HUDRunFrame+0x104 | constant | test_godmode |
| playerCurHp | 0xac | imm | imm @givePlayerExperience_1bdf08+0xe8 | constant | test_godmode |
| playerMaxHp | 0xb0 | imm | imm @givePlayerExperience_1bdf08+0xfc | constant | test_godmode |
| playerCurMp | 0xc4 | imm | imm @givePlayerExperience_1bdf08+0x108 | constant | test_godmode |
| playerMaxMp | 0xc8 | imm | imm @givePlayerExperience_1bdf08+0x100 | constant | test_godmode |
| waterBufBytes | 0x12b0 | imm | imm worldAllocateWaterPatches+0x30 | constant | water |
| slotInfoSize | 0x70 | imm |  | constant | imm @generateSortedListAndInfoHeaders_256088+0x1dc load_save |
| vuWaterProgram | 0x1c0 | vu | slot | profile (31d-31f) | vendor native-VU list (water) |

Plus 783 grind overrides (`g_<addr>`; before: the constant in `HALOGEN_GAME_FUNC`): sig 486,
sig+span 142, call 152, raw 3, each with a body hash; and 78 anchors added automatically
(`@<symbol>_<addr>`, resolution only).

## Robustness (no second disc)

`python3 tools/sigdb.py robust bin/SLPS_251.39 bin/CORE_DEMO.ELF bin/SLUS_208.04` (1012 recipes:
934 registry entries + 78 anchors). Synthetic images are CoN's code rewritten the way a linker would
(jal/j targets and lui pairs fixed up, in every executable segment); each entry must land on its
moved address. "Exact-body gate" counts grind/native-replacement bodies that still hash equal.

| test | change | resolved to the right address | fails | exact-body gate |
|---|---|---|---|---|
| shift | code segment moved +0x1000 | 1010/1012 | 2 raw (grind clones) | 438/784 |
| datashift | data moved +0x10000, $gp with it | 1011/1012 | 1 raw | 492/784 |
| gpoff | every $gp offset -0x10, $gp +0x10 | 1012/1012 | 0 | 472/784 |
| relink | functions shuffled (seed 1) | 869/1012 | 141 sig+span, 2 raw | 415/784 |

Fragile (synthetic): the 141 `span` signatures (142 grind clones/tiny functions plus the cave_prof
hook drawParticlesTask, a 32-byte function whose only unique window runs into its neighbour) fail
under relink; the 3 `raw` grind entries fail under any move. The body gate is meant to refuse moved
code (absolute jal targets change), so grind overrides do not install on a relinked image.

Other local ELFs (no second disc; nothing downloaded). SLPS_251.39 is the Beta Build 8-20-03 boot
ELF (same bytes as the one inside that ISO), CORE_DEMO.ELF the US demo, SLUS_208.04 the Demon Stone
prototype (another engine fork). All three are stripped or differ in symbols, so `_gp` comes from
`_start`.

| ELF | resolved | native func | native data | native code/ret | grind (sig) | body gate | call-graph agree/disagree |
|---|---|---|---|---|---|---|---|
| beta 8-20-03 | 483/1012 | 33/68 | 15/46 | 8/28 | 390/783 | 93 | 76/0 |
| demo | 793/1012 | 51/68 | 28/46 | 16/28 | 636/783 | 141 | 165/1 |
| Demon Stone proto | 51/1012 | 8/68 (SDK only) | 0/46 | 0/28 | 39/783 | 17 | 18/0 |

What breaks across real builds: struct layouts and stack frames differ (player stride 0x5db0 in
CoN, 0x5da8 in the demo), so a window with a changed offset misses; a missed anchor takes its data,
return addresses and range ends with it (the load-save set hangs off runFrontEnd/runBrowser, which
miss in both builds). Context hashes refuse decodes where the surrounding code changed (e.g. demo
switchTo30Counter, lastFrameVBlankCount inside a changed engineFrameEnd). Short windows that are
unique in CoN can be ambiguous elsewhere (HUDRunFrame: 2 hits beta, 3 demo; refused). One false
positive: demo memFree (grind g_144558, 8-word window) resolves where its caller's jal does not
point; the body gate rejects it for install, but a native hook with the same weakness would not be.
Call-graph agreement (jal targets inside matched windows landing on matched callees) is the check
that caught it; doing that at load is an M3 item.

## Out of scope (left for M3)

- Grind override bodies (`src/game/*.cpp`): 7897 address literals inside CoN-exact rewrites
  (callees, data, loop pcs). They install only where the exact body verifies, so a foreign ELF
  skips them rather than running them wrong.
- Struct offsets inside native reimplementations: `water.cpp` smoothNative (body-hash gated like
  the grind), engine_draw record parsing, `vu_world.cpp` native VU programs (fingerprint gated).
- Generated files (`register_functions_gen.cpp`, `linker_stubs_gen.cpp`, `missing_stubs.cpp`,
  `src/game_module/forwarders.cpp`): recompiler output, per game by nature.
- Vendor runtime: the frame profiler name table and `[tmp]` probes in `ps2_runtime.cpp`/`ps2_runtime.h`
  /`ps2_vif1_interpreter.cpp`, and `game_overrides_champions_of_norrath.cpp` (heap layout). Env-gated
  instrumentation or CoN-specific by name; not native-layer hooks.
- Game identity strings: the boot argv `cdrom0:\SLUS_205.65;1` and the card file prefix
  `BASLUS-20565_slot` in load_save.cpp.

# Cross-build fuzzy layer (`sigdb.py xmatch`, item 39o, 2027-01-02)

The exact layer above resolves 485/1016 (beta 8-20-03) and 796/1016 (demo) because a struct or
stack offset that drifts by a few bytes breaks the whole window. `tools/sigdb.py xmatch ELF...`
adds a fuzzy layer on top of the same recipes (`sigreg.cross_match`), Linux-only and offline; the
CoN profile and the runtime loader stay exact.

How a candidate is found and judged:

- Candidates come from the target's weak-word index (op+rs+rt, immediates wildcarded) keyed by
  the 4-word windows of the CoN body that are rarest in CoN itself, so stripped ELFs need no
  symbol table. A body base is any alignment where such a window lands.
- Scoring compares the first min(size, 160) words: equal word +2; an immediate op with the same
  op/rs/rt whose immediates differ by <= 0x80 counts +1 (a re-derived stack/struct offset, e.g.
  the 0x5db0 -> 0x5da8 player stride); `lui` immediates are neutral (absolute addresses move per
  build); anything else is a structural mismatch. Anchors: a string the body materialises and
  that the candidate also materialises is +4 (cap 5); a jal to a callee already resolved in this
  build is +3 when it lands on that callee's resolution, and a mismatch when it lands anywhere
  else - from both directions (callees of the func and resolved recipe callers of it).
- Acceptance: strict-best candidate, zero call mismatches, structural mismatches within
  2 + window/20, score >= 16. Rounds repeat (max 8) so a newly resolved func becomes an anchor:
  anchored data/code/ret recipes re-decode from the enlarged anchor set, with the context-hash
  gate relaxed only when the anchor itself resolved fuzzily.
- Closing check: inside each resolved func's matched window, a jal to a resolved CoN callee must
  land on that callee's resolution; a disagreement refuses the match (status `wrong`). This is
  what catches the demo memFree false positive (g_279c60 at 0x2711e8: its word-7 jal points at
  0x2ea4d8 while memFree resolves to 0x141fd0, and scoring the CoN memFree body confirms
  0x141fd0 is the real one - score 102 vs 2).

Results (`sigdb.py xmatch bin/CORE_DEMO.ELF bin/SLPS_251.39`, deterministic across runs):

| ELF | exact layer | + fuzzy | total | wrong left |
|---|---|---|---|---|
| CoN (self) | 1016/1016 | 0 | 1016/1016 | 0 |
| demo CORE_DEMO.ELF | 795 | +30 | 825/1016 | 0 (1 caught: g_279c60) |
| beta SLPS_251.39 | 485 | +41 | 526/1016 | 0 |

Fuzzy picks are mostly grind overrides and the anchored entries their anchors unblock; the exact
layer's demo count drops by 1 because the caught false positive is refused instead of counted.
What is still refused: ~116 funcs per build with no candidate window at all (recompiled bodies),
~150 below the score floor, and the rest ambiguous or call-inconsistent. Demon Stone (a different
engine fork) stays out of scope here; `sigdb.py fuzzy` remains that tool.
