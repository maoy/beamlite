// Draws the airliners and the helicopter, and their lights.
#include "gfx/aircraft_draw.h"
#include "core/util.h"
#include "gfx/mesh.h"
#include "gfx/scene_airport.h"
#include "gfx/materials.h"

// A soft-body airliner, drawn from its current node positions so dents and bends show.
static V3 afN[MAX_NODES];
// Skin whose frame has pulled apart is gone: don't stretch a triangle across the gap.
static int af_torn(const Car *c, const Tri *t) {
    for (int e = 0; e < 3; e++) {
        V3 d = vsub(c->n[t->v[e]].p, c->n[t->v[(e + 1) % 3]].p);
        if (vdot(d, d) > 2.1f * t->e0[e] * t->e0[e]) return 1;       // an edge 45% longer than built
    }
    return 0;
}
static int af_split(const Car *c, int a, int b) {                   // have two nodes moved well apart?
    V3 d = vsub(c->n[a].p, c->n[b].p), r = vsub(c->rest[a], c->rest[b]);
    return vdot(d, d) > 2.1f * vdot(r, r);
}
static V3 af_lerp_out(const Airframe *A, int a, int b, float t, float out) {
    V3 p = vlerp(A->c.n[a].p, A->c.n[b].p, t);
    return vadd(p, vscale(vnorm(vlerp(afN[a], afN[b], t)), out));
}
// A patch on the fuselage skin between two frames: s along the bay (0 frame r0, 1 frame r1), h between
// two longerons a and b (outside 0..1 runs on past them), lifted just off the skin; both faces.
static V3 skin_pt(const Airframe *A, const int *r0, const int *r1, int a, int b, float s, float h) {
    return vlerp(af_lerp_out(A, r0[a], r0[b], h, 0.03f), af_lerp_out(A, r1[a], r1[b], h, 0.03f), s);
}
static void skin_quad(const Airframe *A, const int *r0, const int *r1, int a, int b, float s0, float s1, float h0, float h1, Color col, V3 eye) {
    V3 p00 = skin_pt(A, r0, r1, a, b, s0, h0), p10 = skin_pt(A, r0, r1, a, b, s1, h0), p11 = skin_pt(A, r0, r1, a, b, s1, h1), p01 = skin_pt(A, r0, r1, a, b, s0, h1);
    Color g = shade_paint(col, afN[r0[a]], p00, eye, 1.0f);
    DrawTriangle3D(RV(p00), RV(p10), RV(p11), g); DrawTriangle3D(RV(p00), RV(p11), RV(p01), g);
    DrawTriangle3D(RV(p00), RV(p11), RV(p10), g); DrawTriangle3D(RV(p00), RV(p01), RV(p11), g);
}
// Helicopter parts that aren't skin: the rotors (turning with the rotor angle, coning up under load
// and drooping at rest, splintered stubs once they've struck something), mast and head, skid tubes.
static void heli_blade(V3 hub, V3 axis, V3 d, float r0, float r1, float cone, float chord, Color col) {
    V3 root = vadd(hub, vscale(d, r0)), tip = vadd(vadd(hub, vscale(d, r1)), vscale(axis, cone));
    V3 span = vscale(vsub(tip, root), 0.5f), ch = vnorm(vcross(axis, d));
    V3 thick = vnorm(vcross(ch, span));
    pbox(vadd(root, span), span, vscale(thick, 0.035f), vscale(ch, chord * 0.5f), col, MAT_SATIN);
}
static void draw_heli_parts(const Airframe *A, V3 eye) {
    const Car *c = &A->c;
    Color dark = {38, 40, 44, 255}, metal = {150, 152, 158, 255}, blade = {52, 54, 58, 255};
    V3 m0 = c->n[A->mast[0]].p, hub = c->n[A->mast[1]].p;
    V3 axis = vnorm(vsub(hub, m0));
    if (!af_split(c, A->mast[0], A->mast[1])) {
        pcyl(vsub(m0, vscale(axis, 0.15f)), hub, 0.11f, 0.09f, 10, metal, MAT_STEEL, 0);
        pcyl(vsub(hub, vscale(axis, 0.12f)), vadd(hub, vscale(axis, 0.14f)), 0.26f, 0.20f, 12, dark, MAT_SATIN, 3);
        V3 e1 = vnorm(vsub(A->fwd, vscale(axis, vdot(A->fwd, axis)))), e2 = vcross(axis, e1);
        float cone = A->rpm < 0.35f ? -0.38f * (1.0f - A->rpm / 0.35f) : 0.22f * fminf(A->lift, 1.4f);
        for (int b = 0; b < 3; b++) {
            float a = A->rotorAngle + b * 2.0943951f;
            V3 d = vadd(vscale(e1, cosf(a)), vscale(e2, sinf(a)));
            float len = A->rotorBroken ? 0.6f + 0.35f * (float)((A->seed >> (b * 3)) & 7) / 7.0f : 5.35f;
            heli_blade(hub, axis, d, 0.22f, len, A->rotorBroken ? 0.0f : cone, 0.30f, blade);
            if (!A->rotorBroken) heli_blade(hub, axis, d, len - 0.55f, len, cone + 0.004f, 0.305f, (Color){210, 210, 214, 255});   // painted tips
        }
    }
    // Tail rotor: two blades turning in the boom's vertical plane, on the left of the fin.
    V3 tr = c->n[A->trHub].p, tax = vscale(A->right, -1.0f);
    pcyl(tr, vadd(tr, vscale(A->right, 0.22f)), 0.06f, 0.06f, 8, metal, MAT_STEEL, 0);
    for (int b = 0; b < 2; b++) {
        float a = A->trAngle + b * 3.14159265f;
        V3 d = vadd(vscale(A->fwd, cosf(a)), vscale(A->up, sinf(a)));
        heli_blade(tr, tax, d, 0.08f, A->tailBroken ? 0.25f : 0.82f, 0.0f, 0.16f, blade);
    }
    // Skids and cross tubes.
    for (int sd = 0; sd < 2; sd++) {
        const int *S = A->skid[sd];
        for (int i = 0; i + 1 < 5; i++) if (!af_split(c, S[i], S[i + 1])) pcyl(c->n[S[i]].p, c->n[S[i + 1]].p, 0.05f, 0.05f, 8, metal, MAT_STEEL, 0);
        int fl = sd ? 4 : 1;                                      // belt node on this side, where the tube meets the floor
        for (int f = 0; f < 2; f++) {
            int foot = S[1 + 2 * f], top = A->ring[f ? 3 : 1][fl];
            if (af_split(c, foot, top)) continue;
            V3 a = c->n[foot].p, b = vlerp(c->n[top].p, c->n[A->ring[f ? 3 : 1][sd ? 5 : 0]].p, 0.6f);
            pcyl(a, b, 0.045f, 0.045f, 8, metal, MAT_STEEL, 0);
        }
    }
    for (int f = 0; f < 2; f++) {                                  // the cross tubes under the floor
        int a = A->ring[f ? 3 : 1][0], b = A->ring[f ? 3 : 1][5];
        pcyl(vadd(c->n[a].p, vscale(A->up, -0.12f)), vadd(c->n[b].p, vscale(A->up, -0.12f)), 0.045f, 0.045f, 8, metal, MAT_STEEL, 0);
    }
    (void)eye;
}

