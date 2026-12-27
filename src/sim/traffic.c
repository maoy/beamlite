// BeamLite — traffic: signalised junctions and AI drivers. See traffic.h.

#include "sim/traffic.h"
#include "maps/region_def.h"
#include <string.h>

// ---------------------------------------------------------------- the grid --
// The grids themselves are in each region's record (maps/<region>.c).

static TrafficGrid G;                                  // the grid in use, and where its region sits
static float OX, OZ;
static int GREG = -1;                           // the region the AI drives in
static void use_region(int reg) { const Region *R = region_get(reg); G = R->def->traffic; OX = R->ox; OZ = R->oz; }
static float timer;
#define CYCLE 30.0f

static int ix_of(int n) { return n % G.nx; }
static int iz_of(int n) { return n / G.nx; }
static float node_x(int n) { return G.xs[ix_of(n)] + OX; }
static float node_z(int n) { return G.zs[iz_of(n)] + OZ; }

static int node_on(int n) { return !(G.off >> n & 1); }
static int blocked(int a, int b) {
    for (int i = 0; i < G.nblk; i++) if ((G.blk[i][0] == a && G.blk[i][1] == b) || (G.blk[i][0] == b && G.blk[i][1] == a)) return 1;
    return 0;
}
static int neighbours(int n, int out[4]) {
    int k = 0, ix = ix_of(n), iz = iz_of(n);
    if (!node_on(n)) return 0;
    if (ix > 0 && node_on(n - 1) && !blocked(n, n - 1)) out[k++] = n - 1;
    if (ix < G.nx - 1 && node_on(n + 1) && !blocked(n, n + 1)) out[k++] = n + 1;
    if (iz > 0 && node_on(n - G.nx) && !blocked(n, n - G.nx)) out[k++] = n - G.nx;
    if (iz < G.nz - 1 && node_on(n + G.nx) && !blocked(n, n + G.nx)) out[k++] = n + G.nx;
    return k;
}

// Travel a -> b: direction (dx, dz), lane offset to the right, and whether it runs along z.
static void edge_frame(int a, int b, float *dx, float *dz, float *off, int *axisZ) {
    if (ix_of(a) == ix_of(b)) { *axisZ = 1; *dx = 0; *dz = iz_of(b) > iz_of(a) ? 1.0f : -1.0f; *off = G.xh[ix_of(a)] * 0.5f; }
    else { *axisZ = 0; *dz = 0; *dx = ix_of(b) > ix_of(a) ? 1.0f : -1.0f; *off = G.zh[iz_of(a)] * 0.5f; }
}
// Half-width of the road that crosses our path at junction n, and of the road we're on.
static float cross_half(int n, int axisZ) { return axisZ ? G.zh[iz_of(n)] : G.xh[ix_of(n)]; }
static float own_half(int n, int axisZ) { return axisZ ? G.xh[ix_of(n)] : G.zh[iz_of(n)]; }
// Right of travel (dx, dz): a car facing +x has +z on its right.
static void right_of(float dx, float dz, float *rx, float *rz) { *rx = -dz; *rz = dx; }

// Signals alternate: traffic along z gets green first, then traffic along x. Offsets stagger junctions.
static int light(int node, int axisZ) {
    if (G.noSignals) return LIGHT_GREEN;
    float t = fmodf(timer + (float)((ix_of(node) * 4 + iz_of(node) * 7) % 30), CYCLE);
    // z: green 0-11, yellow 11-13; all red 13-15.5; x: green 15.5-25.5, yellow 25.5-27.5; all red to 30.
    if (axisZ) return t < 11 ? LIGHT_GREEN : t < 13 ? LIGHT_YELLOW : LIGHT_RED;
    return (t >= 15.5f && t < 25.5f) ? LIGHT_GREEN : (t >= 25.5f && t < 27.5f) ? LIGHT_YELLOW : LIGHT_RED;
}

// ----------------------------------------------------------------- drivers --

