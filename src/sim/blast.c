// Filling stations wrecked. A knock hard enough smashes a pump, a canopy pillar or the sign post off its
// base; a hard hit on a pump sets the fuel off and the whole station goes up: every part flattened, the
// shop blown in, and a blast that throws and crushes whatever is near.
#include "sim/common.h"
#include "sim/terrain.h"
#include "sim/airliner.h"
#include "maps/stations.h"

// How hard a part is hit: the vehicle's closing speed into it, times (mass / 1.5 t)^(1/4), so a 1.5 t
// car counts at its speed and a 13 t truck at 1.7 times its speed.
#define STN_KNOCK 3.6f             // smashes the part off its base (13 km/h in a car)
#define STN_BLOW 9.8f              // a pump hit this hard goes up (about 37 km/h in the hatchback, 30 in the pickup, 22 in the fuel truck)

// The blast on one body: each node kicked away from the centre (and up) by how close it is, so the near
// side of a car goes harder than the far side and it folds as it is thrown.
static int blast_body(Car *c, V3 o, float R, float dv) {
    int hit = 0;
    for (int i = 0; i < c->nn; i++) {
        Node *N = &c->n[i];
        V3 d = vsub(N->p, o);
        float dn = vlen(d);
        if (dn >= R) continue;
        float k = (1.0f - dn / R) * (1.0f - dn / R);
        V3 dir = vnorm(vadd(d, v3(0, 0.8f * dn + 1.0f, 0)));
        N->v = vadd(N->v, vscale(dir, dv * k));
        hit = 1;
    }
    return hit;
}

static void smash_part(World *w, int st, int part) {
    FuelStop *S = &w->stn[st];
    if (S->gone & (1u << part)) return;
    S->gone |= 1u << part; S->goneNew |= 1u << part;
    for (int b = 0; b < w->nbox; b++) if (w->box[b].stn == st + 1 && w->box[b].part == part) w->box[b].dead = 1;
}

void station_blow(World *w, int st, V3 at, int byPlayer) {
    FuelStop *S = &w->stn[st];
    if (S->blown) return;
    S->blown = 1; S->blastNew = 1; S->blownByPlayer = byPlayer; S->blastP = at;
    for (int p = 0; p < STN_PARTS; p++) smash_part(w, st, p);
    for (int b = 0; b < w->nbld; b++) {                  // the shop is blown in, falling away from the blast
        Building *B = &w->bld[b];
        float cx = 0.5f * (B->mn.x + B->mx.x), cz = 0.5f * (B->mn.z + B->mx.z);
        if (B->kind != BLD_KIOSK || B->collapsed || fabsf(cx - STATION_X[st]) > ST_HALF || cz < ST_Z0 || cz > ST_Z1) continue;
        B->damage = B->strength;
        B->fallDir = vnorm(v3(cx - at.x, 0, cz - at.z));
    }
    world_blast(w, at, BLAST_R, BLAST_DV);
}

void world_blast(World *w, V3 o, float R, float dv) {
    for (int i = 0; i < w->ncars; i++) if (w->cars[i].active) blast_body(&w->cars[i], o, R, dv);
    for (int i = 0; i < w->nplanes; i++) if (blast_body(&w->air[i].c, o, R, dv)) w->air[i].asleep = 0;
}

// An aircraft that hits something nose-first or head-on at speed goes up: within half a second of
// being over AC_BLOW_SPEED (the hit itself slows it down), it lost more than AC_HIT_DV of speed within
// a tenth of a second (see above for which hits count), or its nose met a car or another aircraft
// fast (an airliner can flatten a truck without slowing much; see sim/airframes.c).
void airframe_check_blow(World *w, Airframe *A, float dt) {
    airframe_update_frame(A);
    float k = fminf(1.0f, dt / 0.1f);
    // Nose-first or head-on only. A hit loses speed; it counts if it came in diving steeper than
    // AC_DIVE (into the ground or the sea) or lost the speed mostly along its nose (a wall, a hangar).
    // A belly landing comes in nearly level and loses vertical speed; a wingtip catching or a slide
    // loses it across the nose: those only break the airframe up.
    V3 lost = vsub(A->velLag, A->vel);
    float lagSpeed = vlen(A->velLag), dive = lagSpeed > 1.0f ? -A->velLag.y / lagSpeed : 0.0f;
    float jerk = (dive > AC_DIVE || vdot(lost, A->fwd) > AC_HEADON * vlen(lost)) ? vlen(lost) : 0.0f;
    A->velLag = vadd(A->velLag, vscale(vsub(A->vel, A->velLag), k));
    if (vlen(A->vel) > AC_BLOW_SPEED) A->fastT = 0.5f; else A->fastT -= dt;
    float met = A->hitSpeed; A->hitSpeed = 0.0f;
    if (A->blown || A->fastT <= 0.0f || (jerk < AC_HIT_DV && met < AC_HIT_CONTACT)) return;
    int heli = A->kind == AC_HELI;
    A->blown = 1; A->blastNew = 1; A->wrecked = 1; A->blastP = A->pos;
    if (heli) A->rotorBroken = 1;
    world_blast(w, A->pos, heli ? 20.0f : 34.0f, heli ? 18.0f : 26.0f);   // its own pieces too: it comes apart
    for (int i = 0; i < A->c.nb; i++)                                      // and the joints near the tanks let go
        if (vlen(vsub(A->c.n[A->c.b[i].a].p, A->pos)) < (heli ? 2.5f : 9.0f) && (i % 3) == 0) A->c.b[i].broken = 1;
}

void world_update_stations(World *w, float h) {
    for (int st = 0; st < NSTATIONS && st < MAX_STATIONS; st++) {
        FuelStop *S = &w->stn[st];
        if (!S->touched) continue;
        S->quiet += h;
        float most = 0.0f; int pump = -1;
        for (int p = STN_PUMP0; p < STN_PILLAR0; p++) if (S->partHit[p] > most && !(S->gone & (1u << p))) { most = S->partHit[p]; pump = p; }
        if (S->quiet < 0.05f && most < STN_BLOW) continue;            // the crash is still going on
        if (pump >= 0 && most >= STN_BLOW && !S->blown) {
            V3 pp = station_part_pos(st, pump);
            station_blow(w, st, v3(pp.x, terrain_height(pp.x, pp.z) + 1.0f, pp.z), S->byPlayer);
        } else
            for (int p = 0; p < STN_PARTS; p++) if (S->partHit[p] >= STN_KNOCK) smash_part(w, st, p);
        memset(S->partHit, 0, sizeof S->partHit);
        S->touched = 0; S->quiet = 0; S->byPlayer = 0;
    }
}

int world_reset_stations(World *w) {
    int n = 0;
    for (int st = 0; st < MAX_STATIONS; st++) {
        if (w->stn[st].gone || w->stn[st].blown) n++;
        memset(&w->stn[st], 0, sizeof w->stn[st]);
    }
    for (int b = 0; b < w->nbox; b++) if (w->box[b].stn) w->box[b].dead = 0;
    return n;
}
