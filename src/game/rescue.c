// Ambulance rescues. See rescue.h.
#include "game/rescue.h"
#include "core/clock.h"
#include "core/util.h"
#include "game/game.h"
#include "game/state.h"
#include "maps/spawn.h"
#include "ui/hud.h"

#define LOAD_DIST 9.0f          // stop the ambulance this close to the patient ...
#define LOAD_TIME 2.0f          // ... for this long to load them
#define DROP_DIST 9.0f          // and this close to the hospital bay to hand them over
#define AIR_DIST 15.0f          // the helicopter: land this close to the patient, or to the helipad
#define AIRLIFT_FAR 700.0f      // further than this from any hospital (or out between the regions): airlift only
#define CAS_LIFE 300.0f         // nobody comes in five minutes: the casualty is gone (taken some other way)
#define HURT_DAMAGE 35.0f       // a traffic car damaged past this leaves its driver hurt
#define WAIT_DRAIN 0.1f         // condition lost per second lying there
#define JOLT_FREE 8.0f          // m/s^2 of the carrier's acceleration the patient rides out; past it, it hurts
#define JOLT_COST 1.5f          // condition points per m/s of speed change past that
#define NEXT_CALL 4.0f          // on shift: seconds to the next call

static struct {
    int on, aboard, hosp, ai, air;    // a casualty; aboard; the hospital they go to; the AI ambulance sent (-1 none); airlift
    V3 p; float yaw;                  // where they lie, and which way
    float age, load, aiWait;
    float cond, rate, jolt, hitT;     // condition (100 well .. 0 lost), its drain per second aboard, the carrier's smoothed jolt, a red flash
    V3 lastVel; int haveVel;
    const char *what;                 // what happened (shown in the panel)
} cas;
static struct { int on, saved, score, streak, best, noCalls; float next; } shift;
static int rescues, streak;
static const char CRASH[] = "A CRASH";           // deliveries made; saves in a row

int rescue_state(void) { return (cas.on ? 1 + cas.aboard : 0) + 10 * rescues + 1000 * shift.on; }
void rescue_force_airlift(void) { if (cas.on && !cas.aboard) cas.air = 1; }
float rescue_condition(void) { return cas.on ? cas.cond : -1.0f; }
void rescue_reset(void) { memset(&cas, 0, sizeof cas); cas.ai = -1; hospital_helipads_forget(); }

static Airframe *heli_flown(const Game *g) {
    return player.flying == 2 && g->hel && !g->hel->blown && !g->hel->wrecked ? g->hel : NULL;
}
static int in_ambulance(const Game *g) {
    const Car *pc = &g->world.cars[0];
    return !player.onFoot && !player.flying && pc->type == VEH_AMBULANCE && !pc->exploded && pc->active;
}
static int suits(const Game *g) { return cas.air ? heli_flown(g) != NULL : in_ambulance(g); }    // in the right vehicle for this patient
static float flat_dist(V3 a, V3 b) { float dx = a.x - b.x, dz = a.z - b.z; return sqrtf(dx * dx + dz * dz); }
static int nearest_hospital(V3 p, float *d) {
    int best = 0; float bd = 1e30f;
    for (int h = 0; h < NHOSPITALS; h++) { float dd = flat_dist(p, hospital_pos(h)); if (dd < bd) { bd = dd; best = h; } }
    if (d) *d = bd;
    return best;
}
static int far_off(V3 p) { float d; nearest_hospital(p, &d); return region_at(p.x, p.z) < 0 || d > AIRLIFT_FAR; }
static V3 drop_point(const Game *g) { return cas.air ? hospital_helipad(&g->world, cas.hosp) : hospital_pos(cas.hosp); }

static void lose_streak(void) { streak = 0; shift.streak = 0; }

