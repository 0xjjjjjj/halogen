import struct
c = {}
for line in open('i4e_full.txt'):
    if line.startswith('[tmp] VU1DW c '):
        addr = int(line.split()[3].rstrip(':'), 16)
        for k, w in enumerate(line[19:].split()):
            c[addr + 4*k] = int(w, 16)

FT  = lambda i: (i>>16)&0x1F
FS  = lambda i: (i>>11)&0x1F
VIT = lambda i: (i>>16)&0xF
VIS = lambda i: (i>>11)&0xF
VID = lambda i: (i>>6)&0xF
DST = lambda i: (i>>21)&0xF
def IMM11(i):
    v = i & 0x7FF
    return v - 0x800 if v & 0x400 else v
def s15(i):
    v = (i & 0x7FF) | ((i >> 10) & 0x7800)
    return v - 0x4000 if v & 0x2000 else v

LO = {0x00:'LQ',0x01:'SQ',0x04:'ILW',0x05:'ISW',0x08:'IADDIU',0x09:'ISUBIU',
      0x10:'FCEQ',0x11:'FCSET',0x12:'FCAND',0x13:'FCOR',0x14:'FSEQ',0x15:'FSSET',
      0x16:'FSAND',0x17:'FSOR',0x18:'FMEQ',0x1A:'FMAND',0x1B:'FMOR',0x1C:'FCGET',
      0x20:'B',0x21:'BAL',0x24:'JR',0x25:'JALR',0x28:'IBEQ',0x29:'IBNE',0x2C:'IBLTZ',
      0x2D:'IBGTZ',0x2E:'IBLEZ',0x2F:'IBGEZ',0x68:'XTOP',0x69:'XITOP',0x6C:'XGKICK'}

def dislo(pc, i):
    global _pc
    op = (i>>25)&0x7F
    if op in (0x00,0x04):
        return f"{LO[op]} vi{VIS(i)}+({IMM11(i)}) -> vf{FT(i)}.{DST(i)}"
    if op in (0x01,0x05):
        return f"{LO[op]} vf{FS(i)}.{DST(i)} -> vi{VIT(i)}+({IMM11(i)})"
    if op in (0x08,0x09):
        return f"{LO[op]} vi{VIT(i)} = vi{VIS(i)} {'+' if op==8 else '-'} ({s15(i)})"
    if op in (0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x1A,0x1B,0x1C):
        return f"{LO[op]} vf{FS(i)}.{DST(i)} vf{FT(i)}.{DST(i)}"
    if op in (0x20,0x21,0x28,0x29,0x2C,0x2D,0x2E,0x2F):
        tgt = (pc + 8 + IMM11(i)*8) & 0x3FFF
        extra = f" vi{VIT(i)}" if op in (0x21,0x28,0x29) else (f" vi{VIS(i)}" if op in (0x2C,0x2D,0x2E,0x2F) else "")
        return f"{LO[op]}{extra} -> 0x{tgt:04x}"
    if op in (0x24,0x25):
        return f"{LO[op]} vi{VIS(i)}" + (f" vi{VIT(i)}" if op==0x25 else "")
    if op in (0x68,0x69):
        return f"{LO[op]} vi{VIT(i)}"
    if op == 0x6C:
        return f"XGKICK vi{VIS(i)}"
    if op == 0x40:
        f = i & 0x3F
        if f in (0x30,0x31,0x32,0x34,0x35):
            nm = {0x30:'IADD',0x31:'ISUB',0x32:'IADDI',0x34:'IAND',0x35:'IOR'}[f]
            if f == 0x32:
                imm = ((i>>6)&0x1F); imm = imm-16 if imm&8 else imm
                return f"IADDI vi{VID(i)} = vi{VIS(i)} + ({imm})"
            return f"{nm} vi{VID(i)} vi{VIS(i)} vi{VIT(i)}"
        f2 = (i & 3) | ((i>>4)&0x7C)
        lane = (i>>21)&3
        if f2 == 0x30: return f"MOVE vi{VID(i)} = vi{VIS(i)}"
        if f2 == 0x31: return f"MR32 vf{FT(i)}"
        if f2 in (0x34,0x36):
            return f"{['LQI','SQI','LQD','SQD'][f2-0x34]} vi{VIS(i)} -> vf{FT(i)}.{lane}"
        if f2 in (0x35,0x37):
            return f"{['LQI','SQI','LQD','SQD'][f2-0x34]} vf{FS(i)}.{lane} -> vi{VIT(i)}"
        if f2 == 0x38:
            return f"DIV q = vf{FS(i)}.{(i>>21)&3} / vf{FT(i)}.{(i>>23)&3}"
        if f2 == 0x39: return f"SQRT q = vf{FT(i)}.{(i>>23)&3}"
        if f2 == 0x3A: return f"RSQRT q = vf{FS(i)}.{(i>>21)&3}"
        if f2 == 0x3B: return "WAITQ"
        if f2 == 0x3C: return f"MTIR vi{VIT(i)} = (vf{FS(i)}.{(i>>21)&3} & 0xFFFF)"
        if f2 == 0x3D: return f"MFIR vf{FT(i)} = f32(vi{VIS(i)})"
        if f2 == 0x3E: return f"ILWR vi{VIT(i)} vi{VIS(i)}+({IMM11(i)})"
        if f2 == 0x3F: return f"ISWR vi{VIT(i)} vi{VIS(i)}+({IMM11(i)})"
        if f2 == 0x40: return f"RNEXT vi{VIT(i)} vi{VIS(i)}"
        if f2 == 0x41: return f"RGET vi{VIT(i)} vi{VIS(i)}"
        return f"lower1 f2={f2:02x}"
    if op in (0x70,0x71,0x72):
        return f"{['ESADD','ERSADD','ELENG'][op-0x70]} p = vf{FS(i)}"
    return f"lo? op={op:02x}"

