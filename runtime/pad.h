// Game controllers (pad.c)
#pragma once
void pad_tick(void);                // every few milliseconds
void pad_map(const char*s);          // which button does what: "accelerate=rt,brake=lt,..."
void pad_only(const char*id);        // this controller alone is used (pad_id.h)
int  pad_list(void);                 // --pads: tells the launchers which ones are connected
void pad_test(const char*arg);      // tests: a made-up controller
int  pad_count(void);
void key_code(int scancode,int down); // video.c
