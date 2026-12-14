// Filling stations as drawn (where they are and what is solid: maps/stations.c). An unbranded look: white
// canopy with an orange and navy fascia, white pumps with orange tops and lit displays, a green-lit
// charger at each end of every island, a price sign by the highway and a small glass-fronted shop.
#include "gfx/stations.h"
#include "gfx/buildings.h"
#include "gfx/glow.h"
#include "gfx/markings.h"
#include "maps/stations.h"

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

void stations_dressing(MeshB *m, const World *w) {
    (void)w;
    for (int i = 0; i < NSTATIONS; i++) {
        float cx = STATION_X[i], g = lth(cx, ST_ISLAND_Z), z0 = ST_ISLAND_Z;
        // Islands: a raised kerb with yellow-banded bollards at the ends, two pumps, a charger at each end.
        for (int s = -1; s <= 1; s += 2) {
            float ix = cx + s * ST_ISLAND_DX;
            box_shell(m, v3(ix - ST_ISLAND_HALF, g - 0.2f, z0 - 0.7f), v3(ix + ST_ISLAND_HALF, g + 0.15f, z0 + 0.7f), (Color){196, 194, 188, 255}, (Color){184, 182, 176, 255});
            for (int p = -1; p <= 1; p += 2) pump(m, ix + p * 1.6f, z0, g + 0.15f);
            for (int e = -1; e <= 1; e += 2) {
                charger(m, ix + e * (ST_ISLAND_HALF - 0.45f), z0, g + 0.15f);
                for (int b = -1; b <= 1; b += 2) {
                    float bx = ix + e * (ST_ISLAND_HALF + 0.3f), bz = z0 + b * 0.45f;
                    box_shell(m, v3(bx - 0.08f, g, bz - 0.08f), v3(bx + 0.08f, g + 0.9f, bz + 0.08f), (Color){236, 196, 40, 255}, (Color){236, 196, 40, 255});
                }
            }
            // Pillars (solid: maps/stations.c).
            for (int e = -1; e <= 1; e += 2)
                box_shell(m, v3(cx + s * 11.5f - 0.2f, g - 0.3f, z0 + e * 6.0f - 0.2f), v3(cx + s * 11.5f + 0.2f, g + 5.3f, z0 + e * 6.0f + 0.2f), ST_WHITE, ST_WHITE);
        }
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
        // Paint: a white line round each lane and a stop line at each island end.
        Color white = {225, 225, 220, 255};
        for (int s = -1; s <= 1; s += 2) {
            float ix = cx + s * ST_ISLAND_DX;
            for (int b = -1; b <= 1; b += 2) paint_c(m, ix - 5.0f, ix + 5.0f, z0 + b * 5.1f - 0.08f, z0 + b * 5.1f + 0.08f, white);
        }
        // The price sign by the highway: a post and a board facing up and down the road, three lit price rows.
        float sx = cx - ST_HALF + 3.0f, sz = ST_Z1 - 3.0f, sg = lth(sx, sz);
        box_shell(m, v3(sx - 0.15f, sg - 0.3f, sz - 0.15f), v3(sx + 0.15f, sg + 6.0f, sz + 0.15f), ST_STEEL, ST_STEEL);
        box_shell(m, v3(sx - 0.2f, sg + 3.4f, sz - 1.3f), v3(sx + 0.2f, sg + 6.4f, sz + 1.3f), ST_NAVY, ST_NAVY);
        box_shell(m, v3(sx - 0.22f, sg + 5.5f, sz - 1.28f), v3(sx + 0.22f, sg + 6.35f, sz + 1.28f), ST_ORANGE, ST_ORANGE);
        for (int r = 0; r < 3; r++) {
            float y = sg + 3.7f + r * 0.55f;
            box_shell(&GLOW, v3(sx - 0.23f, y, sz - 0.2f), v3(sx + 0.23f, y + 0.38f, sz + 1.1f), (Color){255, 210, 120, 255}, (Color){255, 210, 120, 255});
            box_shell(m, v3(sx - 0.23f, y, sz - 1.1f), v3(sx + 0.23f, y + 0.38f, sz - 0.35f), (Color){210, 214, 220, 255}, (Color){210, 214, 220, 255});
        }
    }
}
