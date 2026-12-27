// The airliner airframe: structure, flight and wheels.
#include "sim/airliner.h"
#include "sim/heli.h"
#include "sim/collide.h"
#include "sim/car_build.h"
#include "sim/dynamics.h"

//
// Parked airliners are soft bodies too: a ~40 t node/beam airframe resting on its landing gear. The
// fuselage is a tube of 10-node frames joined by stringers and shear diagonals; wings and stabilisers
// are two-layer boxes; engines hang on pylons. Every beam sits at the integrator's stiffness limit
// for its node masses, so the structure carries its own weight but dents, buckles and tears where a
// car hits it. An airframe sleeps (costs nothing) until a car comes near.

int af_node(Car *c, V3 p, float m) { int i = add_node(c, p, m); c->n[i].p = p; return i; }
#define AF_K 1.0e9f                                     // every beam clamps to the stability limit
int af_beam(Car *c, int a, int b, float Y) { return add_beam(c, a, b, AF_K, Y, 0.0f, BEAM_NORMAL); }
void af_tri(Airframe *A, int a, int b, int d, int paint, V3 ref) {
    int t = A->c.nt;
    add_tri(&A->c, a, b, d, SURF_BODY, -1, 0, ref);
    if (A->c.nt > t) A->paint[t] = (unsigned char)paint;
}
void af_quad(Airframe *A, int a, int b, int cc, int d, int paint, V3 ref) { af_tri(A, a, b, cc, paint, ref); af_tri(A, a, cc, d, paint, ref); }
void af_brace(Car *c, const int *ids, int n, float Y) {      // all pairs
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) af_beam(c, ids[i], ids[j], Y);
}

// Fuselage shape: station (m from the nose), radius, centre height.
static const float AF_ST[][3] = {{0.0f, 0.15f, 3.35f}, {0.9f, 1.0f, 3.40f}, {2.2f, 1.6f, 3.50f}, {4.0f, 1.95f, 3.55f}, {28.0f, 1.95f, 3.6f},
                                 {31.0f, 1.5f, 3.95f}, {34.0f, 0.8f, 4.5f}, {36.0f, 0.2f, 4.9f}};
static void af_shape(float s, float *r, float *y) {
    int n = (int)(sizeof AF_ST / sizeof AF_ST[0]), i = 0;
    while (i < n - 2 && s > AF_ST[i + 1][0]) i++;
    float t = clampf((s - AF_ST[i][0]) / (AF_ST[i + 1][0] - AF_ST[i][0]), 0, 1);
    *r = AF_ST[i][1] + (AF_ST[i + 1][1] - AF_ST[i][1]) * t;
    *y = AF_ST[i][2] + (AF_ST[i + 1][2] - AF_ST[i][2]) * t;
}
#define ENGINE_THRUST 80000.0f                  // N per engine, static

static void af_surf(Airframe *A, int n0, int n1, int n2, int n3, int m0, int m1, int m2, int m3, V3 ref, float a0, float slope, int ctl, float gain, float flap) {
    if (A->nsurf >= 12) return;
    int i = A->nsurf++;
    A->surf[i].n[0] = n0; A->surf[i].n[1] = n1; A->surf[i].n[2] = n2; A->surf[i].n[3] = n3;
    A->surf[i].m[0] = m0; A->surf[i].m[1] = m1; A->surf[i].m[2] = m2; A->surf[i].m[3] = m3;
    A->surf[i].a0 = a0; A->surf[i].slope = slope; A->surf[i].ctl = (unsigned char)ctl; A->surf[i].gain = gain; A->surf[i].flap = flap;
    V3 n = vcross(vsub(L[n1], L[n0]), vsub(L[n3], L[n0]));
    A->surf[i].flip = vdot(n, ref) < 0 ? -1 : 1;
    // The panel's nodes are wherever the structure put them, so the quad itself may sit at an angle
    // to the fuselage axis. Measure that and fold it into a0, so a0 is the true rigging angle.
    V3 c1 = vcross(vsub(L[n1], L[n0]), vsub(L[n2], L[n0])), c2 = vcross(vsub(L[n2], L[n0]), vsub(L[n3], L[n0]));
    V3 nn = vscale(vnorm(vadd(c1, c2)), (float)A->surf[i].flip);
    V3 chord = vnorm(vsub(vadd(L[n0], L[n1]), vadd(L[n2], L[n3])));
    V3 fwd = vnorm(vsub(L[A->noseNode], L[A->tailNode]));
    fwd.y = 0; fwd = vnorm(fwd);
    A->surf[i].a0 = a0 - atan2f(-vdot(fwd, nn), vdot(fwd, chord));
}

