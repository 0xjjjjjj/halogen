#!/usr/bin/env python3
"""hot_order.py EXE HOST.LOG [-o OUT] [--kind KIND] [--top N]: lld symbol-ordering file
from [eesamp] sampler reports (item 39e).

Reads the [eesamp] self/incl/bself/bincl/bcaller lines of a sampler log and emits one
MANGLED exe symbol name per line, hottest first, for use as the linker symbol
ordering file: llvm-mingw's ld.lld takes it as /order:@FILE behind -Wl, and needs
-ffunction-sections on the compiled code so each function is its own COMDAT section.
gcc IPA/LTO clone suffixes (.isra.N/.constprop.N/.part.N/.lto_priv.N) are stripped --
those clones do not exist in the clang-built PE, so their base function is ordered instead.
Only exe keys are emitted: bit62 ([vdso]) and bit63 (library) PCs are not orderable
and are skipped. Resolution mirrors tools/ee_samp_sym.py (ELF: plain nm, keys are PIE
RVAs; Windows PE: x86_64-w64-mingw32-nm against the 0x140000000 image base), but keeps
the mangled names lld matches. Percentages are summed per symbol because the sampler
dedups per sample, so one function spanning several PCs appears on several lines.

--kind picks which report section ranks the symbols (default incl: hottest inclusive;
bincl excludes blocked samples). Unresolved keys and library keys are counted and
reported on stderr, never emitted."""
import bisect
import re
import subprocess
import sys

exe, log = sys.argv[1], sys.argv[2]
out_path, kind, top = "-", "incl", 0
args = sys.argv[3:]
i = 0
while i < len(args):
    if args[i] == "-o" and i + 1 < len(args):
        out_path = args[i + 1]; i += 2
    elif args[i] == "--kind" and i + 1 < len(args):
        kind = args[i + 1]; i += 2
    elif args[i] == "--top" and i + 1 < len(args):
        top = int(args[i + 1]); i += 2
    else:
        sys.exit("hot_order.py: bad argument %r" % args[i])
if kind not in ("self", "incl", "bself", "bincl", "bcaller"):
    sys.exit("hot_order.py: --kind must be self/incl/bself/bincl/bcaller")

with open(exe, "rb") as f:
    elf = f.read(4) == b"\x7fELF"
nmtool = ["nm"] if elf else ["x86_64-w64-mingw32-nm"]
base = 0 if elf else 0x140000000
out = subprocess.run(nmtool + ["--defined-only", exe], capture_output=True, text=True).stdout
syms = []
for line in out.splitlines():
    parts = line.split(" ", 2)
    if len(parts) == 3 and parts[1] in "tTwW":
        syms.append((int(parts[0], 16) - base, parts[2]))
syms.sort()
addrs = [a for a, _ in syms]


def exe_name(rva):
    i = bisect.bisect_right(addrs, rva) - 1
    return syms[i][1] if i >= 0 else None


agg = {}   # mangled name -> summed pct
skipped_lib = skipped_unresolved = lines = 0
for line in open(log, errors="replace"):
    m = re.match(r"\[eesamp\] (b?self|b?incl|bcaller) ([0-9.]+)% ([0-9a-f]+)", line.strip())
    if not m:
        continue
    k, pct, key = m.group(1), float(m.group(2)), int(m.group(3), 16)
    if k != kind:
        continue
    lines += 1
    if key >> 62:  # [vdso] or library pc: not orderable
        skipped_lib += 1
        continue
    nm = exe_name(key)
    if nm is None:
        skipped_unresolved += 1
        continue
    nm = re.sub(r"\.(isra|constprop|part|lto_priv|cold)\.\d+$", "", nm)
    agg[nm] = agg.get(nm, 0.0) + pct

ranked = sorted(agg.items(), key=lambda kv: (-kv[1], kv[0]))
if top > 0:
    ranked = ranked[:top]

fh = sys.stdout if out_path == "-" else open(out_path, "w")
for nm, _ in ranked:
    fh.write(nm + "\n")
if fh is not sys.stdout:
    fh.close()
sys.stderr.write("hot_order: %d %s lines -> %d symbols (%d lib/vdso skipped, %d unresolved)%s\n"
                 % (lines, kind, len(ranked), skipped_lib, skipped_unresolved,
                    "" if top == 0 or len(agg) <= top else ", capped at --top"))
