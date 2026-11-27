// On-screen instruments, prompts and messages.
#include "ui/hud.h"
#include "core/clock.h"
#include "gfx/env.h"
#include "gfx/mesh.h"
#include "game/state.h"
#include "game/sound.h"
#include "game/police.h"

static Font hudFont;
const Color HUD_ORANGE = {255, 140, 32, 255}, HUD_BG = {10, 12, 16, 200}, HUD_DIM = {160, 166, 176, 255}, HUD_LINE = {255, 255, 255, 28};

void hud_load_font(void) {
    const char *cand[] = {"/System/Library/Fonts/Supplemental/DIN Alternate Bold.ttf", "/System/Library/Fonts/Supplemental/DIN Condensed Bold.ttf",
                          "/System/Library/Fonts/Supplemental/Arial Bold.ttf"};
    hudFont = GetFontDefault();
    for (int i = 0; i < 3; i++)
        if (FileExists(cand[i])) {
            hudFont = LoadFontEx(cand[i], 96, NULL, 0);
            GenTextureMipmaps(&hudFont.texture);
            SetTextureFilter(hudFont.texture, TEXTURE_FILTER_TRILINEAR);
            break;
        }
}
void txt(const char *s, float x, float y, float size, Color c) { DrawTextEx(hudFont, s, (Vector2){x, y}, size, size * 0.06f, c); }
float txtw(const char *s, float size) { return MeasureTextEx(hudFont, s, size, size * 0.06f).x; }
void slash(float x, float y, float w, float h, Color c) {       // slanted accent bar
    Vector2 A = {x + h * 0.4f, y}, B = {x + h * 0.4f + w, y}, C = {x + w, y + h}, D = {x, y + h};
    DrawTriangle(A, D, C, c); DrawTriangle(A, C, B, c);
}
void hud_panel(float x, float y, float w, float h) {
    DrawRectangle((int)x, (int)y, (int)w, (int)h, HUD_BG);
    DrawRectangleLines((int)x, (int)y, (int)w, (int)h, HUD_LINE);
}
// Where the player is, in a few words.
static const char *zone_name(V3 wp) {
    int r = region_at(wp.x, wp.z);
    if (r < 0) return fabsf(wp.z) < 9 ? "HIGHWAY" : lsea(wp.x, wp.z) > -20 ? "THE COAST" : "COUNTRYSIDE";
    const Region *R = region_get(r);
    int map = R->map, t = road_at(wp.x, wp.z);
    V3 p = v3(wp.x - R->ox, wp.y, wp.z - R->oz);
    if (p.x > 28 && p.x < 80 && p.z < -12 && p.z > -42) return "WAREHOUSE DISTRICT";
    if (map == MAP_AIRPORT && p.z > 8) {
        if (p.x > AP_RWY_X0 && p.x < AP_RWY_X1 && p.z > AP_RWY_Z0 && p.z < AP_RWY_Z1) return p.x > 330 ? "CAUSEWAY" : "RUNWAY 09/27";
        if (t == 4 && p.z > AP_TWY_Z0 - 1) return "TAXIWAY";
        if (fabsf(p.x - AP_HELI_X) < AP_HELI_HALF && fabsf(p.z - AP_HELI_Z) < AP_HELI_HALF) return "HELIPAD";
        if (p.x > AP_HANGARS[0][0] - 2 && p.x < 300 && p.z > 40 && p.z < AP_APRON_Z1) return "HANGARS";
        if (p.z > AP_RWY_Z1 && p.z < AP_NROW_Z1 + 8 && p.x > AP_NAPRON_X0 && p.x < AP_NAPRON_X1) return "NORTH APRON";
        if (t == 5) return "APRON";
        if (t == 4) return "CAR PARK";
        if (p.z > 34 && p.z < 82 && p.x > -70 && p.x < 134) return "TERMINAL";
        if (p.z < 280 && fabsf(p.x) < 268) return "AIRFIELD";
        return "THE BAY";
    }
    if (map == MAP_LGA) {
        if (p.z < -8) return "QUEENS";
        if (p.x > LG_R1_X0 && p.x < LG_R1_X1 && p.z > LG_R1_Z0 && p.z < LG_R1_Z1) return p.x > LG_R2_X0 && p.x < LG_R2_X1 ? "RUNWAY CROSSING" : "RUNWAY 13/31";
        if (p.x > LG_R2_X0 && p.x < LG_R2_X1 && p.z > LG_R2_Z0 && p.z < LG_R2_Z1) return p.z > 560 ? "RUNWAY 4/22 PIER" : "RUNWAY 4/22";
        if ((p.x - LG_MAT_X) * (p.x - LG_MAT_X) + (p.z - LG_MAT_Z) * (p.z - LG_MAT_Z) < 45 * 45) return "MARINE AIR TERMINAL";
        if (t == 4 && (p.z > LG_TWA_Z0 - 1 || p.x > LG_TWB_X0 - 1)) return "TAXIWAY";
        if (t == 4) return "CAR PARK";
        if (p.z > LG_FRONT_Z0 - 2 && p.z < LG_TERM_Z1 + 6 && p.x > -214 && p.x < LG_TB_X1 + 20) return "TERMINAL B";
        if (p.z > LG_FRONT_Z0 - 2 && p.z < LG_TERM_Z1 + 6 && p.x > LG_TC_X0 - 30 && p.x < 494) return "TERMINAL C";
        if (t == 5) return "APRON";
        return "AIRFIELD";
    }
    if (map == MAP_NEWYORK) {
        if (p.z > CITY_Z0 && p.z < CITY_Z1 + 6 && fabsf(p.x) < CITY_X + 6) {
            float dx = p.x - TS_X, dz = p.z - TS_Z;
            return (dx * dx + dz * dz < 40 * 40 || t == 3) ? "TIMES SQUARE" : "MIDTOWN";
        }
        return p.z > CITY_Z0 ? "MANHATTAN" : "OUTSKIRTS";
    }
    if (p.z > 12 && p.z < 140 && fabsf(p.x) < 116) return fabsf(p.x) < 9 ? "CROSS ROAD" : "TOWN";
    if (p.x * p.x + p.z * p.z > 100 * 100) return "HILLS";
    return "PROVING GROUND";
}
// The name of the place the player is in.
static const char *place_name(V3 p) { int r = region_at(p.x, p.z); return r < 0 ? "THE COUNTRY" : region_get(r)->name; }

