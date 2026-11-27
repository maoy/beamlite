// Beam, wheel and contact forces.
#pragma once
#include "sim/common.h"

void add_force(Node *n, V3 f);
void beam_forces(Car *c);
void wheel_forces(Car *c, float h);
void contact_resolve(Node *N, V3 n, float pen, float mu);
