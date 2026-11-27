// Airport dressing: terminal, tower, hangars, masts and runway paint.
#include "gfx/scene_airport.h"
#include "gfx/mesh.h"
#include "gfx/buildings.h"
#include "gfx/glow.h"

const Color LIVERY[] = {{200, 30, 40, 255}, {20, 50, 120, 255}, {0, 130, 140, 255}, {230, 110, 20, 255}, {40, 120, 60, 255}, {110, 40, 140, 255}};

// Terminal: pale walls, a glass curtain on both long faces, a canopy over the forecourt kerb.
void build_terminal(MeshB *m, const Building *B) {
    bseed = B->seed;
    box_mat(m, B->mn, B->mx, (Color){212, 214, 218, 255}, (Color){150, 154, 160, 255}, WALL_CONCRETE);
    float H = B->mx.y - B->ground, len = B->mx.x - B->mn.x;
    Color glass = {52, 70, 90, 255};
    winTrim = (Color){104, 110, 118, 255}; winBars = 1;     // aluminium frames
    for (int s = 2; s <= 3; s++) {                         // +z (airside) and -z (landside) faces
        int nc = (int)(len / 3.0f);
        for (int i = 0; i < nc; i++)
            for (float y = 0.6f; y + 3.4f < H - 2.0f; y += 4.2f) window(m, B, s, i * 3.0f + 0.15f, y, 2.7f, 3.4f, 0.22f, glass);
    }
    winTrim = (Color){0}; winBars = 0;
    for (int s = 0; s <= 1; s++) facade_rect(m, B, s, 2.0f, H - 3.0f, (B->mx.z - B->mn.z) - 4.0f, 1.6f, 0.04f, (Color){30, 90, 160, 255});
    float g = B->ground;
    box_shell(m, v3(B->mn.x - 2, g + 7.0f, B->mn.z - 4.5f), v3(B->mx.x + 2, g + 7.6f, B->mn.z), (Color){190, 194, 200, 255}, (Color){170, 174, 180, 255});
    for (float x = B->mn.x + 4; x < B->mx.x; x += 14)       // canopy columns
        box_shell(m, v3(x - 0.2f, g, B->mn.z - 4.0f), v3(x + 0.2f, g + 7.0f, B->mn.z - 3.6f), (Color){120, 124, 130, 255}, (Color){120, 124, 130, 255});
    for (float x = B->mn.x + 6; x < B->mx.x; x += 20)       // canopy downlights
        ground_pool(v3(x, 0, B->mn.z - 2.5f), 5.0f, scale_col(LAMP, 0.36f));
}

// Control tower: a concrete shaft, a wide glass cab that glows, a roof and a beacon mast.
void build_atc(MeshB *m, const Building *B) {
    float g = B->ground, top = B->mx.y, cabLo = top - 7.0f, cabHi = top - 2.5f;
    V3 c = v3((B->mn.x + B->mx.x) * 0.5f, 0, (B->mn.z + B->mx.z) * 0.5f);
    Color conc = {196, 194, 188, 255};
    box_mat(m, v3(B->mn.x + 1, B->mn.y, B->mn.z + 1), v3(B->mx.x - 1, cabLo, B->mx.z - 1), conc, conc, WALL_CONCRETE);
    box_mat(m, v3(c.x - 6, cabLo, c.z - 6), v3(c.x + 6, cabLo + 0.8f, c.z + 6), conc, conc, WALL_CONCRETE);
    box_mat(m, v3(c.x - 5.6f, cabLo + 0.8f, c.z - 5.6f), v3(c.x + 5.6f, cabHi, c.z + 5.6f), (Color){44, 58, 72, 255}, conc, WALL_GLASS);
    mbFlat = 1;
    for (int s = 0; s < 4; s++) {                           // lit cab glazing
        V3 n = s == 0 ? v3(1, 0, 0) : s == 1 ? v3(-1, 0, 0) : s == 2 ? v3(0, 0, 1) : v3(0, 0, -1);
        V3 a = v3(n.z, 0, -n.x);
        V3 base = vadd(c, vscale(n, 5.65f));
        V3 p0 = vadd(vsub(base, vscale(a, 5.2f)), v3(0, cabLo + 1.4f, 0)), p1 = vadd(vadd(base, vscale(a, 5.2f)), v3(0, cabLo + 1.4f, 0));
        mb_quad(&GLOW, p0, p1, vadd(p1, v3(0, cabHi - cabLo - 2.0f, 0)), vadd(p0, v3(0, cabHi - cabLo - 2.0f, 0)), (Color){170, 200, 225, 255}, c);
    }
    mbFlat = 0;
    box_shell(m, v3(c.x - 6.5f, cabHi, c.z - 6.5f), v3(c.x + 6.5f, cabHi + 0.8f, c.z + 6.5f), (Color){90, 92, 96, 255}, (Color){90, 92, 96, 255});
    box_shell(m, v3(c.x - 0.15f, cabHi + 0.8f, c.z - 0.15f), v3(c.x + 0.15f, top + 6.0f, c.z + 0.15f), (Color){180, 40, 40, 255}, (Color){180, 40, 40, 255});
    mbFlat = 1; box_shell(&GLOW, v3(c.x - 0.3f, top + 6.0f, c.z - 0.3f), v3(c.x + 0.3f, top + 6.6f, c.z + 0.3f), (Color){255, 40, 30, 255}, (Color){255, 40, 30, 255}); mbFlat = 0;
    (void)g;
}

