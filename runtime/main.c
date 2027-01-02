// Start-up, guest memory, dispatch, interrupt delivery, x87 slow paths
#include "rt.h"
#include "pad.h"
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <signal.h>
#include <sys/mman.h>
#include <execinfo.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#else
#include <sys/prctl.h>
#endif
#endif
u64 log_t0; cpu_t c; int budget, verbose; char game_dir[1024], save_dir[1024]; int opt_wide=1, opt_fps60=1, opt_mute, opt_fullscreen, opt_upscale; double opt_aspect=16./9;
static void (**ftab)(void); static jb_t exitjb; static u8*orig;
// The program's clock. Tests can run it faster (script command `speed`): everything the game sees stays in step.
static u64 cl_real,cl_virt; static unsigned cl_k=1;
// Tests on a busy computer (SCR_CALM=1): time spent waiting for the processor does not count, longer gaps are cut to 2 ms.
static u64 calm(void){ static pthread_mutex_t m=PTHREAD_MUTEX_INITIALIZER; static u64 last,v; pthread_mutex_lock(&m); u64 r=real_ns(); if(!last){ last=v=r; } u64 d=r-last; last=r; v+=d>2000000?2000000:d; u64 o=v; pthread_mutex_unlock(&m); return o; }
static u64 raw_ns(void){ static int on=-1; if(on<0)on=getenv("SCR_CALM")!=0; return on?calm():real_ns(); }
u64 now_ns(void){ u64 t=raw_ns(); return cl_k==1&&!cl_real?t:cl_virt+(t-cl_real)*cl_k; }
void clock_speed(unsigned k){ u64 v=now_ns(); cl_real=raw_ns(); cl_virt=v; cl_k=k?k:1; }
void clock_back(u64 v){ cl_real=raw_ns(); cl_virt=v; }   // tests: as if no time had passed since V
void nap_ns(u64 ns){ nap_real(ns/cl_k); }

#ifndef _WIN32
static void win_stack(void){ void*b[40]; int n=backtrace(b,40); backtrace_symbols_fd(b,n,2); }
#endif
static void dump(void){
    WARN("eax=%08x ebx=%08x ecx=%08x edx=%08x esi=%08x edi=%08x ebp=%08x esp=%08x eip=%08x ds=%x es=%x fs=%x gs=%x\n",c.r[0],c.r[3],c.r[1],c.r[2],c.r[6],c.r[7],c.r[5],c.r[4],c.eip,c.sb[DS],c.sb[ES],c.sb[FS],c.sb[GS]);
    WARN("recent functions (latest last, link addresses):"); for(int i=40;i>0;i--) WARN(" %x",c.trace[(c.ti-(u32)i)&255]); WARN("\nstack:"); for(u32 i=0;i<24;i++){ u32 a=c.r[4]+i*4; if(a<RAM_SIZE-4)WARN(" %x",r32(a)); } WARN("\n"); }
// Past the end of memory: a DOS PC gave junk and went on. Screamer's road drawing reads there after a division that went wrong (a sliver of road; seen in about every third run of its intro),
// so the place gets empty memory. Not without end: a program that has lost its way is still stopped.
int stray(u64 a,int(*open_page)(void*,size_t)){ static int n; if(a<RAM_SIZE||a>=1ull<<32||n>=2000)return 0; if(n++<10)WARN("stray access at %llx\n",(unsigned long long)a); return open_page(M+(a&~0xffffull),65536); }
void crash(const char*why){ static int in; if(in++)_exit(3); WARN("CRASH: %s\n",why);
#ifdef _WIN32
    win_keys(0);
#endif
    dump(); win_stack(); fflush(0); _exit(3); }
