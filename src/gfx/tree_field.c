// Standing trees baked into patches, their shadows, and fallen ones.
#include "gfx/tree_field.h"
#include "core/util.h"
#include "gfx/env.h"
#include "gfx/mesh.h"
#include "gfx/props.h"
#include "gfx/trees.h"

// Standing trees are baked into 100 m patches over the world; nearby ones are drawn, far ones left to the fog.
#define TP_SIZE 200.0f
#define TP_NX 29                                // (WORLD_X1 - WORLD_X0) / TP_SIZE, and one over
#define TP_NZ 9
#define TCH_N (TP_NX * TP_NZ)
static Model treePatch[TCH_N], shadowPatch[TCH_N];
static unsigned char patchHas[TCH_N], treeBaked[MAX_TREES];
static int patchList[TCH_N], nPatchList;

static int tree_patch(const Tree *t) {
    int gx = (int)((t->x - WORLD_X0) / TP_SIZE), gz = (int)((t->z - WORLD_Z0) / TP_SIZE);
    gx = gx < 0 ? 0 : (gx >= TP_NX ? TP_NX - 1 : gx); gz = gz < 0 ? 0 : (gz >= TP_NZ ? TP_NZ - 1 : gz);
    return gz * TP_NX + gx;
}
static int patch_visible(int pi, Vector3 eye, float range) {
    float cx = WORLD_X0 + (pi % TP_NX + 0.5f) * TP_SIZE - eye.x, cz = WORLD_Z0 + (pi / TP_NX + 0.5f) * TP_SIZE - eye.z;
    return cx * cx + cz * cz < range * range;
}

static Color tree_tint(int i) { unsigned char t = (unsigned char)(215 + (i * 97 % 40)); return (Color){t, t, (unsigned char)(t - 10), 255}; }

static void build_tree_patch(const World *w, int pi) {
    if (patchHas[pi]) { UnloadModel(treePatch[pi]); UnloadModel(shadowPatch[pi]); patchHas[pi] = 0; }
    TreeB m = {0}; MeshB sh = {0};
    unsigned char sa = (unsigned char)(55 * fminf(1.0f, 0.35f + SUN.y));
    for (int i = 0; i < w->ntree; i++) {
        const Tree *t = &w->tree[i];
        if (tree_patch(t) != pi || t->kind == TREE_POLE) continue;
        treeBaked[i] = !t->broken;
        if (t->broken) continue;
        const TreeB *P = tree_pine(t) ? &pineProto[i % TREE_VARIANTS] : &treeProto[t->kind][i % TREE_VARIANTS];
        float s = t->h / (t->kind == TREE_CONIFER ? CONIFER_H : BROADLEAF_H);
        float a = (float)(i * 47 % 360) * DEG2RAD, ca = cosf(a), sn = sinf(a);
        Color tint = tree_tint(i);
        for (int k = 0; k < P->n; k++) {
            float x = P->v[k * 3] * s, y = P->v[k * 3 + 1] * s, z = P->v[k * 3 + 2] * s;
            V3 p = v3(t->x + x * ca + z * sn, t->y + y, t->z - x * sn + z * ca);
            Color c = {(unsigned char)(P->c[k * 4] * tint.r / 255), (unsigned char)(P->c[k * 4 + 1] * tint.g / 255), (unsigned char)(P->c[k * 4 + 2] * tint.b / 255), 255};
            tb_push(&m, p, P->t[k * 2], P->t[k * 2 + 1], c);
        }
        // Shadow disc, offset away from the sun and laid on the local slope.
        float R = t->h * (t->kind == TREE_CONIFER ? 0.24f : 0.33f);
        V3 c = v3(t->x - SUN.x * t->h * 0.25f, 0, t->z - SUN.z * t->h * 0.25f);
        c.y = lth(c.x, c.z) + 0.05f;
        V3 n = terrain_normal(c.x, c.z);
        Color col = {0, 0, 0, 255};
        V3 prev = {0};
        for (int k = 0; k <= 8; k++) {
            float an = 6.2831853f * k / 8;
            V3 p = v3(c.x + cosf(an) * R, 0, c.z + sinf(an) * R);
            p.y = c.y - (n.x * (p.x - c.x) + n.z * (p.z - c.z)) / n.y;
            if (k) { mb_push(&sh, c, col); mb_push(&sh, p, col); mb_push(&sh, prev, col); }
            prev = p;
        }
    }
    if (!m.n) { tb_free(&m); MemFree(sh.v); MemFree(sh.c); return; }
    for (int k = 0; k < sh.n; k++) sh.c[k * 4 + 3] = sa;
    treePatch[pi] = tb_model(&m);
    tb_free(&m);
    shadowPatch[pi] = mb_model(&sh);
    patchHas[pi] = 1;
}

void build_tree_patches(const World *w) {
    static unsigned char want[TCH_N];
    memset(want, 0, sizeof want);
    for (int i = 0; i < w->ntree; i++) if (w->tree[i].kind != TREE_POLE) want[tree_patch(&w->tree[i])] = 1;
    nPatchList = 0;
    for (int i = 0; i < TCH_N; i++) { if (want[i] || patchHas[i]) build_tree_patch(w, i); if (patchHas[i]) patchList[nPatchList++] = i; }
}

// Rebuild any patch whose baked trees have since been knocked down.
void refresh_tree_patches(const World *w) {
    static int lastDown = -1;
    if (w->treesDown == lastDown) return;
    lastDown = w->treesDown;
    for (int i = 0; i < w->ntree; i++)
        if (w->tree[i].broken && treeBaked[i]) build_tree_patch(w, tree_patch(&w->tree[i]));
}

void draw_trees(const World *w, Vector3 eye) {
    for (int k = 0; k < nPatchList; k++) { int i = patchList[k]; if (patchHas[i] && patch_visible(i, eye, 1100.0f)) DrawModel(treePatch[i], (Vector3){0, 0, 0}, 1.0f, WHITE); }
    for (int i = 0; i < w->ntree; i++) {
        const Tree *t = &w->tree[i];
        if (!t->broken || t->kind == TREE_POLE) continue;
        float dx = t->x - eye.x, dz = t->z - eye.z;
        if (dx * dx + dz * dz > 300.0f * 300.0f) continue;
        float s = t->h / (t->kind == TREE_CONIFER ? CONIFER_H : BROADLEAF_H);
        V3 axis = vcross(v3(0, 1, 0), t->fall);
        Vector3 base = {t->x, t->y, t->z};
        Vector3 top = {t->x + t->fall.x * 0.5f * t->r, t->y + 0.5f * s, t->z + t->fall.z * 0.5f * t->r};
        DrawModelEx(tree_pine(t) ? pineModel[i % TREE_VARIANTS] : treeModel[t->kind][i % TREE_VARIANTS], top, RV(axis), t->tilt * RAD2DEG, (Vector3){s, s, s}, tree_tint(i));
        float sr = t->r / 0.25f * (t->kind == TREE_CONIFER ? 1.0f : 0.25f / 0.22f);
        DrawModelEx(stumpModel, base, (Vector3){0, 1, 0}, 0, (Vector3){sr * 0.25f, 1, sr * 0.25f}, WHITE);
    }
    draw_fallen_poles(w, eye);
}

void draw_tree_shadows(Vector3 eye) {
    if (post_shadow_active()) return;
    for (int k = 0; k < nPatchList; k++) { int i = patchList[k]; if (patchHas[i] && patch_visible(i, eye, 600.0f)) DrawModel(shadowPatch[i], (Vector3){0, 0, 0}, 1.0f, WHITE); }
}
