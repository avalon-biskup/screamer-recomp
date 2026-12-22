// What each game adds to the runtime (games/*.c)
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
