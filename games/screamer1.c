// What Screamer (STARTH.EXE) needs beyond the general runtime: the wide view and the frames in between
#include "rt.h"
#include "tween.h"
#include <math.h>
const char game_name[]="screamer1", game_title[]="Screamer", game_exe[]="STARTH.EXE";
// controller: left right up down | A enter, B esc, X: the car's CD player, start: pause; Y goes through the views (view_ids: what view_now says for F1 to F4). pad_race: who calls the input routine in
// a race (player 1 of two, the last player), pad_table: its key assignments, 0 when they are given to it
const u16 pad_keys[PAD_KEYS]={0x14b,0x14d,0x148,0x150,0x1c,1,0x19,1}; const u8 view_ids[4]={0,1,2,6}; const u32 view_wait=3000; const u32 pad_race[2]={1,0x1ff28}, pad_table=0x1197d8;
const u16 shift_keys[2]={0x1d,0x38};
#define L(a) ((a)+BIAS)
#define SCREEN L(0x121528)          // pointer to the picture being drawn, 640 x 400
#define CAMERA_SET 0x8ac78          // (eax = camera record)
#define WORLD 0x81ab0               // (eax = object list): draws the 3D world
#define VIEW 0x4c850                // (half width, height, centre line)
// The game draws its picture in software, column by column, in routines made for exactly 640 columns. The wide picture is
// therefore put together from three pictures of 640 columns whose projection centres lie `wx` columns apart: M is the game's
// own view, L starts at the wide picture's left edge, R ends at its right edge. The 2D drawing (texts, dials) is noted down
// while the game does it and repeated on the window whose edge it belongs to.
#define W 640
#define H 400
#define SIZE (W*H)
#define WIN(k) (0x3000000u+(u32)(k)*0x60000u)       // 0 M, 1 L, 2 R, 3 probe
#define TEXTS 0x3200000u
u32 wx, wo, rx=W-1; static int fw,el;       // picture width, columns left of the original picture
static u8*pic[2]; static int back; static int comp, world, painted; static u32 objs, camera, view[3]={320,400,260};
struct opr { int k; u32 r[8],st[4]; u8 g[320]; int sx0,sx1,sy0,sy1; }; static struct opr ops[600]; static int nops;
static const u32 gl_[][2]={{0x1055c,0x20},{0x11cb18,12},{0x25430,0x80},{0x25cc8,0x60}};
static const u32 fn[]={0x25020,0x25b10,0x25d28,0x102e4,0x102b0,0x1075f,0x107a1,0x8c160,0x8c150};
static void globals(u8*g,int put){ for(int i=0;i<4;i++){ if(put)memcpy(M+L(gl_[i][0]),g,gl_[i][1]); else memcpy(g,M+L(gl_[i][0]),gl_[i][1]); g+=gl_[i][1]; } }
void set_view(void){ if(!tw_extra){ view[0]=c.r[0]; view[1]=c.r[2]; view[2]=c.r[3]; } }
void view_draw(void){ if(!tw_extra){ camera=c.r[0]; tw_camera(0,camera); } }
void world_draw(void){ if(tw_extra)return; objs=c.r[0]; tw_objects(objs); world=1; nops=0; if(comp&&!painted)rx=7; } // its own picture is not shown: hardly any columns are filled
static struct opr*note(int k){ if(nops>=600)return 0; struct opr*o=&ops[nops]; o->k=k; memcpy(o->r,c.r,32); for(int i=0;i<4;i++)o->st[i]=r32(c.r[4]+4+(u32)i*4); globals(o->g,0); o->sx0=-1; nops++; return o; }
void op(int k){ if(tw_extra)return;
    if(k>=7){ if(c.r[0]!=r32(SCREEN)||(k==7?c.r[2]:c.r[3])<SIZE)return; if(k==8){ painted=1; return; } }
    if(k==4&&c.r[2]!=r32(SCREEN))return;
    if(k==1){ u32 n=r32(L(0x25cd8)),p=r32(L(0x25cd0)); for(u32 i=0;i<n&&i<400;i++,p+=0x28)if(r8(p)&1){ struct opr*o=note(1); if(!o)return; u32 q=TEXTS+(u32)(nops-1)*256; memcpy(M+q,M+p,0x28); o->r[6]=q; } return; }
    struct opr*o=note(k); if(o&&k==0){ u32 q=TEXTS+(u32)(nops-1)*256; memcpy(M+q,M+c.r[3],255); w8(q+255,0); o->r[3]=q; } }
