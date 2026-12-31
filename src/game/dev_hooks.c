// The BEAMLITE_* environment switches: scripted runs for profiling, screenshots and checks.
#include "ui/picker.h"
#include "game/dev_hooks.h"
#include "core/clock.h"
#include "core/util.h"
#include "gfx/car_draw.h"
#include "gfx/env.h"
#include "gfx/mesh.h"
#include "gfx/props.h"
#include "game/destinations.h"
#include "game/game.h"
#include "game/sound.h"
#include "game/state.h"
#include "game/walker.h"
#include "game/rescue.h"
#include "game/world_flow.h"
#include "ui/teleport.h"
#include "regions/region_info.h"

Hooks hooks;
static double profEnd, profT0, pt;      // a scripted run's length, start, and the last profiler mark

void hooks_init(void) {
    hooks.prof = getenv("BEAMLITE_PROF");
    hooks.noHud = hooks.prof && getenv("BEAMLITE_NOHUD");
    hooks.wanted = getenv("BEAMLITE_WANTED") != NULL;
    hooks.menuShot = getenv("BEAMLITE_FE_SHOT");
    hooks.menuSel = getenv("BEAMLITE_FE_SEL") ? atoi(getenv("BEAMLITE_FE_SEL")) % MAP_COUNT : -1;
    hooks.menuDucks = getenv("BEAMLITE_FE_DUCKS") != NULL;
    clockScripted = hooks.prof != NULL;
}

unsigned hooks_window_flags(void) { return hooks.prof && !getenv("BEAMLITE_PROF_VSYNC") ? 0 : FLAG_VSYNC_HINT; }

