#!/usr/bin/env python3
"""Fail if a release archive (or folder) holds anything derived from the game (item 47c).

usage: release_check.py ARCHIVE|DIR [--elf bin/disc/SLUS_205.65] [--src-root .]
Exit 0: clean. Exit 1: findings printed. Exit 2: bad arguments.
"""
import argparse
import io
import re
import struct
import sys
import tarfile
import zipfile
from pathlib import Path

GEN_NAME = re.compile(r"(_0x[0-9a-fA-F]{5,8}|^sub_[0-9A-Fa-f]{6,8})\.(cpp|cc|cxx|c|h|o|obj)$")
GEN_BODY = re.compile(rb"void [A-Za-z_][A-Za-z0-9_]*_0x[0-9a-f]{5,8}\(uint8_t\* ?rdram, R5900Context\* ?ctx, "
                      rb"PS2Runtime \*runtime\)\s*\{")
GEN_TABLE = re.compile(rb"g_ps2RecompiledFunctionTable\[\d+\] = ")
DISC_NAME = re.compile(r"(^|/)(SYSTEM\.CNF|S[LC][UEPK][SM]_\d{3}\.\d{2}|[^/]*\.(ESF|GOB|IRX|ISO|PSS|VAG|"
                       r"ELF|BIN|CUE|MDF|NRG|PSU|PS2|MAX|GCDA))$", re.IGNORECASE)
OBJ_NAME = re.compile(r"\.(o|obj|a|lib)$", re.IGNORECASE)
TOKEN = re.compile(rb"[A-Za-z_][A-Za-z0-9_]{11,}")
# Files the repo itself commits that name the ELF: hashes and hook addresses only.
ALLOWED = re.compile(r"(^|/)(profiles/S[LC][UE]S_\d{3}\.\d{2}\.json|tools/games\.json|sdk/lib/[^/]+\.dll\.a)$")
ELF_GRAM = 8
MIN_RUN = 48
MIN_DATA_RUN = 4096
GAME_SYM = re.compile(rb"^[A-Za-z][A-Za-z0-9_]*__[0-9FCQt]")


def public_tables():
    """Algorithm constants any program may share with the ELF (CRC-32, MD5, SHA-256, base64)."""
    import math
    crc = []
    for i in range(256):
        c = i
        for _ in range(8):
            c = (c >> 1) ^ 0xEDB88320 if c & 1 else c >> 1
        crc.append(c)
    crc_be = []
    for i in range(256):
        c = i << 24
        for _ in range(8):
            c = ((c << 1) ^ 0x04C11DB7) & 0xFFFFFFFF if c & 0x80000000 else (c << 1) & 0xFFFFFFFF
        crc_be.append(c)
    md5 = [int(abs(math.sin(i + 1)) * 2 ** 32) & 0xFFFFFFFF for i in range(64)]
    primes = [p for p in range(2, 312) if all(p % d for d in range(2, int(p ** 0.5) + 1))][:64]
    sha256 = [int((p ** (1 / 3) % 1) * 2 ** 32) for p in primes]
    b64 = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
    return [struct.pack("<256I", *crc), struct.pack("<256I", *crc_be), struct.pack(">256I", *crc_be),
            struct.pack("<64I", *md5), struct.pack("<64I", *sha256), b64]


def is_public(chunk, tables):
    return any(chunk[8:-8] in t or (t[8:-8] in chunk and len(chunk) <= len(t) + 16) for t in tables)


def elf_symbols(data):
    """Names of the ELF's symbols (32-bit little endian MIPS)."""
    if data[:4] != b"\x7fELF":
        return set()
    shoff, = struct.unpack_from("<I", data, 0x20)
    shentsize, shnum = struct.unpack_from("<HH", data, 0x2E)
    secs = [struct.unpack_from("<IIIIIIIIII", data, shoff + i * shentsize) for i in range(shnum)]
    names = set()
    for s in secs:
        if s[1] != 2:  # SHT_SYMTAB
            continue
        strtab = secs[s[6]]
        for off in range(s[4], s[4] + s[5], 16):
            name_off = struct.unpack_from("<I", data, off)[0]
            end = data.index(b"\0", strtab[4] + name_off)
            names.add(data[strtab[4] + name_off:end])
    return names


