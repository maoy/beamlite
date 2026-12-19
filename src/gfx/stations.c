// Filling stations as drawn (where they are and what is solid: maps/stations.c). An unbranded look: white
// canopy with an orange and navy fascia, white pumps with orange tops and lit displays, a green-lit
// charger at each end of every island, a price sign by the highway and a small glass-fronted shop.
#include "gfx/stations.h"
#include "gfx/buildings.h"
#include "gfx/glow.h"
#include "gfx/markings.h"
#include "maps/stations.h"
#include "gfx/city.h"
#include "gfx/crash_fx.h"
#include "gfx/destruction_fx.h"
#include "core/util.h"

static const Color ST_ORANGE = {236, 112, 28, 255}, ST_NAVY = {28, 40, 78, 255}, ST_WHITE = {232, 234, 236, 255}, ST_STEEL = {120, 124, 130, 255};

void build_kiosk(MeshB *m, const Building *B) {
    bseed = B->seed;
    float H = B->mx.y - B->ground, len = B->mx.x - B->mn.x;
    box_mat(m, B->mn, B->mx, (Color){236, 232, 224, 255}, (Color){110, 112, 116, 255}, WALL_STUCCO);
    Color glass = {48, 62, 80, 255};
    m->paneGlow = 0.5f; window(m, B, B->front, 1.0f, 0.4f, len - 5.0f, 2.6f, 0.9f, glass); m->paneGlow = 0;   // the shop window
    facade_mat(m, B, B->front, len - 3.4f, 0.0f, 1.8f, 2.4f, 0.06f, glass, WALL_GLASS);                     // glass door
    facade_rect(m, B, B->front, 0.2f, H - 1.2f, len - 0.4f, 0.9f, 0.08f, ST_ORANGE);                           // sign band
    facade_rect(m, B, B->front, 0.2f, H - 1.32f, len - 0.4f, 0.12f, 0.09f, ST_NAVY);
    wall_lamp(m, B, B->front, len * 0.5f, 3.2f);
    for (int s = 0; s < 4; s++) if (s != B->front) facade_rect(m, B, s, 0.0f, H - 0.4f, s < 2 ? B->mx.z - B->mn.z : len, 0.4f, 0.03f, ST_NAVY);
    float t = 0.25f, py = B->mx.y + 0.5f;                                                                   // parapet
    Color pc = {210, 206, 198, 255};
    box_mat(m, v3(B->mn.x, B->mx.y, B->mn.z), v3(B->mx.x, py, B->mn.z + t), pc, pc, WALL_STUCCO);
    box_mat(m, v3(B->mn.x, B->mx.y, B->mx.z - t), v3(B->mx.x, py, B->mx.z), pc, pc, WALL_STUCCO);
    box_mat(m, v3(B->mn.x, B->mx.y, B->mn.z), v3(B->mn.x + t, py, B->mx.z), pc, pc, WALL_STUCCO);
    box_mat(m, v3(B->mx.x - t, B->mx.y, B->mn.z), v3(B->mx.x, py, B->mx.z), pc, pc, WALL_STUCCO);
}

