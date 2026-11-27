// Draws the person on foot.
#include "gfx/walker_draw.h"
#include "gfx/mesh.h"
#include "gfx/materials.h"
#include "game/state.h"
#include "game/walker.h"

// A soft shadow on the ground under the walker (it casts none into the sun's shadow map).
void draw_walker_shadow(void) {
    float g = lth(player.walker.p.x, player.walker.p.z), lift = fmaxf(player.walker.p.y - g, 0.0f), k = 1.0f / (1.0f + lift * 0.8f);
    V3 F = me_fwd(), R = v3(-F.z, 0, F.x), c = v3(player.walker.p.x, g + 0.03f, player.walker.p.z);
    float rf = player.walker.down > 0 ? 0.95f : 0.32f, rr = player.walker.down > 0 ? 0.35f : 0.30f;
    if (player.walker.down > 0) c = vadd(c, vscale(F, 0.7f));
    unsigned char a = (unsigned char)(110 * k);
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < 16; i++) {
        float a0 = 6.2831853f * i / 16, a1 = 6.2831853f * (i + 1) / 16;
        V3 p0 = vadd(c, vadd(vscale(F, cosf(a0) * rf), vscale(R, sinf(a0) * rr))), p1 = vadd(c, vadd(vscale(F, cosf(a1) * rf), vscale(R, sinf(a1) * rr)));
        p0.y = lth(p0.x, p0.z) + 0.03f; p1.y = lth(p1.x, p1.z) + 0.03f;
        rlColor4ub(0, 0, 0, a); rlVertex3f(c.x, c.y, c.z);
        rlColor4ub(0, 0, 0, 0); rlVertex3f(p1.x, p1.y, p1.z); rlVertex3f(p0.x, p0.y, p0.z);
    }
    rlEnd();
}
// The walker: legs and arms swinging as it goes, laid flat while knocked down.
void draw_walker(void) {
    V3 F = me_fwd(), U = v3(0, 1, 0), R = v3(-F.z, 0, F.x), base = player.walker.p;
    if (player.walker.down > 0) { V3 nU = F; F = vscale(U, -1); U = nU; base = vadd(base, v3(0, 0.15f, 0)); }
    if (player.walker.swim) base = vadd(base, v3(0, 0.0f, 0));
    float sp = sqrtf(player.walker.v.x * player.walker.v.x + player.walker.v.z * player.walker.v.z), sw = fminf(1.0f, sp / 2.0f) * (sp > 3.0f ? 0.75f : 0.5f), s = sinf(player.walker.phase);
    if (player.walker.down > 0 || !player.walker.ground) sw *= 0.3f;
    Color jeans = {44, 58, 92, 255}, shirt = {196, 78, 32, 255}, skin = {214, 170, 136, 255}, hair = {52, 38, 28, 255}, shoe = {30, 30, 32, 255};
    #define P(x, y, z) vadd(base, vadd(vadd(vscale(F, x), vscale(U, y)), vscale(R, z)))
    for (int sd = -1; sd <= 1; sd += 2) {               // legs from the hips, arms from the shoulders, swinging opposite
        float a = sw * s * sd;
        V3 d = vadd(vscale(F, sinf(a)), vscale(U, -cosf(a))), n = vadd(vscale(F, cosf(a)), vscale(U, sinf(a)));
        V3 hip = P(0, 0.92f, sd * 0.11f);
        pbox(vadd(hip, vscale(d, 0.44f)), vscale(n, 0.085f), vscale(d, 0.44f), vscale(R, 0.08f), jeans, MAT_MATTE);
        pbox(vadd(vadd(hip, vscale(d, 0.88f)), vscale(n, 0.05f)), vscale(n, 0.13f), vscale(d, 0.04f), vscale(R, 0.07f), shoe, MAT_SATIN);
        float b = -0.9f * a;
        V3 e = vadd(vscale(F, sinf(b)), vscale(U, -cosf(b))), m = vadd(vscale(F, cosf(b)), vscale(U, sinf(b)));
        V3 sh = P(0, 1.42f, sd * 0.25f);
        pbox(vadd(sh, vscale(e, 0.30f)), vscale(m, 0.06f), vscale(e, 0.30f), vscale(R, 0.055f), shirt, MAT_MATTE);
        pbox(vadd(sh, vscale(e, 0.64f)), vscale(m, 0.05f), vscale(e, 0.05f), vscale(R, 0.045f), skin, MAT_SATIN);
    }
    pbox(P(0, 1.18f, 0), vscale(F, 0.12f), vscale(U, 0.27f), vscale(R, 0.21f), shirt, MAT_MATTE);   // torso
    pbox(P(0, 1.50f, 0), vscale(F, 0.05f), vscale(U, 0.04f), vscale(R, 0.05f), skin, MAT_SATIN);    // neck
    // Head: a rounded drum with bevelled top and bottom, a short crop of hair, and a face.
    const float hr = 0.112f;
    pcyl(P(0, 1.535f, 0), P(0, 1.56f, 0), hr * 0.80f, hr, 16, skin, MAT_SATIN, 1);
    pcyl(P(0, 1.56f, 0), P(0, 1.715f, 0), hr, hr, 16, skin, MAT_SATIN, 0);
    pcyl(P(0, 1.715f, 0), P(0, 1.745f, 0), hr, hr * 0.80f, 16, skin, MAT_SATIN, 2);
    pcyl(P(-0.012f, 1.705f, 0), P(-0.012f, 1.735f, 0), hr + 0.006f, hr + 0.006f, 16, hair, MAT_MATTE, 0);   // hair, short at the front
    pcyl(P(-0.012f, 1.735f, 0), P(-0.012f, 1.762f, 0), hr + 0.006f, hr * 0.78f, 16, hair, MAT_MATTE, 2);
    const Color ink = {24, 20, 18, 255};
    for (int sd = -1; sd <= 1; sd += 2) {               // eyes
        float x = sd * 0.038f, d = sqrtf(hr * hr - x * x) + 0.003f;
        pbox(P(d, 1.668f, x), vscale(F, 0.004f), vscale(U, 0.017f), vscale(R, 0.009f), ink, MAT_SATIN);
    }
    for (int k = 0; k < 6; k++) {                       // a smile: an arc of short strokes
        float t0 = -1.0f + k / 3.0f, t1 = t0 + 1.0f / 3.0f;
        float x0 = 0.048f * t0, x1 = 0.048f * t1, y0 = 1.606f + 0.016f * t0 * t0, y1 = 1.606f + 0.016f * t1 * t1;
        float d = sqrtf(hr * hr - 0.25f * (x0 + x1) * (x0 + x1)) + 0.003f;
        V3 a = P(d, y0, x0), b = P(d, y1, x1), dir = vsub(b, a);
        float len = vlen(dir);
        V3 along = vscale(dir, 1.0f / len), across = vnorm(vcross(F, along));
        pbox(vscale(vadd(a, b), 0.5f), vscale(F, 0.004f), vscale(across, 0.0055f), vscale(along, 0.5f * len + 0.003f), ink, MAT_SATIN);
    }
    #undef P
}