// Hangar: corrugated walls, a low curved-look gable roof, huge doors with a lit gap.
void build_hangar(MeshB *m, const Building *B) {
    Color wall = {168, 172, 178, 255};
    box_mat(m, B->mn, B->mx, wall, wall, WALL_METAL);
    float H = B->mx.y - B->ground, len = B->mx.x - B->mn.x;
    for (float u = 0.6f; u < len; u += 1.2f) facade_rect(m, B, 3, u, 0.0f, 0.12f, H, 0.03f, (Color){150, 154, 160, 255});   // ribs (back)
    facade_mat(m, B, 2, 1.5f, 0.0f, len - 3.0f, H * 0.82f, 0.04f, (Color){74, 78, 86, 255}, WALL_METAL);               // doors
    for (float u = 1.5f; u < len - 1.5f; u += (len - 3.0f) / 6.0f) facade_rect(m, B, 2, u, 0.0f, 0.12f, H * 0.82f, 0.05f, (Color){50, 52, 58, 255});
    mbFlat = 1; facade_rect(&GLOW, B, 2, len * 0.5f - 2.5f, 0.0f, 5.0f, H * 0.82f - 0.2f, 0.06f, scale_col(WARM, 0.55f)); mbFlat = 0;   // doors ajar
    V3 o, a, n; float l;
    facade(B, 2, &o, &a, &n, &l);
    ground_pool(vadd(vadd(o, vscale(a, len * 0.5f)), vscale(n, 7.0f)), 9.0f, scale_col(WARM, 0.3f));
    // Roof: gable whose ridge runs front to back.
    float e = 0.5f, wt = B->mx.y, rt = B->mx.y + B->roof, cx = (B->mn.x + B->mx.x) * 0.5f;
    V3 ref = v3(cx, B->mx.y - 2, (B->mn.z + B->mx.z) * 0.5f);
    Color roofc = {130, 134, 140, 255};
    mbStyle = WALL_METAL;
    mb_quad(m, v3(B->mn.x - e, wt, B->mn.z - e), v3(B->mn.x - e, wt, B->mx.z + e), v3(cx, rt, B->mx.z + e), v3(cx, rt, B->mn.z - e), roofc, ref);
    mb_quad(m, v3(B->mx.x + e, wt, B->mn.z - e), v3(B->mx.x + e, wt, B->mx.z + e), v3(cx, rt, B->mx.z + e), v3(cx, rt, B->mn.z - e), roofc, ref);
    mb_tri(m, v3(B->mn.x, wt, B->mn.z), v3(B->mx.x, wt, B->mn.z), v3(cx, rt, B->mn.z), wall, ref);
    mb_tri(m, v3(B->mn.x, wt, B->mx.z), v3(B->mx.x, wt, B->mx.z), v3(cx, rt, B->mx.z), wall, ref);
    mbStyle = 0;
}

