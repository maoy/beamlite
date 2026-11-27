// Street lamps and traffic-signal posts: solid poles a car can shear off.
#pragma once
#include "sim/common.h"

// A lamp at (x, z) in the frame of the region being dressed, its arm toward (dx, dz): stood there only
// if the spot is off the road and clear.
void add_lamp(World *w, float x, float z, float dx, float dz);
