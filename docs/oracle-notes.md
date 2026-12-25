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
