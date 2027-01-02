// SDL3 window, VESA/VGA display, input, and scripted input for automated tests
#include "rt.h"
#include "gpu.h"
#include "tween.h"
#include "pad.h"
#include <SDL3/SDL.h>
#define SDL_MAIN_HANDLED        // main is in main.c, on Windows as well
#include <SDL3/SDL_main.h>
const u8*vid_pic; int vid_pw,vid_ph; float vid_pa;    // a picture in the game's colours that stands in for the VESA screen
static SDL_Window*win; static u32 fb[1024*768]; static u64 t0; int mouse_dx,mouse_dy,mouse_btn,mouse_x=160,mouse_y=100; const char*script_path;
struct ev { u32 ms; char cmd[8], arg[200]; }; static struct ev*evs; static int nev,iev;
static const struct { SDL_Scancode s; u16 x; } km[]={
 {SDL_SCANCODE_ESCAPE,1},{SDL_SCANCODE_1,2},{SDL_SCANCODE_2,3},{SDL_SCANCODE_3,4},{SDL_SCANCODE_4,5},{SDL_SCANCODE_5,6},{SDL_SCANCODE_6,7},{SDL_SCANCODE_7,8},{SDL_SCANCODE_8,9},{SDL_SCANCODE_9,10},{SDL_SCANCODE_0,11},{SDL_SCANCODE_MINUS,12},{SDL_SCANCODE_EQUALS,13},{SDL_SCANCODE_BACKSPACE,14},{SDL_SCANCODE_TAB,15},
 {SDL_SCANCODE_Q,16},{SDL_SCANCODE_W,17},{SDL_SCANCODE_E,18},{SDL_SCANCODE_R,19},{SDL_SCANCODE_T,20},{SDL_SCANCODE_Y,21},{SDL_SCANCODE_U,22},{SDL_SCANCODE_I,23},{SDL_SCANCODE_O,24},{SDL_SCANCODE_P,25},{SDL_SCANCODE_LEFTBRACKET,26},{SDL_SCANCODE_RIGHTBRACKET,27},{SDL_SCANCODE_RETURN,28},{SDL_SCANCODE_LCTRL,29},
 {SDL_SCANCODE_A,30},{SDL_SCANCODE_S,31},{SDL_SCANCODE_D,32},{SDL_SCANCODE_F,33},{SDL_SCANCODE_G,34},{SDL_SCANCODE_H,35},{SDL_SCANCODE_J,36},{SDL_SCANCODE_K,37},{SDL_SCANCODE_L,38},{SDL_SCANCODE_SEMICOLON,39},{SDL_SCANCODE_APOSTROPHE,40},{SDL_SCANCODE_GRAVE,41},{SDL_SCANCODE_LSHIFT,42},{SDL_SCANCODE_BACKSLASH,43},
 {SDL_SCANCODE_Z,44},{SDL_SCANCODE_X,45},{SDL_SCANCODE_C,46},{SDL_SCANCODE_V,47},{SDL_SCANCODE_B,48},{SDL_SCANCODE_N,49},{SDL_SCANCODE_M,50},{SDL_SCANCODE_COMMA,51},{SDL_SCANCODE_PERIOD,52},{SDL_SCANCODE_SLASH,53},{SDL_SCANCODE_RSHIFT,54},{SDL_SCANCODE_KP_MULTIPLY,55},{SDL_SCANCODE_LALT,56},{SDL_SCANCODE_SPACE,57},{SDL_SCANCODE_CAPSLOCK,58},
 {SDL_SCANCODE_F1,59},{SDL_SCANCODE_F2,60},{SDL_SCANCODE_F3,61},{SDL_SCANCODE_F4,62},{SDL_SCANCODE_F5,63},{SDL_SCANCODE_F6,64},{SDL_SCANCODE_F7,65},{SDL_SCANCODE_F8,66},{SDL_SCANCODE_F9,67},{SDL_SCANCODE_F10,68},{SDL_SCANCODE_F11,87},{SDL_SCANCODE_F12,88},
 {SDL_SCANCODE_KP_7,71},{SDL_SCANCODE_KP_8,72},{SDL_SCANCODE_KP_9,73},{SDL_SCANCODE_KP_MINUS,74},{SDL_SCANCODE_KP_4,75},{SDL_SCANCODE_KP_5,76},{SDL_SCANCODE_KP_6,77},{SDL_SCANCODE_KP_PLUS,78},{SDL_SCANCODE_KP_1,79},{SDL_SCANCODE_KP_2,80},{SDL_SCANCODE_KP_3,81},{SDL_SCANCODE_KP_0,82},{SDL_SCANCODE_KP_PERIOD,83},
 {SDL_SCANCODE_UP,0x148},{SDL_SCANCODE_DOWN,0x150},{SDL_SCANCODE_LEFT,0x14b},{SDL_SCANCODE_RIGHT,0x14d},{SDL_SCANCODE_HOME,0x147},{SDL_SCANCODE_END,0x14f},{SDL_SCANCODE_PAGEUP,0x149},{SDL_SCANCODE_PAGEDOWN,0x151},{SDL_SCANCODE_INSERT,0x152},{SDL_SCANCODE_DELETE,0x153},{SDL_SCANCODE_RCTRL,0x11d},{SDL_SCANCODE_RALT,0x138},{SDL_SCANCODE_KP_ENTER,0x11c},{SDL_SCANCODE_KP_DIVIDE,0x135}};
