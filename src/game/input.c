// Keys and what they do: modes, menus, getting in and out, and the controls of whatever is being driven.
#include "game/input.h"
#include "gfx/car_draw.h"
#include "gfx/city.h"
#include "gfx/destruction_fx.h"
#include "gfx/env.h"
#include "gfx/mesh.h"
#include "gfx/precip.h"
#include "gfx/skids.h"
#include "game/customize.h"
#include "game/destinations.h"
#include "game/dev_hooks.h"
#include "game/game.h"
#include "game/police.h"
#include "game/rescue.h"
#include "game/sound.h"
#include "game/state.h"
#include "game/walker.h"
#include "game/world_flow.h"
#include "ui/hud.h"
#include "ui/picker.h"
#include "ui/teleport.h"

// Tab, R, Q, N, X, J: change what is driven, reset it, add or remove other cars.
static void vehicle_keys(Game *g) {
    Car *pc = &g->world.cars[0];
    if (IsKeyPressed(KEY_TAB) && (g->air || g->hel) && !pickerOpen) {      // car -> airliner on the runway -> helicopter on the pad -> car
        if (player.flying == 1) { g->air->pilot = 0; g->air->thr = 0; g->air->pitch = g->air->roll = g->air->yaw = 0; g->air->brake = 1; }
        if (player.flying == 2) g->hel->pilot = 0;          // it slows to a hover and lets itself down
        do player.flying = (player.flying + 1) % 3; while ((player.flying == 1 && !g->air) || (player.flying == 2 && !g->hel));
        player.onFoot = 0;
        if (player.flying == 1) g->air->pilot = 1;
        if (player.flying == 2) g->hel->pilot = 1;
        g->camYawOff = 0;
    }
    g->ap = player.flying == 2 ? g->hel : g->air;
    if (IsKeyPressed(KEY_R)) {
        if (player.flying == 1) { world_respawn_plane(&g->world); g->ap->thr = 0; }
        else if (player.flying == 2) world_respawn_heli(&g->world);
        else spawn_player(&g->world);
    }
    if (IsKeyPressed(KEY_Q) && !player.flying && !player.onFoot) {       // recover: upright where you are, keep heading, fresh car
        float hdg = atan2f(pc->fwd.z, pc->fwd.x), fuel = pc->fuel;
        V3 p = pc->pos;
        skids_forget(0);
        sndHush = 0.3f;
            car_build_vehicle(pc, player.vehicle, v3(p.x, lth(p.x, p.z) + vehicle_def(player.vehicle)->spawnH + 0.2f, p.z), -hdg, player_paint());
        pc->fuel = fuel;                                // a fresh car, but not a free tank
    }
    if (IsKeyPressed(KEY_N) && !player.flying) {       // drop a parked truck ahead, side-on (unless that's inside a building)
        float hdg = atan2f(pc->fwd.z, pc->fwd.x);
        V3 p = vadd(pc->pos, vscale(vnorm(v3(pc->fwd.x, 0, pc->fwd.z)), 20.0f));
        p.y = lth(p.x, p.z);
        if (!world_point_solid(&g->world, vadd(p, v3(0, 1.0f, 0)))) {
            int slot = g->world.ncars < MAX_CARS ? g->world.ncars++ : g->nextSlot;
            if (slot == g->nextSlot) g->nextSlot = g->nextSlot + 1 >= MAX_CARS ? 1 : g->nextSlot + 1;
            int ty = slot % VEH_COUNT;
            traffic_forget_slot(slot);
            skids_forget(slot);
            car_build_vehicle(&g->world.cars[slot], ty, v3(p.x, p.y + vehicle_def(ty)->spawnH + 0.1f, p.z), -hdg + PI / 2, PALETTE[slot % 8]);
            g->world.cars[slot].ctl = (Controls){0, 0.6f, 0, 1};
        }
    }
    if (IsKeyPressed(KEY_X)) { traffic_clear(&g->world); law_reset(&g->world); player.trafficOn = 0; g->world.ncars = 1; g->nextSlot = 1; }
    if (IsKeyPressed(KEY_J)) {
        player.trafficOn = !player.trafficOn;
        if (player.trafficOn) traffic_init(&g->world, TRAFFIC_CARS, pc->pos); else traffic_clear(&g->world);
        law_reset(&g->world);
        g->nextSlot = g->world.ncars;
    }
}

