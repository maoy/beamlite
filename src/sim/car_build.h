// Builds a vehicle's nodes, beams, skin and wheels from its definition.
#pragma once
#include "sim/common.h"

// Scratch while a body is being built (vehicles and aircraft share it): local node positions, and which
// node pairs already have a beam.
extern V3 L[MAX_NODES];
extern unsigned char ADJ[MAX_NODES][MAX_NODES];

int add_node(Car *c, V3 l, float m);
int add_beam(Car *c, int a, int b, float K, float yield, float brk, int type);
void add_tri(Car *c, int a, int b, int d, int kind, int panel, int edges, V3 ref);
