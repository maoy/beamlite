// The customize menu (F3): parts, tuning, paint, saved setups and a few debug actions for the car
// you are driving, the airliner or the helicopter. Each vehicle keeps its own setup. Cars get a tuned
// copy of their definition (rebuilt in place when a change needs it); the aircraft get multipliers
// and colours (sim/world.h Airframe).
#pragma once
#include "app.h"
struct Game;

extern int customOpen;
void customize_frame(struct Game *g);   // every frame: F3, the menu's queued actions, and keeping the vehicles in step with their setups
void customize_draw(void);              // the panel (its mouse handling happens here too)
int customize_wants_mouse(void);        // the pointer is over the panel: the camera leaves the mouse alone
