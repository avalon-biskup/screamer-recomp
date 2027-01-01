// DOS int 21h, DPMI int 31h, BIOS/mouse/MSCDEX software interrupts
#include "rt.h"
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <ctype.h>
#include <errno.h>
#include <time.h>
struct vec pmvec[256]; static u32 selb[8192]; static u8 selu[8192]; static int nextsel=0x10; static u32 dta=PSP_LIN+0x80; static u32 rmvec[256];
// conventional memory: blocks in address order, in paragraphs, up to 640 KB
#define DOS0 0x10a0u
static struct { u32 a,n; u16 sel; } db_[4096]; static int ndb;
static u32 dos_largest(void){ u32 p=DOS0,m=0; for(int i=0;i<=ndb;i++){ u32 e=i<ndb?db_[i].a:0xa000; if(e>p&&e-p>m)m=e-p; if(i<ndb)p=db_[i].a+db_[i].n; } return m; }
static u32 dos_alloc(u32 n,u16 sel){ if(!n)n=1; if(ndb>=4096)return 0; u32 p=DOS0; for(int i=0;i<=ndb;i++){ u32 e=i<ndb?db_[i].a:0xa000; if(e>=p&&e-p>=n){ memmove(db_+i+1,db_+i,(size_t)(ndb-i)*sizeof*db_); db_[i].a=p; db_[i].n=n; db_[i].sel=sel; ndb++; return p; } if(i<ndb)p=db_[i].a+db_[i].n; } return 0; }
static int dos_find(u32 seg,u16 sel){ for(int i=0;i<ndb;i++)if(sel?db_[i].sel==sel:db_[i].a==seg)return i; return -1; }
static int dos_free(int i){ if(i<0)return 0; memmove(db_+i,db_+i+1,(size_t)(ndb-i-1)*sizeof*db_); ndb--; return 1; }
static int dos_resize(int i,u32 n){ if(i<0)return 0; u32 e=i+1<ndb?db_[i+1].a:0xa000; if(db_[i].a+n>e)return 0; db_[i].n=n; return 1; }
static u32 xheap, xend;
static char cwd[4][128]; static int curdrv=2;
u32 selbase(u16 s){ return selb[(s>>3)&8191]; }
void setseg(int s,u16 v){ c.seg[s]=v; c.sb[s]=v?selbase(v):0; }
// DOS/4GW hands out descriptors from its own table; programs only see selector values
static u16 newsel(u32 base){ int i=nextsel; while(i<8192&&selu[i])i++; if(i>=8192)crash("out of selectors"); if(i==nextsel)nextsel++; selu[i]=1; selb[i]=base; return (u16)(i<<3); }
static void freesel(u16 s){ int i=s>>3; if(i>=0x10&&selu[i]){ selu[i]=0; selb[i]=0; if(i<nextsel)nextsel=i; } }
static void str(u32 a,const char*s){ memcpy(M+a,s,strlen(s)+1); }
void dos_init(void){
    xheap=0; for(int i=0;i<code_mod.nobj;i++)if(code_mod.obj[i][0]+code_mod.obj[i][1]>xheap)xheap=code_mod.obj[i][0]+code_mod.obj[i][1]; xheap=(xheap+0x1ffff)&~0xffffu; xend=xheap+0x2000000; ndb=0; nextsel=0x10; memset(selu,0,sizeof selu); curdrv=2; dta=PSP_LIN+0x80; memset(cwd,0,sizeof cwd); memset(selb,0,sizeof selb); memset(rmvec,0,sizeof rmvec);
    for(int i=0;i<256;i++){ pmvec[i].sel=8; pmvec[i].off=BIOS_STUB+i; }
    selb[0x24>>3]=PSP_LIN; selb[0x2c>>3]=ENV_LIN;
    w16(PSP_LIN+0x2c,0x2c); w16(PSP_LIN+2,0xa000); w8(PSP_LIN+0x80,0); w8(PSP_LIN+0x81,13);
    u32 p=ENV_LIN; const char*env[]={"PATH=C:\\","BLASTER=A220 I5 D1 T6 H5",0};
    for(int i=0;env[i];i++){ str(p,env[i]); p+=strlen(env[i])+1; } w8(p++,0); w16(p,1); snprintf((char*)M+p+2,80,"C:\\%s",game_exe);
    w16(0x410,0x21); w16(0x413,640); w8(0x449,3); w16(0x44a,80);
}
// Files. C: is the game's folder, never written to, with everything the game writes in the save folder on top. D: is the
// data track of the CD image, with the game's folder behind it.
static struct { int used,fd; u32 lba,size,pos; } fl[64];     // fd<0: file on the CD image
static void norm(u32 a,char*o,int*drv){ // -> "/A/B"
    char in[260]; int n=0; while(n<258&&r8(a+(u32)n)){in[n]=(char)r8(a+(u32)n);n++;} in[n]=0; char*p=in; int d=curdrv; if(in[0]&&in[1]==':'){d=(toupper(in[0])-'A')&3;p+=2;}
    char full[520]; if(*p=='\\'||*p=='/') snprintf(full,sizeof full,"%s",p); else snprintf(full,sizeof full,"%s/%s",cwd[d],p);
    char*parts[64];int np=0; for(char*t=strtok(full,"\\/ ");t;t=strtok(0,"\\/ ")){ if(!strcmp(t,"."))continue; if(!strcmp(t,"..")){if(np)np--;continue;} if(np<64)parts[np++]=t; }
    int i0=d==2&&np&&!strcasecmp(parts[0],"SR");      // Rally is installed in C:\SR: that is the game's folder, too
    o[0]=0; for(int i=i0;i<np;i++){strcat(o,"/");strcat(o,parts[i]);} for(char*q=o;*q;q++)*q=(char)toupper(*q); if(drv)*drv=d; }
