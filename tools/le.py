"""LE loader (DOS/4GW, Watcom): a flat image relocated by BIAS, which keeps the program clear of the low megabyte.
Link address = address - BIAS; the notes and upstream's documents use link addresses."""
import struct
BIAS = 0x400000
class LE:
    def __init__(s, path, bias=BIAS):
        d = s.d = open(path, 'rb').read(); u16 = lambda o: struct.unpack_from('<H', d, o)[0]; u32 = lambda o: struct.unpack_from('<I', d, o)[0]
        h = u32(0x3c)
        if d[h:h+2] != b'LE': h = d.find(b'LE\0\0')
        assert h > 0, 'no LE header'
        np, ps, lp = u32(h+20), u32(h+40), u32(h+44); oo, no, pm = h+u32(h+64), u32(h+68), h+u32(h+72)
        fpt, frt, dp = h+u32(h+0x68), h+u32(h+0x6c), u32(h+0x80)
        s.objs = []
        for i in range(no):
            vs, ba, fl, pi, pc, _ = struct.unpack_from('<6I', d, oo+24*i)
            s.objs.append(dict(base=ba+bias, size=vs, flags=fl, pi=pi, pc=pc, code=bool(fl & 4), mem=bytearray(max((vs+ps-1)//ps*ps, pc*ps))))
        s.entry = s.objs[u32(h+24)-1]['base']+u32(h+28); s.esp = s.objs[u32(h+32)-1]['base']+u32(h+36)
        s.fix = {}      # source address -> target address (32-bit offsets)
        s.selfix = {}   # source address -> object number (16-bit selectors)
        for o in s.objs:
            for k in range(o['pc']):
                q = pm+4*(o['pi']-1+k); num = d[q] << 16 | d[q+1] << 8 | d[q+2]
                if num: n = lp if num == np else ps; o['mem'][k*ps:k*ps+n] = d[dp+(num-1)*ps:dp+(num-1)*ps+n]
        for o in s.objs:
            for k in range(o['pc']):
                pg = o['pi']-1+k; p, e = frt+u32(fpt+4*pg), frt+u32(fpt+4*pg+4)
                while p < e:
                    t, f = d[p], d[p+1]; p += 2; cnt = 0
                    if t & 0x20: cnt = d[p]; p += 1
                    else: srcs = [struct.unpack_from('<h', d, p)[0]]; p += 2
                    assert f & 3 == 0, 'import fixup'
                    if f & 0x40: ob = u16(p); p += 2
                    else: ob = d[p]; p += 1
                    off = 0; ty = t & 0xf
                    if ty != 2:
                        if f & 0x10: off = u32(p); p += 4
                        else: off = u16(p); p += 2
                    if cnt: srcs = [struct.unpack_from('<h', d, p+2*i)[0] for i in range(cnt)]; p += 2*cnt
                    for so in srcs:
                        a = o['base']+k*ps+so; ta = (s.objs[ob-1]['base']+off) & 0xffffffff
                        if ty in (7, 6): s.fix[a] = ta; s.put(o, k*ps+so, struct.pack('<I', ta))
                        elif ty == 8: s.put(o, k*ps+so, struct.pack('<I', (ta-a-4) & 0xffffffff))
                        elif ty == 5: s.put(o, k*ps+so, struct.pack('<H', off & 0xffff))
                        elif ty == 3: s.put(o, k*ps+so, struct.pack('<H', off & 0xffff)); s.selfix[a+2] = ob
                        elif ty != 2: raise ValueError(f'fixup type {ty}')
                        if ty == 6: s.selfix[a+4] = ob
                        if ty == 2: s.selfix[a] = ob
    def put(s, o, q, b):
        for j, x in enumerate(b):
            if 0 <= q+j < len(o['mem']): o['mem'][q+j] = x
    def obj_of(s, a):
        for i, o in enumerate(s.objs):
            if o['base'] <= a < o['base']+o['size']: return i+1
    def is_code(s, a): i = s.obj_of(a); return bool(i) and s.objs[i-1]['code']
    def read(s, a, n):
        i = s.obj_of(a)
        if not i: return b''
        o = s.objs[i-1]; return bytes(o['mem'][a-o['base']:a-o['base']+n])
