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
