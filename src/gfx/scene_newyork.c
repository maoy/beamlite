// New York dressing: tower styles, street furniture, road paint.
#include "gfx/scene_newyork.h"
#include "gfx/mesh.h"
#include "gfx/buildings.h"
#include "gfx/glow.h"
#include "gfx/markings.h"
#include "gfx/scene_airport.h"
#include "gfx/trees.h"

// New York's buildings are plain boxes whose walls carry a facade style for the city shader (render.c), so a
// 150 m tower is a few dozen triangles. Tall ones step back as they rise; roofs get cornices,
// mechanical floors, masts and water tanks; street level gets canopies, awnings and shop-light.


static void build_ny_paint(MeshB *m);

// The red grandstand: eight glowing steps rising to the north.
void build_steps(MeshB *m, const Building *B) {
    Color red = {190, 26, 30, 255};
    float g = B->ground, len = B->mx.z - B->mn.z;
    for (int i = 0; i < 8; i++) {
        float z0 = B->mn.z + len * i / 8.0f, y1 = g + 0.42f * (i + 1);
        box_shell(m, v3(B->mn.x, B->mn.y, z0), v3(B->mx.x, y1, B->mx.z), red, (Color){150, 20, 24, 255});
        V3 r0 = v3(B->mn.x + 0.1f, y1 - 0.38f, z0 - 0.02f), r1 = v3(B->mx.x - 0.1f, y1 - 0.38f, z0 - 0.02f);
        V3 r2 = v3(B->mx.x - 0.1f, y1 - 0.04f, z0 - 0.02f), r3 = v3(B->mn.x + 0.1f, y1 - 0.04f, z0 - 0.02f);
        mbFlat = 1; mb_quad(&GLOW, r0, r1, r2, r3, (Color){255, 50, 50, 255}, v3((B->mn.x + B->mx.x) * 0.5f, y1, z0 + 1)); mbFlat = 0;
    }
    ground_pool(v3((B->mn.x + B->mx.x) * 0.5f, 0, B->mn.z - 3.0f), 7.0f, (Color){120, 18, 20, 255});
}

// The screen-clad wedge: a dark tower (the screens are a separate, animated mesh) with a mast on top.
void build_wedge(MeshB *m, const Building *B) {
    box_shell(m, B->mn, B->mx, (Color){42, 44, 50, 255}, (Color){36, 38, 42, 255});
    V3 c = v3((B->mn.x + B->mx.x) * 0.5f, B->mx.y, (B->mn.z + B->mx.z) * 0.5f);
    box_shell(m, v3(c.x - 0.25f, c.y, c.z - 0.25f), v3(c.x + 0.25f, c.y + 9.0f, c.z + 0.25f), (Color){120, 122, 128, 255}, (Color){120, 122, 128, 255});
    box_shell(m, v3(c.x - 1.1f, c.y + 9.0f, c.z - 1.1f), v3(c.x + 1.1f, c.y + 11.2f, c.z + 1.1f), (Color){200, 205, 215, 255}, (Color){220, 225, 235, 255});
    mbFlat = 1;
    mb_quad(&GLOW, v3(c.x - 1.15f, c.y + 9.3f, c.z - 1.15f), v3(c.x + 1.15f, c.y + 9.3f, c.z - 1.15f),
            v3(c.x + 1.15f, c.y + 10.9f, c.z - 1.15f), v3(c.x - 1.15f, c.y + 10.9f, c.z - 1.15f), (Color){230, 240, 255, 255}, c);
    mbFlat = 0;
}
// New York: crossings at every junction, lane lines and centre lines.
void build_markings_ny(MeshB *mp) {
    #define m (*mp)
    float av[NY_NAV][2];
    const float (*st)[2] = NY_ST;
    for (int i = 0; i < NY_NAV; i++) { av[i][0] = NY_AV[i][0] - NY_AV[i][1]; av[i][1] = NY_AV[i][0] + NY_AV[i][1]; }
    build_ny_paint(&m);
    for (int i = 0; i < NY_NAV; i++)
        for (int j = 0; j < NY_NST; j++) {
            for (int sd = 0; sd < 2; sd++) {
                // Crossing the street, either side of the avenue: stripes run along x.
                float bx0 = sd ? av[i][1] + 0.6f : av[i][0] - 3.6f;
                if (bx0 > -NY_GRID_X && bx0 + 3 < NY_GRID_X)
                    for (float z = st[j][0] + 0.4f; z + 0.45f < st[j][1] - 0.3f; z += 0.9f) paint_rect(&m, bx0, bx0 + 3.0f, z, z + 0.45f);
                // Crossing the avenue, either side of the street: stripes run along z.
                float bz0 = sd ? st[j][1] + 0.6f : st[j][0] - 3.6f;
                if (bz0 < CITY_Z0 + 1 || bz0 + 3 > NY_GRID_Z) continue;
                for (float x = av[i][0] + 0.4f; x + 0.45f < av[i][1] - 0.3f; x += 0.9f) paint_rect(&m, x, x + 0.45f, bz0, bz0 + 3.0f);
            }
        }
    for (int i = 0; i < NY_NAV; i++) {                  // lane lines along the avenues
        float wdt = av[i][1] - av[i][0];
        int lanes = (int)(wdt / 3.8f);
        for (int l = 1; l < lanes; l++) {
            float x = av[i][0] + wdt * l / lanes;
            for (float z = CITY_Z0 + 2; z < NY_GRID_Z - 3; z += 9) {
                int junction = 0;
                for (int j = 0; j < NY_NST; j++) if (z + 3 > st[j][0] - 4 && z < st[j][1] + 4) junction = 1;
                if (!junction && lroad(x, z) != 3) paint_rect(&m, x - 0.08f, x + 0.08f, z, z + 3.0f);
            }
        }
    }
    for (int j = 0; j < NY_NST; j++)                    // centre lines along the streets
        for (float x = -NY_GRID_X + 2; x < NY_GRID_X - 3; x += 9) {
            float zc = (st[j][0] + st[j][1]) * 0.5f;
            int junction = 0;
            for (int i = 0; i < NY_NAV; i++) if (x + 3 > av[i][0] - 4 && x < av[i][1] + 4) junction = 1;
            if (!junction && lroad(x, zc) == 2 && lroad(x + 3, zc) == 2) paint_rect(&m, x, x + 3.0f, zc - 0.08f, zc + 0.08f);
        }
    #undef m
}

