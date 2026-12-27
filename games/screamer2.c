// What Screamer 2 (S2_3DFX.EXE) needs beyond the general runtime
#include "rt.h"
#include "glide.h"
#include "tween.h"
const char game_name[]="screamer2", game_title[]="Screamer 2", game_exe[]="S2_3DFX.EXE";
// controller: left right up down | A enter, B esc, X: mirror, start: pause; Y goes through the views (view_ids: what view_now says for F1 to F4). pad_race: who calls the input routine in
// a race (player 1 of two, the last player), pad_table: its key assignments, 0 when they are given to it
const u16 pad_keys[PAD_KEYS]={0x14b,0x14d,0x148,0x150,0x1c,1,0x32,1}; const u8 view_ids[4]={2,6,4,3}; const u32 view_wait=400; const u32 pad_race[2]={0x347df,0x347fb}, pad_table=0;
const u16 shift_keys[2]={0x1d,0x36};
enum { E_XTABLE=0xb00fc,        // column -> x
  E_CAMS=0x1396cc,              // the views' cameras: 0 the player's, 1 the second player's, 2 the mirror's
  E_CARS=0x1396d8, E_CARSIZE=0xcc0, E_NCARS=0x151680,
  E_LIST=0x13dacc,              // the moving objects
  E_PICTURE=0x154764,           // where the view starts (split screen)
  E_WORLD=0x34954, E_LABELS=0x4f658, E_SETVIEW=0x54d2c,
  E_MIRROR=0x34c27,             // return address of the mirror's camera set-up
  E_POLY=0xcb000, E_SKY=0xcd3d0,// polygon engine: its start, and its part that draws the sky
  // a part's corners, their place as seen, its matrix, their place on the screen, mirror?, centre line, tables column/line -> x/y
  E_VERTS=0x7d4fc, E_VIEWPOS=0x6a9f8, E_MATRIX=0x7c3f4, E_PACKED=0x707c4, E_VARIANT=0xabfe0, E_CENTREY=0x8386c, E_XTABP=0xac0f4, E_XOFF=0xac0e8, E_YOFF=0xac0ec, E_YTABLE=0xae0fc,
  E_NOREAD=0x565a4, E_GLIDE=0xf08d8 };            // names of the 130 Glide functions
#include "engine2.h"