// The teleport menu: while it is up it takes the keys.
static void teleport_keys(Game *g) {
    if (teleOpen) {
        int go = -1, rows = TELE_ROWS;
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) teleSel = (teleSel + 1) % NTELE;
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) teleSel = (teleSel + NTELE - 1) % NTELE;
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) teleSel = teleSel < rows ? (int)fminf(teleSel + rows, NTELE - 1) : teleSel;
        if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) teleSel = teleSel >= rows ? teleSel - rows : teleSel;
        for (int d = 0; d < NTELE && d < 10; d++) if (IsKeyPressed(d == 9 ? KEY_ZERO : KEY_ONE + d)) go = d;
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) go = teleSel;
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_M)) teleOpen = 0;
        else if (go >= 0) {
            if (player.flying == 1) { g->air->pilot = 0; g->air->thr = 0; g->air->brake = 1; }
            if (player.flying == 2) g->hel->pilot = 0;
            player.flying = 0; teleOpen = 0;
            int fly = teleport_any(&g->world, go, &g->nextSlot);
            if (fly) {                                   // straight into the cockpit
                Airframe *A = fly == 1 ? g->air : g->hel;
                player.flying = fly; player.onFoot = 0; g->camYawOff = 0;
                A->pilot = 1; A->thr = 0;
                if (fly == 1) { A->brake = 1; A->flaps = 0.5f; }
            }
        }
    } else if (IsKeyPressed(KEY_M) && !pickerOpen) { teleOpen = 1; teleSel = startDest; }
}

// Switches that take effect at once.
static void toggle_keys(Game *g) {
    Car *pc = &g->world.cars[0];
    if (IsKeyPressed(KEY_U)) {                      // rebuild every knocked-down building
        int n = world_reset_buildings(&g->world);
        if (n > 0) { destruction_reset(); build_city_meshes(&g->world); audio_play_ui(SND_CHIME, 0.8f); }
        hud_toast(n ? TextFormat("%d BUILDING%s REBUILT", n, n == 1 ? "" : "S") : "NOTHING TO REBUILD");
    }
    if (IsKeyPressed(KEY_Z)) { soundOff = !soundOff; hud_toast(soundOff ? "SOUND OFF" : "SOUND ON"); }
    hooks_siren(pc);
    if (IsKeyPressed(KEY_I) && !player.flying && !player.onFoot) {       // lights and siren: the police SUV and the ambulance
        if (car_has_beacons(pc) && !pc->exploded) { pc->siren = !pc->siren; hud_toast(pc->siren ? "SIREN ON" : "SIREN OFF"); }
        else hud_toast("NO SIREN ON THIS VEHICLE");
    }
    if (IsKeyPressed(KEY_B)) g->beamView = !g->beamView;
    if (IsKeyPressed(KEY_C)) g->camMode = !g->camMode;
    if (IsKeyPressed(KEY_P)) g->paused = !g->paused;
    if (IsKeyPressed(KEY_T)) g->slowmo = !g->slowmo;
    if (IsKeyPressed(KEY_H) || IsKeyPressed(KEY_F1)) g->help = !g->help;
    if (IsKeyPressed(KEY_F2)) g->fancy = !g->fancy;           // sun shadows + ambient occlusion
    if (IsKeyPressed(KEY_K)) { skidCount = 0; skidHead = 0; }
    if (IsKeyPressed(KEY_G) && !player.flying && !player.onFoot) car_pop_tailgate(pc);
}

