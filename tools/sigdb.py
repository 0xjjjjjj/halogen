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
  profile ELF [--out DIR]        write profiles/<ELF name>.json: hook name ->
                                 address resolved by signature (item 31d).
                                 Names and addresses only (game-data rule).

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

# Item 31d: the named EE hooks whose addresses halogen hard-codes. Each is
# resolved in a target ELF by scanning for its signature (12 words) and taking
# a unique match; ambiguous or absent hooks are reported and left out of the
# JSON (the C++ loader reports them as missing). The comment on each line names
# the hard-coded constant src/ that the profile would eventually replace.
PROFILE_HOOKS = (
    ("drawAddToList",        0x15EB80),  # src/native/engine_draw.cpp kDrawAddToList
    ("drawWaitFinished",     0x15FAA0),  # src/native/engine_draw.cpp kDrawWaitFinished
    ("runFrontEnd",          0x1C8098),  # src/load_save.cpp kRunFrontEnd
    ("runBrowser",           0x253F40),  # src/load_save.cpp kRunBrowser
    ("MC_LoadGameBrowser",   0x25AD38),  # src/load_save.cpp kLoadGameBrowser
    ("sceSifBindRpc",        0x2D80A0),  # src/native/native_iop.cpp kBindRpc
    ("sceSifCallRpc",        0x2D8270),  # src/native/native_iop.cpp kCallRpc
    ("engineFrameEnd",       0x190A48),  # src/native/fps_mode.cpp kFrameEnd
    ("worldTransformFrustum", 0x177A48), # src/native/draw_distance.cpp kTransform
)

# Water: the VU1 program slot 0x1c0 (vendor ps2_vu1_core.cpp native-list
# default). Not an EE address: 31c showed 13 native slots share ovlytab page-0
# blob vu_blob1_vuoff0, so the slot has no one-to-one signature. Carried as a
# constant; the page-0 blob's presence in the ELF is checked and reported.
WATER_SLOT = 0x1C0
WATER_BLOB_ADDR = 0x31B7A0  # vu_blob1_vuoff0 source (.vutext), docs/engine-signatures.md

# Item 31f: extra signature anchors, resolved exactly like hooks but installed
# by no C++ module. They exist only so PROFILE_DATA can name an anchor whose
# instruction materialises a guest DATA address. Both are unique in CoN.
PROFILE_ANCHORS = (
    ("engineSetVideoMode", 0x1913A0),  # sole writer of the fps mode words
    ("worldSetFrustum", 0x177810),     # materialises the frustum planes buffer
)

# Item 31f: guest DATA addresses halogen uses, derived from code instead of
# hard-coded. Each row: (JSON name, anchor name, byte offset of the instruction
# inside the anchor, form, expected CoN address). The profile decodes the
# instruction in the TARGET ELF at that anchor+offset:
#   "gp"  : a $gp-relative load/store/addi(u); address = target _gp + sx16(imm)
#   "abs" : lui rt,hi at offset, addiu/addi/ori rt,lo at offset+4; the pair is
#           the absolute address itself (survives any re-layout).
# When the resolved anchor sits at its CoN address (generating from CoN itself)
# the decoded value must equal the expected constant - a built-in self-check.
PROFILE_DATA = (
    ("engineDisable30fps",  "engineSetVideoMode", 0x00,  "gp",  0x48441C),
    ("fullFrameMode",       "engineFrameEnd",     0x98,  "gp",  0x4843E4),
    ("trippleBufferMode",   "engineSetVideoMode", 0x28,  "gp",  0x4843E0),
    ("videoModeMirror",     "engineSetVideoMode", 0x20,  "gp",  0x484474),
    ("switchToHalfCounter", "engineFrameEnd",     0xB0,  "gp",  0x48446C),
    ("menuNm",              "runFrontEnd",        0x120, "gp",  0x484BA0),
    ("menu",                "runFrontEnd",        0x604, "gp",  0x484BA4),
    ("attemptLoadGame",     "runFrontEnd",        0xE50, "gp",  0x486AF0),
    ("browserSlot",         "runBrowser",         0x394, "gp",  0x486C48),
    ("sortedDir",           "runBrowser",         0x1740, "abs", 0x7F7D40),
    ("frustumPlanes",       "worldSetFrustum",    0x88,  "abs", 0x6EB9B0),
)

