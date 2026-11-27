// The town region.
#include "maps/roads.h"
#include "maps/build.h"
#include "maps/region_def.h"
#include "maps/poles.h"
#include "maps/blocks.h"

static const Rect TOWN_ROADS[] = {
    {-7, 7, -260, 260},          // the town's cross road
};
static const Rect DEF_STREETS[] = {
    {-112, 112, 44, 52},         // avenue
    {-80, 80, 94, 100},          // upper avenue
    {36, 44, 7, 136}, {76, 84, 7, 94}, {-44, -36, 7, 136}, {-84, -76, 7, 94},   // side streets
    {30, 78, -13, -7},           // service road into the warehouse district
};
// No scenery here: ramp + landing run-out, crash wall, spawn, and the headless test routes.
static const Rect KEEP_CLEAR[] = {
    {30, 225, -12, 12}, {-82, -64, -18, 18}, {-16, 16, -16, 16},
    {-82, 72, -72, -38}, {-82, -14, -72, 8},
};

// Default map: two small towns, mirrored across the cross road, plus the warehouse district.
static void build_default(World *w) {
    const Block east[] = {
        {{9, 36, 15, 44}, 0}, {{44, 76, 15, 44}, 1}, {{84, 112, 15, 44}, 2},
        {{9, 36, 52, 92}, 1}, {{44, 76, 52, 92}, 2}, {{84, 112, 52, 92}, 2},
        {{9, 36, 100, 134}, 2}, {{44, 76, 100, 132}, 2},
    };
    for (int side = -1; side <= 1; side += 2)
        for (int i = 0; i < NELEM(east); i++) {
            Block b = east[i];
            if (side < 0) { float t = b.r.x0; b.r.x0 = -b.r.x1; b.r.x1 = -t; }
            fill_block(w, &b);
        }
    Block ind = {{34, 74, -38, -14}, 3};          // warehouse district (east side only; the west is a test route)
    fill_block(w, &ind);
    // Saplings along the avenue kerbs, in the setback strip in front of the buildings.
    for (int side = -1; side <= 1; side += 2)
        for (float x = 12; x < 110; x += 9) {
            if (fabsf(x - 40) < 6 || fabsf(x - 80) < 6) continue;
            for (int s = 0; s < 2; s++) {
                float tx = side * x, tz = s ? 52.7f : 43.3f;
                Rect r = to_world((Rect){tx, tx, tz, tz});
                int ok = 1;
                for (int i = 0; i < w->nbox && ok; i++) {
                    Rect b = {w->box[i].mn.x, w->box[i].mx.x, w->box[i].mn.z, w->box[i].mx.z};
                    ok = !rect_overlap(&r, &b, 0.5f);
                }
                if (ok) add_tree(w, tx, tz, frange(4.2f, 5.4f), TREE_BROADLEAF);
            }
        }
}

// The town and, south of it, the proving ground: crash-test wall behind the start, a row of concrete
// pillars beside the highway, low barrier blocks on the plaza, and conifers along the cross road.
static void build_town(World *w) {
    add_box(w, v3(-74, -1, -14), v3(-71, 3.0f, 14));
    const float px[6] = {-60, -46, -32, -18, 18, 32};
    for (int i = 0; i < 6; i++) add_box(w, v3(px[i] - 0.6f, -1, 11.0f), v3(px[i] + 0.6f, 4.0f, 12.2f));
    add_box(w, v3(18, -1, -26), v3(30, 0.8f, -24.5f));
    add_box(w, v3(-30, -1, -30), v3(-28.5f, 1.2f, -18));
    build_default(w);
    for (float z = 100; z < 250; z += 12) { try_tree(w, 12, z, frange(6, 10), TREE_CONIFER, 2.0f); try_tree(w, -12, z + 6, frange(6, 10), TREE_CONIFER, 2.0f); }
    for (float z = -80; z > -250; z -= 12) { try_tree(w, 12, z, frange(6, 10), TREE_CONIFER, 2.0f); try_tree(w, -12, z - 6, frange(6, 10), TREE_CONIFER, 2.0f); }
}

// by the side streets
static const ParkedCar TOWN_PARKED[] = {{VEH_HATCH, -5.8f, 26, 1.57079632679f, 1}, {VEH_PICKUP, 5.8f, 30, -1.57079632679f, 2}};

static void town_lamps(World *w) {
    for (int side = -1; side <= 1; side += 2) {
        for (float x = 16.5f; x < 110; x += 18) {                       // avenue, both kerbs
            if (fabsf(x - 40) < 7 || fabsf(x - 80) < 7) continue;
            add_lamp(w, side * x, 43.4f, 0, 1);
            add_lamp(w, side * (x + 9), 52.6f, 0, -1);
        }
        for (float x = 16.5f; x < 78; x += 18)                          // upper avenue
            if (fabsf(x - 40) > 7) add_lamp(w, side * x, 93.4f, 0, 1);
        for (float z = 18; z < 132; z += 20) {                          // side streets
            if (fabsf(z - 48) < 7 || fabsf(z - 97) < 6) continue;
            add_lamp(w, side * 35.4f, z, side * 1.0f, 0);
            if (z < 92) add_lamp(w, side * 75.4f, z + 10, side * 1.0f, 0);
        }
        for (float x = 20; x < 120; x += 30)                            // highway through the start area
            add_lamp(w, side * x, 8.0f, 0, -1);
    }
    for (float x = 36; x < 76; x += 18)                                 // warehouse service road
        add_lamp(w, x, -13.6f, 0, 1);
}

const RegionDef TOWN_DEF = {
    .parked = TOWN_PARKED, .nparked = NELEM(TOWN_PARKED),
    .build = build_town,
    .lamps = town_lamps,
    .roads = {TOWN_ROADS, NELEM(TOWN_ROADS), DEF_STREETS, NELEM(DEF_STREETS), NULL, 0, KEEP_CLEAR, NELEM(KEEP_CLEAR), 0},
    .traffic = {3, 3, {-40, 0, 40}, {0, 48, 97}, {4, 7, 4}, {7, 4, 3}, 0, 0, {{0}}, 0},
    .scenery_limit = 290.0f,
};
