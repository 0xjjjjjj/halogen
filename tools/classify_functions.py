#!/usr/bin/env python3
"""Classify every FUNC symbol in the CoN ELF into a subsystem.

Improves on map_engine.py in three ways:
  1. Counts only STT_FUNC symbols (labels, VU labels and gcc2_compiled.
     markers are not functions).
  2. Recognises third-party libraries linked into the game (OpenSSL, MPI,
     libxml2, zlib, newlib, Sony SDK, the online/DNAS stack).
  3. Uses link order: every object file compiled by gcc starts with a
     `gcc2_compiled.` marker, so functions between two markers come from one
     translation unit (TU). An unclassified function inherits the majority
     subsystem of its TU.

Usage:
    readelf -sW bin/disc/SLUS_205.65 > /tmp/syms.txt
    python3 tools/classify_functions.py --input /tmp/syms.txt [--json out.json]
"""

import argparse
import json
import re
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from map_engine import classify_subsystem, demangle_old_style, parse_readelf_line  # noqa: E402

CODE_SECTIONS = {"1": ".text", "19": ".srs"}

# Checked before the engine/game rules. Order matters.
LIBRARY_RULES = [
    ("Lib: OpenSSL/crypto", r"^(X509|BN_|bn_|EVP_|ERR_|ASN1_|asn1_|d2i_|i2d_|RSA_|DSA_|DH_|SSL|ssl|PEM_|BIO_"
                            r"|OBJ_|CRYPTO_|RAND_|SHA|sha1?_|MD5|md5_|HMAC|OPENSSL|sk_|lh_|CONF_|EC_|DES_|des_"
                            r"|AES_|RC4|BUF_|PKCS|X509V3|v2i_|i2v_|i2s_|s2i_|int_|ssleay|SSLeay)"),
    ("Lib: RSA BSAFE crypto", r"^(B_|ALG_|_?A_[A-Z]|U_[A-Z]|CMP_|AH[A-Z]|pk_|RC[245]_|ALGAE_|T_mem|T_str)"),
    ("Lib: MPI bignum", r"^(s_)?mp_"),
    ("C++ Stdlib", r"(_Rb_tree|basic_string|__default_alloc|string_char_traits|^__?(uninitialized|copy|fill)_)"),
    ("Lib: libxml2", r"^(_?_?xml|html|UTF(8|16)|isolat1|nanohttp|nanoftp|xpath|htmlParse)"),
    ("Lib: zlib", r"^(gz|deflate|inflate|adler32|crc32|zcalloc|zcfree|_tr_|compress2?$|uncompress$|zlib)"),
    ("Online: DNAS/realm/network", r"(^drdp_|^connection_|^segment_|RealmService|GenericAPI|^BER|^ASN_|^R_[a-z]"
                                   r"|^AIT_|crypto_sslc|^sock|^net[A-Z_]|^dnas|^http|Encryptor|MGInst|MGGlobals"
                                   r"|^endpoint_|^message_|^vtree_|^vset_|^uns64_range|^SIO_|^Gsm_|VIDnas)"),
    ("Sony SDK / kernel", r"^(_?sce|_?Sif|sif[A-Z]|i?(Create|Delete|Start|Exit|Terminate|Suspend|Resume|Change|Refer"
                          r"|Rotate|Release|Wakeup|Cancel|Signal|Wait|Poll|Sleep|iWakeup)(Thread|Sema|EventFlag|Alarm)"
                          r"|Flush|SetGsCrt|GsPut|GsGet|AddDmac|RemoveDmac|AddIntc|RemoveIntc|Enable(Dmac|Intc)"
                          r"|Disable(Dmac|Intc)|_?InitSys|SetupThread|SetupHeap|EndOfHeap|GetThreadId|SetAlarm"
                          r"|ReferSemaStatus|InitialiseIopDriver|Exit$|LoadExecPS2|ResetEE|SetMemoryMode|_ResetEE"
                          r"|GetOsdConfigParam|SetOsdConfigParam|Deci2|kprintf|supplement|TlbHandler)"),
    ("Lib: newlib libc", r"^(_\w+_r$|mem(cpy|set|cmp|move|chr)$|str\w*$|v?s?n?printf$|v?f?printf$|v?s?scanf$"
                         r"|malloc$|calloc$|realloc$|free$|atoi$|atol$|atof$|strto\w+$|qsort$|bsearch$|rand$|srand$"
                         r"|abs$|labs$|f(open|close|read|write|seek|tell|flush|puts|gets|getc|putc)$|puts$|putchar$"
                         r"|getchar$|time$|localtime$|gmtime$|mktime$|abort$|exit$|atexit$|isatty$|_?sbrk$"
                         r"|__s\w+|__sf\w+|_fwalk|__swsetup|__smakebuf|__srefill|setjmp$|longjmp$|toupper$"
                         r"|tolower$|is(alpha|digit|space|upper|lower|alnum|xdigit|print|punct)$|ldexp$|frexp$"
                         r"|modf$|floor$|ceil$|fabs$|sqrt$|sinf?$|cosf?$|tanf?$|atan2?f?$|asinf?$|acosf?$"
                         r"|expf?$|logf?$|powf?$|fmodf?$|htons$|htonl$|ntohs$|ntohl$)"),
]
LIBRARY_RES = [(name, re.compile(rx)) for name, rx in LIBRARY_RULES]

