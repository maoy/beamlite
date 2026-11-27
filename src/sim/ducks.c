// The hidden rubber ducks.
#include "sim/ducks.h"
#include "maps/region_def.h"
#include "maps/regions.h"

// ---- rubber ducks
static unsigned duck_rng;
static float dkrnd(void) { duck_rng = duck_rng * 1664525u + 1013904223u; return (duck_rng >> 8) / 16777216.0f; }
static float dkrange(float a, float b) { return a + (b - a) * dkrnd(); }

static int duck_spot_ok(const World *w, V3 p, int onGround, int water, int reg) {
    const Region *R = &REGIONS[reg];
    float lx = p.x - R->ox, lz = p.z - R->oz, m = water ? 0.0f : 15.0f;
    if (lx < R->x0 + m || lx > R->x1 - m || lz < R->z0 + m || lz > R->z1 - m) return 0;
    if (lx * lx + lz * lz < 18.0f * 18.0f) return 0;                     // not right where you start
    for (int k = 0; k < 5; k++) {                                       // clear of walls and trunks all round
        V3 q = v3(p.x + (k == 1 ? 0.5f : k == 2 ? -0.5f : 0), p.y + 0.2f, p.z + (k == 3 ? 0.5f : k == 4 ? -0.5f : 0));
        if (world_point_solid(w, q)) return 0;
    }
    if (onGround) {
        if (sea_dist(p.x, p.z) > -2.0f || p.y < AP_SEA_Y + 0.3f) return 0;
        V3 n = terrain_normal(p.x, p.z);
        if (n.y < 0.9f) return 0;
        for (int i = 0; i < w->nplanes; i++) {                          // not under a parked aircraft
            float dx = p.x - w->planes[i].x, dz = p.z - w->planes[i].z, r = w->planes[i].kind == AC_HELI ? 14.0f : 45.0f;
            if (dx * dx + dz * dz < r * r) return 0;
        }
    }
    for (int i = 0; i < w->nduck; i++) {
        float dx = p.x - w->duck[i].p.x, dz = p.z - w->duck[i].p.z;
        if (dx * dx + dz * dz < 22.0f * 22.0f) return 0;
    }
    return 1;
}
static void add_duck(World *w, V3 p, int bld, int water) {
    if (w->nduck >= MAX_DUCKS) return;
    w->duck[w->nduck++] = (Duck){p, dkrange(0, 6.2831853f), bld, water, 0};
}

