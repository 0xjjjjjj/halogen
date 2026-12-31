#!/usr/bin/env python3
"""halogen-setup: build the game module from your own Champions of Norrath disc.

usage: halogen_setup.py DISC [--install DIR] [--jobs N] [--cxx PATH] [--no-download]
"""
import argparse
import concurrent.futures
import hashlib
import json
import os
import platform
import re
import shutil
import struct
import subprocess
import sys
import time
import urllib.request
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from extract_layer1 import SECTOR, walk  # noqa: E402

UNITY_BATCH = 50
LLVM_MINGW = {
    "name": "llvm-mingw-20261215-ucrt-x86_64",
    "url": "https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/"
           "llvm-mingw-20261215-ucrt-x86_64.zip",
    "sha256": "3a8a99a53ba23f48e8f9c41214e3170a97aeb1b0b7d9dd2eb4e2c514669a2797",
}
T0 = time.time()


class SetupError(Exception):
    pass


def log(msg):
    print(f"[setup {time.time() - T0:7.1f}s] {msg}", flush=True)


def fmt_secs(s):
    return f"{int(s // 60)} min {s % 60:.0f} s" if s >= 60 else f"{s:.1f} s"


# ---------------------------------------------------------------- disc input

class IsoImage:
    """An ISO9660 image, with the second layer of a DVD-9 when there is one."""

    def __init__(self, path):
        self.path = path
        self.f = open(path, "rb")
        self.layers = [self._layer(0)]
        self.f.seek(16 * SECTOR)
        pvd0 = self.f.read(SECTOR)
        base = struct.unpack_from("<I", pvd0, 80)[0] - 16
        if base > 0 and os.path.getsize(path) > (base + 17) * SECTOR:
            self.f.seek((base + 16) * SECTOR)
            if self.f.read(SECTOR)[1:6] == b"CD001":
                self.layers.append(self._layer(base))

    def _layer(self, base):
        self.f.seek((base + 16) * SECTOR)
        pvd = self.f.read(SECTOR)
        if pvd[1:6] != b"CD001":
            raise SetupError(f"{self.path}: not an ISO9660 image (no volume descriptor)")
        root = pvd[156:190]
        files = []
        walk(self.f, base, struct.unpack_from("<I", root, 2)[0], struct.unpack_from("<I", root, 10)[0],
             "", files)
        return {rel.upper(): (rel, lsn, size) for rel, lsn, size in files}

    def read(self, layer, name):
        _, lsn, size = self.layers[layer][name.upper()]
        self.f.seek(lsn * SECTOR)
        return self.f.read(size)

    def extract(self, layer, dest):
        count = total = 0
        for rel, lsn, size in self.layers[layer].values():
            out = dest.joinpath(*rel.split("/"))
            out.parent.mkdir(parents=True, exist_ok=True)
            if out.is_file() and out.stat().st_size == size:
                count += 1
                total += size
                continue
            self.f.seek(lsn * SECTOR)
            left = size
            with open(out, "wb") as w:
                while left:
                    chunk = self.f.read(min(left, 1 << 22))
                    if not chunk:
                        raise SetupError(f"short read in {rel}: the image is truncated")
                    w.write(chunk)
                    left -= len(chunk)
            count += 1
            total += size
        return count, total


def boot_elf_name(system_cnf):
    m = re.search(rb"BOOT2\s*=\s*cdrom0:\\?([^;\r\n]+)", system_cnf)
    if not m:
        raise SetupError("SYSTEM.CNF has no BOOT2 line: not a PS2 game disc")
    return m.group(1).decode("latin1").strip().lstrip("\\")


def identify(elf_bytes, games):
    sha1 = hashlib.sha1(elf_bytes).hexdigest()
    for g in games:
        if g["sha1"] == sha1:
            return g, sha1
    return None, sha1


# ---------------------------------------------------------------- toolchain

def run(argv, **kw):
    return subprocess.run(argv, capture_output=True, text=True, **kw)


