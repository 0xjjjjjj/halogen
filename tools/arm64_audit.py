#!/usr/bin/env python3
# Item 39a (round 6): x86-specific construct audit for an ARM64 port.
# Regenerates /tmp/arm64_audit_{files,intrinsics,asm,guards} from the four scoped trees.
"""Item 39a: x86-specific construct audit for an ARM64 port.

Scopes: vendor/PS2Recomp, src, hosts, output/champions-of-norrath-stable.
Skips any path component starting with 'build' and .git.
Gate patterns: _mm_  __asm  asm(  __cpuid  immintrin xmmintrin emmintrin tmmintrin smmintrin
Also records extras: plain `asm` keyword, __m128/__m128i types, _WIN32 / __x86_64__ guards.
"""
import os, re, sys, json
from collections import defaultdict

ROOT = "/home/j/git/halogen"
SCOPES = ["vendor/PS2Recomp", "src", "hosts", "output/champions-of-norrath-stable"]
EXTRA_SCOPES = []  # repo-wide residual computed separately

PATTERNS = {
    "_mm_":       re.compile(r"_mm_"),
    "__asm":      re.compile(r"__asm"),
    "asm(":       re.compile(r"asm\("),
    "__cpuid":    re.compile(r"__cpuid"),
    "immintrin":  re.compile(r"immintrin"),
    "xmmintrin":  re.compile(r"xmmintrin"),
    "emmintrin":  re.compile(r"emmintrin"),
    "tmmintrin":  re.compile(r"tmmintrin"),
    "smmintrin":  re.compile(r"smmintrin"),
}
EXTRA = {
    "asm(kw)":    re.compile(r"(?<![A-Za-z0-9_])asm\s*(\(|volatile|__)|(?<![A-Za-z0-9_])asm\s*$"),
    "__m128":     re.compile(r"__m128|i?\b"),  # placeholder replaced below
}
EXTRA["__m128"] = re.compile(r"__m128i?\b")
M128 = re.compile(r"__m128i?\b")
INTRINSIC = re.compile(r"_mm_[A-Za-z0-9_]+")
WIN32 = re.compile(r"_WIN32")
X86GUARD = re.compile(r"__x86_64__|__i386\b|_M_X64\b|_M_IX86\b|__386\b")

def walk(scope):
    base = os.path.join(ROOT, scope)
    for dirpath, dirnames, filenames in os.walk(base):
        dirnames[:] = [d for d in dirnames if not d.startswith("build") and d != ".git"]
        for fn in filenames:
            yield os.path.join(dirpath, fn)

def is_text(path):
    try:
        with open(path, "rb") as f:
            chunk = f.read(8192)
        return b"\0" not in chunk
    except OSError:
        return False

files = []          # rows
intrinsic_files = defaultdict(set)   # name -> set of relpaths
intrinsic_count = defaultdict(int)
asm_sites = []      # (relpath, lineno, captured strings)
guard_counts = {}   # relpath -> (win32, x86)

for scope in SCOPES:
    for path in walk(scope):
        rel = os.path.relpath(path, ROOT)
        if not is_text(path):
            continue
        try:
            with open(path, "r", encoding="utf-8", errors="replace") as f:
                lines = f.readlines()
        except OSError:
            continue
        hits = {k: 0 for k in PATTERNS}
        n_intrinsic = 0
        n_m128 = 0
        n_win32 = 0
        n_x86 = 0
        any_gate = False
        for i, line in enumerate(lines, 1):
            for k, pat in PATTERNS.items():
                c = len(pat.findall(line))
                if c:
                    hits[k] += c
                    any_gate = True
            for m in INTRINSIC.finditer(line):
                intrinsic_count[m.group(0)] += 1
                intrinsic_files[m.group(0)].add(rel)
                n_intrinsic += 1
            n_m128 += len(M128.findall(line))
            n_win32 += len(WIN32.findall(line))
            n_x86 += len(X86GUARD.findall(line))
            if "__asm" in line or re.search(r"(?<![A-Za-z0-9_])asm\s*\(", line) or re.search(r"(?<![A-Za-z0-9_])asm\s+volatile", line):
                # capture quoted strings from this line and up to 4 following lines
                window = "".join(lines[i-1:i+4])
                strs = re.findall(r'"((?:[^"\\]|\\.)*)"', window)
                asm_sites.append((rel, i, " ".join(strs)[:200]))
        if any_gate or n_intrinsic or n_m128:
            files.append((rel, hits, n_intrinsic, n_m128))
        if n_win32 or n_x86:
            guard_counts[rel] = (n_win32, n_x86)

# per-tree subtotals
tree_tot = defaultdict(lambda: defaultdict(int))
for rel, hits, ni, nm in files:
    tree = rel.split("/")[0] if not rel.startswith("vendor/") else "vendor"
    for k, v in hits.items():
        tree_tot[tree][k] += v
    tree_tot[tree]["_mm_occ"] += ni
    tree_tot[tree]["__m128"] += nm

with open("/tmp/arm64_audit_files.tsv", "w") as f:
    f.write("file\t" + "\t".join(PATTERNS) + "\t_mm_occurrences\t__m128_types\n")
    for rel, hits, ni, nm in sorted(files):
        f.write(rel + "\t" + "\t".join(str(hits[k]) for k in PATTERNS) + f"\t{ni}\t{nm}\n")

with open("/tmp/arm64_audit_intrinsics.txt", "w") as f:
    for name in sorted(intrinsic_count):
        fs = sorted(intrinsic_files[name])
        f.write(f"{name}\t{intrinsic_count[name]}\t{len(fs)}\t{','.join(fs[:6])}{'...' if len(fs)>6 else ''}\n")

with open("/tmp/arm64_audit_asm.txt", "w") as f:
    for rel, i, s in asm_sites:
        f.write(f"{rel}:{i}\t{s}\n")

with open("/tmp/arm64_audit_guards.tsv", "w") as f:
    f.write("file\t_WIN32\tx86_guard\n")
    for rel in sorted(guard_counts):
        w, x = guard_counts[rel]
        f.write(f"{rel}\t{w}\t{x}\n")

print("=== tree subtotals ===")
for tree in sorted(tree_tot):
    t = tree_tot[tree]
    print(tree, dict(t), "gate-line-total:", sum(v for k, v in t.items() if k in PATTERNS))
grand = defaultdict(int)
for t in tree_tot.values():
    for k, v in t.items():
        grand[k] += v
print("GRAND", dict(grand))
print("files with gate hits:", len(files))
print("unique intrinsics:", len(intrinsic_count))
print("asm sites:", len(asm_sites))
print("guard files:", len(guard_counts))
