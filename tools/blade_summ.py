#!/usr/bin/env python3
"""Summarize windowed-run logs (tools/blade_window.sh): efps, shown pictures, pacing, tap queue, GPU."""
import argparse
import os
import re

FPLOG = re.compile(r'fplog t=([0-9.]+) .*efps=([0-9.]+) pps=([0-9.]+).*gs_wait=([0-9.]+).*busy_ms=([0-9.]+)'
                   r'(?: gfps=([0-9.]+) tapq=([0-9.]+)MB)?')
SKIPS = re.compile(r'skips t=([0-9.]+) frames=(\d+)')
PACE = re.compile(r'pace vsync .*paced n=(\d+) .*wall p50/p99=([0-9.]+)/([0-9.]+)ms')


def gpu_stats(path):
    util, clk = [], []
    if not os.path.exists(path):
        return None
    for line in open(path, errors='replace'):
        f = [x.strip() for x in line.split(',')]
        if len(f) < 3:
            continue
        try:
            util.append(float(f[1].split()[0]))
            clk.append(float(f[2].split()[0]))
        except (ValueError, IndexError):
            continue
    if not util:
        return None
    return sum(util) / len(util), max(util), sum(clk) / len(clk)


def summarize(path, t0, t1):
    rows, shown, pace, cut = [], {}, {}, None
    for line in open(path, errors='replace'):
        m = FPLOG.search(line)
        if m:
            rows.append([float(x) if x is not None else None for x in m.groups()])
            continue
        m = SKIPS.search(line)
        if m:
            shown[float(m.group(1))] = int(m.group(2)) / 5.0
            continue
        m = PACE.search(line)
        if m and rows:
            pace[rows[-1][0]] = (int(m.group(1)) / 5.0, float(m.group(3)))
            continue
        m = re.search(r'cutscene on at wake (\d+)', line)
        if m and int(m.group(1)) > 2000 and cut is None and rows:
            cut = rows[-1][0]
    w = [r for r in rows if r[0] >= t0 and (t1 is None or r[0] <= t1) and r[1] > 0]
    if not w:
        return '%s: no fplog rows in range' % os.path.basename(path)
    n = len(w)
    mean = lambda i: sum(r[i] for r in w) / n
    # shown pictures: gfps (this branch) or the 5 s render count of the skips line (main)
    g = [r[5] if r[5] is not None else shown.get(r[0], 0.0) for r in w]
    flips = [pace[r[0]][0] for r in w if r[0] in pace]
    p99 = [pace[r[0]][1] for r in w if r[0] in pace]
    q = [r[6] for r in w if r[6] is not None]
    out = ('%s n=%d efps %.2f/%.2f shown %.2f/%.2f flips %.1f flip_p99 %.1fms pps %.1f busy %.2f gs_wait %.1f'
           % (os.path.basename(path), n, mean(1), min(r[1] for r in w), sum(g) / n, min(g),
              sum(flips) / max(1, len(flips)), sum(p99) / max(1, len(p99)), mean(2), mean(4), mean(3)))
    if q:
        out += ' tapq max %.1fMB' % max(q)
    gs = gpu_stats(path[:-4] + '.gpu.csv')
    if gs:
        out += ' gpu util %.0f%% (max %.0f) sm %.0fMHz' % gs
    if cut is not None:
        out += ' cutscene@%.0f' % cut
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('logs', nargs='+')
    ap.add_argument('--from', dest='t0', type=float, default=25.0, help='first fplog t (s)')
    ap.add_argument('--to', dest='t1', type=float, default=None, help='last fplog t (s)')
    a = ap.parse_args()
    for p in a.logs:
        print(summarize(p, a.t0, a.t1))


if __name__ == '__main__':
    main()
