// Ground height, the coast, and the rubble piles of collapsed buildings.
#include "sim/terrain.h"
#include "maps/regions.h"
#include "maps/region_def.h"
#include "sim/coast.h"
#include "maps/stations.h"

// The washboard dirt section is on the town's cross road, north of the highway.
int dirt_at(float x, float z) { return fabsf(x - RX(REG_TOWN)) < 8.0f && z > 40.0f && z < 140.0f; }
int in_midtown(float x, float z) { float lx = x - RX(REG_NEWYORK); return z > CITY_Z0 + 1.0f && z < NY_EDGE + 1.0f && fabsf(lx) < NY_EDGE + 1.0f; }

// The coast (sim/coast.h).
COAST_CODE(static)
Mound g_mound[MAX_BLD];
int g_moundOf[MAX_BLD];       // the building each mound belongs to
int g_nmound;
void make_mound(const Building *B, Mound *m) {
    const float skirt = 0.8f;
    m->x0 = B->mn.x - skirt; m->x1 = B->mx.x + skirt; m->z0 = B->mn.z - skirt; m->z1 = B->mx.z + skirt;
    float half = 0.5f * fminf(m->x1 - m->x0, m->z1 - m->z0);
    m->ramp = fminf(half, fmaxf(4.0f, 3.0f * B->moundH));
    m->H = B->moundH; m->k = 1.0f;
    m->ph = (float)(B->seed % 1000u) * 0.01f;
}
static float mound_at(const Mound *m, float x, float z) {
    float e = fminf(fminf(x - m->x0, m->x1 - x), fminf(z - m->z0, m->z1 - z));
    if (e <= 0.0f) return 0.0f;
    float t = fminf(e / m->ramp, 1.0f);
    float bumps = 0.88f + 0.12f * sinf(x * 0.9f + m->ph) * cosf(z * 0.8f - m->ph);
    return m->H * m->k * t * t * (3.0f - 2.0f * t) * bumps;
}
float terrain_height(float x, float z) {
    float h = terrain_base(x, z);
    for (int i = 0; i < g_nmound; i++) {
        const Mound *m = &g_mound[i];
        if (x > m->x0 && x < m->x1 && z > m->z0 && z < m->z1) h += mound_at(m, x, z);
    }
    return h;
}
float building_mound(const World *w, int b, float x, float z) {
    if (b < 0 || b >= w->nbld) return 0.0f;
    Mound m; make_mound(&w->bld[b], &m);
    return mound_at(&m, x, z);
}

// 1 where the hills roll, 0 where a region's ground is graded flat.
static float region_flat(int r, float x, float z) {
    const Region *R = &REGIONS[r];
    float lx = x - R->ox, lz = z - R->oz;
    if (lx < R->x0 - 200.0f || lx > R->x1 + 200.0f || lz < R->z0 - 200.0f || lz > R->z1 + 200.0f) return 1.0f;
    float k = smooth01(90.0f, 170.0f, sqrtf(lx * lx + lz * lz));
    if (R->def->grade) k *= R->def->grade(lx, lz);
    return k;
}

float terrain_base(float x, float z) {
    float k = 1.0f, out = 1e9f;
    for (int r = 0; r < NREGIONS; r++) {
        const Region *R = &REGIONS[r];
        float lx = x - R->ox, lz = z - R->oz;
        out = fminf(out, fmaxf(fmaxf(R->x0 - lx, lx - R->x1), fmaxf(R->z0 - lz, lz - R->z1)));
        k = fminf(k, region_flat(r, x, z));
    }
    float sf = station_flat(x, z);                       // filling stations stand on level ground
    k = fminf(k, sf);
    float sd = sea_dist(x, z);
    float h = k * (7.0f * sinf(x * 0.019f) * cosf(z * 0.016f) +
                   3.0f * sinf(x * 0.047f + z * 0.031f + 1.3f) +
                   1.2f * sinf(z * 0.11f - x * 0.05f));
    if (out > 0.0f) {                                    // the country between and around the regions
        float land = smooth01(5.0f, 280.0f, -sd), road = smooth01(25.0f, 140.0f, fabsf(z));
        h += smooth01(30.0f, 300.0f, out) * road * land * sf *
             (17.0f + 11.0f * (1.0f + sinf(x * 0.0060f + 1.0f) * cosf(z * 0.0052f)) + 8.0f * sinf(x * 0.013f - z * 0.011f + 2.0f));
        h += smooth01(400.0f, 1600.0f, out) * land *
             (85.0f + 105.0f * sinf(x * 0.0017f + 0.6f) * cosf(z * 0.0013f) + 50.0f * sinf(x * 0.0041f - z * 0.0037f) +
              26.0f * sinf(x * 0.0078f + z * 0.0041f) * sinf(z * 0.0069f + 1.1f));
    }
    // Near the coast, hollows level off above sea level (the only water is the sea); then beach and seabed.
    if (h < 0.0f && sd > -450.0f) h = lerpf(h, -0.6f * (1.0f - expf(h / 4.0f)), smooth01(-450.0f, -250.0f, sd));
    if (sd > 0.0f) h = lerpf(h, -4.5f - 40.0f * smooth01(40.0f, 600.0f, sd), smooth01(0.0f, 16.0f, sd));
    // The town's proving ground: launch ramp straight ahead of the start, washboard on the cross road.
    float tx = x - RX(REG_TOWN);
    if (tx > 40.0f && tx < 58.0f) {
        float wmask = smooth01(6.5f, 5.0f, fabsf(z));
        float t = (tx - 40.0f) / 18.0f;
        h += wmask * 3.6f * (0.45f * t + 0.55f * t * t);
    }
    if (dirt_at(x, z)) {
        float m = smooth01(8.0f, 6.0f, fabsf(tx)) * smooth01(40.0f, 46.0f, z) * smooth01(140.0f, 134.0f, z);
        h += m * 0.28f * (0.5f + 0.5f * sinf(z * 0.66f));
    }
    return h;
}

V3 terrain_normal(float x, float z) {
    const float e = 0.5f;
    float hx = terrain_height(x - e, z) - terrain_height(x + e, z);
    float hz = terrain_height(x, z - e) - terrain_height(x, z + e);
    return vnorm(v3(hx, 2.0f * e, hz));
}
