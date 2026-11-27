// Street lamps and traffic-signal posts (see poles.h). Each region's record says where its lamps go.
#include "maps/poles.h"
#include "maps/regions.h"
#include "maps/region_def.h"
#include "sim/traffic.h"

static void stand(World *w, float x, float z, float dx, float dz, float height, int signal) {
    if (w->npole >= MAX_POLES) return;
    w->pole[w->npole++] = (PoleSpot){x, z, dx, dz, world_add_tree(w, x, z, height, TREE_POLE), signal};
}

void add_lamp(World *w, float x, float z, float dx, float dz) {
    x += g_ox; z += g_oz;
    float g = terrain_height(x, z);
    if (road_at(x, z) != 0 || world_point_solid(w, v3(x, g + 1.0f, z)) ||
        world_point_solid(w, v3(x + 0.6f, g + 1.0f, z)) || world_point_solid(w, v3(x - 0.6f, g + 1.0f, z)) ||
        world_point_solid(w, v3(x, g + 1.0f, z + 0.6f)) || world_point_solid(w, v3(x, g + 1.0f, z - 0.6f))) return;
    stand(w, x, z, dx, dz, 6.6f, -1);
}

void world_add_street_poles(World *w) {
    w->npole = 0;
    for (int r = 0; r < NREGIONS; r++) {
        g_ox = REGIONS[r].ox; g_oz = REGIONS[r].oz;
        if (REGIONS[r].def->lamps) REGIONS[r].def->lamps(w);
    }
    g_ox = g_oz = 0.0f;
    for (int i = 0; i < traffic_signal_count() && i < MAX_SIGNALS; i++) {
        V3 head, face, pole; int state;
        traffic_signal(i, &head, &face, &pole, &state);
        stand(w, pole.x, pole.z, 0, 0, 6.0f, i);
    }
    world_build_grid(w);                    // the spots above were judged against the world without poles
}
