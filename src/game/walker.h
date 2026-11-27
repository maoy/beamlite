// Walking about on foot.
#pragma once
#include "app.h"

V3 me_fwd(void);
int me_blocked(const World *w, float x, float z, float y);
void me_place(const World *w, V3 p, float hdg);
void me_update(World *w, float dt, float turn, float walk, int run, int jump);
