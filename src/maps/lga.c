// The LaGuardia region.
#include "maps/roads.h"
#include "maps/build.h"
#include "maps/region_def.h"
#include "maps/poles.h"
#include "maps/blocks.h"

// LaGuardia: the access roads up from the parkway, the frontage road along the terminals (and on to the
// Marine Air Terminal), and a few streets of Queens south of the parkway.
static const Rect LG_STREETS[] = {
    {-214, -200, 7, LG_FRONT_Z1}, {480, 494, 7, LG_FRONT_Z1},           // access roads
    {-470, 494, LG_FRONT_Z0, LG_FRONT_Z1},                              // frontage road
    {-477, -463, LG_FRONT_Z1, 210},                                     // up to the Marine Air Terminal
    {-420, 420, -60, -52}, {-7, 7, -150, -7}, {-214, -200, -150, -7}, {480, 494, -150, -7},   // Queens
};
static const Area LG_AREAS[] = {
    {{LG_R1_X0, LG_R1_X1, LG_R1_Z0, LG_R1_Z1}, 4},                       // runway 13/31
    {{LG_R2_X0, LG_R2_X1, LG_R2_Z0, LG_R2_Z1}, 4},                       // runway 4/22
    {{LG_TWA_X0, LG_TWA_X1, LG_TWA_Z0, LG_TWA_Z1}, 4},                   // taxiway A
    {{LG_TWB_X0, LG_TWB_X1, LG_TWB_Z0, LG_TWA_Z0}, 4},                   // taxiway B
    {{-372, -360, LG_TWA_Z1, LG_R1_Z0}, 4}, {{-6, 6, LG_TWA_Z1, LG_R1_Z0}, 4}, {{324, 336, LG_TWA_Z1, LG_R1_Z0}, 4},   // connectors
    {{LG_TWB_X1, LG_R2_X0, 124, 136}, 4}, {{LG_TWB_X1, LG_R2_X0, 300, 312}, 4},
    {{LG_APRON_X0, LG_APRON_X1, LG_APRON_Z0, LG_APRON_Z1}, 5},           // the apron
    {{LG_APRON_X1, LG_TWB_X0, 380, LG_APRON_Z1}, 5},                     // apron to taxiway B
    {{-440, LG_APRON_X0, 325, LG_APRON_Z1}, 5},                          // hangar apron
    {{-214, 494, LG_FRONT_Z1, LG_TERM_Z0}, 5},                           // kerb in front of the terminals
    {{-160, -40, 96, 150}, 4}, {{40, 200, 96, 150}, 4}, {{280, 440, 96, 150}, 4},   // car parks
};

// LaGuardia (see maps/layout.h): two terminals with glass concourses, the tower, the Marine Air Terminal,
// hangars, airliners at the gates, and a few streets of Queens across the parkway.
static void build_lga(World *w) {
    add_building(w, (Rect){LG_TB_X0, LG_TB_X1, LG_TERM_Z0, LG_TERM_Z1}, BLD_TERMINAL, 20.0f, 3);     // Terminal B
    add_building(w, (Rect){LG_TC_X0, LG_TC_X1, LG_TERM_Z0, 210.0f}, BLD_TERMINAL, 16.0f, 3);          // Terminal C
    for (int i = 0; i < 3; i++) add_building(w, (Rect){LG_CONC[i][0], LG_CONC[i][1], LG_CONC[i][2], LG_CONC[i][3]}, BLD_CONCOURSE, i == 2 ? 11.0f : 12.5f, 2);
    add_building(w, (Rect){255, 265, 188, 198}, BLD_ATC, 68.0f, 3);                                   // the tower
    add_building(w, (Rect){LG_MAT_X - LG_MAT_R, LG_MAT_X + LG_MAT_R, LG_MAT_Z - LG_MAT_R, LG_MAT_Z + LG_MAT_R}, BLD_ROTUNDA, 13.0f, 3);
    for (int i = 0; i < 2; i++) add_building(w, (Rect){LG_HANGAR[i][0], LG_HANGAR[i][1], 280, 325}, BLD_HANGAR, LG_HANGAR[i][2], 2);
    add_building(w, (Rect){450, 535, 300, 360}, BLD_WAREHOUSE, 10.0f, 1);                             // cargo shed on the east apron
    for (int g = 0; g < LG_NGATES; g++) add_plane(w, LG_GATES[g][0], LG_GATES[g][1], LG_GATES[g][2], LG_GATES[g][3]);
    const Block queens[] = {{{-400, -222, -148, -68}, 2}, {{-192, -14, -148, -68}, 1}, {{14, 200, -148, -68}, 2}, {{220, 472, -148, -68}, 2},
                            {{-400, -222, -44, -14}, 1}, {{-192, -14, -44, -14}, 2}, {{14, 200, -44, -14}, 1}, {{220, 472, -44, -14}, 2}};
    for (int i = 0; i < NELEM(queens); i++) fill_block(w, &queens[i]);
}

static float lga_grade(float lx, float lz) {
    float d = fmaxf(fmaxf(-520.0f - lx, lx - 900.0f), fmaxf(-20.0f - lz, lz - 1040.0f));
    return smooth01(0.0f, 60.0f, fmaxf(d, 0.0f));
}
static int lga_built_up(float x, float z) { (void)x; return z > -30.0f; }

// cabs, a Port Authority police SUV and an ambulance, and a fuel truck on the apron by the helicopter's spot
static const ParkedCar LGA_PARKED[] = {{VEH_HATCH, -60, 171.5f, 0, PARK_TAXI}, {VEH_HATCH, -48, 171.5f, 0, PARK_TAXI}, {VEH_POLICE, 120, 171.5f, 0, PARK_FACTORY},
                                       {VEH_AMBULANCE, 132, 171.5f, 0, PARK_FACTORY},
                                       {VEH_FUELTRUCK, LG_HELI_X + 40, LG_HELI_Z + 12, 3.14159265f, PARK_FACTORY}};

// Lamps along the frontage road, the access roads, and the streets of Queens.
static void lga_lamps(World *w) {
    for (float x = -455; x < 490; x += 20) add_lamp(w, x, LG_FRONT_Z0 - 0.7f, 0, 1);
    for (float z = 20; z < LG_FRONT_Z0 - 4; z += 22) {
        add_lamp(w, -214.7f, z, 1, 0);
        add_lamp(w, 494.7f, z + 11, -1, 0);
    }
    for (float x = -400; x < 420; x += 26) {
        add_lamp(w, x, -61.3f, 0, 1);
        add_lamp(w, x + 13, -50.7f, 0, -1);
    }
}

const RegionDef LGA_DEF = {
    .parked = LGA_PARKED, .nparked = NELEM(LGA_PARKED),
    .build = build_lga,
    .lamps = lga_lamps,
    .roads = {NULL, 0, LG_STREETS, NELEM(LG_STREETS), LG_AREAS, NELEM(LG_AREAS), NULL, 0, 0},
    .traffic = {2, 2, {-207, 487}, {0, 162}, {7, 7}, {7, 6}, 0, 0, {{0}}, 1},
    .grade = lga_grade,
    .built_up = lga_built_up,
    .airfield = 1,
};