// Tall apron floodlight mast.
void flood_mast(MeshB *m, float x, float z) {
    float g = lth(x, z);
    Color pole = {120, 124, 130, 255};
    box_shell(m, v3(x - 0.25f, g - 0.3f, z - 0.25f), v3(x + 0.25f, g + 20.0f, z + 0.25f), pole, pole);
    box_shell(m, v3(x - 1.6f, g + 20.0f, z - 0.5f), v3(x + 1.6f, g + 21.2f, z + 0.5f), (Color){60, 62, 66, 255}, (Color){60, 62, 66, 255});
    mbFlat = 1;
    mb_quad(&GLOW, v3(x - 1.5f, g + 19.98f, z - 0.45f), v3(x + 1.5f, g + 19.98f, z - 0.45f), v3(x + 1.5f, g + 19.98f, z + 0.45f), v3(x - 1.5f, g + 19.98f, z + 0.45f), LAMP, v3(x, g + 30, z));
    mbFlat = 0;
    ground_pool(v3(x, 0, z), 22.0f, scale_col(LAMP, 0.30f));
}

// Static airport dressing (the parked airliners are soft bodies, drawn each frame): jet bridges, masts, landside lamps, parked cars, airfield lights.
void build_airport_extras(MeshB *m, const World *w) {
    for (int i = 0; i < w->nplanes; i++) {
        const Plane *P = &w->planes[i];
        if (region_at(P->x, P->z) != REG_AIRPORT) continue;
        float px = P->x - rgX, pz = P->z - rgZ;                 // in the airport's frame
        V3 nose = v3(px, lth(px, pz), pz);
        if (P->kind == AC_AIRLINER && P->dz > 0.5f && pz < 100) {      // at a gate: jet bridge from the terminal to the forward door
            Color jb = {170, 174, 180, 255};
            float bx = px - 6.0f, g = nose.y - 0.35f;       // the airframes sit 0.35 m low on their gear
            box_shell(m, v3(bx - 1.3f, g + 3.6f, AP_TERM_Z1), v3(bx + 1.3f, g + 6.2f, pz + 2.5f), jb, jb);
            box_shell(m, v3(bx, g + 3.4f, pz + 2.5f), v3(px - 1.9f, g + 6.0f, pz + 6.5f), jb, jb);
            box_shell(m, v3(bx - 0.6f, g, pz + 1.5f), v3(bx + 0.6f, g + 3.6f, pz + 2.5f), (Color){90, 92, 96, 255}, jb);
        }
    }
    for (float x = -100; x <= 80; x += 30) flood_mast(m, x, 80.8f);
    flood_mast(m, -160, 137.5f); flood_mast(m, -130, 137.5f);
    for (float x = 150; x < AP_EAPRON_X1; x += 45) flood_mast(m, x, 137.5f);        // east apron
    const float nmast[6] = {-88.5f, -27, 16, 52, 123, 185};                          // north row, in the gaps
    for (int i = 0; i < 6; i++) flood_mast(m, nmast[i], AP_NAPRON_Z1 + 1.0f);
    // Helipad: edge lights (green, at night) round the touchdown circle, and a windsock.
    mbFlat = 1;
    for (int i = 0; i < 16; i++) {
        float a = i * 0.3926991f, x = AP_HELI_X + 8.6f * cosf(a), z = AP_HELI_Z + 8.6f * sinf(a), g = lth(x, z);
        box_shell(&GLOW, v3(x - 0.15f, g + 0.03f, z - 0.15f), v3(x + 0.15f, g + 0.28f, z + 0.15f), (Color){80, 255, 120, 255}, (Color){80, 255, 120, 255});
    }
    mbFlat = 0;
    ground_pool(v3(AP_HELI_X, 0, AP_HELI_Z), 12.0f, scale_col(LAMP, 0.18f));
    {
        float x = AP_HELI_X - AP_HELI_HALF - 2.5f, z = AP_HELI_Z + AP_HELI_HALF - 1.0f, g = lth(x, z);
        Color pole = {120, 124, 130, 255}, sock = {240, 110, 30, 255}, white = {235, 235, 235, 255};
        box_shell(m, v3(x - 0.06f, g, z - 0.06f), v3(x + 0.06f, g + 6.0f, z + 0.06f), pole, pole);
        for (int k = 0; k < 5; k++) {                   // bands, tapering, blowing east
            float x0 = x + 0.1f + k * 0.62f, r0 = 0.42f - k * 0.06f;
            box_shell(m, v3(x0, g + 5.85f - r0, z - r0), v3(x0 + 0.62f, g + 5.85f + r0, z + r0), k & 1 ? white : sock, k & 1 ? white : sock);
        }
    }
    // Parked cars in the car parks: simple boxes, but they fill the bays.
    bseed = 99u;
    const float parks[2][4] = {{10, 90, 14, 34}, {-50, -12, 14, 34}};
    for (int p = 0; p < 2; p++)
        for (int row = 0; row < 2; row++)
            for (float x = parks[p][0] + 1.6f; x < parks[p][1] - 1.6f; x += 2.6f) {
                if (brnd() < 0.3f) continue;
                float z0 = row ? parks[p][3] - 5.0f : parks[p][2] + 0.6f, g = lth(x, z0 + 2);
                Color c = scale_col(LIVERY[(int)(brnd() * 6)], 0.6f + 0.5f * brnd());
                if (brnd() < 0.4f) c = (Color){(unsigned char)(170 + 60 * brnd()), (unsigned char)(170 + 60 * brnd()), (unsigned char)(175 + 60 * brnd()), 255};
                box_shell(m, v3(x - 0.85f, g + 0.25f, z0 + 0.3f), v3(x + 0.85f, g + 0.95f, z0 + 4.4f), c, c);
                box_shell(m, v3(x - 0.75f, g + 0.95f, z0 + 1.4f), v3(x + 0.75f, g + 1.45f, z0 + 3.4f), (Color){45, 55, 68, 255}, c);
            }
    // Airfield lighting (glows at dusk): runway edges white, thresholds green, taxiway edges blue, approach bars.
    mbFlat = 1;
    #define LIGHT(x, z, col) box_shell(&GLOW, v3((x) - 0.18f, lth(x, z) + 0.05f, (z) - 0.18f), v3((x) + 0.18f, lth(x, z) + 0.4f, (z) + 0.18f), col, col)
    for (float x = AP_RWY_X0 + 2; x <= AP_RWY_X1 - 2; x += 30) { LIGHT(x, AP_RWY_Z0 + 0.6f, ((Color){255, 250, 230, 255})); LIGHT(x, AP_RWY_Z1 - 0.6f, ((Color){255, 250, 230, 255})); }
    for (float z = AP_RWY_Z0 + 1; z <= AP_RWY_Z1 - 1; z += 2.5f) { LIGHT(AP_RWY_X0 + 0.6f, z, ((Color){60, 255, 120, 255})); LIGHT(AP_RWY_X1 - 0.6f, z, ((Color){60, 255, 120, 255})); }
    for (float x = -AP_TWY_X; x <= AP_TWY_X; x += 25) { LIGHT(x, AP_TWY_Z0 - 0.6f, ((Color){60, 110, 255, 255})); LIGHT(x, AP_TWY_Z1 + 0.6f, ((Color){60, 110, 255, 255})); }
    for (float x = AP_RWY_X0 - 8; x > -296; x -= 9)
        for (float dz = -4; dz <= 4; dz += 2) LIGHT(x, (AP_RWY_Z0 + AP_RWY_Z1) * 0.5f + dz, ((Color){255, 250, 230, 255}));
    #undef LIGHT
    mbFlat = 0;
}

