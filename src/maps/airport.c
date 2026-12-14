// The airport region.
#include "maps/regions.h"
#include "maps/roads.h"
#include "maps/build.h"
#include "maps/region_def.h"
#include "maps/poles.h"
#include "maps/blocks.h"

static const Rect AP_STREETS[] = {
    {-7, 7, 0, 46},              // access road
    {-66, 114, 36, 48},          // departures forecourt (wide enough for cabs at the kerb)
    {-64, -56, 7, 80}, {104, 112, 38, 80},  // west and east service roads
    {-64, 112, 74, 80},          // apron service road (between the terminal and the apron)
    {123, 136, 38, 44},          // east road on past the tower to the hangars
    {30, 78, -13, -7},           // service road into the warehouse district
};
static const Area AP_AREAS[] = {
    {{AP_RWY_X0, AP_RWY_X1, AP_RWY_Z0, AP_RWY_Z1}, 4},                    // runway 09/27
    {{-AP_TWY_X, AP_TWY_X1, AP_TWY_Z0, AP_TWY_Z1}, 4},                    // parallel taxiway
    {{594, 606, AP_TWY_Z1, AP_RWY_Z0}, 4}, {{1228, 1240, AP_TWY_Z1, AP_RWY_Z0}, 4},   // connectors out on the causeway
    {{-110, 112, AP_APRON_Z0, AP_APRON_Z1}, 5},                           // apron
    {{-212, -110, 110, AP_APRON_Z1}, 5},                                  // hangar apron
    {{112, AP_EAPRON_X1, AP_EAPRON_Z0, AP_APRON_Z1}, 5},                  // east apron, in front of the hangar row
    {{AP_HELI_X - AP_HELI_HALF, AP_HELI_X + AP_HELI_HALF, AP_HELI_Z - AP_HELI_HALF, AP_HELI_Z + AP_HELI_HALF}, 5},   // helipad
    {{136, AP_EAPRON_X1, 44, AP_EAPRON_Z0}, 5},                           // hangar floors and the yard behind
    {{93, 105, AP_TWY_Z1, AP_RWY_Z0}, 4},                                 // connector to the east apron
    {{-241, -229, AP_TWY_Z1, AP_RWY_Z0}, 4}, {{-6, 6, AP_TWY_Z1, AP_RWY_Z0}, 4}, {{229, 241, AP_TWY_Z1, AP_RWY_Z0}, 4},   // connectors
    {{10, 90, 14, 34}, 4}, {{-50, -12, 14, 34}, 4},                       // car parks
    {{AP_NAPRON_X0, AP_NAPRON_X1, AP_NAPRON_Z0, AP_NAPRON_Z1}, 5},       // north apron, across the runway
    {{AP_NAPRON_X0, AP_NAPRON_X1, AP_NAPRON_Z1, AP_NROW_Z1 + 4}, 5},     // north row floors and the yard behind
    {{-241, -229, AP_RWY_Z1, AP_NAPRON_Z0}, 4}, {{-6, 6, AP_RWY_Z1, AP_NAPRON_Z0}, 4}, {{229, 241, AP_RWY_Z1, AP_NAPRON_Z0}, 4},   // runway crossings
};

