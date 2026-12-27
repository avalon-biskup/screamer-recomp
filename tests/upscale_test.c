// upscale_test.c: the upscaling of one renderer alone, to compare the three (tests/upscale.sh). usage: IN.bmp OUT_PREFIX
// Writes OUT-picture.bmp (a whole picture, as in Screamer) and OUT-texture.bmp (a texture on a rectangle of twice its size, once repeated and once held at the edges).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gpu.h"
int opt_upscale=1,gpu_edge;
#ifdef _WIN32
#include <windows.h>
uint64_t qpc_ns(int64_t t){ return (uint64_t)t; } uint64_t real_ns(void){ return GetTickCount64()*1000000ull; }
#endif
int main(int ac,char**av){ if(ac<3)return 2; FILE*f=fopen(av[1],"rb"); unsigned char h[54]; if(!f||fread(h,1,54,f)!=54)return 2; int w,q; memcpy(&w,h+18,4); memcpy(&q,h+22,4); int n=q<0?-q:q; uint32_t*p=malloc((size_t)w*n*4); if(h[28]!=32||fread(p,4,(size_t)w*n,f)!=(size_t)w*n)return 2; fclose(f);
    if(!gpu_start(0))return 1; char o[600]; gpu_image(p,w,n,1.6f,0); snprintf(o,sizeof o,"%s-picture.bmp",av[2]); if(!gpu_shot(o))return 1;
    gpu_scene(512,256,0,256); static uint32_t t[2][128*128],m[2][64*64]; for(int y=0;y<128;y++)for(int x=0;x<128;x++){ uint32_t c=p[(y+n/2-64)*w+x+w/2-64]; c=0xff000000u|(c&0xff00)|(c&255)<<16|(c>>16&255); if((x/9+y/7)%5==0)c=0; t[0][y*128+x]=c; }     // (some of it see-through)
    for(int i=0;i<64*64;i++)m[0][i]=t[0][(i/64*2)*128+i%64*2]; const uint32_t*lv[2]={t[0],m[0]}; int id[2]; for(int i=0;i<2;i++){ gpu_edge=i?3:0; id[i]=gpu_tex(0,lv,2,128,128); }
    gpu_clear(0x336699); struct gstate s; memset(&s,0,sizeof s); s.cc[0]=3; s.cc[1]=8; s.cc[3]=1; s.tc[0]=s.tc[2]=1; s.ac[0]=3; s.ac[1]=8; s.flags[1]=1; s.flags[2]=7; s.range[0]=s.range[1]=256; int clip[4]={0,0,512,256};      // the texture as it is
    for(int i=0;i<2;i++){ float a=i*256.f,b=a+256; gvert v[6]; const float at[6][4]={{a,0,0,0},{b,0,256,0},{a,256,0,256},{b,0,256,0},{b,256,256,256},{a,256,0,256}}; for(int k=0;k<6;k++)v[k]=(gvert){at[k][0],at[k][1],1,255,255,255,255,at[k][2],at[k][3],1}; gpu_draw(&s,id[i],0,i?3:0,4,clip,v,6); }
    gpu_swap(); snprintf(o,sizeof o,"%s-texture.bmp",av[2]); return !gpu_shot(o); }
