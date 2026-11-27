// The vehicle picker.
#include "ui/picker.h"
#include "ui/hud.h"

int pickerOpen, pickerSel;

// Side silhouette straight from the body's station table, nose to the right.
static void draw_profile(const VehicleDef *d, float cx, float cy, float scale, Color col) {
    float clear = d->spawnH - 0.06f;                      // floor height above the ground at rest (approx.)
    Vector2 pts[2 * NR_MAX + 1];
    const int NR = d->nr;
    int n = 0;
    for (int r = 0; r < NR; r++) pts[n++] = (Vector2){cx + d->st[r].x * scale, cy - (d->st[r].top + clear) * scale};
    for (int r = NR - 1; r >= 0; r--) pts[n++] = (Vector2){cx + d->st[r].x * scale, cy - (fmaxf(d->st[r].floorY, d->st[r].rkY * 0.4f) + clear) * scale};
    pts[n++] = pts[0];
    for (int i = 0; i + 1 < n; i++) DrawLineEx(pts[i], pts[i + 1], 2.5f, col);
    // Glass: the top line across glazed gaps.
    for (int r = 0; r + 1 < NR; r++)
        if (d->st[r].topPanel >= 0 || d->st[r].sidePanel >= 0) {
            Vector2 a = {cx + d->st[r].x * scale, cy - (d->st[r].top + clear - 0.04f) * scale};
            Vector2 b = {cx + d->st[r + 1].x * scale, cy - (d->st[r + 1].top + clear - 0.04f) * scale};
            Vector2 a2 = {a.x, cy - (d->st[r].belt + clear) * scale}, b2 = {b.x, cy - (d->st[r + 1].belt + clear) * scale};
            DrawTriangle(a, a2, b2, (Color){120, 170, 220, 90}); DrawTriangle(a, b2, b, (Color){120, 170, 220, 90});
        }
    for (int w = 0; w < (d->axleR2 >= 0 ? 3 : 2); w++) {
        float x = d->st[w == 2 ? d->axleR2 : w ? d->axleR : d->axleF].x;
        Vector2 c = {cx + x * scale, cy - d->wheelR * scale};
        DrawCircleV(c, d->wheelR * scale, (Color){20, 22, 26, 255});
        DrawCircleLinesV(c, d->wheelR * scale, col);
        DrawCircleLinesV(c, d->wheelR * scale * 0.6f, (Color){col.r, col.g, col.b, 140});
    }
    DrawLineEx((Vector2){cx - 3.2f * scale, cy}, (Vector2){cx + 3.2f * scale, cy}, 1.0f, HUD_LINE);
}

void draw_picker(void) {
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    DrawRectangle(0, 0, (int)sw, (int)sh, (Color){0, 0, 0, 120});
    const char *title = "CHOOSE YOUR VEHICLE";
    slash(sw * 0.5f - txtw(title, 30) * 0.5f - 34, sh * 0.5f - 238, 6, 30, HUD_ORANGE);
    txt(title, sw * 0.5f - txtw(title, 30) * 0.5f, sh * 0.5f - 238, 30, RAYWHITE);
    float gap = 24, cw = fminf(420, (sw - 48 - (VEH_COUNT - 1) * gap) / VEH_COUNT), ch = 380, x0 = sw * 0.5f - (VEH_COUNT * cw + (VEH_COUNT - 1) * gap) * 0.5f, y0 = sh * 0.5f - 180;
    for (int i = 0; i < VEH_COUNT; i++) {
        const VehicleDef *d = vehicle_def(i);
        float x = x0 + i * (cw + gap);
        int sel = i == pickerSel;
        hud_panel(x, y0, cw, ch);
        if (sel) { DrawRectangleLinesEx((Rectangle){x - 1, y0 - 1, cw + 2, ch + 2}, 3, HUD_ORANGE); }
        int NR = d->nr;
        float scale = fminf(64.0f, (cw - 60) / (d->st[0].x - d->st[NR - 1].x));
        draw_profile(d, x + cw * 0.5f - 0.5f * (d->st[0].x + d->st[NR - 1].x) * scale, y0 + 150, scale, sel ? RAYWHITE : HUD_DIM);
        txt(d->name, x + 22, y0 + 172, 26, sel ? RAYWHITE : HUD_DIM);
        txt(d->blurb, x + 22, y0 + 204, 15, sel ? HUD_ORANGE : HUD_DIM);
        char line[5][64];
        snprintf(line[0], 64, "LENGTH       %.2f m", d->st[0].x - d->st[NR - 1].x);
        snprintf(line[1], 64, "WHEELBASE    %.2f m", d->st[d->axleF].x - d->st[d->axleR].x);
        snprintf(line[2], 64, "MASS         %.0f kg", d->mass);
        snprintf(line[3], 64, "POWER        %.0f hp", d->enginePower / 745.7f);
        snprintf(line[4], 64, "DRIVE        %s", d->driveFront >= 0.99f ? "FRONT" : d->driveFront <= 0.01f ? "REAR" : "ALL WHEELS");
        for (int k = 0; k < 5; k++) txt(line[k], x + 22, y0 + 236 + k * 26, 17, sel ? RAYWHITE : HUD_DIM);
    }
    const char *hint = "LEFT / RIGHT  choose      ENTER  drive it      ESC  cancel";
    txt(hint, sw * 0.5f - txtw(hint, 16) * 0.5f, y0 + ch + 24, 16, HUD_DIM);
}
