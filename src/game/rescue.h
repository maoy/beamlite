// Ambulance rescues. A crash leaves someone hurt on the ground: a traffic car wrecked, a filling
// station gone up, an aircraft that hit something at speed. Stop the ambulance beside them to load
// them, then get them to a hospital drop-off before their condition runs out: it drains on the way
// and every hard jolt hurts. Far out in the country only the helicopter can reach them (airlift). A station or aircraft blast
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
// Shifts: on call in the ambulance (calls on the streets around you) or the helicopter (airlifts out
// in the country), one after another, scored by the patient's condition and a streak multiplier.
void rescue_toggle_shift(struct Game *g);
float rescue_condition(void);
void rescue_force_airlift(void);  // scripted runs: the casualty is an airlift wherever they are   // the patient's condition 0..100, or -1 with nobody hurt
int rescue_state(void);     // 0 nothing, 1 someone hurt, 2 a patient aboard; + 10 per rescue made (scripted runs)