static void run(struct opr*o,int w){ cpu_t s=c; w32(SCREEN,WIN(w)); globals(o->g,1); memcpy(c.r,o->r,32); c.r[4]=s.r[4]-16; for(int i=0;i<4;i++)w32(c.r[4]+(u32)i*4,o->st[i]); if(o->k==7)c.r[0]=WIN(w); call_guest(fn[o->k]); c=s; }
// where does it draw? (texts: tried out on an empty picture, twice in different colours, so that nothing is missed)
static void bounds(struct opr*o){ int x0=W,x1=0,y0=H,y1=0; const u32*r=o->r;
    if(o->k==2){ x0=(int)r[0]; y0=(int)r[2]; x1=x0+(int)r[3]; y1=y0+(int)r[1]; }
    else if(o->k==3){ x0=(int)r[0]; y0=(int)r[2]; x1=(int)r[3]; y1=(int)r[1]; int t; if(x0>x1){t=x0;x0=x1;x1=t;} if(y0>y1){t=y0;y0=y1;y1=t;} x0-=1; y0-=1; x1+=3; y1+=2; }
    else if(o->k==1){ u32 e=r[6],q; globals(o->g,1); q=r32(L(0x25ccc))+r32(e+12)*0x14; x0=(int)(r32(e+4)+r32(q)); y0=(int)(r32(e+8)+r32(q+4)); x1=x0+(int)r32(q+8); y1=y0+(int)r32(q+12); }
    else { static struct { u32 h; s16 b[4]; } seen[1024]; const u8*t=M+r[3]; u32 h=2166136261u; for(int i=0;i<250&&t[i];i++)h=(h^t[i])*16777619u; h=(h^r[0])*16777619u; h=(h^r[2])*16777619u; h=(h^r[1])*16777619u; if(!h)h=1; int n=(int)(h>>7&1023);
        if(seen[n].h!=h){ int a=(int)r[2]-8,z=a+90; if(a<0)a=0; if(z>H)z=H; if(z<=a){a=0;z=H;} for(int p=0;p<2;p++){ u8 f=p?0x55:0xaa; memset(M+WIN(3)+a*W,f,(size_t)((z-a)*W)); run(o,3); u64 f8=f*0x0101010101010101ull;
                for(int y=a;y<z;y++){ const u8*l=M+WIN(3)+y*W; for(int x=0;x<W;x+=8){ u64 v; memcpy(&v,l+x,8); if(v==f8)continue; if(y<y0)y0=y; if(y+1>y1)y1=y+1; for(int i=x;i<x+8;i++)if(l[i]!=f){ if(i<x0)x0=i; if(i+1>x1)x1=i+1; } } } }
            seen[n].h=h; seen[n].b[0]=(s16)x0; seen[n].b[1]=(s16)x1; seen[n].b[2]=(s16)y0; seen[n].b[3]=(s16)y1; }
        x0=seen[n].b[0]; x1=seen[n].b[1]; y0=seen[n].b[2]; y1=seen[n].b[3]; }
    o->sx0=x0<0?0:x0; o->sx1=x1>W?W:x1; o->sy0=y0<0?0:y0; o->sy1=y1>H?H:y1; if(o->sx1<o->sx0)o->sx1=o->sx0; }
