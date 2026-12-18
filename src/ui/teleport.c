// The teleport menu.
#include "ui/teleport.h"
#include "ui/hud.h"
#include "game/destinations.h"

// The teleport menu (M): every destination, with a strip map of the world showing where each is.
int teleOpen, teleSel;
void draw_teleport(const World *w) {
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    DrawRectangle(0, 0, (int)sw, (int)sh, (Color){0, 0, 0, 140});
    float pw = fminf(980, sw - 40), ph = 280 + TELE_ROWS * 40, x0 = sw * 0.5f - pw * 0.5f, y0 = fmaxf(20, sh * 0.5f - ph * 0.5f);
    hud_panel(x0, y0, pw, ph);
    const char *title = "TELEPORT";
    slash(x0 + 24, y0 + 22, 6, 30, HUD_ORANGE);
    txt(title, x0 + 40, y0 + 18, 30, RAYWHITE);
    // The strip map: the coast, each region's box, the highway, the destinations and the player.
    float mx0 = x0 + 24, mw = pw - 48, my0 = y0 + 66, mh = 150;
    float wx0 = HWY_X0 - 100, wx1 = HWY_X1 + 100, wz0 = -350, wz1 = 1150, k = fminf(mw / (wx1 - wx0), mh / (wz1 - wz0));
    mx0 += 0.5f * (mw - (wx1 - wx0) * k); mw = (wx1 - wx0) * k;      // centred, as wide as it needs
    #define MX(x) (mx0 + ((x) - wx0) * k)
    #define MY(z) (my0 + mh - ((z) - wz0) * k)
    DrawRectangle((int)mx0, (int)my0, (int)mw, (int)mh, (Color){44, 62, 40, 255});
    for (float x = wx0; x < wx1; x += 20) {                 // the sea, north of the shore
        float z = fminf(wz1, fmaxf(wz0, 0));
        for (z = wz0; z < wz1 && sea_dist(x, z) < 0; z += 10) ;
        if (z < wz1) DrawRectangle((int)MX(x), (int)my0, (int)(20 * k) + 1, (int)(MY(z) - my0) + 1, (Color){32, 70, 110, 255});
    }
    DrawRectangle((int)MX(HWY_X0), (int)MY(7), (int)((HWY_X1 - HWY_X0) * k), 2, (Color){200, 200, 200, 255});
    for (int r = 0; r < NREGIONS; r++) {
        const Region *R = region_get(r);
        Rectangle b = {MX(R->ox + R->x0), MY(R->oz + R->z1), (R->x1 - R->x0) * k, (R->z1 - R->z0) * k};
        DrawRectangleLinesEx(b, 1, (Color){255, 255, 255, 90});
        txt(R->name, b.x + 4, b.y + 4, 13, RAYWHITE);
    }
    for (int d = 0; d < NTELE; d++) {                       // places for the car in yellow, aircraft spots in blue
        V3 p = tele_pos(d);
        DrawCircle((int)MX(p.x), (int)MY(p.z), d == teleSel ? 6 : 3.5f, d == teleSel ? HUD_ORANGE : d < NDESTS ? (Color){255, 214, 60, 255} : (Color){120, 200, 255, 255});
    }
    V3 pp = w->cars[0].pos;
    DrawCircle((int)MX(pp.x), (int)MY(pp.z), 5, RAYWHITE); DrawCircleLines((int)MX(pp.x), (int)MY(pp.z), 8, RAYWHITE);
    #undef MX
    #undef MY
    // The list.
    float ly = my0 + mh + 20, colw = (pw - 48) * 0.5f;
    for (int d = 0; d < NTELE; d++) {
        float lx = x0 + 24 + (d >= TELE_ROWS ? colw : 0), yy = ly + (d % TELE_ROWS) * 40;
        int sel = d == teleSel;
        if (sel) DrawRectangle((int)lx - 6, (int)yy - 6, (int)colw - 8, 34, (Color){255, 140, 32, 50});
        txt(TextFormat("%d", (d + 1) % 10), lx, yy, 20, d < 10 ? (sel ? HUD_ORANGE : HUD_DIM) : (Color){0, 0, 0, 0});
        txt(tele_name(d), lx + 30, yy, 20, sel ? RAYWHITE : d < NDESTS ? HUD_DIM : (Color){150, 200, 240, 255});
    }
    const char *hint = "UP / DOWN  choose      ENTER  go      1-9, 0  go straight there      ESC  back";
    txt(hint, sw * 0.5f - txtw(hint, 16) * 0.5f, y0 + ph - 34, 16, HUD_DIM);
}