static V3 af_centre(const Car *c, const int *ids, int n) {
    V3 s = v3(0, 0, 0);
    for (int i = 0; i < n; i++) s = vadd(s, c->n[ids[i]].p);
    return vscale(s, 1.0f / n);
}

void airframe_update_frame(Airframe *A) {
    Car *c = &A->c;
    V3 p = v3(0, 0, 0), v = v3(0, 0, 0); float M = 0;
    for (int i = 0; i < c->nn; i++) { float m = c->n[i].m; p = vadd(p, vscale(c->n[i].p, m)); v = vadd(v, vscale(c->n[i].v, m)); M += m; }
    A->pos = vscale(p, 1.0f / M); A->vel = vscale(v, 1.0f / M);
    c->pos = A->pos; c->vel = A->vel;
    V3 f, r;
    if (A->kind == AC_HELI) {                   // cabin: windscreen frame to back wall, left belt to right belt
        f = vnorm(vsub(af_centre(c, A->ring[1], 6), af_centre(c, A->ring[4], 6)));
        r = vnorm(vsub(vadd(c->n[A->ring[2][1]].p, c->n[A->ring[3][1]].p), vadd(c->n[A->ring[2][4]].p, c->n[A->ring[3][4]].p)));
    } else {
        f = vnorm(vsub(af_centre(c, A->ring[2], AF_RN), af_centre(c, A->ring[12], AF_RN)));
        r = vnorm(vsub(c->n[A->ring[8][0]].p, c->n[A->ring[8][AF_RN / 2]].p));
    }
    A->up = vnorm(vcross(r, f));
    A->right = vnorm(vcross(f, A->up));
    A->fwd = f;
    c->fwd = f; c->up = A->up; c->right = A->right;
    A->airspeed = vlen(A->vel);
    A->aoa = A->airspeed > 3.0f ? atan2f(-vdot(A->vel, A->up), vdot(A->vel, f)) : 0.0f;
    float agl = 1e9f;
    for (int g = 0; g < 3; g++) for (int k = 0; k < 2; k++) {
        V3 q = c->n[A->gearWheel[g][k]].p;
        agl = fminf(agl, q.y - fmaxf(terrain_height(q.x, q.z), sea_dist(q.x, q.z) > 0.0f ? AP_SEA_Y : -1e9f));
    }
    A->agl = agl;
}

#define AF_TANK_SECS 1200.0f      // the airliner's tanks last 20 minutes at full throttle