static void savep(const char*n,char*o){ snprintf(o,1700,"%s%s",save_dir,n); }
// the original's files keep the letter case they were copied with
static void gamep(const char*n,char*o){ snprintf(o,1700,"%s%s",game_dir,n); if(!access(o,F_OK))return;
    char cur[1700]; snprintf(cur,sizeof cur,"%s",game_dir); const char*p=n; while(*p=='/'){ p++; const char*e=strchr(p,'/'); size_t l=e?(size_t)(e-p):strlen(p); DIR*D=opendir(cur); struct dirent*x; int ok=0;
        if(D){ while((x=readdir(D)))if(strlen(x->d_name)==l&&!strncasecmp(x->d_name,p,l)){ size_t k=strlen(cur); snprintf(cur+k,sizeof cur-k,"/%s",x->d_name); ok=1; break; } closedir(D); } if(!ok)return; p+=l; }
    snprintf(o,1700,"%s",cur); }
static void mkparents(char*p){ for(char*q=p+strlen(save_dir)+1;*q;q++) if(*q=='/'){*q=0;mkdir(p,0755);*q='/';} }
// What the games' installers wrote on a PC, in the save folder: a copy made another way can lack these files. SCREAMER.CFG names the
// folder and the drives, which are always the same here, so the copy's own is never used ("Files damaged. Re-install Screamer.").
static void put(const char*n,const void*d,size_t k){ char p[1700]; savep(n,p); mkparents(p); FILE*f=fopen(p,"wb"); if(!f||fwrite(d,1,k,f)!=k)WARN("cannot write %s\n",p); if(f)fclose(f); }
static int lacks(const char*n){ char p[1700]; savep(n,p); if(!access(p,R_OK))return 0; gamep(n,p); return access(p,R_OK)!=0; }
void installed(void){
    int one=!strcmp(game_name,"screamer1"),rally=!strcmp(game_name,"rally"); const char*w=one?"C:\tD:\tC:\tc":rally?"C:\\SR\tD:\tC:\\SR\tc":"C:\\\tD:\tC:\\\tc"; put("/SCREAMER.CFG",w,strlen(w));
    if(lacks("/CONFIG/SETUP.CFG")){ // the sound card's driver and numbers, then the modem's
        u32 v[40]={0}; u32*q=v; if(!one){ *q++=9; *q++=0xa401eb; } q[0]=0xe016; q[1]=0x12; q[2]=0x220; q[3]=one||rally?5:7; q[4]=1;
        if(one){ v[8]=0x388; v[16]=9; v[33]=v[35]=1; } else { v[15]=9600; v[16]=1; v[19]=9; v[38]=v[39]=1; if(rally){ v[7]=0x225; v[17]=8; v[36]=1; } }
        WARN("no CONFIG/SETUP.CFG in the game's folder: standard settings used\n"); put("/CONFIG/SETUP.CFG",v,one?144:160); }
    if(lacks("/CONFIG/CONTROLS.CFG")){ char g[1700],b[4096]; gamep("/CONFIG/DEFCTRL.CFG",g); FILE*f=fopen(g,"rb"); size_t k=f?fread(b,1,sizeof b,f):0; if(f)fclose(f); if(k)put("/CONFIG/CONTROLS.CFG",b,k); } }
