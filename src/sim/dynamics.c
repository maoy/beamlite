// Beam, wheel and contact forces.
#include "sim/dynamics.h"
#include "sim/car_build.h"

void add_force(Node *n, V3 f) { n->f = vadd(n->f, f); }

void beam_forces(Car *c) {
    for (int i = 0; i < c->nb; i++) {
        Beam *B = &c->b[i];
        if (B->broken) continue;
        Node *a = &c->n[B->a], *b = &c->n[B->b];
        V3 d = vsub(b->p, a->p);
        float L = vlen(d);
        if (L < 1e-6f) continue;
        V3 dir = vscale(d, 1.0f / L);
        float s = (L - B->rest) / B->rest;
        float vrel = vdot(vsub(b->v, a->v), dir);

        if (B->type == BEAM_CABLE) {               // pulls only, snaps when overloaded
            if (s <= 0) { B->stress = 0; continue; }
            if (s > B->brk) { B->broken = 1; continue; }
            B->stress = s / B->brk;
            float F = fmaxf(B->k * (L - B->rest) + B->c * vrel, 0.0f);
            add_force(a, vscale(dir, F));
            add_force(b, vscale(dir, -F));
            continue;
        }
        if (B->type == BEAM_STOP) {                // pushes only: a rubber bump stop
            B->stress = 0;
            if (s >= 0) continue;
            float F = fminf(B->k * (L - B->rest) + B->c * vrel, 0.0f);
            add_force(a, vscale(dir, F));
            add_force(b, vscale(dir, -F));
            continue;
        }
        if (B->type == BEAM_JOINT) {               // elastic until it snaps
            if (fabsf(s) > B->brk) { B->broken = 1; continue; }
            B->stress = s / B->brk;
        } else {
            // Plasticity: past the yield strain the rest length follows the deformation.
            if (s > B->yield) B->rest = L / (1.0f + B->yield);
            else if (s < -B->yield) B->rest = L / (1.0f - B->yield);
            B->rest = clampf(B->rest, 0.3f * B->rest0, 1.3f * B->rest0);
            if (B->rest >= 1.3f * B->rest0) { B->broken = 1; continue; }   // torn
            B->stress = clampf(((L - B->rest) / B->rest) / B->yield, -1.5f, 1.5f);
        }

        float F = B->k * (L - B->rest) + B->c * vrel;
        float minL = 0.45f * B->rest0;             // keep crushed structure from inverting
        if (L < minL) F -= B->k * 4.0f * (minL - L);
        add_force(a, vscale(dir, F));
        add_force(b, vscale(dir, -F));
    }
}

