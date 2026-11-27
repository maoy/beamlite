// One record per map. To add a region: its RegionDef in maps/, its entry in maps/regions.c, its record
// here, and its teleport spots in game/destinations.c.
#include "regions/region_info.h"
#include "gfx/props.h"
#include "gfx/scene_newyork.h"
#include "gfx/scene_airport.h"
#include "gfx/scene_lga.h"
#include "ui/places.h"

#define PARKED(a) .parked = a, .nparked = (int)(sizeof a / sizeof a[0])

// by the side streets
static const ParkedCar TOWN_PARKED[] = {{VEH_HATCH, -5.8f, 26, PI / 2, 1}, {VEH_PICKUP, 5.8f, 30, -PI / 2, 2}};
// cabs on 7th Avenue
static const ParkedCar NEWYORK_PARKED[] = {{VEH_HATCH, -6.8f, 24, -PI / 2, PARK_TAXI}, {VEH_HATCH, 6.8f, 58, PI / 2, PARK_TAXI}, {VEH_PICKUP, -6.8f, 114, -PI / 2, 1}};
// cabs at the departures kerb
static const ParkedCar AIRPORT_PARKED[] = {{VEH_HATCH, -20, 47, 0, PARK_TAXI}, {VEH_HATCH, -12, 47, 0, PARK_TAXI}, {VEH_PICKUP, 60, 47, 0, 2}};
// cabs and a Port Authority police SUV
static const ParkedCar LGA_PARKED[] = {{VEH_HATCH, -60, 171.5f, 0, PARK_TAXI}, {VEH_HATCH, -48, 171.5f, 0, PARK_TAXI}, {VEH_POLICE, 120, 171.5f, 0, PARK_FACTORY}};

const RegionInfo REGION_INFO[MAP_COUNT] = {
    [MAP_DEFAULT] = {
        .title = "THE TOWN",
        .blurb = "Where it all starts. A small town at a crossroads, forest on the hills, and the proving ground: launch ramp, washboard and crash wall.",
        .tags = {"PROVING GROUND", "TOWN", "HILLS"}, .card = "map_town.png", .start = 0,
        .place = town_place, PARKED(TOWN_PARKED),
        .lamps = place_street_lamps,
        .nfine = 1, .fine = {{-300, 300, -300, 300}},
    },
    [MAP_NEWYORK] = {
        .title = "NEW YORK CITY",
        .blurb = "Midtown at full height. Eleven avenues and nine streets of towers, the screens of Times Square, yellow cabs and steaming manholes.",
        .tags = {"TIMES SQUARE", "290 BUILDINGS", "TRAFFIC"}, .card = "map_newyork.png", .start = 2,
        .place = newyork_place, PARKED(NEWYORK_PARKED),
        .lamps = place_lamps_newyork, .dressing = build_ny_street, .markings = build_markings_ny,
        .building = newyork_building, .ambient = newyork_steam,
        .nfine = 1, .fine = {{-300, 300, -300, 300}},
    },
    [MAP_AIRPORT] = {
        .title = "THE AIRPORT",
        .blurb = "A bayside airfield with a runway out on a causeway. Fly the airliner or the helicopter, with kilometres of sky in every direction.",
        .tags = {"AIRLINER", "HELICOPTER", "THE BAY"}, .card = "map_airport.png", .start = 4,
        .place = airport_place, PARKED(AIRPORT_PARKED),
        .lamps = place_lamps_airport, .dressing = build_airport_extras, .markings = build_markings_airport,
        .airfield_shops = 1, .pines = 1,
        .nfine = 2, .fine = {{-300, 300, -300, 300}, {300, 1400, 100, 300}},     // and along the causeway
    },
    [MAP_LGA] = {
        .title = "LAGUARDIA",
        .blurb = "After LaGuardia: two runways crossing by the water, out on piers into the bay, glass concourses full of airliners, and Queens.",
        .tags = {"TWO RUNWAYS", "GATES", "QUEENS"}, .card = "map_lga.png", .start = 7,
        .place = lga_place, PARKED(LGA_PARKED),
        .lamps = place_lamps_lga, .dressing = build_lga_extras, .markings = build_markings_lga,
        .nfine = 1, .fine = {{-560, 960, -300, 1100}},
    },
};
