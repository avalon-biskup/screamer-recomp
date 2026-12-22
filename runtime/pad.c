// Game controllers (Xbox, PlayStation, Switch and whatever else SDL knows), analog where the games are.
// The games were made for analog sticks on the PC's game port as well: their input routine turns keys or axes into six values of
// 0..1023 (accelerate, brake, left, right, gear up, gear down), and the car takes the first four as amounts. In a race stick and
// triggers are put there, right after that routine has run; everywhere else (menus) the controller presses the keys.
#include "rt.h"
#include "pad.h"
#include <math.h>
#include <SDL3/SDL.h>
extern const u16 pad_keys[PAD_KEYS]; extern const u8 view_ids[4]; extern const u32 view_wait; int view_now(void); extern const u32 pad_race[2], pad_table;
#define FULL 1023
#define OUT 0xa8                    // the six values follow the six key assignments of 28 bytes each
enum { LEFT=2*0x1c, RIGHT=3*0x1c, KIND=8, DIR=0x14 };
static u64 race_at; static int racing(void){ return race_at&&now_ns()-race_at<150000000; }
// What a controller says: only what has been seen let go since it was connected (some report a trigger as pulled for good).
#define NPAD 4
enum { NAX=SDL_GAMEPAD_AXIS_COUNT, NBT=SDL_GAMEPAD_BUTTON_COUNT };
static struct pd { SDL_Gamepad*g; float a[NAX]; u8 b[NBT],free_a[NAX],free_b[NBT],busy; u32 joined; } P[NPAD]; static int lead=-1; static u32 njoined;     // lead: the one used last, it plays; two players: in the order in which they were first used
extern const char*script_path;
int pad_count(void){ int n=0; for(int i=0;i<NPAD;i++)n+=!!P[i].g; return n; }
static void find(void){
    static u64 next; for(int i=0;i<NPAD;i++)if(P[i].g&&!SDL_GamepadConnected(P[i].g)){ SDL_CloseGamepad(P[i].g); memset(&P[i],0,sizeof P[i]); if(lead==i)lead=-1; WARN("controller %d gone\n",i+1); }
    u64 t=now_ns(); if(t<next)return; next=t+1000000000ull;
    int n=0; SDL_JoystickID*id=SDL_GetGamepads(&n); for(int k=0;id&&k<n;k++){ if(SDL_GetGamepadFromID(id[k])||(script_path&&!SDL_IsJoystickVirtual(id[k])))continue; // (tests: only made-up ones)
        for(int i=0;i<NPAD;i++)if(!P[i].g){ P[i].g=SDL_OpenGamepad(id[k]); if(P[i].g)WARN("controller %d: %s\n",i+1,SDL_GetGamepadName(P[i].g)); break; } } SDL_free(id); }
// -1..1 with the middle left out, the rest spread so that it starts at nothing
static float amount(int v,float dead){ float x=(float)v/32767,m=fabsf(x); if(m<=dead)return 0; m=(m-dead)/(1-dead); if(m>1)m=1; return x<0?-m:m; }
static void look(void){ SDL_UpdateGamepads();
    for(int i=0;i<NPAD;i++){ struct pd*p=&P[i]; if(!p->g)continue; int used=0;
        for(int k=0;k<NAX;k++){ int tr=k>=SDL_GAMEPAD_AXIS_LEFT_TRIGGER; float v=amount(SDL_GetGamepadAxis(p->g,k),tr?.04f:.08f); if(fabsf(v)<.15f)p->free_a[k]=1; if(!p->free_a[k])v=0; p->a[k]=v; if(fabsf(v)>.5f)used=1; }
        for(int k=0;k<NBT;k++){ u8 v=SDL_GetGamepadButton(p->g,k); if(!v)p->free_b[k]=1; if(!p->free_b[k])v=0; p->b[k]=v; if(v)used=1; }
        if(used&&!p->busy){ lead=i; if(!p->joined)p->joined=++njoined; } p->busy=(u8)used; }
    if(lead<0)for(int i=0;i<NPAD;i++)if(P[i].g){ lead=i; break; } }
