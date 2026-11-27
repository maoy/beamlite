// Lit windows and lamp heads (GLOW), light pools (POOL), and each building's vertex ranges.
#pragma once
#include "app.h"
#include "gfx/mesh.h"

// Each building's vertex range [start, end) in the baked city, glow, pool and screen meshes, so a
// collapse can blank it in place on the GPU (no rebuild, no extra draw calls).
typedef struct { int s, e; } VRange;

extern MeshB GLOW, POOL;
extern VRange rngCity[MAX_BLD], rngGlow[MAX_BLD], rngPool[MAX_BLD], rngScreen[MAX_BLD], rngScreenPool[MAX_BLD];
extern const Color WARM, LAMP;
Color scale_col(Color c, float k);
void ground_pool(V3 c, float R, Color col);
void wall_lamp(MeshB *m, const Building *B, int s, float u, float y);
