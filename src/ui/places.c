// Where the player is, in a few words: one function per region (p is in the region's own frame,
// road is road_at there). The records in regions/region_info.c point at these.
#include "ui/places.h"

const char *town_place(V3 p, int t) {
    (void)t;
    if (p.z > 12 && p.z < 140 && fabsf(p.x) < 116) return fabsf(p.x) < 9 ? "CROSS ROAD" : "TOWN";
    if (p.x * p.x + p.z * p.z > 100 * 100) return "HILLS";
    return "PROVING GROUND";
}
const char *airport_place(V3 p, int t) {
    if (p.z <= 8) return town_place(p, t);
    if (p.x > AP_RWY_X0 && p.x < AP_RWY_X1 && p.z > AP_RWY_Z0 && p.z < AP_RWY_Z1) return p.x > 330 ? "CAUSEWAY" : "RUNWAY 09/27";
    if (t == 4 && p.z > AP_TWY_Z0 - 1) return "TAXIWAY";
    if (fabsf(p.x - AP_HELI_X) < AP_HELI_HALF && fabsf(p.z - AP_HELI_Z) < AP_HELI_HALF) return "HELIPAD";
    if (p.x > AP_HANGARS[0][0] - 2 && p.x < 300 && p.z > 40 && p.z < AP_APRON_Z1) return "HANGARS";
    if (p.z > AP_RWY_Z1 && p.z < AP_NROW_Z1 + 8 && p.x > AP_NAPRON_X0 && p.x < AP_NAPRON_X1) return "NORTH APRON";
    if (t == 5) return "APRON";
    if (t == 4) return "CAR PARK";
    if (p.z > 34 && p.z < 82 && p.x > -70 && p.x < 134) return "TERMINAL";
    if (p.z < 280 && fabsf(p.x) < 268) return "AIRFIELD";
    return "THE BAY";
}
const char *newyork_place(V3 p, int t) {
    if (p.z > CITY_Z0 && p.z < CITY_Z1 + 6 && fabsf(p.x) < CITY_X + 6) {
        float dx = p.x - TS_X, dz = p.z - TS_Z;
        return (dx * dx + dz * dz < 40 * 40 || t == 3) ? "TIMES SQUARE" : "MIDTOWN";
    }
    return p.z > CITY_Z0 ? "MANHATTAN" : "OUTSKIRTS";
}
const char *lga_place(V3 p, int t) {
    if (p.z < -8) return "QUEENS";
    if (p.x > LG_R1_X0 && p.x < LG_R1_X1 && p.z > LG_R1_Z0 && p.z < LG_R1_Z1) return p.x > LG_R2_X0 && p.x < LG_R2_X1 ? "RUNWAY CROSSING" : "RUNWAY 13/31";
    if (p.x > LG_R2_X0 && p.x < LG_R2_X1 && p.z > LG_R2_Z0 && p.z < LG_R2_Z1) return p.z > 560 ? "RUNWAY 4/22 PIER" : "RUNWAY 4/22";
    if ((p.x - LG_MAT_X) * (p.x - LG_MAT_X) + (p.z - LG_MAT_Z) * (p.z - LG_MAT_Z) < 45 * 45) return "MARINE AIR TERMINAL";
    if (t == 4 && (p.z > LG_TWA_Z0 - 1 || p.x > LG_TWB_X0 - 1)) return "TAXIWAY";
    if (t == 4) return "CAR PARK";
    if (p.z > LG_FRONT_Z0 - 2 && p.z < LG_TERM_Z1 + 6 && p.x > -214 && p.x < LG_TB_X1 + 20) return "TERMINAL B";
    if (p.z > LG_FRONT_Z0 - 2 && p.z < LG_TERM_Z1 + 6 && p.x > LG_TC_X0 - 30 && p.x < 494) return "TERMINAL C";
    if (t == 5) return "APRON";
    return "AIRFIELD";
}
