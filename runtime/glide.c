// 3dfx Glide 2.x, as far as Screamer 2 (and Screamer Rally, same engine) use it: the game's imports end up in glide_call.
// The card's texture memory and combine units are kept as they were; the picture is drawn by gpu.m at any resolution.
// Behaviour follows the public Glide 2.4 manual, checked against ScreamerRally-Recomp's implementation (GPL-3.0).
#include "rt.h"
#include "gpu.h"
#include "glide.h"
#define A(n) r32(c.r[ESP]+4*(u32)(n))        // argument n, from 1
static float af(int n){ union{u32 u;float f;} v={A(n)}; return v.f; }
#define TMU_BYTES 0x400000u
static u8 tmu[TMU_BYTES]; static u32 pal[256]; static u32 palh; static u8 ncc[2][48];
struct texinfo { u32 small,large,aspect,fmt,data; };
static struct st { u32 cc[5],ac[5],tc[6],blend,con,key,keyon,fogc,fogm; int clip[4]; u32 tstart,todd; struct texinfo ti; u32 atest,aref,cull,filter[2],clampm[2],mask,mip; u8 fogt[64]; } S; _Static_assert(sizeof(struct st)<=312,"GrState");
static u32 stw; static int W=640,H=480; u32 gl_frames, gl_tris; int gl_rec; u32 gl_caller;
static u32 lsize(u32 lod,u32 asp,u32*h){ u32 s=256u>>(lod>8?8:lod),w=s,k=s; if(asp<3)k=s>>(3-asp); else if(asp>3)w=s>>(asp-3); if(!w)w=1; if(!k)k=1; *h=k; return w; }
static u32 bpt(u32 f){ return f>=8?2:1; }
static u32 lbytes(u32 lod,u32 asp,u32 f){ u32 h,w=lsize(lod,asp,&h); return w*h*bpt(f); }
static int lsel(u32 lod,u32 eo){ return (eo&3)==1?!(lod&1):(eo&3)==2?(int)(lod&1):1; }
static u32 loff(u32 lod,u32 large,u32 asp,u32 f,u32 eo){ u32 o=0; for(u32 l=large;l<lod;l++)if(lsel(l,eo))o+=lbytes(l,asp,f); return o; }
static u32 texmem(u32 small,u32 large,u32 asp,u32 f,u32 eo){ u32 t=0; for(u32 l=large;l<=small&&l<=8;l++)if(lsel(l,eo))t+=lbytes(l,asp,f); return (t+7)&~7u; }
static struct texinfo rdinfo(u32 p){ struct texinfo t={r32(p),r32(p+4),r32(p+8),r32(p+12),r32(p+16)}; return t; }
// ---- what the game draws in a step, noted down so that it can be drawn again for the frames in between (games/screamer2.c):
// finished triangles and pictures as they went to gpu.m, and marks where the game drew a 3D view (those are drawn anew)
struct gop { int k,tex,filter,clampm; u32 blend; int clip[4],x,y,w,h; float shift; size_t at; int n; struct gstate g; };
static struct gop*gops; static int ngop,mgop; static u8*ar; static size_t arn,arm; int glide_rec; static int bin_[65536],nbin;
static struct gop*gop(int k,const void*d,size_t n){ if(ngop==mgop){ mgop=mgop?mgop*2:1024; gops=realloc(gops,(size_t)mgop*sizeof*gops); } if(arn+n>arm){ arm=(arn+n)*2; ar=realloc(ar,arm); } struct gop*o=&gops[ngop++]; memset(o,0,sizeof*o); o->k=k; o->at=arn; if(n)memcpy(ar+arn,d,n); arn+=(n+15)&~(size_t)15; return o; }
static void gdraw(const struct gstate*g,int tex,int filter,int cl,u32 blend,const int*clip,const gvert*v,int n){ gpu_draw(g,tex,filter,cl,blend,clip,v,n); if(glide_rec){ struct gop*o=gop(0,v,(size_t)n*sizeof*v); o->g=*g; o->tex=tex; o->filter=filter; o->clampm=cl; o->blend=blend; memcpy(o->clip,clip,16); o->n=n; } }
static void tfree(int id){ if(nbin<65536)bin_[nbin++]=id; }       // a noted triangle or picture may still need the texture: freed with the notes
void glide_px(int x,int y,int w,int h,const u32*px,float shift){ int id=gpu_picture(w,h,px); gpu_quad(id,x,y,w,h,shift); tfree(id); if(glide_rec){ struct gop*o=gop(1,0,0); o->tex=id; o->x=x;o->y=y;o->w=w;o->h=h;o->shift=shift; } }
static void gclear(u32 v){ gpu_clear(v); if(glide_rec)gop(2,0,0)->blend=v; }
void glide_mark(int n){ glide_flush(); if(glide_rec)gop(3,0,0)->n=n; }
void glide_replay(void (*view)(int n)){ int rec=glide_rec; glide_rec=0; for(int i=0;i<ngop;i++){ struct gop*o=&gops[i]; switch(o->k){ case 0: gpu_draw(&o->g,o->tex,o->filter,o->clampm,o->blend,o->clip,(gvert*)(void*)(ar+o->at),o->n); break; case 1: gpu_quad(o->tex,o->x,o->y,o->w,o->h,o->shift); break; case 2: gpu_clear(o->blend); break; case 3: view(o->n); glide_flush(); } } glide_rec=rec; }
void glide_forget(void){ ngop=0; arn=0; for(int i=0;i<nbin;i++)gpu_tex_free(bin_[i]); nbin=0; }
// ---- textures the card would sample, decoded once
#define NT 4096
static struct tx { u32 start,odd,fmt,asp,large,small,palh,key,lo,hi,used; int id; } T[NT]; static int nt;
static void tmu_touch(u32 lo,u32 hi){ for(int i=0;i<nt;i++)if(T[i].id&&T[i].lo<hi&&T[i].hi>lo){ tfree(T[i].id); T[i].id=0; } }
static int saved; static struct { u32 at,n; size_t o; } un[4096]; static int nun; static u8*ub; static size_t ubn,ubm;
static void undo(u32 at,u32 n){ if(nun>=4096){ WARN("glide: undo list full\n"); return; } if(ubn+n>ubm){ ubm=(ubn+n)*2; ub=realloc(ub,ubm); } memcpy(ub+ubn,tmu+at,n); un[nun].at=at; un[nun].n=n; un[nun++].o=ubn; ubn+=n; }
static void tmu_write(u32 at,u32 src,u32 n){ if(at>=TMU_BYTES)return; if(n>TMU_BYTES-at)n=TMU_BYTES-at; if(!memcmp(tmu+at,M+src,n))return; if(saved)undo(at,n); memcpy(tmu+at,M+src,n); tmu_touch(at,at+n); }
static u32 rgba(u32 r,u32 g,u32 b,u32 a){ return r|g<<8|b<<16|a<<24; }
static u32 c332(u32 v){ return rgba((v>>5&7)*255/7,(v>>2&7)*255/7,(v&3)*255/3,255); }
static int nc(const u8*t,int o){ return (s16)(t[o]|t[o+1]<<8); }
static u32 cncc(u32 v){ const u8*t=ncc[0]; int y=t[v>>4&15],i=(int)(v>>2&3),q=(int)(v&3); u32 r[3]; for(int k=0;k<3;k++){ int x=y+nc(t,16+i*6+k*2)+nc(t,40+q*6+k*2>46?46:40+q*6+k*2); r[k]=(u32)(x<0?0:x>255?255:x); } return rgba(r[0],r[1],r[2],255); }
static u32 px(u32 f,const u8*p,u32 i){ u32 v=f<8?p[i]:(u32)(p[i*2]|p[i*2+1]<<8);
    switch(f){ case 0: return c332(v); case 1: return cncc(v); case 2: return rgba(255,255,255,v); case 3: return rgba(v,v,v,255); case 4: { u32 l=(v&15)*17; return rgba(l,l,l,(v>>4)*17); }
    case 5: { u32 q=pal[v]; return rgba(q>>16&255,q>>8&255,q&255,255); } case 8: return (c332(v&255)&0xffffff)|(v>>8)<<24; case 9: return (cncc(v&255)&0xffffff)|(v>>8)<<24;
    case 10: { u32 r=v>>11,g=v>>5&63,b=v&31; return rgba(r<<3|r>>2,g<<2|g>>4,b<<3|b>>2,255); } case 11: { u32 r=v>>10&31,g=v>>5&31,b=v&31; return rgba(r<<3|r>>2,g<<3|g>>2,b<<3|b>>2,v&0x8000?255:0); }
    case 12: return rgba((v>>8&15)*17,(v>>4&15)*17,(v&15)*17,(v>>12)*17); case 13: return rgba(v&255,v&255,v&255,v>>8); case 14: { u32 q=pal[v&255]; return rgba(q>>16&255,q>>8&255,q&255,v>>8); } } return 0xffff00ff; }
