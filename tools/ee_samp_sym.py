#!/usr/bin/env python3
"""ee_samp_sym.py EXE HOST.LOG [N]: name the [eesamp] RVAs of a Windows host log (nm symbols)."""
import bisect
import re
import subprocess
import sys

exe, log = sys.argv[1], sys.argv[2]
n = int(sys.argv[3]) if len(sys.argv) > 3 else 60
out = subprocess.run(["x86_64-w64-mingw32-nm", "-C", "--defined-only", exe], capture_output=True, text=True).stdout
syms = []
for line in out.splitlines():
    parts = line.split(" ", 2)
    if len(parts) == 3 and parts[1] in "tTwW":
        syms.append((int(parts[0], 16) - 0x140000000, parts[2]))
syms.sort()
addrs = [a for a, _ in syms]


def name(key):
    k = int(key, 16)
    if k >> 63:
        return None
    rva = k & ((1 << 62) - 1)
    i = bisect.bisect_right(addrs, rva) - 1
    return syms[i][1] if i >= 0 else "?%x" % rva


shown = {"self": 0, "incl": 0, "bself": 0, "bincl": 0, "bcaller": 0, "sself": 0, "sincl": 0}
for line in open(log, errors="replace"):
    m = re.match(r"\[eesamp\] ([bs]?self|[bs]?incl|bcaller) ([0-9.]+)% ([0-9a-f]+) ?(.*)", line.strip())
    if not m:
        if line.startswith("[eesamp] samples") or line.startswith("[eesamp] slow"):
            print(line.strip())
        continue
    kind, pct, key, mod = m.groups()
    if shown[kind] >= n:
        continue
    shown[kind] += 1
    nm = name(key) or ("[%s]" % mod.split("\\")[-1])
    print("%s %6s%% %s" % (kind, pct, nm[:150]))
