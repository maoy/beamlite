// Ambulance rescues. A crash leaves someone hurt on the ground: a traffic car wrecked, a filling
// station gone up, an aircraft that hit something at speed. Stop the ambulance beside them to load
// them, then get them to a hospital drop-off before the clock runs out. A station or aircraft blast
// also sends an AI ambulance from the traffic, siren on: get there first or it takes the patient.
#pragma once
#include "app.h"
struct Game;

void rescue_reset(void);
// Someone is hurt near p (moved clear of anything solid). dispatch: send an AI ambulance as well.
void rescue_casualty(World *w, V3 p, int dispatch, V3 player);
void rescue_frame(struct Game *g, float dt);
void rescue_draw_world(const struct Game *g);     // the patient, the hospital bays and signs (scene pass)
void rescue_draw_glow(const struct Game *g);      // beacons over the patient and, with one aboard, the hospital
void rescue_draw_hud(const struct Game *g);
int rescue_state(void);     // 0 nothing, 1 someone hurt, 2 a patient aboard; + 10 per rescue made (scripted runs)
