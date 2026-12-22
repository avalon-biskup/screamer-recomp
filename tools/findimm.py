#!/usr/bin/env python3
"""findimm.py EXE NAME IMM...: recompiled instructions that hold one of the constants (hex)"""
import sys, os, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from le import LE; from capstone import *
L = LE(sys.argv[1], 0); md = Cs(CS_ARCH_X86, CS_MODE_32); md.detail = True
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
want = {int(x, 16) for x in sys.argv[3:]}
t = open(f'{root}/gen/{sys.argv[2]}/table.c').read()
m = re.search(r'\bia\[\]\s*=\s*\{(.*?)\}', t, re.S); A = [int(x.strip().rstrip('u'), 16)-0x400000 for x in m[1].split(',') if x.strip()]
for a in A:
    b = L.read(a, 15)
    i = next(md.disasm(b, a, 1), None)
    if not i: continue
    v = [(o.imm & 0xffffffff, i.imm_offset, i.imm_size) for o in i.operands if o.type == 2] + ([(i.disp & 0xffffffff, i.disp_offset, i.disp_size)] if i.disp_offset else [])
    for x, off, sz in v:
        if x in want or (sz == 2 and any((w & 0xffff) == x and w < 0x10000 for w in want)): print(f'{a:x} +{off}/{sz} {x:x}: {i.mnemonic} {i.op_str}')
