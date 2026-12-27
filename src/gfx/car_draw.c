// Draws a vehicle: body, glass, cabin and the police light bar.
#include "gfx/car_draw.h"
#include "core/clock.h"
#include "core/util.h"
#include "gfx/env.h"
#include "gfx/mesh.h"
#include "gfx/materials.h"
#include "gfx/car_parts.h"

Color brighten(Color c, float s) {
    return (Color){(unsigned char)fminf(255, c.r + s * 255), (unsigned char)fminf(255, c.g + s * 255), (unsigned char)fminf(255, c.b + s * 255), c.a};
}

// Emissive strip along an edge: top L/R nodes q[0..1], fading toward q[2..3] by `t`.
// A light: the stretch [u0, u1] of the edge q0-q1, reaching fraction t of the way toward edge q2-q3.
void draw_lightbar(const Car *c, const LightStrip *L, Color col) {
    V3 e0 = c->n[L->q[0]].p, e1 = c->n[L->q[1]].p, f0 = c->n[L->q[2]].p, f1 = c->n[L->q[3]].p;
    V3 a = vlerp(e0, e1, L->u0), b = vlerp(e0, e1, L->u1);
    V3 al = vlerp(a, vlerp(f0, f1, L->u0), L->t), bl = vlerp(b, vlerp(f0, f1, L->u1), L->t);
    V3 off = vscale(vnorm(vcross(vsub(e1, e0), vsub(al, a))), L->out * 0.008f);
    a = vadd(a, off); b = vadd(b, off); al = vadd(al, off); bl = vadd(bl, off);
    DrawTriangle3D(RV(a), RV(al), RV(bl), col);
    DrawTriangle3D(RV(a), RV(bl), RV(b), col);
}

static V3 nodeN[MAX_NODES];

static const Color INTERIOR = {66, 66, 70, 255};          // headliner / pillar trim

// From inside the cabin: dashboard, instrument binnacle, steering wheel (turned with the front wheels)
// and rear-view mirror, all placed in car-local coordinates so they move with the body.
static void draw_interior(const Car *c, V3 eye) {
    const VehicleDef *d = c->def;
    V3 F = c->fwd, U = c->up, Rt = c->right, S = d->seat;
    Color dash = {48, 48, 52, 255}, dark = {28, 28, 30, 255};
    oboxGloss = 0.0f;
    V3 dc = car_local_to_world(c, v3(d->dashX - 0.28f, d->dashY - 0.10f, 0));
    draw_obox(dc, vscale(F, 0.28f), vscale(U, 0.10f), vscale(Rt, d->beltHalf * 0.92f), dash, eye);
    V3 bz = car_local_to_world(c, v3(S.x + 0.66f, d->dashY + 0.035f, S.z));
    draw_obox(bz, vscale(F, 0.09f), vscale(U, 0.045f), vscale(Rt, 0.19f), dark, eye);
    // Steering wheel on a column tilted up toward the driver.
    V3 hub = car_local_to_world(c, v3(S.x + 0.44f, S.y - 0.33f, S.z));
    V3 ax = vnorm(vadd(vscale(F, -0.94f), vscale(U, 0.34f)));
    float turn = c->steer * 14.0f;                       // ~14:1 steering ratio
    V3 u = vrot(Rt, ax, turn), v = vcross(ax, u);
    const float R = 0.19f;
    Color rim = {26, 26, 28, 255};
    for (int i = 0; i < 24; i++) {
        float a0 = 6.2831853f * i / 24, a1 = 6.2831853f * (i + 1) / 24;
        V3 p0 = vadd(hub, vadd(vscale(u, cosf(a0) * R), vscale(v, sinf(a0) * R)));
        V3 p1 = vadd(hub, vadd(vscale(u, cosf(a1) * R), vscale(v, sinf(a1) * R)));
        DrawCylinderEx(RV(p0), RV(p1), 0.017f, 0.017f, 6, rim);
    }
    const float spokes[3] = {0.0f, 3.14159f, -1.5708f};
    for (int i = 0; i < 3; i++) {
        V3 e = vadd(hub, vadd(vscale(u, cosf(spokes[i]) * R), vscale(v, sinf(spokes[i]) * R)));
        DrawCylinderEx(RV(hub), RV(e), 0.022f, 0.014f, 6, (Color){34, 34, 37, 255});
    }
    DrawCylinderEx(RV(vsub(hub, vscale(ax, 0.02f))), RV(vadd(hub, vscale(ax, 0.03f))), 0.055f, 0.05f, 12, (Color){40, 40, 44, 255});
    DrawCylinderEx(RV(vsub(hub, vscale(ax, 0.02f))), RV(vsub(hub, vscale(ax, 0.30f))), 0.03f, 0.03f, 8, dark);   // column
    // Rear-view mirror at the top of the windshield.
    V3 rm = car_local_to_world(c, v3(S.x + 0.62f, S.y + 0.14f, 0));
    draw_obox(rm, vscale(F, 0.012f), vscale(U, 0.026f), vscale(Rt, 0.085f), dark, eye);
    draw_obox(vsub(rm, vscale(F, 0.014f)), vscale(F, 0.002f), vscale(U, 0.020f), vscale(Rt, 0.078f), (Color){90, 100, 112, 255}, eye);
    DrawCylinderEx(RV(rm), RV(vadd(rm, vadd(vscale(U, 0.07f), vscale(F, 0.03f)))), 0.008f, 0.008f, 6, dark);
    oboxGloss = 0.6f;
}

