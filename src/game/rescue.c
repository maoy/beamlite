// Ambulance rescues. See rescue.h.
#include "game/rescue.h"
#include "core/clock.h"
#include "game/game.h"
#include "game/state.h"
#include "maps/spawn.h"
#include "ui/hud.h"

#define LOAD_DIST 9.0f          // stop this close to the patient ...
#define LOAD_TIME 2.0f          // ... for this long to load them
#define DROP_DIST 9.0f          // and this close to the hospital bay to hand them over
#define CAS_LIFE 300.0f         // nobody comes in five minutes: the casualty is gone (taken some other way)
#define HURT_DAMAGE 35.0f       // a traffic car damaged past this leaves its driver hurt

static struct {
    int on, aboard, hosp, ai;   // a casualty; in the ambulance; the hospital it is going to; the AI ambulance sent (-1 none)
    V3 p; float yaw;            // where they lie, and which way
    float age, load, timer, aiWait;
} cas;
static int rescues;
static float lastDmg[MAX_CARS];

int rescue_state(void) { return (cas.on ? 1 + cas.aboard : 0) + 10 * rescues; }
void rescue_reset(void) { memset(&cas, 0, sizeof cas); cas.ai = -1; memset(lastDmg, 0, sizeof lastDmg); }

static int in_ambulance(const Game *g) {
    const Car *pc = &g->world.cars[0];
    return !player.onFoot && !player.flying && pc->type == VEH_AMBULANCE && !pc->exploded && pc->active;
}
static float flat_dist(V3 a, V3 b) { float dx = a.x - b.x, dz = a.z - b.z; return sqrtf(dx * dx + dz * dz); }
static int nearest_hospital(V3 p) {
    int best = 0; float bd = 1e30f;
    for (int h = 0; h < NHOSPITALS; h++) { float d = flat_dist(p, hospital_pos(h)); if (d < bd) { bd = d; best = h; } }
    return best;
}

void rescue_casualty(World *w, V3 p, int dispatch, V3 you) {
    if (cas.on && cas.aboard) return;                   // one at a time: the one aboard comes first
    if (cas.on && cas.age < 20.0f) return;              // a pile-up: the first call stands
    // Somewhere clear on dry ground near p: try rings of points round it.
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
    if (!found) return;                                 // in the bay or inside a ruin: nobody to pick up
    if (cas.ai >= 0) traffic_release(w, cas.ai);
    memset(&cas, 0, sizeof cas);
    cas.on = 1; cas.p = at; cas.yaw = (float)(fmod(at.x * 12.9898 + at.z * 78.233, 6.2831853));
    cas.ai = dispatch ? traffic_dispatch_ambulance(w, at, you) : -1;
}

