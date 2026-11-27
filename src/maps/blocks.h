// Filling a city block with buildings.
#pragma once
#include "sim/common.h"
#include "maps/roads.h"

typedef struct { Rect r; int zone; } Block;   // zone 0 downtown, 1 mixed, 2 suburb

void fill_block(World *w, const Block *bk);
