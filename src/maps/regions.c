// The regions of the world and which one is being built.
#include "maps/regions.h"

// ---- the regions (see physics.h). While a region is being built, g_map/g_ox/g_oz say which and where:
// the builders work in its own frame, and add_building and friends put what they make into the world.
const Region REGIONS[NREGIONS] = {
    {MAP_AIRPORT, -2000.0f, 0.0f, -320.0f, 1500.0f, -320.0f, 360.0f, "THE AIRPORT"},
    {MAP_DEFAULT,     0.0f, 0.0f, -300.0f,  300.0f, -300.0f, 300.0f, "THE TOWN"},
    {MAP_NEWYORK,   900.0f, 0.0f, -300.0f,  300.0f, -300.0f, 300.0f, "NEW YORK"},
    {MAP_LGA,      2100.0f, 0.0f, -560.0f,  960.0f, -300.0f, 1100.0f, "LAGUARDIA"},
};
int g_map = MAP_DEFAULT, g_reg = -1;          // the region being built (-1: things between regions)
float g_ox, g_oz;
int g_box0, g_tree0;                           // the first box and tree it added
const Region *region_get(int r) { return &REGIONS[r < 0 || r >= NREGIONS ? REG_TOWN : r]; }
int region_at(float x, float z) {
    for (int r = 0; r < NREGIONS; r++) {
        const Region *R = &REGIONS[r];
        float lx = x - R->ox, lz = z - R->oz;
        if (lx >= R->x0 && lx <= R->x1 && lz >= R->z0 && lz <= R->z1) return r;
    }
    return -1;
}
int region_of_map(int map) { for (int r = 0; r < NREGIONS; r++) if (REGIONS[r].map == map) return r; return REG_TOWN; }

static const char *MAP_NAMES[MAP_COUNT] = {"THE TOWN", "NEW YORK", "THE AIRPORT", "LAGUARDIA"};
const char *map_name(int map) { return MAP_NAMES[map < 0 || map >= MAP_COUNT ? 0 : map]; }
