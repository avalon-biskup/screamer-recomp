// Interpreter for what the recompiler could not know: code reached at an address that is no entry point, sound drivers the
// game loads from a file, and single instructions whose opcode the program rewrites. It works on the same `c` and obeys the
// same protocol as a recompiled function: a return leaves the address in c.eip and goes back to the C caller.
#include "rt.h"
static u32 ip; static int os, rep, sg;      // operand size, repeat prefix, segment override (-1 none)
#define F8() r8(ip++)
static u32 fetch(int n){ u32 v=n==1?r8(ip):n==2?r16(ip):r32(ip); ip+=(u32)n; return v; }
static u32 reg(int i,int n){ return n==4?c.r[i]:n==2?(u16)c.r[i]:i<4?(u8)c.r[i]:(u8)(c.r[i-4]>>8); }
static void sreg(int i,int n,u32 v){ if(n==4)c.r[i]=v; else if(n==2)W16(i,v); else if(i<4)WL(i,v); else WH(i-4,v); }
static int mdf,rm,rg; static u32 mea;       // decoded modrm; mea = linear address, moff = offset without the segment base
static u32 moff;
static void modrm(int as16){
    u8 b=F8(); mdf=b>>6; rg=b>>3&7; rm=b&7; if(mdf==3)return; u32 a=0; int s=DS;
    if(as16){ static const s8 b1[8]={EBX,EBX,EBP,EBP,-1,-1,EBP,EBX},x1[8]={ESI,EDI,ESI,EDI,ESI,EDI,-1,-1};
        if(!mdf&&rm==6)a=fetch(2); else { if(b1[rm]>=0){a+=c.r[b1[rm]]; if(b1[rm]==EBP)s=SS;} if(x1[rm]>=0)a+=c.r[x1[rm]]; if(mdf==1)a+=(u32)(s8)F8(); else if(mdf==2)a+=fetch(2); } a&=0xffff; }
    else { int base=rm; if(rm==4){ u8 q=F8(); base=q&7; int x=q>>3&7; if(x!=4)a=c.r[x]<<(q>>6); }
        if(base==5&&!mdf)a+=fetch(4); else { a+=c.r[base]; if(base==ESP||base==EBP)s=SS; } if(mdf==1)a+=(u32)(s8)F8(); else if(mdf==2)a+=fetch(4); }
    moff=a; mea=a+c.sb[sg>=0?sg:s]; }
static u32 mrd(u32 a,int n){ return n==4?r32(a):n==2?r16(a):r8(a); }
static void mwr(u32 a,int n,u32 v){ if(n==4)w32(a,v); else if(n==2)w16(a,v); else w8(a,v); }
static u32 rmr(int n){ return mdf==3?reg(rm,n):mrd(mea,n); }
static void rmw(int n,u32 v){ if(mdf==3)sreg(rm,n,v); else mwr(mea,n,v); }
static u32 msk(int n){ return n==4?~0u:n==2?0xffff:0xff; }
static void szp(u32 r,int n){ r&=msk(n); c.zf=!r; c.sf=r>>(n*8-1)&1; c.pr=(u8)r; }
static u32 alu(int op,u32 a,u32 b,int n){
    u32 m=msk(n); a&=m; b&=m; u32 r; int t=n*8-1; u64 q;
    switch(op){ case 0: case 2: q=(u64)a+b+(op==2?c.cf:0); r=(u32)q&m; c.cf=q>>(t+1)&1; c.of=((a^r)&(b^r))>>t&1; break;
    case 3: case 5: case 7: q=(u64)a-b-(op==3?c.cf:0); r=(u32)q&m; c.cf=q>>(t+1)&1; c.of=((a^b)&(a^r))>>t&1; break;
    case 1: r=a|b; c.cf=c.of=0; break; case 4: r=a&b; c.cf=c.of=0; break; default: r=a^b; c.cf=c.of=0; }
    szp(r,n); return r; }
