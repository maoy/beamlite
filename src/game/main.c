// The window, the frame loop and shutdown.
#include "app.h"
#include "core/clock.h"
#include "core/util.h"
#include "gfx/env.h"
#include "gfx/mesh.h"
#include "gfx/terrain_mesh.h"
#include "gfx/props.h"
#include "gfx/scene_newyork.h"
#include "gfx/markings.h"
#include "gfx/screens.h"
#include "gfx/city.h"
#include "gfx/trees.h"
#include "gfx/scenery.h"
#include "gfx/tree_field.h"
#include "gfx/skids.h"
#include "gfx/car_draw.h"
#include "gfx/materials.h"
#include "gfx/aircraft_draw.h"
#include "game/state.h"
#include "game/walker.h"
#include "gfx/walker_draw.h"
#include "gfx/car_lights.h"
#include "gfx/shards.h"
#include "gfx/weather.h"
#include "gfx/precip.h"
#include "gfx/spray.h"
#include "gfx/crash_fx.h"
#include "gfx/destruction_fx.h"
#include "gfx/heli_fx.h"
#include "ui/hud.h"
#include "ui/picker.h"
#include "game/destinations.h"
#include "gfx/duck_draw.h"
#include "game/sound.h"
#include "game/police.h"
#include "game/world_flow.h"
#include "ui/teleport.h"
#include "ui/frontend.h"

