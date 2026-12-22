// Frames between the game's own steps. The games calculate and draw 50 times a second at most. With two finished steps at
// hand, the world is drawn again with the camera and every moving object somewhere between them (so the picture runs one
// step late), then guest memory and registers are put back: the game never notices.
// (Same idea as ScreamerRally-Recomp's interpolated frames, whose notes on the object and camera records were the guide.)
#include "tween.h"
#include "gpu.h"
#include <math.h>
void (*tw_save)(void),(*tw_restore)(void);
#define NO 2048
struct obj { u32 p,e; int hid,np,part; s32 v[7]; };        // x y z, three 11-bit angles, animation; its parts: how many, the first
#define NPART 16
struct step { int no,npt; unsigned nc; struct obj o[NO]; s32 pt[1024][6]; s32 cam[3][CAM]; u64 at; };
static struct step st[2]; static int cur; static int have;     // st[cur]: the step drawn last; the other one: the step before it, until tw_objects fills it anew
static u32 camp[3]; static u64 tick; int tw_extra,tw_log,wait_ticks=2;
// The games count 100 ticks a second but Screamer 2 derives them from a 120 Hz timer: its steps begin 16.7 or 25 ms apart and
// stand for 20 ms each all the same. So the steps are timed by the ticks they stand for, kept near the clock.
void tw_tick(u32 n){ if(tw_extra)return; u64 now=now_ns(); double e=tick&&n&&n<=20?(double)now-((double)tick+n*1e7):1e9; if(fabs(e)>1.5e7)tick=now; else tick+=(u64)(n*1e7+e*.05); }
void tw_forget(void){ have=0; st[cur^1].nc=st[cur^1].no=0; }
#define NEW (&st[cur^1])
void tw_camera(int k,u32 p){ if(k<0||k>2)return; camp[k]=p; memcpy(NEW->cam[k],M+p,CAM*4); NEW->nc|=1u<<k; }
// A car's parts (body on its suspension, wheels, glass) follow its record at +40, 20 bytes each: table, count, 3 angles, x y z
static int parts(u32 p){ u32 b=p+0x40,n=r32(b+4),q=r32(b); if(n<2||n>NPART||p>HEAP_END-0x300)return 0; for(u32 i=1;i<n;i++)if(r32(b+i*0x20)!=q||r32(b+i*0x20+4)!=n)return 0; return (int)n; }
void tw_objects(u32 l){ struct step*s=NEW; s->no=s->npt=0; for(int i=0;i<NO;i++){ u32 e=r32(l+(u32)i*4),p=e&0x3fffffff; if(!e||e==~0u)break; if(p<0x1000||p>HEAP_END-64)continue; struct obj*o=&s->o[s->no++]; o->p=p; o->e=l+(u32)i*4; o->hid=e>>30&1; memcpy(o->v,M+p+8,28);
        o->np=parts(p); if(s->npt+o->np>1024)o->np=0; o->part=s->npt; for(int k=0;k<o->np;k++)memcpy(s->pt[s->npt++],M+p+0x48+(u32)k*0x20,24); } }
// a position kept outside the object list
void tw_point(u32 p){ struct step*s=NEW; if(s->no>=NO||p<BIAS+8||p>HEAP_END-64)return; struct obj*o=&s->o[s->no++]; o->hid=o->np=0; o->p=(p-8)|1u<<31; memset(o->v,0,28); memcpy(o->v,M+p,12); }
static int cut(const s32*a,const s32*b){ double d=0; for(int i=3;i<6;i++){ double q=(double)b[i]-a[i]; d+=q*q; } if(sqrt(d)>3000)return 1;
    for(int r=0;r<3;r++){ double t=0; for(int j=0;j<3;j++)t+=(double)a[6+r*3+j]*b[6+r*3+j]; if(t/(16384.*16384.)<.9)return 1; } return 0; }
