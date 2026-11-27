// Putting the player somewhere (the places themselves are in maps/spawn.h).
#pragma once
#include "app.h"
#include "maps/spawn.h"

V3 player_paint(void);
extern float sndHush;   // sound: the player's car was just replaced, so its jump in speed is not a crash
extern int startDest;   // R puts you back here
void spawn_player(World *w);