char footPrompt[64];                     // "[F] GET IN ..." when something is close enough
void draw_foot_hud(const World *w, int help) {
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    const char *zn = zone_name(player.walker.p);
    hud_panel(16, 16, 74 + txtw(zn, 20), 40);
    slash(26, 26, 5, 20, HUD_ORANGE); slash(35, 26, 5, 20, HUD_ORANGE);
    txt(zn, 58, 26, 20, RAYWHITE);
    const char *tr = TextFormat("%s [M]   %s [L]   %s [O]     %d FPS", place_name(player.walker.p), ENV->name, WEATHER_NAME[weather], game_fps());
    txt(tr, sw - 22 - txtw(tr, 15), 22, 15, HUD_DIM);
    float px = 16, py = sh - 96, pw = 430, ph = 80;
    hud_panel(px, py, pw, ph);
    slash(px + 12, py + 16, 4, 26, HUD_ORANGE);
    txt(player.walker.down > 0 ? "KNOCKED DOWN" : player.walker.swim ? "SWIMMING" : "ON FOOT", px + 30, py + 14, 28, player.walker.down > 0 ? (Color){240, 60, 50, 255} : RAYWHITE);
    txt("W/S walk   A/D turn   SHIFT run   SPACE jump   F get in", px + 30, py + 52, 14, HUD_DIM);
    float kmh = sqrtf(player.walker.v.x * player.walker.v.x + player.walker.v.z * player.walker.v.z) * 3.6f;
    const char *spd = TextFormat("%.0f", kmh);
    hud_panel(sw - 176, sh - 96, 160, 80);
    txt(spd, sw - 176 + 104 - txtw(spd, 46), sh - 86, 46, RAYWHITE);
    txt("km/h", sw - 176 + 110, sh - 64, 16, HUD_DIM);
    if (footPrompt[0]) {
        float tw = txtw(footPrompt, 24), bw = tw + 36, x = sw * 0.5f - bw * 0.5f, y = sh * 0.70f;
        hud_panel(x, y, bw, 42);
        txt(footPrompt, x + 18, y + 9, 24, (Color){255, 214, 60, 255});
    }
    (void)w; (void)help;
}
void draw_hud(const Car *pc, const World *w, float vF, Controls ctl, int slowmo, int paused, int help) {
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    const char *zn = zone_name(pc->pos);
    hud_panel(16, 16, 74 + txtw(zn, 20), 40);
    slash(26, 26, 5, 20, HUD_ORANGE); slash(35, 26, 5, 20, HUD_ORANGE);
    txt(zn, 58, 26, 20, RAYWHITE);
    const char *tr = TextFormat("%s [M]   %s [L]   %s [O]     %d FPS", place_name(w->cars[0].pos), ENV->name, WEATHER_NAME[weather], game_fps());
    txt(tr, sw - 22 - txtw(tr, 15), 22, 15, HUD_DIM);

    float px = 16, py = sh - 142, pw = 470, ph = 126;
    txt(TextFormat("%s   [V] change", pc->def->name), px + 2, py - 22, 15, HUD_DIM);
    hud_panel(px, py, pw, ph);
    slash(px + 12, py + 16, 4, 26, HUD_ORANGE);
    txt("DAMAGE", px + 30, py + 14, 28, RAYWHITE);
    Color dc = pc->damage < 15 ? HUD_ORANGE : (pc->damage < 60 ? (Color){255, 110, 30, 255} : (Color){240, 60, 50, 255});
    txt(TextFormat("%.0f%%", pc->damage), px + 34 + txtw("DAMAGE", 28) + 10, py + 14, 28, dc);
    DrawRectangle((int)px + 30, (int)py + 56, 230, 8, (Color){50, 52, 58, 255});
    DrawRectangle((int)px + 30, (int)py + 56, (int)(230 * pc->damage / 100.0f), 8, dc);
    txt(TextFormat("TORN BEAMS  %d", pc->brokenBeams), px + 30, py + 72, 14, HUD_DIM);
    float eng = car_engine_health(pc);
    if (eng <= 0) txt("ENGINE DEAD", px + 30, py + 92, 14, (Color){240, 60, 50, 255});
    else txt(TextFormat("ENGINE  %.0f%%", 100 * eng), px + 30, py + 92, 14, eng < 0.999f ? dc : HUD_DIM);
    DrawLine((int)px + 290, (int)py + 14, (int)px + 290, (int)(py + ph - 14), HUD_LINE);
    static const char *TG[] = {"LATCHED", "OPEN", "HANGING", "GONE", "N/A"};
    const char *lab[4] = {"GLASS", "TAILGATE", "TREES", "BLDGS"};
    char v0[16], v2[16], v3s[16];
    snprintf(v0, sizeof v0, "%d/%d", pc->glassBrokenCount, pc->npanels);
    snprintf(v2, sizeof v2, "%d", w->treesDown);
    snprintf(v3s, sizeof v3s, "%d", w->bldDown);
    const char *val[4] = {v0, TG[pc->tailgate], v2, v3s};
    for (int i = 0; i < 4; i++) {
        txt(lab[i], px + 306, py + 14 + i * 26, 17, HUD_DIM);
        txt(val[i], px + 396, py + 14 + i * 26, 17, HUD_ORANGE);
    }

    float bw = 210, bx = sw - bw - 16, by = sh - 84;
    hud_panel(bx, by, bw, 68);
    slash(bx + 14, by + 14, 5, 40, HUD_ORANGE);
    char spd[16];
    snprintf(spd, sizeof spd, "%.0f", fabsf(vF) * 3.6f);
    txt(spd, bx + bw - 76 - txtw(spd, 48), by + 10, 48, RAYWHITE);
    txt("km/h", bx + bw - 66, by + 32, 20, HUD_DIM);
    char st[48];
    snprintf(st, sizeof st, "%s%s%s", slowmo ? "SLOW-MO  " : "", paused ? "PAUSED  " : "", ctl.handbrake ? "HANDBRAKE" : "");
    if (st[0]) txt(st, sw - 16 - txtw(st, 16), by - 24, 16, HUD_ORANGE);

    if (help) {
        const char *lines[] = {
            "W/S  throttle / brake / reverse", "A/D  steer      SPACE  handbrake", "MOUSE  orbit camera, wheel to zoom",
            "C  dash cam      B  beam view      V  choose vehicle", "N  spawn truck ahead      X  clear trucks", "Q  recover in place      R  reset to start",
            "T  slow-mo      P  pause      K  clear skids      H  help", "U  rebuild knocked-down buildings      Y  collect a rubber duck", "Z  sound on / off      I  siren (police SUV)", "F  get out / get in      G  drop tailgate (airliner: flaps)", "L  lighting      O  weather",
            "M  teleport      J  traffic",
            "TAB  fly the airliner, then the helicopter (at the airport)",
            "F2  sun shadows + ambient occlusion on / off",
            "", "Ramp ahead, crash wall behind you, warehouses to the", "right, forest on the hills. Default: towns to the left.",
            "New York: Times Square up 7th Avenue, straight ahead."};
        int n = sizeof lines / sizeof lines[0];
        hud_panel(16, 66, 420, 20 + n * 21);
        for (int i = 0; i < n; i++) txt(lines[i], 30, 76 + i * 21, 16, i < 13 ? RAYWHITE : HUD_DIM);
    }
}

