// Widescreen and frames in between for the 3dfx programs of Screamer 2 and Screamer Rally (one engine, two builds). The file
// that includes this names the addresses (link addresses): see the list in games/screamer2.c.
#include <math.h>
#define L(a) ((a)+BIAS)
// ---- widescreen: the 3D view is 640+2*wx columns wide. The program works in columns 0..639+2*wx; its table column -> x
// starts at -wx, so the original picture stays where it was and Glide gets x from -wx to 640+wx.
static int opt_exact=1;
u32 wx, wo, rx; static u32 want; static float ext;
#define X_TABLE L(E_XTABLE)
static void widen(u32 e){ if(e==wx)return; wx=e; for(int i=0;i<2048;i++)wf32(X_TABLE+i*4,(float)(i-(int)e)); wf32(X_TABLE+(639+2*e)*4,639.8f+(float)e); }
// Pieces of the HUD follow the edge of the picture they belong to; full-width boxes and fades cover the wide picture; a
// screen with a painted 640x480 background is left as it was, with black sides.
static int hud, painted, tr; static float dash=999;      // dash: top line of the cockpit's dashboard, when there is one
static float side(float a,float b){ return !hud||ext==0?0:b<=240?-ext:a>=400?ext:0; }
// The dashboard is a picture 640 wide. Its instruments (columns 80..400) keep their shape and place; the trim on both sides
// is drawn wider so that it reaches the edges.
static void dashboard(int y,int h,const u32*px){ static u32 o[2000*480]; int n=(int)ceilf(ext),W=640+2*n; if(W>2000||h>480)return; dash=(float)y;
    for(int i=0;i<W;i++){ float d=(float)i+.5f-(float)n,x=d<80?80-(80-d)*80/(80+(float)n):d>400?400+(d-400)*240/(240+(float)n):d; x-=.5f; int a=(int)floorf(x); float t=x-(float)a; int b=a+1; a=a<0?0:a>639?639:a; b=b<0?0:b>639?639:b;
        for(int j=0;j<h;j++){ u32 p=px[j*640+a],q=px[j*640+b],r=0; if(p==q)r=p; else for(int k=0;k<32;k+=8)r|=(u32)((float)(p>>k&255)*(1-t)+(float)(q>>k&255)*t+.5f)<<k; o[j*W+i]=r; } }
    glide_px(-n,y,W,h,o,0); }
static void pixels(int x,int y,int w,int h,u32*px){ if(tr)LOG("f%u px %d,%d %dx%d hud %d from %x\n",gl_frames,x,y,w,h,hud,gl_caller); if(w==640&&h==480&&!hud)painted=1;
    if(hud&&ext>0&&w==640&&y>200&&y+h==480&&h>100){ dashboard(y,h,px); return; }
    glide_px(x,y,w,h,px,(float)y>=dash?0:side((float)x,(float)(x+w))); }
