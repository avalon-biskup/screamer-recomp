# match.py EXE_A EXE_B ADDR...: where the code at ADDR in A is in B (same engine, other build): compares instructions without addresses
import sys,re; sys.path.insert(0,__file__.rsplit('/',1)[0])
from le import LE
from capstone import *
md=Cs(CS_ARCH_X86,CS_MODE_32); md.detail=True
def norm(L):
    o=max((x for x in L.objs if x['code']),key=lambda x:x['size']); b=bytes(L.read(o['base'],o['size'])); return o['base'],b
def ins(b,base,a,n):
    out=[]
    for i in md.disasm(b[a-base:a-base+n*12],a):
        s=i.mnemonic+' '+re.sub(r'0x[0-9a-f]{5,}','A',i.op_str); out.append((i.address,s)); 
        if len(out)==n: break
    return out
A,B=LE(sys.argv[1],0),LE(sys.argv[2],0); ba,a=norm(A); bb,b=norm(B)
def pat(L,base,buf,x,n):          # bytes with relocated/relative fields as wildcards
    r=b''; 
    for i in md.disasm(buf[x-base:x-base+n*12],x):
        raw=bytes(i.bytes); m=bytearray(len(raw))
        for off,sz in ((i.disp_offset,i.disp_size),(i.imm_offset,i.imm_size)):
            if off and sz==4:
                v=int.from_bytes(raw[off:off+4],'little')
                if v>=0x10000 or i.mnemonic[0]=='j' or i.mnemonic=='call': m[off:off+4]=b'\1'*4
        if i.mnemonic[0]=='j' and len(raw)==2: m[1]=1
        r+=b''.join(b'.' if m[k] else re.escape(raw[k:k+1]) for k in range(len(raw))); n-=1
        if not n: break
    return r
for s in sys.argv[3:]:
    x=int(s,16); res=None
    for n in (40,25,16,10,7,5,3):
        h=[m.start()+bb for m in re.finditer(pat(A,ba,a,x,n),b,re.S)]
        if h: res=(n,h); break
    print(s,'->',res and (res[0],[hex(v) for v in res[1][:6]],len(res[1])))