struct rect { int w,x0,x1,y0,y1; }; static struct rect rc[1200]; static int nrc;
static void rect(int w,int x0,int x1,int y0,int y1){ if(nrc<1200&&x1>x0&&y1>y0)rc[nrc++]=(struct rect){w,x0,x1,y0,y1}; }
// what stays in the middle (the CD player's panel) keeps what is drawn on it
static struct rect mid[64]; static int nmid;
static void middle(int x0,int x1,int y0,int y1){ if(nmid<64&&x1-x0<600&&x1-x0>=100&&y1-y0>=40)mid[nmid++]=(struct rect){0,x0,x1,y0,y1}; }
static int onmid(int x0,int x1,int y0,int y1){ for(int i=0;i<nmid;i++){ struct rect*m=&mid[i]; int a=x0>m->x0?x0:m->x0,b=x1<m->x1?x1:m->x1,e=y0>m->y0?y0:m->y0,f=y1<m->y1?y1:m->y1; if(b>a&&f>e&&(b-a)*(f-e)*10>=(x1-x0)*(y1-y0)*6)return 1; } return 0; }
// a picture stored as runs (length, or how far to skip): its left, middle and right parts go to their windows
static void runs(struct opr*o){ u32 s=o->r[0],at=0; int c1=240,c2=400; // the cuts; none where something solid lies across
    if(wx){ int x0=W,x1=0,y0=H,y1=0; for(int k=0;k<200000;k++){ s32 n=(s32)r32(s); s+=4; if(!n)break; if(n<0){ at+=(u32)-n; continue; } int x=(int)(at%W),y=(int)(at/W); if(x<240&&x+n>240)c1=0; if(x<400&&x+n>400)c2=W; if(x<x0)x0=x; if(x+n>x1)x1=x+n; if(y<y0)y0=y; if(y>=y1)y1=y+1; at+=(u32)n; s+=(u32)n; }
        if(c1&&c2<W&&onmid(x0,x1,y0,y1))c1=0,c2=W; if(!c1||c2==W)middle(c1?240:x0,c2<W?400:x1,y0,y1); s=o->r[0]; at=0; } int b[3][4]; for(int i=0;i<3;i++){b[i][0]=W;b[i][1]=0;b[i][2]=H;b[i][3]=0;}
    for(int k=0;k<200000;k++){ s32 n=(s32)r32(s); s+=4; if(!n)break; if(n<0){ at+=(u32)-n; continue; }
        while(n>0&&at<SIZE){ int x=(int)(at%W),y=(int)(at/W),w=wx?x<c1?1:x>=c2?2:0:0,e=!wx?W:x<c1?c1:x<c2?c2:W; int m=e-x<n?e-x:n; memcpy(M+WIN(w)+at,M+s,(size_t)m); s+=(u32)m; at+=(u32)m; n-=m;
            if(x<b[w][0])b[w][0]=x; if(x+m>b[w][1])b[w][1]=x+m; if(y<b[w][2])b[w][2]=y; if(y+1>b[w][3])b[w][3]=y+1; } s+=n>0?(u32)n:0; }
    for(int w=1;w<3;w++)rect(w,b[w][0],b[w][1],b[w][2],b[w][3]); }
static void replay(void){ nmid=0; for(int i=0;i<nops;i++){ struct opr*o=&ops[i];
        if(o->k==4){ runs(o); continue; }
        if(o->k>=5){ for(int w=0;w<(wx?3:1);w++)run(o,w); if(o->k==5&&wx){ static u8 t[SIZE]; memcpy(t,M+WIN(1),SIZE); memcpy(M+WIN(1),M+WIN(2),SIZE); memcpy(M+WIN(2),t,SIZE); } continue; }
        if(!wx){ run(o,0); continue; }
        if(o->sx0<0)bounds(o);
        if(o->sx1<=o->sx0)continue;
        if(o->sx1-o->sx0>=600){ for(int w=0;w<(o->k==2||o->k==3?3:1);w++)run(o,w); continue; } // fades and lines go right across
        int w=o->sx1<=240?1:o->sx0>=400?2:0; if(w&&onmid(o->sx0,o->sx1,o->sy0,o->sy1))w=0; if(!w&&o->k==1)middle(o->sx0,o->sx1,o->sy0,o->sy1); run(o,w); if(w)rect(w,o->sx0,o->sx1,o->sy0,o->sy1); } }