// A pillar segment: a flattened bar between two body nodes, nudged toward the cabin centre.
static void pillar_seg(const Car *c, V3 a, V3 b, float w, V3 eye) {
    V3 mid = vscale(vadd(a, b), 0.5f), ax = vscale(vsub(b, a), 0.5f);
    V3 in = vsub(c->pos, mid); in = vnorm(vsub(in, vscale(c->up, vdot(in, c->up))));   // horizontal, toward the centre
    V3 side = vnorm(vcross(ax, in));
    mid = vadd(mid, vscale(in, 0.025f));
    draw_obox(mid, vadd(ax, vscale(vnorm(ax), 0.02f)), vscale(side, w), vscale(in, 0.03f), INTERIOR, eye);
}

// Seats: cushion, reclined backrest and headrest, in car-local coordinates around (x, z).
static void draw_seat(const Car *c, float x, float z, float halfW, V3 eye) {
    const VehicleDef *d = c->def;
    Color fabric = {84, 82, 80, 255}, insert = {104, 100, 96, 255};
    V3 F = c->fwd, U = c->up, Rt = c->right;
    float cy = d->seat.y - 0.66f;                                       // cushion centre height
    draw_obox(car_local_to_world(c, v3(x + 0.04f, cy, z)), vscale(F, 0.25f), vscale(U, 0.06f), vscale(Rt, halfW), fabric, eye);
    draw_obox(car_local_to_world(c, v3(x + 0.05f, cy + 0.065f, z)), vscale(F, 0.20f), vscale(U, 0.005f), vscale(Rt, halfW * 0.6f), insert, eye);
    V3 bF = vrot(F, Rt, -0.26f), bU = vrot(U, Rt, -0.26f);              // backrest leans back ~15 degrees
    draw_obox(car_local_to_world(c, v3(x - 0.27f, cy + 0.34f, z)), vscale(bF, 0.06f), vscale(bU, 0.31f), vscale(Rt, halfW), fabric, eye);
    draw_obox(car_local_to_world(c, v3(x - 0.20f, cy + 0.34f, z)), vscale(bF, 0.005f), vscale(bU, 0.24f), vscale(Rt, halfW * 0.6f), insert, eye);
    draw_obox(car_local_to_world(c, v3(x - 0.36f, cy + 0.74f, z)), vscale(bF, 0.05f), vscale(bU, 0.09f), vscale(Rt, fminf(halfW, 0.13f)), fabric, eye);
}

// Cabin furniture that shows from inside, or through a broken window.
static void draw_cabin(const Car *c, V3 eye) {
    oboxGloss = 0.0f;
    for (int s = 0; s < 2; s++)                                      // A-pillars
        for (int i = 0; i + 1 < c->naPillar; i++)
            pillar_seg(c, c->n[c->aPillar[s][i]].p, c->n[c->aPillar[s][i + 1]].p, 0.045f, eye);
    pillar_seg(c, c->n[c->bPillar[0]].p, c->n[c->bPillar[1]].p, 0.06f, eye);   // B-pillars
    pillar_seg(c, c->n[c->bPillar[2]].p, c->n[c->bPillar[3]].p, 0.06f, eye);
    const VehicleDef *d = c->def;
    draw_seat(c, d->seat.x, d->seat.z, 0.24f, eye);                   // driver
    draw_seat(c, d->seat.x, -d->seat.z, 0.24f, eye);                  // front passenger
    draw_seat(c, d->rearSeatX + 0.24f, 0, d->beltHalf * 0.78f, eye);  // rear bench (headrest at the centre)
    oboxGloss = 0.6f;
}

