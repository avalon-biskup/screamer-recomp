#!/usr/bin/env python3
"""disas.py EXE ADDR [COUNT|END] : disassemble at a link address, with relocation targets and callers of the function
disas.py EXE xref ADDR : every relocation and direct branch to ADDR"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from le import LE; from capstone import *
L = LE(sys.argv[1], 0); md = Cs(CS_ARCH_X86, CS_MODE_32)
if sys.argv[2] == 'xref':
    t = int(sys.argv[3], 16)
    for a, x in sorted(L.fix.items()):
        if x == t: print(f'fix {a:x}')
    for o in L.objs:
        if not o['code']: continue
        m = o['mem']
        for q in range(len(m)-5):
            if m[q] in (0xe8, 0xe9) and (o['base']+q+5+int.from_bytes(m[q+1:q+5], 'little')) & 0xffffffff == t: print(('call' if m[q] == 0xe8 else 'jmp'), f'{o["base"]+q:x}')
            elif m[q] == 0xf and 0x80 <= m[q+1] < 0x90 and (o['base']+q+6+int.from_bytes(m[q+2:q+6], 'little')) & 0xffffffff == t: print(f'jcc {o["base"]+q:x}')
    sys.exit()
a = int(sys.argv[2], 16); lim = int(sys.argv[3], 16 if len(sys.argv[3]) > 4 else 10) if len(sys.argv) > 3 else 40
end = lim if lim > a else None; n = 0
while (a < end) if end else n < lim:
    i = next(md.disasm(L.read(a, 16), a, 1), None)
    if not i: print(f'{a:x}: db {L.read(a,1).hex()}'); a += 1; n += 1; continue
    print(f'{a:x}: {i.bytes.hex():<16} {i.mnemonic} {i.op_str}'); a += i.size; n += 1
