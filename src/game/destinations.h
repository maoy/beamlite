// Vehicle colours, the places you can start or teleport to, and putting the player there.
#pragma once
#include "app.h"

// Places to start and to teleport to: a region (or -1 for the world), a spot in its frame, a heading
// (degrees: 0 east, 90 north), in the right-hand lane wherever there is one.
typedef struct { const char *name; int reg; float x, z, hdg; } Dest;
#define NDESTS ((int)(sizeof DESTS / sizeof DESTS[0]))

extern const V3 PALETTE[8];
V3 player_paint(void);
extern float sndHush;   // sound: the player's car was just replaced, so its jump in speed is not a crash
extern const Dest DESTS[11];
extern const int MAP_START[MAP_COUNT];   // where each card on the title menu starts you
extern int startDest;   // R puts you back here
V3 dest_pos(int d);
void spawn_player(World *w);
extern const V3 TAXI;
