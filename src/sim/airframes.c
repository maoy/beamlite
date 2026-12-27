// Aircraft against cars and the world, and their substep.
#include "sim/airframes.h"
#include "sim/collide.h"
#include "sim/dynamics.h"
#include "sim/airliner.h"
#include "sim/heli.h"

// A car node against the airframe's skin: one-sided contact with each triangle, so a node can't slip
// between two airframe nodes the way it could with node-to-node contact alone.
// Returns the fastest closing speed of any contact.
static float collide_shell(Car *C, Airframe *A) {
    Car *P = &A->c;
    float D = NODE_R + 0.05f, closing = 0.0f;
    if (C->bmax.x + D < P->bmin.x || P->bmax.x + D < C->bmin.x || C->bmax.y + D < P->bmin.y || P->bmax.y + D < C->bmin.y ||
        C->bmax.z + D < P->bmin.z || P->bmax.z + D < C->bmin.z) return 0.0f;
    static int cand[MAX_TRIS];
    int nc = 0;
    for (int t = 0; t < P->nt; t++) {
        const Tri *T = &P->t[t];
        V3 a = P->n[T->v[0]].p, b = P->n[T->v[1]].p, d = P->n[T->v[2]].p;
        if (fmaxf(a.x, fmaxf(b.x, d.x)) + D < C->bmin.x || fminf(a.x, fminf(b.x, d.x)) - D > C->bmax.x) continue;
        if (fmaxf(a.y, fmaxf(b.y, d.y)) + D < C->bmin.y || fminf(a.y, fminf(b.y, d.y)) - D > C->bmax.y) continue;
        if (fmaxf(a.z, fmaxf(b.z, d.z)) + D < C->bmin.z || fminf(a.z, fminf(b.z, d.z)) - D > C->bmax.z) continue;
        cand[nc++] = t;
    }
    if (!nc) return 0.0f;
    for (int i = 0; i < C->nn; i++) {
        Node *N = &C->n[i];
        if (N->p.x < P->bmin.x - D || N->p.x > P->bmax.x + D || N->p.y < P->bmin.y - D || N->p.y > P->bmax.y + D ||
            N->p.z < P->bmin.z - D || N->p.z > P->bmax.z + D) continue;
        for (int q = 0; q < nc; q++) {
            const Tri *T = &P->t[cand[q]];
            Node *na = &P->n[T->v[0]], *nb = &P->n[T->v[1]], *nd = &P->n[T->v[2]];
            V3 e1 = vsub(nb->p, na->p), e2 = vsub(nd->p, na->p), nrm = vcross(e1, e2);
            float area2 = vlen(nrm);
            if (area2 < 1e-6f) continue;
            nrm = vscale(nrm, 1.0f / area2);
            V3 ap = vsub(N->p, na->p);
            float dist = vdot(ap, nrm);
            if (dist > NODE_R || dist < -0.25f) continue;
            // Barycentric coordinates of the projection.
            float d11 = vdot(e1, e1), d12 = vdot(e1, e2), d22 = vdot(e2, e2), dp1 = vdot(ap, e1), dp2 = vdot(ap, e2);
            float den = d11 * d22 - d12 * d12;
            if (fabsf(den) < 1e-9f) continue;
            float wb = (d22 * dp1 - d12 * dp2) / den, wd = (d11 * dp2 - d12 * dp1) / den, wa = 1.0f - wb - wd;
            if (wa < -0.02f || wb < -0.02f || wd < -0.02f) continue;
            V3 vs = vadd(vadd(vscale(na->v, wa), vscale(nb->v, wb)), vscale(nd->v, wd));
            V3 rv = vsub(N->v, vs);
            float vrel = vdot(rv, nrm);
            float F = KC * (NODE_R - dist) - CC * vrel;
            if (F <= 0) continue;
            closing = fmaxf(closing, -vrel);
            V3 f = vscale(nrm, F);
            V3 vt = vsub(rv, vscale(nrm, vrel));
            float vtl = vlen(vt);
            if (vtl > 1e-4f) f = vsub(f, vscale(vt, 0.35f * F * fminf(1.0f, vtl / 0.5f) / vtl));
            add_force(N, f);
            add_force(na, vscale(f, -wa)); add_force(nb, vscale(f, -wb)); add_force(nd, vscale(f, -wd));
        }
    }
    return closing;
}

// Is something at p, moving at v, in front of the airframe's nose and met head-on? Ahead of the
// centre by more than a third of the way to the nose, within the fuselage's width either side, and
// closing mostly along the nose.
static int nose_on(const Airframe *A, V3 p, V3 v) {
    V3 d = vsub(p, A->pos), rel = vsub(A->vel, v);
    float nose = A->kind == AC_HELI ? 2.0f : vdot(vsub(A->c.n[A->noseNode].p, A->pos), A->fwd);
    float rl = vlen(rel);
    return vdot(d, A->fwd) > 0.33f * nose && fabsf(vdot(d, A->right)) < (A->kind == AC_HELI ? 2.5f : 6.0f) && rl > 1e-3f && vdot(rel, A->fwd) > AC_HEADON * rl;
}

