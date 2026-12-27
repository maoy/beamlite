// One frame of the world moving on: traffic and the law, physics, what the crashes set off, and effects.
#include "game/simulate.h"
#include "core/clock.h"
#include "core/util.h"
#include "gfx/crash_fx.h"
#include "gfx/destruction_fx.h"
#include "gfx/env.h"
#include "gfx/heli_fx.h"
#include "gfx/precip.h"
#include "gfx/props.h"
#include "gfx/scene_newyork.h"
#include "gfx/shards.h"
#include "gfx/skids.h"
#include "gfx/spray.h"
#include "gfx/stations.h"
#include "gfx/tree_field.h"
#include "game/destinations.h"
#include "game/dev_hooks.h"
#include "game/game.h"
#include "game/police.h"
#include "game/customize.h"
#include "game/rescue.h"
#include "game/sound.h"
#include "maps/stations.h"
#include "game/state.h"
#include "game/walker.h"
#include "game/world_flow.h"
#include "ui/hud.h"
#include "ui/picker.h"
#include "ui/teleport.h"
#include "regions/region_info.h"

// Traffic follows the player from region to region; the law keeps watch.
static void traffic_and_law(Game *g) {
    traffic_update(&g->world, g->paused ? 0.0f : g->dt * (g->slowmo ? 0.2f : 1.0f), g->playerAt);
    {   // Driving into another region: say where, and deal the traffic (and any chase) there.
        static int lastReg = -2; static float roadT;
        V3 at = g->playerAt;
        int reg = region_at(at.x, at.z);
        if (reg >= 0 && reg != lastReg && lastReg != -2 && !teleOpen) hud_toast(region_get(reg)->name);
        if (reg >= 0) lastReg = reg; else if (lastReg == -2) lastReg = -1;
        if (player.trafficOn && !player.flying && reg >= 0 && reg != traffic_region()) {
            if (hooks.prof) printf("into %s at x %.0f: traffic redealt there\n", region_get(reg)->name, at.x);
            traffic_clear(&g->world);
            traffic_init(&g->world, TRAFFIC_CARS, at);
            if (lawState == LAW_WANTED) traffic_pursue(&g->world, 1);
            g->nextSlot = g->world.ncars;
        }
        if ((roadT -= g->dt) <= 0) { roadT = 1.0f; set_road_rects(at); }
    }
    if (!g->paused) law_frame(&g->world, g->dt * (g->slowmo ? 0.2f : 1.0f), player.flying);
}

// Fixed physics substeps, then what changed: damage, glass, buildings and debris.
static void physics_and_damage(Game *g) {
    const float H = 1.0f / SIM_HZ;
    if (!g->paused) g->acc += g->dt * (g->slowmo ? 0.2f : 1.0f);
    g->steps = 0;
    double subT0 = hooks.prof ? GetTime() : 0;
    while (g->acc >= H && g->steps < 80) { world_substep(&g->world, H); g->acc -= H; g->steps++; }
    if (hooks.prof) { prof_sub += GetTime() - subT0; prof_substeps += g->steps; }
    if (g->steps >= 80) g->acc = 0;
    for (int i = 0; i < g->world.ncars; i++) {
        Car *c = &g->world.cars[i];
        car_update_frame(c);
        car_update_damage(c);
        if (c->exploded && c->active) {
            audio_play(SND_EXPLODE, 0.9f, c->pos.x, c->pos.y, c->pos.z);
            if (i == 0 && player.onFoot) c->active = 0;            // your empty car is gone; you are fine
            else if (i == 0) spawn_player(&g->world);
            else c->active = 0;
        }
    }
    for (int i = 0; i < g->world.ncars; i++)
        if (g->world.cars[i].glassNew) {
            int np = 0; for (unsigned m = g->world.cars[i].glassNew; m; m &= m - 1) np++;
            audio_play(SND_GLASS, fminf(1.0f, 0.45f + 0.15f * np), g->world.cars[i].pos.x, g->world.cars[i].pos.y, g->world.cars[i].pos.z);
            spawn_glass(&g->world.cars[i], g->world.cars[i].glassNew); g->world.cars[i].glassNew = 0;
        }
    update_destruction(&g->world, g->paused ? 0.0f : g->dt * (g->slowmo ? 0.2f : 1.0f));
    update_debris(&g->world, g->paused ? 0.0f : g->dt * (g->slowmo ? 0.2f : 1.0f));
    unsigned blown = stations_update_fx(&g->world, g->paused ? 0.0f : g->dt * (g->slowmo ? 0.2f : 1.0f));
    for (int st = 0; st < MAX_STATIONS; st++) {               // a filling station went up
        if (!(blown & (1u << st))) continue;
        if (player.onFoot && !player.flying) me_blast(g->world.stn[st].blastP, BLAST_R);
        rescue_casualty(&g->world, g->world.stn[st].blastP, 1, g->playerAt);
        if (g->world.stn[st].blownByPlayer) law_crime("YOU BLEW UP A FILLING STATION");
        else hud_toast("A FILLING STATION BLEW UP");
    }
}

