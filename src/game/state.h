// What the player is doing: driving, flying or walking, and the session's options.
#pragma once
#include "app.h"

typedef struct { V3 p, v; float hdg, phase, down, swim; int ground; } Walker;
#define TRAFFIC_CARS 8

extern int flying;   // 0 driving, 1 flying the airliner, 2 the helicopter (Tab on the airport map)
extern int onFoot;
extern Walker me;
extern int playerType;
extern unsigned char duckFound[MAX_DUCKS];   // found this session
extern int duckInReach;   // an unfound duck is close enough to collect with Y
extern int trafficOn;