static u32 shift(int op,u32 a,u32 k,int n){
    k&=31; a&=msk(n); if(!k)return a; u32 r; int t=n*8-1;
    switch(op){ case 0: return n==4?rol32(a,k):n==2?rol16(a,k):rol8(a,k); case 1: return n==4?ror32(a,k):n==2?ror16(a,k):ror8(a,k);
    case 2: return n==4?rcl32(a,k):n==2?rcl16(a,k):rcl8(a,k); case 3: return n==4?rcr32(a,k):n==2?rcr16(a,k):rcr8(a,k);
    case 5: r=(u32)((u64)a>>k); c.cf=(u64)a>>(k-1)&1; c.of=a>>t&1; break;
    case 7: { s64 s=n==4?(s32)a:n==2?(s16)a:(s8)a; r=(u32)(s>>k)&msk(n); c.cf=s>>(k-1)&1; c.of=0; break; }
    default: { u64 q=(u64)a<<k; r=(u32)q&msk(n); c.cf=q>>(t+1)&1; c.of=(r>>t^c.cf)&1; } }
    szp(r,n); return r; }
static void push(u32 v,int n){ c.r[ESP]-=(u32)n; mwr(c.sb[SS]+c.r[ESP],n,v); }
static u32 pop(int n){ u32 v=mrd(c.sb[SS]+c.r[ESP],n); c.r[ESP]+=(u32)n; return v; }
static void strop(int op,int n){ // 0 movs 1 cmps 2 stos 3 lods 4 scas 5 ins 6 outs
    u32 d=c.df?(u32)-n:(u32)n; int src=sg>=0?sg:DS; int cmp=op==1||op==4;
    while(!rep||c.r[ECX]){ u32 S=c.sb[src]+c.r[ESI],D=c.sb[ES]+c.r[EDI]; if(rep)c.r[ECX]--;
        switch(op){ case 0: mwr(D,n,mrd(S,n)); c.r[ESI]+=d;c.r[EDI]+=d; break; case 1: cmpfl(mrd(S,n),mrd(D,n),n); c.r[ESI]+=d;c.r[EDI]+=d; break;
        case 2: mwr(D,n,c.r[EAX]); c.r[EDI]+=d; break; case 3: sreg(EAX,n,mrd(S,n)); c.r[ESI]+=d; break; case 4: cmpfl(c.r[EAX],mrd(D,n),n); c.r[EDI]+=d; break;
        case 5: mwr(D,n,io_in(DX,n)); c.r[EDI]+=d; break; case 6: io_out(DX,mrd(S,n),n); c.r[ESI]+=d; break; }
        if(!rep||(cmp&&c.zf!=(rep==1)))break; } }