def elf_sections(data):
    """(flags, file offset, size) of each allocated, file-backed section."""
    if data[:4] != b"\x7fELF":
        return []
    shoff, = struct.unpack_from("<I", data, 0x20)
    shentsize, shnum = struct.unpack_from("<HH", data, 0x2E)
    out = []
    for i in range(shnum):
        s = struct.unpack_from("<IIIIIIIIII", data, shoff + i * shentsize)
        if s[1] != 8 and s[5] and s[4] + s[5] <= len(data) and (s[2] & 0x6):  # not NOBITS; alloc or exec
            out.append((s[2], s[4], s[4] + s[5]))
    return out


def elf_file_ranges(data):
    return [(lo, hi) for _, lo, hi in elf_sections(data)]


def elf_code_ranges(data):
    # .srs is write+alloc+exec but holds library data (OpenSSL tables), so it counts as data.
    return [(lo, hi) for flags, lo, hi in elf_sections(data) if flags & 0x4 and (flags & 0x3) != 0x3]


def function_addresses(data):
    addrs = set()
    if data[:4] != b"\x7fELF":
        return addrs
    shoff, = struct.unpack_from("<I", data, 0x20)
    shentsize, shnum = struct.unpack_from("<HH", data, 0x2E)
    for i in range(shnum):
        s = struct.unpack_from("<IIIIIIIIII", data, shoff + i * shentsize)
        if s[1] != 2:
            continue
        for off in range(s[4], s[4] + s[5], 16):
            value, size, info = struct.unpack_from("<IIB", data, off + 4)
            if info & 0xF == 2 and size >= 16:  # STT_FUNC
                addrs.add(value)
    return addrs


def source_tokens(root):
    toks = set()
    for d in ("src", "hosts", "include", "tools", "vendor/PS2Recomp/ps2xRuntime", "vendor/PS2Recomp/ps2xIOP",
              "profiles", "configs"):
        for p in (root / d).rglob("*"):
            if p.is_file() and p.suffix in (".cpp", ".h", ".hpp", ".c", ".py", ".json", ".toml", ".inl"):
                try:
                    toks.update(TOKEN.findall(p.read_bytes()))
                except OSError:
                    pass
    return toks


class ElfIndex:
    """8-byte grams of the ELF at 8-aligned offsets; a shared run of 15+ bytes holds one of them."""

    def __init__(self, data):
        self.data = data
        self.grams = {}
        self.code = elf_code_ranges(data)
        for lo, hi in elf_file_ranges(data):
            for off in range(lo - lo % ELF_GRAM, hi - ELF_GRAM + 1, ELF_GRAM):
                g = data[off:off + ELF_GRAM]
                if len(set(g)) >= 5:
                    self.grams.setdefault(struct.unpack("<Q", g)[0], off)

    def min_run(self, elf_off):
        """Code (MIPS, VU) must not appear at all; data may share library tables up to MIN_DATA_RUN."""
        return MIN_RUN if any(lo <= elf_off < hi for lo, hi in self.code) else MIN_DATA_RUN

    def runs(self, blob):
        """Byte runs of at least MIN_RUN shared with the ELF, as (blob offset, length)."""
        hits = set()
        for shift in range(ELF_GRAM):
            n = (len(blob) - shift) // ELF_GRAM
            for i in range(0, max(n, 0), 1 << 20):
                m = min(n - i, 1 << 20)
                hits |= self.grams.keys() & set(struct.unpack_from(f"<{m}Q", blob, shift + i * ELF_GRAM))
        found = []
        covered = set()
        tables = public_tables()
        for v in hits:
            g = struct.pack("<Q", v)
            e = self.grams[v]
            start = blob.find(g)
            while start >= 0 and len(found) <= 20:
                a, b = start, e
                while a > 0 and b > 0 and blob[a - 1] == self.data[b - 1]:
                    a -= 1
                    b -= 1
                n2 = 0
                while a + n2 < len(blob) and b + n2 < len(self.data) and blob[a + n2] == self.data[b + n2]:
                    n2 += 1
                if n2 >= self.min_run(b) and a not in covered:
                    covered.add(a)
                    if not is_public(blob[a:a + n2], tables):
                        found.append((a, n2))
                start = blob.find(g, start + 1)
        return found