static void ok(void){ c.cf=0; } static void err(int e){ c.cf=1; W16(EAX,e); }
static int isfile(int fd){ struct stat s; return fd>=0&&!fstat(fd,&s)&&!S_ISDIR(s.st_mode); }
static int alloc(void){ for(int h=5;h<64;h++)if(!fl[h].used)return h; return -1; }
static void opn(int mode,int create){
    char n[600],p[1700]; int d; norm(c.r[EDX],n,&d); int fd=-1,h=alloc(); u32 lba=0,size=0; if(h<0){err(4);return;} savep(n,p);
    if(create){ if(d==3){err(5);return;} mkparents(p); fd=open(p,O_RDWR|O_CREAT|O_TRUNC|O_BINARY,0644); }
    else { fd=open(p,O_RDWR|O_BINARY); if(!isfile(fd)){ if(fd>=0)close(fd); fd=-1; }
        if(fd<0&&d==3&&iso_find(n,&lba,&size)){ LOG("open %d:%s on CD, %u bytes\n",d,n,size); fl[h]=(__typeof__(fl[0])){1,-1,lba,size,0}; c.r[EAX]=(u32)h; ok(); return; }
        if(fd<0){ char g[1700]; gamep(n,g); if(mode&3&&!access(g,R_OK)){ int a=open(g,O_RDONLY|O_BINARY); if(isfile(a)){ mkparents(p); fd=open(p,O_RDWR|O_CREAT|O_TRUNC|O_BINARY,0644); char b[65536]; ssize_t k; while(fd>=0&&(k=read(a,b,sizeof b))>0)if(write(fd,b,(size_t)k)!=k)break; if(fd>=0)lseek(fd,0,SEEK_SET); } if(a>=0)close(a); }
            else { fd=open(g,O_RDONLY|O_BINARY); if(!isfile(fd)){ if(fd>=0)close(fd); fd=-1; } } } }
    LOG("open %d:%s mode %x -> %d\n",d,n,mode,fd<0?-1:h); if(fd<0){err(2);return;} fl[h]=(__typeof__(fl[0])){1,fd,0,0,0}; c.r[EAX]=(u32)h; ok(); }
static int fdn(int h){ return h>=5&&h<64&&fl[h].used; }
static long rdf(int h,u32 to,u32 n){ if(to>RAM_SIZE||n>RAM_SIZE-to)return -1; if(fl[h].fd>=0)return read(fl[h].fd,M+to,n); u32 k=fl[h].size>fl[h].pos?fl[h].size-fl[h].pos:0; if(n>k)n=k; if(!iso_read(fl[h].lba,fl[h].pos,M+to,n))return -1; fl[h].pos+=n; return n; }
static long skf(int h,s32 o,int w){ if(fl[h].fd>=0)return lseek(fl[h].fd,o,w); s64 p=(w==0?0:w==1?(s64)fl[h].pos:(s64)fl[h].size)+o; if(p<0)return -1; fl[h].pos=(u32)p; return (long)p; }
static int wildmatch(const char*p,const char*n){ if(!*p)return !*n; if(*p=='*'){ for(;;){ if(wildmatch(p+1,n))return 1; if(!*n)return 0; n++; } } return *n&&(*p=='?'||toupper((u8)*p)==toupper((u8)*n))&&wildmatch(p+1,n+1); }
static struct { char n[16]; u32 size; int dir; } fnd[512]; static int fcnt,fidx; static char fpat[64];
static void found(const char*n,u32 size,int dir){ if(n[0]=='.'||strlen(n)>12||fcnt>=512||!wildmatch(fpat,n))return; for(int i=0;i<fcnt;i++)if(!strcasecmp(fnd[i].n,n))return; strcpy(fnd[fcnt].n,n); for(char*q=fnd[fcnt].n;*q;q++)*q=(char)toupper(*q); fnd[fcnt].size=size; fnd[fcnt++].dir=dir; }
static void findnext(void){ if(fidx>=fcnt){err(18);return;} w8(dta+0x15,fnd[fidx].dir?0x10:0x20); w16(dta+0x16,0);w16(dta+0x18,0x1f21); w32(dta+0x1a,fnd[fidx].size); memcpy(M+dta+0x1e,fnd[fidx].n,13); fidx++; ok(); }
static void findfirst(void){
    char n[600]; int d; norm(c.r[EDX],n,&d); fcnt=fidx=0; if(CX==8){ strcpy(fnd[0].n,"SCREAMER"); fnd[0].size=0; fnd[0].dir=0; fcnt=1; findnext(); return; }
    char*sl=strrchr(n,'/'); if(!sl){err(18);return;} *sl=0; snprintf(fpat,sizeof fpat,"%s",!strcmp(sl+1,"*.*")?"*":sl+1);
    if(d==3)iso_list(n,found);
    for(int k=0;k<2;k++){ char p[1700]; if(k)gamep(n,p);else savep(n,p); DIR*D=opendir(p); if(!D)continue; struct dirent*e; while((e=readdir(D))){ char q[2800]; struct stat s; snprintf(q,sizeof q,"%s/%s",p,e->d_name); if(!stat(q,&s))found(e->d_name,(u32)s.st_size,S_ISDIR(s.st_mode)); } closedir(D); }
    LOG("findfirst %d:%s/%s -> %d\n",d,n,fpat,fcnt); findnext(); }
