// Game controllers (pad.c)
#pragma once
void pad_tick(void);                // every few milliseconds
void pad_test(const char*arg);      // tests: a made-up controller
int  pad_count(void);
void key_code(int scancode,int down); // video.c
