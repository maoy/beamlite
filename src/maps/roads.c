// Which ground is road, pavement or apron.
#include "maps/roads.h"
#include "maps/regions.h"
#include "maps/stations.h"

// The highway runs the length of the world; everything else below is in its region's own frame.
const Rect HIGHWAY = {HWY_X0, HWY_X1, -7, 7};

float broadway_x(float z) { return TS_X + BW_DX * (z - TS_Z); }
float broadway_dist(float x, float z) { return fabsf(x - broadway_x(z)) / sqrtf(1.0f + BW_DX * BW_DX); }
int on_broadway(float x, float z, float m) { return z > CITY_Z0 && z < CITY_Z1 && broadway_dist(x, z) < BW_HALF + m; }   // (New York's frame)
int in_rect(const Rect *r, float x, float z, float m) {
    return x > r->x0 - m && x < r->x1 + m && z > r->z0 - m && z < r->z1 + m;
}
int rect_overlap(const Rect *a, const Rect *b, float m) {
    return a->x0 < b->x1 + m && b->x0 < a->x1 + m && a->z0 < b->z1 + m && b->z0 < a->z1 + m;
}

int road_at(float x, float z) {
    if (in_rect(&HIGHWAY, x, z, 0)) return 1;
    if (station_at(x, z) >= 0) return 5;                // a filling station's forecourt
    int g = region_at(x, z);
    if (g < 0) return 0;
    const Region *R = &REGIONS[g];
    const MapRoads *M = &R->def->roads;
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
        const Region *R = &REGIONS[g]; const MapRoads *M = &R->def->roads;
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
