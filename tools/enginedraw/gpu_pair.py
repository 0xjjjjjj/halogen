#!/usr/bin/env python3
"""Same-present comparison of GPU frames with the scanout (docs/native-render.md 5, lighting round).

A HALOGEN_GPU_DRAW_DUMP_AT run of halogen-render writes gpu_eE.gpf (engine frame E, captured at its end)
and frame_P.ppm (the scanout of present P) and logs "[gpudump] ef=E present=P" and "scan present=P".
The scanout of present P shows an engine frame a few frame ends older than the newest one captured by
then (GS list order and the downsample into the display buffer). This script renders every GPF, scores
each scanout against each GPU frame (halogen-score --ref), finds that lag K in engine frames, and writes
OUT/frame_P.png (the GPU frame shown at P) next to OUT/frame_P.ppm (that present's scanout), so
`halogen-score OUT` compares images of one present.

usage: gpu_pair.py DUMPDIR LOG OUT [--ed halogen-ed-gpu] [--lag K] [--unlit]
"""
import argparse
import os
import pathlib
import re
import subprocess
import sys

from PIL import Image


def render(ed, gpf, png, unlit):
    env = dict(os.environ, HALOGEN_GPU_DRAW_SIZE="640x448,4,3", HALOGEN_GPU_DRAW_VTXCHECK="0")
    if unlit:
        env["HALOGEN_GPU_DRAW_LIGHT"] = "0"
    ppm = png.with_suffix(".ppm")
    subprocess.run([ed, str(gpf), str(ppm)], env=env, check=True, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)
    Image.open(ppm).save(png)
    ppm.unlink()


def score_rows(dump, ref, lo, hi, csv):
    subprocess.run(["halogen-score", str(dump), "--ref", str(ref), "--frames", f"{lo}-{hi}", "--csv", str(csv)],
                   check=True, stdout=subprocess.DEVNULL)
    rows = {}
    for line in csv.read_text().splitlines()[1:]:
        f = line.split(",")
        rows[int(f[0])] = float(f[1])
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dump")
    ap.add_argument("log")
    ap.add_argument("out")
    ap.add_argument("--ed", default=str(pathlib.Path(__file__).resolve().parents[2] / "build-render/halogen-ed-gpu"))
    ap.add_argument("--lag", type=int, default=None, help="engine frames; default: found by search")
    ap.add_argument("--unlit", action="store_true", help="render with HALOGEN_GPU_DRAW_LIGHT=0")
    a = ap.parse_args()
    dump, out = pathlib.Path(a.dump), pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    cap, scans = {}, []
    for line in open(a.log, errors="replace"):
        m = re.search(r"\[gpudump\] ef=(\d+) present=(\d+).*-> gpu_e", line)
        if m:
            cap[int(m.group(1))] = int(m.group(2))
        m = re.search(r"\[gpudump\] scan present=(\d+)", line)
        if m:
            scans.append(int(m.group(1)))
    scans = [p for p in scans if (dump / f"frame_{p:06d}.ppm").is_file()]
    if not cap or not scans:
        sys.exit("no gpudump lines / scanouts")
    efs = sorted(cap)
    tag = "_unlit" if a.unlit else ""
    for e in efs:
        render(a.ed, dump / f"gpu_e{e:06d}.gpf", out / f"g_e{e}{tag}.png", a.unlit)
    lo, hi = min(scans), max(scans)
    table = {e: score_rows(dump, out / f"g_e{e}{tag}.png", lo, hi, out / f"s_e{e}{tag}.csv") for e in efs}

    def newest(p):  # newest engine frame captured at or before present p
        c = [e for e in efs if cap[e] <= p]
        return max(c) if c else None

    lags = {}
    for k in range(0, 4):
        vals = [table[newest(p) - k][p] for p in scans if newest(p) is not None and newest(p) - k in table]
        if vals:
            lags[k] = sum(vals) / len(vals)
    print("mean score by lag (engine frames):", {k: round(v, 4) for k, v in lags.items()})
    best = {p: max(efs, key=lambda e: table[e].get(p, 0.0)) for p in scans}
    print("best GPU frame per present:", " ".join(f"{p}:e{best[p]}({cap[best[p]]})" for p in scans))
    k = a.lag if a.lag is not None else max(lags, key=lags.get)
    n = 0
    for p in scans:
        e = newest(p)
        if e is None or e - k not in table:
            continue
        src = out / f"g_e{e - k}{tag}.png"
        dst, scan = out / f"frame_{p:06d}.png", out / f"frame_{p:06d}.ppm"
        if dst.exists() or dst.is_symlink():
            dst.unlink()
        dst.symlink_to(src.name)
        if not scan.exists():
            scan.symlink_to((dump / f"frame_{p:06d}.ppm").resolve())
        n += 1
    print(f"lag {k}: {n} same-present pairs in {out} (halogen-score {out})")


if __name__ == "__main__":
    main()