int tw_ready(void){ struct step*n=NEW; n->at=tick; { static u32 k; if(tw_log){ s32*q=n->cam[0]; LOG("step %u at %.2f cam %d %d %d | %d %d %d ang\n",k++,(double)tick/1e6,q[3],q[4],q[5],q[0],q[1],q[2]); } } int ok=have&&n->nc&&n->nc==st[cur].nc&&n->at>st[cur].at&&n->at-st[cur].at<100000000ull; for(int k=0;ok&&k<3;k++)if(n->nc>>k&1&&cut(st[cur].cam[k],n->cam[k]))ok=0; cur^=1; have=1; NEW->nc=0; return ok; } // (the objects of the step before stay: the frames in between need them)
static s32 mix(s32 a,s32 b,float t){ return a+(s32)lrintf((float)(b-a)*t); }
static s32 ang(s32 a,s32 b,float t){ s32 d=(b-a)&2047; if(d>1024)d-=2048; return (a+(s32)lrintf((float)d*t))&2047; }
// Orientations go the short way about one axis, whatever angles stand for them (a wheel's jump from one triple to another of
// the same orientation at every quarter turn). The engine's R = Ry(-a1) Rx(a0) Rz(a2).
typedef double mat[3][3];
#define TURN (M_PI/1024)
static void rot(const s32*a,mat r){ double sx=sin(a[0]*TURN),cx=cos(a[0]*TURN),sy=sin(-a[1]*TURN),cy=cos(a[1]*TURN),sz=sin(a[2]*TURN),cz=cos(a[2]*TURN);
    r[0][0]=cy*cz+sy*sx*sz; r[0][1]=-cy*sz+sy*sx*cz; r[0][2]=sy*cx; r[1][0]=cx*sz; r[1][1]=cx*cz; r[1][2]=-sx; r[2][0]=-sy*cz+cy*sx*sz; r[2][1]=sy*sz+cy*sx*cz; r[2][2]=cy*cx; }
static s32 unit(double a){ return (s32)lrint(a/TURN)&2047; }
static void unrot(mat r,s32*a){ double h=hypot(r[1][0],r[1][1]); a[0]=unit(atan2(-r[1][2],h)); if(h>1e-9){ a[1]=unit(atan2(-r[0][2],r[2][2])); a[2]=unit(atan2(r[1][0],r[1][1])); } else { a[1]=unit(atan2(r[2][0],r[0][0])); a[2]=0; } }
static void turn(const s32*a,const s32*b,float t,s32*o){ if(!memcmp(a,b,12)){ memcpy(o,b,12); return; } mat A,B,D,K,R; rot(a,A); rot(b,B);
    for(int i=0;i<3;i++)for(int j=0;j<3;j++){ D[i][j]=0; for(int k=0;k<3;k++)D[i][j]+=A[k][i]*B[k][j]; } // from a to b, seen from a
    double x=D[2][1]-D[1][2],y=D[0][2]-D[2][0],z=D[1][0]-D[0][1],s=sqrt(x*x+y*y+z*z),co=(D[0][0]+D[1][1]+D[2][2]-1)/2,w=atan2(s/2,co); if(s<1e-9){ memcpy(o,co>0?b:t<.5f?a:b,12); return; }
    x/=s; y/=s; z/=s; w*=t; double S=sin(w),C=cos(w),v=1-C; K[0][0]=C+x*x*v; K[0][1]=x*y*v-z*S; K[0][2]=x*z*v+y*S; K[1][0]=y*x*v+z*S; K[1][1]=C+y*y*v; K[1][2]=y*z*v-x*S; K[2][0]=z*x*v-y*S; K[2][1]=z*y*v+x*S; K[2][2]=C+z*z*v;
    for(int i=0;i<3;i++)for(int j=0;j<3;j++){ R[i][j]=0; for(int k=0;k<3;k++)R[i][j]+=A[i][k]*K[k][j]; } unrot(R,o); }
