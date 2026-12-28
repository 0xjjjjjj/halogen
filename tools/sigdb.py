#!/usr/bin/env python3
"""Signature database for halogen's hard-coded engine hooks (queue item 31a).

A signature is the first N instruction words of a function with relocated fields
masked out, so it can be searched for in another ELF from the same engine.

Masked fields (those that encode absolute addresses and change between games):
  - j / jal: the 26-bit target field (absolute jump address).
  - lui rt, imm: the 16-bit immediate (upper half of an absolute address).
Kept fields: $gp-relative load/store offsets and branch offsets are relative to
the instruction or $gp, so they survive a re-layout of the code segment.

Usage:
  sigdb.py selftest [ELF]              check every hook below matches exactly once
  sigdb.py sigs ELF [ADDR ...]         emit signatures for addresses (or all hooks)
  sigdb.py find ELF SIGFILE            scan ELF, report matches per signature line

SIGFILE lines: ADDR<TAB>NAME<TAB>WORD WORD ...  (words already masked).
"""
import struct
import sys

# Hooked functions: guest address -> name (from `nm bin/disc/SLUS_205.65`).
# Sources: src/load_save.cpp (kRunFrontEnd, kRunBrowser, kLoadGameBrowser),
# src/native/engine_draw.cpp (kDrawAddToList, kDrawWaitFinished),
# src/native/native_iop.cpp (kBindRpc, kCallRpc).
# The kRet* constants in engine_draw.cpp are return addresses compared against
# $ra at runtime, not function entries; they have no signature of their own.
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
    elf, sigfile = args[0], args[1]
    segs = parse_elf(elf)
    bad = 0
    with open(sigfile) as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            addr, name, words = line.split("\t")
            sig = [int(w, 16) for w in words.split()]
            hits = find(segs, sig)
            want = int(addr, 0)
            tag = "OK" if hits == [want] else "MISMATCH"
            if tag != "OK":
                bad += 1
            print("%s 0x%08x %-55s %d hit(s): %s" %
                  (tag, want, name, len(hits),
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


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ("sigs", "find", "selftest"):
        print(__doc__)
        return 2
    cmd = sys.argv[1]
    fn = {"sigs": cmd_sigs, "find": cmd_find, "selftest": cmd_selftest}[cmd]
    sys.exit(fn(sys.argv[2:]) or 0)


if __name__ == "__main__":
    main()