// Culling for the airframes (each is a few hundred immediate-mode triangles): any part of its bounds in
// front of the camera, or within reach of the shadow map's focus.
int airframe_in_view(const Airframe *A, Camera3D cam) {
    V3 ctr = vscale(vadd(A->c.bmin, A->c.bmax), 0.5f), eye = v3(cam.position.x, cam.position.y, cam.position.z);
    V3 f = vnorm(vsub(v3(cam.target.x, cam.target.y, cam.target.z), eye));
    V3 d = vsub(ctr, eye);
    if (vdot(d, d) > 1500.0f * 1500.0f) return 0;             // beyond that the fog has it
    return vdot(d, f) > -0.5f * vlen(vsub(A->c.bmax, A->c.bmin));
}
int airframe_near(const Airframe *A, V3 p, float r) {
    float dx = fmaxf(fmaxf(A->c.bmin.x - p.x, p.x - A->c.bmax.x), 0.0f), dz = fmaxf(fmaxf(A->c.bmin.z - p.z, p.z - A->c.bmax.z), 0.0f);
    return dx * dx + dz * dz < r * r;
}

void draw_airframe(const Airframe *A, int beamView, V3 eye) {
    const Car *c = &A->c;
    if (beamView) {
        for (int i = 0; i < c->nb; i++) {
            const Beam *B = &c->b[i];
            if (B->broken) continue;
            float d = fminf(fabsf(B->rest - B->rest0) / B->rest0 * 12.0f, 1.0f), s = fminf(fabsf(B->stress), 1.0f), t = fmaxf(s * 0.5f, d);
            DrawLine3D(RV(c->n[B->a].p), RV(c->n[B->b].p), (Color){(unsigned char)(60 + 195 * t), (unsigned char)(220 - 170 * t), (unsigned char)(90 - 60 * t), 255});
        }
        return;
    }
    // The airliners are all white: a warm pale belly, white wings, tail and engines, dark glass.
    int heli = A->kind == AC_HELI;
    Color liv = heli ? LIVERY[A->seed % 6] : (Color){240, 241, 244, 255};
    Color pal[7] = {{236, 237, 240, 255}, heli ? (Color){196, 198, 202, 255} : (Color){236, 214, 200, 255}, liv, {44, 56, 72, 255},
                    heli ? (Color){205, 207, 212, 255} : (Color){234, 235, 238, 255}, heli ? (Color){176, 178, 184, 255} : (Color){236, 237, 240, 255}, {36, 36, 40, 255}};
    Color accent = liv;
    if (A->look.set) {                                  // the customize menu's colours
        Color b = {(unsigned char)(A->look.body.x * 255), (unsigned char)(A->look.body.y * 255), (unsigned char)(A->look.body.z * 255), 255};
        accent = (Color){(unsigned char)(A->look.accent.x * 255), (unsigned char)(A->look.accent.y * 255), (unsigned char)(A->look.accent.z * 255), 255};
        if (heli) { pal[0] = b; pal[2] = accent; }    // most of the helicopter is pal[0]; pal[2] its stripes
        else {
            pal[0] = pal[4] = pal[5] = b;
            pal[1] = (Color){(unsigned char)(b.r * 0.93f + 8), (unsigned char)(b.g * 0.88f), (unsigned char)(b.b * 0.84f), 255};   // a warmer belly
            pal[2] = A->look.scheme ? accent : b;       // the fin
        }
    }
    // Blob shadow of the belly, wings and stabilisers (only without real shadows).
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    for (int i = 0; i < c->nt && !post_shadow_active() && !depthOnly; i++) {
        if (A->paint[i] != 1 || af_torn(c, &c->t[i])) continue;
        const Tri *t = &c->t[i];
        Vector3 p[3];
        for (int k = 0; k < 3; k++) { V3 v = c->n[t->v[k]].p; p[k] = (Vector3){v.x, lth(v.x, v.z) + 0.05f, v.z}; }
        DrawTriangle3D(p[0], p[1], p[2], (Color){0, 0, 0, 70});
        DrawTriangle3D(p[0], p[2], p[1], (Color){0, 0, 0, 70});
    }
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    // Fuselage: smooth normals from the fuselage skin only.
    for (int i = 0; i < c->nn; i++) afN[i] = v3(0, 0, 0);
    for (int i = 0; i < A->nFusTris; i++) {
        const Tri *t = &c->t[i];
        V3 a = c->n[t->v[0]].p, fn = vcross(vsub(c->n[t->v[1]].p, a), vsub(c->n[t->v[2]].p, a));
        for (int k = 0; k < 3; k++) afN[t->v[k]] = vadd(afN[t->v[k]], fn);
    }
    for (int i = 0; i < c->nn; i++) afN[i] = vnorm(afN[i]);
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < A->nFusTris; i++) {
        const Tri *t = &c->t[i];
        if (af_torn(c, t)) continue;
        Color base = pal[A->paint[i]];
        float gloss = A->paint[i] == 3 ? 1.0f : 0.55f;
        for (int k = 0; k < 3; k++) {
            V3 p = c->n[t->v[k]].p;
            Color col = shade_paint(base, afN[t->v[k]], p, eye, gloss);
            rlColor4ub(col.r, col.g, col.b, col.a);
            rlVertex3f(p.x, p.y, p.z);
        }
    }
    rlEnd();
    // Wings, engines and tail: flat-shaded, both faces of the thin parts.
    for (int i = A->nFusTris; i < c->nt; i++) {
        const Tri *t = &c->t[i];
        if (af_torn(c, t)) continue;
        V3 p[3] = {c->n[t->v[0]].p, c->n[t->v[1]].p, c->n[t->v[2]].p};
        V3 nrm = vnorm(vcross(vsub(p[1], p[0]), vsub(p[2], p[0])));
        Color col = A->paint[i] == 6 ? (pbrOn ? pbr(pal[6], nrm, MAT_MATTE) : pal[6]) : A->paint[i] == 5 && pbrOn && heli ? pbr(pal[5], nrm, MAT_STEEL) : shade_paint(pal[A->paint[i]], nrm, p[0], eye, 0.6f);
        DrawTriangle3D(RV(p[0]), RV(p[1]), RV(p[2]), col);
        if (A->paint[i] == 2) DrawTriangle3D(RV(p[0]), RV(p[2]), RV(p[1]), shade_paint(pal[2], vscale(nrm, -1), p[0], eye, 0.6f));
    }
    if (A->kind == AC_HELI) { draw_heli_parts(A, eye); return; }
    // A cheatline in the accent colour under the windows (customize menu: "Cheatline" scheme).
    if (A->look.set && A->look.scheme == 1)
        for (int side = 0; side < 2; side++) {
            int cl = side ? 6 : 9, ch = side ? 5 : 0;
            for (int i = 1; i < 14; i++) {
                const int *r0 = A->ring[i], *r1 = A->ring[i + 1];
                if (af_split(c, r0[cl], r1[cl]) || af_split(c, r0[ch], r1[ch]) || af_split(c, r0[cl], r0[ch])) continue;
                skin_quad(A, r0, r1, cl, ch, 0.0f, 1.0f, 0.62f, 0.86f, accent, eye);
            }
        }
    // Cabin windows, three to a frame bay, and a door at each end of the cabin, on both sides.
    Color win = {34, 38, 48, 255}, edge = {120, 122, 128, 255};
    for (int side = 0; side < 2; side++) {
        int wl = side ? 5 : 0, wh = side ? 4 : 1;
        for (int i = 2; i < 13; i++) {
            const int *r0 = A->ring[i], *r1 = A->ring[i + 1];
            if (af_split(c, r0[wl], r1[wl]) || af_split(c, r0[wh], r1[wh]) || af_split(c, r0[wl], r0[wh]) || af_split(c, r1[wl], r1[wh])) continue;
            if (i == 2 || i == 12) {                                     // a door: its outline, below and through the window line
                const float s0 = 0.30f, s1 = 0.62f, h0 = -0.95f, h1 = 0.64f, ts = 0.022f, th = 0.03f;
                skin_quad(A, r0, r1, wl, wh, s0, s1, h1 - th, h1, edge, eye);
                skin_quad(A, r0, r1, wl, wh, s0, s1, h0, h0 + th, edge, eye);
                skin_quad(A, r0, r1, wl, wh, s0, s0 + ts, h0, h1, edge, eye);
                skin_quad(A, r0, r1, wl, wh, s1 - ts, s1, h0, h1, edge, eye);
                skin_quad(A, r0, r1, wl, wh, s0 + 0.06f, s0 + 0.14f, 0.32f, 0.50f, win, eye);   // its little window
                continue;
            }
            for (int w = 0; w < 3; w++) {
                float sc = (w + 0.5f) / 3.0f;
                skin_quad(A, r0, r1, wl, wh, sc - 0.085f, sc + 0.085f, 0.26f, 0.58f, win, eye);
            }
        }
    }
    // Winglets: swept back and turned up at each wingtip.
    for (int sd = 0; sd < 2 && !A->look.noWinglets; sd++) {
        int le = A->wing[sd][3][0], te = A->wing[sd][3][2];
        if (af_split(c, le, te)) continue;
        V3 a = c->n[le].p, b = c->n[te].p, out = vscale(A->right, sd ? -1.0f : 1.0f);
        V3 up = vadd(vscale(A->up, 2.3f), vscale(out, 0.45f));
        V3 a2 = vadd(vadd(vlerp(a, b, 0.55f), up), vscale(A->fwd, -0.5f)), b2 = vadd(vadd(b, up), vscale(A->fwd, -0.6f));
        V3 n = vnorm(vcross(vsub(b, a), vsub(a2, a)));
        Color w1 = shade_paint(pal[4], n, a, eye, 0.6f), w2 = shade_paint(pal[4], vscale(n, -1), a, eye, 0.6f);
        DrawTriangle3D(RV(a), RV(b), RV(b2), w1); DrawTriangle3D(RV(a), RV(b2), RV(a2), w1);
        DrawTriangle3D(RV(a), RV(b2), RV(b), w2); DrawTriangle3D(RV(a), RV(a2), RV(b2), w2);
    }
    // Engines: a round white cowling over the six-sided nacelle, a dark fan face and a pale spinner.
    for (int sd = 0; sd < 2; sd++) {
        V3 f = v3(0, 0, 0), r = v3(0, 0, 0);
        int torn = 0;
        for (int k = 0; k < AF_EN; k++) {
            f = vadd(f, c->n[A->eng[sd][0][k]].p); r = vadd(r, c->n[A->eng[sd][1][k]].p);
            torn |= af_split(c, A->eng[sd][0][k], A->eng[sd][1][k]);
        }
        if (torn) continue;
        f = vscale(f, 1.0f / AF_EN); r = vscale(r, 1.0f / AF_EN);
        V3 ax = vnorm(vsub(f, r));
        pcyl(vadd(f, vscale(ax, 0.15f)), vsub(r, vscale(ax, 0.1f)), 1.05f, 0.82f, 20, pal[5], MAT_GLOSS, 0);
        pcyl(vadd(f, vscale(ax, 0.16f)), vadd(f, vscale(ax, 0.10f)), 0.92f, 0.92f, 20, pal[6], MAT_MATTE, 1);
        pcyl(vadd(f, vscale(ax, 0.10f)), vadd(f, vscale(ax, 0.55f)), 0.30f, 0.02f, 12, (Color){200, 202, 208, 255}, MAT_STEEL, 0);
        pcyl(vsub(r, vscale(ax, 0.1f)), vsub(r, vscale(ax, 0.6f)), 0.55f, 0.30f, 14, (Color){70, 72, 78, 255}, MAT_STEEL, 0);   // exhaust cone
    }
    // Landing gear: struts and wheels, following the nodes.
    V3 fwd = vnorm(vsub(c->n[A->noseNode].p, c->n[A->tailNode].p)), ax = vnorm(vcross(fwd, v3(0, 1, 0)));
    Color strut = {150, 150, 156, 255}, tyre = {30, 30, 32, 255};
    for (int g = 0; g < 3; g++) {
        V3 w0 = c->n[A->gearWheel[g][0]].p, w1 = c->n[A->gearWheel[g][1]].p, top = c->n[A->gear[g][1]].p;
        if (af_split(c, A->gearWheel[g][0], A->gear[g][1]) || af_split(c, A->gearWheel[g][0], A->gearWheel[g][1])) continue;   // leg torn off
        float r = g ? 0.55f : 0.4f;
        V3 hub = vadd(vscale(vadd(w0, w1), 0.5f), v3(0, r, 0));
        pcyl(hub, top, 0.14f, 0.14f, 8, strut, MAT_STEEL, 0);
        for (int k = 0; k < 2; k++) {
            V3 wc = vadd(k ? w1 : w0, v3(0, r, 0));
            V3 off = g ? vscale(ax, 0.45f) : v3(0, 0, 0);
            for (int sgn = -1; sgn <= (g ? 1 : -1); sgn += 2) {
                V3 cc = vadd(wc, vscale(off, (float)sgn));
                pcyl(vsub(cc, vscale(ax, 0.17f)), vadd(cc, vscale(ax, 0.17f)), r, r, 14, tyre, MAT_MATTE, 3);
            }
        }
    }
}

