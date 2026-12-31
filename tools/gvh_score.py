#!/usr/bin/env python3
"""r6.39h: score paraLLEl-GS (G) against the enhanced draw-list render (H) per frame.

Inputs of one gvh capture: a winbridge run-host --out dir holding frame_N_G.png (the
enhanced Vulkan draw-list render) and frame_N_H.png (the paraLLEl-GS scanout) for the
same presents. Both are scaled to 640x448, HUD rectangles masked on both sides, and the
pair scored with the owner's scorer: halogen-score DIR --ref paraLLEl.png --emu host
(one call per pair; the scorer stays a black box). Note the run-host letter convention
is swapped against this docstring's letters: _G is the enhanced render, _H the paraLLEl
original; the scorer's test image keeps the frame_N_H.png name inside a per-stamp
scratch dir so --emu host picks it up unchanged.
Per-tile edge disagreement is reported (worst tiles) but never gates.

usage: gvh_score.py --list a,b,c --dir DIR [--hud R;R] [--size WxH] [--json OUT] [--quiet]
Prints one line per stamp and a summary: median/min of the pair f1s. Exit 0 always; the
caller decides pass/fail from the numbers (threshold lives in tools/regress.sh).
"""
import argparse
import json
import pathlib
import re
import subprocess
import sys

import numpy as np
from PIL import Image

W, H = 640, 448
# fight-scene HUD: top-left health block (+ name above it) and the bottom prompt bar
DEFAULT_HUD = [(85, 10, 225, 75), (0, 378, 640, 428)]


def mask_hud(im, rects):
    im = im.convert("RGB").copy()
    px = im.load()
    for x0, y0, x1, y1 in rects:
        for y in range(max(0, y0), min(H, y1)):
            for x in range(max(0, x0), min(W, x1)):
                px[x, y] = (128, 128, 128)
    return im


def to448(path):
    im = Image.open(path).convert("RGB")
    if im.size != (W, H):
        im = im.resize((W, H), Image.BOX)
    return im


def tile_report(h_img, g_img):
    """4x4 grid: share of H edge pixels with no G edge within 3 px (per tile)."""
    def edges(a):
        g = np.asarray(a, dtype=np.float32).mean(axis=2)
        gx = np.zeros_like(g); gy = np.zeros_like(g)
        gx[:, 1:-1] = g[:, 2:] - g[:, :-2]
        gy[1:-1, :] = g[2:, :] - g[:-2, :]
        m = np.hypot(gx, gy)
        thr = max(np.quantile(m, 0.88), 8.0)
        return m >= thr
    he, ge = edges(h_img), edges(g_img)
    gd = np.zeros_like(ge)
    for dy in range(-3, 4):
        for dx in range(-3, 4):
            if dx * dx + dy * dy > 9:
                continue
            gd |= np.roll(np.roll(ge, dy, axis=0), dx, axis=1)
    miss = he & ~gd
    tiles = []
    th, tw = H // 4, W // 4
    for ty in range(4):
        for tx in range(4):
            sub = miss[ty * th:(ty + 1) * th, tx * tw:(tx + 1) * tw]
            base = he[ty * th:(ty + 1) * th, tx * tw:(tx + 1) * tw]
            tiles.append((float(sub.mean()) if base.size else 0.0, ty, tx))
    tiles.sort(reverse=True)
    return tiles[:3]


def score_pair(hud_h, hud_g, stamp, work):
    hp = work / f"frame_{stamp:06d}_H.png"
    hud_h.save(hp)
    gp = work / f"g_{stamp}.png"
    hud_g.save(gp)
    r = subprocess.run([str(pathlib.Path.home() / ".local/bin/halogen-score"), str(work),
                        "--ref", str(gp), "--emu", "host"],
                       capture_output=True, text=True, timeout=120)
    m = re.search(r"median=([0-9.]+)", r.stdout)
    if not m:
        return None, r.stdout + r.stderr
    return float(m.group(1)), ""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--list", required=True)
    ap.add_argument("--dir", required=True,
                    help="run-host --out dir: frame_N_G.png enhanced, frame_N_H.png paraLLEl")
    ap.add_argument("--hud", default=None)
    ap.add_argument("--size", default=f"{W}x{H}")
    ap.add_argument("--json")
    ap.add_argument("--quiet", action="store_true")
    a = ap.parse_args()
    stamps = []
    for tok in a.list.split(","):  # comma list, each token a stamp or A-B range
        tok = tok.strip()
        if "-" in tok:
            lo, hi = (int(v) for v in tok.split("-"))
            stamps.extend(range(lo, hi + 1))
        elif tok:
            stamps.append(int(tok))
    hud = DEFAULT_HUD
    if a.hud:
        hud = [tuple(int(v) for v in r.split(",")) for r in a.hud.split(";")]
    work = pathlib.Path("/tmp/gvh_score_work")
    work.mkdir(exist_ok=True)
    rows = []
    for st in stamps:
        d = pathlib.Path(a.dir)
        enh_p = d / f"frame_{st:06d}_G.png"
        orig_p = d / f"frame_{st:06d}_H.png"
        if not enh_p.exists() or not orig_p.exists():
            miss = " ".join(x for x, p in (("orig", orig_p), ("enh", enh_p)) if not p.exists())
            print(f"stamp {st}: MISSING {miss}")
            rows.append((st, None, []))
            continue
        h_img = mask_hud(to448(enh_p), hud)   # test image: the enhanced render
        g_img = mask_hud(to448(orig_p), hud)  # reference: the paraLLEl scanout
        # per-stamp scratch dir: the scorer globs frame_*_H.png in DIR, so a shared
        # work dir would re-score earlier stamps against this stamp's reference
        sub = work / f"d{st}"
        sub.mkdir(parents=True, exist_ok=True)
        for old_f in sub.glob("*.png"):
            old_f.unlink()
        f1, err = score_pair(h_img, g_img, st, sub)
        worst = tile_report(np.asarray(h_img), np.asarray(g_img))
        rows.append((st, f1, worst))
        if not a.quiet:
            wt = " ".join(f"({ty},{tx}){v:.2f}" for v, ty, tx in worst)
            print(f"stamp {st}: f1={f1 if f1 is None else round(f1, 4)} "
                  f"worst tiles {wt} {err.strip()[:120]}")
    fs = [f for _, f, _ in rows if f is not None]
    med = float(np.median(fs)) if fs else -1.0
    mn = min(fs) if fs else -1.0
    print(f"GVH median={med:.4f} min={mn:.4f} pairs={len(fs)}/{len(stamps)}")
    if a.json:
        pathlib.Path(a.json).write_text(json.dumps(
            {"median": med, "min": mn,
             "pairs": [{"stamp": st, "f1": f, "worst": [[round(v, 4), ty, tx] for v, ty, tx in w]}
                       for st, f, w in rows]}, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