static double fop(int g,double a,double b){ switch(g){case 0:return a+b;case 1:return a*b;case 4:return a-b;case 5:return b-a;case 6:return a/b;default:return b/a;} }
static void fpu(int o){
    modrm(0); u32 A=mea; int g=rg,n=rm;
    if(mdf!=3){
        if(!(o&1)){ double v=o==0?rf32(A):o==2?(double)(s32)r32(A):o==4?rf64(A):(double)(s16)r16(A); if(g==2||g==3){fcom(ST(0),v);if(g==3)FPOP();}else ST(0)=fop(g,ST(0),v); return; }
        switch(o<<3|g){
        case 1<<3|0: fpush(rf32(A)); return; case 1<<3|2: wf32(A,ST(0)); return; case 1<<3|3: wf32(A,ST(0));FPOP(); return; case 1<<3|4: fldenv(A); return; case 1<<3|5: c.fcw=r16(A); return; case 1<<3|6: fstenv(A); return; case 1<<3|7: w16(A,c.fcw); return;
        case 3<<3|0: fpush((double)(s32)r32(A)); return; case 3<<3|2: w32(A,(u32)f2i32(ST(0))); return; case 3<<3|3: w32(A,(u32)f2i32(ST(0)));FPOP(); return; case 3<<3|5: fpush(rf80(A)); return; case 3<<3|7: wf80(A,ST(0));FPOP(); return;
        case 5<<3|0: fpush(rf64(A)); return; case 5<<3|2: wf64(A,ST(0)); return; case 5<<3|3: wf64(A,ST(0));FPOP(); return; case 5<<3|4: frstor(A); return; case 5<<3|6: fsave(A); return; case 5<<3|7: w16(A,fsw()); return;
        case 7<<3|0: fpush((double)(s16)r16(A)); return; case 7<<3|2: w16(A,(u16)f2i32(ST(0))); return; case 7<<3|3: w16(A,(u16)f2i32(ST(0)));FPOP(); return; case 7<<3|5: fpush((double)(s64)r64(A)); return; case 7<<3|7: w64(A,(u64)f2i64(ST(0)));FPOP(); return; }
        crash("x87 memory form"); }
    switch(o){
    case 0: if(g==2||g==3){fcom(ST(0),ST(n));if(g==3)FPOP();}else ST(0)=fop(g,ST(0),ST(n)); return;
    case 4: case 6: if(o==6&&g==3){ fcom(ST(0),ST(1));FPOP();FPOP();return; } if(g==2||g==3){fcom(ST(0),ST(n));if(g==3)FPOP();return;}
        { static const u8 k[8]={0,1,0,0,5,4,7,6}; ST(n)=fop(k[g],ST(n),ST(0)); if(o==6)FPOP(); } return;
    case 2: if(g==5){fcom(ST(0),ST(1));FPOP();FPOP();return;} break;
    case 3: if(g==4){ if(n==3)fninit(); return; } break;
    case 5: if(g==0)return; if(g==2||g==3){ST(n)=ST(0);if(g==3)FPOP();return;} if(g==4||g==5){fcom(ST(0),ST(n));if(g==5)FPOP();return;} break;
    case 7: if(g==4&&!n){W16(EAX,fsw());return;} break;
    case 1: if(g==0){double v=ST(n);fpush(v);return;} if(g==1){double v=ST(n);ST(n)=ST(0);ST(0)=v;return;}
        switch(0xc0|g<<3|n){ case 0xd0:return; case 0xe0:ST(0)=-ST(0);return; case 0xe1:ST(0)=fabs(ST(0));return; case 0xe4:fcom(ST(0),0);return; case 0xe5:fxam();return;
        case 0xe8:fpush(1);return; case 0xe9:fpush(3.3219280948873623);return; case 0xea:fpush(1.4426950408889634);return; case 0xeb:fpush(M_PI);return; case 0xec:fpush(0.3010299956639812);return; case 0xed:fpush(M_LN2);return; case 0xee:fpush(0);return;
        case 0xf0:ST(0)=exp2(ST(0))-1;return; case 0xf1:ST(1)=ST(1)*log2(ST(0));FPOP();return; case 0xf2:ST(0)=tan(ST(0));fpush(1);return; case 0xf3:ST(1)=atan2(ST(1),ST(0));FPOP();return; case 0xf6:c.top=(c.top-1)&7;return; case 0xf7:c.top=(c.top+1)&7;return;
        case 0xf8:fprem();return; case 0xfa:ST(0)=sqrt(ST(0));return; case 0xfb:{double v=ST(0);ST(0)=sin(v);fpush(cos(v));return;} case 0xfc:ST(0)=fround(ST(0));return; case 0xfd:ST(0)=ldexp(ST(0),(int)ST(1));return; case 0xfe:ST(0)=sin(ST(0));return; case 0xff:ST(0)=cos(ST(0));return; } }
    crash("x87 register form"); }
