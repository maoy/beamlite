// Headless checks on the world as the player meets it: everything put into it rests where it was put,
// unharmed; no land by the shore lies below the sea; and the street poles stop a slow car and give way to a fast one.
#include "../src/sim/physics.h"
#include "../src/sim/traffic.h"
#include "../src/maps/spawn.h"
#include "check.h"

static World W;
static const float H = 1.0f / SIM_HZ;

static const char *spot(int c) {
    static char s[80];
    snprintf(s, sizeof s, "parked car %d at x %.0f z %.0f", c, W.cars[c].pos.x, W.cars[c].pos.z);
    return s;
}
static void step(float secs) {
    for (int i = 0; i < (int)(secs * SIM_HZ); i++) world_substep(&W, H);
    for (int c = 0; c < W.ncars; c++) { car_update_frame(&W.cars[c]); car_update_damage(&W.cars[c]); }
}
// A vehicle that was just put down must be on the ground, the right way up, still and unhurt.
static void check_settled(int c, const char *where) {
    const Car *C = &W.cars[c];
    float low = 1e9f, deepest = 1e9f;
    for (int i = 0; i < C->nn; i++) {
        float h = C->n[i].p.y - terrain_height(C->n[i].p.x, C->n[i].p.z);
        deepest = fminf(deepest, h);
        if (i < C->nBody) low = fminf(low, h);
    }
    CHECK(C->damage < 1.0f && !C->exploded, "%s (%s): damaged %.1f%% by being put there", where, C->def->name, C->damage);
    CHECK(C->up.y > 0.9f && vlen(C->vel) < 1.0f, "%s (%s): not at rest (up %.2f, %.1f m/s)", where, C->def->name, C->up.y, vlen(C->vel));
    CHECK(deepest > -0.15f && low < 1.2f, "%s (%s): sunk or floating (lowest node %.2f m, body %.2f m up)", where, C->def->name, deepest, low);
}

static void spawns(void) {
    // Every vehicle at every place the player can start or teleport to.
    for (int d = 0; d < NDESTS; d++)
        for (int type = 0; type < VEH_COUNT; type++) {
            world_init(&W); W.ncars = 1;
            world_place_car(&W.cars[0], type, d, v3(0.5f, 0.5f, 0.5f));
            V3 at = W.cars[0].pos;
            CHECK(!world_point_solid(&W, vadd(dest_pos(d), v3(0, terrain_height(dest_pos(d).x, dest_pos(d).z) + 1.0f, 0))), "%s is inside something", DESTS[d].name);
            W.cars[0].ctl = (Controls){0, 1, 0, 1};
            step(2.5f);
            check_settled(0, DESTS[d].name);
            CHECK(fabsf(W.cars[0].pos.x - at.x) + fabsf(W.cars[0].pos.z - at.z) < 1.5f, "%s (%s): moved from where it was put", DESTS[d].name, W.cars[0].def->name);
        }
    // The parked cars, all together, as the game loads them.
    world_init(&W);
    world_add_street_poles(&W);
    W.ncars = 1;
    world_place_car(&W.cars[0], VEH_PICKUP, 0, v3(0.5f, 0.5f, 0.5f));
    world_park_cars(&W);
    int parked = W.ncars - 1;
    CHECK(parked >= 11, "only %d parked cars", parked);
    for (int c = 0; c < W.ncars; c++) W.cars[c].ctl = (Controls){0, 0.6f, 0, 1};
    step(3.0f);
    for (int c = 0; c < W.ncars; c++) check_settled(c, spot(c));
    // And the aircraft: woken, they stay on their gear without breaking.
    world_init(&W); W.ncars = 0;
    for (int i = 0; i < W.nplanes; i++) {
        Airframe *A = &W.air[i];
        V3 n0 = A->c.n[0].p;
        A->asleep = 0;
        for (int k = 0; k < (int)(1.5f * SIM_HZ); k++) world_substep(&W, H);
        airframe_update_frame(A);
        CHECK(A->nbroken == 0 && !A->c.exploded && vlen(vsub(A->c.n[0].p, n0)) < 0.5f, "aircraft %d does not stand: %d beams broken, moved %.2f m", i, A->nbroken, vlen(vsub(A->c.n[0].p, n0)));
    }
}

// Traffic dealt around any destination must arrive unhurt too.
static void traffic_spawns(void) {
    for (int d = 0; d < NDESTS; d++) {
        if (DESTS[d].reg < 0) continue;
        world_init(&W); world_add_street_poles(&W);
        W.ncars = 1;
        world_place_car(&W.cars[0], VEH_PICKUP, d, v3(0.5f, 0.5f, 0.5f));
        W.cars[0].ctl = (Controls){0, 1, 0, 1};
        traffic_init(&W, 8, W.cars[0].pos);
        for (int f = 0; f < 90; f++) { traffic_update(&W, 1 / 30.0f, W.cars[0].pos); step(1 / 30.0f); }
        for (int c = 1; c < W.ncars; c++) CHECK(W.cars[c].damage < 5.0f && !W.cars[c].exploded, "traffic around %s: car %d is %.1f%% damaged after 3 s", DESTS[d].name, c, W.cars[c].damage);
        traffic_clear(&W);
    }
}

