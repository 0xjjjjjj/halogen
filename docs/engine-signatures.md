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