// Navigation lights on the flyable airliner (emissive pass): green right tip, red left tip, white tail,
// a flashing red beacon, strobes, and landing lights at the wing roots when it's dark or you're flying.
void draw_airliner_lights(const Airframe *A, float time, int landing) {
    const Car *c = &A->c;
    V3 rt = vadd(c->n[A->wing[0][3][0]].p, vscale(A->right, 0.15f)), lt = vsub(c->n[A->wing[1][3][0]].p, vscale(A->right, 0.15f));
    V3 tail = vsub(c->n[A->tailNode].p, vscale(A->fwd, 0.1f));
    V3 top = vadd(vscale(vadd(c->n[A->ring[6][2]].p, c->n[A->ring[6][3]].p), 0.5f), vscale(A->up, 0.12f));
    post_emissive_begin(3.0f);
    DrawCube(RV(rt), 0.3f, 0.3f, 0.3f, (Color){60, 255, 100, 255});
    DrawCube(RV(lt), 0.3f, 0.3f, 0.3f, (Color){255, 40, 30, 255});
    DrawCube(RV(tail), 0.25f, 0.25f, 0.25f, WHITE);
    if (fmodf(time, 1.0f) < 0.07f) { DrawCube(RV(rt), 0.55f, 0.55f, 0.55f, WHITE); DrawCube(RV(lt), 0.55f, 0.55f, 0.55f, WHITE); }
    if (fmodf(time + 0.5f, 1.2f) < 0.15f) DrawCube(RV(top), 0.4f, 0.4f, 0.4f, (Color){255, 30, 20, 255});
    post_emissive_end();
    if (landing) {
        post_emissive_begin(5.0f);
        for (int sd = 0; sd < 2; sd++) {
            V3 p = vadd(c->n[A->wing[sd][0][1]].p, vscale(A->fwd, 0.25f));
            DrawCube(RV(p), 0.35f, 0.35f, 0.35f, (Color){255, 250, 235, 255});
        }
        post_emissive_end();
    }
}