static void sea_level(void) {
    world_init(&W);
    long wet = 0; float wx = 0, wz = 0, lowest = 1e9f;
    for (float z = -6000; z < 1500; z += 20)
        for (float x = -8000; x < 8000; x += 20) {
            float sd = sea_dist(x, z);
            if (sd > -1.0f || sd < -200.0f) continue;    // water is only drawn and felt near the shore
            float h = terrain_height(x, z);
            if (h < AP_SEA_Y + 0.3f) { wet++; if (h < lowest) { lowest = h; wx = x; wz = z; } }
        }
    CHECK(wet == 0, "%ld spots of land near the shore lie below the sea, lowest %.2f m at x %.0f z %.0f", wet, lowest, wx, wz);
    // ... and the sea is where it should be: deep well out, and the runways' piers dry.
    CHECK(terrain_height(0, 1500) < AP_SEA_Y - 2.0f, "no sea to the north");
    const Region *L = region_get(REG_LGA);
    CHECK(sea_dist(L->ox + 615, 900) < 0 && sea_dist(L->ox + 750, 900) > 0, "LaGuardia's pier should stand in the water");
}

// Drive at a pole from 7 m away; returns whether it went over.
static int drive_at(int type, float kmh, float x, float z, int tree) {
    const VehicleDef *D = vehicle_def(type);
    float sx = x - 7.0f - (type == VEH_SEMI ? 2.0f : 0.0f);
    W.ncars = 1;
    car_build_vehicle(&W.cars[0], type, v3(sx, terrain_height(sx, z) + D->spawnH, z), 0, v3(0.5f, 0.5f, 0.5f));
    for (int i = 0; i < W.cars[0].nn; i++) W.cars[0].n[i].v = v3(kmh / 3.6f, 0, 0);
    car_update_frame(&W.cars[0]);
    step(2.0f);
    return W.tree[tree].broken;
}

static void poles(void) {
    world_init(&W);
    world_add_street_poles(&W);
    int lamps[NREGIONS] = {0}, signals = 0;
    for (int i = 0; i < W.npole; i++) {
        const PoleSpot *P = &W.pole[i];
        CHECK(P->tree >= 0 && W.tree[P->tree].kind == TREE_POLE && W.tree[P->tree].breakImp > 0, "pole %d is not solid", i);
        if (P->signal >= 0) { signals++; continue; }
        int r = region_at(P->x, P->z);
        CHECK(r >= 0 && road_at(P->x, P->z) == 0, "lamp %d stands on the road or nowhere, x %.0f z %.0f", i, P->x, P->z);
        if (r >= 0) lamps[r]++;
    }
    CHECK(lamps[REG_TOWN] >= 30 && lamps[REG_NEWYORK] >= 300 && lamps[REG_AIRPORT] >= 10 && lamps[REG_LGA] >= 40, "lamps by region: town %d, New York %d, airport %d, LaGuardia %d",
          lamps[REG_TOWN], lamps[REG_NEWYORK], lamps[REG_AIRPORT], lamps[REG_LGA]);
    CHECK(signals >= 20, "only %d traffic signals", signals);
    // One pole by itself on flat ground: what stops against it and what shears it off.
    const struct { int type; float kmh; int falls; } HIT[] = {{VEH_PICKUP, 12, 0}, {VEH_HATCH, 40, 0}, {VEH_PICKUP, 80, 1}, {VEH_SEMI, 60, 1}};
    for (int k = 0; k < 4; k++) {
        world_init(&W);
        int t = world_add_tree(&W, 0, -60, 6.6f, TREE_POLE);
        world_build_grid(&W);
        int fell = drive_at(HIT[k].type, HIT[k].kmh, 0, -60, t);
        const Car *C = &W.cars[0];
        CHECK(fell == HIT[k].falls, "%s at %.0f km/h: the pole should %s", C->def->name, HIT[k].kmh, HIT[k].falls ? "go down" : "stay up");
        CHECK(HIT[k].falls ? C->pos.x > 2.0f : C->pos.x < 0.0f, "%s at %.0f km/h: should %s the pole, is at x %.1f", C->def->name, HIT[k].kmh, HIT[k].falls ? "drive through" : "stop at", C->pos.x);
    }
    // And real ones as placed: the first lamp and the first signal that can be run at from the west.
    for (int sig = 0; sig < 2; sig++) {
        world_init(&W); world_add_street_poles(&W);
        int found = -1;
        for (int i = 0; i < W.npole && found < 0; i++) {
            const PoleSpot *P = &W.pole[i];
            if ((P->signal >= 0) != sig) continue;
            int clear = 1;
            for (float d = 0.6f; d <= 10.0f && clear; d += 0.5f)
                for (float side = -1.2f; side <= 1.2f && clear; side += 0.6f)
                    clear = !world_point_solid(&W, v3(P->x - d, terrain_height(P->x - d, P->z + side) + 1.0f, P->z + side));
            if (clear) found = i;
        }
        CHECK(found >= 0, "no %s with a clear run-up", sig ? "signal" : "lamp");
        if (found >= 0) CHECK(drive_at(VEH_PICKUP, 80, W.pole[found].x, W.pole[found].z, W.pole[found].tree), "an 80 km/h pickup should fell the %s at x %.0f z %.0f", sig ? "signal" : "lamp", W.pole[found].x, W.pole[found].z);
    }
}

int main(void) {
    poles();
    sea_level();
    spawns();
    traffic_spawns();
    return check_summary("world");
}
