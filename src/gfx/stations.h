// Filling stations as drawn: canopy, pumps and chargers, islands, the price sign, and the kiosk shop.
#pragma once
#include "app.h"
#include "gfx/mesh.h"

void build_kiosk(MeshB *m, const Building *B);           // BLD_KIOSK
void stations_dressing(MeshB *m, const World *w);        // everything else, into the city mesh (world frame)
