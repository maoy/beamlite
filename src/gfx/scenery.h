// The airport's distant woods, villages and roads (not solid).
#pragma once
#include "app.h"

extern Model scTrees[8], scTown, scRoads;
extern int nScTrees, hasScenery;
void build_scenery(const World *w);
