// Collision with the static world, between cars, and falling trees.
#include "sim/collide.h"
#include "sim/dynamics.h"

#ifdef __APPLE__
#include <os/lock.h>
static os_unfair_lock treeLock = OS_UNFAIR_LOCK_INIT;
#define TREE_LOCK() os_unfair_lock_lock(&treeLock)
#define TREE_UNLOCK() os_unfair_lock_unlock(&treeLock)
#else
#define TREE_LOCK() ((void)0)
#define TREE_UNLOCK() ((void)0)
#endif

int grid_cell(float x, float z) {
    int gx = (int)floorf((x - WORLD_X0) / GRID_CELL);
    int gz = (int)floorf((z - WORLD_Z0) / GRID_CELL);
    if (gx < 0 || gz < 0 || gx >= GRID_NX || gz >= GRID_NZ) return -1;
    return gz * GRID_NX + gx;
}

static void break_tree(World *w, Tree *t, V3 v, V3 n) {
    t->broken = 1;
    w->treesDown++;
    V3 dir = v3(v.x, 0, v.z);
    if (vlen(dir) < 0.5f) dir = v3(-n.x, 0, -n.z);
    t->fall = vnorm(dir);
    t->tilt = 0.03f;
    t->tiltVel = fminf(vlen(v3(v.x, 0, v.z)) / (0.5f * t->h), 2.5f);
}

void collide_static(World *w, Car *c) {
    for (int i = 0; i < c->nn; i++) {
        Node *N = &c->n[i];
        float gh = terrain_height(N->p.x, N->p.z);
        if (N->p.y < gh) {
            V3 n = terrain_normal(N->p.x, N->p.z);
            contact_resolve(N, n, (gh - N->p.y) * n.y, MU_GROUND);
        }
        int cell = grid_cell(N->p.x, N->p.z);
        if (cell < 0) continue;
        for (int k = w->gridStart[cell]; k < w->gridStart[cell + 1]; k++) {
            int it = w->gridItem[k];
            V3 p = N->p;
            if (it < MAX_BOXES) {
                Box *B = &w->box[it];
                if (B->dead) continue;
                if (p.x < B->mn.x || p.x > B->mx.x || p.y < B->mn.y || p.y > B->mx.y || p.z < B->mn.z || p.z > B->mx.z) continue;
                float d[6] = {p.x - B->mn.x, B->mx.x - p.x, p.y - B->mn.y, B->mx.y - p.y, p.z - B->mn.z, B->mx.z - p.z};
                int best = 0;
                for (int q = 1; q < 6; q++) if (d[q] < d[best]) best = q;
                V3 n = v3(0, 0, 0);
                if (best == 0) n.x = -1; else if (best == 1) n.x = 1;
                else if (best == 2) n.y = -1; else if (best == 3) n.y = 1;
                else if (best == 4) n.z = -1; else n.z = 1;
                float vn = vdot(N->v, n);
                if (B->bld >= 0 && vn < -BLD_HIT_SPEED) {    // a hard hit on a building: damage, and material for a breach
                    float J = N->m * -vn;
                    TREE_LOCK();
                    Building *bd = &w->bld[B->bld];
                    bd->damage += J; bd->hitImp += J; bd->hitQuiet = 0;
                    bd->hitP = vadd(bd->hitP, vscale(p, J)); bd->hitN = vadd(bd->hitN, vscale(n, J));
                    TREE_UNLOCK();
                }
                if (B->stn && vn < -BLD_HIT_SPEED) {        // a filling station's pump, pillar or sign: how hard it was hit
                    // The vehicle's own closing speed (not this node's, which rings after the first touch),
                    // counted for a bit more the heavier it is.
                    float mass = c->def ? c->def->mass : 20000.0f;
                    float hit = fmaxf(-vdot(c->vel, n), 0.0f) * sqrtf(sqrtf(mass / 1500.0f));
                    TREE_LOCK();
                    FuelStop *S = &w->stn[B->stn - 1];
                    S->partHit[B->part] = fmaxf(S->partHit[B->part], hit); S->quiet = 0; S->touched = 1;
                    if (c == &w->cars[0]) S->byPlayer = 1;
                    TREE_UNLOCK();
                }
                contact_resolve(N, n, d[best], 0.4f);
            } else {
                Tree *t = &w->tree[it - MAX_BOXES];
                if (t->broken || p.y < t->y - 0.5f || p.y > t->y + t->h) continue;
                float dx = p.x - t->x, dz = p.z - t->z, d2 = dx * dx + dz * dz;
                if (d2 >= t->r * t->r) continue;
                float d = sqrtf(d2);
                V3 n = d > 1e-4f ? v3(dx / d, 0, dz / d) : v3(1, 0, 0);
                V3 vin = N->v;
                float vn = vdot(vin, n);
                // Into the trunk at 120 km/h or more, more or less square on rather than a glance (the
                // car's own velocity, not the node's, which rings after the first touch): it will be
                // torn in two here, once this pass is done.
                float carSp = vlen(c->vel);
                if (c->def && !c->split && !c->splitPending && c->type != VEH_SEMI && c->type != VEH_FUELTRUCK && carSp >= CAR_SPLIT_SPEED && -vdot(c->vel, n) > 0.6f * carSp) {
                    c->splitPending = 1;
                    c->splitX = c->comLocal.x + vdot(vsub(p, c->pos), c->fwd);
                }
                contact_resolve(N, n, t->r - d, 0.3f);
                TREE_LOCK();                                  // trees are shared between cars; collide_static can run on several threads
                if (vn < 0) t->imp += N->m * -vn;
                // A car torn in two on it wraps round it: the post or trunk holds.
                if (t->breakImp > 0 && t->imp > t->breakImp && !t->broken && !c->split && !c->splitPending) break_tree(w, t, vin, n);
                TREE_UNLOCK();
            }
        }
    }
}