// The program puts every corner on a whole column and line of its 640 x 480 picture: three pixels here, and things shiver as they move.
// So after a part has been projected its corners are worked out once more, unrounded; the polygons then get these.
static struct { float x,y,ex,ey,k; u32 gen; } sub_[16384]; static u32 sgen;
#define SUBH(x,y) (((u32)((s32)((x)*4)*73856093)^(u32)((s32)((y)*16)*19349663))>>7&16383)
void exact(void){ sgen++; u32 l=r32(L(E_VERTS)); int mir=(int)(r32(L(E_VARIANT))&1); double cx=0x13f0000+(double)(wx<<16),cy=(s32)r32(L(E_CENTREY)),yd=mir?65536:32768; u32 xt=r32(L(E_XTABP)); s32 xo=(s32)r32(L(E_XOFF)),yo=(s32)r32(L(E_YOFF));
    float m[12]; memcpy(m,M+L(E_MATRIX),48); if(l<0x1000||l>HEAP_END-64)return;
    for(u32 v=0;v<8192;v++,l+=6){ s16 q[3]; memcpy(q,M+l,6); if(q[0]==0x7fff)break; u32 pk=r32(L(E_PACKED)+6*v); if(pk==0x10001000)continue; s32 r[3]; memcpy(r,M+L(E_VIEWPOS)+12*v,12);
        double e[3]; for(int i=0;i<3;i++)e[i]=(double)m[i]*q[0]+(double)m[3+i]*q[1]+(double)m[6+i]*q[2]+(double)m[9+i]; if(mir)e[0]=-e[0]; if(fabs(e[0]-r[0])>.501||fabs(e[1]-r[1])>.501||fabs(e[2]-r[2])>.501)for(int i=0;i<3;i++)e[i]=r[i];
        double d=e[2]-128; if(d>-128)continue; double f=8388608/d,px=(e[0]*f*2+cx)/65536-.5,py=e[1]*f/yd+cy-.5; int ix=(s32)pk>>16,iy=(s16)pk; double dx=px-ix,dy=py-iy; if(fabs(dx)>1.5||fabs(dy)>1.5)continue; // half a pixel back: the program rounds down
        s32 xi=xo+ix,yi=yo+iy; if(xi<1||xi>2046||yi<1||yi>2046)continue; float gx=rf32(xt+(u32)xi*4),gy=rf32(L(E_YTABLE)+(u32)yi*4),sx=(rf32(xt+(u32)xi*4+4)-rf32(xt+(u32)xi*4-4))/2,sy=(rf32(L(E_YTABLE)+(u32)yi*4+4)-rf32(L(E_YTABLE)+(u32)yi*4-4))/2;
        for(u32 h=SUBH(gx,gy);;h=(h+1)&16383){ if(sub_[h].gen!=sgen){ sub_[h].gen=sgen; sub_[h].x=gx; sub_[h].y=gy; sub_[h].ex=gx+sx*(float)dx; sub_[h].ey=gy+sy*(float)dy; sub_[h].k=(float)((r[2]-128)/d); break; } if(sub_[h].x==gx&&sub_[h].y==gy)break; } } }
static u32 nexact,nround;
static void unround(gvert*v){ for(u32 h=SUBH(v->x,v->y);sub_[h].gen==sgen;h=(h+1)&16383)if(sub_[h].x==v->x&&sub_[h].y==v->y){ float k=sub_[h].k; v->x=sub_[h].ex; v->y=sub_[h].ey; v->oow*=k; v->s*=k; v->t*=k; v->q*=k; nexact++; return; } nround++; }
static void filter(gvert*t){ if(opt_exact&&gl_caller>=E_POLY&&(gl_caller<E_SKY||gl_caller>=E_SKY+0x530))for(int i=0;i<3;i++)unround(t+i);
    float a=fminf(t[0].x,fminf(t[1].x,t[2].x)),b=fmaxf(t[0].x,fmaxf(t[1].x,t[2].x));
    if(tr)LOG("f%u tri x %.1f..%.1f from %x hud %d\n",gl_frames,a,b,gl_caller,hud);
    if(ext==0)return;
    if(gl_caller>=E_SKY&&gl_caller<E_SKY+0x530){ // the sky: as wide as the view already, but its picture must not be stretched
        if(wx&&b-a>640){ float l=0,r=0; for(int i=0;i<3;i++)if(t[i].x<320)l=t[i].s; else r=t[i].s; for(int i=0;i<3;i++)t[i].s=(l+r)/2+(t[i].s-(l+r)/2)*(640+2*(float)wx)/640; }
    } else if(gl_caller<E_POLY){
        if(a<=.5f&&b>=639){ for(int i=0;i<3;i++)t[i].x=t[i].x<320?-ext:640+ext; }
        else if(hud&&fminf(t[0].y,fminf(t[1].y,t[2].y))<dash){ float d=side(a,b); for(int i=0;i<3;i++)t[i].x+=d; } }
}
void hud_begin(void){ hud=1; }
static int mirror(void){ for(u32 i=0;i<40;i++)if(r32(c.r[4]+i*4)==L(E_MIRROR))return 1; return 0; }  // the rear-view mirror stays 4:3
static u32 last[4]; static int force=-1;        // the view as set last: half width, height, centre line, columns added
void set_view(void){ u32 e=force>=0?(u32)force:mirror()?0:want; if(tr)LOG("view %u x %u centre %u from %x, %u wider\n",c.r[0],c.r[2],c.r[3],r32(c.r[4])-BIAS,e); if(!tw_extra){ last[0]=c.r[0]; last[1]=c.r[2]; last[2]=c.r[3]; last[3]=e; } if(c.r[0]==320){ widen(e); c.r[0]=320+e; } }
// ---- frames in between: the 3D views of a step are drawn anew, everything else is repeated as it was
#define PICTURE L(E_PICTURE)          // where the view starts (split screen: 0x3e800 further for the second)
#define CAR(i) r32(L(E_CAMS)+(i)*4)
int view_now(void){ u32 p=CAR(0); return p>BIAS&&p<RAM_SIZE-0x1000?(int)r32(p+0xae4):-1; }
static struct view { int kind; u32 idx,pic,set[4],r[8]; } vw[8]; static int nvw, inside;
int view_call(int k){ if(inside||tw_extra||!opt_fps60||nvw>=8)return 0;
    struct view*v=&vw[nvw]; v->kind=k; v->idx=c.r[0]; v->pic=r32(PICTURE); memcpy(v->set,last,16); memcpy(v->r,c.r,32); if(k==0&&v->idx<3)tw_camera((int)v->idx,CAR(v->idx)+0xa64);
    glide_mark(nvw++); glide_rec=0; inside=1; call_guest(k?E_LABELS:E_WORLD); glide_flush(); inside=0; glide_rec=1; return 1; }
