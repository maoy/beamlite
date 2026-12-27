// The BEAMLITE_* environment switches: scripted runs for profiling, screenshots and checks. A normal
// launch sets none of them and every hook here does nothing.
#pragma once
#include "game/game.h"

typedef struct {
    const char *prof;           // BEAMLITE_PROF=<seconds>: a scripted run (no menu, fixed time step, a report at the end)
    int drive, fly, heli, crash;    // which scripted driver is in charge
    int noHud;                  // BEAMLITE_NOHUD: clean frames
    int wanted;                 // BEAMLITE_WANTED: start wanted by the police
    const char *menuShot;       // BEAMLITE_FE_SHOT=<prefix>: save the title card and the map menu, then quit
    int menuSel;                // BEAMLITE_FE_SEL=<map>: the menu's selection (-1: not set)
    int menuDucks;              // BEAMLITE_FE_DUCKS: the duck box ticked
} Hooks;
extern Hooks hooks;

void hooks_init(void);                  // read the switches; call before the window opens
unsigned hooks_window_flags(void);      // vsync is off in scripted runs
void hooks_start(Game *g);              // set up the scripted scene once the world is loaded
int hooks_frame_begin(void);            // 0 when a scripted run is over
void prof_mark(int phase);              // charge the time since the last mark to a profiler phase
void hooks_keys(void);                  // press this frame's scripted keys
void hooks_siren(Car *pc);
void hooks_fkey(int *pressed);
void hooks_car_controls(Controls *ctl);
void hooks_heli_controls(Airframe *A);
void hooks_plane_controls(Airframe *A);
void hooks_walk(float *turn, float *walk);
void hooks_camera(Game *g);
void hooks_after_post(void);
void hooks_frame_end(const Game *g);    // state lines and screenshots
void hooks_report(Game *g);             // the printout at the end of a scripted run
void hooks_casualty(struct Game *g);
