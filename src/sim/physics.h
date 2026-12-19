// BeamLite — soft-body (node/beam) vehicle physics. Pure C, no dependencies. The public interface.
#pragma once
#include "sim/world.h"
#include "maps/layout.h"

float terrain_height(float x, float z);
float sea_dist(float x, float z);       // metres out to sea from the shore (negative on land)
void world_respawn_plane(World *w);     // put the flyable airliner back on the runway threshold
void world_respawn_heli(World *w);
// Bring aircraft i (the flyable airliner or the helicopter) to x, z, tail toward tdx, tdz: rebuilt there,
// settled, full tanks. Its respawn point moves with it.
void world_move_aircraft(World *w, int i, float x, float z, float tdx, float tdz);      // put the helicopter back on its pad, rotor stopped
V3 terrain_normal(float x, float z);
float building_mound(const World *w, int b, float x, float z);   // full height of building b's rubble pile above the ground at (x, z)
// Stand every knocked-down building back up and clear the rubble. Vehicles caught inside a footprint
// are moved out to the nearest side. Returns how many buildings came back.
int world_reset_buildings(World *w);    // (filling stations too) how many were down
// Filling stations (sim/blast.c): smashed parts and blow-ups, decided each substep; a station set off.
void world_update_stations(World *w, float h);
void station_blow(World *w, int st, V3 at, int byPlayer);
#define BLAST_R 22.0f                   // a station's blast reaches this far
#define BLAST_DV 24.0f                  // its kick, in m/s, right at the centre; it falls off as (1 - d/R)^2
int world_reset_stations(World *w);
V3 duck_pos(const World *w, const Duck *d, float time);   // where to draw it now (rides a collapsing roof down, bobs afloat)
// The unfound duck within reach of the player's vehicle (any node within DUCK_REACH m), else -1.
// The player then presses Y to collect it.
#define DUCK_REACH 3.0f
int duck_near(const World *w, const Car *c);

// 0 none, 1 highway, 2 street/avenue, 3 pedestrian plaza, 4 runway/taxiway/car park asphalt, 5 apron concrete
int road_at(float x, float z);
int dirt_at(float x, float z);          // on the dirt washboard section
int in_midtown(float x, float z);       // in New York's paved core (kerb to kerb)
// Road rectangles (x0, x1, z0, z1) nearest (x, z), highways first.
int road_rects(float (*out)[4], int max, int *nHighway, float x, float z);

void world_init(World *w);              // the whole world
int world_add_tree(World *w, float x, float z, float h, int kind);
void world_add_street_poles(World *w);   // stand every region's lamps and the traffic signals in the world, solid
void world_build_grid(World *w);        // call after adding obstacles by hand
int world_point_solid(const World *w, V3 p);
void world_substep(World *w, float h);
// A car-local point (as in the vehicle definition) in the world, following the moving body frame.
static inline V3 car_local_to_world(const Car *c, V3 l) {
    V3 d = vsub(l, c->comLocal);
    return vadd(c->pos, vadd(vadd(vscale(c->fwd, d.x), vscale(c->up, d.y)), vscale(c->right, d.z)));
}

const VehicleDef *vehicle_def(int type);
void car_build_vehicle(Car *c, int type, V3 pos, float yaw, V3 color);
void car_build(Car *c, V3 pos, float yaw, V3 color);       // the pickup
void car_update_frame(Car *c);
void car_update_damage(Car *c);
float car_engine_health(const Car *c);  // 1 = full power .. 0 = engine dead, from the car's damage
float car_fuel_power(const Car *c);     // 1 with fuel in the tank, falling to 0 as the last of it splutters out
void car_pop_tailgate(Car *c);