void rescue_frame(Game *g, float dt) {
    World *w = &g->world;
    Car *pc = &w->cars[0];
    // A traffic driver hurt: their car wrecked (crossing the line once, not every frame after).
    for (int j = 1; j < w->ncars; j++) {
        const Car *c = &w->cars[j];
        float d = c->active ? c->damage : 0.0f;
        if (traffic_is_ai(j) && c->type != VEH_AMBULANCE && d >= HURT_DAMAGE && lastDmg[j] < HURT_DAMAGE)
            rescue_casualty(w, vadd(c->pos, vscale(c->right, 2.6f)), 0, g->playerAt);
        lastDmg[j] = d;
    }
    if (!cas.on || dt <= 0) return;
    int amb = in_ambulance(g);
    float speed = vlen(pc->vel);
    if (!cas.aboard) {
        cas.age += dt;
        if (cas.age > CAS_LIFE) { if (cas.ai >= 0) traffic_release(w, cas.ai); cas.on = 0; return; }
        // The AI ambulance got there first: after a few seconds on the scene it takes them.
        if (cas.ai >= 0 && !traffic_responding(cas.ai)) cas.ai = -1;        // it gave up (wrecked, stuck, traffic redealt)
        if (cas.ai >= 0 && traffic_on_scene(w, cas.ai)) {
            if ((cas.aiWait += dt) > 6.0f) {
                traffic_release(w, cas.ai);
                cas.on = 0;
                if (amb) hud_toast("THE OTHER AMBULANCE TOOK THE PATIENT");
                return;
            }
        }
        if (amb && flat_dist(pc->pos, cas.p) < LOAD_DIST && speed < 1.5f) cas.load += dt; else cas.load = 0;
        if (cas.load > LOAD_TIME) {
            cas.aboard = 1; cas.hosp = nearest_hospital(cas.p);
            float d = flat_dist(cas.p, hospital_pos(cas.hosp));
            cas.timer = 45.0f + d / 11.0f;              // about 40 km/h on the way, plus time to get going
            if (cas.ai >= 0) { traffic_release(w, cas.ai); cas.ai = -1; }
            hud_toast(TextFormat("PATIENT ABOARD: %s, %d S", HOSPITALS[cas.hosp].name, (int)cas.timer));
        }
        return;
    }
    cas.timer -= dt;
    if (pc->type != VEH_AMBULANCE || pc->exploded) { cas.on = 0; hud_toast("THE PATIENT WAS LOST WITH THE AMBULANCE"); return; }
    if (cas.timer <= 0) { cas.on = 0; hud_toast("THE PATIENT DID NOT MAKE IT"); return; }
    if (amb && flat_dist(pc->pos, hospital_pos(cas.hosp)) < DROP_DIST && speed < 1.5f) {
        rescues++;
        cas.on = 0;
        hud_toast(TextFormat("PATIENT DELIVERED, %d S TO SPARE  -  RESCUES: %d", (int)cas.timer, rescues));
        audio_play(SND_CHIME, 1.0f, pc->pos.x, pc->pos.y, pc->pos.z);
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

void rescue_draw_world(const Game *g) {
    for (int h = 0; h < NHOSPITALS; h++)
        if (flat_dist(hospital_pos(h), v3(g->cam.position.x, 0, g->cam.position.z)) < 600.0f) draw_hospital(h, cas.on && cas.aboard && cas.hosp == h);
    if (cas.on && !cas.aboard) draw_patient();
}

// A tall pulsing column of light, seen from far off: red over the patient, green over the hospital.
static void beacon(V3 p, Color c) {
    float g = terrain_height(p.x, p.z), k = 0.6f + 0.4f * sinf((float)game_time() * 5.0f);
    Color cc = {(unsigned char)(c.r * k), (unsigned char)(c.g * k), (unsigned char)(c.b * k), 255};
    DrawCylinderEx((Vector3){p.x, g + 0.3f, p.z}, (Vector3){p.x, g + 70.0f, p.z}, 0.2f, 0.1f, 8, cc);
}
void rescue_draw_glow(const Game *g) {
    if (!cas.on || !in_ambulance(g)) return;
    rlDrawRenderBatchActive();
    post_emissive_begin(2.5f);
    if (!cas.aboard) beacon(cas.p, (Color){255, 40, 30, 255});
    else beacon(hospital_pos(cas.hosp), (Color){40, 255, 90, 255});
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
    if (!cas.on) return;
    float sw = (float)GetScreenWidth(), y = 160;
    int amb = in_ambulance(g);
    char line[96], sub[96]; Color col = RAYWHITE;
    if (cas.aboard) {
        V3 h = hospital_pos(cas.hosp);
        int t = (int)ceilf(cas.timer);
        snprintf(line, sizeof line, "TO %s  %d M  %d:%02d", HOSPITALS[cas.hosp].name, (int)flat_dist(g->playerAt, h), t / 60, t % 60);
        snprintf(sub, sizeof sub, "stop in the blue bay to hand the patient over");
        if (cas.timer < 15.0f && fmod(game_time() * 2.0, 1.0) < 0.5) col = (Color){255, 70, 60, 255};
        if (amb) screen_marker(g, h, (Color){40, 200, 90, 255}, TextFormat("%d m", (int)flat_dist(g->playerAt, h)));
    } else {
        snprintf(line, sizeof line, "CASUALTY  %d M", (int)flat_dist(g->playerAt, cas.p));
        if (!amb) snprintf(sub, sizeof sub, "%s", cas.ai >= 0 ? "an ambulance is on its way  -  [V] take one yourself" : "take an ambulance ([V]) and pick them up");
        else if (cas.load > 0) snprintf(sub, sizeof sub, "loading the patient...");
        else snprintf(sub, sizeof sub, "%s", cas.ai >= 0 ? "stop beside them  -  another ambulance is on its way" : "stop beside them to load them");
        if (amb) screen_marker(g, cas.p, (Color){220, 40, 34, 255}, TextFormat("%d m", (int)flat_dist(g->playerAt, cas.p)));
    }
    float w = fmaxf(txtw(line, 22), txtw(sub, 14)) + 40;
    DrawRectangle((int)(sw * 0.5f - w * 0.5f), (int)y - 8, (int)w, 56, (Color){10, 12, 16, 200});
    DrawRectangle((int)(sw * 0.5f - w * 0.5f), (int)y - 8, 6, 56, (Color){220, 40, 34, 255});
    txt(line, sw * 0.5f - txtw(line, 22) * 0.5f, y, 22, col);
    txt(sub, sw * 0.5f - txtw(sub, 14) * 0.5f, y + 28, 14, HUD_DIM);
}