// Instrument dials glow in the dark (emissive pass).
void draw_gauges(const Car *c) {
    const VehicleDef *d = c->def;
    for (int k = -1; k <= 1; k += 2) {
        V3 g = car_local_to_world(c, v3(d->seat.x + 0.565f, d->dashY + 0.03f, d->seat.z + k * 0.08f));
        DrawCylinderEx(RV(g), RV(vsub(g, vscale(c->fwd, 0.004f))), 0.045f, 0.045f, 16, (Color){255, 150, 60, 255});
        DrawCylinderEx(RV(vsub(g, vscale(c->fwd, 0.005f))), RV(vsub(g, vscale(c->fwd, 0.006f))), 0.036f, 0.036f, 16, (Color){20, 14, 10, 255});
    }
}

// Panel-edge lines are queued and drawn in one run after the triangles. Interleaving DrawLine3D with
// DrawTriangle3D flips the rlgl batch between line and triangle mode, and every flip is a new draw call.
typedef struct { V3 a, b; Color col; } EdgeSeg;
static EdgeSeg edgeBuf[MAX_TRIS * 3]; static int edgeN;
static void edge_push(V3 a, V3 b, Color col) { if (edgeN < MAX_TRIS * 3) edgeBuf[edgeN++] = (EdgeSeg){a, b, col}; }
// The police SUV's roof light bar (the lenses light up in the emissive pass) and its push bar.
#define PB_X0 -0.26f
#define PB_X1 -0.02f
int car_has_beacons(const Car *c) { return c->type == VEH_POLICE || c->type == VEH_AMBULANCE; }
void police_lens(const Car *c, int side, Color col, int mat) {       // side 0 left (red), 1 right (blue)
    if (c->type == VEH_AMBULANCE) {                                   // on the front edge of the box
        float z0 = side ? 0.04f : -0.66f;
        lbox(c, RN(12, side ? 5 : 4), -0.06f, 0.22f, 2.43f, 2.55f, z0, z0 + 0.62f, col, mat);
        return;
    }
    float z0 = side ? 0.05f : -0.60f;
    lbox(c, RN(11, side ? 5 : 4), PB_X0 + 0.01f, PB_X1 - 0.01f, 1.60f, 1.70f, z0, z0 + 0.55f, col, mat);
}
int police_flash(const Car *c, int side) {       // which half is lit now: two quick flashes a side, in turn
    if (!c->siren) return 0;
    double ph = fmod(game_time() * 2.4, 1.0);
    return (ph < 0.5) == (side == 0) && fmod(ph * 8.0, 1.0) < 0.6;
}
// The fuel truck's fittings: bumper, mirrors, an amber beacon, red stripes along the tank, handrails
// on top, a ladder and hazard placard at the back, and two hose reels in the rear cabinet.
static void draw_fueltruck_parts(const Car *c) {
    Color blk = {22, 22, 24, 255}, red = {188, 30, 28, 255}, alu = {176, 180, 186, 255}, amber = {255, 160, 30, 255};
    lbox(c, RN(0, 0), 3.18f, 3.32f, 0.28f, 0.62f, -1.20f, 1.20f, blk, MAT_SATIN);                     // bumper
    for (int s = -1; s <= 1; s += 2) {
        int sill = RN(3, s < 0 ? 2 : 7);
        lbox(c, RN(2, s < 0 ? 3 : 6), 2.92f, 2.98f, 1.55f, 1.60f, s * 1.0f, s * 1.32f, blk, MAT_SATIN);  // mirror arm
        lbox(c, RN(2, s < 0 ? 3 : 6), 2.88f, 2.96f, 1.60f, 2.10f, s * 1.26f - 0.08f, s * 1.26f + 0.08f, blk, MAT_SATIN);
        lbox(c, sill, 2.0f, 2.9f, 0.20f, 0.28f, s * 1.0f - 0.1f, s * 1.0f + 0.1f, alu, MAT_SATIN);    // cab step
        for (int r = 7; r < 13; r++) {                                                              // stripes, ring by ring
            float x0 = c->def->st[r + 1].x, x1 = c->def->st[r].x;
            lbox(c, RN(r, s < 0 ? 2 : 7), x0, x1, 1.08f, 1.28f, s * 1.180f, s * 1.196f, red, MAT_PAINT);
            lbox(c, RN(r, s < 0 ? 4 : 5), x0, x1, 2.58f, 2.62f, s * 0.52f - 0.02f, s * 0.52f + 0.02f, alu, MAT_SATIN);   // handrail
            lbox(c, RN(r, s < 0 ? 4 : 5), x1 - 0.04f, x1, 2.42f, 2.62f, s * 0.52f - 0.02f, s * 0.52f + 0.02f, alu, MAT_SATIN);
        }
    }
    lbox(c, RN(3, 4), 2.40f, 2.62f, 2.66f, 2.84f, -0.14f, 0.14f, amber, MAT_GLOSS);                  // beacon
    for (int s = 0; s < 2; s++) lbox(c, RN(13, 3), -4.17f, -4.13f, 0.70f, 2.42f, -0.36f + s * 0.30f, -0.33f + s * 0.30f, alu, MAT_SATIN);   // ladder
    for (float y = 0.9f; y < 2.4f; y += 0.3f) lbox(c, RN(13, 3), -4.17f, -4.13f, y, y + 0.04f, -0.36f, -0.03f, alu, MAT_SATIN);
    lbox(c, RN(13, 6), -4.16f, -4.12f, 1.80f, 2.15f, 0.20f, 0.60f, (Color){240, 120, 20, 255}, MAT_PAINT);   // hazard placard
    for (int s = -1; s <= 1; s += 2) lbox(c, RN(14, 0), -4.36f, -4.22f, 0.24f, 0.68f, s * 0.45f - 0.28f, s * 0.45f + 0.28f, blk, MAT_SATIN);   // hose reels
}

