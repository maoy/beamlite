// Flying glass.
#pragma once
#include "app.h"

extern int shardHead, shardCount;
void spawn_glass(const Car *c, unsigned mask);
void update_shards(float dt);
void draw_shards(void);
