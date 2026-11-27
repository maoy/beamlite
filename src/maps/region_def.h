// What makes a region what it is, to the simulation: each maps/<region>.c defines one of these.
// (How it looks and what it is called on screen is its record in game/region_info.c.)
#pragma once
#include "sim/common.h"
#include "sim/traffic_grid.h"

typedef struct { float x0, x1, z0, z1; } Rect;
typedef struct { Rect r; int type; } Area;
#define NELEM(a) ((int)(sizeof(a) / sizeof((a)[0])))
// A region's own roads: 1 highway-class, 2 streets, areas by type; keep-clear zones; Broadway.
typedef struct { const Rect *roads; int nroads; const Rect *streets; int nstreets; const Area *areas; int nareas; const Rect *keep; int nkeep; int broadway; } MapRoads;

// A car parked in a region. paint is an index into PALETTE (maps/spawn.h), or one of these.
enum { PARK_TAXI = -1, PARK_FACTORY = -2 };
typedef struct { int type; float x, z, yaw; int paint; } ParkedCar;

// All coordinates are the region's own.
struct RegionDef {
    void (*build)(World *w);                    // put its buildings, trees and aircraft into the world
    void (*lamps)(World *w);                    // street lamps (add_lamp, maps/poles.h)
    MapRoads roads;
    TrafficGrid traffic;                        // where the AI drives
    float (*grade)(float lx, float lz);         // multiplies the rolling of the hills near it: 0 graded flat (NULL: no grading)
    int (*built_up)(float lx, float lz);        // no forest here (NULL: forest anywhere off the roads)
    float scenery_limit;                        // nothing is scattered further than this from the origin (0: no limit)
    int airfield;                               // some of its ducks float in the water beside it
    float cab_share;                            // fraction of its traffic painted as yellow cabs
    const ParkedCar *parked; int nparked;
};
extern const RegionDef TOWN_DEF, NEWYORK_DEF, AIRPORT_DEF, LGA_DEF;