void hooks_start(Game *g) {
    profEnd = hooks.prof ? atof(hooks.prof) : 0; profT0 = GetTime();
    if (hooks.prof && getenv("BEAMLITE_MAP")) {            // BEAMLITE_MAP=<n>, BEAMLITE_WEATHER=<n>: the map and weather for screenshots
        if (getenv("BEAMLITE_PROF_DAY")) set_env(1);
        if (getenv("BEAMLITE_WEATHER")) weather = atoi(getenv("BEAMLITE_WEATHER"));
        teleport(&g->world, REGION_INFO[atoi(getenv("BEAMLITE_MAP")) % MAP_COUNT].start, &g->nextSlot);
        g->help = 0;
    }
    hooks.drive = hooks.prof && getenv("BEAMLITE_DRIVE");    // BEAMLITE_DRIVE=<vehicle>,<x>,<z>,<heading deg>,<km/h>: the player cruises straight from there
    if (hooks.drive) {
        int dv = 0; float dx = 0, dz = 0, dh = 0, kmh = 40;
        sscanf(getenv("BEAMLITE_DRIVE"), "%d,%f,%f,%f,%f", &dv, &dx, &dz, &dh, &kmh);
        float hr = dh * PI / 180.0f;
        player.vehicle = dv % VEH_COUNT;
        car_build_vehicle(&g->world.cars[0], player.vehicle, v3(dx, lth(dx, dz) + vehicle_def(player.vehicle)->spawnH, dz), -hr, player_paint());
        for (int i = 0; i < g->world.cars[0].nn; i++) g->world.cars[0].n[i].v = v3(cosf(hr) * kmh / 3.6f, 0, sinf(hr) * kmh / 3.6f);
    }
    hooks.fly = hooks.prof && getenv("BEAMLITE_PROF_FLY");
    if (hooks.fly) { if (g->world.flyable >= 0) { player.flying = 1; g->world.air[g->world.flyable].pilot = 1; g->world.air[g->world.flyable].flaps = 0.5f; } }
    hooks.heli = hooks.prof && getenv("BEAMLITE_PROF_HELI");     // scripted helicopter flight: spool up, lift off, fly east
    if (hooks.heli) { g->help = 0; if (g->world.heli >= 0) { player.flying = 2; g->world.air[g->world.heli].pilot = 1; } }
    if (hooks.prof && getenv("BEAMLITE_TELE")) {              // BEAMLITE_TELE=<n>: as if teleport menu entry n were picked
        int fly = teleport_any(&g->world, atoi(getenv("BEAMLITE_TELE")) % NTELE, &g->nextSlot);
        g->help = 0;
        if (fly) { player.flying = fly; Airframe *A = &g->world.air[fly == 1 ? g->world.flyable : g->world.heli]; A->pilot = 1; if (fly == 1) A->flaps = 0.5f; }
    }
    if (hooks.prof && getenv("BEAMLITE_AIR_DROP") && player.flying == 1) {   // BEAMLITE_AIR_DROP=<m up>,<sink m/s>,<kt>: the airliner let go above the ground, moving
        float up = 2, sink = 9, kt = 135;
        sscanf(getenv("BEAMLITE_AIR_DROP"), "%f,%f,%f", &up, &sink, &kt);
        Airframe *A = &g->world.air[g->world.flyable];
        V3 v = vadd(vscale(A->fwd, kt / 1.944f), v3(0, -sink, 0));
        for (int i = 0; i < A->c.nn; i++) { A->c.n[i].p.y += up; A->c.n[i].v = v; }
        A->velLag = v; A->lagT = 1; A->thr = 0; A->asleep = 0;
    }
    if (hooks.prof && getenv("BEAMLITE_WEATHER")) weather = atoi(getenv("BEAMLITE_WEATHER")) % WEATHER_COUNT;   // (also without BEAMLITE_MAP)
    if (hooks.prof && !getenv("BEAMLITE_PROF_VSYNC")) SetTargetFPS(0);
    if (hooks.prof && getenv("BEAMLITE_PROF_DAY")) set_env(1);
    if (hooks.prof && getenv("BEAMLITE_FOOT")) {             // scripted runs: start out of the car, beside it
        Car *c0 = &g->world.cars[0];
        player.onFoot = 1; me_place(&g->world, vadd(c0->pos, vscale(c0->right, -(c0->def->beltHalf + 0.8f))), atan2f(c0->fwd.z, c0->fwd.x));
        float fx, fz;                                    // BEAMLITE_FOOT_AT=<x>,<z>: somewhere else
        if (getenv("BEAMLITE_FOOT_AT") && sscanf(getenv("BEAMLITE_FOOT_AT"), "%f,%f", &fx, &fz) == 2) me_place(&g->world, v3(fx, 0, fz), 0);
    }
    if (hooks.prof && getenv("BEAMLITE_AIR_FUEL"))           // BEAMLITE_AIR_FUEL=<0..1>: the airliner and helicopter start with this much
        for (int i = 0; i < g->world.nplanes; i++) g->world.air[i].fuel = (float)atof(getenv("BEAMLITE_AIR_FUEL"));
    if (hooks.prof && getenv("BEAMLITE_TELEMENU")) { teleOpen = 1; teleSel = startDest; }   // scripted runs: show the teleport menu
    if (!hooks.prof || getenv("BEAMLITE_PROF_SOUND")) audio_init();        // profiling runs are silent unless asked
    if (getenv("BEAMLITE_PROF_SOUND") && !strcmp(getenv("BEAMLITE_PROF_SOUND"), "mute")) soundOff = 1;   // everything runs, nothing is heard
    // BEAMLITE_PROF_CRASH=<map>,<building kind>,<vehicle>,<km/h>: the player is launched at a building's side wall.
    hooks.crash = hooks.prof && getenv("BEAMLITE_PROF_CRASH");
    if (hooks.crash) {
        int cm = 0, ck = 0, cv = 0; float kmh = 120;
        sscanf(getenv("BEAMLITE_PROF_CRASH"), "%d,%d,%d,%f", &cm, &ck, &cv, &kmh);
        int creg = region_of_map(cm);
        g->help = 0;
        for (int b = 0, done = 0; b < g->world.nbld && !done; b++) {
            const Building *B = &g->world.bld[b];
            if (B->kind != ck || B->mx.z - B->mn.z < 4 || region_at(B->mn.x, B->mn.z) != creg) continue;
            for (int sd = 0; sd < 2 && !done; sd++) {
                float nx = sd ? -1.0f : 1.0f, x = sd ? B->mn.x - 30.0f : B->mx.x + 30.0f, z = 0.5f * (B->mn.z + B->mx.z);
                int clear = 1;
                for (float d = 1.0f; d < 30.0f && clear; d += 1.5f) clear = !world_point_solid(&g->world, v3(x - nx * (30.0f - d) * 0 - nx * d, lth(x - nx * d, z) + 1.0f, z));
                if (!clear) continue;
                car_build_vehicle(&g->world.cars[0], cv, v3(x, lth(x, z) + vehicle_def(cv)->spawnH, z), nx > 0 ? PI : 0.0f, PALETTE[0]);
                for (int i = 0; i < g->world.cars[0].nn; i++) g->world.cars[0].n[i].v = v3(-nx * kmh / 3.6f, 0, 0);
                printf("crash run: from x %.1f z %.1f towards %s, wall at x %.1f\n", x, z, nx > 0 ? "-x" : "+x", sd ? B->mn.x : B->mx.x);
                done = 1;
            }
        }
    }
    if (hooks.prof) printf("display %d Hz, window %dx%d (render %dx%d), vsync %s\n", GetMonitorRefreshRate(GetCurrentMonitor()), GetScreenWidth(), GetScreenHeight(), GetRenderWidth(), GetRenderHeight(), getenv("BEAMLITE_PROF_VSYNC") ? "on" : "off");   // uncapped; vsync is off via config in profile runs
}