// Flight instruments while you fly the airliner.
void draw_flight_hud(const Airframe *A, const World *w, int slowmo, int paused, int help) {
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    const char *zn = lsea(A->pos.x, A->pos.z) > 0 ? "OVER THE SEA" : A->agl > 30 ? "AIRBORNE" : zone_name(A->pos);
    hud_panel(16, 16, 74 + txtw(zn, 20), 40);
    slash(26, 26, 5, 20, HUD_ORANGE); slash(35, 26, 5, 20, HUD_ORANGE);
    txt(zn, 58, 26, 20, RAYWHITE);
    const char *tr = TextFormat("%s [M]   %s [L]   %s [O]     %d FPS", place_name(A->pos), ENV->name, WEATHER_NAME[weather], game_fps());
    txt(tr, sw - 22 - txtw(tr, 15), 22, 15, HUD_DIM);

    float px = 16, py = sh - 116, pw = 560, ph = 100;
    txt("AIRLINER   [Tab] back to the car   [R] reset to the runway", px + 2, py - 22, 15, HUD_DIM);
    hud_panel(px, py, pw, ph);
    slash(px + 12, py + 16, 4, 26, HUD_ORANGE);
    float hdg = atan2f(A->fwd.z, A->fwd.x) * RAD2DEG + 90.0f;          // runway 09 points east (+x)
    while (hdg < 0) hdg += 360;
    while (hdg >= 360) hdg -= 360;
    int dmg = (int)(100.0f * airframe_damaged_beams(A) / (float)A->c.nb + 0.5f);
    const char *lab[8] = {"ALT", "V/S", "HDG", "AOA", "THR", "FLAPS", "GEAR", "DAMAGE"};
    char val[8][24];
    snprintf(val[0], 24, "%.0f ft", (A->pos.y - AP_SEA_Y - 3.0f) * 3.281f);
    snprintf(val[1], 24, "%+.0f fpm", A->vel.y * 196.85f);
    snprintf(val[2], 24, "%03.0f", hdg);
    snprintf(val[3], 24, "%.1f deg", A->aoa * RAD2DEG);
    snprintf(val[4], 24, "%.0f%%", A->thr * 100);
    snprintf(val[5], 24, "%s", A->flaps < 0.25f ? "UP" : A->flaps < 0.75f ? "TAKEOFF" : "FULL");
    snprintf(val[6], 24, "%s", A->onGround ? (A->brake > 0.5f ? "BRAKES" : "ROLLING") : "DOWN");
    snprintf(val[7], 24, "%d%%", dmg);
    for (int i = 0; i < 8; i++) {
        float x = px + 30 + (i / 4) * 265, y = py + 10 + (i % 4) * 21;
        txt(lab[i], x, y, 17, HUD_DIM);
        txt(val[i], x + 90, y, 17, (i == 7 && dmg > 3) ? (Color){240, 60, 50, 255} : HUD_ORANGE);
    }
    float bw = 230, bx = sw - bw - 16, by = sh - 84;
    hud_panel(bx, by, bw, 68);
    slash(bx + 14, by + 14, 5, 40, HUD_ORANGE);
    char spd[16];
    snprintf(spd, sizeof spd, "%.0f", A->airspeed * 1.944f);
    txt(spd, bx + bw - 76 - txtw(spd, 48), by + 10, 48, RAYWHITE);
    txt("kt", bx + bw - 62, by + 32, 20, HUD_DIM);
    char st[64];
    snprintf(st, sizeof st, "%s%s%s", slowmo ? "SLOW-MO  " : "", paused ? "PAUSED  " : "", A->wrecked ? "WRECKED - R to reset" : A->stall ? "STALL" : "");
    if (st[0]) txt(st, sw - 16 - txtw(st, 18), by - 26, 18, (A->stall || A->wrecked) ? (Color){240, 60, 50, 255} : HUD_ORANGE);
    if (help) {
        const char *lines[] = {
            "SHIFT / CTRL  throttle up / down", "S / W  pitch up / down (pull back to climb)", "A / D  roll left / right", "Q / E  rudder, and nose-wheel steering on the ground",
            "G  flaps: up / take-off / full      SPACE  wheel brakes", "C  nose camera      B  beam view      R  reset to the runway", "F  get out (stopped on the ground)      TAB  back to the car      H  help",
            "", "Take-off: flaps to TAKEOFF, full throttle, hold the", "centreline with Q/E, pull back gently at 135 kt.",
            "Landing: flaps FULL, about 140 kt, idle and brake."};
        int n = sizeof lines / sizeof lines[0];
        hud_panel(16, 66, 440, 20 + n * 21);
        for (int i = 0; i < n; i++) txt(lines[i], 30, 76 + i * 21, 16, i < 7 ? RAYWHITE : HUD_DIM);
    }
}

