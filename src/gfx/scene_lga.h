// LaGuardia dressing: concourses, rotunda, jet bridges and runway paint.
#pragma once
#include "app.h"
#include "gfx/mesh.h"

void build_concourse(MeshB *m, const Building *B);
void build_rotunda(MeshB *m, const Building *B);
void build_lga_extras(MeshB *m, const World *w);
void build_markings_lga(MeshB *m);
void place_lamps_lga(MeshB *m, const World *w);
void build_ny_building(MeshB *m, const Building *B);
