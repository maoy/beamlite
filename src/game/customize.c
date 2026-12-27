// The customize menu. See customize.h.
#include "game/customize.h"
#include <ctype.h>
#include <sys/stat.h>
#include "game/destinations.h"
#include "game/game.h"
#include "game/state.h"
#include "gfx/mesh.h"
#include "gfx/skids.h"
#include "ui/hud.h"

int customOpen;

// ---- what can be set

enum { SUB_AIR = VEH_COUNT, SUB_HELI, NSUB };
enum { W_CAR = 1, W_AIR = 2, W_HELI = 4 };
static unsigned who_of(int s) { return s == SUB_AIR ? W_AIR : s == SUB_HELI ? W_HELI : W_CAR; }
static const char *SUB_KEY[NSUB] = {"pickup", "hatch", "semi", "police", "fueltruck", "ambulance", "airliner", "helicopter"};

typedef struct { unsigned who; const char *cat, *name, *unit; float lo, hi, step; int build; } TuneDef;
enum { T_BRAKE, T_POWER, T_FRONT, T_SPRING, T_DAMP, T_RIDE, T_LOCK, T_RSTEER, T_TANK, T_BALLAST, T_DRAG,
       T_THRUST, T_ROTOR, T_ATANK, T_WBRAKE, T_AUTH, T_TAIL, NTUNE };
static const TuneDef TUNE[NTUNE] = {
    {W_CAR, "Brakes", "Brake Force Multiplier", "%", 50, 150, 1, 0},
    {W_CAR, "Engine", "Power Multiplier", "%", 50, 200, 1, 0},
    {W_CAR, "Drivetrain", "Front Torque Share", "%", 0, 100, 1, 1},
    {W_CAR, "Suspension", "Spring Rate", "%", 50, 200, 1, 0},
    {W_CAR, "Suspension", "Damping", "%", 50, 200, 1, 0},
    {W_CAR, "Suspension", "Ride Height", "cm", -6, 10, 0.5f, 0},
    {W_CAR, "Steering", "Steering Lock", "%", 60, 130, 1, 0},
    {W_CAR, "Steering", "Rear Steer", "%", 0, 50, 1, 0},
    {W_CAR, "Chassis", "Fuel Tank Size", "%", 25, 200, 1, 0},
    {W_CAR, "Chassis", "Ballast", "kg", 0, 800, 10, 1},
    {W_CAR, "Chassis", "Aero Drag", "%", 50, 150, 1, 0},
    {W_AIR, "Engines", "Thrust Multiplier", "%", 60, 150, 1, 0},
    {W_HELI, "Engine", "Rotor Power", "%", 70, 140, 1, 0},
    {W_AIR | W_HELI, "Fuel", "Tank Size", "%", 50, 200, 1, 0},
    {W_AIR, "Brakes", "Wheel Brake Force", "%", 50, 150, 1, 0},
    {W_AIR | W_HELI, "Flight Controls", "Stick Authority", "%", 50, 150, 1, 0},
    {W_HELI, "Flight Controls", "Tail Rotor Authority", "%", 50, 150, 1, 0},
};

typedef struct { unsigned who; const char *group, *name; const char *opt[4]; int nopt, eye; } PartDef;
enum { P_ENGINE, P_TANK, P_BRAKES, P_SUSP, P_TYRES, P_WHEELS, P_MIRRORS, P_SPOILER, P_TINT,
       P_AENG, P_HENG, P_AUX, P_WINGLETS, P_SCHEME, NPART };
static const PartDef PART[NPART] = {
    {W_CAR, "Powertrain", "Engine", {"Stock", "Stage 1 Tune", "Stage 2 Tune"}, 3, 0},
    {W_CAR, "Powertrain", "Fuel Tank", {"Standard", "Long Range"}, 2, 0},
    {W_CAR, "Running Gear", "Brakes", {"Stock", "Sport", "Race"}, 3, 0},
    {W_CAR, "Running Gear", "Suspension", {"Stock", "Lowered Sport", "Lifted Off-Road"}, 3, 0},
    {W_CAR, "Running Gear", "Tyres", {"All-Season", "Sport", "Economy"}, 3, 0},
    {W_CAR, "Running Gear", "Wheels", {"Aero Covers", "Multi-Spoke Alloys"}, 2, 0},
    {W_CAR, "Body", "Door Mirrors", {"Stock Mirrors", "None"}, 2, 1},
    {W_CAR, "Body", "Roof Spoiler", {"Stock Spoiler", "None"}, 2, 1},
    {W_CAR, "Body", "Glass Tint", {"Clear", "Light Tint", "Dark Tint"}, 3, 0},
    {W_AIR, "Engines", "Turbofans", {"Standard Turbofans", "High-Thrust Turbofans"}, 2, 0},
    {W_HELI, "Engine", "Turboshaft", {"Standard Turboshaft", "Uprated Turboshaft"}, 2, 0},
    {W_AIR | W_HELI, "Fuel", "Tanks", {"Standard Tanks", "Auxiliary Tank"}, 2, 0},
    {W_AIR, "Wings", "Winglets", {"Upturned Winglets", "None"}, 2, 1},
    {W_AIR, "Livery", "Paint Scheme", {"Plain", "Cheatline", "Coloured Tail"}, 3, 0},
};

typedef struct { float tune[NTUNE]; unsigned char part[NPART], hide[NPART]; V3 col[2]; int colSet; } Setup;
static Setup live[NSUB], applied[NSUB];     // what the menu shows; what is in force
static int ready, sub = -1, liveUpd = 1;
static VehicleDef CUST[VEH_COUNT], built[VEH_COUNT];
static int defDirty[VEH_COUNT], needRebuild;
static int actRepair, actRefuel, actBeam, actApply;
static char status[96];
static int cfg_load(int s, const char *name);
static char saveName[32];
enum { TAB_PARTS, TAB_TUNING, TAB_COLOR, TAB_SAVE, TAB_DEBUG, NTAB };
static int tab = TAB_TUNING;

