// Ground height, the coast, and the rubble piles of collapsed buildings.
#pragma once
#include "sim/common.h"

// ---- rubble mounds: a collapsed building leaves a pile that is part of the ground (wheels drive up it,
// nodes rest on it). k rises 0..1 through the collapse.
typedef struct { float x0, x1, z0, z1, ramp, H, k, ph; } Mound;

extern Mound g_mound[MAX_BLD];
extern int g_moundOf[MAX_BLD];   // the building each mound belongs to
extern int g_nmound;
void make_mound(const Building *B, Mound *m);
float terrain_base(float x, float z);
