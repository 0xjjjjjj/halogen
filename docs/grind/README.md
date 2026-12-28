# Function grind

Turn generated functions (`output/champions-of-norrath-stable/*.cpp`, never edited) into readable C++
in `src/game/<module>.cpp`, one function at a time, each one checked automatically.

How it fits together:

- **Overrides.** A function in `src/game/*.cpp` registers with
  `HALOGEN_GAME_FUNC(0xADDRESS, name, Abi)` and replaces the generated function at that address in the
  runtime's function table at startup. `HALOGEN_GENERATED_ONLY=1` turns every override off.
- **Trace recorder.** `HALOGEN_TRACE_FUNCS=0xA,0xB` (and `HALOGEN_TRACE_N`, default 32) records calls
  of the generated functions at those addresses into `oracle/traces/0xADDRESS.bin`: registers before
  and after, cycles charged, and every 4 KB page of guest RAM the call touched (before and after).
- **Replay test.** `build-render/halogen-grind-replay` re-runs each recorded call on the generated
  function (harness self-check) and on the override, and compares memory writes, `$pc`, callee-saved
  registers (`$s0-$s7 $gp $sp $fp $ra`, `$f20-$f31`), the return value for the declared `Abi`, and
  the EE cycles charged.
- **Det check.** `tools/grind_det_check.sh` runs the deterministic character-creation run twice in
  parallel from the same binary (overrides on, `HALOGEN_GENERATED_ONLY=1`) and compares the hashes of
  every dumped frame. Default windows: 1500-1510, 1600-1700 (the f1673 blind spot), sparse
  probes every 300 vblanks up to 4550, and 4800-4850; override with `GRIND_DET_RANGES`.
- **Work list.** `docs/grind/worklist.tsv`, built by `tools/grind_worklist.py`.

## Rules for a rewrite

- Order: leaves without loops, then leaves with loops (`next --loops`, det check every 5), then
  non-leaf rows whose callees are all done. See QUEUE item 13b for the current scope.
- Charge exactly the generated constant: copy `runtime->eeCharge(Nu)` from the generated file as
  `g.charge(N)`, first thing in the function. The replay test fails on any other number.
- Go through `Guest` (`include/halogen_grind.h`) for all guest memory: `g.ld32/ld16/lds16/ld8/lds8/ldf`
  and `g.st32/st16/st8/stf`. Never index `rdram` yourself.
- Float maths: use the same `FPU_ADD_S/FPU_SUB_S/FPU_MUL_S/FPU_DIV_S/FPU_CVT_S_W/FPU_C_OLT_S` macros
  the generated code uses (they model the EE's float rounding), in the same order. Plain `a * b` can
  differ in the last bit.
- `$gp` is 0x4879f0. Turn `$gp`-relative and `lui/addiu` addresses into named `constexpr` addresses;
  `nm bin/disc/SLUS_205.65 | sort` gives the global's name. Name struct fields as `constexpr` offsets.
- Return with `g.ret()` (void), `g.ret(value)` (int, sign-extended like `lw`), or `g.retf(value)`.
  Pick the `Abi` from the demangled signature: `Void`, `Int` (ints, pointers, bools), `Int64`, `Float`.
  `g.ret()` only sets `$pc`; C++ execution continues, so every non-terminal `g.ret` needs a `return;`
  right after it (amxGetString 0x138900 fell through into the next loop and wrote extra bytes).
- Branch delay slots: plain `beq/bne/beqz/bnez/bc1f/b` run their delay instruction on BOTH paths;
  `beql/bnel` run it ONLY when the branch is taken. A `jr $ra` delay slot always runs and often carries
  the real return value (getWeight's `add.s $f0,$f0,$f2`); read it in the disassembly, not the C listing.
- One-line comments under 100 characters. No bare `except` in Python.

## The loop (per function)

All commands run from the repo root (`~/git/halogen`) unless they `cd`.

1. **Pick.** `python3 tools/grind_worklist.py next` prints `address symbol demangled lines`.
2. **Trace.** If `oracle/traces/<address>.bin` does not exist, record traces for a batch of 100 at
   once (one run covers them all, about 25 minutes; run it in the foreground and poll it):
   ```
   tools/grind_trace.sh $(python3 tools/grind_worklist.py batch 100)
   python3 tools/grind_worklist.py sweep
   ```
   `sweep` marks rows whose trace recorded no call as skipped ("not called in the det charcreate
   run"). Then go back to step 1.
3. **Read** the generated file: `ls output/champions-of-norrath-stable/*_<address>.cpp`. The
   `// 0x...:` comments are the MIPS instructions; the C++ under them is what to match.
4. **Write** the function in `src/game/<module>.cpp` (module = the symbol's subsystem: `tex*` in
   `texture.cpp`, `mat*` in `matrix.cpp`, `engine*`/`world*` in `engine.cpp`, `cd*` in `cd.cpp`, new
   modules get a new file). Follow `src/game/texture.cpp` as the model: a `// signature` comment, a
   `Guest g{rdram, ctx, runtime};`, `g.charge(N)`, named constants, then
   `HALOGEN_GAME_FUNC(<address>, <name>, <Abi>);` at the bottom.
5. **Replay.**
   ```
   make -C build-render -j8 halogen-grind-replay
   build-render/halogen-grind-replay oracle/traces/<address>.bin
   ```
   It must print `PASS`. On `FAIL` it prints the first difference (call number, a0, the address or
   register, got and want). A `HARNESS:` line means the trace itself is bad: re-record, do not edit
   the override to match it.
6. **Mark** `python3 tools/grind_worklist.py mark <address> done "replay PASS"` and commit the
   `src/game` file together with `docs/grind/worklist.tsv`:
   `git commit -m "grind: <demangled name>" src/game/<module>.cpp docs/grind/worklist.tsv`.
7. **Failures.** After 3 failed tries on one function: delete its override, then
   `python3 tools/grind_worklist.py mark <address> skipped "<one-line reason>"`, commit, next.

**Every 10 functions (and before stopping):**
```
build-render/halogen-grind-replay --all oracle/traces
tools/grind_det_check.sh grind-<count>
```
`--all` must end `ALL: n/n overrides pass`. The det check (about 25 minutes, foreground) must print
`DET CHECK PASS`. If it fails, find the culprit by bisection: comment out half of the new
`HALOGEN_GAME_FUNC` lines, rebuild, rerun; the guilty function gets `skipped "det check mismatch"`.
Then update the `reason` of the batch's rows to `replay PASS, det PASS`.

## Limits of the checks

- Scratchpad (0x70000000) reads are not recorded; calls that write the scratchpad are flagged and
  skipped by the replay. A function whose traces are all flagged gets skipped `"scratchpad"`.
- Memory below the entry `$sp` (the generated code's spill area) is not compared.
- The replay only covers recorded inputs. The det check is the end-to-end guard.
- `tools/grind_worklist.py build` rescans the generated output and keeps done/skipped states.