void div_error(u32 a){ static int n; if(n++<20) WARN("divide error at %x (eax=%x edx=%x)\n",a-BIAS,c.r[0],c.r[2]); c.r[0]=0; }
void hlt(void){ nap_ns(300000); budget=0; run_irqs(); }
#ifndef _WIN32
static int open_page(void*p,size_t n){ return !mprotect(p,n,PROT_READ|PROT_WRITE); }
static void onsegv(int s,siginfo_t*si,void*u){ (void)u; if((s==SIGSEGV||s==SIGBUS)&&stray((u64)si->si_addr-(u64)M,open_page))return; char t[100]; snprintf(t,sizeof t,"signal %d, guest address %llx",s,(unsigned long long)((u64)si->si_addr-(u64)M)); crash(t); }
#endif

// --- interrupts ---------------------------------------------------------
#define IRQ_MAGIC 0xffff0000u
static jb_t irqjb[32]; static int irqd;
static void deliver(int vec);
static void bios_stub(int n){            // default handler for a hardware vector
    if(n==8){ w32(0x46c,r32(0x46c)+1); if(pmvec[0x1c].off!=BIOS_STUB+0x1c) deliver(0x1c); io_out(0x20,0x20,1); }
    else if(n==9){ kbd_bios_irq(); io_out(0x20,0x20,1); }
    else if(n>=0x70&&n<0x78){ io_out(0xa0,0x20,1); io_out(0x20,0x20,1); }
    else if(n==0x1c) ;
    else if(n>=0x0a&&n<0x10) io_out(0x20,0x20,1);
    else { c.eip=0; do_int(n); }
    IRET(); }
static int onlyint; // SCR_INTERP=1: run everything in the interpreter, to tell translation errors from runtime errors
int known(u32 a){ return a>=code_mod.base&&a<code_mod.end&&!onlyint&&ftab[a-code_mod.base]; }
// addresses inside the program that were reached but are no entry point: candidates for tools/games/NAME.entries
static void missed(u32 a){ static u32 seen[4096]; static int n; for(int i=0;i<n;i++)if(seen[i]==a)return; if(n<4096)seen[n++]=a; LOG("interpreting %x\n",a-BIAS);
    const char*f=getenv("SCR_ENTRIES"); if(f){ FILE*o=fopen(f,"a"); if(o){ fprintf(o,"%x\n",a-BIAS); fclose(o); } } }
void dispatch(u32 a){
    if(a>=code_mod.base&&a<code_mod.end){ void(*f)(void)=ftab[a-code_mod.base]; if(onlyint){interp(a);return;} if(f){ f(); return; } missed(a); interp(a); return; }
    if(a>=BIOS_STUB&&a<BIOS_STUB+256){ bios_stub((int)(a-BIOS_STUB)); return; }
    if(a>=0x10000&&a<RAM_SIZE){ interp(a); return; }        // code loaded or generated at run time
    char t[80]; snprintf(t,sizeof t,"jump to %08x",a); crash(t); }
// A callee came back to somewhere other than its call site: push/ret tricks, _chain_intr, stack switches.
__attribute__((noinline)) void badret(u32 want){
    while(c.eip!=want){ u32 d=c.eip-IRQ_MAGIC; if(d<32){ if((int)d<irqd) LONGJMP(irqjb[d]); } dispatch(c.eip+c.sb[CS]); } }
static void deliver(int vec){
    if(irqd>=30){ WARN("irq nesting too deep\n"); return; }
    u32 magic=IRQ_MAGIC+(u32)irqd,fl=getfl(); u32 sp=c.r[4]; u16 cs=c.seg[CS];
    c.r[4]-=12; w32(c.r[4]+8,fl); w32(c.r[4]+4,c.seg[CS]); w32(c.r[4],magic); c.iff=0; int d=irqd++;
    if(!SETJMP(irqjb[d])){ setseg(CS,pmvec[vec].sel); dispatch(pmvec[vec].off+c.sb[CS]); if(c.eip!=magic) badret(magic); }
    irqd=d; setseg(CS,cs); if(c.r[4]!=sp) WARN("irq %x: stack %x -> %x\n",vec,sp,c.r[4]); }