// Put someone down near p (moved clear of anything solid). 0: nowhere dry and clear.
static int place(World *w, V3 p, int dispatch, V3 you, const char *what) {
    V3 at = p; int found = 0;
    for (int ring = 0; ring < 5 && !found; ring++)
        for (int k = 0; k < (ring ? 8 : 1) && !found; k++) {     // p itself first, then rings 3, 6, 9 and 12 m out
            float r = ring * 3.0f, a = k * 0.785398f + ring * 0.4f;
            V3 q = v3(p.x + cosf(a) * r, 0, p.z + sinf(a) * r);
            q.y = terrain_height(q.x, q.z);
            if (q.y < AP_SEA_Y + 0.1f && sea_dist(q.x, q.z) > 0) continue;
            if (world_point_solid(w, vadd(q, v3(0, 0.6f, 0)))) continue;
            at = q; found = 1;
        }
    if (!found) return 0;                               // in the bay or inside a ruin: nobody to pick up
    if (cas.ai >= 0) traffic_release(w, cas.ai);
    memset(&cas, 0, sizeof cas);
    cas.on = 1; cas.p = at; cas.cond = 100.0f; cas.what = what;
    cas.yaw = (float)(fmod(at.x * 12.9898 + at.z * 78.233, 6.2831853));
    cas.air = far_off(at);
    cas.ai = dispatch && !cas.air ? traffic_dispatch_ambulance(w, at, you) : -1;
    if (shift.on) hud_toast(TextFormat("%s: %s", cas.air ? "AIRLIFT CALL" : "NEW CALL", what));
    return 1;
}

void rescue_casualty(World *w, V3 p, int dispatch, V3 you) {
    if (cas.on && cas.aboard) return;                   // one at a time: the one aboard comes first
    if (cas.on && cas.what == CRASH && cas.age < 20.0f) return;  // a pile-up: the first crash stands (a shift call gives way to it)
    place(w, p, dispatch, you, CRASH);
}

// ---- shifts: back-to-back calls while you are on duty in the ambulance or the helicopter

static const char *CALLS[] = {"A FALL", "SOMEONE COLLAPSED", "A CYCLIST HIT BY A CAR", "CHEST PAINS", "A BAD BURN", "A KID FELL OFF A WALL"};
static const char *AIR_CALLS[] = {"A HIKER FELL", "A FARM ACCIDENT", "A CAR OFF THE ROAD", "A FALL FROM A LADDER"};

// A street in the region you are in (ambulance), or open country between the regions (helicopter).
static int new_call(Game *g) {
    World *w = &g->world;
    V3 you = g->playerAt;
    int air = heli_flown(g) != NULL, reg = region_at(you.x, you.z);
    if (!air && reg < 0) return 0;
    for (int tries = 0; tries < 400; tries++) {
        float a = frand() * 6.2831853f, r = air ? 600.0f + 900.0f * frand() : 150.0f + 450.0f * frand();
        V3 q = v3(you.x + cosf(a) * r, 0, you.z + sinf(a) * r);
        if (air) {
            if (region_at(q.x, q.z) >= 0 || !landing_clear(w, q, 8.0f)) continue;
        } else {
            int rd = road_at(q.x, q.z);
            if (region_at(q.x, q.z) != reg || rd < 1 || rd > 3) continue;
            q.y = terrain_height(q.x, q.z);
            if (world_point_solid(w, vadd(q, v3(0, 0.6f, 0))) || far_off(q)) continue;
        }
        const char *what = air ? AIR_CALLS[(int)(frand() * 4) % 4] : CALLS[(int)(frand() * 6) % 6];
        if (place(w, q, 0, you, what)) return 1;
    }
    return 0;
}

void rescue_toggle_shift(Game *g) {
    if (shift.on) {
        shift.on = 0;
        hud_toast(TextFormat("SHIFT OVER: %d SAVED, %d POINTS, BEST STREAK %d", shift.saved, shift.score, shift.best));
        return;
    }
    if (!in_ambulance(g) && !heli_flown(g)) { hud_toast("GO ON CALL IN THE AMBULANCE OR THE HELICOPTER"); return; }
    memset(&shift, 0, sizeof shift);
    shift.on = 1; shift.next = 1.0f; streak = 0;
    hud_toast(heli_flown(g) ? "ON CALL: AIR AMBULANCE" : "ON CALL: STAND BY FOR THE FIRST CALL");
}

static void shift_frame(Game *g, float dt) {
    if (!shift.on) return;
    if (!in_ambulance(g) && !heli_flown(g)) { rescue_toggle_shift(g); return; }   // got out: off duty
    if (cas.on) { shift.next = NEXT_CALL; return; }
    if ((shift.next -= dt) > 0) return;
    if (new_call(g)) { shift.noCalls = 0; return; }
    shift.next = 3.0f;
    if (!shift.noCalls++) hud_toast("NO CALLS OUT HERE: DRIVE INTO TOWN");
}

