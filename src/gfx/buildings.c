// Building walls, windows, roofs and surface materials.
#include "gfx/buildings.h"
#include "core/util.h"
#include "gfx/mesh.h"
#include "gfx/glow.h"
#include "gfx/scene_newyork.h"
#include "gfx/scene_airport.h"
#include "gfx/scene_lga.h"
#include "gfx/city.h"

unsigned bseed;
float brnd(void) { bseed = bseed * 1664525u + 1013904223u; return (bseed >> 8) / 16777216.0f; }

static const Color WALLS_HOUSE[] = {{226, 214, 190}, {200, 170, 140}, {236, 230, 220}, {180, 196, 206}, {214, 190, 160}, {172, 120, 96}};
static const Color WALLS_CITY[] = {{190, 188, 182}, {168, 160, 150}, {150, 156, 166}, {206, 198, 184}, {140, 120, 104}, {120, 128, 136}};
static const Color ROOFS[] = {{120, 56, 44}, {82, 82, 88}, {100, 74, 60}, {64, 70, 80}};
const Color SIGNS[] = {{200, 50, 40}, {40, 110, 190}, {230, 170, 30}, {40, 150, 90}, {150, 60, 160}};

// Facade frame for side s (0 +x, 1 -x, 2 +z, 3 -z): origin corner, unit along-vector, outward normal, length.
void facade(const Building *B, int s, V3 *o, V3 *a, V3 *n, float *len) {
    switch (s) {
        case 0: *o = v3(B->mx.x, 0, B->mn.z); *a = v3(0, 0, 1); *n = v3(1, 0, 0); *len = B->mx.z - B->mn.z; break;
        case 1: *o = v3(B->mn.x, 0, B->mx.z); *a = v3(0, 0, -1); *n = v3(-1, 0, 0); *len = B->mx.z - B->mn.z; break;
        case 2: *o = v3(B->mx.x, 0, B->mx.z); *a = v3(-1, 0, 0); *n = v3(0, 0, 1); *len = B->mx.x - B->mn.x; break;
        default: *o = v3(B->mn.x, 0, B->mn.z); *a = v3(1, 0, 0); *n = v3(0, 0, -1); *len = B->mx.x - B->mn.x; break;
    }
}

// A rectangle on a facade, `u` along it and `y` up from street level, standing proud by `out`.
void facade_rect(MeshB *m, const Building *B, int s, float u, float y, float w, float h, float out, Color col) {
    V3 o, a, n; float len;
    facade(B, s, &o, &a, &n, &len);
    V3 base = vadd(vadd(o, vscale(n, out)), v3(0, B->ground, 0));
    V3 p0 = vadd(base, vadd(vscale(a, u), v3(0, y, 0)));
    V3 p1 = vadd(p0, vscale(a, w)), p2 = vadd(p1, v3(0, h, 0)), p3 = vadd(p0, v3(0, h, 0));
    mb_quad(m, p0, p1, p2, p3, col, vsub(p0, n));
}

void box_shell(MeshB *m, V3 mn, V3 mx, Color wall, Color top) {
    V3 ref = vscale(vadd(mn, mx), 0.5f);
    V3 c[8];
    for (int i = 0; i < 8; i++) c[i] = v3(i & 1 ? mx.x : mn.x, i & 2 ? mx.y : mn.y, i & 4 ? mx.z : mn.z);
    mb_quad(m, c[1], c[3], c[7], c[5], wall, ref);   // +x
    mb_quad(m, c[0], c[4], c[6], c[2], wall, ref);   // -x
    mb_quad(m, c[4], c[5], c[7], c[6], wall, ref);   // +z
    mb_quad(m, c[0], c[2], c[3], c[1], wall, ref);   // -z
    mb_quad(m, c[2], c[6], c[7], c[3], top, ref);    // top
}
void box_mat(MeshB *m, V3 mn, V3 mx, Color wall, Color top, int mat) { mbStyle = mat; box_shell(m, mn, mx, wall, top); mbStyle = 0; }
void facade_mat(MeshB *m, const Building *B, int s, float u, float y, float w, float h, float out, Color col, int mat) {
    mbStyle = mat; facade_rect(m, B, s, u, y, w, h, out, col); mbStyle = 0;
}