def dish(pci, i):
    op = i & 0x3F
    fd, fs, ft, dst = (i>>6)&0x1F, (i>>11)&0x1F, (i>>16)&0x1F, (i>>21)&0xF
    fl = ''.join(n for n,b in (('i',i>>31),('e',(i>>30)&1),('d',(i>>28)&1),('t',(i>>27)&1)) if b)
    if op == 0x00:
        sp = (i&3) | ((i>>4)&0x7C)
        if sp <= 0x0F:
            ch = 'xyzw'[sp&3]; nm = {0:'ADDA',1:'SUBA',2:'MADDA',3:'MSUBA'}[sp>>2]
            return f"{nm} vf{ft}.{ch} vf{fs}.{ch}"
        if 0x10 <= sp <= 0x13:
            nm = {0x10:'ITOF',0x11:'ITOF/16',0x12:'ITOF/4096',0x13:'ITOF/65536'}[sp]
            return f"{nm} vf{ft} = vf{fs}"
        if 0x14 <= sp <= 0x17:
            nm = {0x14:'FTOI',0x15:'FTOI*16',0x16:'FTOI*4096',0x17:'FTOI*65536'}[sp]
            return f"{nm} vf{ft} = vf{fs}"
        if 0x18 <= sp <= 0x1B:
            ch = 'xyzw'[sp&3]
            return f"MULA{ch} vf{ft} = vf{fs}.{ch} * q"
        if sp == 0x1C: return "MULAq vf%d = vf%d * q" % (ft, fs)
        if sp == 0x1E: return "MULAi vf%d = vf%d * i" % (ft, fs)
        if sp == 0x1F: return "CLIP"
        return f"upsp sp={sp:02x}"
    nm = {0x00:'ADD',0x01:'SUB',0x02:'MAD',0x03:'MSUB',0x1C:'ADDq',0x1D:'ADDi',0x1E:'MULq',0x1F:'MULi',
          0x20:'MAXi',0x21:'MINIi',0x2A:'MUL',0x2E:'OPMSUB',0x2F:'OPMAD'}.get(op, f'op{op:02x}')
    ch = 'xyzw'[dst & 3] if op < 0x10 else ''
    return f"{nm} vf{ft}.{ch} vf{fs}.{ch}" + (f" [{fl}]" if fl else "")

start, end = 0x230, 0x300
print("== VU1 code %x-%x ==" % (start, end))
for pc in range(start, end, 8):
    lo, hi = c.get(pc, 0), c.get(pc+4, 0)
    if pc >= 0x2fe8 and lo == 0 and hi == 0: break
    print(f"{pc:04x}: {dislo(pc, lo):38s} | {dish(pc, hi)}")