# Labels that a TU may lend to its unclassified neighbours.
GENERIC = {"Other", "C++ Runtime", "C++ Stdlib", "Math"}


def bucket(sub: str) -> str:
    """Collapse 'Engine (VIFoo)' into one row so the table stays readable."""
    return "Engine: other VI* classes" if sub.startswith("Engine (") else sub


VI_ANYWHERE = re.compile(r"(^_?VI[A-Z_]|__(C?t|Q\d|C)?\d+VI[A-Z]|t\d+VI[A-Z])")


def classify(name: str) -> str:
    for label, rx in LIBRARY_RES:
        if rx.search(name):
            return label
    cls, method = demangle_old_style(name)
    sub = bucket(classify_subsystem(cls, method, name))
    if sub == "Other" and VI_ANYWHERE.search(name):
        return "Engine: other VI* classes"
    return sub


def classify_by_shape(name: str) -> str:
    """Last resort for names no rule or TU vote placed: use the mangling shape."""
    cls, _method = demangle_old_style(name)
    if cls:
        return "Game: other C++ classes"
    if "__F" in name or "__H" in name:
        return "Game/engine: C++ free functions"
    return "Other"


def load(path: str):
    funcs, markers = [], []
    with open(path, encoding="utf-8", errors="replace") as fh:
        for line in fh:
            sym = parse_readelf_line(line)
            if sym is None or sym["section"] not in CODE_SECTIONS:
                continue
            if sym["type"] == "FUNC":
                funcs.append(sym)
            elif sym["name"] == "gcc2_compiled.":
                markers.append(sym)
    return funcs, markers


def assign_tus(funcs, markers):
    """Return {func index: tu id}, where a TU is the span after a marker."""
    events = sorted([(m["section"], m["addr"], 0, -1) for m in markers]
                    + [(f["section"], f["addr"], 1, i) for i, f in enumerate(funcs)])
    tu_of, tu, last_section = {}, 0, None
    for section, _addr, kind, idx in events:
        if section != last_section:
            tu += 1
            last_section = section
        if kind == 0:
            tu += 1
        else:
            tu_of[idx] = tu
    return tu_of


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--input", required=True, help="readelf -sW output")
    ap.add_argument("--json", help="write per-function results here")
    ap.add_argument("--samples", type=int, default=40, help="unresolved names to print")
    args = ap.parse_args()

    funcs, markers = load(args.input)
    tu_of = assign_tus(funcs, markers)
    explicit = [classify(f["name"]) for f in funcs]

    members = defaultdict(list)
    for i, tu in tu_of.items():
        members[tu].append(i)

    final, how = list(explicit), ["name"] * len(funcs)
    for idxs in members.values():
        votes = Counter(explicit[i] for i in idxs if explicit[i] not in GENERIC)
        if not votes:
            continue
        label, n = votes.most_common(1)[0]
        if n * 2 < sum(votes.values()):
            continue
        for i in idxs:
            if explicit[i] == "Other":
                final[i], how[i] = label, "tu"

    for i, f in enumerate(funcs):
        if final[i] == "Other":
            final[i] = classify_by_shape(f["name"])
            if final[i] != "Other":
                how[i] = "shape"

    rows = defaultdict(lambda: [0, 0, 0, 0])
    for i, f in enumerate(funcs):
        r = rows[final[i]]
        r[{"name": 0, "tu": 1, "shape": 2}[how[i]]] += 1
        r[3] += f["size"]
    total = len(funcs)
    print(f"{total} functions, {len(markers)} gcc2_compiled. markers, {len(members)} TUs\n")
    print("| Subsystem | By name | By TU | By shape | Total | % | KB |")
    print("|---|---:|---:|---:|---:|---:|---:|")
    for label, (a, b, c, size) in sorted(rows.items(), key=lambda kv: -sum(kv[1][:3])):
        n = a + b + c
        print(f"| {label} | {a} | {b} | {c} | {n} | {100 * n / total:.1f} | {size / 1024:.1f} |")

    left = [f["name"] for i, f in enumerate(funcs) if final[i] == "Other"]
    print(f"\nStill Other: {len(left)}. Sample:")
    step = max(1, len(left) // max(1, args.samples))
    print("  " + " ".join(left[::step][: args.samples]))

    if args.json:
        out = [{"name": f["name"], "addr": hex(f["addr"]), "size": f["size"],
                "section": CODE_SECTIONS[f["section"]], "tu": tu_of.get(i),
                "subsystem": final[i], "how": how[i]} for i, f in enumerate(funcs)]
        Path(args.json).write_text(json.dumps(out, indent=1))


if __name__ == "__main__":
    main()
