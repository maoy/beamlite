// Filling stations: forecourts on the south side of the highway, one in each place and a few out in the
// country between them. Each has two pump islands under a canopy (petrol pumps with a charger at each
// end, so the electric pickup charges there too), a kiosk shop and a price sign by the road.
#pragma once
#include "sim/common.h"

#define NSTATIONS 7
extern const float STATION_X[NSTATIONS];   // centre of each forecourt along the highway (world x)
#define ST_HALF 24.0f                       // forecourt half-length along the highway
#define ST_Z0 -42.0f                        // forecourt back edge ...
#define ST_Z1 -7.0f                         // ... and front: the highway's south kerb
#define ST_ISLAND_Z -20.0f                  // the pump islands' centre line (cars pull up either side)
#define ST_ISLAND_DX 8.0f                   // islands at x -/+ this from the centre
#define ST_ISLAND_HALF 3.0f                 // island half-length

int station_at(float x, float z);           // the station whose forecourt holds (x, z), or -1
int station_pump_near(float x, float z);    // the station with a pump island beside (x, z) (a car pulled up to it), or -1
float station_flat(float x, float z);       // 0 on and around a forecourt (the ground is graded), 1 away from them
void build_stations(World *w);
V3 station_part_pos(int st, int part);     // where part STN_* of station st stands (y 0)              // kiosks, pumps, canopy pillars and sign posts (call between regions)