def probe_cxx(cxx):
    try:
        r = run([cxx, "-dM", "-E", "-x", "c++", "-include", "cstddef", "-"], input="", timeout=60)
    except (OSError, subprocess.TimeoutExpired):
        return None
    if r.returncode != 0:
        return None
    macros = r.stdout
    return {
        "libcxx": "_LIBCPP_VERSION" in macros,
        "windows": "_WIN32" in macros,
        "mingw": "__MINGW32__" in macros,
        "clang": "__clang__" in macros,
    }


def find_windows_cxx(install, args):
    tried = []
    local = install / "toolchain" / LLVM_MINGW["name"] / "bin" / "clang++.exe"
    names = [args.cxx] if args.cxx else [str(local), "x86_64-w64-mingw32-clang++", "clang++"]
    for c in names:
        exe = c if os.path.isfile(c) else shutil.which(c)
        if not exe:
            continue
        p = probe_cxx(exe)
        tried.append(f"{exe}: {p}")
        if p and p["windows"] and p["mingw"] and p["libcxx"]:
            return exe
    if args.cxx:
        raise SetupError(f"{args.cxx} is not an llvm-mingw clang++ (needs libc++ and the mingw target). "
                         "MSVC and gcc-mingw cannot build a module for this host exe.")
    if args.no_download:
        raise SetupError("no llvm-mingw compiler found and --no-download given; tried: " + "; ".join(tried))
    fetch_llvm_mingw(install)
    if not local.is_file():
        raise SetupError(f"llvm-mingw extracted, but {local} is missing")
    return str(local)


def fetch_llvm_mingw(install):
    dest = install / "toolchain"
    dest.mkdir(parents=True, exist_ok=True)
    zpath = dest / (LLVM_MINGW["name"] + ".zip")
    if not zpath.is_file() or sha256_file(zpath) != LLVM_MINGW["sha256"]:
        log(f"downloading {LLVM_MINGW['url']} (about 190 MB)")
        part = zpath.with_suffix(".part")
        with urllib.request.urlopen(LLVM_MINGW["url"], timeout=120) as r, open(part, "wb") as w:
            shutil.copyfileobj(r, w, 1 << 20)
        got = sha256_file(part)
        if got != LLVM_MINGW["sha256"]:
            part.unlink()
            raise SetupError(f"llvm-mingw download has SHA-256 {got}, expected {LLVM_MINGW['sha256']}")
        part.replace(zpath)
    log("SHA-256 verified; extracting llvm-mingw")
    with zipfile.ZipFile(zpath) as z:
        root = dest.resolve()
        for m in z.infolist():
            target = (dest / m.filename).resolve()
            if root not in target.parents and target != root:
                raise SetupError(f"unsafe path in llvm-mingw zip: {m.filename}")
        z.extractall(dest)
    zpath.unlink()


