// Dust, smoke, fire, sparks and splashes.
#pragma once
#include "app.h"

// Dust and sparks where wreckage scrapes the ground, spray where it hits the water, and a fuel fire
// with smoke once an airliner has broken up on land.
enum { FX_DUST, FX_SPLASH, FX_SMOKE, FX_FIRE, FX_SPARK, FX_STEAM };

extern float fireT[MAX_PLANES];
extern float sndScrape;   // sound: airframes dragging along the ground this frame (gain at the listener)
void fx_emit(int kind, V3 p, V3 v, float life, float size);
V3 frand3(float s);
void fx_clear(void);
// Returns a bit per aircraft that blew up this frame (sim/blast.c: a hit at over 120 kt).
unsigned emit_crash_fx(World *w, float dt);
void update_fx(float dt);
void draw_fx(Camera3D cam, int glow);
