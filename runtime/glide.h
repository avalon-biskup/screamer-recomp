#pragma once
#include "gpu.h"
void glide_bind(u32 names_link,int n); void glide_call(int index); void glide_flush(void); void glide_stats(void); void glide_view(float ext,int lines);
extern u32 gl_frames,gl_tris,gl_caller; 
extern void (*glide_filter)(gvert*t); extern void (*glide_pixels)(int x,int y,int w,int h,u32*px);  // the game's widescreen adjustments
void glide_opened(void); void glide_swap(void);   // games/*.c
extern int glide_rec; void glide_px(int x,int y,int w,int h,const u32*bgra,float shift); void glide_mark(int n); void glide_replay(void (*view)(int n)); void glide_forget(void);
void glide_save(void); void glide_restore(void);
extern u32 glide_noread;
