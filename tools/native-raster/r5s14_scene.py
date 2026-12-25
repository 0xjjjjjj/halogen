import sys, struct
BT = [
 [0,2,8,10],[1,3,9,11],[4,6,12,14],[5,7,13,15],
 [16,18,24,26],[17,19,25,27],[20,22,28,30],[21,23,29,31]]
CT = [
 [0,2,8,10,16,18,24,26,1,3,9,11,17,19,25,27],
 [4,6,12,14,20,22,28,30,5,7,13,15,21,23,29,31],
 [32,34,40,42,48,50,56,58,33,35,41,43,49,51,57,59],
 [36,38,44,46,52,54,60,62,37,39,45,47,53,55,61,63],
 [64,66,72,74,80,82,88,90,65,67,73,75,81,83,89,91],
 [68,70,76,78,84,86,92,94,69,71,77,79,85,87,93,95],
 [96,98,104,106,112,114,120,122,97,99,105,107,113,115,121,123],
 [100,102,108,110,116,118,124,126,101,103,109,111,117,119,125,127]]
# precompute table[b][y64][x64] -> pixel offset within page
TAB = []
for b in range(32):
    rows = []
    for y in range(64):
        row = []
        for x in range(64):
            bid = BT[(y//8)%8][(x//16)%4]
            cid = CT[y%8][x%16]
            row.append((b+bid)*128 + cid)
        rows.append(row)
    TAB.append(rows)
vram = open(sys.argv[1],'rb').read()
W,H,BW = 1280,448,20
out = bytearray(W*H*3)
for y in range(H):
    prow = (y//64)*BW
    y64 = y%64
    for x in range(W):
        page = prow + x//64
        pa = page*4096 + TAB[0][y64][x%64]  # base block 0 -> b=0; table[b] depends on b only via +b*128? no: (b+BlockId)*128; b=0
        off = pa*2
        if off+1 >= len(vram): continue
        c = vram[off] | (vram[off+1]<<8)
        o = (y*W+x)*3
        out[o]   = ((c)&0x1F)<<3
        out[o+1] = ((c>>5)&0x1F)<<3
        out[o+2] = ((c>>10)&0x1F)<<3
with open(sys.argv[2],'wb') as f:
    f.write(b'P6\n%d %d\n255\n' % (W,H)); f.write(out)
print("wrote", sys.argv[2])