void wheel_forces(Car *c, float h) {
    const Controls *ctl = &c->ctl;
    const VehicleDef *D = c->def;
    float vF = vdot(c->vel, c->fwd);

    // Steering: speed-sensitive lock, rate-limited. Rear wheels counter-steer at low speed.
    float maxLock = D->maxLock / (1.0f + fabsf(vF) / 22.0f);
    float target = clampf(ctl->steer, -1, 1) * maxLock;
    c->steer += clampf(target - c->steer, -2.2f * h, 2.2f * h);
    float rearSteer = -c->steer * D->rearSteer * clampf(1.0f - fabsf(vF) / 18.0f, 0.0f, 1.0f);

    float drive = 0;
    if (ctl->throttle > 0) drive = ctl->throttle * fminf(D->engineF, D->enginePower / fmaxf(fabsf(vF), 2.0f));
    else if (ctl->throttle < 0 && vF > -12.0f) drive = ctl->throttle * D->reverseF;
    drive *= car_engine_health(c) * car_fuel_power(c);
    if (ctl->throttle != 0.0f && c->fuel > 0.0f)            // fuel goes with the throttle (an idling engine sips nothing here)
        c->fuel = fmaxf(0.0f, c->fuel - fabsf(ctl->throttle) * h / fmaxf(D->tankSecs, 1.0f));

    for (int i = 0; i < c->nw; i++) {
        Wheel *W = &c->w[i];
        Node *m = &c->n[W->mount], *u = &c->n[W->upper];
        V3 up = c->up;
        V3 org = vadd(m->p, vscale(c->right, W->off));
        W->steerAngle = W->front ? c->steer : rearSteer;
        W->contact = 0; W->load = 0; W->slip = 0;

        float gh = terrain_height(org.x, org.z);
        float dist = up.y > 0.25f ? (org.y - gh) / up.y : 1e9f;   // along -up to ground
        float comp = D->suspRest + D->wheelR - dist;
        V3 vel = vscale(vadd(m->v, u->v), 0.5f);

        V3 wf = vrot(c->fwd, up, W->steerAngle);

        if (comp <= 0) {
            W->compress = 0;
            W->hub = vsub(org, vscale(up, D->suspRest));
            W->side = vnorm(vcross(wf, up));
            W->spin += (ctl->throttle > 0.1f ? 30.0f : 0.0f) * h;
            continue;
        }

        W->contact = 1;
        W->compress = comp;
        float vcomp = -vdot(vel, up);
        float Fs = D->ks * comp + D->cs * vcomp;
        if (comp > D->suspTravel) Fs += D->kbump * (comp - D->suspTravel);
        if (Fs < 0) Fs = 0;

        V3 n = terrain_normal(org.x, org.z);
        float N = Fs * fmaxf(vdot(up, n), 0.0f);
        // The ground pushes back along its own normal; any sideways part of the strut force is taken by
        // the suspension links, not the road. (Pushing along the body's up made a pitched car creep.)
        V3 fs = vscale(n, N * 0.5f);
        add_force(m, fs); add_force(u, fs);

        // Tyre forces in the contact plane.
        wf = vnorm(vsub(wf, vscale(n, vdot(wf, n))));
        V3 ws = vnorm(vcross(wf, n));
        float vl = vdot(vel, wf), vs = vdot(vel, ws);
        int hb = ctl->handbrake && !W->front;
        float mu = MU_TIRE * c->grip * D->tyreGrip * (hb ? 0.55f : 1.0f);

        float Fy = -vs * N * LAT_STIFF;
        float Fx = drive * W->driveShare;
        float bf = D->brakeMax * clampf(ctl->brake, 0, 1);
        if (hb) { bf = fmaxf(bf, mu * N); Fx = 0; }
        Fx -= clampf(vl * D->mass * 3.0f, -bf, bf);
        Fx -= vl * 8.0f;                              // rolling resistance

        float lim = mu * N, mag = sqrtf(Fx * Fx + Fy * Fy);
        if (mag > lim && mag > 1e-6f) {
            W->slip = (mag - lim) / (lim + 1.0f);
            Fx *= lim / mag; Fy *= lim / mag;
        }
        if (hb && fabsf(vl) > 1.0f) W->slip = fmaxf(W->slip, 0.5f);
        V3 ft = vadd(vscale(wf, Fx * 0.5f), vscale(ws, Fy * 0.5f));
        add_force(m, ft); add_force(u, ft);

        W->load = N;
        W->side = ws;
        W->hub = vsub(org, vscale(up, dist - D->wheelR));
        W->cp = vsub(W->hub, vscale(n, D->wheelR));
        if (!hb) W->spin += (vl / D->wheelR) * h;
        if (W->slip > 0.05f && ctl->throttle > 0.5f) W->spin += 25.0f * h;
    }
}

void contact_resolve(Node *N, V3 n, float pen, float mu) {
    N->p = vadd(N->p, vscale(n, pen));
    float vn = vdot(N->v, n);
    if (vn >= 0) return;
    N->v = vsub(N->v, vscale(n, vn));
    V3 vt = vsub(N->v, vscale(n, vdot(N->v, n)));
    float vtl = vlen(vt), dv = -vn * mu;
    N->v = vtl <= dv ? vsub(N->v, vt) : vsub(N->v, vscale(vt, dv / vtl));
}
