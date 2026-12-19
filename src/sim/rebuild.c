// Standing knocked-down buildings back up.
#include "sim/common.h"
#include "sim/terrain.h"

// ---- building reset
static void shift_car(Car *c, V3 d) {
    for (int i = 0; i < c->nn; i++) c->n[i].p = vadd(c->n[i].p, d);
    car_update_frame(c);
}
// Move a vehicle out of building B's footprint through the nearest side, if it is in it.
static int evict_from(Car *c, const Building *B) {
    if (c->nn <= 0) return 0;
    V3 lo = c->n[0].p, hi = lo;
    for (int i = 1; i < c->nn; i++) {
        V3 p = c->n[i].p;
        lo = v3(fminf(lo.x, p.x), fminf(lo.y, p.y), fminf(lo.z, p.z));
        hi = v3(fmaxf(hi.x, p.x), fmaxf(hi.y, p.y), fmaxf(hi.z, p.z));
    }
    const float gap = 0.8f;
    if (hi.x < B->mn.x - gap || lo.x > B->mx.x + gap || hi.z < B->mn.z - gap || lo.z > B->mx.z + gap || lo.y > B->mx.y) return 0;
    float px = B->mx.x + gap - lo.x, nx = hi.x - (B->mn.x - gap), pz = B->mx.z + gap - lo.z, nz = hi.z - (B->mn.z - gap);
    float m = fminf(fminf(px, nx), fminf(pz, nz));
    V3 d = m == px ? v3(px, 0, 0) : m == nx ? v3(-nx, 0, 0) : m == pz ? v3(0, 0, pz) : v3(0, 0, -nz);
    // Rest it on the ground there, not hanging where the rubble was (or buried under a slope).
    float clear = c->def ? c->def->spawnH + 0.2f : 0.3f;       // a car's lowest node is its floor, above the wheels
    d.y = terrain_base(0.5f * (lo.x + hi.x) + d.x, 0.5f * (lo.z + hi.z) + d.z) + clear - lo.y;
    shift_car(c, d);
    for (int i = 0; i < c->nn; i++) c->n[i].v = v3(0, 0, 0);
    return 1;
}
int world_reset_buildings(World *w) {
    int n = 0;
    for (int bi = 0; bi < w->nbld; bi++) {
        Building *B = &w->bld[bi];
        int was = B->collapsed;
        B->damage = 0; B->hitImp = 0; B->hitP = B->hitN = v3(0, 0, 0); B->hitQuiet = 0;
        B->collapsed = 0; B->collapseT = 0; B->fallDir = v3(0, 0, 0);
        w->box[B->box].dead = 0;
        if (!was) continue;
        n++;
        g_nmound = 0;                           // the piles go before anything is placed back on the ground
        for (int i = 0; i < w->ncars; i++) if (w->cars[i].active) evict_from(&w->cars[i], B);
        for (int i = 0; i < w->nplanes; i++) if (evict_from(&w->air[i].c, B)) { w->air[i].asleep = 0; airframe_update_frame(&w->air[i]); }
    }
    g_nmound = 0;
    w->bldDown = 0; w->nbev = 0;
    return n + world_reset_stations(w);
}
