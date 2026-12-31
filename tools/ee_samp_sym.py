#!/usr/bin/env python3
"""ee_samp_sym.py EXE HOST.LOG [N]: name the [eesamp] keys of a host log (item 35/39d).

EXE is the halogen binary the run used. Windows PE: x86_64-w64-mingw32-nm, keys are
RVAs relative to the 0x140000000 image base. Linux ELF (item 39d): plain nm, keys are
the nm VAs of the PIE (the sampler reports pc - load base). Keys with bit 63 set are
PCs outside the exe; they print as [module] from the log's module field. Lines are
aggregated by resolved name (percentages summed - the sampler dedups per sample per
key, so one function spanning several PCs can appear on several lines) and the top N
of each report kind are printed."""
import bisect
import os
import re
import subprocess
import sys

exe, log = sys.argv[1], sys.argv[2]
n = int(sys.argv[3]) if len(sys.argv) > 3 else 60

with open(exe, "rb") as f:
    elf = f.read(4) == b"\x7fELF"
nmtool = ["nm"] if elf else ["x86_64-w64-mingw32-nm"]
base = 0 if elf else 0x140000000
out = subprocess.run(nmtool + ["-C", "--defined-only", exe], capture_output=True, text=True).stdout
syms = []
for line in out.splitlines():
    parts = line.split(" ", 2)
    if len(parts) == 3 and parts[1] in "tTwW":
        syms.append((int(parts[0], 16) - base, parts[2]))
syms.sort()
addrs = [a for a, _ in syms]


modcache = {}


def modname(path, rva):
    """Name an RVA inside a shared object via its dynamic symbol table (readelf -sW).

    Size-aware: libc's dynsym is sparse, so a plain bisect attributes internal code to
    the wrong preceding symbol. A symbol with a known size only gets the name when the
    RVA falls inside it; everything else prints honestly as file+0xoffset."""
    if path not in modcache:
        table = []
        if path and path != "?" and os.path.exists(path):
            out = subprocess.run(["readelf", "-sW", path], capture_output=True, text=True).stdout
            for line in out.splitlines():
                p = line.split()
                if len(p) >= 8 and p[3] in ("FUNC", "IFUNC"):
                    try:
                        table.append((int(p[1], 16), int(p[2]), p[7].split("@")[0]))
                    except ValueError:
                        pass
            table.sort()
        modcache[path] = ([t[0] for t in table], table)
    adds, table = modcache[path]
    i = bisect.bisect_right(adds, rva) - 1
    if i >= 0:
        v, sz, nm = table[i]
        if sz == 0 or rva < v + sz:
            return nm
    return "%s+0x%x" % (os.path.basename(path.replace("\\", "/")), rva)


def name(key, mod):
    k = int(key, 16)
    if k >> 63:  # library pc, module-relative RVA + module path in the log line
        return "[%s]" % modname(mod if mod and mod != "?" else "", k & ((1 << 62) - 1)) \
            if mod and mod != "?" else "[?+0x%x]" % (k & ((1 << 62) - 1))
    if k >> 62:
        return "[vdso]"
    rva = k & ((1 << 62) - 1)
    i = bisect.bisect_right(addrs, rva) - 1
    return syms[i][1] if i >= 0 else "?%x" % rva


shown = {"self": 0, "incl": 0, "bself": 0, "bincl": 0, "bcaller": 0, "sself": 0, "sincl": 0}
agg = {k: {} for k in shown}  # kind -> resolved name -> summed pct
for line in open(log, errors="replace"):
    m = re.match(r"\[eesamp\] ([bs]?self|[bs]?incl|bcaller) ([0-9.]+)% ([0-9a-f]+) ?(.*)", line.strip())
    if not m:
        if line.startswith("[eesamp] samples") or line.startswith("[eesamp] slow"):
            print(line.strip())
        continue
    kind, pct, key, mod = m.groups()
    shown[kind] += 1
    agg[kind][name(key, mod)] = agg[kind].get(name(key, mod), 0.0) + float(pct)

for kind in ("self", "incl", "bself", "bincl", "bcaller", "sself", "sincl"):
    for nm, pct in sorted(agg[kind].items(), key=lambda kv: -kv[1])[:n]:
        print("%s %6.2f%% %s" % (kind, pct, nm[:150]))
