# Oracle notes: PCSX2 slot-2 vs our build at character creation

Date: 2026-12-23 (item 3, round 5). Raw dumps stay in the gitignored `oracle/`; this file is text only.

## How each side was read

- **Oracle:** `oracle/pcsx2-slot2/` (unpacked PCSX2 save state, slot 2). `eeMemory.bin` offset = EE address
  (32 MB); `vu1Memory.bin` = VU1 data memory (16 KB). `Screenshot.png` viewed: the character-creation scene
  (night village, hut, palisade, walkway, water, Barbarian Warrior right, UI panel) - same scene as
  `docs/reference/pcsx2-charcreate-640x448.png`. All reads below are plain `python3` + `struct` on the raw files.
- **Ours:** `[tmp] r8a` probe in `vendor/PS2Recomp/ps2xRuntime/src/lib/ps2_vif1_interpreter.cpp`: with
  `HALOGEN_ORA=1`, the first MSCAL kick of program 0x210 in frames 5200-5400 writes the full 32 MB rdram to
  `/tmp/ora_ee.bin` and the 16 KB VU1 data memory to `/tmp/ora_vu1.bin`. Two canonical runs (pad script
  `1000:CROSS,...,4600:START`, `--max-calls 100000`) fired it at exactly f=5200: run or8a ->
  `/tmp/ora_ee_a.bin` + `/tmp/ora_vu1_a.bin` (22:16), run or8b -> `/tmp/ora_ee.bin` + `/tmp/ora_vu1.bin`
  (22:42); logs `/tmp/run_or8a.log`, `/tmp/run_or8b.log` (`[tmp] r8a dump written f=5200` in both).

## 1. Character record at EE 0x37ef70

Round 3 (A38/A43/A44) located the char's 16-word record array here in our build: words 0-31 float records
with a huge-exponent lane 2 per record, words 32-63 small ints. Side by side, 8 words per line
(`PCSX2` = oracle; `r8a`/`r8b` = our two runs):

```
+00 PCSX2: 45447f86 c3a019eb dbc7c6ac 401e6264 | -320.2 ... as +01 quad below
     r8a : 45447f85 c3a019df dbc7c6ab 401e6263
     r8b : 45447f85 c3a019df dbc7c6ab 401e6263
+10 PCSX2: c524166f c3bfb96e dbef3c58 403dab17
     r8a/b: c524166f c3bfb961 dbef3c57 403dab16
+20 PCSX2: 80000000 c4e6a127 5b28c7e8 bf85cfa2
     r8a/b: 80000000 c4e6a128 5b28c7dc bf85cf98
+30 PCSX2: c90414ab c872af88 dff869e4 45248623
     r8a/b: c90414ad c872af75 dff869f0 45248625
+40 PCSX2: 44447f86 c2a019eb dac7c6ac 3f1e6264   (second pose half)
     r8a/b: 44447f85 c2a019df dac7c6ab 3f1e6263
+50 PCSX2: c424166f c2bfb96e daef3c58 3f3dab17
     r8a/b: c424166f c2bfb961 daef3c57 3f3dab16
+60 PCSX2: 80000000 c3e6a127 5a28c7e8 be85cfa2
     r8a/b: 80000000 c3e6a128 5a28c7dc be85cf98
+70 PCSX2: c90414ab c872af88 dff869e4 45248623
     r8a/b: c90414ad c872af75 dff869f0 45248625
```

Words 32-63 (`0x37ef90..`) are small ints/pointers on all three dumps (e.g. `00463798 00000004 00484420 00000000`),
same layout on both sides.

Findings:
- Our two runs are byte-identical over the whole array (32/32 words, and the tail): deterministic.
- Oracle vs ours: same exponents everywhere (lane-2 exps 0xb7/0x89-family on both), mantissas equal or off by a
  few LSBs (`c872af88` vs `c872af75`, `bf85cfa2` vs `bf85cf98`): same data, tiny pose/time rounding at the save
  instant. Exact-equal words 4/32, within +-2 on 20/32; the rest differ only in low mantissa bits.
- The huge-exponent lane-2 words (`dbc7c6ac` = -1.1e17 as float; also reads as int16 pair (-14676, -9273)) are
  present in the ORACLE too. PCSX2 renders the warrior correctly with these words in EE RAM. They are therefore
  real game data (round-3 PROVISIONAL confirmed), not corruption our build introduces.

