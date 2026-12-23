// Functions listed as HOT in tools/games/NAME.py (pixel loops: no calls, no x87, no segment loads) work on a copy of the registers of their
// own, named `c` like the real ones, so that the compiler can keep them in the Mac's registers. The real ones are up to date
// whenever anything else runs: at polls, on return, at a divide error.
#pragma once
#include "cpu.h"
struct hot { u32 r[8]; u8 cf,zf,sf,of,pr,df,iff; u32 sb[6]; };
#define HF(X) X(cf) X(zf) X(sf) X(of) X(pr) X(df) X(iff)
INL void hot_load(struct hot*h){ for(int i=0;i<8;i++)h->r[i]=c.r[i]; for(int i=0;i<6;i++)h->sb[i]=c.sb[i];
#define X(f) h->f=c.f;
    HF(X)
#undef X
}
INL void hot_save(const struct hot*h){ for(int i=0;i<8;i++)c.r[i]=h->r[i];
#define X(f) c.f=h->f;
    HF(X)
#undef X
}
INL void hot_ret(struct hot*h,u32 n){ u32 e=r32(h->r[4]); h->r[4]+=n; hot_save(h); c.eip=e; }
__attribute__((noinline,cold)) static void hot_poll(struct hot*h){ hot_save(h); run_irqs(); hot_load(h); }
__attribute__((noinline,cold)) static void hot_div(struct hot*h,u32 at){ hot_save(h); div_error(at); hot_load(h); }
#define HOT() struct hot c; hot_load(&c)
// (the slow ways out work on another copy: the address of `c` itself never leaves the function)
#define HPOLL() do{if(__builtin_expect(--budget<0,0)){struct hot t_=c;hot_poll(&t_);c=t_;}}while(0)
#define HRET(n) do{hot_ret(&c,n);return;}while(0)
#define HTAIL(f) do{hot_save(&c);TAIL(f);}while(0)
INL void himul16(struct hot*h,u16 b){ s32 q=(s32)(s16)h->r[0]*(s16)b; h->r[0]=(h->r[0]&0xffff0000u)|(u16)q; h->r[2]=(h->r[2]&0xffff0000u)|(u16)(q>>16); h->cf=h->of=q!=(s16)q; }
INL void himul32(struct hot*h,u32 b){ s64 q=(s64)(s32)h->r[0]*(s32)b; h->r[0]=(u32)q; h->r[2]=(u32)(q>>32); h->cf=h->of=q!=(s32)q; }
INL int hidiv16(struct hot*h,u16 b){ s32 n=(s32)(h->r[2]<<16|(u16)h->r[0]),d=(s16)b; if(!d||(d==-1&&n==INT32_MIN)||n/d!=(s16)(n/d))return 0; h->r[0]=(h->r[0]&0xffff0000u)|(u16)(n/d); h->r[2]=(h->r[2]&0xffff0000u)|(u16)(n%d); return 1; }
INL int hidiv32(struct hot*h,u32 b){ s64 n=(s64)((u64)h->r[2]<<32|h->r[0]),d=(s32)b; if(!d||(d==-1&&n==INT64_MIN)||n/d!=(s32)(n/d))return 0; h->r[0]=(u32)(n/d); h->r[2]=(u32)(n%d); return 1; }
#define HDIV(k,b,at) do{if(__builtin_expect(!hidiv##k(&c,b),0)){struct hot t_=c;hot_div(&t_,at);c=t_;}}while(0)
INL u32 hrol32(struct hot*h,u32 a,u32 k){ if(!k)return a; k&=31; u32 r=k?a<<k|a>>(32-k):a; h->cf=r&1; h->of=(r>>31^h->cf)&1; return r; }
#define HSI (h->sb[DS]+h->r[ESI])
#define HDI (h->sb[ES]+h->r[EDI])
INL void hstr_movs(struct hot*h,int sz,int rep){ u32 n=rep?h->r[ECX]:1,d=h->df?-sz:sz; for(;n;n--){ if(sz==1)w8(HDI,r8(HSI));else if(sz==2)w16(HDI,r16(HSI));else w32(HDI,r32(HSI)); h->r[ESI]+=d;h->r[EDI]+=d; } if(rep)h->r[ECX]=0; }
INL void hstr_stos(struct hot*h,int sz,int rep){ u32 n=rep?h->r[ECX]:1,d=h->df?-sz:sz; for(;n;n--){ if(sz==1)w8(HDI,h->r[0]);else if(sz==2)w16(HDI,h->r[0]);else w32(HDI,h->r[0]); h->r[EDI]+=d; } if(rep)h->r[ECX]=0; }
INL void hstr_lods(struct hot*h,int sz,int rep){ u32 n=rep?h->r[ECX]:1,d=h->df?-sz:sz; for(;n;n--){ if(sz==1)h->r[0]=(h->r[0]&0xffffff00u)|r8(HSI);else if(sz==2)h->r[0]=(h->r[0]&0xffff0000u)|r16(HSI);else h->r[0]=r32(HSI); h->r[ESI]+=d; } if(rep)h->r[ECX]=0; }