static void sc(int x,int down){ if(x&0x100)kbd_push(0xe0); kbd_push((u8)((x&0x7f)|(down?0:0x80))); }
void key_code(int x,int down){ sc(x,down); }
extern const u16 shift_keys[2]; // macOS keeps Ctrl+arrows for itself: the Shift keys change gears as well (left: down, right: up)
static void key(SDL_Scancode s,int down){ if(s==SDL_SCANCODE_LSHIFT){ sc(shift_keys[0],down); return; } if(s==SDL_SCANCODE_RSHIFT){ sc(shift_keys[1],down); return; }
    for(unsigned i=0;i<sizeof km/sizeof*km;i++) if(km[i].s==s)sc(km[i].x,down); }

// ---- VESA (int 10h, 4Fxx): banked 64 KB window at A000 plus a linear framebuffer
int vesa_w,vesa_h,vesa_bpp,vesa_pitch; u32 vesa_start; static int bank=-1;
static const struct { u16 n,w,h,bpp; } modes[]={{0x100,640,400,8},{0x101,640,480,8},{0x103,800,600,8},{0x105,1024,768,8},{0x10d,320,200,15},{0x10e,320,200,16},{0x110,640,480,15},{0x111,640,480,16}};
// The window is plain memory: what was drawn through it is copied to the framebuffer when the bank changes or a picture is shown
void vesa_sync(void){ if(vesa_w&&bank>=0&&(u32)bank*65536<VRAM_SIZE)memcpy(M+VRAM+bank*65536,M+0xa0000,65536); }
static void setbank(int b){ if(b==bank)return; vesa_sync(); bank=b; if((u32)b*65536<VRAM_SIZE)memcpy(M+0xa0000,M+VRAM+b*65536,65536); }
int vesa_call(void){ u32 p=c.sb[ES]+c.r[EDI]; LOG("vesa %04x bx=%x cx=%x dx=%x\n",AX,BX,CX,DX); int f=AL; W16(EAX,0x4f);
    switch(f){
    case 0: memset(M+p,0,256); memcpy(M+p,"VESA",4); w16(p+4,0x200); w32(p+6,(u32)((p+0x100)>>4)<<16|((p+0x100)&15)); w32(p+0xa,1); w32(p+0xe,(u32)(p>>4)<<16|(p&15)+0x80); w16(p+0x12,64);
        for(unsigned i=0;i<=sizeof modes/sizeof*modes;i++)w16(p+0x80+i*2,i<sizeof modes/sizeof*modes?modes[i].n:0xffff); memcpy(M+p+0xf0,"Screamer",9); w32(p+6,(u32)(p>>4)<<16|((p&15)+0xf0)); break;
    case 1: for(unsigned i=0;i<sizeof modes/sizeof*modes;i++)if(modes[i].n==(CX&0x1ff)){ int by=(modes[i].bpp+7)/8; memset(M+p,0,256); w16(p,0x9b); w8(p+2,7); w16(p+4,64); w16(p+6,64); w16(p+8,0xa000); w32(p+0xc,0xf0000000u|0x7000); w16(p+0x10,modes[i].w*by); w16(p+0x12,modes[i].w); w16(p+0x14,modes[i].h); w8(p+0x16,8);w8(p+0x17,16);w8(p+0x18,1); w8(p+0x19,modes[i].bpp); w8(p+0x1a,1); w8(p+0x1b,by>1?6:4); w8(p+0x1d,(u8)(VRAM_SIZE/((u32)modes[i].w*by*modes[i].h)-1)); w8(p+0x1e,1);
            if(by>1){ int g=modes[i].bpp==16?6:5; w8(p+0x1f,5);w8(p+0x20,5+g);w8(p+0x21,g);w8(p+0x22,5);w8(p+0x23,5);w8(p+0x24,0); } w32(p+0x28,VRAM); return 1; } W16(EAX,0x14f); break;
    case 2: for(unsigned i=0;i<sizeof modes/sizeof*modes;i++)if(modes[i].n==(BX&0x1ff)){ vesa_w=modes[i].w; vesa_h=modes[i].h; vesa_bpp=modes[i].bpp; vesa_pitch=vesa_w*((vesa_bpp+7)/8); vesa_start=0; bank=0; vid_pic=0; vga_mode=modes[i].n; if(!(BX&0x8000)){memset(M+VRAM,0,VRAM_SIZE);memset(M+0xa0000,0,65536);} return 1; }
        if((BX&0x1ff)<0x100){ vesa_w=0; vid_pic=0; vga_mode=BX&0x7f; memset(M+0xa0000,0,65536); return 1; } W16(EAX,0x14f); break;
    case 3: W16(EBX,vga_mode); break;
    case 5: if(BX&0x100)W16(EDX,bank); else setbank(DX); break;
    case 6: if(vesa_w){ int by=(vesa_bpp+7)/8; if(BL==0)vesa_pitch=CX*by; else if(BL==2)vesa_pitch=CX; W16(EBX,vesa_pitch); W16(ECX,vesa_pitch/by); W16(EDX,VRAM_SIZE/(u32)vesa_pitch); } break;
    case 7: if((BX&0x7f)==1){W16(ECX,vesa_start%(u32)vesa_pitch/((vesa_bpp+7)/8));W16(EDX,vesa_start/(u32)vesa_pitch);} else vesa_start=DX*(u32)vesa_pitch+CX*((vesa_bpp+7)/8); break;
    case 8: W16(EBX,0x600); break;
    case 9: if(BL==0||BL==0x80)for(int i=0;i<CX&&DX+i<256;i++)for(int k=0;k<3;k++)vga_dac[(DX+i)*3+k]=r8(p+i*4+2-k)&63; break;
    default: W16(EAX,0x14f); } return 1; }
