// Loading the world, parked cars, road data for the renderer, and teleporting.
#include "game/world_flow.h"
#include "gfx/props.h"
#include "gfx/city.h"
#include "gfx/skids.h"
#include "game/state.h"
#include "gfx/shards.h"
#include "gfx/precip.h"
#include "gfx/spray.h"
#include "gfx/crash_fx.h"
#include "gfx/destruction_fx.h"
#include "ui/hud.h"
#include "game/destinations.h"
#include "game/police.h"
#include "game/dev_hooks.h"

int ducksOn;                 // "Find the ducks!" on the map menu: off unless the player ticks it
// Road rectangles for the wet-road reflections: the nearest few to where the player is.
void set_road_rects(V3 p) {
    float rr[32][4]; int nh;
    int n = road_rects(rr, 32, &nh, p.x, p.z);
    post_set_roads((const float (*)[4])rr, n, nh);
}
// Cars parked about the world: by the town's side streets, cabs on 7th Avenue and at both airports'
// kerbs, and a Port Authority police SUV at LaGuardia.
static void park_cars(World *w) {
    struct { int reg, type; float x, z, yaw; V3 col; } P[] = {
        {REG_TOWN, VEH_HATCH, -5.8f, 26, PI / 2, PALETTE[1]}, {REG_TOWN, VEH_PICKUP, 5.8f, 30, -PI / 2, PALETTE[2]},
        {REG_NEWYORK, VEH_HATCH, -6.8f, 24, -PI / 2, TAXI}, {REG_NEWYORK, VEH_HATCH, 6.8f, 58, PI / 2, TAXI}, {REG_NEWYORK, VEH_PICKUP, -6.8f, 114, -PI / 2, PALETTE[1]},
        {REG_AIRPORT, VEH_HATCH, -20, 47, 0, TAXI}, {REG_AIRPORT, VEH_HATCH, -12, 47, 0, TAXI}, {REG_AIRPORT, VEH_PICKUP, 60, 47, 0, PALETTE[2]},
        {REG_LGA, VEH_HATCH, -60, 171.5f, 0, TAXI}, {REG_LGA, VEH_HATCH, -48, 171.5f, 0, TAXI}, {REG_LGA, VEH_POLICE, 120, 171.5f, 0, vehicle_def(VEH_POLICE)->paint},
    };
    w->ncars = 1;
    for (int i = 0; i < (int)(sizeof P / sizeof P[0]) && w->ncars < MAX_CARS; i++) {
        float x = P[i].x + region_get(P[i].reg)->ox, z = P[i].z + region_get(P[i].reg)->oz;
        Car *c = &w->cars[w->ncars++];
        car_build_vehicle(c, P[i].type, v3(x, terrain_height(x, z) + vehicle_def(P[i].type)->spawnH, z), P[i].yaw, P[i].col);
        c->ctl = (Controls){0, 0.6f, 0, 1};
    }
}
// Build the world (once), and put the player at the start.
void load_world(World *w, int *nextSlot) {
    destruction_reset();
    traffic_clear(w);
    law_reset(w);
    world_init(w, 0);
    place_poles(w);
    build_world_meshes(w);
    const Region *ny = region_get(REG_NEWYORK);
    post_set_broadway(TS_X + ny->ox - BW_DX * (TS_Z + ny->oz), BW_DX, BW_HALF * sqrtf(1 + BW_DX * BW_DX), 0, CITY_Z0 + ny->oz, CITY_Z1 + ny->oz);
    for (int i = 0; i < MAX_CARS; i++) skids_forget(i);
    skidCount = skidHead = 0; shardCount = 0; dropsInit = 0;
    for (int i = 0; i < MAX_SPRAY; i++) spray[i].life = 0;
    fx_clear();
    spawn_player(w);
    park_cars(w);
    set_road_rects(w->cars[0].pos);
    for (int i = 0; i < w->nduck; i++) w->duck[i].found = player.duckFound[i];   // ducks stay found for the session
    if (!ducksOn && !hooks.prof) w->nduck = 0;               // no duck hunt unless it was ticked on the menu
    if (player.trafficOn) traffic_init(w, TRAFFIC_CARS, w->cars[0].pos);
    *nextSlot = w->ncars;
}
// Move the player to destination d: a fresh car there, the traffic redealt around it, any chase over.
void teleport(World *w, int d, int *nextSlot) {
    startDest = d;
    spawn_player(w);
    law_reset(w);
    if (player.trafficOn) { traffic_clear(w); traffic_init(w, TRAFFIC_CARS, w->cars[0].pos); }
    *nextSlot = w->ncars;
    set_road_rects(w->cars[0].pos);
    hud_toast(DESTS[d].name);
}
