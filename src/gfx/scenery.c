// The airport's distant woods, villages and roads (not solid).
#include "gfx/scenery.h"
#include "gfx/mesh.h"
#include "gfx/terrain_mesh.h"
#include "gfx/buildings.h"
#include "gfx/trees.h"
#include "core/clock.h"

// The airport's outlying land, dressed for the view from the air: woods, hill villages with tiled
// roofs and the roads that wind out to them. None of it is solid; it stands on the coarse terrain
// sheet, well outside the area you can reach in a hurry.
#define SC_VILLAGES 8
#define SC_ROADPTS 4000
Model scTrees[8], scTown, scRoads;
int nScTrees, hasScenery;
static float scVil[SC_VILLAGES][2], scRoad[SC_ROADPTS][2];
static int nScVil, nScRoad;
static unsigned scRng;
static float sc_rnd(void) { scRng = scRng * 1664525u + 1013904223u; return (scRng >> 8) / 16777216.0f; }
static float sc_range(float a, float b) { return a + (b - a) * sc_rnd(); }
static float sc_ground(float x, float z) { return fine_terrain(x, z, 0) ? lth(x, z) : coarse_height(x, z); }

// A house: plastered walls sunk into the slope, and a pitched tile roof along its longer side.
static void sc_house(MeshB *m, float cx, float cz, float yaw, float w, float d, float h, Color wall, Color roof) {
    float c = cosf(yaw), s = sinf(yaw), base = 1e9f;
    V3 q[4], e[4];
    for (int i = 0; i < 4; i++) {
        float lx = (i == 0 || i == 3 ? -0.5f : 0.5f) * w, lz = (i < 2 ? -0.5f : 0.5f) * d;
        q[i] = v3(cx + lx * c - lz * s, 0, cz + lx * s + lz * c);
        e[i] = v3(cx + (lx * c - lz * s) * 1.08f, 0, cz + (lx * s + lz * c) * 1.08f);     // eaves
        base = fminf(base, sc_ground(q[i].x, q[i].z));
    }
    float top = base + h, ridge = top + 0.32f * d;
    V3 ctr = v3(cx, base + h * 0.5f, cz);
    for (int i = 0; i < 4; i++) {
        V3 a = q[i], b = q[(i + 1) % 4];
        m->style = WALL_STUCCO; mb_quad(m, v3(a.x, base - 7, a.z), v3(b.x, base - 7, b.z), v3(b.x, top, b.z), v3(a.x, top, a.z), wall, ctr); m->style = 0;
    }
    V3 r0 = v3((e[0].x + e[3].x) * 0.5f, ridge, (e[0].z + e[3].z) * 0.5f), r1 = v3((e[1].x + e[2].x) * 0.5f, ridge, (e[1].z + e[2].z) * 0.5f);
    for (int i = 0; i < 4; i++) e[i].y = top - 0.15f;
    m->style = WALL_TILE;
    mb_quad(m, e[0], e[1], r1, r0, roof, ctr);
    mb_quad(m, e[3], e[2], r1, r0, roof, ctr);
    m->style = WALL_STUCCO;
    mb_tri(m, v3(q[0].x, top, q[0].z), v3(q[3].x, top, q[3].z), r0, wall, ctr);
    mb_tri(m, v3(q[1].x, top, q[1].z), v3(q[2].x, top, q[2].z), r1, wall, ctr);
    m->style = 0;
}
static float sc_road_dist2(float x, float z) {
    float best = 1e12f;
    for (int i = 0; i < nScRoad; i++) { float dx = x - scRoad[i][0], dz = z - scRoad[i][1], d = dx * dx + dz * dz; if (d < best) best = d; }
    return best;
}
static void sc_flush_trees(MeshB *m) {
    if (m->n && nScTrees < 8) scTrees[nScTrees++] = mb_model(m);
    else if (m->v) { MemFree(m->v); MemFree(m->c); }
    memset(m, 0, sizeof *m);
}

