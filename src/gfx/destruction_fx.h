// Debris, holes punched in walls, and buildings collapsing.
#pragma once
#include "app.h"

void debris_spawn(V3 p, V3 v, float size, Color col);
void update_debris(const World *w, float dt);
void draw_debris(Vector3 eye);
void draw_breaches(const World *w);
void destruction_reset(void);
void update_destruction(World *w, float dt);
void draw_collapses(const World *w, float time);