// A pump: white cabinet, orange crown, a lit display and a nozzle on each face, a hose looped down.
static void pump(MeshB *m, float x, float z, float g) {
    box_shell(m, v3(x - 0.4f, g, z - 0.3f), v3(x + 0.4f, g + 1.6f, z + 0.3f), ST_WHITE, ST_WHITE);
    box_shell(m, v3(x - 0.42f, g + 1.6f, z - 0.32f), v3(x + 0.42f, g + 1.9f, z + 0.32f), ST_ORANGE, ST_ORANGE);
    for (int s = -1; s <= 1; s += 2) {
        float fz = z + s * 0.305f;
        box_shell(m, v3(x - 0.28f, g + 1.05f, fminf(fz, fz + s * 0.02f)), v3(x + 0.28f, g + 1.45f, fmaxf(fz, fz + s * 0.02f)), (Color){30, 32, 36, 255}, (Color){30, 32, 36, 255});
        box_shell(&GLOW, v3(x - 0.24f, g + 1.1f, fminf(fz + s * 0.021f, fz + s * 0.026f)), v3(x + 0.24f, g + 1.4f, fmaxf(fz + s * 0.021f, fz + s * 0.026f)), (Color){120, 220, 150, 255}, (Color){120, 220, 150, 255});
        box_shell(m, v3(x + 0.12f, g + 0.7f, fminf(fz, fz + s * 0.12f)), v3(x + 0.3f, g + 0.95f, fmaxf(fz, fz + s * 0.12f)), (Color){26, 26, 28, 255}, (Color){26, 26, 28, 255});
        box_shell(m, v3(x + 0.18f, g + 0.25f, fminf(fz + s * 0.06f, fz + s * 0.1f)), v3(x + 0.23f, g + 0.7f, fmaxf(fz + s * 0.06f, fz + s * 0.1f)), (Color){24, 24, 26, 255}, (Color){24, 24, 26, 255});
    }
}
// A charger: a slim dark post with a green-lit ring and a cable.
static void charger(MeshB *m, float x, float z, float g) {
    Color dark = {44, 52, 50, 255};
    box_shell(m, v3(x - 0.18f, g, z - 0.18f), v3(x + 0.18f, g + 1.55f, z + 0.18f), dark, dark);
    box_shell(&GLOW, v3(x - 0.19f, g + 1.25f, z - 0.19f), v3(x + 0.19f, g + 1.35f, z + 0.19f), (Color){60, 255, 140, 255}, (Color){60, 255, 140, 255});
    box_shell(m, v3(x - 0.05f, g + 0.3f, z + 0.18f), v3(x + 0.05f, g + 1.0f, z + 0.24f), (Color){20, 20, 22, 255}, (Color){20, 20, 22, 255});
}

// Where each station's breakable pieces sit in the city models (city, glow, pool), so a part smashed off,
// or the whole lot when the station blows, can be taken out without rebuilding them.
typedef struct { VRange r[3]; } Ranges;
static Ranges partRng[MAX_STATIONS][STN_PARTS], topRng[MAX_STATIONS];     // top: canopy, its lights, the chargers
static void rng_begin(Ranges *R, const MeshB *m) { R->r[0].s = m->n; R->r[1].s = GLOW.n; R->r[2].s = POOL.n; }
static void rng_end(Ranges *R, const MeshB *m) { R->r[0].e = m->n; R->r[1].e = GLOW.n; R->r[2].e = POOL.n; }
static void rng_blank(Ranges *R) { blank_range(&city, R->r[0]); blank_range(&cityGlow, R->r[1]); blank_range(&cityPool, R->r[2]); memset(R, 0, sizeof *R); }