// the three windows become one picture of fw columns
static void compose(void){ u8*d=pic[back]; int e=el,r=fw-W-e; for(int y=0;y<H;y++,d+=fw){ u32 o=(u32)y*W; if(e)memcpy(d,M+WIN(1)+o+wx-e,(size_t)e); memcpy(d+e,M+WIN(0)+o,W); if(r)memcpy(d+e+W,M+WIN(2)+o+W-wx,(size_t)r); }
    d=pic[back]; for(int i=0;i<nrc;i++){ struct rect*q=&rc[i]; int s=q->w==1?0:fw-W; for(int y=q->y0;y<q->y1;y++)memcpy(d+y*fw+s+q->x0,M+WIN(q->w)+(u32)(y*W+q->x0),(size_t)(q->x1-q->x0)); } }
static void draw(void){ // the whole picture, from the cameras and objects as they are in guest memory; memory is put back by the caller
    // Of the side windows only the outer columns are ever seen: `n` of them are drawn (for R at the left of the window, then moved)
    int n=((int)wx>240?(int)wx:240)+16; if(n>W)n=W;
    for(int w=0;w<(wx?3:1);w++){ cpu_t s=c; w32(SCREEN,WIN(w)); wo=w==1?wx:w==2?-(wx+(u32)(W-n)):0; rx=w?(u32)n-1:W-1; c.r[0]=view[0]+(view[0]==320?wx:0); c.r[2]=view[1]; c.r[3]=view[2]; call_guest(VIEW); c=s;
        c.r[0]=camera; call_guest(CAMERA_SET); c=s; c.r[0]=objs; call_guest(WORLD); c=s; if(w==2&&n<W)for(int y=0;y<H;y++)memmove(M+WIN(2)+y*W+W-n,M+WIN(2)+y*W,(size_t)n); } wo=0; rx=W-1;
    nrc=0; replay(); compose(); }
static void present(void){ vid_pic=pic[back]; vid_pw=fw; vid_ph=H; vid_pa=(float)(fw/480.); back^=1; vid_present(); }
static void again(void (*f)(void)){ mem_save(); tw_extra=1; f(); tw_extra=0; mem_restore(); }
static void more(void){ replay(); compose(); }
void flip(void){ if(tw_extra)return;
    static u8 plain[SIZE]; int on=opt_fps60||wx;
    if(world&&!painted&&on){ comp=1; int ok=tw_ready(); vid_idle=40; if(ok&&opt_fps60)tw_run(draw,present); else { again(draw); present(); } }
    else { tw_forget(); vid_idle=14; if(comp&&!painted){ if(nops)again(more); present(); } else { comp=0; memcpy(plain,M+r32(SCREEN),SIZE); vid_pic=plain; vid_pw=W; vid_ph=H; vid_pa=4/3.f; vid_present(); } }
    world=painted=nops=0; rx=W-1; }
int game_script(const char*cmd,const char*arg){ if(!strcmp(cmd,"ops")){ int n=atoi(arg); for(int i=0;i<nops&&i<n;i++)LOG("op %d x %d..%d y %d..%d\n",ops[i].k,ops[i].sx0,ops[i].sx1,ops[i].sy0,ops[i].sy1); return 1; } return 0; }
void game_init(void){ sb_irq=5; fw=W; if(opt_wide){ fw=(int)lrint(480*opt_aspect); if(fw>W+600)fw=W+600; if(fw<W)fw=W; } el=(fw-W)/2; wx=(u32)((fw-W+1)/2+1)&~1u; for(int i=0;i<2;i++)pic[i]=calloc((size_t)fw,H); }
void glide_opened(void){} void glide_swap(void){} void hud_begin(void){} int view_call(int k){ (void)k; return 0; }
int view_now(void){ return (int)r32(BIAS+0x11d2a8); }
