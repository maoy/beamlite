// Road and runway paint shared by the regions.
#pragma once
#include "app.h"
#include "gfx/mesh.h"

extern Model markings;
extern int hasMarkings;
void paint_rect(MeshB *m, float x0, float x1, float z0, float z1);
void build_markings(const World *w);
