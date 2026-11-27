// LaGuardia dressing: concourses, rotunda, jet bridges and runway paint.
#include "gfx/scene_lga.h"
#include "gfx/mesh.h"
#include "gfx/buildings.h"
#include "gfx/glow.h"
#include "gfx/props.h"
#include "gfx/scene_airport.h"

// A concourse: a long glass pier of gates running north off a terminal, under a shallow barrel roof.
void build_concourse(MeshB *m, const Building *B) {
    bseed = B->seed;
    Color frame = {214, 216, 220, 255}, roof = {176, 180, 186, 255}, glass = {52, 70, 90, 255};
    box_mat(m, B->mn, B->mx, frame, roof, WALL_CONCRETE);
    float H = B->mx.y - B->ground, len = B->mx.z - B->mn.z, wdt = B->mx.x - B->mn.x;
    winTrim = (Color){104, 110, 118, 255}; winBars = 1;
    for (int s = 0; s <= 1; s++) {                          // the long sides: floor-to-roof glass, bay by bay
        int nc = (int)(len / 3.2f);
        for (int i = 0; i < nc; i++) window(m, B, s, i * 3.2f + 0.2f, 0.7f, 2.8f, H - 2.4f, 0.3f, glass);
    }
    int ne = (int)(wdt / 3.2f);                              // and the far end
    for (int i = 0; i < ne; i++) window(m, B, 2, i * 3.2f + 0.3f, 0.7f, 2.8f, H - 2.4f, 0.3f, glass);
    winTrim = (Color){0}; winBars = 0;
    // Barrel roof: two shallow slopes along the length, with eaves.
    float e = 0.8f, rt = B->mx.y + 2.4f, cx = 0.5f * (B->mn.x + B->mx.x);
    V3 ref = v3(cx, B->mx.y - 2, 0.5f * (B->mn.z + B->mx.z));
    mbStyle = WALL_METAL;
    mb_quad(m, v3(B->mn.x - e, B->mx.y, B->mn.z), v3(B->mn.x - e, B->mx.y, B->mx.z + e), v3(cx, rt, B->mx.z + e), v3(cx, rt, B->mn.z), roof, ref);
    mb_quad(m, v3(B->mx.x + e, B->mx.y, B->mn.z), v3(B->mx.x + e, B->mx.y, B->mx.z + e), v3(cx, rt, B->mx.z + e), v3(cx, rt, B->mn.z), roof, ref);
    mbStyle = 0;
    mb_tri(m, v3(B->mn.x - e, B->mx.y, B->mx.z + e), v3(B->mx.x + e, B->mx.y, B->mx.z + e), v3(cx, rt, B->mx.z + e), frame, ref);
}

