// Where vehicles are put: the places you can start or teleport to, the cars parked about the world,
// and the colours they come in. Part of the simulation so the tests can check them.
#pragma once
#include "sim/common.h"

extern const V3 PALETTE[8], TAXI;

// Places to start and to teleport to: a region (or -1 for the world), a spot in its frame, a heading
// (degrees: 0 east, 90 north), in the right-hand lane wherever there is one.
typedef struct { const char *name; int reg; float x, z, hdg; } Dest;
#define NDESTS 11
extern const Dest DESTS[NDESTS];
V3 dest_pos(int d);
// Build a fresh vehicle at destination d, in place of *c.
void world_place_car(Car *c, int type, int d, V3 paint);
// Park each region's cars (RegionDef.parked) in the slots after the player's, which is cars[0].
void world_park_cars(World *w);
