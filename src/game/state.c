// What the player is doing: driving, flying or walking, and the session's options.
#include "game/state.h"

int flying;                              // 0 driving, 1 flying the airliner, 2 the helicopter (Tab on the airport map)

// Press F to get out of whatever you are in (a car slowed to a crawl, an aircraft on the ground) and
// walk; F again beside a car, the flyable airliner or the helicopter gets you in. The walker is a
// simple kinematic body: it turns with A/D, walks with W/S (Shift runs), jumps with Space, stands on
// the ground, is stopped by walls and trunks, swims in the sea, and a car that hits it knocks it down.
int onFoot;
Walker me;

int playerType = VEH_PICKUP;

unsigned char duckFound[MAX_DUCKS];     // found this session

int duckInReach;                                    // an unfound duck is close enough to collect with Y

// Build a map: world, meshes, road data for the renderer, player and parked vehicles.
int trafficOn = 1;