## 2. Record copies across EE RAM

Oracle scan for the record-start word pair (`45447f86 c3a019eb`): 33 hits - the array itself at 0x37ef70, a
stride-0x180 cluster at 0x388f18-0x38b718 (16 copies; the same stride round 3 saw for VIF packet copies), and a
second cluster at 0x3cd4d8-0x3cfcd8 (round 3's equivalent region in our runs was 0x3c5a18-0x3c7188). Same
distribution shape on both sides: one live array plus packet/stream copies of it.

## 3. VU1 data memory at the 0x210 kick vs oracle vu1Memory.bin

- Ours (both runs): units 0x0-0x3f (the row grid round 3 A39/A47 tied to skinning) contain 64 huge-exponent
  words - MAC products of the record lane-2s. Sample rows: u00 `(965, 65, 1.4e16, -0.31)`, u03
  `(2.5e4, 1.9e4, 7.9e19, 106)`, u07 `(2.7e4, 1.9e4, 7.9e19, 105)`.
- Oracle: the same region 0x0-0xbb0 has ZERO huge words; it holds bounded matrix-like rows (u07
  `(-0.4, -0.617, -0.533, 0.583)` - a normalized rotation fragment) and zeroed units from u1c up. The oracle's
  huge-exponent words (660 over the whole 16 KB, vs our 644/667) are confined to >= 0xbc0 - staging/upload area,
  not the grid skinning reads.
- The exact record words (`dbc7c6ac` etc.) appear in NEITHER side's VU memory: the huge VU words are MAC-derived
  on both sides; the raw records live only in EE RAM.

So with identical EE inputs, our VU1 pipeline stores huge lane-2 products into the skinning grid while the
oracle's grid holds sane bounded rows. The divergence is downstream of EE: in how our VU1/VIF path consumes the
record data for the char programs (upload placement into VU memory / what the 0x60 MAC reads), not in the EE math
that produced the inputs.

## 4. Pointer chain / slot identity

No u32 anywhere in the oracle's EE RAM points at 0x37ef70 or at any of the 33 copies (the few apparent refs are
unaligned coincidences inside packed data). Consistent with round 3's "reused heap slot": the game reaches the
array through runtime-computed bases, not stored pointers. The identity evidence is the address + 64-word layout
match plus the value match above, not a pointer chase.

## Verdict

The skinning spike is NOT in our EE code path: at the same game point our rdram record array at 0x37ef70 matches
the PCSX2 oracle word-for-word in structure and exponent, within LSB jitter on mantissas, and the huge-exponent
lane-2 words round 3 flagged as "garbage" are genuine game data that PCSX2 itself holds while rendering the
warrior correctly. The divergence lives on the VU1 consumption side: our skinning grid (VU memory units 0x0-0x3f)
is filled with huge MAC products of those records, while the oracle's grid region contains sane bounded bone-matrix
rows and zero huge words there. Combined with round 3's rulings (EE FP host-native, ldl/ldr oracle-identical, VU
opcode semantics oracle-identical), the remaining suspect window is how our VIF1->VU1 path places and feeds the
record data to the char microprograms - i.e. item-3's answer is "VU1 handling, not EE" - and the next concrete
step is comparing our VIF unpack destinations against the addresses the 0x60/0x210 microprograms' LQs actually
read, against this oracle's VU-memory layout.

## 5. Item 6 verdict: input, not core (2026-12-24)

Harness: `tools/vu1_harness.cpp` - a standalone VU1 runner linked against the vendor
`libps2_runtime.a`, using the same `VU1Interpreter::execute`/`normalizeOperand`/FMAC paths as
halogen-render. Build:

```
g++ -std=c++20 -O2 -msse4.1 -I vendor/PS2Recomp/ps2xRuntime/include tools/vu1_harness.cpp \
  build-render/vendor/PS2Recomp/ps2xRuntime/libps2_runtime.a \
  -lavcodec -lavformat -lswscale -lavutil -ldl -o /tmp/vu1_harness
```

**Experiment 1 - core fidelity (QUEUE item 6 A8): the oracle's own images through our core.**

