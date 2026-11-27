// Head, tail and beacon lights of every vehicle.
#pragma once
#include "app.h"

void draw_all_car_lights(const World *w, int lightsOn);
void draw_headlights(const Car *c);
void draw_beacon_spill(const Car *c);
