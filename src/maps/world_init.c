// Builds the whole world, region by region.
#include "sim/common.h"
#include "maps/regions.h"
#include "maps/region_def.h"
#include "sim/terrain.h"
#include "sim/airliner.h"
#include "sim/heli.h"
#include "sim/ducks.h"
#include "maps/build.h"

// While building: is this part of the current region kept clear of the forest?
static int built_up(float x, float z) { return REGIONS[g_reg].def->built_up && REGIONS[g_reg].def->built_up(x, z); }

static void begin_region(World *w, int r) {
    g_reg = r; g_map = REGIONS[r].map; g_ox = REGIONS[r].ox; g_oz = REGIONS[r].oz;
    g_box0 = w->nbox; g_tree0 = w->ntree;
    rng_state = 20240611u + 977u * (unsigned)g_map;      // each region comes out the same whatever is built around it
}
static void end_region(void) { g_reg = -1; g_ox = g_oz = 0.0f; }

void world_init(World *w, int map) {
    (void)map;
    // The world is always the same: build it once, then hand out copies of it as built.
    static World *pristine;
    g_nmound = 0;
    if (pristine) { memcpy(w, pristine, sizeof *w); return; }
    memset(w, 0, sizeof *w);
    w->flyable = w->heli = -1;
    w->map = MAP_DEFAULT;
    for (int k = 0; k < NREGIONS; k++) {
        begin_region(w, REGION_ORDER[k]);
        REGIONS[g_reg].def->build(w);
        // Forest on the hills, thicker further out; a few loners on the flat.
        for (int i = 0; i < 2600 && w->ntree < g_tree0 + 1000; i++) {
            float r = frange(95, 290), a = frange(0, 6.2831853f);
            float x = r * cosf(a), z = r * sinf(a);
            if (built_up(x, z)) continue;
            if (frnd() > smooth01(90, 200, r) + 0.15f) continue;
            int conifer = frnd() < 0.35f + 0.5f * smooth01(110, 220, r);
            try_tree(w, x, z, conifer ? frange(8, 15) : frange(6, 10), conifer ? TREE_CONIFER : TREE_BROADLEAF, 3.2f);
        }
        for (int i = 0; i < 120; i++) {
            float x = frange(-88, 88), z = frange(-88, 88);
            if (x * x + z * z > 88 * 88 || built_up(x, z)) continue;
            try_tree(w, x, z, frange(5, 9), frnd() < 0.7f ? TREE_BROADLEAF : TREE_CONIFER, 6.0f);
        }
        end_region();
    }
    // Roadside trees along the highway, out in the country (not through the proving ground).
    rng_state = 777u;
    for (float x = HWY_X0 + 20; x < HWY_X1 - 20; x += 11) {
        if (x > -86 && x < 66) continue;
        try_tree(w, x, 14.5f + frange(-1, 1), frange(6, 9), TREE_BROADLEAF, 2.0f);
        try_tree(w, x + 5, -14.5f + frange(-1, 1), frange(6, 9), TREE_BROADLEAF, 2.0f);
    }

    world_build_grid(w);
    w->ncars = 0;
    for (int i = 0; i < w->nplanes; i++) {             // soft-body airframes, settled onto their gear
        const Plane *P = &w->planes[i];
        if (P->kind == AC_HELI) heli_build(&w->air[i], v3(P->x, terrain_height(P->x, P->z), P->z), v3(P->dx, 0, P->dz), P->seed);
        else airframe_build(&w->air[i], v3(P->x, terrain_height(P->x, P->z), P->z), v3(P->dx, 0, P->dz), P->seed);
        airframe_settle(w, &w->air[i]);
    }
    place_ducks(w);
    pristine = malloc(sizeof *w);
    if (pristine) memcpy(pristine, w, sizeof *w);
}
