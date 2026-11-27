// Airport dressing: terminal, tower, hangars, masts and runway paint.
#pragma once
#include "app.h"
#include "gfx/mesh.h"

extern const Color LIVERY[6];
void build_terminal(MeshB *m, const Building *B);
void build_atc(MeshB *m, const Building *B);
void build_hangar(MeshB *m, const Building *B);
void flood_mast(MeshB *m, float x, float z);
void build_airport_extras(MeshB *m, const World *w);
void paint_c(MeshB *m, float x0, float x1, float z0, float z1, Color c);
void paint_digit(MeshB *m, int dgt, float x, float zLeft, int east);
void build_markings_airport(MeshB *m);
