// Materials and primitive shapes for the paint shader.
#include "gfx/materials.h"
#include "core/util.h"
#include "gfx/env.h"
#include "gfx/car_draw.h"

int pbrOn;                               // drawing between post_paint_begin/end
int depthOnly;                           // drawing the shadow map: skip decals
Color pbr(Color base, V3 n, int mat) { rlNormal3f(n.x, n.y, n.z); base.a = (unsigned char)mat; return base; }

// Paint shading for one point. Under the paint shader this just hands over the normal and a material;
// otherwise (CPU fallback) baked-style sun/ambient, a sky reflection toward grazing angles, a highlight.
Color shade_paint(Color base, V3 n, V3 p, V3 eye, float gloss) {
    if (pbrOn) return pbr(base, n, gloss >= 0.95f ? MAT_PAINT : gloss >= 0.5f ? MAT_GLOSS : gloss > 0.05f ? MAT_SATIN : MAT_MATTE);
    if (depthOnly) return base;                 // shadow map: colour is irrelevant
    Color col = lit(base, n, 1.0f);
    V3 v = vnorm(vsub(eye, p));
    float fres = 0.10f + 0.55f * powf(1.0f - fmaxf(vdot(n, v), 0.0f), 3.0f);
    float up = fmaxf(n.y, 0.0f);
    V3 sk = vlerp(v3(ENV->horizonAway.x, ENV->horizonAway.y, ENV->horizonAway.z), v3(ENV->zenith.x, ENV->zenith.y, ENV->zenith.z), up);
    Color skc = {(unsigned char)fminf(255, 255 * powf(sk.x * 1.6f, 0.4545f)), (unsigned char)fminf(255, 255 * powf(sk.y * 1.6f, 0.4545f)), (unsigned char)fminf(255, 255 * powf(sk.z * 1.6f, 0.4545f)), 255};
    float f = fres * gloss;
    col = (Color){(unsigned char)(col.r + (skc.r - col.r) * f), (unsigned char)(col.g + (skc.g - col.g) * f), (unsigned char)(col.b + (skc.b - col.b) * f), 255};
    V3 hv = vnorm(vadd(SUN, v));
    float spec = powf(fmaxf(vdot(n, hv), 0.0f), 60.0f) * 0.6f * gloss + powf(fmaxf(vdot(n, hv), 0.0f), 8.0f) * 0.08f;
    return brighten(col, spec);
}

// An oriented box (centre, three half-axis vectors), lit per face.
float oboxGloss = 0.6f;                  // set to 0 for matte cabin trim
void draw_obox(V3 c, V3 ax, V3 ay, V3 az, Color col, V3 eye) {
    V3 axes[3] = {ax, ay, az};
    for (int a = 0; a < 3; a++)
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            V3 n = vscale(axes[a], (float)sgn), u = axes[(a + 1) % 3], w = axes[(a + 2) % 3];
            V3 fc = vadd(c, n);
            V3 q0 = vsub(vsub(fc, u), w), q1 = vsub(vadd(fc, u), w), q2 = vadd(vadd(fc, u), w), q3 = vadd(vsub(fc, u), w);
            Color k = oboxGloss > 0 ? shade_paint(col, vnorm(n), fc, eye, oboxGloss) : pbrOn ? pbr(col, vnorm(n), MAT_MATTE) : lit(col, vnorm(n), 1.15f);
            DrawTriangle3D(RV(q0), RV(q1), RV(q2), k); DrawTriangle3D(RV(q0), RV(q2), RV(q3), k);
        }
}