static int in_box(V3 p, V3 lo, V3 hi) {
    return p.x >= lo.x && p.x <= hi.x && p.y >= lo.y && p.y <= hi.y && p.z >= lo.z && p.z <= hi.z;
}

float collide_cars(Car *A, Car *B) {
    float D = 2.0f * NODE_R, closing = 0.0f;
    if (A->bmax.x + D < B->bmin.x || B->bmax.x + D < A->bmin.x ||
        A->bmax.y + D < B->bmin.y || B->bmax.y + D < A->bmin.y ||
        A->bmax.z + D < B->bmin.z || B->bmax.z + D < A->bmin.z) return 0.0f;
    // Only nodes inside the overlap of the two bounding boxes can touch.
    V3 lo = v3(fmaxf(A->bmin.x, B->bmin.x) - D, fmaxf(A->bmin.y, B->bmin.y) - D, fmaxf(A->bmin.z, B->bmin.z) - D);
    V3 hi = v3(fminf(A->bmax.x, B->bmax.x) + D, fminf(A->bmax.y, B->bmax.y) + D, fminf(A->bmax.z, B->bmax.z) + D);
    int ia[MAX_NODES], ib[MAX_NODES], na = 0, nb = 0;
    for (int i = 0; i < A->nn; i++) if (in_box(A->n[i].p, lo, hi)) ia[na++] = i;
    if (!na) return 0.0f;
    for (int j = 0; j < B->nn; j++) if (in_box(B->n[j].p, lo, hi)) ib[nb++] = j;
    float D2 = D * D;
    for (int i = 0; i < na; i++) {
        Node *a = &A->n[ia[i]];
        for (int j = 0; j < nb; j++) {
            Node *b = &B->n[ib[j]];
            V3 d = vsub(b->p, a->p);
            float d2 = vdot(d, d);
            if (d2 >= D2 || d2 < 1e-10f) continue;
            float dist = sqrtf(d2);
            V3 n = vscale(d, 1.0f / dist);
            V3 rv = vsub(b->v, a->v);
            float vrel = vdot(rv, n);
            float F = KC * (D - dist) - CC * vrel;
            if (F <= 0) continue;
            closing = fmaxf(closing, -vrel);
            add_force(a, vscale(n, -F));
            add_force(b, vscale(n, F));
            V3 vt = vsub(rv, vscale(n, vrel));
            float vtl = vlen(vt);
            if (vtl > 1e-4f) {
                V3 ff = vscale(vt, 0.35f * F * fminf(1.0f, vtl / 0.5f) / vtl);
                add_force(a, ff);
                add_force(b, vscale(ff, -1));
            }
        }
    }
    return closing;
}

void update_trees(World *w, float h) {
    for (int i = 0; i < w->ntree; i++) {
        Tree *t = &w->tree[i];
        if (t->imp > 0) t->imp = fmaxf(0.0f, t->imp - t->imp * 6.0f * h - 1.0f);   // forget old knocks
        if (!t->broken || t->tilt >= 1.45f) continue;
        t->tiltVel += 1.5f * GRAV / t->h * sinf(t->tilt) * h;                       // falling rod
        t->tilt += t->tiltVel * h;
        if (t->tilt >= 1.45f) { t->tilt = 1.45f; t->tiltVel = 0; }
    }
}