static void place_cam(const s32*a,const s32*b,float t,u32 p){ s32 o[CAM]; memcpy(o,b,sizeof o); for(int i=0;i<3;i++){ o[i]=ang(a[i],b[i],t); o[3+i]=mix(a[3+i],b[3+i],t); }
    double r[3][3]; for(int i=0;i<3;i++){ for(int j=0;j<3;j++)r[i][j]=a[6+i*3+j]+(b[6+i*3+j]-a[6+i*3+j])*(double)t; for(int k=0;k<i;k++){ double d=0; for(int j=0;j<3;j++)d+=r[i][j]*r[k][j]; for(int j=0;j<3;j++)r[i][j]-=d*r[k][j]; } double l=sqrt(r[i][0]*r[i][0]+r[i][1]*r[i][1]+r[i][2]*r[i][2]); if(l<1e-6)l=1; for(int j=0;j<3;j++)r[i][j]/=l; }
    for(int i=0;i<3;i++)for(int j=0;j<3;j++)o[6+i*3+j]=o[18+j*3+i]=(s32)lrint(r[i][j]*16384); memcpy(M+p,o,sizeof o); }

void tw_place(float t){ struct step*b=&st[cur],*a=&st[cur^1]; if(t<1)for(int k=0;k<3;k++)if(b->nc>>k&1)place_cam(a->cam[k],b->cam[k],t,camp[k]);
    if(t<1)for(int i=0,j=0;i<b->no;i++){ struct obj*o=&b->o[i],*q=0; // the list keeps its order from step to step, bar arrivals
        for(int n=0;n<a->no;n++){ int k=(j+n)%a->no; if(a->o[k].p==o->p){ q=&a->o[k]; j=k+1; break; } if(n>64&&a->no>200)break; } if(!q)continue;
        int far_=0; for(int k=0;k<3;k++)if(abs(o->v[k]-q->v[k])>4000)far_=1; if(far_)continue;
        if(o->hid)continue;
        // A puff of smoke or a tyre mark that has just come into use lies where the wheel is at the step's end: before that it would hang over the car.
        if(q->hid){ if(!o->np)w32(o->e,r32(o->e)|1u<<30); continue; }
        s32 v[7]; for(int k=0;k<3;k++)v[k]=mix(q->v[k],o->v[k],t); if(o->p>>31){ memcpy(M+(o->p&0x7fffffff)+8,v,12); continue; }
        turn(q->v+3,o->v+3,t,v+3); v[6]=o->v[6]; if(o->np==0&&q->v[6]>=0&&o->v[6]>q->v[6]&&o->v[6]-q->v[6]<0x2000)v[6]=mix(q->v[6],o->v[6],t); memcpy(M+o->p+8,v,28);
        if(o->np==q->np)for(int k=0;k<o->np;k++){ s32*x=a->pt[q->part+k],*y=b->pt[o->part+k],w[6]; turn(x,y,t,w); for(int m=3;m<6;m++)w[m]=mix(x[m],y[m],t); memcpy(M+o->p+0x48+(u32)k*0x20,w,24); } } }
