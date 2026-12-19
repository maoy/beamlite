// Shared helpers for placing boxes, trees, buildings and aircraft.
#include "maps/build.h"
#include "maps/regions.h"
#include "maps/roads.h"
#include "maps/region_def.h"
#include "maps/stations.h"

unsigned rng_state;
float frnd(void) { rng_state = rng_state * 1664525u + 1013904223u; return (rng_state >> 8) / 16777216.0f; }
float frange(float a, float b) { return a + (b - a) * frnd(); }

// ---- building a region: these take the region's own coordinates (see g_ox, g_oz).
Rect to_world(Rect r) { r.x0 += g_ox; r.x1 += g_ox; r.z0 += g_oz; r.z1 += g_oz; return r; }
static int add_box_w(World *w, V3 mn, V3 mx) {
    if (w->nbox >= MAX_BOXES) return -1;
    w->box[w->nbox].mn = mn; w->box[w->nbox].mx = mx;
    w->box[w->nbox].bld = -1; w->box[w->nbox].dead = 0; w->box[w->nbox].stn = w->box[w->nbox].part = 0;
    return w->nbox++;
}
int add_box(World *w, V3 mn, V3 mx) { return add_box_w(w, v3(mn.x + g_ox, mn.y, mn.z + g_oz), v3(mx.x + g_ox, mx.y, mx.z + g_oz)); }

// Is a region's own ground here free of its roads, keep-clear zones and Broadway? (rect in the map's frame)
static int map_rect_free(const MapRoads *M, const Rect *r, float rm) {
    for (int i = 0; i < M->nroads; i++) if (rect_overlap(r, &M->roads[i], rm)) return 0;
    for (int i = 0; i < M->nareas; i++) if (rect_overlap(r, &M->areas[i].r, rm)) return 0;
    for (int i = 0; i < M->nstreets; i++) if (rect_overlap(r, &M->streets[i], rm)) return 0;
    for (int i = 0; i < M->nkeep; i++) if (rect_overlap(r, &M->keep[i], 0)) return 0;
    if (M->broadway && r->z1 > CITY_Z0 && r->z0 < CITY_Z1) {   // Broadway: corners on both sides, or any sample point too close
        float s0 = r->x0 - broadway_x(r->z0), s1 = r->x1 - broadway_x(r->z0), s2 = r->x0 - broadway_x(r->z1), s3 = r->x1 - broadway_x(r->z1);
        if (!((s0 > 0 && s1 > 0 && s2 > 0 && s3 > 0) || (s0 < 0 && s1 < 0 && s2 < 0 && s3 < 0))) return 0;
        for (int i = 0; i <= 4; i++)
            for (int j = 0; j <= 4; j++)
                if (on_broadway(lerpf(r->x0, r->x1, i * 0.25f), lerpf(r->z0, r->z1, j * 0.25f), rm)) return 0;
    }
    return 1;
}

// Is this footprint (in the current region's frame) free of roads, keep-clear zones, boxes and trees?
int area_free(const World *w, Rect r, float margin) {
    float rm = fminf(margin, 1.0f);             // kerb clearance is smaller than the spacing between things
    if (g_reg >= 0) {                           // inside the region's own square
        const Region *R = &REGIONS[g_reg];
        float lim = R->def->scenery_limit;
        if (lim > 0 && (fabsf(r.x0) > lim || fabsf(r.x1) > lim || fabsf(r.z0) > lim || fabsf(r.z1) > lim)) return 0;
        if (r.x0 < R->x0 + 10 || r.x1 > R->x1 - 10 || r.z0 < R->z0 + 10 || r.z1 > R->z1 - 10) return 0;
    }
    Rect wr = to_world(r);
    if (rect_overlap(&wr, &HIGHWAY, rm)) return 0;
    for (int i = 0; i < NSTATIONS; i++) {               // the filling stations' forecourts
        Rect st = {STATION_X[i] - ST_HALF, STATION_X[i] + ST_HALF, ST_Z0, ST_Z1};
        if (rect_overlap(&wr, &st, rm)) return 0;
    }
    for (int g = 0; g < NREGIONS; g++) {
        const Region *R = &REGIONS[g];
        Rect lr = {wr.x0 - R->ox, wr.x1 - R->ox, wr.z0 - R->oz, wr.z1 - R->oz}, ext = {R->x0, R->x1, R->z0, R->z1};
        if (rect_overlap(&lr, &ext, 20.0f) && !map_rect_free(&R->def->roads, &lr, rm)) return 0;
    }
    for (int i = g_reg >= 0 ? g_box0 : 0; i < w->nbox; i++) {
        Rect b = {w->box[i].mn.x, w->box[i].mx.x, w->box[i].mn.z, w->box[i].mx.z};
        if (rect_overlap(&wr, &b, margin)) return 0;
    }
    for (int i = g_reg >= 0 ? g_tree0 : 0; i < w->ntree; i++)
        if (in_rect(&wr, w->tree[i].x, w->tree[i].z, margin)) return 0;
    return 1;
}

