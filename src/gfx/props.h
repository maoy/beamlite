// Street lamps and traffic signals: solid poles that can be knocked over, and signal lamps.
#pragma once
#include "app.h"
#include "gfx/mesh.h"
#include "gfx/glow.h"

// How each of the world's poles (maps/poles.h) is drawn: baked into the city meshes, with its vertex
// ranges so it can be blanked when it goes down; the fallen pole is drawn on its own.
typedef struct { float x, z, dx, dz; int tree, gone; VRange c, g, p; int sig, hasFallen; Model fallen; } Pole;   // sig: a traffic signal's index, or -1 for a lamp

extern Pole poles[MAX_POLES];
extern int nPoles, sigPole[MAX_SIGNALS];
int signal_down(int i);
void pole_mesh(MeshB *m, float x, float z, float dx, float dz);
void signal_mesh(MeshB *m, int i, V3 o);
void place_poles(World *w);
void build_pole_model(void);
void draw_fallen_poles(const World *w, Vector3 eye);
void draw_signal_lamps(int lit);
void refresh_poles(const World *w);