// A triangle with one normal and material.
void ptri(V3 a, V3 b, V3 d, V3 n, Color col, int mat) {
    Color k = pbrOn ? pbr(col, n, mat) : col;
    DrawTriangle3D(RV(a), RV(b), RV(d), k);
}
// A box given its centre and three half-axis vectors.
void pbox(V3 c, V3 ax, V3 ay, V3 az, Color col, int mat) {
    V3 axes[3] = {ax, ay, az};
    for (int a = 0; a < 3; a++)
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            V3 n = vscale(axes[a], (float)sgn), u = axes[(a + 1) % 3], w = axes[(a + 2) % 3];
            V3 fc = vadd(c, n), nn = vnorm(n);
            V3 q0 = vsub(vsub(fc, u), w), q1 = vsub(vadd(fc, u), w), q2 = vadd(vadd(fc, u), w), q3 = vadd(vsub(fc, u), w);
            ptri(q0, q1, q2, nn, col, mat); ptri(q0, q2, q3, nn, col, mat);
        }
}
// A cylinder or cone frustum from a (radius r0) to b (radius r1), smooth-shaded; caps: 1 = at a, 2 = at b.
void pcyl(V3 a, V3 b, float r0, float r1, int sides, Color col, int mat, int caps) {
    V3 ax = vnorm(vsub(b, a));
    V3 u = vnorm(vcross(ax, fabsf(ax.y) < 0.9f ? v3(0, 1, 0) : v3(1, 0, 0))), w = vcross(ax, u);
    float len = vlen(vsub(b, a)), slope = len > 1e-5f ? (r0 - r1) / len : 0.0f;
    if (len < 0.004f) slope = r0 > r1 ? 50.0f : -50.0f;          // a flat ring: normal along the axis
    unsigned char al = (unsigned char)(pbrOn ? mat : 255);
    rlBegin(RL_TRIANGLES);
    rlColor4ub(col.r, col.g, col.b, al);
    for (int i = 0; i < sides; i++) {
        float a0 = i * 6.2831853f / sides, a1 = (i + 1) * 6.2831853f / sides;
        V3 d0 = vadd(vscale(u, cosf(a0)), vscale(w, sinf(a0))), d1 = vadd(vscale(u, cosf(a1)), vscale(w, sinf(a1)));
        V3 n0 = vnorm(vadd(d0, vscale(ax, slope))), n1 = vnorm(vadd(d1, vscale(ax, slope)));
        V3 p0 = vadd(a, vscale(d0, r0)), p1 = vadd(a, vscale(d1, r0)), q0 = vadd(b, vscale(d0, r1)), q1 = vadd(b, vscale(d1, r1));
        rlNormal3f(n0.x, n0.y, n0.z); rlVertex3f(p0.x, p0.y, p0.z); rlVertex3f(q0.x, q0.y, q0.z);
        rlNormal3f(n1.x, n1.y, n1.z); rlVertex3f(q1.x, q1.y, q1.z);
        rlNormal3f(n0.x, n0.y, n0.z); rlVertex3f(p0.x, p0.y, p0.z);
        rlNormal3f(n1.x, n1.y, n1.z); rlVertex3f(q1.x, q1.y, q1.z); rlVertex3f(p1.x, p1.y, p1.z);
        if (caps & 1) { rlNormal3f(-ax.x, -ax.y, -ax.z); rlVertex3f(a.x, a.y, a.z); rlVertex3f(p1.x, p1.y, p1.z); rlVertex3f(p0.x, p0.y, p0.z); }
        if (caps & 2) { rlNormal3f(ax.x, ax.y, ax.z); rlVertex3f(b.x, b.y, b.z); rlVertex3f(q0.x, q0.y, q0.z); rlVertex3f(q1.x, q1.y, q1.z); }
    }
    rlEnd();
}
V3 part(const Car *c, int node, float x, float y, float z) {   // a car-local point, moved with a nearby node
    V3 d = vsub(v3(x, y, z), c->rest[node]);
    return vadd(c->n[node].p, vadd(vadd(vscale(c->fwd, d.x), vscale(c->up, d.y)), vscale(c->right, d.z)));
}
void lbox(const Car *c, int node, float x0, float x1, float y0, float y1, float z0, float z1, Color col, int mat) {
    pbox(part(c, node, 0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1)), vscale(c->fwd, 0.5f * (x1 - x0)), vscale(c->up, 0.5f * (y1 - y0)), vscale(c->right, 0.5f * (z1 - z0)), col, mat);
}
