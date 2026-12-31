// A vehicle's frame, damage, engine health and tailgate.
#include "sim/common.h"

void car_update_frame(Car *c) {
    V3 fl = c->n[c->w[0].mount].p, fr = c->n[c->w[1].mount].p;
    V3 rl = c->n[c->w[2].mount].p, rr = c->n[c->w[3].mount].p;
    V3 f = vnorm(vsub(vadd(fl, fr), vadd(rl, rr)));
    V3 r = vsub(vadd(fr, rr), vadd(fl, rl));
    c->up = vnorm(vcross(r, f));
    c->right = vnorm(vcross(f, c->up));
    c->fwd = f;
    // Centre of mass and velocity of the body only (a lost tailgate shouldn't drag the camera).
    V3 p = v3(0, 0, 0), v = v3(0, 0, 0);
    float M = 0;
    for (int i = 0; i < c->nBody; i++) {
        float m = c->n[i].m;
        p = vadd(p, vscale(c->n[i].p, m)); v = vadd(v, vscale(c->n[i].v, m)); M += m;
    }
    c->pos = vscale(p, 1.0f / M);
    c->vel = vscale(v, 1.0f / M);
    V3 mn = c->n[0].p, mx = c->n[0].p;
    for (int i = 0; i < c->nn; i++) {
        V3 q = c->n[i].p;
        mn = v3(fminf(mn.x, q.x), fminf(mn.y, q.y), fminf(mn.z, q.z));
        mx = v3(fmaxf(mx.x, q.x), fmaxf(mx.y, q.y), fmaxf(mx.z, q.z));
    }
    c->bmin = mn; c->bmax = mx;
}

static int intact(const Car *c, int bi) { return bi >= 0 && !c->b[bi].broken; }

// How much of its drive a damaged car has left (1 = all, 0 = the engine is dead). A scrape costs
// nothing; past 15% damage power falls away, a badly crumpled car crawls, and past 70% it won't pull at all.
float car_engine_health(const Car *c) {
    if (c->split) return 0.0f;
    float d = c->damage;
    if (d <= 15.0f) return 1.0f;
    if (d <= 50.0f) return 1.0f - 0.7f * (d - 15.0f) / 35.0f;
    if (d <= 70.0f) return 0.3f * (70.0f - d) / 20.0f;
    return 0.0f;
}

float car_fuel_power(const Car *c) { return clampf(c->fuel / 0.015f, 0.0f, 1.0f); }

void car_update_damage(Car *c) {
    float sum = 0; int broken = 0, n = 0;
    for (int i = 0; i < c->nb; i++) {
        const Beam *B = &c->b[i];
        if (B->type != BEAM_NORMAL) continue;
        n++;
        if (B->broken) { broken++; sum += 0.5f; continue; }
        sum += fabsf(B->rest - B->rest0) / B->rest0;
    }
    c->brokenBeams = broken;
    c->damage = clampf(sum / (float)(n ? n : 1) * 1000.0f, 0.0f, 100.0f);

    // Glass: a panel shatters when any edge of its frame has been distorted too far.
    for (int i = 0; i < c->nt; i++) {
        const Tri *T = &c->t[i];
        if (T->panel < 0 || c->glassBroken[T->panel]) continue;
        for (int e = 0; e < 3; e++) {
            float len = vlen(vsub(c->n[T->v[e]].p, c->n[T->v[(e + 1) % 3]].p));
            if (fabsf(len - T->e0[e]) > GLASS_STRAIN * T->e0[e]) {
                c->glassBroken[T->panel] = 1;
                c->glassNew |= 1u << T->panel;
                c->glassBrokenCount++;
                break;
            }
        }
    }

    // Tailgate state.
    int latched = 0, hl = 0, hr = 0;
    for (int i = 0; i < 6; i++) latched |= intact(c, c->tgLatch[i]);
    for (int i = 0; i < 3; i++) { hl |= intact(c, c->tgHingeL[i]); hr |= intact(c, c->tgHingeR[i]); }
    if (c->def && c->def->hasTailgate)
        c->tailgate = (hl || hr) ? (latched ? TG_LATCHED : (hl && hr ? TG_OPEN : TG_HANGING)) : TG_GONE;
}

void car_pop_tailgate(Car *c) {
    if (c->tailgate != TG_LATCHED) return;
    for (int i = 0; i < 6; i++) if (c->tgLatch[i] >= 0) c->b[c->tgLatch[i]].broken = 1;
    // A small shove outward, like the latch spring.
    for (int i = 0; i < 2; i++) {
        Node *n = &c->n[c->tgNode[i]];
        n->v = vsub(n->v, vscale(c->fwd, 0.6f));
    }
}

// Torn in two against a tree or a pole: front and back part between two of the body's rings, at the
// gap nearest where it struck - kept to the middle 40% of its length, so a head-on hit tears the nose
// and front wheels off the cabin rather than shaving off a bumper. Every beam across the gap lets go,
// and the skin across it goes, so each half shows its open end. It won't drive again.
void car_split(Car *c) {
    c->splitPending = 0;
    if (c->split || !c->def) return;
    c->split = 1;
    const VehicleDef *D = c->def;
    float x0 = D->st[0].x, x1 = D->st[0].x;
    for (int i = 1; i < D->nr; i++) { x0 = fminf(x0, D->st[i].x); x1 = fmaxf(x1, D->st[i].x); }
    float L = x1 - x0, want = clampf(c->splitX, x0 + 0.3f * L, x1 - 0.3f * L), cut = want, best = 1e9f;
    for (int i = 0; i + 1 < D->nr; i++) {                       // the middle of the ring gap nearest it
        float m = 0.5f * (D->st[i].x + D->st[i + 1].x);
        if (fabsf(D->st[i].x - D->st[i + 1].x) > 0.05f && fabsf(m - want) < best) { best = fabsf(m - want); cut = m; }
    }
    for (int i = 0; i < c->nb; i++) if ((c->rest[c->b[i].a].x < cut) != (c->rest[c->b[i].b].x < cut)) c->b[i].broken = 1;
    int k = 0;
    for (int i = 0; i < c->nt; i++) {
        const Tri *T = &c->t[i];
        int fr = 0;
        for (int e = 0; e < 3; e++) fr += c->rest[T->v[e]].x >= cut;
        if (fr == 0 || fr == 3) c->t[k++] = *T;
    }
    c->nt = k;
}