// A window: glass, plus a warm glowing pane if someone is home.
static float glowK = 1.0f;                  // brightness of lit panes (shopfronts are big, so dimmer)
Color winTrim;                       // when its alpha is set: a frame and sill in this colour round each window
int winBars;                         // and glazing bars across the pane
void window(MeshB *m, const Building *B, int s, float u, float y, float w, float h, float litP, Color glass) {
    if (winTrim.a) {
        facade_rect(m, B, s, u - 0.09f, y - 0.09f, w + 0.18f, h + 0.18f, 0.02f, winTrim);
        facade_rect(m, B, s, u - 0.16f, y - 0.17f, w + 0.32f, 0.12f, 0.10f, winTrim);
    }
    facade_mat(m, B, s, u, y, w, h, 0.04f, glass, WALL_GLASS);
    if (winBars) {
        facade_rect(m, B, s, u + w * 0.5f - 0.025f, y, 0.05f, h, 0.058f, winTrim);
        facade_rect(m, B, s, u, y + h * 0.55f, w, 0.05f, 0.058f, winTrim);
    }
    if (brnd() < litP) { mbFlat = 1; facade_rect(&GLOW, B, s, u + 0.06f, y + 0.06f, w - 0.12f, h - 0.12f, 0.05f, scale_col(WARM, glowK * (0.75f + 0.25f * brnd()))); mbFlat = 0; }
}