static struct pd*player(int k,int two){ if(!two)return lead<0?0:&P[lead]; struct pd*a=0,*b=0; for(int i=0;i<NPAD;i++)if(P[i].g){ struct pd*p=&P[i]; u32 q=p->joined-1; if(!a||q<a->joined-1){ b=a; a=p; } else if(!b||q<b->joined-1)b=p; } return k?b:a; }
#define B(b_) p->b[SDL_GAMEPAD_BUTTON_##b_]
#define A(a_) p->a[SDL_GAMEPAD_AXIS_##a_]

// ---- in a race
static u32 table; static int who=-1,second,two; static struct { u32 at; u8 key[2*0x1c]; } old[2];      // assignments of left and right as they were
void pad_in(void){ u32 ret=r32(c.r[4])-BIAS; table=pad_table?pad_table+BIAS:c.r[0]; two=ret==pad_race[0]||second; who=ret==pad_race[0]?0:ret==pad_race[1]?second:-1; second=ret==pad_race[0]; // two players: called twice
    for(int i=0;i<2;i++)if(old[i].at==table){ memcpy(M+table+LEFT,old[i].key,sizeof old[i].key); old[i].at=0; } if(who>=0)race_at=now_ns(); }
void pad_out(void){ if(who<0)return; look(); struct pd*p=player(who,two); if(!p)return; u32 o=table+OUT;
    float s=A(LEFTX),gas=A(RIGHT_TRIGGER),brake=A(LEFT_TRIGGER); if(B(SOUTH))gas=1; if(B(EAST))brake=1; if(who==1&&s==0)s=B(DPAD_RIGHT)-B(DPAD_LEFT);
    if(gas>0)w32(o,(u32)((int)lrint(gas*FULL)*((s32)r32(table+DIR)<0?-1:1))); if(brake>0)w32(o+4,(u32)((int)lrint(brake*FULL)*((s32)r32(table+0x1c+DIR)<0?-1:1)));
    if(B(RIGHT_SHOULDER))w32(o+16,(u32)(FULL*((s32)r32(table+4*0x1c+DIR)<0?-1:1))); if(B(LEFT_SHOULDER))w32(o+20,(u32)(FULL*((s32)r32(table+5*0x1c+DIR)<0?-1:1)));
    if(!r32(o+8)&&!r32(o+12)){ // no key steers: the car is to take the stick's amount, as from an analog stick, until the routine runs again
        old[who].at=table; memcpy(old[who].key,M+table+LEFT,sizeof old[who].key); w32(table+LEFT+KIND,0); w32(table+RIGHT+KIND,0); u32 v=(u32)(int)lrint(s*FULL); w32(o+8,v); w32(o+12,v); }
    if(verbose){ static u64 t[2]; if(now_ns()>t[who]){ t[who]=now_ns()+250000000; LOG("player %d: gas %d brake %d steering %d\n",who+1,(int)r32(o),(int)r32(o+4),(int)r32(o+8)); } } }

// ---- keys
static void virtual_state(void);
// The view button: F1 to F4 are the views, the next one after the game's present one is asked for. Its key stays down until the game has
// taken it (Screamer takes none while the camera still moves); a view it does not give within view_wait ms is passed over.
static void view_button(int press){ static int want=-1,tries,again; static u64 since; u64 t=now_ns();
    if(want<0){ if(!press&&!again)return; again=0; int v=view_now(); want=3; while(want>0&&view_ids[want]!=v)want--; tries=0; }
    else { again|=press; if(view_now()==view_ids[want]?t-since<60000000:t-since<view_wait*1000000ull)return; key_code(59+want,0); int got=view_now()==view_ids[want]; LOG("view F%d %s\n",want+1,got?"taken":"not given"); if(got||++tries==3||!racing()){ want=-1; return; } }
    want=(want+1)&3; since=t; key_code(59+want,1); }
