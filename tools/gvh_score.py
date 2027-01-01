#!/usr/bin/env python3
"""r6.39h: score the paraLLEl-GS scanout (H) against the enhanced draw-list render (G).

Inputs of one gvh capture: a winbridge run-host --out dir holding frame_N_G.png (the
enhanced Vulkan draw-list render, 1920x1080) and frame_N_H.png (the paraLLEl-GS scanout,
640x448) for the same presents. The enhanced renderer draws a wider field of view than
the PS2 frame, so only the shared area is compared: G's centre column at the reference's
aspect (--g-aspect, default 4:3) is cropped, then both sides scale to 640x448 and the
HUD rectangles are masked with the SAME rects on both sides (mismatched rects cost ~0.1
f1: measured 2026-12-31). Each pair is scored with the owner's scorer: halogen-score
DIR --ref paraLLEl.png --emu host (one call per pair; the scorer stays a black box).
Note the run-host letter convention is swapped against this docstring's letters: _G is
the enhanced render, _H the paraLLEl original; the scorer's test image keeps the
frame_N_H.png name inside a per-stamp scratch dir so --emu host picks it up unchanged.

Two numbers per stamp, both from the scorer: the full-frame f1 and the worst tile of a
4x4 grid (each tile cropped from the masked 640x448 pair, upscaled 2x, scored like a
pair), plus bot4 = the mean of the four lowest tile f1s. Owner answer 2026-12-31 asked to
gate on the worst tiles; measured the same day (r6-39h-v2gb, models broken via
HALOGEN_ENGINE_DRAW_KINDS=11) that does not work here: the worst tile is foliage-dominated
and identical clean vs broken (0.3906 vs 0.3899), and bot4 separates by only ~0.07 while
clean runs themselves spread 0.471-0.517 (walk2 clean sits below the broken fight value).
The whole-frame f1 median is the stable discriminator: clean fight runs 0.9467-0.9525
(spread 0.0058) vs broken 0.9037. So the gate in tools/regress.sh is REGRESS_GVH_FAIL on
the median f1; worst-tile and bot4 are reported as diagnostics.

usage: gvh_score.py --list a,b,c --dir DIR [--hud R;R] [--size WxH] [--json OUT] [--quiet]
Prints one line per stamp and a summary: median/min of the pair f1s and of the
worst-tile f1s. Exit 0 always; the caller decides pass/fail from the numbers.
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
# fight-scene HUD: top-left health block (+ name above it) and the bottom prompt bar.
# One set of rects for both sides: the enhanced renderer keeps the PS2 HUD layout inside
# its centre 4:3 column (measured 2026-12-31), so a single mask covers both pictures.
DEFAULT_HUD = [(5, 0, 240, 95), (0, 370, 640, 435)]


def mask_hud(im, rects):
    im = im.convert("RGB").copy()
    px = im.load()
    for x0, y0, x1, y1 in rects:
        for y in range(max(0, y0), min(H, y1)):
            for x in range(max(0, x0), min(W, x1)):
                px[x, y] = (128, 128, 128)
    return im


def to448(path, crop_aspect=None):
    im = Image.open(path).convert("RGB")
    if crop_aspect:
        # centre column of G at the reference's aspect: the shared area of the two views
        cw = int(round(im.height * crop_aspect))
        if cw < im.width:
            x0 = (im.width - cw) // 2
            im = im.crop((x0, 0, x0 + cw, im.height))
    if im.size != (W, H):
        im = im.resize((W, H), Image.BOX)
    return im


def tile_f1(h_img, g_img, stamp, work):
    """4x4 grid: scorer f1 of each tile (cropped from the masked pair, upscaled 2x)."""
    vals = []
    th, tw = H // 4, W // 4
    for ty in range(4):
        for tx in range(4):
            box = (tx * tw, ty * th, (tx + 1) * tw, (ty + 1) * th)
            vals.append(score_pair(h_img.crop(box).resize((tw * 2, th * 2), Image.BOX),
                                   g_img.crop(box).resize((tw * 2, th * 2), Image.BOX),
                                   stamp, work / f"t{ty}{tx}")[0])
    vals = [v for v in vals if v is not None]
    return (min(vals) if vals else None), vals


def score_pair(hud_h, hud_g, stamp, work):
    work.mkdir(parents=True, exist_ok=True)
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
    ap.add_argument("--g-aspect", type=float, default=4.0 / 3.0,
                    help="aspect of G's centre column to compare (0 disables the crop)")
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
            rows.append((st, None, None))
            continue
        aspect = a.g_aspect if a.g_aspect else None
        h_img = mask_hud(to448(enh_p, aspect), hud)   # test image: the enhanced render
        g_img = mask_hud(to448(orig_p), hud)          # reference: the paraLLEl scanout
        # per-stamp scratch dir: the scorer globs frame_*_H.png in DIR, so a shared
        # work dir would re-score earlier stamps against this stamp's reference
        sub = work / f"d{st}"
        sub.mkdir(parents=True, exist_ok=True)
        for old_f in sub.glob("*.png"):
            old_f.unlink()
        f1, err = score_pair(h_img, g_img, st, sub)
        wt, vals = tile_f1(h_img, g_img, st, sub)
        b4 = float(np.sort(np.array(vals))[:4].mean()) if vals else None
        rows.append((st, f1, wt, b4))
        if not a.quiet:
            print(f"stamp {st}: f1={f1 if f1 is None else round(f1, 4)} "
                  f"worst-tile={wt if wt is None else round(wt, 4)} "
                  f"bot4={b4 if b4 is None else round(b4, 4)} {err.strip()[:120]}")
    fs = [f for _, f, _, _ in rows if f is not None]
    ws = [w for _, _, w, _ in rows if w is not None]
    bs = [b for _, _, _, b in rows if b is not None]
    med = float(np.median(fs)) if fs else -1.0
    mn = min(fs) if fs else -1.0
    wmed = float(np.median(ws)) if ws else -1.0
    wmin = min(ws) if ws else -1.0
    b4med = float(np.median(bs)) if bs else -1.0
    b4min = min(bs) if bs else -1.0
    print(f"GVH median={med:.4f} min={mn:.4f} wmed={wmed:.4f} wmin={wmin:.4f} "
          f"b4med={b4med:.4f} b4min={b4min:.4f} pairs={len(fs)}/{len(stamps)}")
    if a.json:
        pathlib.Path(a.json).write_text(json.dumps(
            {"median": med, "min": mn, "worsttile_median": wmed, "worsttile_min": wmin,
             "bot4_median": b4med, "bot4_min": b4min,
             "pairs": [{"stamp": st, "f1": f, "worst_tile": w, "bot4": b}
                       for st, f, w, b in rows]}, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