static int fbw,fbh;
static void show_pic(void){ static u32*o; static int on; int n=vid_pw*vid_ph; if(n>on){ o=realloc(o,(size_t)n*4); on=n; } u32 pal[256]; for(int i=0;i<256;i++){ u32 r=vga_dac[i*3]&63,g=vga_dac[i*3+1]&63,b=vga_dac[i*3+2]&63; pal[i]=0xff000000|(r<<2|r>>4)<<16|(g<<2|g>>4)<<8|(b<<2|b>>4); } for(int i=0;i<n;i++)o[i]=pal[vid_pic[i]]; gpu_image(o,vid_pw,vid_ph,vid_pa,0); }
static void render_fb(void){
    u32 pal[256]; for(int i=0;i<256;i++){ u8*p=vga_dac+i*3; pal[i]=0xff000000|(u32)(p[0]<<2|p[0]>>4)<<16|(u32)(p[1]<<2|p[1]>>4)<<8|(u32)(p[2]<<2|p[2]>>4); }
    if(vesa_w){ vesa_sync(); fbw=vesa_w;fbh=vesa_h; for(int y=0;y<fbh;y++){ u32 a=(vesa_start+(u32)(y*vesa_pitch))%VRAM_SIZE; const u8*s=M+VRAM+a; u32*d=fb+y*fbw; if(vesa_bpp==8)for(int x=0;x<fbw;x++)d[x]=pal[s[x]];
            else for(int x=0;x<fbw;x++){ u32 v=s[x*2]|s[x*2+1]<<8,r,g,b; if(vesa_bpp==16){r=v>>11;g=v>>5&63;b=v&31;g=g<<2|g>>4;}else{r=v>>10&31;g=v>>5&31;b=v&31;g=g<<3|g>>2;} d[x]=0xff000000|(r<<3|r>>2)<<16|g<<8|(b<<3|b>>2); } } }
    else { fbw=320;fbh=200; const u8*s=M+0xa0000; for(int i=0;i<64000;i++)fb[i]=vga_mode==0x13?pal[s[(vga_start*4+i)&0xffff]]:0xff000000; } }
