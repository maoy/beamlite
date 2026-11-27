// New York dressing: tower styles, street furniture, road paint.
#pragma once
#include "app.h"
#include "gfx/mesh.h"

// Steam: stacks standing in the road and manholes that breathe.
#define NY_VENTS 10

void build_steps(MeshB *m, const Building *B);
void build_wedge(MeshB *m, const Building *B);
void build_markings_ny(MeshB *mp);
extern const float NY_VENT[NY_VENTS][3];
void build_ny_street(MeshB *m, const World *w);
void newyork_steam(int reg, Vector3 camPos, float sdt);
int newyork_building(MeshB *m, const Building *B);     // 1 if it dressed this building itself