void pad_tick(void){
    static u8 was[PAD_KEYS+1]; virtual_state(); find(); look(); struct pd*p=player(0,0); int r=racing(); u8 on[PAD_KEYS]={0}; int y=0;
    if(p){ float lx=r?0:A(LEFTX),ly=r?0:A(LEFTY); on[0]=B(DPAD_LEFT)||lx<-.45f; on[1]=B(DPAD_RIGHT)||lx>.45f; on[2]=B(DPAD_UP)||ly<-.45f; on[3]=B(DPAD_DOWN)||ly>.45f;
        on[4]=!r&&B(SOUTH); on[5]=!r&&B(EAST); on[6]=B(WEST); on[7]=B(START); y=B(NORTH)||B(RIGHT_STICK); }
    for(int i=0;i<PAD_KEYS;i++)if(on[i]!=was[i]){ was[i]=on[i]; if(pad_keys[i])key_code(pad_keys[i],on[i]); }
    view_button(y&&!was[PAD_KEYS]); was[PAD_KEYS]=(u8)y; }

// ---- tests: script command `pad CONTROL VALUE` (-1..1; lx ly lt rt a b x y lb rb start left right up down, 2lx.. for the second) works a made-up controller
static SDL_Joystick*vj[2]; static float va[2][SDL_GAMEPAD_AXIS_COUNT]; static u8 vb[2][SDL_GAMEPAD_BUTTON_COUNT];
static void virtual_state(void){ for(int k=0;k<2;k++)if(vj[k]){ for(int i=0;i<SDL_GAMEPAD_AXIS_COUNT;i++)SDL_SetJoystickVirtualAxis(vj[k],i,(s16)(i>=SDL_GAMEPAD_AXIS_LEFT_TRIGGER?va[k][i]*65534-32767:va[k][i]*32767)); for(int i=0;i<SDL_GAMEPAD_BUTTON_COUNT;i++)SDL_SetJoystickVirtualButton(vj[k],i,vb[k][i]); } }
void pad_test(const char*arg){ char n[20]; float v=0; if(sscanf(arg,"%19s %f",n,&v)<1)return; const char*s=n; int k=0; if(*s=='2'){ k=1; s++; }
    if(!vj[k]){ SDL_VirtualJoystickDesc d; SDL_INIT_INTERFACE(&d); d.type=SDL_JOYSTICK_TYPE_GAMEPAD; d.naxes=SDL_GAMEPAD_AXIS_COUNT; d.nbuttons=SDL_GAMEPAD_BUTTON_COUNT; d.name=k?"Test controller 2":"Test controller"; SDL_JoystickID id=SDL_AttachVirtualJoystick(&d); vj[k]=id?SDL_OpenJoystick(id):0; if(!vj[k]){ WARN("no virtual controller: %s\n",SDL_GetError()); return; } }
    static const struct { const char*n; int axis,i; } m[]={{"lx",1,SDL_GAMEPAD_AXIS_LEFTX},{"ly",1,SDL_GAMEPAD_AXIS_LEFTY},{"lt",1,SDL_GAMEPAD_AXIS_LEFT_TRIGGER},{"rt",1,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER},{"a",0,SDL_GAMEPAD_BUTTON_SOUTH},{"b",0,SDL_GAMEPAD_BUTTON_EAST},{"x",0,SDL_GAMEPAD_BUTTON_WEST},{"y",0,SDL_GAMEPAD_BUTTON_NORTH},{"lb",0,SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},{"rb",0,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},{"start",0,SDL_GAMEPAD_BUTTON_START},{"left",0,SDL_GAMEPAD_BUTTON_DPAD_LEFT},{"right",0,SDL_GAMEPAD_BUTTON_DPAD_RIGHT},{"up",0,SDL_GAMEPAD_BUTTON_DPAD_UP},{"down",0,SDL_GAMEPAD_BUTTON_DPAD_DOWN}};
    for(unsigned i=0;i<sizeof m/sizeof*m;i++)if(!strcmp(s,m[i].n)){ if(m[i].axis)va[k][m[i].i]=v; else vb[k][m[i].i]=v>0; } }