// Instruments while you fly the helicopter.
void draw_heli_hud(const Airframe *A, const World *w, int slowmo, int paused, int help) {
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    const char *zn = lsea(A->pos.x, A->pos.z) > 0 ? "OVER THE SEA" : A->agl > 30 ? "AIRBORNE" : zone_name(A->pos);
    hud_panel(16, 16, 74 + txtw(zn, 20), 40);
    slash(26, 26, 5, 20, HUD_ORANGE); slash(35, 26, 5, 20, HUD_ORANGE);
    txt(zn, 58, 26, 20, RAYWHITE);
    const char *tr = TextFormat("%s [M]   %s [L]   %s [O]     %d FPS", place_name(A->pos), ENV->name, WEATHER_NAME[weather], game_fps());
    txt(tr, sw - 22 - txtw(tr, 15), 22, 15, HUD_DIM);

    float px = 16, py = sh - 116, pw = 560, ph = 100;
    txt("HELICOPTER   [Tab] back to the car   [R] reset to the pad", px + 2, py - 22, 15, HUD_DIM);
    hud_panel(px, py, pw, ph);
    slash(px + 12, py + 16, 4, 26, HUD_ORANGE);
    float hdg = atan2f(A->fwd.z, A->fwd.x) * RAD2DEG + 90.0f;
    while (hdg < 0) hdg += 360;
    while (hdg >= 360) hdg -= 360;
    int dmg = (int)(100.0f * airframe_damaged_beams(A) / (float)A->c.nb + 0.5f);
    const char *lab[8] = {"HEIGHT", "V/S", "HDG", "PITCH", "COLL", "ROTOR", "SKIDS", "DAMAGE"};
    char val[8][24];
    snprintf(val[0], 24, "%.0f ft", fmaxf(A->agl, 0.0f) * 3.281f);
    snprintf(val[1], 24, "%+.0f fpm", A->vel.y * 196.85f);
    snprintf(val[2], 24, "%03.0f", hdg);
    snprintf(val[3], 24, "%+.0f deg", asinf(fminf(fmaxf(A->fwd.y, -1), 1)) * RAD2DEG);
    snprintf(val[4], 24, "%.0f%%", A->thr * 100);
    snprintf(val[5], 24, "%s", A->rotorBroken ? "GONE" : TextFormat("%.0f%%", A->rpm * 100));
    snprintf(val[6], 24, "%s", A->onGround ? "ON GROUND" : "AIRBORNE");
    snprintf(val[7], 24, "%d%%", dmg);
    for (int i = 0; i < 8; i++) {
        float x = px + 30 + (i / 4) * 265, y = py + 10 + (i % 4) * 21;
        int bad = (i == 7 && dmg > 3) || (i == 5 && (A->rotorBroken || A->rpm < 0.9f));
        txt(lab[i], x, y, 17, HUD_DIM);
        txt(val[i], x + 90, y, 17, bad ? (Color){240, 60, 50, 255} : HUD_ORANGE);
    }
    float bw = 230, bx = sw - bw - 16, by = sh - 84;
    hud_panel(bx, by, bw, 68);
    slash(bx + 14, by + 14, 5, 40, HUD_ORANGE);
    char spd[16];
    snprintf(spd, sizeof spd, "%.0f", A->airspeed * 1.944f);
    txt(spd, bx + bw - 76 - txtw(spd, 48), by + 10, 48, RAYWHITE);
    txt("kt", bx + bw - 62, by + 32, 20, HUD_DIM);
    const char *warn = A->rotorBroken ? "ROTOR STRIKE - R to reset" : A->wrecked ? "WRECKED - R to reset" : A->tailBroken ? "TAIL ROTOR LOST" :
                       A->rpm < 0.97f && A->onGround ? "ROTOR SPOOLING UP" : "";
    char st[64];
    snprintf(st, sizeof st, "%s%s%s", slowmo ? "SLOW-MO  " : "", paused ? "PAUSED  " : "", warn);
    if (st[0]) txt(st, sw - 16 - txtw(st, 18), by - 26, 18, (A->rotorBroken || A->wrecked || A->tailBroken) ? (Color){240, 60, 50, 255} : HUD_ORANGE);
    if (help) {
        const char *lines[] = {
            "SHIFT / CTRL  collective up / down (hover is about 50%)", "W / S  nose down to fly forward / nose up to slow",
            "A / D  bank left / right", "Q / E  pedals: turn left / right", "C  cockpit camera      B  beam view      R  reset to the pad",
            "TAB  back to the car      H  help",
            "", "Wait for the rotor to spool up, raise the collective", "until it lifts, then ease forward. Let go of the stick",
            "and it levels itself. Keep the blades off the tower."};
        int n = sizeof lines / sizeof lines[0];
        hud_panel(16, 66, 460, 20 + n * 21);
        for (int i = 0; i < n; i++) txt(lines[i], 30, 76 + i * 21, 16, i < 6 ? RAYWHITE : HUD_DIM);
    }
}
static char toastMsg[64];
static float toastT;
void hud_toast(const char *s) { snprintf(toastMsg, sizeof toastMsg, "%s", s); toastT = 2.8f; }

