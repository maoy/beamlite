// The semi's brightwork and the wheels.
#include "gfx/car_parts.h"
#include "gfx/materials.h"

const Color CHROME = {236, 238, 242, 255}, FLAME_RED = {190, 22, 14, 255};

// The semi's brightwork and fenders: bumper, grille, lamps, air cleaners, stacks, tanks, visor, mirrors.
void draw_semi_parts(const Car *c) {
    const Color dark = {20, 20, 22, 255}, steel = {70, 72, 78, 255};
    const float NOSE = c->def->st[0].x;
    Color blue = {(unsigned char)(c->color.x * 255), (unsigned char)(c->color.y * 255), (unsigned char)(c->color.z * 255), 255};
    int n0 = RN(0, 0);
    // Bumper: a deep chrome blade across the full width, with a lower lip.
    lbox(c, n0, 3.84f, 4.02f, -0.14f, 0.34f, -1.23f, 1.23f, CHROME, MAT_CHROME);
    lbox(c, n0, 3.80f, 3.98f, -0.20f, -0.14f, -1.18f, 1.18f, CHROME, MAT_CHROME);
    // Grille: dark core behind vertical chrome bars, inside the chrome shell (the nose face).
    lbox(c, n0, 3.800f, 3.812f, 0.54f, 1.30f, -0.50f, 0.50f, dark, MAT_MATTE);
    for (int i = 0; i < 15; i++) {
        float z = -0.47f + i * (0.94f / 14.0f);
        lbox(c, n0, 3.806f, 3.832f, 0.55f, 1.29f, z - 0.013f, z + 0.013f, CHROME, MAT_CHROME);
    }
    lbox(c, n0, 3.80f, 3.84f, 1.30f, 1.36f, -0.56f, 0.56f, CHROME, MAT_CHROME);     // shell header and sill
    lbox(c, n0, 3.80f, 3.84f, 0.48f, 0.54f, -0.60f, 0.60f, CHROME, MAT_CHROME);
    for (int sd = -1; sd <= 1; sd += 2) {
        float z = (float)sd;
        int rk0 = RN(0, sd < 0 ? 2 : 7), ax = RN(3, sd < 0 ? 2 : 7), cowl = RN(6, sd < 0 ? 3 : 6);
        int door = RN(8, sd < 0 ? 3 : 6), cabR = RN(10, sd < 0 ? 3 : 6), cabRT = RN(10, sd < 0 ? 4 : 5), tankN = RN(9, sd < 0 ? 2 : 7);
        // Twin-lamp headlight pod on a bracket beside the grille.
        lbox(c, rk0, 3.60f, 3.80f, 0.60f, 0.86f, z * 0.68f, z * 1.14f, CHROME, MAT_CHROME);
        lbox(c, rk0, 3.50f, 3.62f, 0.66f, 0.80f, z * 0.60f, z * 0.72f, steel, MAT_SATIN);
        // Front fender: an arc over the tyre, flame-painted.
        {
            const float cx = 2.95f, cy = -0.02f, R = 0.70f, zi = 0.63f, zo = 1.25f;
            V3 prevI = {0}, prevO = {0}, prevL = {0};
            for (int k = 0; k <= 14; k++) {
                float a = (-22.0f + k * (222.0f / 14.0f)) * DEG2RAD;
                float x = cx + R * cosf(a), y = cy + R * sinf(a);
                V3 pi = part(c, ax, x, y, z * zi), po = part(c, ax, x, y, z * zo);
                V3 pl = part(c, ax, cx + (R - 0.09f) * cosf(a), cy + (R - 0.09f) * sinf(a), z * (zo + 0.005f));
                if (k) {
                    V3 n = vnorm(vadd(vscale(c->fwd, cosf(a)), vscale(c->up, sinf(a))));
                    Color col = pbrOn ? pbr(FLAME_RED, n, MAT_FLAME) : FLAME_RED;
                    rlBegin(RL_TRIANGLES);
                    rlColor4ub(col.r, col.g, col.b, col.a);
                    #define FV(p, zz, xx, yy) rlTexCoord2f(NOSE - (xx) + 0.9f, (yy) + 1.3f - (zz)); rlVertex3f((p).x, (p).y, (p).z)
                    float xp = cx + R * cosf(a - 222.0f / 14.0f * DEG2RAD), yp = cy + R * sinf(a - 222.0f / 14.0f * DEG2RAD);
                    FV(prevI, zi, xp, yp); FV(prevO, zo, xp, yp); FV(po, zo, x, y);
                    FV(prevI, zi, xp, yp); FV(po, zo, x, y); FV(pi, zi, x, y);
                    V3 no = vscale(c->right, z);
                    rlNormal3f(no.x, no.y, no.z);                           // outer lip
                    FV(prevO, zo, xp, yp); FV(prevL, zo + 0.3f, xp, yp); FV(pl, zo + 0.3f, x, y);
                    FV(prevO, zo, xp, yp); FV(pl, zo + 0.3f, x, y); FV(po, zo, x, y);
                    #undef FV
                    rlEnd();
                }
                prevI = pi; prevO = po; prevL = pl;
            }
        }
        // Air cleaner on the cowl.
        pcyl(part(c, cowl, 1.88f, 0.78f, z * 0.90f), part(c, cowl, 1.88f, 1.50f, z * 0.90f), 0.17f, 0.17f, 18, CHROME, MAT_CHROME, 0);
        pcyl(part(c, cowl, 1.88f, 1.50f, z * 0.90f), part(c, cowl, 1.88f, 1.58f, z * 0.90f), 0.17f, 0.09f, 18, CHROME, MAT_CHROME, 2);
        pcyl(part(c, cowl, 1.88f, 0.70f, z * 0.90f), part(c, cowl, 1.88f, 0.78f, z * 0.90f), 0.10f, 0.17f, 18, CHROME, MAT_CHROME, 1);
        lbox(c, cowl, 1.80f, 1.96f, 1.05f, 1.15f, z * 0.62f, z * 0.76f, steel, MAT_SATIN);
        // Exhaust stack: heat-shielded lower pipe, slim upper pipe; bends with the cab.
        V3 s0 = part(c, cabR, 0.20f, 0.45f, z * 1.14f), s1 = part(c, cabR, 0.20f, 1.95f, z * 1.14f), s2 = part(c, cabRT, 0.20f, 3.42f, z * 1.14f);
        pcyl(s0, s1, 0.105f, 0.105f, 16, CHROME, MAT_CHROME, 0);
        pcyl(s1, vadd(s1, vscale(vnorm(vsub(s2, s1)), 0.08f)), 0.105f, 0.07f, 16, CHROME, MAT_CHROME, 0);
        pcyl(s1, s2, 0.07f, 0.07f, 14, CHROME, MAT_CHROME, 0);
        pcyl(vadd(s2, vscale(c->up, -0.002f)), s2, 0.062f, 0.062f, 14, dark, MAT_MATTE, 2);
        lbox(c, cabR, 0.14f, 0.26f, 1.20f, 1.26f, z * 1.03f, z * 1.12f, steel, MAT_SATIN);
        // Fuel tank under the cab with its straps and a step; toolbox behind it.
        pcyl(part(c, tankN, 1.28f, 0.02f, z * 0.93f), part(c, tankN, -0.50f, 0.02f, z * 0.93f), 0.33f, 0.33f, 22, CHROME, MAT_CHROME, 3);
        for (int k = 0; k < 2; k++) {
            float x = 0.95f - k * 1.10f;
            pcyl(part(c, tankN, x + 0.03f, 0.02f, z * 0.93f), part(c, tankN, x - 0.03f, 0.02f, z * 0.93f), 0.337f, 0.337f, 22, steel, MAT_SATIN, 0);
        }
        lbox(c, tankN, 0.55f, 1.25f, 0.355f, 0.385f, z * 0.96f, z * 1.24f, CHROME, MAT_STEEL);
        lbox(c, RN(11, sd < 0 ? 2 : 7), -1.38f, -0.62f, -0.26f, 0.32f, z * 0.62f, z * 1.20f, CHROME, MAT_STEEL);
        // Door mirror on a tube bracket.
        V3 m0 = part(c, door, 1.40f, 1.56f, z * 1.06f), m1 = part(c, door, 1.42f, 1.74f, z * 1.36f), m2 = part(c, door, 1.42f, 2.18f, z * 1.36f), m3 = part(c, door, 1.40f, 2.30f, z * 1.02f);
        pcyl(m0, m1, 0.014f, 0.014f, 6, CHROME, MAT_CHROME, 0); pcyl(m1, m2, 0.014f, 0.014f, 6, CHROME, MAT_CHROME, 0); pcyl(m2, m3, 0.014f, 0.014f, 6, CHROME, MAT_CHROME, 0);
        lbox(c, door, 1.395f, 1.445f, 1.76f, 2.16f, z * 1.37f, z * 1.55f, CHROME, MAT_CHROME);
        // Rear fender over the tandem: flat top with rolled ends, painted red.
        {
            static const float PX[8] = {-2.02f, -2.08f, -2.24f, -2.50f, -4.30f, -4.56f, -4.72f, -4.78f};
            static const float PY[8] = {0.05f, 0.36f, 0.56f, 0.64f, 0.64f, 0.56f, 0.36f, 0.05f};
            int fn = RN(17, sd < 0 ? 3 : 6);
            for (int k = 0; k + 1 < 8; k++) {
                V3 a = part(c, fn, PX[k], PY[k], z * 0.50f), b = part(c, fn, PX[k], PY[k], z * 1.26f);
                V3 a2 = part(c, fn, PX[k + 1], PY[k + 1], z * 0.50f), b2 = part(c, fn, PX[k + 1], PY[k + 1], z * 1.26f);
                V3 n = vnorm(vcross(vsub(a2, a), vsub(b, a)));
                if (vdot(n, c->up) < 0 && k > 0 && k < 6) n = vscale(n, -1);
                rlTexCoord2f(0.3f, 1.0f + 0.2f * k);
                ptri(a, b, b2, n, FLAME_RED, MAT_PAINT); ptri(a, b2, a2, n, FLAME_RED, MAT_PAINT);
                V3 l = part(c, fn, PX[k], PY[k] - 0.10f, z * 1.262f), l2 = part(c, fn, PX[k + 1], PY[k + 1] - 0.10f, z * 1.262f);
                V3 no = vscale(c->right, z);
                ptri(b, l, l2, no, FLAME_RED, MAT_PAINT); ptri(b, l2, b2, no, FLAME_RED, MAT_PAINT);
            }
            lbox(c, RN(19, sd < 0 ? 2 : 7), -4.82f, -4.80f, -0.42f, 0.10f, z * 0.60f, z * 1.22f, dark, MAT_MATTE);      // mud flap
        }
        // Air horn on the roof.
        pcyl(part(c, RN(8, sd < 0 ? 4 : 5), 0.95f, 2.53f, z * 0.34f), part(c, RN(8, sd < 0 ? 4 : 5), 1.42f, 2.55f, z * 0.34f), 0.025f, 0.065f, 10, CHROME, MAT_CHROME, 0);
    }
    // Sun visor over the windshield, raked down.
    {
        V3 f = vnorm(vadd(vscale(c->fwd, 0.90f), vscale(c->up, -0.42f))), u = vnorm(vcross(c->right, f));
        V3 ctr = vscale(vadd(part(c, RN(8, 4), 1.60f, 2.37f, -0.5f), part(c, RN(8, 5), 1.60f, 2.37f, 0.5f)), 0.5f);
        pbox(ctr, vscale(f, 0.19f), vscale(u, 0.018f), vscale(c->right, 0.99f), CHROME, MAT_CHROME);
    }
    // Roof marker lamp bases.
    for (int k = 0; k < 5; k++) lbox(c, RN(8, k < 2 ? 4 : 5), 1.20f, 1.34f, 2.44f, 2.50f, -0.76f + k * 0.38f - 0.04f, -0.76f + k * 0.38f + 0.04f, CHROME, MAT_CHROME);
    // Windshield centre post.
    pcyl(part(c, RN(7, 4), 1.555f, 1.58f, 0), part(c, RN(8, 4), 1.365f, 2.42f, 0), 0.022f, 0.022f, 6, blue, MAT_PAINT, 0);
    // Fifth wheel on the frame deck.
    pcyl(part(c, RN(17, 0), -3.40f, 0.46f, 0), part(c, RN(17, 0), -3.40f, 0.56f, 0), 0.50f, 0.50f, 24, steel, MAT_SATIN, 2);
    lbox(c, RN(17, 0), -4.05f, -3.70f, 0.47f, 0.53f, -0.30f, 0.30f, steel, MAT_SATIN);
}

