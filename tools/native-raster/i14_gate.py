#!/usr/bin/env python3
"""Item 4 gate on run i14: stamps where the capture bin and the in-game
collector saw the same packet set; compare offline Python render vs in-game
C++ PNG pixel by pixel."""
import re, struct, collections, subprocess, sys
from PIL import Image

data = open('/tmp/i6_gifpackets.bin','rb').read()
off = 0; cnt = collections.Counter()
while off + 32 <= len(data):
    lo, hi, f, ofx, ofy, size = struct.unpack_from('<QQIIII', data, off)
    if off + 32 + size > len(data): break
    cnt[f] += 1
    off += 32 + size
ing = collections.Counter()
for line in open('/tmp/run_i14.log'):
    m = re.search(r'NRRAST f=(\d+) pkts=(\d+)', line)
    if m: ing[int(m.group(1))] = int(m.group(2))
good = []
for s in sorted(cnt):
    if not (5000 <= s <= 5400) or cnt[s] != ing.get(s, -1) or cnt[s] < 8: continue
    subprocess.run(['python3', 'i7_world.py', '/tmp/i6_gifpackets.bin', str(s), 'B'],
                   capture_output=True)
    a = Image.open('/tmp/i7_world_%d_B.png' % s).convert('RGB')
    b = Image.open('/tmp/frames_i14/frame_%06d.png' % s).convert('RGB')
    nb = sum(c for c, col in a.getcolors(640*448) if col != (0, 0, 0))
    pa, pb = a.load(), b.load()
    diff = sum(1 for y in range(448) for x in range(640) if pa[x, y] != pb[x, y])
    print(s, 'pkts', cnt[s], 'offline_nonblack', nb, 'diff', diff)
    if nb and diff == 0:
        good.append(s)
print('gate stamps (identical, non-empty):', good)
