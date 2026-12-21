#!/usr/bin/env python3
"""Round-2 item 4 gate: in-game native-rasteriser PNG vs the offline item-3
image for the same frame stamp, plus a side-by-side against the GS-emulated
dump of the frame the stamp's content appears in."""
import sys

from PIL import Image

nr = sys.argv[1] if len(sys.argv) > 1 else '/tmp/frames_i12/frame_005090.png'
off = sys.argv[2] if len(sys.argv) > 2 else '/tmp/i7_world_5090_B.png'
emu = sys.argv[3] if len(sys.argv) > 3 else '/tmp/frames_i12/frame_005091.ppm'

a = Image.open(nr).convert('RGB')
b = Image.open(off).convert('RGB')
print('sizes', a.size, b.size)
pa, pb = a.load(), b.load()
diff = sum(1 for y in range(a.size[1]) for x in range(a.size[0]) if pa[x, y] != pb[x, y])
print('differing pixels vs offline item-3 image:', diff)
e = Image.open(emu).convert('RGB')
side = Image.new('RGB', (a.size[0] * 2 + 8, a.size[1]), (0, 0, 0))
side.paste(a, (0, 0))
side.paste(e, (a.size[0] + 8, 0))
out = nr.replace('.png', '_sbs_emu.png')
side.save(out)
print('side-by-side vs emulated dump:', out)
