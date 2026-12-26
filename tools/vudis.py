#!/usr/bin/env python3
"""Minimal VU1 disassembler: vudis.py micro.bin start_byte count."""
import struct, sys
D = lambda w: ''.join(c for c, b in zip('xyzw', (24, 23, 22, 21)) if (w >> b) & 1)
BC = 'xyzw'
U = {0x1C: 'MULq', 0x1D: 'MAXi', 0x1E: 'MULi', 0x1F: 'MINIi', 0x20: 'ADDq', 0x21: 'MADDq', 0x22: 'ADDi',
     0x23: 'MADDi', 0x24: 'SUBq', 0x25: 'MSUBq', 0x26: 'SUBi', 0x27: 'MSUBi', 0x28: 'ADD', 0x29: 'MADD',
     0x2A: 'MUL', 0x2B: 'MAX', 0x2C: 'SUB', 0x2D: 'MSUB', 0x2E: 'OPMSUB', 0x2F: 'MINI'}
UBC = ['ADD', 'SUB', 'MADD', 'MSUB', 'MAX', 'MINI', 'MUL']
S = {0x10: 'ITOF0', 0x11: 'ITOF4', 0x12: 'ITOF12', 0x13: 'ITOF15', 0x14: 'FTOI0', 0x15: 'FTOI4',
     0x16: 'FTOI12', 0x17: 'FTOI15', 0x1C: 'MULAq', 0x1D: 'ABS', 0x1E: 'MULAi', 0x1F: 'CLIP', 0x20: 'ADDAq',
     0x21: 'MADDAq', 0x22: 'ADDAi', 0x23: 'MADDAi', 0x24: 'SUBAq', 0x25: 'MSUBAq', 0x26: 'SUBAi',
     0x27: 'MSUBAi', 0x28: 'ADDA', 0x29: 'MADDA', 0x2A: 'MULA', 0x2C: 'SUBA', 0x2D: 'MSUBA', 0x2E: 'OPMULA',
     0x2F: 'NOP'}
SBC = {0: 'ADDA', 1: 'SUBA', 2: 'MADDA', 3: 'MSUBA', 6: 'MULA'}

def upper(w):
    op = w & 0x3F; d = D(w); ft = (w >> 16) & 31; fs = (w >> 11) & 31; fd = (w >> 6) & 31
    if (op & 0x3C) == 0x3C:
        i = ((w >> 6) & 31) << 2 | (w & 3)
        if i < 0x10 or 0x18 <= i <= 0x1B:
            return f'{SBC[i >> 2]}{BC[i & 3]}.{d} ACC, vf{fs}, vf{ft}{BC[i & 3]}'
        n = S.get(i, f'?S{i:x}')
        if n == 'NOP': return 'NOP'
        if n.startswith(('ITOF', 'FTOI', 'ABS')): return f'{n}.{d} vf{ft}, vf{fs}'
        if n == 'CLIP': return f'CLIPw vf{fs}, vf{ft}w'
        if n == 'OPMULA': return f'OPMULA ACC, vf{fs}, vf{ft}'
        if n.endswith(('q', 'i')): return f'{n}.{d} ACC, vf{fs}'
        return f'{n}.{d} ACC, vf{fs}, vf{ft}'
    if op < 0x1C: return f'{UBC[op >> 2]}{BC[op & 3]}.{d} vf{fd}, vf{fs}, vf{ft}{BC[op & 3]}'
    n = U.get(op, f'?U{op:x}')
    if n.endswith(('q', 'i')): return f'{n}.{d} vf{fd}, vf{fs}'
    return f'{n}.{d} vf{fd}, vf{fs}, vf{ft}'

L = {0x00: 'LQ', 0x01: 'SQ', 0x04: 'ILW', 0x05: 'ISW', 0x08: 'IADDIU', 0x09: 'ISUBIU', 0x10: 'FCEQ', 0x11: 'FCSET',
     0x12: 'FCAND', 0x13: 'FCOR', 0x14: 'FSEQ', 0x15: 'FSSET', 0x16: 'FSAND', 0x17: 'FSOR', 0x18: 'FMEQ',
     0x1A: 'FMAND', 0x1B: 'FMOR', 0x1C: 'FCGET', 0x20: 'B', 0x21: 'BAL', 0x24: 'JR', 0x25: 'JALR', 0x28: 'IBEQ',
     0x29: 'IBNE', 0x2C: 'IBLTZ', 0x2D: 'IBGTZ', 0x2E: 'IBLEZ', 0x2F: 'IBGEZ'}
L1 = {0x30: 'IADD', 0x31: 'ISUB', 0x32: 'IADDI', 0x34: 'IAND', 0x35: 'IOR'}
L2 = {0x30: 'MOVE', 0x31: 'MR32', 0x34: 'LQI', 0x35: 'SQI', 0x36: 'LQD', 0x37: 'SQD', 0x38: 'DIV', 0x39: 'SQRT',
      0x3A: 'RSQRT', 0x3B: 'WAITQ', 0x3C: 'MTIR', 0x3D: 'MFIR', 0x3E: 'ILWR', 0x3F: 'ISWR', 0x40: 'RNEXT',
      0x41: 'RGET', 0x42: 'RINIT', 0x43: 'RXOR', 0x64: 'MFP', 0x68: 'XTOP', 0x69: 'XITOP', 0x6C: 'XGKICK',
      0x70: 'ESADD', 0x71: 'ERSADD', 0x72: 'ELENG', 0x73: 'ERLENG', 0x76: 'ESUM', 0x78: 'ESQRT', 0x79: 'ERSQRT',
      0x7A: 'ERCPR', 0x7B: 'WAITP', 0x7C: 'ESIN', 0x7D: 'EATAN', 0x7E: 'EEXP'}