typedef struct { float x, z; short stopNode; signed char axisZ; } Wp;
typedef struct {
    int active, slot, prev, cur;                // heading from junction prev toward cur
    Wp wp[32]; int n;
    float lastX, lastZ;                         // the waypoint reached most recently (start of the current leg)
    float stuck, bad;
    int police, direct;                         // a patrol car; in a pursuit, driving straight at the player (in sight)
    float replan, pass;                         // pursuit: time to the next route check; time left pulling out to overtake
    int resp; float gx, gz;                     // an ambulance on a call: driving to (gx, gz) with its siren on
} Ai;
static int chase;                               // a pursuit is on
static float chaseX, chaseZ;                    // where the player is
static Ai ai[MAX_CARS];
static int forceType = -1;
#define RESP_ARRIVE 22.0f                       // an ambulance this close to its scene stops and waits there                      // spawn: build this vehicle instead of picking one
// Driving to a goal rather than wandering: a patrol car in a pursuit (the player) or an ambulance on a call.
static int seeking(const Ai *a) { return (chase && a->police) || a->resp; }
static float goal_x(const Ai *a) { return a->resp ? a->gx : chaseX; }
static float goal_z(const Ai *a) { return a->resp ? a->gz : chaseZ; }
static int aiBase = -1, aiCount, respawns;
static int why[4];                              // respawn reasons: stuck, off route, flipped, damaged
static unsigned rng = 12345u;
static float rnd(void) { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0f; }

static void push(Ai *a, float x, float z, int stopNode, int axisZ) {
    if (a->n >= 32) return;
    a->wp[a->n++] = (Wp){x, z, (short)stopNode, (signed char)axisZ};
}

// Lane from junction a to the stop line before b.
static void append_edge(Ai *a, int from, int to) {
    float dx, dz, off, rx, rz; int ax;
    edge_frame(from, to, &dx, &dz, &off, &ax);
    right_of(dx, dz, &rx, &rz);
    float back = cross_half(to, ax) + 1.5f;
    push(a, node_x(to) - dx * back + rx * off, node_z(to) - dz * back + rz * off, to, ax);
}

// Through junction b, from the stop line (the last waypoint) onto the lane toward c.
static void append_turn(Ai *a, int from, int b, int c) {
    float d1x, d1z, o1, d2x, d2z, o2, r2x, r2z; int ax1, ax2;
    edge_frame(from, b, &d1x, &d1z, &o1, &ax1);
    edge_frame(b, c, &d2x, &d2z, &o2, &ax2);
    right_of(d2x, d2z, &r2x, &r2z);
    float out = cross_half(b, ax2) + 1.5f;
    float ex = node_x(b) + d2x * out + r2x * o2, ez = node_z(b) + d2z * out + r2z * o2;
    Wp s = a->wp[a->n - 1];
    if (ax1 == ax2) { push(a, ex, ez, -1, 0); return; }        // straight on
    float qx = ax1 ? s.x : ex, qz = ax1 ? ez : s.z;            // where the two lane lines cross
    if (d1z * d2x - d1x * d2z < 0) {                           // right turn: swing wide, away from the kerb corner
        qx += (d1x - d2x) * 2.0f; qz += (d1z - d2z) * 2.0f;
    }
    for (int k = 1; k <= 5; k++) {
        float t = k / 5.0f, u = 1 - t;
        push(a, u * u * s.x + 2 * t * u * qx + t * t * ex, u * u * s.z + 2 * t * u * qz + t * t * ez, -1, 0);
    }
}

