#!/usr/bin/env python3
"""Signature database for halogen's hard-coded engine hooks and functions (items 31a, 31b).

A signature is the first N instruction words of a function with relocated fields
masked out, so it can be searched for in another ELF from the same engine.

Masked fields (those that encode absolute addresses and change between games):
  - j / jal: the 26-bit target field (absolute jump address).
  - lui rt, imm: the 16-bit immediate (upper half of an absolute address).
Kept fields: $gp-relative load/store offsets and branch offsets are relative to
the instruction or $gp, so they survive a re-layout of the code segment.

Commands
  selftest [ELF]                 check every hook below matches exactly once
  sigs ELF [ADDR ...]            emit signatures for addresses (or all hooks)
  find ELF SIGFILE               scan ELF, report matches per signature line
  funcs ELF [--subsys JSON]      count the ELF's STT_FUNC symbols by section
  gensigs ELF --out F.tsv        write a signature table for every function
                                 (--words N, --subsys JSON, --vu-blobs)
  scan ELF TABLE.tsv [--self]    report, per subsystem, how many signatures of
                                 the table match this ELF; --self also checks
                                 that every unique row still matches its own
                                 address (item 31b's third gate).
  fuzzy ELF [--con E] [--table TSV] [--words N] [--out F.tsv]
                                 item 31g: unique-match coverage of the CoN
                                 table in another fork, short windows plus
                                 size/string/call-graph anchors, precision
                                 scored against the target's symbol names.
  profile [ELF] [--con E] [--out DIR]
                                 item 56: profiles/<ELF>.json from the registry
                                 in tools/sigreg.py (recipes, or resolved
                                 addresses for a non-reference ELF).
  check [ELF]                    item 56 gate: every registry entry resolves
                                 exactly once to its reference address, and the
                                 committed profile is current.
  robust [ELF ...]               item 56: synthetic shift/relink tests plus the
                                 given ELFs; fragile entries listed.
  xmatch ELF [ELF ...]           item 39o: registry resolution against other
                                 builds, exact plus the fuzzy layer (string and
                                 call-graph anchors); reports exact/fuzzy/
                                 refused/wrong per build.
  inventory                      item 56: name, address, kind, recipe, users.

SIGFILE lines: ADDR<TAB>NAME<TAB>WORD WORD ...  (words already masked);
`find`/`scan` also read the wider TSV written by `gensigs`.

Subsystem labels come from tools/classify_functions.py (run it over
`readelf -sW ELF` with --json and pass that file to --subsys); without it the
table has an empty subsystem column.
"""
from array import array
import json
import struct
import sys

HOOKS = {
    0x15EB80: "drawAddToList__FPviP8_textureP11_drawRecordi",
    0x15FAA0: "drawWaitFinished__Fv",
    0x1C8098: "runFrontEnd__Fv",
    0x253F40: "runBrowser__FPUs",
    0x25AD38: "MC_LoadGameBrowser__Fii",
    0x2D80A0: "sceSifBindRpc",
    0x2D8270: "sceSifCallRpc",
}

DEFAULT_WORDS = 6

def sx16(i):
    return i - 0x10000 if i & 0x8000 else i