// The ambulance: the light bar's base, amber marker lamps high on the box, a black grille, a bumper,
// and red-and-white chevrons on the rear doors.
static void draw_ambulance_parts(const Car *c) {
    Color blk = {22, 22, 24, 255}, amber = {255, 140, 30, 255}, red = {200, 30, 34, 255};
    for (int s = 0; s < 2; s++) {
        lbox(c, RN(12, s ? 5 : 4), -0.10f, 0.26f, 2.36f, 2.44f, s ? 0.0f : -0.70f, s ? 0.70f : 0.0f, blk, MAT_SATIN);
        police_lens(c, s, s ? (Color){24, 40, 120, 255} : (Color){120, 22, 20, 255}, MAT_GLOSS);
    }
    const VehicleDef *D = c->def;
    for (int sd = -1; sd <= 1; sd += 2)                  // a red skirt along each side, broken by the wheel arches
        for (int r = 2; r + 1 < D->nr - 1; r++) {
            if (D->st[r].arch || D->st[r + 1].arch) continue;
            float w = fmaxf(D->st[r].ws, D->st[r + 1].ws) * (D->sillHalf + 0.04f * 0.35f) + 0.012f;
            lbox(c, RN(r, sd < 0 ? 2 : 7), D->st[r + 1].x, D->st[r].x, 0.14f, 0.46f, sd * w - 0.012f, sd * w + 0.012f, red, MAT_PAINT);
        }
    for (int sd = -1; sd <= 1; sd += 2) {
        int nd = sd < 0 ? 4 : 5;
        for (int k = 0; k < 2; k++) {                 // two pairs of markers a side: front and back of the box
            float x = k ? -2.55f : -0.05f;
            for (int q = 0; q < 2; q++)
                lbox(c, RN(k ? 17 : 12, nd), x - 0.30f * q, x - 0.30f * q + 0.22f, 2.10f, 2.24f, sd * 0.985f - 0.02f, sd * 0.985f + 0.02f, amber, MAT_GLOSS);
        }
    }
    lbox(c, RN(0, 0), 2.98f, 3.10f, 0.26f, 0.52f, -1.02f, 1.02f, (Color){150, 26, 30, 255}, MAT_SATIN);   // bumper
    lbox(c, RN(0, 0), 2.99f, 3.02f, 0.58f, 0.76f, -0.42f, 0.42f, blk, MAT_SATIN);                        // grille
    lbox(c, RN(19, 0), -3.06f, -3.02f, 1.20f, 2.10f, -0.70f, 0.70f, red, MAT_PAINT);                     // rear doors: a red panel
    lbox(c, RN(19, 0), -3.07f, -3.04f, 1.55f, 1.75f, -0.70f, 0.70f, (Color){232, 234, 236, 255}, MAT_PAINT);   // a white band across it
    lbox(c, RN(19, 0), -3.10f, -3.02f, 0.30f, 0.46f, -1.00f, 1.00f, blk, MAT_SATIN);                      // rear step
}