// ---- guest memory and registers as they were
static u8*keep; static cpu_t kc; static u32 kn; static int kb;
void mem_save(void){ if(!keep)keep=malloc(HEAP_END); kn=dos_heap_top(); if(kn>HEAP_END)kn=HEAP_END; memcpy(keep+0x1000,M+0x1000,kn-0x1000); kc=c; kb=budget; c.iff=0; }
void mem_restore(void){ memcpy(M+0x1000,keep+0x1000,kn-0x1000); c=kc; budget=kb; }
// tests: where the nearest car (things with parts) stands as the camera sees it: right, up, ahead. Steady when all is in time.
static void near_car(const s32*q){ double best=1e18,o[3]={0}; for(int i=0;i<st[cur].no;i++){ struct obj*c_=&st[cur].o[i]; if(!c_->np||c_->hid)continue; s32 v[3]; memcpy(v,M+c_->p+8,12); double d[3],e=0; for(int k=0;k<3;k++){ d[k]=v[k]-q[3+k]; e+=d[k]*d[k]; } if(e<best){ best=e; for(int r=0;r<3;r++)o[r]=(d[0]*q[6+r*3]+d[1]*q[7+r*3]+d[2]*q[8+r*3])/16384; } } LOG("  car seen at %.2f %.2f %.2f\n",o[0],o[1],o[2]); }
static double lx[3],ld; static u32 tjn,tjb; static double jmin=9,jmax; // travel of the camera from frame to frame, compared with the frame before
static void travel(void){ s32 v[3]; memcpy(v,M+camp[0]+12,12); double d=0; for(int i=0;i<3;i++){ d+=(v[i]-lx[i])*(v[i]-lx[i]); lx[i]=v[i]; } d=sqrt(d); if(d>30&&ld>30){ double r=d/ld; tjn++; if(r<jmin)jmin=r; if(r>jmax)jmax=r; if(r<.8||r>1.25)tjb++; } ld=d; }
static u64 pt[600]; static u32 pn; static double cmax,csum; static u32 cn,late,steps;
void tw_stats(void){ u32 n=pn<600?pn:600; double lo=1e9,hi=0,sum=0; int k=0,odd=0; for(u32 i=1;i<n;i++){ double d=(double)(pt[(pn-n+i)%600]-pt[(pn-n+i-1)%600])/1e6; if(d>200)continue; if(d<lo)lo=d; if(d>hi)hi=d; sum+=d; k++; if(d<14.5||d>19)odd++; }
    WARN("frames: %d, mean %.2f ms, %.2f..%.2f, uneven %d; drawing %.2f ms mean, %.2f max; steps %u, late %u; memory %u KB\n",k,k?sum/k:0,lo,hi,odd,cn?csum/cn:0,cmax,steps,late,kn>>10); WARN("camera travel, frame to frame: %u frames, ratio %.2f..%.2f, %u uneven\n",tjn,jmin,jmax,tjb); tjn=tjb=0; jmin=9; jmax=0; pn=cn=steps=late=0; cmax=csum=0; }
// A picture for the moment T between two steps is shown LAG later: by then it is always finished, wherever T lies in the step.
#define LAG 13000000
void tw_run(void (*draw)(void),void (*present)(void)){
    struct step*b=&st[cur],*a=&st[cur^1]; double per=(double)(b->at-a->at); if(per<1e7)per=1e7; if(per>5e7)per=5e7; static u64 next; u64 grid=16666667,due=b->at+(u64)wait_ticks*10000000; steps++;
    double va,vp; if(gpu_vsync(&va,&vp)){ double m=rint(1/60./vp); if(m>=1&&fabs(m*vp*60-1)<.06){ grid=(u64)(m*vp*1e9); // in step with the display: pictures are ready 4 ms before it changes
            double ph=fmod((double)(next+LAG)/1e9+.004-va,vp)/vp; if(ph<0)ph+=1; if(ph>.5)ph-=1; double k=ph*vp*1e9*.1; if(k>300000)k=300000; if(k<-300000)k=-300000; next=(u64)((double)next-k); } }
    if(!next||next+100000000<b->at||next>due+grid)next=b->at;
    // The picture runs one step of the usual length behind, also when the computer was slow and a step took longer: then the frames
    // whose moment has passed are left out, and those that follow go on evenly.
    double lag=wait_ticks*1e7; for(u64 now=now_ns();next+LAG+grid<now&&next+grid<due;)next+=grid;
    int kept=0; while(next<due){ u64 t0=now_ns(); float t=(float)(((double)next-lag-(double)a->at)/per); t=t<0?0:t>1?1:t;
        if(!kept++)mem_save(); if(tw_save)tw_save(); tw_extra=1; c.iff=0; tw_place(t); if(st[cur].nc&1)travel(); if(tw_log){ s32*q=(s32*)(void*)(M+camp[0]); LOG("  frame t %.3f at %.2f cam %d %d %d\n",t,(double)next/1e6,q[3],q[4],q[5]); near_car(q); } draw(); tw_extra=0; if(tw_restore)tw_restore(); mem_restore(); u64 n=now_ns(),at=next+LAG; { double q=(double)(n-t0)/1e6; csum+=q; cn++; if(q>cmax)cmax=q; } if(n>at)late++;
        vid_delay=n<at?(s64)(at-n):1; pt[pn++%600]=n>at?n:at; present(); next+=grid; } }
