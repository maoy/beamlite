// Array sizes, the collision grid and the simulation rate.
#pragma once

#define MAX_NODES 320
#define MAX_BEAMS 2048
#define MAX_TRIS 640
#define MAX_PANELS 12
#define MAX_CARS 24
#define MAX_BOXES 2400
#define MAX_BLD 1800
#define MAX_TREES 7000
// Collision grid over the whole world strip (x WORLD_X0..WORLD_X1, z WORLD_Z0..WORLD_Z1).
#define WORLD_X0 -2400.0f
#define WORLD_X1 3200.0f
#define WORLD_Z0 -420.0f
#define WORLD_Z1 1200.0f
#define GRID_CELL 6.0f
#define GRID_NX 934
#define GRID_NZ 270
#define MAX_GRID_ITEMS 200000

#define SIM_HZ 1200.0f          // physics substep rate
#define CAR_SPAWN_H 0.56f       // floor height above ground when the pickup is dropped in (tests)
#define MAX_WHEELS 6
#define NR_MAX 24               // body rings per vehicle (at most)