// Fuel: warnings as it runs low and out, and filling up (or charging) at a station's pump with E.
// The fuel truck, stopped beside the airliner or the helicopter on the ground, refuels it with E.
static int truck_refuel(Game *g) {
    static int pumping;
    Car *pc = &g->world.cars[0];
    if (pc->type != VEH_FUELTRUCK || vlen(pc->vel) > 1.0f) { pumping = 0; return 0; }
    Airframe *best = NULL; float bd = 15.0f;                 // the hose reaches 15 m
    const int ids[2] = {g->world.flyable, g->world.heli};
    for (int k = 0; k < 2; k++) {
        if (ids[k] < 0) continue;
        Airframe *A = &g->world.air[ids[k]];
        if (A->c.exploded || A->pilot || !(A->onGround || A->asleep)) continue;     // (a parked one is asleep: on the ground)
        float dx = fmaxf(fmaxf(A->c.bmin.x - pc->pos.x, pc->pos.x - A->c.bmax.x), 0), dz = fmaxf(fmaxf(A->c.bmin.z - pc->pos.z, pc->pos.z - A->c.bmax.z), 0);
        float d = sqrtf(dx * dx + dz * dz);
        if (d < bd) { bd = d; best = A; }
    }
    if (!best) { pumping = 0; return 0; }
    const char *what = best->kind == AC_HELI ? "THE HELICOPTER" : "THE AIRLINER";
    if (best->fuel >= 0.999f) { snprintf(fuelPrompt, sizeof fuelPrompt, "%s IS FULL", what); pumping = 0; return 1; }
    if (pc->ctl.throttle != 0.0f) pumping = 0;
    if (!pumping) {
        snprintf(fuelPrompt, sizeof fuelPrompt, "[E]  REFUEL %s   %.0f%%", what, 100 * best->fuel);
        if (IsKeyPressed(KEY_E) && !pickerOpen && !customOpen) pumping = 1;
        return 1;
    }
    if (!g->paused) best->fuel = fminf(1.0f, best->fuel + g->dt * (g->slowmo ? 0.2f : 1.0f) * (best->kind == AC_HELI ? 0.12f : 0.06f));
    snprintf(fuelPrompt, sizeof fuelPrompt, "REFUELLING %s   %.0f%%", what, 100 * best->fuel);
    if (best->fuel >= 1.0f) { pumping = 0; hud_toast(best->kind == AC_HELI ? "HELICOPTER REFUELLED" : "AIRLINER REFUELLED"); audio_play_ui(SND_CHIME, 0.6f); }
    return 1;
}

