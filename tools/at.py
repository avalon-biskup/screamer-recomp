#!/usr/bin/env python3
"""at.py EXE NAME ADDR [BEFORE AFTER]: disassembly around an address, aligned with the recompiled instructions"""
import sys,re,os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from le import LE; from capstone import *
root=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
L=LE(sys.argv[1],0); md=Cs(CS_ARCH_X86,CS_MODE_32); t=open(f'{root}/gen/{sys.argv[2]}/table.c').read(); m=re.search(r'\bia\[\]\s*=\s*\{(.*?)\}',t,re.S); A=[int(x,16)-0x400000 for x in m[1].split(',') if x.strip()]
import bisect
b,a=(int(sys.argv[-2]),int(sys.argv[-1])) if len(sys.argv)>5 and not sys.argv[-1].startswith('0x') else (12,8)
ads=[x for x in sys.argv[3:]]; ads=ads[:-2] if len(sys.argv)>5 else ads
for s in ads:
    k=bisect.bisect_left(A,int(s,16)); o=[]
    for x in A[max(0,k-b):k+a+1]:
        i=next(md.disasm(L.read(x,15),x,1)); o.append(f'{x:x}: {i.mnemonic} {i.op_str}'.replace('dword ptr ',''))
    print('==',s,'|'.join(o))