void run_irqs(void){
    static u64 last; budget=400; u64 t=now_ns(); if(t-last>20000){ last=t; hw_tick(t); }
    int n; for(int k=0;k<4&&c.iff&&(n=pic_next())>=0;k++) deliver(n<8?8+n:0x70+n-8); }
void call_guest(u32 link){ c.r[4]-=4; w32(c.r[4],0xfffe0000u); dispatch(link+BIAS); if(c.eip!=0xfffe0000u)badret(0xfffe0000u); }
void quit_game(int code){
#ifdef _WIN32
    win_keys(0);
#endif
    smc_audit(); fflush(0); _exit(code); }
__attribute__((noinline)) void guest_exit(int code){ (void)code; LONGJMP(exitjb); }
// Has the program changed code in a way the recompiler did not foresee? (constants it did foresee are read from memory)
void smc_audit(void){
    const char*f=getenv("SCR_SMC"); if(!f&&!verbose)return; FILE*o=f?fopen(f,"a"):0; int pi=0,bad=0;
    for(int k=0;k<code_mod.ninsn;k++){ u32 a=code_mod.insn[k],e=k+1<code_mod.ninsn?code_mod.insn[k+1]:a+1; while(code_mod.patched[pi].addr&&code_mod.patched[pi].addr<a)pi++; const struct patch*p=code_mod.patched[pi].addr==a?&code_mod.patched[pi]:0;
        for(u32 q=a;q<e&&q<a+15;q++) if(M[q]!=orig[q-code_mod.base]&&!(p&&p->bytes>>(q-a)&1)){ if(bad++<40)WARN("unforeseen code change at %x (instruction %x): %02x -> %02x\n",q-BIAS,a-BIAS,orig[q-code_mod.base],M[q]); if(o)fprintf(o,"%x\n",q-BIAS); } }
    if(o)fclose(o); LOG("code audit: %d unforeseen bytes\n",bad); }

// --- x87 slow paths -----------------------------------------------------
double rf80(u32 a){ u64 m=r64(a); u16 e=r16(a+8); if(!m&&!(e&0x7fff))return 0; double v=ldexp((double)m,(e&0x7fff)-16383-63); return e>>15?-v:v; }
void wf80(u32 a,double v){ if(v==0){w64(a,0);w16(a+8,signbit(v)?0x8000:0);return;} int e; double f=frexp(fabs(v),&e); w64(a,(u64)ldexp(f,64)); w16(a+8,(u16)((e+16382)|(signbit(v)?0x8000:0))); }
void fninit(void){ c.top=0;c.fcw=0x37f;c.fc=0; }
void fstenv(u32 a){ w32(a,c.fcw);w32(a+4,fsw());w32(a+8,0);for(u32 i=12;i<28;i+=4)w32(a+i,0); }
void fldenv(u32 a){ c.fcw=r16(a);u16 s=r16(a+4);c.top=s>>11&7;c.fc=s&0x4700; }
void fsave(u32 a){ fstenv(a);for(u32 i=0;i<8;i++)wf80(a+28+i*10,ST(i));fninit(); }
void frstor(u32 a){ fldenv(a);for(u32 i=0;i<8;i++)ST(i)=rf80(a+28+i*10); }
void fprem(void){ ST(0)=fmod(ST(0),ST(1));c.fc=0; }
void fxam(void){ double v=ST(0); c.fc=(isnan(v)?0x100:isinf(v)?0x500:v==0?0x4000:0x400)|(signbit(v)?0x200:0); }

