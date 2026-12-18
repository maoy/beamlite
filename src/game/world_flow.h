// Loading the world, parked cars, road data for the renderer, and teleporting.
#pragma once
#include "app.h"

extern int ducksOn;   // "Find the ducks!" on the map menu: off unless the player ticks it
void set_road_rects(V3 p);
void load_world(World *w, int *nextSlot);
void teleport(World *w, int d, int *nextSlot);
int teleport_any(World *w, int i, int *nextSlot);   // a menu entry: a place for the car, or an aircraft on a runway or pad