static float tune_default(int s, int i) {
    if (i == T_RIDE || i == T_BALLAST) return 0;
    if (s < VEH_COUNT && i == T_FRONT) return roundf(vehicle_def(s)->driveFront * 100.0f);
    if (s < VEH_COUNT && i == T_RSTEER) return roundf(vehicle_def(s)->rearSteer * 100.0f);
    return 100;
}
static int part_default(int s, int i) { return s < VEH_COUNT && i == P_WHEELS ? vehicle_def(s)->wheelStyle : 0; }
static int tune_shown(int s, int i) { return (TUNE[i].who & who_of(s)) != 0; }
static int part_shown(int s, int i) {
    if (!(PART[i].who & who_of(s))) return 0;
    if (s >= VEH_COUNT) return 1;
    const VehicleDef *D = vehicle_def(s);
    if (i == P_WHEELS) return D->wheelStyle != 2;           // the trucks keep their polished wheels
    if (i == P_MIRRORS) return D->mirrorRing >= 0;
    if (i == P_SPOILER) return D->spoilerRing >= 0;
    return 1;
}
static void stock(int s, Setup *u) {
    memset(u, 0, sizeof *u);
    for (int i = 0; i < NTUNE; i++) u->tune[i] = tune_default(s, i);
    for (int i = 0; i < NPART; i++) u->part[i] = (unsigned char)part_default(s, i);
    V3 p = s < VEH_COUNT ? vehicle_def(s)->paint : s == SUB_AIR ? v3(0.94f, 0.945f, 0.957f) : v3(0.78f, 0.12f, 0.16f);
    u->col[0] = p; u->col[1] = s == SUB_HELI ? v3(0.93f, 0.93f, 0.94f) : v3(0.78f, 0.12f, 0.16f);
}
static void init_all(void) {
    if (ready) return;
    for (int s = 0; s < NSUB; s++) { stock(s, &live[s]); applied[s] = live[s]; }
    for (int t = 0; t < VEH_COUNT; t++) { CUST[t] = built[t] = *vehicle_def(t); defDirty[t] = 1; }
    ready = 1;
}

// ---- applying a setup

static const float ENG_K[3] = {1.0f, 1.2f, 1.5f}, BRK_K[3] = {1.0f, 1.25f, 1.5f}, GRIP_K[3] = {1.0f, 1.12f, 0.9f};
static const float SUSP_KS[3] = {1.0f, 1.4f, 0.85f}, SUSP_CS[3] = {1.0f, 1.25f, 0.9f}, SUSP_H[3] = {0.0f, -0.04f, 0.08f};

static void make_def(int t, const Setup *u, VehicleDef *d) {
    const VehicleDef *S = vehicle_def(t);
    *d = *S;
    const float *k = u->tune;
    float eng = ENG_K[u->part[P_ENGINE]] * k[T_POWER] / 100.0f;
    d->enginePower *= eng; d->engineF *= eng;
    d->brakeMax *= BRK_K[u->part[P_BRAKES]] * k[T_BRAKE] / 100.0f;
    d->driveFront = k[T_FRONT] / 100.0f;
    float ks = SUSP_KS[u->part[P_SUSP]] * k[T_SPRING] / 100.0f;
    d->ks *= ks; d->kbump *= ks;
    d->cs *= SUSP_CS[u->part[P_SUSP]] * k[T_DAMP] / 100.0f;
    float rest = fmaxf(S->suspRest + SUSP_H[u->part[P_SUSP]] + k[T_RIDE] / 100.0f, 0.03f);
    d->spawnH += rest - S->suspRest; d->suspRest = rest;
    d->maxLock *= k[T_LOCK] / 100.0f;
    d->rearSteer = k[T_RSTEER] / 100.0f;
    d->tankSecs *= k[T_TANK] / 100.0f * (u->part[P_TANK] ? 1.6f : 1.0f);
    d->mass += k[T_BALLAST] + (u->part[P_TANK] ? 60.0f : 0.0f);
    d->cdA *= k[T_DRAG] / 100.0f;
    d->tyreGrip = GRIP_K[u->part[P_TYRES]];
    if (part_shown(t, P_WHEELS)) d->wheelStyle = u->part[P_WHEELS];
    if (u->part[P_MIRRORS] || u->hide[P_MIRRORS]) d->mirrorRing = -1;
    if (u->part[P_SPOILER] || u->hide[P_SPOILER]) d->spoilerRing = -1;
    d->glassTint = u->part[P_TINT];
}
// Only these are read when the car is built; the rest the car reads from its definition as it goes.
static int build_differs(const VehicleDef *a, const VehicleDef *b) {
    return a->driveFront != b->driveFront || a->mass != b->mass || a->mirrorRing != b->mirrorRing || a->spoilerRing != b->spoilerRing;
}
static void apply_air(Airframe *A, const Setup *u, int heli) {
    if (!A) return;
    const float *k = u->tune;
    A->thrustK = heli ? k[T_ROTOR] / 100.0f * (u->part[P_HENG] ? 1.12f : 1.0f) : k[T_THRUST] / 100.0f * (u->part[P_AENG] ? 1.15f : 1.0f);
    A->tankK = k[T_ATANK] / 100.0f * (u->part[P_AUX] ? 1.5f : 1.0f);
    A->brakeK = heli ? 1.0f : k[T_WBRAKE] / 100.0f;
    A->authK = k[T_AUTH] / 100.0f;
    A->yawK = heli ? k[T_TAIL] / 100.0f : 1.0f;
    A->look.scheme = heli ? 0 : u->part[P_SCHEME];
    A->look.noWinglets = !heli && (u->part[P_WINGLETS] || u->hide[P_WINGLETS]);
    A->look.set = u->colSet || A->look.scheme;
    A->look.body = u->col[0]; A->look.accent = u->col[1];
}

// The player's car, rebuilt where it is from its tuned definition, keeping its speed, paint and fuel.
static void rebuild_car(Game *g, int refuel) {
    Car *pc = &g->world.cars[0];
    int t = pc->type;
    V3 vel = pc->vel, p = pc->pos, col = pc->color;
    float hdg = atan2f(pc->fwd.z, pc->fwd.x), fuel = pc->fuel;
    skids_forget(0);
    sndHush = 0.3f;
    car_build_def(pc, &CUST[t], t, v3(p.x, lth(p.x, p.z) + CUST[t].spawnH + 0.2f, p.z), -hdg, col);
    for (int i = 0; i < pc->nn; i++) pc->n[i].v = v3(vel.x, 0, vel.z);
    if (!refuel) pc->fuel = fuel;
    built[t] = CUST[t];
    needRebuild = 0;
}

