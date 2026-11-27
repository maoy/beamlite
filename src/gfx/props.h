// Street lamps and traffic signals: solid poles that can be knocked over, and signal lamps.
#pragma once
#include "app.h"
#include "gfx/mesh.h"
#include "gfx/glow.h"

// Street lamps are solid: each is also a pole in the world's tree list, so a car that hits one hard
// enough shears it off. They are placed once when the map loads (street_lamp records them), then
// baked into the city meshes from that list, each with its vertex ranges so it can be blanked when
// it goes down; the fallen pole is drawn on its own.
#define MAX_POLES 1400
#define MAX_SIGNALS 256
typedef struct { float x, z, dx, dz; int tree, gone; VRange c, g, p; int sig, hasFallen; Model fallen; } Pole;   // sig: a traffic signal's index, or -1 for a lamp

extern Pole poles[MAX_POLES];
extern int nPoles, poleCollect, sigPole[MAX_SIGNALS];
int signal_down(int i);
void street_lamp(MeshB *m, float x, float z, float dx, float dz);
void pole_mesh(MeshB *m, float x, float z, float dx, float dz);
int lamp_spot_ok(const World *w, float x, float z);
void signal_mesh(MeshB *m, int i, V3 o);
void place_poles(World *w);
void build_pole_model(void);
void draw_fallen_poles(const World *w, Vector3 eye);
void draw_signal_lamps(int lit);
void refresh_poles(const World *w);
void place_street_lamps(MeshB *m, const World *w);
void place_lamps_newyork(MeshB *m, const World *w);
void place_lamps_airport(MeshB *m, const World *w);
