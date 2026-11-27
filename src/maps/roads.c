// Which ground is road, pavement or apron.
#include "maps/roads.h"
#include "maps/regions.h"

// The highway runs the length of the world; everything else below is in its region's own frame.
const Rect HIGHWAY = {HWY_X0, HWY_X1, -7, 7};
static const Rect TOWN_ROADS[] = {
    {-7, 7, -260, 260},          // the town's cross road
};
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

static const Rect DEF_STREETS[] = {
    {-112, 112, 44, 52},         // avenue
    {-80, 80, 94, 100},          // upper avenue
    {36, 44, 7, 136}, {76, 84, 7, 94}, {-44, -36, 7, 136}, {-84, -76, 7, 94},   // side streets
    {30, 78, -13, -7},           // service road into the warehouse district
};

static const Rect NY_STREETS[] = {                               // (keep in step with NY_AV / NY_ST in physics.h)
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

// No scenery here: ramp + landing run-out, crash wall, spawn, and the headless test routes.
static const Rect KEEP_CLEAR[] = {
    {30, 225, -12, 12}, {-82, -64, -18, 18}, {-16, 16, -16, 16},
    {-82, 72, -72, -38}, {-82, -14, -72, 8},
};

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
const MapRoads MAPROADS[MAP_COUNT] = {
    {TOWN_ROADS, NELEM(TOWN_ROADS), DEF_STREETS, NELEM(DEF_STREETS), NULL, 0, KEEP_CLEAR, NELEM(KEEP_CLEAR), 0},   // MAP_DEFAULT
    {NULL, 0, NY_STREETS, NELEM(NY_STREETS), NULL, 0, NULL, 0, 1},                                               // MAP_NEWYORK
    {NULL, 0, AP_STREETS, NELEM(AP_STREETS), AP_AREAS, NELEM(AP_AREAS), NULL, 0, 0},                             // MAP_AIRPORT
    {NULL, 0, LG_STREETS, NELEM(LG_STREETS), LG_AREAS, NELEM(LG_AREAS), NULL, 0, 0},                             // MAP_LGA
};

float broadway_x(float z) { return TS_X + BW_DX * (z - TS_Z); }
float broadway_dist(float x, float z) { return fabsf(x - broadway_x(z)) / sqrtf(1.0f + BW_DX * BW_DX); }
int on_broadway(float x, float z, float m) { return z > CITY_Z0 && z < CITY_Z1 && broadway_dist(x, z) < BW_HALF + m; }   // (New York's frame)
// While building: in the parts of the current region that are kept clear of the forest.
int in_airport(float x, float z) { return g_map == MAP_AIRPORT && fabsf(x) < 268.0f && z > 6.0f && z < 275.0f; }
int in_city(float x, float z) { (void)x; return (g_map == MAP_NEWYORK && z > CITY_Z0 - 2) || (g_map == MAP_LGA && z > -30.0f); }

int in_rect(const Rect *r, float x, float z, float m) {
    return x > r->x0 - m && x < r->x1 + m && z > r->z0 - m && z < r->z1 + m;
}
int rect_overlap(const Rect *a, const Rect *b, float m) {
    return a->x0 < b->x1 + m && b->x0 < a->x1 + m && a->z0 < b->z1 + m && b->z0 < a->z1 + m;
}

int road_at(float x, float z) {
    if (in_rect(&HIGHWAY, x, z, 0)) return 1;
    int g = region_at(x, z);
    if (g < 0) return 0;
    const Region *R = &REGIONS[g];
    const MapRoads *M = &MAPROADS[R->map];
    float lx = x - R->ox, lz = z - R->oz;
    for (int i = 0; i < M->nroads; i++) if (in_rect(&M->roads[i], lx, lz, 0)) return 1;
    for (int i = 0; i < M->nstreets; i++) if (in_rect(&M->streets[i], lx, lz, 0)) return 2;
    if (M->broadway && on_broadway(lx, lz, 0)) return fabsf(lz - TS_Z) < PLAZA_HALF ? 3 : 2;
    for (int i = 0; i < M->nareas; i++) if (in_rect(&M->areas[i].r, lx, lz, 0)) return M->areas[i].type;
    return 0;
}

int road_rects(float (*out)[4], int max, int *nHighway, float px, float pz) {
    // Every rectangle in the world, highway-class first, then the rest nearest (px, pz) first.
    static float all[256][4], dist[256]; static int hw[256];
    int n = 0;
    #define ADD(R, ox, oz, h) do { if (n < 256) { all[n][0] = (R).x0 + (ox); all[n][1] = (R).x1 + (ox); all[n][2] = (R).z0 + (oz); all[n][3] = (R).z1 + (oz); hw[n] = (h); \
        float dx = fmaxf(fmaxf(all[n][0] - px, px - all[n][1]), 0.0f), dz = fmaxf(fmaxf(all[n][2] - pz, pz - all[n][3]), 0.0f); dist[n] = dx * dx + dz * dz; n++; } } while (0)
    ADD(HIGHWAY, 0, 0, 1);
    for (int g = 0; g < NREGIONS; g++) {
        const Region *R = &REGIONS[g]; const MapRoads *M = &MAPROADS[R->map];
        for (int i = 0; i < M->nroads; i++) ADD(M->roads[i], R->ox, R->oz, 1);
        for (int i = 0; i < M->nstreets; i++) ADD(M->streets[i], R->ox, R->oz, 0);
        for (int i = 0; i < M->nareas; i++) ADD(M->areas[i].r, R->ox, R->oz, 0);
    }
    #undef ADD
    int m = 0;
    for (int pass = 1; pass >= 0; pass--) {
        if (pass == 0) *nHighway = m;
        for (;;) {
            int best = -1;
            for (int i = 0; i < n; i++) if (hw[i] == pass && dist[i] < 1e30f && (best < 0 || dist[i] < dist[best])) best = i;
            if (best < 0 || m >= max) break;
            for (int k = 0; k < 4; k++) out[m][k] = all[best][k];
            dist[best] = 1e31f; m++;
        }
    }
    return m;
}
