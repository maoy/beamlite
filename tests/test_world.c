// Headless checks on the world as the player meets it: everything put into it rests where it was put,
// unharmed; no land by the shore lies below the sea; and the street poles stop a slow car and give way to a fast one.
#include "../src/sim/physics.h"
#include "../src/sim/traffic.h"
#include "../src/maps/spawn.h"
#include "../src/maps/stations.h"
#include "check.h"
#include <stdlib.h>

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
    // Each place the flyable aircraft can be brought to: it stands there, clear of everything, and takes off from there on R.
    for (int s = 0; s < NAIRSPOTS; s++) {
        world_init(&W); W.ncars = 0;
        const AirSpot *S = &AIRSPOTS[s];
        int id = S->kind == AC_HELI ? W.heli : W.flyable;
        V3 p = airspot_pos(s);
        CHECK(id >= 0 && region_at(p.x, p.z) == S->reg, "%s: no aircraft, or not in its region", S->name);
        if (id < 0) continue;
        world_move_aircraft(&W, id, p.x, p.z, S->tdx, S->tdz);
        Airframe *A = &W.air[id];
        V3 n0 = A->c.n[0].p;
        CHECK(fabsf(A->pos.x - p.x) < 40 && fabsf(A->pos.z - p.z) < 40 && A->fuel == 1.0f, "%s: not brought there with full tanks", S->name);
        A->asleep = 0;
        for (int k = 0; k < (int)(1.5f * SIM_HZ); k++) world_substep(&W, H);
        airframe_update_frame(A);
        CHECK(A->nbroken == 0 && !A->c.exploded && vlen(vsub(A->c.n[0].p, n0)) < 0.5f, "%s: does not stand (%d beams broken, moved %.2f m)", S->name, A->nbroken, vlen(vsub(A->c.n[0].p, n0)));
        for (int b = 0; b < W.nbld; b++) {
            const Building *B = &W.bld[b];
            CHECK(A->c.bmax.x < B->mn.x || A->c.bmin.x > B->mx.x || A->c.bmax.z < B->mn.z || A->c.bmin.z > B->mx.z, "%s: overlaps building %d", S->name, b);
        }
        for (int j = 0; j < W.nplanes; j++) {
            if (j == id) continue;
            const Airframe *O = &W.air[j];
            CHECK(A->c.bmax.x < O->c.bmin.x || A->c.bmin.x > O->c.bmax.x || A->c.bmax.z < O->c.bmin.z || A->c.bmin.z > O->c.bmax.z, "%s: overlaps aircraft %d", S->name, j);
        }
        world_respawn_plane(&W); world_respawn_heli(&W);
        CHECK(fabsf(A->pos.x - p.x) < 40 && fabsf(A->pos.z - p.z) < 40, "%s: R does not put it back there", S->name);
        if (S->kind == AC_AIRLINER) {                // the runway ahead is clear for a take-off run (1 km or to the end)
            int clear = 1;
            for (float d = 10; d < 1000 && clear; d += 4) {
                float x = p.x - S->tdx * d, z = p.z - S->tdz * d;
                if (region_at(x, z) != S->reg || road_at(x, z) != 4) break;
                for (float off = -18; off <= 18; off += 6) clear &= !world_point_solid(&W, v3(x + S->tdz * off, terrain_height(x, z) + 3.0f, z - S->tdx * off));
            }
            CHECK(clear, "%s: something on the runway ahead", S->name);
        }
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

// Hospitals: an ambulance stopped in each drop-off bay settles there; and in New York traffic, an
// ambulance sent to a scene a few blocks away gets there.
static void hospitals(void) {
    for (int h = 0; h < NHOSPITALS; h++) {
        world_init(&W); world_add_street_poles(&W);
        W.ncars = 1;
        V3 p = hospital_pos(h);
        const VehicleDef *D = vehicle_def(VEH_AMBULANCE);
        CHECK(!world_point_solid(&W, v3(p.x, terrain_height(p.x, p.z) + 1.0f, p.z)), "%s's bay is inside something", HOSPITALS[h].name);
        car_build_vehicle(&W.cars[0], VEH_AMBULANCE, v3(p.x, terrain_height(p.x, p.z) + D->spawnH, p.z), -HOSPITALS[h].hdg * 3.14159265f / 180.0f, D->paint);
        W.cars[0].ctl = (Controls){0, 1, 0, 1};
        step(2.5f);
        check_settled(0, HOSPITALS[h].name);
    }
    world_init(&W); world_add_street_poles(&W);
    hospital_helipads_forget();
    for (int h = 0; h < NHOSPITALS; h++) {
        V3 pad = hospital_helipad(&W, h), bay = hospital_pos(h);
        float d = sqrtf((pad.x - bay.x) * (pad.x - bay.x) + (pad.z - bay.z) * (pad.z - bay.z));
        printf("%s helipad %.0f m from the bay, on %s\n", HOSPITALS[h].name, d, road_at(pad.x, pad.z) ? "a road" : "open ground");
        CHECK(d >= 19.0f && d <= 81.0f && landing_clear(&W, pad, 8.0f), "%s has no clear helipad", HOSPITALS[h].name);
    }
    W.ncars = 1;
    world_place_car(&W.cars[0], VEH_PICKUP, 2, v3(0.5f, 0.5f, 0.5f));      // Times Square
    W.cars[0].ctl = (Controls){0, 1, 0, 1};
    traffic_init(&W, 10, W.cars[0].pos);
    V3 scene = hospital_pos(1);
    int slot = traffic_dispatch_ambulance(&W, scene, W.cars[0].pos);
    CHECK(slot > 0 && W.cars[slot].type == VEH_AMBULANCE && W.cars[slot].siren == 0, "no ambulance sent (slot %d)", slot);
    float start = slot > 0 ? vlen(vsub(W.cars[slot].pos, scene)) : 0, t = 0;
    for (; t < 120.0f && slot > 0 && !traffic_on_scene(&W, slot); t += 1 / 30.0f) {
        traffic_update(&W, 1 / 30.0f, W.cars[0].pos); step(1 / 30.0f);
        if (getenv("DBGAMB") && fmodf(t, 5.0f) < 1 / 30.0f) printf("  t %.0f: %.0f m to go, responding %d, type %d, speed %.1f\n", t, vlen(vsub(W.cars[slot].pos, scene)), traffic_responding(slot), W.cars[slot].type, vlen(W.cars[slot].vel));
    }
    printf("ambulance sent from %.0f m away: on the scene after %.0f s, siren %d, damage %.0f%%\n", start, t, slot > 0 ? W.cars[slot].siren : -1, slot > 0 ? W.cars[slot].damage : 0);
    CHECK(slot > 0 && traffic_on_scene(&W, slot) && W.cars[slot].siren, "the ambulance should reach the scene with its siren on");
    if (slot > 0) {
        traffic_release(&W, slot);
        for (int f = 0; f < 60; f++) { traffic_update(&W, 1 / 30.0f, W.cars[0].pos); step(1 / 30.0f); }
        CHECK(!traffic_responding(slot) && !W.cars[slot].siren, "released, it should go back to traffic");
    }
    traffic_clear(&W);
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

// Every filling station: a level, paved forecourt off the highway, solid pumps, a pump you can pull
// up to in each lane, nothing else standing in the lanes, and a car parked at a pump comes to rest there.
static void stations(void) {
    world_init(&W);
    for (int i = 0; i < NSTATIONS; i++) {
        float cx = STATION_X[i], lo = 1e9f, hi = -1e9f;
        int paved = 1;
        for (float x = cx - ST_HALF + 1; x < cx + ST_HALF; x += 2)
            for (float z = ST_Z0 + 1; z < ST_Z1; z += 2) {
                float g = terrain_height(x, z);
                lo = fminf(lo, g); hi = fmaxf(hi, g);
                paved &= road_at(x, z) == 5;
            }
        CHECK(hi - lo < 0.6f, "station %d at x %.0f: forecourt not level (%.2f m)", i, cx, hi - lo);
        CHECK(paved, "station %d at x %.0f: forecourt not paved", i, cx);
        CHECK(sea_dist(cx, ST_ISLAND_Z) < -20.0f, "station %d at x %.0f: by the sea", i, cx);
        float g = terrain_height(cx, ST_ISLAND_Z);
        for (int s = -1; s <= 1; s += 2) {
            float ix = cx + s * ST_ISLAND_DX;
            CHECK(world_point_solid(&W, v3(ix + 1.6f, g + 1.0f, ST_ISLAND_Z)), "station %d: pump not solid", i);
            for (int lane = -1; lane <= 1; lane += 2) {
                float lz = ST_ISLAND_Z + lane * 3.5f;
                CHECK(station_pump_near(ix, lz) == i, "station %d: no pump beside lane at x %.0f z %.0f", i, ix, lz);
                for (float x = ix - 12; x <= ix + 12; x += 1.0f)
                    for (float dz = -1.0f; dz <= 1.0f; dz += 1.0f)
                        CHECK(!world_point_solid(&W, v3(x, terrain_height(x, lz + dz) + 1.0f, lz + dz)), "station %d: something in the lane at x %.1f z %.1f", i, x, lz + dz);
            }
        }
        CHECK(station_pump_near(cx, -3.5f) < 0 && station_pump_near(cx + 40, ST_ISLAND_Z) < 0, "station %d: pump reach too wide", i);
        // A hatchback drops in beside a pump and settles there.
        W.ncars = 1;
        const VehicleDef *hd = vehicle_def(VEH_HATCH);
        float px = cx - ST_ISLAND_DX, pz = ST_ISLAND_Z + 3.5f;
        car_build_vehicle(&W.cars[0], VEH_HATCH, v3(px, terrain_height(px, pz) + hd->spawnH, pz), 0, v3(1, 0, 0));
        step(3.0f);
        char where[48]; snprintf(where, sizeof where, "station %d, beside a pump", i);
        check_settled(0, where);
        CHECK(station_pump_near(W.cars[0].pos.x, W.cars[0].pos.z) == i, "station %d: a car at the pump is not in reach of it", i);
        world_init(&W);
    }
    printf("stations: %d checked\n", NSTATIONS);
}

int main(void) {
    stations();
    poles();
    sea_level();
    spawns();
    traffic_spawns();
    hospitals();
    return check_summary("world");
}