def find_unix_cxx(args):
    names = [args.cxx] if args.cxx else ["c++", "g++", "clang++"]
    if sys.platform == "darwin" and not args.cxx:
        r = run(["xcrun", "-f", "clang++"])
        if r.returncode == 0:
            names.insert(0, r.stdout.strip())
    for c in names:
        exe = c if os.path.isfile(c) else shutil.which(c)
        if exe and probe_cxx(exe):
            return exe
    hint = "install the Xcode command line tools (xcode-select --install)" if sys.platform == "darwin" \
        else "install g++ or clang++ (e.g. apt install g++)"
    raise SetupError("no C++ compiler found: " + hint)


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def default_jobs():
    cpus = os.cpu_count() or 2
    mem_gb = 0
    try:
        if sys.platform == "win32":
            import ctypes

            class MemStatus(ctypes.Structure):
                _fields_ = [("len", ctypes.c_ulong), ("load", ctypes.c_ulong),
                            ("total", ctypes.c_ulonglong), ("avail", ctypes.c_ulonglong),
                            ("tp", ctypes.c_ulonglong), ("ap", ctypes.c_ulonglong),
                            ("tv", ctypes.c_ulonglong), ("av", ctypes.c_ulonglong),
                            ("ext", ctypes.c_ulonglong)]
            ms = MemStatus()
            ms.len = ctypes.sizeof(ms)
            ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(ms))
            mem_gb = ms.total / 2 ** 30
        else:
            mem_gb = os.sysconf("SC_PAGE_SIZE") * os.sysconf("SC_PHYS_PAGES") / 2 ** 30
    except (OSError, ValueError, AttributeError):
        mem_gb = 8
    return max(1, min(cpus, 16, int(mem_gb // 2.5)))


# ---------------------------------------------------------------- build steps

def recompile(release, game, elf_path, gen_dir):
    exe = release / "recomp" / ("ps2_recomp.exe" if sys.platform == "win32" else "ps2_recomp")
    cfg_src = release / "recomp" / game["config"]
    if not exe.is_file():
        raise SetupError(f"recompiler missing: {exe}")
    text = cfg_src.read_text()
    text = re.sub(r"(?m)^input\s*=.*$", f"input = '{elf_path.as_posix()}'", text, count=1)
    text = re.sub(r"(?m)^output\s*=.*$", f"output = '{gen_dir.as_posix()}/'", text, count=1)
    if gen_dir.exists():
        shutil.rmtree(gen_dir)
    gen_dir.mkdir(parents=True)
    cfg = gen_dir.parent / "recomp.toml"
    cfg.write_text(text)
    r = run([str(exe), str(cfg)])
    (gen_dir.parent / "recomp.log").write_text(r.stdout + r.stderr)
    if r.returncode != 0:
        raise SetupError(f"recompiler failed (rc {r.returncode}); see {gen_dir.parent / 'recomp.log'}")
    n = len(list(gen_dir.glob("*.cpp")))
    if n < 1000:
        raise SetupError(f"recompiler wrote only {n} files; see {gen_dir.parent / 'recomp.log'}")
    return n


def module_flags(rel, target):
    sdk = release_sdk(rel)
    inc = [sdk / "include", sdk / "include" / "ps2xRuntime", sdk / "include" / "ps2xRuntime-kernel",
           sdk / "include" / "ps2xIOP"]
    flags = ["-std=gnu++20", "-O1", "-fwrapv", "-fno-strict-aliasing", "-w", "-DNDEBUG"]
    if platform.machine().lower() in ("arm64", "aarch64"):
        flags += ["-ffp-contract=off", "-DUSE_SSE2NEON", "-DSSE2NEON_PRECISE_MINMAX=1"]
    else:
        flags += ["-msse4.1"]
    if target != "windows":
        flags += ["-fPIC"]
        if target == "linux":
            flags += ["-fno-semantic-interposition"]
    return flags, [f"-I{p}" for p in inc]


def release_sdk(rel):
    return rel / "sdk"


def compile_module(rel, meta, cxx, gen_dir, build, jobs, game, sha1):
    target = meta["target"]
    flags, incs = module_flags(rel, target)
    incs = incs + [f"-I{gen_dir}"]
    sources = sorted(gen_dir.glob("*.cpp"))
    unity = build / "unity"
    objs_dir = build / "obj"
    unity.mkdir(parents=True, exist_ok=True)
    objs_dir.mkdir(parents=True, exist_ok=True)
    jobs_list = []
    weight = {}
    for i in range(0, len(sources), UNITY_BATCH):
        batch = sources[i:i + UNITY_BATCH]
        u = unity / f"unity_{i // UNITY_BATCH}.cpp"
        u.write_text("".join(f'#include "{p.as_posix()}"\n' for p in batch))
        weight[u] = sum(p.stat().st_size for p in batch)
        jobs_list.append((u, objs_dir / (u.stem + ".o"), []))
    entry = release_sdk(rel) / "src" / "module_entry.cpp"
    defs = [f'-DHALOGEN_GAME_NAME="{game["elf"]}"', f'-DHALOGEN_GAME_ELF_SHA1="{sha1}"']
    jobs_list.append((entry, objs_dir / "module_entry.o", defs))
    # Biggest units first, so the long poles do not start last.
    jobs_list.sort(key=lambda j: -weight.get(j[0], 0))
    log(f"compiling {len(jobs_list)} units with {jobs} jobs ({Path(cxx).name})")
    done = [0]
    t_start = time.time()

    def one(job):
        src, obj, extra = job
        r = run([cxx] + flags + extra + incs + ["-c", str(src), "-o", str(obj)])
        done[0] += 1
        if done[0] % 25 == 0 or r.returncode != 0:
            log(f"  {done[0]}/{len(jobs_list)} compiled")
        return src, r

    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as ex:
        for src, r in ex.map(one, jobs_list):
            if r.returncode != 0:
                (build / "compile-error.log").write_text(r.stdout + r.stderr)
                raise SetupError(f"compile failed for {src}; see {build / 'compile-error.log'}")
    t_compile = time.time() - t_start
    out = rel / meta["module"]
    objs = [str(o) for _, o, _ in jobs_list]
    rsp = build / "link.rsp"
    rsp.write_text("\n".join(f'"{o}"' if " " in o else o for o in objs).replace("\\", "/"))
    link = [cxx, "-shared", "-o", str(out), f"@{rsp}"]
    if target == "windows":
        link += ["-static", str(rel / meta["import_lib"])]
    elif target == "macos":
        link += ["-undefined", "dynamic_lookup", "-Wl,-exported_symbol,_halogen_game_module_info"]
    else:
        link += ["-fPIC", f"-Wl,--version-script={release_sdk(rel) / 'src' / 'halogen-game.map'}"]
    log(f"linking {out.name}")
    t_link0 = time.time()
    r = run(link)
    if r.returncode != 0:
        (build / "link-error.log").write_text(r.stdout + r.stderr)
        raise SetupError(f"link failed; see {build / 'link-error.log'}")
    return out, t_compile, time.time() - t_link0


def write_launchers(rel, meta, cd_root):
    (rel / "cards" / "mc0").mkdir(parents=True, exist_ok=True)
    host = meta["host"]
    inside = cd_root.resolve().is_relative_to(rel.resolve()) if hasattr(Path, "is_relative_to") else False
    if meta["target"] == "windows":
        cd = ("%~dp0" + str(cd_root.resolve().relative_to(rel.resolve()))) if inside else str(cd_root).rstrip("\\")
        play = rf"""@echo off
rem Live window and controller, booting from the title screen. Saves go to cards\.
setlocal
if not defined HALOGEN_PLAY_ORIGINAL (
  if not defined HALOGEN_HOSTCLOCK set HALOGEN_HOSTCLOCK=1
  if not defined HALOGEN_ENGINE_DRAW set HALOGEN_ENGINE_DRAW=replace
  if not defined HALOGEN_GPU_DRAW set HALOGEN_GPU_DRAW=1
)
cd /d "%~dp0"
"%~dp0{host}" "{cd}\{meta_elf(rel)}" --cd-root "{cd}" --mc-root "%~dp0cards" %*
"""
        (rel / "play.bat").write_text(play.replace("\n", "\r\n"))
        orig = "@echo off\r\nrem The original path: guest-clock vblanks and the exact VU1 mesh program.\r\n" \
               "setlocal\r\nset HALOGEN_PLAY_ORIGINAL=1\r\ncall \"%~dp0play.bat\" %*\r\n"
        (rel / "play-original.bat").write_text(orig)
        return ["play.bat", "play-original.bat"]
    name = "play.command" if meta["target"] == "macos" else "play.sh"
    if inside:
        cd_root = "./" + cd_root.resolve().relative_to(rel.resolve()).as_posix()
    script = f"""#!/bin/sh
# Boots from the title screen; saves go to cards/.
cd "$(dirname "$0")" || exit 1
: "${{HALOGEN_HOSTCLOCK:=1}}" "${{HALOGEN_ENGINE_DRAW:=replace}}"
export HALOGEN_HOSTCLOCK HALOGEN_ENGINE_DRAW
exec ./{host} "{cd_root}/{meta_elf(rel)}" --cd-root "{cd_root}" --mc-root ./cards "$@"
"""
    p = rel / name
    p.write_text(script)
    p.chmod(0o755)
    return [name]


def meta_elf(rel):
    return json.loads((rel / "halogen-install.json").read_text())["elf"]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("disc", help="disc image (.iso, single or dual layer) or an extracted disc folder")
    ap.add_argument("--install", help="install folder (default: this release folder)")
    ap.add_argument("--jobs", type=int, default=0, help="parallel compiles (default: from CPUs and RAM)")
    ap.add_argument("--cxx", help="C++ compiler to use (Windows: an llvm-mingw clang++)")
    ap.add_argument("--no-download", action="store_true", help="never download a toolchain")
    ap.add_argument("--keep-build", action="store_true", help="keep generated code and objects")
    a = ap.parse_args()

    release = HERE.parent
    meta = json.loads((release / "release.json").read_text())
    rel = Path(a.install).resolve() if a.install else release
    games = json.loads((HERE / "games.json").read_text())["games"]
    timings = {}
    disc = Path(a.disc).resolve()
    if not disc.exists():
        raise SetupError(f"{disc} does not exist")

    t = time.time()
    if disc.is_dir():
        cnf = disc / "SYSTEM.CNF"
        if not cnf.is_file():
            raise SetupError(f"{disc} has no SYSTEM.CNF: not an extracted PS2 disc")
        elf_name = boot_elf_name(cnf.read_bytes())
        game, sha1 = identify((disc / elf_name).read_bytes(), games)
        cd_root = disc
        if not Path(str(disc) + "-layer1").is_dir():
            log(f"warning: no {disc.name}-layer1 folder; extract the image with this tool to get layer 1")
    else:
        iso = IsoImage(str(disc))
        log(f"{disc.name}: {len(iso.layers)} layer(s), {sum(len(x) for x in iso.layers)} files")
        elf_name = boot_elf_name(iso.read(0, "SYSTEM.CNF"))
        game, sha1 = identify(iso.read(0, elf_name), games)
        cd_root = None
    if not game:
        raise SetupError(f"{elf_name} (SHA-1 {sha1}) is not a supported game. Supported: "
                         + ", ".join(f"{g['title']} {g['serial']}" for g in games))
    log(f"game: {game['title']} {game['serial']} ({elf_name}, SHA-1 verified)")
    if rel != release:
        log(f"copying the release to {rel}")
        shutil.copytree(release, rel, dirs_exist_ok=True)
    if cd_root is None:
        cd_root = rel / "disc"
        n0, b0 = iso.extract(0, cd_root)
        log(f"layer 0: {n0} files, {b0 / 2 ** 30:.2f} GB -> {cd_root}")
        if len(iso.layers) > 1:
            n1, b1 = iso.extract(1, Path(str(cd_root) + "-layer1"))
            log(f"layer 1: {n1} files, {b1 / 2 ** 30:.2f} GB -> {cd_root}-layer1")
    timings["extract"] = time.time() - t
    (rel / "halogen-install.json").write_text(json.dumps({"elf": elf_name, "sha1": sha1}))

    build = rel / "build"
    gen_dir = build / "gen"
    t = time.time()
    n = recompile(rel, game, cd_root / elf_name, gen_dir)
    timings["recompile"] = time.time() - t
    log(f"recompiled: {n} functions in {fmt_secs(timings['recompile'])}")

    t = time.time()
    if meta["target"] == "windows":
        cxx = find_windows_cxx(rel, a)
    else:
        cxx = find_unix_cxx(a)
    timings["toolchain"] = time.time() - t
    jobs = a.jobs or default_jobs()
    module, t_compile, t_link = compile_module(rel, meta, cxx, gen_dir, build, jobs, game, sha1)
    timings["compile"] = t_compile
    timings["link"] = t_link
    launchers = write_launchers(rel, meta, cd_root)
    if not a.keep_build:
        shutil.rmtree(build, ignore_errors=True)
    info = {"elf": elf_name, "sha1": sha1, "game": game["title"], "cd_root": str(cd_root),
            "module": module.name, "compiler": cxx, "jobs": jobs,
            "timings_s": {k: round(v, 1) for k, v in timings.items()}}
    (rel / "halogen-install.json").write_text(json.dumps(info, indent=1))
    log("done: " + ", ".join(f"{k} {fmt_secs(v)}" for k, v in timings.items()))
    log(f"start the game with {launchers[0]} in {rel}")


if __name__ == "__main__":
    try:
        main()
    except SetupError as e:
        print(f"halogen-setup: {e}", file=sys.stderr)
        sys.exit(1)
    except KeyboardInterrupt:
        sys.exit(130)
