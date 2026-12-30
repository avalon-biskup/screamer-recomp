// Made by convert/mkgames.py from runtime/*.h: do not edit
#include "headers.h"
const std::map<std::string, std::string> headers = {
{"cpu.h", R"~~(// Guest CPU model for statically recompiled 32-bit flat x86 code.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
// Guest memory lives at a fixed host address; the whole 4GB guest space is reserved so wild accesses fault.
#define M ((u8*)0x8000000000ull)
enum { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI }; enum { ES, CS, SS, DS, FS, GS };
typedef struct {
    u32 r[8];
    u8 cf, zf, sf, of, pr, df, iff;      // pr = last result byte (parity)
    u32 eip;                             // only meaningful right after a ret
    u16 seg[6]; u32 sb[6];               // selectors and their bases
    double st[8]; u32 top; u16 fcw; u16 fc; // x87; fc = C0..C3 in fsw bit positions
    u32 trace[256]; u32 ti;
} cpu_t;
extern cpu_t c; extern int budget;
struct fent { u32 addr; void (*fn)(void); };
struct patch { u32 addr; u8 size; u16 bytes; };
struct module { const struct fent*f; int n; u32 base, end, entry, esp; const struct patch*patched; const u32*insn; int ninsn; const u32(*obj)[2]; int nobj; }; extern const struct module mod;
#define BIAS 0x400000u        // run-time address = link address + BIAS
void run_irqs(void); void dispatch(u32 addr); void badret(u32 want); void do_int(int n);
u32 io_in(u32 port, int sz); void io_out(u32 port, u32 v, int sz); void setseg(int s, u16 v); void hlt(void); void div_error(u32 addr);
void step(u32 addr); void interp(u32 addr); void interp_eip(void);      // interp.c: one instruction; until it returns
#define INL static inline __attribute__((always_inline))
#define MA(n,T) INL T r##n(u32 a){T v;memcpy(&v,M+a,sizeof v);return v;} INL void w##n(u32 a,T v){memcpy(M+a,&v,sizeof v);}
MA(8,u8) MA(16,u16) MA(32,u32) MA(64,u64) MA(f32_,float) MA(f64_,double)
INL double rf32(u32 a){return rf32_(a);} INL void wf32(u32 a,double v){wf32_(a,(float)v);}
INL double rf64(u32 a){return rf64_(a);} INL void wf64(u32 a,double v){wf64_(a,v);}
double rf80(u32 a); void wf80(u32 a, double v); void fsave(u32 a); void frstor(u32 a); void fstenv(u32 a); void fldenv(u32 a); void fninit(void); void fprem(void); void fxam(void);
#define W16(i,v) (c.r[i]=(c.r[i]&0xffff0000u)|(u16)(v))
#define WL(i,v) (c.r[i]=(c.r[i]&0xffffff00u)|(u8)(v))
#define WH(i,v) (c.r[i]=(c.r[i]&0xffff00ffu)|((u32)(u8)(v)<<8))
#define PAR(x) (!(__builtin_popcount(x)&1))
#define POLL() do{if(__builtin_expect(--budget<0,0))run_irqs();}while(0)
#define POLL_IF() POLL()
#define ENTER(a) (c.trace[c.ti++&255]=(a))
#define CALL(f,nx) do{c.r[4]-=4;w32(c.r[4],nx);f();if(__builtin_expect(c.eip!=(nx),0))badret(nx);}while(0)
#define CALLD(t,nx) do{u32 t_=(t);c.r[4]-=4;w32(c.r[4],nx);dispatch(t_);if(c.eip!=(nx))badret(nx);}while(0)
#define CALLF(p,nx) do{u32 p_=(p),t_=r32(p_);u16 s_=r16(p_+4);c.r[4]-=8;w32(c.r[4]+4,c.seg[CS]);w32(c.r[4],nx);setseg(CS,s_);dispatch(t_+c.sb[CS]);if(c.eip!=(nx))badret(nx);}while(0)
#define JMPF(p) do{u32 p_=(p),t_=r32(p_);setseg(CS,r16(p_+4));dispatch(t_+c.sb[CS]);return;}while(0)
#define RETF(n) do{c.eip=r32(c.r[4]);u16 s_=r16(c.r[4]+4);c.r[4]+=(n);setseg(CS,s_);return;}while(0)
#define TAIL(f) __attribute__((musttail)) return f()
#define TAILD(t) do{u32 t_=(t);dispatch(t_);return;}while(0)
#define RET(n) do{c.eip=r32(c.r[4]);c.r[4]+=(n);return;}while(0)
#define IRET() do{c.eip=r32(c.r[4]);setseg(CS,r16(c.r[4]+4));u32 f_=r32(c.r[4]+8);c.r[4]+=12;setfl(f_);return;}while(0)
INL u32 getfl(void){return c.cf|2|PAR(c.pr)<<2|c.zf<<6|c.sf<<7|c.iff<<9|c.df<<10|c.of<<11;}
INL void setfl(u32 f){c.cf=f&1;c.pr=f&4?0:1;c.zf=f>>6&1;c.sf=f>>7&1;c.iff=f>>9&1;c.df=f>>10&1;c.of=f>>11&1;}
INL void sahf(void){u8 f=c.r[0]>>8;c.cf=f&1;c.pr=f&4?0:1;c.zf=f>>6&1;c.sf=f>>7;}
// rotates
#define ROT(n,T) INL T rol##n(T a,u32 k){if(!k)return a;k&=n-1;T r=k?(T)(a<<k|a>>(n-k)):a;c.cf=r&1;c.of=(r>>(n-1)^c.cf)&1;return r;} \
 INL T ror##n(T a,u32 k){if(!k)return a;k&=n-1;T r=k?(T)(a>>k|a<<(n-k)):a;c.cf=r>>(n-1)&1;c.of=(r>>(n-1)^r>>(n-2))&1;return r;} \
 INL T rcl##n(T a,u32 k){if(!k)return a;while(k--){u8 o=a>>(n-1)&1;a=(T)(a<<1|c.cf);c.cf=o;}c.of=(a>>(n-1)^c.cf)&1;return a;} \
 INL T rcr##n(T a,u32 k){if(!k)return a;while(k--){u8 o=a&1;a=(T)(a>>1|(T)((T)c.cf<<(n-1)));c.cf=o;}c.of=(a>>(n-1)^a>>(n-2))&1;return a;}
ROT(8,u8) ROT(16,u16) ROT(32,u32)
INL u32 shld32(u32 a,u32 b,u32 k){if(!k)return a;u32 r=a<<k|b>>(32-k);c.cf=a>>(32-k)&1;c.zf=!r;c.sf=r>>31;c.pr=r;c.of=(r^a)>>31;return r;}
INL u32 shrd32(u32 a,u32 b,u32 k){if(!k)return a;u32 r=a>>k|b<<(32-k);c.cf=a>>(k-1)&1;c.zf=!r;c.sf=r>>31;c.pr=r;c.of=(r^a)>>31;return r;}
INL void mul32(u32 b){u64 q=(u64)c.r[0]*b;c.r[0]=q;c.r[2]=q>>32;c.cf=c.of=c.r[2]!=0;}
INL void mul16(u16 b){u32 q=(u32)(u16)c.r[0]*b;W16(0,q);W16(2,q>>16);c.cf=c.of=q>>16!=0;}
INL void mul8(u8 b){u16 q=(u16)((u8)c.r[0]*b);W16(0,q);c.cf=c.of=q>>8!=0;}
INL void imul32(u32 b){s64 q=(s64)(s32)c.r[0]*(s32)b;c.r[0]=(u32)q;c.r[2]=(u32)(q>>32);c.cf=c.of=q!=(s32)q;}
INL void imul16(u16 b){s32 q=(s32)(s16)c.r[0]*(s16)b;W16(0,q);W16(2,q>>16);c.cf=c.of=q!=(s16)q;}
INL void imul8(u8 b){s16 q=(s16)((s8)c.r[0]*(s8)b);W16(0,q);c.cf=c.of=q!=(s8)q;}
INL void div32(u32 b,u32 at){u64 n=(u64)c.r[2]<<32|c.r[0];if(!b||n/b>>32){div_error(at);return;}c.r[0]=n/b;c.r[2]=n%b;}
INL void div16(u16 b,u32 at){u32 n=c.r[2]<<16|(u16)c.r[0];if(!b||n/b>>16){div_error(at);return;}W16(0,n/b);W16(2,n%b);}
INL void div8(u8 b,u32 at){u16 n=c.r[0];if(!b||n/b>>8){div_error(at);return;}u8 q=n/b,m=n%b;WL(0,q);WH(0,m);}
INL void idiv32(u32 b,u32 at){s64 n=(s64)((u64)c.r[2]<<32|c.r[0]);s64 d=(s32)b;if(!d||(d==-1&&n==INT64_MIN)||n/d!=(s32)(n/d)){div_error(at);return;}c.r[0]=(u32)(n/d);c.r[2]=(u32)(n%d);}
INL void idiv16(u16 b,u32 at){s32 n=(s32)(c.r[2]<<16|(u16)c.r[0]);s32 d=(s16)b;if(!d||(d==-1&&n==INT32_MIN)||n/d!=(s16)(n/d)){div_error(at);return;}W16(0,n/d);W16(2,n%d);}
INL void idiv8(u8 b,u32 at){s16 n=c.r[0];s8 d=b;if(!d||n/d!=(s8)(n/d)){div_error(at);return;}u8 q=n/d,m=n%d;WL(0,q);WH(0,m);}
// string ops: sz = 1/2/4, rep = 0 none, 1 rep/repe, 2 repne
#define SI (c.sb[DS]+c.r[ESI])
#define DI (c.sb[ES]+c.r[EDI])
INL void str_movs(int sz,int rep){u32 n=rep?c.r[ECX]:1,d=c.df?-sz:sz;
    for(;n;n--){if(sz==1)w8(DI,r8(SI));else if(sz==2)w16(DI,r16(SI));else w32(DI,r32(SI));c.r[ESI]+=d;c.r[EDI]+=d;} if(rep)c.r[ECX]=0;}
INL void str_stos(int sz,int rep){u32 n=rep?c.r[ECX]:1,d=c.df?-sz:sz;
    for(;n;n--){if(sz==1)w8(DI,c.r[0]);else if(sz==2)w16(DI,c.r[0]);else w32(DI,c.r[0]);c.r[EDI]+=d;} if(rep)c.r[ECX]=0;}
INL void str_lods(int sz,int rep){u32 n=rep?c.r[ECX]:1,d=c.df?-sz:sz;
    for(;n;n--){if(sz==1)WL(0,r8(SI));else if(sz==2)W16(0,r16(SI));else c.r[0]=r32(SI);c.r[ESI]+=d;} if(rep)c.r[ECX]=0;}
INL void cmpfl(u32 a,u32 b,int sz){u32 m=sz==4?~0u:(1u<<sz*8)-1;a&=m;b&=m;u32 r=(a-b)&m;int t=sz*8-1;c.cf=a<b;c.zf=!r;c.sf=r>>t;c.pr=r;c.of=((a^b)&(a^r))>>t&1;}
INL u32 rsz(u32 a,int sz){return sz==1?r8(a):sz==2?r16(a):r32(a);}
INL void str_scas(int sz,int rep){u32 d=c.df?-sz:sz;
    if(!rep){cmpfl(c.r[0],rsz(DI,sz),sz);c.r[EDI]+=d;return;}
    while(c.r[ECX]){c.r[ECX]--;cmpfl(c.r[0],rsz(DI,sz),sz);c.r[EDI]+=d;if(c.zf!=(rep==1))break;}}
INL void str_cmps(int sz,int rep){u32 d=c.df?-sz:sz;
    if(!rep){cmpfl(rsz(SI,sz),rsz(DI,sz),sz);c.r[ESI]+=d;c.r[EDI]+=d;return;}
    while(c.r[ECX]){c.r[ECX]--;cmpfl(rsz(SI,sz),rsz(DI,sz),sz);c.r[ESI]+=d;c.r[EDI]+=d;if(c.zf!=(rep==1))break;}}
// x87 (double precision)
#define ST(i) c.st[(c.top+(i))&7]
#define FPOP() (c.top=(c.top+1)&7)
INL void fpush(double v){c.top=(c.top-1)&7;c.st[c.top]=v;}
INL void fcom(double a,double b){c.fc=isnan(a)||isnan(b)?0x4500:a<b?0x100:a==b?0x4000:0;}
INL u16 fsw(void){return c.fc|(u16)(c.top<<11);}
INL double fround(double v){switch(c.fcw>>10&3){case 0:return rint(v);case 1:return floor(v);case 2:return ceil(v);default:return trunc(v);}}
INL s32 f2i32(double v){v=fround(v);return v>=-2147483648.0&&v<=2147483647.0?(s32)v:INT32_MIN;}
INL s64 f2i64(double v){v=fround(v);return v>=-9.2233720368547758e18&&v<9.2233720368547758e18?(s64)v:INT64_MIN;}
// condition of a one-byte conditional jump that the program rewrites
INL int cond(int n){ int r; switch(n>>1&7){case 0:r=c.of;break;case 1:r=c.cf;break;case 2:r=c.zf;break;case 3:r=c.cf|c.zf;break;case 4:r=c.sf;break;case 5:r=PAR(c.pr);break;case 6:r=c.sf!=c.of;break;default:r=c.zf|(c.sf!=c.of);} return (r!=0)^(n&1); }
INL int jcc_rt(u8 op){ return op==0xeb||(op>>4==7&&cond(op&15)); }
)~~"},
{"game.h", R"~~(// What each game adds to the runtime (games/*.c)
#pragma once
void game_init(void);          // the image is loaded, nothing has run yet
extern const char game_name[]; extern const char game_exe[];
void glide_call(int index);
// Called by the recompiled code where tools/games/NAME.py puts a hook
void set_view(void); void exact(void); void pad_in(void); void pad_out(void); void idle(unsigned at,unsigned want); void hud_begin(void); void view_draw(void); int view_call(int kind); void tw_tick(u32 ticks);
void world_draw(void); void op(int kind); void flip(void);
// Widescreen: extra picture columns on each side of the 3D view (games/*.c), used by the patched view constants;
// wo: how far the projection centre is moved (Screamer 2: = wx; Screamer 1 draws the wide view in windows of 640 columns)
// rx: last column drawn (Screamer 1)
extern u32 wx, wo, rx;
static inline u32 corner_x(u32 x){ return (u32)((int)x*(int)(320+wx)/1280); }
static inline u32 corner_z(u32 z){ return (u32)((int)z/4); }
extern int wait_ticks;           // ticks of 1/100 s that a step takes (tween.c)
)~~"},
{"hot.h", R"~~(// Functions listed as HOT in tools/games/NAME.py (pixel loops: no calls, no x87, no segment loads) work on a copy of the registers of their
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
)~~"},
};
const std::map<std::string, std::string> need_lists = {
{"screamer1", R"~~(; what this game's program hands to its converted code (runtime/cpu.h, game.h)
EXPORTS
badret
dispatch
div_error
do_int
fldenv
flip
fninit
fprem
frstor
fsave
fstenv
fxam
glide_call
hlt
hud_begin
idle
interp
interp_eip
io_in
io_out
op
pad_in
pad_out
rf80
run_irqs
set_view
setseg
step
tw_tick
view_call
view_draw
wf80
world_draw
c DATA
budget DATA
wx DATA
wo DATA
rx DATA
wait_ticks DATA
; Windows only: elsewhere these come from the C library
memcpy
memset
memmove
memcmp
exp2
log2
tan
atan2
remainder
sin
cos
sincos
ldexp
fmod
floor
ceil
trunc
rint
nearbyint
round
)~~"},
{"screamer2", R"~~(; what this game's program hands to its converted code (runtime/cpu.h, game.h)
EXPORTS
badret
dispatch
div_error
do_int
exact
fldenv
flip
fninit
fprem
frstor
fsave
fstenv
fxam
glide_call
hlt
hud_begin
idle
interp
interp_eip
io_in
io_out
op
pad_in
pad_out
rf80
run_irqs
set_view
setseg
step
tw_tick
view_call
view_draw
wf80
world_draw
c DATA
budget DATA
wx DATA
wo DATA
rx DATA
wait_ticks DATA
; Windows only: elsewhere these come from the C library
memcpy
memset
memmove
memcmp
exp2
log2
tan
atan2
remainder
sin
cos
sincos
ldexp
fmod
floor
ceil
trunc
rint
nearbyint
round
)~~"},
{"rally", R"~~(; what this game's program hands to its converted code (runtime/cpu.h, game.h)
EXPORTS
badret
dispatch
div_error
do_int
exact
fldenv
flip
fninit
fprem
frstor
fsave
fstenv
fxam
glide_call
hlt
hud_begin
idle
interp
interp_eip
io_in
io_out
op
pad_in
pad_out
rf80
run_irqs
set_view
setseg
step
tw_tick
view_call
view_draw
wf80
world_draw
c DATA
budget DATA
wx DATA
wo DATA
rx DATA
wait_ticks DATA
; Windows only: elsewhere these come from the C library
memcpy
memset
memmove
memcmp
exp2
log2
tan
atan2
remainder
sin
cos
sincos
ldexp
fmod
floor
ceil
trunc
rint
nearbyint
round
)~~"},
};
