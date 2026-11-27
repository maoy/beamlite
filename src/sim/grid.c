// The collision grid over static obstacles.
#include "sim/common.h"
#include "sim/collide.h"

void world_build_grid(World *w) {
    static int count[GRID_NX * GRID_NZ];
    memset(count, 0, sizeof count);
    const float M = 0.6f;                       // margin so nodes near a cell edge still see the obstacle
    for (int pass = 0; pass < 2; pass++) {
        int total = 0;
        if (pass == 1) {
            for (int c = 0; c < GRID_NX * GRID_NZ; c++) { w->gridStart[c] = total; total += count[c]; count[c] = 0; }
            w->gridStart[GRID_NX * GRID_NZ] = total;
        }
        int nobj = w->nbox + w->ntree;
        for (int o = 0; o < nobj; o++) {
            float x0, x1, z0, z1; int item;
            if (o < w->nbox) { x0 = w->box[o].mn.x; x1 = w->box[o].mx.x; z0 = w->box[o].mn.z; z1 = w->box[o].mx.z; item = o; }
            else { Tree *t = &w->tree[o - w->nbox]; x0 = t->x - t->r; x1 = t->x + t->r; z0 = t->z - t->r; z1 = t->z + t->r; item = MAX_BOXES + o - w->nbox; }
            int gx0 = (int)floorf((x0 - M - WORLD_X0) / GRID_CELL), gx1 = (int)floorf((x1 + M - WORLD_X0) / GRID_CELL);
            int gz0 = (int)floorf((z0 - M - WORLD_Z0) / GRID_CELL), gz1 = (int)floorf((z1 + M - WORLD_Z0) / GRID_CELL);
            for (int gz = gz0 < 0 ? 0 : gz0; gz <= gz1 && gz < GRID_NZ; gz++)
                for (int gx = gx0 < 0 ? 0 : gx0; gx <= gx1 && gx < GRID_NX; gx++) {
                    int c = gz * GRID_NX + gx;
                    if (pass == 1) {
                        int at = w->gridStart[c] + count[c];
                        if (at < MAX_GRID_ITEMS) w->gridItem[at] = item;
                    }
                    count[c]++;
                }
        }
        if (pass == 1 && w->gridStart[GRID_NX * GRID_NZ] > MAX_GRID_ITEMS)   // overflow: drop the tail safely
            for (int c = 0; c <= GRID_NX * GRID_NZ; c++) if (w->gridStart[c] > MAX_GRID_ITEMS) w->gridStart[c] = MAX_GRID_ITEMS;
    }
}

int world_point_solid(const World *w, V3 p) {
    int cell = grid_cell(p.x, p.z);
    if (cell < 0) return 0;
    for (int k = w->gridStart[cell]; k < w->gridStart[cell + 1]; k++) {
        int it = w->gridItem[k];
        if (it < MAX_BOXES) {
            const Box *B = &w->box[it];
            if (!B->dead && p.x > B->mn.x && p.x < B->mx.x && p.y > B->mn.y && p.y < B->mx.y && p.z > B->mn.z && p.z < B->mx.z) return 1;
        } else {
            const Tree *t = &w->tree[it - MAX_BOXES];
            float dx = p.x - t->x, dz = p.z - t->z;
            if (!t->broken && p.y < t->y + t->h && dx * dx + dz * dz < t->r * t->r) return 1;
        }
    }
    return 0;
}