static int current_subject(void) {
    if (player.flying == 1) return SUB_AIR;
    if (player.flying == 2) return SUB_HELI;
    if (player.onFoot) return -1;
    return -2;          // the car: its type, worked out with the world in hand
}

// BEAMLITE_MOUSE=<frame>:<x>:<y>:<0 move, 1 press, 2 release>,...: scripted mouse for the menu's checks.
static void scripted_mouse(void) {
    static int fr;
    const char *q = getenv("BEAMLITE_MOUSE");
    fr++;
    while (q && *q) {
        int at, x, y, b;
        if (sscanf(q, "%d:%d:%d:%d", &at, &x, &y, &b) == 4 && at == fr) {
            PlayAutomationEvent((AutomationEvent){0, 7, {x, y}});
            if (b) PlayAutomationEvent((AutomationEvent){0, b == 1 ? 6 : 5, {0}});
        }
        q = strchr(q, ',');
        if (q) q++;
    }
}

void customize_frame(Game *g) {
    init_all();
    scripted_mouse();
    Car *pc = &g->world.cars[0];
    // Open and close.
    if (IsKeyPressed(KEY_F3)) {
        if (customOpen) customOpen = 0;
        else {
            int s = current_subject();
            if (s == -1) hud_toast("GET IN A VEHICLE TO CUSTOMIZE IT");
            else {
                sub = s == -2 ? pc->type : s; customOpen = 1; status[0] = 0;
                if (getenv("BEAMLITE_CUSTOM_TAB")) tab = atoi(getenv("BEAMLITE_CUSTOM_TAB")) % NTAB;   // scripted runs
                if (getenv("BEAMLITE_CUSTOM_SAVE")) snprintf(saveName, sizeof saveName, "%s", getenv("BEAMLITE_CUSTOM_SAVE"));
                if (getenv("BEAMLITE_CUSTOM_LOAD") && cfg_load(sub, getenv("BEAMLITE_CUSTOM_LOAD"))) actApply = 1;
            }
        }
    }
    if (customOpen) {
        int s = current_subject();
        if (s == -1 || (s == -2 ? pc->type : s) != sub) customOpen = 0;      // got out, or changed vehicle
    }
    if (customOpen && liveUpd && memcmp(&live[sub], &applied[sub], sizeof(Setup))) actApply = 1;
    if (actApply && sub >= 0) {
        applied[sub] = live[sub];
        if (sub < VEH_COUNT) defDirty[sub] = 1;
        actApply = 0;
    }
    // The player's car follows its setup.
    int t = pc->type;
    if (t >= 0 && t < VEH_COUNT && pc->active) {
        if (defDirty[t] || pc->def != &CUST[t]) {
            make_def(t, &applied[t], &CUST[t]);
            defDirty[t] = 0;
            const VehicleDef *was = pc->def == &CUST[t] ? &built[t] : pc->def;
            if (build_differs(&CUST[t], was) && !pc->exploded) needRebuild = 1;
            else if (pc->def != &CUST[t]) { built[t] = *pc->def; pc->def = &CUST[t]; }
        }
        if (applied[t].colSet) pc->color = applied[t].col[0];
        if ((needRebuild || actRepair) && !IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !player.flying) {
            int was = pc->exploded;
            if (actRepair || !was) rebuild_car(g, actRefuel);
            if (actRepair) hud_toast("REPAIRED");
        }
    }
    if (actRefuel) {
        if (player.flying && g->ap) g->ap->fuel = 1.0f; else pc->fuel = 1.0f;
        hud_toast("REFUELLED");
    }
    if (actBeam) g->beamView = !g->beamView;
    actRepair = actRefuel = actBeam = 0;
    if (g->air) apply_air(g->air, &applied[SUB_AIR], 0);
    if (g->hel) apply_air(g->hel, &applied[SUB_HELI], 1);
}

// ---- saved setups: configs/<vehicle>_<name>.cfg next to the game

static const char *cfg_dir(void) { static char d[512]; snprintf(d, sizeof d, "%sconfigs", GetApplicationDirectory()); return d; }
static void cfg_path(char *out, int n, int s, const char *name) { snprintf(out, n, "%s/%s_%s.cfg", cfg_dir(), SUB_KEY[s], name); }
static int cfg_save(int s, const char *name) {
    mkdir(cfg_dir(), 0755);
    char p[600]; cfg_path(p, sizeof p, s, name);
    FILE *f = fopen(p, "w");
    if (!f) return 0;
    const Setup *u = &live[s];
    fprintf(f, "beamlite-setup 1 %s\n", SUB_KEY[s]);
    for (int i = 0; i < NTUNE; i++) if (tune_shown(s, i)) fprintf(f, "tune %d %g\n", i, u->tune[i]);
    for (int i = 0; i < NPART; i++) if (part_shown(s, i)) fprintf(f, "part %d %d %d\n", i, u->part[i], u->hide[i]);
    fprintf(f, "paint %d %g %g %g %g %g %g\n", u->colSet, u->col[0].x, u->col[0].y, u->col[0].z, u->col[1].x, u->col[1].y, u->col[1].z);
    fclose(f);
    return 1;
}
static int cfg_load(int s, const char *name) {
    char p[600]; cfg_path(p, sizeof p, s, name);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    Setup u; stock(s, &u);
    char line[256];
    while (fgets(line, sizeof line, f)) {
        int i, a, b; float v;
        if (sscanf(line, "tune %d %f", &i, &v) == 2 && i >= 0 && i < NTUNE) u.tune[i] = clampf(v, TUNE[i].lo, TUNE[i].hi);
        else if (sscanf(line, "part %d %d %d", &i, &a, &b) == 3 && i >= 0 && i < NPART) { u.part[i] = (unsigned char)(a >= 0 && a < PART[i].nopt ? a : 0); u.hide[i] = (unsigned char)(b != 0); }
        else if (!strncmp(line, "paint ", 6)) sscanf(line + 6, "%d %f %f %f %f %f %f", &u.colSet, &u.col[0].x, &u.col[0].y, &u.col[0].z, &u.col[1].x, &u.col[1].y, &u.col[1].z);
    }
    fclose(f);
    live[s] = u;
    return 1;
}
#define MAX_CFG 40
static char cfgNames[MAX_CFG][40]; static int ncfg, cfgListed = -1;
static void cfg_list(int s) {
    ncfg = 0; cfgListed = s;
    if (!DirectoryExists(cfg_dir())) return;
    FilePathList fl = LoadDirectoryFiles(cfg_dir());
    char pre[40]; snprintf(pre, sizeof pre, "%s_", SUB_KEY[s]);
    for (unsigned i = 0; i < fl.count && ncfg < MAX_CFG; i++) {
        const char *fn = GetFileName(fl.paths[i]);
        size_t L = strlen(fn), P = strlen(pre);
        if (strncmp(fn, pre, P) || L < P + 5 || strcmp(fn + L - 4, ".cfg")) continue;
        snprintf(cfgNames[ncfg], sizeof cfgNames[0], "%.*s", (int)(L - P - 4), fn + P);
        ncfg++;
    }
    UnloadDirectoryFiles(fl);
}

