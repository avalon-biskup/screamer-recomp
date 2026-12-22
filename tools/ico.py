"""ico.py DIR OUT.ico: puts DIR/16.png, 32.png ... 256.png together as a Windows icon"""
import struct, sys
d, out = sys.argv[1:]; sizes = [16, 32, 48, 64, 128, 256]; pics = [open(f'{d}/{n}.png', 'rb').read() for n in sizes]
head = struct.pack('<HHH', 0, 1, len(sizes)); at = 6 + 16 * len(sizes)
for n, p in zip(sizes, pics): head += struct.pack('<BBBBHHII', n & 255, n & 255, 0, 0, 1, 32, len(p), at); at += len(p)
open(out, 'wb').write(head + b''.join(pics))