// Per substep: wake airframes that a car is near, simulate the awake ones, put quiet ones back to sleep.
void airframes_substep(World *w, float h, int phase) {
    for (int ai = 0; ai < w->nplanes; ai++) {
        Airframe *A = &w->air[ai];
        if (phase == 0) {
            int near = 0;
            for (int ci = 0; ci < w->ncars && !near; ci++) {
                const Car *c = &w->cars[ci];
                if (!c->active) continue;
                const float m = 1.0f;
                near = !(c->bmax.x + m < A->c.bmin.x || A->c.bmax.x + m < c->bmin.x || c->bmax.y + m < A->c.bmin.y ||
                         A->c.bmax.y + m < c->bmin.y || c->bmax.z + m < A->c.bmin.z || A->c.bmax.z + m < c->bmin.z);
            }
            for (int bi = 0; bi < w->nplanes && !near; bi++) {     // another aircraft (awake, so moving) touching it
                const Airframe *B = &w->air[bi];
                if (bi == ai || B->asleep) continue;
                near = !(B->c.bmax.x + 1 < A->c.bmin.x || A->c.bmax.x + 1 < B->c.bmin.x || B->c.bmax.y + 1 < A->c.bmin.y ||
                         A->c.bmax.y + 1 < B->c.bmin.y || B->c.bmax.z + 1 < A->c.bmin.z || A->c.bmax.z + 1 < B->c.bmin.z);
            }
            if (near || A->pilot || A->rpm > 0.01f) { A->asleep = 0; A->quiet = 0; }
            if (A->asleep) continue;
            airframe_forces(A);
            if (A->kind == AC_HELI) heli_aero(w, A, h); else airframe_aero(A, h);
            for (int ci = 0; ci < w->ncars; ci++) {
                Car *c = &w->cars[ci];
                if (!c->active) continue;
                float hit = fmaxf(collide_cars(c, &A->c), collide_shell(c, A));
                if (hit > 0 && nose_on(A, c->pos, c->vel)) A->hitSpeed = fmaxf(A->hitSpeed, hit);
            }
            for (int bi = 0; bi < ai; bi++) {                       // aircraft against each other (once per pair)
                Airframe *B = &w->air[bi];
                if (B->asleep) continue;
                float hit = collide_cars(&A->c, &B->c);
                if (A->kind == AC_HELI) hit = fmaxf(hit, collide_shell(&A->c, B)); else if (B->kind == AC_HELI) hit = fmaxf(hit, collide_shell(&B->c, A));
                if (hit > 0 && nose_on(A, B->pos, B->vel)) A->hitSpeed = fmaxf(A->hitSpeed, hit);
                if (hit > 0 && nose_on(B, A->pos, A->vel)) B->hitSpeed = fmaxf(B->hitSpeed, hit);
            }
        } else if (!A->asleep) {
            airframe_integrate(w, A, h);
            // Fracture: thin aluminium doesn't fold far before it lets go. A beam crushed or stretched
            // permanently past these limits snaps, so a hard crash breaks the airframe into pieces
            // rather than bouncing it or folding it like a concertina.
            static unsigned tick[MAX_PLANES];
            if ((tick[ai]++ & 7) == 0) {
                int broken = 0, bent = 0;
                for (int i = 0; i < A->c.nb; i++) {
                    Beam *B = &A->c.b[i];
                    if (!B->broken && (B->rest < 0.80f * B->rest0 || B->rest > 1.12f * B->rest0)) B->broken = 1;
                    broken += B->broken;
                    bent += fabsf(B->rest - B->rest0) > 0.03f * B->rest0;
                }
                A->nbroken = broken;
                if (A->kind == AC_HELI ? (broken > 14 || bent > 90) : (broken > 30 || bent > 160)) A->wrecked = 1;
                airframe_check_blow(w, A, 8.0f * h);
            }
            int touching = 0;
            for (int ci = 0; ci < w->ncars && !touching; ci++) {
                const Car *c = &w->cars[ci];
                touching = c->active && !(c->bmax.x + 1 < A->c.bmin.x || A->c.bmax.x + 1 < c->bmin.x || c->bmax.z + 1 < A->c.bmin.z || A->c.bmax.z + 1 < c->bmin.z || c->bmax.y + 1 < A->c.bmin.y || A->c.bmax.y + 1 < c->bmin.y);
            }
            A->quiet = (!touching && A->vmax < 0.08f && A->rpm < 0.01f && !A->pilot) ? A->quiet + h : 0.0f;
            if (A->quiet > 2.0f) {
                A->asleep = 1;
                for (int i = 0; i < A->c.nn; i++) A->c.n[i].v = v3(0, 0, 0);
            }
        }
    }
}

int airframe_damaged_beams(const Airframe *A) {
    int n = 0;
    for (int i = 0; i < A->c.nb; i++) n += A->c.b[i].broken || fabsf(A->c.b[i].rest - A->c.b[i].rest0) > 0.01f * A->c.b[i].rest0;
    return n;
}
