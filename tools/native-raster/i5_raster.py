#!/usr/bin/env python3
"""Item 5 step 1: rasterise walkway triangles into 640x448 PNGs with our code.

TRISTRIP assembly follows GS::vertexKick (vendor gs_frontend.cpp:1603): every
vertex queues; a triangle submits when count>=3 and ADK==0; the strip carry-over
keeps the last two vertices regardless of ADK. Flat colour per triangle.
Mappings under test: A right-half (sx = bx - 640), B downscale (sx = bx / 2);
sy = by in both. Importable: triangles_from_verts, fill_tri, map_point, render_png.
"""
import math
import os

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
W, H = 640, 448
REF = "/home/j/git/halogen/docs/reference/pcsx2-charcreate-640x448.png"
FILL = (255, 140, 0)          # flat triangle fill, standalone PNGs
OVERLAY = (255, 60, 0, 150)   # blend over the reference


def triangles_from_verts(verts):
    queue = []
    tris = []
    for v in verts:
        queue.append(v)
        if len(queue) >= 3:
            if not v.get("adk", 0):
                tris.append(queue[-3:])
            queue = queue[-2:]
    return tris


def fill_tri(px, tri, color):
    (x0, y0), (x1, y1), (x2, y2) = tri
    minx = max(0, int(math.floor(min(x0, x1, x2))))
    maxx = min(W - 1, int(math.ceil(max(x0, x1, x2))))
    miny = max(0, int(math.floor(min(y0, y1, y2))))
    maxy = min(H - 1, int(math.ceil(max(y0, y1, y2))))
    n = 0
    for y in range(miny, maxy + 1):
        cy = y + 0.5
        for x in range(minx, maxx + 1):
            cx = x + 0.5
            d1 = (x1 - x0) * (cy - y0) - (y1 - y0) * (cx - x0)
            d2 = (x2 - x1) * (cy - y1) - (y2 - y1) * (cx - x1)
            d3 = (x0 - x2) * (cy - y2) - (y0 - y2) * (cx - x2)
            if (d1 >= 0 and d2 >= 0 and d3 >= 0) or (d1 <= 0 and d2 <= 0
                                                     and d3 <= 0):
                px[x, y] = color
                n += 1
    return n


def map_point(v, mapping):
    bx, by = v["bx"], v["by"]
    sx = bx - 640.0 if mapping == "A" else bx / 2.0
    return (sx, by)


def render_png(verts, mapping, path, color=FILL, overlay=None):
    tris = triangles_from_verts(verts)
    if overlay is None:
        img = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    else:
        img = Image.open(overlay).convert("RGBA")
    px = img.load()
    covered = 0
    onscreen = 0
    for tri in tris:
        pts = [map_point(v, mapping) for v in tri]
        if all(-64 <= p[0] <= W + 64 and -64 <= p[1] <= H + 64 for p in pts):
            onscreen += 1
        covered += fill_tri(px, pts, color[:3] if len(color) == 4 else color)
    img.save(path)
    return len(tris), covered, onscreen


def main():
    import json
    verts = json.load(open(os.path.join(HERE, "i5_walk_verts.json")))
    for mapping in ("A", "B"):
        n, cov, on = render_png(verts, mapping,
                                os.path.join(HERE, "i5_walk_tri_%s.png" % mapping))
        render_png(verts, mapping,
                   os.path.join(HERE, "i5_walk_overlay_%s.png" % mapping),
                   color=OVERLAY, overlay=REF)
        xs = [map_point(v, mapping)[0] for v in verts]
        ys = [map_point(v, mapping)[1] for v in verts]
        print("mapping %s: tris=%d px=%d onscreen=%d  sx [%.1f, %.1f] sy [%.1f, %.1f]"
              % (mapping, n, cov, on, min(xs), max(xs), min(ys), max(ys)))


if __name__ == "__main__":
    main()
