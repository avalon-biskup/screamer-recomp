#!/usr/bin/env python3
"""iso.py IMAGE [OUTDIR] : list (or extract) the data track of a raw 2352-byte CD image"""
import sys, struct, os
f = open(sys.argv[1], 'rb'); f.seek(15); mode = f.read(1)[0]; off = 16 if mode == 1 else 24
def sec(n): f.seek(n*2352+off); return f.read(2048)
def ext(l, n): return b''.join(sec(l+i) for i in range((n+2047)//2048))[:n]
pvd = sec(16); assert pvd[1:6] == b'CD001'
def walk(l, n, p):
    d = ext(l, n); q = 0
    while q < len(d):
        k = d[q]
        if not k: q = (q//2048+1)*2048; continue
        lba, size = struct.unpack_from('<I', d, q+2)[0], struct.unpack_from('<I', d, q+10)[0]; nm = d[q+33:q+33+d[q+32]]
        if nm not in (b'\0', b'\1'):
            name = p+'/'+nm.decode('latin1').split(';')[0]
            if d[q+25] & 2: walk(lba, size, name)
            else:
                print(size, name)
                if len(sys.argv) > 2: o = sys.argv[2]+name; os.makedirs(os.path.dirname(o), exist_ok=True); open(o, 'wb').write(ext(lba, size))
        q += k
print('volume', pvd[40:72].decode().strip(), 'mode', mode); walk(struct.unpack_from('<I', pvd, 158)[0], struct.unpack_from('<I', pvd, 166)[0], '')