static void extend(Ai *a) {
    while (a->n < 20) {
        int nb[4], k = neighbours(a->cur, nb), opts[4], m = 0, lefts[4], nl = 0;
        float d1x, d1z, o, d2x, d2z; int ax;
        edge_frame(a->prev, a->cur, &d1x, &d1z, &o, &ax);
        for (int i = 0; i < k; i++) {
            if (nb[i] == a->prev) continue;
            edge_frame(a->cur, nb[i], &d2x, &d2z, &o, &ax);
            if (d1z * d2x - d1x * d2z > 0.5f) lefts[nl++] = nb[i];      // a left turn: only if nothing else goes
            else opts[m++] = nb[i];
        }
        if (!m) { memcpy(opts, lefts, sizeof lefts); m = nl; }
        int next = m ? opts[(int)(rnd() * m) % m] : a->prev;
        if (seeking(a)) {                       // in pursuit or on a call: whichever way gets closer, left turns and all
            float best = 1e30f;
            for (int i = 0; i < k; i++) {
                float ddx = node_x(nb[i]) - goal_x(a), ddz = node_z(nb[i]) - goal_z(a), d = ddx * ddx + ddz * ddz;
                if (nb[i] == a->prev) d += 60.0f * 60.0f;               // turning back only if it is much better
                if (d < best) { best = d; next = nb[i]; }
            }
        }
        append_turn(a, a->prev, a->cur, next);
        append_edge(a, a->cur, next);
        a->prev = a->cur; a->cur = next;
    }
}

static const V3 PAINT[] = {{0.96f, 0.74f, 0.08f}, {0.12f, 0.30f, 0.70f}, {0.80f, 0.80f, 0.82f}, {0.10f, 0.10f, 0.12f},
                           {0.60f, 0.08f, 0.08f}, {0.20f, 0.45f, 0.30f}, {0.55f, 0.56f, 0.60f}};

// Place an AI car on a random lane at least `minDist` from `avoid` and clear of other cars.
static void spawn(World *w, Ai *a, V3 avoid, float minDist) {
    int nNodes = G.nx * G.nz;
    for (int tries = 0; tries < 60; tries++) {
        int from = (int)(rnd() * nNodes) % nNodes, nb[4], k = neighbours(from, nb);
        if (!k) continue;
        int to = nb[(int)(rnd() * k) % k];
        float dx, dz, off, rx, rz; int ax;
        edge_frame(from, to, &dx, &dz, &off, &ax);
        right_of(dx, dz, &rx, &rz);
        float len = fabsf(node_x(to) - node_x(from)) + fabsf(node_z(to) - node_z(from));
        float s = cross_half(from, ax) + 4.0f + rnd() * fmaxf(1.0f, len - cross_half(from, ax) - cross_half(to, ax) - 14.0f);
        float x = node_x(from) + dx * s + rx * off, z = node_z(from) + dz * s + rz * off;
        if (tries < 50) {
            float ddx = x - avoid.x, ddz = z - avoid.z;
            if (ddx * ddx + ddz * ddz < minDist * minDist) continue;
        }
        int clear = 1;
        for (int i = 0; i < w->ncars && clear; i++) {
            if (i == a->slot || !w->cars[i].active) continue;
            float ox = w->cars[i].pos.x - x, oz = w->cars[i].pos.z - z;
            clear = ox * ox + oz * oz > 14.0f * 14.0f;
        }
        if (!clear && tries < 55) continue;
        // Mostly yellow cabs in New York; a mix elsewhere; one in six is a pickup.
        int type = rnd() < 0.16f ? VEH_PICKUP : VEH_HATCH;
        a->police = (int)(a - ai) % 6 == 0;             // every sixth driver is a patrol car
        if (a->police) type = VEH_POLICE;
        if (forceType >= 0) { type = forceType; a->police = 0; }
        a->resp = 0;
        V3 paint = (region_get(GREG)->def->cab_share > 0 && rnd() < region_get(GREG)->def->cab_share) ? PAINT[0] : PAINT[1 + (int)(rnd() * 6) % 6];
        float yaw = atan2f(-dz, dx);                    // car_build: forward = (cos yaw, 0, -sin yaw)
        car_build_vehicle(&w->cars[a->slot], type, v3(x, terrain_height(x, z) + vehicle_def(type)->spawnH, z), yaw, paint);
        a->prev = from; a->cur = to; a->n = 0;
        a->lastX = x; a->lastZ = z;
        append_edge(a, from, to);
        extend(a);
        a->stuck = a->bad = 0;
        a->direct = 0; a->replan = a->pass = 0;
        a->active = 1;
        return;
    }
    a->active = 0;
    w->cars[a->slot].active = 0;
}