// While flying: warnings as the tanks run low, and when the engines stop.
static void flight_fuel(Game *g) {
    static int warnedLow, warnedOut;
    if (!player.flying || !g->ap) return;
    const Airframe *A = g->ap;
    if (A->fuel < 0.12f && !warnedLow) { hud_toast("LOW FUEL: LAND NEAR THE FUEL TRUCK"); warnedLow = 1; }
    if (A->fuel <= 0.0f && !warnedOut) { hud_toast(A->kind == AC_HELI ? "OUT OF FUEL: ENGINE OUT" : "OUT OF FUEL: ENGINES OUT"); warnedOut = 1; }
    if (A->fuel > 0.2f) warnedLow = 0;
    if (A->fuel > 0.05f) warnedOut = 0;
}

static void fuel_stop(Game *g) {
    static int filling, warnedLow, warnedOut;
    Car *pc = &g->world.cars[0];
    fuelPrompt[0] = 0;
    flight_fuel(g);
    if (player.flying || player.onFoot || !pc->active || pc->exploded) { filling = 0; return; }
    if (truck_refuel(g)) { filling = 0; return; }
    int ev = pc->def->electric;
    if (pc->fuel < 0.15f && !warnedLow) { hud_toast(ev ? "BATTERY LOW: FIND A CHARGER" : "LOW FUEL: FIND A FILLING STATION"); warnedLow = 1; }
    if (pc->fuel <= 0.0f && !warnedOut) { hud_toast(ev ? "BATTERY FLAT" : "OUT OF FUEL"); warnedOut = 1; }
    if (pc->fuel > 0.2f) warnedLow = 0;
    if (pc->fuel > 0.05f) warnedOut = 0;
    int sp = station_pump_near(pc->pos.x, pc->pos.z);
    if (sp >= 0 && g->world.stn[sp].blown) {                  // nothing to fill up from here until it is rebuilt (U)
        if (vlen(pc->vel) < 1.0f) snprintf(fuelPrompt, sizeof fuelPrompt, "NO FUEL: THIS STATION IS WRECKED  [U] REBUILD");
        filling = 0; return;
    }
    int atPump = sp >= 0 && vlen(pc->vel) < 1.0f;
    if (!atPump || pc->ctl.throttle != 0.0f) filling = 0;
    if (!atPump || pc->fuel >= 0.999f) return;
    if (!filling) {
        snprintf(fuelPrompt, sizeof fuelPrompt, ev ? "[E]  CHARGE   %.0f%%" : "[E]  FILL UP   %.0f%%", 100 * pc->fuel);
        if (IsKeyPressed(KEY_E) && !pickerOpen && !customOpen) filling = 1;
        return;
    }
    if (!g->paused) pc->fuel = fminf(1.0f, pc->fuel + g->dt * (g->slowmo ? 0.2f : 1.0f) * (ev ? 0.10f : 0.14f));
    snprintf(fuelPrompt, sizeof fuelPrompt, ev ? "CHARGING   %.0f%%" : "FILLING   %.0f%%", 100 * pc->fuel);
    if (pc->fuel >= 1.0f) { filling = 0; hud_toast(ev ? "FULLY CHARGED" : "TANK FULL"); audio_play_ui(SND_CHIME, 0.6f); }
}