// Blocks of the street grid (the same lists physics.c fills with buildings).
static const float NYBX[12][2] = {{-299, -279}, {-266, -224}, {-212, -170}, {-158, -116}, {-103, -60}, {-48, -8}, {8, 48}, {60, 103}, {116, 158}, {170, 212}, {224, 266}, {279, 299}};
static const float NYBZ[10][2] = {{14, 44}, {50, 72}, {78, 100}, {106, 124}, {132, 156}, {162, 186}, {192, 216}, {222, 246}, {252, 276}, {283, 299}};
#define NY_WALK 3.2f                            // pavement width between kerb and building line

static float nyh(float a, float b) { float s = sinf(a * 12.9898f + b * 78.233f) * 43758.5453f; return s - floorf(s); }
static int ny_walk_ok(const World *w, float x, float z) {       // on the pavement: not road, plaza, Broadway or a building
    return lroad(x, z) == 0 && broadway_dist(x, z) > BW_HALF + 1.0f && !world_point_solid(w, v3(x, 1.0f, z));
}
// One piece of street furniture at (x, z); `ax`/`az` point along the kerb.
static void ny_item(MeshB *m, int kind, float x, float z, float ax, float az, float h) {
    float g = lth(x, z);
    switch (kind) {
    case 0: {                                   // fire hydrant
        Color c = h < 0.5f ? (Color){176, 40, 32, 255} : (Color){190, 150, 30, 255};
        box_shell(m, v3(x - 0.12f, g, z - 0.12f), v3(x + 0.12f, g + 0.62f, z + 0.12f), c, c);
        box_shell(m, v3(x - 0.2f, g + 0.36f, z - 0.07f), v3(x + 0.2f, g + 0.5f, z + 0.07f), c, c);
        box_shell(m, v3(x - 0.15f, g + 0.62f, z - 0.15f), v3(x + 0.15f, g + 0.72f, z + 0.15f), scale_col(c, 0.8f), scale_col(c, 0.8f));
    } break;
    case 1: {                                   // litter bin
        Color c = {36, 62, 44, 255};
        box_shell(m, v3(x - 0.3f, g, z - 0.3f), v3(x + 0.3f, g + 0.95f, z + 0.3f), c, (Color){20, 20, 22, 255});
    } break;
    case 2: {                                   // a row of newspaper boxes
        static const Color nb[4] = {{196, 40, 36, 255}, {30, 80, 170, 255}, {230, 190, 40, 255}, {40, 130, 80, 255}};
        for (int k = 0; k < 3; k++) {
            float px = x + ax * (k - 1) * 0.55f, pz = z + az * (k - 1) * 0.55f;
            Color c = nb[(int)(h * 40 + k) % 4];
            box_shell(m, v3(px - 0.22f, g + 0.25f, pz - 0.22f), v3(px + 0.22f, g + 1.15f, pz + 0.22f), c, scale_col(c, 0.8f));
            box_shell(m, v3(px - 0.05f, g, pz - 0.05f), v3(px + 0.05f, g + 0.25f, pz + 0.05f), (Color){40, 40, 44, 255}, (Color){40, 40, 44, 255});
        }
    } break;
    case 3: {                                   // mailbox
        Color c = {28, 58, 128, 255};
        box_shell(m, v3(x - 0.28f, g + 0.15f, z - 0.28f), v3(x + 0.28f, g + 1.2f, z + 0.28f), c, scale_col(c, 1.2f));
    } break;
    case 4: {                                   // street tree in a pit
        Color bark = {74, 62, 52, 255};
        box_shell(m, v3(x - 0.7f, g, z - 0.7f), v3(x + 0.7f, g + 0.06f, z + 0.7f), (Color){60, 50, 42, 255}, (Color){66, 54, 44, 255});
        box_shell(m, v3(x - 0.11f, g, z - 0.11f), v3(x + 0.11f, g + 3.0f, z + 0.11f), bark, bark);
        mb_blob(m, v3(x, g + 4.6f, z), 1.9f, 2.0f, (Color){(unsigned char)(70 + 30 * h), (unsigned char)(118 + 30 * h), 62, 255}, (unsigned)(h * 99991));
    } break;
    case 5: {                                   // parking sign on a pole
        box_shell(m, v3(x - 0.03f, g, z - 0.03f), v3(x + 0.03f, g + 2.6f, z + 0.03f), (Color){120, 122, 126, 255}, (Color){120, 122, 126, 255});
        V3 c0 = v3(x - fabsf(ax) * 0.22f - 0.02f, g + 2.0f, z - fabsf(az) * 0.22f - 0.02f), c1 = v3(x + fabsf(ax) * 0.22f + 0.02f, g + 2.6f, z + fabsf(az) * 0.22f + 0.02f);
        box_shell(m, c0, c1, h < 0.5f ? (Color){200, 40, 36, 255} : (Color){36, 110, 60, 255}, (Color){220, 220, 220, 255});
    } break;
    default: {                                  // steam stack: the orange-and-white chimney over a leaking main
        for (int k = 0; k < 6; k++) {
            Color c = k & 1 ? (Color){236, 236, 232, 255} : (Color){232, 104, 28, 255};
            box_shell(m, v3(x - 0.22f, g + k * 0.5f, z - 0.22f), v3(x + 0.22f, g + (k + 1) * 0.5f, z + 0.22f), c, c);
        }
    } break;
    }
}
const float NY_VENT[NY_VENTS][3] = {{-5.5f, 34, 1}, {6.0f, 62, 0}, {-50.5f, 90, 1}, {57.5f, 58, 0}, {22, 47, 0}, {-30, 75, 0}, {-6.0f, 118, 1}, {40, 103, 0}, {112, 66, 1}, {-108, 96, 0}};