// F: get out of whatever you are in, or into whatever you are standing beside.
static void enter_exit(Game *g) {
    Car *pc = &g->world.cars[0];
    int near = -1, nearKind = 0; float nd = 1e9f;      // kind: 0 car, 1 airliner, 2 helicopter
    footPrompt[0] = 0;
    if (player.onFoot && !player.flying) {
        for (int i = 0; i < g->world.ncars; i++) {
            const Car *c = &g->world.cars[i];
            if (!c->active || c->exploded) continue;
            float dx = fmaxf(fmaxf(c->bmin.x - player.walker.p.x, player.walker.p.x - c->bmax.x), 0), dz = fmaxf(fmaxf(c->bmin.z - player.walker.p.z, player.walker.p.z - c->bmax.z), 0), d = sqrtf(dx * dx + dz * dz);
            if (d < 1.4f && d < nd) { nd = d; near = i; nearKind = 0; }
        }
        const Airframe *cand[2] = {g->air, g->hel};
        for (int k = 0; k < 2; k++) {
            const Airframe *A = cand[k];
            if (!A || A->c.exploded) continue;
            float dx = fmaxf(fmaxf(A->c.bmin.x - player.walker.p.x, player.walker.p.x - A->c.bmax.x), 0), dz = fmaxf(fmaxf(A->c.bmin.z - player.walker.p.z, player.walker.p.z - A->c.bmax.z), 0), d = sqrtf(dx * dx + dz * dz);
            if (d < (k ? 2.0f : 3.0f) && d < nd) { nd = d; near = k; nearKind = k + 1; }
        }
        if (near >= 0) snprintf(footPrompt, sizeof footPrompt, "[F]  GET IN %s", nearKind == 1 ? "THE AIRLINER" : nearKind == 2 ? "THE HELICOPTER" : near == 0 ? "YOUR CAR" : vehicle_def(g->world.cars[near].type)->name);
    }
    int fKey = IsKeyPressed(KEY_F);
    hooks_fkey(&fKey);
    if (fKey && !teleOpen && !pickerOpen) {
        if (player.flying) {                                   // out of an aircraft: only once it is down and stopped
            if (g->ap->onGround && g->ap->airspeed < 3.0f && g->ap->agl < 1.0f) {
                V3 l = vscale(g->ap->right, -1.0f);
                V3 at = player.flying == 2 ? vadd(g->ap->pos, vscale(l, 2.8f)) : vadd(vsub(g->ap->c.n[g->ap->noseNode].p, vscale(g->ap->fwd, 6.0f)), vscale(l, 4.5f));
                g->ap->pilot = 0; g->ap->thr = 0;
                if (player.flying == 1) { g->ap->brake = 1; g->ap->pitch = g->ap->roll = g->ap->yaw = 0; }
                player.flying = 0; player.onFoot = 1; g->camMode = 0;
                me_place(&g->world, at, atan2f(l.z, l.x));
            } else hud_toast(player.flying == 2 ? "LAND FIRST" : "STOP ON THE GROUND FIRST");
        } else if (!player.onFoot) {                           // out of the car, on the driver's side if there is room
            if (fabsf(vdot(pc->vel, pc->fwd)) > 4.0f) hud_toast("SLOW DOWN TO GET OUT");
            else {
                float side = pc->def->beltHalf + 0.75f;
                V3 seat = car_local_to_world(pc, v3(pc->def->seat.x, pc->def->seat.y, 0));
                V3 at = vadd(seat, vscale(pc->right, -side));
                if (me_blocked(&g->world, at.x, at.z, lth(at.x, at.z))) at = vadd(seat, vscale(pc->right, side));
                at.y = lth(at.x, at.z);
                player.onFoot = 1; g->camMode = 0;
                me_place(&g->world, at, atan2f(pc->fwd.z, pc->fwd.x));
                pc->siren = 0;
            }
        } else if (near >= 0) {                         // in: a car (it becomes yours), or one of the aircraft
            if (nearKind == 0) {
                if (near != 0) {
                    static Car tmp;
                    tmp = g->world.cars[0]; g->world.cars[0] = g->world.cars[near]; g->world.cars[near] = tmp;
                    traffic_forget_slot(near);
                    skids_forget(near);
                    g->world.cars[near].ctl = (Controls){0, 0.6f, 0, 1};
                    g->world.cars[near].siren = 0;
                }
                skids_forget(0);
                sndHush = 0.3f;
                player.vehicle = g->world.cars[0].type;
                player.onFoot = 0;
            } else {
                player.flying = nearKind;
                Airframe *A = nearKind == 1 ? g->air : g->hel;
                A->pilot = 1;
                if (nearKind == 1) A->brake = 1;
                player.onFoot = 0; g->camYawOff = 0;
            }
        } else hud_toast("NOTHING TO GET INTO HERE");
    }
}

// Weather, the vehicle picker and the lighting.
static void look_keys(Game *g) {
    Car *pc = &g->world.cars[0];
    if (IsKeyPressed(KEY_O)) {
        int was = weather == 3;
        weather = (weather + 1) % WEATHER_COUNT;
        dropsInit = 0;                               // reseed precipitation for the new weather
        if ((weather == 3) != was) { snowCover = weather == 3 ? 1.0f : 0.0f; build_world_meshes(&g->world); }
    }
    if (IsKeyPressed(KEY_V) && !player.flying && !teleOpen && !player.onFoot) { pickerOpen = !pickerOpen; pickerSel = player.vehicle; }
    else if (pickerOpen) {
        if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) pickerSel = (pickerSel + VEH_COUNT - 1) % VEH_COUNT;
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) pickerSel = (pickerSel + 1) % VEH_COUNT;
        if (IsKeyPressed(KEY_ESCAPE)) pickerOpen = 0;
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {      // swap in place, keeping the heading
            player.vehicle = pickerSel; pickerOpen = 0;
            float hdg = atan2f(pc->fwd.z, pc->fwd.x);
            V3 p = pc->pos;
            skids_forget(0);
            sndHush = 0.3f;
            car_build_vehicle(pc, player.vehicle, v3(p.x, lth(p.x, p.z) + vehicle_def(player.vehicle)->spawnH + 0.2f, p.z), -hdg, player_paint());
        }
    }
    if (IsKeyPressed(KEY_L)) { set_env((envIdx + 1) % (int)(sizeof ENVS / sizeof ENVS[0])); build_world_meshes(&g->world); }
}