void traffic_set_map(int map) { GREG = region_of_map(map); use_region(GREG); }
int traffic_region(void) { return GREG; }

void traffic_init(World *w, int count, V3 avoid) {
    int reg = region_at(avoid.x, avoid.z);
    if (reg < 0) {                              // between regions: the nearest one
        float best = 1e30f;
        for (int r = 0; r < NREGIONS; r++) { float d = fabsf(avoid.x - region_get(r)->ox); if (d < best) { best = d; reg = r; } }
    }
    GREG = reg; use_region(reg);
    memset(ai, 0, sizeof ai);
    chase = 0;
    aiBase = w->ncars; aiCount = 0; respawns = 0; memset(why, 0, sizeof why);
    for (int i = 0; i < count && w->ncars < MAX_CARS; i++) {
        Ai *a = &ai[aiCount++];
        a->slot = w->ncars++;
        spawn(w, a, avoid, 25.0f);
    }
}

void traffic_clear(World *w) {
    if (aiBase >= 0 && aiCount) {
        for (int i = 0; i < aiCount; i++) if (ai[i].active) w->cars[ai[i].slot].active = 0;
        if (w->ncars > aiBase) w->ncars = aiBase;
    }
    memset(ai, 0, sizeof ai);
    chase = 0;
    aiCount = 0; aiBase = -1;
}

void traffic_forget_slot(int slot) { for (int i = 0; i < aiCount; i++) if (ai[i].slot == slot) ai[i].active = 0; }
int traffic_respawns(void) { return respawns; }
void traffic_debug(int out[4]) { memcpy(out, why, sizeof why); }
int traffic_is_ai(int slot) { for (int i = 0; i < aiCount; i++) if (ai[i].active && ai[i].slot == slot) return 1; return 0; }

// Put a car that has left its route back on the grid: from the junction nearest it, out along a street.
static void rejoin(Ai *a, float px, float pz) {
    int best = -1, nb[4]; float bd = 1e30f;
    for (int n = 0; n < G.nx * G.nz; n++) {
        if (!neighbours(n, nb)) continue;
        float dx = node_x(n) - px, dz = node_z(n) - pz, d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = n; }
    }
    if (best < 0) return;
    int k = neighbours(best, nb), to = nb[(int)(rnd() * k) % k];
    if (seeking(a)) {
        float bt = 1e30f;
        for (int i = 0; i < k; i++) { float dx = node_x(nb[i]) - goal_x(a), dz = node_z(nb[i]) - goal_z(a), d = dx * dx + dz * dz; if (d < bt) { bt = d; to = nb[i]; } }
    }
    float dx, dz, off, rx, rz; int ax;
    edge_frame(best, to, &dx, &dz, &off, &ax);
    right_of(dx, dz, &rx, &rz);
    float out = cross_half(best, ax) + 1.5f, ex = node_x(best) + dx * out + rx * off, ez = node_z(best) + dz * out + rz * off;
    a->prev = best; a->cur = to; a->n = 0;
    if ((px - ex) * dx + (pz - ez) * dz < 0) push(a, ex, ez, -1, 0);   // the start of the lane, unless we're already along it
    append_edge(a, best, to);
    a->lastX = px; a->lastZ = pz;
    extend(a);
}

// Nothing solid between two points a metre off the ground?
static int in_sight(const World *w, float x0, float z0, float x1, float z1) {
    float dx = x1 - x0, dz = z1 - z0, len = sqrtf(dx * dx + dz * dz);
    int n = (int)(len / 2.5f) + 1;
    for (int i = 1; i < n; i++) {
        float x = x0 + dx * i / n, z = z0 + dz * i / n;
        if (world_point_solid(w, v3(x, terrain_height(x, z) + 1.0f, z))) return 0;
    }
    return 1;
}