int gpu_edge;
static int texture(void){
    u32 pk=S.ti.fmt==5||S.ti.fmt==14?palh:0,key=S.keyon?(S.key&0xffffff)|0x1000000:0; static int last; static u32 clk; clk++;
    for(int k=-1;k<nt;k++){ int i=k<0?last:k; struct tx*t=&T[i]; if(t->id&&t->start==S.tstart&&t->fmt==S.ti.fmt&&t->asp==S.ti.aspect&&t->large==S.ti.large&&t->small==S.ti.small&&t->odd==S.todd&&t->palh==pk&&t->key==key){ last=i; t->used=clk; return t->id; } }
    int n=-1; for(int i=0;i<nt;i++)if(!T[i].id){n=i;break;} if(n<0){ if(nt<NT)n=nt++; else { n=0; for(int i=1;i<NT;i++)if(T[i].used<T[n].used)n=i; tfree(T[n].id); } }
    static u32 b[9][65536]; const u32*lv[9]; int m=0; u32 h0,w0=lsize(S.ti.large,S.ti.aspect,&h0),end=S.tstart;
    for(u32 l=S.ti.large;l<=S.ti.small&&l<=8;l++){ if(!lsel(l,S.todd)||(m&&!S.mip))continue; u32 h,w=lsize(l,S.ti.aspect,&h),o=S.tstart+loff(l,S.ti.large,S.ti.aspect,S.ti.fmt,S.todd),q=w*h*bpt(S.ti.fmt); if(o+q>TMU_BYTES)break; end=o+q;
        for(u32 i=0;i<w*h;i++){ u32 v=px(S.ti.fmt,tmu+o,i); if(key&&(v&255)==(key>>16&255)&&(v>>8&255)==(key>>8&255)&&(v>>16&255)==(key&255))v=0; b[m][i]=v; } lv[m]=b[m]; m++; }
    if(!m)return 0; gpu_edge=(S.clampm[0]?1:0)|(S.clampm[1]?2:0); struct tx t={S.tstart,S.todd,S.ti.fmt,S.ti.aspect,S.ti.large,S.ti.small,pk,key,S.tstart,end,clk,gpu_tex(0,lv,m,(int)w0,(int)h0)}; T[n]=t; last=n; return t.id; }
