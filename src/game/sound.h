// Decides each frame what the synthesiser should be playing.
#pragma once
#include "app.h"

// Hit another car and you are expected to stay put. Drive off and it is a hit-and-run: every patrol
// car in traffic comes after you with its siren on (sim/traffic.c does the driving). It ends when they
// box you in at a standstill, or when you get far enough away for long enough.
enum { LAW_CLEAR, LAW_AT_SCENE, LAW_WANTED };

extern int soundOff;
void sound_frame(World *w, Camera3D cam, int flying, const Airframe *ap, int inside, int paused, int slowmo, float simdt, float dt);
