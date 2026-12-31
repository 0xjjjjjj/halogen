"""Round-6 item 39f: in-game saves persist.

halogen-render --sync-saves SRC TMP mirrors the card files the game wrote in
the temp folder TMP into SRC-saved/ (never touching SRC). Runs the real binary
against fake cards; skipped when build-render/halogen-render is not built.
"""

import hashlib
import shutil
import subprocess
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
RENDER = REPO / "build-render" / "halogen-render"

pytestmark = pytest.mark.skipif(not RENDER.is_file(), reason="build-render/halogen-render not built")


def _digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _make_cards(tmp_path: Path):
    """Source card with two slot files; temp copy where one file changed and one is new."""
    src = tmp_path / "card"
    (src / "mc0").mkdir(parents=True)
    (src / "mc0" / "BASLUS-20565_slot0").write_bytes(b"slot0-original")
    (src / "mc0" / "BASLUS-20565_slot1").write_bytes(b"slot1-untouched")
    tmp = tmp_path / "halogen-ls-testcopy"
    shutil.copytree(src, tmp)
    (tmp / "mc0" / "BASLUS-20565_slot0").write_bytes(b"slot0-WRITTEN-BY-GAME")
    (tmp / "mc0" / "BASLUS-20565_slot2").write_bytes(b"slot2-new-save")
    return src, tmp


def test_sync_saves_copies_changed_and_new_files(tmp_path):
    src, tmp = _make_cards(tmp_path)
    r = subprocess.run([str(RENDER), "--sync-saves", str(src), str(tmp)],
                       capture_output=True, text=True, timeout=60)
    assert r.returncode == 0, r.stderr
    dest = tmp_path / "card-saved" / "mc0"
    assert (dest / "BASLUS-20565_slot0").read_bytes() == b"slot0-WRITTEN-BY-GAME"
    assert (dest / "BASLUS-20565_slot1").read_bytes() == b"slot1-untouched"
    assert (dest / "BASLUS-20565_slot2").read_bytes() == b"slot2-new-save"
    assert "-saved" in r.stdout or "-saved" in r.stderr, "destination path not printed"


def test_sync_saves_never_touches_the_source_card(tmp_path):
    src, tmp = _make_cards(tmp_path)
    before = {p.name: _digest(p) for p in (src / "mc0").iterdir()}
    r = subprocess.run([str(RENDER), "--sync-saves", str(src), str(tmp)],
                       capture_output=True, text=True, timeout=60)
    assert r.returncode == 0, r.stderr
    after = {p.name: _digest(p) for p in (src / "mc0").iterdir()}
    assert before == after


def test_sync_saves_is_idempotent(tmp_path):
    src, tmp = _make_cards(tmp_path)
    for _ in range(2):
        r = subprocess.run([str(RENDER), "--sync-saves", str(src), str(tmp)],
                           capture_output=True, text=True, timeout=60)
        assert r.returncode == 0, r.stderr
    dest = tmp_path / "card-saved" / "mc0"
    assert sorted(p.name for p in dest.iterdir()) == [
        "BASLUS-20565_slot0", "BASLUS-20565_slot1", "BASLUS-20565_slot2"]