// Runway, taxiway, apron and car-park paint.
void paint_c(MeshB *m, float x0, float x1, float z0, float z1, Color c) {
    V3 a = v3(x0, 0, z0), b = v3(x1, 0, z0), cc = v3(x1, 0, z1), d = v3(x0, 0, z1);
    a.y = lth(a.x, a.z) + 0.03f; b.y = lth(b.x, b.z) + 0.03f; cc.y = lth(cc.x, cc.z) + 0.03f; d.y = lth(d.x, d.z) + 0.03f;
    mb_quad(m, a, b, cc, d, c, v3((x0 + x1) * 0.5f, -10, (z0 + z1) * 0.5f));
}
// A 7-segment digit. (u, v): across and up in the reader's frame; the reader faces +x (east) or -x.
void paint_digit(MeshB *m, int dgt, float x, float zLeft, int east) {
    static const unsigned char SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};   // bits a b c d e f g
    const float W = 7.0f, H = 12.0f, t = 1.2f;
    const float r[7][4] = {{0, W, H - t, H}, {W - t, W, H / 2, H}, {W - t, W, 0, H / 2}, {0, W, 0, t}, {0, t, 0, H / 2}, {0, t, H / 2, H}, {0, W, H / 2 - t / 2, H / 2 + t / 2}};
    Color white = {225, 225, 220, 255};
    for (int sgm = 0; sgm < 7; sgm++) {
        if (!(SEG[dgt] >> sgm & 1)) continue;
        float u0 = r[sgm][0], u1 = r[sgm][1], v0 = r[sgm][2], v1 = r[sgm][3];
        if (east) paint_c(m, x + v0, x + v1, zLeft + u0, zLeft + u1, white);
        else paint_c(m, x - v1, x - v0, zLeft - u1, zLeft - u0, white);
    }
}
void build_markings_airport(MeshB *m) {
    Color white = {225, 225, 220, 255}, yellow = {230, 190, 40, 255};
    float zc = (AP_RWY_Z0 + AP_RWY_Z1) * 0.5f;
    paint_c(m, AP_RWY_X0 + 1, AP_RWY_X1 - 1, AP_RWY_Z0 + 1.0f, AP_RWY_Z0 + 1.9f, white);       // edge lines
    paint_c(m, AP_RWY_X0 + 1, AP_RWY_X1 - 1, AP_RWY_Z1 - 1.9f, AP_RWY_Z1 - 1.0f, white);
    for (float x = AP_RWY_X0 + 40; x < AP_RWY_X1 - 70; x += 50) paint_c(m, x, x + 30, zc - 0.45f, zc + 0.45f, white);   // centreline
    for (int end = 0; end < 2; end++) {
        float x0 = end ? AP_RWY_X1 - 33 : AP_RWY_X0 + 3;
        for (int b = 0; b < 6; b++) {                         // threshold "piano keys"
            float z = zc + 2.5f + b * 2.4f;
            paint_c(m, x0, x0 + 30, z, z + 1.5f, white);
            paint_c(m, x0, x0 + 30, 2 * zc - z - 1.5f, 2 * zc - z, white);
        }
        float tz = end ? AP_RWY_X1 - 130 : AP_RWY_X0 + 100;  // touchdown zone bars
        paint_c(m, tz, tz + 22, zc + 4.0f, zc + 7.0f, white); paint_c(m, tz, tz + 22, zc - 7.0f, zc - 4.0f, white);
    }
    // "09" read by pilots heading east, "27" by pilots heading west.
    paint_digit(m, 0, AP_RWY_X0 + 40, zc - 8.0f, 1); paint_digit(m, 9, AP_RWY_X0 + 40, zc + 1.0f, 1);
    paint_digit(m, 2, AP_RWY_X1 - 40, zc + 8.0f, 0); paint_digit(m, 7, AP_RWY_X1 - 40, zc - 1.0f, 0);
    float tzc = (AP_TWY_Z0 + AP_TWY_Z1) * 0.5f;              // taxiway centreline and connectors
    paint_c(m, -AP_TWY_X, AP_TWY_X, tzc - 0.15f, tzc + 0.15f, yellow);
    const float cx[3] = {-235, 0, 235};
    for (int i = 0; i < 3; i++) {
        paint_c(m, cx[i] - 0.15f, cx[i] + 0.15f, tzc, AP_RWY_Z0, yellow);
        paint_c(m, cx[i] - 5.5f, cx[i] + 5.5f, AP_RWY_Z0 - 6.0f, AP_RWY_Z0 - 5.7f, yellow);    // holding position
        paint_c(m, cx[i] - 5.5f, cx[i] + 5.5f, AP_RWY_Z0 - 5.2f, AP_RWY_Z0 - 4.9f, yellow);
    }
    for (int g = 0; g < AP_NGATES; g++) {                     // gate lead-in lines and stop bars
        paint_c(m, AP_GATES[g] - 0.15f, AP_GATES[g] + 0.15f, AP_NOSE_Z + 2, AP_APRON_Z1 - 1, yellow);
        paint_c(m, AP_GATES[g] - 2.0f, AP_GATES[g] + 2.0f, AP_NOSE_Z + 0.8f, AP_NOSE_Z + 1.1f, yellow);
    }
    paint_c(m, -110, AP_EAPRON_X1, AP_APRON_Z1 - 0.6f, AP_APRON_Z1 - 0.3f, yellow);              // apron edge
    for (int i = 0; i < 3; i++) {                             // lead-in lines out of the east hangars
        float hx = 0.5f * (AP_HANGARS[i][0] + AP_HANGARS[i][1]);
        paint_c(m, hx - 0.15f, hx + 0.15f, AP_EAPRON_Z0 + 0.5f, AP_APRON_Z1 - 1, yellow);
    }
    // North side: crossings over the runway with holding lines, the apron edge, lead-in lines to the hangars.
    for (int i = 0; i < 3; i++) {
        paint_c(m, cx[i] - 0.15f, cx[i] + 0.15f, AP_RWY_Z1, AP_NAPRON_Z0 + 1, yellow);
        paint_c(m, cx[i] - 5.5f, cx[i] + 5.5f, AP_NAPRON_Z0 + 2.0f, AP_NAPRON_Z0 + 2.3f, yellow);
        paint_c(m, cx[i] - 5.5f, cx[i] + 5.5f, AP_NAPRON_Z0 + 2.8f, AP_NAPRON_Z0 + 3.1f, yellow);
    }
    paint_c(m, AP_NAPRON_X0 + 1, AP_NAPRON_X1 - 1, AP_NAPRON_Z0 + 0.3f, AP_NAPRON_Z0 + 0.6f, yellow);
    for (int i = 0; i < AP_NHANGARS; i++) {
        float nx = 0.5f * (AP_NHANGAR[i][0] + AP_NHANGAR[i][1]);
        paint_c(m, nx - 0.15f, nx + 0.15f, AP_NAPRON_Z0 + 4, AP_NAPRON_Z1 + 1.5f, yellow);
    }
    // Helipad: a white square edge, the yellow touchdown circle, and the H.
    float hx = AP_HELI_X, hz = AP_HELI_Z, e = AP_HELI_HALF - 0.6f;
    paint_c(m, hx - e, hx + e, hz - e, hz - e + 0.5f, white); paint_c(m, hx - e, hx + e, hz + e - 0.5f, hz + e, white);
    paint_c(m, hx - e, hx - e + 0.5f, hz - e, hz + e, white); paint_c(m, hx + e - 0.5f, hx + e, hz - e, hz + e, white);
    for (int i = 0; i < 48; i++) {
        float a0 = i * 0.1308997f, a1 = (i + 1) * 0.1308997f, r0 = 7.3f, r1 = 7.9f;
        V3 p[4] = {v3(hx + r0 * cosf(a0), 0, hz + r0 * sinf(a0)), v3(hx + r1 * cosf(a0), 0, hz + r1 * sinf(a0)),
                   v3(hx + r1 * cosf(a1), 0, hz + r1 * sinf(a1)), v3(hx + r0 * cosf(a1), 0, hz + r0 * sinf(a1))};
        for (int k = 0; k < 4; k++) p[k].y = lth(p[k].x, p[k].z) + 0.035f;
        mb_quad(m, p[0], p[1], p[2], p[3], yellow, v3(hx, -10, hz));
    }
    paint_c(m, hx - 2.4f, hx + 2.4f, hz - 3.0f, hz - 2.0f, white); paint_c(m, hx - 2.4f, hx + 2.4f, hz + 2.0f, hz + 3.0f, white);   // H, upright for a pilot facing east
    paint_c(m, hx - 0.5f, hx + 0.5f, hz - 2.0f, hz + 2.0f, white);
    const float parks[2][4] = {{10, 90, 14, 34}, {-50, -12, 14, 34}};
    for (int p = 0; p < 2; p++)                               // car-park bays
        for (float x = parks[p][0] + 0.3f; x < parks[p][1]; x += 2.6f) {
            paint_c(m, x, x + 0.12f, parks[p][2] + 0.3f, parks[p][2] + 5.3f, white);
            paint_c(m, x, x + 0.12f, parks[p][3] - 5.3f, parks[p][3] - 0.3f, white);
        }
}
