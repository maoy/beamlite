// The coastline, written once for both the simulation (C) and the water shader (GLSL): the code below
// is compiled by sim/terrain.c and pasted as text into the shader, so it keeps to what both understand
// (float maths, no casts, and these helper names, which the shader defines for itself).
//
// The sea lies north of shore_z. By the airport the bay comes right down to the field and, east of it,
// into an inlet that the runway crosses on a causeway. LaGuardia sits on the water with Bowery Bay
// cutting in to its west and Flushing Bay open to its east. Elsewhere the coast is well north.
// sea_dist is metres seaward of the shore (negative on land); causeways and piers carry runways out.
#pragma once
#include "maps/layout.h"

#define COAST_CODE(LOCAL) \
LOCAL float shore_z(float x) { \
    float ax = x - (AIRPORT_ORIGIN_X), lx = x - (LGA_ORIGIN_X); \
    float far = 640.0f + 30.0f * sinf(x * 0.0021f + 0.7f); \
    float ap = 252.0f + 40.0f * smooth01(340.0f, 270.0f, ax) - 190.0f * smooth01(300.0f, 420.0f, ax); \
    float s = lerpf(ap, far, smooth01(1380.0f, 1650.0f, ax)); \
    float lg = 560.0f - 340.0f * smooth01(-780.0f, -700.0f, lx) * smooth01(-500.0f, -560.0f, lx);   /* Bowery Bay */ \
    lg = lerpf(lg, 90.0f, smooth01(650.0f, 790.0f, lx));                                             /* Flushing Bay */ \
    s = lerpf(s, lg, smooth01(-1000.0f, -880.0f, lx)); \
    return s + 14.0f * sinf(ax * 0.013f) + 5.0f * sinf(ax * 0.041f + 1.0f); \
} \
float sea_dist(float x, float z) { \
    float ds = z - shore_z(x); \
    if (ds < -60.0f) return ds; \
    float ax = x - (AIRPORT_ORIGIN_X), lx = x - (LGA_ORIGIN_X); \
    float dc = fmaxf(fmaxf(ax - (AP_RWY_X1 + 75.0f), -ax - 400.0f), fmaxf(116.0f - z, z - 216.0f));   /* the airport's causeway */ \
    float p1 = fmaxf(fmaxf(lx - (LG_R1_X1 + 12.0f), (LG_R1_X0 - 60.0f) - lx), fmaxf((LG_R1_Z0 - 16.0f) - z, z - (LG_R1_Z1 + 16.0f)));   /* LaGuardia's piers */ \
    float p2 = fmaxf(fmaxf((LG_R2_X0 - 16.0f) - lx, lx - (LG_R2_X1 + 16.0f)), fmaxf(z - (LG_R2_Z1 + 12.0f), LG_R2_Z0 - z)); \
    return fminf(ds, fminf(dc, fminf(p1, p2))); \
}

// The same, as a string of GLSL.
#define COAST_TEXT_(...) #__VA_ARGS__
#define COAST_TEXT(...) COAST_TEXT_(__VA_ARGS__)
#define COAST_GLSL \
    "float smooth01(float a, float b, float x) { float t = clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }\n" \
    "float lerpf(float a, float b, float t) { return mix(a, b, t); }\n" \
    "float sinf(float v) { return sin(v); }\n" \
    "float fminf(float a, float b) { return min(a, b); }\n" \
    "float fmaxf(float a, float b) { return max(a, b); }\n" \
    COAST_TEXT(COAST_CODE()) "\n"