// How hard the vehicle carrying the patient is being thrown about: its acceleration, smoothed over a
// few frames so a single noisy one doesn't count, and what that costs the patient.
static void jolts(V3 vel, float dt) {
    if (cas.haveVel) {
        float a = vlen(vsub(vel, cas.lastVel)) / dt, k = fminf(1.0f, dt / 0.08f);
        cas.jolt += (a - cas.jolt) * k;
        float loss = JOLT_COST * fmaxf(0.0f, cas.jolt - JOLT_FREE) * dt;
        cas.cond -= loss;
        if (loss > 0.3f) cas.hitT = 0.5f;
    }
    cas.lastVel = vel; cas.haveVel = 1;
}

static void lost(const char *why) {
    cas.on = 0; lose_streak();
    hud_toast(why);
}

void rescue_frame(Game *g, float dt) {
    World *w = &g->world;
    Car *pc = &w->cars[0];
    // A traffic driver hurt: their car wrecked (crossing the line once, not every frame after).
    static float lastDmg[MAX_CARS];
    for (int j = 1; j < w->ncars; j++) {
        const Car *c = &w->cars[j];
        float d = c->active ? c->damage : 0.0f;
        if (traffic_is_ai(j) && c->type != VEH_AMBULANCE && d >= HURT_DAMAGE && lastDmg[j] < HURT_DAMAGE)
            rescue_casualty(w, vadd(c->pos, vscale(c->right, 2.6f)), 0, g->playerAt);
        lastDmg[j] = d;
    }
    // A car torn in two on a tree or a pole (120 km/h or more): whoever was in it is hurt, the
    // player included (then an ambulance is sent, since they have no way to take themself).
    static int lastSplit[MAX_CARS];
    for (int j = 0; j < w->ncars; j++) {
        const Car *c = &w->cars[j];
        int sp = c->active && c->split;
        if (sp && !lastSplit[j] && (j == 0 || traffic_is_ai(j)))
            rescue_casualty(w, vadd(c->pos, vscale(c->right, 2.6f)), j == 0, g->playerAt);
        lastSplit[j] = sp;
    }
    if (dt <= 0) return;
    shift_frame(g, dt);
    if (!cas.on) return;
    cas.hitT = fmaxf(0.0f, cas.hitT - dt);
    Airframe *H = heli_flown(g);
    int ok = suits(g);
    V3 at = cas.air ? (H ? H->pos : g->playerAt) : pc->pos;
    float speed = cas.air ? (H ? vlen(H->vel) : 99.0f) : vlen(pc->vel);
    int stopped = speed < 1.5f && (!cas.air || (H && H->onGround));
    float reach = cas.air ? AIR_DIST : LOAD_DIST;
    if (!cas.aboard) {
        cas.age += dt;
        cas.cond -= WAIT_DRAIN * dt;
        if (cas.cond <= 0) { if (cas.ai >= 0) traffic_release(w, cas.ai); lost("THE CASUALTY DIED BEFORE ANYONE GOT THERE"); return; }
        if (cas.age > CAS_LIFE) { if (cas.ai >= 0) traffic_release(w, cas.ai); cas.on = 0; return; }
        // The AI ambulance got there first: after a few seconds on the scene it takes them.
        if (cas.ai >= 0 && !traffic_responding(cas.ai)) cas.ai = -1;        // it gave up (wrecked, stuck, traffic redealt)
        if (cas.ai >= 0 && traffic_on_scene(w, cas.ai)) {
            if ((cas.aiWait += dt) > 6.0f) {
                traffic_release(w, cas.ai);
                cas.on = 0; lose_streak();
                if (ok || shift.on) hud_toast("THE OTHER AMBULANCE TOOK THE PATIENT");
                return;
            }
        }
        if (ok && flat_dist(at, cas.p) < reach && stopped) cas.load += dt; else cas.load = 0;
        if (cas.load > LOAD_TIME) {
            float d;
            cas.hosp = nearest_hospital(cas.p, &d);
            d = flat_dist(cas.p, drop_point(g));
            float eta = cas.air ? 30.0f + d / 40.0f : 30.0f + d / 11.0f;   // the helicopter at about 140 km/h, the ambulance about 40
            cas.aboard = 1; cas.rate = 50.0f / eta; cas.haveVel = 0; cas.jolt = 0;
            if (cas.ai >= 0) { traffic_release(w, cas.ai); cas.ai = -1; }
            hud_toast(TextFormat("PATIENT ABOARD: %s%s - DRIVE SMOOTHLY", HOSPITALS[cas.hosp].name, cas.air ? " HELIPAD" : ""));
        }
        return;
    }
    // Aboard: they lose ground on the way, and every hard jolt hurts.
    if (cas.air ? (!g->hel || g->hel->blown) : (pc->type != VEH_AMBULANCE || pc->exploded || pc->split)) { lost(cas.air ? "THE PATIENT WAS LOST WITH THE HELICOPTER" : "THE PATIENT WAS LOST WITH THE AMBULANCE"); return; }
    jolts(cas.air ? g->hel->vel : pc->vel, dt);
    cas.cond -= cas.rate * dt;
    if (cas.cond <= 0) { cas.cond = 0; lost("THE PATIENT DID NOT MAKE IT"); return; }
    if (ok && flat_dist(at, drop_point(g)) < (cas.air ? AIR_DIST : DROP_DIST) && stopped) {
        float mult = fminf(3.0f, 1.0f + 0.5f * streak);
        int pts = (int)lroundf(cas.cond * 10.0f * mult);
        rescues++; streak++;
        if (shift.on) { shift.saved++; shift.score += pts; shift.streak = streak; if (streak > shift.best) shift.best = streak; }
        cas.on = 0;
        hud_toast(TextFormat("PATIENT DELIVERED IN %d%% SHAPE: +%d (x%.1f)  -  RESCUES: %d", (int)ceilf(cas.cond), pts, mult, rescues));
        audio_play(SND_CHIME, 1.0f, at.x, at.y, at.z);
    }
}