// ---- batching
static gvert vb[3*2048]; static int nv; static int lpend; static void lfb_flush(void);
static int uses_tex(void){ return S.cc[3]==1||S.ac[3]==1||S.cc[1]==4||S.cc[1]==5||S.cc[1]==12||S.cc[1]==13||S.ac[1]==4||S.ac[1]==5||S.ac[1]==12; }
static void col4(float*o,u32 v){ o[0]=(v>>16&255)/255.f; o[1]=(v>>8&255)/255.f; o[2]=(v&255)/255.f; o[3]=(v>>24)/255.f; }
static void flush(void){ if(!nv)return; struct gstate g; memset(&g,0,sizeof g); int tx=uses_tex()&&S.ti.data!=~0u?texture():0; int keyed=tx&&S.keyon&&S.cc[3]==1;
    memcpy(g.cc,S.cc,16); memcpy(g.ac,S.ac,16); memcpy(g.tc,S.tc,16); g.flags[0]=(S.cc[4]?1:0)|(S.ac[4]?2:0)|(S.tc[4]?4:0)|(S.tc[5]?8:0); g.flags[1]=tx?(keyed?3:1):0; g.flags[2]=S.atest; g.flags[3]=S.aref; col4(g.con,S.con); col4(g.fog,S.fogc); g.fog[3]=(float)(S.fogm&3); for(int i=0;i<64;i++)g.fogt[i]=S.fogt[i]/255.f;
    u32 h,w=lsize(S.ti.large,S.ti.aspect,&h); float m=(float)(w>h?w:h); g.range[0]=256*w/m; g.range[1]=256*h/m;
    gdraw(&g,tx,S.filter[1]!=0||S.filter[0]!=0,(S.clampm[0]?1:0)|(S.clampm[1]?2:0),S.blend|(S.mask?0:256),S.clip,vb,nv); nv=0; }
