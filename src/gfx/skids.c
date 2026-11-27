// Skid marks and tyre tracks.
#include "gfx/skids.h"
#include "core/util.h"

#define MAX_SKID 6000
typedef struct { Vector3 a, b, c, d; } Skid;
static Skid skids[MAX_SKID];
int skidCount, skidHead;
static V3 skidLast[MAX_CARS][MAX_WHEELS];
static int skidHas[MAX_CARS][MAX_WHEELS];

int snowTracks;                          // set while snowing: all rolling wheels leave tracks

void skids_forget(int ci) { for (int i = 0; i < MAX_WHEELS; i++) skidHas[ci][i] = 0; }

void update_skids(World *w) {
    for (int ci = 0; ci < w->ncars; ci++) {
        Car *c = &w->cars[ci];
        for (int i = 0; i < c->nw; i++) {
            Wheel *W = &c->w[i];
            int track = snowTracks && vlen(c->vel) > 0.8f;
            if (!c->active || !W->contact || (W->slip < 0.12f && !track)) { skidHas[ci][i] = 0; continue; }
            V3 n = terrain_normal(W->cp.x, W->cp.z);
            V3 cur = vadd(W->cp, vscale(n, 0.03f));
            if (skidHas[ci][i]) {
                float gap = vlen(vsub(cur, skidLast[ci][i]));
                if (gap < 0.3f) continue;
                if (gap > 2.0f) { skidLast[ci][i] = cur; continue; }   // car was rebuilt or teleported: start a new mark
                V3 s = vscale(W->side, 0.11f), l = skidLast[ci][i];
                skids[skidHead] = (Skid){RV(vsub(l, s)), RV(vadd(l, s)), RV(vadd(cur, s)), RV(vsub(cur, s))};
                skidHead = (skidHead + 1) % MAX_SKID;
                if (skidCount < MAX_SKID) skidCount++;
            }
            skidLast[ci][i] = cur; skidHas[ci][i] = 1;
        }
    }
}

void draw_skids(void) {
    Color col = snowTracks ? (Color){70, 76, 88, 150} : (Color){20, 20, 20, 150};
    for (int i = 0; i < skidCount; i++) {
        Skid *s = &skids[i];
        DrawTriangle3D(s->a, s->c, s->b, col);
        DrawTriangle3D(s->a, s->d, s->c, col);
    }
}
