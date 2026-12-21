#!/usr/bin/env python3
"""Item 5 step 2 (gate): render the walkway mesh with the confirmed mapping.

Variants: vertex colours (RGBAQ; the packet is flat #6f6157 a=22, noted) and a
UV debug colour (r = u>>6, g = v>>6). Also writes a side-by-side of the render
and a reference crop of the walkway region. Usage: i5_gate.py <mapping A|B>
"""
import json
import os
import sys

from PIL import Image

from i5_raster import HERE, H, REF, W, fill_tri, map_point, triangles_from_verts

CROP = (150, 260, 640, 448)   # walkway region of the reference


def render(verts, mapping, mode):
    img = Image.new("RGBA", (W, H), (20, 20, 20, 255))
    px = img.load()
    for tri in triangles_from_verts(verts):
        if mode == "rgbaq":
            v = tri[0]
            col = (v["r"], v["g"], v["b"])
        else:
            v = tri[0]
            col = ((v["u"] >> 6) & 0xFF, (v["v"] >> 6) & 0xFF, 40)
        fill_tri(px, [map_point(v, mapping) for v in tri], col)
    return img


def main():
    mapping = sys.argv[1] if len(sys.argv) > 1 else "A"
    verts = json.load(open(os.path.join(HERE, "i5_walk_verts.json")))
    for mode in ("rgbaq", "uv"):
        img = render(verts, mapping, mode)
        path = os.path.join(HERE, "i5_gate_%s_%s.png" % (mapping, mode))
        img.save(path)
        ref = Image.open(REF).convert("RGB").crop(CROP)
        side = Image.new("RGB", (W + ref.width, H), (0, 0, 0))
        side.paste(img.convert("RGB"), (0, 0))
        side.paste(ref, (W, H - ref.height))
        side.save(os.path.join(HERE, "i5_gate_%s_%s_side.png" % (mapping, mode)))
        print("wrote", path)


if __name__ == "__main__":
    main()