// The helicopter's: red on the left stabiliser tip, green on the right, white at the tail, a red
// beacon on the cowling, white strobes, and a landing light under the nose.
void draw_heli_lights(const Airframe *A, float time, int landing) {
    const Car *c = &A->c;
    V3 r = c->n[A->stabTip[0]].p, l = c->n[A->stabTip[1]].p, t = vsub(c->n[A->tailNode].p, vscale(A->fwd, 0.08f));
    V3 top = vadd(vscale(vadd(c->n[A->ring[4][2]].p, c->n[A->ring[4][3]].p), 0.5f), vscale(A->up, 0.42f));
    V3 belly = vsub(vscale(vadd(c->n[A->ring[2][0]].p, c->n[A->ring[2][5]].p), 0.5f), vscale(A->up, 0.06f));
    post_emissive_begin(3.0f);
    DrawCube(RV(r), 0.16f, 0.16f, 0.16f, (Color){60, 255, 100, 255});
    DrawCube(RV(l), 0.16f, 0.16f, 0.16f, (Color){255, 40, 30, 255});
    DrawCube(RV(t), 0.14f, 0.14f, 0.14f, WHITE);
    if (fmodf(time + 0.3f, 1.1f) < 0.12f) { DrawCube(RV(top), 0.22f, 0.14f, 0.22f, (Color){255, 30, 20, 255}); DrawCube(RV(belly), 0.2f, 0.12f, 0.2f, (Color){255, 30, 20, 255}); }
    if (fmodf(time, 1.3f) < 0.06f) { DrawCube(RV(r), 0.3f, 0.3f, 0.3f, WHITE); DrawCube(RV(l), 0.3f, 0.3f, 0.3f, WHITE); }
    post_emissive_end();
    if (landing) {
        post_emissive_begin(5.0f);
        V3 p = vadd(vsub(c->n[A->noseNode].p, vscale(A->up, 0.25f)), vscale(A->fwd, -0.25f));
        DrawCube(RV(p), 0.22f, 0.12f, 0.22f, (Color){255, 250, 235, 255});
        post_emissive_end();
    }
}