// The Marine Air Terminal: a round Art Deco hall in buff brick, a band of blue-and-gold terracotta
// (flying fish) under the parapet, tall windows all round, a smaller drum and a shallow dome on top.
void build_rotunda(MeshB *m, const Building *B) {
    const int N = 28;
    float cx = 0.5f * (B->mn.x + B->mx.x), cz = 0.5f * (B->mn.z + B->mx.z), R = 0.5f * (B->mx.x - B->mn.x);
    float g = B->ground, top = B->mx.y, lo = B->mn.y;
    Color wall = {222, 206, 172, 255}, band = {34, 66, 112, 255}, gold = {214, 170, 70, 255}, glass = {52, 68, 86, 255}, roof = {120, 126, 120, 255};
    V3 ctr = v3(cx, g + 4, cz);
    #define RP(k, r, y) v3(cx + (r) * cosf(6.2831853f * (k) / N), (y), cz + (r) * sinf(6.2831853f * (k) / N))
    for (int k = 0; k < N; k++) {
        mbStyle = WALL_BRICK;
        mb_quad(m, RP(k, R, lo), RP(k + 1, R, lo), RP(k + 1, R, top), RP(k, R, top), wall, ctr);
        mbStyle = 0;
        float a0 = k + 0.22f, a1 = k + 0.78f;                // a tall window in every bay, two storeys
        mbStyle = WALL_GLASS;
        mb_quad(m, RP(a0, R + 0.04f, g + 1.2f), RP(a1, R + 0.04f, g + 1.2f), RP(a1, R + 0.04f, top - 4.2f), RP(a0, R + 0.04f, top - 4.2f), glass, ctr);
        mbStyle = 0;
        mb_quad(m, RP(k, R + 0.08f, top - 3.4f), RP(k + 1, R + 0.08f, top - 3.4f), RP(k + 1, R + 0.08f, top - 1.6f), RP(k, R + 0.08f, top - 1.6f), (k & 1) ? band : scale_col(band, 0.85f), ctr);
        mb_quad(m, RP(k, R + 0.1f, top - 1.6f), RP(k + 1, R + 0.1f, top - 1.6f), RP(k + 1, R + 0.1f, top - 1.35f), RP(k, R + 0.1f, top - 1.35f), gold, ctr);
        mb_quad(m, RP(k, R + 0.1f, top - 3.65f), RP(k + 1, R + 0.1f, top - 3.65f), RP(k + 1, R + 0.1f, top - 3.4f), RP(k, R + 0.1f, top - 3.4f), gold, ctr);
        // The upper drum and its dome.
        float r2 = R * 0.55f;
        mbStyle = WALL_BRICK;
        mb_quad(m, RP(k, r2, top), RP(k + 1, r2, top), RP(k + 1, r2, top + 4.0f), RP(k, r2, top + 4.0f), wall, v3(cx, top + 2, cz));
        mbStyle = 0;
        mb_quad(m, RP(k + 0.25f, r2 + 0.04f, top + 1.2f), RP(k + 0.75f, r2 + 0.04f, top + 1.2f), RP(k + 0.75f, r2 + 0.04f, top + 3.0f), RP(k + 0.25f, r2 + 0.04f, top + 3.0f), glass, v3(cx, top + 2, cz));
        mb_tri(m, RP(k, R, top), RP(k + 1, R, top), RP(k + 1, r2, top), roof, v3(cx, top - 5, cz));
        mb_tri(m, RP(k, R, top), RP(k + 1, r2, top), RP(k, r2, top), roof, v3(cx, top - 5, cz));
        mb_tri(m, RP(k, r2, top + 4.0f), RP(k + 1, r2, top + 4.0f), v3(cx, top + 6.5f, cz), roof, v3(cx, top - 5, cz));
    }
    #undef RP
    // Entrance on the south side: a portal and a lamp either side.
    float zf = cz - R;
    box_shell(m, v3(cx - 4.5f, g, zf - 3.0f), v3(cx + 4.5f, g + 5.2f, zf + 1.0f), wall, wall);
    box_shell(m, v3(cx - 2.2f, g, zf - 3.05f), v3(cx + 2.2f, g + 3.6f, zf - 2.9f), (Color){70, 54, 38, 255}, (Color){70, 54, 38, 255});
    box_shell(m, v3(cx - 4.7f, g + 5.2f, zf - 3.2f), v3(cx + 4.7f, g + 5.8f, zf + 1.0f), gold, gold);
    mbFlat = 1;
    for (int sd = -1; sd <= 1; sd += 2) box_shell(&GLOW, v3(cx + sd * 3.6f - 0.25f, g + 2.6f, zf - 3.4f), v3(cx + sd * 3.6f + 0.25f, g + 3.4f, zf - 3.0f), LAMP, LAMP);
    mbFlat = 0;
    ground_pool(v3(cx, 0, zf - 6.0f), 7.0f, scale_col(LAMP, 0.35f));
}