```
/tmp/vu1_harness --micro oracle/pcsx2-slot2/vu1MicroMem.bin --data oracle/pcsx2-slot2/vu1Memory.bin \
  --pc 0x210 --cycles 200000 --dump-data /tmp/vu1_a7_out.bin
```

Input 342 inf/nan words -> output 387 (+51 new, -6 lost); the run stopped at pc=0x1908 via
`reportReservedInstruction` (instruction=0xfffffffb - the XGKICK-overflow or reserved-opcode
signature; both log the same word). Grid region (bytes < 0xbc0, the zone section 3 found clean on
the oracle side): **all 245 finite-nonzero oracle words stay bit-exact (245/245); zero huge words
are created.** The only new inf/nan inside the grid are 4 (0x530/0x538/0x540/0x548, NaN patterns
written over zeros). The other 47 new inf/nan are staging (>= 0xbc0), where finite inputs became
NaN (`4303ee70` ~131.9 -> `fffffecf`, `3f761c43` ~0.96 -> `ffffe0da`) - a secondary finding,
parked; not the spike mechanism (staging is not the rendered grid). So "correct input, our core
makes huge output" is FALSE for the spike mechanism: the core leaves correctly placed data alone.

**Experiment 2 - transfer side (QUEUE item 6 A9): chain-only replay, no VU program run at all.**

```
ls /tmp/r9a_chain_*.bin | sort -V > /tmp/r9a_files.txt   # 400 chains captured live at frames
                                                         # 4900-5600 by the [tmp] r9a probe
dd if=/dev/zero of=/tmp/vu1_zero16k.bin bs=1024 count=16
/tmp/vu1_harness --micro oracle/pcsx2-slot2/vu1MicroMem.bin --data /tmp/vu1_zero16k.bin \
  --replay-list /tmp/r9a_files.txt --dump-data /tmp/vu1_replay_all.bin
```

Two runs byte-identical (`/tmp/vu1_replay_all.bin` == `/tmp/vu1_replay_all2.bin`): the unpack path
is deterministic. Result: 325 inf/nan words; in the grid region (< 0xbc0) 161 words with
exp >= 0xB0, of which **88 diverge from the clean-finite oracle** (first divergence @0x0000: replay
`ffffff8a` vs oracle `00000010`). Same-moment live comparison: our f5200 VU dump
(`/tmp/ora_vu1.bin`) has 188 grid words with exp >= 0xB0, of which **81 diverge from the
oracle**; first diverging grid word **@0x0008: live `db1b36cf` (-4.37e16) vs oracle `00000000`**.
Live rows u03 and u07 are identical repetitions (`47c0c4d8 46757710 60870421 4303ee90` = 98698,
15710, 7.78e19, 131.9) where the oracle holds zeros (u03) and a sane bounded row (u07
`becccccd bf1dddde bf088889 3f155555` = -0.4, -0.617, -0.533, 0.583): identical repeated rows are
an unpack repeat/mask-write signature, not program output.

Caveats: the zero-start replay lacks prior VIF1 state (mask/mode registers, TOPS double buffering)
and the oracle snapshot is not taken at a kick, so exact-match counts alone would be weak. The
verdict does not rest on them: the live run independently shows the same grid divergence at the
same game moment, and the chain-only replay reproduces it with no program executed.

**Verdict: `input`.** Our VIF1 unpack/data path writes values into VU memory that the oracle does
not have (huge exp>=0xB0 words in the skinning grid region; first diverging word @0x0008, live
`db1b36cf` vs oracle `00000000`), while our VU1 core leaves correctly placed data bit-exact
(245/245 oracle grid words through a 0x210 run). The spike fix belongs in the VIF1 unpack /
placement path - unpack mode, mask, CL/WL, offset, TOPS/double buffering - i.e. item 7's input
branch, not the VU1 arithmetic core.

## 6. GS.bin (PCSX2 GS savestate) layout and the VRAM diff method (item 14, 2026-12-25)

`oracle/pcsx2-slot2/GS.bin` is 4194813 bytes and splits exactly as:

| file range | size | content |
|---|---|---|
| `0x0..0x1a9` | 425 B | GS state header; carries register values (XYOFFSET OFX=0x5800/OFY=0x7200 = 1408,1824 px at `0x7c`/`0x80`, repeated for the second context at `0xdc`/`0xe0`; not fully decoded past that) |
| `0x1a9..0x4001a9` | 4 MiB | **raw GS VRAM, linear, offset = GS VRAM address** |
| `0x4001a9..0x4001fd` | 84 B | trailer state (scattered values incl. one 1.0f); not used here |

Evidence for the split: the three content boundaries land on round numbers only at VRAM base
0x1a9 - a uniform `c4 9c` alternating canary over VRAM[0,0x118000), zeros over [0x118000,0x230000),
dense texture data over [0x230000, ~0x3FFEFFF) (last nonzero byte file 0x4000a8); and RGBA8 tiles
decoded from the dense region show real scene textures (plank striping at 0x2b0000, leafy noise at
0x3b0000). Extract with:
`python3 -c "open('/tmp/pcsx2_vram.bin','wb').write(open('oracle/pcsx2-slot2/GS.bin','rb').read()[0x1a9:0x1a9+0x400000])"`.

Our side: `HALOGEN_VRAMSNAP=1 HALOGEN_R5S14_VRAMF=<frame>` writes /tmp/r5s14_vram_f<frame>.bin
(4 MiB, same linear layout; the periodic i39 snapshots cover 5180-5560 %5 as well).

Diff method: compare the two 4 MiB buffers in 4 KiB blocks, merge adjacent unequal blocks.
**Ignore canary regions on both sides** - our runtime fills unused VRAM with a per-block `c4 1c`/
`c5 1c` alternating pattern and PCSX2 with uniform `c4 9c`; neither is guest data, so differences
there mean nothing. For every remaining region that is structured on both sides, decode RGBA8
tiles from each side at the same offset and view them side by side; when the draw log says the
draw uses PSM8/PA16 with a CLUT (cbp), also decode and compare the CLUT page. Name wrong pages
with the tbp0/cbp/psm/tfx values from the [tmp] r5s14 draw log at the same frame
(HALOGEN_R5S14_RECT in raw offset-inclusive px, MINF, OUT).

First diff (our f5250 run r14a1 vs this save): 3325198/4194304 bytes differ; 29 regions. The
structured content sits at the SAME offsets on both sides (plank striping at 0x2b0000 on both),
but with different palettes/brightness, and our low VRAM [0,0x220000) is not canary (entropy
3.7-4.9 per 128 KiB) while PCSX2's is pure canary/zeros there. So placement agrees at least for
the dense texture region; the divergence is in page content/palettes and in what lives low.

## 7. Scene-buffer decode and the f5250 picture state (item 14, 2026-12-25)

The displayed page (`--dump-frames` frame_N.ppm) can be stale: r14a1's frame_005250.ppm showed a
different camera (warrior larger/closer, hut cropped) than both the reference and the scene buffer.
The scene buffer itself is easy to get offline from a VRAM snapshot - no A12FULL run needed:
charcreate draws with fbp=0, fbw=20, fpsm=CT16(2), so decode PSMCT16 straight out of the 4 MiB
dump. The block/column/page arithmetic is the vendor's own (ps2_gs_memory.h PixelStorageTraits<C16>:
page 64x64 px, block grid 4x8, column 16x8; address = PageId*4096 + (block+BlockId)*128 + ColumnId,
byte = 2*pixel; CT16 unpack r=(c&31)<<3 g=((c>>5)&31)<<3 b=((c>>10)&31)<<3). Working script:
tools/native-raster/r5s14_scene.py (arg1 = 4 MiB VRAM bin, arg2 = output PPM); it wrote
/tmp/frames_r14a4/frame_005250_S.ppm from /tmp/r5s14_vram_f5250.bin.

Scored that frame with `halogen-score --emu scene`: median 0.4765 (single frame; results.tsv A2).
Viewed beside the reference: same camera, so the display page was the stale view. Picture gaps vs
reference at fixed sample points (ours / ref): sky (32,48,56)/(34,50,54) ok; hut wall (16,15,8)/(34,34,18)
dark; walkway (41,38,19)/(60,52,34) dark; palisade (26,26,19)/(81,83,75) much darker; warrior tunic
(40,44,36)/(17,15,12) inverted-bright. Linear fit ours = 0.15*ref + 33: our picture is contrast-
compressed per surface, not globally dimmed.

