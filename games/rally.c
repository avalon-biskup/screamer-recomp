// What Screamer Rally (STRT3FX.EXE) needs beyond the general runtime
#include "rt.h"
#include "glide.h"
#include "tween.h"
const char game_name[]="rally", game_title[]="Screamer Rally", game_exe[]="STRT3FX.EXE";
// controller: left right up down | A enter, B esc, X: mirror, start: pause; Y goes through the views (view_ids: what view_now says for F1 to F4). pad_race: who calls the input routine in
// a race (player 1 of two, the last player), pad_table: its key assignments, 0 when they are given to it
const u16 pad_keys[PAD_KEYS]={0x14b,0x14d,0x148,0x150,0x1c,1,0x32,1}; const u8 view_ids[4]={2,4,6,3}; const u32 view_wait=400; const u32 pad_race[2]={0x3484f,0x3486b}, pad_table=0;
const u16 shift_keys[2]={0x1d,0x36};
// The addresses: what they are is told in games/screamer2.c
enum { E_XTABLE=0xae6cc, E_CAMS=0x1296bc, E_CARS=0x1296c8, E_CARSIZE=0xcc8, E_NCARS=0x1435bc, E_LIST=0x12f478, E_PICTURE=0x147394,
  E_WORLD=0x349b8, E_LABELS=0x4e224, E_SETVIEW=0x53300, E_MIRROR=0x34c83, E_POLY=0xc9596, E_SKY=0xcb970, // a part's corners, their place as seen, its matrix, their place on the screen, mirror?, centre line, tables column/line -> x/y
  E_VERTS=0x7bacc, E_VIEWPOS=0x68fc8, E_MATRIX=0x7a9c4, E_PACKED=0x6ed94, E_VARIANT=0xaa5b0, E_CENTREY=0x81e3c, E_XTABP=0xaa6c4, E_XOFF=0xaa6b8, E_YOFF=0xaa6bc, E_YTABLE=0xac6cc,
  E_NOREAD=0x54b78, E_GLIDE=0xeebb8 };
#include "engine2.h"
