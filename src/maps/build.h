// Shared helpers for placing boxes, trees, buildings and aircraft.
#pragma once
#include "sim/common.h"
#include "maps/roads.h"

extern unsigned rng_state;
float frnd(void);
float frange(float a, float b);
Rect to_world(Rect r);
int add_box(World *w, V3 mn, V3 mx);
int area_free(const World *w, Rect r, float margin);
int add_tree(World *w, float x, float z, float h, int kind);
void try_tree(World *w, float x, float z, float h, int kind, float spacing);
void add_building(World *w, Rect r, int kind, float height, int front);
void add_plane(World *w, float x, float z, float dx, float dz);