static void drive(World *w, Ai *a, float dt, V3 player) {
    Car *c = &w->cars[a->slot];
    if (!c->active || c->exploded) { respawns++; spawn(w, a, player, 60.0f); return; }
    c->fuel = 1.0f;                                     // the AI never runs dry
    int hunting = seeking(a), pursuit = chase && a->police;
    float gx = goal_x(a), gz = goal_z(a);
    c->siren = hunting;
    if (hunting) {
        // Keep the route pointed at the goal: every second, drop what is planned beyond the next junction.
        a->replan -= dt;
        float ddx = gx - c->pos.x, ddz = gz - c->pos.z, dist = sqrtf(ddx * ddx + ddz * ddz);
        int see = dist < 55.0f && in_sight(w, c->pos.x, c->pos.z, gx, gz);
        if (see != a->direct) {
            a->direct = see;
            if (!see) rejoin(a, c->pos.x, c->pos.z);
        }
        if (!a->direct && a->replan <= 0) {
            a->replan = 1.0f;
            for (int k = 0; k < a->n; k++) if (a->wp[k].stopNode >= 0) { a->n = k + 1; break; }
            // prev/cur must again describe the leg that ends at that stop line
            if (a->n && a->wp[a->n - 1].stopNode >= 0 && a->wp[a->n - 1].stopNode != a->cur) {
                int node = a->wp[a->n - 1].stopNode, nb[4], k = neighbours(node, nb), from = -1; float bd = 1e30f;
                for (int i = 0; i < k; i++) {       // the neighbour we are coming from: the one behind the stop line
                    float ex = node_x(nb[i]) - a->wp[a->n - 1].x, ez = node_z(nb[i]) - a->wp[a->n - 1].z, d = ex * ex + ez * ez;
                    int alongZ = ix_of(nb[i]) == ix_of(node);
                    if (alongZ != a->wp[a->n - 1].axisZ) continue;
                    float sx = node_x(node) - node_x(nb[i]), sz = node_z(node) - node_z(nb[i]);
                    if ((a->wp[a->n - 1].x - node_x(nb[i])) * sx + (a->wp[a->n - 1].z - node_z(nb[i])) * sz < 0.5f * (sx * sx + sz * sz)) continue;
                    if (d < bd) { bd = d; from = nb[i]; }
                }
                if (from >= 0) { a->prev = from; a->cur = node; } else rejoin(a, c->pos.x, c->pos.z);
            }
        }
    } else if (a->direct) { a->direct = 0; rejoin(a, c->pos.x, c->pos.z); }
    float px = c->pos.x, pz = c->pos.z;
    float fl = sqrtf(c->fwd.x * c->fwd.x + c->fwd.z * c->fwd.z) + 1e-6f;
    float fx = c->fwd.x / fl, fz = c->fwd.z / fl, rx, rz;
    right_of(fx, fz, &rx, &rz);
    float v = vdot(c->vel, c->fwd);

    // Drop waypoints we've reached or passed, keep the path topped up.
    int drop = 0;
    while (a->n - drop > 1) {
        const Wp *q = &a->wp[drop];
        float dx = q->x - px, dz = q->z - pz, d = sqrtf(dx * dx + dz * dz), ahead = dx * fx + dz * fz;
        // A stop line stays until the light is green or we're actually past it, so its signal keeps applying.
        if (!hunting && q->stopNode >= 0 && ahead > -0.5f && light(q->stopNode, q->axisZ) != LIGHT_GREEN) break;
        if (d < 2.5f || (ahead < 0 && d < 8.0f)) drop++; else break;
    }
    if (drop) {
        a->lastX = a->wp[drop - 1].x; a->lastZ = a->wp[drop - 1].z;
        memmove(a->wp, a->wp + drop, (a->n - drop) * sizeof(Wp)); a->n -= drop;
    }
    extend(a);

    // Pure pursuit: aim at the first waypoint beyond the look-ahead distance.
    float L = 4.0f + 0.5f * fabsf(v);
    Wp t = a->wp[a->n - 1];
    for (int k = 0; k < a->n; k++) {
        float dx = a->wp[k].x - px, dz = a->wp[k].z - pz;
        if (dx * dx + dz * dz >= L * L) { t = a->wp[k]; break; }
    }
    const Car *pl = &w->cars[0];
    float pdist = 1e9f;
    if (hunting) {
        pdist = sqrtf((gx - px) * (gx - px) + (gz - pz) * (gz - pz));
        if (a->direct) { float lead = pursuit ? fminf(0.5f, pdist / 40.0f) : 0.0f; t.x = gx + pl->vel.x * lead; t.z = gz + pl->vel.z * lead; }
        else if (a->pass > 0) { t.x -= rx * 3.4f; t.z -= rz * 3.4f; a->pass -= dt; }     // pull out round whatever is in the way
    }
    float tx = t.x - px, tz = t.z - pz, tl = sqrtf(tx * tx + tz * tz) + 1e-6f;
    tx /= tl; tz /= tl;
    float ang = atan2f(fz * tx - fx * tz, fx * tx + fz * tz);         // positive = target to the left
    float lock = c->def->maxLock / (1.0f + fabsf(v) / 22.0f);
    float steer = fmaxf(-1.0f, fminf(1.0f, ang / lock * 1.1f));

    // Target speed: cruise, slow for the turn ahead, stop for signals, keep the gap.
    float target = hunting ? 23.0f : 11.0f;
    int waitingRed = 0;
    for (int k = 1; k < a->n && !a->direct; k++) {
        float dx = a->wp[k].x - px, dz = a->wp[k].z - pz, reach = hunting ? 30.0f : 22.0f;
        if (dx * dx + dz * dz > reach * reach) break;
        float sx = a->wp[k].x - a->wp[k - 1].x, sz = a->wp[k].z - a->wp[k - 1].z, sl = sqrtf(sx * sx + sz * sz) + 1e-6f;
        if ((sx * fx + sz * fz) / sl < 0.8f) { target = hunting ? 8.0f : 5.0f; break; }
    }
    if (a->direct) {                    // close in, then sit on the player's tail at the player's own speed
        float pv = pursuit ? sqrtf(pl->vel.x * pl->vel.x + pl->vel.z * pl->vel.z) : 0.0f;
        target = fmaxf(0.0f, fminf(33.0f, pv + (pdist - 8.0f) * 0.9f));
        if (fabsf(ang) > 0.9f) target = fminf(target, 7.0f);           // it is behind us: come round slowly
    }
    for (int k = 0; k < a->n && !hunting; k++) {
        if (a->wp[k].stopNode < 0) continue;
        float d = (a->wp[k].x - px) * fx + (a->wp[k].z - pz) * fz;
        if (d > 45.0f) break;
        int st = light(a->wp[k].stopNode, a->wp[k].axisZ);
        if (d > -0.5f && st != LIGHT_GREEN) {
            int canStop = d > v * v / (2.0f * 5.0f) + 1.0f;       // yellow: go if we can't stop comfortably
            if (st == LIGHT_RED || canStop) {
                target = fminf(target, d < 1.0f ? 0.0f : sqrtf(2.0f * 3.0f * (d - 1.0f)));
                waitingRed = d < 30.0f;
            }
        }
        break;
    }
    for (int j = 0; j < w->ncars; j++) {
        if (j == a->slot || !w->cars[j].active) continue;
        float ox = w->cars[j].pos.x - px, oz = w->cars[j].pos.z - pz;
        float along = ox * fx + oz * fz, lat = fabsf(ox * rx + oz * rz);
        // Two stopped cars blocking each other across a junction (not one queue): lower slot goes first.
        Car *o = &w->cars[j];
        float ol = sqrtf(o->fwd.x * o->fwd.x + o->fwd.z * o->fwd.z) + 1e-6f;
        int sameWay = (o->fwd.x * fx + o->fwd.z * fz) / ol > 0.8f;
        if (!sameWay && fabsf(v) < 0.5f && vlen(o->vel) < 0.5f && a->slot < j) continue;
        if (hunting) {
            if (j == 0 && pursuit) continue;                            // the one we are after
            if (along > 0 && along < 28.0f && lat < 2.4f && !a->direct) a->pass = 2.0f;
            if (along > 12.0f || a->pass > 0) continue;                 // only brake for what is right on the nose
        }
        if (along > 0 && along < 35.0f && lat < 2.4f) target = fminf(target, fmaxf(0.0f, along - 8.5f) * 0.6f);   // ~3 m bumper gap
    }

    if (a->resp && pdist < RESP_ARRIVE) { target = 0; a->stuck = 0; a->bad = 0; }   // on the scene: pull up and wait
    float err = target - v;
    Controls ctl = {fmaxf(0.0f, fminf(1.0f, err * 0.35f)), fmaxf(0.0f, fminf(1.0f, -err * 0.45f)), steer, 0};
    if (target < 0.3f && fabsf(v) < 0.6f) { ctl.throttle = 0; ctl.brake = 1; }
    c->ctl = ctl;

    // Wrecked, flipped, shoved off the route or stuck: respawn out of sight.
    // Sideways distance from the current leg (last reached waypoint -> next one).
    float sx = a->wp[0].x - a->lastX, sz = a->wp[0].z - a->lastZ, sl2 = sx * sx + sz * sz + 1e-6f;
    float u = fmaxf(0.0f, fminf(1.0f, ((px - a->lastX) * sx + (pz - a->lastZ) * sz) / sl2));
    float ex = a->lastX + sx * u - px, ez = a->lastZ + sz * u - pz;
    int off = ex * ex + ez * ez > 8.0f * 8.0f;
    if (hunting) off = !a->direct && ex * ex + ez * ez > 16.0f * 16.0f;    // a pursuit cuts corners and pulls out to pass
    if (c->up.y < 0.45f || c->damage > 45.0f || off) a->bad += dt; else a->bad = 0;
    // Stalled (not moving, and not first in line at a red): blocked, queued, or deadlocked.
    if (fabsf(v) < 0.4f && !waitingRed) a->stuck += dt; else a->stuck = fmaxf(0.0f, a->stuck - 2.0f * dt);
    if (hunting && pdist < 16.0f) a->stuck = 0;       // stopped beside the player: that is the job done
    if (hunting && a->stuck > 6.0f) a->stuck = 36.0f; // wedged somewhere mid-chase: another unit takes over
    if (a->bad > 4.0f || a->stuck > 35.0f) {          // longer than a light cycle, so queues don't count
        why[a->stuck > 35.0f ? 0 : off ? 1 : c->up.y < 0.45f ? 2 : 3]++;
        respawns++; spawn(w, a, player, 60.0f);
    }
}