int main(void) {
    set_env(getenv("BEAMLITE_PROF") ? 0 : 1);       // a sunny day (scripted runs start at dusk and wet, as they always have)
    if (getenv("BEAMLITE_PROF")) weather = 1;
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE | ((getenv("BEAMLITE_PROF") && !getenv("BEAMLITE_PROF_VSYNC")) ? 0 : FLAG_VSYNC_HINT));
    InitWindow(1440, 900, "BeamLite — soft-body driving");
    if (getenv("BEAMLITE_PROF") || getenv("BEAMLITE_FE_SHOT")) SetRandomSeed(1);
    SetExitKey(KEY_NULL);
    SetTargetFPS(120);

    const char *profEnv = getenv("BEAMLITE_PROF");
    hud_load_font();
    if (!profEnv) { fe_init(); BeginDrawing(); fe_draw_splash(0); EndDrawing(); }
    post_init();
    init_spray();

    static World world;
    int nextSlot = 3;
    if (profEnv) load_world(&world, &nextSlot);                 // profiling and scripted runs go straight in
    else {                                                       // the logo, then the player picks where to start
        fe_splash();
        int m = fe_pick_map(MAP_DEFAULT, 0);
        if (getenv("BEAMLITE_FE_SHOT")) { CloseWindow(); return 0; }
        if (!WindowShouldClose()) fe_loading(m);
        startDest = MAP_START[m];
        load_world(&world, &nextSlot);
    }

    Camera3D cam = {0};
    cam.up = (Vector3){0, 1, 0};
    cam.fovy = 62;
    cam.projection = CAMERA_PERSPECTIVE;
    float camHeading = 0, camYawOff = 0, camPitch = 0.28f, camDist = 10.5f, idleOrbit = 0;
    int camMode = 0, beamView = 0, paused = 0, slowmo = 0, help = 1, fancy = 1;
    Vector3 camPos = {-10, 4, 0};

    const float H = 1.0f / SIM_HZ;
    float acc = 0;

    double profEnd = profEnv ? atof(profEnv) : 0, profT0 = GetTime(), pt = 0;
    #define PMARK(i) do { if (profEnv) { double n_ = GetTime(); if (pt) prof_acc[prof_sel][i] += n_ - pt; pt = n_; } } while (0)
    if (profEnv && getenv("BEAMLITE_MAP")) {            // BEAMLITE_MAP=<n>, BEAMLITE_WEATHER=<n>: the map and weather for screenshots
        if (getenv("BEAMLITE_PROF_DAY")) set_env(1);
        if (getenv("BEAMLITE_WEATHER")) weather = atoi(getenv("BEAMLITE_WEATHER"));
        teleport(&world, MAP_START[atoi(getenv("BEAMLITE_MAP")) % MAP_COUNT], &nextSlot);
        help = 0;
    }
    int profDrive = profEnv && getenv("BEAMLITE_DRIVE");    // BEAMLITE_DRIVE=<vehicle>,<x>,<z>,<heading deg>,<km/h>: the player cruises straight from there
    if (profDrive) {
        int dv = 0; float dx = 0, dz = 0, dh = 0, kmh = 40;
        sscanf(getenv("BEAMLITE_DRIVE"), "%d,%f,%f,%f,%f", &dv, &dx, &dz, &dh, &kmh);
        float hr = dh * PI / 180.0f;
        playerType = dv % VEH_COUNT;
        car_build_vehicle(&world.cars[0], playerType, v3(dx, lth(dx, dz) + vehicle_def(playerType)->spawnH, dz), -hr, player_paint());
        for (int i = 0; i < world.cars[0].nn; i++) world.cars[0].n[i].v = v3(cosf(hr) * kmh / 3.6f, 0, sinf(hr) * kmh / 3.6f);
    }
    int profFly = profEnv && getenv("BEAMLITE_PROF_FLY");
    if (profFly) { if (world.flyable >= 0) { flying = 1; world.air[world.flyable].pilot = 1; world.air[world.flyable].flaps = 0.5f; } }
    int profHeli = profEnv && getenv("BEAMLITE_PROF_HELI");     // scripted helicopter flight: spool up, lift off, fly east
    if (profHeli) { help = 0; if (world.heli >= 0) { flying = 2; world.air[world.heli].pilot = 1; } }
    if (profEnv && !getenv("BEAMLITE_PROF_VSYNC")) SetTargetFPS(0);
    if (profEnv && getenv("BEAMLITE_PROF_DAY")) set_env(1);
    if (profEnv && getenv("BEAMLITE_FOOT")) {             // scripted runs: start out of the car, beside it
        Car *c0 = &world.cars[0];
        onFoot = 1; me_place(&world, vadd(c0->pos, vscale(c0->right, -(c0->def->beltHalf + 0.8f))), atan2f(c0->fwd.z, c0->fwd.x));
        float fx, fz;                                    // BEAMLITE_FOOT_AT=<x>,<z>: somewhere else
        if (getenv("BEAMLITE_FOOT_AT") && sscanf(getenv("BEAMLITE_FOOT_AT"), "%f,%f", &fx, &fz) == 2) me_place(&world, v3(fx, 0, fz), 0);
    }
    if (profEnv && getenv("BEAMLITE_TELEMENU")) { teleOpen = 1; teleSel = startDest; }   // scripted runs: show the teleport menu
    if (!profEnv || getenv("BEAMLITE_PROF_SOUND")) audio_init();        // profiling runs are silent unless asked
    if (getenv("BEAMLITE_PROF_SOUND") && !strcmp(getenv("BEAMLITE_PROF_SOUND"), "mute")) soundOff = 1;   // everything runs, nothing is heard
    // BEAMLITE_PROF_CRASH=<map>,<building kind>,<vehicle>,<km/h>: the player is launched at a building's side wall.
    int profCrash = profEnv && getenv("BEAMLITE_PROF_CRASH");
    if (profCrash) {
        int cm = 0, ck = 0, cv = 0; float kmh = 120;
        sscanf(getenv("BEAMLITE_PROF_CRASH"), "%d,%d,%d,%f", &cm, &ck, &cv, &kmh);
        int creg = region_of_map(cm);
        help = 0;
        for (int b = 0, done = 0; b < world.nbld && !done; b++) {
            const Building *B = &world.bld[b];
            if (B->kind != ck || B->mx.z - B->mn.z < 4 || region_at(B->mn.x, B->mn.z) != creg) continue;
            for (int sd = 0; sd < 2 && !done; sd++) {
                float nx = sd ? -1.0f : 1.0f, x = sd ? B->mn.x - 30.0f : B->mx.x + 30.0f, z = 0.5f * (B->mn.z + B->mx.z);
                int clear = 1;
                for (float d = 1.0f; d < 30.0f && clear; d += 1.5f) clear = !world_point_solid(&world, v3(x - nx * (30.0f - d) * 0 - nx * d, lth(x - nx * d, z) + 1.0f, z));
                if (!clear) continue;
                car_build_vehicle(&world.cars[0], cv, v3(x, lth(x, z) + vehicle_def(cv)->spawnH, z), nx > 0 ? PI : 0.0f, PALETTE[0]);
                for (int i = 0; i < world.cars[0].nn; i++) world.cars[0].n[i].v = v3(-nx * kmh / 3.6f, 0, 0);
                printf("crash run: from x %.1f z %.1f towards %s, wall at x %.1f\n", x, z, nx > 0 ? "-x" : "+x", sd ? B->mn.x : B->mx.x);
                done = 1;
            }
        }
    }
    if (profEnv) printf("display %d Hz, window %dx%d (render %dx%d), vsync %s\n", GetMonitorRefreshRate(GetCurrentMonitor()), GetScreenWidth(), GetScreenHeight(), GetRenderWidth(), GetRenderHeight(), getenv("BEAMLITE_PROF_VSYNC") ? "on" : "off");   // uncapped; vsync is off via config in profile runs

    while (!WindowShouldClose()) {
        if (profEnv) {                            // BEAMLITE_PROF_FRAMES=<n>: stop after that many frames instead
            pt = GetTime();
            const char *nf = getenv("BEAMLITE_PROF_FRAMES");
            if (nf ? prof_frames[0] + prof_frames[1] >= atoi(nf) : pt - profT0 > profEnd) break;
            prof_frames[prof_sel]++;
        }
        float dt = fminf(GetFrameTime(), 1.0f / 20.0f);
        if (profEnv) dt = 1.0f / 120.0f;      // the target: a 120 Hz frame is 10 physics substeps
        Car *pc = &world.cars[0];
        Airframe *air = world.flyable >= 0 ? &world.air[world.flyable] : NULL, *hel = world.heli >= 0 ? &world.air[world.heli] : NULL;
        if ((flying == 1 && !air) || (flying == 2 && !hel)) flying = 0;

        // ---- input
        if (IsKeyPressed(KEY_TAB) && (air || hel) && !pickerOpen) {      // car -> airliner on the runway -> helicopter on the pad -> car
            if (flying == 1) { air->pilot = 0; air->thr = 0; air->pitch = air->roll = air->yaw = 0; air->brake = 1; }
            if (flying == 2) hel->pilot = 0;          // it slows to a hover and lets itself down
            do flying = (flying + 1) % 3; while ((flying == 1 && !air) || (flying == 2 && !hel));
            onFoot = 0;
            if (flying == 1) air->pilot = 1;
            if (flying == 2) hel->pilot = 1;
            camYawOff = 0;
        }
        Airframe *ap = flying == 2 ? hel : air;
        if (IsKeyPressed(KEY_R)) {
            if (flying == 1) { world_respawn_plane(&world); ap->thr = 0; }
            else if (flying == 2) world_respawn_heli(&world);
            else spawn_player(&world);
        }
        if (IsKeyPressed(KEY_Q) && !flying && !onFoot) {       // recover: upright where you are, keep heading, fresh car
            float hdg = atan2f(pc->fwd.z, pc->fwd.x);
            V3 p = pc->pos;
            skids_forget(0);
            sndHush = 0.3f;
            car_build_vehicle(pc, playerType, v3(p.x, lth(p.x, p.z) + vehicle_def(playerType)->spawnH + 0.2f, p.z), -hdg, player_paint());
        }
        if (IsKeyPressed(KEY_N) && !flying) {       // drop a parked truck ahead, side-on (unless that's inside a building)
            float hdg = atan2f(pc->fwd.z, pc->fwd.x);
            V3 p = vadd(pc->pos, vscale(vnorm(v3(pc->fwd.x, 0, pc->fwd.z)), 20.0f));
            p.y = lth(p.x, p.z);
            if (!world_point_solid(&world, vadd(p, v3(0, 1.0f, 0)))) {
                int slot = world.ncars < MAX_CARS ? world.ncars++ : nextSlot;
                if (slot == nextSlot) nextSlot = nextSlot + 1 >= MAX_CARS ? 1 : nextSlot + 1;
                int ty = slot % VEH_COUNT;
                traffic_forget_slot(slot);
                skids_forget(slot);
                car_build_vehicle(&world.cars[slot], ty, v3(p.x, p.y + vehicle_def(ty)->spawnH + 0.1f, p.z), -hdg + PI / 2, PALETTE[slot % 8]);
                world.cars[slot].ctl = (Controls){0, 0.6f, 0, 1};
            }
        }
        if (IsKeyPressed(KEY_X)) { traffic_clear(&world); law_reset(&world); trafficOn = 0; world.ncars = 1; nextSlot = 1; }
        if (IsKeyPressed(KEY_J)) {
            trafficOn = !trafficOn;
            if (trafficOn) traffic_init(&world, TRAFFIC_CARS, pc->pos); else traffic_clear(&world);
            law_reset(&world);
            nextSlot = world.ncars;
        }
        if (teleOpen) {                                 // the teleport menu is up: it takes the keys
            int go = -1;
            if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) teleSel = (teleSel + 1) % NDESTS;
            if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) teleSel = (teleSel + NDESTS - 1) % NDESTS;
            if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) teleSel = teleSel < 6 ? fminf(teleSel + 6, NDESTS - 1) : teleSel;
            if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) teleSel = teleSel >= 6 ? teleSel - 6 : teleSel;
            for (int d = 0; d < NDESTS && d < 10; d++) if (IsKeyPressed(d == 9 ? KEY_ZERO : KEY_ONE + d)) go = d;
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) go = teleSel;
            if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_M)) teleOpen = 0;
            else if (go >= 0) {
                if (flying == 1) { air->pilot = 0; air->thr = 0; air->brake = 1; }
                if (flying == 2) hel->pilot = 0;
                flying = 0; teleOpen = 0;
                teleport(&world, go, &nextSlot);
            }
        } else if (IsKeyPressed(KEY_M) && !pickerOpen) { teleOpen = 1; teleSel = startDest; }
        if (IsKeyPressed(KEY_U)) {                      // rebuild every knocked-down building
            int n = world_reset_buildings(&world);
            if (n > 0) { destruction_reset(); build_city_meshes(&world); audio_play_ui(SND_CHIME, 0.8f); }
            hud_toast(n ? TextFormat("%d BUILDING%s REBUILT", n, n == 1 ? "" : "S") : "NOTHING TO REBUILD");
        }
        if (IsKeyPressed(KEY_Z)) { soundOff = !soundOff; hud_toast(soundOff ? "SOUND OFF" : "SOUND ON"); }
        if (profEnv && getenv("BEAMLITE_SIREN")) pc->siren = pc->type == VEH_POLICE && !pc->exploded;   // scripted runs: siren on
        if (IsKeyPressed(KEY_I) && !flying && !onFoot) {       // lights and siren, if this is the police car
            if (pc->type == VEH_POLICE && !pc->exploded) { pc->siren = !pc->siren; hud_toast(pc->siren ? "SIREN ON" : "SIREN OFF"); }
            else hud_toast("NO SIREN ON THIS VEHICLE");
        }
        if (IsKeyPressed(KEY_B)) beamView = !beamView;
        if (IsKeyPressed(KEY_C)) camMode = !camMode;
        if (IsKeyPressed(KEY_P)) paused = !paused;
        if (IsKeyPressed(KEY_T)) slowmo = !slowmo;
        if (IsKeyPressed(KEY_H) || IsKeyPressed(KEY_F1)) help = !help;
        if (IsKeyPressed(KEY_F2)) fancy = !fancy;           // sun shadows + ambient occlusion
        if (IsKeyPressed(KEY_K)) { skidCount = 0; skidHead = 0; }
        if (IsKeyPressed(KEY_G) && !flying && !onFoot) car_pop_tailgate(pc);
        {   // F: get out of whatever you are in, or into whatever you are standing beside.
            int near = -1, nearKind = 0; float nd = 1e9f;      // kind: 0 car, 1 airliner, 2 helicopter
            footPrompt[0] = 0;
            if (onFoot && !flying) {
                for (int i = 0; i < world.ncars; i++) {
                    const Car *c = &world.cars[i];
                    if (!c->active || c->exploded) continue;
                    float dx = fmaxf(fmaxf(c->bmin.x - me.p.x, me.p.x - c->bmax.x), 0), dz = fmaxf(fmaxf(c->bmin.z - me.p.z, me.p.z - c->bmax.z), 0), d = sqrtf(dx * dx + dz * dz);
                    if (d < 1.4f && d < nd) { nd = d; near = i; nearKind = 0; }
                }
                const Airframe *cand[2] = {air, hel};
                for (int k = 0; k < 2; k++) {
                    const Airframe *A = cand[k];
                    if (!A || A->c.exploded) continue;
                    float dx = fmaxf(fmaxf(A->c.bmin.x - me.p.x, me.p.x - A->c.bmax.x), 0), dz = fmaxf(fmaxf(A->c.bmin.z - me.p.z, me.p.z - A->c.bmax.z), 0), d = sqrtf(dx * dx + dz * dz);
                    if (d < (k ? 2.0f : 3.0f) && d < nd) { nd = d; near = k; nearKind = k + 1; }
                }
                if (near >= 0) snprintf(footPrompt, sizeof footPrompt, "[F]  GET IN %s", nearKind == 1 ? "THE AIRLINER" : nearKind == 2 ? "THE HELICOPTER" : near == 0 ? "YOUR CAR" : vehicle_def(world.cars[near].type)->name);
            }
            int fKey = IsKeyPressed(KEY_F);
            if (profEnv && getenv("BEAMLITE_FKEY")) {           // BEAMLITE_FKEY=<frame>,<frame>,...: scripted presses of F
                char buf[128]; snprintf(buf, sizeof buf, "%s", getenv("BEAMLITE_FKEY"));
                int fr = prof_frames[0] + prof_frames[1];
                for (char *t = strtok(buf, ","); t; t = strtok(NULL, ",")) if (atoi(t) == fr) fKey = 1;
                if (fKey) printf("frame %d: F (on foot %d, flying %d)\n", fr, onFoot, flying);
            }
            if (fKey && !teleOpen && !pickerOpen) {
                if (flying) {                                   // out of an aircraft: only once it is down and stopped
                    if (ap->onGround && ap->airspeed < 3.0f && ap->agl < 1.0f) {
                        V3 l = vscale(ap->right, -1.0f);
                        V3 at = flying == 2 ? vadd(ap->pos, vscale(l, 2.8f)) : vadd(vsub(ap->c.n[ap->noseNode].p, vscale(ap->fwd, 6.0f)), vscale(l, 4.5f));
                        ap->pilot = 0; ap->thr = 0;
                        if (flying == 1) { ap->brake = 1; ap->pitch = ap->roll = ap->yaw = 0; }
                        flying = 0; onFoot = 1; camMode = 0;
                        me_place(&world, at, atan2f(l.z, l.x));
                    } else hud_toast(flying == 2 ? "LAND FIRST" : "STOP ON THE GROUND FIRST");
                } else if (!onFoot) {                           // out of the car, on the driver's side if there is room
                    if (fabsf(vdot(pc->vel, pc->fwd)) > 4.0f) hud_toast("SLOW DOWN TO GET OUT");
                    else {
                        float side = pc->def->beltHalf + 0.75f;
                        V3 seat = car_local_to_world(pc, v3(pc->def->seat.x, pc->def->seat.y, 0));
                        V3 at = vadd(seat, vscale(pc->right, -side));
                        if (me_blocked(&world, at.x, at.z, lth(at.x, at.z))) at = vadd(seat, vscale(pc->right, side));
                        at.y = lth(at.x, at.z);
                        onFoot = 1; camMode = 0;
                        me_place(&world, at, atan2f(pc->fwd.z, pc->fwd.x));
                        pc->siren = 0;
                    }
                } else if (near >= 0) {                         // in: a car (it becomes yours), or one of the aircraft
                    if (nearKind == 0) {
                        if (near != 0) {
                            static Car tmp;
                            tmp = world.cars[0]; world.cars[0] = world.cars[near]; world.cars[near] = tmp;
                            traffic_forget_slot(near);
                            skids_forget(near);
                            world.cars[near].ctl = (Controls){0, 0.6f, 0, 1};
                            world.cars[near].siren = 0;
                        }
                        skids_forget(0);
                        sndHush = 0.3f;
                        playerType = world.cars[0].type;
                        onFoot = 0;
                    } else {
                        flying = nearKind;
                        Airframe *A = nearKind == 1 ? air : hel;
                        A->pilot = 1;
                        if (nearKind == 1) A->brake = 1;
                        onFoot = 0; camYawOff = 0;
                    }
                } else hud_toast("NOTHING TO GET INTO HERE");
            }
        }
        if (IsKeyPressed(KEY_O)) {
            int was = weather == 3;
            weather = (weather + 1) % WEATHER_COUNT;
            dropsInit = 0;                               // reseed precipitation for the new weather
            if ((weather == 3) != was) { snowCover = weather == 3 ? 1.0f : 0.0f; build_world_meshes(&world); }
        }
        if (IsKeyPressed(KEY_V) && !flying && !teleOpen && !onFoot) { pickerOpen = !pickerOpen; pickerSel = playerType; }
        else if (pickerOpen) {
            if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) pickerSel = (pickerSel + VEH_COUNT - 1) % VEH_COUNT;
            if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) pickerSel = (pickerSel + 1) % VEH_COUNT;
            if (IsKeyPressed(KEY_ESCAPE)) pickerOpen = 0;
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {      // swap in place, keeping the heading
                playerType = pickerSel; pickerOpen = 0;
                float hdg = atan2f(pc->fwd.z, pc->fwd.x);
                V3 p = pc->pos;
                skids_forget(0);
                sndHush = 0.3f;
            car_build_vehicle(pc, playerType, v3(p.x, lth(p.x, p.z) + vehicle_def(playerType)->spawnH + 0.2f, p.z), -hdg, player_paint());
            }
        }
        if (IsKeyPressed(KEY_L)) { set_env((envIdx + 1) % (int)(sizeof ENVS / sizeof ENVS[0])); build_world_meshes(&world); }

        int up = IsKeyDown(KEY_W) || IsKeyDown(KEY_UP);
        int down = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);
        int left = IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT);
        int right = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT);
        float vF = vdot(pc->vel, pc->fwd);
        Controls ctl = {0, 0, (float)(left - right), IsKeyDown(KEY_SPACE)};
        if (profEnv && !profCrash) { ctl.throttle = 0.5f; ctl.steer = 0.3f * sinf((prof_frames[0] + prof_frames[1]) / 120.0f); }
        if (profDrive) { ctl.throttle = getenv("BEAMLITE_GAS") ? (float)atof(getenv("BEAMLITE_GAS")) : 0.3f; ctl.steer = 0; }
        if (up) { if (vF < -1.0f) ctl.brake = 1; else ctl.throttle = 1; }
        if (down) { if (vF > 1.0f) ctl.brake = 1; else ctl.throttle = -1; }
        if (pickerOpen || teleOpen) ctl = (Controls){0, 0, 0, 1};
        if (flying == 2) {
            // Cyclic, pedals and collective go to the helicopter.
            ctl = (Controls){0, 0, 0, 1};
            ap->pitch = (float)(down - up);
            ap->roll = (float)(right - left);
            ap->yaw = (float)(IsKeyDown(KEY_E) - IsKeyDown(KEY_Q));
            ap->thr = fminf(fmaxf(ap->thr + 0.35f * dt * (float)((IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) - (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL))), 0.0f), 1.0f);
            if (profHeli) {
                float tt = (prof_frames[0] + prof_frames[1]) / 120.0f;
                ap->thr = tt < 7.0f ? 0.0f : ap->agl < 12.0f ? 0.68f : fminf(fmaxf(ap->thr - ap->vel.y * 0.02f, 0), 1);
                ap->pitch = ap->agl > 10.0f ? -0.7f : 0.0f;
                ap->yaw = tt > 7.0f && tt < 9.0f ? 0.4f : 0.0f;
                prof_sel = ap->agl > 2.0f;
            }
            if (ap->c.exploded) world_respawn_heli(&world);
        } else if (flying) {
            // Stick, rudder, throttle lever, flaps and brakes go to the airframe; the car waits with its handbrake on.
            ctl = (Controls){0, 0, 0, 1};
            ap->pitch = (float)(down - up);
            ap->roll = (float)(right - left);
            ap->yaw = (float)(IsKeyDown(KEY_E) - IsKeyDown(KEY_Q));
            ap->thr = fminf(fmaxf(ap->thr + 0.5f * dt * (float)((IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) - (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL))), 0.0f), 1.0f);
            if (IsKeyPressed(KEY_G)) ap->flaps = ap->flaps < 0.25f ? 0.5f : ap->flaps < 0.75f ? 1.0f : 0.0f;
            ap->brake = IsKeyDown(KEY_SPACE) ? 1.0f : 0.0f;
            if (profFly) { ap->thr = 1; ap->pitch = ap->airspeed > 72.0f ? -0.35f : 0; ap->brake = 0; }
            if (profFly) prof_sel = ap->agl > 2.0f;
            if (ap->c.exploded) { world_respawn_plane(&world); ap->thr = 0; }
        }
        if (onFoot && !flying) {                        // walking: the car waits with its handbrake on
            float turn = (float)(right - left), walk = (float)(up - down);
            if (profEnv && getenv("BEAMLITE_FOOT")) { walk = 1; turn = 0.35f * sinf((prof_frames[0] + prof_frames[1]) / 150.0f); }
            if (pickerOpen || teleOpen) turn = walk = 0;
            me_update(&world, paused ? 0.0f : dt * (slowmo ? 0.2f : 1.0f), turn, walk, IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT), IsKeyPressed(KEY_SPACE));
            ctl = (Controls){0, 0.6f, 0, 1};
        }
        pc->ctl = ctl;
        V3 playerAt = flying ? ap->pos : onFoot ? me.p : pc->pos;

        traffic_update(&world, paused ? 0.0f : dt * (slowmo ? 0.2f : 1.0f), playerAt);
        {   // Driving into another region: say where, and deal the traffic (and any chase) there.
            static int lastReg = -2; static float roadT;
            V3 at = playerAt;
            int reg = region_at(at.x, at.z);
            if (reg >= 0 && reg != lastReg && lastReg != -2 && !teleOpen) hud_toast(region_get(reg)->name);
            if (reg >= 0) lastReg = reg; else if (lastReg == -2) lastReg = -1;
            if (trafficOn && !flying && reg >= 0 && reg != traffic_region()) {
                if (profEnv) printf("into %s at x %.0f: traffic redealt there\n", region_get(reg)->name, at.x);
                traffic_clear(&world);
                traffic_init(&world, TRAFFIC_CARS, at);
                if (lawState == LAW_WANTED) traffic_pursue(&world, 1);
                nextSlot = world.ncars;
            }
            if ((roadT -= dt) <= 0) { roadT = 1.0f; set_road_rects(at); }
        }
        if (!paused) law_frame(&world, dt * (slowmo ? 0.2f : 1.0f), flying);

        PMARK(0);
        // ---- physics (fixed substeps)
        if (!paused) acc += dt * (slowmo ? 0.2f : 1.0f);
        int steps = 0;
        double subT0 = profEnv ? GetTime() : 0;
        while (acc >= H && steps < 80) { world_substep(&world, H); acc -= H; steps++; }
        if (profEnv) { prof_sub += GetTime() - subT0; prof_substeps += steps; }
        if (steps >= 80) acc = 0;
        for (int i = 0; i < world.ncars; i++) {
            Car *c = &world.cars[i];
            car_update_frame(c);
            car_update_damage(c);
            if (c->exploded && c->active) {
                audio_play(SND_EXPLODE, 0.9f, c->pos.x, c->pos.y, c->pos.z);
                if (i == 0 && onFoot) c->active = 0;            // your empty car is gone; you are fine
                else if (i == 0) spawn_player(&world);
                else c->active = 0;
            }
        }
        for (int i = 0; i < world.ncars; i++)
            if (world.cars[i].glassNew) {
                int np = 0; for (unsigned m = world.cars[i].glassNew; m; m &= m - 1) np++;
                audio_play(SND_GLASS, fminf(1.0f, 0.45f + 0.15f * np), world.cars[i].pos.x, world.cars[i].pos.y, world.cars[i].pos.z);
                spawn_glass(&world.cars[i], world.cars[i].glassNew); world.cars[i].glassNew = 0;
            }
        update_destruction(&world, paused ? 0.0f : dt * (slowmo ? 0.2f : 1.0f));
        update_debris(&world, paused ? 0.0f : dt * (slowmo ? 0.2f : 1.0f));
        {                                               // rubber ducks: get up to one in whatever you are driving or flying, press Y
            const Car *you = flying && ap ? &ap->c : &world.cars[0];
            int di = -1;
            if (onFoot && !flying) {
                float bd = 2.0f * 2.0f;
                for (int i = 0; i < world.nduck; i++) {
                    if (world.duck[i].found) continue;
                    V3 q = duck_pos(&world, &world.duck[i], 0), d = vsub(q, me.p);
                    float h = d.x * d.x + d.z * d.z;
                    if (h < bd && fabsf(d.y - 0.3f) < 2.0f) { bd = h; di = i; }
                }
            } else di = duck_near(&world, you);
            if (di >= 0 && !duckInReach) { V3 q = duck_pos(&world, &world.duck[di], 0); audio_play(SND_QUACK, 0.45f, q.x, q.y, q.z); }   // it greets you
            duckInReach = di >= 0;
            if (di >= 0 && IsKeyPressed(KEY_Y) && !pickerOpen) {
                audio_play_ui(SND_QUACK, 0.9f);
                world.duck[di].found = 1;
                duckFound[di] = 1;
                int nf = 0; for (int i = 0; i < world.nduck; i++) nf += world.duck[i].found;
                V3 q = duck_pos(&world, &world.duck[di], (float)game_time());
                for (int k = 0; k < 24; k++) fx_emit(FX_SPARK, vadd(q, v3(0, 0.3f, 0)), vadd(frand3(3.0f), v3(0, 3.0f + 2.0f * frand(), 0)), 0.3f + 0.3f * frand(), 0.25f + 0.3f * frand());
                hud_toast(nf == world.nduck ? TextFormat("ALL %d DUCKS FOUND!", nf) : TextFormat("RUBBER DUCK  %d / %d", nf, world.nduck));
            }
        }
        update_shards(paused ? 0.0f : dt * (slowmo ? 0.2f : 1.0f));
        if (steps) update_skids(&world);
        refresh_tree_patches(&world);
        refresh_poles(&world);
        for (int i = 0; i < world.ncars; i++) world.cars[i].grip = weather_grip();
        snowTracks = weather == 3;
        {
            float sdt = paused ? 0.0f : dt * (slowmo ? 0.2f : 1.0f);
            if (weather >= 2) update_rain(v3(camPos.x, camPos.y, camPos.z), sdt);
            emit_spray(&world, sdt);
            update_spray(sdt);
            emit_crash_fx(&world, sdt);
            const Region *nyR = region_get(REG_NEWYORK);
            if (sdt > 0 && fabsf(camPos.x - nyR->ox) < 600 && camPos.z > -300 && camPos.z < 600)   // steam from the stacks and manholes
                for (int k = 0; k < NY_VENTS; k++) {
                    float n = (NY_VENT[k][2] > 0.5f ? 9.0f : 5.0f) * sdt;
                    for (int q = (int)n + (frand() < n - (int)n); q > 0; q--)
                        fx_emit(FX_STEAM, v3(NY_VENT[k][0] + nyR->ox + (frand() - 0.5f) * 0.3f, NY_VENT[k][2] > 0.5f ? 3.0f : 0.1f, NY_VENT[k][1] + nyR->oz + (frand() - 0.5f) * 0.3f),
                                v3((frand() - 0.5f) * 0.5f, 1.2f + 0.8f * frand(), (frand() - 0.5f) * 0.5f), 3.5f + 2.5f * frand(), 0.5f + 0.4f * frand());
                }
            heli_fx(&world, sdt);
            update_fx(sdt);
        }

        PMARK(1);
        // ---- camera
        Vector2 md = GetMouseDelta();
        int dragging = IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
        if (dragging) { camYawOff -= md.x * 0.006f; camPitch = fminf(fmaxf(camPitch + md.y * 0.004f, 0.02f), 1.4f); idleOrbit = 0; }
        else if ((idleOrbit += dt) > 2.5f) camYawOff *= 1.0f - fminf(dt * 1.5f, 1.0f);
        camDist = fminf(fmaxf(camDist * (1.0f - GetMouseWheelMove() * 0.08f), 3.5f), 40.0f);

        V3 tgt = vadd(pc->pos, v3(0, 0.8f, 0));
        float hdg = atan2f(pc->fwd.z, pc->fwd.x);
        float hRate = fminf(1.0f, dt * (2.0f + fabsf(vF) * 0.08f));
        if (onFoot && !flying) {
            tgt = vadd(me.p, v3(0, 1.25f, 0));
            hdg = me.hdg;
            hRate = fminf(1.0f, dt * 3.0f);
        }
        if (flying) {
            airframe_update_frame(ap);
            tgt = vadd(ap->pos, v3(0, flying == 2 ? 1.2f : 2.5f, 0));
            hdg = atan2f(ap->fwd.z, ap->fwd.x);
            hRate = fminf(1.0f, dt * 3.0f);
        }
        camHeading += wrap_pi(hdg - camHeading) * hRate;
        if (flying && camMode) {                         // nose camera (the helicopter: the pilot's seat, front right)
            V3 eye = flying == 2 ? vadd(ap->pos, vadd(vadd(vscale(ap->fwd, 1.05f), vscale(ap->up, 0.42f)), vscale(ap->right, 0.36f)))
                                 : vadd(ap->c.n[ap->noseNode].p, vadd(vscale(ap->up, 1.3f), vscale(ap->fwd, 0.4f)));
            V3 look = vrot(ap->fwd, ap->up, camYawOff);
            look = vrot(look, vnorm(vcross(look, ap->up)), -(camPitch - 0.28f) * 0.8f);
            cam.position = RV(eye);
            cam.target = RV(vadd(eye, vscale(look, 10.0f)));
            cam.up = RV(ap->up);
            camPos = cam.position;
        } else if (flying) {                             // chase: well back, rigidly behind (no lag at 250 kt)
            float a = camHeading + PI + camYawOff, dist = camDist * (flying == 2 ? 1.5f : 4.6f);
            V3 want = vadd(tgt, v3(cosf(a) * cosf(camPitch) * dist, sinf(camPitch) * dist, sinf(a) * cosf(camPitch) * dist));
            float gh = fmaxf(lth(want.x, want.z), AP_SEA_Y) + 1.0f;
            if (want.y < gh) want.y = gh;
            camPos = RV(want);
            cam.position = camPos;
            cam.target = RV(tgt);
            cam.up = (Vector3){0, 1, 0};
        } else if (onFoot && camMode) {                 // first person: the walker's eyes
            V3 eye = vadd(me.p, v3(0, me.down > 0 ? 0.4f : 1.62f, 0));
            V3 look = vrot(me_fwd(), v3(0, 1, 0), camYawOff);
            look = vrot(look, vnorm(vcross(look, v3(0, 1, 0))), -(camPitch - 0.28f) * 0.8f);
            cam.position = RV(eye); cam.target = RV(vadd(eye, vscale(look, 10.0f))); cam.up = (Vector3){0, 1, 0};
            camPos = cam.position;
        } else if (camMode == 0) {
            float a = camHeading + PI + camYawOff, cd = onFoot ? fmaxf(camDist * 0.42f, 2.6f) : camDist;
            V3 want = vadd(tgt, v3(cosf(a) * cosf(camPitch) * cd, sinf(camPitch) * cd + (onFoot ? 0.3f : 0.8f), sinf(a) * cosf(camPitch) * cd));
            float gh = lth(want.x, want.z) + 0.5f;
            if (want.y < gh) want.y = gh;
            // Don't let buildings get between the camera and the truck.
            V3 dir = vsub(want, tgt);
            float L = vlen(dir), k = fminf(1.0f, dt * 10.0f);
            for (float d = 0.8f; d < L; d += 0.4f)
                if (world_point_solid(&world, vadd(tgt, vscale(dir, d / L)))) {
                    want = vadd(tgt, vscale(dir, fmaxf(d - 0.7f, 1.5f) / L));
                    k = fminf(1.0f, dt * 25.0f);
                    break;
                }
            camPos = (Vector3){camPos.x + (want.x - camPos.x) * k, camPos.y + (want.y - camPos.y) * k, camPos.z + (want.z - camPos.z) * k};
            cam.position = camPos;
            cam.target = RV(tgt);
            cam.up = (Vector3){0, 1, 0};
        } else {                                         // dash cam: the driver's eye point, fixed to the body
            V3 eye = car_local_to_world(pc, pc->def->seat);
            V3 look = vrot(pc->fwd, pc->up, camYawOff);       // mouse drag looks around the cabin
            look = vrot(look, vnorm(vcross(look, pc->up)), -(camPitch - 0.28f) * 0.8f - 0.05f);
            cam.position = RV(eye);
            cam.target = RV(vadd(eye, vscale(look, 10.0f)));
            cam.up = RV(pc->up);
            camPos = cam.position;
        }
        cam.fovy = camMode ? 72.0f : 62.0f;
        if (profEnv && getenv("BEAMLITE_CAM")) {        // BEAMLITE_CAM=x,y,z,tx,ty,tz: a fixed camera for screenshots
            float q[6] = {0};
            sscanf(getenv("BEAMLITE_CAM"), "%f,%f,%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3], &q[4], &q[5]);
            cam.position = (Vector3){q[0], q[1], q[2]}; cam.target = (Vector3){q[3], q[4], q[5]}; cam.up = (Vector3){0, 1, 0};
            camPos = cam.position;
        }

        if (profEnv && getenv("BEAMLITE_CAM_SIDE")) {   // BEAMLITE_CAM_SIDE=<right>,<up>,<ahead>[,<aim height>]: a camera riding alongside the player's vehicle
            float q[4] = {10, 1.6f, 0, 1.1f};           // ... and optionally the height it aims at
            sscanf(getenv("BEAMLITE_CAM_SIDE"), "%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3]);
            V3 f = vnorm(v3(pc->fwd.x, 0, pc->fwd.z)), r = v3(-f.z, 0, f.x);
            V3 e = vadd(vadd(pc->pos, vscale(r, q[0])), vadd(vscale(f, q[2]), v3(0, q[1], 0)));
            cam.position = RV(e); cam.target = RV(vadd(pc->pos, v3(0, q[3], 0))); cam.up = (Vector3){0, 1, 0};
            camPos = cam.position;
        }

        PMARK(2);
        // ---- sun shadow map: the casters, seen from the sun
        post_set_quality(fancy, fancy);
        post_set_city(ENV, (float)game_time());
        post_set_terrain(ENV, (float)game_time());
        if (post_shadow_begin(RV(playerAt), ENV, RV(AMB), RV(SUNC))) {
            depthOnly = 1;
            DrawModel(city, (Vector3){0, 0, 0}, 1.0f, WHITE);
            draw_collapses(&world, (float)game_time());
            draw_trees(&world, cam.position);
            V3 eyeS = v3(cam.position.x, cam.position.y, cam.position.z);
            V3 focus = playerAt;                         // (the walker stays out of the sun's shadow map: at 6 cm a texel,
                                                         //  its 8-20 cm limbs would shadow themselves in stripes)
            for (int i = 0; i < world.nplanes; i++) if (airframe_near(&world.air[i], focus, 110.0f)) draw_airframe(&world.air[i], 0, eyeS);
            for (int i = 0; i < world.ncars; i++) if (world.cars[i].active && vlen(vsub(world.cars[i].pos, focus)) < 140.0f) draw_car(&world.cars[i], 0, eyeS, 0);
            depthOnly = 0;
            post_shadow_end();
        }

        PMARK(3);
        // ---- draw the world into the HDR buffer
        post_begin_scene();
        BeginMode3D(cam);
        post_capture_camera(cam);
        draw_chunks(cam);
        if (hasFar) DrawModel(farTerrain, (Vector3){0, 0, 0}, 1.0f, WHITE);
        if (hasScenery) {                                // far roads lie on the coarse ground: bias them clear of it
            rlDrawRenderBatchActive();
            glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-4.0f, -4.0f);
            DrawModel(scRoads, (Vector3){0, 0, 0}, 1.0f, WHITE);
            rlDrawRenderBatchActive();
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
        if (hasMarkings) DrawModel(markings, (Vector3){0, 0, 0}, 1.0f, WHITE);
        rlDisableBackfaceCulling();
        post_begin_objects();
        if (hasSea) {                                    // the sea
            post_water_begin(ENV, RV(AMB), RV(SUNC), (float)game_time());
            DrawModel(seaModel, (Vector3){0, 0, 0}, 1.0f, WHITE);
            post_water_end();
        }
        DrawModel(city, (Vector3){0, 0, 0}, 1.0f, WHITE);
        draw_collapses(&world, (float)game_time());
        draw_breaches(&world);
        draw_debris(cam.position);
        if (hasScreens) { post_set_billboards((float)game_time(), 1.4f + 1.6f * ENV->lights); DrawModel(screens, (Vector3){0, 0, 0}, 1.0f, WHITE); }
        draw_trees(&world, cam.position);
        if (hasScenery) { DrawModel(scTown, (Vector3){0, 0, 0}, 1.0f, WHITE); for (int i = 0; i < nScTrees; i++) DrawModel(scTrees[i], (Vector3){0, 0, 0}, 1.0f, WHITE); }
        post_end_objects();
        rlDrawRenderBatchActive();
        rlDisableDepthMask();                      // see-through decals: no depth writes, so overlaps just add up
        draw_skids();
        draw_tree_shadows(cam.position);
        if (onFoot && !flying) draw_walker_shadow();
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
        post_begin_objects();
        if (!beamView) { post_paint_begin(ENV, RV(AMB), RV(SUNC), (float)game_time()); pbrOn = 1; }
        rlTexCoord2f(0, 0);
        for (int i = 0; i < world.nplanes; i++) if (airframe_in_view(&world.air[i], cam)) draw_airframe(&world.air[i], beamView, v3(cam.position.x, cam.position.y, cam.position.z));
        for (int i = 0; i < world.ncars; i++) if (world.cars[i].active && (i == 0 || car_in_view(&world.cars[i], cam, 900.0f))) draw_car(&world.cars[i], beamView, v3(cam.position.x, cam.position.y, cam.position.z), camMode && i == 0);
        draw_ducks(&world, v3(cam.position.x, cam.position.y, cam.position.z), (float)game_time());
        if (onFoot && !flying && !(camMode && me.down <= 0)) draw_walker();
        if (pbrOn) { pbrOn = 0; post_paint_end(); }
        rlNormal3f(0, 0, 1);
        post_end_objects();
        draw_shards();
        rlDrawRenderBatchActive();
        rlDisableDepthMask();
        draw_spray(cam);
        draw_fx(cam, 0);
        BeginBlendMode(BLEND_ADDITIVE);
        draw_fx(cam, 1); draw_fx(cam, 1);                 // twice over: bright enough to bloom
        EndBlendMode();
        if (weather == 2) draw_rain(v3(cam.position.x, cam.position.y, cam.position.z));
        if (weather == 3) draw_snow(cam);
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
        // Things that glow, then additive light pools (no depth writes so they don't occlude).
        int lightsOn = ENV->lights > 0.01f;
        if (lightsOn) { post_set_emissive(0.6f + 2.2f * ENV->lights); DrawModel(cityGlow, (Vector3){0, 0, 0}, 1.0f, WHITE); }
        if (!beamView) draw_all_car_lights(&world, lightsOn);
        if (camMode && !beamView) { post_emissive_begin(0.6f + 1.4f * ENV->lights); draw_gauges(pc); post_emissive_end(); }
        post_emissive_begin(3.5f); draw_signal_lamps(1); post_emissive_end();
        if (world.flyable >= 0 && !beamView) draw_airliner_lights(&world.air[world.flyable], (float)game_time(), lightsOn || flying == 1);
        if (world.heli >= 0 && !beamView) draw_heli_lights(&world.air[world.heli], (float)game_time(), lightsOn || flying == 2);
        post_emissive_begin(0.5f); draw_signal_lamps(0); post_emissive_end();
        if (lightsOn) {
            rlDrawRenderBatchActive();
            rlDisableDepthMask();
            BeginBlendMode(BLEND_ADDITIVE);
            post_set_emissive(ENV->lights);
            DrawModel(cityPool, (Vector3){0, 0, 0}, 1.0f, WHITE);
            post_emissive_begin(ENV->lights);
            draw_headlights(pc);
            for (int i = 0; i < world.ncars; i++) if (world.cars[i].active && world.cars[i].siren) draw_beacon_spill(&world.cars[i]);
            post_emissive_end();
            EndBlendMode();
            rlEnableDepthMask();
        }
        rlEnableBackfaceCulling();
        EndMode3D();
        post_end_scene();
        PMARK(4);
#ifdef __APPLE__
        if (profEnv) { glFinish(); PMARK(5); }
#endif

        sound_frame(&world, cam, flying, flying ? ap : NULL, camMode, paused, slowmo, steps * H, dt);

        // ---- grade it onto the screen, then the HUD
        BeginDrawing();
        Env env = *ENV;
        if (weather == 3) {                              // overcast: flatter, greyer sky and thicker haze
            float day = 1.0f - ENV->lights;
            Vector3 grey = {0.16f + 0.48f * day, 0.18f + 0.50f * day, 0.24f + 0.50f * day};
            env.zenith = Vector3Lerp(env.zenith, Vector3Scale(grey, 0.75f), 0.7f);
            env.horizon = Vector3Lerp(env.horizon, grey, 0.75f);
            env.horizonAway = Vector3Lerp(env.horizonAway, grey, 0.75f);
            env.fogCol = Vector3Lerp(env.fogCol, Vector3Scale(grey, 0.9f), 0.8f);
            env.sunCol = Vector3Scale(env.sunCol, 0.35f);
            env.fogDensity *= 2.2f;
        }
        env.fogDensity *= 0.5f;                                      // one big world: you can see the next place along
        post_present(&env, (float)game_time(), weather_wet(), weather_rain());
#ifdef __APPLE__
        if (profEnv && getenv("BEAMLITE_PROF_GPU")) { PMARK(6); glFinish(); PMARK(5); }   // GPU time of the post chain is booked with the GPU wait
#endif
        int noHud = profEnv && getenv("BEAMLITE_NOHUD");     // clean frames for screenshots
        if (noHud) ;
        else if (flying == 2) draw_heli_hud(ap, &world, slowmo, paused, help);
        else if (flying) draw_flight_hud(ap, &world, slowmo, paused, help);
        else if (onFoot) draw_foot_hud(&world, help);
        else draw_hud(pc, &world, vF, pickerOpen ? (Controls){0} : ctl, slowmo, paused, help);
        if (!noHud) { draw_law_hud(); draw_duck_hud(&world, dt); }
        if (pickerOpen) draw_picker();
        if (teleOpen) draw_teleport(&world);
        PMARK(6);
        EndDrawing();
        PMARK(7);
        if (profEnv && getenv("BEAMLITE_SHOT")) {        // BEAMLITE_SHOT=path.png, BEAMLITE_SHOT_FRAMES=120,300 (default 120): one file per frame, numbered
            const char *fl = getenv("BEAMLITE_SHOT_FRAMES"), *q = fl ? fl : "120";
            int fr = prof_frames[0] + prof_frames[1];
            while (*q) {
                int want = atoi(q);
                if (want == fr) {
                    Image im = LoadImageFromScreen();
                    ExportImage(im, fl ? TextFormat("%s.%d.png", getenv("BEAMLITE_SHOT"), want) : getenv("BEAMLITE_SHOT"));
                    UnloadImage(im);
                }
                while (*q && *q != ',') q++;
                if (*q == ',') q++;
            }
        }
    }
    if (profEnv) {
        for (int k = 0; k < 2; k++) {
            if (!prof_frames[k]) continue;
            double tot = 0; for (int i = 0; i < 8; i++) tot += prof_acc[k][i];
            printf("[%s] frames %d, avg frame %.2f ms (%.0f fps), %d cars, %d planes\n", k ? "airborne" : "ground", prof_frames[k], 1000 * tot / prof_frames[k], prof_frames[k] / tot, world.ncars, world.nplanes);
            for (int i = 0; i < 8; i++) printf("  %-22s %6.2f ms  %4.1f%%\n", PROF_NAMES[i], 1000 * prof_acc[k][i] / prof_frames[k], 100 * prof_acc[k][i] / tot);
        }
        if (getenv("BEAMLITE_PROF_SOUND")) printf("sounds played: crash %u, glass %u, explosion %u, collapse %u, breach %u, tree %u, splash %u, duck %u, rotor %u\n", audio_played(SND_CRASH), audio_played(SND_GLASS),
                                                  audio_played(SND_EXPLODE), audio_played(SND_COLLAPSE), audio_played(SND_BREACH), audio_played(SND_TREE), audio_played(SND_SPLASH), audio_played(SND_QUACK), audio_played(SND_ROTOR));
        { int down = 0; for (int i = 0; i < nPoles; i++) down += poles[i].tree >= 0 && world.tree[poles[i].tree].broken;
          printf("lamp poles: %d standing, %d knocked down, %d not solid; player at x %.1f, %.0f km/h\n", nPoles - down, down, nPoles - (int)({ int k = 0; for (int i = 0; i < nPoles; i++) k += poles[i].tree >= 0; k; }), world.cars[0].pos.x, 3.6f * vlen(world.cars[0].vel)); }
        if (profEnv) printf("on foot %d: walker at x %.1f z %.1f, %.1f m/s, heading %.0f deg, down %d; driving a %s at x %.0f z %.0f\n", onFoot, me.p.x, me.p.z, vlen(me.v), me.hdg * 57.3f, me.down > 0, vehicle_def(world.cars[0].type)->name, world.cars[0].pos.x, world.cars[0].pos.z);
        for (int i = 1; i < world.ncars && i < 4; i++) printf("parked car %d: ground %.2f m, height above it %.2f m, damage %.0f%%\n", i, lth(world.cars[i].pos.x, world.cars[i].pos.z), world.cars[i].pos.y - lth(world.cars[i].pos.x, world.cars[i].pos.z), (car_update_damage(&world.cars[i]), world.cars[i].damage));
        { float worst = 0; for (int i = 1; i < world.ncars; i++) { car_update_damage(&world.cars[i]); if (world.cars[i].damage > worst) worst = world.cars[i].damage; } printf("other cars: %d, worst damage %.0f%%\n", world.ncars - 1, worst); }
        for (int i = 0, k = 0; i < nPoles && k < 3; i++) if (poles[i].sig >= 0) { printf("signal post %d at x %.1f z %.1f, down %d\n", poles[i].sig, poles[i].x, poles[i].z, signal_down(poles[i].sig)); k++; }
        if (prof_substeps) printf("substeps only: %.2f ms per frame (%.1f substeps/frame, %.0f us each)\n", 1000 * prof_sub / (prof_frames[0] + prof_frames[1]), (double)prof_substeps / (prof_frames[0] + prof_frames[1]), 1e6 * prof_sub / prof_substeps);
        if (world.flyable >= 0) printf("plane end state: airspeed %.0f m/s, agl %.0f m, x %.0f\n", world.air[world.flyable].airspeed, world.air[world.flyable].agl, world.air[world.flyable].pos.x);
        fflush(stdout);
    }

    for (int k = 0; k < nChunks; k++) { UnloadModel(chunkM[chunkAt[k]]); UnloadModel(chunkLo[chunkAt[k]]); }
    UnloadModel(city); UnloadModel(cityGlow); UnloadModel(cityPool);
    for (int v = 0; v < TREE_VARIANTS; v++) { UnloadModel(treeModel[0][v]); UnloadModel(treeModel[1][v]); UnloadModel(pineModel[v]); } UnloadModel(stumpModel);
    audio_shutdown();
    post_shutdown();
    CloseWindow();
    return 0;
}
