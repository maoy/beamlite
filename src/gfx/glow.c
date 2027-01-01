// Lit windows and lamp heads (GLOW), light pools (POOL), and each building's vertex ranges.
#include "gfx/glow.h"
#include "gfx/mesh.h"
#include "gfx/buildings.h"

// Glowing surfaces (lit windows, lamp heads) go in GLOW; additive light pools on walls and
// the ground go in POOL. Both are drawn only when the environment has its lights on.

MeshB GLOW = {.flat = 1}, POOL = {.flat = 1};
VRange rngCity[MAX_BLD], rngGlow[MAX_BLD], rngPool[MAX_BLD], rngScreen[MAX_BLD], rngScreenPool[MAX_BLD];
const Color WARM = {255, 196, 128, 255}, LAMP = {255, 214, 160, 255};

Color scale_col(Color c, float k) {
    return (Color){(unsigned char)fminf(255, c.r * k), (unsigned char)fminf(255, c.g * k), (unsigned char)fminf(255, c.b * k), 255};
}

// Radial pool on the ground: bright centre fading to nothing at radius R.
void ground_pool(V3 c, float R, Color col) {
    Color off = {0, 0, 0, 255};
    V3 cc = v3(c.x, lth(c.x, c.z) + 0.05f, c.z);
    for (int k = 0; k < 14; k++) {
        float a0 = 6.2831853f * k / 14, a1 = 6.2831853f * (k + 1) / 14;
        V3 p0 = v3(c.x + cosf(a0) * R, 0, c.z + sinf(a0) * R), p1 = v3(c.x + cosf(a1) * R, 0, c.z + sinf(a1) * R);
        p0.y = lth(p0.x, p0.z) + 0.05f; p1.y = lth(p1.x, p1.z) + 0.05f;
        // Mid ring keeps the falloff soft instead of a linear cone.
        V3 m0 = vlerp(cc, p0, 0.5f), m1 = vlerp(cc, p1, 0.5f);
        m0.y = lth(m0.x, m0.z) + 0.05f; m1.y = lth(m1.x, m1.z) + 0.05f;
        Color mid = scale_col(col, 0.35f);
        mb_tri3(&POOL, cc, m0, m1, col, mid, mid);
        mb_tri3(&POOL, m0, p0, p1, mid, off, off);
        mb_tri3(&POOL, m0, p1, m1, mid, off, mid);
    }
}

// A lamp on a facade at (u along it, y up): fixture, glowing lens, a wash down the wall, a pool below.
void wall_lamp(MeshB *m, const Building *B, int s, float u, float y) {
    V3 o, a, n; float len;
    facade(B, s, &o, &a, &n, &len);
    V3 p = vadd(vadd(o, vscale(a, u)), v3(0, B->ground + y, 0));
    V3 q = vadd(p, vscale(n, 0.28f));
    V3 mn = v3(fminf(p.x, q.x) - 0.18f * fabsf(a.x), p.y - 0.10f, fminf(p.z, q.z) - 0.18f * fabsf(a.z));
    V3 mx = v3(fmaxf(p.x, q.x) + 0.18f * fabsf(a.x), p.y + 0.12f, fmaxf(p.z, q.z) + 0.18f * fabsf(a.z));
    box_shell(m, mn, mx, (Color){40, 40, 42, 255}, (Color){40, 40, 42, 255});
    // Lens on the underside.
    V3 l0 = v3(mn.x, mn.y - 0.01f, mn.z), l1 = v3(mx.x, mn.y - 0.01f, mn.z), l2 = v3(mx.x, mn.y - 0.01f, mx.z), l3 = v3(mn.x, mn.y - 0.01f, mx.z);
    mb_quad(&GLOW, l0, l1, l2, l3, LAMP, v3(0, 1e4f, 0)); 
    // Keep the light wash in front of doors and trim. The fire station doors sit at 5 cm.
    V3 w0 = vadd(p, vscale(n, 0.12f));
    V3 b0 = vadd(vadd(w0, vscale(a, -2.6f)), v3(0, -y, 0)), b1 = vadd(vadd(w0, vscale(a, 2.6f)), v3(0, -y, 0));
    V3 s0 = vadd(w0, vscale(a, -0.9f)), s1 = vadd(w0, vscale(a, 0.9f));
    Color hot = scale_col(LAMP, 0.55f), off = {0, 0, 0, 255};
    mb_tri3(&POOL, s0, s1, b1, hot, hot, off);
    mb_tri3(&POOL, s0, b1, b0, hot, off, off);
    // Pool on the ground in front.
    V3 g = vadd(p, vscale(n, 1.8f));
    ground_pool(g, 4.2f, scale_col(LAMP, 0.42f));
}