void build_ny_street(MeshB *m, const World *w) {
    // Kerb line and furniture round every block.
    for (int i = 0; i < 12; i++)
        for (int j = 0; j < 10; j++) {
            float x0 = NYBX[i][0], x1 = NYBX[i][1], z0 = NYBZ[j][0], z1 = NYBZ[j][1];
            for (int e = 0; e < 4; e++) {
                int alongX = e < 2;
                float len = alongX ? x1 - x0 : z1 - z0;
                for (float t = 5.0f + 6.0f * nyh(i * 7.1f + e, j * 3.3f); t < len - 4.0f; t += 7.0f + 6.0f * nyh(t, i + j * 13.0f + e)) {
                    float off = 0.75f;          // from the kerb
                    float x = alongX ? x0 + t : (e == 2 ? x0 + off : x1 - off), z = alongX ? (e == 0 ? z0 + off : z1 - off) : z0 + t;
                    if (!ny_walk_ok(w, x, z)) continue;
                    float h = nyh(x * 0.37f, z * 0.73f), h2 = nyh(x * 1.7f + 3.0f, z * 0.21f);
                    int kind = h < 0.30f ? 4 : h < 0.42f ? 0 : h < 0.58f ? 1 : h < 0.68f ? 2 : h < 0.76f ? 3 : h < 0.90f ? 5 : -1;
                    if (kind < 0) continue;
                    if (kind == 4 && fabsf(x - TS_X) < 70 && fabsf(z - TS_Z) < 45) kind = 1;       // no trees in the square itself
                    ny_item(m, kind, x, z, alongX ? 1.0f : 0.0f, alongX ? 0.0f : 1.0f, h2);
                }
            }
        }
    for (int k = 0; k < NY_VENTS; k++) if (NY_VENT[k][2] > 0.5f) ny_item(m, 6, NY_VENT[k][0], NY_VENT[k][1], 1, 0, 0);
    // Subway entrances by the square: green railings round a stairwell, a globe lamp on each newel.
    const float sub[3][3] = {{-11.5f, 55.5f, 1}, {11.5f, 82.5f, -1}, {-51.5f, 54.0f, 1}};
    for (int k = 0; k < 3; k++) {
        float x = sub[k][0], z = sub[k][1], g = lth(x, z);
        Color grn = {30, 84, 58, 255}, dark = {22, 22, 24, 255};
        if (!ny_walk_ok(w, x, z)) continue;
        box_shell(m, v3(x - 0.75f, g + 0.01f, z - 2.2f), v3(x + 0.75f, g + 0.03f, z + 2.2f), dark, dark);
        box_shell(m, v3(x - 0.85f, g, z - 2.3f), v3(x - 0.75f, g + 1.1f, z + 2.3f), grn, grn);
        box_shell(m, v3(x + 0.75f, g, z - 2.3f), v3(x + 0.85f, g + 1.1f, z + 2.3f), grn, grn);
        float zb = z + sub[k][2] * 2.25f;
        box_shell(m, v3(x - 0.85f, g, zb - 0.05f), v3(x + 0.85f, g + 1.1f, zb + 0.05f), grn, grn);
        for (int sd = -1; sd <= 1; sd += 2) {
            float px = x + sd * 0.8f, pz = z - sub[k][2] * 2.3f;
            box_shell(m, v3(px - 0.06f, g, pz - 0.06f), v3(px + 0.06f, g + 2.5f, pz + 0.06f), grn, grn);
            mbFlat = 1; box_shell(&GLOW, v3(px - 0.17f, g + 2.5f, pz - 0.17f), v3(px + 0.17f, g + 2.84f, pz + 0.17f), sd < 0 ? (Color){90, 255, 130, 255} : (Color){255, 240, 210, 255}, (Color){255, 240, 210, 255}); mbFlat = 0;
        }
    }
}