// ---- the panel

static const Color C_BG = {34, 36, 40, 252}, C_BAR = {26, 28, 31, 250}, C_CARD = {48, 51, 56, 255}, C_CARD_HI = {58, 62, 68, 255};
static const Color C_FIELD = {24, 26, 29, 255}, C_ORANGE = {240, 120, 40, 255}, C_HEAD = {236, 140, 96, 255}, C_TEXT = {232, 234, 238, 255};
static const Color C_DIM = {150, 154, 160, 255}, C_LINE = {150, 70, 30, 255}, C_TRACK = {120, 124, 130, 255};
static const char *TAB_NAME[NTAB] = {"Parts", "Tuning", "Color", "Save & Load", "Debug"};
static int dragId = -1, openDrop = -1, focus;        // focus: 0 none, 1 search, 2 save name
static float scroll[NTAB], contentH[NTAB];
static char search[32];
static unsigned closedGroups;                                          // Parts: collapsed groups (bit per group index)
static int colTarget;
static Rectangle panel;
static Vector2 mouse;
static int click, overPanel, mouseTaken;

int customize_wants_mouse(void) { return customOpen && (CheckCollisionPointRec(GetMousePosition(), panel) || dragId >= 0); }

static int hit(Rectangle r) { return CheckCollisionPointRec(mouse, r); }
static int pressed(Rectangle r) { if (click && !mouseTaken && hit(r)) { mouseTaken = 1; return 1; } return 0; }
static void rrect(Rectangle r, Color c) { DrawRectangleRounded(r, 0.18f, 6, c); }
static void chevron(float x, float y, float s, int down, Color c) {
    if (down) { DrawLineEx((Vector2){x - s, y - s * 0.5f}, (Vector2){x, y + s * 0.5f}, 2, c); DrawLineEx((Vector2){x, y + s * 0.5f}, (Vector2){x + s, y - s * 0.5f}, 2, c); }
    else { DrawLineEx((Vector2){x - s * 0.5f, y - s}, (Vector2){x + s * 0.5f, y}, 2, c); DrawLineEx((Vector2){x + s * 0.5f, y}, (Vector2){x - s * 0.5f, y + s}, 2, c); }
}
static void reset_icon(float cx, float cy, Color c) {           // a curved arrow back
    DrawRing((Vector2){cx, cy}, 5.0f, 7.0f, -200, 70, 12, c);
    DrawTriangle((Vector2){cx - 9, cy - 2}, (Vector2){cx - 2, cy - 2}, (Vector2){cx - 5.5f, cy + 3}, c);
}
static void eye_icon(float cx, float cy, int open, Color c) {
    DrawEllipseLines((int)cx, (int)cy, 8, 5, c);
    DrawCircle((int)cx, (int)cy, 2.6f, c);
    if (!open) DrawLineEx((Vector2){cx - 8, cy + 6}, (Vector2){cx + 8, cy - 6}, 2, c);
}
static void section(float x, float *y, float w, const char *s) {
    txt(s, x + 2, *y, 21, C_HEAD);
    float tw = txtw(s, 21);
    DrawLineEx((Vector2){x + tw + 12, *y + 12}, (Vector2){x + w, *y + 12}, 1, C_LINE);
    *y += 32;
}
static float fmt_step(float v, float step) { return roundf(v / step) * step; }

// One slider row: label, track and thumb, a value box with its unit, step arrows, and a reset arrow.
static int slider_row(int id, float x, float y, float w, const char *label, const char *unit, float *v, float lo, float hi, float step, float def) {
    Rectangle card = {x, y, w, 60};
    int changed = 0;
    rrect(card, hit(card) ? C_CARD_HI : C_CARD);
    txt(label, x + 12, y + 7, 16, C_TEXT);
    float tx0 = x + 14, tx1 = x + w - 168, ty = y + 42;
    DrawLineEx((Vector2){tx0, ty}, (Vector2){tx1, ty}, 1.5f, C_TRACK);
    float f = (*v - lo) / (hi - lo), thx = tx0 + f * (tx1 - tx0);
    if (def > lo && def < hi) DrawLineEx((Vector2){tx0 + (def - lo) / (hi - lo) * (tx1 - tx0), ty - 4}, (Vector2){tx0 + (def - lo) / (hi - lo) * (tx1 - tx0), ty + 4}, 1, C_DIM);
    Rectangle grab = {tx0 - 8, ty - 12, tx1 - tx0 + 16, 24};
    if (pressed(grab)) dragId = id;
    if (dragId == id) {
        float nv = fmt_step(lo + clampf((mouse.x - tx0) / (tx1 - tx0), 0, 1) * (hi - lo), step);
        if (nv != *v) { *v = nv; changed = 1; }
        f = (*v - lo) / (hi - lo); thx = tx0 + f * (tx1 - tx0);
    }
    DrawRectangleRounded((Rectangle){thx - 4, ty - 9, 8, 18}, 0.4f, 4, dragId == id ? C_ORANGE : RAYWHITE);
    // Value box with its unit and the step arrows.
    Rectangle box = {x + w - 146, y + 28, 64, 26};
    DrawRectangleRec(box, C_FIELD);
    DrawLineEx((Vector2){box.x, box.y + box.height}, (Vector2){box.x + box.width, box.y + box.height}, 1, C_DIM);
    const char *vs = step < 1 ? TextFormat("%.1f", *v) : TextFormat("%.0f", *v);
    txt(vs, box.x + 6, box.y + 4, 16, C_TEXT);
    txt(unit, box.x + box.width + 4, box.y + 5, 14, C_DIM);
    Rectangle up = {x + w - 52, y + 28, 14, 12}, dn = {x + w - 52, y + 42, 14, 12};
    DrawRectangleRec(up, C_FIELD); DrawRectangleRec(dn, C_FIELD);
    DrawTriangle((Vector2){up.x + 7, up.y + 3}, (Vector2){up.x + 3, up.y + 9}, (Vector2){up.x + 11, up.y + 9}, C_DIM);
    DrawTriangle((Vector2){dn.x + 3, dn.y + 3}, (Vector2){dn.x + 7, dn.y + 9}, (Vector2){dn.x + 11, dn.y + 3}, C_DIM);
    if (pressed(up)) { *v = clampf(fmt_step(*v + step, step), lo, hi); changed = 1; }
    if (pressed(dn)) { *v = clampf(fmt_step(*v - step, step), lo, hi); changed = 1; }
    Rectangle rs = {x + w - 30, y + 28, 24, 26};
    int isDef = fabsf(*v - def) < step * 0.5f;
    reset_icon(rs.x + 12, rs.y + 13, isDef ? C_DIM : RAYWHITE);
    if (pressed(rs)) { *v = def; changed = 1; }
    return changed;
}