// A jet bridge from a concourse wall out to an airliner's forward door (f: the way the airliner faces).
static void jet_bridge(MeshB *m, V3 nose, V3 f, float wallDist) {
    Color jb = {170, 174, 180, 255}, dark = {90, 92, 96, 255};
    V3 left = v3(f.z, 0, -f.x);
    float g = nose.y - 0.35f;
    V3 a = vadd(vadd(nose, vscale(f, wallDist)), vscale(left, 6.0f)), b = vadd(vsub(nose, vscale(f, 2.5f)), vscale(left, 6.0f));
    box_shell(m, v3(fminf(a.x, b.x) - 1.3f * fabsf(left.x), g + 3.6f, fminf(a.z, b.z) - 1.3f * fabsf(left.z)),
              v3(fmaxf(a.x, b.x) + 1.3f * fabsf(left.x), g + 6.2f, fmaxf(a.z, b.z) + 1.3f * fabsf(left.z)), jb, jb);
    V3 c = vadd(vsub(nose, vscale(f, 2.5f)), vscale(left, 1.9f)), d = vadd(vsub(nose, vscale(f, 6.5f)), vscale(left, 6.0f));
    box_shell(m, v3(fminf(c.x, d.x), g + 3.4f, fminf(c.z, d.z)), v3(fmaxf(c.x, d.x), g + 6.0f, fmaxf(c.z, d.z)), jb, jb);
    box_shell(m, v3(b.x - 0.6f, g, b.z - 0.6f), v3(b.x + 0.6f, g + 3.6f, b.z + 0.6f), dark, jb);
}

void build_lga_extras(MeshB *m, const World *w) {
    for (int i = 0; i < w->nplanes; i++) {                  // jet bridges to the airliners at the gates
        const Plane *P = &w->planes[i];
        if (P->kind != AC_AIRLINER || region_at(P->x, P->z) != REG_LGA) continue;
        float px = P->x - rgX, pz = P->z - rgZ;
        jet_bridge(m, v3(px, lth(px, pz), pz), v3(-P->dx, 0, -P->dz), 6.0f);
    }
    const float masts[][2] = {{-55, 221}, {40, 221}, {105, 221}, {250, 218}, {320, 216}, {450, 216}, {510, 290}, {-250, 222}, {-390, 424}, {-300, 300}};
    for (int i = 0; i < (int)(sizeof masts / sizeof masts[0]); i++) flood_mast(m, masts[i][0], masts[i][1]);
    {   // a windsock by the runway crossing
        float x = 664, z = 420, g = lth(x, z);
        Color pole = {120, 124, 130, 255}, sock = {240, 110, 30, 255}, white = {235, 235, 235, 255};
        box_shell(m, v3(x - 0.06f, g, z - 0.06f), v3(x + 0.06f, g + 6.0f, z + 0.06f), pole, pole);
        for (int k = 0; k < 5; k++) {
            float z0 = z + 0.1f + k * 0.62f, r0 = 0.42f - k * 0.06f;
            box_shell(m, v3(x - r0, g + 5.85f - r0, z0), v3(x + r0, g + 5.85f + r0, z0 + 0.62f), k & 1 ? white : sock, k & 1 ? white : sock);
        }
    }
    bseed = 4242u;                                           // cars in the car parks
    const float parks[3][4] = {{-160, -40, 96, 150}, {40, 200, 96, 150}, {280, 440, 96, 150}};
    for (int p = 0; p < 3; p++)
        for (float z0 = parks[p][2] + 0.6f; z0 + 4.6f < parks[p][3]; z0 += 13.0f)
            for (float x = parks[p][0] + 1.6f; x < parks[p][1] - 1.6f; x += 2.6f) {
                if (brnd() < 0.35f) continue;
                float g = lth(x, z0 + 2);
                Color c = scale_col(LIVERY[(int)(brnd() * 6)], 0.6f + 0.5f * brnd());
                if (brnd() < 0.4f) c = (Color){(unsigned char)(170 + 60 * brnd()), (unsigned char)(170 + 60 * brnd()), (unsigned char)(175 + 60 * brnd()), 255};
                box_shell(m, v3(x - 0.85f, g + 0.25f, z0 + 0.3f), v3(x + 0.85f, g + 0.95f, z0 + 4.4f), c, c);
                box_shell(m, v3(x - 0.75f, g + 0.95f, z0 + 1.4f), v3(x + 0.75f, g + 1.45f, z0 + 3.4f), (Color){45, 55, 68, 255}, c);
            }
    // Airfield lighting: runway edges white, thresholds green, taxiway edges blue, approach bars to 13.
    mbFlat = 1;
    #define LIGHT(x, z, col) box_shell(&GLOW, v3((x) - 0.18f, lth(x, z) + 0.05f, (z) - 0.18f), v3((x) + 0.18f, lth(x, z) + 0.4f, (z) + 0.18f), col, col)
    const Color WH = {255, 250, 230, 255}, GR = {60, 255, 120, 255}, BL = {60, 110, 255, 255};
    for (float x = LG_R1_X0 + 2; x <= LG_R1_X1 - 2; x += 30) { LIGHT(x, LG_R1_Z0 + 0.6f, WH); LIGHT(x, LG_R1_Z1 - 0.6f, WH); }
    for (float z = LG_R1_Z0 + 1; z <= LG_R1_Z1 - 1; z += 2.5f) { LIGHT(LG_R1_X0 + 0.6f, z, GR); LIGHT(LG_R1_X1 - 0.6f, z, GR); }
    for (float z = LG_R2_Z0 + 2; z <= LG_R2_Z1 - 2; z += 30) { if (z > LG_R1_Z0 - 2 && z < LG_R1_Z1 + 2) continue; LIGHT(LG_R2_X0 + 0.6f, z, WH); LIGHT(LG_R2_X1 - 0.6f, z, WH); }
    for (float x = LG_R2_X0 + 1; x <= LG_R2_X1 - 1; x += 2.5f) { LIGHT(x, LG_R2_Z0 + 0.6f, GR); LIGHT(x, LG_R2_Z1 - 0.6f, GR); }
    for (float x = LG_TWA_X0 + 2; x <= LG_TWA_X1 - 2; x += 25) { LIGHT(x, LG_TWA_Z0 - 0.6f, BL); LIGHT(x, LG_TWA_Z1 + 0.6f, BL); }
    for (float z = LG_TWB_Z0 + 2; z <= LG_TWA_Z0 - 2; z += 25) { LIGHT(LG_TWB_X0 - 0.6f, z, BL); LIGHT(LG_TWB_X1 + 0.6f, z, BL); }
    for (float x = LG_R1_X0 - 8; x > LG_R1_X0 - 120; x -= 9)
        for (float dz = -4; dz <= 4; dz += 2) LIGHT(x, 0.5f * (LG_R1_Z0 + LG_R1_Z1) + dz, WH);
    #undef LIGHT
    mbFlat = 0;
}

