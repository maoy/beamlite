// Filling a city block with buildings.
#include "maps/blocks.h"
#include "maps/roads.h"
#include "maps/build.h"

static int pick_kind(int zone, int first) {
    float u = frnd();
    if (zone == 0) return first ? BLD_TOWER : (u < 0.12f ? BLD_TOWER : u < 0.6f ? BLD_APARTMENT : BLD_SHOP);
    if (zone == 1) return u < 0.3f ? BLD_APARTMENT : u < 0.65f ? BLD_SHOP : BLD_HOUSE;
    if (zone == 2) return u < 0.75f ? BLD_HOUSE : u < 0.87f ? BLD_SHOP : BLD_WAREHOUSE;
    if (zone == 4) return u < 0.62f ? BLD_TOWER : u < 0.92f ? BLD_APARTMENT : BLD_SHOP;          // Midtown
    if (zone == 5) return u < 0.55f ? BLD_TOWER : BLD_APARTMENT;                                 // the city around it
    return u < 0.75f ? BLD_WAREHOUSE : BLD_SHOP;                                  // industrial
}

// Frontage width, depth and wall height for a kind.
static void pick_size(int k, int zone, float *wdt, float *dep, float *ht) {
    if (zone == 5) {                                // around Midtown: bigger lots, a long tail of tall towers
        if (k == BLD_TOWER) { float t = frnd(); *wdt = frange(16, 30); *dep = frange(14, 24); *ht = 45.0f + 150.0f * t * t; }
        else { *wdt = frange(16, 28); *dep = frange(12, 20); *ht = 3.4f * (int)frange(6, 18) + 0.8f; }
        return;
    }
    if (zone == 4) {                                // Midtown: big floor plates, tall
        switch (k) {
            case BLD_TOWER: *wdt = frange(11, 20); *dep = frange(12, 20); *ht = frange(55, 140); return;
            case BLD_APARTMENT: *wdt = frange(12, 20); *dep = frange(12, 18); *ht = 3.2f * (int)frange(8, 15) + 0.8f; return;
            default: *wdt = frange(10, 16); *dep = frange(10, 14); *ht = frange(9, 16); return;
        }
    }
    switch (k) {
        case BLD_TOWER: *wdt = frange(13, 17); *dep = frange(13, 17); *ht = frange(30, 52); break;
        case BLD_APARTMENT: *wdt = frange(14, 22); *dep = frange(10, 13); *ht = 3.2f * (int)frange(4, 7) + 0.8f; break;
        case BLD_SHOP: *wdt = frange(10, 16); *dep = frange(8, 11); *ht = frange(4.5f, 5.6f); break;
        case BLD_WAREHOUSE: *wdt = frange(18, 26); *dep = frange(12, 16); *ht = frange(7, 9); break;
        default: *wdt = frange(8.5f, 11); *dep = frange(7.5f, 9.5f); *ht = frange(5.6f, 6.4f); break;
    }
}

void fill_block(World *w, const Block *bk) {
    const Rect *R = &bk->r;
    const int mid = bk->zone >= 4;                      // Midtown and the city around it
    const float SET = mid ? 3.2f : 1.5f;                // setback from the kerb: the pavement
    int first = 1;
    // Lots along each street edge: south, north, west, east.
    for (int e = 0; e < 4; e++) {
        int alongX = e < 2;
        float len = alongX ? R->x1 - R->x0 : R->z1 - R->z0;
        float cur = frange(0.5f, 2.5f);
        while (cur < len - 6) {
            int k = pick_kind(bk->zone, first);
            float wdt, dep, ht;
            pick_size(k, bk->zone, &wdt, &dep, &ht);
            if (mid) {                              // Midtown: lots on facing sides share the block depth
                float across = e < 2 ? R->z1 - R->z0 : R->x1 - R->x0;
                float half = across * 0.5f - SET - 0.3f;
                dep = across < 24.0f ? across - 2.0f * SET : fminf(dep, half);
                if (dep < 6.0f) break;
            }
            if (k == BLD_TOWER) { if (cur + wdt > len - 1) { cur += 2; continue; } }
            if (cur + wdt > len - 1) wdt = len - 1 - cur;
            if (wdt < 7.5f) break;
            Rect fp; int front;
            if (e == 0) { fp = (Rect){R->x0 + cur, R->x0 + cur + wdt, R->z0 + SET, R->z0 + SET + dep}; front = 3; }
            else if (e == 1) { fp = (Rect){R->x0 + cur, R->x0 + cur + wdt, R->z1 - SET - dep, R->z1 - SET}; front = 2; }
            else if (e == 2) { fp = (Rect){R->x0 + SET, R->x0 + SET + dep, R->z0 + cur, R->z0 + cur + wdt}; front = 1; }
            else { fp = (Rect){R->x1 - SET - dep, R->x1 - SET, R->z0 + cur, R->z0 + cur + wdt}; front = 0; }
            float gap = mid ? 0.6f : (k == BLD_HOUSE ? 2.2f : 1.6f);
            if (fp.x1 <= R->x1 && fp.z1 <= R->z1 && area_free(w, fp, gap)) {
                add_building(w, fp, k, ht, front);
                first = 0;
                cur += wdt + (mid ? frange(0.6f, 1.4f) : k == BLD_HOUSE ? frange(2.5f, 5.0f) : frange(1.8f, 3.5f));
            } else cur += 2.0f;
        }
    }
    if (mid) {                                          // Midtown: second row of towers behind the frontage
        for (int t = 0; t < (bk->zone == 4 ? 40 : 10); t++) {
            int k = frnd() < 0.7f ? BLD_TOWER : BLD_APARTMENT;
            float wdt, dep, ht;
            pick_size(k, bk->zone, &wdt, &dep, &ht);
            if (wdt > R->x1 - R->x0 - 2 || dep > R->z1 - R->z0 - 2) continue;
            float x0 = frange(R->x0 + 1, R->x1 - 1 - wdt), z0 = frange(R->z0 + 1, R->z1 - 1 - dep);
            Rect fp = {x0, x0 + wdt, z0, z0 + dep};
            if (area_free(w, fp, 0.6f)) add_building(w, fp, k, ht, z0 - R->z0 < R->z1 - (z0 + dep) ? 3 : 2);
        }
        return;
    }
    // Yard and park trees in what's left.
    for (int t = 0; t < 30; t++) {
        float x = frange(R->x0 + 1, R->x1 - 1), z = frange(R->z0 + 1, R->z1 - 1);
        try_tree(w, x, z, frange(5.0f, 8.5f), frnd() < 0.8f ? TREE_BROADLEAF : TREE_CONIFER, 2.5f);
    }
}