void traffic_pursue(World *w, int on) {
    if (on == chase) return;
    chase = on;
    for (int i = 0; i < aiCount; i++) {
        Ai *a = &ai[i];
        if (!a->active || !a->police) continue;
        a->replan = 0; a->pass = 0;
        if (!on) { w->cars[a->slot].siren = 0; if (a->direct) { a->direct = 0; rejoin(a, w->cars[a->slot].pos.x, w->cars[a->slot].pos.z); } }
    }
}
int traffic_pursuing(void) { return chase; }
int traffic_is_police(int slot) { for (int i = 0; i < aiCount; i++) if (ai[i].active && ai[i].police && ai[i].slot == slot) return 1; return 0; }
float traffic_police_dist(const World *w, V3 p) {
    float best = 1e9f;
    for (int i = 0; i < aiCount; i++) {
        const Car *c = &w->cars[ai[i].slot];
        if (!ai[i].active || !ai[i].police || !c->active || c->exploded) continue;
        float d = vlen(vsub(c->pos, p));
        if (d < best) best = d;
    }
    return best;
}

// An ambulance on a call: the AI car furthest from the player is rebuilt out of sight as an ambulance
// and drives to `scene` with its siren on, ignoring the signals, until traffic_release.
int traffic_dispatch_ambulance(World *w, V3 scene, V3 player) {
    if (GREG < 0 || region_at(scene.x, scene.z) != GREG) return -1;
    Ai *best = NULL; float bd = -1;
    for (int i = 0; i < aiCount; i++) {
        Ai *a = &ai[i];
        if (!a->active || a->police || a->resp) continue;
        float d = vlen(vsub(w->cars[a->slot].pos, player));
        if (d > bd) { bd = d; best = a; }
    }
    if (!best) return -1;
    forceType = VEH_AMBULANCE;                       // a few blocks from the scene, and out of the player's sight
    for (int tries = 0; tries < 8; tries++) {
        spawn(w, best, scene, 80.0f);
        if (!best->active || vlen(vsub(w->cars[best->slot].pos, player)) > 45.0f) break;
    }
    forceType = -1;
    if (!best->active) return -1;
    best->resp = 1; best->gx = scene.x; best->gz = scene.z; best->replan = 0;
    return best->slot;
}
static Ai *ai_of(int slot) { for (int i = 0; i < aiCount; i++) if (ai[i].active && ai[i].slot == slot) return &ai[i]; return NULL; }
int traffic_responding(int slot) { const Ai *a = ai_of(slot); return a && a->resp; }
int traffic_on_scene(const World *w, int slot) {
    const Ai *a = ai_of(slot);
    if (!a || !a->resp) return 0;
    const Car *c = &w->cars[slot];
    float dx = c->pos.x - a->gx, dz = c->pos.z - a->gz;
    return dx * dx + dz * dz < RESP_ARRIVE * RESP_ARRIVE && vlen(c->vel) < 1.0f;
}
void traffic_release(World *w, int slot) {
    Ai *a = ai_of(slot);
    if (!a || !a->resp) return;
    a->resp = 0; w->cars[slot].siren = 0;
    if (a->direct) a->direct = 0;
    rejoin(a, w->cars[slot].pos.x, w->cars[slot].pos.z);
}

