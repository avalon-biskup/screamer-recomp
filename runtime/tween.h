// Frames between the game's own steps (tween.c)
#pragma once
#include "rt.h"
#define CAM 28                      // the engine's camera record: 3 angles, position, Q14 rotation, its transpose
void tw_tick(u32 ticks);                 // a step starts now (the game's wait for its timer is over)
void tw_camera(int k,u32 cam);      // view k of this step is drawn with the camera record at this address
void tw_objects(u32 list);          // the step's moving things: a list of pointers, 0 or -1 ends it
void tw_point(u32 p);              // a position (x y z) kept outside the object list; after tw_objects
extern void (*tw_save)(void),(*tw_restore)(void);      // the game's own state to keep, besides memory
int  tw_ready(void);                // the step just drawn follows on the one before: frames in between make sense
void tw_forget(void);               // no step (menu, cut): start afresh
extern int wait_ticks;                          // ticks of 1/100 s a step takes (Rally: set by the game module)
extern int tw_log; extern int tw_extra;                // an extra frame is being drawn: nothing may be recorded or heard
// Draws and shows frames until the next step is due. draw() draws the whole picture with cameras and objects as placed in
// guest memory; memory and registers are put back afterwards. present() shows it.
void tw_run(void (*draw)(void),void (*present)(void));
void tw_place(float t);             // put cameras and objects at time t (0 = the step before, 1 = this step)
void tw_stats(void);                // evenness and cost of the frames since the last call (tests)
void mem_save(void); void mem_restore(void);