int hooks_frame_begin(void) {
    if (!hooks.prof) return 1;
    pt = GetTime();                              // BEAMLITE_PROF_FRAMES=<n>: stop after that many frames instead
    const char *nf = getenv("BEAMLITE_PROF_FRAMES");
    if (nf ? prof_frames[0] + prof_frames[1] >= atoi(nf) : pt - profT0 > profEnd) return 0;
    prof_frames[prof_sel]++;
    return 1;
}

void prof_mark(int phase) {
    if (!hooks.prof) return;
    double now = GetTime();
    if (pt) prof_acc[prof_sel][phase] += now - pt;
    pt = now;
}

// BEAMLITE_KEYS=<frame>:<key>[:<frames held>],...: scripted key presses (raylib key codes).
void hooks_keys(void) {
    const char *q = hooks.prof ? getenv("BEAMLITE_KEYS") : NULL;
    int fr = prof_frames[0] + prof_frames[1];
    while (q && *q) {
        int at = 0, key = 0, held = 1;
        if (sscanf(q, "%d:%d:%d", &at, &key, &held) >= 2) {
            if (fr == at) PlayAutomationEvent((AutomationEvent){0, 2, {key}});              // 2: key down
            if (fr == at + held) PlayAutomationEvent((AutomationEvent){0, 1, {key}});       // 1: key up
        }
        q = strchr(q, ',');
        if (q) q++;
    }
}

void hooks_siren(Car *pc) {
    static int fuelSet;                                  // BEAMLITE_FUEL=<0..1>: start with this much in the tank
    if (hooks.prof && getenv("BEAMLITE_FUEL") && !fuelSet++) pc->fuel = (float)atof(getenv("BEAMLITE_FUEL"));
    if (hooks.prof && getenv("BEAMLITE_SIREN")) pc->siren = car_has_beacons(pc) && !pc->exploded;   // scripted runs: siren on
}

