// The animated billboards of Times Square.
#include "gfx/screens.h"
#include "gfx/mesh.h"
#include "gfx/buildings.h"
#include "gfx/glow.h"

// Animated LED screens on the facades around the bowtie (and all over the wedge tower).
Model screens; int hasScreens;
typedef struct { float *v, *t; unsigned char *c; int n, cap; } ScreenMesh;
static void sm_push(ScreenMesh *s, V3 p, float u, float v, const unsigned char c[4]) {
    if (s->n == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 1024;
        s->v = MemRealloc(s->v, s->cap * 3 * sizeof(float));
        s->t = MemRealloc(s->t, s->cap * 2 * sizeof(float));
        s->c = MemRealloc(s->c, s->cap * 4);
    }
    s->v[s->n * 3] = p.x; s->v[s->n * 3 + 1] = p.y; s->v[s->n * 3 + 2] = p.z;
    s->t[s->n * 2] = u; s->t[s->n * 2 + 1] = v;
    memcpy(s->c + s->n * 4, c, 4);
    s->n++;
}
// A screen centred at ctr on a wall with outward normal n.
static void add_screen(ScreenMesh *s, V3 ctr, V3 n, float W, float H, int seed, int style) {
    V3 up = v3(0, 1, 0), right = vnorm(vcross(up, n));    // the viewer's right, so content reads left to right
    unsigned char c[4] = {(unsigned char)seed, (unsigned char)style, (unsigned char)fminf(255, W / 64 * 255), (unsigned char)fminf(255, H / 64 * 255)};
    V3 o = vsub(vsub(ctr, vscale(right, W * 0.5f)), vscale(up, H * 0.5f));
    V3 p1 = vadd(o, vscale(right, W)), p2 = vadd(p1, vscale(up, H)), p3 = vadd(o, vscale(up, H));
    sm_push(s, o, 0, 0, c); sm_push(s, p1, W, 0, c); sm_push(s, p2, W, H, c);
    sm_push(s, o, 0, 0, c); sm_push(s, p2, W, H, c); sm_push(s, p3, 0, H, c);
}
void build_screens(const World *w) {
    if (hasScreens) { UnloadModel(screens); hasScreens = 0; }
    const float tsx = TS_X + region_get(REG_NEWYORK)->ox, tsz = TS_Z + region_get(REG_NEWYORK)->oz;
    ScreenMesh sm = {0};
    MeshB pools = {0};
    for (int bi = 0; bi < w->nbld; bi++) {
        const Building *B = &w->bld[bi];
        if (B->kind == BLD_WAREHOUSE || B->kind == BLD_STEPS || B->kind == BLD_HOUSE) continue;
        if (region_at(0.5f * (B->mn.x + B->mx.x), 0.5f * (B->mn.z + B->mx.z)) != REG_NEWYORK) continue;
        int wedge = B->kind == BLD_WEDGE;
        float Hb = B->mx.y - B->ground;
        rngScreen[bi].s = sm.n; rngScreenPool[bi].s = pools.n;
        for (int s = 0; s < 4; s++) {
            V3 o, a, n; float len;
            facade(B, s, &o, &a, &n, &len);
            V3 fc = vadd(o, vscale(a, len * 0.5f));
            V3 toC = v3(tsx - fc.x, 0, tsz - fc.z);
            float d = vlen(toC), facing = d > 1e-3f ? vdot(n, vscale(toC, 1.0f / d)) : 1;
            if (!wedge && (d > 105 || (facing < 0.2f && d > 30))) continue;
            bseed = B->seed * 7u + (unsigned)s * 131u;
            int count = wedge ? 7 : (d < 50 ? 3 : d < 80 ? 2 : 1);
            float y = wedge ? 4.0f : 3.5f + brnd() * 3.0f, top = wedge ? 78.0f : fminf(Hb - 2.0f, 50.0f);
            for (int k = 0; k < count && y < top; k++) {
                float W = wedge ? len - 0.6f : fminf(len * (0.45f + 0.5f * brnd()), 28.0f);
                float H = wedge ? 7.0f + 4.0f * brnd() : 4.5f + 8.5f * brnd();
                if (W < 3.0f || y + H > top) break;
                float uc = len * 0.5f + (wedge ? 0.0f : (brnd() * 2 - 1) * (len - W) * 0.5f);
                V3 ctr = vadd(vadd(o, vscale(a, uc)), vadd(vscale(n, 0.18f), v3(0, B->ground + y + H * 0.5f, 0)));
                int seed = (int)(brnd() * 255), style = (int)(brnd() * 4) & 3;
                add_screen(&sm, ctr, n, W, H, seed, style);
                if (y < 16) {                              // the screen's glow spills onto the street
                    float hue = seed / 255.0f;
                    Color glow = {(unsigned char)(255 * (0.55f + 0.45f * cosf(6.2831f * hue))), (unsigned char)(255 * (0.55f + 0.45f * cosf(6.2831f * (hue - 0.33f)))),
                                  (unsigned char)(255 * (0.55f + 0.45f * cosf(6.2831f * (hue - 0.67f)))), 255};
                    V3 g = vadd(vadd(o, vscale(a, uc)), vscale(n, 5.0f));
                    MeshB keep = POOL; POOL = pools;
                    ground_pool(g, fmaxf(4.0f, W * 0.45f), scale_col(glow, 0.22f));
                    pools = POOL; POOL = keep;
                }
                y += H + 1.0f + 3.0f * brnd();
            }
        }
        rngScreen[bi].e = sm.n; rngScreenPool[bi].e = pools.n;
    }
    if (!sm.n) return;
    Mesh mesh = {0};
    mesh.vertexCount = sm.n; mesh.triangleCount = sm.n / 3;
    mesh.vertices = sm.v; mesh.texcoords = sm.t; mesh.colors = sm.c;
    UploadMesh(&mesh, false);
    screens = LoadModelFromMesh(mesh);
    screens.materials[0].shader = post_billboard_shader();
    hasScreens = 1;
    // Fold the street glow into the city's light pools.
    for (int bi = 0; bi < w->nbld; bi++) { rngScreenPool[bi].s += POOL.n; rngScreenPool[bi].e += POOL.n; }
    for (int i = 0; i < pools.n; i++) mb_push(&POOL, v3(pools.v[i * 3], pools.v[i * 3 + 1], pools.v[i * 3 + 2]),
                                              (Color){pools.c[i * 4], pools.c[i * 4 + 1], pools.c[i * 4 + 2], 255});
    if (pools.v) { MemFree(pools.v); MemFree(pools.c); }
}
