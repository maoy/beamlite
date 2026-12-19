// Filling stations (see stations.h).
#include "maps/stations.h"
#include "maps/build.h"
#include "sim/terrain.h"

// In the airport, between the airport and the town, in the town, between the town and New York, in
// New York, between New York and LaGuardia, and in LaGuardia (each clear of that place's own roads).
const float STATION_X[NSTATIONS] = {-2130.0f, -1150.0f, -130.0f, 450.0f, 770.0f, 1450.0f, 2660.0f};

int station_at(float x, float z) {
    if (z < ST_Z0 || z > ST_Z1) return -1;
    for (int i = 0; i < NSTATIONS; i++) if (fabsf(x - STATION_X[i]) < ST_HALF) return i;
    return -1;
}

int station_pump_near(float x, float z) {
    if (fabsf(z - ST_ISLAND_Z) > 4.6f) return -1;
    for (int i = 0; i < NSTATIONS; i++)
        for (int s = -1; s <= 1; s += 2)
            if (fabsf(x - (STATION_X[i] + s * ST_ISLAND_DX)) < ST_ISLAND_HALF + 1.5f) return i;
    return -1;
}

float station_flat(float x, float z) {
    float dz = fmaxf(fmaxf(ST_Z0 - z, z - ST_Z1), 0.0f), k = 1.0f;
    if (dz > 40.0f) return 1.0f;
    for (int i = 0; i < NSTATIONS; i++) {
        float dx = fmaxf(fabsf(x - STATION_X[i]) - ST_HALF, 0.0f);
        k = fminf(k, smooth01(4.0f, 40.0f, sqrtf(dx * dx + dz * dz)));
    }
    return k;
}

// A solid box the renderer draws as part of the station (not as plain concrete).
static void station_box(World *w, int st, int part, V3 mn, V3 mx) {
    int b = add_box(w, mn, mx);
    if (b >= 0) { w->box[b].bld = BOX_DRESSED; w->box[b].stn = (short)(st + 1); w->box[b].part = (short)part; }
}
V3 station_part_pos(int st, int part) {
    float cx = STATION_X[st];
    if (part == STN_SIGN) return v3(cx - ST_HALF + 3.0f, 0, ST_Z1 - 3.0f);
    int s = (part & 2) ? 1 : -1, k = (part & 1) ? 1 : -1;
    if (part < STN_PILLAR0) return v3(cx + s * ST_ISLAND_DX + k * 1.6f, 0, ST_ISLAND_Z);
    return v3(cx + s * 11.5f, 0, ST_ISLAND_Z + k * 6.0f);
}

void build_stations(World *w) {
    for (int i = 0; i < NSTATIONS; i++) {
        float cx = STATION_X[i], g = terrain_height(cx, ST_ISLAND_Z);
        add_building(w, (Rect){cx + 6, cx + 21, ST_Z0 + 1, ST_Z0 + 11}, BLD_KIOSK, 4.2f, 2);        // the shop, facing the pumps
        for (int s = -1; s <= 1; s += 2) {
            float ix = cx + s * ST_ISLAND_DX;
            for (int p = -1; p <= 1; p += 2)                                                      // two pumps on each island
                station_box(w, i, STN_PUMP0 + (s > 0) * 2 + (p > 0), v3(ix + p * 1.6f - 0.4f, g - 1.0f, ST_ISLAND_Z - 0.3f), v3(ix + p * 1.6f + 0.4f, g + 1.9f, ST_ISLAND_Z + 0.3f));
            for (int e = -1; e <= 1; e += 2)                                                      // canopy pillars, clear of the lanes
                station_box(w, i, STN_PILLAR0 + (s > 0) * 2 + (e > 0), v3(cx + s * 11.5f - 0.2f, g - 1.0f, ST_ISLAND_Z + e * 6.0f - 0.2f), v3(cx + s * 11.5f + 0.2f, g + 5.3f, ST_ISLAND_Z + e * 6.0f + 0.2f));
        }
        float sx = cx - ST_HALF + 3.0f, sz = ST_Z1 - 3.0f;                                        // the price sign's post
        station_box(w, i, STN_SIGN, v3(sx - 0.15f, terrain_height(sx, sz) - 1.0f, sz - 0.15f), v3(sx + 0.15f, terrain_height(sx, sz) + 6.0f, sz + 0.15f));
    }
}
