#!/usr/bin/env python3
"""Function-grind work list over the generated output (build, next, mark).

Rows are leaf-first, then loop-free, then by size; hardware-touching rows are skipped:hardware.
"""
import argparse
import csv
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUT = ROOT / "docs" / "grind" / "worklist.tsv"
DEFAULT_GEN = Path.home() / "git" / "halogen" / "output" / "champions-of-norrath-stable"
GAME_CODE_END = 0x2d0000
TRACE_HEADER_BYTES = 16
FIELDS = ["address", "symbol", "demangled", "lines", "callees", "loop", "hardware", "state", "reason"]

CALL_RE = re.compile(r"dispatchGuestBranch\(rdram, ctx, (0x[0-9A-Fa-f]+u|[^,]+), [^,]+, [^,]+, "
                     r"PS2Runtime::GuestBranchKind::(DirectCall|IndirectCall|DirectJump|IndirectJump)")
HW_RE = re.compile(r"ps2_stubs::|ps2_syscalls::|handleSyscall|vu0|VU0|vf\[|cop2|cop0|"
                   r"executeVU|Store(8|16|32|64|128)\(|Load(8|16|32|64|128)\(|"
                   r"0x1[02][0-9A-Fa-f]{6}u\b|eeWaitVSync|TODO_NAMED")
BUILTIN = {"i": "int", "f": "float", "c": "char", "s": "short", "l": "long", "v": "void",
           "b": "bool", "x": "long long", "d": "double", "e": "...", "w": "wchar_t", "r": "long double"}


def parse_name(s, i):
    """Parse <digits><name> or Q<n><names> at s[i]; return (qualified name, new index)."""
    if s[i] == "Q":
        if s[i + 1] == "_":
            j = s.index("_", i + 2)
            n, i = int(s[i + 2:j]), j + 1
        else:
            n, i = int(s[i + 1]), i + 2
        parts = []
        for _ in range(n):
            part, i = parse_name(s, i)
            parts.append(part)
        return "::".join(parts), i
    m = re.match(r"\d+", s[i:])
    n = int(m.group())
    i += len(m.group())
    return s[i:i + n], i + n


def parse_type(s, i, seen):
    prefix = ""
    while s[i] in "UCSV":
        prefix += {"U": "unsigned ", "C": "const ", "S": "signed ", "V": "volatile "}[s[i]]
        i += 1
    c = s[i]
    if c in "PR":
        t, i = parse_type(s, i + 1, seen)
        return prefix + t + ("*" if c == "P" else "&"), i
    if c in BUILTIN:
        return prefix + BUILTIN[c], i + 1
    if c.isdigit() or c == "Q":
        t, i = parse_name(s, i)
        return prefix + t, i
    if c == "A":
        j = s.index("_", i)
        t, i = parse_type(s, j + 1, seen)
        return t + "[" + s[i + 1:j] + "]", i
    raise ValueError(c)


def parse_params(s, i, out=None):
    out = [] if out is None else out
    while i < len(s):
        if s[i] == "T":
            out.append(out[int(s[i + 1])] if int(s[i + 1]) < len(out) else "?")
            i += 2
            continue
        if s[i] == "N":
            cnt, ref = int(s[i + 1]), int(s[i + 2])
            out.extend([out[ref] if ref < len(out) else "?"] * cnt)
            i += 3
            continue
        t, i = parse_type(s, i, out)
        out.append(t)
    return out


def demangle(sym):
    """Best-effort GCC 2.95 demangler; falls back to the raw symbol."""
    if sym.startswith("_$_"):
        sym = "__dt__" + sym[3:]
    elif re.match(r"^__[0-9Q]", sym):
        sym = "__ct" + sym
    m = re.match(r"^(.+?)__(?=[0-9QFC])(.*)$", sym)
    if not m:
        return sym
    name, rest = m.groups()
    try:
        cls, const = "", ""
        if rest.startswith("C") and (rest[1:2].isdigit() or rest[1:2] == "Q"):
            const, rest = " const", rest[1:]
        if rest.startswith("F"):
            i = 1
        else:
            cls, i = parse_name(rest, 0)
        # Back-references count the implicit this pointer of a method as parameter 0.
        params = parse_params(rest, i, ["this"] if cls else [])
        if cls:
            params = params[1:]
        if params == ["void"]:
            params = []
        if cls:
            short = cls.split("::")[-1]
            name = {"__ct": short, "__dt": "~" + short}.get(name, name)
            return f"{cls}::{name}({', '.join(params)}){const}"
        return f"{name}({', '.join(params)})"
    except (ValueError, IndexError, AttributeError):
        return sym


def is_game_code(row):
    """Named functions below the SDK/library range come first within each tier."""
    return int(row["address"], 16) < GAME_CODE_END and not row["symbol"].startswith("sub_")


