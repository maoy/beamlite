// The ground and sea meshes.
#pragma once
#include "app.h"

// The ground near the regions and along the highway is meshed finely (2 m) in 100 m chunks; one coarse
// sheet (50 m) covers everything else out to AP_FAR and ducks under the fine chunks. Chunks are 300 m
// (151 x 151 vertices, under the 16-bit index limit) so the whole world is a few dozen draws.
#define CH_CELLS 150    // cells per chunk side
#define CELL 2.0f       // metres per cell
#define CH_SIZE (CH_CELLS * CELL)
#define FC_X0 -2400.0f  // the chunk grid
#define FC_Z0 -400.0f
#define FC_NX 19
#define FC_NZ 6
#define FAR_CELL 50.0f

extern unsigned char fineCell[FC_NZ][FC_NX];
extern Model chunkM[FC_NX * FC_NZ], chunkLo[FC_NX * FC_NZ];   // 2 m, and 10 m for far away
extern int chunkAt[FC_NX * FC_NZ], nChunks;
int fine_terrain(float x, float z, float m);
void fine_cells_init(void);
float sc_hash(int x, int z);
float forest_mask(float x, float z);
float coarse_height(float x, float z);
Model build_terrain(float x0, float z0, int cells, float cell, int coarse);
extern Model farTerrain;
extern int hasFar;
extern Model seaModel;
extern int hasSea;
void build_sea(void);
void draw_chunks(Camera3D cam);
