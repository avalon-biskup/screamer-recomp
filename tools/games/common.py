# Patches both games share (same engine), for tools/games/NAME.py
import re
def patch(P, addrs, old, new):
    def f(s, old=old, new=new):
        assert old in s, (old, s)
        return s.replace(old, new)
    for a in addrs: P[a] = f
def before(P, a, code):      # C code to run right before an instruction
    P[a] = lambda s, prev=P.get(a): code + (prev(s) if prev else s)
# The culling frustum: corners a quarter as large, shifted 12 instead of 14 (room for a wider view)
def frustum(P, x, z, shifts):
    def load(f):
        def g(s):
            m = re.fullmatch(r'c\.r\[(\d)\]=(.*);', s); assert m, s
            return f'c.r[{m[1]}]={f}({m[2]});'
        return g
    for a in x: P[a] = load('corner_x')
    for a in z: P[a] = load('corner_z')
    def sh(s):
        t = s.replace('(0xeu)', '(0xcu)'); assert t != s, s
        return t
    for a in shifts: P[a] = sh
# The HMI sound driver mixes what the card has played since the last time (eax, in samples; +44: length of the card's buffer).
# After a long stall that can be the whole buffer, and it clears 32 bytes more than that: over the program's own heap.
def mixer(P, a): before(P, a, '{u32 m_=r32(c.r[5]+0x44u)-0x10u;if(c.r[0]>m_)c.r[0]=m_;}')
