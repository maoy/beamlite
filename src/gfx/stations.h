// Filling stations as drawn: canopy, pumps and chargers, islands, the price sign, and the kiosk shop.
#pragma once
#include "app.h"
#include "gfx/mesh.h"

void build_kiosk(MeshB *m, const Building *B);           // BLD_KIOSK
void stations_dressing(MeshB *m, const World *w);        // everything else, into the city mesh (world frame)
// Wrecked stations (sim/blast.c decides): parts taken out of the city models as they are smashed, and a
// blown station's fireball, its wreck and its fire. Returns the stations that blew up just now (a bit each).
unsigned stations_update_fx(World *w, float dt);
void draw_station_wrecks(void);
int station_burning(int st);
void stations_fx_reset(void);                             // with destruction_reset: wrecks and fires gone
