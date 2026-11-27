// Vehicle colours, the places you can start or teleport to, and putting the player there.
#include "game/destinations.h"
#include "gfx/skids.h"
#include "game/state.h"

V3 player_paint(void) { return vehicle_def(player.vehicle)->paint; }

float sndHush;                   // sound: the player's car was just replaced, so its jump in speed is not a crash
int startDest;                   // R puts you back here

void spawn_player(World *w) {
    player.onFoot = 0;
    skids_forget(0);
    sndHush = 0.3f;
    world_place_car(&w->cars[0], player.vehicle, startDest, player_paint());
}