// ---- drawing

// Someone lying on the ground in a blanket, an arm out.
static void draw_patient(void) {
    V3 p = cas.p;
    rlPushMatrix();
    rlTranslatef(p.x, p.y, p.z);
    rlRotatef(cas.yaw * 57.29578f, 0, 1, 0);
    DrawCube((Vector3){0.10f, 0.14f, 0}, 1.25f, 0.24f, 0.56f, (Color){170, 40, 40, 255});        // a red blanket over the body
    DrawCube((Vector3){0.95f, 0.09f, -0.10f}, 0.55f, 0.16f, 0.15f, (Color){40, 46, 70, 255});     // legs out from under it
    DrawCube((Vector3){0.95f, 0.09f, 0.12f}, 0.55f, 0.16f, 0.15f, (Color){40, 46, 70, 255});
    DrawSphere((Vector3){-0.70f, 0.13f, 0}, 0.13f, (Color){214, 170, 140, 255});                  // head
    DrawCube((Vector3){-0.20f, 0.06f, 0.48f}, 0.55f, 0.10f, 0.12f, (Color){214, 170, 140, 255});  // an arm out
    rlPopMatrix();
}
// A drop-off bay: blue paint with a white cross in the lane, and a sign with a red cross on the kerb.
static void draw_hospital(int h, int lit) {
    const Hospital *H = &HOSPITALS[h];
    V3 p = hospital_pos(h);
    float a = H->hdg * 0.0174533f, fx = cosf(a), fz = sinf(a), rx = -fz, rz = fx;
    float g = terrain_height(p.x, p.z);
    rlPushMatrix();
    rlTranslatef(p.x, g, p.z);
    rlRotatef(-H->hdg, 0, 1, 0);                        // local x along the lane, z to its right
    DrawCube((Vector3){0, 0.04f, 0}, 8.0f, 0.05f, 3.4f, lit ? (Color){40, 120, 230, 255} : (Color){30, 80, 170, 255});
    DrawCube((Vector3){0, 0.07f, 0}, 2.6f, 0.04f, 0.7f, RAYWHITE);
    DrawCube((Vector3){0, 0.07f, 0}, 0.7f, 0.04f, 2.6f, RAYWHITE);
    rlPopMatrix();
    V3 s = v3(p.x + rx * 5.2f, 0, p.z + rz * 5.2f);
    float sg = terrain_height(s.x, s.z);
    DrawCylinderEx((Vector3){s.x, sg, s.z}, (Vector3){s.x, sg + 3.0f, s.z}, 0.07f, 0.07f, 8, (Color){120, 124, 130, 255});
    rlPushMatrix();
    rlTranslatef(s.x, sg + 3.6f, s.z);
    rlRotatef(-H->hdg, 0, 1, 0);
    DrawCube((Vector3){0, 0, 0}, 1.5f, 1.5f, 0.12f, RAYWHITE);
    DrawCube((Vector3){0, 0, 0}, 1.1f, 0.34f, 0.16f, (Color){210, 30, 34, 255});
    DrawCube((Vector3){0, 0, 0}, 0.34f, 1.1f, 0.16f, (Color){210, 30, 34, 255});
    rlPopMatrix();
}