int opt_w,opt_h; s64 vid_delay;      // ns until the next picture given to vid_present is to be seen
int vid_idle=14;    // ms after which a picture is shown again (palette changes)
static u64 presented; u32 vid_frames; u64 vid_times[4096];
int vid_native;          // the game shows its pictures itself (gpu frames): leave the VGA picture alone
static int burst,bn; static char bname[160];       // tests: save so many pictures in a row
void vid_present(void){ presented=now_ns(); vid_times[vid_frames++&4095]=presented; if(!vid_native){ if(vid_pic)show_pic(); else { render_fb(); gpu_image(fb,fbw,fbh,4/3.f,0); } } if(burst){ burst--; char f[200]; snprintf(f,sizeof f,"%s%03d.png",bname,bn++); u64 v=now_ns(); gpu_shot(f); clock_back(v); } gpu_show(vid_delay); vid_delay=0; }
// what the pictures go to: a Metal layer, or the window itself for Direct3D and OpenGL
#ifdef _WIN32
#define SURFACE 0
static void*surface_of(SDL_Window*w){ return SDL_GetPointerProperty(SDL_GetWindowProperties(w),SDL_PROP_WINDOW_WIN32_HWND_POINTER,0); }
#elif defined __linux__
#include "../linux/x11_errors.h"
void gpu_ask(void);
#define SURFACE (gpu_ask(),SDL_WINDOW_OPENGL)
static void*surface_of(SDL_Window*w){ return w; }
#else
#define SURFACE SDL_WINDOW_METAL
static void*surface_of(SDL_Window*w){ SDL_MetalView v=SDL_Metal_CreateView(w); return v?SDL_Metal_GetLayer(v):0; }
#endif
// The display's rate, which the frames in between keep step with: again when the window comes to another display, or that changes its mode
static void beat(void){ const SDL_DisplayMode*m=win?SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win)):0; gpu_refresh(m&&m->refresh_rate>20?1./m->refresh_rate:0); }
void vid_init(void){
    if(script_path)SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");       // tests: a made-up controller, whatever has the keyboard
    SDL_SetMainReady(); if(!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMEPAD)){WARN("SDL: %s\n",SDL_GetError());exit(1);}
    void*surface=0; const char*drv=SDL_GetCurrentVideoDriver();
    if(drv&&strcmp(drv,"dummy")){ if(opt_aspect==0){ const SDL_DisplayMode*m=SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay()); opt_aspect=m&&m->h?(double)m->w/m->h:16/9.; if(opt_aspect>32/9.)opt_aspect=32/9.; opt_wide=opt_aspect>1.34; } int h=opt_h?opt_h:720,w=opt_w?opt_w:(int)(h*(opt_wide?opt_aspect:4/3.)); win=SDL_CreateWindow(game_title,w,h,SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY|SURFACE|(opt_fullscreen?SDL_WINDOW_FULLSCREEN:0)); if(!win||!(surface=surface_of(win))){WARN("SDL: %s\n",SDL_GetError());exit(1);} beat(); SDL_HideCursor(); }
#ifdef __linux__
    x11_errors(); if(win){ char p[1200]; snprintf(p,sizeof p,"%sicon.png",SDL_GetBasePath()?SDL_GetBasePath():""); SDL_Surface*i=SDL_LoadSurface(p); if(i){ SDL_SetWindowIcon(win,i); SDL_DestroySurface(i); } }