static void draw_police_parts(const Car *c) {
    Color blk = {20, 20, 22, 255};
    for (int s = 0; s < 2; s++) {
        int nd = RN(11, s ? 5 : 4);
        lbox(c, nd, PB_X0, PB_X1, 1.545f, 1.60f, s ? 0.0f : -0.62f, s ? 0.62f : 0.0f, blk, MAT_SATIN);         // base
        lbox(c, nd, PB_X0 + 0.06f, PB_X1 - 0.06f, 1.50f, 1.56f, s ? 0.40f : -0.46f, s ? 0.46f : -0.40f, blk, MAT_SATIN);   // foot
        police_lens(c, s, s ? (Color){24, 40, 120, 255} : (Color){120, 22, 20, 255}, MAT_GLOSS);
    }
    // Push bar: two uprights off the bumper, joined by two rails.
    for (int s = -1; s <= 1; s += 2) lbox(c, RN(0, s < 0 ? 3 : 6), 2.53f, 2.60f, 0.26f, 0.86f, s * 0.36f - 0.035f, s * 0.36f + 0.035f, blk, MAT_SATIN);
    lbox(c, RN(0, 4), 2.56f, 2.62f, 0.76f, 0.83f, -0.52f, 0.52f, blk, MAT_SATIN);
    lbox(c, RN(0, 3), 2.56f, 2.62f, 0.44f, 0.51f, -0.52f, 0.52f, blk, MAT_SATIN);
}

static void edge_flush(void) {
    if (!edgeN) return;
    rlBegin(RL_LINES);
    for (int i = 0; i < edgeN; i++) {
        rlColor4ub(edgeBuf[i].col.r, edgeBuf[i].col.g, edgeBuf[i].col.b, edgeBuf[i].col.a);
        rlVertex3f(edgeBuf[i].a.x, edgeBuf[i].a.y, edgeBuf[i].a.z);
        rlVertex3f(edgeBuf[i].b.x, edgeBuf[i].b.y, edgeBuf[i].b.z);
    }
    rlEnd();
    edgeN = 0;
}

