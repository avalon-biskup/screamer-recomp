#!/usr/bin/env python3
"""wiggle.py LOG: with script command `steps 1` (and -v), how far the nearest car leaves an even path as seen by the camera, frame
by frame, in the engine's units (a car is some 1000 long)"""
import sys, re
p = [tuple(map(float, m)) for m in re.findall(r'car seen at (\S+) (\S+) (\S+)', open(sys.argv[1]).read())]
d = [max(abs(b[k]-(a[k]+c[k])/2) for k in range(3)) for a, b, c in zip(p, p[1:], p[2:])]
d = sorted(x for x in d if x < 1500)
print(f'{len(p)} frames, off the even path: median {d[len(d)//2]:.2f}, 95% {d[len(d)*95//100]:.2f}, most {d[-1]:.2f}' if d else 'nothing')
