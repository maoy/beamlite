// The regions of the world and which one is being built.
#pragma once
#include "sim/common.h"

#define RX(r) (REGIONS[r].ox)

extern const Region REGIONS[NREGIONS];
extern int g_map, g_reg;   // the region being built (-1: things between regions)
extern float g_ox, g_oz;
extern int g_box0, g_tree0;   // the first box and tree it added