void stations_dressing(MeshB *m, const World *w) {
    for (int i = 0; i < NSTATIONS; i++) {
        const FuelStop *S = &w->stn[i];
        float cx = STATION_X[i], g = lth(cx, ST_ISLAND_Z), z0 = ST_ISLAND_Z;
        memset(partRng[i], 0, sizeof partRng[i]); memset(&topRng[i], 0, sizeof topRng[i]);
        // Islands: a raised kerb with yellow-banded bollards at the ends (these survive anything).
        for (int s = -1; s <= 1; s += 2) {
            float ix = cx + s * ST_ISLAND_DX;
            box_shell(m, v3(ix - ST_ISLAND_HALF, g - 0.2f, z0 - 0.7f), v3(ix + ST_ISLAND_HALF, g + 0.15f, z0 + 0.7f), (Color){196, 194, 188, 255}, (Color){184, 182, 176, 255});
            for (int e = -1; e <= 1; e += 2)
                for (int b = -1; b <= 1; b += 2) {
                    float bx = ix + e * (ST_ISLAND_HALF + 0.3f), bz = z0 + b * 0.45f;
                    box_shell(m, v3(bx - 0.08f, g, bz - 0.08f), v3(bx + 0.08f, g + 0.9f, bz + 0.08f), (Color){236, 196, 40, 255}, (Color){236, 196, 40, 255});
                }
        }
        // Paint: a white line round each lane and a stop line at each island end.
        Color white = {225, 225, 220, 255};
        for (int s = -1; s <= 1; s += 2) {
            float ix = cx + s * ST_ISLAND_DX;
            for (int b = -1; b <= 1; b += 2) paint_c(m, ix - 5.0f, ix + 5.0f, z0 + b * 5.1f - 0.08f, z0 + b * 5.1f + 0.08f, white);
        }
        // The solid parts, each on its own so it can go: pumps, the canopy's pillars, the sign.
        for (int p = 0; p < STN_PARTS; p++) {
            if (S->gone & (1u << p)) continue;
            V3 q = station_part_pos(i, p);
            Ranges *R = &partRng[i][p];
            rng_begin(R, m);
            if (p < STN_PILLAR0) pump(m, q.x, q.z, g + 0.15f);
            else if (p < STN_SIGN) box_shell(m, v3(q.x - 0.2f, g - 0.3f, q.z - 0.2f), v3(q.x + 0.2f, g + 5.3f, q.z + 0.2f), ST_WHITE, ST_WHITE);
            else {  // the price sign by the highway: a post and a board facing up and down the road, three lit price rows
                float sx = q.x, sz = q.z, sg = lth(sx, sz);
                box_shell(m, v3(sx - 0.15f, sg - 0.3f, sz - 0.15f), v3(sx + 0.15f, sg + 6.0f, sz + 0.15f), ST_STEEL, ST_STEEL);
                box_shell(m, v3(sx - 0.2f, sg + 3.4f, sz - 1.3f), v3(sx + 0.2f, sg + 6.4f, sz + 1.3f), ST_NAVY, ST_NAVY);
                box_shell(m, v3(sx - 0.22f, sg + 5.5f, sz - 1.28f), v3(sx + 0.22f, sg + 6.35f, sz + 1.28f), ST_ORANGE, ST_ORANGE);
                for (int r = 0; r < 3; r++) {
                    float y = sg + 3.7f + r * 0.55f;
                    box_shell(&GLOW, v3(sx - 0.23f, y, sz - 0.2f), v3(sx + 0.23f, y + 0.38f, sz + 1.1f), (Color){255, 210, 120, 255}, (Color){255, 210, 120, 255});
                    box_shell(m, v3(sx - 0.23f, y, sz - 1.1f), v3(sx + 0.23f, y + 0.38f, sz - 0.35f), (Color){210, 214, 220, 255}, (Color){210, 214, 220, 255});
                }
            }
            rng_end(R, m);
        }
        if (S->blown) continue;
        rng_begin(&topRng[i], m);
        for (int s = -1; s <= 1; s += 2)                    // a charger at each end of every island
            for (int e = -1; e <= 1; e += 2) charger(m, cx + s * ST_ISLAND_DX + e * (ST_ISLAND_HALF - 0.45f), z0, g + 0.15f);
        // Canopy: a white slab with an orange fascia over a navy stripe, lights set into its underside.
        float cy = g + 5.3f, x0 = cx - 14.0f, x1 = cx + 14.0f, za = z0 - 9.0f, zb = z0 + 9.0f;
        box_shell(m, v3(x0, cy, za), v3(x1, cy + 0.9f, zb), ST_WHITE, (Color){200, 202, 206, 255});
        box_shell(m, v3(x0 - 0.05f, cy + 0.35f, za - 0.05f), v3(x1 + 0.05f, cy + 0.85f, zb + 0.05f), ST_ORANGE, ST_ORANGE);
        box_shell(m, v3(x0 - 0.06f, cy + 0.12f, za - 0.06f), v3(x1 + 0.06f, cy + 0.3f, zb + 0.06f), ST_NAVY, ST_NAVY);
        for (int a = -1; a <= 1; a++)
            for (int b = -1; b <= 1; b += 2) {
                float lx = cx + a * 8.5f, lz = z0 + b * 4.5f;
                mb_quad(&GLOW, v3(lx - 1.6f, cy - 0.01f, lz - 0.35f), v3(lx + 1.6f, cy - 0.01f, lz - 0.35f), v3(lx + 1.6f, cy - 0.01f, lz + 0.35f), v3(lx - 1.6f, cy - 0.01f, lz + 0.35f), LAMP, v3(lx, cy + 10, lz));
                ground_pool(v3(lx, 0, lz), 7.0f, scale_col(LAMP, 0.32f));
            }
        rng_end(&topRng[i], m);
    }
}

