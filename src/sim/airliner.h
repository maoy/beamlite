// The airliner airframe: structure, flight and wheels.
#pragma once
#include "sim/common.h"

// ---- flight
//
// The airframe flies the way BeamNG's aircraft do: there is no rigid-body flight model, only forces
// on nodes. Each lifting surface (three panels per wing, the centre section, the two stabilisers and
// the fin) is a quad of nodes: every substep it reads its own velocity through the air and its own
// angle of attack, and pushes along its normal, at its quarter-chord. Control inputs change a
// panel's effective angle (ailerons on the outer wing, flaps inboard, elevator, rudder). Engines push
// on their own nodes, so thrust, lift and weight all reach the fuselage through the beams - and bend
// or break them if you overdo it. Wheels roll freely along the fuselage axis and grip sideways.
#define AIR_RHO 1.225f

int af_node(Car *c, V3 p, float m);
int af_beam(Car *c, int a, int b, float Y);
void af_tri(Airframe *A, int a, int b, int d, int paint, V3 ref);
void af_quad(Airframe *A, int a, int b, int cc, int d, int paint, V3 ref);
void af_brace(Car *c, const int *ids, int n, float Y);
void airframe_aero(Airframe *A, float h);
void water_node(Node *N, float h);
void airframe_bounds(Airframe *A);
void airframe_build(Airframe *A, V3 nose, V3 tail, unsigned seed);
void airframe_forces(Airframe *A);
void airframe_integrate(World *w, Airframe *A, float h);
void airframe_settle(World *w, Airframe *A);