void glide_flush(void){ flush(); if(lpend)lfb_flush(); }
#define SET(f,v) do{ __typeof__(S.f) v_=(v); if(S.f!=v_){ flush(); S.f=v_; } }while(0)
#define SETA(f,n) do{ for(u32 i_=0;i_<(n);i_++)if(S.f[i_]!=A(first+(int)i_)){ flush(); for(u32 k_=0;k_<(n);k_++)S.f[k_]=A(first+(int)k_); break; } }while(0)
static gvert rdv(u32 p){ gvert v; float f[12]; memcpy(f,M+p,48); v.x=f[0];v.y=f[1];v.r=f[3];v.g=f[4];v.b=f[5];v.a=f[7];v.oow=f[8];v.s=f[9];v.t=f[10];v.q=stw&2?f[11]:f[8]; if(v.q==0)v.q=1; return v; }
static void tri(gvert a,gvert b,gvert d){ if(lpend)lfb_flush(); gvert t[3]={a,b,d}; if(glide_filter)glide_filter(t); float ar=(t[1].x-t[0].x)*(t[2].y-t[0].y)-(t[2].x-t[0].x)*(t[1].y-t[0].y); if((S.cull==1&&ar<0)||(S.cull==2&&ar>0))return;
    if(nv+3>(int)(sizeof vb/sizeof*vb))flush(); vb[nv++]=t[0]; vb[nv++]=t[1]; vb[nv++]=t[2]; gl_tris++; }
void (*glide_filter)(gvert*t);
static void line(gvert a,gvert b){ gvert p=a,q=b; if(fabsf(b.x-a.x)>=fabsf(b.y-a.y)){p.y+=1;q.y+=1;}else{p.x+=1;q.x+=1;} u32 k=S.cull; S.cull=0; tri(a,b,q); tri(a,q,p); S.cull=k; }
// ---- the frame buffer the game writes pixels to: guest memory filled with a colour that means "not written", sent on as a
// picture when something else is drawn
#define LFB VRAM
#define LS 1024u                    // pixels a line
#define EMPTY 0x0821
static int lockw; void (*glide_pixels)(int x,int y,int w,int h,u32*px);
static void lfb_clear(void){ u16*p=(u16*)(M+LFB); for(u32 i=0;i<LS*480;i++)p[i]=EMPTY; }
static void lfb_flush(void){ flush(); lpend=0; u16*b=(u16*)(M+LFB); const u64 e4=EMPTY*0x0001000100010001ull; int x0=W,x1=0,y0=H,y1=0;
    for(int y=0;y<H;y++){ u16*r=b+(u32)y*LS,any=0; for(int x=0;x<W;x++)any|=r[x]^EMPTY; if(!any)continue; if(y<y0)y0=y; y1=y+1; // (loops without branches: the compiler takes many pixels at a time)
        u64 v; for(int x=0;x<x0;x+=4){ memcpy(&v,r+x,8); if(v!=e4)x0=x; } for(int x=W-4;x>=x1;x-=4){ memcpy(&v,r+x,8); if(v!=e4)x1=x+4; } }
    if(y1<=y0)return; if(x1>W)x1=W; int w=x1-x0,h=y1-y0; static u32 px[640*480]; u32*d=px;
    for(int y=y0;y<y1;y++){ u16*r=b+(u32)y*LS+x0; for(int x=0;x<w;x++){ u32 v=r[x],R=v>>11,G=v>>5&63,B=v&31; d[x]=v==EMPTY?0:0xff000000|(R<<3|R>>2)<<16|(G<<2|G>>4)<<8|(B<<3|B>>2); } for(int x=0;x<w;x++)r[x]=EMPTY; d+=w; }
    if(glide_pixels)glide_pixels(x0,y0,w,h,px); else glide_px(x0,y0,w,h,px,0); }
