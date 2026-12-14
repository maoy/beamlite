// Decides each frame what the synthesiser should be playing.
#include "game/sound.h"
#include "core/util.h"
#include "gfx/mesh.h"
#include "game/state.h"
#include "gfx/env.h"
#include "gfx/crash_fx.h"
#include "game/destinations.h"

// Each frame: tell the synthesiser (audio/audio.c) what every engine, the wind and the tyres are doing, and
// turn sudden stops and newly snapped beams into crash sounds. Other events (glass, explosions,
// buildings, rotor strikes, ducks) play from where they happen in the code.
int soundOff;
static float sndRev[MAX_CARS]; static int sndGear[MAX_CARS];
typedef struct { V3 pos, vel; int broken; float cool; } HitTrack;
static HitTrack hitCar[MAX_CARS], hitAir[MAX_PLANES];
static int sndTrees = -1;

// Engine speed 0..1 from road speed through made-up gears (the physics has no gearbox).
static float car_rev(int i, const Car *c, float dt) {
    static const float PET[5] = {13, 24, 36, 48, 62}, DSL[8] = {4, 7, 11, 15, 20, 26, 33, 41};
    float v = fabsf(vdot(c->vel, c->fwd)), want;
    if (c->type == VEH_PICKUP) want = v / 58.0f;
    else {
        const float *top = c->type == VEH_SEMI ? DSL : PET; int ng = c->type == VEH_SEMI ? 8 : 5, g = sndGear[i] < ng ? sndGear[i] : ng - 1;
        float r = v / top[g];
        if (r > 0.93f && g < ng - 1) g++; else if (r < 0.42f && g > 0) g--;
        sndGear[i] = g; r = v / top[g];
        if (g == 0) r = fmaxf(r, 0.4f * c->ctl.throttle);                // slipping the clutch off the line
        want = r;
    }
    int spin = 0;
    for (int k = 0; k < c->nw; k++) spin |= c->w[k].contact && c->w[k].slip > 0.3f;
    if (spin && c->ctl.throttle > 0.5f) want += 0.25f;                   // wheelspin lets it rev
    sndRev[i] += (clampf(want, 0, 1) - sndRev[i]) * fminf(1.0f, dt * (c->type == VEH_SEMI ? 5.0f : 9.0f));
    return sndRev[i];
}

// A sudden change of velocity, or beams snapping, is a crash. Returns its loudness (0 = none).
static float hit_track(HitTrack *h, V3 pos, V3 vel, int broken, float simdt, float dt) {
    float out = 0;
    h->cool -= dt;
    V3 dp = vsub(pos, h->pos), dv = vsub(vel, h->vel);
    int jumped = vdot(dp, dp) > 16.0f || broken < h->broken;            // respawned or swapped: not a crash
    if (!jumped && simdt > 0 && h->cool <= 0) {
        float a = vlen(dv) / simdt;
        if (a > 55.0f && vlen(dv) > 0.5f) out = clampf((a - 40.0f) / 420.0f, 0.12f, 1.0f);
        if (broken > h->broken) out = fmaxf(out, clampf(0.2f + 0.07f * (broken - h->broken), 0, 1));
        if (out > 0) h->cool = 0.09f;
    }
    if (simdt > 0 || jumped) { h->pos = pos; h->vel = vel; h->broken = broken; }
    return out;
}