static void again(int n){ struct view*v=&vw[n]; cpu_t s=c; w32(PICTURE,v->pic); hud=0; if(!v->kind){ force=(int)v->set[3]; c.r[0]=v->set[0]; c.r[2]=v->set[1]; c.r[3]=v->set[2]; call_guest(E_SETVIEW); c=s; force=-1; } memcpy(c.r,v->r,16); c.r[5]=v->r[5]; c.r[6]=v->r[6]; c.r[7]=v->r[7]; inside=1; call_guest(v->kind?E_LABELS:E_WORLD); inside=0; c=s; }
static void draw(void){ int h=hud,p=painted; u32 w=wx; glide_replay(again); wx=w; hud=h; painted=p; }
static void present(void){ gpu_swap(); vid_present(); }
int game_script(const char*cmd,const char*arg){ if(!strcmp(cmd,"glide")){ glide_stats(); return 1; } if(!strcmp(cmd,"exact")){ opt_exact=atoi(arg); WARN("corners: %u unrounded, %u as they were\n",nexact,nround); nexact=nround=0; return 1; } if(!strcmp(cmd,"frame")){ tr=atoi(arg); return 1; } return 0; }
void glide_opened(void){ ext=opt_wide?(float)(240*opt_aspect-320):0; if(ext<0)ext=0; want=(u32)ceilf(ext); const char*l=getenv("SCR_LINES"); glide_view(ext,l?atoi(l):1440); }      // (tests: a lower picture for a computer without a graphics chip)
void glide_swap(void){
    if(painted&&ext>0){ static u32 black[1024*480]; int n=(int)ceilf(ext); if(!black[0])for(int i=0;i<1024*480;i++)black[i]=0xff000000; glide_px(-n,0,n,480,black,0); glide_px(640,0,n,480,black,0); }
    painted=hud=0; dash=999; int ok=0;
    if(nvw&&opt_fps60){ tw_objects(L(E_LIST)); for(u32 i=0,n=r32(L(E_NCARS));i<n&&i<32;i++)tw_point(r32(L(E_CARS)+i*E_CARSIZE+0x990)); ok=tw_ready(); } else tw_forget();
    if(ok)tw_run(draw,present); else present();
    glide_forget(); nvw=0; glide_rec=opt_fps60; }
void game_init(void){ glide_noread=E_NOREAD; sb_irq=7; glide_bind(E_GLIDE,130); glide_pixels=pixels; glide_filter=filter; tw_save=glide_save; tw_restore=glide_restore; }
void view_draw(void){} void world_draw(void){} void op(int k){(void)k;} void flip(void){}