// Kerbs, manholes and steam grates painted on the roads.
static void build_ny_paint(MeshB *m) {
    Color kerb = {168, 166, 160, 255}, iron = {40, 40, 42, 255};
    for (int i = 0; i < 12; i++)
        for (int j = 0; j < 10; j++) {
            float x0 = NYBX[i][0], x1 = NYBX[i][1], z0 = NYBZ[j][0], z1 = NYBZ[j][1];
            paint_c(m, x0, x1, z0, z0 + 0.18f, kerb); paint_c(m, x0, x1, z1 - 0.18f, z1, kerb);
            paint_c(m, x0, x0 + 0.18f, z0, z1, kerb); paint_c(m, x1 - 0.18f, x1, z0, z1, kerb);
        }
    for (int a = 0; a < NY_NAV; a++)
        for (float z = 20; z < NY_GRID_Z - 6; z += 23) {
            float x = NY_AV[a][0] + (nyh(a, z) - 0.5f) * NY_AV[a][1];
            if (lroad(x, z) != 2) continue;
            paint_c(m, x - 0.42f, x + 0.42f, z - 0.42f, z + 0.42f, iron);
            paint_c(m, x - 0.30f, x + 0.30f, z - 0.30f, z + 0.30f, (Color){58, 58, 60, 255});
        }
    for (int k = 0; k < NY_VENTS; k++) {
        float x = NY_VENT[k][0], z = NY_VENT[k][1];
        paint_c(m, x - 0.5f, x + 0.5f, z - 0.5f, z + 0.5f, iron);
    }
}
