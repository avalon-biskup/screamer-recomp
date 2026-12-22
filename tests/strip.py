#!/usr/bin/env python3
"""strip.py PREFIX FIRST N X0 Y0 X1 Y1 OUT.png [COLUMNS]: the same part (0...1) of consecutive `burst` pictures side by side"""
import sys, struct, zlib, numpy as np
def load(p):
    b = open(p, 'rb').read(); o, = struct.unpack_from('<I', b, 10); w, h = struct.unpack_from('<ii', b, 18)
    a = np.frombuffer(b, np.uint8, w*abs(h)*4, o).reshape(abs(h), w, 4)[:, :, 2::-1]; return a if h < 0 else a[::-1]
def save(p, a):
    h, w = a.shape[:2]; raw = b''.join(b'\0'+a[y].tobytes() for y in range(h)); ch = lambda t, d: struct.pack('>I', len(d))+t+d+struct.pack('>I', zlib.crc32(t+d))
    open(p, 'wb').write(b'\x89PNG\r\n\x1a\n'+ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))+ch(b'IDAT', zlib.compress(raw, 4))+ch(b'IEND', b''))
if __name__ == '__main__':
    pre, a, n = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]); r = [float(v) for v in sys.argv[4:8]]; col = int(sys.argv[9]) if len(sys.argv) > 9 else 6; out = []
    for i in range(a, a+n):
        f = load(f'{pre}{i:03d}.png'); h, w = f.shape[:2]; f = f[int(r[1]*h):int(r[3]*h), int(r[0]*w):int(r[2]*w)].copy(); f[:, -3:] = 255; f[-3:] = 255; out.append(f)
    while len(out) % col: out.append(np.zeros_like(out[0]))
    save(sys.argv[8], np.vstack([np.hstack(out[i:i+col]) for i in range(0, len(out), col)])[::2, ::2])