#ifdef GAME_LIB
#ifndef _WIN32
#include <dlfcn.h>
#define lib_open(f) dlopen(f,RTLD_NOW|RTLD_LOCAL)
#define lib_find(l) dlsym(l,"mod")
#define lib_error() dlerror()
#else
#define lib_open(f) win_lib(f)
#define lib_find(l) win_find(l,"mod")
#define lib_error() win_error()
// what convert/needs/*.def hands out: named here so that they are part of the program
void sincos(double,double*,double*); void*const lib_math[]={memcpy,memset,memmove,memcmp,exp2,log2,tan,atan2,remainder,sin,cos,sincos,ldexp,fmod,floor,ceil,trunc,rint,nearbyint,round};
#endif
const struct module*modp;
// ID.code beside ID.bin
static void load_code(const char*image){ char f[1200]; int n=(int)strlen(image)-4; snprintf(f,sizeof f,"%.*s.code",n<0?0:n,image); void*l=lib_open(f); modp=l?(const struct module*)lib_find(l):0; if(!modp){ WARN("cannot load the converted game: %s\n",lib_error()); exit(1); } }
#else
#define load_code(image)
#endif
static void run(const char*image){
    load_code(image);
    ftab=calloc(code_mod.end-code_mod.base,sizeof*ftab); for(int i=0;i<code_mod.n;i++)ftab[code_mod.f[i].addr-code_mod.base]=code_mod.f[i].fn;
    FILE*f=fopen(image,"rb"); if(!f){perror(image);exit(1);} u32 h[2]; while(fread(h,4,2,f)==2) if(fread(M+h[0],1,h[1],f)!=h[1]){WARN("short image\n");exit(1);} fclose(f);
    orig=malloc(code_mod.end-code_mod.base); memcpy(orig,M+code_mod.base,code_mod.end-code_mod.base);
    onlyint=getenv("SCR_INTERP")!=0; hw_init(); dos_init(); fninit(); game_init();
    c.r[ESP]=code_mod.esp; c.iff=1; setseg(CS,8);setseg(DS,0x10);setseg(SS,0x10);setseg(ES,0x24);
    if(!SETJMP(exitjb)) dispatch(code_mod.entry); }
// memory, crash report, priority: SCR_ALARM=N ends a test that hangs
#ifdef _WIN32
#define real_path win_path
#define own_path(o,n) win_exe(o)
static int start_up(int al){ win_setup(al); return win_reserve(M,1ull<<32,RAM_SIZE); }
#else
#define real_path realpath
#ifdef __APPLE__
static void own_path(char*o,u32 n){ _NSGetExecutablePath(o,&n); }
static void on_time(void){ pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE,0); }
#else
static void own_path(char*o,u32 n){ ssize_t k=readlink("/proc/self/exe",o,n-1); o[k<0?0:k]=0; }
static void on_time(void){ prctl(PR_SET_TIMERSLACK,1000ul); }
#endif
static int start_up(int al){
    void*p=mmap(M,1ull<<32,PROT_NONE,MAP_ANON|MAP_PRIVATE|MAP_NORESERVE|MAP_FIXED,-1,0); if(p!=M)return 0; mprotect(M,RAM_SIZE,PROT_READ|PROT_WRITE);
    struct sigaction sa={.sa_sigaction=onsegv,.sa_flags=SA_SIGINFO|SA_ONSTACK}; static char ss[65536]; stack_t st={.ss_sp=ss,.ss_size=sizeof ss}; sigaltstack(&st,0); sigaction(SIGSEGV,&sa,0);sigaction(SIGBUS,&sa,0);sigaction(SIGILL,&sa,0);sigaction(SIGTRAP,&sa,0);
    if(al){ signal(SIGALRM,SIG_DFL); struct sigaction s2={.sa_sigaction=onsegv,.sa_flags=SA_SIGINFO}; sigaction(SIGALRM,&s2,0); alarm((unsigned)al); }
    on_time(); return 1; }       // it sleeps between steps and must wake on time