void input_keys(Game *g) {
    customize_frame(g);
    if (customOpen) return;                          // the customize menu has the keys (and the mouse over it)
    vehicle_keys(g);
    if (IsKeyPressed(KEY_ONE) && !teleOpen && !pickerOpen) rescue_toggle_shift(g);   // on call / off duty (before the menu can take the key)
    teleport_keys(g);
    toggle_keys(g);
    enter_exit(g);
    look_keys(g);
}

// Held keys become the controls of the car, the aircraft or the walker.
void input_controls(Game *g) {
    Car *pc = &g->world.cars[0];
    int up = IsKeyDown(KEY_W) || IsKeyDown(KEY_UP);
    int down = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);
    int left = IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT);
    int right = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT);
    if (customOpen) up = down = left = right = 0;    // typing in the customize menu flies nothing
    g->vF = vdot(pc->vel, pc->fwd);
    g->ctl = (Controls){0, 0, (float)(left - right), IsKeyDown(KEY_SPACE)};
    hooks_car_controls(&g->ctl);
    if (up) { if (g->vF < -1.0f) g->ctl.brake = 1; else g->ctl.throttle = 1; }
    if (down) { if (g->vF > 1.0f) g->ctl.brake = 1; else g->ctl.throttle = -1; }
    if (pickerOpen || teleOpen || customOpen) g->ctl = (Controls){0, 0, 0, 1};
    if (player.flying == 2) {
        // Cyclic, pedals and collective go to the helicopter.
        g->ctl = (Controls){0, 0, 0, 1};
        g->ap->pitch = (float)(down - up);
        g->ap->roll = (float)(right - left);
        g->ap->yaw = customOpen ? 0.0f : (float)(IsKeyDown(KEY_E) - IsKeyDown(KEY_Q));
        g->ap->thr = fminf(fmaxf(g->ap->thr + 0.35f * g->dt * (float)((IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) - (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL))), 0.0f), 1.0f);
        hooks_heli_controls(g->ap);
        if (g->ap->c.exploded) world_respawn_heli(&g->world);
    } else if (player.flying) {
        // Stick, rudder, throttle lever, flaps and brakes go to the airframe; the car waits with its handbrake on.
        g->ctl = (Controls){0, 0, 0, 1};
        g->ap->pitch = (float)(down - up);
        g->ap->roll = (float)(right - left);
        g->ap->yaw = customOpen ? 0.0f : (float)(IsKeyDown(KEY_E) - IsKeyDown(KEY_Q));
        g->ap->thr = fminf(fmaxf(g->ap->thr + 0.5f * g->dt * (float)((IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) - (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL))), 0.0f), 1.0f);
        if (IsKeyPressed(KEY_G) && !customOpen) g->ap->flaps = g->ap->flaps < 0.25f ? 0.5f : g->ap->flaps < 0.75f ? 1.0f : 0.0f;
        g->ap->brake = IsKeyDown(KEY_SPACE) && !customOpen ? 1.0f : 0.0f;
        hooks_plane_controls(g->ap);
        if (g->ap->c.exploded) { world_respawn_plane(&g->world); g->ap->thr = 0; }
    }
    if (player.onFoot && !player.flying) {                        // walking: the car waits with its handbrake on
        float turn = (float)(right - left), walk = (float)(up - down);
        hooks_walk(&turn, &walk);
        if (pickerOpen || teleOpen || customOpen) turn = walk = 0;
        me_update(&g->world, g->paused ? 0.0f : g->dt * (g->slowmo ? 0.2f : 1.0f), turn, walk, IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT), IsKeyPressed(KEY_SPACE));
        g->ctl = (Controls){0, 0.6f, 0, 1};
    }
    pc->ctl = g->ctl;
    g->playerAt = player.flying ? g->ap->pos : player.onFoot ? player.walker.p : pc->pos;
}
