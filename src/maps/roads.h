// Which ground is road, pavement or apron.
#pragma once
#include "sim/common.h"
#include "maps/region_def.h"

// The roads of the world: the highway, and each region's own (in its record, maps/region_def.h).

extern const Rect HIGHWAY;
int on_broadway(float x, float z, float m);
int in_rect(const Rect *r, float x, float z, float m);
int rect_overlap(const Rect *a, const Rect *b, float m);
