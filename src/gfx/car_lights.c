// Head, tail and beacon lights of every vehicle.
#include "gfx/car_lights.h"
#include "gfx/mesh.h"
#include "gfx/car_draw.h"
#include "gfx/materials.h"

// Light bars, drawn in the emissive pass so they bloom.
// Car lights are drawn grouped by emissive intensity: every post_emissive_begin/end is a shader switch
// and a draw call, so doing it per light strip per car cost more than the car bodies. Each car exposes
// its lights as numbered items with an intensity (< 0: skip); the caller makes one pass per distinct intensity.
static int car_light_count(const Car *c) { return c->def->lightStyle == 2 ? 3 : c->nlights + (c->type == VEH_POLICE ? 2 : 0); }
static float car_light_intensity(const Car *c, int on, int item) {
    if (c->def->lightStyle != 2 && item >= c->nlights) return police_flash(c, item - c->nlights) ? 7.0f : -1.0f;
    float front = on ? 3.2f : 0.9f, rear = (on ? 2.2f : 1.4f) * (c->ctl.brake > 0.1f ? 2.0f : 1.0f);
    if (c->def->lightStyle == 2) return item == 0 ? front : item == 1 ? (on ? 2.4f : 0.8f) : rear;
    const LightStrip *L = &c->lights[item];
    if (L->rear && c->tailgate == TG_GONE && c->def->hasTailgate) return -1.0f;   // went with the tailgate
    return L->rear ? rear : front;
}
static void car_light_draw(const Car *c, int item) {
    if (c->def->lightStyle == 2) {                  // the semi: twin headlamps each side, amber roof markers, tail lamps
        if (item == 0) {
            for (int sd = -1; sd <= 1; sd += 2)
                for (int k = 0; k < 2; k++) {
                    float z = sd * (0.80f + 0.22f * k);
                    int nd = RN(0, sd < 0 ? 2 : 7);
                    pcyl(part(c, nd, 3.800f, 0.73f, z), part(c, nd, 3.812f, 0.73f, z), 0.088f, 0.088f, 14, (Color){235, 242, 255, 255}, MAT_UNLIT, 2);
                }
        } else if (item == 1) {
            for (int k = 0; k < 5; k++) {
                float z = -0.76f + k * 0.38f;
                lbox(c, RN(8, k < 2 ? 4 : 5), 1.335f, 1.36f, 2.445f, 2.495f, z - 0.035f, z + 0.035f, (Color){255, 150, 30, 255}, MAT_UNLIT);
            }
        } else {
            for (int sd = -1; sd <= 1; sd += 2) lbox(c, RN(19, 0), -4.475f, -4.45f, 0.22f, 0.36f, sd * 0.50f - 0.10f, sd * 0.50f + 0.10f, (Color){255, 26, 20, 255}, MAT_UNLIT);
        }
        return;
    }
    if (item >= c->nlights) { police_lens(c, item - c->nlights, item - c->nlights ? (Color){40, 90, 255, 255} : (Color){255, 30, 24, 255}, MAT_UNLIT); return; }
    const LightStrip *L = &c->lights[item];
    draw_lightbar(c, L, L->rear ? (Color){255, 26, 20, 255} : (Color){235, 242, 255, 255});
}
void draw_all_car_lights(const World *w, int lightsOn) {
    float uniq[16]; int nu = 0;
    for (int i = 0; i < w->ncars; i++) {
        const Car *c = &w->cars[i];
        if (!c->active) continue;
        int on = lightsOn && (i == 0 || traffic_is_ai(i));
        for (int k = 0; k < car_light_count(c); k++) {
            float u = car_light_intensity(c, on, k); int f = u < 0;
            for (int q = 0; q < nu && !f; q++) f = uniq[q] == u;
            if (!f && nu < 16) uniq[nu++] = u;
        }
    }
    for (int q = 0; q < nu; q++) {
        post_emissive_begin(uniq[q]);
        for (int i = 0; i < w->ncars; i++) {
            const Car *c = &w->cars[i];
            if (!c->active) continue;
            int on = lightsOn && (i == 0 || traffic_is_ai(i));
            for (int k = 0; k < car_light_count(c); k++)
                if (car_light_intensity(c, on, k) == uniq[q]) car_light_draw(c, k);
        }
        post_emissive_end();
    }
}