void airframe_aero(Airframe *A, float h) {
    Car *c = &A->c;
    airframe_update_frame(A);
    float V = A->airspeed;
    // Controls: rate-limited, and scaled back with dynamic pressure so full stick stays flyable at speed.
    float auth = clampf((70.0f / fmaxf(V, 35.0f)) * (70.0f / fmaxf(V, 35.0f)), 0.10f, 1.0f);
    if (A->pilot) {
        // Pitch trim: with the stick centred, wind in whatever elevator stops the nose moving.
        float len = vlen(vsub(c->n[A->noseNode].p, c->n[A->tailNode].p));
        float rate = vdot(vsub(c->n[A->noseNode].v, c->n[A->tailNode].v), A->up) / fmaxf(len, 1.0f);
        if (!A->onGround && fabsf(A->pitch) < 0.05f && V > 40.0f) A->trim = clampf(A->trim - rate * 1.6f * h, -0.7f, 0.7f);
        if (A->onGround) A->trim *= 1.0f - 0.5f * h;
    }
    auth = fminf(auth * A->authK, 1.5f);
    if (A->wrecked) auth = 0;
    float te = clampf(A->pitch * auth + A->trim, -1, 1), ta = clampf(A->roll * auth, -1, 1), tr = clampf(A->yaw * auth + A->roll * auth * 0.25f, -1, 1);
    // Fly-by-wire wing leveller: with the roll keys released, ease the bank back toward level.
    if (A->pilot && !A->onGround && fabsf(A->roll) < 0.05f) ta = clampf(-1.2f * asinf(clampf(-A->right.y, -1, 1)), -0.4f, 0.4f) * fminf(1.0f, auth * 3.0f);
    A->elev += clampf(te - A->elev, -2.5f * h, 2.5f * h);
    A->ail += clampf(ta - A->ail, -3.0f * h, 3.0f * h);
    A->rud += clampf(tr - A->rud, -2.5f * h, 2.5f * h);
    A->stall = 0;
    for (int i = 0; i < A->nsurf; i++) {
        Node *n0 = &c->n[A->surf[i].n[0]], *n1 = &c->n[A->surf[i].n[1]], *n2 = &c->n[A->surf[i].n[2]], *n3 = &c->n[A->surf[i].n[3]];
        V3 v = vscale(vadd(vadd(n0->v, n1->v), vadd(n2->v, n3->v)), 0.25f);
        float sp = vlen(v);
        if (sp < 2.0f) continue;
        V3 c1 = vcross(vsub(n1->p, n0->p), vsub(n2->p, n0->p)), c2 = vcross(vsub(n2->p, n0->p), vsub(n3->p, n0->p));
        float area = 0.5f * (vlen(c1) + vlen(c2));
        V3 n = vnorm(vadd(c1, c2));
        n = vscale(n, (float)A->surf[i].flip);          // the side that was up (or right, for the fin) when built
        V3 chord = vnorm(vsub(vadd(n0->p, n1->p), vadd(n2->p, n3->p)));
        float alpha = atan2f(-vdot(v, n), vdot(v, chord)) + A->surf[i].a0 + A->surf[i].flap * A->flaps;
        float d = A->surf[i].ctl == 1 ? A->ail : A->surf[i].ctl == 2 ? A->elev : A->surf[i].ctl == 3 ? A->rud : 0.0f;
        alpha += A->surf[i].gain * d;
        while (alpha > 3.14159f) alpha -= 6.28318f;
        while (alpha < -3.14159f) alpha += 6.28318f;
        // Attached flow: lift grows with the angle; past ~15 degrees it breaks away and the panel is just a plate.
        float sa = sinf(alpha), st = smooth01(0.24f, 0.40f, fabsf(alpha));
        float cn = lerpf(A->surf[i].slope * sa, (sa >= 0 ? 1.0f : -1.0f) * (0.65f + 0.6f * fabsf(sa)), st);
        if (i < 7 && st > 0.3f && sp > 20.0f) A->stall = 1;
        if (A->wrecked) cn *= 0.2f;                     // torn, buckled panels don't fly
        float F = 0.5f * AIR_RHO * sp * sp * area * cn;
        V3 fl = vscale(n, F * 0.1875f), ft = vscale(n, F * 0.0625f);    // acts at the quarter-chord, shared by both skins
        add_force(n0, fl); add_force(n1, fl); add_force(n2, ft); add_force(n3, ft);
        add_force(&c->n[A->surf[i].m[0]], fl); add_force(&c->n[A->surf[i].m[1]], fl);
        add_force(&c->n[A->surf[i].m[2]], ft); add_force(&c->n[A->surf[i].m[3]], ft);
    }
    // Engines: they burn fuel while they run (idling sips a fifth of full power's rate), and flame out without it.
    int running = !A->wrecked && A->fuel > 0.0f && (A->pilot || A->thr > 0.02f);
    if (running) A->fuel = fmaxf(0.0f, A->fuel - (0.2f + 0.8f * A->thr) * h / (AF_TANK_SECS * A->tankK));
    float lapse = clampf(1.0f - V / 300.0f, 0.15f, 1.0f) * (A->fuel > 0.0f ? 1.0f : 0.0f);
    for (int sd = 0; sd < 2; sd++) {
        V3 dir = vnorm(vsub(af_centre(c, A->eng[sd][0], AF_EN), af_centre(c, A->eng[sd][1], AF_EN)));
        V3 f = vscale(dir, A->wrecked ? 0.0f : (0.03f + 0.97f * A->thr) * ENGINE_THRUST * A->thrustK * lapse / (2.0f * AF_EN));
        for (int e = 0; e < 2; e++) for (int k = 0; k < AF_EN; k++) add_force(&c->n[A->eng[sd][e][k]], f);
    }
    // Drag: skin friction on everything (more with flaps down), and the fuselage's resistance to going sideways.
    float M = 0;
    for (int i = 0; i < c->nn; i++) M += c->n[i].m;
    float kd = (1.5f + 1.6f * A->flaps + (A->wrecked ? 30.0f : 0.0f)) / M;
    for (int i = 0; i < c->nn; i++) {
        Node *N = &c->n[i];
        float sp = vlen(N->v);
        add_force(N, vscale(N->v, -kd * sp * N->m));
    }
    const float kc = 0.5f * AIR_RHO * 0.9f * 130.0f / (AF_RINGS * AF_RN);
    for (int r = 0; r < AF_RINGS; r++) for (int k = 0; k < AF_RN; k++) {
        Node *N = &c->n[A->ring[r][k]];
        V3 vp = vsub(N->v, vscale(A->fwd, vdot(N->v, A->fwd)));
        add_force(N, vscale(vp, -kc * vlen(vp)));
    }
}