# Item 31f: ELF-linker symbols that are addresses too (both ABS in CoN's
# symtab; `nm` shows them). Read straight from the target's symbol table.
SYMBOL_DATA = (
    ("_gp", 0x4879F0),   # $gp value start_skip_init installs
    ("_end", 0x8EC91C),  # SetupHeap base
)

PROFILE_GP_CON = 0x4879F0  # CoN's _gp, only used to decode "gp" forms on CoN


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
    """Zero out fields that encode absolute addresses."""
    op = word >> 26
    if op in (0x02, 0x03):            # j / jal: absolute target
        return word & ~0x03FFFFFF
    if op == 0x0F and (word >> 21) & 0x1F == 0x1F:  # lui rt, imm
        return word & 0xFFC0FFFF      # keep op/rs/rt, zero the immediate
    return word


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
            return [mask_word(w) for w in words]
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
        self.segs = []          # [(base addr, array of masked words)]
        self.by_first = {}
        for vaddr, data in segs:
            n = len(data) // 4
            if not n:
                continue
            words = array("I", (mask_word(w) for w in struct.unpack_from("<%dI" % n, data, 0)))
            self.segs.append((vaddr, words))
            add, base = self.by_first, vaddr
            for i, w in enumerate(words):
                add.setdefault(w, []).append(base + 4 * i)

    def word(self, addr):
        """Masked word at addr, or None when the address is outside the code."""
        for base, words in self.segs:
            off = (addr - base) // 4
            if 0 <= off < len(words):
                return words[off]
        return None

    def matches(self, sig):
        """Addresses whose first len(sig) masked words equal sig."""
        hits = []
        rest = [mask_word(w) for w in sig[1:]]
        for addr in self.by_first.get(mask_word(sig[0]), ()):
            for base, words in self.segs:
                off = (addr - base) // 4
                if 0 <= off and off + len(rest) < len(words):
                    if all(words[off + 1 + i] == w for i, w in enumerate(rest)):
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
    return 1 if bad else 0