int world_add_tree(World *w, float x, float z, float h, int kind) {
    if (w->ntree >= MAX_TREES) return -1;
    Tree *t = &w->tree[w->ntree];
    memset(t, 0, sizeof *t);
    t->x = x; t->z = z; t->y = terrain_height(x, z);
    t->h = h; t->kind = (unsigned char)kind;
    t->r = (kind == TREE_CONIFER ? 0.025f : 0.0275f) * h;
    // Saplings and young trees snap; mature trunks stop a truck dead.
    if (kind == TREE_POLE) { t->r = 0.16f; t->breakImp = 12000.0f; }    // stops a slow car, shears off under a fast one
    else if (t->r < 0.17f) t->breakImp = 3500.0f;
    else if (t->r < 0.25f) t->breakImp = 14000.0f;
    return w->ntree++;
}

int add_tree(World *w, float x, float z, float h, int kind) { return world_add_tree(w, x + g_ox, z + g_oz, h, kind); }

void try_tree(World *w, float x, float z, float h, int kind, float spacing) {
    Rect r = {x, x, z, z};
    if (sea_dist(x + g_ox, z + g_oz) > -6.0f) return;   // not on the beach or in the sea
    if (area_free(w, r, spacing)) add_tree(w, x, z, h, kind);
}

void add_building(World *w, Rect r, int kind, float height, int front) {
    if (w->nbld >= MAX_BLD) return;
    r = to_world(r);
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i <= 2; i++)
        for (int j = 0; j <= 2; j++) {
            float g = terrain_height(lerpf(r.x0, r.x1, i * 0.5f), lerpf(r.z0, r.z1, j * 0.5f));
            lo = fminf(lo, g); hi = fmaxf(hi, g);
        }
    Building *B = &w->bld[w->nbld];
    B->mn = v3(r.x0, lo - 0.6f, r.z0);
    B->mx = v3(r.x1, hi + height, r.z1);
    B->ground = hi;
    B->kind = kind; B->front = front;
    B->roof = kind == BLD_HOUSE ? frange(2.4f, 3.4f) : kind == BLD_WAREHOUSE ? 1.4f : kind == BLD_HANGAR ? 4.5f : 0.0f;
    B->seed = (unsigned)(frnd() * 4294967040.0f);
    // Strength grows with size (about the wall area that has to give way); sheds and hangars are light,
    // the control tower is stocky concrete. A 1.4 t hatch at ~120 km/h takes down a house; a tower
    // needs the airliner (or a lot of trucks).
    float H = B->mx.y - B->ground;
    float vol = (r.x1 - r.x0) * (r.z1 - r.z0) * fmaxf(H, 2.0f);
    float kk = kind == BLD_WAREHOUSE ? 0.6f : kind == BLD_HANGAR ? 0.5f : kind == BLD_ATC ? 1.5f : (kind == BLD_TOWER || kind == BLD_WEDGE) ? 1.1f : 1.0f;
    B->strength = BLD_STRENGTH_K * kk * powf(vol, 2.0f / 3.0f);
    B->moundH = clampf(0.13f * H + (B->roof > 0 ? 0.3f : 0.0f), 1.0f, 6.0f);
    int bi = add_box_w(w, B->mn, B->mx);
    if (bi >= 0) { B->box = bi; w->box[bi].bld = w->nbld; w->nbld++; }
}

// Airport map: terminal, gate airliners, control tower, hangars (and a parked airliner outside them).
void add_plane(World *w, float x, float z, float dx, float dz) {
    if (w->nplanes >= MAX_PLANES) return;
    w->planes[w->nplanes++] = (Plane){x + g_ox, z + g_oz, dx, dz, (unsigned)(frnd() * 4294967040.0f), AC_AIRLINER};
}