static void lfb_read(int x,int y,int w,int h,u32 dst,u32 stride){ glide_flush(); static u32 b[640*480]; if(x<0||y<0||x+w>W||y+h>H)return; gpu_read(x,y,w,h,b); for(int j=0;j<h;j++)for(int i=0;i<w;i++){ u32 v=b[j*w+i]; w16(dst+(u32)j*stride+(u32)i*2,(u16)((v>>19&31)<<11|(v>>10&63)<<5|(v>>3&31))); } }
u32 glide_noread;           // the call (return address) that locks the picture for reading at the end of a frame, only to clear its last line
static void lock(void){ u32 inf=A(6); glide_flush(); lockw=A(1)&1; if(!lockw&&gl_caller!=glide_noread){ static int n; if(n++<5)LOG("glide: frame buffer read lock\n"); lfb_read(0,0,W,H,LFB,LS*2); }
    w32(inf+4,LFB); w32(inf+8,LS*2); w32(inf+12,A(3)==0xff?0:A(3)); w32(inf+16,A(4)==0xff?0:A(4)); }
static void lfb_write(void){ int x=(int)A(2),y=(int)A(3),w=(int)A(5),h=(int)A(6); u32 f=A(4),st=A(7),src=A(8); for(int j=0;j<h;j++)for(int i=0;i<w;i++){ if(x+i<0||x+i>=W||y+j<0||y+j>=H)continue; u32 v; if(f<4)v=r16(src+(u32)j*st+(u32)i*2); else { u32 q=r32(src+(u32)j*st+(u32)i*4); v=(q>>19&31)<<11|(q>>10&63)<<5|(q>>3&31); } if(f==1||f==2)v=(v&0x7fe0)<<1|(v&31); if(v==EMPTY)v^=1; w16(LFB+((u32)(y+j)*LS+(u32)(x+i))*2,(u16)v); } lpend=1; }
static void table(u32 type,u32 d,u32 lo,u32 hi){ if(type==2){ if(hi>255)hi=255; if(lo>hi||!memcmp(pal+lo,M+d,(hi-lo+1)*4))return; flush(); memcpy(pal+lo,M+d,(hi-lo+1)*4); u32 h=2166136261u; for(int i=0;i<256;i++)h=(h^(pal[i]&0xffffff))*16777619u; palh=h?h:1; } else if(type<2){ flush(); memcpy(ncc[type],M+d,48); tmu_touch(0,TMU_BYTES); } }
static float fogw(int i){ return exp2f(3.f+(float)(i>>2))/(float)(8-(i&3)); }
static void foggen(int kind){ float p=af(2),q=af(3),mw=fogw(63); for(int i=0;i<64;i++){ float w=fogw(i),v=kind==0?(1-expf(-p*w))/(1-expf(-p*mw)):kind==1?(1-expf(-(p*w)*(p*w)))/(1-expf(-(p*mw)*(p*mw))):w<=p?0:w>=q?1:(w-p)/(q-p); w8(A(1)+(u32)i,(u8)(fminf(fmaxf(v,0),1)*255)); } }
// the card as it was, around the drawing of an extra frame
static struct { struct st s; u32 stw,pal[256],palh,tris,caller; u8 ncc[2][48]; int lockw; } sv;
void glide_save(void){ glide_flush(); sv.s=S; sv.stw=stw; memcpy(sv.pal,pal,sizeof pal); sv.palh=palh; memcpy(sv.ncc,ncc,sizeof ncc); sv.lockw=lockw; sv.tris=gl_tris; sv.caller=gl_caller; saved=1; nun=0; ubn=0; }
void glide_restore(void){ glide_flush(); saved=0; S=sv.s; stw=sv.stw; memcpy(pal,sv.pal,sizeof pal); palh=sv.palh; if(memcmp(ncc,sv.ncc,sizeof ncc)){ memcpy(ncc,sv.ncc,sizeof ncc); tmu_touch(0,TMU_BYTES); } lockw=sv.lockw; gl_tris=sv.tris; gl_caller=sv.caller; while(nun){ nun--; memcpy(tmu+un[nun].at,ub+un[nun].o,un[nun].n); tmu_touch(un[nun].at,un[nun].at+un[nun].n); } }
void glide_view(float ext,int lines){ glide_flush(); gpu_scene(W,H,ext,lines); }
static void defaults(void){ memset(&S,0,sizeof S); S.cc[0]=3;S.cc[1]=8;S.cc[3]=0; S.ac[0]=3;S.ac[1]=8; S.tc[0]=1;S.tc[2]=1; S.blend=4; S.con=~0u; S.atest=7; S.mask=1; S.clip[2]=640;S.clip[3]=480; S.ti.data=~0u; }