// A helipad: a grey slab with a yellow ring and a white H, standing proud of uneven ground.
static void draw_helipad(V3 p, int lit) {
    float g = p.y;
    DrawCube((Vector3){p.x, g - 0.25f, p.z}, 13.0f, 0.66f, 13.0f, (Color){92, 96, 102, 255});
    DrawCylinder((Vector3){p.x, g + 0.08f, p.z}, 5.4f, 5.4f, 0.02f, 32, lit ? (Color){255, 220, 40, 255} : (Color){230, 190, 30, 255});
    DrawCylinder((Vector3){p.x, g + 0.09f, p.z}, 4.9f, 4.9f, 0.02f, 32, (Color){92, 96, 102, 255});
    DrawCube((Vector3){p.x - 1.2f, g + 0.11f, p.z}, 0.5f, 0.02f, 3.4f, RAYWHITE);
    DrawCube((Vector3){p.x + 1.2f, g + 0.11f, p.z}, 0.5f, 0.02f, 3.4f, RAYWHITE);
    DrawCube((Vector3){p.x, g + 0.11f, p.z}, 2.4f, 0.02f, 0.5f, RAYWHITE);
}

void rescue_draw_world(const Game *g) {
    for (int h = 0; h < NHOSPITALS; h++)
        if (flat_dist(hospital_pos(h), v3(g->cam.position.x, 0, g->cam.position.z)) < 600.0f) {
            int dest = cas.on && cas.aboard && cas.hosp == h;
            draw_hospital(h, dest && !cas.air);
            draw_helipad(hospital_helipad(&g->world, h), dest && cas.air);
        }
    if (cas.on && !cas.aboard) draw_patient();
}

// A tall pulsing column of light, seen from far off: red over the patient, green over the hospital.
static void beacon(V3 p, Color c) {
    float g = terrain_height(p.x, p.z), k = 0.6f + 0.4f * sinf((float)game_time() * 5.0f);
    Color cc = {(unsigned char)(c.r * k), (unsigned char)(c.g * k), (unsigned char)(c.b * k), 255};
    DrawCylinderEx((Vector3){p.x, g + 0.3f, p.z}, (Vector3){p.x, g + 70.0f, p.z}, 0.2f, 0.1f, 8, cc);
}
void rescue_draw_glow(const Game *g) {
    if (!cas.on || !suits(g)) return;
    rlDrawRenderBatchActive();
    post_emissive_begin(2.5f);
    if (!cas.aboard) beacon(cas.p, (Color){255, 40, 30, 255});
    else beacon(drop_point(g), (Color){40, 255, 90, 255});
    post_emissive_end();
}

// A marker at the target's place on screen (pinned to the edge when it is off screen or behind).
static void screen_marker(const Game *g, V3 p, Color c, const char *label) {
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    Vector3 cp = g->cam.position, ct = g->cam.target;
    V3 fwd = vnorm(v3(ct.x - cp.x, ct.y - cp.y, ct.z - cp.z));
    V3 to = v3(p.x - cp.x, p.y + 2.0f - cp.y, p.z - cp.z);
    int behind = vdot(to, fwd) < 0.5f;
    if (behind) to = vsub(to, vscale(fwd, vdot(to, fwd) - 0.5f));       // pull it in front, keep the side
    Vector2 s = GetWorldToScreen((Vector3){cp.x + to.x, cp.y + to.y, cp.z + to.z}, g->cam);
    float m = 40.0f;
    if (behind) s.y = sh - 140.0f;
    s.x = fminf(fmaxf(s.x, m), sw - m); s.y = fminf(fmaxf(s.y, 130.0f), sh - 140.0f);
    DrawPoly(s, 4, 14, 45, c);
    DrawPolyLines(s, 4, 14, 45, RAYWHITE);
    txt(label, s.x - txtw(label, 16) * 0.5f, s.y + 18, 16, RAYWHITE);
}