// A 7-segment digit read by a pilot heading north (+z) or south, at (xLeft, z) its lower-left corner.
static void paint_digit_z(MeshB *m, int dgt, float xLeft, float z, int north) {
    static const unsigned char SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    const float W = 7.0f, H = 12.0f, t = 1.2f;
    const float r[7][4] = {{0, W, H - t, H}, {W - t, W, H / 2, H}, {W - t, W, 0, H / 2}, {0, W, 0, t}, {0, t, 0, H / 2}, {0, t, H / 2, H}, {0, W, H / 2 - t / 2, H / 2 + t / 2}};
    Color white = {225, 225, 220, 255};
    for (int sgm = 0; sgm < 7; sgm++) {
        if (!(SEG[dgt] >> sgm & 1)) continue;
        float u0 = r[sgm][0], u1 = r[sgm][1], v0 = r[sgm][2], v1 = r[sgm][3];
        if (north) paint_c(m, xLeft - u1, xLeft - u0, z + v0, z + v1, white);     // heading north, their right is -x
        else paint_c(m, xLeft + u0, xLeft + u1, z - v1, z - v0, white);
    }
}
void build_markings_lga(MeshB *m) {
    Color white = {225, 225, 220, 255}, yellow = {230, 190, 40, 255};
    // Runway 13/31, along x.
    float zc = 0.5f * (LG_R1_Z0 + LG_R1_Z1);
    paint_c(m, LG_R1_X0 + 1, LG_R1_X1 - 1, LG_R1_Z0 + 1.0f, LG_R1_Z0 + 1.9f, white);
    paint_c(m, LG_R1_X0 + 1, LG_R1_X1 - 1, LG_R1_Z1 - 1.9f, LG_R1_Z1 - 1.0f, white);
    for (float x = LG_R1_X0 + 40; x < LG_R1_X1 - 70; x += 50) if (x + 30 < LG_R2_X0 - 4 || x > LG_R2_X1 + 4) paint_c(m, x, x + 30, zc - 0.45f, zc + 0.45f, white);
    for (int end = 0; end < 2; end++) {
        float x0 = end ? LG_R1_X1 - 33 : LG_R1_X0 + 3;
        for (int b = 0; b < 6; b++) {
            float z = zc + 2.5f + b * 2.4f;
            paint_c(m, x0, x0 + 30, z, z + 1.5f, white);
            paint_c(m, x0, x0 + 30, 2 * zc - z - 1.5f, 2 * zc - z, white);
        }
    }
    paint_digit(m, 1, LG_R1_X0 + 40, zc - 8.0f, 1); paint_digit(m, 3, LG_R1_X0 + 40, zc + 1.0f, 1);   // "13" heading east
    paint_digit(m, 3, LG_R1_X1 - 40, zc + 8.0f, 0); paint_digit(m, 1, LG_R1_X1 - 40, zc - 1.0f, 0);   // "31" heading west
    // Runway 4/22, along z (its paint stops where it crosses 13/31).
    float xc = 0.5f * (LG_R2_X0 + LG_R2_X1);
    for (int sd = 0; sd < 2; sd++) {
        float x0 = sd ? LG_R2_X1 - 1.9f : LG_R2_X0 + 1.0f;
        paint_c(m, x0, x0 + 0.9f, LG_R2_Z0 + 1, LG_R1_Z0 - 1, white);
        paint_c(m, x0, x0 + 0.9f, LG_R1_Z1 + 1, LG_R2_Z1 - 1, white);
    }
    for (float z = LG_R2_Z0 + 40; z < LG_R2_Z1 - 70; z += 50) if (z + 30 < LG_R1_Z0 - 4 || z > LG_R1_Z1 + 4) paint_c(m, xc - 0.45f, xc + 0.45f, z, z + 30, white);
    for (int end = 0; end < 2; end++) {
        float z0 = end ? LG_R2_Z1 - 33 : LG_R2_Z0 + 3;
        for (int b = 0; b < 6; b++) {
            float x = xc + 2.5f + b * 2.4f;
            paint_c(m, x, x + 1.5f, z0, z0 + 30, white);
            paint_c(m, 2 * xc - x - 1.5f, 2 * xc - x, z0, z0 + 30, white);
        }
    }
    paint_digit_z(m, 4, xc + 3.5f, LG_R2_Z0 + 40, 1);                                                  // "4" heading north
    paint_digit_z(m, 2, xc - 8.0f, LG_R2_Z1 - 40, 0); paint_digit_z(m, 2, xc + 1.0f, LG_R2_Z1 - 40, 0);   // "22" heading south
    // Taxiways: centrelines, connectors, holding positions.
    float tz = 0.5f * (LG_TWA_Z0 + LG_TWA_Z1), tx = 0.5f * (LG_TWB_X0 + LG_TWB_X1);
    paint_c(m, LG_TWA_X0 + 2, tx, tz - 0.15f, tz + 0.15f, yellow);
    paint_c(m, tx - 0.15f, tx + 0.15f, LG_TWB_Z0 + 2, tz, yellow);
    const float cx[3] = {-366, 0, 330};
    for (int i = 0; i < 3; i++) {
        paint_c(m, cx[i] - 0.15f, cx[i] + 0.15f, tz, LG_R1_Z0, yellow);
        paint_c(m, cx[i] - 5.5f, cx[i] + 5.5f, LG_R1_Z0 - 6.0f, LG_R1_Z0 - 5.7f, yellow);
        paint_c(m, cx[i] - 5.5f, cx[i] + 5.5f, LG_R1_Z0 - 5.2f, LG_R1_Z0 - 4.9f, yellow);
    }
    const float cz[2] = {130, 306};
    for (int i = 0; i < 2; i++) {
        paint_c(m, tx, LG_R2_X0, cz[i] - 0.15f, cz[i] + 0.15f, yellow);
        paint_c(m, LG_R2_X0 - 6.0f, LG_R2_X0 - 5.7f, cz[i] - 5.5f, cz[i] + 5.5f, yellow);
        paint_c(m, LG_R2_X0 - 5.2f, LG_R2_X0 - 4.9f, cz[i] - 5.5f, cz[i] + 5.5f, yellow);
    }
    paint_c(m, LG_APRON_X0, LG_APRON_X1, LG_APRON_Z1 - 0.6f, LG_APRON_Z1 - 0.3f, yellow);   // apron edge
    for (int g = 0; g < LG_NGATES; g++) {                     // lead-in lines and stop bars at the gates
        float nx = LG_GATES[g][0], nz = LG_GATES[g][1], d = LG_GATES[g][2];
        float a = nx + d * 1.0f, b = nx + d * 48.0f;
        paint_c(m, fminf(a, b), fmaxf(a, b), nz - 0.15f, nz + 0.15f, yellow);
        paint_c(m, nx - d * 0.8f - 0.15f, nx - d * 0.8f + 0.15f, nz - 2.0f, nz + 2.0f, yellow);
    }
    const float parks[3][4] = {{-160, -40, 96, 150}, {40, 200, 96, 150}, {280, 440, 96, 150}};
    for (int p = 0; p < 3; p++)                               // car-park bays
        for (float z0 = parks[p][2] + 0.3f; z0 + 5.0f < parks[p][3]; z0 += 13.0f)
            for (float x = parks[p][0] + 0.3f; x < parks[p][1]; x += 2.6f) paint_c(m, x, x + 0.12f, z0, z0 + 5.0f, white);
}