static const struct { const char*n; int k; } fns[]={
#define F(n) {#n,0}
#include "glide_names.h"
};
enum { K_0,
#undef F
#define F(n) K_##n
#include "glide_names.h"
};
static u8 kind[256],argb[256]; static u32 calls[256]; static u32 names;
void glide_bind(u32 table_link,int n){ names=table_link+BIAS; for(int i=0;i<n;i++){ const char*s=(char*)M+r32(names+(u32)i*4); const char*at=strchr(s,'@'); size_t l=at?(size_t)(at-s):strlen(s); argb[i]=(u8)(at?atoi(at+1):0); for(unsigned k=0;k<sizeof fns/sizeof*fns;k++)if(strlen(fns[k].n)==l-1&&!strncmp(s+1,fns[k].n,l-1))kind[i]=(u8)(k+1); } defaults(); }
void glide_stats(void){ for(int i=0;i<256;i++)if(calls[i])LOG("glide %-36s %u%s\n",(char*)M+r32(names+(u32)i*4),calls[i],kind[i]?"":"  NOT IMPLEMENTED"); }
void glide_call(int i){
    int first=1; u32 r=c.r[EAX]; calls[i]++; gl_caller=r32(c.r[ESP])-BIAS;
    switch(kind[i]){
    case K_GRGLIDEINIT: defaults(); break;
    case K_GRGLIDEGETVERSION: memcpy(M+A(1),"Glide Version 2.43",19); break;
    case K_GRSSTQUERYHARDWARE: case K_GRSSTQUERYBOARDS: { u32 p=A(1); w32(p,1);w32(p+4,0);w32(p+8,2);w32(p+12,2);w32(p+16,1);w32(p+20,0);w32(p+24,1);w32(p+28,TMU_BYTES>>20); r=1; break; }
    case K_GRSSTWINOPEN: LOG("glide: open, resolution %u, format %u, origin %u\n",A(2),A(4),A(5)); lfb_clear(); vid_native=1; glide_opened(); r=1; break;
    case K_GRSSTWINCLOSE: glide_flush(); vid_native=0; break;
    case K_GRSSTSCREENWIDTH: r=(u32)W; break; case K_GRSSTSCREENHEIGHT: r=(u32)H; break; case K_GRSSTSTATUS: r=0x0ffff03f; break; case K_GRSSTVRETRACEON: r=1; break; case K_GRSSTCONTROL: r=1; break;
    case K_GRSSTISBUSY: case K_GRSSTVIDEOLINE: case K_GRBUFFERNUMPENDING: r=0; break;
    case K_GRHINTS: if(A(1)==0){ flush(); stw=A(2); } break;
    case K_GRBUFFERCLEAR: glide_flush(); gclear(A(1)); break;
    case K_GRBUFFERSWAP: glide_flush(); gl_frames++; glide_swap(); break;
    case K_GRDRAWTRIANGLE: case K_GUDRAWTRIANGLEWITHCLIP: case K_GRAADRAWTRIANGLE: tri(rdv(A(1)),rdv(A(2)),rdv(A(3))); break;
    case K_GRDRAWPOLYGON: case K_GRDRAWPLANARPOLYGON: case K_GRAADRAWPOLYGON: { u32 n=A(1),il=A(2),v=A(3); for(u32 k=1;k+1<n;k++)tri(rdv(v+r32(il)*72),rdv(v+r32(il+k*4)*72),rdv(v+r32(il+k*4+4)*72)); break; }
    case K_GRDRAWPOLYGONVERTEXLIST: case K_GRDRAWPLANARPOLYGONVERTEXLIST: case K_GRAADRAWPOLYGONVERTEXLIST: case K_GUDRAWPOLYGONVERTEXLISTWITHCLIP: { u32 n=A(1),v=A(2); for(u32 k=1;k+1<n;k++)tri(rdv(v),rdv(v+k*72),rdv(v+k*72+72)); break; }
    case K_GRDRAWLINE: case K_GRAADRAWLINE: line(rdv(A(1)),rdv(A(2))); break; case K_GRDRAWPOINT: { gvert a=rdv(A(1)),b=a; b.x+=1; line(a,b); break; }
    case K_GRCOLORCOMBINE: SETA(cc,5); break; case K_GRALPHACOMBINE: SETA(ac,5); break;
    case K_GUCOLORCOMBINEFUNCTION: { static const u8 t[16][4]={{0,0,0,0},{1,0,1,0},{1,0,0,0},{3,3,0,0},{3,8,0,1},{3,1,1,1},{3,1,0,1},{3,1,0,1},{4,1,0,1},{3,3,0,1},{4,3,0,1},{4,8,0,1},{6,8,0,1},{7,3,0,2},{7,4,0,1},{5,1,0,1}}; flush(); for(int k=0;k<4;k++)S.cc[k]=t[A(1)&15][k]; S.cc[4]=0; break; }
    case K_GUALPHASOURCE: { static const u8 t[4][4]={{1,0,1,2},{1,0,0,2},{3,8,1,1},{3,1,0,1}}; flush(); for(int k=0;k<4;k++)S.ac[k]=t[A(1)&3][k]; S.ac[4]=0; break; }
    case K_GRTEXCOMBINE: first=2; SETA(tc,6); break;
    case K_GRTEXCOMBINEFUNCTION: case K_GUTEXCOMBINEFUNCTION: { u32 f=A(2); u32 t[6]={1,0,1,0,0,0}; if(f==0||f==10){ t[0]=t[2]=0; t[4]=t[5]=f==10; } flush(); memcpy(S.tc,t,24); break; }
    case K_GRALPHABLENDFUNCTION: SET(blend,(A(1)&15)|(A(2)&15)<<4); break;
    case K_GRALPHATESTFUNCTION: SET(atest,A(1)); break; case K_GRALPHATESTREFERENCEVALUE: SET(aref,A(1)&255); break;
    case K_GRCONSTANTCOLORVALUE: SET(con,A(1)); break; case K_GRCOLORMASK: SET(mask,A(1)!=0); break; case K_GRCULLMODE: S.cull=A(1); break;
    case K_GRCHROMAKEYMODE: SET(keyon,A(1)!=0); break; case K_GRCHROMAKEYVALUE: SET(key,A(1)); break;
    case K_GRCLIPWINDOW: { int q[4]={(int)A(1),(int)A(2),(int)A(3),(int)A(4)}; if(memcmp(q,S.clip,16)){ flush(); memcpy(S.clip,q,16); } break; }
    case K_GRFOGMODE: SET(fogm,A(1)); break; case K_GRFOGCOLORVALUE: SET(fogc,A(1)); break; case K_GRFOGTABLE: flush(); memcpy(S.fogt,M+A(1),64); break;
    case K_GUFOGGENERATEEXP: foggen(0); break; case K_GUFOGGENERATEEXP2: foggen(1); break; case K_GUFOGGENERATELINEAR: foggen(2); break;
    case K_GUFOGTABLEINDEXTOW: fpush(fogw((int)A(1)&63)); break;
    case K_GRDISABLEALLEFFECTS: flush(); S.blend=4; S.atest=7; S.keyon=0; S.fogm=0; break;
    case K_GRGLIDEGETSTATE: memcpy(M+A(1),&S,sizeof S); break; case K_GRGLIDESETSTATE: flush(); memcpy(&S,M+A(1),sizeof S); break;
    case K_GRTEXMINADDRESS: r=0; break; case K_GRTEXMAXADDRESS: r=TMU_BYTES-8; break; case K_GRTEXCALCMEMREQUIRED: r=texmem(A(1),A(2),A(3),A(4),3); break;
    case K_GRTEXTEXTUREMEMREQUIRED: { struct texinfo t=rdinfo(A(2)); r=texmem(t.small,t.large,t.aspect,t.fmt,A(1)); break; }
    case K_GRTEXSOURCE: { struct texinfo t=rdinfo(A(4)); t.data=0; if(S.tstart!=A(2)||S.todd!=A(3)||memcmp(&t,&S.ti,sizeof t)){ flush(); S.tstart=A(2); S.todd=A(3); S.ti=t; } break; }
    case K_GRTEXDOWNLOADMIPMAP: { flush(); struct texinfo t=rdinfo(A(4)); u32 d=A(2),s=t.data; for(u32 l=t.large;l<=t.small&&l<=8;l++){ u32 n=lbytes(l,t.aspect,t.fmt); if(lsel(l,A(3))){ tmu_write(d,s,n); d+=n; } s+=n; } break; }
    case K_GRTEXDOWNLOADMIPMAPLEVEL: case K_GRTEXDOWNLOADMIPMAPLEVELPARTIAL: { flush(); u32 l=A(3),as=A(5),f=A(6),h,w=lsize(l,as,&h),y0=0,y1=h-1; if(kind[i]==K_GRTEXDOWNLOADMIPMAPLEVELPARTIAL){ y0=A(9); if(A(10)<y1)y1=A(10); } if(y0<=y1)tmu_write(A(2)+loff(l,A(4),as,f,A(7))+y0*w*bpt(f),A(8),(y1-y0+1)*w*bpt(f)); break; }
    case K_GRTEXDOWNLOADTABLE: table(A(2),A(3),0,255); break; case K_GRTEXDOWNLOADTABLEPARTIAL: table(A(2),A(3),A(4),A(5)); break;
    case K_GRTEXFILTERMODE: SET(filter[0],A(2)); SET(filter[1],A(3)); break; case K_GRTEXCLAMPMODE: SET(clampm[0],A(2)); SET(clampm[1],A(3)); break; case K_GRTEXMIPMAPMODE: SET(mip,A(2)); break;
    case K_GRLFBLOCK: lock(); r=1; break; case K_GRLFBUNLOCK: if(A(1)&1)lpend=1; else lfb_clear(); r=1; break; case K_GRLFBWRITEREGION: glide_flush(); lfb_write(); r=1; break; case K_GRLFBREADREGION: lfb_read((int)A(2),(int)A(3),(int)A(4),(int)A(5),A(7),A(6)); r=1; break;
    case K_GRTRISTATS: w32(A(1),gl_tris); w32(A(2),gl_tris); break;
    case 0: if(calls[i]==1)WARN("glide: %s not implemented (%x %x %x)\n",(char*)M+r32(names+(u32)i*4),A(1),A(2),A(3)); r=0; break;
    default: break; }                       // nothing to do on this side: idle, dithering, gamma, depth, detail...
    c.r[EAX]=r; c.eip=r32(c.r[ESP]); c.r[ESP]+=4u+argb[i]; }