def s11(v): return v - 0x800 if v & 0x400 else v

def lower(w, pc):
    op = w >> 25; d = D(w); t = (w >> 16) & 31; s = (w >> 11) & 31; dd = (w >> 6) & 31; im = s11(w & 0x7FF)
    if op == 0x40:
        f = w & 0x3F
        if (f & 0x3C) != 0x3C:
            n = L1.get(f, f'?L1{f:x}')
            if n == 'IADDI': return f'IADDI vi{t}, vi{s}, {s11(dd << 6 >> 6) if False else (dd - 32 if dd & 16 else dd)}'
            return f'{n} vi{dd}, vi{s}, vi{t}'
        i = ((w >> 6) & 31) << 2 | (w & 3); n = L2.get(i, f'?L2{i:x}')
        fsf = BC[(w >> 21) & 3]; ftf = BC[(w >> 23) & 3]
        if w == 0x8000033C: return 'NOP'
        if n in ('MOVE', 'MR32'): return f'{n}.{d} vf{t}, vf{s}'
        if n in ('LQI', 'LQD'): return f'{n}.{d} vf{t}, (vi{s}{"++" if n == "LQI" else "--"})'
        if n in ('SQI', 'SQD'): return f'{n}.{d} vf{s}, (vi{t}{"++" if n == "SQI" else "--"})'
        if n in ('DIV', 'RSQRT'): return f'{n} Q, vf{s}{fsf}, vf{t}{ftf}'
        if n == 'SQRT': return f'SQRT Q, vf{t}{ftf}'
        if n == 'MTIR': return f'MTIR vi{t}, vf{s}{fsf}'
        if n == 'MFIR': return f'MFIR.{d} vf{t}, vi{s}'
        if n in ('ILWR', 'ISWR'): return f'{n}.{d} vi{t}, (vi{s})'
        if n == 'XGKICK': return f'XGKICK vi{s}'
        if n in ('XTOP', 'XITOP'): return f'{n} vi{t}'
        if n == 'MFP': return f'MFP.{d} vf{t}, P'
        if n.startswith('E'): return f'{n} P, vf{s}{fsf}'
        if n in ('WAITQ', 'WAITP'): return n
        return f'{n} {w:08x}'
    n = L.get(op, f'?L{op:x}')
    if n == 'LQ': return f'LQ.{d} vf{t}, {im}(vi{s})'
    if n == 'SQ': return f'SQ.{d} vf{s}, {im}(vi{t})'
    if n in ('ILW', 'ISW'): return f'{n}.{d} vi{t}, {im}(vi{s})'
    if n in ('IADDIU', 'ISUBIU'): return f'{n} vi{t}, vi{s}, 0x{(w & 0x7FF) | (((w >> 21) & 15) << 11):x}'
    tgt = (pc + 8 + im * 8) & 0x3FFF
    if n in ('B',): return f'B 0x{tgt:x}'
    if n == 'BAL': return f'BAL vi{t}, 0x{tgt:x}'
    if n in ('JR', 'JALR'): return f'{n} vi{s}' + (f', vi{t}' if n == 'JALR' else '')
    if n in ('IBEQ', 'IBNE'): return f'{n} vi{t}, vi{s}, 0x{tgt:x}'
    if n.startswith('IB'): return f'{n} vi{s}, 0x{tgt:x}'
    if n.startswith(('FC', 'FS', 'FM')):
        if n.startswith('FM'): return f'{n} vi{t}, vi{s}'
        if n.startswith('FS'): return f'{n} vi{t}, 0x{(w & 0x7FF) | ((w >> 10) & 0x800):x}'
        if n in ('FCGET', 'FCAND', 'FCOR', 'FCEQ'): return f'{n} {"vi1" if n != "FCGET" else "vi" + str(t)}, 0x{w & 0xFFFFFF:06x}'
        return f'{n} 0x{w & 0xFFFFFF:06x}'
    return f'{n} {w:08x}'

def main():
    data = open(sys.argv[1], 'rb').read(); pc = int(sys.argv[2], 0); n = int(sys.argv[3], 0)
    for k in range(n):
        lo, hi = struct.unpack_from('<II', data, pc)
        fl = ''.join(c for c, b in zip('IEMDT', (31, 30, 29, 28, 27)) if (hi >> b) & 1)
        lw = f'LOI {struct.unpack("<f", struct.pack("<I", lo))[0]:.6g}' if hi >> 31 else lower(lo, pc)
        print(f'{pc:04x} [{pc // 8:04x}] {fl:3s} {upper(hi):40s} | {lw}')
        pc += 8

if __name__ == '__main__':
    main()