// Headlight spill on the road ahead (additive), following the terrain.
void draw_headlights(const Car *c) {
    V3 f = vnorm(v3(c->fwd.x, 0, c->fwd.z)), r = v3(-f.z, 0, f.x);
    V3 o = vadd(c->pos, vscale(f, c->def->st[0].x - c->comLocal.x - 0.2f));
    for (int i = 0; i < 12; i++) {
        float d0 = 1.0f + i * 2.4f, d1 = d0 + 2.4f;
        float w0 = 1.1f + d0 * 0.32f, w1 = 1.1f + d1 * 0.32f;
        float k0 = 0.55f / (1.0f + d0 * 0.09f), k1 = 0.55f / (1.0f + d1 * 0.09f);
        V3 pts[6] = {vadd(o, vadd(vscale(f, d0), vscale(r, -w0))), vadd(o, vscale(f, d0)), vadd(o, vadd(vscale(f, d0), vscale(r, w0))),
                     vadd(o, vadd(vscale(f, d1), vscale(r, -w1))), vadd(o, vscale(f, d1)), vadd(o, vadd(vscale(f, d1), vscale(r, w1)))};
        for (int k = 0; k < 6; k++) pts[k].y = lth(pts[k].x, pts[k].z) + 0.06f;
        Color c0 = {(unsigned char)(255 * k0), (unsigned char)(246 * k0), (unsigned char)(230 * k0), 255};
        Color c1 = {(unsigned char)(255 * k1), (unsigned char)(246 * k1), (unsigned char)(230 * k1), 255}, off = {0, 0, 0, 255};
        rlBegin(RL_TRIANGLES);
        #define V(p, c) rlColor4ub(c.r, c.g, c.b, 255); rlVertex3f(p.x, p.y, p.z)
        V(pts[0], off); V(pts[3], off); V(pts[4], c1);   V(pts[0], off); V(pts[4], c1); V(pts[1], c0);
        V(pts[1], c0); V(pts[4], c1); V(pts[5], off);   V(pts[1], c0); V(pts[5], off); V(pts[2], off);
        #undef V
        rlEnd();
    }
}

// Red and blue from a police light bar, washing over the ground around the car (additive).
void draw_beacon_spill(const Car *c) {
    for (int s = 0; s < 2; s++) {
        if (!police_flash(c, s)) continue;
        Color in = s ? (Color){10, 20, 66, 255} : (Color){66, 9, 7, 255}, off = {0, 0, 0, 255};
        V3 o = vadd(c->pos, vscale(c->right, s ? 0.5f : -0.5f));
        o.y = lth(o.x, o.z) + 0.07f;
        rlBegin(RL_TRIANGLES);
        for (int k = 0; k < 16; k++) {
            float a0 = 6.2831853f * k / 16, a1 = 6.2831853f * (k + 1) / 16, R = 11.0f;
            V3 p0 = v3(o.x + cosf(a0) * R, 0, o.z + sinf(a0) * R), p1 = v3(o.x + cosf(a1) * R, 0, o.z + sinf(a1) * R);
            p0.y = lth(p0.x, p0.z) + 0.07f; p1.y = lth(p1.x, p1.z) + 0.07f;
            rlColor4ub(in.r, in.g, in.b, 255); rlVertex3f(o.x, o.y, o.z);
            rlColor4ub(off.r, off.g, off.b, 255); rlVertex3f(p1.x, p1.y, p1.z); rlVertex3f(p0.x, p0.y, p0.z);
        }
        rlEnd();
    }
}