void hooks_fkey(int *pressed) {
    if (hooks.prof && getenv("BEAMLITE_FKEY")) {           // BEAMLITE_FKEY=<frame>,<frame>,...: scripted presses of F
        char buf[128]; snprintf(buf, sizeof buf, "%s", getenv("BEAMLITE_FKEY"));
        int fr = prof_frames[0] + prof_frames[1];
        for (char *t = strtok(buf, ","); t; t = strtok(NULL, ",")) if (atoi(t) == fr) (*pressed) = 1;
        if ((*pressed)) printf("frame %d: F (on foot %d, flying %d)\n", fr, player.onFoot, player.flying);
    }
}

void hooks_car_controls(Controls *ctl) {
    if (hooks.prof && !hooks.crash) { (*ctl).throttle = 0.5f; (*ctl).steer = 0.3f * sinf((prof_frames[0] + prof_frames[1]) / 120.0f); }
    if (hooks.drive) { (*ctl).throttle = getenv("BEAMLITE_GAS") ? (float)atof(getenv("BEAMLITE_GAS")) : 0.3f; (*ctl).steer = 0; }
    // BEAMLITE_GAS2=<frame>,<throttle>,<brake>;...: change pedals from each frame on
    for (const char *q = hooks.drive ? getenv("BEAMLITE_GAS2") : NULL; q && *q; q = strchr(q, ';') ? strchr(q, ';') + 1 : NULL) {
        int at = 0; float gas = 0, brake = 0;
        if (sscanf(q, "%d,%f,%f", &at, &gas, &brake) >= 2 && prof_frames[0] + prof_frames[1] >= at) { (*ctl).throttle = brake > 0 ? 0 : gas; (*ctl).brake = brake; }
    }
}

void hooks_heli_controls(Airframe *A) {
    if (hooks.heli) {
        float tt = (prof_frames[0] + prof_frames[1]) / 120.0f;
        A->thr = tt < 7.0f ? 0.0f : A->agl < 12.0f ? 0.68f : fminf(fmaxf(A->thr - A->vel.y * 0.02f, 0), 1);
        A->pitch = A->agl > 10.0f ? -0.7f : 0.0f;
        A->yaw = tt > 7.0f && tt < 9.0f ? 0.4f : 0.0f;
        prof_sel = A->agl > 2.0f;
    }
}

void hooks_plane_controls(Airframe *A) {
    if (hooks.fly) { A->thr = 1; A->pitch = A->airspeed > 72.0f ? -0.35f : 0; A->brake = 0; }
    if (hooks.fly && getenv("BEAMLITE_PROF_DIVE") && (prof_frames[0] + prof_frames[1]) / 120.0f > atof(getenv("BEAMLITE_PROF_DIVE")))
        A->pitch = -1;                                   // BEAMLITE_PROF_DIVE=<s>: after that long, stick forward (into the ground)
    if (hooks.fly) prof_sel = A->agl > 2.0f;
}

void hooks_walk(float *turn, float *walk) {
    if (hooks.prof && getenv("BEAMLITE_FOOT")) { (*walk) = 1; (*turn) = 0.35f * sinf((prof_frames[0] + prof_frames[1]) / 150.0f); }
}

