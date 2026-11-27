// Frame timing: the profiler counters and the clock animation runs on.
#include "core/clock.h"

// Optional profiler: BEAMLITE_PROF=<seconds> prints a per-phase breakdown and exits
double prof_acc[2][8]; int prof_frames[2]; int prof_sel; double prof_sub; long prof_substeps;   // [0] on the ground, [1] airborne
const char *PROF_NAMES[8] = {"input+traffic", "physics", "camera+fx", "shadow pass", "scene draw (CPU)", "GPU wait (scene)", "present+HUD (CPU)", "swap/vsync wait"};

// The clock animation runs on. Scripted runs (BEAMLITE_PROF) count frames at 120 Hz instead of reading the
// wall clock, so a run draws the same pictures every time.
double game_time(void) { return getenv("BEAMLITE_PROF") ? (prof_frames[0] + prof_frames[1]) / 120.0 : GetTime(); }
int game_fps(void) { return getenv("BEAMLITE_PROF") ? 120 : GetFPS(); }
