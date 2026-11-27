// Loading the world, parked cars, road data for the renderer, and teleporting.
#pragma once
#include "app.h"

extern int ducksOn;   // "Find the ducks!" on the map menu: off unless the player ticks it
void set_road_rects(V3 p);
void load_world(World *w, int *nextSlot);
void teleport(World *w, int d, int *nextSlot);
