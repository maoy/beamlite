// Frame timing: the profiler counters and the clock animation runs on.
#pragma once
#include "app.h"

extern double prof_acc[2][8];
extern int prof_frames[2];
extern int prof_sel;
extern double prof_sub;
extern long prof_substeps;   // [0] on the ground, [1] airborne
extern const char *PROF_NAMES[8];
extern int clockScripted;       // set for scripted runs: time counts frames
double game_time(void);
int game_fps(void);