// Ten in each region: tucked behind buildings, at the foot of trees, on low flat roofs, afloat by the
// airports, and the rest out in the open.
void place_ducks(World *w) {
    w->nduck = 0;
    for (int reg = 0; reg < NREGIONS; reg++) {
        const Region *R = &REGIONS[reg];
        duck_rng = 0x0D0C0u + 7919u * (unsigned)R->map;
        int airport = R->def->airfield, want = w->nduck + 10;
        int b0 = -1, b1 = -1, t0 = -1, t1 = -1;                         // this region's buildings and trees
        for (int i = 0; i < w->nbld; i++) if (region_at(0.5f * (w->bld[i].mn.x + w->bld[i].mx.x), 0.5f * (w->bld[i].mn.z + w->bld[i].mx.z)) == reg) { if (b0 < 0) b0 = i; b1 = i + 1; }
        for (int i = 0; i < w->ntree; i++) if (w->tree[i].kind != TREE_POLE && region_at(w->tree[i].x, w->tree[i].z) == reg) { if (t0 < 0) t0 = i; t1 = i + 1; }
        for (int t = 0, got = 0; t < 600 && got < 3 && b0 >= 0; t++) {
            const Building *B = &w->bld[b0 + (int)(dkrnd() * (b1 - b0)) % (b1 - b0)];
            int f = (int)(dkrnd() * 4) & 3;
            if (f == B->front || region_at(B->mn.x, B->mn.z) != reg) continue;
            float u = dkrnd() < 0.5f ? dkrange(0.06f, 0.2f) : dkrange(0.8f, 0.94f), out = 0.75f;
            float x, z;
            if (f < 2) { x = f == 0 ? B->mx.x + out : B->mn.x - out; z = lerpf(B->mn.z, B->mx.z, u); }
            else { z = f == 2 ? B->mx.z + out : B->mn.z - out; x = lerpf(B->mn.x, B->mx.x, u); }
            V3 p = v3(x, terrain_height(x, z), z);
            if (road_at(x, z) || !duck_spot_ok(w, p, 1, 0, reg)) continue;
            add_duck(w, p, -1, 0); got++;
        }
        for (int t = 0, got = 0; t < 400 && got < 2 && t0 >= 0; t++) {
            const Tree *T = &w->tree[t0 + (int)(dkrnd() * (t1 - t0)) % (t1 - t0)];
            if (T->kind == TREE_POLE) continue;
            float a = dkrange(0, 6.2831853f), r = T->r + 0.7f;
            float x = T->x + r * cosf(a), z = T->z + r * sinf(a);
            V3 p = v3(x, terrain_height(x, z), z);
            if (road_at(x, z) || !duck_spot_ok(w, p, 1, 0, reg)) continue;
            add_duck(w, p, -1, 0); got++;
        }
        // On flat roofs low enough to knock down with a car (anything at the airport: there is a helicopter).
        for (int t = 0, got = 0; t < 600 && got < 1 && b0 >= 0; t++) {
            int bi = b0 + (int)(dkrnd() * (b1 - b0)) % (b1 - b0);
            const Building *B = &w->bld[bi];
            if (B->roof > 0.0f || B->kind == BLD_WEDGE || B->kind == BLD_STEPS || B->kind == BLD_ROTUNDA) continue;
            if (!airport && B->mx.y - B->ground > 22.0f) continue;
            if (B->mx.x - B->mn.x < 5.0f || B->mx.z - B->mn.z < 5.0f) continue;
            V3 p = v3(dkrange(B->mn.x + 1.5f, B->mx.x - 1.5f), B->mx.y, dkrange(B->mn.z + 1.5f, B->mx.z - 1.5f));
            if (!duck_spot_ok(w, p, 0, 0, reg)) continue;
            add_duck(w, p, bi, 0); got++;
        }
        // Afloat, not far out.
        for (int t = 0, got = 0; airport && t < 4000 && got < 2; t++) {
            float x = R->ox + dkrange(R->x0, R->x1), z = R->oz + dkrange(R->z0, R->z1);
            float sd = sea_dist(x, z);
            if (sd < 6.0f || sd > 30.0f) continue;
            V3 p = v3(x, AP_SEA_Y, z);
            if (!duck_spot_ok(w, p, 0, 1, reg)) continue;
            add_duck(w, p, -1, 1); got++;
        }
        // The rest out in the open: fields, forest, the odd corner.
        for (int t = 0; t < 6000 && w->nduck < want && w->nduck < MAX_DUCKS; t++) {
            float x = R->ox + dkrange(fmaxf(R->x0, -270.0f), fminf(R->x1, 270.0f)), z = R->oz + dkrange(fmaxf(R->z0, -270.0f), fminf(R->z1, 270.0f));
            V3 p = v3(x, terrain_height(x, z), z);
            if (road_at(x, z) || !duck_spot_ok(w, p, 1, 0, reg)) continue;
            add_duck(w, p, -1, 0);
        }
    }
}

V3 duck_pos(const World *w, const Duck *d, float time) {
    V3 p = d->p;
    if (d->bld >= 0 && w->bld[d->bld].collapsed) {      // the roof comes down with the building, onto the pile
        float t = w->bld[d->bld].collapseT, k = t * t * (3.0f - 2.0f * t);
        p.y += (terrain_height(p.x, p.z) - p.y) * k;
    }
    if (d->water) p.y = AP_SEA_Y + 0.06f * sinf(time * 1.7f + p.x * 0.3f) + 0.03f * sinf(time * 2.9f + p.z * 0.5f);
    return p;
}

int duck_near(const World *w, const Car *c) {
    if (c->nn <= 0) return -1;
    V3 ref = c->n[0].p;
    int best = -1; float bd = DUCK_REACH * DUCK_REACH;
    for (int i = 0; i < w->nduck; i++) {
        const Duck *d = &w->duck[i];
        if (d->found) continue;
        V3 q = duck_pos(w, d, 0);
        q.y += 0.2f;
        V3 r = vsub(q, ref);
        if (vdot(r, r) > 60.0f * 60.0f) continue;
        for (int k = 0; k < c->nn; k++) {
            V3 e = vsub(c->n[k].p, q);
            float dd = vdot(e, e);
            if (dd < bd) { bd = dd; best = i; }
        }
    }
    return best;
}
