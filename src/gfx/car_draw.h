// Draws a vehicle: body, glass, cabin and the police light bar.
#pragma once
#include "app.h"

Color brighten(Color c, float s);
void draw_lightbar(const Car *c, const LightStrip *L, Color col);
void draw_gauges(const Car *c);
int car_has_beacons(const Car *c);   // a roof light bar that flashes with the siren (police SUV, ambulance)
void police_lens(const Car *c, int side, Color col, int mat);
int police_flash(const Car *c, int side);
void draw_car(const Car *c, int beamView, V3 eye, int interior);
int car_in_view(const Car *c, Camera3D cam, float range);
