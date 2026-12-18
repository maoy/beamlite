// Where things are in each region (streets, runways, buildings), in that region's own frame.
#pragma once
#include "sim/world.h"

// Where each region's origin sits along the highway (the coastline needs these too: sim/coast.h).
#define AIRPORT_ORIGIN_X -2000.0f
#define LGA_ORIGIN_X 2100.0f

// The constants below are in each region's own frame (add the region's ox, oz for the world).
// New York map: a Midtown street grid north of the highway with Broadway cutting across 7th Avenue on a
// diagonal; the "bowtie" where they cross is centred on (TS_X, TS_Z). Broadway is pedestrian plaza
// near the crossing.
#define TS_X 0.0f
#define TS_Z 70.0f
#define BW_DX 0.9f                      // Broadway: x = TS_X + BW_DX * (z - TS_Z)
#define BW_HALF 7.0f                    // Broadway half-width (perpendicular)
#define CITY_X 104.0f                   // Midtown spans |x| < CITY_X ...
// Around that core the same grid carries on to the edge of the map: avenues every 54 m, streets every 30.
#define NY_EDGE 299.0f
#define NY_NAV 11                // avenues (x centre, half-width), 7th in the middle
static const float NY_AV[NY_NAV][2] = {{0, 8}, {54, 6}, {-54, 6}, {110, 6}, {-110, 6}, {164, 6}, {-164, 6}, {218, 6}, {-218, 6}, {272, 6}, {-272, 6}};
#define NY_NST 9                 // cross streets (z0, z1)
static const float NY_ST[NY_NST][2] = {{44, 50}, {72, 78}, {100, 106}, {124, 132}, {156, 162}, {186, 192}, {216, 222}, {246, 252}, {276, 282}};
#define NY_GRID_X 278.0f         // the cross streets run this far east and west; the avenues this far north
#define NY_GRID_Z 282.0f
#define CITY_Z0 7.0f                    // ... and CITY_Z0 < z < CITY_Z1
#define CITY_Z1 132.0f
#define PLAZA_HALF 30.0f                // Broadway is plaza within this distance (in z) of the bowtie
float broadway_x(float z);              // centreline x at z
float broadway_dist(float x, float z);  // perpendicular distance from the centreline

// Airport map: runway 09/27 along x north of the terminal, parallel taxiway, apron with gates.
#define AP_RWY_X0 -245.0f
#define AP_RWY_X1 1250.0f       // the runway runs out into the bay on a causeway
#define AP_TWY_X1 1240.0f
#define AP_SEA_Y -1.2f           // sea level of the bay
#define AP_FAR 6000.0f           // the airport map's land and sea reach this far from the origin
#define AP_RWY_Z0 168.0f
#define AP_RWY_Z1 198.0f
#define AP_TWY_Z0 140.0f
#define AP_TWY_Z1 150.0f
#define AP_TWY_X 235.0f
#define AP_APRON_Z0 80.0f
#define AP_APRON_Z1 138.0f
#define AP_TERM_X0 -45.0f
#define AP_TERM_X1 100.0f
#define AP_TERM_Z0 50.0f
#define AP_TERM_Z1 70.0f
#define AP_NOSE_Z 86.0f                 // where a gate airliner's nose stops
#define AP_NGATES 5
static const float AP_GATES[AP_NGATES] = {-30.0f, 0.0f, 30.0f, 60.0f, 90.0f};
// East side: the control tower, the helipad beside it, and a row of hangars on their own apron.
#define AP_ATC_X0 115.0f
#define AP_ATC_X1 123.0f
#define AP_HELI_X 122.0f                // helipad centre
#define AP_HELI_Z 84.0f
#define AP_HELI_HALF 10.0f
#define AP_EAPRON_X1 262.0f             // the east apron runs from the main apron out to here
#define AP_EAPRON_Z0 94.0f
static const float AP_HANGARS[3][3] = {{138, 170, 14.0f}, {176, 208, 14.0f}, {214, 258, 20.0f}};   // x0, x1, wall height (doors face north)
#define AP_HANGAR_Z0 46.0f
// North side, across the runway from the terminal: an apron along the runway and a row of hangars and
// service buildings behind it, doors facing the runway. Taxiway crossings link it to the south side.
#define AP_NAPRON_X0 -200.0f
#define AP_NAPRON_X1 250.0f
#define AP_NAPRON_Z0 206.0f
#define AP_NAPRON_Z1 226.0f
#define AP_NROW_Z1 262.0f               // back walls of the north row
#define AP_NHANGARS 4
static const float AP_NHANGAR[AP_NHANGARS][3] = {{-195, -150, 16.0f}, {-140, -95, 16.0f}, {130, 180, 20.0f}, {190, 245, 18.0f}};   // x0, x1, wall height

// LaGuardia: after the real airport's layout, turned 45 degrees so the two runways run along the axes.
// Runway 13/31 along the north shore, ending on a pier out in the bay; runway 4/22 crossing it near its
// east end and running out on a long pier to the north. Terminal B in the middle with two glass
// concourses, Terminal C to the east, the tower between them, the round Marine Air Terminal on the
// west shore, the parkway (the highway) along the south.
#define LG_R1_X0 -380.0f                // runway 13/31
#define LG_R1_X1 820.0f
#define LG_R1_Z0 470.0f
#define LG_R1_Z1 500.0f
#define LG_R2_X0 600.0f                 // runway 4/22
#define LG_R2_X1 630.0f
#define LG_R2_Z0 90.0f
#define LG_R2_Z1 1000.0f
#define LG_TWA_X0 -440.0f               // taxiway A, along the south of 13/31
#define LG_TWA_X1 575.0f
#define LG_TWA_Z0 430.0f
#define LG_TWA_Z1 445.0f
#define LG_TWB_X0 560.0f                // taxiway B, along the west of 4/22
#define LG_TWB_X1 575.0f
#define LG_TWB_Z0 110.0f
#define LG_APRON_X0 -340.0f
#define LG_APRON_X1 540.0f
#define LG_APRON_Z0 215.0f
#define LG_APRON_Z1 425.0f
#define LG_TB_X0 -170.0f                // Terminal B head house
#define LG_TB_X1 230.0f
#define LG_TERM_Z0 175.0f
#define LG_TERM_Z1 215.0f
#define LG_TC_X0 300.0f                 // Terminal C
#define LG_TC_X1 440.0f
#define LG_FRONT_Z0 156.0f              // the frontage road along both terminals
#define LG_FRONT_Z1 168.0f
#define LG_HELI_X 20.0f                 // the helicopter's spot on the apron, between the concourses
#define LG_HELI_Z 385.0f
#define LG_NGATES 5
static const float LG_GATES[LG_NGATES][4] = {   // nose x, z, and the direction from nose to tail
    {-136, 250, -1, 0}, {-136, 305, -1, 0}, {196, 250, 1, 0}, {196, 305, 1, 0}, {391, 262, 1, 0}};
static const float LG_CONC[3][4] = {{-130, -100, 215, 330}, {160, 190, 215, 330}, {355, 385, 210, 300}};   // concourses x0 x1 z0 z1
#define LG_MAT_X -470.0f                // the Marine Air Terminal (a rotunda)
#define LG_MAT_Z 230.0f
#define LG_MAT_R 20.0f
static const float LG_HANGAR[2][3] = {{-430, -388, 18.0f}, {-382, -342, 16.0f}};   // x0, x1, wall height (z 280..325, doors north)
