// Building walls, windows, roofs and surface materials.
#pragma once
#include "app.h"
#include "gfx/mesh.h"

// Surface materials the city shader draws on a wall or roof (gfx/shaders/city.c, material()).
enum { WALL_BRICK = 200, WALL_SIDING, WALL_STUCCO, WALL_METAL, WALL_CONCRETE, WALL_TILE, WALL_SLATE, WALL_GLASS, WALL_PLANK };

extern unsigned bseed;
float brnd(void);
extern const Color SIGNS[5];
void facade(const Building *B, int s, V3 *o, V3 *a, V3 *n, float *len);
void facade_rect(MeshB *m, const Building *B, int s, float u, float y, float w, float h, float out, Color col);
void box_shell(MeshB *m, V3 mn, V3 mx, Color wall, Color top);
void box_mat(MeshB *m, V3 mn, V3 mx, Color wall, Color top, int mat);
void facade_mat(MeshB *m, const Building *B, int s, float u, float y, float w, float h, float out, Color col, int mat);
void window(MeshB *m, const Building *B, int s, float u, float y, float w, float h, float litP, Color glass);
void build_building(MeshB *m, const Building *B);