static void tab_tuning(float x, float *y, float w) {
    Setup *u = &live[sub];
    const char *cat = NULL;
    for (int i = 0; i < NTUNE; i++) {
        if (!tune_shown(sub, i)) continue;
        if (!cat || strcmp(cat, TUNE[i].cat)) { if (cat) *y += 6; cat = TUNE[i].cat; section(x, y, w, cat); }
        const char *name = TUNE[i].name;
        if (i == T_TANK && vehicle_def(sub)->electric) name = "Battery Size";
        slider_row(100 + i, x, *y, w, name, TUNE[i].unit, &u->tune[i], TUNE[i].lo, TUNE[i].hi, TUNE[i].step, tune_default(sub, i));
        *y += 66;
    }
}

// Parts: a tree of groups, each part's chosen option in a dropdown, an eye to hide what can be hidden.
static Rectangle dropRect; static int dropFor = -1;
static int matches(int i) {
    if (!search[0]) return 1;
    const char *hay[5] = {PART[i].name, PART[i].group, PART[i].opt[live[sub].part[i]], NULL, NULL};
    for (int k = 0; k < 3; k++) {
        const char *h = hay[k];
        for (size_t a = 0; h[a]; a++) {
            size_t b = 0;
            while (search[b] && h[a + b] && tolower((unsigned char)h[a + b]) == tolower((unsigned char)search[b])) b++;
            if (!search[b]) return 1;
        }
    }
    return 0;
}
static void tab_parts(float x, float *y, float w) {
    Setup *u = &live[sub];
    const char *grp = NULL; int gi = -1;
    for (int i = 0; i < NPART; i++) {
        if (!part_shown(sub, i) || !matches(i)) continue;
        if (!grp || strcmp(grp, PART[i].group)) {
            grp = PART[i].group; gi++;
            Rectangle row = {x, *y, w, 30};
            int closed = (closedGroups >> gi) & 1 && !search[0];
            if (hit(row)) DrawRectangleRec(row, C_CARD_HI);
            chevron(x + 12, *y + 15, 5, !closed, C_TEXT);
            txt(grp, x + 26, *y + 6, 18, C_TEXT);
            if (pressed(row)) closedGroups ^= 1u << gi;
            *y += 32;
            if (closed) { while (i + 1 < NPART && !strcmp(PART[i + 1].group, grp)) i++; continue; }
        }
        Rectangle row = {x + 14, *y, w - 14, 30};
        if (hit(row)) DrawRectangleRec(row, (Color){44, 47, 52, 255});
        DrawLineEx((Vector2){x + 6, *y}, (Vector2){x + 6, *y + 30}, 2, (Color){70, 74, 80, 255});
        txt(PART[i].name, x + 24, *y + 6, 16, C_TEXT);
        float lx0 = x + 30 + txtw(PART[i].name, 16), lx1 = x + w - 220;
        for (float d = lx0; d < lx1; d += 5) DrawPixelV((Vector2){d, *y + 21}, C_DIM);
        Rectangle dd = {x + w - 212, *y + 2, 176, 26};
        DrawRectangleRec(dd, hit(dd) || openDrop == i ? (Color){62, 66, 72, 255} : (Color){50, 53, 58, 255});
        chevron(dd.x + 10, dd.y + 13, 4, openDrop == i, C_TEXT);
        const char *o = PART[i].opt[u->part[i]];
        char clip[40]; snprintf(clip, sizeof clip, "%s", o);
        while (txtw(clip, 15) > dd.width - 28 && strlen(clip) > 4) { size_t L = strlen(clip); clip[L - 4] = '.'; clip[L - 3] = '.'; clip[L - 2] = '.'; clip[L - 1] = 0; }
        txt(clip, dd.x + 20, dd.y + 5, 15, C_TEXT);
        if (pressed(dd)) { openDrop = openDrop == i ? -1 : i; }
        if (openDrop == i) { dropRect = dd; dropFor = i; }
        Rectangle ey = {x + w - 32, *y + 2, 30, 26};
        DrawRectangleRec(ey, (Color){50, 53, 58, 255});
        eye_icon(ey.x + 15, ey.y + 13, !u->hide[i], PART[i].eye ? (u->hide[i] ? C_DIM : C_TEXT) : (Color){90, 94, 100, 255});
        if (PART[i].eye && pressed(ey)) u->hide[i] = !u->hide[i];
        *y += 32;
    }
    if (gi < 0) { txt("Nothing matches the search.", x + 12, *y + 6, 16, C_DIM); *y += 32; }
}
// The open dropdown's list, over everything else.
static void dropdown_overlay(void) {
    if (openDrop < 0 || dropFor != openDrop) return;
    const PartDef *P = &PART[openDrop];
    Rectangle r = {dropRect.x, dropRect.y + dropRect.height, dropRect.width, P->nopt * 26.0f + 4};
    if (r.y + r.height > panel.y + panel.height - 60) r.y = dropRect.y - r.height;
    DrawRectangleRec(r, (Color){30, 32, 36, 250});
    DrawRectangleLinesEx(r, 1, C_ORANGE);
    for (int k = 0; k < P->nopt; k++) {
        Rectangle o = {r.x + 2, r.y + 2 + k * 26.0f, r.width - 4, 26};
        int sel = live[sub].part[openDrop] == k;
        if (hit(o) || sel) DrawRectangleRec(o, sel ? (Color){90, 52, 30, 255} : C_CARD_HI);
        txt(P->opt[k], o.x + 10, o.y + 5, 15, C_TEXT);
        if (pressed(o)) { live[sub].part[openDrop] = (unsigned char)k; openDrop = -1; return; }
    }
    if (click && !mouseTaken && !hit(r)) { openDrop = -1; mouseTaken = 1; }
}

