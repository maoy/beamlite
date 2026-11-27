// The static mesh builder: flat-shaded, vertex-coloured triangles with baked light, in a region frame.
#pragma once
#include "app.h"

// Flat-shaded, vertex-coloured triangles with lighting baked in (like the terrain).

typedef struct { float *v; unsigned char *c; int n, cap; } MeshB;

extern float rgX, rgZ;
float lth(float x, float z);
int lroad(float x, float z);
float lsea(float x, float z);
void region_frame(int r);
extern int mbFlat;   // when set, mb_tri skips lighting (glowing surfaces)
extern int mbStyle;   // when set, goes in the vertex alpha: a facade style for the city shader
void mb_push(MeshB *m, V3 p, Color c);
void mb_tri(MeshB *m, V3 a, V3 b, V3 c, Color col, V3 ref);
void mb_tri3(MeshB *m, V3 a, V3 b, V3 c, Color ca, Color cb, Color cc);
void mb_quad(MeshB *m, V3 a, V3 b, V3 c, V3 d, Color col, V3 ref);
Model mb_model(MeshB *m);
