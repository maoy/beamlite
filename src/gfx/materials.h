// Materials and primitive shapes for the paint shader.
#pragma once
#include "app.h"

// ---- materials for the paint shader
enum { MAT_UNLIT = 255, MAT_PAINT = 250, MAT_FLAME = 245, MAT_CHROME = 240, MAT_GLASS = 235, MAT_SATIN = 230, MAT_MATTE = 225, MAT_STEEL = 220, MAT_GLOSS = 215 };
// ---- render-only parts carried by body nodes
#define RN(r, p) ((r) * 9 + (p))                // body node: ring r, perimeter point p (C FL RKL BLL TPL TPR BLR RKR FR)

extern int pbrOn;   // drawing between post_paint_begin/end
extern int depthOnly;   // drawing the shadow map: skip decals
Color pbr(Color base, V3 n, int mat);
Color shade_paint(Color base, V3 n, V3 p, V3 eye, float gloss);
extern float oboxGloss;   // set to 0 for matte cabin trim
void draw_obox(V3 c, V3 ax, V3 ay, V3 az, Color col, V3 eye);
void ptri(V3 a, V3 b, V3 d, V3 n, Color col, int mat);
void pbox(V3 c, V3 ax, V3 ay, V3 az, Color col, int mat);
void pcyl(V3 a, V3 b, float r0, float r1, int sides, Color col, int mat, int caps);
V3 part(const Car *c, int node, float x, float y, float z);
void lbox(const Car *c, int node, float x0, float x1, float y0, float y1, float z0, float z1, Color col, int mat);