static const V3 SWATCH[16] = {
    {0.94f, 0.945f, 0.957f}, {0.71f, 0.72f, 0.74f}, {0.40f, 0.42f, 0.45f}, {0.10f, 0.10f, 0.11f},
    {0.78f, 0.12f, 0.16f}, {0.92f, 0.40f, 0.10f}, {0.95f, 0.75f, 0.10f}, {0.55f, 0.75f, 0.20f},
    {0.10f, 0.45f, 0.25f}, {0.05f, 0.55f, 0.60f}, {0.20f, 0.45f, 0.85f}, {0.08f, 0.18f, 0.45f},
    {0.45f, 0.20f, 0.60f}, {0.85f, 0.35f, 0.55f}, {0.45f, 0.28f, 0.16f}, {0.80f, 0.70f, 0.52f}};
static Color to_col(V3 c) { return (Color){(unsigned char)(clampf(c.x, 0, 1) * 255), (unsigned char)(clampf(c.y, 0, 1) * 255), (unsigned char)(clampf(c.z, 0, 1) * 255), 255}; }
static int button(Rectangle r, const char *s, int primary) {
    int h = hit(r);
    rrect(r, primary ? (h ? (Color){255, 140, 60, 255} : C_ORANGE) : (h ? C_CARD_HI : C_CARD));
    txt(s, r.x + r.width * 0.5f - txtw(s, 16) * 0.5f, r.y + r.height * 0.5f - 9, 16, primary ? (Color){20, 20, 22, 255} : C_TEXT);
    return pressed(r);
}
static V3 stock_col(int s, int k) { Setup u; stock(s, &u); return u.col[k]; }
static void tab_color(float x, float *y, float w) {
    Setup *u = &live[sub];
    int two = sub >= VEH_COUNT;
    if (!two) colTarget = 0;
    section(x, y, w, two ? "Paint" : "Body Paint");
    if (two) {
        const char *nm[2] = {"Body", sub == SUB_HELI ? "Trim" : "Accent (tail, cheatline)"};
        for (int k = 0; k < 2; k++) {
            Rectangle b = {x + k * (w * 0.5f + 3), *y, w * 0.5f - 3, 32};
            rrect(b, colTarget == k ? (Color){90, 52, 30, 255} : C_CARD);
            if (colTarget == k) DrawRectangle((int)b.x + 8, (int)(b.y + b.height - 3), (int)b.width - 16, 3, C_ORANGE);
            txt(nm[k], b.x + 12, b.y + 7, 16, C_TEXT);
            DrawRectangle((int)(b.x + b.width - 30), (int)b.y + 7, 18, 18, to_col(u->col[k]));
            if (pressed(b)) colTarget = k;
        }
        *y += 42;
        if (sub == SUB_AIR && !u->part[P_SCHEME] && colTarget == 1) { txt("The accent shows with the Cheatline or Coloured Tail scheme (Parts).", x + 2, *y, 13, C_DIM); *y += 20; }
    }
    V3 *c = &u->col[colTarget];
    Rectangle prev = {x, *y, w, 70};
    rrect(prev, to_col(*c));
    DrawRectangleRoundedLines(prev, 0.18f, 6, (Color){0, 0, 0, 120});
    txt(u->colSet ? "Custom paint" : "Stock paint", x + 12, *y + 46, 15, (c->x + c->y + c->z) > 1.6f ? (Color){20, 20, 22, 255} : RAYWHITE);
    *y += 80;
    float sw = (w - 7 * 8) / 8.0f;
    for (int k = 0; k < 16; k++) {
        Rectangle s = {x + (k % 8) * (sw + 8), *y + (k / 8) * (sw * 0.7f + 8), sw, sw * 0.7f};
        DrawRectangleRounded(s, 0.2f, 4, to_col(SWATCH[k]));
        if (hit(s)) DrawRectangleRoundedLines(s, 0.2f, 4, RAYWHITE);
        if (pressed(s)) { *c = SWATCH[k]; u->colSet = 1; }
    }
    *y += 2 * (sw * 0.7f + 8) + 8;
    section(x, y, w, "Mix");
    float rgb[3] = {roundf(c->x * 255), roundf(c->y * 255), roundf(c->z * 255)};
    const char *nm[3] = {"Red", "Green", "Blue"};
    for (int k = 0; k < 3; k++) {
        V3 sc = stock_col(sub, colTarget);
        float def = roundf((k == 0 ? sc.x : k == 1 ? sc.y : sc.z) * 255);
        if (slider_row(200 + k, x, *y, w, nm[k], "", &rgb[k], 0, 255, 1, def)) u->colSet = 1;
        *y += 66;
    }
    *c = v3(rgb[0] / 255.0f, rgb[1] / 255.0f, rgb[2] / 255.0f);
    if (button((Rectangle){x, *y + 4, w, 34}, "Back to stock paint", 0)) { Setup s; stock(sub, &s); u->col[0] = s.col[0]; u->col[1] = s.col[1]; u->colSet = 0; }
    *y += 44;
}