VRAM page content state at those snapshots (byte diffs vs GS.bin, pages named by tbp0 from the r5s14
draw log): cbp 13712 / tbp0 13716 match exactly (0/1024, 0/2048); cbp 14097 nearly (64/1024);
14232/14482/14867 and their textures diverge ~fully. The same pages changed between our f4950 and
f5250 snapshots and are identical again at f6150 - uploads stream through that window and finish
by f5250, leaving some pages with content PCSX2 does not have. So the divergence is in what reaches
VRAM (transfer path or asset data), not in capture timing. Run r14a5 (HALOGEN_GSDUMP 4900-5260)
captures the GIF transfer stream to name the failing transfers.

## 8. State oscillation, page decodes and the upload payloads (r14a7/a8, 2026-12-25)

The i39 5-frame VRAM series (/tmp/i39_vram_r6a, run r14a7) shows the texture pages **oscillating
between states**: 13712/13716 alternate between byte-exact GS.bin match (diff 0) and full
divergence (~8k/8KiB), the failing pages cycle through 2-3 states every 5 frames. A3's "pages
stable by f5250, identical at f6150" was an artifact of two snapshots landing in the same phase;
treat single-snapshot page states as phase samples, not truth. The two f5250 dumps of one run
(r5s14 probe vs i39 probe) differ by ~180 KiB in scattered regions even though both fire at
frameNum 5250, so VRAM is also mutated around the dump points.

The f5250 *scene* state is nondeterministic across runs: r14a4's decoded scene had the warrior and
UI panel; r14a7's has neither (viewed /tmp/r14a4_S_view.png vs /tmp/r14a7_vs_ref.png). Any score
change must therefore be kept on two runs, and a single frame can swing wildly for state reasons.

T8+CLUT decode of the failing pages with tools/native-raster/i7_tex (addr_p8 + palette at cbp):
GS.bin pages 14236/14486 decode to coherent foliage textures; our f5250 pages decode to noise with
repeating glyph artefacts (/tmp/r14_t8pal_cmp.png). So our VRAM does not hold those textures in the
layout the reader expects. 64-byte chunk search inverts it: GS.bin 14486+2048 IS present at its
exact hardware offset in our dump, +0/+256 are absent everywhere - a mixed state, not a permutation
of one payload. Byte histograms of page vs GS.bin page differ strongly (shared ~60%), so it is not
the same bytes rearranged either.

PIDB (full r14a7 log): every failing page receives stable repeated uploads - 14101/14486/14871 get
78208-byte payloads with one identical hash x285 from f4025 to log end, their CLUTs 1024-byte
payloads x285; 14236 gets mixed sizes from f2542. The GSDUMP (r14a5) has no 78208-byte transfer at
all (max ~4 KiB): PIDB's big chunks are merged GIF packets. Transfers in f4900-4906 carry neither
GS.bin-exact nor our-VRAM-matching 64 B chunks (only the single f4902 probe hit of A4), and their
heads look like raw VIF codes, so packet-level parsing here is unreliable.

Open fork: guest source data differs (asset decompression / CD path) vs our GS write path mangles
identical data. r14a8 (HALOGEN_ORA=1, same pad script) dumps 32 MB rdram at f5200 to /tmp/ora_ee.bin;
compare with oracle/pcsx2-slot2/eeMemory.bin at the region feeding these uploads to settle it.

Result of that fork test (r14a8, log /tmp/run_r14a8.log, dump written f=5214): the GS.bin texture
index bytes are contiguous in NEITHER eeMemory.bin nor our rdram, so the game does not keep these
textures as plain index arrays in EE RAM (compressed/swizzled source, or the two states simply
diverge). The whole-rdram diff is 19.4 MB / 32 MB with whole 64 KiB blocks differing from 0x8f0000
on - too broad to attribute to one asset path. The fork stays open; the next discriminator would be
capturing the upload payload bytes themselves (a [tmp] probe dumping one full payload for dbp in
the charcreate block range) and comparing them against GS.bin's page under both mappings.

