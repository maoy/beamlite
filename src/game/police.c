// The law: hit-and-run, pursuit and arrest.
#include "game/police.h"
#include "game/state.h"
#include "ui/hud.h"
#include "game/sound.h"
#include "game/dev_hooks.h"

int lawState;
static V3 lawScene;
float lawT, lawHeld, lawLost, lawPrevSpeed, lawGrace;
static float lawDmg[MAX_CARS]; static int lawBroken[MAX_CARS];
void law_reset(World *w) { lawState = LAW_CLEAR; lawT = lawHeld = lawLost = 0; lawGrace = 1.0f; traffic_pursue(w, 0); }
static const char *crime;            // law_crime's, until law_frame takes it
void law_crime(const char *what) { crime = what; }
void law_frame(World *w, float dt, int flying) {
    const Car *pc = &w->cars[0];
    float speed = vlen(pc->vel);
    V3 you = player.onFoot ? player.walker.p : pc->pos;                   // where the player is (out of the car, on foot)
    float yourSpeed = player.onFoot ? vlen(player.walker.v) : speed;
    // Did the player's car just hit someone? Another car close by took damage while the player was moving.
    int hit = 0, hitPolice = 0;
    for (int j = 1; j < w->ncars; j++) {
        const Car *c = &w->cars[j];
        int hurt = c->active && (c->brokenBeams > lawBroken[j] || c->damage > lawDmg[j] + 0.2f);
        lawDmg[j] = c->active ? c->damage : 0; lawBroken[j] = c->active ? c->brokenBeams : 0;
        if (!hurt || lawGrace > 0 || flying || vlen(vsub(c->pos, pc->pos)) > 8.0f || fmaxf(speed, lawPrevSpeed) < 2.0f) continue;
        if (traffic_is_police(j)) { if (!traffic_pursuing()) hitPolice = 1; continue; }    // a patrol car ramming you is not your offence
        hit = 1;
    }
    lawPrevSpeed = speed;
    const char *what = crime; crime = NULL;
    if (what && !flying) hit = 1;
    if (lawGrace > 0) lawGrace -= dt;
    if (hooks.wanted && lawState != LAW_WANTED && lawGrace <= 0) hitPolice = 1;     // scripted runs: start wanted
    if (flying || (!pc->active && !player.onFoot)) { if (lawState != LAW_CLEAR) law_reset(w); return; }
    if (lawState == LAW_CLEAR && hit) {
        lawState = LAW_AT_SCENE; lawScene = you; lawT = 0;
        const char *did = what ? what : "YOU HIT A CAR";
        hud_toast(traffic_police_dist(w, you) < 1e8f ? TextFormat("%s: STAY AT THE SCENE", did) : did);
    } else if (lawState == LAW_AT_SCENE) {
        lawT += dt;
        if (hit) { lawScene = you; lawT = 0; }
        if (vlen(vsub(you, lawScene)) > 30.0f) hitPolice = 1;                  // drove off
        else if (lawT > 12.0f) { lawState = LAW_CLEAR; hud_toast("DETAILS EXCHANGED: FREE TO GO"); }
    }
    if (hitPolice && lawState != LAW_WANTED) {
        if (traffic_police_dist(w, you) > 1e8f) { lawState = LAW_CLEAR; return; }      // no police about (traffic is off)
        lawState = LAW_WANTED; lawHeld = lawLost = 0;
        traffic_pursue(w, 1);
        hud_toast("HIT AND RUN: POLICE IN PURSUIT");
    }
    if (lawState == LAW_WANTED) {
        float d = traffic_police_dist(w, you);
        lawHeld = d < 15.0f && yourSpeed < 1.5f ? lawHeld + dt : 0;
        lawLost = d > 95.0f ? lawLost + dt : 0;
        if (lawHeld > 3.0f) { law_reset(w); hud_toast("BUSTED"); }
        else if (lawLost > 12.0f) { law_reset(w); hud_toast("YOU LOST THEM"); }
    }
}
