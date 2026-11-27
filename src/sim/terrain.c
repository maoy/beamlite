// Ground height, the coast, and the rubble piles of collapsed buildings.
#include "sim/terrain.h"
#include "maps/regions.h"

// The washboard dirt section is on the town's cross road, north of the highway.
int dirt_at(float x, float z) { return fabsf(x - RX(REG_TOWN)) < 8.0f && z > 40.0f && z < 140.0f; }
int in_midtown(float x, float z) { float lx = x - RX(REG_NEWYORK); return z > CITY_Z0 + 1.0f && z < NY_EDGE + 1.0f && fabsf(lx) < NY_EDGE + 1.0f; }

// The coast: the sea lies north of shore_z. By the airport the bay comes right down to the field and,
// east of it, into an inlet that the runway crosses on a causeway. LaGuardia sits on the water with
// Bowery Bay cutting in to its west and Flushing Bay open to its east. Elsewhere the coast is well north.
static float shore_z(float x) {
    float ax = x - RX(REG_AIRPORT), lx = x - RX(REG_LGA);
    float far = 640.0f + 30.0f * sinf(x * 0.0021f + 0.7f);
    float ap = 252.0f + 40.0f * smooth01(340.0f, 270.0f, ax) - 190.0f * smooth01(300.0f, 420.0f, ax);
    float s = lerpf(ap, far, smooth01(1380.0f, 1650.0f, ax));
    float lg = 560.0f - 340.0f * smooth01(-780.0f, -700.0f, lx) * smooth01(-500.0f, -560.0f, lx);   // Bowery Bay
    lg = lerpf(lg, 90.0f, smooth01(650.0f, 790.0f, lx));                                             // Flushing Bay
    s = lerpf(s, lg, smooth01(-1000.0f, -880.0f, lx));
    return s + 14.0f * sinf(ax * 0.013f) + 5.0f * sinf(ax * 0.041f + 1.0f);
}
// Metres seaward of the shore (negative on land). Causeways and piers carry runways out over the water.
float sea_dist(float x, float z) {
    float ds = z - shore_z(x);
    if (ds < -60.0f) return ds;
    float ax = x - RX(REG_AIRPORT), lx = x - RX(REG_LGA);
    float dc = fmaxf(fmaxf(ax - (AP_RWY_X1 + 75.0f), -ax - 400.0f), fmaxf(116.0f - z, z - 216.0f));   // the airport's causeway
    float p1 = fmaxf(fmaxf(lx - (LG_R1_X1 + 12.0f), (LG_R1_X0 - 60.0f) - lx), fmaxf((LG_R1_Z0 - 16.0f) - z, z - (LG_R1_Z1 + 16.0f)));   // LaGuardia's piers
    float p2 = fmaxf(fmaxf((LG_R2_X0 - 16.0f) - lx, lx - (LG_R2_X1 + 16.0f)), fmaxf(z - (LG_R2_Z1 + 12.0f), LG_R2_Z0 - z));
    return fminf(ds, fminf(dc, fminf(p1, p2)));
}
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
    if (R->map == MAP_NEWYORK) k *= 1.0f - smooth01(-45.0f, -12.0f, lz) * smooth01(360.0f, 320.0f, fabsf(lx)) * smooth01(380.0f, 330.0f, lz);   // the city is built on the flat
    else if (R->map == MAP_AIRPORT) {
        float d = 1e9f;                                  // distance outside the graded airfield and causeway
        if (lz > -20.0f) d = fmaxf(fmaxf(0.0f, fabsf(lx) - 262.0f), fmaxf(0.0f, lz - 270.0f));
        if (lx > 200.0f) d = fminf(d, fmaxf(fmaxf(0.0f, lx - (AP_RWY_X1 + 70.0f)), fmaxf(0.0f, fmaxf(118.0f - lz, lz - 214.0f))));
        if (d < 1e8f) k *= smooth01(0.0f, 60.0f, d);
    } else if (R->map == MAP_LGA) {
        float d = fmaxf(fmaxf(-520.0f - lx, lx - 900.0f), fmaxf(-20.0f - lz, lz - 1040.0f));
        k *= smooth01(0.0f, 60.0f, fmaxf(d, 0.0f));
    }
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
    float sd = sea_dist(x, z);
    float h = k * (7.0f * sinf(x * 0.019f) * cosf(z * 0.016f) +
                   3.0f * sinf(x * 0.047f + z * 0.031f + 1.3f) +
                   1.2f * sinf(z * 0.11f - x * 0.05f));
    if (out > 0.0f) {                                    // the country between and around the regions
        float land = smooth01(5.0f, 280.0f, -sd), road = smooth01(25.0f, 140.0f, fabsf(z));
        h += smooth01(30.0f, 300.0f, out) * road * land *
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