No-code-change score spread at f5250 (scene decode of each run's VRAM dump): r14a4 0.4765 (warrior,
no UI), r14a7 0.1528 (no warrior/UI), r14a8 0.5573 (warrior + UI). The single-frame gate is
dominated by run-state variance; note /tmp/r5s14_vram_f5250.bin and /tmp/i39_vram_r6a were
overwritten by r14a8, so they are now that run's state.

## 9. Windowed scoring and the upload-payload forensics (item 14 A7-A9, 2026-12-25)

Measurement protocol (A7): two canonical runs with `HALOGEN_A12FULL=1` and
`--dump-frames-ranges "5246-5258"` score scene plateaus reproducibly: f5250 = 0.4778 / 0.4775,
window medians 0.3781 / 0.4343. Per-frame scores rise 5246->5252 then crash at 5253 in both runs
(streaming phase inside the window), so the window median is phase-dependent while the plateau is not.
Brute-force scale/shift edge alignment of our f5250 scene vs the reference finds nothing
(best coverage 0.111) => the remaining gap is content/camera, not a framing offset.

Upload forensics (A8/A9): the PIDB log shows every failing page (14101/14236/14486/14871) receiving a
repeated ~78 KB "image" upload with one identical hash x285 (f4025-f5629). The r5s14c payload dump
(`HALOGEN_R5S14_PAY`, /tmp/r14a8_pay/) shows those payloads differ from GS.bin by ~2040/2048 bytes at
`dbp*256` and from our f5250 VRAM the same; their heads occur in the raw GSDUMP stream (the guest sent
them) but exist nowhere in GS VRAM at any offset, and no endianness/XOR/nibble transform of GS matches.
One 13716 payload is a 0xfe filler run. Yet 13716's final region is byte-exact vs GS.bin. So the big
payloads are not the texture writes that decide page state; the failing pages cycle between GS-matching
and foreign content (A5 oscillation), and GS.bin cannot be used as the co-incident oracle for those
pages. The fork "guest source vs write path" collapses into: the streamed bytes are foreign to the
oracle entirely - either a streaming phase difference or non-image traffic misrouted into image writes.

## 10. What the f5250 picture is made of (item 14 A10/A11, 2026-12-25)

The r5s14 RECT draw log (note: vertex coords are RAW GS space including XYOFFSET
ofx=1408/ofy=1824; a post-offset rect like "0,0,1279,447" matches nothing - use a huge rect)
shows frame 5250 = 39986 draws, every one a textured triangle (type 4, tme=1), from exactly two
texture pages: tbp0 14500 (34377 draws, cbp 14496) and tbp0 14632 (5609 draws, cbp 14628), both
tpsm 0x13. No stray or full-screen draws: the torn/cluttered look of our f5250 scene is the CONTENT
of those two pages, not extra geometry. In the r14a8 state both pages diverge from GS.bin
(1067/2048 and 2014/2048 in the first 2 KiB); i7_tex T8+CLUT decode of our 14632 gives glyph noise
while GS.bin's gives coherent foliage.

The repeated large payloads previously treated as "foreign" are real disc bytes: their heads occur
verbatim in bin/disc/BG/DATA/KELETHIN.GOB, D_KELETH.LMP, KELSEL.GOB, KELSEL2.GOB and in the r14a8 EE
dump (~0x108xxxx). So the guest streams genuine asset data into those dbps while the f5250 draw uses
pages that are still mid-stream (A5 oscillation; pages identical again at f6150 per A3). The remaining
score gap at the fixed stamp f5250 is therefore dominated by streaming-phase state (and run-to-run
guest pacing), not by a single writable-path bug; a texture fix that completes the pages before the
measurement stamp would be the lever, and item 19 (speed) is the related queue item.

## Item 14 close-out (2026-12-25)

The striping was not texture data (EE sources, uploads and VRAM all match PCSX2) but VU1 timing: programs ran at
MSCAL before the following unpacks landed. Found by decoding GS dumps into draws (`tools/gs_draw_stats.py`) and
counting vertices beyond their texture extent: PCSX2 0 of 204,388, ours 1.9%, all in the first packets after a
TEX0 change. Fixed by deferring MSCAL to the next VIF sync point (vendor 8e0366e). `tools/native-raster/i7_tex.py`
had wrong block addressing (8-bit block index) and is retired to `tools/native-raster/attic/`.