void build_scenery(const World *w) {
    if (hasScenery) { for (int i = 0; i < nScTrees; i++) UnloadModel(scTrees[i]); UnloadModel(scTown); UnloadModel(scRoads); }
    hasScenery = 0; nScTrees = 0; nScVil = 0; nScRoad = 0;
    (void)w;
    scRng = 20261116u;

    // Village sites: gentle dry land, a mix of coast and hill, well apart.
    for (int t = 0; t < 40000 && nScVil < SC_VILLAGES; t++) {
        float r = sc_range(650, 2700), a = sc_range(0, 6.2831853f), x = r * cosf(a), z = r * sinf(a);
        float sd = lsea(x, z);
        if (sd > -90.0f || fine_terrain(x, z, -350.0f)) continue;
        if ((nScVil % 2 == 0) != (sd > -520.0f)) continue;                 // alternate: by the water, then inland
        int ok = 1;
        for (int k = 0; k < 9 && ok; k++) {
            float px = x + (k % 3 - 1) * 90.0f, pz = z + (k / 3 - 1) * 90.0f;
            if (lth(px, pz) < AP_SEA_Y + 3.0f || lsea(px, pz) > -40.0f || terrain_normal(px, pz).y < 0.955f) ok = 0;
        }
        for (int k = 0; k < nScVil && ok; k++) if (hypotf(x - scVil[k][0], z - scVil[k][1]) < 800.0f) ok = 0;
        if (!ok) continue;
        scVil[nScVil][0] = x; scVil[nScVil][1] = z; nScVil++;
    }

    // Roads: from the ends of the field's own roads out to each village, wandering as hill roads do.
    MeshB rm = {0};
    static const float START[3][2] = {{-299, 0}, {299, 0}, {0, -299}};
    Color tar = {74, 74, 78, 255}, verge = {150, 140, 112, 255};
    for (int v = 0; v < nScVil; v++) {
        int s = 0;
        for (int k = 1; k < 3; k++) if (hypotf(scVil[v][0] - START[k][0], scVil[v][1] - START[k][1]) < hypotf(scVil[v][0] - START[s][0], scVil[v][1] - START[s][1])) s = k;
        float ax = START[s][0], az = START[s][1], bx = scVil[v][0], bz = scVil[v][1], len = hypotf(bx - ax, bz - az);
        float nx = -(bz - az) / len, nz = (bx - ax) / len, amp = 0.10f * len, ph = sc_range(0, 6.28f);
        int steps = (int)(len / 7.0f), waves = 2 + (int)(len / 700.0f);
        V3 pl = {0}, pr = {0}, vl = {0}, vr = {0}; int have = 0;
        for (int i = 0; i <= steps; i++) {
            float t = (float)i / steps, env = sinf(PI * t);
            float off = env * (amp * sinf(PI * waves * t) + 0.25f * amp * sinf(PI * (3 * waves + 1) * t + ph));
            float t2 = fminf(t + 0.002f, 1.0f), env2 = sinf(PI * t2);
            float off2 = env2 * (amp * sinf(PI * waves * t2) + 0.25f * amp * sinf(PI * (3 * waves + 1) * t2 + ph));
            float x = ax + (bx - ax) * t + nx * off, z = az + (bz - az) * t + nz * off;
            float dx = (bx - ax) * (t2 - t) + nx * (off2 - off), dz = (bz - az) * (t2 - t) + nz * (off2 - off), dl = hypotf(dx, dz);
            if (dl < 1e-6f) { dx = bx - ax; dz = bz - az; dl = len; }
            float sx = -dz / dl, sz = dx / dl;
            if (lsea(x, z) > -10.0f || lth(x, z) < AP_SEA_Y + 0.8f || fine_terrain(x, z, 0.5f)) { have = 0; continue; }
            if (nScRoad < SC_ROADPTS) { scRoad[nScRoad][0] = x; scRoad[nScRoad][1] = z; nScRoad++; }
            V3 l = v3(x + sx * 3.4f, 0, z + sz * 3.4f), r = v3(x - sx * 3.4f, 0, z - sz * 3.4f), l2 = v3(x + sx * 5.2f, 0, z + sz * 5.2f), r2 = v3(x - sx * 5.2f, 0, z - sz * 5.2f);
            l.y = sc_ground(l.x, l.z) + 0.45f; r.y = sc_ground(r.x, r.z) + 0.45f; l2.y = sc_ground(l2.x, l2.z) + 0.25f; r2.y = sc_ground(r2.x, r2.z) + 0.25f;
            if (have) {
                V3 below = v3(x, l.y - 50, z);
                mb_quad(&rm, vl, vr, r2, l2, verge, below);
                mb_quad(&rm, pl, pr, r, l, tar, below);
            }
            pl = l; pr = r; vl = l2; vr = r2; have = 1;
        }
    }
    scRoads = mb_model(&rm);
    scRoads.materials[0].shader = post_terrain_shader();

    // The villages: houses packed along two street directions around a church tower.
    MeshB tm = {0};
    static const Color WALLS[5] = {{232, 220, 196, 255}, {238, 234, 226, 255}, {224, 190, 138, 255}, {226, 196, 176, 255}, {214, 206, 184, 255}};
    static const Color ROOFS[3] = {{198, 100, 62, 255}, {182, 88, 58, 255}, {208, 122, 78, 255}};
    for (int v = 0; v < nScVil; v++) {
        float cx = scVil[v][0], cz = scVil[v][1], ang = sc_range(0, 3.14f), R = sc_range(85, 130);
        static float hx[80], hz[80]; int nh = 0;
        for (int t = 0; t < 900 && nh < 64; t++) {
            float rr = R * sqrtf(sc_rnd()) , a = sc_range(0, 6.2831853f), x = cx + rr * cosf(a), z = cz + rr * sinf(a);
            int ok = lsea(x, z) < -25.0f && lth(x, z) > AP_SEA_Y + 2.0f && sc_road_dist2(x, z) > 9.0f * 9.0f;
            for (int k = 0; k < nh && ok; k++) if (hypotf(x - hx[k], z - hz[k]) < 13.5f) ok = 0;
            if (!ok) continue;
            hx[nh] = x; hz[nh] = z; nh++;
            float wd = sc_range(8, 13), dp = sc_range(6.5f, 9), ht = 3.2f * (1 + (int)(sc_rnd() * 2.6f)) + 0.6f;
            sc_house(&tm, x, z, ang + (sc_rnd() < 0.5f ? 0 : PI / 2) + sc_range(-0.08f, 0.08f), wd, dp, ht, WALLS[(int)(sc_rnd() * 5) % 5], ROOFS[(int)(sc_rnd() * 3) % 3]);
        }
        sc_house(&tm, cx, cz, ang, 6, 6, 19, WALLS[1], ROOFS[1]);                    // the bell tower
        sc_house(&tm, cx + 9 * cosf(ang), cz + 9 * sinf(ang), ang, 16, 9, 8, WALLS[0], ROOFS[0]);
    }
    scTown = mb_model(&tm);
    scTown.materials[0].shader = post_city_shader();
    if (clockScripted) for (int v = 0; v < nScVil; v++) printf("village %d at x %.0f z %.0f, ground %.0f m\n", v, scVil[v][0], scVil[v][1], lth(scVil[v][0], scVil[v][1]));

    // Trees: thick where the woodland mask is, a scatter elsewhere. One lumpy crown each.
    MeshB m = {0};
    static const Color LEAF[4] = {{46, 82, 38, 255}, {56, 94, 42, 255}, {40, 72, 36, 255}, {66, 102, 46, 255}};
    const float R = 2700.0f, STEP = 14.5f;
    for (float gz = -R; gz < R; gz += STEP)
    for (float gx = -R; gx < R; gx += STEP) {
        float x = gx + sc_range(0, STEP), z = gz + sc_range(0, STEP), pick = sc_rnd(), size = sc_range(0.75f, 1.3f);
        unsigned seed = (unsigned)(sc_rnd() * 65536.0f);
        if (x * x + z * z > R * R || fine_terrain(x, z, -6.0f)) continue;
        float sd = lsea(x, z);
        if (sd > -14.0f || lth(x, z) < AP_SEA_Y + 1.2f) continue;
        float f = forest_mask(x, z);
        if (pick > f * 0.92f + 0.035f) continue;
        int skip = sc_road_dist2(x, z) < 10.0f * 10.0f;
        for (int k = 0; k < nScVil && !skip; k++) { float d = hypotf(x - scVil[k][0], z - scVil[k][1]); if (d < 150.0f && sc_hash((int)x, (int)z) > 0.12f) skip = 1; }
        if (skip) continue;
        float y = sc_ground(x, z), rx = 5.6f * size, ry = 4.0f * size;
        Color leaf = LEAF[seed % 4];
        mb_blob(&m, v3(x, y + ry * 0.95f, z), rx, ry, leaf, seed);
        if (m.n > 240000) sc_flush_trees(&m);
    }
    sc_flush_trees(&m);
    hasScenery = 1;
}
