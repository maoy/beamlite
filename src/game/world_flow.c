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
#include "game/rescue.h"
#include "game/dev_hooks.h"
#include "regions/region_info.h"

int ducksOn;                 // "Find the ducks!" on the map menu: off unless the player ticks it
// Road rectangles for the wet-road reflections: the nearest few to where the player is.
void set_road_rects(V3 p) {
    float rr[32][4]; int nh;
    int n = road_rects(rr, 32, &nh, p.x, p.z);
    post_set_roads((const float (*)[4])rr, n, nh);
}
// Build the world (once), and put the player at the start.
void load_world(World *w, int *nextSlot) {
    destruction_reset();
    rescue_reset();
    traffic_clear(w);
    law_reset(w);
    world_init(w);
    place_poles(w);
    build_world_meshes(w);
    const Region *ny = region_get(REG_NEWYORK);
    post_set_broadway(TS_X + ny->ox - BW_DX * (TS_Z + ny->oz), BW_DX, BW_HALF * sqrtf(1 + BW_DX * BW_DX), 0, CITY_Z0 + ny->oz, CITY_Z1 + ny->oz);
    for (int i = 0; i < MAX_CARS; i++) skids_forget(i);
    skidCount = skidHead = 0; shardCount = 0; dropsInit = 0;
    for (int i = 0; i < MAX_SPRAY; i++) spray[i].life = 0;
    fx_clear();
    spawn_player(w);
    world_park_cars(w);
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
    rescue_reset();
    if (player.trafficOn) { traffic_clear(w); traffic_init(w, TRAFFIC_CARS, w->cars[0].pos); }
    *nextSlot = w->ncars;
    set_road_rects(w->cars[0].pos);
    hud_toast(DESTS[d].name);
}
// Teleport menu entry i: a destination for the car, or one of the AIRSPOTS. There the flyable aircraft
// is brought to the spot (and will reset there), your car is left at the nearest destination, and you
// are put in the aircraft. Returns 1 for the airliner, 2 for the helicopter, 0 for a car destination.
int teleport_any(World *w, int i, int *nextSlot) {
    if (i < NDESTS) { teleport(w, i, nextSlot); return 0; }
    const AirSpot *S = &AIRSPOTS[i - NDESTS];
    int id = S->kind == AC_HELI ? w->heli : w->flyable;
    if (id < 0) { teleport(w, S->car, nextSlot); return 0; }
    teleport(w, S->car, nextSlot);
    V3 p = airspot_pos(i - NDESTS);
    w->air[id].pilot = 0;
    world_move_aircraft(w, id, p.x, p.z, S->tdx, S->tdz);
    hud_toast(S->name);
    return S->kind == AC_HELI ? 2 : 1;
}
