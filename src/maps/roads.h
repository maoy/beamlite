// Which ground is road, pavement or apron.
#pragma once
#include "sim/common.h"

//
// Both maps share the proving ground: highway along x, cross road along z, launch ramp, crash wall,
// pillars, plaza barriers, a warehouse district south of the highway, and forest on the hills. The
// headless test routes stay open on both.
//
//  Default:  two small towns north of the highway, either side of the cross road (dirt washboard),
//            with an avenue and side streets.
//  New York: Midtown. Avenues along z (7th in the middle, 6th and 8th either side), cross streets
//            along x, and Broadway on a diagonal through the "bowtie" where it crosses 7th Avenue.
//            Tall towers fill the blocks; the facades around the bowtie carry LED billboards (drawn
//            by the renderer). The washboard moves south of the highway.

typedef struct { float x0, x1, z0, z1; } Rect;
typedef struct { Rect r; int type; } Area;
#define NELEM(a) ((int)(sizeof(a) / sizeof((a)[0])))
// Each map's own roads: 1 highway-class, 2 streets, areas by type; keep-clear zones; Broadway.
typedef struct { const Rect *roads; int nroads; const Rect *streets; int nstreets; const Area *areas; int nareas; const Rect *keep; int nkeep; int broadway; } MapRoads;

extern const Rect HIGHWAY;
extern const MapRoads MAPROADS[MAP_COUNT];
int on_broadway(float x, float z, float m);
int in_airport(float x, float z);
int in_city(float x, float z);
int in_rect(const Rect *r, float x, float z, float m);
int rect_overlap(const Rect *a, const Rect *b, float m);