// One wheel: tyre with rounded shoulders, then the wheel face in the vehicle's style.
void draw_wheel(const Car *c, int i) {
    const Wheel *W = &c->w[i];
    const VehicleDef *D = c->def;
    const Color rubber = {30, 30, 32, 255};
    float R = D->wheelR, wid = (i >= 2 && D->wheelWR > 0) ? D->wheelWR : D->wheelW;
    V3 axis = vrot(c->right, c->up, W->steerAngle);
    float out = (i % 2 == 0) ? -1.0f : 1.0f;                  // left wheels sit at -right
    V3 n = vscale(axis, out), ctr = W->hub;
    V3 a = vsub(ctr, vscale(n, wid * 0.5f)), b = vadd(ctr, vscale(n, wid * 0.5f));
    float sh = fminf(0.05f, wid * 0.2f);
    float rimR = R * (D->wheelStyle == 2 ? 0.58f : D->wheelStyle == 1 ? 0.74f : 0.68f);
    int dual = D->wheelStyle == 2 && i >= 2;
    pcyl(a, vadd(a, vscale(n, sh)), R * 0.92f, R, 26, rubber, MAT_MATTE, 1);
    if (dual) {                                               // two tyres with a groove between them
        float tw = (wid - 0.05f) * 0.5f;
        pcyl(vadd(a, vscale(n, sh)), vadd(a, vscale(n, tw)), R, R, 26, rubber, MAT_MATTE, 0);
        pcyl(vadd(a, vscale(n, tw)), vadd(a, vscale(n, tw + 0.05f)), R * 0.86f, R * 0.86f, 26, (Color){12, 12, 13, 255}, MAT_MATTE, 0);
        pcyl(vadd(a, vscale(n, tw)), vadd(a, vscale(n, tw + 0.001f)), R, R * 0.86f, 26, rubber, MAT_MATTE, 0);
        pcyl(vadd(a, vscale(n, tw + 0.049f)), vadd(a, vscale(n, tw + 0.05f)), R * 0.86f, R, 26, rubber, MAT_MATTE, 0);
        pcyl(vadd(a, vscale(n, tw + 0.05f)), vsub(b, vscale(n, sh)), R, R, 26, rubber, MAT_MATTE, 0);
    } else pcyl(vadd(a, vscale(n, sh)), vsub(b, vscale(n, sh)), R, R, 26, rubber, MAT_MATTE, 0);
    pcyl(vsub(b, vscale(n, sh)), b, R, R * 0.92f, 26, rubber, MAT_MATTE, 0);
    pcyl(b, vadd(b, vscale(n, 0.001f)), R * 0.92f, rimR, 26, rubber, MAT_MATTE, 0);       // sidewall
    V3 fw = vcross(c->up, axis);
    if (D->wheelStyle == 2) {                                 // polished truck wheels
        if (dual) {                                           // deep dish with a hub in the bottom
            V3 in = vsub(b, vscale(n, 0.16f));
            pcyl(in, b, rimR * 0.50f, rimR, 26, CHROME, MAT_CHROME, 0);
            pcyl(in, vadd(in, vscale(n, 0.001f)), rimR * 0.50f, 0.0f, 20, CHROME, MAT_STEEL, 0);
            pcyl(in, vadd(in, vscale(n, 0.13f)), R * 0.20f, R * 0.14f, 14, CHROME, MAT_CHROME, 2);
            for (int k = 0; k < 10; k++) {
                V3 d = vrot(fw, axis, W->spin + k * 0.628318f), p = vadd(in, vscale(d, rimR * 0.40f));
                pcyl(p, vadd(p, vscale(n, 0.035f)), 0.016f, 0.016f, 6, CHROME, MAT_CHROME, 2);
            }
        } else {                                              // front: shallow dish, domed hub cap
            V3 f1 = vadd(b, vscale(n, 0.035f));
            pcyl(b, f1, rimR, rimR * 0.82f, 26, CHROME, MAT_CHROME, 0);
            pcyl(f1, vsub(f1, vscale(n, 0.03f)), rimR * 0.82f, rimR * 0.40f, 26, CHROME, MAT_CHROME, 0);
            pcyl(vsub(f1, vscale(n, 0.03f)), vadd(f1, vscale(n, 0.09f)), R * 0.24f, R * 0.13f, 16, CHROME, MAT_CHROME, 2);
            for (int k = 0; k < 10; k++) {
                V3 d = vrot(fw, axis, W->spin + k * 0.628318f), p = vadd(vsub(f1, vscale(n, 0.02f)), vscale(d, rimR * 0.56f));
                pcyl(p, vadd(p, vscale(n, 0.035f)), 0.016f, 0.016f, 6, CHROME, MAT_CHROME, 2);
            }
            for (int k = 0; k < 5; k++) {                     // hand holes show the wheel turning
                V3 d = vrot(fw, axis, W->spin + 0.3f + k * 1.25664f), p = vadd(vsub(f1, vscale(n, 0.012f)), vscale(d, rimR * 0.70f));
                pcyl(p, vadd(p, vscale(n, 0.002f)), 0.035f, 0.035f, 8, (Color){14, 14, 16, 255}, MAT_MATTE, 2);
            }
        }
        return;
    }
    if (D->wheelStyle == 1) {                                 // dark alloy: barrel, ten spokes, lip, cap
        V3 f1 = vadd(b, vscale(n, 0.002f)), f2 = vadd(b, vscale(n, 0.007f)), f3 = vadd(b, vscale(n, 0.014f));
        pcyl(b, f1, rimR, rimR, 28, (Color){96, 98, 104, 255}, MAT_STEEL, 2);
        pcyl(f1, vadd(f1, vscale(n, 0.001f)), rimR * 0.93f, rimR * 0.93f, 28, (Color){12, 12, 14, 255}, MAT_MATTE, 2);
        V3 nn = vnorm(n);
        for (int k = 0; k < 10; k++) {
            float ang = W->spin + (k >> 1) * 1.25664f + (k & 1 ? 0.16f : -0.16f);
            V3 d = vrot(fw, axis, ang), sd = vcross(axis, d);
            float w0 = R * 0.055f, w1 = R * 0.030f;
            V3 r0 = vadd(f2, vscale(d, R * 0.13f)), r1 = vadd(f2, vscale(d, R * 0.69f));
            V3 q0 = vsub(r0, vscale(sd, w0)), q1 = vadd(r0, vscale(sd, w0)), q2 = vadd(r1, vscale(sd, w1)), q3 = vsub(r1, vscale(sd, w1));
            ptri(q0, q1, q2, nn, (Color){150, 152, 160, 255}, MAT_STEEL); ptri(q0, q2, q3, nn, (Color){150, 152, 160, 255}, MAT_STEEL);
        }
        pcyl(f2, f3, R * 0.17f, R * 0.14f, 14, (Color){50, 50, 56, 255}, MAT_SATIN, 2);
        return;
    }
    pcyl(b, vadd(b, vscale(n, 0.006f)), rimR, rimR * 0.97f, 24, (Color){168, 170, 176, 255}, MAT_STEEL, 2);   // flat aero cover
    for (int s = 0; s < 6; s++) {                             // cover segments show rotation
        V3 dir = vrot(fw, axis, W->spin + s * 1.0472f), sd = vcross(axis, dir);
        V3 f0 = vadd(b, vscale(n, 0.008f)), e = vadd(f0, vscale(dir, rimR * 0.96f));
        ptri(vsub(f0, vscale(sd, 0.012f)), vadd(f0, vscale(sd, 0.012f)), vadd(e, vscale(sd, 0.012f)), vnorm(n), (Color){74, 76, 80, 255}, MAT_SATIN);
        ptri(vsub(f0, vscale(sd, 0.012f)), vadd(e, vscale(sd, 0.012f)), vsub(e, vscale(sd, 0.012f)), vnorm(n), (Color){74, 76, 80, 255}, MAT_SATIN);
    }
}