def read_symbol(blob, name):
    """Value of a named symbol from SHT_SYMTAB (any type), or None."""
    secs = read_sections(blob)
    sym = next((s for s in secs if s["type"] == 2), None)
    if sym is None:
        return None
    strtab = secs[sym["link"]]
    for i in range(sym["size"] // 16):
        name_off, value, _size, _info, _o, _shndx = \
            struct.unpack_from("<IIIBBH", blob, sym["off"] + i * 16)
        end = blob.index(b"\0", strtab["off"] + name_off)
        if blob[strtab["off"] + name_off:end].decode("latin1") == name:
            return value
    return None


def read_words(segs, addr, n):
    """n instruction words at a code address."""
    for vaddr, data in segs:
        off = addr - vaddr
        if 0 <= off and off + 4 * n <= len(data):
            return list(struct.unpack_from("<%dI" % n, data, off))
    raise SystemExit("address 0x%x not in an executable segment" % addr)


def decode_data(w1, w2, form, gp_val):
    """(address, None) or (None, why) for one instruction / a lui pair."""
    op = w1 >> 26
    if form == "gp":
        if (w1 >> 21) & 0x1F != 28:
            return None, "not $gp-based (%08x)" % w1
        if op not in (0x20, 0x21, 0x23, 0x24, 0x25, 0x28, 0x29, 0x2b):
            return None, "not a load/store/addi-family op (%08x)" % w1
        return (gp_val + sx16(w1 & 0xFFFF)) & 0xFFFFFFFF, None
    if op != 0x0F or ((w1 >> 21) & 0x1F) != 0:
        return None, "not a lui (%08x)" % w1
    rt = (w1 >> 16) & 0x1F
    op2 = w2 >> 26
    if op2 == 0x0D and ((w2 >> 21) & 0x1F) == rt:  # ori
        return (((w1 & 0xFFFF) << 16) | (w2 & 0xFFFF)) & 0xFFFFFFFF, None
    if op2 in (0x08, 0x09) and ((w2 >> 21) & 0x1F) == rt:  # addi/addiu
        return (((w1 & 0xFFFF) << 16) + sx16(w2 & 0xFFFF)) & 0xFFFFFFFF, None
    return None, "lui not followed by addiu/ori (%08x)" % w2

def mask_word(word):
    """Zero out fields that encode absolute addresses.

    Item 31g fix: the lui test used to require the rs field to be 0x1F, but a
    `lui rt, imm` encoding has rs == 0, so lui immediates were never masked
    (harmless for same-ELF relayout tests, where data addresses do not move,
    fatal across engine forks). Op 0x0F is lui alone; rs is always 0.
    """
    op = word >> 26
    if op in (0x02, 0x03):            # j / jal: absolute target
        return word & ~0x03FFFFFF
    if op == 0x0F and (word >> 21) & 0x1F == 0:  # lui rt, imm
        return word & 0xFFC0FFFF      # keep op/rs/rt, zero the immediate
    return word


def mask_window(words):
    """mask_word over a window, plus the low halves of absolute-address pairs.

    The `addiu/addi/ori` that completes a `lui rt,hi; addiu rt,rt,lo` pair
    carries the low half of an absolute address, which changes with the data
    layout of another game build; mask it when it immediately follows the lui
    writing the same register (the adjacency decode_data accepts).
    """
    out = []
    prev_lui_rt = None
    for w in words:
        op = w >> 26
        if op == 0x0F and ((w >> 21) & 0x1F) == 0:      # lui rt, imm
            out.append(w & 0xFFC0FFFF)
            prev_lui_rt = (w >> 16) & 0x1F
            continue
        if op in (0x08, 0x09, 0x0D) and prev_lui_rt is not None \
                and ((w >> 21) & 0x1F) == prev_lui_rt:  # low half of the pair
            out.append(w & 0xFFFF0000)
            prev_lui_rt = None
            continue
        prev_lui_rt = None
        out.append(mask_word(w))
    return out


def parse_elf(path):
    """Return [(vaddr, data)] for executable LOAD segments, plus a full read."""
    with open(path, "rb") as f:
        blob = f.read()
    assert blob[:4] == b"\x7fELF" and blob[4] == 1, "not a 32-bit ELF"
    assert struct.unpack_from("<H", blob, 18)[0] == 0x08, "not MIPS el"
    e_phoff = struct.unpack_from("<I", blob, 28)[0]
    e_phentsize, e_phnum = struct.unpack_from("<HH", blob, 42)
    segs = []
    for i in range(e_phnum):
        p_type, p_offset, p_vaddr, _p_paddr, p_filesz, _p_memsz, p_flags = \
            struct.unpack_from("<IIIIIII", blob, e_phoff + i * e_phentsize)
        if p_type == 1 and (p_flags & 1):  # PT_LOAD, executable
            segs.append((p_vaddr, blob[p_offset:p_offset + p_filesz]))
    return segs


def signature(segs, addr, nwords=DEFAULT_WORDS):
    for vaddr, data in segs:
        off = addr - vaddr
        if 0 <= off and off + 4 * nwords <= len(data):
            words = struct.unpack_from("<%dI" % nwords, data, off)
            return mask_window(words)
    raise SystemExit("address 0x%x not in an executable segment" % addr)


def find(segs, sig):
    """All addresses where the (pre-masked) signature matches."""
    hits = []
    n = len(sig)
    for vaddr, data in segs:
        for off in range(0, len(data) - 4 * n + 1, 4):
            if all(mask_word(struct.unpack_from("<I", data, off + 4 * i)[0]) == w
                   for i, w in enumerate(sig)):
                hits.append(vaddr + off)
    return hits


# ---------- symbols and VU program blobs (item 31b) ----------

STAT_LENGTHS = (6, 8, 12)   # uniqueness is reported at each of these
MIN_WORDS_GATE = 16         # "functions over 16 instructions" in the gate


def read_sections(blob):
    """All section headers as dicts, with names resolved."""
    e_shoff = struct.unpack_from("<I", blob, 32)[0]
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", blob, 46)
    hdrs = [struct.unpack_from("<IIIIIIIIII", blob, e_shoff + i * e_shentsize)
            for i in range(e_shnum)]
    sh = hdrs[e_shstrndx]

    def name(off):
        end = blob.index(b"\0", sh[4] + off)
        return blob[sh[4] + off:end].decode("latin1")

    secs = [dict(name=name(h[0]), type=h[1], addr=h[3], off=h[4], size=h[5],
                 link=h[6], entsize=h[9]) for h in hdrs]
    return secs


def read_func_symbols(blob, lo=None, hi=None):
    """[(addr, size, name)] for every STT_FUNC symbol with a non-zero size.

    lo/hi (optional) restrict to an address range, e.g. one executable segment.
    Duplicate addresses are kept: the game has aliases such as loadVU0Program
    and .dma.1 on the same address.
    """
    secs = read_sections(blob)
    sym = next(s for s in secs if s["type"] == 2)          # SHT_SYMTAB
    strtab = secs[sym["link"]]
    out = []
    for i in range(sym["size"] // 16):
        name_off, value, size, info, _other, shndx = \
            struct.unpack_from("<IIIBBH", blob, sym["off"] + i * 16)
        if info & 0xF != 2 or not size:                     # STT_FUNC, sized
            continue
        if lo is not None and not (lo <= value < hi):
            continue
        end = blob.index(b"\0", strtab["off"] + name_off)
        out.append((value, size, blob[strtab["off"] + name_off:end].decode("latin1")))
    out.sort()
    return out


def read_vu_blobs(blob):
    """The VU program images the game uploads: `.DVP.ovlytab` rows.

    Each row is three 32-bit words {source address in the ELF, VU memory offset,
    size}. Verified against SLUS_205.65: the source addresses run through the
    VU-side code (`.vutext`, then `.srs`) with monotonically growing offsets, and
    the table stops where `.DVP.ovlystrtab` (the overlay name strings) begins.
    Returns [(src_addr, vu_off, size_words)].
    """
    secs = read_sections(blob)
    tab = next((s for s in secs if s["name"] == ".DVP.ovlytab"), None)
    if tab is None:
        return []
    words = struct.unpack_from("<%dI" % (tab["size"] // 4), blob, tab["off"])
    rows = []
    for i in range(1, len(words) - 2, 3):        # word 0 is a header count
        src, off, size = words[i:i + 3]
        if src < 0x1000 or size == 0 or size > 0x10000 or off > 0x40000:
            break                                # strings / garbage: stop
        rows.append((src, off, size))
    return rows


# ---------- bulk signature search ----------

class Searcher:
    """All masked first words of the executable segments, indexed by address.

    Bulk lookups (thousands of signatures against one ELF) would otherwise cost
    O(signatures x code size); one index makes each lookup a short verify loop.
    The code is kept as arrays of already-masked words so verification is a
    bounds-checked index instead of a struct unpack per candidate.
    """

    def __init__(self, segs):
        # Raw words are kept so verification can apply the window-context mask
        # (item 31g: a lui/addiu pair's low half is only absolute relative to
        # the words around it); the index key is the context-free first word.
        self.segs = []          # [(base addr, array of raw words)]
        self.by_first = {}
        for vaddr, data in segs:
            n = len(data) // 4
            if not n:
                continue
            words = array("I", struct.unpack_from("<%dI" % n, data, 0))
            self.segs.append((vaddr, words))
            add, base = self.by_first, vaddr
            for i, w in enumerate(words):
                add.setdefault(mask_word(w), []).append(base + 4 * i)

    def word(self, addr):
        """Masked word at addr, or None when the address is outside the code."""
        for base, words in self.segs:
            off = (addr - base) // 4
            if 0 <= off < len(words):
                return mask_word(words[off])
        return None

    def matches(self, sig):
        """Addresses whose first len(sig) window-masked words equal sig.

        sig comes from signature() and is already window-masked; masking again
        is a no-op, so hand-written sigfiles keep working.
        """
        hits = []
        want = mask_window(list(sig))
        n = len(want)
        for addr in self.by_first.get(mask_word(sig[0]), ()):
            for base, words in self.segs:
                off = (addr - base) // 4
                if 0 <= off and off + n <= len(words):
                    if mask_window(list(words[off:off + n])) == want:
                        hits.append(addr)
                    break
        return hits


# ---------- table I/O and the item 31b commands ----------

import re

_HEXWORDS = re.compile(r"^[0-9a-f]{8}( [0-9a-f]{8})*$")


def parse_opts(argv):
    """Split a command's arguments into positionals and --flags."""
    pos, opt, i = [], {}, 0
    while i < len(argv):
        a = argv[i]
        if a.startswith("--"):
            key, _, val = a[2:].partition("=")
            if _:
                opt[key] = val
            elif i + 1 < len(argv) and not argv[i + 1].startswith("--"):
                opt[key] = argv[i + 1]
                i += 1
            else:
                opt[key] = True
        else:
            pos.append(a)
        i += 1
    return pos, opt


def read_table(path):
    """Rows from a `find` sigfile or a `gensigs` TSV.

    Accepts ADDR<TAB>NAME<TAB>WORDS and the wider gensigs layout; the signature
    is whichever field looks like masked instruction words, and the gensigs
    `unique-in-this-ELF` column (when present) becomes row["claim"].
    """
    rows = []
    with open(path) as fh:
        for line in fh:
            line = line.rstrip("\n")
            if not line or line.startswith("#"):
                continue
            fields = line.split("\t")
            words = [f for f in fields if _HEXWORDS.match(f)]
            if not words:
                continue
            claim = None
            for f in fields:
                if f in ("yes", "no"):
                    claim = f == "yes"
            rows.append(dict(
                addr=int(fields[0], 0),
                name=fields[1] if len(fields) > 2 and fields[1] else "?",
                size=int(fields[2]) if len(fields) > 3 and fields[2].isdigit() else 0,
                subsystem=fields[3] if len(fields) > 4 else "",
                sig=[int(w, 16) for w in words[-1].split()],
                claim=claim))
    return rows


def load_subsystems(path):
    """{addr: subsystem} from tools/classify_functions.py --json output."""
    if not path or path is True:
        return {}
    with open(path) as fh:
        data = json.load(fh)
    return {int(r["addr"], 0): r["subsystem"] for r in data}


def cmd_funcs(args):
    pos, opt = parse_opts(args)
    elf = pos[0] if pos else "bin/disc/SLUS_205.65"
    with open(elf, "rb") as fh:
        blob = fh.read()
    secs = read_sections(blob)
    syms = read_func_symbols(blob)
    by_sec = {}
    for addr, size, _name in syms:
        sec = next((s["name"] for s in secs
                    if s["addr"] and s["addr"] <= addr < s["addr"] + s["size"]
                    and s["type"] != 8), "?")
        by_sec[sec] = by_sec.get(sec, 0) + 1
    print("%s: %d sized STT_FUNC symbols" % (elf, len(syms)))
    for sec, n in sorted(by_sec.items(), key=lambda kv: -kv[1]):
        print("  %-20s %6d" % (sec, n))
    big = sum(1 for _a, size, _n in syms if size >= MIN_WORDS_GATE * 4)
    print("  over %d instructions: %d" % (MIN_WORDS_GATE, big))
    return 0


def cmd_gensigs(args):
    pos, opt = parse_opts(args)
    elf = pos[0] if pos else "bin/disc/SLUS_205.65"
    out = opt.get("out")
    if not out or out is True:
        raise SystemExit("gensigs needs --out FILE.tsv")
    words = int(opt.get("words", DEFAULT_WORDS))
    subsys = load_subsystems(opt.get("subsys"))
    with open(elf, "rb") as fh:
        blob = fh.read()
    segs = parse_elf(elf)
    searcher = Searcher(segs)
    syms = read_func_symbols(blob)

    # Uniqueness at each report length, over functions over 16 instructions.
    stats = {}
    for n in STAT_LENGTHS:
        tot = uniq = 0
        for addr, size, _name in syms:
            if size < max(MIN_WORDS_GATE, n) * 4:
                continue
            tot += 1
            uniq += searcher.matches(signature(segs, addr, n)) == [addr]
        stats[n] = (tot, uniq)

    rows, per_sub = [], {}
    for addr, size, name in syms:
        sig = signature(segs, addr, min(words, max(1, size // 4)))
        hits = searcher.matches(sig)
        unique = hits == [addr]
        sub = subsys.get(addr, "")
        cell = per_sub.setdefault(sub or "(unclassified)", [0, 0])
        cell[0] += 1
        cell[1] += unique
        rows.append("0x%08x\t%s\t%d\t%s\t%d\t%s\t%s\t%d" % (
            addr, name, size, sub, len(sig),
            " ".join("%08x" % w for w in sig), "yes" if unique else "no", len(hits)))

    vu_rows = []
    if opt.get("vu-blobs"):
        # Row 3 of .DVP.ovlytab is a word count whose unit is not confirmed (the
        # values grow by 34-40 per row, so they may be cumulative); the size
        # column below is that value x2 bytes, flagged unconfirmed in the docs.
        labels = read_func_symbols(blob)          # sized EE symbols, for context only
        for i, (src, off, size) in enumerate(read_vu_blobs(blob)):
            inner = [n for a, _s, n in labels if src <= a < src + 2 * size]
            label = inner[0] if inner else "unnamed"
            row = "0x%08x\tvu_blob%d_vuoff%x_%s\t%d\tVU microprogram\t" % (
                src, i, off, label, 2 * size)
            if not _in_segment(segs, src):
                vu_rows.append(row + "0\t\tno\t0")
                continue
            sig = signature(segs, src, min(words, max(1, size // 4)))
            hits = searcher.matches(sig)
            vu_rows.append(row + "%d\t%s\t%s\t%d" % (
                len(sig), " ".join("%08x" % w for w in sig),
                "yes" if hits == [src] else "no", len(hits)))

    with open(out, "w") as fh:
        fh.write("# halogen engine signature table (tools/sigdb.py gensigs %s)\n" % elf)
        fh.write("# addr<TAB>name<TAB>size bytes<TAB>subsystem<TAB>words<TAB>"
                 "masked words<TAB>unique-in-this-ELF<TAB>hits\n")
        fh.write("\n".join(rows + vu_rows) + "\n")

    print("%s: %d functions + %d VU blobs -> %s" % (elf, len(rows), len(vu_rows), out))
    for n in STAT_LENGTHS:
        tot, uniq = stats[n]
        print("  unique at %2d words: %6d/%6d (%.1f%%) of functions over %d instructions"
              % (n, uniq, tot, 100.0 * uniq / max(1, tot), MIN_WORDS_GATE))
    tot = sum(c[0] for c in per_sub.values())
    uniq = sum(c[1] for c in per_sub.values())
    print("  chosen length %d words: %d/%d unique overall (%.1f%%)"
          % (words, uniq, tot, 100.0 * uniq / max(1, tot)))
    print("  per subsystem at %d words (unique/total):" % words)
    for sub, (n_tot, n_uniq) in sorted(per_sub.items(), key=lambda kv: -kv[1][0])[:20]:
        print("    %-32s %5d/%-5d %5.1f%%" % (sub, n_uniq, n_tot, 100.0 * n_uniq / n_tot))
    return 0


def _in_segment(segs, addr):
    return any(vaddr <= addr < vaddr + len(data) for vaddr, data in segs)


def cmd_scan(args):
    """How many of a table's signatures match this ELF, per subsystem.

    `--self` checks the table against the ELF it came from: every row claimed
    unique must match only its own address, and no other row may claim unique
    where the search disagrees (a stale or hand-edited table shows up here).
    """
    pos, opt = parse_opts(args)
    if len(pos) < 2:
        raise SystemExit("scan needs ELF and TABLE.tsv")
    elf, table = pos[0], pos[1]
    searcher = Searcher(parse_elf(elf))
    rows = read_table(table)
    self_check = bool(opt.get("self"))
    per_sub, bad, stale = {}, [], []
    for row in rows:
        hits = searcher.matches(row["sig"])
        at_own = hits == [row["addr"]]
        sub = row["subsystem"] or "(unclassified)"
        cell = per_sub.setdefault(sub, [0, 0, 0])
        cell[0] += 1
        cell[1] += 1 if hits else 0
        cell[2] += 1 if at_own else 0
        if row["claim"] is True and not at_own:
            bad.append((row, hits))
        elif self_check and row["claim"] is False and at_own:
            stale.append(row)
    print("%s vs %s: %d signatures" % (elf, table, len(rows)))
    print("  %-32s %6s %8s %8s" % ("subsystem", "rows", "matched", "at own addr"))
    for sub, (n, m, o) in sorted(per_sub.items(), key=lambda kv: -kv[1][0])[:25]:
        print("  %-32s %6d %8d %8d" % (sub, n, m, o))
    if self_check:
        claimed = [r for r in rows if r["claim"] is True]
        print("  self-check: %d/%d rows claimed unique and match only their own address"
              " (%d false claims, %d rows the table marks non-unique but that match only themselves)"
              % (len(claimed) - len(bad), len(claimed), len(bad), len(stale)))
        for row, hits in bad[:20]:
            print("    FALSE CLAIM 0x%08x %-45s %d hit(s): %s" % (
                row["addr"], row["name"][:45], len(hits),
                ", ".join("0x%x" % h for h in hits[:6])))
        for row in stale[:10]:
            print("    STALE      0x%08x %-45s claimed non-unique, matches only itself"
                  % (row["addr"], row["name"][:45]))
        return 1 if bad else 0
    return 0


def cmd_sigs(args):
    elf = args[0]
    addrs = [int(a, 0) for a in args[1:]] or sorted(HOOKS)
    segs = parse_elf(elf)
    for addr in addrs:
        name = HOOKS.get(addr, "?")
        words = signature(segs, addr)
        print("0x%08x\t%s\t%s" % (addr, name,
              " ".join("%08x" % w for w in words)))


def cmd_find(args):
    """Report, per signature line of a sigfile or gensigs table, where it matches."""
    pos, _opt = parse_opts(args)
    if len(pos) < 2:
        raise SystemExit("find needs ELF and TABLE.tsv")
    searcher = Searcher(parse_elf(pos[0]))
    bad = 0
    for row in read_table(pos[1]):
        hits = searcher.matches(row["sig"])
        ok = hits == [row["addr"]]
        bad += not ok
        print("%s 0x%08x %-55s %d hit(s): %s" %
              ("OK" if ok else "MISMATCH", row["addr"], row["name"][:55], len(hits),
               ", ".join("0x%x" % h for h in hits[:8])))
    return 1 if bad else 0


def cmd_selftest(args):
    elf = args[0] if args else "bin/disc/SLUS_205.65"
    segs = parse_elf(elf)
    bad = 0
    for addr in sorted(HOOKS):
        sig = signature(segs, addr)
        hits = find(segs, sig)
        ok = hits == [addr]
        bad += not ok
        print("%-4s 0x%08x %-55s %d hit(s)%s" %
              ("OK" if ok else "FAIL", addr, HOOKS[addr], len(hits),
               "" if ok else ": " + ", ".join("0x%x" % h for h in hits[:8])))
    print("%d/%d hooks found exactly once at their known address (%s)" %
          (len(HOOKS) - bad, len(HOOKS), elf))
    return 1 if cmd_check([elf]) or bad else 0


# ---------- item 31g: fuzzy matching across engine forks ----------

import bisect


def read_data_ranges(blob):
    """[(lo, hi, data)] for file-backed non-debug sections (string lookup)."""
    out = []
    for sec in read_sections(blob):
        if sec["type"] != 8 and sec["addr"] and sec["size"] > 0 \
                and not sec["name"].startswith(".debug"):
            data = blob[sec["off"]:sec["off"] + sec["size"]]
            out.append((sec["addr"], sec["addr"] + len(data), data))
    return out


def string_at(ranges, addr, max_len=96):
    """The NUL-terminated printable string at addr, or None."""
    for lo, hi, data in ranges:
        if lo <= addr < hi:
            off = addr - lo
            end = data.find(b"\0", off)
            if end < 0 or end - off > max_len:
                return None
            s = data[off:end]
            if len(s) >= 3 and all(32 <= c < 127 for c in s):
                return s.decode("latin1")
    return None


def func_string_refs(segs, ranges, addr, size):
    """Strings a function body materialises via lui/addiu absolute pairs."""
    refs = set()
    try:
        words = read_words(segs, addr, min(max(1, size // 4), 16384))
    except SystemExit:
        return refs
    for i in range(len(words) - 1):
        val, _why = decode_data(words[i], words[i + 1], "abs", 0)
        if val is None:
            continue
        st = string_at(ranges, val)
        if st:
            refs.add(st)
    return refs


def build_call_graph(segs, syms):
    """(callees, callers, containing) from direct j/jal targets.

    syms: read_func_symbols output. Edges only when the target lands inside a
    symbol; $-labels are not call targets. jalr (virtual/switch calls) is not
    captured - anchors here are a bonus, not the definition of a match.
    """
    starts = sorted({a for a, _s, n in syms if not n.startswith("$")})

    def containing(addr):
        i = bisect.bisect_right(starts, addr) - 1
        return starts[i] if i >= 0 else None

    callees = {}
    for addr, size, name in syms:
        if size <= 0 or name.startswith("$"):
            continue
        try:
            words = read_words(segs, addr, min(max(1, size // 4), 16384))
        except SystemExit:
            continue
        out = set()
        for w in words:
            if (w >> 26) in (2, 3):                    # j / jal
                f = containing((w & 0x03FFFFFF) << 2)
                if f is not None and f != addr:
                    out.add(f)
        callees[addr] = out
    callers = {}
    for f, cs in callees.items():
        for c in cs:
            callers.setdefault(c, set()).add(f)
    return callees, callers, containing


def symbol_index(syms):
    """addr -> (size, name) preferring a real name over $-labels/aliases."""
    by_addr = {}
    for addr, size, name in syms:
        cur = by_addr.get(addr)
        if cur is None or (name[0] not in "$." and cur[0][0] in "$."):
            by_addr[addr] = (size, name)
    return by_addr


def mangle_parts(name):
    """(method, class-or-None) from an ARM-style mangled C++ name.

    `AddChild__5VIWndP5VIWnd` -> ("AddChild", "VIWnd");
    `drawAddToList__FPviP8_texture...` -> ("drawAddToList", None).
    """
    if "__" not in name:
        return name, None
    head, rest = name.split("__", 1)
    m = re.match(r"^(\d+)((?:VI|Cl)[A-Za-z0-9_]*)", rest)
    return head, (m.group(2) if m else None)


def counterpart(con_name, ds_name):
    """(strict, loose) correctness of a CoN name vs a Demon Stone name.

    strict: same method and the same class, allowing only the VI*/Cl* prefix
    swap with an equal remainder (VIWnd <-> ClWnd); free functions compare by
    method alone. loose: any VI* <-> Cl* class pair with the same method -
    reported alongside, since a fork may have renamed the class stem.
    """
    cm, cc = mangle_parts(con_name)
    dm, dc = mangle_parts(ds_name)
    if cm != dm:
        return False, False
    if cc == dc:
        return True, True
    if cc and dc:
        a, b = (cc, dc) if cc.startswith(("VI", "Cl")) else (dc, cc)
        if a.startswith("VI") and b.startswith("Cl"):
            loose = True
            return a[2:] == b[2:], loose
    return False, False


def cmd_fuzzy(args):
    """How many CoN functions get a unique match in another fork's ELF.

    Stages: (1) the full 12-word signature; (2) a short window (--words,
    default 8) restricted to candidate function entries whose size is within
    25% of the CoN function; candidates are ranked by anchors that survive
    recompilation: string literals the body references and matched
    call-graph neighbours. A match is kept when one candidate remains, or the
    top candidate strictly beats the rest on anchors. Precision is scored
    against the target's own symbol names (mangle_parts/counterpart).

    Usage: fuzzy TARGET.ELF [--con CON.ELF] [--table TSV] [--words N]
           [--out MATCHES.tsv] [--min-size BYTES]
    """
    pos, opt = parse_opts(args)
    elf = pos[0] if pos else "bin/SLUS_208.04"
    con = opt.get("con") or "bin/disc/SLUS_205.65"
    table = opt.get("table") or "docs/engine-signatures.tsv"
    # Defaults from the 2026-12-29 measurement on the Demon Stone prototype:
    # an 8-word window with a 16-byte floor scores 95.1% strict (465 matches);
    # 6-word windows and sub-16-byte stubs were the noisy combinations.
    W = int(opt.get("words") or 8)
    out_path = opt.get("out") if isinstance(opt.get("out"), str) else None
    min_size = int(opt.get("min-size") or 16)

    with open(con, "rb") as fh:
        con_blob = fh.read()
    with open(elf, "rb") as fh:
        ds_blob = fh.read()
    con_segs, ds_segs = parse_elf(con), parse_elf(elf)
    con_s, ds_s = Searcher(con_segs), Searcher(ds_segs)
    rows = read_table(table)
    con_syms = read_func_symbols(con_blob)
    ds_by_start = symbol_index(read_func_symbols(ds_blob))
    con_ranges = read_data_ranges(con_blob)
    ds_ranges = read_data_ranges(ds_blob)
    con_callees, con_callers, _c = build_call_graph(con_segs, con_syms)
    ds_callees, ds_callers, _d = build_call_graph(
        ds_segs, [(a, s, n) for a, (s, n) in ds_by_start.items()])

    matched = {}                       # con addr -> dict(ds, how, str, call)

    def record(caddr, daddr, how, ssc=0, csc=0):
        matched[caddr] = dict(ds=daddr, how=how, str=ssc, call=csc)

    # Stage 1: full-length exact signature, unique hit. The size floor also
    # applies here: an 8-byte stub's "signature" is two words and collides
    # everywhere (measured: 5% precision below 16 bytes).
    for r in rows:
        if r["size"] < min_size:
            continue
        n = min(12, max(1, r["size"] // 4))
        hits = ds_s.matches(signature(con_segs, r["addr"], n))
        if len(hits) == 1:
            record(r["addr"], hits[0], "exact")

    # Stage 2: short window, function-entry candidates, size within 25%.
    pending = []
    for r in rows:
        if r["addr"] in matched or r["size"] < min_size:
            continue
        n = min(W, max(1, r["size"] // 4))
        cands = [h for h in ds_s.matches(signature(con_segs, r["addr"], n))
                 if h in ds_by_start]
        cands = [h for h in cands
                 if 0.75 <= r["size"] / ds_by_start[h][0] <= 1.3334]
        if cands:
            pending.append((r, cands))

    str_cache = {}

    def con_refs(r):
        if r["addr"] not in str_cache:
            str_cache[r["addr"]] = func_string_refs(con_segs, con_ranges,
                                                    r["addr"], r["size"])
        return str_cache[r["addr"]]

    ds_ref_cache = {}

    def ds_refs(daddr):
        if daddr not in ds_ref_cache:
            size, _n = ds_by_start[daddr]
            ds_ref_cache[daddr] = func_string_refs(ds_segs, ds_ranges, daddr, size)
        return ds_ref_cache[daddr]

    def call_score(r, daddr):
        """Matched-neighbour anchor: do con and ds neighbours agree?"""
        sc = 0
        for n in con_callees.get(r["addr"], ()):
            m = matched.get(n)
            if m and m["ds"] in ds_callees.get(daddr, ()):
                sc += 1
        for n in con_callers.get(r["addr"], ()):
            m = matched.get(n)
            if m and m["ds"] in ds_callers.get(daddr, ()):
                sc += 1
        return sc

    # Rank and accept; two passes so the second can use call anchors formed
    # by the first pass's matches.
    carry = []
    for round_no in (1, 2):
        still = []
        for r, cands in pending:
            if r["addr"] in matched:
                continue
            scored = []
            for h in cands:
                ssc = len(con_refs(r) & ds_refs(h)) if round_no == 1 else 0
                csc = call_score(r, h) if round_no == 2 else 0
                scored.append((ssc + csc, ssc, csc, h))
            scored.sort(key=lambda t: (-t[0], t[3]))
            best = scored[0]
            uniq = len(scored) == 1
            top = best[0] > 0 and (uniq or best[0] > scored[1][0])
            if uniq or top:
                how = "anchor" if best[0] > 0 else "window"
                record(r["addr"], best[3], how, best[1], best[2])
            else:
                still.append((r, cands))
        pending = still
        carry = pending

    # ---- report ----------------------------------------------------------
    by_sub = {}
    n_exact = n_anchor = n_window = 0
    strict_ok = loose_ok = scored_n = 0
    out_rows = []
    for r in rows:
        sub = r["subsystem"] or "(unclassified)"
        cell = by_sub.setdefault(sub, [0, 0, 0, 0])
        cell[0] += 1
        m = matched.get(r["addr"])
        if not m:
            continue
        cell[1] += 1
        cell[2] += m["how"] == "exact"
        cell[3] += m["how"] != "exact"
        if m["how"] == "exact":
            n_exact += 1
        elif m["how"] == "anchor":
            n_anchor += 1
        else:
            n_window += 1
        dinfo = ds_by_start.get(m["ds"])
        line = "0x%08x\t%s\t0x%08x\t%s\t%s\t%d\t%d" % (
            r["addr"], r["name"], m["ds"],
            dinfo[1] if dinfo else "?", m["how"], m["str"], m["call"])
        if dinfo and not dinfo[1].startswith(("$", ".")):
            scored_n += 1
            strict, loose = counterpart(r["name"], dinfo[1])
            strict_ok += strict
            loose_ok += loose
            line += "\t%s/%s" % ("T" if strict else "F", "T" if loose else "F")
        out_rows.append(line)

    print("fuzzy: %s vs CoN table %s (%d rows, window %d words)"
          % (elf, table, len(rows), W))
    print("  matched %d: %d exact-12, %d anchor, %d window-only"
          % (len(matched), n_exact, n_anchor, n_window))
    if scored_n:
        print("  precision on the %d scored matches (DS symbol name present):"
              " strict %.1f%% (%d), loose %.1f%% (%d)"
              % (scored_n, 100.0 * strict_ok / scored_n, strict_ok,
                 100.0 * loose_ok / scored_n, loose_ok))
    print("  %-34s %6s %6s %6s %6s" % ("subsystem", "rows", "match", "exact", "fuzzy"))
    for sub, (tot, mt, ex, fz) in sorted(by_sub.items(), key=lambda kv: -kv[1][0])[:25]:
        print("  %-34s %6d %6d %6d %6d" % (sub[:34], tot, mt, ex, fz))
    if out_path:
        with open(out_path, "w") as fh:
            fh.write("# con_addr\tcon_name\tds_addr\tds_name\thow\tstr\tcall"
                     "\tstrict/loose\n")
            fh.write("\n".join(out_rows) + "\n")
        print("  matches -> %s" % out_path)
    return 0


def _reg():
    import sigreg
    return sigreg


def _load_ranges(blob):
    """(vaddr, memsz) of every PT_LOAD, for sanity checks on resolved data."""
    e_phoff = struct.unpack_from("<I", blob, 28)[0]
    e_phentsize, e_phnum = struct.unpack_from("<HH", blob, 42)
    out = []
    for i in range(e_phnum):
        p = struct.unpack_from("<IIIIIII", blob, e_phoff + i * e_phentsize)
        if p[0] == 1:
            out.append((p[2], p[5]))
    return out


def _group(r):
    u = r.get("user", "")
    return "grind" if u.startswith("grind") else ("anchor" if u == "(anchor)" else "native")


def cmd_profile(args):
    R = _reg()
    import os
    pos, opt = parse_opts(args)
    con = opt.get("con") or R.CON
    elf = pos[0] if pos else con
    outdir = opt.get("out") if isinstance(opt.get("out"), str) else "profiles"
    d = R.Deriver(con).run()
    for name, why in d.problems:
        print("  PROBLEM %-28s %s" % (name, why))
    os.makedirs(outdir, exist_ok=True)
    out = os.path.join(outdir, os.path.basename(elf) + ".json")
    if os.path.realpath(elf) == os.path.realpath(con):
        R.write_profile(d.recipes, out, os.path.basename(elf))
        print("%s -> %s: %d recipes (%d registry, %d anchors), %d problem(s)"
              % (elf, out, len(d.recipes), len(d.entries), len(d.auto), len(d.problems)))
        return 1 if d.problems else 0
    res = R.resolve(R.Elf(elf), d.recipes)
    got = {n: dict(r, addr=res[n][0]) for n, r in d.recipes.items() if res[n][0] is not None}
    R.write_profile(got, out, os.path.basename(elf))
    print("%s -> %s: %d/%d entries resolved (signatures from %s)" % (elf, out, len(got), len(d.recipes), con))
    return 0


def cmd_check(args):
    R = _reg()
    import os
    elf = args[0] if args else R.CON
    d = R.Deriver(elf).run()
    bad = list(d.problems)
    res = R.resolve(d.con, d.recipes)
    for n, r in d.recipes.items():
        v, how, why = res[n]
        if v != r["addr"]:
            bad.append((n, "resolved %s (%s), want 0x%x" % ("none" if v is None else "0x%x" % v,
                                                           why or how, r["addr"])))
    reg = len(d.entries)
    ok = sum(1 for e in d.entries if e[0] in d.recipes and res[e[0]][0] == e[1])
    path = os.path.join("profiles", os.path.basename(elf) + ".json")
    stale = "missing"
    if os.path.exists(path):
        have = R.load_recipes(path)
        keys = ("kind", "how", "addr", "n", "k", "h", "anchor", "off", "off2", "base", "c", "cs", "cn")
        diff = [n for n, r in d.recipes.items()
                if n not in have or any(have[n].get(k) != r.get(k) for k in keys)]
        diff += [n for n in have if n not in d.recipes]
        stale = "current" if not diff else "STALE (%d entries differ, e.g. %s)" % (len(diff), diff[0])
    for n, why in bad[:40]:
        print("  FAIL %-28s %s" % (n, why))
    lits, body = _source_literals({r["addr"] for r in d.recipes.values()
                                   if r["kind"] in ("func", "code", "ret", "data") and r["addr"] >= 0x100000})
    for where in lits[:20]:
        print("  HARD-CODED %s" % where)
    print("check: %d/%d registry entries resolved exactly once at their reference address"
          " (+%d anchors); profile %s; hard-coded guest addresses in the native layer: %d"
          " (grind override bodies, out of scope: %d literals)" % (ok, reg, len(d.auto), stale, len(lits), body))
    return 0 if not bad and ok == reg and stale == "current" and not lits else 1


NATIVE_SOURCES = ("src/native/*.cpp", "src/native/*.h", "src/native/snd/*.cpp", "src/core/*.cpp",
                  "src/load_save.cpp", "src/main_headless*.cpp", "src/main_gui.cpp", "src/game/grind.cpp",
                  "hosts/*/*.cpp")


def _source_literals(addrs):
    """Registry addresses written as literals in native-layer code (comments stripped)."""
    import glob
    rx = re.compile(r"\b0x([0-9a-fA-F]{5,8})[uU]?\b")
    hits = []
    for pat in NATIVE_SOURCES:
        for path in sorted(glob.glob(pat)):
            with open(path, errors="replace") as fh:
                for i, line in enumerate(fh, 1):
                    code = line.split("//", 1)[0]
                    for m in rx.finditer(code):
                        if int(m.group(1), 16) in addrs:
                            hits.append("%s:%d 0x%s" % (path, i, m.group(1)))
    body = 0
    for path in glob.glob("src/game/*.cpp"):
        if not path.endswith("grind.cpp"):
            with open(path, errors="replace") as fh:
                body += sum(len(rx.findall(line.split("//", 1)[0])) for line in fh)
    return hits, body


def _xcheck(con, elf, recipes, res):
    """Call-graph agreement: jal targets inside matched windows land on matched callees."""
    R = _reg()
    by_addr = {r["addr"]: n for n, r in recipes.items() if r["kind"] == "func"}
    agree = disagree = 0
    for n, r in recipes.items():
        if r["kind"] != "func" or r["how"] not in ("sig", "raw") or res[n][0] is None:
            continue
        cw, tw = con.words(r["addr"], r["n"]), elf.words(res[n][0], r["n"])
        for i, (a, b) in enumerate(zip(cw, tw)):
            g = by_addr.get(R.jump_target(r["addr"] + 4 * i, a)) if a >> 26 == 3 else None
            if g and res.get(g, (None,))[0] is not None:
                if R.jump_target(res[n][0] + 4 * i, b) == res[g][0]:
                    agree += 1
                else:
                    disagree += 1
    return agree, disagree


def cmd_robust(args):
    R = _reg()
    import collections
    import os
    pos, opt = parse_opts(args)
    d = R.Deriver(opt.get("con") or R.CON).run()
    rc = d.recipes
    tsv = []
    fragile = collections.Counter()
    for mode in ("shift", "datashift", "gpoff", "relink"):
        elf, fmap, unpatched, gpmap = R.synth(d.con, mode)
        exp = R.expected(rc, fmap, gpmap)
        res = R.resolve(elf, rc, body=False)
        gated = R.resolve(elf, rc)
        nbody = sum(1 for n, r in rc.items() if "b" in r)
        kept = sum(1 for n, r in rc.items() if "b" in r and gated[n][0] is not None)
        fails = [n for n in rc if res[n][0] != exp[n]]
        by = collections.Counter("%s/%s%s" % (rc[n]["kind"], rc[n]["how"], "+span" if rc[n].get("span") else "")
                                 for n in fails)
        print("%-10s %4d/%d resolved to the moved address; unpatched pairs %d; fails by recipe %s;"
              " exact-body gate passes %d/%d" % (mode, len(rc) - len(fails), len(rc), unpatched, dict(by),
                                                 kept, nbody))
        for n in fails:
            fragile[n] += 1
            tsv.append("%s\t%s\t%s\t%s\t%s" % (mode, n, rc[n]["kind"], rc[n]["how"], res[n][2] or "wrong address"))
    elfs = pos or [p for p in ("bin/SLPS_251.39", "bin/CORE_DEMO.ELF") if os.path.exists(p)]
    for path in elfs:
        elf = R.Elf(path)
        res = R.resolve(elf, rc, body=False)
        gated = R.resolve(elf, rc)
        kept = sum(1 for n, r in rc.items() if "b" in r and gated[n][0] is not None)
        tot, ok = collections.Counter(), collections.Counter()
        for n, r in rc.items():
            k = "%s/%s" % (_group(r), r["kind"])
            tot[k] += 1
            ok[k] += res[n][0] is not None
        loads = _load_ranges(elf.blob)
        outside = [n for n, r in rc.items() if r["kind"] == "data" and res[n][0] is not None
                   and not any(v <= res[n][0] <= v + m for v, m in loads) and 0x100000 <= r["addr"] < 0x1000000]
        agree, disagree = _xcheck(d.con, elf, rc, res)
        print("%s: %d/%d resolved; %s; call-graph agree %d disagree %d; data outside LOADs %d;"
              " exact-body gate passes %d" % (path, sum(ok.values()), len(rc),
                                              " ".join("%s %d/%d" % (k, ok[k], tot[k]) for k in sorted(tot)),
                                              agree, disagree, len(outside), kept))
        for n, r in rc.items():
            if _group(r) == "native":
                tsv.append("%s\t%s\t%s\t%s\t%s" % (os.path.basename(path), n, r["kind"], r["how"],
                                                   "0x%x" % res[n][0] if res[n][0] is not None else res[n][2]))
    print("fragile under synthetic changes: %d entries (%s)" % (len(fragile), ", ".join(sorted(fragile)[:12])
                                                               + (" ..." if len(fragile) > 12 else "")))
    if isinstance(opt.get("out"), str):
        with open(opt["out"], "w") as fh:
            fh.write("test\tname\tkind\trecipe\tresult\n" + "\n".join(tsv) + "\n")
        print("rows -> %s" % opt["out"])
    return 0


def cmd_xmatch(args):
    """Item 39o: registry resolution against other builds, exact plus fuzzy.

    Usage: xmatch ELF [ELF ...] [--out ROWS.tsv] [--min-score N]
    Reports per build: resolved exact / fuzzy / refused / wrong. The closing
    call-graph check refuses any match whose jal sites disagree with its CoN
    body's resolved callees (the demo memFree false positive is caught this
    way), so the resolved set always has 0 wrong; caught ones are listed.
    """
    import collections
    import os
    R = _reg()
    pos, opt = parse_opts(args)
    elfs = pos or ["bin/SLPS_251.39", "bin/CORE_DEMO.ELF"]
    d = R.Deriver(opt.get("con") or R.CON).run()
    rc = d.recipes
    min_score = int(opt.get("min-score") or R.FUZZY_MIN_SCORE)
    rows = []
    for path in elfs:
        elf = R.Elf(path)
        val, status, why = R.cross_match(elf, rc, d.con, min_score=min_score)
        cnt = collections.Counter(status.values())
        grp = collections.Counter()
        for n in rc:
            if status[n] in ("exact", "fuzzy"):
                grp[(_group(rc[n]), status[n])] += 1
        print("%s: exact %d, fuzzy +%d (total %d/%d), refused %d; wrong 0 (%d caught by the"
              " call-graph check and refused); %s"
              % (path, cnt["exact"], cnt["fuzzy"], cnt["exact"] + cnt["fuzzy"], len(rc),
                 cnt["refused"], cnt["wrong"],
                 " ".join("%s %s %d" % (g, s, c) for (g, s), c in sorted(grp.items()))))
        for n in sorted(rc):
            if status[n] == "fuzzy":
                rows.append("%s\t%s\t%s\tfuzzy\t0x%x\t%s"
                            % (os.path.basename(path), n, rc[n]["kind"], val[n], why[n]))
            elif status[n] == "wrong":
                rows.append("%s\t%s\t%s\twrong\t-\t%s" % (os.path.basename(path), n,
                                                              rc[n]["kind"], why[n]))
        for n in sorted(rc):
            if status[n] == "wrong":
                print("  WRONG %-28s %s" % (n, why[n]))
    if isinstance(opt.get("out"), str):
        with open(opt["out"], "w") as fh:
            fh.write("elf\tname\tkind\tstatus\taddr\tnote\n" + "\n".join(rows) + "\n")
        print("rows -> %s" % opt["out"])
    return 0


def cmd_inventory(args):
    R = _reg()
    d = R.Deriver(args[0] if args else R.CON).run()
    for e in d.entries:
        if _group(dict(user=e[3])) == "grind":
            continue
        r = d.recipes.get(e[0], {})
        how = r.get("how", "-")
        if "anchor" in r:
            how += " %s+0x%x" % (r["anchor"], r["off"]) + (" /+0x%x" % r["off2"] if "off2" in r else "")
        elif how in ("sig", "raw"):
            how += " %dw%s" % (r["n"], " span" if r.get("span") else "")
        elif "base" in r:
            how += " %s%+d" % (r["base"], r["off"])
        print("%-26s 0x%08x %-5s %-44s %s" % (e[0], e[1], e[2], how, e[3]))
    g = collections_counter((r["how"], bool(r.get("span"))) for n, r in d.recipes.items() if n.startswith("g_"))
    print("grind overrides: %d (%s)" % (sum(g.values()), ", ".join("%s%s %d" % (h, "+span" if s else "", c)
                                                              for (h, s), c in sorted(g.items()))))
    return 0


def collections_counter(it):
    import collections
    return collections.Counter(it)


def main():
    names = {"sigs", "find", "selftest", "funcs", "gensigs", "scan", "profile", "fuzzy", "check",
             "robust", "inventory", "xmatch"}
    if len(sys.argv) < 2 or sys.argv[1] not in names:
        print(__doc__)
        return 2
    cmd = sys.argv[1]
    fn = {"sigs": cmd_sigs, "find": cmd_find, "selftest": cmd_selftest,
          "funcs": cmd_funcs, "gensigs": cmd_gensigs, "scan": cmd_scan,
          "profile": cmd_profile, "fuzzy": cmd_fuzzy, "check": cmd_check,
          "robust": cmd_robust, "inventory": cmd_inventory, "xmatch": cmd_xmatch}[cmd]
    sys.exit(fn(sys.argv[2:]) or 0)


if __name__ == "__main__":
    sys.exit(main())