// Wheels: rolling along the fuselage axis (the nose leg steers), gripping sideways, braking on the mains.
static void airframe_wheels(Airframe *A) {
    Car *c = &A->c;
    A->onGround = 0;
    float steer = A->yaw * 0.55f * clampf(1.0f - A->airspeed / 60.0f, 0.12f, 1.0f);
    for (int g = 0; g < 3; g++) for (int k = 0; k < 2; k++) {
        Node *N = &c->n[A->gearWheel[g][k]];
        float gh = terrain_height(N->p.x, N->p.z);
        if (N->p.y >= gh) continue;
        V3 n = terrain_normal(N->p.x, N->p.z);
        N->p.y = gh + 1e-4f;
        A->onGround = 1;
        float vn = vdot(N->v, n);
        if (vn >= 0) continue;
        N->v = vsub(N->v, vscale(n, vn));
        float dv = -vn;
        V3 roll = g == 0 ? vrot(A->fwd, A->up, -steer) : A->fwd;
        roll = vnorm(vsub(roll, vscale(n, vdot(roll, n))));
        V3 lat = vcross(n, roll);
        float vl = vdot(N->v, lat), vr = vdot(N->v, roll);
        float ml = 0.9f * dv, mr = (0.012f + (g ? 0.55f * A->brake * A->brakeK : 0.0f)) * dv;
        N->v = vsub(N->v, vscale(lat, clampf(vl, -ml, ml)));
        N->v = vsub(N->v, vscale(roll, clampf(vr, -mr, mr)));
    }
}

// Anything that ends up in the bay floats low and is dragged to a stop.
void water_node(Node *N, float h) {
    if (N->p.y >= AP_SEA_Y || sea_dist(N->p.x, N->p.z) < -20.0f) return;
    if (terrain_height(N->p.x, N->p.z) > AP_SEA_Y - 0.2f) return;
    float k = fminf((AP_SEA_Y - N->p.y) / 0.8f, 1.0f);
    // Drag grows with speed: at flying speed water stops a node almost dead, which is what tears airframes apart.
    N->v = vscale(N->v, 1.0f - fminf((3.5f + 0.30f * vlen(N->v)) * k * h, 0.5f));
    N->v.y += GRAV * 1.5f * k * h;
}

void airframe_bounds(Airframe *A) {
    Car *c = &A->c;
    V3 mn = c->n[0].p, mx = c->n[0].p;
    for (int i = 1; i < c->nn; i++) {
        V3 q = c->n[i].p;
        mn = v3(fminf(mn.x, q.x), fminf(mn.y, q.y), fminf(mn.z, q.z));
        mx = v3(fmaxf(mx.x, q.x), fmaxf(mx.y, q.y), fmaxf(mx.z, q.z));
    }
    c->bmin = mn; c->bmax = mx;
}

static const float AF_RING_S[AF_RINGS] = {0.9f, 2.2f, 4.0f, 6.2f, 8.4f, 10.6f, 12.8f, 15.0f, 17.2f, 19.4f, 21.6f, 23.8f, 26.0f, 28.0f, 30.0f, 32.0f, 34.0f};

