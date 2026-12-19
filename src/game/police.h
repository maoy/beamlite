// The law: hit-and-run, pursuit and arrest.
#pragma once
#include "app.h"

extern int lawState;
extern float lawT, lawHeld, lawLost, lawPrevSpeed, lawGrace;
void law_reset(World *w);
void law_frame(World *w, float dt, int flying);
void law_crime(const char *what);     // the player did something the police care about (like hitting a car), here and now
