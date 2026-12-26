// Metal renderer (gpu.m). Everything is drawn into an offscreen picture; a thread of its own puts the newest one on screen.
#pragma once
#include <stdint.h>
int gpu_start(void*metal_layer);              // no layer: offscreen only (tests)
void gpu_image(const uint32_t*xrgb,int w,int h,float aspect,int smooth); // a finished 2D picture becomes the current frame
void gpu_show(int64_t delay_ns);               // hand the current frame to the display thread, to be shown now (0) or later
void gpu_refresh(double seconds); int gpu_vsync(double*at,double*period);   // the display's beat (seconds, CLOCK_UPTIME_RAW)
int gpu_shot(const char*bmp);                 // save the current frame (tests)
// ---- 3D scene in the 3dfx card's terms (glide.c). Two buffers, swapped like the card's; picture units are the game's own
// (640 x 480), drawn at any resolution; `ext` more units are visible on either side in wide mode.
typedef struct { float x,y,oow, r,g,b,a, s,t,q; } gvert;
struct gstate { uint32_t cc[4], ac[4], tc[4], flags[4]; float con[4], fog[4], chroma[4], range[4], view[4]; float fogt[64]; };
void gpu_scene(int w,int h,float ext,int lines);                    // (re)size
int gpu_tex(int id,const uint32_t*const*levels,int n,int w,int h);  // id 0: new; levels in RGBA8
void gpu_tex_free(int id);
extern int opt_upscale,gpu_edge;                                     // textures at twice their size (gpu.m only); how the next one is used: 1 held across, 2 down
void gpu_draw(const struct gstate*s,int tex,int filter,int clampst,uint32_t blend,const int clip[4],const gvert*v,int n);
int gpu_picture(int w,int h,const uint32_t*bgra_premul);             // pixels written straight to the frame buffer: a texture (gpu_tex_free),
void gpu_quad(int tex,int x,int y,int w,int h,float shift);         // and drawing it
void gpu_clear(uint32_t argb);
void gpu_swap(void);                                                // the back buffer becomes the current frame
void gpu_read(int x,int y,int w,int h,uint32_t*out);                // back buffer at the game's own resolution
