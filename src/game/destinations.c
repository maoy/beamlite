// Vehicle colours, the places you can start or teleport to, and putting the player there.
#include "game/destinations.h"
#include "gfx/skids.h"
#include "game/state.h"

const V3 PALETTE[] = {{0.71f, 0.72f, 0.74f},   // bare stainless for the player
                             {0.10f, 0.35f, 0.85f}, {0.95f, 0.75f, 0.10f}, {0.15f, 0.65f, 0.30f},
                             {0.92f, 0.92f, 0.92f}, {0.55f, 0.20f, 0.75f}, {0.95f, 0.45f, 0.10f}, {0.20f, 0.20f, 0.22f}};
V3 player_paint(void) { return vehicle_def(player.vehicle)->paint; }

// Start: facing the ramp on Default; facing up 7th Avenue toward Times Square on New York.
float sndHush;                   // sound: the player's car was just replaced, so its jump in speed is not a crash
const Dest DESTS[] = {
    {"THE TOWN  -  PROVING GROUND", REG_TOWN, -20, 3.5f, 0},
    {"THE TOWN  -  MAIN AVENUE", REG_TOWN, -100, 50, 0},
    {"NEW YORK  -  TIMES SQUARE", REG_NEWYORK, -4, 15, 90},
    {"NEW YORK  -  UPTOWN", REG_NEWYORK, -4, 196, 90},
    {"THE AIRPORT  -  TERMINAL", REG_AIRPORT, -3.5f, 16, 90},
    {"THE AIRPORT  -  RUNWAY 09/27", REG_AIRPORT, 300, 177, 0},
    {"THE AIRPORT  -  CAUSEWAY", REG_AIRPORT, 900, 177, 0},
    {"LAGUARDIA  -  TERMINAL B", REG_LGA, -100, 165, 0},
    {"LAGUARDIA  -  RUNWAY 13/31", REG_LGA, -340, 485, 0},
    {"LAGUARDIA  -  RUNWAY 4/22 PIER", REG_LGA, 615, 140, 90},
    {"THE HIGHWAY  -  OUT IN THE COUNTRY", -1, 450, -3.5f, 180},
};
const int MAP_START[MAP_COUNT] = {0, 2, 4, 7};      // where each card on the title menu starts you
int startDest;                                       // R puts you back here
V3 dest_pos(int d) {
    const Dest *D = &DESTS[d];
    float ox = D->reg >= 0 ? region_get(D->reg)->ox : 0, oz = D->reg >= 0 ? region_get(D->reg)->oz : 0;
    return v3(D->x + ox, 0, D->z + oz);
}
void spawn_player(World *w) {
    player.onFoot = 0;
    skids_forget(0);
    sndHush = 0.3f;
    V3 p = dest_pos(startDest);
    float hr = DESTS[startDest].hdg * PI / 180.0f;
    car_build_vehicle(&w->cars[0], player.vehicle, v3(p.x, terrain_height(p.x, p.z) + vehicle_def(player.vehicle)->spawnH, p.z), -hr, player_paint());
}

const V3 TAXI = {0.96f, 0.74f, 0.08f};