def scan(gen_dir):
    rows = []
    for p in sorted(gen_dir.glob("*_0x*.cpp")):
        m = re.match(r"^(.*)_0x([0-9a-fA-F]+)\.cpp$", p.name)
        if not m:
            continue
        sym, addr = m.group(1), int(m.group(2), 16)
        text = p.read_text(errors="replace")
        sm = re.search(r"^// Function: (\S+)", text, re.M)
        if sm:
            sym = sm.group(1)
        calls = set()
        for target, kind in CALL_RE.findall(text):
            if kind.endswith("Call") or kind == "DirectJump":
                calls.add(target)
            elif kind == "IndirectJump" and "GPR_U32(ctx, 31)" not in target:
                calls.add("jr:" + target)
        body = re.sub(r"//[^\n]*", "", text.split("PS_LOG_ENTRY", 1)[-1])
        hw = bool(HW_RE.search(body))
        rows.append({
            "address": f"0x{addr:x}", "symbol": sym, "demangled": demangle(sym),
            "lines": str(text.count("\n")), "callees": str(len(calls)),
            "loop": "1" if "eeCheckpointDue" in text else "0", "hardware": "1" if hw else "0",
            "state": "skipped" if hw else "todo", "reason": "hardware" if hw else "",
        })
    rows.sort(key=lambda r: (r["hardware"] == "1", int(r["callees"]) > 0, r["loop"] == "1",
                             not is_game_code(r),
                             int(r["callees"]), int(r["lines"]), int(r["address"], 16)))
    return rows


def load(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def save(path, rows):
    tmp = str(path) + ".tmp"
    with open(tmp, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=FIELDS, delimiter="\t", lineterminator="\n")
        w.writeheader()
        w.writerows(rows)
    os.replace(tmp, path)


def cmd_build(args):
    rows = scan(Path(args.gen))
    if Path(args.out).exists():
        old = {r["address"]: r for r in load(args.out)}
        for r in rows:
            o = old.get(r["address"])
            if o and o["state"] != "todo" and o["reason"] != "hardware":
                r["state"], r["reason"] = o["state"], o["reason"]
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    save(args.out, rows)
    todo = sum(r["state"] == "todo" for r in rows)
    print(f"{len(rows)} functions, {todo} todo -> {args.out}")


def cmd_next(args):
    for r in load(args.out):
        if r["state"] == "todo" and (args.loops or r["loop"] == "0") and r["callees"] == "0":
            print("\t".join(r[k] for k in ("address", "symbol", "demangled", "lines")))
            return
    print("no todo leaf rows left", file=sys.stderr)
    sys.exit(1)


def cmd_batch(args):
    out = []
    for r in load(args.out):
        if len(out) >= args.count:
            break
        if r["state"] != "todo" or r["loop"] != "0" or r["callees"] != "0":
            continue
        if not (Path(args.traces) / (r["address"] + ".bin")).exists():
            out.append(r["address"])
    print(",".join(out))


def cmd_sweep(args):
    rows = load(args.out)
    n = 0
    for r in rows:
        p = Path(args.traces) / (r["address"] + ".bin")
        if r["state"] == "todo" and p.exists() and p.stat().st_size <= TRACE_HEADER_BYTES:
            r["state"], r["reason"] = "skipped", "not called in the det charcreate run"
            n += 1
    save(args.out, rows)
    print(f"{n} rows marked skipped (empty trace)")


def cmd_mark(args):
    rows = load(args.out)
    hit = [r for r in rows if r["address"] == args.address.lower()]
    if not hit:
        sys.exit(f"{args.address} not in {args.out}")
    if args.state == "skipped" and not args.reason:
        sys.exit("skipped needs a one-line reason")
    hit[0]["state"], hit[0]["reason"] = args.state, args.reason or ""
    save(args.out, rows)
    print(f"{args.address} -> {args.state} {args.reason or ''}".rstrip())


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", default=str(DEFAULT_OUT))
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build", help="(re)build the work list, keeping done/skipped states")
    b.add_argument("--gen", default=os.environ.get("HALOGEN_GEN_DIR", str(DEFAULT_GEN)))
    n = sub.add_parser("next", help="print the next todo leaf row")
    n.add_argument("--loops", action="store_true", help="also offer leaves that contain loops")
    t = sub.add_parser("batch", help="comma list of the next todo leaves that have no trace file")
    t.add_argument("count", type=int, nargs="?", default=100)
    t.add_argument("--traces", default=str(ROOT / "oracle" / "traces"))
    w = sub.add_parser("sweep", help="mark todo rows whose trace recorded no calls as skipped")
    w.add_argument("--traces", default=str(ROOT / "oracle" / "traces"))
    m = sub.add_parser("mark", help="set a row's state")
    m.add_argument("address")
    m.add_argument("state", choices=["todo", "done", "skipped"])
    m.add_argument("reason", nargs="?")
    args = ap.parse_args()
    {"build": cmd_build, "next": cmd_next, "batch": cmd_batch, "sweep": cmd_sweep, "mark": cmd_mark}[args.cmd](args)


if __name__ == "__main__":
    main()
