#pragma once
#include "cpu.h"
#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include "port.h"
#ifdef GAME_LIB                 // the shared version: the game's code is a library made on the player's computer (convert/)
extern const struct module*modp;
#define code_mod (*modp)
#else
#define code_mod mod
#endif
#define RAM_SIZE 0x4000000u
#define PSP_LIN 0x1000u
#define ENV_LIN 0x2000u
#define BIOS_STUB 0xf8000u      // dispatch target range for default interrupt vectors
#define VRAM 0x3c00000u         // VESA linear framebuffer, 4 MB
#define VRAM_SIZE 0x400000u
#define HEAP_END 0x3000000u     // DPMI memory ends here; above: room for this port's own tables
#define AX ((u16)c.r[EAX])
#define BX ((u16)c.r[EBX])
#define CX ((u16)c.r[ECX])
#define DX ((u16)c.r[EDX])
#define AL ((u8)c.r[EAX])
#define AH ((u8)(c.r[EAX]>>8))
#define BL ((u8)c.r[EBX])
extern int verbose; extern u64 log_t0;
#define LOG(...) do{if(verbose){fprintf(stderr,"[%6llu] ",(unsigned long long)((now_ns()-log_t0)/1000000));fprintf(stderr,__VA_ARGS__);}}while(0)
#define WARN(...) fprintf(stderr,__VA_ARGS__)
u64 now_ns(void); void clock_back(u64 v); void nap_ns(u64 ns); void clock_speed(unsigned k);
// main.c
extern char game_dir[1024], save_dir[1024]; extern int opt_wide, opt_fps60, opt_mute, opt_fullscreen, opt_upscale; extern double opt_aspect;
void crash(const char*why) __attribute__((noreturn)); int stray(u64 a,int(*open_page)(void*,size_t)); int known(u32 a); void quit_game(int code); void guest_exit(int code); void smc_audit(void);
void call_guest(u32 link);     // run a guest function (link address) to its return, registers as set up by the caller
// hw.c
void hw_init(void); void hw_tick(u64 now); void raise_irq(int n); int irq_busy(int n); int pic_next(void); void kbd_push(u8 code);
extern u8 vga_dac[768]; extern int vga_start, vga_mode; int kbd_bios_get(int remove); void kbd_bios_irq(void);
// dos.c
struct vec { u16 sel; u32 off; }; extern struct vec pmvec[256]; u32 selbase(u16 s); void dos_init(void); void installed(void); void int21(void); void int31(void); u32 dos_heap_top(void);
// video.c
void vid_init(void); void vid_tick(u64 now); extern int mouse_dx, mouse_dy, mouse_btn, mouse_x, mouse_y; extern const char*script_path;
int vesa_call(void); extern int vesa_w, vesa_h, vesa_bpp, vesa_pitch; extern u32 vesa_start; void vesa_sync(void);
// sound.c
void snd_init(void); void snd_tick(u64 now); u32 sb_in(u32 port); void sb_out(u32 port, u8 v); void dma_out(u32 port, u8 v); u8 dma_in(u32 port);
// cd.c
void cd_init(void); void mscdex(u32 *eax, u32 *ebx, u32 *ecx, u32 *edx, u32 es_base); int cd_render(s16 *out, int frames);
int iso_find(const char*path, u32*lba, u32*size); int iso_read(u32 lba, u32 off, void*to, u32 n); int iso_list(const char*dir, void (*cb)(const char*,u32,int));
#define PAD_KEYS 8         // left right up down A B X start (pad.c)
extern const u16 pad_keys[PAD_KEYS]; extern int vid_native; extern u32 vid_frames; void vid_present(void); int game_script(const char*cmd,const char*arg); extern int sb_irq;
extern const char game_title[]; extern const u8*vid_pic; extern int vid_pw,vid_ph; extern float vid_pa; extern int vid_idle; extern int opt_w,opt_h; extern s64 vid_delay;
