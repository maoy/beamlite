// The New York region.
#include "maps/roads.h"
#include "maps/build.h"
#include "maps/region_def.h"
#include "maps/poles.h"
#include "maps/blocks.h"

static const Rect NY_STREETS[] = {                               // (keep in step with NY_AV / NY_ST in maps/layout.h)
    {-8, 8, CITY_Z0, NY_GRID_Z},                                 // 7th Avenue, full width
    {48, 60, CITY_Z0, NY_GRID_Z}, {-60, -48, CITY_Z0, NY_GRID_Z},    // 6th and 8th Avenues
    {-NY_GRID_X, NY_GRID_X, 44, 50}, {-NY_GRID_X, NY_GRID_X, 72, 78},        // cross streets
    {-NY_GRID_X, NY_GRID_X, 100, 106}, {-NY_GRID_X, NY_GRID_X, 124, 132},
    {30, 78, -13, -7},                                           // service road into the warehouse district
    {104, 116, CITY_Z0, NY_GRID_Z}, {-116, -104, CITY_Z0, NY_GRID_Z},        // the avenues beyond the core
    {158, 170, CITY_Z0, NY_GRID_Z}, {-170, -158, CITY_Z0, NY_GRID_Z},
    {212, 224, CITY_Z0, NY_GRID_Z}, {-224, -212, CITY_Z0, NY_GRID_Z},
    {266, 278, CITY_Z0, NY_GRID_Z}, {-278, -266, CITY_Z0, NY_GRID_Z},
    {-NY_GRID_X, NY_GRID_X, 156, 162}, {-NY_GRID_X, NY_GRID_X, 186, 192},    // and the streets uptown
    {-NY_GRID_X, NY_GRID_X, 216, 222}, {-NY_GRID_X, NY_GRID_X, 246, 252}, {-NY_GRID_X, NY_GRID_X, 276, 282},
};

// New York map: Times Square landmarks, Midtown blocks, then the warehouse district.
static void build_newyork(World *w) {
    // Landmarks first, so the blocks pack around them: the screen-clad wedge tower in the south gore
    // of the bowtie (between Broadway and 7th Avenue), and the red grandstand steps on the Broadway
    // plaza north of the crossing.
    add_building(w, (Rect){-18.0f, -9.6f, 24.0f, 38.0f}, BLD_WEDGE, 112.0f, 2);
    float sx = broadway_x(92.0f);
    add_building(w, (Rect){sx - 3.2f, sx + 3.2f, 86.0f, 97.0f}, BLD_STEPS, 3.4f, 3);
    // Midtown blocks between the avenues and cross streets.
    const float xs[4][2] = {{-CITY_X + 1, -60}, {-48, -8}, {8, 48}, {60, CITY_X - 1}};
    const float zs[4][2] = {{14, 44}, {50, 72}, {78, 100}, {106, 124}};
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            Block b = {{xs[i][0], xs[i][1], zs[j][0], zs[j][1]}, 4};
            fill_block(w, &b);
        }
    Block ind = {{34, 74, -38, -14}, 3};
    fill_block(w, &ind);
    // The rest of the city: the same grid out to the edge of the map, so every street ends in buildings.
    const float cx[10][2] = {{-266, -224}, {-212, -170}, {-158, -116}, {-CITY_X + 1, -60}, {-48, -8}, {8, 48}, {60, CITY_X - 1}, {116, 158}, {170, 212}, {224, 266}};
    const float cz[9][2] = {{14, 44}, {50, 72}, {78, 100}, {106, 124}, {132, 156}, {162, 186}, {192, 216}, {222, 246}, {252, 276}};
    for (int i = 0; i < 10; i++)
        for (int j = 0; j < 9; j++) {
            if (i >= 3 && i <= 6 && j < 4) continue;                       // the Midtown core, done above
            Block b = {{cx[i][0], cx[i][1], cz[j][0], cz[j][1]}, 5};
            fill_block(w, &b);
        }
    for (int j = 0; j < 9; j++) {                                          // a wall of buildings along the east and west edges
        Block e = {{NY_GRID_X + 1, NY_EDGE, cz[j][0], cz[j][1]}, 5}, wv = {{-NY_EDGE, -NY_GRID_X - 1, cz[j][0], cz[j][1]}, 5};
        fill_block(w, &e); fill_block(w, &wv);
    }
    Block top = {{-NY_EDGE, NY_EDGE, NY_GRID_Z + 1, NY_EDGE}, 5};          // and across the top, closing the avenues
    fill_block(w, &top);
}

// The city is built on the flat.
static float newyork_grade(float lx, float lz) { return 1.0f - smooth01(-45.0f, -12.0f, lz) * smooth01(360.0f, 320.0f, fabsf(lx)) * smooth01(380.0f, 330.0f, lz); }
static int newyork_built_up(float x, float z) { (void)x; return z > CITY_Z0 - 2; }

// cabs on 7th Avenue
static const ParkedCar NEWYORK_PARKED[] = {{VEH_HATCH, -6.8f, 24, -1.57079632679f, PARK_TAXI}, {VEH_HATCH, 6.8f, 58, 1.57079632679f, PARK_TAXI}, {VEH_PICKUP, -6.8f, 114, -1.57079632679f, 1}};

// Lamps along every avenue and cross-street kerb.
static void newyork_lamps(World *w) {
    for (int i = 0; i < NY_NAV; i++) {
        float x0 = NY_AV[i][0] - NY_AV[i][1], x1 = NY_AV[i][0] + NY_AV[i][1];
        for (float z = 16; z < NY_GRID_Z - 4; z += 24) {
            add_lamp(w, x0 - 0.7f, z, 1, 0);
            add_lamp(w, x1 + 0.7f, z + 12, -1, 0);
        }
    }
    for (int j = 0; j < NY_NST; j++)
        for (float x = -NY_GRID_X + 4; x < NY_GRID_X - 4; x += 26) {
            add_lamp(w, x, NY_ST[j][0] - 0.7f, 0, 1);
            add_lamp(w, x + 13, NY_ST[j][1] + 0.7f, 0, -1);
        }
}

const RegionDef NEWYORK_DEF = {
    .parked = NEWYORK_PARKED, .nparked = NELEM(NEWYORK_PARKED),
    .build = build_newyork,
    .lamps = newyork_lamps,
    .roads = {NULL, 0, NY_STREETS, NELEM(NY_STREETS), NULL, 0, NULL, 0, 1},
    .traffic = {3, 5, {-54, 0, 54}, {0, 47, 75, 103, 128}, {6, 8, 6}, {7, 3, 3, 3, 4}, 1u << 2, 0, {{0}}, 0},
    .grade = newyork_grade,
    .built_up = newyork_built_up,
    .scenery_limit = 290.0f,
    .cab_share = 0.6f,
};