// ---- wrecked: parts smashed off, stations blown up, and what is left of them burning

// A box with its eight corners given (bottom four, then top four, in the same order round): for things
// lying at an angle.
static void obox(MeshB *m, const V3 c[8], Color top, Color side) {
    mb_quad(m, c[4], c[5], c[6], c[7], top, vadd(c[4], v3(0, 10, 0)));
    mb_quad(m, c[3], c[2], c[1], c[0], side, vadd(c[0], v3(0, -10, 0)));
    for (int k = 0; k < 4; k++) {
        int a = k, b = (k + 1) % 4;
        V3 mid = vscale(vadd(vadd(c[a], c[b]), vadd(c[a + 4], c[b + 4])), 0.25f), ctr = v3(0, 0, 0);
        for (int q = 0; q < 8; q++) ctr = vadd(ctr, vscale(c[q], 0.125f));
        mb_quad(m, c[a], c[b], c[b + 4], c[a + 4], side, vadd(mid, vscale(vsub(mid, ctr), 4.0f)));
    }
}

static Model wreck[MAX_STATIONS];
static int hasWreck[MAX_STATIONS];
static float burnT[MAX_STATIONS];          // seconds of fire left

// What a blown station leaves: a scorched forecourt, the canopy down across it, black stubs of the pumps
// and pillars, and the sign's board on the ground.
static void build_wreck(int st, unsigned seed) {
    MeshB m = {0};
    float cx = STATION_X[st], z0 = ST_ISLAND_Z, g = lth(cx, z0);
    unsigned r = seed * 2654435761u + 77u;
    #define WR() ((r = r * 1664525u + 1013904223u) >> 8) / 16777216.0f
    Color soot = {40, 38, 36, 255}, char1 = {128, 124, 118, 255}, char2 = {88, 84, 80, 255}, burnt = {150, 74, 30, 255};
    for (int k = 0; k < 14; k++) {                         // scorch: dark patches over the forecourt
        float x = cx + (WR() - 0.5f) * 26.0f, z = z0 + (WR() - 0.5f) * 16.0f, a = 3.0f + 5.0f * WR(), b = 2.0f + 4.0f * WR();
        float y = g + 0.04f + 0.002f * k;
        mb_quad(&m, v3(x - a, y, z - b), v3(x + a, y, z - b), v3(x + a, y, z + b), v3(x - a, y, z + b), k & 1 ? soot : (Color){48, 44, 40, 255}, v3(x, y + 10, z));
    }
    // The canopy, down: its south edge on the ground, its north edge propped on the stumps.
    float x0 = cx - 13.0f, x1 = cx + 12.5f, za = z0 - 8.0f, zb = z0 + 8.5f, lo = g + 0.35f, hi = g + 2.4f, t = 0.8f, tw = 0.6f * (WR() - 0.5f);
    V3 c[8] = {v3(x0, lo, za), v3(x1, lo + tw, za), v3(x1, hi + tw, zb), v3(x0, hi, zb),
               v3(x0, lo + t, za), v3(x1, lo + tw + t, za), v3(x1, hi + tw + t, zb), v3(x0, hi + t, zb)};
    obox(&m, c, char1, burnt);
    for (int k = 0; k < 10; k++) {                          // sooty streaks across its top
        float u0 = WR(), u1 = fminf(1.0f, u0 + 0.1f + 0.2f * WR()), v0 = WR(), v1 = fminf(1.0f, v0 + 0.1f + 0.3f * WR());
        #define CP(u, v) vadd(vadd(c[4], vscale(vsub(c[5], c[4]), u)), vscale(vsub(c[7], c[4]), v))
        V3 a = CP(u0, v0), b = CP(u1, v0), d = CP(u1, v1), e = CP(u0, v1);
        V3 up = v3(0, 0.02f, 0);
        mb_quad(&m, vadd(a, up), vadd(b, up), vadd(d, up), vadd(e, up), k & 1 ? soot : char2, vadd(a, v3(0, 10, 0)));
        #undef CP
    }
    for (int p = 0; p < STN_SIGN; p++) {                     // stumps of the pumps and pillars
        V3 q = station_part_pos(st, p);
        float h = p < STN_PILLAR0 ? 0.35f + 0.3f * WR() : 1.0f + 1.4f * WR(), wd = p < STN_PILLAR0 ? 0.35f : 0.2f;
        box_shell(&m, v3(q.x - wd, g, q.z - wd * 0.8f), v3(q.x + wd, g + 0.15f + h, q.z + wd * 0.8f), soot, (Color){24, 22, 20, 255});
    }
    V3 sq = station_part_pos(st, STN_SIGN);                  // the sign: a stub of post and the board flat on the ground
    float sg = lth(sq.x, sq.z);
    box_shell(&m, v3(sq.x - 0.15f, sg, sq.z - 0.15f), v3(sq.x + 0.15f, sg + 1.6f, sq.z + 0.15f), (Color){70, 72, 76, 255}, (Color){70, 72, 76, 255});
    box_shell(&m, v3(sq.x + 0.6f, sg, sq.z - 1.3f), v3(sq.x + 3.6f, sg + 0.35f, sq.z + 1.3f), (Color){40, 44, 60, 255}, (Color){52, 50, 56, 255});
    #undef WR
    if (hasWreck[st]) UnloadModel(wreck[st]);
    wreck[st] = mb_model(&m);
    wreck[st].materials[0].shader = post_city_shader();
    hasWreck[st] = 1;
}