def cmd_profile(args):
    """Write profiles/<ELF name>.json: hook name -> address (item 31d).

    Each EE hook is resolved by scanning the ELF for its CoN signature and
    taking a unique match; unresolved hooks are reported on stdout and left out
    of the JSON. The water VU slot is a constant (see WATER_SLOT); the page-0
    blob that 13 slots share is looked up to say whether that family is present.
    Game-data rule: the JSON holds names and addresses only, never code words.
    """
    pos, opt = parse_opts(args)
    elf = pos[0] if pos else "bin/disc/SLUS_205.65"
    outdir = opt.get("out") if isinstance(opt.get("out"), str) else "profiles"
    with open(elf, "rb") as fh:
        blob = fh.read()
    segs = parse_elf(elf)
    searcher = Searcher(segs)
    entries, unresolved = {}, []
    resolved_addr = {}   # name -> address in this ELF (hooks and anchors)
    con_addr = dict(PROFILE_HOOKS)
    con_addr.update(PROFILE_ANCHORS)
    for name, addr in PROFILE_HOOKS:
        if not _in_segment(segs, addr):
            unresolved.append((name, "address 0x%x not in this ELF" % addr))
            continue
        hits = searcher.matches(signature(segs, addr, 12))
        if len(hits) == 1:
            entries[name] = hits[0]
            resolved_addr[name] = hits[0]
        else:
            unresolved.append((name, "%d signature hit(s)%s"
                               % (len(hits), ": " + ", ".join("0x%x" % h for h in hits[:6])
                                  if hits else "")))
    # Item 31f anchors: resolved the same way, but kept out of the hook count
    # (they are resolution anchors, not install points).
    anchors = {}
    for name, addr in PROFILE_ANCHORS:
        if not _in_segment(segs, addr):
            unresolved.append((name + " (anchor)", "address 0x%x not in this ELF" % addr))
            continue
        hits = searcher.matches(signature(segs, addr, 12))
        if len(hits) == 1:
            anchors[name] = hits[0]
            resolved_addr[name] = hits[0]
        else:
            unresolved.append((name + " (anchor)", "%d signature hit(s)%s"
                               % (len(hits), ": " + ", ".join("0x%x" % h for h in hits[:6])
                                  if hits else "")))
    # Item 31f data addresses: decode the instruction each anchor materialises.
    gp_val = read_symbol(blob, "_gp")
    data_ok = 0
    for name, anchor, off, form, expect in PROFILE_DATA:
        if anchor not in resolved_addr:
            unresolved.append((name, "anchor %s unresolved" % anchor))
            continue
        aaddr = resolved_addr[anchor]
        words = read_words(segs, aaddr + off, 2)
        val, why = decode_data(words[0], words[1], form,
                               gp_val if gp_val is not None else PROFILE_GP_CON)
        if val is None:
            unresolved.append((name, "%s at %s+0x%x: %s" % (form, anchor, off, why)))
            continue
        if aaddr == con_addr[anchor] and val != expect:
            # generating from CoN itself: the decode must reproduce the constant
            unresolved.append((name, "SELF-CHECK FAILED: decoded 0x%x at %s(0x%x)+0x%x, expected 0x%x"
                               % (val, anchor, aaddr, off, expect)))
            continue
        entries[name] = val
        data_ok += 1
    # Item 31f linker symbols (_gp, _end): read from the target's symtab.
    sym_ok = 0
    for name, _expect in SYMBOL_DATA:
        v = read_symbol(blob, name)
        if v is None or v == 0 or v > 0xFFFFFFFF:
            unresolved.append((name, "symbol not found in symtab"))
            continue
        entries[name] = v
        sym_ok += 1
    # Water family check: the page-0 blob (vu_blob1_vuoff0) signature.
    water_hits = searcher.matches(signature(segs, WATER_BLOB_ADDR, 12)) \
        if _in_segment(segs, WATER_BLOB_ADDR) else []
    entries["vuWaterProgram"] = WATER_SLOT
    import os
    os.makedirs(outdir, exist_ok=True)
    out = os.path.join(outdir, os.path.basename(elf) + ".json")
    kv = ['  "%s": %d,' % (k, v) for k, v in entries.items()]
    doc = "{\n" + "\n".join(['  "elf": "%s",' % os.path.basename(elf),
                              '  "generated_by": "tools/sigdb.py profile'
                              ' (names and addresses only)",'] + kv).rstrip(",") + "\n}\n"
    with open(out, "w") as fh:
        fh.write(doc)
    n_hook_ok = sum(1 for name, _a in PROFILE_HOOKS if name in entries)
    print("%s -> %s: %d/%d hooks, %d/%d data addresses, %d/%d symbols, %d/%d anchors"
          % (elf, out, n_hook_ok, len(PROFILE_HOOKS), data_ok, len(PROFILE_DATA),
             sym_ok, len(SYMBOL_DATA), len(anchors), len(PROFILE_ANCHORS)))
    for name, why in unresolved:
        print("  UNRESOLVED %-22s %s" % (name, why))
    print("  vuWaterProgram = 0x%x (constant); page-0 blob vu_blob1_vuoff0: %d hit(s)%s"
          % (WATER_SLOT, len(water_hits),
             "" if water_hits else "  <-- family not found in this ELF"))
    return 1 if unresolved else 0


def main():
    names = {"sigs", "find", "selftest", "funcs", "gensigs", "scan", "profile"}
    if len(sys.argv) < 2 or sys.argv[1] not in names:
        print(__doc__)
        return 2
    cmd = sys.argv[1]
    fn = {"sigs": cmd_sigs, "find": cmd_find, "selftest": cmd_selftest,
          "funcs": cmd_funcs, "gensigs": cmd_gensigs, "scan": cmd_scan,
          "profile": cmd_profile}[cmd]
    sys.exit(fn(sys.argv[2:]) or 0)


if __name__ == "__main__":
    sys.exit(main())
