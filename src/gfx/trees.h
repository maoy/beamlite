// Tree models: the leaf texture, trunks, limbs and leaf clusters.
#pragma once
#include "app.h"
#include "gfx/mesh.h"

#define CONIFER_H 10.0f
#define BROADLEAF_H 8.0f
// Trees. Each is a real trunk and limbs carrying dozens of leaf clusters: small crossed cards cut out
// by a leaf texture, lit as if they lay on the crown's rounded surface and darker toward its heart.
// A few variants of each kind are built once; standing trees are baked into one mesh per 50 m patch
// (one draw call each instead of one per tree). Fallen trees draw individually.
#define TREE_VARIANTS 3
typedef struct { float *v, *t; unsigned char *c; int n, cap; } TreeB;

extern Model stumpModel;
void mb_blob(MeshB *m, V3 ctr, float rx, float ry, Color col, unsigned seed);
extern TreeB treeProto[2][TREE_VARIANTS];
extern Model treeModel[2][TREE_VARIANTS];
extern TreeB pineProto[TREE_VARIANTS];   // by the airport's warm coast, umbrella pines stand in for firs
extern Model pineModel[TREE_VARIANTS];
int tree_pine(const Tree *t);
void tb_push(TreeB *m, V3 p, float u, float v, Color c);
void tb_free(TreeB *m);
Model tb_model(const TreeB *m);
void build_trees(void);