void hooks_camera(Game *g) {
    Car *pc = &g->world.cars[0];
    if (hooks.prof && getenv("BEAMLITE_CAM")) {        // BEAMLITE_CAM=x,y,z,tx,ty,tz: a fixed camera for screenshots
        float q[6] = {0};
        sscanf(getenv("BEAMLITE_CAM"), "%f,%f,%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3], &q[4], &q[5]);
        g->cam.position = (Vector3){q[0], q[1], q[2]}; g->cam.target = (Vector3){q[3], q[4], q[5]}; g->cam.up = (Vector3){0, 1, 0};
        g->camPos = g->cam.position;
    }

    if (hooks.prof && getenv("BEAMLITE_CAM_SIDE")) {   // BEAMLITE_CAM_SIDE=<right>,<up>,<ahead>[,<aim height>]: a camera riding alongside the player's vehicle
        float q[4] = {10, 1.6f, 0, 1.1f};           // ... and optionally the height it aims at
        sscanf(getenv("BEAMLITE_CAM_SIDE"), "%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3]);
        V3 f = vnorm(v3(pc->fwd.x, 0, pc->fwd.z)), r = v3(-f.z, 0, f.x);
        V3 e = vadd(vadd(pc->pos, vscale(r, q[0])), vadd(vscale(f, q[2]), v3(0, q[1], 0)));
        g->cam.position = RV(e); g->cam.target = RV(vadd(pc->pos, v3(0, q[3], 0))); g->cam.up = (Vector3){0, 1, 0};
        g->camPos = g->cam.position;
    }
}

void hooks_after_post(void) {
#ifdef __APPLE__
    if (hooks.prof && getenv("BEAMLITE_PROF_GPU")) { prof_mark(6); glFinish(); prof_mark(5); }   // GPU time of the post chain is booked with the GPU wait
#endif
}

// BEAMLITE_STATE=<frame>,...: one line of the game's state after each of those frames (tests/test_controls.sh).
static void print_state(const Game *g) {
    const char *q = getenv("BEAMLITE_STATE");
    int fr = prof_frames[0] + prof_frames[1];
    while (q && *q && atoi(q) != fr) { q = strchr(q, ','); if (q) q++; }
    if (!q || !*q) return;
    const Car *c = &g->world.cars[0];
    const Airframe *A = player.flying && g->ap ? g->ap : NULL;
    V3 at = A ? A->pos : player.onFoot ? player.walker.p : c->pos;
    printf("state frame=%d flying=%d foot=%d vehicle=%d x=%.1f z=%.1f hdg=%.0f kmh=%.0f paused=%d slow=%d cam=%d beam=%d help=%d fancy=%d "
           "weather=%d light=%d traffic=%d cars=%d teleport=%d picker=%d muted=%d siren=%d throttle=%.2f flaps=%.2f rescue=%d cond=%.1f split=%d\n",
           fr, player.flying, player.onFoot, c->type, at.x, at.z, atan2f(c->fwd.z, c->fwd.x) * 180.0f / PI, vlen(c->vel) * 3.6f, g->paused, g->slowmo, g->camMode, g->beamView, g->help, g->fancy,
           weather, envIdx, player.trafficOn, g->world.ncars, teleOpen, pickerOpen, soundOff, c->siren, A ? A->thr : 0.0f, A ? A->flaps : 0.0f, rescue_state(), rescue_condition(), c->split);
}

// BEAMLITE_CASUALTY=<right>,<ahead>[,<dispatch>]: 40 frames in, someone hurt that far to the right of and
// ahead of the player's car (and, with dispatch 1, an AI ambulance sent).
void hooks_casualty(Game *g) {
    if (!hooks.prof || !getenv("BEAMLITE_CASUALTY") || prof_frames[0] + prof_frames[1] != 40) return;
    float r = 0, a = 0; int disp = 0, air = 0;            // ...,<air>: 1 makes it an airlift wherever it is
    sscanf(getenv("BEAMLITE_CASUALTY"), "%f,%f,%d,%d", &r, &a, &disp, &air);
    const Car *pc = &g->world.cars[0];
    const Airframe *A = player.flying && g->ap ? g->ap : NULL;
    V3 at = A ? A->pos : pc->pos, right = A ? A->right : pc->right, fwd = A ? A->fwd : pc->fwd;
    rescue_casualty(&g->world, vadd(at, vadd(vscale(right, r), vscale(fwd, a))), disp, g->playerAt);
    if (air) rescue_force_airlift();
}

// BEAMLITE_SHOT=path.png, BEAMLITE_SHOT_FRAMES=120,300 (default 120): one file per frame, numbered
void hooks_frame_end(const Game *g) {
    if (!hooks.prof) return;
    print_state(g);
    if (!getenv("BEAMLITE_SHOT")) return;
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

void hooks_report(Game *g) {
    if (!hooks.prof) return;
    for (int k = 0; k < 2; k++) {
        if (!prof_frames[k]) continue;
        double tot = 0; for (int i = 0; i < 8; i++) tot += prof_acc[k][i];
        printf("[%s] frames %d, avg frame %.2f ms (%.0f fps), %d cars, %d planes\n", k ? "airborne" : "ground", prof_frames[k], 1000 * tot / prof_frames[k], prof_frames[k] / tot, g->world.ncars, g->world.nplanes);
        for (int i = 0; i < 8; i++) printf("  %-22s %6.2f ms  %4.1f%%\n", PROF_NAMES[i], 1000 * prof_acc[k][i] / prof_frames[k], 100 * prof_acc[k][i] / tot);
    }
    if (getenv("BEAMLITE_PROF_SOUND")) printf("sounds played: crash %u, glass %u, explosion %u, collapse %u, breach %u, tree %u, splash %u, duck %u, rotor %u\n", audio_played(SND_CRASH), audio_played(SND_GLASS),
                                              audio_played(SND_EXPLODE), audio_played(SND_COLLAPSE), audio_played(SND_BREACH), audio_played(SND_TREE), audio_played(SND_SPLASH), audio_played(SND_QUACK), audio_played(SND_ROTOR));
    { int down = 0; for (int i = 0; i < nPoles; i++) down += poles[i].tree >= 0 && g->world.tree[poles[i].tree].broken;
      printf("lamp poles: %d standing, %d knocked down, %d not solid; player at x %.1f, %.0f km/h\n", nPoles - down, down, nPoles - (int)({ int k = 0; for (int i = 0; i < nPoles; i++) k += poles[i].tree >= 0; k; }), g->world.cars[0].pos.x, 3.6f * vlen(g->world.cars[0].vel)); }
    printf("on foot %d: walker at x %.1f z %.1f, %.1f m/s, heading %.0f deg, down %d; driving a %s at x %.0f z %.0f\n", player.onFoot, player.walker.p.x, player.walker.p.z, vlen(player.walker.v), player.walker.hdg * 57.3f, player.walker.down > 0, vehicle_def(g->world.cars[0].type)->name, g->world.cars[0].pos.x, g->world.cars[0].pos.z);
    for (int i = 1; i < g->world.ncars && i < 4; i++) printf("parked car %d: ground %.2f m, height above it %.2f m, damage %.0f%%\n", i, lth(g->world.cars[i].pos.x, g->world.cars[i].pos.z), g->world.cars[i].pos.y - lth(g->world.cars[i].pos.x, g->world.cars[i].pos.z), (car_update_damage(&g->world.cars[i]), g->world.cars[i].damage));
    { float worst = 0; for (int i = 1; i < g->world.ncars; i++) { car_update_damage(&g->world.cars[i]); if (g->world.cars[i].damage > worst) worst = g->world.cars[i].damage; } printf("other cars: %d, worst damage %.0f%%\n", g->world.ncars - 1, worst); }
    for (int i = 0, k = 0; i < nPoles && k < 3; i++) if (poles[i].sig >= 0) { printf("signal post %d at x %.1f z %.1f, down %d\n", poles[i].sig, poles[i].x, poles[i].z, signal_down(poles[i].sig)); k++; }
    if (prof_substeps) printf("substeps only: %.2f ms per frame (%.1f substeps/frame, %.0f us each)\n", 1000 * prof_sub / (prof_frames[0] + prof_frames[1]), (double)prof_substeps / (prof_frames[0] + prof_frames[1]), 1e6 * prof_sub / prof_substeps);
    if (g->world.flyable >= 0) printf("plane end state: airspeed %.0f m/s, agl %.0f m, x %.0f\n", g->world.air[g->world.flyable].airspeed, g->world.air[g->world.flyable].agl, g->world.air[g->world.flyable].pos.x);
    fflush(stdout);
}