// Lamps along the frontage road, the access roads, and the streets of Queens.
void place_lamps_lga(MeshB *m, const World *w) {
    for (float x = -455; x < 490; x += 20) if (lamp_spot_ok(w, x, LG_FRONT_Z0 - 0.7f)) street_lamp(m, x, LG_FRONT_Z0 - 0.7f, 0, 1);
    for (float z = 20; z < LG_FRONT_Z0 - 4; z += 22) {
        if (lamp_spot_ok(w, -214.7f, z)) street_lamp(m, -214.7f, z, 1, 0);
        if (lamp_spot_ok(w, 494.7f, z + 11)) street_lamp(m, 494.7f, z + 11, -1, 0);
    }
    for (float x = -400; x < 420; x += 26) {
        if (lamp_spot_ok(w, x, -61.3f)) street_lamp(m, x, -61.3f, 0, 1);
        if (lamp_spot_ok(w, x + 13, -50.7f)) street_lamp(m, x + 13, -50.7f, 0, -1);
    }
}

static void ny_box(MeshB *m, V3 mn, V3 mx, Color wall, Color roof, int style) {
    mbStyle = style; box_shell(m, mn, mx, wall, roof); mbStyle = 0;
}
// A rooftop water tank: timber staves on a steel frame, conical cap.
static void ny_tank(MeshB *m, float x, float y, float z) {
    Color steel = {70, 72, 76, 255}, wood = {112, 80, 54, 255}, cap = {58, 54, 50, 255};
    for (int i = 0; i < 4; i++) {
        float lx = x + (i & 1 ? 1.0f : -1.0f), lz = z + (i & 2 ? 1.0f : -1.0f);
        box_shell(m, v3(lx - 0.08f, y, lz - 0.08f), v3(lx + 0.08f, y + 2.2f, lz + 0.08f), steel, steel);
    }
    V3 c = v3(x, y + 3.6f, z);
    for (int k = 0; k < 10; k++) {
        float a0 = k * 0.628318f, a1 = (k + 1) * 0.628318f, r = 1.55f;
        V3 p0 = v3(x + cosf(a0) * r, y + 2.2f, z + sinf(a0) * r), p1 = v3(x + cosf(a1) * r, y + 2.2f, z + sinf(a1) * r);
        V3 q0 = vadd(p0, v3(0, 2.8f, 0)), q1 = vadd(p1, v3(0, 2.8f, 0));
        mb_quad(m, p0, p1, q1, q0, k & 1 ? wood : scale_col(wood, 0.9f), c);
        mb_tri(m, q0, q1, v3(x, y + 6.0f, z), cap, c);
        mb_tri(m, p0, p1, v3(x, y + 2.2f, z), cap, v3(x, y + 9, z));
    }
}