void build_building(MeshB *m, const Building *B) {
    if (B->kind == BLD_STEPS) { build_steps(m, B); return; }
    if (B->kind == BLD_WEDGE) { build_wedge(m, B); return; }
    if (B->kind == BLD_TERMINAL) { build_terminal(m, B); return; }
    if (B->kind == BLD_ATC) { build_atc(m, B); return; }
    if (B->kind == BLD_HANGAR) { build_hangar(m, B); return; }
    if (B->kind == BLD_CONCOURSE) { build_concourse(m, B); return; }
    if (B->kind == BLD_ROTUNDA) { build_rotunda(m, B); return; }
    if (cityMap == MAP_NEWYORK && (B->kind == BLD_TOWER || B->kind == BLD_APARTMENT || B->kind == BLD_SHOP)) { build_ny_building(m, B); return; }
    bseed = B->seed;
    int city = B->kind == BLD_APARTMENT || B->kind == BLD_TOWER;
    Color wall = B->kind == BLD_HOUSE ? WALLS_HOUSE[(int)(brnd() * 6)] : WALLS_CITY[(int)(brnd() * 6)];
    if (B->kind == BLD_WAREHOUSE) wall = (Color){160 + (int)(brnd() * 30), 162, 158, 255};
    if (B->kind == BLD_TOWER) wall = (Color){110, 124, 140, 255};
    Color roof = ROOFS[(int)(brnd() * 4)];
    Color glass = {48, 62, 80, 255}, glassLit = {92, 118, 140, 255}, frame = {70, 70, 72, 255};
    float H = B->mx.y - B->ground;                  // wall height above the street

    // What it is built of. Drawn from the seed on its own, so the rest of the building stays as it was.
    static const Color BRICKS[] = {{160, 84, 66, 255}, {142, 74, 58, 255}, {178, 112, 84, 255}, {192, 162, 124, 255}, {126, 76, 64, 255}};
    unsigned ms = B->seed * 2654435761u; ms ^= ms >> 15; ms *= 0x2c1b3c6du; ms ^= ms >> 12;
    float mr = (ms & 0xffff) / 65536.0f;
    Color brick = BRICKS[(ms >> 20) % 5];
    int wmat = WALL_STUCCO, rmat = roof.r > 95 ? WALL_TILE : WALL_SLATE;
    Color trim = {236, 232, 224, 255};
    switch (B->kind) {
        case BLD_HOUSE: wmat = mr < 0.42f ? WALL_BRICK : mr < 0.72f ? WALL_SIDING : WALL_STUCCO; break;
        case BLD_SHOP: wmat = cityMap == MAP_AIRPORT || mr < 0.55f ? WALL_BRICK : WALL_STUCCO; if (cityMap == MAP_AIRPORT) brick = BRICKS[0]; break;
        case BLD_APARTMENT: wmat = mr < 0.6f ? WALL_BRICK : WALL_CONCRETE; break;
        case BLD_TOWER: wmat = WALL_CONCRETE; break;
        case BLD_WAREHOUSE: wmat = mr < 0.3f ? WALL_BRICK : WALL_METAL; rmat = WALL_METAL; break;
    }
    if (wmat == WALL_BRICK) { wall = brick; trim = (Color){212, 206, 194, 255}; }
    int homes = B->kind == BLD_HOUSE || B->kind == BLD_APARTMENT;
    winTrim = homes ? trim : (Color){0};
    winBars = B->kind == BLD_HOUSE;

    box_mat(m, B->mn, B->mx, wall, city || B->kind == BLD_SHOP ? (Color){96, 96, 100, 255} : roof, wmat);
    if (homes || B->kind == BLD_SHOP)               // a concrete footing, down into the slope
        for (int s = 0; s < 4; s++) {
            V3 o, a, n; float len;
            facade(B, s, &o, &a, &n, &len);
            facade_mat(m, B, s, -0.03f, B->mn.y - B->ground, len + 0.06f, B->ground - B->mn.y + 0.35f, 0.03f, (Color){146, 144, 138, 255}, WALL_CONCRETE);
        }

    for (int s = 0; s < 4; s++) {
        V3 o, a, n; float len;
        facade(B, s, &o, &a, &n, &len);
        int front = s == B->front;
        switch (B->kind) {
        case BLD_TOWER: {                           // curtain wall: tall glass bands between slab edges
            int nc = (int)(len / 2.0f);
            float sp = len / nc;
            for (float y = 0.6f; y + 3.0f < H; y += 3.4f)
                for (int i = 0; i < nc; i++)
                    window(m, B, s, i * sp + 0.12f, y, sp - 0.24f, 2.6f, 0.22f, brnd() < 0.2f ? glassLit : glass);
            if (front) { facade_rect(m, B, s, len * 0.5f - 2.0f, 0.0f, 4.0f, 3.0f, 0.06f, frame); wall_lamp(m, B, s, len * 0.5f, 3.4f); }
        } break;
        case BLD_APARTMENT: case BLD_HOUSE: {
            int floors = B->kind == BLD_HOUSE ? 2 : (int)((H - 0.8f) / 3.2f);
            float fh = B->kind == BLD_HOUSE ? 2.8f : 3.2f;
            float ww = B->kind == BLD_HOUSE ? 1.1f : 1.4f, wh = B->kind == BLD_HOUSE ? 1.3f : 1.6f;
            int nc = (int)((len - 1.5f) / (B->kind == BLD_HOUSE ? 2.8f : 3.0f));
            if (nc < 1) nc = 1;
            float sp = len / nc;
            for (int f = 0; f < floors; f++)
                for (int i = 0; i < nc; i++) {
                    if (front && f == 0 && i == nc / 2) continue;           // the door goes here
                    float y = 0.9f + f * fh;
                    window(m, B, s, i * sp + (sp - ww) * 0.5f, y, ww, wh, 0.25f, brnd() < 0.15f ? glassLit : glass);
                }
            if (front) {
                float u = (nc / 2) * sp + sp * 0.5f;
                facade_rect(m, B, s, u - 0.72f, 0.0f, 1.44f, 2.32f, 0.045f, trim);
                facade_mat(m, B, s, u - 0.6f, 0.0f, 1.2f, 2.2f, 0.06f, (Color){104, 66, 42, 255}, WALL_PLANK);
                wall_lamp(m, B, s, B->kind == BLD_HOUSE ? u + 1.1f : u, B->kind == BLD_HOUSE ? 2.3f : 3.0f);
            }
        } break;
        case BLD_SHOP:
            if (front && cityMap == MAP_AIRPORT) {  // the airfield fire station: a row of red appliance doors
                int nb = (int)((len - 2.0f) / 5.2f);
                float sp = (len - 2.0f) / nb;
                for (int i = 0; i < nb; i++) {
                    float u = 1.0f + i * sp + (sp - 4.2f) * 0.5f;
                    facade_rect(m, B, s, u - 0.15f, 0.0f, 4.5f, 4.75f, 0.03f, trim);
                    facade_mat(m, B, s, u, 0.0f, 4.2f, 4.6f, 0.05f, (Color){176, 38, 32, 255}, WALL_METAL);
                    facade_mat(m, B, s, u + 0.5f, 2.6f, 3.2f, 0.8f, 0.07f, glass, WALL_GLASS);
                    wall_lamp(m, B, s, u + 2.1f, 5.4f);
                }
                facade_rect(m, B, s, 0.4f, H - 1.5f, len - 0.8f, 0.8f, 0.06f, (Color){232, 228, 220, 255});
            } else if (front) {                     // shopfront, sign band, door
                glowK = 0.42f; window(m, B, s, 0.8f, 0.5f, len - 1.6f, 2.5f, 0.75f, glass); glowK = 1.0f;
                wall_lamp(m, B, s, len * 0.5f, 3.3f);
                facade_rect(m, B, s, 0.4f, H - 1.4f, len - 0.8f, 0.9f, 0.06f, SIGNS[(int)(brnd() * 5)]);
                facade_rect(m, B, s, len * 0.5f - 0.8f, 0.0f, 1.6f, 2.4f, 0.07f, frame);
            } else if (len > 6) {
                for (float u = 2.0f; u + 1.2f < len - 1.0f; u += 4.0f) facade_mat(m, B, s, u, 2.0f, 1.2f, 1.0f, 0.04f, glass, WALL_GLASS);
            }
            break;
        case BLD_WAREHOUSE:
            if (front)
                for (float u = 2.0f; u + 4.0f < len - 1.0f; u += 6.0f) {
                    facade_mat(m, B, s, u, 0.0f, 4.0f, 4.5f, 0.04f, (Color){58, 62, 68, 255}, WALL_METAL);
                    for (float y = 0.5f; y < 4.4f; y += 0.5f) facade_rect(m, B, s, u, y, 4.0f, 0.04f, 0.05f, (Color){40, 42, 46, 255});
                    wall_lamp(m, B, s, u + 2.0f, 5.3f);
                }
            for (float u = 1.5f; u + 3.0f < len - 1.0f; u += 4.5f) facade_mat(m, B, s, u, H - 1.6f, 3.0f, 0.8f, 0.04f, glass, WALL_GLASS);
            break;
        }
    }
    winTrim = (Color){0}; winBars = 0;

    // Roofs.
    V3 mn = B->mn, mx = B->mx;
    if (B->roof > 0) {                              // gable, ridge along the long side, with eaves
        float e = 0.45f, wt = mx.y - 0.15f, rt = mx.y + B->roof;
        V3 ref = v3((mn.x + mx.x) * 0.5f, mx.y - 1.0f, (mn.z + mx.z) * 0.5f);
        if (mx.x - mn.x >= mx.z - mn.z) {
            float cz = (mn.z + mx.z) * 0.5f;
            mbStyle = rmat;
            mb_quad(m, v3(mn.x - e, wt, mn.z - e), v3(mx.x + e, wt, mn.z - e), v3(mx.x + e, rt, cz), v3(mn.x - e, rt, cz), roof, ref);
            mb_quad(m, v3(mn.x - e, wt, mx.z + e), v3(mx.x + e, wt, mx.z + e), v3(mx.x + e, rt, cz), v3(mn.x - e, rt, cz), roof, ref);
            mbStyle = wmat;
            mb_tri(m, v3(mn.x, mx.y, mn.z), v3(mn.x, mx.y, mx.z), v3(mn.x, rt, cz), wall, ref);
            mb_tri(m, v3(mx.x, mx.y, mn.z), v3(mx.x, mx.y, mx.z), v3(mx.x, rt, cz), wall, ref);
            mbStyle = 0;
        } else {
            float cx = (mn.x + mx.x) * 0.5f;
            mbStyle = rmat;
            mb_quad(m, v3(mn.x - e, wt, mn.z - e), v3(mn.x - e, wt, mx.z + e), v3(cx, rt, mx.z + e), v3(cx, rt, mn.z - e), roof, ref);
            mb_quad(m, v3(mx.x + e, wt, mn.z - e), v3(mx.x + e, wt, mx.z + e), v3(cx, rt, mx.z + e), v3(cx, rt, mn.z - e), roof, ref);
            mbStyle = wmat;
            mb_tri(m, v3(mn.x, mx.y, mn.z), v3(mx.x, mx.y, mn.z), v3(cx, rt, mn.z), wall, ref);
            mb_tri(m, v3(mn.x, mx.y, mx.z), v3(mx.x, mx.y, mx.z), v3(cx, rt, mx.z), wall, ref);
            mbStyle = 0;
        }
        if (B->kind == BLD_HOUSE && brnd() < 0.7f) {    // chimney
            float x = lerpf(mn.x + 1.5f, mx.x - 1.5f, brnd()), z = lerpf(mn.z + 1.5f, mx.z - 1.5f, brnd());
            box_mat(m, v3(x - 0.35f, mx.y, z - 0.35f), v3(x + 0.35f, rt + 0.6f, z + 0.35f), (Color){150, 80, 64, 255}, (Color){60, 50, 48, 255}, WALL_BRICK);
        }
    } else {                                        // flat: parapet and rooftop plant
        Color pc = {(unsigned char)(wall.r * 0.85f), (unsigned char)(wall.g * 0.85f), (unsigned char)(wall.b * 0.85f), 255};
        float t = 0.3f, py = mx.y + 0.6f;
        box_mat(m, v3(mn.x, mx.y, mn.z), v3(mx.x, py, mn.z + t), pc, pc, wmat);
        box_mat(m, v3(mn.x, mx.y, mx.z - t), v3(mx.x, py, mx.z), pc, pc, wmat);
        box_mat(m, v3(mn.x, mx.y, mn.z), v3(mn.x + t, py, mx.z), pc, pc, wmat);
        box_mat(m, v3(mx.x - t, mx.y, mn.z), v3(mx.x, py, mx.z), pc, pc, wmat);
        if (city || B->kind == BLD_WAREHOUSE) {
            int units = 1 + (int)(brnd() * 3);
            for (int i = 0; i < units; i++) {
                float x = lerpf(mn.x + 2.5f, mx.x - 4.5f, brnd()), z = lerpf(mn.z + 2.5f, mx.z - 4.5f, brnd());
                box_shell(m, v3(x, mx.y, z), v3(x + 2.0f, mx.y + 1.3f, z + 1.6f), (Color){150, 152, 156, 255}, (Color){120, 122, 126, 255});
            }
        }
    }
}
