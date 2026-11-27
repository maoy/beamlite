// What the player is doing, and the session's options.
#pragma once
#include "app.h"

typedef struct { V3 p, v; float hdg, phase, down, swim; int ground; } Walker;
#define TRAFFIC_CARS 8

typedef struct {
    int flying;                             // 0 driving, 1 flying the airliner, 2 the helicopter
    int onFoot;
    Walker walker;                          // the player on foot
    int vehicle;                            // VEH_*: what the player drives
    int trafficOn;
    unsigned char duckFound[MAX_DUCKS];     // found this session
    int duckInReach;                        // an unfound duck is close enough to collect with Y
} Player;
extern Player player;