#endif
// The log of this run; those of the last KEPT runs stay beside it: game-1.log is the newest of them.
#define KEPT 5
#ifdef _WIN32
#define LINES _IONBF      // its C library has no buffering by lines
#else
#define LINES _IOLBF
#endif
static int open_log(const char*f){ char a[1200],b[1200]; const char*dot=strrchr(f,'.'); int n=dot&&!strchr(dot,'/')&&!strchr(dot,'\\')?(int)(dot-f):(int)strlen(f);
    for(int i=KEPT;i>0;i--){ snprintf(b,sizeof b,"%.*s-%d%s",n,f,i,f+n); if(i>1)snprintf(a,sizeof a,"%.*s-%d%s",n,f,i-1,f+n); else snprintf(a,sizeof a,"%s",f); if(!access(a,R_OK)){ remove(b); rename(a,b); } }
    if(!freopen(f,"w",stderr))return 0; setvbuf(stderr,0,LINES,0); time_t t=time(0); struct tm*l=localtime(&t); if(l&&strftime(a,sizeof a,"%Y-%m-%d %H:%M:%S",l))WARN("%s, started %s\n",game_name,a); return 1; }
static void usage(void){ WARN("usage: %s --game DIR [--save DIR] [--image FILE] [--aspect W:H|screen] [--window WxH] [--log FILE] [--fps 60|original] [--upscale] [--pad ACTION=BUTTON,...] [--controller ID] [--fullscreen] [--mute] [--script FILE] [-v]\n       %s --pads\n",game_name,game_name); exit(1); }
int main(int ac,char**av){ log_t0=now_ns(); if(ac==2&&!strcmp(av[1],"--pads"))return pad_list(); static char exe[1024],image[1100]; own_path(exe,sizeof exe); char*sl=strrchr(exe,'/'); if(sl)*sl=0; snprintf(image,sizeof image,"%s/%s.bin",exe,game_name); if(access(image,R_OK))snprintf(image,sizeof image,"%s/../Resources/%s.bin",exe,game_name);
    for(int i=1;i<ac;i++){ const char*a=av[i],*v=i+1<ac?av[i+1]:0;
        if(!strcmp(a,"-v"))verbose=1; else if(!strcmp(a,"--fullscreen"))opt_fullscreen=1; else if(!strcmp(a,"--mute"))opt_mute=1; else if(!strcmp(a,"--upscale"))opt_upscale=1; else if(!v)usage();
        else if(!strcmp(a,"--game")){ if(!real_path(v,game_dir)){perror(v);return 1;} i++; } else if(!strcmp(a,"--save")){ snprintf(save_dir,sizeof save_dir,"%s",v); i++; } else if(!strcmp(a,"--image")){ snprintf(image,sizeof image,"%s",v); i++; }
        else if(!strcmp(a,"--aspect")){ double w,h; if(!strcmp(v,"screen")){ opt_aspect=0; opt_wide=1; i++; continue; } if(sscanf(v,"%lf:%lf",&w,&h)!=2||h<=0||w/h<1.2||w/h>4)usage(); opt_aspect=w/h; opt_wide=w/h>1.34; i++; } else if(!strcmp(a,"--fps")){ opt_fps60=atoi(v)>=60; i++; } else if(!strcmp(a,"--window")){ if(sscanf(v,"%dx%d",&opt_w,&opt_h)!=2||opt_w<320||opt_h<200)usage(); i++; } else if(!strcmp(a,"--log")){ if(!open_log(v))return 1; i++; } else if(!strcmp(a,"--pad")){ pad_map(v); i++; } else if(!strcmp(a,"--controller")){ pad_only(v); i++; } else if(!strcmp(a,"--script")){ script_path=v; i++; } else usage(); }
    if(!game_dir[0])usage(); if(!save_dir[0])snprintf(save_dir,sizeof save_dir,"%s/save",exe);
    for(char*q=save_dir+1;*q;q++)if(*q=='/'){*q=0;mkdir(save_dir,0755);*q='/';} mkdir(save_dir,0755); installed();
    if(!start_up(getenv("SCR_ALARM")?atoi(getenv("SCR_ALARM")):0)){ WARN("cannot reserve guest memory\n"); return 1; }
    vid_init(); snd_init(); cd_init(); run(image); quit_game(0); }
u32 dbg_reg(int i){ return c.r[i]; }