void traffic_update(World *w, float dt, V3 player) {
    timer += dt;
    chaseX = player.x; chaseZ = player.z;          // the player: in a car, or on foot
    for (int i = 0; i < aiCount; i++) if (ai[i].active) drive(w, &ai[i], dt, player);
}

// ----------------------------------------------------------------- signals --

// Signals stand in every region that has them, whichever region the traffic is driving in.
static int region_signals(void) {
    if (G.noSignals) return 0;
    int n = 0;
    for (int node = 0; node < G.nx * G.nz; node++) { int nb[4]; n += neighbours(node, nb); }
    return n;
}
int traffic_signal_count(void) {
    int n = 0;
    for (int r = 0; r < NREGIONS; r++) { use_region(r); n += region_signals(); }
    if (GREG >= 0) use_region(GREG);
    return n;
}

static void region_signal(int i, V3 *head, V3 *facing, V3 *pole, int *state);
void traffic_signal(int i, V3 *head, V3 *facing, V3 *pole, int *state) {
    *state = LIGHT_RED;
    for (int r = 0; r < NREGIONS; r++) {
        use_region(r);
        int k = region_signals();
        if (i < k) { region_signal(i, head, facing, pole, state); break; }
        i -= k;
    }
    if (GREG >= 0) use_region(GREG);
}
static void region_signal(int i, V3 *head, V3 *facing, V3 *pole, int *state) {
    for (int node = 0; node < G.nx * G.nz; node++) {
        int nb[4], k = neighbours(node, nb);
        if (i >= k) { i -= k; continue; }
        int from = nb[i];                                // approach from this neighbour
        float dx, dz, off, rx, rz; int ax;
        edge_frame(from, node, &dx, &dz, &off, &ax);
        right_of(dx, dz, &rx, &rz);
        float far = cross_half(node, ax) + 1.0f, side = own_half(node, ax) + 0.9f;
        float hx = node_x(node) + dx * far + rx * off, hz = node_z(node) + dz * far + rz * off;
        float qx = node_x(node) + dx * far + rx * side, qz = node_z(node) + dz * far + rz * side;
        *head = v3(hx, terrain_height(hx, hz) + 5.4f, hz);
        *pole = v3(qx, terrain_height(qx, qz), qz);
        *facing = v3(-dx, 0, -dz);
        *state = light(node, ax);
        return;
    }
    *state = LIGHT_RED;
}