// Duck count (top centre, once you have found one) and the last message.
void draw_duck_hud(const World *w, float dt) {
    float sw = (float)GetScreenWidth();
    int nf = 0; for (int i = 0; i < w->nduck; i++) nf += w->duck[i].found;
    if (nf > 0 && w->nduck > 0) {
        const char *s = TextFormat("DUCKS  %d / %d", nf, w->nduck);
        float tw = txtw(s, 18), pw = tw + 58, x = sw * 0.5f - pw * 0.5f;
        hud_panel(x, 16, pw, 34);
        DrawCircle((int)x + 22, (int)35, 8, (Color){255, 204, 26, 255});            // a little duck
        DrawCircle((int)x + 28, (int)26, 5, (Color){255, 204, 26, 255});
        DrawTriangle((Vector2){x + 32, 24}, (Vector2){x + 32, 29}, (Vector2){x + 37, 27}, (Color){255, 112, 18, 255});
        txt(s, x + 44, 24, 18, nf == w->nduck ? (Color){255, 204, 26, 255} : RAYWHITE);
    }
    if (player.duckInReach) {
        const char *s = "[Y]  COLLECT RUBBER DUCK";
        float tw = txtw(s, 24), pw = tw + 36, x = sw * 0.5f - pw * 0.5f, y = GetScreenHeight() * 0.62f;
        hud_panel(x, y, pw, 42);
        txt(s, x + 18, y + 9, 24, (Color){255, 214, 60, 255});
    }
    if (toastT > 0) {
        toastT -= dt;
        float a = fminf(1.0f, toastT / 0.5f), tw = txtw(toastMsg, 30);
        Color c = {255, 214, 60, (unsigned char)(255 * a)};
        txt(toastMsg, sw * 0.5f - tw * 0.5f, 64, 30, c);
    }
}
void draw_law_hud(void) {
    if (lawState != LAW_WANTED) return;
    float sw = (float)GetScreenWidth();
    int blue = fmod(game_time() * 2.4, 1.0) < 0.5;
    const char *t = "WANTED";
    float w = txtw(t, 26), x = sw * 0.5f - w * 0.5f, y = 112;
    DrawRectangle((int)(x - 44), (int)y - 6, (int)(w + 88), 38, (Color){10, 12, 16, 200});
    DrawRectangle((int)(x - 44), (int)y - 6, 26, 38, blue ? (Color){60, 20, 20, 255} : (Color){255, 40, 32, 255});
    DrawRectangle((int)(x + w + 18), (int)y - 6, 26, 38, blue ? (Color){50, 100, 255, 255} : (Color){20, 28, 60, 255});
    txt(t, x, y, 26, RAYWHITE);
    const char *h = lawHeld > 0 ? "stay stopped to give yourself up" : "stop beside a patrol car to give up, or lose them";
    txt(h, sw * 0.5f - txtw(h, 14) * 0.5f, y + 38, 14, HUD_DIM);
}