void sound_frame(World *w, Camera3D cam, int flying, const Airframe *ap, int inside, int paused, int slowmo, float simdt, float dt) {
    V3 eye = v3(cam.position.x, cam.position.y, cam.position.z);
    V3 right = vnorm(vcross(vsub(v3(cam.target.x, cam.target.y, cam.target.z), eye), v3(cam.up.x, cam.up.y, cam.up.z)));
    audio_listener(eye.x, eye.y, eye.z, right.x, right.y, right.z);
    AudioParams P = {0};
    P.master = soundOff || paused ? 0.0f : 0.85f;
    P.rate = slowmo ? 0.5f : 1.0f;
    const Car *pc = &w->cars[0];
    // Engines: the player's car on voice 0, the nearest moving others on the rest.
    for (int k = 0; k < AUD_CARS; k++) P.car[k].id = -1;
    float best[AUD_CARS]; for (int k = 0; k < AUD_CARS; k++) best[k] = 0;
    for (int i = 0; i < w->ncars; i++) {
        const Car *c = &w->cars[i];
        if (!c->active || c->exploded) continue;
        float rev = car_rev(i, c, dt), sp = vlen(c->vel);
        float load = fmaxf(c->ctl.throttle, vdot(c->vel, c->fwd) < -0.3f ? c->ctl.brake : 0.0f);
        int running = i == 0 ? !flying && !player.onFoot : (sp > 0.5f || c->ctl.throttle > 0.02f);    // parked cars are switched off
        float eng = car_engine_health(c) * car_fuel_power(c);
        if (!running || eng <= 0) continue;                 // a dead (or dry) engine makes no sound
        load *= eng; rev *= 0.5f + 0.5f * eng;              // a hurt one labours
        float gl, gr;
        audio_spatial(c->pos.x, c->pos.y, c->pos.z, 7.0f, &gl, &gr);
        if (i == 0 && inside) gl = gr = 0.75f;
        AudCar v = {i, c->type == VEH_PICKUP ? ENG_ELECTRIC : c->type == VEH_SEMI ? ENG_DIESEL : ENG_PETROL, rev, load, gl, gr};
        if (i == 0) { P.car[0] = v; continue; }
        float g = gl + gr;
        for (int k = 1; k < AUD_CARS; k++)                              // keep the loudest three, loudest first
            if (g > best[k]) {
                for (int m = AUD_CARS - 1; m > k; m--) { P.car[m] = P.car[m - 1]; best[m] = best[m - 1]; }
                P.car[k] = v; best[k] = g; break;
            }
    }
    // Keep each car on the voice it already has, so engines do not swap pitch when the order changes.
    static int slot[AUD_CARS] = {-1, -1, -1, -1};
    AudCar keep[AUD_CARS]; int used[AUD_CARS] = {0};
    for (int k = 1; k < AUD_CARS; k++) { keep[k].id = -1; keep[k].gl = keep[k].gr = 0; }
    for (int k = 1; k < AUD_CARS; k++)
        for (int m = 1; m < AUD_CARS; m++) if (P.car[m].id >= 0 && P.car[m].id == slot[k]) { keep[k] = P.car[m]; used[m] = 1; }
    for (int m = 1; m < AUD_CARS; m++) {
        if (P.car[m].id < 0 || used[m]) continue;
        for (int k = 1; k < AUD_CARS; k++) if (keep[k].id < 0) { keep[k] = P.car[m]; break; }
    }
    for (int k = 1; k < AUD_CARS; k++) { P.car[k] = keep[k]; slot[k] = keep[k].id; }

    // Wind and tyres, for whatever the listener is riding in.
    V3 yv = flying && ap ? ap->vel : player.onFoot ? player.walker.v : pc->vel;
    float sp = vlen(yv);
    P.wind = fminf(1.0f, powf(sp / 80.0f, 1.6f)) * (inside ? 0.45f : 0.7f) + 0.02f;
    if (!flying) {
        int nc = 0; float slip = 0;
        for (int k = 0; k < pc->nw; k++) if (pc->w[k].contact) { nc++; slip = fmaxf(slip, pc->w[k].slip); }
        int paved = lroad(pc->pos.x, pc->pos.z) != 0;
        float fr = pc->nw ? (float)nc / pc->nw : 0.0f;
        P.road = fr * fminf(1.0f, powf(sp / 45.0f, 1.2f)) * (paved ? 0.45f : 0.7f);
        P.skid = sp > 2.0f ? clampf((slip - 0.12f) / 0.6f, 0, 1) * (paved ? 1.0f : 0.15f) * (weather == 3 ? 0.15f : weather ? 0.7f : 1.0f) : 0.0f;
    } else if (ap && ap->kind == AC_AIRLINER && ap->onGround) P.road = fminf(1.0f, sp / 70.0f) * 0.6f;
    P.rain = weather == 2 ? (inside ? 0.7f : 1.0f) : 0.0f;
    // Scraping: aircraft sliding on the ground (from emit_crash_fx), cars on their roof or side.
    P.scrape = sndScrape;
    for (int i = 0; i < w->ncars; i++) {
        const Car *c = &w->cars[i];
        if (!c->active || c->up.y > 0.35f || vlen(c->vel) < 2.5f || c->pos.y > lth(c->pos.x, c->pos.z) + 2.0f) continue;
        float gl, gr;
        audio_spatial(c->pos.x, c->pos.y, c->pos.z, 10.0f, &gl, &gr);
        P.scrape = fmaxf(P.scrape, 0.5f * (gl + gr) * fminf(1.0f, vlen(c->vel) / 15.0f));
    }
    for (int i = 0; i < w->ncars; i++) {                    // the nearest siren
        const Car *c = &w->cars[i];
        if (!c->active || !c->siren) continue;
        float gl, gr;
        audio_spatial(c->pos.x, c->pos.y, c->pos.z, 28.0f, &gl, &gr);
        if (i == 0 && inside && !flying) gl = gr = 0.45f;
        if (gl + gr > P.sirenL + P.sirenR) { P.sirenL = gl; P.sirenR = gr; }
    }
    for (int ai = 0; ai < w->nplanes; ai++) {
        if (fireT[ai] <= 0) continue;
        float gl, gr;
        audio_spatial(w->air[ai].pos.x, w->air[ai].pos.y, w->air[ai].pos.z, 18.0f, &gl, &gr);
        P.fire = fmaxf(P.fire, 0.5f * (gl + gr) * fminf(1.0f, fireT[ai] / 20.0f));
    }
    // Helicopter and the airliner you can fly.
    if (w->heli >= 0) {
        const Airframe *A = &w->air[w->heli];
        P.heliRpm = A->rotorBroken ? fminf(A->rpm, 0.5f) : A->rpm; P.heliLoad = A->thr; P.heliTail = A->tailBroken ? 0.0f : 1.0f;
        audio_spatial(A->pos.x, A->pos.y, A->pos.z, 26.0f, &P.heliL, &P.heliR);
        if (flying == 2 && inside) P.heliL = P.heliR = 0.6f;
    }
    if (w->flyable >= 0) {
        const Airframe *A = &w->air[w->flyable];
        P.jetN1 = A->wrecked || A->fuel <= 0.0f ? 0.0f : A->pilot ? 0.22f + 0.78f * A->thr : A->thr > 0.02f ? 0.22f + 0.78f * A->thr : 0.0f;
        audio_spatial(A->pos.x, A->pos.y, A->pos.z, 45.0f, &P.jetL, &P.jetR);
        if (flying == 1 && inside) P.jetL = P.jetR = 0.4f;
    }
    audio_set(&P);

    // Crashes.
    if (sndHush > 0) { hitCar[0].cool = sndHush; sndHush = 0; }
    for (int i = 0; i < w->ncars; i++) {
        const Car *c = &w->cars[i];
        if (!c->active) { hitCar[i].cool = 0.3f; continue; }
        float g = hit_track(&hitCar[i], c->pos, c->vel, c->brokenBeams, simdt, dt);
        if (g > 0) audio_play(SND_CRASH, fminf(1.0f, g * (c->type == VEH_SEMI ? 1.3f : 1.0f)), c->pos.x, c->pos.y, c->pos.z);
    }
    for (int ai = 0; ai < w->nplanes; ai++) {
        const Airframe *A = &w->air[ai];
        if (A->asleep) { hitAir[ai].pos = A->pos; hitAir[ai].vel = A->vel; hitAir[ai].broken = A->nbroken; continue; }
        float g = hit_track(&hitAir[ai], A->pos, A->vel, A->nbroken, simdt, dt);
        if (g > 0) audio_play(SND_CRASH, fminf(1.0f, g * 1.4f), A->pos.x, A->pos.y, A->pos.z);
    }
    // Trees going over.
    if (sndTrees > w->treesDown) sndTrees = -1;
    if (sndTrees >= 0 && w->treesDown > sndTrees)
        for (int i = 0; i < w->ntree; i++) {
            const Tree *T = &w->tree[i];
            if (T->broken && T->tilt < 0.12f) audio_play(T->kind == TREE_POLE ? SND_CRASH : SND_TREE, clampf(T->h / 12.0f, 0.4f, 1.0f), T->x, T->y + 1.0f, T->z);
        }
    sndTrees = w->treesDown;
}