// A one-line text field: click to type into it.
static void text_field(Rectangle r, char *buf, int cap, int id, const char *hint) {
    DrawRectangleRec(r, C_FIELD);
    DrawLineEx((Vector2){r.x, r.y + r.height}, (Vector2){r.x + r.width, r.y + r.height}, 1, focus == id ? C_ORANGE : C_DIM);
    if (pressed(r)) focus = id;
    if (focus == id) {
        int ch;
        while ((ch = GetCharPressed()) > 0) {
            size_t L = strlen(buf);
            if (ch >= 32 && ch < 127 && (int)L < cap - 1 && (id != 2 || isalnum(ch) || ch == ' ' || ch == '-')) { buf[L] = (char)ch; buf[L + 1] = 0; }
        }
        if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && buf[0]) buf[strlen(buf) - 1] = 0;
    }
    if (buf[0]) txt(buf, r.x + 8, r.y + r.height * 0.5f - 9, 16, C_TEXT);
    else txt(hint, r.x + 8, r.y + r.height * 0.5f - 9, 16, C_DIM);
    if (focus == id && fmodf((float)GetTime(), 1.0f) < 0.5f) {
        float cx = r.x + 9 + (buf[0] ? txtw(buf, 16) : 0);
        DrawLineEx((Vector2){cx, r.y + 6}, (Vector2){cx, r.y + r.height - 6}, 1.5f, C_TEXT);
    }
}

static void file_name(char *out, int n, const char *in) {         // spaces to underscores, nothing else odd
    int j = 0;
    for (int i = 0; in[i] && j < n - 1; i++) out[j++] = in[i] == ' ' ? '_' : in[i];
    out[j] = 0;
}
static void tab_save(float x, float *y, float w) {
    if (cfgListed != sub) cfg_list(sub);
    section(x, y, w, "Save");
    text_field((Rectangle){x, *y, w - 96, 34}, saveName, 25, 2, "name this setup");
    if (button((Rectangle){x + w - 88, *y, 88, 34}, "Save", 1)) {
        char fn[32]; file_name(fn, sizeof fn, saveName);
        if (!fn[0]) snprintf(status, sizeof status, "Type a name first.");
        else if (cfg_save(sub, fn)) { snprintf(status, sizeof status, "Saved \"%s\".", saveName); cfg_list(sub); focus = 0; }
        else snprintf(status, sizeof status, "Could not write to %s.", cfg_dir());
    }
    *y += 44;
    if (status[0]) { txt(status, x + 2, *y, 15, C_DIM); *y += 24; }
    section(x, y, w, "Load");
    if (!ncfg) { txt("No saved setups for this vehicle yet.", x + 2, *y, 15, C_DIM); *y += 26; }
    for (int i = 0; i < ncfg; i++) {
        Rectangle row = {x, *y, w, 40};
        rrect(row, hit(row) ? C_CARD_HI : C_CARD);
        char shown[40]; snprintf(shown, sizeof shown, "%s", cfgNames[i]);
        for (char *q = shown; *q; q++) if (*q == '_') *q = ' ';
        txt(shown, x + 12, *y + 11, 16, C_TEXT);
        if (button((Rectangle){x + w - 128, *y + 6, 76, 28}, "Load", 0)) {
            if (cfg_load(sub, cfgNames[i])) snprintf(status, sizeof status, "Loaded \"%s\"%s.", shown, liveUpd ? "" : ": press Apply");
            snprintf(saveName, sizeof saveName, "%s", shown);
        }
        Rectangle del = {x + w - 42, *y + 6, 32, 28};
        rrect(del, hit(del) ? (Color){190, 50, 40, 255} : C_CARD_HI);
        DrawLineEx((Vector2){del.x + 10, del.y + 8}, (Vector2){del.x + 22, del.y + 20}, 2, RAYWHITE);
        DrawLineEx((Vector2){del.x + 22, del.y + 8}, (Vector2){del.x + 10, del.y + 20}, 2, RAYWHITE);
        if (pressed(del)) {
            char p[600]; cfg_path(p, sizeof p, sub, cfgNames[i]);
            remove(p);
            snprintf(status, sizeof status, "Deleted \"%s\".", shown);
            cfg_list(sub);
            break;
        }
        *y += 46;
    }
    *y += 6;
    txt(TextFormat("Setups are kept in %s", cfg_dir()), x + 2, *y, 12, C_DIM);
    *y += 20;
}

static void tab_debug(float x, float *y, float w) {
    section(x, y, w, "Vehicle");
    if (sub < VEH_COUNT) {
        if (button((Rectangle){x, *y, w, 36}, "Repair and reset in place", 0)) actRepair = 1;
        *y += 44;
    }
    if (button((Rectangle){x, *y, w, 36}, sub < VEH_COUNT && vehicle_def(sub)->electric ? "Charge the battery" : "Fill the tanks", 0)) actRefuel = 1;
    *y += 44;
    if (button((Rectangle){x, *y, w, 36}, "Beam view on / off", 0)) actBeam = 1;
    *y += 44;
    section(x, y, w, "Setup");
    if (button((Rectangle){x, *y, w, 36}, "Reset everything to stock", 0)) stock(sub, &live[sub]);
    *y += 44;
}

