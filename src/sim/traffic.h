// BeamLite — traffic: signalised junctions and AI drivers.
//
// Each map's streets form a rectangular grid of junctions (avenues along z crossing streets along
// x). Signals at every junction alternate between the two axes. AI cars drive the grid in the
// right-hand lane on ordinary soft-body physics: they pick a turn at each junction, follow a curved
// path through it, stop for red and yellow, keep a gap to whatever is ahead (the player included),
// and respawn out of sight when wrecked, flipped or stuck. One car in six is a police patrol; when a
// pursuit is called they switch on their sirens, ignore the signals and go after the player's car:
// along the streets toward it while it is out of sight, straight at it once they can see it.
#ifndef BEAMLITE_TRAFFIC_H
#define BEAMLITE_TRAFFIC_H

#include "sim/physics.h"

enum { LIGHT_RED, LIGHT_YELLOW, LIGHT_GREEN };

// Every region has its own junction grid (and, in the town and New York, its traffic signals). The AI
// cars drive one region at a time: traffic_init spawns up to `count` of them into the car slots from
// w->ncars upward (w->ncars grows), in the region around `avoid` (the player), or the nearest one.
void traffic_set_map(int map);                      // (kept for callers that think in maps: same as its region)
void traffic_init(World *w, int count, V3 avoid);
int traffic_region(void);                           // the region the AI cars are driving in, or -1
void traffic_clear(World *w);                       // remove all AI cars (frees their slots at the top)
void traffic_forget_slot(int slot);                 // a slot was reused for something else
int traffic_is_ai(int slot);
int traffic_respawns(void);
void traffic_debug(int why[4]);                     // respawn reasons: stuck, off route, flipped, damaged                         // AI cars respawned since traffic_init (wrecked/stuck)

// Advance signal timers and drive the AI cars (sets their controls). `player` is avoided when respawning.
void traffic_update(World *w, float dt, V3 player);

// Police. A pursuit sends every patrol car after car 0 until it is called off.
void traffic_pursue(World *w, int on);
int traffic_pursuing(void);
int traffic_is_police(int slot);                    // an AI patrol car
float traffic_police_dist(const World *w, V3 p);    // to the nearest patrol car that can still drive (1e9: none)

// Ambulances. One AI car is rebuilt out of sight as an ambulance and drives to the scene with its
// siren on (-1: no traffic in that region). It waits there until released, then rejoins traffic.
int traffic_dispatch_ambulance(World *w, V3 scene, V3 player);
int traffic_responding(int slot);                   // still on its call
int traffic_on_scene(const World *w, int slot);     // stopped at the scene
void traffic_release(World *w, int slot);

// Signals, for rendering: one head per junction approach.
int traffic_signal_count(void);
// Head centre (5.4 m up, over the approach lane, on the far side of the junction), the direction it
// faces (back toward oncoming cars), the pole base at the far-right corner, and the lamp state.
void traffic_signal(int i, V3 *head, V3 *facing, V3 *pole, int *state);

#endif
