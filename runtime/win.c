// Windows: clock, short sleeps, memory reservation, crash report, keyboard shortcuts
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include "rt.h"
static u64 scale(u64 t){ static u64 f; if(!f){ LARGE_INTEGER q; QueryPerformanceFrequency(&q); f=(u64)q.QuadPart; } return t/f*1000000000ull+t%f*1000000000ull/f; }
u64 qpc_ns(s64 t){ return scale((u64)t); }        // (gpu_d3d.cpp: the display's times)
u64 real_ns(void){ LARGE_INTEGER t; QueryPerformanceCounter(&t); return scale((u64)t.QuadPart); }
// Sleep() is only good to a millisecond or two; the high-resolution timer (Windows 10 1803 and later) does better.
void nap_real(u64 ns){
    static __thread HANDLE t; static __thread int tried; if(!tried){ tried=1; t=CreateWaitableTimerExW(0,0,2/*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/,TIMER_ALL_ACCESS); }
    if(t){ LARGE_INTEGER d; d.QuadPart=-(LONGLONG)(ns/100); if(SetWaitableTimer(t,&d,0,0,0,0)){ WaitForSingleObject(t,INFINITE); return; } }
    if(ns>=1000000)Sleep((DWORD)(ns/1000000)); else SwitchToThread(); }
int win_reserve(void*at,u64 size,u64 commit){ return VirtualAlloc(at,size,MEM_RESERVE,PAGE_NOACCESS)==at&&VirtualAlloc(at,commit,MEM_COMMIT,PAGE_READWRITE)==at; }
char*win_path(const char*in,char out[1024]){ if(!_fullpath(out,in,1024))return 0; for(char*q=out;*q;q++)if(*q=='\\')*q='/'; size_t n=strlen(out); if(n>3&&out[n-1]=='/')out[n-1]=0; return out; }
void win_exe(char out[1024]){ char t[1024]; DWORD k=GetModuleFileNameA(0,t,sizeof t); if(!k||k>=sizeof t||!win_path(t,out))*out=0; }
void win_stack(void){ void*b[40]; int n=CaptureStackBackTrace(0,40,b,0); char*m=(char*)GetModuleHandleA(0); WARN("program at %p, calls (offsets):",(void*)m); for(int i=0;i<n;i++)WARN(" %llx",(unsigned long long)((char*)b[i]-m)); WARN("\n"); }
static int open_page(void*p,size_t n){ return VirtualAlloc(p,n,MEM_COMMIT,PAGE_READWRITE)!=0; }
static LONG WINAPI fault(EXCEPTION_POINTERS*e){ EXCEPTION_RECORD*r=e->ExceptionRecord; if(r->ExceptionCode==EXCEPTION_ACCESS_VIOLATION&&r->NumberParameters>1&&stray(r->ExceptionInformation[1]-(u64)M,open_page))return EXCEPTION_CONTINUE_EXECUTION; char t[160]; snprintf(t,sizeof t,"exception %lx at program offset %llx, guest address %llx",r->ExceptionCode,(unsigned long long)((char*)r->ExceptionAddress-(char*)GetModuleHandleA(0)),
    r->NumberParameters>1?(unsigned long long)(r->ExceptionInformation[1]-(u64)M):0ull); crash(t); }
static DWORD WINAPI watchdog(void*s){ Sleep((DWORD)(size_t)s*1000); crash("alarm"); }
static void keys_back(void){ win_keys(0); }     // also when the graphics driver ends the game
void win_setup(int alarm_s){ atexit(keys_back); SetUnhandledExceptionFilter(fault); timeBeginPeriod(1); SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_HIGHEST); if(alarm_s)CloseHandle(CreateThread(0,0,watchdog,(void*)(size_t)alarm_s,0,0)); }
// Shift changes gears: five times in a row must not bring up Windows' "Sticky Keys" question. Only while the game has the keyboard.
void win_keys(int game){
    static STICKYKEYS s={sizeof s,0}; static FILTERKEYS f={sizeof f,0,0,0,0,0}; static int off;
    if(game==off)return; if(game){ if(!SystemParametersInfoW(SPI_GETSTICKYKEYS,sizeof s,&s,0)||!SystemParametersInfoW(SPI_GETFILTERKEYS,sizeof f,&f,0))return; }
    STICKYKEYS a=s; FILTERKEYS b=f; if(game){ if(!(a.dwFlags&SKF_STICKYKEYSON))a.dwFlags&=~(DWORD)(SKF_HOTKEYACTIVE|SKF_CONFIRMHOTKEY); if(!(b.dwFlags&FKF_FILTERKEYSON))b.dwFlags&=~(DWORD)(FKF_HOTKEYACTIVE|FKF_CONFIRMHOTKEY); }
    SystemParametersInfoW(SPI_SETSTICKYKEYS,sizeof a,&a,0); SystemParametersInfoW(SPI_SETFILTERKEYS,sizeof b,&b,0); off=game; }
// the converted game (GAME_LIB); names are UTF-8, as the program's manifest says
void*win_lib(const char*file){ char p[1200]; snprintf(p,sizeof p,"%s",file); for(char*q=p;*q;q++) if(*q=='/')*q='\\'; return LoadLibraryExA(p,0,LOAD_WITH_ALTERED_SEARCH_PATH); }
void*win_find(void*lib,const char*name){ return (void*)GetProcAddress((HMODULE)lib,name); }
const char*win_error(void){ static char t[40]; snprintf(t,sizeof t,"error %lu",GetLastError()); return t; }
#endif
