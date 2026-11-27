// What each region looks like and is called: one record per map, used by the renderer, the menus and
// the game. (How it is built and driven on is its RegionDef: maps/region_def.h.)
#pragma once
#include "app.h"
#include "gfx/mesh.h"

typedef struct { float x0, x1, z0, z1; } FineRect;

// All positions are in the region's own frame. A NULL function means the region has nothing of that kind.
typedef struct {
    // the map menu
    const char *title, *blurb, *tags[3], *card;      // card: the picture in assets/
    int start;                                       // index into DESTS (maps/spawn.c): where you begin
    // playing
    const char *(*place)(V3 p, int road);            // the HUD's name for where you are
    // scenery
    void (*dressing)(MeshB *m, const World *w);      // everything else baked into the city mesh
    void (*markings)(MeshB *m);                      // road and runway paint
    int (*building)(MeshB *m, const Building *B);    // dresses a building its own way (returns 1 if it did)
    void (*ambient)(int region, Vector3 camPos, float dt);
    int airfield_shops;                              // shops are brick, and the front one is a fire station
    int pines;                                       // umbrella pines stand in for firs
    int nfine; FineRect fine[2];                     // where the ground is meshed finely
} RegionInfo;
extern const RegionInfo REGION_INFO[MAP_COUNT];