def members(path):
    """(name, bytes) for every file in a folder, zip or tar, recursing into nested zips."""
    def from_zip(z, prefix):
        for info in z.infolist():
            if info.is_dir():
                continue
            data = z.read(info)
            name = prefix + info.filename
            yield name, data
            if info.filename.lower().endswith(".zip"):
                yield from from_zip(zipfile.ZipFile(io.BytesIO(data)), name + "!/")

    if path.is_dir():
        for p in sorted(path.rglob("*")):
            if p.is_file():
                data = p.read_bytes()
                name = p.relative_to(path).as_posix()
                yield name, data
                if p.suffix.lower() == ".zip":
                    yield from from_zip(zipfile.ZipFile(io.BytesIO(data)), name + "!/")
    elif zipfile.is_zipfile(path):
        yield from from_zip(zipfile.ZipFile(path), "")
    elif tarfile.is_tarfile(path):
        with tarfile.open(path) as t:
            for m in t.getmembers():
                if m.isfile():
                    yield m.name, t.extractfile(m).read()
    else:
        raise SystemExit(f"release_check: {path} is not a folder, zip or tar")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("archive")
    ap.add_argument("--elf", default="bin/disc/SLUS_205.65", help="the game ELF (for symbol and byte checks)")
    ap.add_argument("--src-root", default=str(Path(__file__).resolve().parent.parent))
    ap.add_argument("--max-addrs", type=int, default=3000,
                    help="distinct ELF function addresses one file may hold as 32-bit values")
    a = ap.parse_args()
    archive = Path(a.archive)
    if not archive.exists():
        print(f"release_check: {archive} does not exist")
        return 2
    elf_path = Path(a.elf)
    elf = elf_path.read_bytes() if elf_path.is_file() else b""
    if not elf:
        print(f"release_check: warning: {elf_path} not found, symbol and byte checks skipped")
    ours = source_tokens(Path(a.src_root)) if elf else set()
    game_syms = {s for s in elf_symbols(elf) if GAME_SYM.match(s) and len(s) >= 12} - ours if elf else set()
    addrs = function_addresses(elf)
    index = ElfIndex(elf) if elf else None
    findings = []
    n_files = total = 0
    for name, data in members(archive):
        n_files += 1
        total += len(data)
        base = name.rsplit("/", 1)[-1]
        if ALLOWED.search(name):
            continue
        if GEN_NAME.search(base):
            findings.append(f"{name}: generated-code file name")
        if DISC_NAME.search(name):
            findings.append(f"{name}: disc, save or profile-data file name")
        if OBJ_NAME.search(base):
            findings.append(f"{name}: object file or static library")
        if GEN_BODY.search(data) or GEN_TABLE.search(data):
            findings.append(f"{name}: contains recompiled function bodies or the generated function table")
        if game_syms:
            hit = game_syms.intersection(TOKEN.findall(data))
            if hit:
                some = ", ".join(sorted(h.decode("latin1") for h in hit)[:5])
                findings.append(f"{name}: {len(hit)} game symbol name(s), e.g. {some}")
        if addrs and len(data) >= 4:
            seen = set()
            for shift in range(4):
                n = (len(data) - shift) // 4
                for i in range(0, n, 1 << 20):
                    m = min(n - i, 1 << 20)
                    seen.update(addrs.intersection(struct.unpack_from(f"<{m}I", data, shift + i * 4)))
            if len(seen) > a.max_addrs:
                findings.append(f"{name}: {len(seen)} distinct game function addresses as 32-bit values "
                                f"(compiled game code?)")
        if index:
            runs = index.runs(data)
            if runs:
                off, n = max(runs, key=lambda r: r[1])
                findings.append(f"{name}: {len(runs)} byte run(s) shared with the ELF, longest {n} bytes "
                                f"at offset {off}")
    print(f"release_check: {n_files} files, {total / 2 ** 20:.1f} MB scanned in {archive}")
    if findings:
        for f in findings:
            print("  FAIL " + f)
        print(f"release_check: FAIL ({len(findings)} finding(s))")
        return 1
    print("release_check: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
