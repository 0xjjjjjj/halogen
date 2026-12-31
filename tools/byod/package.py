#!/usr/bin/env python3
"""Assemble a bring-your-own-disc release folder and archive (item 47c); no game data goes in.

usage: package.py windows|linux --build DIR --recomp EXE --out DIR [--sdl2 DLL] [--python-zip ZIP]
"""
import argparse
import hashlib
import json
import shutil
import subprocess
import sys
import tarfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VENDOR = ROOT / "vendor" / "PS2Recomp"
PYTHON_EMBED = {
    "name": "python-3.15.3-embed-amd64.zip",
    "url": "https://www.python.org/ftp/python/3.15.3/python-3.15.3-embed-amd64.zip",
    "sha256": "7a81e95e5d28752c0a22b3eb6511738ce22749c78d58785bcd41678477b1be50",
}
TARGETS = {
    "windows": {"host": "halogen-windows-host.exe", "module": "halogen-game.dll",
                "import_lib": "sdk/lib/libhalogen-windows-host.dll.a", "stdlib": "libc++",
                "platform": "windows-x86_64"},
    "linux": {"host": "halogen-render", "module": "halogen-game.so", "stdlib": "libstdc++",
              "platform": "linux-x86_64"},
}


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def copy_headers(src, dst):
    for p in sorted(src.rglob("*")):
        if p.is_file() and p.suffix in (".h", ".hpp", ".inl"):
            out = dst / p.relative_to(src)
            out.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(p, out)


def fetch_python(cache):
    cache.mkdir(parents=True, exist_ok=True)
    z = cache / PYTHON_EMBED["name"]
    if not z.is_file():
        subprocess.run(["curl", "-sSfL", "-o", str(z), PYTHON_EMBED["url"]], check=True)
    if sha256(z) != PYTHON_EMBED["sha256"]:
        z.unlink()
        sys.exit(f"package: {PYTHON_EMBED['name']} SHA-256 mismatch")
    return z


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("target", choices=sorted(TARGETS))
    ap.add_argument("--build", required=True, help="module-mode build dir holding the host exe")
    ap.add_argument("--recomp", required=True, help="ps2_recomp executable for the target")
    ap.add_argument("--out", required=True)
    ap.add_argument("--sdl2", help="SDL2.dll (Windows)")
    ap.add_argument("--python-zip", help="embeddable Python zip (Windows; downloaded when absent)")
    ap.add_argument("--version", default="")
    a = ap.parse_args()

    t = TARGETS[a.target]
    build = Path(a.build)
    name = f"halogen-{t['platform']}" + (f"-{a.version}" if a.version else "")
    out = Path(a.out)
    rel = out / name
    if rel.exists():
        shutil.rmtree(rel)
    rel.mkdir(parents=True)

    host = build / t["host"]
    if not host.is_file():
        sys.exit(f"package: {host} missing (build the module variant first)")
    shutil.copy2(host, rel / t["host"])
    if a.target == "windows":
        if not a.sdl2:
            sys.exit("package: --sdl2 is required for windows")
        shutil.copy2(a.sdl2, rel / "SDL2.dll")
        implib = build / "libhalogen-windows-host.dll.a"
        if not implib.is_file():
            sys.exit(f"package: {implib} missing (the host must be built with HALOGEN_GAME_MODULE=ON)")
        (rel / "sdk" / "lib").mkdir(parents=True)
        shutil.copy2(implib, rel / t["import_lib"])
        pyzip = Path(a.python_zip) if a.python_zip else fetch_python(out / "cache")
        with zipfile.ZipFile(pyzip) as z:
            z.extractall(rel / "python")
        (rel / "setup.bat").write_bytes(
            b"@echo off\r\nrem Builds the game from your disc: setup.bat \"D:\\path\\to\\disc.iso\"\r\n"
            b"\"%~dp0python\\python.exe\" -I \"%~dp0tools\\halogen_setup.py\" %*\r\n")
    else:
        setup = rel / "setup.sh"
        setup.write_text('#!/bin/sh\nexec python3 -I "$(dirname "$0")/tools/halogen_setup.py" "$@"\n')
        setup.chmod(0o755)

    (rel / "recomp").mkdir()
    shutil.copy2(a.recomp, rel / "recomp" / Path(a.recomp).name)
    shutil.copy2(ROOT / "configs" / "champions-of-norrath-upstream.toml", rel / "recomp" / "champions-of-norrath.toml")
    (rel / "profiles").mkdir()
    shutil.copy2(ROOT / "profiles" / "SLUS_205.65.json", rel / "profiles")
    (rel / "tools").mkdir()
    for f in ("halogen_setup.py", "games.json"):
        shutil.copy2(ROOT / "tools" / "byod" / f, rel / "tools" / f)
    shutil.copy2(ROOT / "tools" / "extract_layer1.py", rel / "tools")

    sdk = rel / "sdk"
    (sdk / "include").mkdir(parents=True, exist_ok=True)
    shutil.copy2(ROOT / "include" / "halogen_game_module.h", sdk / "include")
    copy_headers(VENDOR / "ps2xRuntime" / "include", sdk / "include" / "ps2xRuntime")
    copy_headers(VENDOR / "ps2xRuntime" / "src" / "lib" / "Kernel", sdk / "include" / "ps2xRuntime-kernel")
    copy_headers(VENDOR / "ps2xIOP" / "include", sdk / "include" / "ps2xIOP")
    (sdk / "src").mkdir()
    for f in ("module_entry.cpp", "halogen-game.map"):
        shutil.copy2(ROOT / "src" / "game_module" / f, sdk / "src" / f)

    lic = rel / "licenses"
    lic.mkdir()
    shutil.copy2(ROOT / "LICENSE", lic / "halogen-MIT.txt")
    shutil.copy2(VENDOR / "LICENSE", lic / "PS2Recomp-GPL-3.0.txt")
    pgs = ROOT / "vendor" / "parallel-gs" / "COPYING.LGPLv3"
    if pgs.is_file():
        shutil.copy2(pgs, lic / "paraLLEl-GS-LGPL-3.0.txt")
    shutil.copy2(ROOT / "tools" / "byod" / "README-release.md", rel / "README.md")

    commit = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--short", "HEAD"], capture_output=True,
                            text=True).stdout.strip()
    vcommit = subprocess.run(["git", "-C", str(VENDOR), "rev-parse", "--short", "HEAD"], capture_output=True,
                             text=True).stdout.strip()
    meta = dict(t, target=a.target, halogen=commit, ps2recomp=vcommit)
    (rel / "release.json").write_text(json.dumps(meta, indent=1) + "\n")

    if a.target == "windows":
        archive = out / f"{name}.zip"
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
            for p in sorted(rel.rglob("*")):
                if p.is_file():
                    z.write(p, f"{name}/{p.relative_to(rel).as_posix()}")
    else:
        archive = out / f"{name}.tar.gz"
        with tarfile.open(archive, "w:gz") as tz:
            tz.add(rel, arcname=name)
    print(f"package: {archive} ({archive.stat().st_size / 2 ** 20:.1f} MB)")


if __name__ == "__main__":
    main()