void airframe_build(Airframe *A, V3 nose, V3 tail, unsigned seed) {
    Car *c = &A->c;
    memset(A, 0, sizeof *A);
    memset(ADJ, 0, sizeof ADJ);
    c->active = 1; c->grip = 1.0f;
    A->fuel = 1.0f;
    A->thrustK = A->brakeK = A->tankK = A->authK = A->yawK = 1.0f;
    A->seed = seed;
    V3 up = v3(0, 1, 0), right = v3(tail.z, 0, -tail.x);
    // Heights below are a 36 m narrow-body's; the whole airframe sits AF_DROP lower on short gear.
    #define AF_DROP 0.35f
    #define AFP(s, y, l) vadd(vadd(nose, vscale(tail, (s))), vadd(vscale(up, (y) - AF_DROP), vscale(right, (l))))
    V3 ctrRef = AFP(18.0f, 3.55f, 0);
    const float Ys = 0.020f, Yr = 0.008f;             // stringers carry the bending; frames and skin dent sooner

    // ---- fuselage: tip, 17 frames of AF_RN nodes, tail cone tip
    int tipN = af_node(c, AFP(0.0f, 3.35f, 0), 120.0f);
    for (int i = 0; i < AF_RINGS; i++) {
        float r, y; af_shape(AF_RING_S[i], &r, &y);
        for (int k = 0; k < AF_RN; k++) {
            float a = k * (6.2831853f / AF_RN);            // k = 0 on the right side, counter-clockwise seen from the nose
            A->ring[i][k] = af_node(c, AFP(AF_RING_S[i], y + r * sinf(a), r * cosf(a)), i < 2 ? 70.0f : 115.0f);
        }
    }
    int tipT = af_node(c, AFP(36.0f, 4.9f, 0), 110.0f);
    A->noseNode = tipN; A->tailNode = tipT;
    for (int i = 0; i < AF_RINGS; i++)
        for (int k = 0; k < AF_RN; k++) {
            int a = A->ring[i][k], b = A->ring[i][(k + 1) % AF_RN];
            float Yf = (i >= 6 && i <= 10) ? Ys : Yr;                   // heavier frames where the wing box goes through
            af_beam(c, a, b, Yf);                                       // frame
            af_beam(c, a, A->ring[i][(k + 3) % AF_RN], Yf);             // frame bracing (keeps the section round)
            if (k < AF_RN / 2) af_beam(c, a, A->ring[i][k + AF_RN / 2], Yf);
            if (i + 1 < AF_RINGS) {
                af_beam(c, a, A->ring[i + 1][k], Ys);                   // stringer
                af_beam(c, a, A->ring[i + 1][(k + 1) % AF_RN], Yr);     // skin shear
                af_beam(c, b, A->ring[i + 1][k], Yr);
            }
            if (i + 2 < AF_RINGS) af_beam(c, a, A->ring[i + 2][k], Ys); // keel / crown stiffening
        }
    for (int k = 0; k < AF_RN; k++) {
        af_beam(c, tipN, A->ring[0][k], Yr); af_beam(c, tipN, A->ring[1][k], Ys);
        af_beam(c, tipT, A->ring[AF_RINGS - 1][k], Yr); af_beam(c, tipT, A->ring[AF_RINGS - 2][k], Ys);
    }
    // Skin. Paint: 0 white, 1 belly, 2 livery, 3 glass, 4 wing, 5 nacelle, 6 dark.
    for (int k = 0; k < AF_RN; k++) {
        int k1 = (k + 1) % AF_RN;
        int belly = k >= 6 && k <= 8;
        af_tri(A, tipN, A->ring[0][k], A->ring[0][k1], belly ? 1 : 0, ctrRef);
        for (int i = 0; i + 1 < AF_RINGS; i++) {
            int paint = belly ? 1 : 0;
            if (i == 0 && (k <= 1 || k == 3 || k == 4)) paint = 3;     // cockpit windows
            af_quad(A, A->ring[i][k], A->ring[i][k1], A->ring[i + 1][k1], A->ring[i + 1][k], paint, ctrRef);
        }
        af_tri(A, tipT, A->ring[AF_RINGS - 1][k], A->ring[AF_RINGS - 1][k1], 0, ctrRef);
    }

    A->nFusTris = c->nt;

    // ---- wings: 4 spanwise stations x (leading/trailing edge) x (top/bottom)
    const float span[4] = {1.9f, 6.5f, 11.5f, 17.0f};
    for (int side = 0; side < 2; side++) {
        float sg = side ? -1.0f : 1.0f;                                // side 0: right (+l)
        for (int j = 0; j < 4; j++) {
            float u = (span[j] - 1.9f) / 15.1f;
            float sLE = 14.0f + 8.5f * u, sTE = 21.0f + 4.0f * u, y = 2.4f + 0.9f * u, th = 0.6f - 0.3f * u;
            float m = j == 0 ? 300.0f : j == 3 ? 120.0f : 240.0f;
            A->wing[side][j][0] = af_node(c, AFP(sLE, y + th * 0.5f, sg * span[j]), m);
            A->wing[side][j][1] = af_node(c, AFP(sLE, y - th * 0.5f, sg * span[j]), m);
            A->wing[side][j][2] = af_node(c, AFP(sTE, y + th * 0.3f, sg * span[j]), m * 0.8f);
            A->wing[side][j][3] = af_node(c, AFP(sTE, y - th * 0.3f, sg * span[j]), m * 0.8f);
            af_brace(c, A->wing[side][j], 4, 0.06f);
            if (j) {
                for (int p = 0; p < 4; p++) for (int q = 0; q < 4; q++) af_beam(c, A->wing[side][j - 1][p], A->wing[side][j][q], p == q ? Ys : Yr);
            }
        }
        // Root: tie into the nearest fuselage nodes (wing box through the belly).
        for (int p = 0; p < 4; p++) {
            V3 q = c->n[A->wing[side][0][p]].p;
            int best[4] = {-1, -1, -1, -1}; float bd[4] = {1e9f, 1e9f, 1e9f, 1e9f};
            for (int i = 0; i < AF_RINGS; i++) for (int k = 0; k < AF_RN; k++) {
                float d = vlen(vsub(c->n[A->ring[i][k]].p, q));
                for (int s = 0; s < 4; s++) if (d < bd[s]) { for (int t = 3; t > s; t--) { bd[t] = bd[t - 1]; best[t] = best[t - 1]; } bd[s] = d; best[s] = A->ring[i][k]; break; }
            }
            for (int s = 0; s < 4; s++) af_beam(c, A->wing[side][0][p], best[s], Ys);
        }
        // The two wings meet through the centre box.
        if (side) for (int p = 0; p < 4; p++) af_beam(c, A->wing[0][0][p], A->wing[1][0][p], Ys);
        // Hidden stays from mid-span to the fuselage crown stand in for the wing's real depth.
        for (int j = 1; j <= 2; j++) {
            af_beam(c, A->wing[side][j][0], A->ring[7][2], Ys); af_beam(c, A->wing[side][j][2], A->ring[9][2], Ys);
            af_beam(c, A->wing[side][j][1], A->ring[8][side ? 7 : 8], Ys);
        }
        af_beam(c, A->wing[side][3][0], A->ring[8][2], Ys);
        // Skin: top, bottom, leading and trailing edges, tip.
        for (int j = 0; j + 1 < 4; j++) {
            int (*W)[4] = A->wing[side];
            V3 below = vsub(c->n[W[j][1]].p, v3(0, 5, 0)), above = vadd(c->n[W[j][0]].p, v3(0, 5, 0));
            V3 behind = vadd(c->n[W[j][1]].p, vscale(tail, 8)), ahead = vsub(c->n[W[j][1]].p, vscale(tail, 8));
            af_quad(A, W[j][0], W[j + 1][0], W[j + 1][2], W[j][2], 4, below);
            af_quad(A, W[j][1], W[j + 1][1], W[j + 1][3], W[j][3], 1, above);
            af_quad(A, W[j][0], W[j + 1][0], W[j + 1][1], W[j][1], 4, behind);
            af_quad(A, W[j][2], W[j + 1][2], W[j + 1][3], W[j][3], 1, ahead);
        }
        af_quad(A, A->wing[side][3][0], A->wing[side][3][2], A->wing[side][3][3], A->wing[side][3][1], 4, ctrRef);
        // Lifting panels: flaps on the inner two, aileron on the outer one (+roll = right wing down).
        for (int j = 0; j + 1 < 4; j++)
            af_surf(A, A->wing[side][j][0], A->wing[side][j + 1][0], A->wing[side][j + 1][2], A->wing[side][j][2],
                    A->wing[side][j][1], A->wing[side][j + 1][1], A->wing[side][j + 1][3], A->wing[side][j][3], up, 0.052f, 4.4f,
                    j == 2, j == 2 ? (side ? 0.20f : -0.20f) : 0.0f, j < 2 ? 0.17f : 0.0f);
        if (side) af_surf(A, A->wing[0][0][0], A->wing[1][0][0], A->wing[1][0][2], A->wing[0][0][2],
                          A->wing[0][0][1], A->wing[1][0][1], A->wing[1][0][3], A->wing[0][0][3], up, 0.052f, 4.4f, 0, 0, 0.17f);   // centre section

        // ---- engine: front ring (intake) and rear ring, on a pylon under station 1
        for (int e = 0; e < 2; e++)
            for (int k = 0; k < AF_EN; k++) {
                float a = k * (6.2831853f / AF_EN) + 0.5236f, r = e ? 0.8f : 1.0f;
                A->eng[side][e][k] = af_node(c, AFP(e ? 17.0f : 12.5f, 1.95f + r * sinf(a), sg * 6.5f + r * cosf(a)), 200.0f);
            }
        int all[2 * AF_EN];
        for (int e = 0; e < 2; e++) for (int k = 0; k < AF_EN; k++) all[e * AF_EN + k] = A->eng[side][e][k];
        af_brace(c, all, 2 * AF_EN, Ys);
        // Pylon: the top nodes of each ring (k = 1 is the top at 90 degrees) into the wing's lower surface.
        for (int e = 0; e < 2; e++) {
            int t = A->eng[side][e][1], tl = A->eng[side][e][0], tr = A->eng[side][e][2];
            const float Yp = 0.035f;                                   // pylons carry the thrust
            af_beam(c, t, A->wing[side][1][1], Yp); af_beam(c, t, A->wing[side][1][3], Yp);
            af_beam(c, tl, A->wing[side][1][1], Yp); af_beam(c, tr, A->wing[side][1][1], Yp);
            af_beam(c, tl, A->wing[side][1][3], Yp); af_beam(c, tr, A->wing[side][1][3], Yp);
            af_beam(c, t, A->wing[side][0][1], Yp); af_beam(c, t, A->wing[side][2][1], Yp);
        }
        V3 ec = AFP(14.7f, 1.95f, sg * 6.5f);
        for (int k = 0; k < AF_EN; k++) {
            int k1 = (k + 1) % AF_EN;
            af_quad(A, A->eng[side][0][k], A->eng[side][0][k1], A->eng[side][1][k1], A->eng[side][1][k], 5, ec);
        }
        for (int k = 1; k + 1 < AF_EN; k++) {
            af_tri(A, A->eng[side][0][0], A->eng[side][0][k], A->eng[side][0][k + 1], 6, ec);
            af_tri(A, A->eng[side][1][0], A->eng[side][1][k], A->eng[side][1][k + 1], 6, ec);
        }

        // ---- horizontal stabiliser
        int hs[4];
        hs[0] = af_node(c, AFP(33.6f, 4.95f, sg * 6.5f), 40.0f); hs[1] = af_node(c, AFP(33.6f, 4.75f, sg * 6.5f), 40.0f);
        hs[2] = af_node(c, AFP(35.4f, 4.9f, sg * 6.5f), 35.0f); hs[3] = af_node(c, AFP(35.4f, 4.8f, sg * 6.5f), 35.0f);
        af_brace(c, hs, 4, 0.06f);
        int rk = side ? 5 : 0;                                         // the fuselage's side nodes at the tail
        int root[4] = {A->ring[14][rk], A->ring[15][rk], A->ring[16][rk], A->ring[15][side ? 6 : 9]};
        for (int p = 0; p < 4; p++) for (int q = 0; q < 4; q++) af_beam(c, hs[p], root[q], Ys);
        af_beam(c, hs[0], A->ring[15][side ? 4 : 1], Ys);
        af_quad(A, A->ring[14][rk], hs[0], hs[2], A->ring[16][rk], 4, vsub(c->n[hs[0]].p, v3(0, 3, 0)));
        af_quad(A, A->ring[14][rk], hs[1], hs[3], A->ring[16][rk], 1, vadd(c->n[hs[0]].p, v3(0, 3, 0)));
        af_surf(A, A->ring[14][rk], hs[0], hs[2], A->ring[16][rk], A->ring[14][rk], hs[1], hs[3], A->ring[16][rk], up, -0.035f, 3.6f, 2, -0.32f, 0);    // elevator (+pitch = nose up)
    }

    // ---- fin
    int fn[4];
    fn[0] = af_node(c, AFP(33.0f, 11.0f, 0.15f), 30.0f); fn[1] = af_node(c, AFP(33.0f, 11.0f, -0.15f), 30.0f);
    fn[2] = af_node(c, AFP(36.0f, 11.0f, 0.1f), 25.0f);  fn[3] = af_node(c, AFP(36.0f, 11.0f, -0.1f), 25.0f);
    af_brace(c, fn, 4, 0.06f);
    int top[4] = {A->ring[12][2], A->ring[13][2], A->ring[15][2], tipT};
    int topL[4] = {A->ring[12][3], A->ring[13][3], A->ring[15][3], A->ring[16][2]};
    for (int p = 0; p < 4; p++) for (int q = 0; q < 4; q++) { af_beam(c, fn[p], top[q], Ys); af_beam(c, fn[p], topL[q], Ys); }
    af_quad(A, A->ring[12][2], tipT, fn[2], fn[0], 2, AFP(32, 8, -5));
    af_quad(A, A->ring[12][3], tipT, fn[3], fn[1], 2, AFP(32, 8, 5));
    af_tri(A, fn[0], fn[1], A->ring[12][2], 2, AFP(40, 8, 0));
    af_surf(A, A->ring[12][2], fn[0], fn[2], tipT, A->ring[12][3], fn[1], fn[3], tipT, right, 0.0f, 3.0f, 3, -0.35f, 0);                    // rudder (+yaw = nose right)

    // ---- landing gear: struts from the structure down to wheel nodes on the ground
    const float Yg = 0.05f;
    int ng[2] = {af_node(c, AFP(3.0f, AF_DROP, 0.35f), 120.0f), af_node(c, AFP(3.0f, AF_DROP, -0.35f), 120.0f)};
    af_beam(c, ng[0], ng[1], Yg);
    for (int g = 0; g < 2; g++) for (int k = 6; k <= 8; k++) { af_beam(c, ng[g], A->ring[1][k], Yg); af_beam(c, ng[g], A->ring[2][k], Yg); }
    A->gear[0][0] = ng[0]; A->gear[0][1] = A->ring[2][7];
    for (int side = 0; side < 2; side++) {
        float sg = side ? -1.0f : 1.0f;
        int mg[2] = {af_node(c, AFP(18.0f, AF_DROP, sg * 2.8f), 200.0f), af_node(c, AFP(19.2f, AF_DROP, sg * 2.8f), 200.0f)};
        af_beam(c, mg[0], mg[1], Yg);
        int up4[4] = {A->wing[side][0][1], A->wing[side][0][3], A->wing[side][1][1], A->ring[8][side ? 6 : 8]};
        for (int g = 0; g < 2; g++) for (int q = 0; q < 4; q++) af_beam(c, mg[g], up4[q], Yg);
        A->gear[1 + side][0] = mg[0]; A->gear[1 + side][1] = A->wing[side][0][1];
    }
    for (int g = 0; g < 3; g++) A->gearWheel[g][0] = A->gear[g][0];
    A->gearWheel[0][1] = ng[1];
    A->gearWheel[1][1] = A->gear[1][0] + 1; A->gearWheel[2][1] = A->gear[2][0] + 1;
    c->nBody = c->nn;
    #undef AFP
    // Nodes where many beams meet would exceed the explicit integrator's limits (sum of k*h^2/m and
    // c*h/m); scale back the beams there.
    const float h = 1.0f / SIM_HZ;
    for (int pass = 0; pass < 3; pass++) {
        static float ks[MAX_NODES], cs[MAX_NODES];
        memset(ks, 0, sizeof ks); memset(cs, 0, sizeof cs);
        for (int i = 0; i < c->nb; i++) { Beam *B = &c->b[i]; ks[B->a] += B->k; ks[B->b] += B->k; cs[B->a] += B->c; cs[B->b] += B->c; }
        for (int i = 0; i < c->nb; i++) {
            Beam *B = &c->b[i];
            float f = 1.0f;
            for (int e = 0; e < 2; e++) {
                int n = e ? B->b : B->a;
                float m = c->n[n].m;
                f = fminf(f, fminf(0.9f * m / (ks[n] * h * h), 0.75f * m / (cs[n] * h)));
            }
            if (f < 1.0f) { B->k *= f; B->c *= f; }
        }
    }
    for (int i = 0; i < c->nn; i++) c->rest[i] = L[i];
    airframe_bounds(A);
    airframe_update_frame(A);
}