void draw_car(const Car *c, int beamView, V3 eye, int interior) {
    Color body = {(unsigned char)(c->color.x * 255), (unsigned char)(c->color.y * 255), (unsigned char)(c->color.z * 255), 255};
    Color glass = c->def && c->def->glassTint ? (c->def->glassTint == 1 ? (Color){22, 28, 36, 255} : (Color){8, 9, 12, 255}) : (Color){34, 46, 60, 255}, under = {35, 35, 38, 255}, tonneau = {52, 54, 58, 255}, trim = {30, 31, 33, 255};
    int police = c->type == VEH_POLICE;
    const Color PWHITE = {232, 234, 236, 255};
    float pdx0 = police ? c->def->st[13].x - 0.01f : 0, pdx1 = police ? c->def->st[8].x + 0.01f : 0;   // black and white: the doors and the roof over them
    if (police) body = (Color){12, 12, 14, 255};

    // Blob shadow: project the underside onto the ground.
    Color sh = {0, 0, 0, 90};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    for (int i = 0; i < c->nt && !post_shadow_active() && !depthOnly; i++) {
        const Tri *t = &c->t[i];
        if (t->kind != SURF_UNDER) continue;
        Vector3 p[3];
        for (int k = 0; k < 3; k++) { V3 v = c->n[t->v[k]].p; p[k] = (Vector3){v.x, lth(v.x, v.z) + 0.04f, v.z}; }
        DrawTriangle3D(p[0], p[1], p[2], sh);
    }
    rlDrawRenderBatchActive();
    rlEnableDepthMask();

    if (!beamView && c->def->smooth) {
        // Smooth-shaded paint: average face normals at each node, light per vertex.
        for (int i = 0; i < c->nn; i++) nodeN[i] = v3(0, 0, 0);
        for (int i = 0; i < c->nt; i++) {
            const Tri *t = &c->t[i];
            if (t->kind != SURF_BODY && t->kind != SURF_TRIM) continue;
            V3 a = c->n[t->v[0]].p, b = c->n[t->v[1]].p, d = c->n[t->v[2]].p;
            V3 fn = vcross(vsub(b, a), vsub(d, a));
            for (int k = 0; k < 3; k++) nodeN[t->v[k]] = vadd(nodeN[t->v[k]], fn);
        }
        for (int i = 0; i < c->nn; i++) nodeN[i] = vnorm(nodeN[i]);
        rlBegin(RL_TRIANGLES);
        for (int i = 0; i < c->nt; i++) {
            const Tri *t = &c->t[i];
            if (t->kind != SURF_BODY && t->kind != SURF_TRIM) continue;
            Color base = t->kind == SURF_TRIM ? trim : body;
            if (police && t->kind == SURF_BODY) {
                int in = 1;
                for (int k = 0; k < 3; k++) { float rx = c->rest[t->v[k]].x; if (t->v[k] >= c->nBody || rx < pdx0 || rx > pdx1) in = 0; }
                if (in) base = PWHITE;
            }
            float gloss = t->kind == SURF_TRIM ? 0.25f : 1.0f;
            int inside = 0;
            if (interior) {
                V3 a = c->n[t->v[0]].p, fn = vcross(vsub(c->n[t->v[1]].p, a), vsub(c->n[t->v[2]].p, a));
                inside = vdot(fn, vsub(eye, a)) < 0;
            }
            for (int k = 0; k < 3; k++) {
                V3 p = c->n[t->v[k]].p;
                Color col = inside ? INTERIOR : shade_paint(base, nodeN[t->v[k]], p, eye, gloss);
                rlColor4ub(col.r, col.g, col.b, col.a);
                rlVertex3f(p.x, p.y, p.z);
            }
        }
        rlEnd();
    }
    if (!beamView) {
        for (int i = 0; i < c->nt; i++) {
            const Tri *t = &c->t[i];
            if (t->panel >= 0 && c->glassBroken[t->panel]) continue;
            if (interior && t->kind == SURF_GLASS) continue;          // looking out through our own windows
            if (c->def->smooth && (t->kind == SURF_BODY || t->kind == SURF_TRIM)) {   // drawn above; keep shut lines
                if (t->edges) {
                    Color edge = {28, 26, 26, 255};
                    for (int e = 0; e < 3; e++)
                        if (t->edges >> e & 1) {
                            int a = t->v[e], b = t->v[(e + 1) % 3];
                            edge_push(vadd(c->n[a].p, vscale(nodeN[a], 0.006f)), vadd(c->n[b].p, vscale(nodeN[b], 0.006f)), edge);
                        }
                }
                continue;
            }
            V3 p[3] = {c->n[t->v[0]].p, c->n[t->v[1]].p, c->n[t->v[2]].p};
            V3 nrm = vnorm(vcross(vsub(p[1], p[0]), vsub(p[2], p[0])));
            Color base = t->kind == SURF_GLASS ? glass : t->kind == SURF_UNDER ? under : t->kind == SURF_CHROME ? CHROME :
                         t->kind == SURF_TONNEAU ? tonneau : t->kind == SURF_TRIM ? trim : body;
            if (c->type == VEH_FUELTRUCK && t->kind == SURF_BODY) {     // a red cab ahead of the white tank
                int cab = 1;
                for (int k = 0; k < 3; k++) if (t->v[k] >= c->nBody || c->rest[t->v[k]].x < 1.40f) cab = 0;
                if (cab) base = (Color){188, 30, 28, 255};
            }
            Color col = lit(base, nrm, 1.0f);
            if (interior && vdot(nrm, vsub(eye, p[0])) < 0) { DrawTriangle3D(RV(p[0]), RV(p[1]), RV(p[2]), INTERIOR); continue; }
            int semi = c->type == VEH_SEMI;
            if (pbrOn && semi && t->kind == SURF_BODY) {
                // Flame livery: paint coordinates are metres behind the nose and height around the body.
                // Behind the sleeper the bare frame is dark.
                const V3 *r0 = &c->rest[t->v[0]];
                if (r0->x < -1.50f && c->rest[t->v[1]].x < -1.50f && c->rest[t->v[2]].x < -1.50f) {
                    col = pbr((Color){38, 38, 42, 255}, nrm, MAT_SATIN);
                    DrawTriangle3D(RV(p[0]), RV(p[1]), RV(p[2]), col);
                } else {
                    int top = 1;
                    for (int k = 0; k < 3; k++) { int pp = t->v[k] % 9; if (t->v[k] >= c->def->nr * 9 || (pp != 4 && pp != 5)) top = 0; }
                    col = pbr(base, nrm, MAT_FLAME);
                    rlBegin(RL_TRIANGLES);
                    rlColor4ub(col.r, col.g, col.b, col.a);
                    for (int k = 0; k < 3; k++) {
                        const V3 *r = &c->rest[t->v[k]];
                        rlTexCoord2f(c->def->st[0].x - r->x, r->y + 1.2f - (top ? r->z : fabsf(r->z)));
                        rlVertex3f(p[k].x, p[k].y, p[k].z);
                    }
                    rlEnd();
                }
                continue;
            }
            if (pbrOn) {
                col = pbr(base, nrm, t->kind == SURF_GLASS ? MAT_GLASS : t->kind == SURF_CHROME ? MAT_CHROME : t->kind == SURF_UNDER ? MAT_MATTE :
                                     t->kind == SURF_BODY ? (c->type == VEH_PICKUP ? MAT_STEEL : MAT_PAINT) : MAT_SATIN);
            } else if (t->kind == SURF_BODY) {                     // brushed steel picks up the sky
                float f = 0.18f + 0.22f * fmaxf(nrm.y, 0.0f);
                Color sk = {(unsigned char)(255 * powf(ENV->horizonAway.x, 0.4545f)), (unsigned char)(255 * powf(ENV->horizonAway.y, 0.4545f)), (unsigned char)(255 * powf(ENV->horizonAway.z, 0.4545f)), 255};
                col = (Color){(unsigned char)(col.r + (sk.r - col.r) * f), (unsigned char)(col.g + (sk.g - col.g) * f), (unsigned char)(col.b + (sk.b - col.b) * f), 255};
            }
            if (!pbrOn && (t->kind == SURF_BODY || t->kind == SURF_GLASS)) {   // flat-faceted stainless / glass highlight
                V3 hv = vnorm(vadd(SUN, vnorm(vsub(eye, p[0]))));
                float s = powf(fmaxf(vdot(nrm, hv), 0.0f), t->kind == SURF_GLASS ? 40.0f : 14.0f);
                col = brighten(col, s * (t->kind == SURF_GLASS ? 0.55f : 0.30f));
            }
            DrawTriangle3D(RV(p[0]), RV(p[1]), RV(p[2]), col);
            if (t->edges) {
                Color edge = c->def->smooth ? (Color){20, 20, 22, 255} : lit(base, nrm, 0.45f);
                V3 lift = vscale(nrm, c->def->smooth ? 0.006f : 0.0f);
                for (int e = 0; e < 3; e++)
                    if (t->edges >> e & 1) edge_push(vadd(p[e], lift), vadd(p[(e + 1) % 3], lift), edge);
            }
        }
        edge_flush();
    } else {
        for (int i = 0; i < c->nb; i++) {
            const Beam *B = &c->b[i];
            if (B->broken) continue;
            Color col;
            if (B->type == BEAM_NORMAL) {
                float s = fminf(fabsf(B->stress), 1.0f);
                float d = fminf(fabsf(B->rest - B->rest0) / B->rest0 * 6.0f, 1.0f);
                float t = fmaxf(s * 0.6f, d);
                col = (Color){(unsigned char)(60 + 195 * t), (unsigned char)(220 - 170 * t), (unsigned char)(90 - 60 * t), 255};
            } else {
                col = B->type == BEAM_CABLE ? (Color){120, 160, 255, 255} : (Color){255, 120, 255, 255};   // straps / joints
            }
            DrawLine3D(RV(c->n[B->a].p), RV(c->n[B->b].p), col);
        }
        for (int i = 0; i < c->nn; i++) DrawSphere(RV(c->n[i].p), 0.03f, (Color){255, 230, 120, 255});
    }

    if (interior && !beamView) draw_interior(c, eye);
    if ((interior || c->glassBrokenCount) && !beamView) draw_cabin(c, eye);
    if (!beamView && c->def->smooth) {               // black grille + lower intake up front, diffuser at the back
        // Corner-lamp cars: lights[0] / lights[2] span the nose / tail ring as {top L, top R, belt L, belt R}.
        // Within a ring, floor-edge nodes are two places from the belt nodes (P_BLL - 2 = P_FL, P_BLR + 2 = P_FR).
        int bL = c->lights[0].q[2], bR = c->lights[0].q[3];
        LightStrip grille = {{bL, bR, bL - 2, bR + 2}, 0.45f, 0.30f, 0.70f, 1.0f, 0};
        LightStrip intake = {{bL - 2, bR + 2, bL, bR}, 0.40f, 0.12f, 0.88f, 1.0f, 0};
        int tL = c->lights[2].q[2], tR = c->lights[2].q[3];
        LightStrip diffuser = {{tL - 2, tR + 2, tL, tR}, 0.45f, 0.08f, 0.92f, -1.0f, 0};
        draw_lightbar(c, &grille, (Color){16, 16, 18, 255});
        draw_lightbar(c, &intake, (Color){24, 24, 26, 255});
        draw_lightbar(c, &diffuser, (Color){22, 22, 24, 255});
    }
    if (!beamView && c->mirrorNode[0] >= 0) {        // door mirrors on the A-pillar bases
        for (int s = 0; s < 2; s++) {
            V3 p = c->n[c->mirrorNode[s]].p, q = c->n[c->mirrorNode[s + 2]].p;
            V3 f = vnorm(vsub(p, q)), out = vscale(c->right, s ? 1.0f : -1.0f), up = c->up;
            V3 ctr = vadd(vadd(p, vscale(out, 0.12f)), vadd(vscale(up, 0.07f), vscale(f, -0.12f)));
            draw_obox(vadd(p, vadd(vscale(out, 0.04f), vadd(vscale(up, 0.03f), vscale(f, -0.10f)))), vscale(f, 0.04f), vscale(up, 0.015f), vscale(out, 0.04f), trim, eye);
            draw_obox(ctr, vscale(f, 0.045f), vscale(up, 0.048f), vscale(out, 0.08f), body, eye);
            draw_obox(vadd(ctr, vscale(f, -0.047f)), vscale(f, 0.004f), vscale(up, 0.040f), vscale(out, 0.07f), (Color){150, 160, 170, 255}, eye);   // mirror glass
        }
    }
    if (!beamView && c->spoilerNode[0] >= 0) {       // roof spoiler over the hatch
        V3 a = c->n[c->spoilerNode[0]].p, b = c->n[c->spoilerNode[1]].p;
        V3 back = vnorm(vsub(vscale(vadd(a, b), 0.5f), vscale(vadd(c->n[c->spoilerNode[2]].p, c->n[c->spoilerNode[3]].p), 0.5f)));
        back = vnorm(vsub(back, vscale(c->up, vdot(back, c->up) + 0.15f)));      // nearly level, a touch down
        V3 lift = vscale(c->up, 0.02f);
        V3 a2 = vadd(vadd(a, vscale(back, 0.24f)), lift), b2 = vadd(vadd(b, vscale(back, 0.24f)), lift);
        V3 a3 = vsub(a2, vscale(c->up, 0.05f)), b3 = vsub(b2, vscale(c->up, 0.05f));
        V3 n = vnorm(vcross(vsub(b, a), vsub(a2, a)));
        if (vdot(n, c->up) < 0) n = vscale(n, -1);
        Color top = shade_paint(body, n, a2, eye, 1.0f), lip = shade_paint(trim, back, a3, eye, 0.3f);
        DrawTriangle3D(RV(a), RV(b), RV(b2), top); DrawTriangle3D(RV(a), RV(b2), RV(a2), top);
        DrawTriangle3D(RV(a2), RV(b2), RV(b3), lip); DrawTriangle3D(RV(a2), RV(b3), RV(a3), lip);
        DrawTriangle3D(RV(a), RV(a2), RV(a3), lip); DrawTriangle3D(RV(b), RV(b2), RV(b3), lip);
    }

    if (!beamView && c->type == VEH_SEMI) draw_semi_parts(c);
    if (!beamView && police) draw_police_parts(c);
    if (!beamView && c->type == VEH_FUELTRUCK) draw_fueltruck_parts(c);
    if (!beamView && c->type == VEH_AMBULANCE) draw_ambulance_parts(c);
    for (int i = 0; i < c->nw; i++) draw_wheel(c, i);
}

// Worth drawing this car? Near enough, and not well behind the camera.
int car_in_view(const Car *c, Camera3D cam, float range) {
    V3 eye = v3(cam.position.x, cam.position.y, cam.position.z), d = vsub(c->pos, eye);
    float d2 = vdot(d, d);
    if (d2 > range * range) return 0;
    V3 f = vnorm(vsub(v3(cam.target.x, cam.target.y, cam.target.z), eye));
    return d2 < 15.0f * 15.0f || vdot(d, f) > -6.0f;
}