static Color part_colour(int part, int k) {
    if (part < STN_PILLAR0) return k % 3 == 0 ? ST_ORANGE : ST_WHITE;
    if (part < STN_SIGN) return ST_WHITE;
    return k & 1 ? ST_NAVY : ST_ORANGE;
}

unsigned stations_update_fx(World *w, float dt) {
    unsigned blownNow = 0;
    for (int st = 0; st < NSTATIONS; st++) {
        FuelStop *S = &w->stn[st];
        float g = lth(STATION_X[st], ST_ISLAND_Z);
        for (int p = 0; p < STN_PARTS; p++) {               // a part knocked off: it leaves the city mesh in pieces
            if (!(S->goneNew & (1u << p))) continue;
            rng_blank(&partRng[st][p]);
            if (S->blastNew) continue;                         // (the blast throws these about itself)
            V3 q = station_part_pos(st, p);
            float h = p < STN_PILLAR0 ? 1.9f : p < STN_SIGN ? 5.3f : 6.0f;
            int n = p < STN_PILLAR0 ? 14 : p < STN_SIGN ? 18 : 16;
            for (int k = 0; k < n; k++)
                debris_spawn(v3(q.x + (frand() - 0.5f) * 0.6f, g + 0.3f + frand() * h, q.z + (frand() - 0.5f) * 0.6f),
                             v3((frand() - 0.5f) * 6.0f, 1.0f + 3.0f * frand(), (frand() - 0.5f) * 6.0f), 0.12f + 0.18f * frand(), part_colour(p, k));
            for (int k = 0; k < 10; k++) fx_emit(FX_SPARK, v3(q.x, g + 0.5f + frand(), q.z), frand3(5.0f), 0.3f + 0.4f * frand(), 0.1f);
            for (int k = 0; k < 8; k++) fx_emit(FX_DUST, v3(q.x, g + 0.4f, q.z), frand3(1.5f), 1.5f + frand(), 1.0f + frand());
            if (p < STN_PILLAR0)                               // a pump spills a little fuel, which catches
                for (int k = 0; k < 20; k++) fx_emit(FX_FIRE, v3(q.x + (frand() - 0.5f), g + 0.4f, q.z + (frand() - 0.5f)), v3((frand() - 0.5f) * 2, 2 + 3 * frand(), (frand() - 0.5f) * 2), 0.5f + 0.5f * frand(), 1.0f + 1.0f * frand());
        }
        S->goneNew = 0;
        if (S->blastNew) {                                   // the whole station goes up
            S->blastNew = 0; blownNow |= 1u << st;
            rng_blank(&topRng[st]);
            build_wreck(st, (unsigned)st * 31u + (unsigned)(S->blastP.x * 7.0f));
            burnT[st] = 75.0f;
            V3 o = S->blastP;
            audio_play(SND_EXPLODE, 1.0f, o.x, o.y, o.z);
            for (int k = 0; k < 260; k++) {                     // the fireball, rolling up and out
                V3 d = vnorm(v3(frand() - 0.5f, 0.2f + 0.8f * frand(), frand() - 0.5f));
                fx_emit(FX_FIRE, vadd(o, vscale(d, 2.0f * frand())), vscale(d, 6.0f + 16.0f * frand()), 0.8f + 1.4f * frand(), 3.0f + 5.0f * frand());
            }
            for (int k = 0; k < 120; k++) {
                V3 d = vnorm(v3(frand() - 0.5f, 0.4f + 0.6f * frand(), frand() - 0.5f));
                fx_emit(FX_SMOKE, vadd(o, vscale(d, 4.0f * frand())), vscale(d, 3.0f + 8.0f * frand()), 6.0f + 6.0f * frand(), 4.0f + 5.0f * frand());
            }
            for (int k = 0; k < 60; k++) fx_emit(FX_SPARK, o, frand3(22.0f), 0.6f + 0.8f * frand(), 0.12f);
            for (int k = 0; k < 160; k++) {                     // pieces of canopy, pumps and sign thrown out
                int p = k % STN_PARTS;
                V3 d = vnorm(v3(frand() - 0.5f, 0.3f + 0.7f * frand(), frand() - 0.5f));
                V3 at = v3(STATION_X[st] + (frand() - 0.5f) * 26.0f, g + 1.0f + 5.0f * frand(), ST_ISLAND_Z + (frand() - 0.5f) * 16.0f);
                debris_spawn(at, vscale(d, 6.0f + 14.0f * frand()), 0.15f + 0.35f * frand(), k < 90 ? (k & 1 ? ST_WHITE : (Color){90, 88, 86, 255}) : part_colour(p, k));
            }
        }
        if (burnT[st] > 0.0f && dt > 0.0f) {                  // the wreck burns, dying down over its last 25 s
            burnT[st] -= dt;
            float k = fminf(burnT[st] / 25.0f, 1.0f);
            float nf = dt * 70.0f * k, ns = dt * 14.0f * k;
            for (int j = (int)nf + (frand() < nf - (int)nf); j > 0; j--) {
                V3 q = station_part_pos(st, (int)(frand() * STN_PILLAR0));
                if (frand() < 0.35f) q = v3(STATION_X[st] + (frand() - 0.5f) * 22.0f, 0, ST_ISLAND_Z + (frand() - 0.5f) * 14.0f);
                fx_emit(FX_FIRE, v3(q.x + (frand() - 0.5f) * 1.6f, g + 0.4f + frand(), q.z + (frand() - 0.5f) * 1.6f), v3((frand() - 0.5f) * 1.5f, 2.5f + 3.0f * frand(), (frand() - 0.5f) * 1.5f), 0.6f + 0.7f * frand(), 1.6f + 2.2f * frand());
            }
            for (int j = (int)ns + (frand() < ns - (int)ns); j > 0; j--) {
                V3 q = station_part_pos(st, (int)(frand() * STN_PILLAR0));
                fx_emit(FX_SMOKE, v3(q.x, g + 2.0f, q.z), v3(1.0f + frand(), 3.5f + 2.5f * frand(), 0.6f * frand()), 7.0f + 6.0f * frand(), 2.5f + 2.0f * frand());
            }
        }
    }
    return blownNow;
}

void draw_station_wrecks(void) {
    for (int st = 0; st < MAX_STATIONS; st++) if (hasWreck[st]) DrawModel(wreck[st], (Vector3){0, 0, 0}, 1.0f, WHITE);
}
int station_burning(int st) { return st >= 0 && st < MAX_STATIONS && burnT[st] > 0.0f; }

void stations_fx_reset(void) {
    for (int st = 0; st < MAX_STATIONS; st++) {
        if (hasWreck[st]) UnloadModel(wreck[st]);
        hasWreck[st] = 0; burnT[st] = 0;
    }
}
