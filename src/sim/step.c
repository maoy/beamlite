// One physics substep: per-car work across cores, and building damage.
#include "sim/common.h"
#include "sim/collide.h"
#include "sim/terrain.h"
#include "sim/dynamics.h"
#include "sim/airliner.h"
#include "sim/airframes.h"

// Within one substep the cars only interact in collide_cars (and with the airframes), so the per-car
// force pass and the per-car integrate + static-collision pass can run on all cores. The substeps
// themselves stay sequential. Falls back to a plain loop where Grand Central Dispatch is missing, and
// for very few active cars, where waking worker threads costs more than it saves.
#ifdef __APPLE__
#include <dispatch/dispatch.h>
#define PAR_MIN_CARS 3
#endif
typedef struct { World *w; float h; int idx[MAX_CARS]; } ParJob;

static void car_force_pass(World *w, Car *c, float h) {
    car_update_frame(c);
    float sp = vlen(c->vel);
    for (int i = 0; i < c->nn; i++) {
        Node *N = &c->n[i];
        N->f = v3(0, -GRAV * N->m, 0);
        N->f = vadd(N->f, vscale(N->v, -c->def->cdA * sp * N->m / c->def->mass));   // aero drag, spread by mass
    }
    beam_forces(c);
    wheel_forces(c, h);
}
static void car_integrate_pass(World *w, Car *c, float h) {
    for (int i = 0; i < c->nn; i++) {
        Node *N = &c->n[i];
        N->v = vadd(N->v, vscale(N->f, h / N->m));
        N->p = vadd(N->p, vscale(N->v, h));
        if (!(fabsf(N->v.x) + fabsf(N->v.y) + fabsf(N->v.z) < 400.0f)) c->exploded = 1;  // also catches NaN
        water_node(N, h);
    }
    collide_static(w, c);
    if (c->splitPending) car_split(c);
}
static void par_force(void *ctx, size_t k) { ParJob *j = ctx; car_force_pass(j->w, &j->w->cars[j->idx[k]], j->h); }
static void par_integrate(void *ctx, size_t k) { ParJob *j = ctx; car_integrate_pass(j->w, &j->w->cars[j->idx[k]], j->h); }

// Run fn over the active cars, in parallel when there are enough of them.
static void for_active_cars(World *w, float h, void (*fn)(void *, size_t), void (*serial)(World *, Car *, float)) {
    ParJob job = {w, h, {0}};
    int n = 0;
    for (int ci = 0; ci < w->ncars; ci++) if (w->cars[ci].active) job.idx[n++] = ci;
#ifdef __APPLE__
    static int serialOnly = -1;
    if (serialOnly < 0) serialOnly = getenv("BEAMLITE_SERIAL") != NULL;     // A/B switch for profiling
    if (!serialOnly && n >= PAR_MIN_CARS) { dispatch_apply_f((size_t)n, dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), &job, fn); return; }
#endif
    (void)fn;
    for (int k = 0; k < n; k++) serial(w, &w->cars[job.idx[k]], h);
}

static void bld_event(World *w, BldEvent e) { if (w->nbev < MAX_BLD_EVENTS) w->bev[w->nbev++] = e; }

// Hand the gathered impact over as one breach (one per crash, unless it is a very big one).
static void bld_flush_hit(World *w, int bi) {
    Building *B = &w->bld[bi];
    if (B->hitImp >= 400.0f) {
        V3 n = B->hitN, an = v3(fabsf(n.x), fabsf(n.y), fabsf(n.z));
        n = an.x >= an.y && an.x >= an.z ? v3(n.x > 0 ? 1.0f : -1.0f, 0, 0) : an.z >= an.y ? v3(0, 0, n.z > 0 ? 1.0f : -1.0f) : v3(0, n.y > 0 ? 1.0f : -1.0f, 0);
        bld_event(w, (BldEvent){bi, vscale(B->hitP, 1.0f / B->hitImp), n, B->hitImp, 0});
        if (n.y == 0) B->fallDir = vscale(n, -1.0f);
        // A duck on the roof is shaken off, onto the ground just outside the wall that was hit.
        for (int d = 0; d < w->nduck && n.y == 0; d++) {
            Duck *D = &w->duck[d];
            if (D->bld != bi || D->found) continue;
            V3 p = D->p;
            if (n.x > 0) p.x = B->mx.x + 1.2f; else if (n.x < 0) p.x = B->mn.x - 1.2f;
            else if (n.z > 0) p.z = B->mx.z + 1.2f; else p.z = B->mn.z - 1.2f;
            p.y = terrain_height(p.x, p.z);
            D->p = p; D->bld = -1;
        }
    }
    B->hitImp = 0; B->hitP = B->hitN = v3(0, 0, 0); B->hitQuiet = 0;
}

static void world_update_buildings(World *w, float h) {
    for (int bi = 0; bi < w->nbld; bi++) {
        Building *B = &w->bld[bi];
        if (B->collapsed) {
            if (B->collapseT < 1.0f) {
                float Hb = B->mx.y - B->ground;
                B->collapseT = fminf(1.0f, B->collapseT + h / clampf(1.8f + 0.025f * Hb, 1.8f, 5.0f));
                float t = B->collapseT;
                for (int m = 0; m < g_nmound; m++) if (g_moundOf[m] == bi) g_mound[m].k = t * t * (3.0f - 2.0f * t);
            }
            continue;
        }
        if (B->hitImp > 0.0f) {
            B->hitQuiet += h;
            if (B->hitQuiet > 0.05f || B->hitImp > 0.5f * B->strength) bld_flush_hit(w, bi);
        }
        if (B->damage >= B->strength) {             // it goes: no more wall, a pile rising where it stood
            if (B->hitImp > 0.0f) bld_flush_hit(w, bi);
            B->collapsed = 1; B->collapseT = 0.0f;
            if (vlen(B->fallDir) < 0.5f) B->fallDir = v3(1, 0, 0);
            w->box[B->box].dead = 1;
            w->bldDown++;
            if (g_nmound < MAX_BLD) { make_mound(B, &g_mound[g_nmound]); g_mound[g_nmound].k = 0.0f; g_moundOf[g_nmound++] = bi; }
            bld_event(w, (BldEvent){bi, vscale(vadd(B->mn, B->mx), 0.5f), B->fallDir, B->damage, 1});
        }
    }
}

void world_substep(World *w, float h) {
    update_trees(w, h);
    for_active_cars(w, h, par_force, car_force_pass);
    for (int a = 0; a < w->ncars; a++)
        for (int b = a + 1; b < w->ncars; b++)
            if (w->cars[a].active && w->cars[b].active) collide_cars(&w->cars[a], &w->cars[b]);
    if (w->nplanes) airframes_substep(w, h, 0);
    for_active_cars(w, h, par_integrate, car_integrate_pass);
    if (w->nplanes) airframes_substep(w, h, 1);
    world_update_buildings(w, h);
    world_update_stations(w, h);
}
