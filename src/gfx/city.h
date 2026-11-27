// Bakes the static world models and rebuilds them.
#pragma once
#include "app.h"
#include "gfx/glow.h"

extern int cityMap;   // the map build_city is working on
extern Model city, cityGlow, cityPool;
void build_city_meshes(const World *w);
void build_world_meshes(const World *w);
void blank_range(Model *m, VRange r);
Model model_from_range(const Model *src, VRange r);
