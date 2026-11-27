// The helicopter.
#pragma once
#include "sim/common.h"

void heli_build(Airframe *A, V3 at, V3 tail, unsigned seed);
void heli_aero(World *w, Airframe *A, float h);
