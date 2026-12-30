// What differs between macOS, Windows and Linux. Windows-only code is in win.c, gpu_d3d.cpp and win/; Linux-only code in gpu_gl.c and linux/.
// Global names here must not be those of system functions (poll!): on Linux ours would take their place in SDL as well.
#pragma once
#include <stdint.h>
#include <setjmp.h>
#ifdef __cplusplus
extern "C" {
#endif
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define mkdir(p,m) _mkdir(p)
#define ftruncate(f,n) _chsize_s(f,n)
// longjmp in MinGW unwinds the stack frame by frame; the compiler's own pair just goes there. (The function that jumps must not be
// the one that set the mark, so it is never inlined.)
typedef void*jb_t[5];
#define SETJMP(b) __builtin_setjmp(b)
#define LONGJMP(b) __builtin_longjmp(b,1)
uint64_t real_ns(void); void nap_real(uint64_t ns);
int win_reserve(void*at,uint64_t size,uint64_t commit);
void win_setup(int alarm_s); void win_keys(int game); void win_stack(void);
void*win_lib(const char*file); void*win_find(void*lib,const char*name); const char*win_error(void);
void win_exe(char out[1024]); char*win_path(const char*in,char out[1024]);      // the whole path, with / between its parts
#else
#include <time.h>
#ifdef __APPLE__
#include <mach/mach_time.h>
#endif
#ifndef O_BINARY
#define O_BINARY 0
#endif
typedef jmp_buf jb_t;
#define SETJMP(b) _setjmp(b)
#define LONGJMP(b) longjmp(b,1)
#ifdef __APPLE__
static inline uint64_t real_ns(void){ return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }
static inline void nap_real(uint64_t ns){ mach_wait_until(mach_absolute_time()+ns*24/1000); }     // Apple silicon counts in 24 MHz
#else
static inline uint64_t real_ns(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (uint64_t)t.tv_sec*1000000000ull+(uint64_t)t.tv_nsec; }
static inline void nap_real(uint64_t ns){ struct timespec t={(time_t)(ns/1000000000ull),(long)(ns%1000000000ull)}; nanosleep(&t,0); }
#endif
#endif
#ifdef __cplusplus
}
#endif
