// The town region.
#include "maps/town.h"
#include "maps/roads.h"
#include "maps/build.h"
#include "maps/blocks.h"

// Default map: two small towns, mirrored across the cross road, plus the warehouse district.
void build_default(World *w) {
    const Block east[] = {
        {{9, 36, 15, 44}, 0}, {{44, 76, 15, 44}, 1}, {{84, 112, 15, 44}, 2},
        {{9, 36, 52, 92}, 1}, {{44, 76, 52, 92}, 2}, {{84, 112, 52, 92}, 2},
        {{9, 36, 100, 134}, 2}, {{44, 76, 100, 132}, 2},
    };
    for (int side = -1; side <= 1; side += 2)
        for (int i = 0; i < NELEM(east); i++) {
            Block b = east[i];
            if (side < 0) { float t = b.r.x0; b.r.x0 = -b.r.x1; b.r.x1 = -t; }
            fill_block(w, &b);
        }
    Block ind = {{34, 74, -38, -14}, 3};          // warehouse district (east side only; the west is a test route)
    fill_block(w, &ind);
    // Saplings along the avenue kerbs, in the setback strip in front of the buildings.
    for (int side = -1; side <= 1; side += 2)
        for (float x = 12; x < 110; x += 9) {
            if (fabsf(x - 40) < 6 || fabsf(x - 80) < 6) continue;
            for (int s = 0; s < 2; s++) {
                float tx = side * x, tz = s ? 52.7f : 43.3f;
                Rect r = to_world((Rect){tx, tx, tz, tz});
                int ok = 1;
                for (int i = 0; i < w->nbox && ok; i++) {
                    Rect b = {w->box[i].mn.x, w->box[i].mx.x, w->box[i].mn.z, w->box[i].mx.z};
                    ok = !rect_overlap(&r, &b, 0.5f);
                }
                if (ok) add_tree(w, tx, tz, frange(4.2f, 5.4f), TREE_BROADLEAF);
            }
        }
}
