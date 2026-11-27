// One record per map. To add a region: its RegionDef in maps/, its entry in maps/regions.c, its record
// here, and its teleport spots in maps/spawn.c.
#include "regions/region_info.h"
#include "gfx/scene_newyork.h"
#include "gfx/scene_airport.h"
#include "gfx/scene_lga.h"
#include "ui/places.h"

const RegionInfo REGION_INFO[MAP_COUNT] = {
    [MAP_DEFAULT] = {
        .title = "THE TOWN",
        .blurb = "Where it all starts. A small town at a crossroads, forest on the hills, and the proving ground: launch ramp, washboard and crash wall.",
        .tags = {"PROVING GROUND", "TOWN", "HILLS"}, .card = "map_town.png", .start = 0,
        .place = town_place,
        .nfine = 1, .fine = {{-300, 300, -300, 300}},
    },
    [MAP_NEWYORK] = {
        .title = "NEW YORK CITY",
        .blurb = "Midtown at full height. Eleven avenues and nine streets of towers, the screens of Times Square, yellow cabs and steaming manholes.",
        .tags = {"TIMES SQUARE", "290 BUILDINGS", "TRAFFIC"}, .card = "map_newyork.png", .start = 2,
        .place = newyork_place,
        .dressing = build_ny_street, .markings = build_markings_ny,
        .building = newyork_building, .ambient = newyork_steam,
        .nfine = 1, .fine = {{-300, 300, -300, 300}},
    },
    [MAP_AIRPORT] = {
        .title = "THE AIRPORT",
        .blurb = "A bayside airfield with a runway out on a causeway. Fly the airliner or the helicopter, with kilometres of sky in every direction.",
        .tags = {"AIRLINER", "HELICOPTER", "THE BAY"}, .card = "map_airport.png", .start = 4,
        .place = airport_place,
        .dressing = build_airport_extras, .markings = build_markings_airport,
        .airfield_shops = 1, .pines = 1,
        .nfine = 2, .fine = {{-300, 300, -300, 300}, {300, 1400, 100, 300}},     // and along the causeway
    },
    [MAP_LGA] = {
        .title = "LAGUARDIA",
        .blurb = "After LaGuardia: two runways crossing by the water, out on piers into the bay, glass concourses full of airliners, and Queens.",
        .tags = {"TWO RUNWAYS", "GATES", "QUEENS"}, .card = "map_lga.png", .start = 7,
        .place = lga_place,
        .dressing = build_lga_extras, .markings = build_markings_lga,
        .nfine = 1, .fine = {{-560, 960, -300, 1100}},
    },
};
