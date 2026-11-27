// Draws the rubber ducks.
#include "gfx/duck_draw.h"
#include "gfx/materials.h"

// An ellipsoid in the duck's frame (x forward, y up, z right; yaw about y), smooth-shaded.
static void duck_blob(V3 base, float cy, float sy, V3 c, V3 r, Color col, float gloss, V3 eye) {
    enum { SL = 12, ST = 7 };
    V3 P[ST + 1][SL + 1], N[ST + 1][SL + 1];
    for (int i = 0; i <= ST; i++) {
        float th = PI * i / ST, s = sinf(th), y = cosf(th);
        for (int j = 0; j <= SL; j++) {
            float ph = 2 * PI * j / SL, x = s * cosf(ph), z = s * sinf(ph);
            V3 l = v3(c.x + r.x * x, c.y + r.y * y, c.z + r.z * z), ln = vnorm(v3(x / r.x, y / r.y, z / r.z));
            P[i][j] = vadd(base, v3(l.x * cy - l.z * sy, l.y, l.x * sy + l.z * cy));
            N[i][j] = v3(ln.x * cy - ln.z * sy, ln.y, ln.x * sy + ln.z * cy);
        }
    }
    for (int i = 0; i < ST; i++)
        for (int j = 0; j < SL; j++) {
            int q[6][2] = {{i, j}, {i + 1, j}, {i + 1, j + 1}, {i, j}, {i + 1, j + 1}, {i, j + 1}};
            for (int k = 0; k < 6; k++) {
                V3 p = P[q[k][0]][q[k][1]];
                Color cc = shade_paint(col, N[q[k][0]][q[k][1]], p, eye, gloss);
                rlColor4ub(cc.r, cc.g, cc.b, cc.a);
                rlVertex3f(p.x, p.y, p.z);
            }
        }
}
void draw_ducks(const World *w, V3 eye, float time) {
    const Color yel = {255, 204, 26, 255}, org = {255, 112, 18, 255}, blk = {20, 20, 22, 255};
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < w->nduck; i++) {
        const Duck *d = &w->duck[i];
        if (d->found) continue;
        V3 b = duck_pos(w, d, time);
        float dx = b.x - eye.x, dz = b.z - eye.z;
        if (dx * dx + dz * dz > 160.0f * 160.0f) continue;
        float yaw = d->yaw + (d->water ? 0.25f * sinf(time * 0.4f + (float)i) : 0.0f), cy = cosf(yaw), sy = sinf(yaw);
        duck_blob(b, cy, sy, v3(0, 0.17f, 0), v3(0.27f, 0.15f, 0.2f), yel, 0.7f, eye);           // body
        duck_blob(b, cy, sy, v3(-0.21f, 0.25f, 0), v3(0.09f, 0.08f, 0.1f), yel, 0.7f, eye);      // tail
        duck_blob(b, cy, sy, v3(0.13f, 0.39f, 0), v3(0.12f, 0.12f, 0.12f), yel, 0.7f, eye);      // head
        duck_blob(b, cy, sy, v3(0.26f, 0.365f, 0), v3(0.08f, 0.028f, 0.07f), org, 0.6f, eye);    // beak
        for (int s = -1; s <= 1; s += 2) duck_blob(b, cy, sy, v3(0.21f, 0.43f, 0.065f * s), v3(0.025f, 0.03f, 0.025f), blk, 0.9f, eye);
    }
    rlEnd();
}