// Let a freshly built airframe settle onto its gear, then put it to sleep with that as its
// undamaged shape.
void airframe_forces(Airframe *A) {
    Car *c = &A->c;
    for (int i = 0; i < c->nn; i++) c->n[i].f = v3(0, -GRAV * c->n[i].m, 0);
    beam_forces(c);
}
void airframe_integrate(World *w, Airframe *A, float h) {
    Car *c = &A->c;
    float vmax = 0;
    for (int i = 0; i < c->nn; i++) {
        Node *N = &c->n[i];
        N->v = vadd(N->v, vscale(N->f, h / N->m));
        N->v = vadd(A->vel, vscale(vsub(N->v, A->vel), 0.9999f));     // structural damping (relative to the airframe's own motion)
        N->p = vadd(N->p, vscale(N->v, h));
        float sp = fabsf(N->v.x) + fabsf(N->v.y) + fabsf(N->v.z);
        if (sp > 400.0f) N->v = vscale(N->v, 400.0f / sp);            // wreckage can be violent; keep it finite
        vmax = fmaxf(vmax, sp);
        water_node(N, h);
    }
    if (!(vmax < 1e7f)) c->exploded = 1;                              // NaN
    if (A->kind == AC_AIRLINER) airframe_wheels(A);                    // (a helicopter's skids are just nodes on the ground)
    collide_static(w, c);
    airframe_bounds(A);
    A->vmax = vmax;
}
void airframe_settle(World *w, Airframe *A) {
    const float h = 1.0f / SIM_HZ;
    for (int s = 0; s < (int)(SIM_HZ * 3.0f); s++) { airframe_forces(A); airframe_integrate(w, A, h); }
    for (int i = 0; i < A->c.nn; i++) A->c.n[i].v = v3(0, 0, 0);
    for (int i = 0; i < A->c.nb; i++) A->c.b[i].rest0 = A->c.b[i].rest;   // the settled shape is "undamaged"
    A->asleep = 1;
    airframe_update_frame(A);
}

void world_move_aircraft(World *w, int i, float x, float z, float tdx, float tdz) {
    if (i < 0 || i >= w->nplanes) return;
    Plane *P = &w->planes[i];
    Airframe *A = &w->air[i];
    int pilot = A->pilot;
    P->x = x; P->z = z; P->dx = tdx; P->dz = tdz;
    if (P->kind == AC_HELI) heli_build(A, v3(x, terrain_height(x, z), z), v3(tdx, 0, tdz), P->seed);
    else airframe_build(A, v3(x, terrain_height(x, z), z), v3(tdx, 0, tdz), P->seed);
    airframe_settle(w, A);
    A->pilot = pilot;
}

void world_respawn_plane(World *w) {
    if (w->flyable < 0) return;
    Airframe *A = &w->air[w->flyable];
    const Plane *P = &w->planes[w->flyable];
    int pilot = A->pilot;
    airframe_build(A, v3(P->x, terrain_height(P->x, P->z), P->z), v3(P->dx, 0, P->dz), P->seed);
    airframe_settle(w, A);
    A->pilot = pilot;
}
