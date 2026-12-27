// Where vehicles are put: the places you can start or teleport to, the cars parked about the world,
// and the colours they come in. Part of the simulation so the tests can check them.
#pragma once
#include "sim/common.h"

extern const V3 PALETTE[8], TAXI;

// Places to start and to teleport to: a region (or -1 for the world), a spot in its frame, a heading
// (degrees: 0 east, 90 north), in the right-hand lane wherever there is one.
typedef struct { const char *name; int reg; float x, z, hdg; } Dest;
#define NDESTS 11
extern const Dest DESTS[NDESTS];
V3 dest_pos(int d);

// Hospital drop-offs for the ambulance: a bay in the right-hand lane of a street in each region,
// with a sign on the kerb (hdg as for Dest: the way the lane runs).
typedef struct { const char *name; int reg; float x, z, hdg; } Hospital;
#define NHOSPITALS 4
extern const Hospital HOSPITALS[NHOSPITALS];
V3 hospital_pos(int h);
// A helipad by each hospital, for the air ambulance: the nearest clear, flat, dry spot 20 to 80 m from
// its bay, off the road where there is one (found the first time it is asked for, then kept;
// hospital_helipads_forget after the world is rebuilt). y is the ground there.
V3 hospital_helipad(const World *w, int h);
void hospital_helipads_forget(void);
// Is there room to land a helicopter at p: dry, nothing solid (trunks, buildings, poles) within r
// of it up to rotor height, and the ground within 1.5 m of level across it?
int landing_clear(const World *w, V3 p, float r);

// Places the flyable aircraft can be brought to (teleport menu, after the DESTS): the airliner lined up on
// a runway, or the helicopter on a pad. tail is the direction from nose to tail; car is the DESTS entry
// your car is left at while you fly.
typedef struct { const char *name; int reg, kind; float x, z, tdx, tdz; int car; } AirSpot;
#define NAIRSPOTS 8
extern const AirSpot AIRSPOTS[NAIRSPOTS];
V3 airspot_pos(int s);
#define NTELE (NDESTS + NAIRSPOTS)      // the teleport menu: the DESTS, then the AIRSPOTS
const char *tele_name(int i);
V3 tele_pos(int i);
// Build a fresh vehicle at destination d, in place of *c.
void world_place_car(Car *c, int type, int d, V3 paint);
// Park each region's cars (RegionDef.parked) in the slots after the player's, which is cars[0].
void world_park_cars(World *w);
