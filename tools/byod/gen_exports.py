#!/usr/bin/env python3
"""Write the .def that makes halogen-windows-host.exe export the runtime API for the game module.

Exports every global symbol libps2_runtime defines in the namespaces generated code calls into.
"""
import argparse
import re
import subprocess
import sys

# Itanium-mangled prefixes of PS2Runtime::, ps2_stubs:: and ps2_syscalls:: (const members too).
PREFIX = re.compile(r"^_ZN(K)?(10PS2Runtime|9ps2_stubs|12ps2_syscalls)")


def exports(nm, lib):
    out = subprocess.run([nm, "--defined-only", "--extern-only", lib], check=True,
                         capture_output=True, text=True).stdout
    syms = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) != 3 or not PREFIX.match(parts[2]):
            continue
        kind = parts[1].upper()
        syms[parts[2]] = kind not in ("T", "W")
    return syms


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--nm", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("libs", nargs="+")
    a = ap.parse_args()
    syms = {}
    for lib in a.libs:
        syms.update(exports(a.nm, lib))
    if not syms:
        sys.exit("gen_exports: no runtime symbols found")
    with open(a.out, "w", newline="\n") as f:
        f.write("EXPORTS\n")
        for name in sorted(syms):
            f.write(f"    {name}{' DATA' if syms[name] else ''}\n")
    print(f"gen_exports: {len(syms)} symbols -> {a.out}")


if __name__ == "__main__":
    main()
