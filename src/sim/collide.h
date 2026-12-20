// Collision with the static world, between cars, and falling trees.
#pragma once
#include "sim/common.h"

int grid_cell(float x, float z);
void collide_static(World *w, Car *c);
float collide_cars(Car *A, Car *B);   // returns the fastest closing speed of any contact (m/s)
void update_trees(World *w, float h);