#endif
    if(opt_aspect==0)opt_aspect=16/9.;
    if(!gpu_start(surface)){WARN("no graphics\n");exit(1);}
    t0=now_ns();
    if(script_path){ FILE*f=fopen(script_path,"r"); if(!f){perror(script_path);exit(1);} evs=calloc(8192,sizeof*evs); char l[300]; while(nev<8192&&fgets(l,sizeof l,f)) if(sscanf(l,"%u %7s %199[^\n]",&evs[nev].ms,evs[nev].cmd,evs[nev].arg)>=2)nev++; fclose(f); }
}
static void run_script(u64 t){
    u32 ms=(u32)((t-t0)/1000000); while(iev<nev&&evs[iev].ms<=ms){ struct ev*e=&evs[iev++]; const char*a=e->arg;
        if(!strcmp(e->cmd,"down")||!strcmp(e->cmd,"up")) key(SDL_GetScancodeFromName(a),e->cmd[0]=='d');
        else if(!strcmp(e->cmd,"shot")){ if(!vid_native)vid_present(); WARN("[%u] shot %s%s\n",ms,a,gpu_shot(a)?"":" FAILED"); }
        else if(!strcmp(e->cmd,"peek")){ u32 x=(u32)strtoul(a,0,16)+BIAS; WARN("[%u] peek %x = %x\n",ms,x-BIAS,r32(x)); }
        else if(!strcmp(e->cmd,"poke")){ u32 x,v; if(sscanf(a,"%x %x",&x,&v)==2)w32(x+BIAS,v); }
        else if(!strcmp(e->cmd,"mem")){ FILE*f=fopen(a,"wb"); if(f){fwrite(M,1,RAM_SIZE,f);fclose(f);} }
        else if(!strcmp(e->cmd,"pace")){ u32 n=vid_frames<300?vid_frames:300; double s=0,mx=0; for(u32 i=1;i<n;i++){ double d=(double)(vid_times[(vid_frames-i)&4095]-vid_times[(vid_frames-i-1)&4095])/1e6; s+=d; if(d>mx)mx=d; } WARN("[%u] pace: %.3f ms avg, %.2f max\n",ms,s/(n-1),mx); }
        else if(!strcmp(e->cmd,"trace")){ WARN("[%u] trace:",ms); for(int i=60;i>0;i--)WARN(" %x",c.trace[(c.ti-(u32)i)&255]); WARN("\n"); }
        else if(!strcmp(e->cmd,"burst")){ sscanf(a,"%d %159s",&burst,bname); bn=0; }
        else if(!strcmp(e->cmd,"steps"))tw_log=atoi(a);
        else if(!strcmp(e->cmd,"stats"))tw_stats();
        else if(!strcmp(e->cmd,"pad"))pad_test(a);
        else if(!strcmp(e->cmd,"speed"))clock_speed((unsigned)atoi(a));
        else if(!strcmp(e->cmd,"stray")){ volatile u8*q=M+0x476d0109u; WARN("read %d past the end of memory\n",*q); }
        else if(!strcmp(e->cmd,"quit")){ WARN("script quit\n"); quit_game(0); } else if(!game_script(e->cmd,a))WARN("script: %s?\n",e->cmd); }
}
void vid_tick(u64 t){
    static u64 next; if(t<next)return; next=t+4000000ull; run_script(t);
    SDL_Event e; while(SDL_PollEvent(&e)) switch(e.type){
        case SDL_EVENT_QUIT: case SDL_EVENT_WINDOW_CLOSE_REQUESTED: quit_game(0);
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED: case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED: beat(); break;
#ifdef _WIN32
        case SDL_EVENT_WINDOW_FOCUS_GAINED: win_keys(1); break; case SDL_EVENT_WINDOW_FOCUS_LOST: win_keys(0); break;
#endif
        case SDL_EVENT_KEY_DOWN: if(e.key.scancode==SDL_SCANCODE_RETURN&&(e.key.mod&(SDL_KMOD_ALT|SDL_KMOD_GUI))){ if(!e.key.repeat)SDL_SetWindowFullscreen(win,!(SDL_GetWindowFlags(win)&SDL_WINDOW_FULLSCREEN)); break; } if(!e.key.repeat&&!(e.key.mod&SDL_KMOD_GUI))key(e.key.scancode,1); break;
        case SDL_EVENT_KEY_UP: key(e.key.scancode,0); break;
        case SDL_EVENT_MOUSE_MOTION: { static float fx,fy; fx+=e.motion.xrel; fy+=e.motion.yrel; int x=(int)fx,y=(int)fy; fx-=(float)x; fy-=(float)y; mouse_dx+=x; mouse_dy+=y; mouse_x+=x; mouse_y+=y; } // slow moves come in parts of a pixel
            mouse_x=mouse_x<0?0:mouse_x>639?639:mouse_x; mouse_y=mouse_y<0?0:mouse_y>479?479:mouse_y; break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: mouse_btn|=e.button.button==1?1:2; break; case SDL_EVENT_MOUSE_BUTTON_UP: mouse_btn&=~(e.button.button==1?1:2); break; }
    pad_tick();
    if(!vid_native&&t-presented>=(u64)vid_idle*1000000)vid_present();
}