static int statf(const char*n,int d,struct stat*s){ char p[1700]; savep(n,p); if(!stat(p,s))return 1; u32 l,z; if(d==3&&iso_find(n,&l,&z)){ memset(s,0,sizeof*s); s->st_mode=z==~0u?S_IFDIR:S_IFREG; s->st_size=z; return 1; } gamep(n,p); return !stat(p,s); }
static void conout(int ch){ static char l[200]; static int k; if(ch=='\n'||k>198){ l[k]=0; WARN("console: %s\n",l); k=0; } else if(ch!='\r')l[k++]=(char)ch; }
void int21(void){
    char n[600],p[1700]; struct stat s;
    switch(AH){
    case 0x02: conout(c.r[EDX]&255); break;
    case 0x06: if((c.r[EDX]&255)!=255)conout(c.r[EDX]&255); else { int k=kbd_bios_get(1); c.zf=k<0; WL(EAX,k<0?0:k); } break;
    case 0x09: for(u32 a=c.sb[DS]+c.r[EDX];r8(a)!='$';a++)conout(r8(a)); break;
    case 0x07: case 0x08: case 0x01: { int k=kbd_bios_get(1); WL(EAX,k<0?13:k); break; } case 0x0b: WL(EAX,kbd_bios_get(0)>=0?255:0); break;
    case 0x0e: curdrv=c.r[EDX]&3; WL(EAX,4); break; case 0x19: WL(EAX,curdrv); break;
    case 0x1a: dta=c.r[EDX]; break; case 0x2f: c.r[EBX]=dta; break;
    case 0x25: LOG("setvec %02x = %x:%x\n",AL,c.seg[DS],c.r[EDX]); pmvec[AL].sel=c.seg[CS]; pmvec[AL].off=c.r[EDX]; break;
    case 0x35: setseg(ES,8); c.r[EBX]=pmvec[AL].off; break;
    case 0x2a: { time_t t=time(0); struct tm*m=localtime(&t); WL(EAX,m->tm_wday); W16(ECX,m->tm_year+1900); W16(EDX,(m->tm_mon+1)<<8|m->tm_mday); break; }
    case 0x2c: { time_t t=time(0); struct tm*m=localtime(&t); W16(ECX,m->tm_hour<<8|m->tm_min); W16(EDX,m->tm_sec<<8|(now_ns()/10000000%100)); break; }
    case 0x30: c.r[EAX]=0x0007; W16(EBX,0xff00); W16(ECX,0); break;
    case 0x33: W16(EDX,0); break;
    case 0x36: W16(EAX,64); W16(EBX,0x8000); W16(ECX,512); W16(EDX,0xffff); break;
    case 0x39: norm(c.r[EDX],n,0); savep(n,p); mkparents(p); if(!mkdir(p,0755)||errno==EEXIST)ok();else err(3); break;
    case 0x3a: norm(c.r[EDX],n,0); savep(n,p); if(rmdir(p))err(3);else ok(); break;
    case 0x3b: { int d; norm(c.r[EDX],n,&d); int k=!n[0]||(statf(n,d,&s)&&S_ISDIR(s.st_mode)); LOG("chdir %d:%s %d\n",d,n,k); if(k){snprintf(cwd[d],128,"%s",n);ok();}else err(3); break; }
    case 0x3c: case 0x5b: opn(2,1); break; case 0x3d: opn(AL,0); break;
    case 0x3e: if(!fdn(BX)){ if(BX<5)ok();else err(6); } else { if(fl[BX].fd>=0)close(fl[BX].fd); fl[BX].used=0; ok(); } break;
    case 0x3f: if(BX==0){c.r[EAX]=0;ok();break;} if(!fdn(BX)){err(6);break;} { long k=rdf(BX,c.sb[DS]+c.r[EDX],c.r[ECX]); if(k<0)err(5); else {c.r[EAX]=(u32)k;ok();} } break;
    case 0x40: if(BX==1||BX==2){for(u32 i=0;i<c.r[ECX];i++)conout(r8(c.sb[DS]+c.r[EDX]+i));c.r[EAX]=c.r[ECX];ok();break;} if(!fdn(BX)||fl[BX].fd<0){err(6);break;}
        if(!c.r[ECX]){ if(ftruncate(fl[BX].fd,lseek(fl[BX].fd,0,SEEK_CUR))){} c.r[EAX]=0; ok(); break; } { ssize_t k=write(fl[BX].fd,M+c.sb[DS]+c.r[EDX],c.r[ECX]); if(k<0)err(5); else {c.r[EAX]=(u32)k;ok();} } break;
    case 0x41: norm(c.r[EDX],n,0); savep(n,p); if(unlink(p))err(2);else ok(); break;
    case 0x42: if(!fdn(BX)){err(6);break;} { long o=skf(BX,(s32)((u32)CX<<16|DX),AL); if(o<0)err(25); else {W16(EDX,o>>16);W16(EAX,o);ok();} } break;
    case 0x43: { int d; norm(c.r[EDX],n,&d); if(!statf(n,d,&s)){err(2);break;} if(!AL)W16(ECX,S_ISDIR(s.st_mode)?0x10:0x20); ok(); break; }
    case 0x44: if(AL==0){ if(BX<5)W16(EDX,0x80d3); else if(!fdn(BX)){err(6);break;} else W16(EDX,0x03); ok(); } else if(AL==8){W16(EAX,1);ok();} else err(1); break;
    case 0x47: { int d=c.r[EDX]&255; d=d?(d-1)&3:curdrv; str(c.r[ESI],cwd[d][0]?cwd[d]+1:""); for(u32 a=c.r[ESI];r8(a);a++)if(r8(a)=='/')w8(a,'\\'); ok(); break; }
    case 0x48: { u32 q=dos_alloc(BX,0); if(!q){W16(EBX,dos_largest());err(8);break;} W16(EAX,q); ok(); break; }
    case 0x49: case 0x4a: ok(); break;
    case 0x4c: LOG("program exit code %d\n",AL); guest_exit(AL); break;
    case 0x4e: findfirst(); break; case 0x4f: findnext(); break;
    case 0x56: { char q[1700]; norm(c.r[EDX],n,0); savep(n,p); norm(c.r[EDI],n,0); savep(n,q); if(rename(p,q))err(2);else ok(); break; }
    case 0x57: W16(ECX,0);W16(EDX,0x1f21);ok(); break; case 0x58: W16(EAX,0);ok(); break; case 0x62: W16(EBX,0x24); break; case 0x63: WL(EAX,255); break;
    case 0xff: if(AL==0&&DX==0x78){ c.r[EAX]=0x47530004; } break; // DOS/4G presence check
    default: WARN("int21 AH=%02x unhandled\n",AH); c.cf=1;
    }
}
static void mouse(void){
    switch(AX){ case 0: case 0x21: W16(EAX,0xffff);W16(EBX,2);break; case 3: W16(EBX,mouse_btn);W16(ECX,mouse_x);W16(EDX,mouse_y);break;
    case 4: mouse_x=CX;mouse_y=DX;break; case 0xb: W16(ECX,mouse_dx);W16(EDX,mouse_dy);mouse_dx=mouse_dy=0;break; case 5: case 6: W16(EAX,mouse_btn);W16(EBX,0);break; default: break; }
}
static void video(void){
    switch(AH){ case 0: vga_mode=AL&0x7f; vesa_w=0; LOG("video mode %x\n",AL); memset(M+0xa0000,0,0x20000); vga_start=0; w8(0x449,vga_mode); break;
    case 0xf: WL(EAX,vga_mode); WH(EAX,vga_mode==0x13?40:80); break; case 0x1a: W16(EAX,0x1a);W16(EBX,8);break;
    case 0x4f: vesa_call(); break; 
    case 0x10: if(AL==0x12) for(int i=0;i<CX;i++)for(int k=0;k<3;k++)vga_dac[((BX+i)&255)*3+k]=r8(c.sb[ES]+c.r[EDX]+i*3+k)&63; break;
    default: LOG("int10 %04x\n",AX); }
}
static u32 seg2lin(u32 s){ return (s&0xffff)<<4; }
// DPMI memory: a list of blocks in address order, 16 MB in all (what these games were made for)
#define SI16 ((u16)c.r[ESI])
#define DI16 ((u16)c.r[EDI])
static struct { u32 a,n; } xb[512]; static int nx; static u32 xend;
static u32 xlargest(void){ u32 p=xheap,m=0; for(int i=0;i<=nx;i++){ u32 e=i<nx?xb[i].a:xend; if(e>p&&e-p>m)m=e-p; if(i<nx)p=xb[i].a+xb[i].n; } return m; }
u32 dos_heap_top(void){ return nx?xb[nx-1].a+xb[nx-1].n:xheap; }     // end of the memory in use
static u32 xalloc(u32 n){ n=(n+0xfff)&~0xfffu; if(!n||nx>=512)return 0; u32 p=xheap; for(int i=0;i<=nx;i++){ u32 e=i<nx?xb[i].a:xend; if(e>=p&&e-p>=n){ memmove(xb+i+1,xb+i,(size_t)(nx-i)*sizeof*xb); xb[i].a=p; xb[i].n=n; nx++; return p; } if(i<nx)p=xb[i].a+xb[i].n; } return 0; }
static void xfree(u32 a){ for(int i=0;i<nx;i++)if(xb[i].a==a){ memmove(xb+i,xb+i+1,(size_t)(nx-i-1)*sizeof*xb); nx--; return; } LOG(" free of unknown block %x\n",a); c.cf=1; }
static u32 xresize(u32 a,u32 n){ n=(n+0xfff)&~0xfffu; for(int i=0;i<nx;i++)if(xb[i].a==a){ u32 e=i+1<nx?xb[i+1].a:xend,o=xb[i].n; if(a+n<=e){ xb[i].n=n; return a; } u32 b=xalloc(n); if(b){ memcpy(M+b,M+a,o); xfree(a); } return b; } return 0; }
void int31(void){
    c.cf=0; u32 a; LOG("dpmi %04x bx=%x cx=%x dx=%x\n",AX,BX,CX,DX);
    switch(AX){
    case 0x0000: { u16 s=newsel(0); for(int i=1;i<CX;i++)newsel(0); W16(EAX,s); break; }
    case 0x0001: if(dos_find(0,BX)<0)freesel(BX); break; case 0x0002: W16(EAX,newsel(seg2lin(BX))); break; case 0x0003: W16(EAX,8); break;
    case 0x0006: a=selbase(BX); W16(ECX,a>>16); W16(EDX,a); break;
    case 0x0007: selb[(BX>>3)&8191]=CX<<16|DX; break; case 0x0008: case 0x0009: break; case 0x000a: W16(EAX,newsel(selbase(BX))); break;
    case 0x0100: { u32 n=BX; if(dos_largest()<n){ c.cf=1; W16(EAX,8); W16(EBX,dos_largest()); break; } u16 q=newsel(0); a=dos_alloc(n,q); selb[(q>>3)&8191]=a<<4; W16(EAX,a); W16(EDX,q); break; }
    case 0x0101: if(dos_free(dos_find(0,DX)))freesel(DX); else LOG(" free of unknown DOS block %x\n",DX); break;
    case 0x0102: if(!dos_resize(dos_find(0,DX),BX)){ c.cf=1; W16(EAX,8); W16(EBX,dos_largest()); } break;
    case 0x0200: W16(ECX,rmvec[BL]>>16);W16(EDX,rmvec[BL]); break; case 0x0201: rmvec[BL]=CX<<16|DX; break;
    case 0x0202: case 0x0203: case 0x0210: case 0x0212: W16(ECX,8); c.r[EDX]=BIOS_STUB; break;
    case 0x0204: W16(ECX,pmvec[BL].sel); c.r[EDX]=pmvec[BL].off; break;
    case 0x0205: LOG("pm setvec %02x = %x\n",BL,c.r[EDX]); pmvec[BL].sel=CX; pmvec[BL].off=c.r[EDX]; break;
    case 0x0300: { u32 q=c.sb[ES]+c.r[EDI]; int n=BL; LOG(" rm int %02x ax=%x bx=%x cx=%x dx=%x es=%x\n",n,r16(q+0x1c),r16(q+0x10),r16(q+0x18),r16(q+0x14),r16(q+0x22));
        u32 rg[4]={r32(q+0x1c),r32(q+0x10),r32(q+0x18),r32(q+0x14)}; 
        if(n==0x2f&&(rg[0]>>8&255)==0x15) mscdex(&rg[0],&rg[1],&rg[2],&rg[3],seg2lin(r16(q+0x22)));
        else { cpu_t sv=c; c.r[EAX]=rg[0];c.r[EBX]=rg[1];c.r[ECX]=rg[2];c.r[EDX]=rg[3]; c.sb[ES]=seg2lin(r16(q+0x22)); do_int(n); rg[0]=c.r[EAX];rg[1]=c.r[EBX];rg[2]=c.r[ECX];rg[3]=c.r[EDX]; w16(q+0x20,(u16)getfl()); memcpy(&c,&sv,sizeof c); c.cf=0; }
        w32(q+0x1c,rg[0]);w32(q+0x10,rg[1]);w32(q+0x18,rg[2]);w32(q+0x14,rg[3]); break; }
    case 0x0301: case 0x0302: LOG("dpmi real-mode call\n"); break; case 0x0303: W16(ECX,0xf000);W16(EDX,0); break;
    case 0x0305: W16(EAX,0); break;
    case 0x0400: W16(EAX,0x5a);W16(EBX,5);WL(ECX,4);W16(EDX,0x870); break;
    case 0x0500: { a=c.sb[ES]+c.r[EDI]; for(int i=0;i<12;i++)w32(a+i*4,~0u); u32 f=xlargest(); w32(a,f); for(int i=1;i<8;i++)w32(a+i*4,f>>12); break; }
    case 0x0501: { u32 sz=((u32)BX<<16|CX); a=xalloc(sz); LOG(" alloc %x at %x\n",sz,a); if(!a){c.cf=1;W16(EAX,0x8013);break;} W16(EBX,a>>16);W16(ECX,a);W16(ESI,a>>16);W16(EDI,a); break; }
    case 0x0502: xfree((u32)SI16<<16|DI16); break;
    case 0x0503: { u32 sz=((u32)BX<<16|CX),h=(u32)SI16<<16|DI16; a=xresize(h,sz); LOG(" resize %x to %x: %x\n",h,sz,a); if(!a){c.cf=1;W16(EAX,0x8013);break;} W16(EBX,a>>16);W16(ECX,a);W16(ESI,a>>16);W16(EDI,a); break; }
    case 0x0600: case 0x0601: case 0x0702: case 0x0703: break;
    case 0x0604: W16(EBX,0);W16(ECX,0x1000); break;
    case 0x0800: break;
    case 0x0900: a=c.iff;c.iff=0;WL(EAX,a);break; case 0x0901: a=c.iff;c.iff=1;WL(EAX,a);break; case 0x0902: WL(EAX,c.iff);break;
    default: WARN("dpmi %04x unhandled\n",AX); c.cf=1;
    }
}
void do_int(int n){
    switch(n){
    case 0x10: video(); break; case 0x21: int21(); break; case 0x31: int31(); break; case 0x33: mouse(); break;
    case 0x16: { int k; switch(AH){case 0: case 0x10: k=kbd_bios_get(1); W16(EAX,k<0?0:k); break; case 1: case 0x11: k=kbd_bios_get(0); c.zf=k<0; if(k>=0)W16(EAX,k); break; case 2: WL(EAX,0); break;} break; }
    case 0x1a: if(AH==0){ W16(ECX,r16(0x46e));W16(EDX,r16(0x46c));WL(EAX,0);} break;
    case 0x11: W16(EAX,0x21); break; case 0x12: W16(EAX,640); break; case 0x15: c.cf=1; WH(EAX,0x86); break;
    case 0x2f: if(AH==0x15){ mscdex(&c.r[0],&c.r[3],&c.r[1],&c.r[2],c.sb[ES]); } break;
    case 3: break;
    default: WARN("int %02x ax=%x unhandled\n",n,AX);
    }
}
