// Draws the airliners and the helicopter, and their lights.
#pragma once
#include "app.h"

int airframe_in_view(const Airframe *A, Camera3D cam);
int car_in_view(const Car *c, Camera3D cam, float range);
int airframe_near(const Airframe *A, V3 p, float r);
void draw_airframe(const Airframe *A, int beamView, V3 eye);
void draw_airliner_lights(const Airframe *A, float time, int landing);
void draw_heli_lights(const Airframe *A, float time, int landing);
