"""Round-5 item 5: the platform contract boundary.

include/halogen_platform.h is the only interface between the game core and a
platform host, so the core must not reach for an OS or graphics API: a host on a
new platform should be able to compile the core with nothing but a C toolchain.
"""

import re
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent

# Anything that ties code to one operating system or one graphics API.
FORBIDDEN = (
    "unistd.h", "sys/", "windows.h", "directx", "d3d", "io.h", "fcntl.h",
    "pthread", "spawn", "EGL", "GL/gl", "GL/glew", "glcorearb", "GLFW", "glfw",
    "SDL", "vulkan", "vk.", "volk", "raylib", "sdl", "X11", "wayland",
    "zlib", "png.h", "stb_",
)

CORE_FILES = [REPO / "include" / "halogen_platform.h"] + sorted(
    p for p in (REPO / "src" / "core").rglob("*") if p.suffix in {".h", ".hpp", ".cpp"}
)

INCLUDE_RE = re.compile(r"^\s*#\s*include\s*[<\"]([^>\"]+)[>\"]", re.MULTILINE)


def includes_of(path: Path):
    return INCLUDE_RE.findall(path.read_text(encoding="utf-8", errors="replace"))


def test_core_files_exist():
    assert (REPO / "include" / "halogen_platform.h").is_file()
    assert (REPO / "src" / "core" / "halogen_core.cpp").is_file()
    assert CORE_FILES, "no core sources found"


def test_contract_header_is_plain_c():
    text = (REPO / "include" / "halogen_platform.h").read_text(encoding="utf-8")
    assert 'extern "C"' in text, "contract must be usable from C and C++"
    incs = [i.lower() for i in includes_of(REPO / "include" / "halogen_platform.h")]
    allowed = {"stdint.h", "stddef.h"}
    assert set(incs) <= allowed, f"contract may only include {allowed}, got {incs}"


def test_core_includes_no_os_or_graphics_headers():
    offenders = {}
    for path in CORE_FILES:
        bad = [i for i in includes_of(path) if any(f.lower() in i.lower() for f in FORBIDDEN)]
        if bad:
            offenders[str(path.relative_to(REPO))] = bad
    assert not offenders, f"core must not include OS/graphics headers: {offenders}"


def test_contract_exposes_the_frame_boundary():
    text = (REPO / "include" / "halogen_platform.h").read_text(encoding="utf-8")
    for symbol in (
        "halogen_core_create",
        "halogen_core_step",
        "halogen_core_destroy",
        "gs_transfer",
        "present",
        "audio_samples",
        "read_file",
        "write_file",
        "save_data",
    ):
        assert symbol in text, f"contract is missing {symbol}"


def test_each_host_main_uses_the_contract():
    mains = sorted((REPO / "hosts").glob("*/main.cpp"))
    assert mains, "no host main() found"
    for path in mains:
        text = path.read_text(encoding="utf-8", errors="replace")
        assert "#include \"halogen_platform.h\"" in text, (
            f"{path.relative_to(REPO)} must go through the platform contract"
        )