// Rubber ducks: get up to one in whatever you are driving or flying, press Y.
static void duck_hunt(Game *g) {
    const Car *you = player.flying && g->ap ? &g->ap->c : &g->world.cars[0];
    int di = -1;
    if (player.onFoot && !player.flying) {
        float bd = 2.0f * 2.0f;
        for (int i = 0; i < g->world.nduck; i++) {
            if (g->world.duck[i].found) continue;
            V3 q = duck_pos(&g->world, &g->world.duck[i], 0), d = vsub(q, player.walker.p);
            float h = d.x * d.x + d.z * d.z;
            if (h < bd && fabsf(d.y - 0.3f) < 2.0f) { bd = h; di = i; }
        }
    } else di = duck_near(&g->world, you);
    if (di >= 0 && !player.duckInReach) { V3 q = duck_pos(&g->world, &g->world.duck[di], 0); audio_play(SND_QUACK, 0.45f, q.x, q.y, q.z); }   // it greets you
    player.duckInReach = di >= 0;
    if (di >= 0 && IsKeyPressed(KEY_Y) && !pickerOpen && !customOpen) {
        audio_play_ui(SND_QUACK, 0.9f);
        g->world.duck[di].found = 1;
        player.duckFound[di] = 1;
        int nf = 0; for (int i = 0; i < g->world.nduck; i++) nf += g->world.duck[i].found;
        V3 q = duck_pos(&g->world, &g->world.duck[di], (float)game_time());
        for (int k = 0; k < 24; k++) fx_emit(FX_SPARK, vadd(q, v3(0, 0.3f, 0)), vadd(frand3(3.0f), v3(0, 3.0f + 2.0f * frand(), 0)), 0.3f + 0.3f * frand(), 0.25f + 0.3f * frand());
        hud_toast(nf == g->world.nduck ? TextFormat("ALL %d DUCKS FOUND!", nf) : TextFormat("RUBBER DUCK  %d / %d", nf, g->world.nduck));
    }
}

// Particles, marks and everything else that only shows.
static void effects(Game *g) {
    update_shards(g->paused ? 0.0f : g->dt * (g->slowmo ? 0.2f : 1.0f));
    if (g->steps) update_skids(&g->world);
    refresh_tree_patches(&g->world);
    refresh_poles(&g->world);
    for (int i = 0; i < g->world.ncars; i++) g->world.cars[i].grip = weather_grip();
    {
        float sdt = g->paused ? 0.0f : g->dt * (g->slowmo ? 0.2f : 1.0f);
        if (weather >= 2) update_rain(v3(g->camPos.x, g->camPos.y, g->camPos.z), sdt);
        emit_spray(&g->world, sdt);
        update_spray(sdt);
        unsigned boom = emit_crash_fx(&g->world, sdt);
        for (int ai = 0; ai < g->world.nplanes; ai++) {         // an aircraft hit something at over 120 kt and went up
            if (!(boom & (1u << ai))) continue;
            Airframe *A = &g->world.air[ai];
            float R = A->kind == AC_HELI ? 20.0f : 34.0f;
            rescue_casualty(&g->world, A->blastP, 1, g->playerAt);
            if (A->pilot && player.flying && g->ap == A) {      // thrown clear: out to one side of the fireball, on foot and knocked flat
                V3 v = v3(A->velLag.x, 0, A->velLag.z), side = vlen(v) > 1.0f ? vnorm(v3(-v.z, 0, v.x)) : v3(0, 0, 1);
                V3 at = vadd(vadd(A->blastP, vscale(side, 0.45f * R)), vscale(vnorm(v), vlen(v) > 1.0f ? 8.0f : 0.0f));
                A->pilot = 0; A->thr = 0;
                player.flying = 0; player.onFoot = 1; g->camMode = 0;
                me_place(&g->world, at, atan2f(side.z, side.x));
                me_blast(A->blastP, R);
                hud_toast("YOU HIT IT AT OVER 120 KT: THROWN CLEAR OF THE WRECK");
            } else {
                if (player.onFoot && !player.flying) me_blast(A->blastP, R);
                hud_toast("AN AIRCRAFT CRASHED AND BLEW UP");
            }
        }
        for (int r = 0; r < NREGIONS; r++)           // whatever a region does of its own accord
            if (REGION_INFO[region_get(r)->map].ambient) REGION_INFO[region_get(r)->map].ambient(r, g->camPos, sdt);
        heli_fx(&g->world, sdt);
        update_fx(sdt);
    }
}

void simulate_frame(Game *g) {
    traffic_and_law(g);
    prof_mark(0);
    physics_and_damage(g);
    duck_hunt(g);
    fuel_stop(g);
    hooks_casualty(g);
    if (!g->paused) rescue_frame(g, g->dt * (g->slowmo ? 0.2f : 1.0f));
    effects(g);
}