// ip is a linear address; what programs see (return addresses, near targets) is relative to CS, whose base is not 0 in drivers
#define CB c.sb[CS]
static void call_to(u32 t,u32 nx){ u32 r=nx-CB; push(r,4); dispatch(t+CB); if(c.eip!=r)badret(r); ip=nx; }
static void call_far(u32 off,u32 sel,u32 nx){ u32 r=nx-CB; push(c.seg[CS],4); push(r,4); setseg(CS,(u16)sel); dispatch(off+CB); if(c.eip!=r)badret(r); ip=nx; }
static void poll_ip(void){ u32 s=ip; budget=0; run_irqs(); ip=s; }
// Execute one instruction at ip. Returns 1 when the interpreted function is finished (return or jump into recompiled code).
static int one(void){
    u32 at=ip; os=4; rep=0; sg=-1; int as=0; u8 b;
    for(;;){ b=F8(); switch(b){ case 0x66:os=2;continue; case 0x67:as=1;continue; case 0xf2:rep=2;continue; case 0xf3:rep=1;continue; case 0x26:sg=ES;continue; case 0x2e:sg=CS;continue; case 0x36:sg=SS;continue; case 0x3e:sg=DS;continue; case 0x64:sg=FS;continue; case 0x65:sg=GS;continue; case 0xf0:continue; } break; }
    int n=b&1?os:1; u32 a,t;
    if(b<0x40&&(b&7)<6){ int op=b>>3; switch(b&7){
        case 0: case 1: modrm(as); t=alu(op,rmr(n),reg(rg,n),n); if(op!=7)rmw(n,t); return 0;
        case 2: case 3: modrm(as); t=alu(op,reg(rg,n),rmr(n),n); if(op!=7)sreg(rg,n,t); return 0;
        default: t=alu(op,reg(EAX,n),fetch(n),n); if(op!=7)sreg(EAX,n,t); return 0; } }
    #define JMP(T) do{ ip=(T); if(ip<=at)poll_ip(); if(known(ip)){ dispatch(ip); return 1; } return 0; }while(0)
    switch(b){
    case 0x06: push(c.seg[ES],os); return 0; case 0x07: setseg(ES,(u16)pop(os)); return 0; case 0x0e: push(c.seg[CS],os); return 0; case 0x16: push(c.seg[SS],os); return 0; case 0x17: setseg(SS,(u16)pop(os)); return 0; case 0x1e: push(c.seg[DS],os); return 0; case 0x1f: setseg(DS,(u16)pop(os)); return 0;
    case 0x40 ... 0x47: t=reg(b&7,os)+1; { u8 k=c.cf; t=alu(0,reg(b&7,os),1,os); c.cf=k; } sreg(b&7,os,t); return 0;
    case 0x48 ... 0x4f: { u8 k=c.cf; t=alu(5,reg(b&7,os),1,os); c.cf=k; } sreg(b&7,os,t); return 0;
    case 0x50 ... 0x57: push(reg(b&7,os),os); return 0; case 0x58 ... 0x5f: t=pop(os); sreg(b&7,os,t); return 0;
    case 0x60: t=c.r[ESP]; for(int i=0;i<8;i++)push(i==4?t:reg(i,os),os); return 0; case 0x61: for(int i=7;i>=0;i--){t=pop(os);if(i!=4)sreg(i,os,t);} return 0;
    case 0x68: push(fetch(os),os); return 0; case 0x6a: push((u32)(s8)F8(),os); return 0;
    case 0x69: case 0x6b: { modrm(as); u32 v=rmr(os); s64 y=b==0x6b?(s8)F8():os==4?(s32)fetch(4):(s16)fetch(2),x=os==4?(s32)v:(s16)v,q=x*y; sreg(rg,os,(u32)q); c.cf=c.of=q!=(os==4?(s64)(s32)q:(s64)(s16)q); return 0; }
    case 0x6c: case 0x6d: strop(5,n); return 0; case 0x6e: case 0x6f: strop(6,n); return 0;
    case 0x70 ... 0x7f: t=(u32)(s8)F8(); if(cond(b&15))JMP(ip+t); return 0;
    case 0x80: case 0x81: case 0x82: case 0x83: modrm(as); a=rmr(n); t=b==0x81?fetch(os):(u32)(s8)F8(); { int op=rg; t=alu(op,a,t,n); if(op!=7)rmw(n,t); } return 0;
    case 0x84: case 0x85: modrm(as); alu(4,rmr(n),reg(rg,n),n); return 0; case 0x86: case 0x87: modrm(as); a=rmr(n); t=reg(rg,n); rmw(n,t); sreg(rg,n,a); return 0;
    case 0x88: case 0x89: modrm(as); rmw(n,reg(rg,n)); return 0; case 0x8a: case 0x8b: modrm(as); sreg(rg,n,rmr(n)); return 0;
    case 0x8c: modrm(as); if(mdf==3)sreg(rm,os,c.seg[rg]); else w16(mea,c.seg[rg]); return 0; case 0x8e: modrm(as); setseg(rg,(u16)rmr(2)); return 0;
    case 0x8d: modrm(as); sreg(rg,os,moff); return 0; case 0x8f: t=pop(os); modrm(as); rmw(os,t); return 0;
    case 0x90: return 0; case 0x91 ... 0x97: t=reg(b&7,os); a=reg(EAX,os); sreg(EAX,os,t); sreg(b&7,os,a); return 0;
    case 0x98: if(os==4)c.r[EAX]=(u32)(s16)c.r[EAX]; else W16(EAX,(s8)c.r[EAX]); return 0; case 0x99: if(os==4)c.r[EDX]=(u32)((s32)c.r[EAX]>>31); else W16(EDX,(s16)c.r[EAX]>>15); return 0;
    case 0x9a: a=fetch(4); t=fetch(2); call_far(a,t,ip); return 0; case 0x9b: return 0;
    case 0x9c: push(getfl(),os); return 0; case 0x9d: t=pop(os); setfl(t); poll_ip(); return 0; case 0x9e: sahf(); return 0; case 0x9f: WH(EAX,(u8)getfl()); return 0;
    case 0xa0: case 0xa1: a=fetch(as?2:4)+c.sb[sg>=0?sg:DS]; sreg(EAX,n,mrd(a,n)); return 0; case 0xa2: case 0xa3: a=fetch(as?2:4)+c.sb[sg>=0?sg:DS]; mwr(a,n,c.r[EAX]); return 0;
    case 0xa4: case 0xa5: strop(0,n); return 0; case 0xa6: case 0xa7: strop(1,n); return 0; case 0xa8: case 0xa9: alu(4,c.r[EAX],fetch(n),n); return 0;
    case 0xaa: case 0xab: strop(2,n); return 0; case 0xac: case 0xad: strop(3,n); return 0; case 0xae: case 0xaf: strop(4,n); return 0;
    case 0xb0 ... 0xb7: sreg(b&7,1,F8()); return 0; case 0xb8 ... 0xbf: t=fetch(os); sreg(b&7,os,t); return 0;
    case 0xc0: case 0xc1: modrm(as); a=rmr(n); t=F8(); rmw(n,shift(rg,a,t,n)); return 0; case 0xd0: case 0xd1: modrm(as); rmw(n,shift(rg,rmr(n),1,n)); return 0; case 0xd2: case 0xd3: modrm(as); rmw(n,shift(rg,rmr(n),c.r[ECX],n)); return 0;
    case 0xc2: t=fetch(2); c.eip=pop(4); c.r[ESP]+=t; return 1; case 0xc3: c.eip=pop(4); return 1; case 0xca: t=fetch(2); c.eip=pop(4); setseg(CS,(u16)pop(4)); c.r[ESP]+=t; return 1; case 0xcb: c.eip=pop(4); setseg(CS,(u16)pop(4)); return 1;
    case 0xcf: c.eip=pop(4); setseg(CS,(u16)pop(4)); t=pop(4); setfl(t); return 1;
    case 0xc4: case 0xc5: modrm(as); t=mrd(mea,os); a=r16(mea+(u32)os); sreg(rg,os,t); setseg(b==0xc4?ES:DS,(u16)a); return 0;
    case 0xc6: case 0xc7: modrm(as); t=fetch(n); rmw(n,t); return 0;
    case 0xc8: t=fetch(2); a=F8(); if(a)crash("enter level"); push(c.r[EBP],4); c.r[EBP]=c.r[ESP]; c.r[ESP]-=t; return 0; case 0xc9: c.r[ESP]=c.r[EBP]; c.r[EBP]=pop(4); return 0;
    case 0xcc: return 0; case 0xcd: t=F8(); a=ip; do_int((int)t); ip=a; return 0; case 0xd7: WL(EAX,r8(c.sb[sg>=0?sg:DS]+c.r[EBX]+(u8)c.r[EAX])); return 0;
    case 0xd8 ... 0xdf: fpu(b&7); return 0;
    case 0xe0: case 0xe1: case 0xe2: t=(u32)(s8)F8(); if(--c.r[ECX]&&(b==0xe2||c.zf==(b==0xe1)))JMP(ip+t); return 0; case 0xe3: t=(u32)(s8)F8(); if(!(as?(u16)c.r[ECX]:c.r[ECX]))JMP(ip+t); return 0;
    case 0xe4: case 0xe5: t=F8(); sreg(EAX,n,io_in(t,n)); return 0; case 0xe6: case 0xe7: t=F8(); io_out(t,reg(EAX,n),n); return 0; case 0xec: case 0xed: sreg(EAX,n,io_in(DX,n)); return 0; case 0xee: case 0xef: io_out(DX,reg(EAX,n),n); return 0;
    case 0xe8: t=fetch(4); call_to(ip+t-CB,ip); return 0; case 0xe9: t=fetch(4); JMP(ip+t); case 0xeb: t=(u32)(s8)F8(); JMP(ip+t); case 0xea: a=fetch(4); setseg(CS,(u16)fetch(2)); JMP(a+CB);
    case 0xf4: a=ip; hlt(); ip=a; return 0; case 0xf5: c.cf^=1; return 0; case 0xf8: c.cf=0; return 0; case 0xf9: c.cf=1; return 0; case 0xfa: c.iff=0; return 0; case 0xfb: c.iff=1; poll_ip(); return 0; case 0xfc: c.df=0; return 0; case 0xfd: c.df=1; return 0;
    case 0xf6: case 0xf7: modrm(as); a=rmr(n); switch(rg){ case 0: case 1: alu(4,a,fetch(n),n); return 0; case 2: rmw(n,~a); return 0; case 3: t=alu(5,0,a,n); rmw(n,t); return 0;
        case 4: if(n==4)mul32(a);else if(n==2)mul16((u16)a);else mul8((u8)a); return 0; case 5: if(n==4)imul32(a);else if(n==2)imul16((u16)a);else imul8((u8)a); return 0;
        case 6: if(n==4)div32(a,at);else if(n==2)div16((u16)a,at);else div8((u8)a,at); return 0; default: if(n==4)idiv32(a,at);else if(n==2)idiv16((u16)a,at);else idiv8((u8)a,at); return 0; }
    case 0xfe: case 0xff: modrm(as); switch(rg){ case 0: case 1: { u8 k=c.cf; t=alu(rg?5:0,rmr(n),1,n); c.cf=k; rmw(n,t); return 0; }
        case 2: t=rmr(4); call_to(t,ip); return 0; case 3: t=r32(mea); a=r16(mea+4); call_far(t,a,ip); return 0; case 4: t=rmr(4); JMP(t+CB); case 5: t=r32(mea); setseg(CS,r16(mea+4)); JMP(t+CB); case 6: push(rmr(os),os); return 0; } break;
    case 0x0f: b=F8(); switch(b){
        case 0x80 ... 0x8f: t=fetch(4); if(cond(b&15))JMP(ip+t); return 0; case 0x90 ... 0x9f: modrm(as); rmw(1,(u32)cond(b&15)); return 0;
        case 0xa0: push(c.seg[FS],os); return 0; case 0xa1: setseg(FS,(u16)pop(os)); return 0; case 0xa8: push(c.seg[GS],os); return 0; case 0xa9: setseg(GS,(u16)pop(os)); return 0;
        case 0xaf: { modrm(as); u32 v=rmr(os),w=reg(rg,os); s64 q=os==4?(s64)(s32)v*(s32)w:(s64)(s16)v*(s16)w; sreg(rg,os,(u32)q); c.cf=c.of=q!=(os==4?(s64)(s32)q:(s64)(s16)q); return 0; }
        case 0xb6: modrm(as); sreg(rg,os,rmr(1)); return 0; case 0xb7: modrm(as); sreg(rg,os,rmr(2)); return 0; case 0xbe: modrm(as); sreg(rg,os,(u32)(s8)rmr(1)); return 0; case 0xbf: modrm(as); sreg(rg,os,(u32)(s16)rmr(2)); return 0;
        case 0xb2: case 0xb4: case 0xb5: modrm(as); t=mrd(mea,os); a=r16(mea+(u32)os); sreg(rg,os,t); setseg(b==0xb2?SS:b==0xb4?FS:GS,(u16)a); return 0;
        case 0xa4: case 0xa5: case 0xac: case 0xad: modrm(as); a=rmr(os); t=(b&1?c.r[ECX]:F8())&31; if(os!=4)crash("shld16"); if(t)rmw(4,b<0xa8?shld32(a,reg(rg,4),t):shrd32(a,reg(rg,4),t)); return 0;
        case 0xba: modrm(as); a=rmr(os); t=F8()&(u32)(os*8-1); c.cf=a>>t&1; if(rg==5)rmw(os,a|1u<<t); else if(rg==6)rmw(os,a&~(1u<<t)); else if(rg==7)rmw(os,a^1u<<t); return 0;
        case 0xa3: case 0xab: case 0xb3: case 0xbb: modrm(as); t=reg(rg,os); if(mdf!=3)mea+=(u32)((s32)t>>5)*4; t&=31; a=rmr(4); c.cf=a>>t&1; if(b!=0xa3)rmw(4,b==0xab?a|1u<<t:b==0xb3?a&~(1u<<t):a^1u<<t); return 0;
        case 0xbc: case 0xbd: modrm(as); a=rmr(os); c.zf=!a; if(a)sreg(rg,os,b==0xbc?(u32)__builtin_ctz(a):31-(u32)__builtin_clz(a)); return 0;
        case 0xc8 ... 0xcf: c.r[b&7]=__builtin_bswap32(c.r[b&7]); return 0;
        case 0x00: modrm(as); if(rg==0)rmw(2,0x28); else c.zf=1; return 0;              // sldt, verr, verw
        case 0x01: modrm(as); if(rg<2){ w16(mea,0x7ff); w32(mea+2,0); } else if(rg==4)rmw(2,0x31); return 0;   // sgdt, sidt, smsw
        case 0x02: modrm(as); sreg(rg,os,0xc09300); c.zf=1; return 0; case 0x03: modrm(as); sreg(rg,os,~0u); c.zf=1; return 0;   // lar, lsl
        case 0x20: modrm(as); c.r[rm]=0x31; return 0; case 0x22: modrm(as); return 0; case 0xa2: c.r[EAX]=0; return 0; } break;
    }
    WARN("interpreter: opcode %02x at %x (%02x %02x %02x %02x %02x %02x)\n",b,at,r8(at),r8(at+1),r8(at+2),r8(at+3),r8(at+4),r8(at+5)); crash("unknown instruction"); return 1; }
void interp(u32 a){ ip=a; for(;;){ if(__builtin_expect((budget-=2)<0,0)){ u32 s=ip; run_irqs(); ip=s; } if(one())return; } }
void interp_eip(void){ interp(c.eip+CB); }
void step(u32 a){ u32 s=ip; ip=a; one(); ip=s; }