void rescue_draw_hud(const Game *g) {
    if (!cas.on && !shift.on) return;
    float sw = (float)GetScreenWidth(), y = 160;
    int ok = cas.on && suits(g), air = cas.air;
    char line[112], sub[112]; Color col = RAYWHITE;
    if (!cas.on) {
        snprintf(line, sizeof line, "ON CALL");
        snprintf(sub, sizeof sub, "stand by for the next call  -  [1] go off duty");
    } else if (cas.aboard) {
        V3 h = drop_point(g);
        int d = (int)flat_dist(g->playerAt, h);
        snprintf(line, sizeof line, "TO %s%s  %d M", HOSPITALS[cas.hosp].name, air ? " HELIPAD" : "", d);
        snprintf(sub, sizeof sub, "%s", air ? "land on the H pad to hand the patient over" : "stop in the blue bay to hand the patient over  -  go easy on them");
        if (ok) screen_marker(g, h, (Color){40, 200, 90, 255}, TextFormat("%d m", d));
    } else {
        int d = (int)flat_dist(g->playerAt, cas.p);
        snprintf(line, sizeof line, "%s  -  %s  %d M", air ? "AIRLIFT" : "CASUALTY", cas.what ? cas.what : "", d);
        if (air) snprintf(sub, sizeof sub, "%s", ok ? (cas.load > 0 ? "loading the patient..." : "land the helicopter beside them") : "far from the road: land the helicopter beside them  -  [TAB] to fly it");
        else if (!ok) snprintf(sub, sizeof sub, "%s", cas.ai >= 0 ? "an ambulance is on its way  -  [V] take one yourself" : "take an ambulance ([V]) and pick them up");
        else if (cas.load > 0) snprintf(sub, sizeof sub, "loading the patient...");
        else snprintf(sub, sizeof sub, "%s", cas.ai >= 0 ? "stop beside them  -  another ambulance is on its way" : "stop beside them to load them");
        if (ok) screen_marker(g, cas.p, (Color){220, 40, 34, 255}, TextFormat("%d m", d));
    }
    int bar = cas.on;
    float w = fmaxf(fmaxf(txtw(line, 22), txtw(sub, 14)), 300.0f) + 40, h = bar ? 84.0f : 56.0f;
    float x0 = sw * 0.5f - w * 0.5f;
    DrawRectangle((int)x0, (int)y - 8, (int)w, (int)h, (Color){10, 12, 16, 200});
    DrawRectangle((int)x0, (int)y - 8, 6, (int)h, (Color){220, 40, 34, 255});
    txt(line, sw * 0.5f - txtw(line, 22) * 0.5f, y, 22, col);
    txt(sub, sw * 0.5f - txtw(sub, 14) * 0.5f, y + 28, 14, HUD_DIM);
    if (bar) {                                          // the patient's condition
        float c = fmaxf(cas.cond, 0.0f) / 100.0f, bw = w - 140, bx = x0 + 20, by = y + 52;
        Color fill = c > 0.6f ? (Color){60, 200, 90, 255} : c > 0.3f ? (Color){240, 170, 40, 255} : (Color){230, 50, 40, 255};
        if (cas.hitT > 0 && fmodf(cas.hitT * 8.0f, 1.0f) < 0.5f) fill = (Color){255, 40, 30, 255};
        if (c < 0.3f && fmod(game_time() * 2.0, 1.0) < 0.5) fill = (Color){120, 20, 16, 255};
        DrawRectangle((int)bx, (int)by, (int)bw, 12, (Color){40, 42, 48, 255});
        DrawRectangle((int)bx, (int)by, (int)(bw * c), 12, fill);
        if (cas.hitT > 0) DrawRectangleLines((int)bx - 2, (int)by - 2, (int)bw + 4, 16, (Color){255, 60, 40, 255});
        const char *t = TextFormat("CONDITION %d%%", (int)ceilf(fmaxf(cas.cond, 0.0f)));
        txt(t, bx + bw + 12, by - 2, 14, RAYWHITE);
    }
    if (shift.on) {                                     // the shift so far
        const char *t = TextFormat("ON SHIFT   %d PTS   x%.1f   SAVED %d", shift.score, fminf(3.0f, 1.0f + 0.5f * streak), shift.saved);
        float tw = txtw(t, 16) + 24;
        DrawRectangle((int)(sw * 0.5f - tw * 0.5f), (int)(y - 8 + h + 4), (int)tw, 26, (Color){10, 12, 16, 180});
        txt(t, sw * 0.5f - txtw(t, 16) * 0.5f, y - 8 + h + 9, 16, (Color){255, 200, 60, 255});
    }
}