void build_ny_building(MeshB *m, const Building *B) {
    bseed = B->seed;
    float g = B->ground, H = B->mx.y - g, top = B->mx.y;
    V3 mn = B->mn, mx = B->mx;
    float u = brnd();
    int style = B->kind == BLD_TOWER ? (u < 0.34f ? 1 : u < 0.52f ? 4 : u < 0.68f ? 6 : u < 0.86f ? 3 : 5)
                                     : (u < 0.55f ? 2 : u < 0.85f ? 3 : 5);
    static const Color PAL[7][3] = {{{0}},
        {{96, 108, 122, 255}, {84, 96, 112, 255}, {112, 120, 130, 255}},        // steel-framed glass
        {{142, 76, 58, 255}, {118, 66, 52, 255}, {176, 150, 118, 255}},         // brick: red, brown, buff
        {{198, 190, 172, 255}, {176, 170, 158, 255}, {206, 200, 190, 255}},     // limestone
        {{58, 56, 56, 255}, {42, 46, 52, 255}, {86, 70, 54, 255}},              // dark metal, bronze
        {{152, 152, 148, 255}, {168, 164, 156, 255}, {134, 136, 138, 255}},     // concrete
        {{70, 98, 94, 255}, {64, 86, 96, 255}, {92, 104, 92, 255}}};            // green glass
    Color wall = PAL[style][(int)(brnd() * 3) % 3];
    Color trim = style == 2 ? (Color){196, 188, 172, 255} : scale_col(wall, style == 3 ? 0.86f : 1.18f), roofc = {74, 74, 78, 255};
    // Tiers: tall buildings step back (never below 52 m, so the screens around the square stay on a wall).
    float wd = mx.x - mn.x, dp = mx.z - mn.z;
    float h1 = H, h2 = H, in1 = 0, in2 = 0;
    if (H > 75 && brnd() < 0.75f) {
        h1 = fmaxf(52.0f, H * (0.48f + 0.26f * brnd()));
        in1 = fminf(1.5f + 2.2f * brnd(), fminf(wd, dp) * 0.5f - 3.5f);
        if (in1 < 1.0f) { in1 = 0; h1 = H; }
        else if (H > 115 && brnd() < 0.7f) {
            h2 = h1 + (H - h1) * (0.45f + 0.3f * brnd());
            in2 = fminf(in1 + 1.5f + 1.8f * brnd(), fminf(wd, dp) * 0.5f - 2.5f);
            if (in2 < in1 + 0.8f) { in2 = in1; h2 = H; }
        }
    }
    ny_box(m, mn, v3(mx.x, g + h1, mx.z), wall, roofc, style);
    if (h1 < H) {
        box_shell(m, v3(mn.x - 0.25f, g + h1 - 0.5f, mn.z - 0.25f), v3(mx.x + 0.25f, g + h1 + 0.25f, mx.z + 0.25f), trim, roofc);
        ny_box(m, v3(mn.x + in1, g + h1, mn.z + in1), v3(mx.x - in1, g + h2, mx.z - in1), wall, roofc, style);
        if (h2 < H) {
            box_shell(m, v3(mn.x + in1 - 0.2f, g + h2 - 0.4f, mn.z + in1 - 0.2f), v3(mx.x - in1 + 0.2f, g + h2 + 0.2f, mx.z - in1 + 0.2f), trim, roofc);
            ny_box(m, v3(mn.x + in2, g + h2, mn.z + in2), v3(mx.x - in2, top, mx.z - in2), wall, roofc, style);
        }
    }
    float in = h2 < H ? in2 : in1;                  // inset of the top tier
    V3 tn = v3(mn.x + in, top, mn.z + in), tx = v3(mx.x - in, top, mx.z - in);
    // Cornice, and a band over the shopfronts.
    box_shell(m, v3(tn.x - 0.3f, top - 0.3f, tn.z - 0.3f), v3(tx.x + 0.3f, top + 0.6f, tx.z + 0.3f), trim, roofc);
    box_shell(m, v3(mn.x - 0.14f, g + 5.15f, mn.z - 0.14f), v3(mx.x + 0.14f, g + 5.5f, mx.z + 0.14f), style == 1 || style == 4 || style == 6 ? (Color){46, 48, 52, 255} : trim, roofc);
    // Rooftop: mechanical floor, then a mast on the tall ones or a water tank on the masonry ones.
    float cx = 0.5f * (tn.x + tx.x), cz = 0.5f * (tn.z + tx.z), tw = tx.x - tn.x, td = tx.z - tn.z, ry = top + 0.6f;
    if (tw > 7 && td > 7) {
        float mh = 3.0f + 3.0f * brnd(), k = 0.22f + 0.12f * brnd();
        box_shell(m, v3(tn.x + tw * k, ry, tn.z + td * k), v3(tx.x - tw * k, ry + mh, tx.z - td * k), (Color){128, 130, 134, 255}, roofc);
        if (H > 110 && brnd() < 0.65f) {            // stepped crown and a mast with an aircraft warning light
            box_shell(m, v3(cx - tw * 0.12f, ry + mh, cz - td * 0.12f), v3(cx + tw * 0.12f, ry + mh + 5.0f, cz + td * 0.12f), trim, roofc);
            float sh = 14.0f + 22.0f * brnd();
            box_shell(m, v3(cx - 0.3f, ry + mh + 5.0f, cz - 0.3f), v3(cx + 0.3f, ry + mh + 5.0f + sh, cz + 0.3f), (Color){150, 152, 156, 255}, roofc);
            mbFlat = 1; box_shell(&GLOW, v3(cx - 0.35f, ry + mh + 5.0f + sh, cz - 0.35f), v3(cx + 0.35f, ry + mh + 5.7f + sh, cz + 0.35f), (Color){255, 40, 30, 255}, (Color){255, 40, 30, 255}); mbFlat = 0;
        } else if ((style == 2 || style == 3) && H < 85) ny_tank(m, tn.x + tw * 0.2f, ry, tn.z + td * 0.2f);
        else if (brnd() < 0.5f) box_shell(m, v3(tx.x - tw * 0.2f - 1.5f, ry, tx.z - td * 0.2f - 1.2f), v3(tx.x - tw * 0.2f, ry + 1.6f, tx.z - td * 0.2f), (Color){150, 152, 156, 255}, (Color){110, 112, 116, 255});
    }
    // Street level on the front: entrance canopy, awnings on the masonry buildings, light spilling out.
    V3 o, a, n; float len;
    facade(B, B->front, &o, &a, &n, &len);
    V3 mid = vadd(o, vscale(a, len * 0.5f));
    V3 c0 = vadd(vadd(mid, vscale(a, -2.0f)), v3(0, g + 3.9f, 0)), c1 = vadd(vadd(mid, vscale(a, 2.0f)), vscale(n, 2.2f));
    box_shell(m, v3(fminf(c0.x, c1.x), g + 3.9f, fminf(c0.z, c1.z)), v3(fmaxf(c0.x, c1.x), g + 4.15f, fmaxf(c0.z, c1.z)), (Color){40, 42, 46, 255}, (Color){60, 62, 66, 255});
    wall_lamp(m, B, B->front, len * 0.5f, 4.6f);
    if (style == 2 || style == 3)
        for (float uu = 1.0f; uu + 3.6f < len - 1.0f; uu += 4.5f) {
            if (fabsf(uu + 1.8f - len * 0.5f) < 3.6f || brnd() < 0.35f) continue;
            Color ac = SIGNS[(int)(brnd() * 5) % 5];
            ac.a = 255;
            V3 p0 = vadd(vadd(o, vscale(a, uu)), vadd(vscale(n, 0.05f), v3(0, g + 3.75f, 0))), p1 = vadd(p0, vscale(a, 3.6f));
            V3 p2 = vadd(vadd(p1, vscale(n, 1.3f)), v3(0, -0.6f, 0)), p3 = vadd(vadd(p0, vscale(n, 1.3f)), v3(0, -0.6f, 0));
            mb_quad(m, p0, p1, p2, p3, ac, v3(mid.x, g - 20, mid.z));
            mb_quad(m, p3, p2, vadd(p2, v3(0, -0.25f, 0)), vadd(p3, v3(0, -0.25f, 0)), scale_col(ac, 0.8f), vsub(mid, vscale(n, 5)));
        }
    for (float uu = 4.0f; uu < len - 2.0f; uu += 9.0f) ground_pool(vadd(vadd(o, vscale(a, uu)), vscale(n, 2.0f)), 3.6f, scale_col(WARM, 0.16f));
}