static void build_airport(World *w) {
    add_building(w, (Rect){AP_TERM_X0, AP_TERM_X1, AP_TERM_Z0, AP_TERM_Z1}, BLD_TERMINAL, 16.0f, 3);
    for (int g = 0; g < AP_NGATES; g++) if (g != 2) add_plane(w, AP_GATES[g], AP_NOSE_Z, 0, 1);   // nose-in at the gates (one stand left free)
    add_building(w, (Rect){AP_ATC_X0, AP_ATC_X1, 55, 63}, BLD_ATC, 44.0f, 3);
    add_building(w, (Rect){-205, -160, 60, 108}, BLD_HANGAR, 18.0f, 2);
    add_building(w, (Rect){-150, -114, 66, 108}, BLD_HANGAR, 15.0f, 2);   // clear of the wing of the airliner parked outside
    // The maintenance row east of the tower, doors open onto the east apron; the big one takes an airliner.
    for (int i = 0; i < 3; i++) add_building(w, (Rect){AP_HANGARS[i][0], AP_HANGARS[i][1], AP_HANGAR_Z0, AP_EAPRON_Z0}, BLD_HANGAR, AP_HANGARS[i][2], 2);
    // The north row, doors facing the runway: hangars at either end, cargo sheds, the fire station and an office block between.
    for (int i = 0; i < AP_NHANGARS; i++) add_building(w, (Rect){AP_NHANGAR[i][0], AP_NHANGAR[i][1], AP_NAPRON_Z1 + 2, AP_NROW_Z1}, BLD_HANGAR, AP_NHANGAR[i][2], 3);
    add_building(w, (Rect){-82, -32, AP_NAPRON_Z1 + 6, AP_NROW_Z1}, BLD_WAREHOUSE, 10.0f, 3);   // cargo
    add_building(w, (Rect){-22, 10, AP_NAPRON_Z1 + 4, AP_NROW_Z1 - 8}, BLD_SHOP, 8.0f, 3);      // fire station
    add_building(w, (Rect){22, 46, AP_NAPRON_Z1 + 8, AP_NROW_Z1 - 4}, BLD_APARTMENT, 22.0f, 3); // operations offices
    add_building(w, (Rect){58, 116, AP_NAPRON_Z1 + 6, AP_NROW_Z1}, BLD_WAREHOUSE, 11.0f, 3);    // cargo
    add_plane(w, -128.0f, 130.0f, -1, 0);                                   // outside the west hangars
    add_plane(w, 0.5f * (AP_HANGARS[2][0] + AP_HANGARS[2][1]), 134.0f, 0, -1);   // pulled out of the big hangar, nose to the taxiway
    w->heli = w->nplanes;                                                    // on the helipad beside the tower, nose to the east
    if (w->nplanes < MAX_PLANES) w->planes[w->nplanes++] = (Plane){AP_HELI_X + g_ox, AP_HELI_Z + g_oz, -1, 0, (unsigned)(frnd() * 4294967040.0f), AC_HELI};
    w->flyable = w->nplanes;
    add_plane(w, AP_RWY_X0 + 46.0f, 0.5f * (AP_RWY_Z0 + AP_RWY_Z1), -1, 0);  // lined up on runway 09: the one you can fly
    Block ind = {{34, 74, -38, -14}, 3};                                     // warehouses (shared proving ground)
    fill_block(w, &ind);
}

// The airfield and its causeway are graded flat.
static float airport_grade(float lx, float lz) {
    float d = 1e9f;                                  // distance outside the graded airfield and causeway
    if (lz > -20.0f) d = fmaxf(fmaxf(0.0f, fabsf(lx) - 262.0f), fmaxf(0.0f, lz - 270.0f));
    if (lx > 200.0f) d = fminf(d, fmaxf(fmaxf(0.0f, lx - (AP_RWY_X1 + 70.0f)), fmaxf(0.0f, fmaxf(118.0f - lz, lz - 214.0f))));
    return d < 1e8f ? smooth01(0.0f, 60.0f, d) : 1.0f;
}
static int airport_built_up(float x, float z) { return fabsf(x) < 268.0f && z > 6.0f && z < 275.0f; }

// cabs at the departures kerb
static const ParkedCar AIRPORT_PARKED[] = {{VEH_HATCH, -20, 47, 0, PARK_TAXI}, {VEH_HATCH, -12, 47, 0, PARK_TAXI}, {VEH_PICKUP, 60, 47, 0, 2},
                                           {VEH_FUELTRUCK, 150, 114, 3.14159265f, PARK_FACTORY}};   // the fuel truck, on the east apron by the helipad

static void airport_lamps(World *w) {
    for (float x = -60; x < 104; x += 18) {                // forecourt lamps
        add_lamp(w, x, 35.3f, 0, 1);
    }
    for (float z = 12; z < 76; z += 20) {
        add_lamp(w, -64.7f, z, 1, 0);
        if (z < 34) add_lamp(w, -7.7f, z, 1, 0);
    }
}

const RegionDef AIRPORT_DEF = {
    .parked = AIRPORT_PARKED, .nparked = NELEM(AIRPORT_PARKED),
    .build = build_airport,
    .lamps = airport_lamps,
    .roads = {NULL, 0, AP_STREETS, NELEM(AP_STREETS), AP_AREAS, NELEM(AP_AREAS), NULL, 0, 0},
    .traffic = {3, 3, {-60, 0, 108}, {0, 42, 77}, {4, 7, 4}, {7, 6, 3}, 1u << 2, 1, {{4, 7}}, 1},
    .grade = airport_grade,
    .built_up = airport_built_up,
    .scenery_limit = 290.0f,
    .airfield = 1,
};
