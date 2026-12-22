#!/usr/bin/env python3
"""flicker.py PREFIX N: consecutive pictures (script command `burst N PREFIX`). A part that is there, gone and there again
(frame i differs a lot from i-1 and i+1, which agree) is flicker; prints the share of such pixels per frame."""
import sys, struct, numpy as np
def load(p):
    b = open(p, 'rb').read(); o, = struct.unpack_from('<I', b, 10); w, h = struct.unpack_from('<ii', b, 18)
    a = np.frombuffer(b, np.uint8, w*abs(h)*4, o).reshape(abs(h), w, 4)[:, :, :3]; s = max(1, abs(h)//360)
    a = a[:abs(h)//s*s, :w//s*s].reshape(abs(h)//s, s, w//s, s, 3).mean((1, 3)); return a
f = [load(f'{sys.argv[1]}{i:03d}.png') for i in range(int(sys.argv[2]))]
r = []
for i in range(1, len(f)-1):
    d = np.abs(f[i-1]-f[i+1]).max(2); e = np.minimum(np.abs(f[i]-f[i-1]).max(2), np.abs(f[i]-f[i+1]).max(2))
    r.append(float(((e > 40) & (d < 12)).mean()*100))
mv = [float(np.abs(f[i]-f[i-1]).mean()) for i in range(1, len(f))]
print('flicker %% of pixels: max %.3f mean %.3f | change between frames: min %.2f max %.2f' % (max(r), sum(r)/len(r), min(mv), max(mv)))