void customize_draw(void) {
    if (!customOpen || sub < 0) { overPanel = 0; dragId = -1; return; }
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    (void)sw;
    panel = (Rectangle){16, 158, 470, sh - 158 - 16};
    mouse = GetMousePosition();
    click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    mouseTaken = 0;
    overPanel = hit(panel);
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragId = -1;
    if (IsKeyPressed(KEY_ESCAPE)) { if (focus) focus = 0; else if (openDrop >= 0) openDrop = -1; else { customOpen = 0; return; } }
    if (click && focus && !hit(panel)) focus = 0;

    DrawRectangleRec(panel, C_BG);
    // Top bar: Back and the tabs.
    float x = panel.x, y = panel.y, w = panel.width;
    DrawRectangle((int)x, (int)y, (int)w, 44, C_BAR);
    Rectangle back = {x + 8, y + 8, 74, 28};
    DrawRectangleRoundedLines(back, 0.2f, 4, hit(back) ? RAYWHITE : C_DIM);
    DrawLineEx((Vector2){back.x + 16, back.y + 9}, (Vector2){back.x + 11, back.y + 14}, 2, C_TEXT);    // "<"
    DrawLineEx((Vector2){back.x + 11, back.y + 14}, (Vector2){back.x + 16, back.y + 19}, 2, C_TEXT);
    txt("Back", back.x + 26, back.y + 5, 16, C_TEXT);
    if (pressed(back)) { customOpen = 0; return; }
    float tx = x + 94;
    for (int t = 0; t < NTAB; t++) {
        float tw = txtw(TAB_NAME[t], 16) + 18;
        Rectangle r = {tx, y + 6, tw, 32};
        if (hit(r) && t != tab) DrawRectangleRec(r, (Color){44, 47, 52, 255});
        txt(TAB_NAME[t], tx + 9, y + 13, 16, t == tab ? RAYWHITE : C_DIM);
        if (t == tab) DrawRectangle((int)tx + 6, (int)y + 38, (int)tw - 12, 3, C_ORANGE);
        if (pressed(r)) { tab = t; openDrop = -1; focus = 0; }
        tx += tw;
    }
    DrawLineEx((Vector2){x, y + 44}, (Vector2){x + w, y + 44}, 1, C_LINE);
    const char *vname = sub == SUB_AIR ? "AIRLINER" : sub == SUB_HELI ? "HELICOPTER" : vehicle_def(sub)->name;
    txt(vname, x + 14, y + 52, 13, C_DIM);
    float top = y + 72;
    // Parts: the search box sits above the list.
    if (tab == TAB_PARTS) {
        Rectangle sr = {x + 10, top, w - 20, 32};
        DrawCircleLines((int)sr.x + 16, (int)sr.y + 14, 6, C_TEXT);
        DrawLineEx((Vector2){sr.x + 20, sr.y + 18}, (Vector2){sr.x + 25, sr.y + 23}, 2, C_TEXT);
        text_field((Rectangle){sr.x + 32, sr.y, sr.width - 64, sr.height}, search, 30, 1, "Search");
        Rectangle clr = {sr.x + sr.width - 26, sr.y + 4, 24, 24};
        DrawLineEx((Vector2){clr.x + 7, clr.y + 7}, (Vector2){clr.x + 17, clr.y + 17}, 2, C_DIM);
        DrawLineEx((Vector2){clr.x + 17, clr.y + 7}, (Vector2){clr.x + 7, clr.y + 17}, 2, C_DIM);
        if (pressed(clr)) { search[0] = 0; focus = 0; }
        top += 42;
    }
    // The scrolling body.
    float bodyH = panel.y + panel.height - 58 - top;
    Rectangle body = {x, top, w, bodyH};
    if (hit(body) && openDrop < 0) scroll[tab] -= GetMouseWheelMove() * 60.0f;
    scroll[tab] = clampf(scroll[tab], 0, fmaxf(0, contentH[tab] - bodyH + 12));
    // Clicks on the open dropdown list come before the rows under it.
    int dropWas = openDrop;
    if (openDrop >= 0 && tab == TAB_PARTS && dropFor == openDrop) {
        const PartDef *P = &PART[openDrop];
        Rectangle r = {dropRect.x, dropRect.y + dropRect.height, dropRect.width, P->nopt * 26.0f + 4};
        if (r.y + r.height > panel.y + panel.height - 60) r.y = dropRect.y - r.height;
        if (click && hit(r)) mouseTaken = 2;            // the overlay handles it after the rows are drawn
    }
    int taken = mouseTaken;
    if (!hit(body)) mouseTaken = mouseTaken ? mouseTaken : 3;   // keep clicks outside the body from reaching rows scrolled out of view
    BeginScissorMode((int)body.x, (int)body.y, (int)body.width, (int)body.height);
    float cy = top + 8 - scroll[tab], cx = x + 12, cw = w - 30;
    float y0 = cy;
    if (tab == TAB_TUNING) tab_tuning(cx, &cy, cw);
    else if (tab == TAB_PARTS) tab_parts(cx, &cy, cw);
    else if (tab == TAB_COLOR) tab_color(cx, &cy, cw);
    else if (tab == TAB_SAVE) tab_save(cx, &cy, cw);
    else tab_debug(cx, &cy, cw);
    EndScissorMode();
    contentH[tab] = cy - y0;
    if (mouseTaken == 3) mouseTaken = taken;
    // Scrollbar.
    if (contentH[tab] > bodyH) {
        float f = bodyH / contentH[tab], off = scroll[tab] / contentH[tab];
        DrawRectangle((int)(x + w - 8), (int)(top + off * bodyH), 4, (int)(f * bodyH), C_ORANGE);
    }
    if (tab == TAB_PARTS && dropWas >= 0 && openDrop == dropWas) { if (mouseTaken == 2) mouseTaken = 0; dropdown_overlay(); }
    // Bottom bar: live updates, revert, apply.
    float by = panel.y + panel.height - 52;
    DrawRectangle((int)x, (int)by, (int)w, 52, C_BAR);
    DrawLineEx((Vector2){x, by}, (Vector2){x + w, by}, 2, C_ORANGE);
    Rectangle tg = {x + 14, by + 16, 34, 18};
    DrawRectangleRounded(tg, 1.0f, 8, liveUpd ? (Color){90, 52, 30, 255} : (Color){70, 72, 78, 255});
    DrawCircle((int)(liveUpd ? tg.x + 25 : tg.x + 9), (int)(tg.y + 9), 7, liveUpd ? C_ORANGE : RAYWHITE);
    txt("Live updates", tg.x + 44, by + 16, 16, C_TEXT);
    if (pressed((Rectangle){tg.x, tg.y - 4, 150, 26})) liveUpd = !liveUpd;
    int pending = memcmp(&live[sub], &applied[sub], sizeof(Setup)) != 0;
    Rectangle rv = {x + w - 162, by + 10, 36, 32};
    DrawRectangleRoundedLines(rv, 0.2f, 4, pending ? RAYWHITE : C_DIM);
    reset_icon(rv.x + 18, rv.y + 16, pending ? RAYWHITE : C_DIM);
    if (pressed(rv) && pending) live[sub] = applied[sub];
    Rectangle ap = {x + w - 114, by + 10, 100, 32};
    rrect(ap, pending ? (hit(ap) ? (Color){255, 140, 60, 255} : C_ORANGE) : (Color){110, 62, 34, 255});
    txt("Apply", ap.x + 50 - txtw("Apply", 17) * 0.5f, ap.y + 6, 17, pending ? (Color){20, 20, 22, 255} : (Color){170, 130, 110, 255});
    if (pressed(ap) && pending) actApply = 1;
}
