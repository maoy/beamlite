// BeamLite — a tiny soft-body driving sandbox in the spirit of BeamNG.drive.
// Rendering/input via raylib; physics in physics.c.

#include "raylib.h"
#include "rlgl.h"
#include "raymath.h"
#include "physics.h"
#include "render.h"
#include "traffic.h"
#include "audio.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#ifdef __APPLE__
#include <OpenGL/gl3.h>
#endif

// ---- optional profiler: BEAMLITE_PROF=<seconds> prints a per-phase breakdown and exits
static double prof_acc[2][8]; static int prof_frames[2]; static int prof_sel; static double prof_sub; static long prof_substeps;   // [0] on the ground, [1] airborne
static const char *PROF_NAMES[8] = {"input+traffic", "physics", "camera+fx", "shadow pass", "scene draw (CPU)", "GPU wait (scene)", "present+HUD (CPU)", "swap/vsync wait"};

// The clock animation runs on. Scripted runs (BEAMLITE_PROF) count frames at 120 Hz instead of reading the
// wall clock, so a run draws the same pictures every time.
static double game_time(void) { return getenv("BEAMLITE_PROF") ? (prof_frames[0] + prof_frames[1]) / 120.0 : GetTime(); }
static int game_fps(void) { return getenv("BEAMLITE_PROF") ? 120 : GetFPS(); }

static Vector3 RV(V3 a) { return (Vector3){a.x, a.y, a.z}; }
static V3 SUN, AMB, SUNC;   // baked lighting: sun direction, ambient and sun multipliers

// Lighting presets (L cycles). Sky/fog colours are linear; bake* are vertex-light multipliers.
static const Env ENVS[] = {
    {"DUSK", {-0.62f, 0.05f, 0.78f}, {1.5f, 0.66f, 0.28f}, {0}, {0.016f, 0.032f, 0.095f}, {0.62f, 0.30f, 0.14f}, {0.075f, 0.11f, 0.22f},
     {0.045f, 0.06f, 0.11f}, 0.0040f, 0.045f, 1.05f, 1.0f, 1.0f, {0.27f, 0.31f, 0.43f}, {0.50f, 0.31f, 0.18f}},
    {"DAY", {0.45f, 0.85f, 0.30f}, {1.5f, 1.4f, 1.25f}, {0}, {0.10f, 0.26f, 0.62f}, {0.66f, 0.74f, 0.84f}, {0.52f, 0.64f, 0.80f},
     {0.58f, 0.68f, 0.82f}, 0.0024f, 0.030f, 1.0f, 0.5f, 0.0f, {0.44f, 0.45f, 0.48f}, {0.64f, 0.62f, 0.58f}},
};
static int envIdx = 0;
static const Env *ENV = &ENVS[0];

static void set_env(int i) {
    envIdx = i; ENV = &ENVS[i];
    SUN = vnorm(v3(ENV->sunDir.x, ENV->sunDir.y, ENV->sunDir.z));
    AMB = v3(ENV->bakeAmbient.x, ENV->bakeAmbient.y, ENV->bakeAmbient.z);
    SUNC = v3(ENV->bakeSun.x, ENV->bakeSun.y, ENV->bakeSun.z);
}

// Snow lying on the world (0..1). Baked into terrain, buildings and trees, so changing it rebuilds them.
static float snowCover;
static Color snow_over(Color c, float k) {          // blend toward fresh snow by k
    if (k <= 0) return c;
    const float sr = 228, sg = 233, sb = 242;
    return (Color){(unsigned char)(c.r + (sr - c.r) * k), (unsigned char)(c.g + (sg - c.g) * k), (unsigned char)(c.b + (sb - c.b) * k), c.a};
}
static float smoothk(float e0, float e1, float x) { float t = fminf(fmaxf((x - e0) / (e1 - e0), 0.0f), 1.0f); return t * t * (3 - 2 * t); }

// Bake ambient + sun light into a colour for a face with normal n.
static Color lit(Color c, V3 n, float k) {
    float d = fmaxf(vdot(n, SUN), 0.0f);
    float sky = 0.10f * fmaxf(n.y, 0.0f);
    float r = (AMB.x + sky + SUNC.x * d) * k, g = (AMB.y + sky + SUNC.y * d) * k, b = (AMB.z + sky * 1.2f + SUNC.z * d) * k;
    return (Color){(unsigned char)fminf(255, c.r * r), (unsigned char)fminf(255, c.g * g), (unsigned char)fminf(255, c.b * b), c.a};
}

// ------------------------------------------------------------- terrain ----
// Region builders (street furniture, paint, lamps...) work in their region's own frame, as the maps
// always did: while one runs, (rgX, rgZ) is where that frame sits, mb_push moves what it makes into the
// world, and these look the world up for it. Everywhere else the offset is zero and they are plain lookups.
static float rgX, rgZ;
static float lth(float x, float z) { return terrain_height(x + rgX, z + rgZ); }
static int lroad(float x, float z) { return road_at(x + rgX, z + rgZ); }
static float lsea(float x, float z) { return sea_dist(x + rgX, z + rgZ); }
static void region_frame(int r) { if (r < 0) { rgX = rgZ = 0; return; } rgX = region_get(r)->ox; rgZ = region_get(r)->oz; }

// The ground near the regions and along the highway is meshed finely (2 m) in 100 m chunks; one coarse
// sheet (50 m) covers everything else out to AP_FAR and ducks under the fine chunks. Chunks are 300 m
// (151 x 151 vertices, under the 16-bit index limit) so the whole world is a few dozen draws.
#define CH_CELLS 150    // cells per chunk side
#define CELL 2.0f       // metres per cell
#define CH_SIZE (CH_CELLS * CELL)
#define FC_X0 -2400.0f  // the chunk grid
#define FC_Z0 -400.0f
#define FC_NX 19
#define FC_NZ 6
static unsigned char fineCell[FC_NZ][FC_NX];
static Model chunkM[FC_NX * FC_NZ], chunkLo[FC_NX * FC_NZ];   // 2 m, and 10 m for far away
static int chunkAt[FC_NX * FC_NZ], nChunks;

static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

static Color terrain_color(float x, float z, float y, V3 n) {
    float r, g, b, cover = 1.0f;
    int grassy = 0;
    float noise = 0.5f + 0.25f * sinf(x * 0.37f + 1.7f) * sinf(z * 0.41f) + 0.25f * sinf(x * 0.13f - z * 0.17f);
    if (x > 40 && x < 58 && fabsf(z) < 6.5f) { r = 0.72f; g = 0.66f; b = 0.55f; cover = 0.7f; }  // ramp
    else if (dirt_at(x, z)) { r = 0.55f; g = 0.42f; b = 0.28f; cover = 0.8f; }                  // dirt
    else if (lroad(x, z) == 3) { r = 0.50f + 0.03f * noise; g = 0.47f; b = 0.44f; cover = 0.7f; }   // plaza paving
    else if (lroad(x, z) == 4) { r = g = b = 0.24f + 0.03f * noise; cover = 0.25f; }                 // runway / taxiway asphalt
    else if (lroad(x, z) == 5) { r = 0.60f + 0.03f * noise; g = 0.60f; b = 0.58f; cover = 0.5f; }    // apron concrete
    else if (lroad(x, z) == 1) { r = g = b = 0.30f + 0.04f * noise; cover = 0.18f + 0.22f * noise; }   // highway (ploughed)
    else if (lroad(x, z) == 2) { r = g = b = 0.27f + 0.03f * noise; cover = 0.25f + 0.25f * noise; }   // town street
    else if (lroad(x + 2.2f, z) == 2 || lroad(x - 2.2f, z) == 2 || lroad(x, z + 2.2f) == 2 || lroad(x, z - 2.2f) == 2) {
        r = 0.50f; g = 0.49f; b = 0.47f; cover = 0.85f;                                          // pavement
    }
    else if (in_midtown(x, z)) {
        r = 0.46f + 0.03f * noise; g = 0.45f + 0.03f * noise; b = 0.43f; cover = 0.85f;           // Midtown: paved kerb to kerb
    }
    else if (lsea(x, z) > -7.0f) {                                                           // beach, then seabed
        float wet = fminf(fmaxf((AP_SEA_Y + 0.5f - y) / 2.5f, 0), 1);
        r = 0.74f - 0.44f * wet + 0.04f * noise; g = 0.69f - 0.36f * wet + 0.04f * noise; b = 0.53f - 0.22f * wet; cover = 0.5f;
    }
    else {                                                                                       // grass / hills
        grassy = 1;
        r = 0.26f + 0.10f * noise; g = 0.47f + 0.12f * noise; b = 0.20f;
        float rock = fminf(fmaxf((1.0f - n.y) * 4.0f, 0), 1);
        // (the ground shader draws the rock itself, per pixel, from the slope)
        cover = 1.0f - 0.8f * rock;                                                              // steep rock sheds snow
        (void)y;
    }
    int gx = (int)lroundf(x / CELL), gz = (int)lroundf(z / CELL);
    if (!grassy && (gx % 5 == 0 || gz % 5 == 0) && fabsf(z) < 1100) { r *= 0.93f; g *= 0.93f; b *= 0.93f; }  // 10 m grid for speed sense
    Color base = {(unsigned char)fminf(255, r * 255), (unsigned char)fminf(255, g * 255), (unsigned char)fminf(255, b * 255), 255};
    base = snow_over(base, snowCover * cover * (0.92f + 0.08f * noise));
    return lit(base, n, 1.0f);
}

#define FAR_CELL 50.0f
static int fine_at(float x, float z) {
    int i = (int)floorf((x - FC_X0) / CH_SIZE), j = (int)floorf((z - FC_Z0) / CH_SIZE);
    return i >= 0 && j >= 0 && i < FC_NX && j < FC_NZ && fineCell[j][i];
}
static int fine_terrain(float x, float z, float m) {      // inside the finely meshed area (shrunk by m; m < 0 grows it)?
    if (m >= 0) return fine_at(x - m, z - m) && fine_at(x + m, z - m) && fine_at(x - m, z + m) && fine_at(x + m, z + m) && fine_at(x, z);
    m = -m;
    for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++) if (fine_at(x + a * m, z + b * m)) return 1;
    return 0;
}
// Which chunks are fine: around each region (LaGuardia's is larger; the airport's carries on along its
// causeway) and along the highway, leaving out open sea.
static void fine_cells_init(void) {
    float rects[NREGIONS + 2][4]; int nr = 0;
    for (int r = 0; r < NREGIONS; r++) {
        const Region *R = region_get(r);
        float x0 = -300, x1 = 300, z0 = -300, z1 = 300;
        if (R->map == MAP_LGA) { x0 = R->x0; x1 = R->x1; z0 = R->z0; z1 = R->z1; }
        rects[nr][0] = R->ox + x0; rects[nr][1] = R->ox + x1; rects[nr][2] = R->oz + z0; rects[nr][3] = R->oz + z1; nr++;
        if (R->map == MAP_AIRPORT) { rects[nr][0] = R->ox + 300; rects[nr][1] = R->ox + 1400; rects[nr][2] = R->oz + 100; rects[nr][3] = R->oz + 300; nr++; }
    }
    rects[nr][0] = HWY_X0 - 100; rects[nr][1] = HWY_X1 + 100; rects[nr][2] = -100; rects[nr][3] = 100; nr++;
    memset(fineCell, 0, sizeof fineCell);
    for (int j = 0; j < FC_NZ; j++)
        for (int i = 0; i < FC_NX; i++) {
            float x0 = FC_X0 + i * CH_SIZE, z0 = FC_Z0 + j * CH_SIZE;
            int in = 0;
            for (int k = 0; k < nr && !in; k++) in = x0 < rects[k][1] - 1 && x0 + CH_SIZE > rects[k][0] + 1 && z0 < rects[k][3] - 1 && z0 + CH_SIZE > rects[k][2] + 1;
            if (!in) continue;
            float shallow = 1e9f;                           // all of it well out to sea? (the coarse sheet will do)
            for (int a = 0; a <= 12; a++) for (int b = 0; b <= 12; b++) shallow = fminf(shallow, lsea(x0 + a * CH_SIZE / 12, z0 + b * CH_SIZE / 12));
            fineCell[j][i] = shallow < 40.0f;
        }
}

// Value noise for laying out scenery (the same on every machine, unlike the shaders' noise).
static float sc_hash(int x, int z) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)z * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xFFFFFF) / 16777216.0f;
}
static float sc_noise(float x, float z) {
    int ix = (int)floorf(x), iz = (int)floorf(z);
    float fx = x - ix, fz = z - iz, ux = fx * fx * (3 - 2 * fx), uz = fz * fz * (3 - 2 * fz);
    return lerpf(lerpf(sc_hash(ix, iz), sc_hash(ix + 1, iz), ux), lerpf(sc_hash(ix, iz + 1), sc_hash(ix + 1, iz + 1), ux), uz);
}
static float sc_fbm(float x, float z) { return 0.57f * sc_noise(x, z) + 0.29f * sc_noise(x * 2.07f + 3.1f, z * 2.07f + 7.7f) + 0.14f * sc_noise(x * 4.3f + 9.2f, z * 4.3f + 1.3f); }
// Woodland cover (0..1) on the airport's outlying land: the ground shader darkens it and scenery trees stand on it.
static float forest_mask(float x, float z) {
    if (fine_terrain(x, z, -30.0f)) return 0;
    float sd = lsea(x, z);
    if (sd > -30.0f) return 0;
    float h = lth(x, z) - AP_SEA_Y;
    if (h < 1.5f) return 0;
    return smoothk(0.43f, 0.57f, sc_fbm(x * 0.0035f, z * 0.0035f)) * smoothk(-30.0f, -120.0f, sd) * smoothk(1.5f, 6.0f, h);
}
// Height of the coarse far-terrain sheet as it is actually drawn (flat triangles between 50 m posts).
static float coarse_height(float x, float z) {
    float gx = (x + AP_FAR) / FAR_CELL, gz = (z + AP_FAR) / FAR_CELL;
    float x0 = floorf(gx) * FAR_CELL - AP_FAR, z0 = floorf(gz) * FAR_CELL - AP_FAR, fx = gx - floorf(gx), fz = gz - floorf(gz);
    float a = lth(x0, z0), b = lth(x0 + FAR_CELL, z0), c = lth(x0, z0 + FAR_CELL), d = lth(x0 + FAR_CELL, z0 + FAR_CELL);
    return fx + fz <= 1.0f ? a + (b - a) * fx + (c - a) * fz : d + (c - d) * (1 - fx) + (b - d) * (1 - fz);
}

static Model build_terrain(float x0, float z0, int cells, float cell, int coarse) {
    const int V = cells + 1;
    Mesh m = {0};
    m.vertexCount = V * V;
    m.triangleCount = cells * cells * 2;
    m.vertices = MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.normals = MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.colors = MemAlloc(m.vertexCount * 4);
    m.indices = MemAlloc(m.triangleCount * 3 * sizeof(unsigned short));
    for (int j = 0; j < V; j++)
    for (int i = 0; i < V; i++) {
        int v = j * V + i;
        float x = x0 + i * cell, z = z0 + j * cell, y = lth(x, z);
        V3 n = terrain_normal(x, z);
        Color c = terrain_color(x, z, y, n);
        // The coarse sheet ducks under the fine mesh, and sits a touch low along the seam.
        if (coarse) y -= fine_terrain(x, z, 1.0f) ? 6.0f : fine_terrain(x, z, -1.0f) ? 0.4f : 0.0f;
        m.vertices[v * 3] = x; m.vertices[v * 3 + 1] = y; m.vertices[v * 3 + 2] = z;
        m.normals[v * 3] = n.x; m.normals[v * 3 + 1] = n.y; m.normals[v * 3 + 2] = n.z;
        m.colors[v * 4] = c.r; m.colors[v * 4 + 1] = c.g; m.colors[v * 4 + 2] = c.b;
        m.colors[v * 4 + 3] = coarse ? (unsigned char)(255 - 255 * forest_mask(x, z)) : 255;      // woodland, for the ground shader
    }
    int t = 0;
    for (int j = 0; j < cells; j++)
    for (int i = 0; i < cells; i++) {
        unsigned short a = j * V + i, b = a + 1, c = a + V, d = c + 1;
        m.indices[t++] = a; m.indices[t++] = c; m.indices[t++] = b;   // CCW seen from above
        m.indices[t++] = b; m.indices[t++] = c; m.indices[t++] = d;
    }
    UploadMesh(&m, false);
    Model md = LoadModelFromMesh(m);
    md.materials[0].shader = post_terrain_shader();
    return md;
}
static Model farTerrain;
static int hasFar;

// The sea: a sheet at sea level over every 100 m square that has any sea in or near it.
static Model seaModel;
static int hasSea;
static void build_sea(void) {
    const float C = 100.0f, E = AP_FAR * 1.5f;
    int n = (int)(2 * E / C), cap = 0, nv = 0;
    float *v = NULL;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float x0 = -E + i * C, z0 = -E + j * C, best = -1e9f;
            for (int a = 0; a <= 2; a++) for (int b = 0; b <= 2; b++) best = fmaxf(best, lsea(x0 + a * C * 0.5f, z0 + b * C * 0.5f));
            if (best < -60.0f) continue;
            if (nv + 6 > cap) { cap = cap ? cap * 2 : 6144; v = MemRealloc(v, cap * 3 * sizeof(float)); }
            const float q[6][2] = {{x0, z0}, {x0, z0 + C}, {x0 + C, z0 + C}, {x0, z0}, {x0 + C, z0 + C}, {x0 + C, z0}};
            for (int k = 0; k < 6; k++) { v[nv * 3] = q[k][0]; v[nv * 3 + 1] = AP_SEA_Y; v[nv * 3 + 2] = q[k][1]; nv++; }
        }
    Mesh m = {0};
    m.vertexCount = nv; m.triangleCount = nv / 3;
    m.vertices = MemAlloc(nv * 3 * sizeof(float)); memcpy(m.vertices, v, nv * 3 * sizeof(float));
    m.normals = MemAlloc(nv * 3 * sizeof(float));
    m.colors = MemAlloc(nv * 4);
    for (int k = 0; k < nv; k++) { m.normals[k * 3] = 0; m.normals[k * 3 + 1] = 1; m.normals[k * 3 + 2] = 0; m.colors[k * 4] = m.colors[k * 4 + 1] = m.colors[k * 4 + 2] = m.colors[k * 4 + 3] = 255; }
    MemFree(v);
    UploadMesh(&m, false);
    seaModel = LoadModelFromMesh(m);
    seaModel.materials[0].shader = post_water_shader();
    hasSea = 1;
}
// Draw the fine chunks that can be seen: not behind the camera, not past the fog.
static void draw_chunks(Camera3D cam) {
    V3 e = v3(cam.position.x, cam.position.y, cam.position.z), f = vnorm(v3(cam.target.x - e.x, 0, cam.target.z - e.z));
    for (int k = 0; k < nChunks; k++) {
        int c = chunkAt[k], i = c % FC_NX, j = c / FC_NX;
        float cx = FC_X0 + (i + 0.5f) * CH_SIZE - e.x, cz = FC_Z0 + (j + 0.5f) * CH_SIZE - e.z;
        float d2 = cx * cx + cz * cz;
        if (d2 > 4200.0f * 4200.0f) continue;
        if (cx * f.x + cz * f.z < -0.75f * CH_SIZE && d2 > CH_SIZE * CH_SIZE && e.y < 400.0f) continue;
        float near = fmaxf(fabsf(cx) - 0.5f * CH_SIZE, fabsf(cz) - 0.5f * CH_SIZE);
        DrawModel(near < 650.0f || e.y > 250.0f ? chunkM[c] : chunkLo[c], (Vector3){0, 0, 0}, 1.0f, WHITE);
    }
}

// ------------------------------------------------- static mesh builder ----
// Flat-shaded, vertex-coloured triangles with lighting baked in (like the terrain).

typedef struct { float *v; unsigned char *c; int n, cap; } MeshB;
static int mbFlat;                 // when set, mb_tri skips lighting (glowing surfaces)
static int mbStyle;                // when set, goes in the vertex alpha: a facade style for the city shader

static void mb_push(MeshB *m, V3 p, Color c) {
    if (m->n == m->cap) {
        m->cap = m->cap ? m->cap * 2 : 4096;
        m->v = MemRealloc(m->v, m->cap * 3 * sizeof(float));
        m->c = MemRealloc(m->c, m->cap * 4);
    }
    m->v[m->n * 3] = p.x + rgX; m->v[m->n * 3 + 1] = p.y; m->v[m->n * 3 + 2] = p.z + rgZ;
    m->c[m->n * 4] = c.r; m->c[m->n * 4 + 1] = c.g; m->c[m->n * 4 + 2] = c.b; m->c[m->n * 4 + 3] = mbStyle ? mbStyle : 255;
    m->n++;
}

// Triangle wound and lit so its normal faces away from `ref`.
static void mb_tri(MeshB *m, V3 a, V3 b, V3 c, Color col, V3 ref) {
    V3 n = vnorm(vcross(vsub(b, a), vsub(c, a)));
    V3 ctr = vscale(vadd(vadd(a, b), c), 1.0f / 3.0f);
    if (vdot(n, vsub(ctr, ref)) < 0) { V3 t = b; b = c; c = t; n = vscale(n, -1); }
    if (!mbFlat && snowCover > 0) col = snow_over(col, snowCover * 0.9f * smoothk(0.40f, 0.80f, n.y));
    Color s = mbFlat ? col : lit(col, n, 1.08f);
    s.a = 255;
    mb_push(m, a, s); mb_push(m, b, s); mb_push(m, c, s);
}
// Unlit triangle with per-vertex colours (glows and light pools).
static void mb_tri3(MeshB *m, V3 a, V3 b, V3 c, Color ca, Color cb, Color cc) { mb_push(m, a, ca); mb_push(m, b, cb); mb_push(m, c, cc); }
static void mb_quad(MeshB *m, V3 a, V3 b, V3 c, V3 d, Color col, V3 ref) {
    mb_tri(m, a, b, c, col, ref); mb_tri(m, a, c, d, col, ref);
}

static Model mb_model(MeshB *m) {
    Mesh mesh = {0};
    mesh.vertexCount = m->n;
    mesh.triangleCount = m->n / 3;
    mesh.vertices = MemAlloc(m->n * 3 * sizeof(float));
    mesh.colors = MemAlloc(m->n * 4);
    memcpy(mesh.vertices, m->v, m->n * 3 * sizeof(float));
    memcpy(mesh.colors, m->c, m->n * 4);
    UploadMesh(&mesh, false);
    MemFree(m->v); MemFree(m->c);
    memset(m, 0, sizeof *m);
    return LoadModelFromMesh(mesh);
}

// ------------------------------------------------------------ buildings ----

static unsigned bseed;
static float brnd(void) { bseed = bseed * 1664525u + 1013904223u; return (bseed >> 8) / 16777216.0f; }

static const Color WALLS_HOUSE[] = {{226, 214, 190}, {200, 170, 140}, {236, 230, 220}, {180, 196, 206}, {214, 190, 160}, {172, 120, 96}};
static const Color WALLS_CITY[] = {{190, 188, 182}, {168, 160, 150}, {150, 156, 166}, {206, 198, 184}, {140, 120, 104}, {120, 128, 136}};
static const Color ROOFS[] = {{120, 56, 44}, {82, 82, 88}, {100, 74, 60}, {64, 70, 80}};
static const Color SIGNS[] = {{200, 50, 40}, {40, 110, 190}, {230, 170, 30}, {40, 150, 90}, {150, 60, 160}};

// Facade frame for side s (0 +x, 1 -x, 2 +z, 3 -z): origin corner, unit along-vector, outward normal, length.
static void facade(const Building *B, int s, V3 *o, V3 *a, V3 *n, float *len) {
    switch (s) {
        case 0: *o = v3(B->mx.x, 0, B->mn.z); *a = v3(0, 0, 1); *n = v3(1, 0, 0); *len = B->mx.z - B->mn.z; break;
        case 1: *o = v3(B->mn.x, 0, B->mx.z); *a = v3(0, 0, -1); *n = v3(-1, 0, 0); *len = B->mx.z - B->mn.z; break;
        case 2: *o = v3(B->mx.x, 0, B->mx.z); *a = v3(-1, 0, 0); *n = v3(0, 0, 1); *len = B->mx.x - B->mn.x; break;
        default: *o = v3(B->mn.x, 0, B->mn.z); *a = v3(1, 0, 0); *n = v3(0, 0, -1); *len = B->mx.x - B->mn.x; break;
    }
}

// A rectangle on a facade, `u` along it and `y` up from street level, standing proud by `out`.
static void facade_rect(MeshB *m, const Building *B, int s, float u, float y, float w, float h, float out, Color col) {
    V3 o, a, n; float len;
    facade(B, s, &o, &a, &n, &len);
    V3 base = vadd(vadd(o, vscale(n, out)), v3(0, B->ground, 0));
    V3 p0 = vadd(base, vadd(vscale(a, u), v3(0, y, 0)));
    V3 p1 = vadd(p0, vscale(a, w)), p2 = vadd(p1, v3(0, h, 0)), p3 = vadd(p0, v3(0, h, 0));
    mb_quad(m, p0, p1, p2, p3, col, vsub(p0, n));
}

static void box_shell(MeshB *m, V3 mn, V3 mx, Color wall, Color top) {
    V3 ref = vscale(vadd(mn, mx), 0.5f);
    V3 c[8];
    for (int i = 0; i < 8; i++) c[i] = v3(i & 1 ? mx.x : mn.x, i & 2 ? mx.y : mn.y, i & 4 ? mx.z : mn.z);
    mb_quad(m, c[1], c[3], c[7], c[5], wall, ref);   // +x
    mb_quad(m, c[0], c[4], c[6], c[2], wall, ref);   // -x
    mb_quad(m, c[4], c[5], c[7], c[6], wall, ref);   // +z
    mb_quad(m, c[0], c[2], c[3], c[1], wall, ref);   // -z
    mb_quad(m, c[2], c[6], c[7], c[3], top, ref);    // top
}

// Surface materials the city shader draws on a wall or roof (render.c, material()).
enum { WALL_BRICK = 200, WALL_SIDING, WALL_STUCCO, WALL_METAL, WALL_CONCRETE, WALL_TILE, WALL_SLATE, WALL_GLASS, WALL_PLANK };
static void box_mat(MeshB *m, V3 mn, V3 mx, Color wall, Color top, int mat) { mbStyle = mat; box_shell(m, mn, mx, wall, top); mbStyle = 0; }
static void facade_mat(MeshB *m, const Building *B, int s, float u, float y, float w, float h, float out, Color col, int mat) {
    mbStyle = mat; facade_rect(m, B, s, u, y, w, h, out, col); mbStyle = 0;
}

// ---------------------------------------------------------------- lights ----
// Glowing surfaces (lit windows, lamp heads) go in GLOW; additive light pools on walls and
// the ground go in POOL. Both are drawn only when the environment has its lights on.

static MeshB GLOW, POOL;
// Each building's vertex range [start, end) in the baked city, glow, pool and screen meshes, so a
// collapse can blank it in place on the GPU (no rebuild, no extra draw calls).
typedef struct { int s, e; } VRange;
static VRange rngCity[MAX_BLD], rngGlow[MAX_BLD], rngPool[MAX_BLD], rngScreen[MAX_BLD], rngScreenPool[MAX_BLD];
static const Color WARM = {255, 196, 128, 255}, LAMP = {255, 214, 160, 255};

static Color scale_col(Color c, float k) {
    return (Color){(unsigned char)fminf(255, c.r * k), (unsigned char)fminf(255, c.g * k), (unsigned char)fminf(255, c.b * k), 255};
}

// Radial pool on the ground: bright centre fading to nothing at radius R.
static void ground_pool(V3 c, float R, Color col) {
    Color off = {0, 0, 0, 255};
    V3 cc = v3(c.x, lth(c.x, c.z) + 0.05f, c.z);
    for (int k = 0; k < 14; k++) {
        float a0 = 6.2831853f * k / 14, a1 = 6.2831853f * (k + 1) / 14;
        V3 p0 = v3(c.x + cosf(a0) * R, 0, c.z + sinf(a0) * R), p1 = v3(c.x + cosf(a1) * R, 0, c.z + sinf(a1) * R);
        p0.y = lth(p0.x, p0.z) + 0.05f; p1.y = lth(p1.x, p1.z) + 0.05f;
        // Mid ring keeps the falloff soft instead of a linear cone.
        V3 m0 = vlerp(cc, p0, 0.5f), m1 = vlerp(cc, p1, 0.5f);
        m0.y = lth(m0.x, m0.z) + 0.05f; m1.y = lth(m1.x, m1.z) + 0.05f;
        Color mid = scale_col(col, 0.35f);
        mb_tri3(&POOL, cc, m0, m1, col, mid, mid);
        mb_tri3(&POOL, m0, p0, p1, mid, off, off);
        mb_tri3(&POOL, m0, p1, m1, mid, off, mid);
    }
}

// A lamp on a facade at (u along it, y up): fixture, glowing lens, a wash down the wall, a pool below.
static void wall_lamp(MeshB *m, const Building *B, int s, float u, float y) {
    V3 o, a, n; float len;
    facade(B, s, &o, &a, &n, &len);
    V3 p = vadd(vadd(o, vscale(a, u)), v3(0, B->ground + y, 0));
    V3 q = vadd(p, vscale(n, 0.28f));
    V3 mn = v3(fminf(p.x, q.x) - 0.18f * fabsf(a.x), p.y - 0.10f, fminf(p.z, q.z) - 0.18f * fabsf(a.z));
    V3 mx = v3(fmaxf(p.x, q.x) + 0.18f * fabsf(a.x), p.y + 0.12f, fmaxf(p.z, q.z) + 0.18f * fabsf(a.z));
    box_shell(m, mn, mx, (Color){40, 40, 42, 255}, (Color){40, 40, 42, 255});
    // Lens on the underside.
    V3 l0 = v3(mn.x, mn.y - 0.01f, mn.z), l1 = v3(mx.x, mn.y - 0.01f, mn.z), l2 = v3(mx.x, mn.y - 0.01f, mx.z), l3 = v3(mn.x, mn.y - 0.01f, mx.z);
    mbFlat = 1; mb_quad(&GLOW, l0, l1, l2, l3, LAMP, v3(0, 1e4f, 0)); mbFlat = 0;
    // Wash down the wall.
    V3 w0 = vadd(p, vscale(n, 0.05f));
    V3 b0 = vadd(vadd(w0, vscale(a, -2.6f)), v3(0, -y, 0)), b1 = vadd(vadd(w0, vscale(a, 2.6f)), v3(0, -y, 0));
    V3 s0 = vadd(w0, vscale(a, -0.9f)), s1 = vadd(w0, vscale(a, 0.9f));
    Color hot = scale_col(LAMP, 0.55f), off = {0, 0, 0, 255};
    mb_tri3(&POOL, s0, s1, b1, hot, hot, off);
    mb_tri3(&POOL, s0, b1, b0, hot, off, off);
    // Pool on the ground in front.
    V3 g = vadd(p, vscale(n, 1.8f));
    ground_pool(g, 4.2f, scale_col(LAMP, 0.42f));
}

// Street lamps are solid: each is also a pole in the world's tree list, so a car that hits one hard
// enough shears it off. They are placed once when the map loads (street_lamp records them), then
// baked into the city meshes from that list, each with its vertex ranges so it can be blanked when
// it goes down; the fallen pole is drawn on its own.
#define MAX_POLES 1400
#define MAX_SIGNALS 256
typedef struct { float x, z, dx, dz; int tree, gone; VRange c, g, p; int sig, hasFallen; Model fallen; } Pole;   // sig: a traffic signal's index, or -1 for a lamp
static Pole poles[MAX_POLES];
static int nPoles, poleCollect, sigPole[MAX_SIGNALS];
static World *poleWorld;
static int signal_down(int i) {                 // has this traffic signal been knocked over?
    if (i >= MAX_SIGNALS || sigPole[i] < 0 || !poleWorld) return 0;
    const Pole *P = &poles[sigPole[i]];
    return P->tree >= 0 && poleWorld->tree[P->tree].broken;
}

static void pole_mesh(MeshB *m, float x, float z, float dx, float dz);
// A street lamp at (x, z) with its arm reaching toward (dx, dz).
static void street_lamp(MeshB *m, float x, float z, float dx, float dz) {
    (void)m;
    if (!poleCollect || nPoles >= MAX_POLES) return;
    x += rgX; z += rgZ;                              // poles live in the world
    Pole *P = &poles[nPoles++];
    *P = (Pole){x, z, dx, dz, world_add_tree(poleWorld, x, z, 6.6f, TREE_POLE), 0, {0, 0}, {0, 0}, {0, 0}, -1, 0, {0}};
}
static void pole_mesh(MeshB *m, float x, float z, float dx, float dz) {
    float g = lth(x, z);
    Color pole = {58, 60, 64, 255};
    box_shell(m, v3(x - 0.09f, g - 0.3f, z - 0.09f), v3(x + 0.09f, g + 6.6f, z + 0.09f), pole, pole);
    float hx = x + dx * 1.5f, hz = z + dz * 1.5f;
    box_shell(m, v3(fminf(x, hx) - 0.05f, g + 6.45f, fminf(z, hz) - 0.05f), v3(fmaxf(x, hx) + 0.05f, g + 6.55f, fmaxf(z, hz) + 0.05f), pole, pole);
    box_shell(m, v3(hx - 0.32f, g + 6.3f, hz - 0.18f), v3(hx + 0.32f, g + 6.5f, hz + 0.18f), pole, pole);
    V3 l0 = v3(hx - 0.28f, g + 6.29f, hz - 0.14f), l1 = v3(hx + 0.28f, g + 6.29f, hz - 0.14f);
    V3 l2 = v3(hx + 0.28f, g + 6.29f, hz + 0.14f), l3 = v3(hx - 0.28f, g + 6.29f, hz + 0.14f);
    mbFlat = 1; mb_quad(&GLOW, l0, l1, l2, l3, LAMP, v3(0, 1e4f, 0)); mbFlat = 0;
    ground_pool(v3(hx, 0, hz), 8.0f, scale_col(LAMP, 0.36f));
}

static int lamp_spot_ok(const World *w, float x, float z) {     // (x, z in the region being dressed)
    float g = lth(x, z);
    x += rgX; z += rgZ;
    return road_at(x, z) == 0 && !world_point_solid(w, v3(x, g + 1.0f, z)) &&
           !world_point_solid(w, v3(x + 0.6f, g + 1.0f, z)) && !world_point_solid(w, v3(x - 0.6f, g + 1.0f, z)) &&
           !world_point_solid(w, v3(x, g + 1.0f, z + 0.6f)) && !world_point_solid(w, v3(x, g + 1.0f, z - 0.6f));
}

static void place_street_lamps(MeshB *m, const World *w) {
    for (int side = -1; side <= 1; side += 2) {
        for (float x = 16.5f; x < 110; x += 18) {                       // avenue, both kerbs
            if (fabsf(x - 40) < 7 || fabsf(x - 80) < 7) continue;
            if (lamp_spot_ok(w, side * x, 43.4f)) street_lamp(m, side * x, 43.4f, 0, 1);
            if (lamp_spot_ok(w, side * (x + 9), 52.6f)) street_lamp(m, side * (x + 9), 52.6f, 0, -1);
        }
        for (float x = 16.5f; x < 78; x += 18)                          // upper avenue
            if (fabsf(x - 40) > 7 && lamp_spot_ok(w, side * x, 93.4f)) street_lamp(m, side * x, 93.4f, 0, 1);
        for (float z = 18; z < 132; z += 20) {                          // side streets
            if (fabsf(z - 48) < 7 || fabsf(z - 97) < 6) continue;
            if (lamp_spot_ok(w, side * 35.4f, z)) street_lamp(m, side * 35.4f, z, side * 1.0f, 0);
            if (z < 92 && lamp_spot_ok(w, side * 75.4f, z + 10)) street_lamp(m, side * 75.4f, z + 10, side * 1.0f, 0);
        }
        for (float x = 20; x < 120; x += 30)                            // highway through the start area
            if (lamp_spot_ok(w, side * x, 8.0f)) street_lamp(m, side * x, 8.0f, 0, -1);
    }
    for (float x = 36; x < 76; x += 18)                                 // warehouse service road
        if (lamp_spot_ok(w, x, -13.6f)) street_lamp(m, x, -13.6f, 0, 1);
}

// ------------------------------------------------------------- New York ----

// Lamps along every avenue and cross-street kerb.
static void place_lamps_newyork(MeshB *m, const World *w) {
    for (int i = 0; i < NY_NAV; i++) {
        float x0 = NY_AV[i][0] - NY_AV[i][1], x1 = NY_AV[i][0] + NY_AV[i][1];
        for (float z = 16; z < NY_GRID_Z - 4; z += 24) {
            if (lamp_spot_ok(w, x0 - 0.7f, z)) street_lamp(m, x0 - 0.7f, z, 1, 0);
            if (lamp_spot_ok(w, x1 + 0.7f, z + 12)) street_lamp(m, x1 + 0.7f, z + 12, -1, 0);
        }
    }
    for (int j = 0; j < NY_NST; j++)
        for (float x = -NY_GRID_X + 4; x < NY_GRID_X - 4; x += 26) {
            if (lamp_spot_ok(w, x, NY_ST[j][0] - 0.7f)) street_lamp(m, x, NY_ST[j][0] - 0.7f, 0, 1);
            if (lamp_spot_ok(w, x + 13, NY_ST[j][1] + 0.7f)) street_lamp(m, x + 13, NY_ST[j][1] + 0.7f, 0, -1);
        }
}

// The red grandstand: eight glowing steps rising to the north.
static void build_steps(MeshB *m, const Building *B) {
    Color red = {190, 26, 30, 255};
    float g = B->ground, len = B->mx.z - B->mn.z;
    for (int i = 0; i < 8; i++) {
        float z0 = B->mn.z + len * i / 8.0f, y1 = g + 0.42f * (i + 1);
        box_shell(m, v3(B->mn.x, B->mn.y, z0), v3(B->mx.x, y1, B->mx.z), red, (Color){150, 20, 24, 255});
        V3 r0 = v3(B->mn.x + 0.1f, y1 - 0.38f, z0 - 0.02f), r1 = v3(B->mx.x - 0.1f, y1 - 0.38f, z0 - 0.02f);
        V3 r2 = v3(B->mx.x - 0.1f, y1 - 0.04f, z0 - 0.02f), r3 = v3(B->mn.x + 0.1f, y1 - 0.04f, z0 - 0.02f);
        mbFlat = 1; mb_quad(&GLOW, r0, r1, r2, r3, (Color){255, 50, 50, 255}, v3((B->mn.x + B->mx.x) * 0.5f, y1, z0 + 1)); mbFlat = 0;
    }
    ground_pool(v3((B->mn.x + B->mx.x) * 0.5f, 0, B->mn.z - 3.0f), 7.0f, (Color){120, 18, 20, 255});
}

// The screen-clad wedge: a dark tower (the screens are a separate, animated mesh) with a mast on top.
static void build_wedge(MeshB *m, const Building *B) {
    box_shell(m, B->mn, B->mx, (Color){42, 44, 50, 255}, (Color){36, 38, 42, 255});
    V3 c = v3((B->mn.x + B->mx.x) * 0.5f, B->mx.y, (B->mn.z + B->mx.z) * 0.5f);
    box_shell(m, v3(c.x - 0.25f, c.y, c.z - 0.25f), v3(c.x + 0.25f, c.y + 9.0f, c.z + 0.25f), (Color){120, 122, 128, 255}, (Color){120, 122, 128, 255});
    box_shell(m, v3(c.x - 1.1f, c.y + 9.0f, c.z - 1.1f), v3(c.x + 1.1f, c.y + 11.2f, c.z + 1.1f), (Color){200, 205, 215, 255}, (Color){220, 225, 235, 255});
    mbFlat = 1;
    mb_quad(&GLOW, v3(c.x - 1.15f, c.y + 9.3f, c.z - 1.15f), v3(c.x + 1.15f, c.y + 9.3f, c.z - 1.15f),
            v3(c.x + 1.15f, c.y + 10.9f, c.z - 1.15f), v3(c.x - 1.15f, c.y + 10.9f, c.z - 1.15f), (Color){230, 240, 255, 255}, c);
    mbFlat = 0;
}

// Road paint: zebra crossings at every avenue/street junction and dashed lane lines.
static Model markings; static int hasMarkings;
static void paint_rect(MeshB *m, float x0, float x1, float z0, float z1) {
    V3 a = v3(x0, 0, z0), b = v3(x1, 0, z0), c = v3(x1, 0, z1), d = v3(x0, 0, z1);
    a.y = lth(a.x, a.z) + 0.03f; b.y = lth(b.x, b.z) + 0.03f;
    c.y = lth(c.x, c.z) + 0.03f; d.y = lth(d.x, d.z) + 0.03f;
    mb_quad(m, a, b, c, d, (Color){222, 222, 214, 255}, v3((x0 + x1) * 0.5f, -10, (z0 + z1) * 0.5f));
}
static void build_markings_airport(MeshB *m);
static void build_ny_paint(MeshB *m);
static void build_markings_lga(MeshB *m);
static void build_markings_ny(MeshB *m);
static void build_markings(const World *w) {
    (void)w;
    if (hasMarkings) { UnloadModel(markings); hasMarkings = 0; }
    MeshB m = {0};
    region_frame(REG_AIRPORT); build_markings_airport(&m);
    region_frame(REG_NEWYORK); build_markings_ny(&m);
    region_frame(REG_LGA); build_markings_lga(&m);
    region_frame(-1);
    markings = mb_model(&m);
    hasMarkings = 1;
}
// New York: crossings at every junction, lane lines and centre lines.
static void build_markings_ny(MeshB *mp) {
    #define m (*mp)
    float av[NY_NAV][2];
    const float (*st)[2] = NY_ST;
    for (int i = 0; i < NY_NAV; i++) { av[i][0] = NY_AV[i][0] - NY_AV[i][1]; av[i][1] = NY_AV[i][0] + NY_AV[i][1]; }
    build_ny_paint(&m);
    for (int i = 0; i < NY_NAV; i++)
        for (int j = 0; j < NY_NST; j++) {
            for (int sd = 0; sd < 2; sd++) {
                // Crossing the street, either side of the avenue: stripes run along x.
                float bx0 = sd ? av[i][1] + 0.6f : av[i][0] - 3.6f;
                if (bx0 > -NY_GRID_X && bx0 + 3 < NY_GRID_X)
                    for (float z = st[j][0] + 0.4f; z + 0.45f < st[j][1] - 0.3f; z += 0.9f) paint_rect(&m, bx0, bx0 + 3.0f, z, z + 0.45f);
                // Crossing the avenue, either side of the street: stripes run along z.
                float bz0 = sd ? st[j][1] + 0.6f : st[j][0] - 3.6f;
                if (bz0 < CITY_Z0 + 1 || bz0 + 3 > NY_GRID_Z) continue;
                for (float x = av[i][0] + 0.4f; x + 0.45f < av[i][1] - 0.3f; x += 0.9f) paint_rect(&m, x, x + 0.45f, bz0, bz0 + 3.0f);
            }
        }
    for (int i = 0; i < NY_NAV; i++) {                  // lane lines along the avenues
        float wdt = av[i][1] - av[i][0];
        int lanes = (int)(wdt / 3.8f);
        for (int l = 1; l < lanes; l++) {
            float x = av[i][0] + wdt * l / lanes;
            for (float z = CITY_Z0 + 2; z < NY_GRID_Z - 3; z += 9) {
                int junction = 0;
                for (int j = 0; j < NY_NST; j++) if (z + 3 > st[j][0] - 4 && z < st[j][1] + 4) junction = 1;
                if (!junction && lroad(x, z) != 3) paint_rect(&m, x - 0.08f, x + 0.08f, z, z + 3.0f);
            }
        }
    }
    for (int j = 0; j < NY_NST; j++)                    // centre lines along the streets
        for (float x = -NY_GRID_X + 2; x < NY_GRID_X - 3; x += 9) {
            float zc = (st[j][0] + st[j][1]) * 0.5f;
            int junction = 0;
            for (int i = 0; i < NY_NAV; i++) if (x + 3 > av[i][0] - 4 && x < av[i][1] + 4) junction = 1;
            if (!junction && lroad(x, zc) == 2 && lroad(x + 3, zc) == 2) paint_rect(&m, x, x + 3.0f, zc - 0.08f, zc + 0.08f);
        }
    #undef m
}

// Animated LED screens on the facades around the bowtie (and all over the wedge tower).
static Model screens; static int hasScreens;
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
static void build_screens(const World *w) {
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

// A window: glass, plus a warm glowing pane if someone is home.
static float glowK = 1.0f;                  // brightness of lit panes (shopfronts are big, so dimmer)
static Color winTrim;                       // when its alpha is set: a frame and sill in this colour round each window
static int winBars;                         // and glazing bars across the pane
static void window(MeshB *m, const Building *B, int s, float u, float y, float w, float h, float litP, Color glass) {
    if (winTrim.a) {
        facade_rect(m, B, s, u - 0.09f, y - 0.09f, w + 0.18f, h + 0.18f, 0.02f, winTrim);
        facade_rect(m, B, s, u - 0.16f, y - 0.17f, w + 0.32f, 0.12f, 0.10f, winTrim);
    }
    facade_mat(m, B, s, u, y, w, h, 0.04f, glass, WALL_GLASS);
    if (winBars) {
        facade_rect(m, B, s, u + w * 0.5f - 0.025f, y, 0.05f, h, 0.058f, winTrim);
        facade_rect(m, B, s, u, y + h * 0.55f, w, 0.05f, 0.058f, winTrim);
    }
    if (brnd() < litP) { mbFlat = 1; facade_rect(&GLOW, B, s, u + 0.06f, y + 0.06f, w - 0.12f, h - 0.12f, 0.05f, scale_col(WARM, glowK * (0.75f + 0.25f * brnd()))); mbFlat = 0; }
}

// -------------------------------------------------------------- airport ----

static const Color LIVERY[] = {{200, 30, 40, 255}, {20, 50, 120, 255}, {0, 130, 140, 255}, {230, 110, 20, 255}, {40, 120, 60, 255}, {110, 40, 140, 255}};

// Terminal: pale walls, a glass curtain on both long faces, a canopy over the forecourt kerb.
static void build_terminal(MeshB *m, const Building *B) {
    bseed = B->seed;
    box_mat(m, B->mn, B->mx, (Color){212, 214, 218, 255}, (Color){150, 154, 160, 255}, WALL_CONCRETE);
    float H = B->mx.y - B->ground, len = B->mx.x - B->mn.x;
    Color glass = {52, 70, 90, 255};
    winTrim = (Color){104, 110, 118, 255}; winBars = 1;     // aluminium frames
    for (int s = 2; s <= 3; s++) {                         // +z (airside) and -z (landside) faces
        int nc = (int)(len / 3.0f);
        for (int i = 0; i < nc; i++)
            for (float y = 0.6f; y + 3.4f < H - 2.0f; y += 4.2f) window(m, B, s, i * 3.0f + 0.15f, y, 2.7f, 3.4f, 0.22f, glass);
    }
    winTrim = (Color){0}; winBars = 0;
    for (int s = 0; s <= 1; s++) facade_rect(m, B, s, 2.0f, H - 3.0f, (B->mx.z - B->mn.z) - 4.0f, 1.6f, 0.04f, (Color){30, 90, 160, 255});
    float g = B->ground;
    box_shell(m, v3(B->mn.x - 2, g + 7.0f, B->mn.z - 4.5f), v3(B->mx.x + 2, g + 7.6f, B->mn.z), (Color){190, 194, 200, 255}, (Color){170, 174, 180, 255});
    for (float x = B->mn.x + 4; x < B->mx.x; x += 14)       // canopy columns
        box_shell(m, v3(x - 0.2f, g, B->mn.z - 4.0f), v3(x + 0.2f, g + 7.0f, B->mn.z - 3.6f), (Color){120, 124, 130, 255}, (Color){120, 124, 130, 255});
    for (float x = B->mn.x + 6; x < B->mx.x; x += 20)       // canopy downlights
        ground_pool(v3(x, 0, B->mn.z - 2.5f), 5.0f, scale_col(LAMP, 0.36f));
}

// Control tower: a concrete shaft, a wide glass cab that glows, a roof and a beacon mast.
static void build_atc(MeshB *m, const Building *B) {
    float g = B->ground, top = B->mx.y, cabLo = top - 7.0f, cabHi = top - 2.5f;
    V3 c = v3((B->mn.x + B->mx.x) * 0.5f, 0, (B->mn.z + B->mx.z) * 0.5f);
    Color conc = {196, 194, 188, 255};
    box_mat(m, v3(B->mn.x + 1, B->mn.y, B->mn.z + 1), v3(B->mx.x - 1, cabLo, B->mx.z - 1), conc, conc, WALL_CONCRETE);
    box_mat(m, v3(c.x - 6, cabLo, c.z - 6), v3(c.x + 6, cabLo + 0.8f, c.z + 6), conc, conc, WALL_CONCRETE);
    box_mat(m, v3(c.x - 5.6f, cabLo + 0.8f, c.z - 5.6f), v3(c.x + 5.6f, cabHi, c.z + 5.6f), (Color){44, 58, 72, 255}, conc, WALL_GLASS);
    mbFlat = 1;
    for (int s = 0; s < 4; s++) {                           // lit cab glazing
        V3 n = s == 0 ? v3(1, 0, 0) : s == 1 ? v3(-1, 0, 0) : s == 2 ? v3(0, 0, 1) : v3(0, 0, -1);
        V3 a = v3(n.z, 0, -n.x);
        V3 base = vadd(c, vscale(n, 5.65f));
        V3 p0 = vadd(vsub(base, vscale(a, 5.2f)), v3(0, cabLo + 1.4f, 0)), p1 = vadd(vadd(base, vscale(a, 5.2f)), v3(0, cabLo + 1.4f, 0));
        mb_quad(&GLOW, p0, p1, vadd(p1, v3(0, cabHi - cabLo - 2.0f, 0)), vadd(p0, v3(0, cabHi - cabLo - 2.0f, 0)), (Color){170, 200, 225, 255}, c);
    }
    mbFlat = 0;
    box_shell(m, v3(c.x - 6.5f, cabHi, c.z - 6.5f), v3(c.x + 6.5f, cabHi + 0.8f, c.z + 6.5f), (Color){90, 92, 96, 255}, (Color){90, 92, 96, 255});
    box_shell(m, v3(c.x - 0.15f, cabHi + 0.8f, c.z - 0.15f), v3(c.x + 0.15f, top + 6.0f, c.z + 0.15f), (Color){180, 40, 40, 255}, (Color){180, 40, 40, 255});
    mbFlat = 1; box_shell(&GLOW, v3(c.x - 0.3f, top + 6.0f, c.z - 0.3f), v3(c.x + 0.3f, top + 6.6f, c.z + 0.3f), (Color){255, 40, 30, 255}, (Color){255, 40, 30, 255}); mbFlat = 0;
    (void)g;
}

// Hangar: corrugated walls, a low curved-look gable roof, huge doors with a lit gap.
static void build_hangar(MeshB *m, const Building *B) {
    Color wall = {168, 172, 178, 255};
    box_mat(m, B->mn, B->mx, wall, wall, WALL_METAL);
    float H = B->mx.y - B->ground, len = B->mx.x - B->mn.x;
    for (float u = 0.6f; u < len; u += 1.2f) facade_rect(m, B, 3, u, 0.0f, 0.12f, H, 0.03f, (Color){150, 154, 160, 255});   // ribs (back)
    facade_mat(m, B, 2, 1.5f, 0.0f, len - 3.0f, H * 0.82f, 0.04f, (Color){74, 78, 86, 255}, WALL_METAL);               // doors
    for (float u = 1.5f; u < len - 1.5f; u += (len - 3.0f) / 6.0f) facade_rect(m, B, 2, u, 0.0f, 0.12f, H * 0.82f, 0.05f, (Color){50, 52, 58, 255});
    mbFlat = 1; facade_rect(&GLOW, B, 2, len * 0.5f - 2.5f, 0.0f, 5.0f, H * 0.82f - 0.2f, 0.06f, scale_col(WARM, 0.55f)); mbFlat = 0;   // doors ajar
    V3 o, a, n; float l;
    facade(B, 2, &o, &a, &n, &l);
    ground_pool(vadd(vadd(o, vscale(a, len * 0.5f)), vscale(n, 7.0f)), 9.0f, scale_col(WARM, 0.3f));
    // Roof: gable whose ridge runs front to back.
    float e = 0.5f, wt = B->mx.y, rt = B->mx.y + B->roof, cx = (B->mn.x + B->mx.x) * 0.5f;
    V3 ref = v3(cx, B->mx.y - 2, (B->mn.z + B->mx.z) * 0.5f);
    Color roofc = {130, 134, 140, 255};
    mbStyle = WALL_METAL;
    mb_quad(m, v3(B->mn.x - e, wt, B->mn.z - e), v3(B->mn.x - e, wt, B->mx.z + e), v3(cx, rt, B->mx.z + e), v3(cx, rt, B->mn.z - e), roofc, ref);
    mb_quad(m, v3(B->mx.x + e, wt, B->mn.z - e), v3(B->mx.x + e, wt, B->mx.z + e), v3(cx, rt, B->mx.z + e), v3(cx, rt, B->mn.z - e), roofc, ref);
    mb_tri(m, v3(B->mn.x, wt, B->mn.z), v3(B->mx.x, wt, B->mn.z), v3(cx, rt, B->mn.z), wall, ref);
    mb_tri(m, v3(B->mn.x, wt, B->mx.z), v3(B->mx.x, wt, B->mx.z), v3(cx, rt, B->mx.z), wall, ref);
    mbStyle = 0;
}

// Tall apron floodlight mast.
static void flood_mast(MeshB *m, float x, float z) {
    float g = lth(x, z);
    Color pole = {120, 124, 130, 255};
    box_shell(m, v3(x - 0.25f, g - 0.3f, z - 0.25f), v3(x + 0.25f, g + 20.0f, z + 0.25f), pole, pole);
    box_shell(m, v3(x - 1.6f, g + 20.0f, z - 0.5f), v3(x + 1.6f, g + 21.2f, z + 0.5f), (Color){60, 62, 66, 255}, (Color){60, 62, 66, 255});
    mbFlat = 1;
    mb_quad(&GLOW, v3(x - 1.5f, g + 19.98f, z - 0.45f), v3(x + 1.5f, g + 19.98f, z - 0.45f), v3(x + 1.5f, g + 19.98f, z + 0.45f), v3(x - 1.5f, g + 19.98f, z + 0.45f), LAMP, v3(x, g + 30, z));
    mbFlat = 0;
    ground_pool(v3(x, 0, z), 22.0f, scale_col(LAMP, 0.30f));
}

// Static airport dressing (the parked airliners are soft bodies, drawn each frame): jet bridges, masts, landside lamps, parked cars, airfield lights.
static void build_airport_extras(MeshB *m, const World *w) {
    for (int i = 0; i < w->nplanes; i++) {
        const Plane *P = &w->planes[i];
        if (region_at(P->x, P->z) != REG_AIRPORT) continue;
        float px = P->x - rgX, pz = P->z - rgZ;                 // in the airport's frame
        V3 nose = v3(px, lth(px, pz), pz);
        if (P->kind == AC_AIRLINER && P->dz > 0.5f && pz < 100) {      // at a gate: jet bridge from the terminal to the forward door
            Color jb = {170, 174, 180, 255};
            float bx = px - 6.0f, g = nose.y - 0.35f;       // the airframes sit 0.35 m low on their gear
            box_shell(m, v3(bx - 1.3f, g + 3.6f, AP_TERM_Z1), v3(bx + 1.3f, g + 6.2f, pz + 2.5f), jb, jb);
            box_shell(m, v3(bx, g + 3.4f, pz + 2.5f), v3(px - 1.9f, g + 6.0f, pz + 6.5f), jb, jb);
            box_shell(m, v3(bx - 0.6f, g, pz + 1.5f), v3(bx + 0.6f, g + 3.6f, pz + 2.5f), (Color){90, 92, 96, 255}, jb);
        }
    }
    for (float x = -100; x <= 80; x += 30) flood_mast(m, x, 80.8f);
    flood_mast(m, -160, 137.5f); flood_mast(m, -130, 137.5f);
    for (float x = 150; x < AP_EAPRON_X1; x += 45) flood_mast(m, x, 137.5f);        // east apron
    const float nmast[6] = {-88.5f, -27, 16, 52, 123, 185};                          // north row, in the gaps
    for (int i = 0; i < 6; i++) flood_mast(m, nmast[i], AP_NAPRON_Z1 + 1.0f);
    // Helipad: edge lights (green, at night) round the touchdown circle, and a windsock.
    mbFlat = 1;
    for (int i = 0; i < 16; i++) {
        float a = i * 0.3926991f, x = AP_HELI_X + 8.6f * cosf(a), z = AP_HELI_Z + 8.6f * sinf(a), g = lth(x, z);
        box_shell(&GLOW, v3(x - 0.15f, g + 0.03f, z - 0.15f), v3(x + 0.15f, g + 0.28f, z + 0.15f), (Color){80, 255, 120, 255}, (Color){80, 255, 120, 255});
    }
    mbFlat = 0;
    ground_pool(v3(AP_HELI_X, 0, AP_HELI_Z), 12.0f, scale_col(LAMP, 0.18f));
    {
        float x = AP_HELI_X - AP_HELI_HALF - 2.5f, z = AP_HELI_Z + AP_HELI_HALF - 1.0f, g = lth(x, z);
        Color pole = {120, 124, 130, 255}, sock = {240, 110, 30, 255}, white = {235, 235, 235, 255};
        box_shell(m, v3(x - 0.06f, g, z - 0.06f), v3(x + 0.06f, g + 6.0f, z + 0.06f), pole, pole);
        for (int k = 0; k < 5; k++) {                   // bands, tapering, blowing east
            float x0 = x + 0.1f + k * 0.62f, r0 = 0.42f - k * 0.06f;
            box_shell(m, v3(x0, g + 5.85f - r0, z - r0), v3(x0 + 0.62f, g + 5.85f + r0, z + r0), k & 1 ? white : sock, k & 1 ? white : sock);
        }
    }
    // Parked cars in the car parks: simple boxes, but they fill the bays.
    bseed = 99u;
    const float parks[2][4] = {{10, 90, 14, 34}, {-50, -12, 14, 34}};
    for (int p = 0; p < 2; p++)
        for (int row = 0; row < 2; row++)
            for (float x = parks[p][0] + 1.6f; x < parks[p][1] - 1.6f; x += 2.6f) {
                if (brnd() < 0.3f) continue;
                float z0 = row ? parks[p][3] - 5.0f : parks[p][2] + 0.6f, g = lth(x, z0 + 2);
                Color c = scale_col(LIVERY[(int)(brnd() * 6)], 0.6f + 0.5f * brnd());
                if (brnd() < 0.4f) c = (Color){(unsigned char)(170 + 60 * brnd()), (unsigned char)(170 + 60 * brnd()), (unsigned char)(175 + 60 * brnd()), 255};
                box_shell(m, v3(x - 0.85f, g + 0.25f, z0 + 0.3f), v3(x + 0.85f, g + 0.95f, z0 + 4.4f), c, c);
                box_shell(m, v3(x - 0.75f, g + 0.95f, z0 + 1.4f), v3(x + 0.75f, g + 1.45f, z0 + 3.4f), (Color){45, 55, 68, 255}, c);
            }
    // Airfield lighting (glows at dusk): runway edges white, thresholds green, taxiway edges blue, approach bars.
    mbFlat = 1;
    #define LIGHT(x, z, col) box_shell(&GLOW, v3((x) - 0.18f, lth(x, z) + 0.05f, (z) - 0.18f), v3((x) + 0.18f, lth(x, z) + 0.4f, (z) + 0.18f), col, col)
    for (float x = AP_RWY_X0 + 2; x <= AP_RWY_X1 - 2; x += 30) { LIGHT(x, AP_RWY_Z0 + 0.6f, ((Color){255, 250, 230, 255})); LIGHT(x, AP_RWY_Z1 - 0.6f, ((Color){255, 250, 230, 255})); }
    for (float z = AP_RWY_Z0 + 1; z <= AP_RWY_Z1 - 1; z += 2.5f) { LIGHT(AP_RWY_X0 + 0.6f, z, ((Color){60, 255, 120, 255})); LIGHT(AP_RWY_X1 - 0.6f, z, ((Color){60, 255, 120, 255})); }
    for (float x = -AP_TWY_X; x <= AP_TWY_X; x += 25) { LIGHT(x, AP_TWY_Z0 - 0.6f, ((Color){60, 110, 255, 255})); LIGHT(x, AP_TWY_Z1 + 0.6f, ((Color){60, 110, 255, 255})); }
    for (float x = AP_RWY_X0 - 8; x > -296; x -= 9)
        for (float dz = -4; dz <= 4; dz += 2) LIGHT(x, (AP_RWY_Z0 + AP_RWY_Z1) * 0.5f + dz, ((Color){255, 250, 230, 255}));
    #undef LIGHT
    mbFlat = 0;
}

// Runway, taxiway, apron and car-park paint.
static void paint_c(MeshB *m, float x0, float x1, float z0, float z1, Color c) {
    V3 a = v3(x0, 0, z0), b = v3(x1, 0, z0), cc = v3(x1, 0, z1), d = v3(x0, 0, z1);
    a.y = lth(a.x, a.z) + 0.03f; b.y = lth(b.x, b.z) + 0.03f; cc.y = lth(cc.x, cc.z) + 0.03f; d.y = lth(d.x, d.z) + 0.03f;
    mb_quad(m, a, b, cc, d, c, v3((x0 + x1) * 0.5f, -10, (z0 + z1) * 0.5f));
}
// A 7-segment digit. (u, v): across and up in the reader's frame; the reader faces +x (east) or -x.
static void paint_digit(MeshB *m, int dgt, float x, float zLeft, int east) {
    static const unsigned char SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};   // bits a b c d e f g
    const float W = 7.0f, H = 12.0f, t = 1.2f;
    const float r[7][4] = {{0, W, H - t, H}, {W - t, W, H / 2, H}, {W - t, W, 0, H / 2}, {0, W, 0, t}, {0, t, 0, H / 2}, {0, t, H / 2, H}, {0, W, H / 2 - t / 2, H / 2 + t / 2}};
    Color white = {225, 225, 220, 255};
    for (int sgm = 0; sgm < 7; sgm++) {
        if (!(SEG[dgt] >> sgm & 1)) continue;
        float u0 = r[sgm][0], u1 = r[sgm][1], v0 = r[sgm][2], v1 = r[sgm][3];
        if (east) paint_c(m, x + v0, x + v1, zLeft + u0, zLeft + u1, white);
        else paint_c(m, x - v1, x - v0, zLeft - u1, zLeft - u0, white);
    }
}
static void build_markings_airport(MeshB *m) {
    Color white = {225, 225, 220, 255}, yellow = {230, 190, 40, 255};
    float zc = (AP_RWY_Z0 + AP_RWY_Z1) * 0.5f;
    paint_c(m, AP_RWY_X0 + 1, AP_RWY_X1 - 1, AP_RWY_Z0 + 1.0f, AP_RWY_Z0 + 1.9f, white);       // edge lines
    paint_c(m, AP_RWY_X0 + 1, AP_RWY_X1 - 1, AP_RWY_Z1 - 1.9f, AP_RWY_Z1 - 1.0f, white);
    for (float x = AP_RWY_X0 + 40; x < AP_RWY_X1 - 70; x += 50) paint_c(m, x, x + 30, zc - 0.45f, zc + 0.45f, white);   // centreline
    for (int end = 0; end < 2; end++) {
        float x0 = end ? AP_RWY_X1 - 33 : AP_RWY_X0 + 3;
        for (int b = 0; b < 6; b++) {                         // threshold "piano keys"
            float z = zc + 2.5f + b * 2.4f;
            paint_c(m, x0, x0 + 30, z, z + 1.5f, white);
            paint_c(m, x0, x0 + 30, 2 * zc - z - 1.5f, 2 * zc - z, white);
        }
        float tz = end ? AP_RWY_X1 - 130 : AP_RWY_X0 + 100;  // touchdown zone bars
        paint_c(m, tz, tz + 22, zc + 4.0f, zc + 7.0f, white); paint_c(m, tz, tz + 22, zc - 7.0f, zc - 4.0f, white);
    }
    // "09" read by pilots heading east, "27" by pilots heading west.
    paint_digit(m, 0, AP_RWY_X0 + 40, zc - 8.0f, 1); paint_digit(m, 9, AP_RWY_X0 + 40, zc + 1.0f, 1);
    paint_digit(m, 2, AP_RWY_X1 - 40, zc + 8.0f, 0); paint_digit(m, 7, AP_RWY_X1 - 40, zc - 1.0f, 0);
    float tzc = (AP_TWY_Z0 + AP_TWY_Z1) * 0.5f;              // taxiway centreline and connectors
    paint_c(m, -AP_TWY_X, AP_TWY_X, tzc - 0.15f, tzc + 0.15f, yellow);
    const float cx[3] = {-235, 0, 235};
    for (int i = 0; i < 3; i++) {
        paint_c(m, cx[i] - 0.15f, cx[i] + 0.15f, tzc, AP_RWY_Z0, yellow);
        paint_c(m, cx[i] - 5.5f, cx[i] + 5.5f, AP_RWY_Z0 - 6.0f, AP_RWY_Z0 - 5.7f, yellow);    // holding position
        paint_c(m, cx[i] - 5.5f, cx[i] + 5.5f, AP_RWY_Z0 - 5.2f, AP_RWY_Z0 - 4.9f, yellow);
    }
    for (int g = 0; g < AP_NGATES; g++) {                     // gate lead-in lines and stop bars
        paint_c(m, AP_GATES[g] - 0.15f, AP_GATES[g] + 0.15f, AP_NOSE_Z + 2, AP_APRON_Z1 - 1, yellow);
        paint_c(m, AP_GATES[g] - 2.0f, AP_GATES[g] + 2.0f, AP_NOSE_Z + 0.8f, AP_NOSE_Z + 1.1f, yellow);
    }
    paint_c(m, -110, AP_EAPRON_X1, AP_APRON_Z1 - 0.6f, AP_APRON_Z1 - 0.3f, yellow);              // apron edge
    for (int i = 0; i < 3; i++) {                             // lead-in lines out of the east hangars
        float hx = 0.5f * (AP_HANGARS[i][0] + AP_HANGARS[i][1]);
        paint_c(m, hx - 0.15f, hx + 0.15f, AP_EAPRON_Z0 + 0.5f, AP_APRON_Z1 - 1, yellow);
    }
    // North side: crossings over the runway with holding lines, the apron edge, lead-in lines to the hangars.
    for (int i = 0; i < 3; i++) {
        paint_c(m, cx[i] - 0.15f, cx[i] + 0.15f, AP_RWY_Z1, AP_NAPRON_Z0 + 1, yellow);
        paint_c(m, cx[i] - 5.5f, cx[i] + 5.5f, AP_NAPRON_Z0 + 2.0f, AP_NAPRON_Z0 + 2.3f, yellow);
        paint_c(m, cx[i] - 5.5f, cx[i] + 5.5f, AP_NAPRON_Z0 + 2.8f, AP_NAPRON_Z0 + 3.1f, yellow);
    }
    paint_c(m, AP_NAPRON_X0 + 1, AP_NAPRON_X1 - 1, AP_NAPRON_Z0 + 0.3f, AP_NAPRON_Z0 + 0.6f, yellow);
    for (int i = 0; i < AP_NHANGARS; i++) {
        float nx = 0.5f * (AP_NHANGAR[i][0] + AP_NHANGAR[i][1]);
        paint_c(m, nx - 0.15f, nx + 0.15f, AP_NAPRON_Z0 + 4, AP_NAPRON_Z1 + 1.5f, yellow);
    }
    // Helipad: a white square edge, the yellow touchdown circle, and the H.
    float hx = AP_HELI_X, hz = AP_HELI_Z, e = AP_HELI_HALF - 0.6f;
    paint_c(m, hx - e, hx + e, hz - e, hz - e + 0.5f, white); paint_c(m, hx - e, hx + e, hz + e - 0.5f, hz + e, white);
    paint_c(m, hx - e, hx - e + 0.5f, hz - e, hz + e, white); paint_c(m, hx + e - 0.5f, hx + e, hz - e, hz + e, white);
    for (int i = 0; i < 48; i++) {
        float a0 = i * 0.1308997f, a1 = (i + 1) * 0.1308997f, r0 = 7.3f, r1 = 7.9f;
        V3 p[4] = {v3(hx + r0 * cosf(a0), 0, hz + r0 * sinf(a0)), v3(hx + r1 * cosf(a0), 0, hz + r1 * sinf(a0)),
                   v3(hx + r1 * cosf(a1), 0, hz + r1 * sinf(a1)), v3(hx + r0 * cosf(a1), 0, hz + r0 * sinf(a1))};
        for (int k = 0; k < 4; k++) p[k].y = lth(p[k].x, p[k].z) + 0.035f;
        mb_quad(m, p[0], p[1], p[2], p[3], yellow, v3(hx, -10, hz));
    }
    paint_c(m, hx - 2.4f, hx + 2.4f, hz - 3.0f, hz - 2.0f, white); paint_c(m, hx - 2.4f, hx + 2.4f, hz + 2.0f, hz + 3.0f, white);   // H, upright for a pilot facing east
    paint_c(m, hx - 0.5f, hx + 0.5f, hz - 2.0f, hz + 2.0f, white);
    const float parks[2][4] = {{10, 90, 14, 34}, {-50, -12, 14, 34}};
    for (int p = 0; p < 2; p++)                               // car-park bays
        for (float x = parks[p][0] + 0.3f; x < parks[p][1]; x += 2.6f) {
            paint_c(m, x, x + 0.12f, parks[p][2] + 0.3f, parks[p][2] + 5.3f, white);
            paint_c(m, x, x + 0.12f, parks[p][3] - 5.3f, parks[p][3] - 0.3f, white);
        }
}


// ------------------------------------------------------------- LaGuardia ----

// A concourse: a long glass pier of gates running north off a terminal, under a shallow barrel roof.
static void build_concourse(MeshB *m, const Building *B) {
    bseed = B->seed;
    Color frame = {214, 216, 220, 255}, roof = {176, 180, 186, 255}, glass = {52, 70, 90, 255};
    box_mat(m, B->mn, B->mx, frame, roof, WALL_CONCRETE);
    float H = B->mx.y - B->ground, len = B->mx.z - B->mn.z, wdt = B->mx.x - B->mn.x;
    winTrim = (Color){104, 110, 118, 255}; winBars = 1;
    for (int s = 0; s <= 1; s++) {                          // the long sides: floor-to-roof glass, bay by bay
        int nc = (int)(len / 3.2f);
        for (int i = 0; i < nc; i++) window(m, B, s, i * 3.2f + 0.2f, 0.7f, 2.8f, H - 2.4f, 0.3f, glass);
    }
    int ne = (int)(wdt / 3.2f);                              // and the far end
    for (int i = 0; i < ne; i++) window(m, B, 2, i * 3.2f + 0.3f, 0.7f, 2.8f, H - 2.4f, 0.3f, glass);
    winTrim = (Color){0}; winBars = 0;
    // Barrel roof: two shallow slopes along the length, with eaves.
    float e = 0.8f, rt = B->mx.y + 2.4f, cx = 0.5f * (B->mn.x + B->mx.x);
    V3 ref = v3(cx, B->mx.y - 2, 0.5f * (B->mn.z + B->mx.z));
    mbStyle = WALL_METAL;
    mb_quad(m, v3(B->mn.x - e, B->mx.y, B->mn.z), v3(B->mn.x - e, B->mx.y, B->mx.z + e), v3(cx, rt, B->mx.z + e), v3(cx, rt, B->mn.z), roof, ref);
    mb_quad(m, v3(B->mx.x + e, B->mx.y, B->mn.z), v3(B->mx.x + e, B->mx.y, B->mx.z + e), v3(cx, rt, B->mx.z + e), v3(cx, rt, B->mn.z), roof, ref);
    mbStyle = 0;
    mb_tri(m, v3(B->mn.x - e, B->mx.y, B->mx.z + e), v3(B->mx.x + e, B->mx.y, B->mx.z + e), v3(cx, rt, B->mx.z + e), frame, ref);
}

// The Marine Air Terminal: a round Art Deco hall in buff brick, a band of blue-and-gold terracotta
// (flying fish) under the parapet, tall windows all round, a smaller drum and a shallow dome on top.
static void build_rotunda(MeshB *m, const Building *B) {
    const int N = 28;
    float cx = 0.5f * (B->mn.x + B->mx.x), cz = 0.5f * (B->mn.z + B->mx.z), R = 0.5f * (B->mx.x - B->mn.x);
    float g = B->ground, top = B->mx.y, lo = B->mn.y;
    Color wall = {222, 206, 172, 255}, band = {34, 66, 112, 255}, gold = {214, 170, 70, 255}, glass = {52, 68, 86, 255}, roof = {120, 126, 120, 255};
    V3 ctr = v3(cx, g + 4, cz);
    #define RP(k, r, y) v3(cx + (r) * cosf(6.2831853f * (k) / N), (y), cz + (r) * sinf(6.2831853f * (k) / N))
    for (int k = 0; k < N; k++) {
        mbStyle = WALL_BRICK;
        mb_quad(m, RP(k, R, lo), RP(k + 1, R, lo), RP(k + 1, R, top), RP(k, R, top), wall, ctr);
        mbStyle = 0;
        float a0 = k + 0.22f, a1 = k + 0.78f;                // a tall window in every bay, two storeys
        mbStyle = WALL_GLASS;
        mb_quad(m, RP(a0, R + 0.04f, g + 1.2f), RP(a1, R + 0.04f, g + 1.2f), RP(a1, R + 0.04f, top - 4.2f), RP(a0, R + 0.04f, top - 4.2f), glass, ctr);
        mbStyle = 0;
        mb_quad(m, RP(k, R + 0.08f, top - 3.4f), RP(k + 1, R + 0.08f, top - 3.4f), RP(k + 1, R + 0.08f, top - 1.6f), RP(k, R + 0.08f, top - 1.6f), (k & 1) ? band : scale_col(band, 0.85f), ctr);
        mb_quad(m, RP(k, R + 0.1f, top - 1.6f), RP(k + 1, R + 0.1f, top - 1.6f), RP(k + 1, R + 0.1f, top - 1.35f), RP(k, R + 0.1f, top - 1.35f), gold, ctr);
        mb_quad(m, RP(k, R + 0.1f, top - 3.65f), RP(k + 1, R + 0.1f, top - 3.65f), RP(k + 1, R + 0.1f, top - 3.4f), RP(k, R + 0.1f, top - 3.4f), gold, ctr);
        // The upper drum and its dome.
        float r2 = R * 0.55f;
        mbStyle = WALL_BRICK;
        mb_quad(m, RP(k, r2, top), RP(k + 1, r2, top), RP(k + 1, r2, top + 4.0f), RP(k, r2, top + 4.0f), wall, v3(cx, top + 2, cz));
        mbStyle = 0;
        mb_quad(m, RP(k + 0.25f, r2 + 0.04f, top + 1.2f), RP(k + 0.75f, r2 + 0.04f, top + 1.2f), RP(k + 0.75f, r2 + 0.04f, top + 3.0f), RP(k + 0.25f, r2 + 0.04f, top + 3.0f), glass, v3(cx, top + 2, cz));
        mb_tri(m, RP(k, R, top), RP(k + 1, R, top), RP(k + 1, r2, top), roof, v3(cx, top - 5, cz));
        mb_tri(m, RP(k, R, top), RP(k + 1, r2, top), RP(k, r2, top), roof, v3(cx, top - 5, cz));
        mb_tri(m, RP(k, r2, top + 4.0f), RP(k + 1, r2, top + 4.0f), v3(cx, top + 6.5f, cz), roof, v3(cx, top - 5, cz));
    }
    #undef RP
    // Entrance on the south side: a portal and a lamp either side.
    float zf = cz - R;
    box_shell(m, v3(cx - 4.5f, g, zf - 3.0f), v3(cx + 4.5f, g + 5.2f, zf + 1.0f), wall, wall);
    box_shell(m, v3(cx - 2.2f, g, zf - 3.05f), v3(cx + 2.2f, g + 3.6f, zf - 2.9f), (Color){70, 54, 38, 255}, (Color){70, 54, 38, 255});
    box_shell(m, v3(cx - 4.7f, g + 5.2f, zf - 3.2f), v3(cx + 4.7f, g + 5.8f, zf + 1.0f), gold, gold);
    mbFlat = 1;
    for (int sd = -1; sd <= 1; sd += 2) box_shell(&GLOW, v3(cx + sd * 3.6f - 0.25f, g + 2.6f, zf - 3.4f), v3(cx + sd * 3.6f + 0.25f, g + 3.4f, zf - 3.0f), LAMP, LAMP);
    mbFlat = 0;
    ground_pool(v3(cx, 0, zf - 6.0f), 7.0f, scale_col(LAMP, 0.35f));
}

// A jet bridge from a concourse wall out to an airliner's forward door (f: the way the airliner faces).
static void jet_bridge(MeshB *m, V3 nose, V3 f, float wallDist) {
    Color jb = {170, 174, 180, 255}, dark = {90, 92, 96, 255};
    V3 left = v3(f.z, 0, -f.x);
    float g = nose.y - 0.35f;
    V3 a = vadd(vadd(nose, vscale(f, wallDist)), vscale(left, 6.0f)), b = vadd(vsub(nose, vscale(f, 2.5f)), vscale(left, 6.0f));
    box_shell(m, v3(fminf(a.x, b.x) - 1.3f * fabsf(left.x), g + 3.6f, fminf(a.z, b.z) - 1.3f * fabsf(left.z)),
              v3(fmaxf(a.x, b.x) + 1.3f * fabsf(left.x), g + 6.2f, fmaxf(a.z, b.z) + 1.3f * fabsf(left.z)), jb, jb);
    V3 c = vadd(vsub(nose, vscale(f, 2.5f)), vscale(left, 1.9f)), d = vadd(vsub(nose, vscale(f, 6.5f)), vscale(left, 6.0f));
    box_shell(m, v3(fminf(c.x, d.x), g + 3.4f, fminf(c.z, d.z)), v3(fmaxf(c.x, d.x), g + 6.0f, fmaxf(c.z, d.z)), jb, jb);
    box_shell(m, v3(b.x - 0.6f, g, b.z - 0.6f), v3(b.x + 0.6f, g + 3.6f, b.z + 0.6f), dark, jb);
}

static void build_lga_extras(MeshB *m, const World *w) {
    for (int i = 0; i < w->nplanes; i++) {                  // jet bridges to the airliners at the gates
        const Plane *P = &w->planes[i];
        if (P->kind != AC_AIRLINER || region_at(P->x, P->z) != REG_LGA) continue;
        float px = P->x - rgX, pz = P->z - rgZ;
        jet_bridge(m, v3(px, lth(px, pz), pz), v3(-P->dx, 0, -P->dz), 6.0f);
    }
    const float masts[][2] = {{-55, 221}, {40, 221}, {105, 221}, {250, 218}, {320, 216}, {450, 216}, {510, 290}, {-250, 222}, {-390, 424}, {-300, 300}};
    for (int i = 0; i < (int)(sizeof masts / sizeof masts[0]); i++) flood_mast(m, masts[i][0], masts[i][1]);
    {   // a windsock by the runway crossing
        float x = 664, z = 420, g = lth(x, z);
        Color pole = {120, 124, 130, 255}, sock = {240, 110, 30, 255}, white = {235, 235, 235, 255};
        box_shell(m, v3(x - 0.06f, g, z - 0.06f), v3(x + 0.06f, g + 6.0f, z + 0.06f), pole, pole);
        for (int k = 0; k < 5; k++) {
            float z0 = z + 0.1f + k * 0.62f, r0 = 0.42f - k * 0.06f;
            box_shell(m, v3(x - r0, g + 5.85f - r0, z0), v3(x + r0, g + 5.85f + r0, z0 + 0.62f), k & 1 ? white : sock, k & 1 ? white : sock);
        }
    }
    bseed = 4242u;                                           // cars in the car parks
    const float parks[3][4] = {{-160, -40, 96, 150}, {40, 200, 96, 150}, {280, 440, 96, 150}};
    for (int p = 0; p < 3; p++)
        for (float z0 = parks[p][2] + 0.6f; z0 + 4.6f < parks[p][3]; z0 += 13.0f)
            for (float x = parks[p][0] + 1.6f; x < parks[p][1] - 1.6f; x += 2.6f) {
                if (brnd() < 0.35f) continue;
                float g = lth(x, z0 + 2);
                Color c = scale_col(LIVERY[(int)(brnd() * 6)], 0.6f + 0.5f * brnd());
                if (brnd() < 0.4f) c = (Color){(unsigned char)(170 + 60 * brnd()), (unsigned char)(170 + 60 * brnd()), (unsigned char)(175 + 60 * brnd()), 255};
                box_shell(m, v3(x - 0.85f, g + 0.25f, z0 + 0.3f), v3(x + 0.85f, g + 0.95f, z0 + 4.4f), c, c);
                box_shell(m, v3(x - 0.75f, g + 0.95f, z0 + 1.4f), v3(x + 0.75f, g + 1.45f, z0 + 3.4f), (Color){45, 55, 68, 255}, c);
            }
    // Airfield lighting: runway edges white, thresholds green, taxiway edges blue, approach bars to 13.
    mbFlat = 1;
    #define LIGHT(x, z, col) box_shell(&GLOW, v3((x) - 0.18f, lth(x, z) + 0.05f, (z) - 0.18f), v3((x) + 0.18f, lth(x, z) + 0.4f, (z) + 0.18f), col, col)
    const Color WH = {255, 250, 230, 255}, GR = {60, 255, 120, 255}, BL = {60, 110, 255, 255};
    for (float x = LG_R1_X0 + 2; x <= LG_R1_X1 - 2; x += 30) { LIGHT(x, LG_R1_Z0 + 0.6f, WH); LIGHT(x, LG_R1_Z1 - 0.6f, WH); }
    for (float z = LG_R1_Z0 + 1; z <= LG_R1_Z1 - 1; z += 2.5f) { LIGHT(LG_R1_X0 + 0.6f, z, GR); LIGHT(LG_R1_X1 - 0.6f, z, GR); }
    for (float z = LG_R2_Z0 + 2; z <= LG_R2_Z1 - 2; z += 30) { if (z > LG_R1_Z0 - 2 && z < LG_R1_Z1 + 2) continue; LIGHT(LG_R2_X0 + 0.6f, z, WH); LIGHT(LG_R2_X1 - 0.6f, z, WH); }
    for (float x = LG_R2_X0 + 1; x <= LG_R2_X1 - 1; x += 2.5f) { LIGHT(x, LG_R2_Z0 + 0.6f, GR); LIGHT(x, LG_R2_Z1 - 0.6f, GR); }
    for (float x = LG_TWA_X0 + 2; x <= LG_TWA_X1 - 2; x += 25) { LIGHT(x, LG_TWA_Z0 - 0.6f, BL); LIGHT(x, LG_TWA_Z1 + 0.6f, BL); }
    for (float z = LG_TWB_Z0 + 2; z <= LG_TWA_Z0 - 2; z += 25) { LIGHT(LG_TWB_X0 - 0.6f, z, BL); LIGHT(LG_TWB_X1 + 0.6f, z, BL); }
    for (float x = LG_R1_X0 - 8; x > LG_R1_X0 - 120; x -= 9)
        for (float dz = -4; dz <= 4; dz += 2) LIGHT(x, 0.5f * (LG_R1_Z0 + LG_R1_Z1) + dz, WH);
    #undef LIGHT
    mbFlat = 0;
}

// A 7-segment digit read by a pilot heading north (+z) or south, at (xLeft, z) its lower-left corner.
static void paint_digit_z(MeshB *m, int dgt, float xLeft, float z, int north) {
    static const unsigned char SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    const float W = 7.0f, H = 12.0f, t = 1.2f;
    const float r[7][4] = {{0, W, H - t, H}, {W - t, W, H / 2, H}, {W - t, W, 0, H / 2}, {0, W, 0, t}, {0, t, 0, H / 2}, {0, t, H / 2, H}, {0, W, H / 2 - t / 2, H / 2 + t / 2}};
    Color white = {225, 225, 220, 255};
    for (int sgm = 0; sgm < 7; sgm++) {
        if (!(SEG[dgt] >> sgm & 1)) continue;
        float u0 = r[sgm][0], u1 = r[sgm][1], v0 = r[sgm][2], v1 = r[sgm][3];
        if (north) paint_c(m, xLeft - u1, xLeft - u0, z + v0, z + v1, white);     // heading north, their right is -x
        else paint_c(m, xLeft + u0, xLeft + u1, z - v1, z - v0, white);
    }
}
static void build_markings_lga(MeshB *m) {
    Color white = {225, 225, 220, 255}, yellow = {230, 190, 40, 255};
    // Runway 13/31, along x.
    float zc = 0.5f * (LG_R1_Z0 + LG_R1_Z1);
    paint_c(m, LG_R1_X0 + 1, LG_R1_X1 - 1, LG_R1_Z0 + 1.0f, LG_R1_Z0 + 1.9f, white);
    paint_c(m, LG_R1_X0 + 1, LG_R1_X1 - 1, LG_R1_Z1 - 1.9f, LG_R1_Z1 - 1.0f, white);
    for (float x = LG_R1_X0 + 40; x < LG_R1_X1 - 70; x += 50) if (x + 30 < LG_R2_X0 - 4 || x > LG_R2_X1 + 4) paint_c(m, x, x + 30, zc - 0.45f, zc + 0.45f, white);
    for (int end = 0; end < 2; end++) {
        float x0 = end ? LG_R1_X1 - 33 : LG_R1_X0 + 3;
        for (int b = 0; b < 6; b++) {
            float z = zc + 2.5f + b * 2.4f;
            paint_c(m, x0, x0 + 30, z, z + 1.5f, white);
            paint_c(m, x0, x0 + 30, 2 * zc - z - 1.5f, 2 * zc - z, white);
        }
    }
    paint_digit(m, 1, LG_R1_X0 + 40, zc - 8.0f, 1); paint_digit(m, 3, LG_R1_X0 + 40, zc + 1.0f, 1);   // "13" heading east
    paint_digit(m, 3, LG_R1_X1 - 40, zc + 8.0f, 0); paint_digit(m, 1, LG_R1_X1 - 40, zc - 1.0f, 0);   // "31" heading west
    // Runway 4/22, along z (its paint stops where it crosses 13/31).
    float xc = 0.5f * (LG_R2_X0 + LG_R2_X1);
    for (int sd = 0; sd < 2; sd++) {
        float x0 = sd ? LG_R2_X1 - 1.9f : LG_R2_X0 + 1.0f;
        paint_c(m, x0, x0 + 0.9f, LG_R2_Z0 + 1, LG_R1_Z0 - 1, white);
        paint_c(m, x0, x0 + 0.9f, LG_R1_Z1 + 1, LG_R2_Z1 - 1, white);
    }
    for (float z = LG_R2_Z0 + 40; z < LG_R2_Z1 - 70; z += 50) if (z + 30 < LG_R1_Z0 - 4 || z > LG_R1_Z1 + 4) paint_c(m, xc - 0.45f, xc + 0.45f, z, z + 30, white);
    for (int end = 0; end < 2; end++) {
        float z0 = end ? LG_R2_Z1 - 33 : LG_R2_Z0 + 3;
        for (int b = 0; b < 6; b++) {
            float x = xc + 2.5f + b * 2.4f;
            paint_c(m, x, x + 1.5f, z0, z0 + 30, white);
            paint_c(m, 2 * xc - x - 1.5f, 2 * xc - x, z0, z0 + 30, white);
        }
    }
    paint_digit_z(m, 4, xc + 3.5f, LG_R2_Z0 + 40, 1);                                                  // "4" heading north
    paint_digit_z(m, 2, xc - 8.0f, LG_R2_Z1 - 40, 0); paint_digit_z(m, 2, xc + 1.0f, LG_R2_Z1 - 40, 0);   // "22" heading south
    // Taxiways: centrelines, connectors, holding positions.
    float tz = 0.5f * (LG_TWA_Z0 + LG_TWA_Z1), tx = 0.5f * (LG_TWB_X0 + LG_TWB_X1);
    paint_c(m, LG_TWA_X0 + 2, tx, tz - 0.15f, tz + 0.15f, yellow);
    paint_c(m, tx - 0.15f, tx + 0.15f, LG_TWB_Z0 + 2, tz, yellow);
    const float cx[3] = {-366, 0, 330};
    for (int i = 0; i < 3; i++) {
        paint_c(m, cx[i] - 0.15f, cx[i] + 0.15f, tz, LG_R1_Z0, yellow);
        paint_c(m, cx[i] - 5.5f, cx[i] + 5.5f, LG_R1_Z0 - 6.0f, LG_R1_Z0 - 5.7f, yellow);
        paint_c(m, cx[i] - 5.5f, cx[i] + 5.5f, LG_R1_Z0 - 5.2f, LG_R1_Z0 - 4.9f, yellow);
    }
    const float cz[2] = {130, 306};
    for (int i = 0; i < 2; i++) {
        paint_c(m, tx, LG_R2_X0, cz[i] - 0.15f, cz[i] + 0.15f, yellow);
        paint_c(m, LG_R2_X0 - 6.0f, LG_R2_X0 - 5.7f, cz[i] - 5.5f, cz[i] + 5.5f, yellow);
        paint_c(m, LG_R2_X0 - 5.2f, LG_R2_X0 - 4.9f, cz[i] - 5.5f, cz[i] + 5.5f, yellow);
    }
    paint_c(m, LG_APRON_X0, LG_APRON_X1, LG_APRON_Z1 - 0.6f, LG_APRON_Z1 - 0.3f, yellow);   // apron edge
    for (int g = 0; g < LG_NGATES; g++) {                     // lead-in lines and stop bars at the gates
        float nx = LG_GATES[g][0], nz = LG_GATES[g][1], d = LG_GATES[g][2];
        float a = nx + d * 1.0f, b = nx + d * 48.0f;
        paint_c(m, fminf(a, b), fmaxf(a, b), nz - 0.15f, nz + 0.15f, yellow);
        paint_c(m, nx - d * 0.8f - 0.15f, nx - d * 0.8f + 0.15f, nz - 2.0f, nz + 2.0f, yellow);
    }
    const float parks[3][4] = {{-160, -40, 96, 150}, {40, 200, 96, 150}, {280, 440, 96, 150}};
    for (int p = 0; p < 3; p++)                               // car-park bays
        for (float z0 = parks[p][2] + 0.3f; z0 + 5.0f < parks[p][3]; z0 += 13.0f)
            for (float x = parks[p][0] + 0.3f; x < parks[p][1]; x += 2.6f) paint_c(m, x, x + 0.12f, z0, z0 + 5.0f, white);
}

// Lamps along the frontage road, the access roads, and the streets of Queens.
static void place_lamps_lga(MeshB *m, const World *w) {
    for (float x = -455; x < 490; x += 20) if (lamp_spot_ok(w, x, LG_FRONT_Z0 - 0.7f)) street_lamp(m, x, LG_FRONT_Z0 - 0.7f, 0, 1);
    for (float z = 20; z < LG_FRONT_Z0 - 4; z += 22) {
        if (lamp_spot_ok(w, -214.7f, z)) street_lamp(m, -214.7f, z, 1, 0);
        if (lamp_spot_ok(w, 494.7f, z + 11)) street_lamp(m, 494.7f, z + 11, -1, 0);
    }
    for (float x = -400; x < 420; x += 26) {
        if (lamp_spot_ok(w, x, -61.3f)) street_lamp(m, x, -61.3f, 0, 1);
        if (lamp_spot_ok(w, x + 13, -50.7f)) street_lamp(m, x + 13, -50.7f, 0, -1);
    }
}

// ------------------------------------------------------------- New York ----
// Buildings here are plain boxes whose walls carry a facade style for the city shader (render.c), so a
// 150 m tower is a few dozen triangles. Tall ones step back as they rise; roofs get cornices,
// mechanical floors, masts and water tanks; street level gets canopies, awnings and shop-light.
static int cityMap;                             // the map build_city is working on
static void mb_blob(MeshB *m, V3 ctr, float rx, float ry, Color col, unsigned seed);

static void ny_box(MeshB *m, V3 mn, V3 mx, Color wall, Color roof, int style) {
    mbStyle = style; box_shell(m, mn, mx, wall, roof); mbStyle = 0;
}
// A rooftop water tank: timber staves on a steel frame, conical cap.
static void ny_tank(MeshB *m, float x, float y, float z) {
    Color steel = {70, 72, 76, 255}, wood = {112, 80, 54, 255}, cap = {58, 54, 50, 255};
    for (int i = 0; i < 4; i++) {
        float lx = x + (i & 1 ? 1.0f : -1.0f), lz = z + (i & 2 ? 1.0f : -1.0f);
        box_shell(m, v3(lx - 0.08f, y, lz - 0.08f), v3(lx + 0.08f, y + 2.2f, lz + 0.08f), steel, steel);
    }
    V3 c = v3(x, y + 3.6f, z);
    for (int k = 0; k < 10; k++) {
        float a0 = k * 0.628318f, a1 = (k + 1) * 0.628318f, r = 1.55f;
        V3 p0 = v3(x + cosf(a0) * r, y + 2.2f, z + sinf(a0) * r), p1 = v3(x + cosf(a1) * r, y + 2.2f, z + sinf(a1) * r);
        V3 q0 = vadd(p0, v3(0, 2.8f, 0)), q1 = vadd(p1, v3(0, 2.8f, 0));
        mb_quad(m, p0, p1, q1, q0, k & 1 ? wood : scale_col(wood, 0.9f), c);
        mb_tri(m, q0, q1, v3(x, y + 6.0f, z), cap, c);
        mb_tri(m, p0, p1, v3(x, y + 2.2f, z), cap, v3(x, y + 9, z));
    }
}

static void build_ny_building(MeshB *m, const Building *B) {
    bseed = B->seed;
    float g = B->ground, H = B->mx.y - g, top = B->mx.y;
    V3 mn = B->mn, mx = B->mx;
    float u = brnd();
    int style = B->kind == BLD_TOWER ? (u < 0.34f ? 1 : u < 0.52f ? 4 : u < 0.68f ? 6 : u < 0.86f ? 3 : 5)
                                     : (u < 0.55f ? 2 : u < 0.85f ? 3 : 5);
    static const Color PAL[7][3] = {{{0}},
        {{96, 108, 122, 255}, {84, 96, 112, 255}, {112, 120, 130, 255}},        // steel-framed glass
        {{142, 76, 58, 255}, {118, 66, 52, 255}, {176, 150, 118, 255}},         // brick: red, brown, buff
        {{198, 190, 172, 255}, {176, 170, 158, 255}, {206, 200, 190, 255}},     // limestone
        {{58, 56, 56, 255}, {42, 46, 52, 255}, {86, 70, 54, 255}},              // dark metal, bronze
        {{152, 152, 148, 255}, {168, 164, 156, 255}, {134, 136, 138, 255}},     // concrete
        {{70, 98, 94, 255}, {64, 86, 96, 255}, {92, 104, 92, 255}}};            // green glass
    Color wall = PAL[style][(int)(brnd() * 3) % 3];
    Color trim = style == 2 ? (Color){196, 188, 172, 255} : scale_col(wall, style == 3 ? 0.86f : 1.18f), roofc = {74, 74, 78, 255};
    // Tiers: tall buildings step back (never below 52 m, so the screens around the square stay on a wall).
    float wd = mx.x - mn.x, dp = mx.z - mn.z;
    float h1 = H, h2 = H, in1 = 0, in2 = 0;
    if (H > 75 && brnd() < 0.75f) {
        h1 = fmaxf(52.0f, H * (0.48f + 0.26f * brnd()));
        in1 = fminf(1.5f + 2.2f * brnd(), fminf(wd, dp) * 0.5f - 3.5f);
        if (in1 < 1.0f) { in1 = 0; h1 = H; }
        else if (H > 115 && brnd() < 0.7f) {
            h2 = h1 + (H - h1) * (0.45f + 0.3f * brnd());
            in2 = fminf(in1 + 1.5f + 1.8f * brnd(), fminf(wd, dp) * 0.5f - 2.5f);
            if (in2 < in1 + 0.8f) { in2 = in1; h2 = H; }
        }
    }
    ny_box(m, mn, v3(mx.x, g + h1, mx.z), wall, roofc, style);
    if (h1 < H) {
        box_shell(m, v3(mn.x - 0.25f, g + h1 - 0.5f, mn.z - 0.25f), v3(mx.x + 0.25f, g + h1 + 0.25f, mx.z + 0.25f), trim, roofc);
        ny_box(m, v3(mn.x + in1, g + h1, mn.z + in1), v3(mx.x - in1, g + h2, mx.z - in1), wall, roofc, style);
        if (h2 < H) {
            box_shell(m, v3(mn.x + in1 - 0.2f, g + h2 - 0.4f, mn.z + in1 - 0.2f), v3(mx.x - in1 + 0.2f, g + h2 + 0.2f, mx.z - in1 + 0.2f), trim, roofc);
            ny_box(m, v3(mn.x + in2, g + h2, mn.z + in2), v3(mx.x - in2, top, mx.z - in2), wall, roofc, style);
        }
    }
    float in = h2 < H ? in2 : in1;                  // inset of the top tier
    V3 tn = v3(mn.x + in, top, mn.z + in), tx = v3(mx.x - in, top, mx.z - in);
    // Cornice, and a band over the shopfronts.
    box_shell(m, v3(tn.x - 0.3f, top - 0.3f, tn.z - 0.3f), v3(tx.x + 0.3f, top + 0.6f, tx.z + 0.3f), trim, roofc);
    box_shell(m, v3(mn.x - 0.14f, g + 5.15f, mn.z - 0.14f), v3(mx.x + 0.14f, g + 5.5f, mx.z + 0.14f), style == 1 || style == 4 || style == 6 ? (Color){46, 48, 52, 255} : trim, roofc);
    // Rooftop: mechanical floor, then a mast on the tall ones or a water tank on the masonry ones.
    float cx = 0.5f * (tn.x + tx.x), cz = 0.5f * (tn.z + tx.z), tw = tx.x - tn.x, td = tx.z - tn.z, ry = top + 0.6f;
    if (tw > 7 && td > 7) {
        float mh = 3.0f + 3.0f * brnd(), k = 0.22f + 0.12f * brnd();
        box_shell(m, v3(tn.x + tw * k, ry, tn.z + td * k), v3(tx.x - tw * k, ry + mh, tx.z - td * k), (Color){128, 130, 134, 255}, roofc);
        if (H > 110 && brnd() < 0.65f) {            // stepped crown and a mast with an aircraft warning light
            box_shell(m, v3(cx - tw * 0.12f, ry + mh, cz - td * 0.12f), v3(cx + tw * 0.12f, ry + mh + 5.0f, cz + td * 0.12f), trim, roofc);
            float sh = 14.0f + 22.0f * brnd();
            box_shell(m, v3(cx - 0.3f, ry + mh + 5.0f, cz - 0.3f), v3(cx + 0.3f, ry + mh + 5.0f + sh, cz + 0.3f), (Color){150, 152, 156, 255}, roofc);
            mbFlat = 1; box_shell(&GLOW, v3(cx - 0.35f, ry + mh + 5.0f + sh, cz - 0.35f), v3(cx + 0.35f, ry + mh + 5.7f + sh, cz + 0.35f), (Color){255, 40, 30, 255}, (Color){255, 40, 30, 255}); mbFlat = 0;
        } else if ((style == 2 || style == 3) && H < 85) ny_tank(m, tn.x + tw * 0.2f, ry, tn.z + td * 0.2f);
        else if (brnd() < 0.5f) box_shell(m, v3(tx.x - tw * 0.2f - 1.5f, ry, tx.z - td * 0.2f - 1.2f), v3(tx.x - tw * 0.2f, ry + 1.6f, tx.z - td * 0.2f), (Color){150, 152, 156, 255}, (Color){110, 112, 116, 255});
    }
    // Street level on the front: entrance canopy, awnings on the masonry buildings, light spilling out.
    V3 o, a, n; float len;
    facade(B, B->front, &o, &a, &n, &len);
    V3 mid = vadd(o, vscale(a, len * 0.5f));
    V3 c0 = vadd(vadd(mid, vscale(a, -2.0f)), v3(0, g + 3.9f, 0)), c1 = vadd(vadd(mid, vscale(a, 2.0f)), vscale(n, 2.2f));
    box_shell(m, v3(fminf(c0.x, c1.x), g + 3.9f, fminf(c0.z, c1.z)), v3(fmaxf(c0.x, c1.x), g + 4.15f, fmaxf(c0.z, c1.z)), (Color){40, 42, 46, 255}, (Color){60, 62, 66, 255});
    wall_lamp(m, B, B->front, len * 0.5f, 4.6f);
    if (style == 2 || style == 3)
        for (float uu = 1.0f; uu + 3.6f < len - 1.0f; uu += 4.5f) {
            if (fabsf(uu + 1.8f - len * 0.5f) < 3.6f || brnd() < 0.35f) continue;
            Color ac = SIGNS[(int)(brnd() * 5) % 5];
            ac.a = 255;
            V3 p0 = vadd(vadd(o, vscale(a, uu)), vadd(vscale(n, 0.05f), v3(0, g + 3.75f, 0))), p1 = vadd(p0, vscale(a, 3.6f));
            V3 p2 = vadd(vadd(p1, vscale(n, 1.3f)), v3(0, -0.6f, 0)), p3 = vadd(vadd(p0, vscale(n, 1.3f)), v3(0, -0.6f, 0));
            mb_quad(m, p0, p1, p2, p3, ac, v3(mid.x, g - 20, mid.z));
            mb_quad(m, p3, p2, vadd(p2, v3(0, -0.25f, 0)), vadd(p3, v3(0, -0.25f, 0)), scale_col(ac, 0.8f), vsub(mid, vscale(n, 5)));
        }
    for (float uu = 4.0f; uu < len - 2.0f; uu += 9.0f) ground_pool(vadd(vadd(o, vscale(a, uu)), vscale(n, 2.0f)), 3.6f, scale_col(WARM, 0.16f));
}

// Blocks of the street grid (the same lists physics.c fills with buildings).
static const float NYBX[12][2] = {{-299, -279}, {-266, -224}, {-212, -170}, {-158, -116}, {-103, -60}, {-48, -8}, {8, 48}, {60, 103}, {116, 158}, {170, 212}, {224, 266}, {279, 299}};
static const float NYBZ[10][2] = {{14, 44}, {50, 72}, {78, 100}, {106, 124}, {132, 156}, {162, 186}, {192, 216}, {222, 246}, {252, 276}, {283, 299}};
#define NY_WALK 3.2f                            // pavement width between kerb and building line

static float nyh(float a, float b) { float s = sinf(a * 12.9898f + b * 78.233f) * 43758.5453f; return s - floorf(s); }
static int ny_walk_ok(const World *w, float x, float z) {       // on the pavement: not road, plaza, Broadway or a building
    return lroad(x, z) == 0 && broadway_dist(x, z) > BW_HALF + 1.0f && !world_point_solid(w, v3(x, 1.0f, z));
}
// One piece of street furniture at (x, z); `ax`/`az` point along the kerb.
static void ny_item(MeshB *m, int kind, float x, float z, float ax, float az, float h) {
    float g = lth(x, z);
    switch (kind) {
    case 0: {                                   // fire hydrant
        Color c = h < 0.5f ? (Color){176, 40, 32, 255} : (Color){190, 150, 30, 255};
        box_shell(m, v3(x - 0.12f, g, z - 0.12f), v3(x + 0.12f, g + 0.62f, z + 0.12f), c, c);
        box_shell(m, v3(x - 0.2f, g + 0.36f, z - 0.07f), v3(x + 0.2f, g + 0.5f, z + 0.07f), c, c);
        box_shell(m, v3(x - 0.15f, g + 0.62f, z - 0.15f), v3(x + 0.15f, g + 0.72f, z + 0.15f), scale_col(c, 0.8f), scale_col(c, 0.8f));
    } break;
    case 1: {                                   // litter bin
        Color c = {36, 62, 44, 255};
        box_shell(m, v3(x - 0.3f, g, z - 0.3f), v3(x + 0.3f, g + 0.95f, z + 0.3f), c, (Color){20, 20, 22, 255});
    } break;
    case 2: {                                   // a row of newspaper boxes
        static const Color nb[4] = {{196, 40, 36, 255}, {30, 80, 170, 255}, {230, 190, 40, 255}, {40, 130, 80, 255}};
        for (int k = 0; k < 3; k++) {
            float px = x + ax * (k - 1) * 0.55f, pz = z + az * (k - 1) * 0.55f;
            Color c = nb[(int)(h * 40 + k) % 4];
            box_shell(m, v3(px - 0.22f, g + 0.25f, pz - 0.22f), v3(px + 0.22f, g + 1.15f, pz + 0.22f), c, scale_col(c, 0.8f));
            box_shell(m, v3(px - 0.05f, g, pz - 0.05f), v3(px + 0.05f, g + 0.25f, pz + 0.05f), (Color){40, 40, 44, 255}, (Color){40, 40, 44, 255});
        }
    } break;
    case 3: {                                   // mailbox
        Color c = {28, 58, 128, 255};
        box_shell(m, v3(x - 0.28f, g + 0.15f, z - 0.28f), v3(x + 0.28f, g + 1.2f, z + 0.28f), c, scale_col(c, 1.2f));
    } break;
    case 4: {                                   // street tree in a pit
        Color bark = {74, 62, 52, 255};
        box_shell(m, v3(x - 0.7f, g, z - 0.7f), v3(x + 0.7f, g + 0.06f, z + 0.7f), (Color){60, 50, 42, 255}, (Color){66, 54, 44, 255});
        box_shell(m, v3(x - 0.11f, g, z - 0.11f), v3(x + 0.11f, g + 3.0f, z + 0.11f), bark, bark);
        mb_blob(m, v3(x, g + 4.6f, z), 1.9f, 2.0f, (Color){(unsigned char)(70 + 30 * h), (unsigned char)(118 + 30 * h), 62, 255}, (unsigned)(h * 99991));
    } break;
    case 5: {                                   // parking sign on a pole
        box_shell(m, v3(x - 0.03f, g, z - 0.03f), v3(x + 0.03f, g + 2.6f, z + 0.03f), (Color){120, 122, 126, 255}, (Color){120, 122, 126, 255});
        V3 c0 = v3(x - fabsf(ax) * 0.22f - 0.02f, g + 2.0f, z - fabsf(az) * 0.22f - 0.02f), c1 = v3(x + fabsf(ax) * 0.22f + 0.02f, g + 2.6f, z + fabsf(az) * 0.22f + 0.02f);
        box_shell(m, c0, c1, h < 0.5f ? (Color){200, 40, 36, 255} : (Color){36, 110, 60, 255}, (Color){220, 220, 220, 255});
    } break;
    default: {                                  // steam stack: the orange-and-white chimney over a leaking main
        for (int k = 0; k < 6; k++) {
            Color c = k & 1 ? (Color){236, 236, 232, 255} : (Color){232, 104, 28, 255};
            box_shell(m, v3(x - 0.22f, g + k * 0.5f, z - 0.22f), v3(x + 0.22f, g + (k + 1) * 0.5f, z + 0.22f), c, c);
        }
    } break;
    }
}

// Steam: stacks standing in the road and manholes that breathe.
#define NY_VENTS 10
static const float NY_VENT[NY_VENTS][3] = {{-5.5f, 34, 1}, {6.0f, 62, 0}, {-50.5f, 90, 1}, {57.5f, 58, 0}, {22, 47, 0}, {-30, 75, 0}, {-6.0f, 118, 1}, {40, 103, 0}, {112, 66, 1}, {-108, 96, 0}};

static void build_ny_street(MeshB *m, const World *w) {
    // Kerb line and furniture round every block.
    for (int i = 0; i < 12; i++)
        for (int j = 0; j < 10; j++) {
            float x0 = NYBX[i][0], x1 = NYBX[i][1], z0 = NYBZ[j][0], z1 = NYBZ[j][1];
            for (int e = 0; e < 4; e++) {
                int alongX = e < 2;
                float len = alongX ? x1 - x0 : z1 - z0;
                for (float t = 5.0f + 6.0f * nyh(i * 7.1f + e, j * 3.3f); t < len - 4.0f; t += 7.0f + 6.0f * nyh(t, i + j * 13.0f + e)) {
                    float off = 0.75f;          // from the kerb
                    float x = alongX ? x0 + t : (e == 2 ? x0 + off : x1 - off), z = alongX ? (e == 0 ? z0 + off : z1 - off) : z0 + t;
                    if (!ny_walk_ok(w, x, z)) continue;
                    float h = nyh(x * 0.37f, z * 0.73f), h2 = nyh(x * 1.7f + 3.0f, z * 0.21f);
                    int kind = h < 0.30f ? 4 : h < 0.42f ? 0 : h < 0.58f ? 1 : h < 0.68f ? 2 : h < 0.76f ? 3 : h < 0.90f ? 5 : -1;
                    if (kind < 0) continue;
                    if (kind == 4 && fabsf(x - TS_X) < 70 && fabsf(z - TS_Z) < 45) kind = 1;       // no trees in the square itself
                    ny_item(m, kind, x, z, alongX ? 1.0f : 0.0f, alongX ? 0.0f : 1.0f, h2);
                }
            }
        }
    for (int k = 0; k < NY_VENTS; k++) if (NY_VENT[k][2] > 0.5f) ny_item(m, 6, NY_VENT[k][0], NY_VENT[k][1], 1, 0, 0);
    // Subway entrances by the square: green railings round a stairwell, a globe lamp on each newel.
    const float sub[3][3] = {{-11.5f, 55.5f, 1}, {11.5f, 82.5f, -1}, {-51.5f, 54.0f, 1}};
    for (int k = 0; k < 3; k++) {
        float x = sub[k][0], z = sub[k][1], g = lth(x, z);
        Color grn = {30, 84, 58, 255}, dark = {22, 22, 24, 255};
        if (!ny_walk_ok(w, x, z)) continue;
        box_shell(m, v3(x - 0.75f, g + 0.01f, z - 2.2f), v3(x + 0.75f, g + 0.03f, z + 2.2f), dark, dark);
        box_shell(m, v3(x - 0.85f, g, z - 2.3f), v3(x - 0.75f, g + 1.1f, z + 2.3f), grn, grn);
        box_shell(m, v3(x + 0.75f, g, z - 2.3f), v3(x + 0.85f, g + 1.1f, z + 2.3f), grn, grn);
        float zb = z + sub[k][2] * 2.25f;
        box_shell(m, v3(x - 0.85f, g, zb - 0.05f), v3(x + 0.85f, g + 1.1f, zb + 0.05f), grn, grn);
        for (int sd = -1; sd <= 1; sd += 2) {
            float px = x + sd * 0.8f, pz = z - sub[k][2] * 2.3f;
            box_shell(m, v3(px - 0.06f, g, pz - 0.06f), v3(px + 0.06f, g + 2.5f, pz + 0.06f), grn, grn);
            mbFlat = 1; box_shell(&GLOW, v3(px - 0.17f, g + 2.5f, pz - 0.17f), v3(px + 0.17f, g + 2.84f, pz + 0.17f), sd < 0 ? (Color){90, 255, 130, 255} : (Color){255, 240, 210, 255}, (Color){255, 240, 210, 255}); mbFlat = 0;
        }
    }
}

// Kerbs, manholes and steam grates painted on the roads.
static void build_ny_paint(MeshB *m) {
    Color kerb = {168, 166, 160, 255}, iron = {40, 40, 42, 255};
    for (int i = 0; i < 12; i++)
        for (int j = 0; j < 10; j++) {
            float x0 = NYBX[i][0], x1 = NYBX[i][1], z0 = NYBZ[j][0], z1 = NYBZ[j][1];
            paint_c(m, x0, x1, z0, z0 + 0.18f, kerb); paint_c(m, x0, x1, z1 - 0.18f, z1, kerb);
            paint_c(m, x0, x0 + 0.18f, z0, z1, kerb); paint_c(m, x1 - 0.18f, x1, z0, z1, kerb);
        }
    for (int a = 0; a < NY_NAV; a++)
        for (float z = 20; z < NY_GRID_Z - 6; z += 23) {
            float x = NY_AV[a][0] + (nyh(a, z) - 0.5f) * NY_AV[a][1];
            if (lroad(x, z) != 2) continue;
            paint_c(m, x - 0.42f, x + 0.42f, z - 0.42f, z + 0.42f, iron);
            paint_c(m, x - 0.30f, x + 0.30f, z - 0.30f, z + 0.30f, (Color){58, 58, 60, 255});
        }
    for (int k = 0; k < NY_VENTS; k++) {
        float x = NY_VENT[k][0], z = NY_VENT[k][1];
        paint_c(m, x - 0.5f, x + 0.5f, z - 0.5f, z + 0.5f, iron);
    }
}

static void build_building(MeshB *m, const Building *B) {
    if (B->kind == BLD_STEPS) { build_steps(m, B); return; }
    if (B->kind == BLD_WEDGE) { build_wedge(m, B); return; }
    if (B->kind == BLD_TERMINAL) { build_terminal(m, B); return; }
    if (B->kind == BLD_ATC) { build_atc(m, B); return; }
    if (B->kind == BLD_HANGAR) { build_hangar(m, B); return; }
    if (B->kind == BLD_CONCOURSE) { build_concourse(m, B); return; }
    if (B->kind == BLD_ROTUNDA) { build_rotunda(m, B); return; }
    if (cityMap == MAP_NEWYORK && (B->kind == BLD_TOWER || B->kind == BLD_APARTMENT || B->kind == BLD_SHOP)) { build_ny_building(m, B); return; }
    bseed = B->seed;
    int city = B->kind == BLD_APARTMENT || B->kind == BLD_TOWER;
    Color wall = B->kind == BLD_HOUSE ? WALLS_HOUSE[(int)(brnd() * 6)] : WALLS_CITY[(int)(brnd() * 6)];
    if (B->kind == BLD_WAREHOUSE) wall = (Color){160 + (int)(brnd() * 30), 162, 158, 255};
    if (B->kind == BLD_TOWER) wall = (Color){110, 124, 140, 255};
    Color roof = ROOFS[(int)(brnd() * 4)];
    Color glass = {48, 62, 80, 255}, glassLit = {92, 118, 140, 255}, frame = {70, 70, 72, 255};
    float H = B->mx.y - B->ground;                  // wall height above the street

    // What it is built of. Drawn from the seed on its own, so the rest of the building stays as it was.
    static const Color BRICKS[] = {{160, 84, 66, 255}, {142, 74, 58, 255}, {178, 112, 84, 255}, {192, 162, 124, 255}, {126, 76, 64, 255}};
    unsigned ms = B->seed * 2654435761u; ms ^= ms >> 15; ms *= 0x2c1b3c6du; ms ^= ms >> 12;
    float mr = (ms & 0xffff) / 65536.0f;
    Color brick = BRICKS[(ms >> 20) % 5];
    int wmat = WALL_STUCCO, rmat = roof.r > 95 ? WALL_TILE : WALL_SLATE;
    Color trim = {236, 232, 224, 255};
    switch (B->kind) {
        case BLD_HOUSE: wmat = mr < 0.42f ? WALL_BRICK : mr < 0.72f ? WALL_SIDING : WALL_STUCCO; break;
        case BLD_SHOP: wmat = cityMap == MAP_AIRPORT || mr < 0.55f ? WALL_BRICK : WALL_STUCCO; if (cityMap == MAP_AIRPORT) brick = BRICKS[0]; break;
        case BLD_APARTMENT: wmat = mr < 0.6f ? WALL_BRICK : WALL_CONCRETE; break;
        case BLD_TOWER: wmat = WALL_CONCRETE; break;
        case BLD_WAREHOUSE: wmat = mr < 0.3f ? WALL_BRICK : WALL_METAL; rmat = WALL_METAL; break;
    }
    if (wmat == WALL_BRICK) { wall = brick; trim = (Color){212, 206, 194, 255}; }
    int homes = B->kind == BLD_HOUSE || B->kind == BLD_APARTMENT;
    winTrim = homes ? trim : (Color){0};
    winBars = B->kind == BLD_HOUSE;

    box_mat(m, B->mn, B->mx, wall, city || B->kind == BLD_SHOP ? (Color){96, 96, 100, 255} : roof, wmat);
    if (homes || B->kind == BLD_SHOP)               // a concrete footing, down into the slope
        for (int s = 0; s < 4; s++) {
            V3 o, a, n; float len;
            facade(B, s, &o, &a, &n, &len);
            facade_mat(m, B, s, -0.03f, B->mn.y - B->ground, len + 0.06f, B->ground - B->mn.y + 0.35f, 0.03f, (Color){146, 144, 138, 255}, WALL_CONCRETE);
        }

    for (int s = 0; s < 4; s++) {
        V3 o, a, n; float len;
        facade(B, s, &o, &a, &n, &len);
        int front = s == B->front;
        switch (B->kind) {
        case BLD_TOWER: {                           // curtain wall: tall glass bands between slab edges
            int nc = (int)(len / 2.0f);
            float sp = len / nc;
            for (float y = 0.6f; y + 3.0f < H; y += 3.4f)
                for (int i = 0; i < nc; i++)
                    window(m, B, s, i * sp + 0.12f, y, sp - 0.24f, 2.6f, 0.22f, brnd() < 0.2f ? glassLit : glass);
            if (front) { facade_rect(m, B, s, len * 0.5f - 2.0f, 0.0f, 4.0f, 3.0f, 0.06f, frame); wall_lamp(m, B, s, len * 0.5f, 3.4f); }
        } break;
        case BLD_APARTMENT: case BLD_HOUSE: {
            int floors = B->kind == BLD_HOUSE ? 2 : (int)((H - 0.8f) / 3.2f);
            float fh = B->kind == BLD_HOUSE ? 2.8f : 3.2f;
            float ww = B->kind == BLD_HOUSE ? 1.1f : 1.4f, wh = B->kind == BLD_HOUSE ? 1.3f : 1.6f;
            int nc = (int)((len - 1.5f) / (B->kind == BLD_HOUSE ? 2.8f : 3.0f));
            if (nc < 1) nc = 1;
            float sp = len / nc;
            for (int f = 0; f < floors; f++)
                for (int i = 0; i < nc; i++) {
                    if (front && f == 0 && i == nc / 2) continue;           // the door goes here
                    float y = 0.9f + f * fh;
                    window(m, B, s, i * sp + (sp - ww) * 0.5f, y, ww, wh, 0.25f, brnd() < 0.15f ? glassLit : glass);
                }
            if (front) {
                float u = (nc / 2) * sp + sp * 0.5f;
                facade_rect(m, B, s, u - 0.72f, 0.0f, 1.44f, 2.32f, 0.045f, trim);
                facade_mat(m, B, s, u - 0.6f, 0.0f, 1.2f, 2.2f, 0.06f, (Color){104, 66, 42, 255}, WALL_PLANK);
                wall_lamp(m, B, s, B->kind == BLD_HOUSE ? u + 1.1f : u, B->kind == BLD_HOUSE ? 2.3f : 3.0f);
            }
        } break;
        case BLD_SHOP:
            if (front && cityMap == MAP_AIRPORT) {  // the airfield fire station: a row of red appliance doors
                int nb = (int)((len - 2.0f) / 5.2f);
                float sp = (len - 2.0f) / nb;
                for (int i = 0; i < nb; i++) {
                    float u = 1.0f + i * sp + (sp - 4.2f) * 0.5f;
                    facade_rect(m, B, s, u - 0.15f, 0.0f, 4.5f, 4.75f, 0.03f, trim);
                    facade_mat(m, B, s, u, 0.0f, 4.2f, 4.6f, 0.05f, (Color){176, 38, 32, 255}, WALL_METAL);
                    facade_mat(m, B, s, u + 0.5f, 2.6f, 3.2f, 0.8f, 0.07f, glass, WALL_GLASS);
                    wall_lamp(m, B, s, u + 2.1f, 5.4f);
                }
                facade_rect(m, B, s, 0.4f, H - 1.5f, len - 0.8f, 0.8f, 0.06f, (Color){232, 228, 220, 255});
            } else if (front) {                     // shopfront, sign band, door
                glowK = 0.42f; window(m, B, s, 0.8f, 0.5f, len - 1.6f, 2.5f, 0.75f, glass); glowK = 1.0f;
                wall_lamp(m, B, s, len * 0.5f, 3.3f);
                facade_rect(m, B, s, 0.4f, H - 1.4f, len - 0.8f, 0.9f, 0.06f, SIGNS[(int)(brnd() * 5)]);
                facade_rect(m, B, s, len * 0.5f - 0.8f, 0.0f, 1.6f, 2.4f, 0.07f, frame);
            } else if (len > 6) {
                for (float u = 2.0f; u + 1.2f < len - 1.0f; u += 4.0f) facade_mat(m, B, s, u, 2.0f, 1.2f, 1.0f, 0.04f, glass, WALL_GLASS);
            }
            break;
        case BLD_WAREHOUSE:
            if (front)
                for (float u = 2.0f; u + 4.0f < len - 1.0f; u += 6.0f) {
                    facade_mat(m, B, s, u, 0.0f, 4.0f, 4.5f, 0.04f, (Color){58, 62, 68, 255}, WALL_METAL);
                    for (float y = 0.5f; y < 4.4f; y += 0.5f) facade_rect(m, B, s, u, y, 4.0f, 0.04f, 0.05f, (Color){40, 42, 46, 255});
                    wall_lamp(m, B, s, u + 2.0f, 5.3f);
                }
            for (float u = 1.5f; u + 3.0f < len - 1.0f; u += 4.5f) facade_mat(m, B, s, u, H - 1.6f, 3.0f, 0.8f, 0.04f, glass, WALL_GLASS);
            break;
        }
    }
    winTrim = (Color){0}; winBars = 0;

    // Roofs.
    V3 mn = B->mn, mx = B->mx;
    if (B->roof > 0) {                              // gable, ridge along the long side, with eaves
        float e = 0.45f, wt = mx.y - 0.15f, rt = mx.y + B->roof;
        V3 ref = v3((mn.x + mx.x) * 0.5f, mx.y - 1.0f, (mn.z + mx.z) * 0.5f);
        if (mx.x - mn.x >= mx.z - mn.z) {
            float cz = (mn.z + mx.z) * 0.5f;
            mbStyle = rmat;
            mb_quad(m, v3(mn.x - e, wt, mn.z - e), v3(mx.x + e, wt, mn.z - e), v3(mx.x + e, rt, cz), v3(mn.x - e, rt, cz), roof, ref);
            mb_quad(m, v3(mn.x - e, wt, mx.z + e), v3(mx.x + e, wt, mx.z + e), v3(mx.x + e, rt, cz), v3(mn.x - e, rt, cz), roof, ref);
            mbStyle = wmat;
            mb_tri(m, v3(mn.x, mx.y, mn.z), v3(mn.x, mx.y, mx.z), v3(mn.x, rt, cz), wall, ref);
            mb_tri(m, v3(mx.x, mx.y, mn.z), v3(mx.x, mx.y, mx.z), v3(mx.x, rt, cz), wall, ref);
            mbStyle = 0;
        } else {
            float cx = (mn.x + mx.x) * 0.5f;
            mbStyle = rmat;
            mb_quad(m, v3(mn.x - e, wt, mn.z - e), v3(mn.x - e, wt, mx.z + e), v3(cx, rt, mx.z + e), v3(cx, rt, mn.z - e), roof, ref);
            mb_quad(m, v3(mx.x + e, wt, mn.z - e), v3(mx.x + e, wt, mx.z + e), v3(cx, rt, mx.z + e), v3(cx, rt, mn.z - e), roof, ref);
            mbStyle = wmat;
            mb_tri(m, v3(mn.x, mx.y, mn.z), v3(mx.x, mx.y, mn.z), v3(cx, rt, mn.z), wall, ref);
            mb_tri(m, v3(mn.x, mx.y, mx.z), v3(mx.x, mx.y, mx.z), v3(cx, rt, mx.z), wall, ref);
            mbStyle = 0;
        }
        if (B->kind == BLD_HOUSE && brnd() < 0.7f) {    // chimney
            float x = lerpf(mn.x + 1.5f, mx.x - 1.5f, brnd()), z = lerpf(mn.z + 1.5f, mx.z - 1.5f, brnd());
            box_mat(m, v3(x - 0.35f, mx.y, z - 0.35f), v3(x + 0.35f, rt + 0.6f, z + 0.35f), (Color){150, 80, 64, 255}, (Color){60, 50, 48, 255}, WALL_BRICK);
        }
    } else {                                        // flat: parapet and rooftop plant
        Color pc = {(unsigned char)(wall.r * 0.85f), (unsigned char)(wall.g * 0.85f), (unsigned char)(wall.b * 0.85f), 255};
        float t = 0.3f, py = mx.y + 0.6f;
        box_mat(m, v3(mn.x, mx.y, mn.z), v3(mx.x, py, mn.z + t), pc, pc, wmat);
        box_mat(m, v3(mn.x, mx.y, mx.z - t), v3(mx.x, py, mx.z), pc, pc, wmat);
        box_mat(m, v3(mn.x, mx.y, mn.z), v3(mn.x + t, py, mx.z), pc, pc, wmat);
        box_mat(m, v3(mx.x - t, mx.y, mn.z), v3(mx.x, py, mx.z), pc, pc, wmat);
        if (city || B->kind == BLD_WAREHOUSE) {
            int units = 1 + (int)(brnd() * 3);
            for (int i = 0; i < units; i++) {
                float x = lerpf(mn.x + 2.5f, mx.x - 4.5f, brnd()), z = lerpf(mn.z + 2.5f, mx.z - 4.5f, brnd());
                box_shell(m, v3(x, mx.y, z), v3(x + 2.0f, mx.y + 1.3f, z + 1.6f), (Color){150, 152, 156, 255}, (Color){120, 122, 126, 255});
            }
        }
    }
}

// A traffic signal: pole, mast arm and housing, drawn relative to `o` (zero for its place in the world).
static void signal_mesh(MeshB *m, int i, V3 o) {
    V3 head, face, pole; int st;
    traffic_signal(i, &head, &face, &pole, &st);
    head = vsub(head, o); pole = vsub(pole, o);
    Color metal = {48, 50, 54, 255}, housing = {30, 30, 32, 255};
    float top = pole.y + 6.0f;
    box_shell(m, v3(pole.x - 0.1f, pole.y - 0.3f, pole.z - 0.1f), v3(pole.x + 0.1f, top, pole.z + 0.1f), metal, metal);
    box_shell(m, v3(fminf(pole.x, head.x) - 0.05f, top - 0.25f, fminf(pole.z, head.z) - 0.05f),
              v3(fmaxf(pole.x, head.x) + 0.05f, top - 0.15f, fmaxf(pole.z, head.z) + 0.05f), metal, metal);
    V3 side = v3(-face.z, 0, face.x);
    V3 c0 = vsub(vsub(head, vscale(side, 0.2f)), vscale(face, 0.14f)), c1 = vadd(vadd(head, vscale(side, 0.2f)), vscale(face, 0.14f));
    box_shell(m, v3(fminf(c0.x, c1.x), head.y - 0.55f, fminf(c0.z, c1.z)), v3(fmaxf(c0.x, c1.x), head.y + 0.55f, fmaxf(c0.z, c1.z)), housing, housing);
}
static void place_lamps_airport(MeshB *m, const World *w) {
    for (float x = -60; x < 104; x += 18) {                // forecourt lamps
        if (lamp_spot_ok(w, x, 35.3f)) street_lamp(m, x, 35.3f, 0, 1);
    }
    for (float z = 12; z < 76; z += 20) {
        if (lamp_spot_ok(w, -64.7f, z)) street_lamp(m, -64.7f, z, 1, 0);
        if (lamp_spot_ok(w, -7.7f, z) && z < 34) street_lamp(m, -7.7f, z, 1, 0);
    }
}
// Once per map load: decide where the lamps stand and make each one a solid pole.
static void place_poles(World *w) {
    for (int i = 0; i < nPoles; i++) if (poles[i].hasFallen) UnloadModel(poles[i].fallen);
    nPoles = 0; poleCollect = 1; poleWorld = w;
    for (int r = 0; r < NREGIONS; r++) {
        region_frame(r);
        switch (region_get(r)->map) {
            case MAP_NEWYORK: place_lamps_newyork(NULL, w); break;
            case MAP_AIRPORT: place_lamps_airport(NULL, w); break;
            case MAP_LGA: place_lamps_lga(NULL, w); break;
            default: place_street_lamps(NULL, w); break;
        }
    }
    region_frame(-1);
    poleCollect = 0;
    for (int i = 0; i < MAX_SIGNALS; i++) sigPole[i] = -1;
    for (int i = 0; i < traffic_signal_count() && i < MAX_SIGNALS && nPoles < MAX_POLES; i++) {     // traffic signal posts
        V3 head, face, pole; int st;
        traffic_signal(i, &head, &face, &pole, &st);
        sigPole[i] = nPoles;
        poles[nPoles++] = (Pole){pole.x, pole.z, 0, 0, world_add_tree(w, pole.x, pole.z, 6.0f, TREE_POLE), 0, {0, 0}, {0, 0}, {0, 0}, i, 0, {0}};
    }
    world_build_grid(w);
}

static Model build_city(const World *w, Model *glow, Model *pool) {
    MeshB m = {0};
    memset(rngScreen, 0, sizeof rngScreen); memset(rngScreenPool, 0, sizeof rngScreenPool);
    for (int i = 0; i < w->nbld; i++) {
        rngCity[i].s = m.n; rngGlow[i].s = GLOW.n; rngPool[i].s = POOL.n;
        int r = region_at(0.5f * (w->bld[i].mn.x + w->bld[i].mx.x), 0.5f * (w->bld[i].mn.z + w->bld[i].mx.z));
        cityMap = region_get(r)->map;
        build_building(&m, &w->bld[i]);
        rngCity[i].e = m.n; rngGlow[i].e = GLOW.n; rngPool[i].e = POOL.n;
    }
    for (int i = 0; i < nPoles; i++) {                   // the standing lamps (a fallen one is drawn on its own)
        Pole *P = &poles[i];
        P->c.s = m.n; P->g.s = GLOW.n; P->p.s = POOL.n;
        P->gone = P->tree >= 0 && w->tree[P->tree].broken;
        if (!P->gone) { if (P->sig >= 0) signal_mesh(&m, P->sig, v3(0, 0, 0)); else pole_mesh(&m, P->x, P->z, P->dx, P->dz); }
        P->c.e = m.n; P->g.e = GLOW.n; P->p.e = POOL.n;
    }
    region_frame(REG_NEWYORK); build_ny_street(&m, w);
    region_frame(REG_AIRPORT); build_airport_extras(&m, w);
    region_frame(REG_LGA); build_lga_extras(&m, w);
    region_frame(-1);
    build_screens(w);                                   // also adds the screens' street glow to POOL
    *glow = mb_model(&GLOW);
    *pool = mb_model(&POOL);
    // Crash wall, pillars and barriers are boxes too (not buildings): plain concrete.
    for (int b = 0; b < w->nbox; b++) {
        int isB = 0;
        for (int i = 0; i < w->nbld && !isB; i++) isB = w->bld[i].mn.x == w->box[b].mn.x && w->bld[i].mn.z == w->box[b].mn.z;
        if (!isB) box_shell(&m, w->box[b].mn, w->box[b].mx, (Color){175, 172, 165, 255}, (Color){190, 188, 182, 255});
    }
    return mb_model(&m);
}

// ---------------------------------------------------------------- trees ----

static Model stumpModel;
#define CONIFER_H 10.0f
#define BROADLEAF_H 8.0f

static void mb_cone(MeshB *m, float y0, float y1, float r0, float r1, int sides, Color col, float jitter) {
    for (int i = 0; i < sides; i++) {
        float a0 = 6.2831853f * i / sides, a1 = 6.2831853f * (i + 1) / sides;
        V3 b0 = v3(cosf(a0) * r0, y0, sinf(a0) * r0), b1 = v3(cosf(a1) * r0, y0, sinf(a1) * r0);
        V3 t0 = v3(cosf(a0) * r1, y1, sinf(a0) * r1), t1 = v3(cosf(a1) * r1, y1, sinf(a1) * r1);
        Color c = col;
        float j = 1.0f + jitter * ((i * 37 % 11) / 11.0f - 0.5f);
        c.r = (unsigned char)fminf(255, c.r * j); c.g = (unsigned char)fminf(255, c.g * j);
        V3 ref = v3(0, (y0 + y1) * 0.5f - 0.3f, 0);
        if (r1 > 0.001f) mb_quad(m, b0, b1, t1, t0, c, ref);
        else mb_tri(m, b0, b1, t0, c, ref);
        mb_tri(m, b0, b1, v3(0, y0, 0), (Color){c.r * 6 / 10, c.g * 6 / 10, c.b * 6 / 10, 255}, v3(0, y0 + 1, 0));   // underside
    }
}

// Faceted canopy: icosahedron, squashed and jittered.
static void mb_blob(MeshB *m, V3 ctr, float rx, float ry, Color col, unsigned seed) {
    const float t = 1.618034f;
    V3 v[12] = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
    static const int f[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
                                 {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
    for (int i = 0; i < 12; i++) {
        seed = seed * 1664525u + 1013904223u;
        float j = 0.85f + 0.3f * ((seed >> 8) / 16777216.0f);
        V3 d = vnorm(v[i]);
        v[i] = vadd(ctr, v3(d.x * rx * j, d.y * ry * j, d.z * rx * j));
    }
    for (int i = 0; i < 20; i++) mb_tri(m, v[f[i][0]], v[f[i][1]], v[f[i][2]], col, ctr);
}

// Trees. Each is a real trunk and limbs carrying dozens of leaf clusters: small crossed cards cut out
// by a leaf texture, lit as if they lay on the crown's rounded surface and darker toward its heart.
// A few variants of each kind are built once; standing trees are baked into one mesh per 50 m patch
// (one draw call each instead of one per tree). Fallen trees draw individually.
#define TREE_VARIANTS 3
typedef struct { float *v, *t; unsigned char *c; int n, cap; } TreeB;
static TreeB treeProto[2][TREE_VARIANTS];
static Model treeModel[2][TREE_VARIANTS];
static TreeB pineProto[TREE_VARIANTS];          // by the airport's warm coast, umbrella pines stand in for firs
static Model pineModel[TREE_VARIANTS];
static int tree_pine(const Tree *t) { return t->kind == TREE_CONIFER && region_at(t->x, t->z) == REG_AIRPORT; }
static Texture2D leafTex;
static unsigned tbSeed;
static float tb_rnd(void) { tbSeed = tbSeed * 1664525u + 1013904223u; return (tbSeed >> 8) / 16777216.0f; }
static float tb_range(float a, float b) { return a + (b - a) * tb_rnd(); }

static void tb_push(TreeB *m, V3 p, float u, float v, Color c) {
    if (m->n == m->cap) {
        m->cap = m->cap ? m->cap * 2 : 4096;
        m->v = MemRealloc(m->v, m->cap * 3 * sizeof(float));
        m->t = MemRealloc(m->t, m->cap * 2 * sizeof(float));
        m->c = MemRealloc(m->c, m->cap * 4);
    }
    m->v[m->n * 3] = p.x; m->v[m->n * 3 + 1] = p.y; m->v[m->n * 3 + 2] = p.z;
    m->t[m->n * 2] = u; m->t[m->n * 2 + 1] = v;
    m->c[m->n * 4] = c.r; m->c[m->n * 4 + 1] = c.g; m->c[m->n * 4 + 2] = c.b; m->c[m->n * 4 + 3] = 255;
    m->n++;
}
static void tb_free(TreeB *m) { if (m->v) { MemFree(m->v); MemFree(m->t); MemFree(m->c); } memset(m, 0, sizeof *m); }
static Model tb_model(const TreeB *m) {              // uploads a copy; the builder stays usable
    Mesh mesh = {0};
    mesh.vertexCount = m->n;
    mesh.triangleCount = m->n / 3;
    mesh.vertices = MemAlloc(m->n * 3 * sizeof(float));
    mesh.texcoords = MemAlloc(m->n * 2 * sizeof(float));
    mesh.colors = MemAlloc(m->n * 4);
    memcpy(mesh.vertices, m->v, m->n * 3 * sizeof(float));
    memcpy(mesh.texcoords, m->t, m->n * 2 * sizeof(float));
    memcpy(mesh.colors, m->c, m->n * 4);
    UploadMesh(&mesh, false);
    Model md = LoadModelFromMesh(mesh);
    md.materials[0].shader = post_foliage_shader();
    md.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = leafTex;
    return md;
}

// The leaf texture: a spray of lobed oak leaves on a clear ground. Its colours sit around mid grey
// (the shader doubles them), so the vertex colour sets the green. The corner by (0, 0) is solid, for
// bark and anything else that carries no texture coordinates.
#define LEAF_RES 512
#define LEAF_SOLID 0.16f                         // the solid corner's share of the texture
static void build_leaf_texture(void) {
    if (leafTex.id) return;
    Color *px = MemAlloc(LEAF_RES * LEAF_RES * sizeof(Color));
    for (int i = 0; i < LEAF_RES * LEAF_RES; i++) px[i] = (Color){120, 132, 108, 0};
    int solid = (int)(LEAF_SOLID * LEAF_RES);
    for (int y = 0; y < solid; y++) for (int x = 0; x < solid; x++) px[y * LEAF_RES + x] = (Color){128, 128, 128, 255};
    unsigned keep = tbSeed; tbSeed = 9001u;
    for (int leaf = 0; leaf < 64; leaf++) {
        float cx = tb_range(0.24f, 0.96f) * LEAF_RES, cy = tb_range(0.24f, 0.96f) * LEAF_RES, ang = tb_range(0, 6.2831853f);
        float L = tb_range(86, 128), ca = cosf(ang), sa = sinf(ang), tone = tb_range(0.78f, 1.18f), warm = tb_range(-10, 12);
        int r = (int)(L * 0.62f);
        for (int y = (int)cy - r; y <= (int)cy + r; y++)
        for (int x = (int)cx - r; x <= (int)cx + r; x++) {
            if (x < 0 || y < 0 || x >= LEAF_RES || y >= LEAF_RES || (x < solid + 4 && y < solid + 4)) continue;
            float dx = x - cx, dy = y - cy, a = (dx * ca + dy * sa) / L + 0.5f, b = (-dx * sa + dy * ca) / L;
            if (a <= 0.0f || a >= 1.0f) continue;
            // White oak: widest past the middle, rounded lobes with deep sinuses, a narrow base.
            float body = powf(sinf(PI * powf(a, 0.78f)), 0.8f), lobe = powf(fabsf(sinf(PI * (a * 4.0f + 0.12f))), 0.55f);
            float w = 0.27f * body * (0.50f + 0.50f * lobe);
            if (a < 0.10f) w = fmaxf(w, 0.012f);                                // the stalk
            float e = w - fabsf(b);
            if (e <= 0) continue;
            float rib = fabsf(b) < 0.008f ? 1.22f : (fabsf(fmodf(a * 7.0f + fabsf(b) * 2.6f, 1.0f) - 0.5f) < 0.035f && fabsf(b) > 0.012f ? 1.10f : 1.0f);
            float k = tone * rib * (0.86f + 0.14f * fminf(1.0f, e / 0.03f));       // a darker rim
            px[y * LEAF_RES + x] = (Color){(unsigned char)clampf((118 + warm) * k, 0, 255), (unsigned char)clampf(134 * k, 0, 255), (unsigned char)clampf((100 - warm * 0.5f) * k, 0, 255), 255};
        }
    }
    tbSeed = keep;
    Image im = {px, LEAF_RES, LEAF_RES, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    leafTex = LoadTextureFromImage(im);
    GenTextureMipmaps(&leafTex);
    SetTextureFilter(leafTex, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(leafTex, TEXTURE_WRAP_CLAMP);
    MemFree(px);
}

// A tapered limb from a to b, lit as a round thing.
static void tb_limb(TreeB *m, V3 a, V3 b, float ra, float rb, Color bark, int sides) {
    V3 d = vnorm(vsub(b, a)), up = fabsf(d.y) > 0.9f ? v3(1, 0, 0) : v3(0, 1, 0);
    V3 e1 = vnorm(vcross(d, up)), e2 = vcross(d, e1);
    const float su = LEAF_SOLID * 0.3f;
    for (int i = 0; i < sides; i++) {
        float a0 = 6.2831853f * i / sides, a1 = 6.2831853f * (i + 1) / sides;
        V3 n0 = vadd(vscale(e1, cosf(a0)), vscale(e2, sinf(a0))), n1 = vadd(vscale(e1, cosf(a1)), vscale(e2, sinf(a1)));
        float streak = 0.86f + 0.28f * ((i * 7 + (int)(a.y * 3)) % 5) / 4.0f;
        Color c0 = lit(bark, n0, streak), c1 = lit(bark, n1, streak);
        V3 p00 = vadd(a, vscale(n0, ra)), p01 = vadd(a, vscale(n1, ra)), p10 = vadd(b, vscale(n0, rb)), p11 = vadd(b, vscale(n1, rb));
        tb_push(m, p00, su, su, c0); tb_push(m, p01, su, su, c1); tb_push(m, p11, su, su, c1);
        tb_push(m, p00, su, su, c0); tb_push(m, p11, su, su, c1); tb_push(m, p10, su, su, c0);
    }
}
// A cluster of leaves: three crossed cards. Lit by where it sits in the crown (centre cc, radii cr).
static void tb_clump(TreeB *m, V3 c, float size, V3 cc, V3 cr, Color leaf) {
    float tone = tb_range(0.82f, 1.16f);
    Color col = {(unsigned char)fminf(255, leaf.r * tone * tb_range(0.92f, 1.1f)), (unsigned char)fminf(255, leaf.g * tone), (unsigned char)fminf(255, leaf.b * tone * tb_range(0.9f, 1.08f)), 255};
    const float u0 = LEAF_SOLID + 0.05f, u1 = 0.995f;
    for (int q = 0; q < 3; q++) {
        V3 e1 = vnorm(v3(tb_range(-1, 1), tb_range(-0.55f, 0.55f), tb_range(-1, 1)));
        V3 t = vnorm(v3(tb_range(-1, 1), tb_range(-1, 1), tb_range(-1, 1)));
        V3 e2 = vnorm(vcross(e1, t));
        V3 o = vadd(c, v3(tb_range(-0.25f, 0.25f) * size, tb_range(-0.2f, 0.2f) * size, tb_range(-0.25f, 0.25f) * size));
        float s = size * tb_range(0.85f, 1.15f);
        V3 P[4]; Color C[4];
        static const float SG[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        int rot = (int)(tb_rnd() * 4) & 3, flip = tb_rnd() < 0.5f;
        float U[4], V[4];
        for (int k = 0; k < 4; k++) {
            P[k] = vadd(o, vadd(vscale(e1, SG[k][0] * s), vscale(e2, SG[k][1] * s)));
            V3 rel = v3((P[k].x - cc.x) / cr.x, (P[k].y - cc.y) / cr.y, (P[k].z - cc.z) / cr.z);
            float depth = clampf(vlen(rel), 0, 1.15f);
            V3 n = vnorm(v3(rel.x / cr.x, rel.y / cr.y + 0.12f, rel.z / cr.z));
            Color lc = col;
            if (snowCover > 0) lc = snow_over(lc, snowCover * 0.8f * smoothk(0.2f, 0.8f, n.y));
            C[k] = lit(lc, n, 0.34f + 0.70f * depth * depth);
            int kk = (k + rot) & 3;
            U[k] = (SG[kk][0] * (flip ? -1 : 1) > 0) ? u1 : u0; V[k] = SG[kk][1] > 0 ? u1 : u0;
        }
        tb_push(m, P[0], U[0], V[0], C[0]); tb_push(m, P[1], U[1], V[1], C[1]); tb_push(m, P[2], U[2], V[2], C[2]);
        tb_push(m, P[0], U[0], V[0], C[0]); tb_push(m, P[2], U[2], V[2], C[2]); tb_push(m, P[3], U[3], V[3], C[3]);
    }
}
// A point in the crown ellipsoid at radius fraction f, never far below its middle.
static V3 tb_crown_pt(V3 cc, V3 cr, float f) {
    for (;;) {
        V3 d = vnorm(v3(tb_range(-1, 1), tb_range(-0.7f, 1), tb_range(-1, 1)));
        if (d.y < -0.42f) continue;
        return v3(cc.x + d.x * cr.x * f, cc.y + d.y * cr.y * f, cc.z + d.z * cr.z * f);
    }
}
// A spreading tree: a stout trunk that forks into heavy limbs, each forking again toward the outside
// of a broad rounded crown. `fork` is where the trunk divides, cc/cr the crown.
static void tb_oak(TreeB *m, float fork, V3 cc, V3 cr, float trunkR, Color bark, Color leaf, unsigned seed, int limbs, int fill) {
    tbSeed = seed;
    V3 lean = v3(tb_range(-0.25f, 0.25f), 0, tb_range(-0.25f, 0.25f));
    V3 top = v3(lean.x, fork, lean.z);
    tb_limb(m, v3(0, -0.4f, 0), v3(0, 0.5f, 0), trunkR * 1.75f, trunkR * 1.12f, bark, 8);        // root flare
    tb_limb(m, v3(0, 0.5f, 0), v3(lean.x * 0.5f, fork * 0.55f, lean.z * 0.5f), trunkR * 1.12f, trunkR * 0.95f, bark, 8);
    tb_limb(m, v3(lean.x * 0.5f, fork * 0.55f, lean.z * 0.5f), top, trunkR * 0.95f, trunkR * 0.86f, bark, 8);
    for (int i = 0; i < limbs; i++) {
        float a = 6.2831853f * (i + tb_range(-0.3f, 0.3f)) / limbs, rise = i == 0 ? 0.95f : tb_range(0.05f, 0.6f);
        V3 mid = v3(cc.x + cosf(a) * cr.x * 0.45f * (1 - rise * 0.6f), cc.y + cr.y * (rise - 0.35f) * 0.8f, cc.z + sinf(a) * cr.z * 0.45f * (1 - rise * 0.6f));
        V3 elbow = vadd(vscale(vadd(top, mid), 0.5f), v3(0, 0.25f * cr.y, 0));
        tb_limb(m, top, elbow, trunkR * 0.62f, trunkR * 0.46f, bark, 6);
        tb_limb(m, elbow, mid, trunkR * 0.46f, trunkR * 0.30f, bark, 6);
        tb_clump(m, mid, cr.x * 0.26f, cc, cr, leaf);
        for (int j = 0; j < 3; j++) {
            V3 dir = vnorm(vadd(vsub(mid, cc), v3(tb_range(-1, 1) * cr.x * 0.7f, tb_range(-0.3f, 0.9f) * cr.y, tb_range(-1, 1) * cr.z * 0.7f)));
            V3 tip = v3(cc.x + dir.x * cr.x * 0.88f, cc.y + fmaxf(dir.y, -0.35f) * cr.y * 0.88f, cc.z + dir.z * cr.z * 0.88f);
            tb_limb(m, mid, tip, trunkR * 0.28f, trunkR * 0.07f, bark, 5);
            tb_clump(m, tip, cr.x * 0.25f, cc, cr, leaf);
            tb_clump(m, vadd(vscale(mid, 0.45f), vscale(tip, 0.55f)), cr.x * 0.24f, cc, cr, leaf);
        }
    }
    for (int i = 0; i < fill; i++) tb_clump(m, tb_crown_pt(cc, cr, tb_range(0.62f, 1.0f)), cr.x * tb_range(0.21f, 0.28f), cc, cr, leaf);
}
// A fir: a straight trunk and whorls of drooping boughs, each a flat spray with a hanging skirt.
static void tb_fir(TreeB *m, float H, Color bark, Color leaf, unsigned seed) {
    tbSeed = seed;
    tb_limb(m, v3(0, -0.4f, 0), v3(0, H * 0.5f, 0), 0.27f, 0.16f, bark, 7);
    tb_limb(m, v3(0, H * 0.5f, 0), v3(0, H * 0.97f, 0), 0.16f, 0.03f, bark, 6);
    const int tiers = 17;
    const float u0 = LEAF_SOLID + 0.05f, u1 = 0.995f;
    for (int tr = 0; tr < tiers; tr++) {
        float f = (float)tr / (tiers - 1), y = H * (0.20f + 0.78f * f), R = H * 0.31f * (1.0f - 0.88f * f) * tb_range(0.88f, 1.12f);
        int n = tr < 10 ? 8 : 5;
        for (int b = 0; b < n; b++) {
            float a = 6.2831853f * (b + 0.5f * (tr & 1) + tb_range(-0.15f, 0.15f)) / n, droop = tb_range(0.50f, 0.80f);
            V3 dir = v3(cosf(a), 0, sinf(a)), side = v3(-sinf(a), 0, cosf(a));
            V3 root = v3(0, y, 0), tip = vadd(root, v3(dir.x * R, -droop * R, dir.z * R));
            float w = R * 0.62f, tone = tb_range(0.8f, 1.15f);
            Color col = {(unsigned char)fminf(255, leaf.r * tone), (unsigned char)fminf(255, leaf.g * tone), (unsigned char)fminf(255, leaf.b * tone), 255};
            if (snowCover > 0) col = snow_over(col, snowCover * 0.75f);
            V3 nUp = vnorm(v3(dir.x * 0.5f, 1, dir.z * 0.5f)), nOut = vnorm(v3(dir.x, 0.25f, dir.z));
            Color cIn = lit(col, nUp, 0.55f), cOut = lit(col, nUp, 1.05f), cSkirt = lit(col, nOut, 0.62f);
            V3 q0 = vadd(root, vscale(side, -w * 0.25f)), q1 = vadd(root, vscale(side, w * 0.25f)), q2 = vadd(tip, vscale(side, w)), q3 = vadd(tip, vscale(side, -w));
            tb_push(m, q0, u0, u0, cIn); tb_push(m, q1, u1, u0, cIn); tb_push(m, q2, u1, u1, cOut);
            tb_push(m, q0, u0, u0, cIn); tb_push(m, q2, u1, u1, cOut); tb_push(m, q3, u0, u1, cOut);
            V3 h = v3(0, -R * 0.75f, 0);                                         // the skirt hanging under the bough
            V3 s0 = vadd(root, v3(0, 0.05f, 0)), s1 = vadd(tip, v3(0, 0.05f, 0));
            tb_push(m, s0, u0, u0, cIn); tb_push(m, s1, u1, u0, cOut); tb_push(m, vadd(s1, h), u1, u1, cSkirt);
            tb_push(m, s0, u0, u0, cIn); tb_push(m, vadd(s1, h), u1, u1, cSkirt); tb_push(m, vadd(s0, vscale(h, 0.55f)), u0, u1, cSkirt);
        }
    }
}

static void build_trees(void) {
    build_leaf_texture();
    Color bark = {104, 96, 86, 255}, pine = {100, 84, 70, 255}, firBark = {84, 62, 46, 255};
    Color oakLeaf = {66, 96, 46, 255}, pineLeaf = {50, 84, 44, 255}, firLeaf = {40, 74, 48, 255};
    for (int v = 0; v < TREE_VARIANTS; v++) {
        tb_free(&treeProto[TREE_BROADLEAF][v]); tb_free(&treeProto[TREE_CONIFER][v]); tb_free(&pineProto[v]);
        // White oak: a short stout trunk and a crown as wide as the tree is tall.
        float w = 0.50f + 0.05f * v, hgt = 0.34f - 0.02f * v;
        tb_oak(&treeProto[TREE_BROADLEAF][v], BROADLEAF_H * (0.27f + 0.03f * v), v3(0, BROADLEAF_H * 0.61f, 0), v3(BROADLEAF_H * w, BROADLEAF_H * hgt, BROADLEAF_H * w),
               0.27f, bark, oakLeaf, 101u + 977u * v, 5, 46);
        tb_oak(&pineProto[v], CONIFER_H * (0.60f + 0.03f * v), v3(0, CONIFER_H * 0.82f, 0), v3(CONIFER_H * 0.36f, CONIFER_H * 0.15f, CONIFER_H * 0.36f),
                   0.25f, pine, pineLeaf, 303u + 577u * v, 5, 30);
        tb_fir(&treeProto[TREE_CONIFER][v], CONIFER_H, firBark, firLeaf, 505u + 131u * v);
        pineModel[v] = tb_model(&pineProto[v]);
        treeModel[TREE_BROADLEAF][v] = tb_model(&treeProto[TREE_BROADLEAF][v]);
        treeModel[TREE_CONIFER][v] = tb_model(&treeProto[TREE_CONIFER][v]);
    }
    MeshB m = {0};
    Color stump = {92, 66, 46, 255};
    mb_cone(&m, -0.3f, 0.5f, 1.0f, 0.85f, 7, stump, 0);                              // stump (scaled by trunk radius)
    mb_cone(&m, 0.5f, 0.5f, 0.85f, 0.0f, 7, (Color){200, 170, 120, 255}, 0);
    stumpModel = mb_model(&m);
}

// ------------------------------------------------------------- scenery ----
// The airport's outlying land, dressed for the view from the air: woods, hill villages with tiled
// roofs and the roads that wind out to them. None of it is solid; it stands on the coarse terrain
// sheet, well outside the area you can reach in a hurry.
#define SC_VILLAGES 8
#define SC_ROADPTS 4000
static Model scTrees[8], scTown, scRoads;
static int nScTrees, hasScenery;
static float scVil[SC_VILLAGES][2], scRoad[SC_ROADPTS][2];
static int nScVil, nScRoad;
static unsigned scRng;
static float sc_rnd(void) { scRng = scRng * 1664525u + 1013904223u; return (scRng >> 8) / 16777216.0f; }
static float sc_range(float a, float b) { return a + (b - a) * sc_rnd(); }
static float sc_ground(float x, float z) { return fine_terrain(x, z, 0) ? lth(x, z) : coarse_height(x, z); }

// A house: plastered walls sunk into the slope, and a pitched tile roof along its longer side.
static void sc_house(MeshB *m, float cx, float cz, float yaw, float w, float d, float h, Color wall, Color roof) {
    float c = cosf(yaw), s = sinf(yaw), base = 1e9f;
    V3 q[4], e[4];
    for (int i = 0; i < 4; i++) {
        float lx = (i == 0 || i == 3 ? -0.5f : 0.5f) * w, lz = (i < 2 ? -0.5f : 0.5f) * d;
        q[i] = v3(cx + lx * c - lz * s, 0, cz + lx * s + lz * c);
        e[i] = v3(cx + (lx * c - lz * s) * 1.08f, 0, cz + (lx * s + lz * c) * 1.08f);     // eaves
        base = fminf(base, sc_ground(q[i].x, q[i].z));
    }
    float top = base + h, ridge = top + 0.32f * d;
    V3 ctr = v3(cx, base + h * 0.5f, cz);
    for (int i = 0; i < 4; i++) {
        V3 a = q[i], b = q[(i + 1) % 4];
        mbStyle = WALL_STUCCO; mb_quad(m, v3(a.x, base - 7, a.z), v3(b.x, base - 7, b.z), v3(b.x, top, b.z), v3(a.x, top, a.z), wall, ctr); mbStyle = 0;
    }
    V3 r0 = v3((e[0].x + e[3].x) * 0.5f, ridge, (e[0].z + e[3].z) * 0.5f), r1 = v3((e[1].x + e[2].x) * 0.5f, ridge, (e[1].z + e[2].z) * 0.5f);
    for (int i = 0; i < 4; i++) e[i].y = top - 0.15f;
    mbStyle = WALL_TILE;
    mb_quad(m, e[0], e[1], r1, r0, roof, ctr);
    mb_quad(m, e[3], e[2], r1, r0, roof, ctr);
    mbStyle = WALL_STUCCO;
    mb_tri(m, v3(q[0].x, top, q[0].z), v3(q[3].x, top, q[3].z), r0, wall, ctr);
    mb_tri(m, v3(q[1].x, top, q[1].z), v3(q[2].x, top, q[2].z), r1, wall, ctr);
    mbStyle = 0;
}
static float sc_road_dist2(float x, float z) {
    float best = 1e12f;
    for (int i = 0; i < nScRoad; i++) { float dx = x - scRoad[i][0], dz = z - scRoad[i][1], d = dx * dx + dz * dz; if (d < best) best = d; }
    return best;
}
static void sc_flush_trees(MeshB *m) {
    if (m->n && nScTrees < 8) scTrees[nScTrees++] = mb_model(m);
    else if (m->v) { MemFree(m->v); MemFree(m->c); }
    memset(m, 0, sizeof *m);
}

static void build_scenery(const World *w) {
    if (hasScenery) { for (int i = 0; i < nScTrees; i++) UnloadModel(scTrees[i]); UnloadModel(scTown); UnloadModel(scRoads); }
    hasScenery = 0; nScTrees = 0; nScVil = 0; nScRoad = 0;
    (void)w;
    scRng = 20261116u;

    // Village sites: gentle dry land, a mix of coast and hill, well apart.
    for (int t = 0; t < 40000 && nScVil < SC_VILLAGES; t++) {
        float r = sc_range(650, 2700), a = sc_range(0, 6.2831853f), x = r * cosf(a), z = r * sinf(a);
        float sd = lsea(x, z);
        if (sd > -90.0f || fine_terrain(x, z, -350.0f)) continue;
        if ((nScVil % 2 == 0) != (sd > -520.0f)) continue;                 // alternate: by the water, then inland
        int ok = 1;
        for (int k = 0; k < 9 && ok; k++) {
            float px = x + (k % 3 - 1) * 90.0f, pz = z + (k / 3 - 1) * 90.0f;
            if (lth(px, pz) < AP_SEA_Y + 3.0f || lsea(px, pz) > -40.0f || terrain_normal(px, pz).y < 0.955f) ok = 0;
        }
        for (int k = 0; k < nScVil && ok; k++) if (hypotf(x - scVil[k][0], z - scVil[k][1]) < 800.0f) ok = 0;
        if (!ok) continue;
        scVil[nScVil][0] = x; scVil[nScVil][1] = z; nScVil++;
    }

    // Roads: from the ends of the field's own roads out to each village, wandering as hill roads do.
    MeshB rm = {0};
    static const float START[3][2] = {{-299, 0}, {299, 0}, {0, -299}};
    Color tar = {74, 74, 78, 255}, verge = {150, 140, 112, 255};
    for (int v = 0; v < nScVil; v++) {
        int s = 0;
        for (int k = 1; k < 3; k++) if (hypotf(scVil[v][0] - START[k][0], scVil[v][1] - START[k][1]) < hypotf(scVil[v][0] - START[s][0], scVil[v][1] - START[s][1])) s = k;
        float ax = START[s][0], az = START[s][1], bx = scVil[v][0], bz = scVil[v][1], len = hypotf(bx - ax, bz - az);
        float nx = -(bz - az) / len, nz = (bx - ax) / len, amp = 0.10f * len, ph = sc_range(0, 6.28f);
        int steps = (int)(len / 7.0f), waves = 2 + (int)(len / 700.0f);
        V3 pl = {0}, pr = {0}, vl = {0}, vr = {0}; int have = 0;
        for (int i = 0; i <= steps; i++) {
            float t = (float)i / steps, env = sinf(PI * t);
            float off = env * (amp * sinf(PI * waves * t) + 0.25f * amp * sinf(PI * (3 * waves + 1) * t + ph));
            float t2 = fminf(t + 0.002f, 1.0f), env2 = sinf(PI * t2);
            float off2 = env2 * (amp * sinf(PI * waves * t2) + 0.25f * amp * sinf(PI * (3 * waves + 1) * t2 + ph));
            float x = ax + (bx - ax) * t + nx * off, z = az + (bz - az) * t + nz * off;
            float dx = (bx - ax) * (t2 - t) + nx * (off2 - off), dz = (bz - az) * (t2 - t) + nz * (off2 - off), dl = hypotf(dx, dz);
            if (dl < 1e-6f) { dx = bx - ax; dz = bz - az; dl = len; }
            float sx = -dz / dl, sz = dx / dl;
            if (lsea(x, z) > -10.0f || lth(x, z) < AP_SEA_Y + 0.8f || fine_terrain(x, z, 0.5f)) { have = 0; continue; }
            if (nScRoad < SC_ROADPTS) { scRoad[nScRoad][0] = x; scRoad[nScRoad][1] = z; nScRoad++; }
            V3 l = v3(x + sx * 3.4f, 0, z + sz * 3.4f), r = v3(x - sx * 3.4f, 0, z - sz * 3.4f), l2 = v3(x + sx * 5.2f, 0, z + sz * 5.2f), r2 = v3(x - sx * 5.2f, 0, z - sz * 5.2f);
            l.y = sc_ground(l.x, l.z) + 0.45f; r.y = sc_ground(r.x, r.z) + 0.45f; l2.y = sc_ground(l2.x, l2.z) + 0.25f; r2.y = sc_ground(r2.x, r2.z) + 0.25f;
            if (have) {
                V3 below = v3(x, l.y - 50, z);
                mb_quad(&rm, vl, vr, r2, l2, verge, below);
                mb_quad(&rm, pl, pr, r, l, tar, below);
            }
            pl = l; pr = r; vl = l2; vr = r2; have = 1;
        }
    }
    scRoads = mb_model(&rm);
    scRoads.materials[0].shader = post_terrain_shader();

    // The villages: houses packed along two street directions around a church tower.
    MeshB tm = {0};
    static const Color WALLS[5] = {{232, 220, 196, 255}, {238, 234, 226, 255}, {224, 190, 138, 255}, {226, 196, 176, 255}, {214, 206, 184, 255}};
    static const Color ROOFS[3] = {{198, 100, 62, 255}, {182, 88, 58, 255}, {208, 122, 78, 255}};
    for (int v = 0; v < nScVil; v++) {
        float cx = scVil[v][0], cz = scVil[v][1], ang = sc_range(0, 3.14f), R = sc_range(85, 130);
        static float hx[80], hz[80]; int nh = 0;
        for (int t = 0; t < 900 && nh < 64; t++) {
            float rr = R * sqrtf(sc_rnd()) , a = sc_range(0, 6.2831853f), x = cx + rr * cosf(a), z = cz + rr * sinf(a);
            int ok = lsea(x, z) < -25.0f && lth(x, z) > AP_SEA_Y + 2.0f && sc_road_dist2(x, z) > 9.0f * 9.0f;
            for (int k = 0; k < nh && ok; k++) if (hypotf(x - hx[k], z - hz[k]) < 13.5f) ok = 0;
            if (!ok) continue;
            hx[nh] = x; hz[nh] = z; nh++;
            float wd = sc_range(8, 13), dp = sc_range(6.5f, 9), ht = 3.2f * (1 + (int)(sc_rnd() * 2.6f)) + 0.6f;
            sc_house(&tm, x, z, ang + (sc_rnd() < 0.5f ? 0 : PI / 2) + sc_range(-0.08f, 0.08f), wd, dp, ht, WALLS[(int)(sc_rnd() * 5) % 5], ROOFS[(int)(sc_rnd() * 3) % 3]);
        }
        sc_house(&tm, cx, cz, ang, 6, 6, 19, WALLS[1], ROOFS[1]);                    // the bell tower
        sc_house(&tm, cx + 9 * cosf(ang), cz + 9 * sinf(ang), ang, 16, 9, 8, WALLS[0], ROOFS[0]);
    }
    scTown = mb_model(&tm);
    scTown.materials[0].shader = post_city_shader();
    if (getenv("BEAMLITE_PROF")) for (int v = 0; v < nScVil; v++) printf("village %d at x %.0f z %.0f, ground %.0f m\n", v, scVil[v][0], scVil[v][1], lth(scVil[v][0], scVil[v][1]));

    // Trees: thick where the woodland mask is, a scatter elsewhere. One lumpy crown each.
    MeshB m = {0};
    static const Color LEAF[4] = {{46, 82, 38, 255}, {56, 94, 42, 255}, {40, 72, 36, 255}, {66, 102, 46, 255}};
    const float R = 2700.0f, STEP = 14.5f;
    for (float gz = -R; gz < R; gz += STEP)
    for (float gx = -R; gx < R; gx += STEP) {
        float x = gx + sc_range(0, STEP), z = gz + sc_range(0, STEP), pick = sc_rnd(), size = sc_range(0.75f, 1.3f);
        unsigned seed = (unsigned)(sc_rnd() * 65536.0f);
        if (x * x + z * z > R * R || fine_terrain(x, z, -6.0f)) continue;
        float sd = lsea(x, z);
        if (sd > -14.0f || lth(x, z) < AP_SEA_Y + 1.2f) continue;
        float f = forest_mask(x, z);
        if (pick > f * 0.92f + 0.035f) continue;
        int skip = sc_road_dist2(x, z) < 10.0f * 10.0f;
        for (int k = 0; k < nScVil && !skip; k++) { float d = hypotf(x - scVil[k][0], z - scVil[k][1]); if (d < 150.0f && sc_hash((int)x, (int)z) > 0.12f) skip = 1; }
        if (skip) continue;
        float y = sc_ground(x, z), rx = 5.6f * size, ry = 4.0f * size;
        Color leaf = LEAF[seed % 4];
        mb_blob(&m, v3(x, y + ry * 0.95f, z), rx, ry, leaf, seed);
        if (m.n > 240000) sc_flush_trees(&m);
    }
    sc_flush_trees(&m);
    hasScenery = 1;
}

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

static void build_tree_patches(const World *w) {
    static unsigned char want[TCH_N];
    memset(want, 0, sizeof want);
    for (int i = 0; i < w->ntree; i++) if (w->tree[i].kind != TREE_POLE) want[tree_patch(&w->tree[i])] = 1;
    nPatchList = 0;
    for (int i = 0; i < TCH_N; i++) { if (want[i] || patchHas[i]) build_tree_patch(w, i); if (patchHas[i]) patchList[nPatchList++] = i; }
}

// Rebuild any patch whose baked trees have since been knocked down.
static void refresh_tree_patches(const World *w) {
    static int lastDown = -1;
    if (w->treesDown == lastDown) return;
    lastDown = w->treesDown;
    for (int i = 0; i < w->ntree; i++)
        if (w->tree[i].broken && treeBaked[i]) build_tree_patch(w, tree_patch(&w->tree[i]));
}

// A lamp that has been knocked over: the pole, arm and head as one piece, lying where it fell.
static Model poleModel;
static void build_pole_model(void) {
    static int built;
    if (built) UnloadModel(poleModel);
    MeshB m = {0};
    Color pole = {58, 60, 64, 255};
    box_shell(&m, v3(-0.09f, 0, -0.09f), v3(0.09f, 6.6f, 0.09f), pole, pole);
    box_shell(&m, v3(-0.05f, 6.45f, -0.05f), v3(1.55f, 6.55f, 0.05f), pole, pole);
    box_shell(&m, v3(1.18f, 6.3f, -0.18f), v3(1.82f, 6.5f, 0.18f), pole, (Color){150, 150, 146, 255});
    poleModel = mb_model(&m);
    built = 1;
}
static void draw_fallen_poles(const World *w, Vector3 eye) {
    for (int i = 0; i < nPoles; i++) {
        Pole *P = &poles[i];
        if (P->tree < 0 || !w->tree[P->tree].broken) continue;
        const Tree *t = &w->tree[P->tree];
        float dx = t->x - eye.x, dz = t->z - eye.z;
        if (dx * dx + dz * dz > 300.0f * 300.0f) continue;
        V3 axis = vcross(v3(0, 1, 0), t->fall);
        rlPushMatrix();
        rlTranslatef(t->x, t->y + 0.12f, t->z);
        rlRotatef(t->tilt * RAD2DEG, axis.x, axis.y, axis.z);
        if (P->sig >= 0) {                              // a signal keeps its own shape: mast arm and housing as built
            if (!P->hasFallen) { MeshB f = {0}; signal_mesh(&f, P->sig, v3(t->x, t->y, t->z)); P->fallen = mb_model(&f); P->hasFallen = 1; }
            DrawModel(P->fallen, (Vector3){0, 0, 0}, 1.0f, WHITE);
        } else {
            rlRotatef(atan2f(-P->dz, P->dx) * RAD2DEG, 0, 1, 0);
            DrawModel(poleModel, (Vector3){0, 0, 0}, 1.0f, WHITE);
        }
        rlPopMatrix();
    }
}

static void draw_trees(const World *w, Vector3 eye) {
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

static void draw_tree_shadows(Vector3 eye) {
    if (post_shadow_active()) return;
    for (int k = 0; k < nPatchList; k++) { int i = patchList[k]; if (patchHas[i] && patch_visible(i, eye, 600.0f)) DrawModel(shadowPatch[i], (Vector3){0, 0, 0}, 1.0f, WHITE); }
}

// ---------------------------------------------------------- skid marks ----

#define MAX_SKID 6000
typedef struct { Vector3 a, b, c, d; } Skid;
static Skid skids[MAX_SKID];
static int skidCount, skidHead;
static V3 skidLast[MAX_CARS][MAX_WHEELS];
static int skidHas[MAX_CARS][MAX_WHEELS];

static int snowTracks;                          // set while snowing: all rolling wheels leave tracks

static void skids_forget(int ci) { for (int i = 0; i < MAX_WHEELS; i++) skidHas[ci][i] = 0; }

static void update_skids(World *w) {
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

static void draw_skids(void) {
    Color col = snowTracks ? (Color){70, 76, 88, 150} : (Color){20, 20, 20, 150};
    for (int i = 0; i < skidCount; i++) {
        Skid *s = &skids[i];
        DrawTriangle3D(s->a, s->c, s->b, col);
        DrawTriangle3D(s->a, s->d, s->c, col);
    }
}

// ----------------------------------------------------------------- car ----

static Color brighten(Color c, float s) {
    return (Color){(unsigned char)fminf(255, c.r + s * 255), (unsigned char)fminf(255, c.g + s * 255), (unsigned char)fminf(255, c.b + s * 255), c.a};
}

// Emissive strip along an edge: top L/R nodes q[0..1], fading toward q[2..3] by `t`.
// A light: the stretch [u0, u1] of the edge q0-q1, reaching fraction t of the way toward edge q2-q3.
static void draw_lightbar(const Car *c, const LightStrip *L, Color col) {
    V3 e0 = c->n[L->q[0]].p, e1 = c->n[L->q[1]].p, f0 = c->n[L->q[2]].p, f1 = c->n[L->q[3]].p;
    V3 a = vlerp(e0, e1, L->u0), b = vlerp(e0, e1, L->u1);
    V3 al = vlerp(a, vlerp(f0, f1, L->u0), L->t), bl = vlerp(b, vlerp(f0, f1, L->u1), L->t);
    V3 off = vscale(vnorm(vcross(vsub(e1, e0), vsub(al, a))), L->out * 0.008f);
    a = vadd(a, off); b = vadd(b, off); al = vadd(al, off); bl = vadd(bl, off);
    DrawTriangle3D(RV(a), RV(al), RV(bl), col);
    DrawTriangle3D(RV(a), RV(bl), RV(b), col);
}

// ---- materials for the paint shader
enum { MAT_UNLIT = 255, MAT_PAINT = 250, MAT_FLAME = 245, MAT_CHROME = 240, MAT_GLASS = 235, MAT_SATIN = 230, MAT_MATTE = 225, MAT_STEEL = 220, MAT_GLOSS = 215 };
static int pbrOn;                               // drawing between post_paint_begin/end
static int depthOnly;                           // drawing the shadow map: skip decals
static Color pbr(Color base, V3 n, int mat) { rlNormal3f(n.x, n.y, n.z); base.a = (unsigned char)mat; return base; }

// Paint shading for one point. Under the paint shader this just hands over the normal and a material;
// otherwise (CPU fallback) baked-style sun/ambient, a sky reflection toward grazing angles, a highlight.
static Color shade_paint(Color base, V3 n, V3 p, V3 eye, float gloss) {
    if (pbrOn) return pbr(base, n, gloss >= 0.95f ? MAT_PAINT : gloss >= 0.5f ? MAT_GLOSS : gloss > 0.05f ? MAT_SATIN : MAT_MATTE);
    if (depthOnly) return base;                 // shadow map: colour is irrelevant
    Color col = lit(base, n, 1.0f);
    V3 v = vnorm(vsub(eye, p));
    float fres = 0.10f + 0.55f * powf(1.0f - fmaxf(vdot(n, v), 0.0f), 3.0f);
    float up = fmaxf(n.y, 0.0f);
    V3 sk = vlerp(v3(ENV->horizonAway.x, ENV->horizonAway.y, ENV->horizonAway.z), v3(ENV->zenith.x, ENV->zenith.y, ENV->zenith.z), up);
    Color skc = {(unsigned char)fminf(255, 255 * powf(sk.x * 1.6f, 0.4545f)), (unsigned char)fminf(255, 255 * powf(sk.y * 1.6f, 0.4545f)), (unsigned char)fminf(255, 255 * powf(sk.z * 1.6f, 0.4545f)), 255};
    float f = fres * gloss;
    col = (Color){(unsigned char)(col.r + (skc.r - col.r) * f), (unsigned char)(col.g + (skc.g - col.g) * f), (unsigned char)(col.b + (skc.b - col.b) * f), 255};
    V3 hv = vnorm(vadd(SUN, v));
    float spec = powf(fmaxf(vdot(n, hv), 0.0f), 60.0f) * 0.6f * gloss + powf(fmaxf(vdot(n, hv), 0.0f), 8.0f) * 0.08f;
    return brighten(col, spec);
}

// An oriented box (centre, three half-axis vectors), lit per face.
static float oboxGloss = 0.6f;                  // set to 0 for matte cabin trim
static void draw_obox(V3 c, V3 ax, V3 ay, V3 az, Color col, V3 eye) {
    V3 axes[3] = {ax, ay, az};
    for (int a = 0; a < 3; a++)
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            V3 n = vscale(axes[a], (float)sgn), u = axes[(a + 1) % 3], w = axes[(a + 2) % 3];
            V3 fc = vadd(c, n);
            V3 q0 = vsub(vsub(fc, u), w), q1 = vsub(vadd(fc, u), w), q2 = vadd(vadd(fc, u), w), q3 = vadd(vsub(fc, u), w);
            Color k = oboxGloss > 0 ? shade_paint(col, vnorm(n), fc, eye, oboxGloss) : pbrOn ? pbr(col, vnorm(n), MAT_MATTE) : lit(col, vnorm(n), 1.15f);
            DrawTriangle3D(RV(q0), RV(q1), RV(q2), k); DrawTriangle3D(RV(q0), RV(q2), RV(q3), k);
        }
}

// A triangle with one normal and material.
static void ptri(V3 a, V3 b, V3 d, V3 n, Color col, int mat) {
    Color k = pbrOn ? pbr(col, n, mat) : col;
    DrawTriangle3D(RV(a), RV(b), RV(d), k);
}
// A box given its centre and three half-axis vectors.
static void pbox(V3 c, V3 ax, V3 ay, V3 az, Color col, int mat) {
    V3 axes[3] = {ax, ay, az};
    for (int a = 0; a < 3; a++)
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            V3 n = vscale(axes[a], (float)sgn), u = axes[(a + 1) % 3], w = axes[(a + 2) % 3];
            V3 fc = vadd(c, n), nn = vnorm(n);
            V3 q0 = vsub(vsub(fc, u), w), q1 = vsub(vadd(fc, u), w), q2 = vadd(vadd(fc, u), w), q3 = vadd(vsub(fc, u), w);
            ptri(q0, q1, q2, nn, col, mat); ptri(q0, q2, q3, nn, col, mat);
        }
}
// A cylinder or cone frustum from a (radius r0) to b (radius r1), smooth-shaded; caps: 1 = at a, 2 = at b.
static void pcyl(V3 a, V3 b, float r0, float r1, int sides, Color col, int mat, int caps) {
    V3 ax = vnorm(vsub(b, a));
    V3 u = vnorm(vcross(ax, fabsf(ax.y) < 0.9f ? v3(0, 1, 0) : v3(1, 0, 0))), w = vcross(ax, u);
    float len = vlen(vsub(b, a)), slope = len > 1e-5f ? (r0 - r1) / len : 0.0f;
    if (len < 0.004f) slope = r0 > r1 ? 50.0f : -50.0f;          // a flat ring: normal along the axis
    unsigned char al = (unsigned char)(pbrOn ? mat : 255);
    rlBegin(RL_TRIANGLES);
    rlColor4ub(col.r, col.g, col.b, al);
    for (int i = 0; i < sides; i++) {
        float a0 = i * 6.2831853f / sides, a1 = (i + 1) * 6.2831853f / sides;
        V3 d0 = vadd(vscale(u, cosf(a0)), vscale(w, sinf(a0))), d1 = vadd(vscale(u, cosf(a1)), vscale(w, sinf(a1)));
        V3 n0 = vnorm(vadd(d0, vscale(ax, slope))), n1 = vnorm(vadd(d1, vscale(ax, slope)));
        V3 p0 = vadd(a, vscale(d0, r0)), p1 = vadd(a, vscale(d1, r0)), q0 = vadd(b, vscale(d0, r1)), q1 = vadd(b, vscale(d1, r1));
        rlNormal3f(n0.x, n0.y, n0.z); rlVertex3f(p0.x, p0.y, p0.z); rlVertex3f(q0.x, q0.y, q0.z);
        rlNormal3f(n1.x, n1.y, n1.z); rlVertex3f(q1.x, q1.y, q1.z);
        rlNormal3f(n0.x, n0.y, n0.z); rlVertex3f(p0.x, p0.y, p0.z);
        rlNormal3f(n1.x, n1.y, n1.z); rlVertex3f(q1.x, q1.y, q1.z); rlVertex3f(p1.x, p1.y, p1.z);
        if (caps & 1) { rlNormal3f(-ax.x, -ax.y, -ax.z); rlVertex3f(a.x, a.y, a.z); rlVertex3f(p1.x, p1.y, p1.z); rlVertex3f(p0.x, p0.y, p0.z); }
        if (caps & 2) { rlNormal3f(ax.x, ax.y, ax.z); rlVertex3f(b.x, b.y, b.z); rlVertex3f(q0.x, q0.y, q0.z); rlVertex3f(q1.x, q1.y, q1.z); }
    }
    rlEnd();
}

// ---- render-only parts carried by body nodes
#define RN(r, p) ((r) * 9 + (p))                // body node: ring r, perimeter point p (C FL RKL BLL TPL TPR BLR RKR FR)
static V3 part(const Car *c, int node, float x, float y, float z) {   // a car-local point, moved with a nearby node
    V3 d = vsub(v3(x, y, z), c->rest[node]);
    return vadd(c->n[node].p, vadd(vadd(vscale(c->fwd, d.x), vscale(c->up, d.y)), vscale(c->right, d.z)));
}
static void lbox(const Car *c, int node, float x0, float x1, float y0, float y1, float z0, float z1, Color col, int mat) {
    pbox(part(c, node, 0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1)), vscale(c->fwd, 0.5f * (x1 - x0)), vscale(c->up, 0.5f * (y1 - y0)), vscale(c->right, 0.5f * (z1 - z0)), col, mat);
}

static const Color CHROME = {236, 238, 242, 255}, FLAME_RED = {190, 22, 14, 255};

// The semi's brightwork and fenders: bumper, grille, lamps, air cleaners, stacks, tanks, visor, mirrors.
static void draw_semi_parts(const Car *c) {
    const Color dark = {20, 20, 22, 255}, steel = {70, 72, 78, 255};
    const float NOSE = c->def->st[0].x;
    Color blue = {(unsigned char)(c->color.x * 255), (unsigned char)(c->color.y * 255), (unsigned char)(c->color.z * 255), 255};
    int n0 = RN(0, 0);
    // Bumper: a deep chrome blade across the full width, with a lower lip.
    lbox(c, n0, 3.84f, 4.02f, -0.14f, 0.34f, -1.23f, 1.23f, CHROME, MAT_CHROME);
    lbox(c, n0, 3.80f, 3.98f, -0.20f, -0.14f, -1.18f, 1.18f, CHROME, MAT_CHROME);
    // Grille: dark core behind vertical chrome bars, inside the chrome shell (the nose face).
    lbox(c, n0, 3.800f, 3.812f, 0.54f, 1.30f, -0.50f, 0.50f, dark, MAT_MATTE);
    for (int i = 0; i < 15; i++) {
        float z = -0.47f + i * (0.94f / 14.0f);
        lbox(c, n0, 3.806f, 3.832f, 0.55f, 1.29f, z - 0.013f, z + 0.013f, CHROME, MAT_CHROME);
    }
    lbox(c, n0, 3.80f, 3.84f, 1.30f, 1.36f, -0.56f, 0.56f, CHROME, MAT_CHROME);     // shell header and sill
    lbox(c, n0, 3.80f, 3.84f, 0.48f, 0.54f, -0.60f, 0.60f, CHROME, MAT_CHROME);
    for (int sd = -1; sd <= 1; sd += 2) {
        float z = (float)sd;
        int rk0 = RN(0, sd < 0 ? 2 : 7), ax = RN(3, sd < 0 ? 2 : 7), cowl = RN(6, sd < 0 ? 3 : 6);
        int door = RN(8, sd < 0 ? 3 : 6), cabR = RN(10, sd < 0 ? 3 : 6), cabRT = RN(10, sd < 0 ? 4 : 5), tankN = RN(9, sd < 0 ? 2 : 7);
        // Twin-lamp headlight pod on a bracket beside the grille.
        lbox(c, rk0, 3.60f, 3.80f, 0.60f, 0.86f, z * 0.68f, z * 1.14f, CHROME, MAT_CHROME);
        lbox(c, rk0, 3.50f, 3.62f, 0.66f, 0.80f, z * 0.60f, z * 0.72f, steel, MAT_SATIN);
        // Front fender: an arc over the tyre, flame-painted.
        {
            const float cx = 2.95f, cy = -0.02f, R = 0.70f, zi = 0.63f, zo = 1.25f;
            V3 prevI = {0}, prevO = {0}, prevL = {0};
            for (int k = 0; k <= 14; k++) {
                float a = (-22.0f + k * (222.0f / 14.0f)) * DEG2RAD;
                float x = cx + R * cosf(a), y = cy + R * sinf(a);
                V3 pi = part(c, ax, x, y, z * zi), po = part(c, ax, x, y, z * zo);
                V3 pl = part(c, ax, cx + (R - 0.09f) * cosf(a), cy + (R - 0.09f) * sinf(a), z * (zo + 0.005f));
                if (k) {
                    V3 n = vnorm(vadd(vscale(c->fwd, cosf(a)), vscale(c->up, sinf(a))));
                    Color col = pbrOn ? pbr(FLAME_RED, n, MAT_FLAME) : FLAME_RED;
                    rlBegin(RL_TRIANGLES);
                    rlColor4ub(col.r, col.g, col.b, col.a);
                    #define FV(p, zz, xx, yy) rlTexCoord2f(NOSE - (xx) + 0.9f, (yy) + 1.3f - (zz)); rlVertex3f((p).x, (p).y, (p).z)
                    float xp = cx + R * cosf(a - 222.0f / 14.0f * DEG2RAD), yp = cy + R * sinf(a - 222.0f / 14.0f * DEG2RAD);
                    FV(prevI, zi, xp, yp); FV(prevO, zo, xp, yp); FV(po, zo, x, y);
                    FV(prevI, zi, xp, yp); FV(po, zo, x, y); FV(pi, zi, x, y);
                    V3 no = vscale(c->right, z);
                    rlNormal3f(no.x, no.y, no.z);                           // outer lip
                    FV(prevO, zo, xp, yp); FV(prevL, zo + 0.3f, xp, yp); FV(pl, zo + 0.3f, x, y);
                    FV(prevO, zo, xp, yp); FV(pl, zo + 0.3f, x, y); FV(po, zo, x, y);
                    #undef FV
                    rlEnd();
                }
                prevI = pi; prevO = po; prevL = pl;
            }
        }
        // Air cleaner on the cowl.
        pcyl(part(c, cowl, 1.88f, 0.78f, z * 0.90f), part(c, cowl, 1.88f, 1.50f, z * 0.90f), 0.17f, 0.17f, 18, CHROME, MAT_CHROME, 0);
        pcyl(part(c, cowl, 1.88f, 1.50f, z * 0.90f), part(c, cowl, 1.88f, 1.58f, z * 0.90f), 0.17f, 0.09f, 18, CHROME, MAT_CHROME, 2);
        pcyl(part(c, cowl, 1.88f, 0.70f, z * 0.90f), part(c, cowl, 1.88f, 0.78f, z * 0.90f), 0.10f, 0.17f, 18, CHROME, MAT_CHROME, 1);
        lbox(c, cowl, 1.80f, 1.96f, 1.05f, 1.15f, z * 0.62f, z * 0.76f, steel, MAT_SATIN);
        // Exhaust stack: heat-shielded lower pipe, slim upper pipe; bends with the cab.
        V3 s0 = part(c, cabR, 0.20f, 0.45f, z * 1.14f), s1 = part(c, cabR, 0.20f, 1.95f, z * 1.14f), s2 = part(c, cabRT, 0.20f, 3.42f, z * 1.14f);
        pcyl(s0, s1, 0.105f, 0.105f, 16, CHROME, MAT_CHROME, 0);
        pcyl(s1, vadd(s1, vscale(vnorm(vsub(s2, s1)), 0.08f)), 0.105f, 0.07f, 16, CHROME, MAT_CHROME, 0);
        pcyl(s1, s2, 0.07f, 0.07f, 14, CHROME, MAT_CHROME, 0);
        pcyl(vadd(s2, vscale(c->up, -0.002f)), s2, 0.062f, 0.062f, 14, dark, MAT_MATTE, 2);
        lbox(c, cabR, 0.14f, 0.26f, 1.20f, 1.26f, z * 1.03f, z * 1.12f, steel, MAT_SATIN);
        // Fuel tank under the cab with its straps and a step; toolbox behind it.
        pcyl(part(c, tankN, 1.28f, 0.02f, z * 0.93f), part(c, tankN, -0.50f, 0.02f, z * 0.93f), 0.33f, 0.33f, 22, CHROME, MAT_CHROME, 3);
        for (int k = 0; k < 2; k++) {
            float x = 0.95f - k * 1.10f;
            pcyl(part(c, tankN, x + 0.03f, 0.02f, z * 0.93f), part(c, tankN, x - 0.03f, 0.02f, z * 0.93f), 0.337f, 0.337f, 22, steel, MAT_SATIN, 0);
        }
        lbox(c, tankN, 0.55f, 1.25f, 0.355f, 0.385f, z * 0.96f, z * 1.24f, CHROME, MAT_STEEL);
        lbox(c, RN(11, sd < 0 ? 2 : 7), -1.38f, -0.62f, -0.26f, 0.32f, z * 0.62f, z * 1.20f, CHROME, MAT_STEEL);
        // Door mirror on a tube bracket.
        V3 m0 = part(c, door, 1.40f, 1.56f, z * 1.06f), m1 = part(c, door, 1.42f, 1.74f, z * 1.36f), m2 = part(c, door, 1.42f, 2.18f, z * 1.36f), m3 = part(c, door, 1.40f, 2.30f, z * 1.02f);
        pcyl(m0, m1, 0.014f, 0.014f, 6, CHROME, MAT_CHROME, 0); pcyl(m1, m2, 0.014f, 0.014f, 6, CHROME, MAT_CHROME, 0); pcyl(m2, m3, 0.014f, 0.014f, 6, CHROME, MAT_CHROME, 0);
        lbox(c, door, 1.395f, 1.445f, 1.76f, 2.16f, z * 1.37f, z * 1.55f, CHROME, MAT_CHROME);
        // Rear fender over the tandem: flat top with rolled ends, painted red.
        {
            static const float PX[8] = {-2.02f, -2.08f, -2.24f, -2.50f, -4.30f, -4.56f, -4.72f, -4.78f};
            static const float PY[8] = {0.05f, 0.36f, 0.56f, 0.64f, 0.64f, 0.56f, 0.36f, 0.05f};
            int fn = RN(17, sd < 0 ? 3 : 6);
            for (int k = 0; k + 1 < 8; k++) {
                V3 a = part(c, fn, PX[k], PY[k], z * 0.50f), b = part(c, fn, PX[k], PY[k], z * 1.26f);
                V3 a2 = part(c, fn, PX[k + 1], PY[k + 1], z * 0.50f), b2 = part(c, fn, PX[k + 1], PY[k + 1], z * 1.26f);
                V3 n = vnorm(vcross(vsub(a2, a), vsub(b, a)));
                if (vdot(n, c->up) < 0 && k > 0 && k < 6) n = vscale(n, -1);
                rlTexCoord2f(0.3f, 1.0f + 0.2f * k);
                ptri(a, b, b2, n, FLAME_RED, MAT_PAINT); ptri(a, b2, a2, n, FLAME_RED, MAT_PAINT);
                V3 l = part(c, fn, PX[k], PY[k] - 0.10f, z * 1.262f), l2 = part(c, fn, PX[k + 1], PY[k + 1] - 0.10f, z * 1.262f);
                V3 no = vscale(c->right, z);
                ptri(b, l, l2, no, FLAME_RED, MAT_PAINT); ptri(b, l2, b2, no, FLAME_RED, MAT_PAINT);
            }
            lbox(c, RN(19, sd < 0 ? 2 : 7), -4.82f, -4.80f, -0.42f, 0.10f, z * 0.60f, z * 1.22f, dark, MAT_MATTE);      // mud flap
        }
        // Air horn on the roof.
        pcyl(part(c, RN(8, sd < 0 ? 4 : 5), 0.95f, 2.53f, z * 0.34f), part(c, RN(8, sd < 0 ? 4 : 5), 1.42f, 2.55f, z * 0.34f), 0.025f, 0.065f, 10, CHROME, MAT_CHROME, 0);
    }
    // Sun visor over the windshield, raked down.
    {
        V3 f = vnorm(vadd(vscale(c->fwd, 0.90f), vscale(c->up, -0.42f))), u = vnorm(vcross(c->right, f));
        V3 ctr = vscale(vadd(part(c, RN(8, 4), 1.60f, 2.37f, -0.5f), part(c, RN(8, 5), 1.60f, 2.37f, 0.5f)), 0.5f);
        pbox(ctr, vscale(f, 0.19f), vscale(u, 0.018f), vscale(c->right, 0.99f), CHROME, MAT_CHROME);
    }
    // Roof marker lamp bases.
    for (int k = 0; k < 5; k++) lbox(c, RN(8, k < 2 ? 4 : 5), 1.20f, 1.34f, 2.44f, 2.50f, -0.76f + k * 0.38f - 0.04f, -0.76f + k * 0.38f + 0.04f, CHROME, MAT_CHROME);
    // Windshield centre post.
    pcyl(part(c, RN(7, 4), 1.555f, 1.58f, 0), part(c, RN(8, 4), 1.365f, 2.42f, 0), 0.022f, 0.022f, 6, blue, MAT_PAINT, 0);
    // Fifth wheel on the frame deck.
    pcyl(part(c, RN(17, 0), -3.40f, 0.46f, 0), part(c, RN(17, 0), -3.40f, 0.56f, 0), 0.50f, 0.50f, 24, steel, MAT_SATIN, 2);
    lbox(c, RN(17, 0), -4.05f, -3.70f, 0.47f, 0.53f, -0.30f, 0.30f, steel, MAT_SATIN);
}

// One wheel: tyre with rounded shoulders, then the wheel face in the vehicle's style.
static void draw_wheel(const Car *c, int i) {
    const Wheel *W = &c->w[i];
    const VehicleDef *D = c->def;
    const Color rubber = {30, 30, 32, 255};
    float R = D->wheelR, wid = (i >= 2 && D->wheelWR > 0) ? D->wheelWR : D->wheelW;
    V3 axis = vrot(c->right, c->up, W->steerAngle);
    float out = (i % 2 == 0) ? -1.0f : 1.0f;                  // left wheels sit at -right
    V3 n = vscale(axis, out), ctr = W->hub;
    V3 a = vsub(ctr, vscale(n, wid * 0.5f)), b = vadd(ctr, vscale(n, wid * 0.5f));
    float sh = fminf(0.05f, wid * 0.2f);
    float rimR = R * (D->wheelStyle == 2 ? 0.58f : D->wheelStyle == 1 ? 0.74f : 0.68f);
    int dual = D->wheelStyle == 2 && i >= 2;
    pcyl(a, vadd(a, vscale(n, sh)), R * 0.92f, R, 26, rubber, MAT_MATTE, 1);
    if (dual) {                                               // two tyres with a groove between them
        float tw = (wid - 0.05f) * 0.5f;
        pcyl(vadd(a, vscale(n, sh)), vadd(a, vscale(n, tw)), R, R, 26, rubber, MAT_MATTE, 0);
        pcyl(vadd(a, vscale(n, tw)), vadd(a, vscale(n, tw + 0.05f)), R * 0.86f, R * 0.86f, 26, (Color){12, 12, 13, 255}, MAT_MATTE, 0);
        pcyl(vadd(a, vscale(n, tw)), vadd(a, vscale(n, tw + 0.001f)), R, R * 0.86f, 26, rubber, MAT_MATTE, 0);
        pcyl(vadd(a, vscale(n, tw + 0.049f)), vadd(a, vscale(n, tw + 0.05f)), R * 0.86f, R, 26, rubber, MAT_MATTE, 0);
        pcyl(vadd(a, vscale(n, tw + 0.05f)), vsub(b, vscale(n, sh)), R, R, 26, rubber, MAT_MATTE, 0);
    } else pcyl(vadd(a, vscale(n, sh)), vsub(b, vscale(n, sh)), R, R, 26, rubber, MAT_MATTE, 0);
    pcyl(vsub(b, vscale(n, sh)), b, R, R * 0.92f, 26, rubber, MAT_MATTE, 0);
    pcyl(b, vadd(b, vscale(n, 0.001f)), R * 0.92f, rimR, 26, rubber, MAT_MATTE, 0);       // sidewall
    V3 fw = vcross(c->up, axis);
    if (D->wheelStyle == 2) {                                 // polished truck wheels
        if (dual) {                                           // deep dish with a hub in the bottom
            V3 in = vsub(b, vscale(n, 0.16f));
            pcyl(in, b, rimR * 0.50f, rimR, 26, CHROME, MAT_CHROME, 0);
            pcyl(in, vadd(in, vscale(n, 0.001f)), rimR * 0.50f, 0.0f, 20, CHROME, MAT_STEEL, 0);
            pcyl(in, vadd(in, vscale(n, 0.13f)), R * 0.20f, R * 0.14f, 14, CHROME, MAT_CHROME, 2);
            for (int k = 0; k < 10; k++) {
                V3 d = vrot(fw, axis, W->spin + k * 0.628318f), p = vadd(in, vscale(d, rimR * 0.40f));
                pcyl(p, vadd(p, vscale(n, 0.035f)), 0.016f, 0.016f, 6, CHROME, MAT_CHROME, 2);
            }
        } else {                                              // front: shallow dish, domed hub cap
            V3 f1 = vadd(b, vscale(n, 0.035f));
            pcyl(b, f1, rimR, rimR * 0.82f, 26, CHROME, MAT_CHROME, 0);
            pcyl(f1, vsub(f1, vscale(n, 0.03f)), rimR * 0.82f, rimR * 0.40f, 26, CHROME, MAT_CHROME, 0);
            pcyl(vsub(f1, vscale(n, 0.03f)), vadd(f1, vscale(n, 0.09f)), R * 0.24f, R * 0.13f, 16, CHROME, MAT_CHROME, 2);
            for (int k = 0; k < 10; k++) {
                V3 d = vrot(fw, axis, W->spin + k * 0.628318f), p = vadd(vsub(f1, vscale(n, 0.02f)), vscale(d, rimR * 0.56f));
                pcyl(p, vadd(p, vscale(n, 0.035f)), 0.016f, 0.016f, 6, CHROME, MAT_CHROME, 2);
            }
            for (int k = 0; k < 5; k++) {                     // hand holes show the wheel turning
                V3 d = vrot(fw, axis, W->spin + 0.3f + k * 1.25664f), p = vadd(vsub(f1, vscale(n, 0.012f)), vscale(d, rimR * 0.70f));
                pcyl(p, vadd(p, vscale(n, 0.002f)), 0.035f, 0.035f, 8, (Color){14, 14, 16, 255}, MAT_MATTE, 2);
            }
        }
        return;
    }
    if (D->wheelStyle == 1) {                                 // dark alloy: barrel, ten spokes, lip, cap
        V3 f1 = vadd(b, vscale(n, 0.002f)), f2 = vadd(b, vscale(n, 0.007f)), f3 = vadd(b, vscale(n, 0.014f));
        pcyl(b, f1, rimR, rimR, 28, (Color){96, 98, 104, 255}, MAT_STEEL, 2);
        pcyl(f1, vadd(f1, vscale(n, 0.001f)), rimR * 0.93f, rimR * 0.93f, 28, (Color){12, 12, 14, 255}, MAT_MATTE, 2);
        V3 nn = vnorm(n);
        for (int k = 0; k < 10; k++) {
            float ang = W->spin + (k >> 1) * 1.25664f + (k & 1 ? 0.16f : -0.16f);
            V3 d = vrot(fw, axis, ang), sd = vcross(axis, d);
            float w0 = R * 0.055f, w1 = R * 0.030f;
            V3 r0 = vadd(f2, vscale(d, R * 0.13f)), r1 = vadd(f2, vscale(d, R * 0.69f));
            V3 q0 = vsub(r0, vscale(sd, w0)), q1 = vadd(r0, vscale(sd, w0)), q2 = vadd(r1, vscale(sd, w1)), q3 = vsub(r1, vscale(sd, w1));
            ptri(q0, q1, q2, nn, (Color){150, 152, 160, 255}, MAT_STEEL); ptri(q0, q2, q3, nn, (Color){150, 152, 160, 255}, MAT_STEEL);
        }
        pcyl(f2, f3, R * 0.17f, R * 0.14f, 14, (Color){50, 50, 56, 255}, MAT_SATIN, 2);
        return;
    }
    pcyl(b, vadd(b, vscale(n, 0.006f)), rimR, rimR * 0.97f, 24, (Color){168, 170, 176, 255}, MAT_STEEL, 2);   // flat aero cover
    for (int s = 0; s < 6; s++) {                             // cover segments show rotation
        V3 dir = vrot(fw, axis, W->spin + s * 1.0472f), sd = vcross(axis, dir);
        V3 f0 = vadd(b, vscale(n, 0.008f)), e = vadd(f0, vscale(dir, rimR * 0.96f));
        ptri(vsub(f0, vscale(sd, 0.012f)), vadd(f0, vscale(sd, 0.012f)), vadd(e, vscale(sd, 0.012f)), vnorm(n), (Color){74, 76, 80, 255}, MAT_SATIN);
        ptri(vsub(f0, vscale(sd, 0.012f)), vadd(e, vscale(sd, 0.012f)), vsub(e, vscale(sd, 0.012f)), vnorm(n), (Color){74, 76, 80, 255}, MAT_SATIN);
    }
}


// A soft-body airliner, drawn from its current node positions so dents and bends show.
static V3 afN[MAX_NODES];
// Skin whose frame has pulled apart is gone: don't stretch a triangle across the gap.
static int af_torn(const Car *c, const Tri *t) {
    for (int e = 0; e < 3; e++) {
        V3 d = vsub(c->n[t->v[e]].p, c->n[t->v[(e + 1) % 3]].p);
        if (vdot(d, d) > 2.1f * t->e0[e] * t->e0[e]) return 1;       // an edge 45% longer than built
    }
    return 0;
}
static int af_split(const Car *c, int a, int b) {                   // have two nodes moved well apart?
    V3 d = vsub(c->n[a].p, c->n[b].p), r = vsub(c->rest[a], c->rest[b]);
    return vdot(d, d) > 2.1f * vdot(r, r);
}
static V3 af_lerp_out(const Airframe *A, int a, int b, float t, float out) {
    V3 p = vlerp(A->c.n[a].p, A->c.n[b].p, t);
    return vadd(p, vscale(vnorm(vlerp(afN[a], afN[b], t)), out));
}
// Helicopter parts that aren't skin: the rotors (turning with the rotor angle, coning up under load
// and drooping at rest, splintered stubs once they've struck something), mast and head, skid tubes.
static void heli_blade(V3 hub, V3 axis, V3 d, float r0, float r1, float cone, float chord, Color col) {
    V3 root = vadd(hub, vscale(d, r0)), tip = vadd(vadd(hub, vscale(d, r1)), vscale(axis, cone));
    V3 span = vscale(vsub(tip, root), 0.5f), ch = vnorm(vcross(axis, d));
    V3 thick = vnorm(vcross(ch, span));
    pbox(vadd(root, span), span, vscale(thick, 0.035f), vscale(ch, chord * 0.5f), col, MAT_SATIN);
}
static void draw_heli_parts(const Airframe *A, V3 eye) {
    const Car *c = &A->c;
    Color dark = {38, 40, 44, 255}, metal = {150, 152, 158, 255}, blade = {52, 54, 58, 255};
    V3 m0 = c->n[A->mast[0]].p, hub = c->n[A->mast[1]].p;
    V3 axis = vnorm(vsub(hub, m0));
    if (!af_split(c, A->mast[0], A->mast[1])) {
        pcyl(vsub(m0, vscale(axis, 0.15f)), hub, 0.11f, 0.09f, 10, metal, MAT_STEEL, 0);
        pcyl(vsub(hub, vscale(axis, 0.12f)), vadd(hub, vscale(axis, 0.14f)), 0.26f, 0.20f, 12, dark, MAT_SATIN, 3);
        V3 e1 = vnorm(vsub(A->fwd, vscale(axis, vdot(A->fwd, axis)))), e2 = vcross(axis, e1);
        float cone = A->rpm < 0.35f ? -0.38f * (1.0f - A->rpm / 0.35f) : 0.22f * fminf(A->lift, 1.4f);
        for (int b = 0; b < 3; b++) {
            float a = A->rotorAngle + b * 2.0943951f;
            V3 d = vadd(vscale(e1, cosf(a)), vscale(e2, sinf(a)));
            float len = A->rotorBroken ? 0.6f + 0.35f * (float)((A->seed >> (b * 3)) & 7) / 7.0f : 5.35f;
            heli_blade(hub, axis, d, 0.22f, len, A->rotorBroken ? 0.0f : cone, 0.30f, blade);
            if (!A->rotorBroken) heli_blade(hub, axis, d, len - 0.55f, len, cone + 0.004f, 0.305f, (Color){210, 210, 214, 255});   // painted tips
        }
    }
    // Tail rotor: two blades turning in the boom's vertical plane, on the left of the fin.
    V3 tr = c->n[A->trHub].p, tax = vscale(A->right, -1.0f);
    pcyl(tr, vadd(tr, vscale(A->right, 0.22f)), 0.06f, 0.06f, 8, metal, MAT_STEEL, 0);
    for (int b = 0; b < 2; b++) {
        float a = A->trAngle + b * 3.14159265f;
        V3 d = vadd(vscale(A->fwd, cosf(a)), vscale(A->up, sinf(a)));
        heli_blade(tr, tax, d, 0.08f, A->tailBroken ? 0.25f : 0.82f, 0.0f, 0.16f, blade);
    }
    // Skids and cross tubes.
    for (int sd = 0; sd < 2; sd++) {
        const int *S = A->skid[sd];
        for (int i = 0; i + 1 < 5; i++) if (!af_split(c, S[i], S[i + 1])) pcyl(c->n[S[i]].p, c->n[S[i + 1]].p, 0.05f, 0.05f, 8, metal, MAT_STEEL, 0);
        int fl = sd ? 4 : 1;                                      // belt node on this side, where the tube meets the floor
        for (int f = 0; f < 2; f++) {
            int foot = S[1 + 2 * f], top = A->ring[f ? 3 : 1][fl];
            if (af_split(c, foot, top)) continue;
            V3 a = c->n[foot].p, b = vlerp(c->n[top].p, c->n[A->ring[f ? 3 : 1][sd ? 5 : 0]].p, 0.6f);
            pcyl(a, b, 0.045f, 0.045f, 8, metal, MAT_STEEL, 0);
        }
    }
    for (int f = 0; f < 2; f++) {                                  // the cross tubes under the floor
        int a = A->ring[f ? 3 : 1][0], b = A->ring[f ? 3 : 1][5];
        pcyl(vadd(c->n[a].p, vscale(A->up, -0.12f)), vadd(c->n[b].p, vscale(A->up, -0.12f)), 0.045f, 0.045f, 8, metal, MAT_STEEL, 0);
    }
    (void)eye;
}

// Culling for the airframes (each is a few hundred immediate-mode triangles): any part of its bounds in
// front of the camera, or within reach of the shadow map's focus.
static int airframe_in_view(const Airframe *A, Camera3D cam) {
    V3 ctr = vscale(vadd(A->c.bmin, A->c.bmax), 0.5f), eye = v3(cam.position.x, cam.position.y, cam.position.z);
    V3 f = vnorm(vsub(v3(cam.target.x, cam.target.y, cam.target.z), eye));
    V3 d = vsub(ctr, eye);
    if (vdot(d, d) > 1500.0f * 1500.0f) return 0;             // beyond that the fog has it
    return vdot(d, f) > -0.5f * vlen(vsub(A->c.bmax, A->c.bmin));
}
// Worth drawing this car? Near enough, and not well behind the camera.
static int car_in_view(const Car *c, Camera3D cam, float range) {
    V3 eye = v3(cam.position.x, cam.position.y, cam.position.z), d = vsub(c->pos, eye);
    float d2 = vdot(d, d);
    if (d2 > range * range) return 0;
    V3 f = vnorm(vsub(v3(cam.target.x, cam.target.y, cam.target.z), eye));
    return d2 < 15.0f * 15.0f || vdot(d, f) > -6.0f;
}
static int airframe_near(const Airframe *A, V3 p, float r) {
    float dx = fmaxf(fmaxf(A->c.bmin.x - p.x, p.x - A->c.bmax.x), 0.0f), dz = fmaxf(fmaxf(A->c.bmin.z - p.z, p.z - A->c.bmax.z), 0.0f);
    return dx * dx + dz * dz < r * r;
}

static void draw_airframe(const Airframe *A, int beamView, V3 eye) {
    const Car *c = &A->c;
    if (beamView) {
        for (int i = 0; i < c->nb; i++) {
            const Beam *B = &c->b[i];
            if (B->broken) continue;
            float d = fminf(fabsf(B->rest - B->rest0) / B->rest0 * 12.0f, 1.0f), s = fminf(fabsf(B->stress), 1.0f), t = fmaxf(s * 0.5f, d);
            DrawLine3D(RV(c->n[B->a].p), RV(c->n[B->b].p), (Color){(unsigned char)(60 + 195 * t), (unsigned char)(220 - 170 * t), (unsigned char)(90 - 60 * t), 255});
        }
        return;
    }
    Color liv = LIVERY[A->seed % 6];
    const Color pal[7] = {{236, 237, 240, 255}, {196, 198, 202, 255}, liv, {44, 56, 72, 255}, {205, 207, 212, 255}, {176, 178, 184, 255}, {36, 36, 40, 255}};
    // Blob shadow of the belly, wings and stabilisers (only without real shadows).
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    for (int i = 0; i < c->nt && !post_shadow_active() && !depthOnly; i++) {
        if (A->paint[i] != 1 || af_torn(c, &c->t[i])) continue;
        const Tri *t = &c->t[i];
        Vector3 p[3];
        for (int k = 0; k < 3; k++) { V3 v = c->n[t->v[k]].p; p[k] = (Vector3){v.x, lth(v.x, v.z) + 0.05f, v.z}; }
        DrawTriangle3D(p[0], p[1], p[2], (Color){0, 0, 0, 70});
        DrawTriangle3D(p[0], p[2], p[1], (Color){0, 0, 0, 70});
    }
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    // Fuselage: smooth normals from the fuselage skin only.
    for (int i = 0; i < c->nn; i++) afN[i] = v3(0, 0, 0);
    for (int i = 0; i < A->nFusTris; i++) {
        const Tri *t = &c->t[i];
        V3 a = c->n[t->v[0]].p, fn = vcross(vsub(c->n[t->v[1]].p, a), vsub(c->n[t->v[2]].p, a));
        for (int k = 0; k < 3; k++) afN[t->v[k]] = vadd(afN[t->v[k]], fn);
    }
    for (int i = 0; i < c->nn; i++) afN[i] = vnorm(afN[i]);
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < A->nFusTris; i++) {
        const Tri *t = &c->t[i];
        if (af_torn(c, t)) continue;
        Color base = pal[A->paint[i]];
        float gloss = A->paint[i] == 3 ? 1.0f : 0.55f;
        for (int k = 0; k < 3; k++) {
            V3 p = c->n[t->v[k]].p;
            Color col = shade_paint(base, afN[t->v[k]], p, eye, gloss);
            rlColor4ub(col.r, col.g, col.b, col.a);
            rlVertex3f(p.x, p.y, p.z);
        }
    }
    rlEnd();
    // Wings, engines and tail: flat-shaded, both faces of the thin parts.
    for (int i = A->nFusTris; i < c->nt; i++) {
        const Tri *t = &c->t[i];
        if (af_torn(c, t)) continue;
        V3 p[3] = {c->n[t->v[0]].p, c->n[t->v[1]].p, c->n[t->v[2]].p};
        V3 nrm = vnorm(vcross(vsub(p[1], p[0]), vsub(p[2], p[0])));
        Color col = A->paint[i] == 6 ? (pbrOn ? pbr(pal[6], nrm, MAT_MATTE) : pal[6]) : A->paint[i] == 5 && pbrOn ? pbr(pal[5], nrm, MAT_STEEL) : shade_paint(pal[A->paint[i]], nrm, p[0], eye, 0.6f);
        DrawTriangle3D(RV(p[0]), RV(p[1]), RV(p[2]), col);
        if (A->paint[i] == 2) DrawTriangle3D(RV(p[0]), RV(p[2]), RV(p[1]), shade_paint(pal[2], vscale(nrm, -1), p[0], eye, 0.6f));
    }
    if (A->kind == AC_HELI) { draw_heli_parts(A, eye); return; }
    // Window band and livery cheatline, laid on the deforming skin between frames 2 and 13.
    for (int side = 0; side < 2; side++) {
        int wl = side ? 5 : 0, wh = side ? 4 : 1, cl = side ? 6 : 9, ch = side ? 5 : 0;
        for (int i = 2; i < 13; i++) {
            const int *r0 = A->ring[i], *r1 = A->ring[i + 1];
            if (af_split(c, r0[wl], r1[wl]) || af_split(c, r0[wh], r1[wh]) || af_split(c, r0[cl], r1[cl]) || af_split(c, r0[wl], r0[wh]) || af_split(c, r1[wl], r1[wh]) || af_split(c, r0[cl], r0[ch])) continue;
            V3 a0 = af_lerp_out(A, r0[wl], r0[wh], 0.30f, 0.02f), a1 = af_lerp_out(A, r0[wl], r0[wh], 0.52f, 0.02f);
            V3 b0 = af_lerp_out(A, r1[wl], r1[wh], 0.30f, 0.02f), b1 = af_lerp_out(A, r1[wl], r1[wh], 0.52f, 0.02f);
            Color g = shade_paint(pal[3], afN[r0[wl]], a0, eye, 1.0f);
            DrawTriangle3D(RV(a0), RV(b0), RV(b1), g); DrawTriangle3D(RV(a0), RV(b1), RV(a1), g);
            DrawTriangle3D(RV(a0), RV(b1), RV(b0), g); DrawTriangle3D(RV(a0), RV(a1), RV(b1), g);
            V3 c0 = af_lerp_out(A, r0[cl], r0[ch], 0.62f, 0.02f), c1 = af_lerp_out(A, r0[cl], r0[ch], 0.86f, 0.02f);
            V3 d0 = af_lerp_out(A, r1[cl], r1[ch], 0.62f, 0.02f), d1 = af_lerp_out(A, r1[cl], r1[ch], 0.86f, 0.02f);
            Color lv = shade_paint(liv, afN[r0[cl]], c0, eye, 0.55f);
            DrawTriangle3D(RV(c0), RV(d0), RV(d1), lv); DrawTriangle3D(RV(c0), RV(d1), RV(c1), lv);
            DrawTriangle3D(RV(c0), RV(d1), RV(d0), lv); DrawTriangle3D(RV(c0), RV(c1), RV(d1), lv);
        }
    }
    // Landing gear: struts and wheels, following the nodes.
    V3 fwd = vnorm(vsub(c->n[A->noseNode].p, c->n[A->tailNode].p)), ax = vnorm(vcross(fwd, v3(0, 1, 0)));
    Color strut = {150, 150, 156, 255}, tyre = {30, 30, 32, 255};
    for (int g = 0; g < 3; g++) {
        V3 w0 = c->n[A->gearWheel[g][0]].p, w1 = c->n[A->gearWheel[g][1]].p, top = c->n[A->gear[g][1]].p;
        if (af_split(c, A->gearWheel[g][0], A->gear[g][1]) || af_split(c, A->gearWheel[g][0], A->gearWheel[g][1])) continue;   // leg torn off
        float r = g ? 0.55f : 0.4f;
        V3 hub = vadd(vscale(vadd(w0, w1), 0.5f), v3(0, r, 0));
        pcyl(hub, top, 0.14f, 0.14f, 8, strut, MAT_STEEL, 0);
        for (int k = 0; k < 2; k++) {
            V3 wc = vadd(k ? w1 : w0, v3(0, r, 0));
            V3 off = g ? vscale(ax, 0.45f) : v3(0, 0, 0);
            for (int sgn = -1; sgn <= (g ? 1 : -1); sgn += 2) {
                V3 cc = vadd(wc, vscale(off, (float)sgn));
                pcyl(vsub(cc, vscale(ax, 0.17f)), vadd(cc, vscale(ax, 0.17f)), r, r, 14, tyre, MAT_MATTE, 3);
            }
        }
    }
}

static int flying;                              // 0 driving, 1 flying the airliner, 2 the helicopter (Tab on the airport map)

// ---------------------------------------------------------------- on foot ----
// Press F to get out of whatever you are in (a car slowed to a crawl, an aircraft on the ground) and
// walk; F again beside a car, the flyable airliner or the helicopter gets you in. The walker is a
// simple kinematic body: it turns with A/D, walks with W/S (Shift runs), jumps with Space, stands on
// the ground, is stopped by walls and trunks, swims in the sea, and a car that hits it knocks it down.
static int onFoot;
typedef struct { V3 p, v; float hdg, phase, down, swim; int ground; } Walker;
static Walker me;
static V3 me_fwd(void) { return v3(cosf(me.hdg), 0, sinf(me.hdg)); }
static int me_blocked(const World *w, float x, float z, float y) {
    for (float h = 0.45f; h < 1.7f; h += 0.6f)
        for (int k = 0; k < 4; k++) {
            float a = k * 1.5707963f;
            if (world_point_solid(w, v3(x + 0.28f * cosf(a), y + h, z + 0.28f * sinf(a)))) return 1;
        }
    return 0;
}
static void me_place(const World *w, V3 p, float hdg) {
    me.p = v3(p.x, fmaxf(lth(p.x, p.z), p.y), p.z); me.v = v3(0, 0, 0);
    me.hdg = hdg; me.phase = 0; me.down = 0; me.ground = 1;
    (void)w;
}
static void me_update(World *w, float dt, float turn, float walk, int run, int jump) {
    if (dt <= 0) return;
    if (me.down > 0) { me.down -= dt; turn = walk = 0; jump = 0; run = 0; }
    me.hdg += turn * 2.6f * dt;
    float g = lth(me.p.x, me.p.z);
    int water = lsea(me.p.x, me.p.z) > 0 && g < AP_SEA_Y - 1.4f;
    float want = walk > 0 ? (run ? 6.2f : 1.9f) : walk < 0 ? -1.3f : 0.0f;
    if (water) want *= 0.6f;
    V3 f = me_fwd();
    float k = fminf(1.0f, dt * (me.ground || water ? 9.0f : 1.0f));          // little steering in the air
    me.v.x += (f.x * want - me.v.x) * k; me.v.z += (f.z * want - me.v.z) * k;
    if (water) { me.v.y = (AP_SEA_Y - 1.25f - me.p.y) * 3.0f; me.swim = 1; }
    else { me.v.y -= 9.81f * dt; me.swim = 0; }
    if (jump && me.ground && !water) me.v.y = 4.3f;
    float nx = me.p.x + me.v.x * dt, nz = me.p.z + me.v.z * dt;
    if (!me_blocked(w, nx, nz, me.p.y)) { me.p.x = nx; me.p.z = nz; }        // slide along walls
    else if (!me_blocked(w, nx, me.p.z, me.p.y)) { me.p.x = nx; me.v.z = 0; }
    else if (!me_blocked(w, me.p.x, nz, me.p.y)) { me.p.z = nz; me.v.x = 0; }
    else { me.v.x = me.v.z = 0; }
    me.p.y += me.v.y * dt;
    g = lth(me.p.x, me.p.z);
    me.ground = me.p.y <= g + 0.02f;
    if (me.p.y < g) { me.p.y = g; if (me.v.y < 0) me.v.y = 0; }
    float sp = sqrtf(me.v.x * me.v.x + me.v.z * me.v.z);
    me.phase += sp * dt * (sp > 3.0f ? 2.2f : 3.1f);
    // A car going faster than a jog that reaches you knocks you flying.
    for (int i = 0; i < w->ncars && me.down <= 0; i++) {
        const Car *c = &w->cars[i];
        if (!c->active || vlen(c->vel) < 4.0f) continue;
        V3 q = vadd(me.p, v3(0, 0.9f, 0));
        if (q.x < c->bmin.x - 0.2f || q.x > c->bmax.x + 0.2f || q.z < c->bmin.z - 0.2f || q.z > c->bmax.z + 0.2f || q.y > c->bmax.y + 0.3f) continue;
        V3 d = vsub(q, c->pos); d.y = 0;
        if (vdot(d, c->vel) < -1.0f) continue;                                  // it is driving away from you
        me.v = vadd(vscale(c->vel, 0.9f), v3(0, 3.0f + 0.1f * vlen(c->vel), 0));
        me.p.y += 0.1f; me.down = 2.5f; me.ground = 0;
        audio_play(SND_CRASH, fminf(0.6f, vlen(c->vel) * 0.03f), q.x, q.y, q.z);
    }
}
// A soft shadow on the ground under the walker (it casts none into the sun's shadow map).
static void draw_walker_shadow(void) {
    float g = lth(me.p.x, me.p.z), lift = fmaxf(me.p.y - g, 0.0f), k = 1.0f / (1.0f + lift * 0.8f);
    V3 F = me_fwd(), R = v3(-F.z, 0, F.x), c = v3(me.p.x, g + 0.03f, me.p.z);
    float rf = me.down > 0 ? 0.95f : 0.32f, rr = me.down > 0 ? 0.35f : 0.30f;
    if (me.down > 0) c = vadd(c, vscale(F, 0.7f));
    unsigned char a = (unsigned char)(110 * k);
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < 16; i++) {
        float a0 = 6.2831853f * i / 16, a1 = 6.2831853f * (i + 1) / 16;
        V3 p0 = vadd(c, vadd(vscale(F, cosf(a0) * rf), vscale(R, sinf(a0) * rr))), p1 = vadd(c, vadd(vscale(F, cosf(a1) * rf), vscale(R, sinf(a1) * rr)));
        p0.y = lth(p0.x, p0.z) + 0.03f; p1.y = lth(p1.x, p1.z) + 0.03f;
        rlColor4ub(0, 0, 0, a); rlVertex3f(c.x, c.y, c.z);
        rlColor4ub(0, 0, 0, 0); rlVertex3f(p1.x, p1.y, p1.z); rlVertex3f(p0.x, p0.y, p0.z);
    }
    rlEnd();
}
// The walker: legs and arms swinging as it goes, laid flat while knocked down.
static void draw_walker(void) {
    V3 F = me_fwd(), U = v3(0, 1, 0), R = v3(-F.z, 0, F.x), base = me.p;
    if (me.down > 0) { V3 nU = F; F = vscale(U, -1); U = nU; base = vadd(base, v3(0, 0.15f, 0)); }
    if (me.swim) base = vadd(base, v3(0, 0.0f, 0));
    float sp = sqrtf(me.v.x * me.v.x + me.v.z * me.v.z), sw = fminf(1.0f, sp / 2.0f) * (sp > 3.0f ? 0.75f : 0.5f), s = sinf(me.phase);
    if (me.down > 0 || !me.ground) sw *= 0.3f;
    Color jeans = {44, 58, 92, 255}, shirt = {196, 78, 32, 255}, skin = {214, 170, 136, 255}, hair = {52, 38, 28, 255}, shoe = {30, 30, 32, 255};
    #define P(x, y, z) vadd(base, vadd(vadd(vscale(F, x), vscale(U, y)), vscale(R, z)))
    for (int sd = -1; sd <= 1; sd += 2) {               // legs from the hips, arms from the shoulders, swinging opposite
        float a = sw * s * sd;
        V3 d = vadd(vscale(F, sinf(a)), vscale(U, -cosf(a))), n = vadd(vscale(F, cosf(a)), vscale(U, sinf(a)));
        V3 hip = P(0, 0.92f, sd * 0.11f);
        pbox(vadd(hip, vscale(d, 0.44f)), vscale(n, 0.085f), vscale(d, 0.44f), vscale(R, 0.08f), jeans, MAT_MATTE);
        pbox(vadd(vadd(hip, vscale(d, 0.88f)), vscale(n, 0.05f)), vscale(n, 0.13f), vscale(d, 0.04f), vscale(R, 0.07f), shoe, MAT_SATIN);
        float b = -0.9f * a;
        V3 e = vadd(vscale(F, sinf(b)), vscale(U, -cosf(b))), m = vadd(vscale(F, cosf(b)), vscale(U, sinf(b)));
        V3 sh = P(0, 1.42f, sd * 0.25f);
        pbox(vadd(sh, vscale(e, 0.30f)), vscale(m, 0.06f), vscale(e, 0.30f), vscale(R, 0.055f), shirt, MAT_MATTE);
        pbox(vadd(sh, vscale(e, 0.64f)), vscale(m, 0.05f), vscale(e, 0.05f), vscale(R, 0.045f), skin, MAT_SATIN);
    }
    pbox(P(0, 1.18f, 0), vscale(F, 0.12f), vscale(U, 0.27f), vscale(R, 0.21f), shirt, MAT_MATTE);   // torso
    pbox(P(0, 1.50f, 0), vscale(F, 0.05f), vscale(U, 0.04f), vscale(R, 0.05f), skin, MAT_SATIN);    // neck
    // Head: a rounded drum with bevelled top and bottom, a short crop of hair, and a face.
    const float hr = 0.112f;
    pcyl(P(0, 1.535f, 0), P(0, 1.56f, 0), hr * 0.80f, hr, 16, skin, MAT_SATIN, 1);
    pcyl(P(0, 1.56f, 0), P(0, 1.715f, 0), hr, hr, 16, skin, MAT_SATIN, 0);
    pcyl(P(0, 1.715f, 0), P(0, 1.745f, 0), hr, hr * 0.80f, 16, skin, MAT_SATIN, 2);
    pcyl(P(-0.012f, 1.705f, 0), P(-0.012f, 1.735f, 0), hr + 0.006f, hr + 0.006f, 16, hair, MAT_MATTE, 0);   // hair, short at the front
    pcyl(P(-0.012f, 1.735f, 0), P(-0.012f, 1.762f, 0), hr + 0.006f, hr * 0.78f, 16, hair, MAT_MATTE, 2);
    const Color ink = {24, 20, 18, 255};
    for (int sd = -1; sd <= 1; sd += 2) {               // eyes
        float x = sd * 0.038f, d = sqrtf(hr * hr - x * x) + 0.003f;
        pbox(P(d, 1.668f, x), vscale(F, 0.004f), vscale(U, 0.017f), vscale(R, 0.009f), ink, MAT_SATIN);
    }
    for (int k = 0; k < 6; k++) {                       // a smile: an arc of short strokes
        float t0 = -1.0f + k / 3.0f, t1 = t0 + 1.0f / 3.0f;
        float x0 = 0.048f * t0, x1 = 0.048f * t1, y0 = 1.606f + 0.016f * t0 * t0, y1 = 1.606f + 0.016f * t1 * t1;
        float d = sqrtf(hr * hr - 0.25f * (x0 + x1) * (x0 + x1)) + 0.003f;
        V3 a = P(d, y0, x0), b = P(d, y1, x1), dir = vsub(b, a);
        float len = vlen(dir);
        V3 along = vscale(dir, 1.0f / len), across = vnorm(vcross(F, along));
        pbox(vscale(vadd(a, b), 0.5f), vscale(F, 0.004f), vscale(across, 0.0055f), vscale(along, 0.5f * len + 0.003f), ink, MAT_SATIN);
    }
    #undef P
}

// Navigation lights on the flyable airliner (emissive pass): green right tip, red left tip, white tail,
// a flashing red beacon, strobes, and landing lights at the wing roots when it's dark or you're flying.
static void draw_airliner_lights(const Airframe *A, float time, int landing) {
    const Car *c = &A->c;
    V3 rt = vadd(c->n[A->wing[0][3][0]].p, vscale(A->right, 0.15f)), lt = vsub(c->n[A->wing[1][3][0]].p, vscale(A->right, 0.15f));
    V3 tail = vsub(c->n[A->tailNode].p, vscale(A->fwd, 0.1f));
    V3 top = vadd(vscale(vadd(c->n[A->ring[6][2]].p, c->n[A->ring[6][3]].p), 0.5f), vscale(A->up, 0.12f));
    post_emissive_begin(3.0f);
    DrawCube(RV(rt), 0.3f, 0.3f, 0.3f, (Color){60, 255, 100, 255});
    DrawCube(RV(lt), 0.3f, 0.3f, 0.3f, (Color){255, 40, 30, 255});
    DrawCube(RV(tail), 0.25f, 0.25f, 0.25f, WHITE);
    if (fmodf(time, 1.0f) < 0.07f) { DrawCube(RV(rt), 0.55f, 0.55f, 0.55f, WHITE); DrawCube(RV(lt), 0.55f, 0.55f, 0.55f, WHITE); }
    if (fmodf(time + 0.5f, 1.2f) < 0.15f) DrawCube(RV(top), 0.4f, 0.4f, 0.4f, (Color){255, 30, 20, 255});
    post_emissive_end();
    if (landing) {
        post_emissive_begin(5.0f);
        for (int sd = 0; sd < 2; sd++) {
            V3 p = vadd(c->n[A->wing[sd][0][1]].p, vscale(A->fwd, 0.25f));
            DrawCube(RV(p), 0.35f, 0.35f, 0.35f, (Color){255, 250, 235, 255});
        }
        post_emissive_end();
    }
}

// The helicopter's: red on the left stabiliser tip, green on the right, white at the tail, a red
// beacon on the cowling, white strobes, and a landing light under the nose.
static void draw_heli_lights(const Airframe *A, float time, int landing) {
    const Car *c = &A->c;
    V3 r = c->n[A->stabTip[0]].p, l = c->n[A->stabTip[1]].p, t = vsub(c->n[A->tailNode].p, vscale(A->fwd, 0.08f));
    V3 top = vadd(vscale(vadd(c->n[A->ring[4][2]].p, c->n[A->ring[4][3]].p), 0.5f), vscale(A->up, 0.42f));
    V3 belly = vsub(vscale(vadd(c->n[A->ring[2][0]].p, c->n[A->ring[2][5]].p), 0.5f), vscale(A->up, 0.06f));
    post_emissive_begin(3.0f);
    DrawCube(RV(r), 0.16f, 0.16f, 0.16f, (Color){60, 255, 100, 255});
    DrawCube(RV(l), 0.16f, 0.16f, 0.16f, (Color){255, 40, 30, 255});
    DrawCube(RV(t), 0.14f, 0.14f, 0.14f, WHITE);
    if (fmodf(time + 0.3f, 1.1f) < 0.12f) { DrawCube(RV(top), 0.22f, 0.14f, 0.22f, (Color){255, 30, 20, 255}); DrawCube(RV(belly), 0.2f, 0.12f, 0.2f, (Color){255, 30, 20, 255}); }
    if (fmodf(time, 1.3f) < 0.06f) { DrawCube(RV(r), 0.3f, 0.3f, 0.3f, WHITE); DrawCube(RV(l), 0.3f, 0.3f, 0.3f, WHITE); }
    post_emissive_end();
    if (landing) {
        post_emissive_begin(5.0f);
        V3 p = vadd(vsub(c->n[A->noseNode].p, vscale(A->up, 0.25f)), vscale(A->fwd, -0.25f));
        DrawCube(RV(p), 0.22f, 0.12f, 0.22f, (Color){255, 250, 235, 255});
        post_emissive_end();
    }
}

static V3 nodeN[MAX_NODES];

static const Color INTERIOR = {66, 66, 70, 255};          // headliner / pillar trim

// From inside the cabin: dashboard, instrument binnacle, steering wheel (turned with the front wheels)
// and rear-view mirror, all placed in car-local coordinates so they move with the body.
static void draw_interior(const Car *c, V3 eye) {
    const VehicleDef *d = c->def;
    V3 F = c->fwd, U = c->up, Rt = c->right, S = d->seat;
    Color dash = {48, 48, 52, 255}, dark = {28, 28, 30, 255};
    oboxGloss = 0.0f;
    V3 dc = car_local_to_world(c, v3(d->dashX - 0.28f, d->dashY - 0.10f, 0));
    draw_obox(dc, vscale(F, 0.28f), vscale(U, 0.10f), vscale(Rt, d->beltHalf * 0.92f), dash, eye);
    V3 bz = car_local_to_world(c, v3(S.x + 0.66f, d->dashY + 0.035f, S.z));
    draw_obox(bz, vscale(F, 0.09f), vscale(U, 0.045f), vscale(Rt, 0.19f), dark, eye);
    // Steering wheel on a column tilted up toward the driver.
    V3 hub = car_local_to_world(c, v3(S.x + 0.44f, S.y - 0.33f, S.z));
    V3 ax = vnorm(vadd(vscale(F, -0.94f), vscale(U, 0.34f)));
    float turn = c->steer * 14.0f;                       // ~14:1 steering ratio
    V3 u = vrot(Rt, ax, turn), v = vcross(ax, u);
    const float R = 0.19f;
    Color rim = {26, 26, 28, 255};
    for (int i = 0; i < 24; i++) {
        float a0 = 6.2831853f * i / 24, a1 = 6.2831853f * (i + 1) / 24;
        V3 p0 = vadd(hub, vadd(vscale(u, cosf(a0) * R), vscale(v, sinf(a0) * R)));
        V3 p1 = vadd(hub, vadd(vscale(u, cosf(a1) * R), vscale(v, sinf(a1) * R)));
        DrawCylinderEx(RV(p0), RV(p1), 0.017f, 0.017f, 6, rim);
    }
    const float spokes[3] = {0.0f, 3.14159f, -1.5708f};
    for (int i = 0; i < 3; i++) {
        V3 e = vadd(hub, vadd(vscale(u, cosf(spokes[i]) * R), vscale(v, sinf(spokes[i]) * R)));
        DrawCylinderEx(RV(hub), RV(e), 0.022f, 0.014f, 6, (Color){34, 34, 37, 255});
    }
    DrawCylinderEx(RV(vsub(hub, vscale(ax, 0.02f))), RV(vadd(hub, vscale(ax, 0.03f))), 0.055f, 0.05f, 12, (Color){40, 40, 44, 255});
    DrawCylinderEx(RV(vsub(hub, vscale(ax, 0.02f))), RV(vsub(hub, vscale(ax, 0.30f))), 0.03f, 0.03f, 8, dark);   // column
    // Rear-view mirror at the top of the windshield.
    V3 rm = car_local_to_world(c, v3(S.x + 0.62f, S.y + 0.14f, 0));
    draw_obox(rm, vscale(F, 0.012f), vscale(U, 0.026f), vscale(Rt, 0.085f), dark, eye);
    draw_obox(vsub(rm, vscale(F, 0.014f)), vscale(F, 0.002f), vscale(U, 0.020f), vscale(Rt, 0.078f), (Color){90, 100, 112, 255}, eye);
    DrawCylinderEx(RV(rm), RV(vadd(rm, vadd(vscale(U, 0.07f), vscale(F, 0.03f)))), 0.008f, 0.008f, 6, dark);
    oboxGloss = 0.6f;
}

// A pillar segment: a flattened bar between two body nodes, nudged toward the cabin centre.
static void pillar_seg(const Car *c, V3 a, V3 b, float w, V3 eye) {
    V3 mid = vscale(vadd(a, b), 0.5f), ax = vscale(vsub(b, a), 0.5f);
    V3 in = vsub(c->pos, mid); in = vnorm(vsub(in, vscale(c->up, vdot(in, c->up))));   // horizontal, toward the centre
    V3 side = vnorm(vcross(ax, in));
    mid = vadd(mid, vscale(in, 0.025f));
    draw_obox(mid, vadd(ax, vscale(vnorm(ax), 0.02f)), vscale(side, w), vscale(in, 0.03f), INTERIOR, eye);
}

// Seats: cushion, reclined backrest and headrest, in car-local coordinates around (x, z).
static void draw_seat(const Car *c, float x, float z, float halfW, V3 eye) {
    const VehicleDef *d = c->def;
    Color fabric = {84, 82, 80, 255}, insert = {104, 100, 96, 255};
    V3 F = c->fwd, U = c->up, Rt = c->right;
    float cy = d->seat.y - 0.66f;                                       // cushion centre height
    draw_obox(car_local_to_world(c, v3(x + 0.04f, cy, z)), vscale(F, 0.25f), vscale(U, 0.06f), vscale(Rt, halfW), fabric, eye);
    draw_obox(car_local_to_world(c, v3(x + 0.05f, cy + 0.065f, z)), vscale(F, 0.20f), vscale(U, 0.005f), vscale(Rt, halfW * 0.6f), insert, eye);
    V3 bF = vrot(F, Rt, -0.26f), bU = vrot(U, Rt, -0.26f);              // backrest leans back ~15 degrees
    draw_obox(car_local_to_world(c, v3(x - 0.27f, cy + 0.34f, z)), vscale(bF, 0.06f), vscale(bU, 0.31f), vscale(Rt, halfW), fabric, eye);
    draw_obox(car_local_to_world(c, v3(x - 0.20f, cy + 0.34f, z)), vscale(bF, 0.005f), vscale(bU, 0.24f), vscale(Rt, halfW * 0.6f), insert, eye);
    draw_obox(car_local_to_world(c, v3(x - 0.36f, cy + 0.74f, z)), vscale(bF, 0.05f), vscale(bU, 0.09f), vscale(Rt, fminf(halfW, 0.13f)), fabric, eye);
}

// Cabin furniture that shows from inside, or through a broken window.
static void draw_cabin(const Car *c, V3 eye) {
    oboxGloss = 0.0f;
    for (int s = 0; s < 2; s++)                                      // A-pillars
        for (int i = 0; i + 1 < c->naPillar; i++)
            pillar_seg(c, c->n[c->aPillar[s][i]].p, c->n[c->aPillar[s][i + 1]].p, 0.045f, eye);
    pillar_seg(c, c->n[c->bPillar[0]].p, c->n[c->bPillar[1]].p, 0.06f, eye);   // B-pillars
    pillar_seg(c, c->n[c->bPillar[2]].p, c->n[c->bPillar[3]].p, 0.06f, eye);
    const VehicleDef *d = c->def;
    draw_seat(c, d->seat.x, d->seat.z, 0.24f, eye);                   // driver
    draw_seat(c, d->seat.x, -d->seat.z, 0.24f, eye);                  // front passenger
    draw_seat(c, d->rearSeatX + 0.24f, 0, d->beltHalf * 0.78f, eye);  // rear bench (headrest at the centre)
    oboxGloss = 0.6f;
}

// Signal lamps: the lit one bright (it blooms), the others dim.
static void draw_signal_lamps(int lit) {
    static const Color LAMP_COL[3] = {{255, 40, 30, 255}, {255, 170, 20, 255}, {40, 255, 120, 255}};
    for (int i = 0; i < traffic_signal_count(); i++) {
        V3 head, face, pole; int st;
        traffic_signal(i, &head, &face, &pole, &st);
        if (signal_down(i)) continue;                     // knocked over: dark
        for (int k = 0; k < 3; k++) {                     // k: 0 red (top), 1 amber, 2 green
            int state = k == 0 ? LIGHT_RED : k == 1 ? LIGHT_YELLOW : LIGHT_GREEN;
            if ((state == st) != lit) continue;
            V3 c = vadd(vadd(head, vscale(face, 0.145f)), v3(0, 0.33f - 0.33f * k, 0));
            DrawCylinderEx(RV(c), RV(vadd(c, vscale(face, 0.01f))), 0.12f, 0.12f, 12, lit ? LAMP_COL[k] : (Color){LAMP_COL[k].r / 5, LAMP_COL[k].g / 5, LAMP_COL[k].b / 5, 255});
        }
    }
}

// Instrument dials glow in the dark (emissive pass).
static void draw_gauges(const Car *c) {
    const VehicleDef *d = c->def;
    for (int k = -1; k <= 1; k += 2) {
        V3 g = car_local_to_world(c, v3(d->seat.x + 0.565f, d->dashY + 0.03f, d->seat.z + k * 0.08f));
        DrawCylinderEx(RV(g), RV(vsub(g, vscale(c->fwd, 0.004f))), 0.045f, 0.045f, 16, (Color){255, 150, 60, 255});
        DrawCylinderEx(RV(vsub(g, vscale(c->fwd, 0.005f))), RV(vsub(g, vscale(c->fwd, 0.006f))), 0.036f, 0.036f, 16, (Color){20, 14, 10, 255});
    }
}

// Panel-edge lines are queued and drawn in one run after the triangles. Interleaving DrawLine3D with
// DrawTriangle3D flips the rlgl batch between line and triangle mode, and every flip is a new draw call.
typedef struct { V3 a, b; Color col; } EdgeSeg;
static EdgeSeg edgeBuf[MAX_TRIS * 3]; static int edgeN;
static void edge_push(V3 a, V3 b, Color col) { if (edgeN < MAX_TRIS * 3) edgeBuf[edgeN++] = (EdgeSeg){a, b, col}; }
// The police SUV's roof light bar (the lenses light up in the emissive pass) and its push bar.
#define PB_X0 -0.26f
#define PB_X1 -0.02f
static void police_lens(const Car *c, int side, Color col, int mat) {       // side 0 left (red), 1 right (blue)
    float z0 = side ? 0.05f : -0.60f;
    lbox(c, RN(11, side ? 5 : 4), PB_X0 + 0.01f, PB_X1 - 0.01f, 1.60f, 1.70f, z0, z0 + 0.55f, col, mat);
}
static int police_flash(const Car *c, int side) {       // which half is lit now: two quick flashes a side, in turn
    if (!c->siren) return 0;
    double ph = fmod(game_time() * 2.4, 1.0);
    return (ph < 0.5) == (side == 0) && fmod(ph * 8.0, 1.0) < 0.6;
}
static void draw_police_parts(const Car *c) {
    Color blk = {20, 20, 22, 255};
    for (int s = 0; s < 2; s++) {
        int nd = RN(11, s ? 5 : 4);
        lbox(c, nd, PB_X0, PB_X1, 1.545f, 1.60f, s ? 0.0f : -0.62f, s ? 0.62f : 0.0f, blk, MAT_SATIN);         // base
        lbox(c, nd, PB_X0 + 0.06f, PB_X1 - 0.06f, 1.50f, 1.56f, s ? 0.40f : -0.46f, s ? 0.46f : -0.40f, blk, MAT_SATIN);   // foot
        police_lens(c, s, s ? (Color){24, 40, 120, 255} : (Color){120, 22, 20, 255}, MAT_GLOSS);
    }
    // Push bar: two uprights off the bumper, joined by two rails.
    for (int s = -1; s <= 1; s += 2) lbox(c, RN(0, s < 0 ? 3 : 6), 2.53f, 2.60f, 0.26f, 0.86f, s * 0.36f - 0.035f, s * 0.36f + 0.035f, blk, MAT_SATIN);
    lbox(c, RN(0, 4), 2.56f, 2.62f, 0.76f, 0.83f, -0.52f, 0.52f, blk, MAT_SATIN);
    lbox(c, RN(0, 3), 2.56f, 2.62f, 0.44f, 0.51f, -0.52f, 0.52f, blk, MAT_SATIN);
}

static void edge_flush(void) {
    if (!edgeN) return;
    rlBegin(RL_LINES);
    for (int i = 0; i < edgeN; i++) {
        rlColor4ub(edgeBuf[i].col.r, edgeBuf[i].col.g, edgeBuf[i].col.b, edgeBuf[i].col.a);
        rlVertex3f(edgeBuf[i].a.x, edgeBuf[i].a.y, edgeBuf[i].a.z);
        rlVertex3f(edgeBuf[i].b.x, edgeBuf[i].b.y, edgeBuf[i].b.z);
    }
    rlEnd();
    edgeN = 0;
}

static void draw_car(const Car *c, int beamView, V3 eye, int interior) {
    Color body = {(unsigned char)(c->color.x * 255), (unsigned char)(c->color.y * 255), (unsigned char)(c->color.z * 255), 255};
    Color glass = {34, 46, 60, 255}, under = {35, 35, 38, 255}, tonneau = {52, 54, 58, 255}, trim = {30, 31, 33, 255};
    int police = c->type == VEH_POLICE;
    const Color PWHITE = {232, 234, 236, 255};
    float pdx0 = police ? c->def->st[13].x - 0.01f : 0, pdx1 = police ? c->def->st[8].x + 0.01f : 0;   // black and white: the doors and the roof over them
    if (police) body = (Color){12, 12, 14, 255};

    // Blob shadow: project the underside onto the ground.
    Color sh = {0, 0, 0, 90};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    for (int i = 0; i < c->nt && !post_shadow_active() && !depthOnly; i++) {
        const Tri *t = &c->t[i];
        if (t->kind != SURF_UNDER) continue;
        Vector3 p[3];
        for (int k = 0; k < 3; k++) { V3 v = c->n[t->v[k]].p; p[k] = (Vector3){v.x, lth(v.x, v.z) + 0.04f, v.z}; }
        DrawTriangle3D(p[0], p[1], p[2], sh);
    }
    rlDrawRenderBatchActive();
    rlEnableDepthMask();

    if (!beamView && c->def->smooth) {
        // Smooth-shaded paint: average face normals at each node, light per vertex.
        for (int i = 0; i < c->nn; i++) nodeN[i] = v3(0, 0, 0);
        for (int i = 0; i < c->nt; i++) {
            const Tri *t = &c->t[i];
            if (t->kind != SURF_BODY && t->kind != SURF_TRIM) continue;
            V3 a = c->n[t->v[0]].p, b = c->n[t->v[1]].p, d = c->n[t->v[2]].p;
            V3 fn = vcross(vsub(b, a), vsub(d, a));
            for (int k = 0; k < 3; k++) nodeN[t->v[k]] = vadd(nodeN[t->v[k]], fn);
        }
        for (int i = 0; i < c->nn; i++) nodeN[i] = vnorm(nodeN[i]);
        rlBegin(RL_TRIANGLES);
        for (int i = 0; i < c->nt; i++) {
            const Tri *t = &c->t[i];
            if (t->kind != SURF_BODY && t->kind != SURF_TRIM) continue;
            Color base = t->kind == SURF_TRIM ? trim : body;
            if (police && t->kind == SURF_BODY) {
                int in = 1;
                for (int k = 0; k < 3; k++) { float rx = c->rest[t->v[k]].x; if (t->v[k] >= c->nBody || rx < pdx0 || rx > pdx1) in = 0; }
                if (in) base = PWHITE;
            }
            float gloss = t->kind == SURF_TRIM ? 0.25f : 1.0f;
            int inside = 0;
            if (interior) {
                V3 a = c->n[t->v[0]].p, fn = vcross(vsub(c->n[t->v[1]].p, a), vsub(c->n[t->v[2]].p, a));
                inside = vdot(fn, vsub(eye, a)) < 0;
            }
            for (int k = 0; k < 3; k++) {
                V3 p = c->n[t->v[k]].p;
                Color col = inside ? INTERIOR : shade_paint(base, nodeN[t->v[k]], p, eye, gloss);
                rlColor4ub(col.r, col.g, col.b, col.a);
                rlVertex3f(p.x, p.y, p.z);
            }
        }
        rlEnd();
    }
    if (!beamView) {
        for (int i = 0; i < c->nt; i++) {
            const Tri *t = &c->t[i];
            if (t->panel >= 0 && c->glassBroken[t->panel]) continue;
            if (interior && t->kind == SURF_GLASS) continue;          // looking out through our own windows
            if (c->def->smooth && (t->kind == SURF_BODY || t->kind == SURF_TRIM)) {   // drawn above; keep shut lines
                if (t->edges) {
                    Color edge = {28, 26, 26, 255};
                    for (int e = 0; e < 3; e++)
                        if (t->edges >> e & 1) {
                            int a = t->v[e], b = t->v[(e + 1) % 3];
                            edge_push(vadd(c->n[a].p, vscale(nodeN[a], 0.006f)), vadd(c->n[b].p, vscale(nodeN[b], 0.006f)), edge);
                        }
                }
                continue;
            }
            V3 p[3] = {c->n[t->v[0]].p, c->n[t->v[1]].p, c->n[t->v[2]].p};
            V3 nrm = vnorm(vcross(vsub(p[1], p[0]), vsub(p[2], p[0])));
            Color base = t->kind == SURF_GLASS ? glass : t->kind == SURF_UNDER ? under : t->kind == SURF_CHROME ? CHROME :
                         t->kind == SURF_TONNEAU ? tonneau : t->kind == SURF_TRIM ? trim : body;
            Color col = lit(base, nrm, 1.0f);
            if (interior && vdot(nrm, vsub(eye, p[0])) < 0) { DrawTriangle3D(RV(p[0]), RV(p[1]), RV(p[2]), INTERIOR); continue; }
            int semi = c->type == VEH_SEMI;
            if (pbrOn && semi && t->kind == SURF_BODY) {
                // Flame livery: paint coordinates are metres behind the nose and height around the body.
                // Behind the sleeper the bare frame is dark.
                const V3 *r0 = &c->rest[t->v[0]];
                if (r0->x < -1.50f && c->rest[t->v[1]].x < -1.50f && c->rest[t->v[2]].x < -1.50f) {
                    col = pbr((Color){38, 38, 42, 255}, nrm, MAT_SATIN);
                    DrawTriangle3D(RV(p[0]), RV(p[1]), RV(p[2]), col);
                } else {
                    int top = 1;
                    for (int k = 0; k < 3; k++) { int pp = t->v[k] % 9; if (t->v[k] >= c->def->nr * 9 || (pp != 4 && pp != 5)) top = 0; }
                    col = pbr(base, nrm, MAT_FLAME);
                    rlBegin(RL_TRIANGLES);
                    rlColor4ub(col.r, col.g, col.b, col.a);
                    for (int k = 0; k < 3; k++) {
                        const V3 *r = &c->rest[t->v[k]];
                        rlTexCoord2f(c->def->st[0].x - r->x, r->y + 1.2f - (top ? r->z : fabsf(r->z)));
                        rlVertex3f(p[k].x, p[k].y, p[k].z);
                    }
                    rlEnd();
                }
                continue;
            }
            if (pbrOn) {
                col = pbr(base, nrm, t->kind == SURF_GLASS ? MAT_GLASS : t->kind == SURF_CHROME ? MAT_CHROME : t->kind == SURF_UNDER ? MAT_MATTE :
                                     t->kind == SURF_BODY ? (c->type == VEH_PICKUP ? MAT_STEEL : MAT_PAINT) : MAT_SATIN);
            } else if (t->kind == SURF_BODY) {                     // brushed steel picks up the sky
                float f = 0.18f + 0.22f * fmaxf(nrm.y, 0.0f);
                Color sk = {(unsigned char)(255 * powf(ENV->horizonAway.x, 0.4545f)), (unsigned char)(255 * powf(ENV->horizonAway.y, 0.4545f)), (unsigned char)(255 * powf(ENV->horizonAway.z, 0.4545f)), 255};
                col = (Color){(unsigned char)(col.r + (sk.r - col.r) * f), (unsigned char)(col.g + (sk.g - col.g) * f), (unsigned char)(col.b + (sk.b - col.b) * f), 255};
            }
            if (!pbrOn && (t->kind == SURF_BODY || t->kind == SURF_GLASS)) {   // flat-faceted stainless / glass highlight
                V3 hv = vnorm(vadd(SUN, vnorm(vsub(eye, p[0]))));
                float s = powf(fmaxf(vdot(nrm, hv), 0.0f), t->kind == SURF_GLASS ? 40.0f : 14.0f);
                col = brighten(col, s * (t->kind == SURF_GLASS ? 0.55f : 0.30f));
            }
            DrawTriangle3D(RV(p[0]), RV(p[1]), RV(p[2]), col);
            if (t->edges) {
                Color edge = c->def->smooth ? (Color){20, 20, 22, 255} : lit(base, nrm, 0.45f);
                V3 lift = vscale(nrm, c->def->smooth ? 0.006f : 0.0f);
                for (int e = 0; e < 3; e++)
                    if (t->edges >> e & 1) edge_push(vadd(p[e], lift), vadd(p[(e + 1) % 3], lift), edge);
            }
        }
        edge_flush();
    } else {
        for (int i = 0; i < c->nb; i++) {
            const Beam *B = &c->b[i];
            if (B->broken) continue;
            Color col;
            if (B->type == BEAM_NORMAL) {
                float s = fminf(fabsf(B->stress), 1.0f);
                float d = fminf(fabsf(B->rest - B->rest0) / B->rest0 * 6.0f, 1.0f);
                float t = fmaxf(s * 0.6f, d);
                col = (Color){(unsigned char)(60 + 195 * t), (unsigned char)(220 - 170 * t), (unsigned char)(90 - 60 * t), 255};
            } else {
                col = B->type == BEAM_CABLE ? (Color){120, 160, 255, 255} : (Color){255, 120, 255, 255};   // straps / joints
            }
            DrawLine3D(RV(c->n[B->a].p), RV(c->n[B->b].p), col);
        }
        for (int i = 0; i < c->nn; i++) DrawSphere(RV(c->n[i].p), 0.03f, (Color){255, 230, 120, 255});
    }

    if (interior && !beamView) draw_interior(c, eye);
    if ((interior || c->glassBrokenCount) && !beamView) draw_cabin(c, eye);
    if (!beamView && c->def->smooth) {               // black grille + lower intake up front, diffuser at the back
        // Corner-lamp cars: lights[0] / lights[2] span the nose / tail ring as {top L, top R, belt L, belt R}.
        // Within a ring, floor-edge nodes are two places from the belt nodes (P_BLL - 2 = P_FL, P_BLR + 2 = P_FR).
        int bL = c->lights[0].q[2], bR = c->lights[0].q[3];
        LightStrip grille = {{bL, bR, bL - 2, bR + 2}, 0.45f, 0.30f, 0.70f, 1.0f, 0};
        LightStrip intake = {{bL - 2, bR + 2, bL, bR}, 0.40f, 0.12f, 0.88f, 1.0f, 0};
        int tL = c->lights[2].q[2], tR = c->lights[2].q[3];
        LightStrip diffuser = {{tL - 2, tR + 2, tL, tR}, 0.45f, 0.08f, 0.92f, -1.0f, 0};
        draw_lightbar(c, &grille, (Color){16, 16, 18, 255});
        draw_lightbar(c, &intake, (Color){24, 24, 26, 255});
        draw_lightbar(c, &diffuser, (Color){22, 22, 24, 255});
    }
    if (!beamView && c->mirrorNode[0] >= 0) {        // door mirrors on the A-pillar bases
        for (int s = 0; s < 2; s++) {
            V3 p = c->n[c->mirrorNode[s]].p, q = c->n[c->mirrorNode[s + 2]].p;
            V3 f = vnorm(vsub(p, q)), out = vscale(c->right, s ? 1.0f : -1.0f), up = c->up;
            V3 ctr = vadd(vadd(p, vscale(out, 0.12f)), vadd(vscale(up, 0.07f), vscale(f, -0.12f)));
            draw_obox(vadd(p, vadd(vscale(out, 0.04f), vadd(vscale(up, 0.03f), vscale(f, -0.10f)))), vscale(f, 0.04f), vscale(up, 0.015f), vscale(out, 0.04f), trim, eye);
            draw_obox(ctr, vscale(f, 0.045f), vscale(up, 0.048f), vscale(out, 0.08f), body, eye);
            draw_obox(vadd(ctr, vscale(f, -0.047f)), vscale(f, 0.004f), vscale(up, 0.040f), vscale(out, 0.07f), (Color){150, 160, 170, 255}, eye);   // mirror glass
        }
    }
    if (!beamView && c->spoilerNode[0] >= 0) {       // roof spoiler over the hatch
        V3 a = c->n[c->spoilerNode[0]].p, b = c->n[c->spoilerNode[1]].p;
        V3 back = vnorm(vsub(vscale(vadd(a, b), 0.5f), vscale(vadd(c->n[c->spoilerNode[2]].p, c->n[c->spoilerNode[3]].p), 0.5f)));
        back = vnorm(vsub(back, vscale(c->up, vdot(back, c->up) + 0.15f)));      // nearly level, a touch down
        V3 lift = vscale(c->up, 0.02f);
        V3 a2 = vadd(vadd(a, vscale(back, 0.24f)), lift), b2 = vadd(vadd(b, vscale(back, 0.24f)), lift);
        V3 a3 = vsub(a2, vscale(c->up, 0.05f)), b3 = vsub(b2, vscale(c->up, 0.05f));
        V3 n = vnorm(vcross(vsub(b, a), vsub(a2, a)));
        if (vdot(n, c->up) < 0) n = vscale(n, -1);
        Color top = shade_paint(body, n, a2, eye, 1.0f), lip = shade_paint(trim, back, a3, eye, 0.3f);
        DrawTriangle3D(RV(a), RV(b), RV(b2), top); DrawTriangle3D(RV(a), RV(b2), RV(a2), top);
        DrawTriangle3D(RV(a2), RV(b2), RV(b3), lip); DrawTriangle3D(RV(a2), RV(b3), RV(a3), lip);
        DrawTriangle3D(RV(a), RV(a2), RV(a3), lip); DrawTriangle3D(RV(b), RV(b2), RV(b3), lip);
    }

    if (!beamView && c->type == VEH_SEMI) draw_semi_parts(c);
    if (!beamView && police) draw_police_parts(c);
    for (int i = 0; i < c->nw; i++) draw_wheel(c, i);
}

// Light bars, drawn in the emissive pass so they bloom.
// Car lights are drawn grouped by emissive intensity: every post_emissive_begin/end is a shader switch
// and a draw call, so doing it per light strip per car cost more than the car bodies. Each car exposes
// its lights as numbered items with an intensity (< 0: skip); the caller makes one pass per distinct intensity.
static int car_light_count(const Car *c) { return c->def->lightStyle == 2 ? 3 : c->nlights + (c->type == VEH_POLICE ? 2 : 0); }
static float car_light_intensity(const Car *c, int on, int item) {
    if (c->def->lightStyle != 2 && item >= c->nlights) return police_flash(c, item - c->nlights) ? 7.0f : -1.0f;
    float front = on ? 3.2f : 0.9f, rear = (on ? 2.2f : 1.4f) * (c->ctl.brake > 0.1f ? 2.0f : 1.0f);
    if (c->def->lightStyle == 2) return item == 0 ? front : item == 1 ? (on ? 2.4f : 0.8f) : rear;
    const LightStrip *L = &c->lights[item];
    if (L->rear && c->tailgate == TG_GONE && c->def->hasTailgate) return -1.0f;   // went with the tailgate
    return L->rear ? rear : front;
}
static void car_light_draw(const Car *c, int item) {
    if (c->def->lightStyle == 2) {                  // the semi: twin headlamps each side, amber roof markers, tail lamps
        if (item == 0) {
            for (int sd = -1; sd <= 1; sd += 2)
                for (int k = 0; k < 2; k++) {
                    float z = sd * (0.80f + 0.22f * k);
                    int nd = RN(0, sd < 0 ? 2 : 7);
                    pcyl(part(c, nd, 3.800f, 0.73f, z), part(c, nd, 3.812f, 0.73f, z), 0.088f, 0.088f, 14, (Color){235, 242, 255, 255}, MAT_UNLIT, 2);
                }
        } else if (item == 1) {
            for (int k = 0; k < 5; k++) {
                float z = -0.76f + k * 0.38f;
                lbox(c, RN(8, k < 2 ? 4 : 5), 1.335f, 1.36f, 2.445f, 2.495f, z - 0.035f, z + 0.035f, (Color){255, 150, 30, 255}, MAT_UNLIT);
            }
        } else {
            for (int sd = -1; sd <= 1; sd += 2) lbox(c, RN(19, 0), -4.475f, -4.45f, 0.22f, 0.36f, sd * 0.50f - 0.10f, sd * 0.50f + 0.10f, (Color){255, 26, 20, 255}, MAT_UNLIT);
        }
        return;
    }
    if (item >= c->nlights) { police_lens(c, item - c->nlights, item - c->nlights ? (Color){40, 90, 255, 255} : (Color){255, 30, 24, 255}, MAT_UNLIT); return; }
    const LightStrip *L = &c->lights[item];
    draw_lightbar(c, L, L->rear ? (Color){255, 26, 20, 255} : (Color){235, 242, 255, 255});
}
static void draw_all_car_lights(const World *w, int lightsOn) {
    float uniq[16]; int nu = 0;
    for (int i = 0; i < w->ncars; i++) {
        const Car *c = &w->cars[i];
        if (!c->active) continue;
        int on = lightsOn && (i == 0 || traffic_is_ai(i));
        for (int k = 0; k < car_light_count(c); k++) {
            float u = car_light_intensity(c, on, k); int f = u < 0;
            for (int q = 0; q < nu && !f; q++) f = uniq[q] == u;
            if (!f && nu < 16) uniq[nu++] = u;
        }
    }
    for (int q = 0; q < nu; q++) {
        post_emissive_begin(uniq[q]);
        for (int i = 0; i < w->ncars; i++) {
            const Car *c = &w->cars[i];
            if (!c->active) continue;
            int on = lightsOn && (i == 0 || traffic_is_ai(i));
            for (int k = 0; k < car_light_count(c); k++)
                if (car_light_intensity(c, on, k) == uniq[q]) car_light_draw(c, k);
        }
        post_emissive_end();
    }
}

// Headlight spill on the road ahead (additive), following the terrain.
static void draw_headlights(const Car *c) {
    V3 f = vnorm(v3(c->fwd.x, 0, c->fwd.z)), r = v3(-f.z, 0, f.x);
    V3 o = vadd(c->pos, vscale(f, c->def->st[0].x - c->comLocal.x - 0.2f));
    for (int i = 0; i < 12; i++) {
        float d0 = 1.0f + i * 2.4f, d1 = d0 + 2.4f;
        float w0 = 1.1f + d0 * 0.32f, w1 = 1.1f + d1 * 0.32f;
        float k0 = 0.55f / (1.0f + d0 * 0.09f), k1 = 0.55f / (1.0f + d1 * 0.09f);
        V3 pts[6] = {vadd(o, vadd(vscale(f, d0), vscale(r, -w0))), vadd(o, vscale(f, d0)), vadd(o, vadd(vscale(f, d0), vscale(r, w0))),
                     vadd(o, vadd(vscale(f, d1), vscale(r, -w1))), vadd(o, vscale(f, d1)), vadd(o, vadd(vscale(f, d1), vscale(r, w1)))};
        for (int k = 0; k < 6; k++) pts[k].y = lth(pts[k].x, pts[k].z) + 0.06f;
        Color c0 = {(unsigned char)(255 * k0), (unsigned char)(246 * k0), (unsigned char)(230 * k0), 255};
        Color c1 = {(unsigned char)(255 * k1), (unsigned char)(246 * k1), (unsigned char)(230 * k1), 255}, off = {0, 0, 0, 255};
        rlBegin(RL_TRIANGLES);
        #define V(p, c) rlColor4ub(c.r, c.g, c.b, 255); rlVertex3f(p.x, p.y, p.z)
        V(pts[0], off); V(pts[3], off); V(pts[4], c1);   V(pts[0], off); V(pts[4], c1); V(pts[1], c0);
        V(pts[1], c0); V(pts[4], c1); V(pts[5], off);   V(pts[1], c0); V(pts[5], off); V(pts[2], off);
        #undef V
        rlEnd();
    }
}

// Red and blue from a police light bar, washing over the ground around the car (additive).
static void draw_beacon_spill(const Car *c) {
    for (int s = 0; s < 2; s++) {
        if (!police_flash(c, s)) continue;
        Color in = s ? (Color){10, 20, 66, 255} : (Color){66, 9, 7, 255}, off = {0, 0, 0, 255};
        V3 o = vadd(c->pos, vscale(c->right, s ? 0.5f : -0.5f));
        o.y = lth(o.x, o.z) + 0.07f;
        rlBegin(RL_TRIANGLES);
        for (int k = 0; k < 16; k++) {
            float a0 = 6.2831853f * k / 16, a1 = 6.2831853f * (k + 1) / 16, R = 11.0f;
            V3 p0 = v3(o.x + cosf(a0) * R, 0, o.z + sinf(a0) * R), p1 = v3(o.x + cosf(a1) * R, 0, o.z + sinf(a1) * R);
            p0.y = lth(p0.x, p0.z) + 0.07f; p1.y = lth(p1.x, p1.z) + 0.07f;
            rlColor4ub(in.r, in.g, in.b, 255); rlVertex3f(o.x, o.y, o.z);
            rlColor4ub(off.r, off.g, off.b, 255); rlVertex3f(p1.x, p1.y, p1.z); rlVertex3f(p0.x, p0.y, p0.z);
        }
        rlEnd();
    }
}

// ------------------------------------------------------- glass shards ----

#define MAX_SHARD 1600
typedef struct { V3 p, v; float life, s; } Shard;
static Shard shards[MAX_SHARD];
static int shardHead, shardCount;

static float frand(void) { return (float)GetRandomValue(0, 10000) / 10000.0f; }

static void spawn_glass(const Car *c, unsigned mask) {
    for (int i = 0; i < c->nt; i++) {
        const Tri *t = &c->t[i];
        if (t->panel < 0 || !(mask >> t->panel & 1)) continue;
        V3 a = c->n[t->v[0]].p, b = c->n[t->v[1]].p, d = c->n[t->v[2]].p;
        V3 v = vscale(vadd(vadd(c->n[t->v[0]].v, c->n[t->v[1]].v), c->n[t->v[2]].v), 1.0f / 3.0f);
        for (int k = 0; k < 14; k++) {
            float u = frand(), w = frand();
            if (u + w > 1) { u = 1 - u; w = 1 - w; }
            Shard *s = &shards[shardHead];
            s->p = vadd(a, vadd(vscale(vsub(b, a), u), vscale(vsub(d, a), w)));
            s->v = vadd(v, v3((frand() - 0.5f) * 5, frand() * 2.5f, (frand() - 0.5f) * 5));
            s->life = 3.0f + 3.0f * frand();
            s->s = 0.02f + 0.04f * frand();
            shardHead = (shardHead + 1) % MAX_SHARD;
            if (shardCount < MAX_SHARD) shardCount++;
        }
    }
}

static void update_shards(float dt) {
    for (int i = 0; i < shardCount; i++) {
        Shard *s = &shards[i];
        if (s->life <= 0) continue;
        s->life -= dt;
        s->v.y -= 9.81f * dt;
        s->p = vadd(s->p, vscale(s->v, dt));
        float gh = lth(s->p.x, s->p.z) + 0.01f;
        if (s->p.y < gh) { s->p.y = gh; s->v.y *= -0.25f; s->v.x *= 0.5f; s->v.z *= 0.5f; }
    }
}

static void draw_shards(void) {
    for (int i = 0; i < shardCount; i++) {
        const Shard *s = &shards[i];
        if (s->life <= 0) continue;
        unsigned char a = (unsigned char)(220 * fminf(1.0f, s->life));
        DrawCubeV(RV(s->p), (Vector3){s->s, s->s * 0.3f, s->s}, (Color){200, 225, 240, a});
    }
}

// -------------------------------------------------------------- weather ----
// O cycles dry / wet / rain. Wet roads reflect (render.c) and cost ~12-20% tyre grip;
// rain adds falling streaks and ripples; any wet road throws spray off the tyres.

static int weather = 0;                         // 0 dry, 1 wet, 2 rain, 3 snow (scripted runs start wet, as they always have)
#define WEATHER_COUNT 4
static const char *WEATHER_NAME[] = {"DRY", "WET", "RAIN", "SNOW"};
static float weather_wet(void) { return weather == 1 ? 0.75f : (weather == 2 ? 1.0f : 0.0f); }
static float weather_rain(void) { return weather == 2 ? 1.0f : 0.0f; }
static float weather_grip(void) { return weather == 3 ? 0.5f : (weather == 2 ? 0.8f : (weather == 1 ? 0.85f : 1.0f)); }

#define MAX_DROPS 2600
static V3 drops[MAX_DROPS];
static int dropsInit;
static const V3 RAIN_VEL = {1.4f, -11.0f, 0.9f};

static void respawn_drop(V3 *d, V3 cam, int anywhere) {
    float span = weather == 3 ? 30.0f : 56.0f;         // snow: keep the flakes close, where you can see them
    d->x = cam.x + (frand() - 0.5f) * span;
    d->z = cam.z + (frand() - 0.5f) * span;
    if (weather == 3) d->y = cam.y + (anywhere ? (frand() - 0.35f) * 16.0f : 5.0f + frand() * 6.0f);   // flakes fall slowly: start close
    else d->y = cam.y + (anywhere ? (frand() - 0.4f) * 30.0f : 14.0f + frand() * 6.0f);
}

static void update_rain(V3 cam, float dt) {
    if (!dropsInit) { for (int i = 0; i < MAX_DROPS; i++) respawn_drop(&drops[i], cam, 1); dropsInit = 1; }
    float t = (float)game_time();
    for (int i = 0; i < MAX_DROPS; i++) {
        V3 *d = &drops[i];
        if (weather == 3)                                // flakes: slow fall, each drifting on its own wobble
            *d = vadd(*d, vscale(v3(0.5f + 0.6f * sinf(t * 0.9f + i * 1.7f), -1.1f - 0.4f * ((i * 37) % 10) / 10.0f, 0.3f + 0.6f * cosf(t * 0.7f + i * 2.3f)), dt));
        else *d = vadd(*d, vscale(RAIN_VEL, dt));
        float lim = weather == 3 ? 16.0f : 30.0f;
        if (d->y < lth(d->x, d->z) || fabsf(d->x - cam.x) > lim || fabsf(d->z - cam.z) > lim || d->y < cam.y - 14)
            respawn_drop(d, cam, 0);
    }
}

// Thin camera-facing streaks along the fall direction.
static void draw_rain(V3 cam) {
    V3 dir = vnorm(RAIN_VEL);
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < MAX_DROPS; i++) {
        V3 a = drops[i], b = vadd(a, vscale(dir, 0.55f));
        V3 side = vscale(vnorm(vcross(dir, vsub(a, cam))), 0.011f);
        unsigned char al = (unsigned char)(40 + (i * 37 % 50));
        rlColor4ub(170, 185, 210, al);
        rlVertex3f(a.x - side.x, a.y - side.y, a.z - side.z); rlVertex3f(b.x - side.x, b.y - side.y, b.z - side.z); rlVertex3f(b.x + side.x, b.y + side.y, b.z + side.z);
        rlVertex3f(a.x - side.x, a.y - side.y, a.z - side.z); rlVertex3f(b.x + side.x, b.y + side.y, b.z + side.z); rlVertex3f(a.x + side.x, a.y + side.y, a.z + side.z);
    }
    rlEnd();
}

// Snowflakes: small soft sprites (softTex is created with the spray, below).
static Texture2D softTex;
static void draw_snow(Camera3D cam) {
    for (int i = 0; i < MAX_DROPS; i++) {
        float sz = 0.07f + 0.07f * ((i * 53) % 10) / 10.0f;
        DrawBillboard(cam, softTex, RV(drops[i]), sz, (Color){240, 244, 252, 230});
    }
}

#define MAX_SPRAY 2400
typedef struct { V3 p, v; float life, max, size; } Spray;
static Spray spray[MAX_SPRAY];
static int sprayHead;

static void init_spray(void) {
    Image im = GenImageGradientRadial(64, 64, 0.0f, (Color){255, 255, 255, 255}, (Color){255, 255, 255, 0});
    softTex = LoadTextureFromImage(im);
    UnloadImage(im);
    SetTextureFilter(softTex, TEXTURE_FILTER_BILINEAR);
}

// Mist thrown up behind each tyre on a wet road, more with speed.
static void emit_spray(const World *w, float dt) {
    if (!weather) return;
    for (int ci = 0; ci < w->ncars; ci++) {
        const Car *c = &w->cars[ci];
        if (!c->active) continue;
        float sp = vlen(c->vel);
        if (sp < 4.0f) continue;
        for (int i = 0; i < c->nw; i++) {
            const Wheel *W = &c->w[i];
            if (!W->contact) continue;
            float n = sp * dt * (weather == 2 ? 2.2f : 1.4f) * (lroad(W->cp.x, W->cp.z) ? 1.0f : 0.35f);
            int k = (int)n + (frand() < n - (int)n);
            for (int j = 0; j < k; j++) {
                Spray *s = &spray[sprayHead];
                sprayHead = (sprayHead + 1) % MAX_SPRAY;
                V3 back = vscale(c->fwd, -c->def->wheelR * 0.9f);
                s->p = vadd(vadd(W->cp, back), v3(0, 0.12f, 0));
                s->v = vadd(vscale(c->vel, 0.55f + 0.2f * frand()),
                            v3((frand() - 0.5f) * 2.5f, 1.0f + frand() * 2.2f, (frand() - 0.5f) * 2.5f));
                s->v = vadd(s->v, vscale(c->right, (i % 2 ? 1.0f : -1.0f) * frand() * 1.5f));
                s->max = s->life = 0.5f + 0.7f * frand();
                s->size = 0.25f + 0.25f * frand();
            }
        }
    }
}

static void update_spray(float dt) {
    for (int i = 0; i < MAX_SPRAY; i++) {
        Spray *s = &spray[i];
        if (s->life <= 0) continue;
        s->life -= dt;
        s->v = vscale(s->v, 1.0f - fminf(dt * 2.6f, 0.9f));     // air drag stops the mist quickly
        s->v.y -= 2.5f * dt;
        s->p = vadd(s->p, vscale(s->v, dt));
        s->size += dt * 1.6f;
        float g = lth(s->p.x, s->p.z) + 0.05f;
        if (s->p.y < g) { s->p.y = g; s->v.y = 0; }
    }
}

static void draw_spray(Camera3D cam) {
    for (int i = 0; i < MAX_SPRAY; i++) {
        const Spray *s = &spray[i];
        if (s->life <= 0) continue;
        float a = s->life / s->max;
        unsigned char al = (unsigned char)(70 * a * a);
        DrawBillboard(cam, softTex, RV(s->p), s->size, (Color){200, 208, 220, al});
    }
}

// ---------------------------------------------------------- crash effects ----
// Dust and sparks where wreckage scrapes the ground, spray where it hits the water, and a fuel fire
// with smoke once an airliner has broken up on land.
enum { FX_DUST, FX_SPLASH, FX_SMOKE, FX_FIRE, FX_SPARK, FX_STEAM };
typedef struct { V3 p, v; float life, max, size; unsigned char kind; } Fx;
#define MAX_FX 4000
static Fx fx[MAX_FX];
static int fxHead;
static float fireT[MAX_PLANES];
static int wasWrecked[MAX_PLANES];
static int inSea[MAX_PLANES];           // sound: already splashed down
static float sndScrape;                 // sound: airframes dragging along the ground this frame (gain at the listener)

static void fx_emit(int kind, V3 p, V3 v, float life, float size) {
    Fx *f = &fx[fxHead];
    fxHead = (fxHead + 1) % MAX_FX;
    f->kind = (unsigned char)kind; f->p = p; f->v = v; f->life = f->max = life; f->size = size;
}
static V3 frand3(float s) { return v3((frand() - 0.5f) * 2 * s, (frand() - 0.5f) * 2 * s, (frand() - 0.5f) * 2 * s); }
static void fx_clear(void) { for (int i = 0; i < MAX_FX; i++) fx[i].life = 0; for (int i = 0; i < MAX_PLANES; i++) { fireT[i] = 0; wasWrecked[i] = 0; } }

static void emit_crash_fx(World *w, float dt) {
    sndScrape = 0;
    if (dt <= 0) return;
    for (int ai = 0; ai < w->nplanes; ai++) {
        Airframe *A = &w->air[ai];
        const Car *c = &A->c;
        if (!A->wrecked) { wasWrecked[ai] = 0; fireT[ai] = 0; }
        if (A->asleep) continue;
        int onLand = 0, touching = 0, wet = 0;
        float drag = 0;
        for (int i = 0; i < c->nn; i++) {
            const Node *N = &c->n[i];
            float sp = vlen(N->v);
            if (sp < 4.0f) continue;
            float g = lth(N->p.x, N->p.z);
            int sea = g < AP_SEA_Y - 0.2f && lsea(N->p.x, N->p.z) > 0;
            if (sea) {
                if (N->p.y > AP_SEA_Y + 0.5f || N->p.y < AP_SEA_Y - 2.5f) continue;
                touching++; wet++;
                float n = sp * 0.5f * dt;
                for (int k = (int)n + (frand() < n - (int)n); k > 0; k--)
                    fx_emit(FX_SPLASH, v3(N->p.x, AP_SEA_Y + 0.1f, N->p.z), vadd(v3(N->v.x * 0.25f, 3.0f + sp * (0.10f + 0.22f * frand()), N->v.z * 0.25f), frand3(2.0f + sp * 0.05f)), 1.2f + 1.3f * frand(), 0.8f + 1.6f * frand());
            } else {
                if (N->p.y > g + 0.3f) continue;
                touching++; onLand++; drag += sp;
                float n = sp * 0.22f * dt;
                for (int k = (int)n + (frand() < n - (int)n); k > 0; k--)
                    fx_emit(FX_DUST, v3(N->p.x, g + 0.2f, N->p.z), vadd(v3(N->v.x * 0.2f, 1.0f + 2.5f * frand(), N->v.z * 0.2f), frand3(1.5f)), 1.5f + 2.0f * frand(), 1.2f + 1.5f * frand());
                n = sp * 0.30f * dt;
                for (int k = (int)n + (frand() < n - (int)n); k > 0; k--)
                    fx_emit(FX_SPARK, v3(N->p.x, g + 0.1f, N->p.z), vadd(v3(N->v.x * 0.5f, 2.0f + 5.0f * frand(), N->v.z * 0.5f), frand3(4.0f)), 0.4f + 0.6f * frand(), 0.10f + 0.10f * frand());
            }
        }
        if (drag > 0) {                                  // metal on the ground (wheels rolling fast count a little)
            float gl, gr;
            audio_spatial(A->pos.x, A->pos.y, A->pos.z, 30.0f, &gl, &gr);
            sndScrape = fmaxf(sndScrape, 0.5f * (gl + gr) * fminf(1.0f, drag / 400.0f) * (A->wrecked || A->nbroken > 4 ? 1.0f : 0.12f));
        }
        if (wet > 3 && !inSea[ai]) audio_play(SND_SPLASH, fminf(1.0f, 0.3f + vlen(A->vel) / 40.0f), A->pos.x, A->pos.y, A->pos.z);
        inSea[ai] = wet > 3 || (inSea[ai] && wet > 0);
        // Breaking up starts a fuel fire (not if it went gently into the water).
        if (A->wrecked && !wasWrecked[ai]) {
            wasWrecked[ai] = 1;
            if (onLand || A->nbroken > 60) {
                audio_play(SND_EXPLODE, 1.0f, A->pos.x, A->pos.y, A->pos.z);
                fireT[ai] = 75.0f;
                for (int k = 0; k < 90; k++) fx_emit(FX_FIRE, vadd(A->pos, frand3(6.0f)), vadd(vscale(A->vel, 0.3f), vadd(frand3(9.0f), v3(0, 7, 0))), 0.7f + 0.9f * frand(), 3.0f + 4.0f * frand());
                for (int k = 0; k < 50; k++) fx_emit(FX_SMOKE, vadd(A->pos, frand3(7.0f)), vadd(vscale(A->vel, 0.2f), vadd(frand3(5.0f), v3(0, 6, 0))), 4.0f + 4.0f * frand(), 4.0f + 4.0f * frand());
            }
        }
        if (fireT[ai] > 0) {
            fireT[ai] -= dt;
            float k = fminf(fireT[ai] / 20.0f, 1.0f);                    // dies down over the last 20 s
            const int hotA[6] = {A->eng[0][0][1], A->eng[1][0][1], A->wing[0][0][0], A->wing[1][0][0], A->wing[0][1][2], A->wing[1][1][2]};
            const int hotH[6] = {A->mast[0], A->ring[4][2], A->ring[4][3], A->ring[3][0], A->ring[3][5], A->ring[4][0]};   // engine bay and fuel tank
            const int *hot = A->kind == AC_HELI ? hotH : hotA;
            for (int q = 0; q < 6; q++) {
                V3 p = c->n[hot[q]].p;
                if (p.y < AP_SEA_Y + 0.2f && lth(p.x, p.z) < AP_SEA_Y) continue;    // under water: out
                float n = 26.0f * k * dt;
                for (int j = (int)n + (frand() < n - (int)n); j > 0; j--)
                    fx_emit(FX_FIRE, vadd(p, frand3(1.2f)), vadd(vscale(c->n[hot[q]].v, 0.5f), v3((frand() - 0.5f) * 1.5f, 2.5f + 2.5f * frand(), (frand() - 0.5f) * 1.5f)), 0.5f + 0.6f * frand(), 1.6f + 1.8f * frand());
                n = 7.0f * (0.4f + 0.6f * k) * dt;
                for (int j = (int)n + (frand() < n - (int)n); j > 0; j--)
                    fx_emit(FX_SMOKE, vadd(p, v3((frand() - 0.5f) * 1.5f, 1.5f, (frand() - 0.5f) * 1.5f)), v3(1.2f + frand(), 3.5f + 2.0f * frand(), 0.6f * frand()), 6.0f + 5.0f * frand(), 2.0f + 1.5f * frand());
            }
        }
        (void)touching;
    }
}

static void update_fx(float dt) {
    for (int i = 0; i < MAX_FX; i++) {
        Fx *f = &fx[i];
        if (f->life <= 0) continue;
        f->life -= dt;
        switch (f->kind) {
        case FX_DUST:   f->v = vscale(f->v, 1.0f - fminf(dt * 1.8f, 0.9f)); f->v.y += 0.4f * dt; f->size += 2.2f * dt; break;
        case FX_SPLASH: f->v.y -= 9.81f * dt; f->v = vscale(f->v, 1.0f - fminf(dt * 0.5f, 0.9f)); f->size += 1.5f * dt;
                        if (f->p.y < AP_SEA_Y - 0.2f && f->v.y < 0) f->life = 0; break;
        case FX_SMOKE:  f->v = vscale(f->v, 1.0f - fminf(dt * 0.6f, 0.9f)); f->v.y += 1.2f * dt; f->v.x += 0.5f * dt; f->size += 1.9f * dt; break;
        case FX_STEAM:  f->v = vscale(f->v, 1.0f - fminf(dt * 0.8f, 0.9f)); f->v.y += 0.9f * dt; f->v.x += 0.35f * dt; f->size += 0.9f * dt; break;
        case FX_FIRE:   f->v = vscale(f->v, 1.0f - fminf(dt * 1.5f, 0.9f)); f->v.y += 6.0f * dt; f->size *= 1.0f - fminf(dt * 0.7f, 0.9f); break;
        default:        f->v.y -= 9.81f * dt;
                        { float g = lth(f->p.x, f->p.z) + 0.03f; if (f->p.y < g) { f->p.y = g; f->v.y = fabsf(f->v.y) * 0.4f; } } break;
        }
        f->p = vadd(f->p, vscale(f->v, dt));
    }
}

// Soft sprites: dust, spray and smoke with ordinary blending; flames and sparks added on top (so they bloom).
static void draw_fx(Camera3D cam, int glow) {
    for (int i = 0; i < MAX_FX; i++) {
        const Fx *f = &fx[i];
        if (f->life <= 0) continue;
        float a = f->life / f->max;
        if (!glow) {
            if (f->kind == FX_DUST) DrawBillboard(cam, softTex, RV(f->p), f->size, (Color){150, 134, 110, (unsigned char)(120 * a)});
            else if (f->kind == FX_SPLASH) DrawBillboard(cam, softTex, RV(f->p), f->size, (Color){236, 242, 248, (unsigned char)(170 * a)});
            else if (f->kind == FX_STEAM) DrawBillboard(cam, softTex, RV(f->p), f->size, (Color){226, 230, 234, (unsigned char)(70 * fminf(a * 1.5f, 1.0f) * fminf((1.0f - a) * 6.0f, 1.0f))});
            else if (f->kind == FX_SMOKE) DrawBillboard(cam, softTex, RV(f->p), f->size, (Color){26, 25, 25, (unsigned char)(190 * fminf(a * 1.6f, 1.0f) * fminf((1.0f - a) * 8.0f + 0.25f, 1.0f))});
        } else {
            if (f->kind == FX_FIRE) DrawBillboard(cam, softTex, RV(f->p), f->size, (Color){255, (unsigned char)(90 + 130 * a), (unsigned char)(20 + 60 * a * a), (unsigned char)(200 * fminf(a * 2.0f, 1.0f))});
            else if (f->kind == FX_SPARK) DrawBillboard(cam, softTex, RV(f->p), f->size, (Color){255, 200, 110, (unsigned char)(255 * a)});
        }
    }
}

// ---------------------------------------------------------- world meshes ----

static Model city, cityGlow, cityPool;
static int meshesBuilt;
static void build_scenery(const World *w);

// The buildings, lamps, signals and street dressing (rebuilt on their own when knocked-down buildings come back).
static int cityBuilt;
static void build_city_meshes(const World *w) {
    if (cityBuilt) { UnloadModel(city); UnloadModel(cityGlow); UnloadModel(cityPool); }
    city = build_city(w, &cityGlow, &cityPool);
    city.materials[0].shader = post_city_shader();
    cityGlow.materials[0].shader = post_emissive_shader();
    cityPool.materials[0].shader = post_emissive_shader();
    cityBuilt = 1;
}
static void build_world_meshes(const World *w) {
    if (meshesBuilt) {
        for (int k = 0; k < nChunks; k++) { UnloadModel(chunkM[chunkAt[k]]); UnloadModel(chunkLo[chunkAt[k]]); }
        for (int v = 0; v < TREE_VARIANTS; v++) { UnloadModel(treeModel[0][v]); UnloadModel(treeModel[1][v]); UnloadModel(pineModel[v]); } UnloadModel(stumpModel);
    }
    fine_cells_init();
    nChunks = 0;
    for (int j = 0; j < FC_NZ; j++)
        for (int i = 0; i < FC_NX; i++)
            if (fineCell[j][i]) {
                chunkM[j * FC_NX + i] = build_terrain(FC_X0 + i * CH_SIZE, FC_Z0 + j * CH_SIZE, CH_CELLS, CELL, 0);
                chunkLo[j * FC_NX + i] = build_terrain(FC_X0 + i * CH_SIZE, FC_Z0 + j * CH_SIZE, CH_CELLS / 5, CELL * 5, 0);
                chunkAt[nChunks++] = j * FC_NX + i;
            }
    if (hasFar) UnloadModel(farTerrain);
    if (hasSea) UnloadModel(seaModel);
    farTerrain = build_terrain(-AP_FAR, -AP_FAR, (int)(2 * AP_FAR / FAR_CELL), FAR_CELL, 1);
    hasFar = 1;
    build_sea();
    build_city_meshes(w);
    build_markings(w);
    build_trees();
    build_pole_model();
    build_tree_patches(w);
    build_scenery(w);
    meshesBuilt = 1;
}

// ------------------------------------------------------------ destruction ----
// Buildings breach and collapse (physics.c decides when). Here: holes punched in walls, chunks of
// masonry thrown out, the building sinking into its own dust, and the rubble pile that replaces it.

// Baked city colours already carry their lighting; this only adds a facet so chunks read as solid.
static Color shade_baked(Color c, V3 n) {
    float k = 0.62f + 0.38f * fmaxf(vdot(n, SUN), 0.0f) + 0.08f * n.y;
    return (Color){(unsigned char)fminf(255, c.r * k), (unsigned char)fminf(255, c.g * k), (unsigned char)fminf(255, c.b * k), 255};
}
static unsigned dseed = 12345u;
static float drnd(void) { dseed = dseed * 1664525u + 1013904223u; return (dseed >> 8) / 16777216.0f; }

// A colour from the building's own baked mesh (walls, roof, trim), nudged toward dusty grey.
static Color bld_palette(int bi) {
    VRange r = rngCity[bi];
    Color dust = {150, 142, 128, 255};
    if (r.e <= r.s) return dust;
    const unsigned char *c = city.meshes[0].colors;
    int v = r.s;
    for (int tries = 0; tries < 6; tries++) {                    // prefer wall and roof over dark glass
        v = r.s + (int)(drnd() * (r.e - r.s));
        if (c[v * 4] + c[v * 4 + 1] + c[v * 4 + 2] > 3 * 90) break;
    }
    float k = 0.35f + 0.3f * drnd();
    return (Color){(unsigned char)(c[v * 4] * (1 - k) + dust.r * k), (unsigned char)(c[v * 4 + 1] * (1 - k) + dust.g * k), (unsigned char)(c[v * 4 + 2] * (1 - k) + dust.b * k), 255};
}

// ---- flying and settled chunks
typedef struct { V3 p, v, e, w, half; Color col; float life; unsigned char rest, alive; } Debris;
#define MAX_DEBRIS 900
static Debris debris[MAX_DEBRIS];
static int debrisHead;
static void debris_spawn(V3 p, V3 v, float size, Color col) {
    Debris *d = &debris[debrisHead];
    debrisHead = (debrisHead + 1) % MAX_DEBRIS;
    d->p = p; d->v = v;
    d->e = v3(drnd() * 6.28f, drnd() * 6.28f, drnd() * 6.28f);
    d->w = v3((drnd() - 0.5f) * 14, (drnd() - 0.5f) * 14, (drnd() - 0.5f) * 14);
    d->half = v3(size * (0.5f + 0.5f * drnd()), size * (0.25f + 0.35f * drnd()), size * (0.4f + 0.5f * drnd()));
    d->col = col; d->life = 40.0f + 20.0f * drnd(); d->rest = 0; d->alive = 1;
}
static void update_debris(const World *w, float dt) {
    if (dt <= 0) return;
    for (int i = 0; i < MAX_DEBRIS; i++) {
        Debris *d = &debris[i];
        if (!d->alive) continue;
        if ((d->life -= dt) <= 0) { d->alive = 0; continue; }
        float g = lth(d->p.x, d->p.z) + d->half.y * 0.6f;
        if (d->life < 3.0f) { d->p.y -= dt * 0.25f; continue; }          // old rubble settles into the ground
        if (d->rest) { if (d->p.y < g) d->p.y = g; continue; }          // a rising pile lifts what lies on it
        V3 prev = d->p;
        d->v.y -= 9.81f * dt;
        d->p = vadd(d->p, vscale(d->v, dt));
        d->e = vadd(d->e, vscale(d->w, dt));
        if (world_point_solid(w, d->p)) { d->p = v3(prev.x, d->p.y, prev.z); d->v.x *= -0.2f; d->v.z *= -0.2f; }   // off a standing wall
        if (d->p.y < g) {
            d->p.y = g;
            if (d->v.y < -1.5f) { d->v.y *= -0.25f; d->v.x *= 0.6f; d->v.z *= 0.6f; d->w = vscale(d->w, 0.5f); }
            else {
                d->v.y = 0;
                float f = fmaxf(0.0f, 1.0f - dt * 7.0f);
                d->v.x *= f; d->v.z *= f; d->w = vscale(d->w, f);
                if (fabsf(d->v.x) + fabsf(d->v.z) < 0.15f) d->rest = 1;
            }
        }
    }
}
static void draw_debris(Vector3 eye) {
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < MAX_DEBRIS; i++) {
        const Debris *d = &debris[i];
        if (!d->alive) continue;
        float dx = d->p.x - eye.x, dz = d->p.z - eye.z;
        if (dx * dx + dz * dz > 220.0f * 220.0f) continue;
        Matrix R = MatrixRotateXYZ((Vector3){d->e.x, d->e.y, d->e.z});
        Vector3 X = Vector3Transform((Vector3){1, 0, 0}, R), Y = Vector3Transform((Vector3){0, 1, 0}, R), Z = Vector3Transform((Vector3){0, 0, 1}, R);
        V3 ax[3] = {vscale(v3(X.x, X.y, X.z), d->half.x), vscale(v3(Y.x, Y.y, Y.z), d->half.y), vscale(v3(Z.x, Z.y, Z.z), d->half.z)};
        for (int a = 0; a < 3; a++)
            for (int sg = -1; sg <= 1; sg += 2) {
                V3 n = vscale(ax[a], (float)sg), u = ax[(a + 1) % 3], v = ax[(a + 2) % 3];
                V3 fc = vadd(d->p, n);
                V3 q[4] = {vsub(vsub(fc, u), v), vsub(vadd(fc, u), v), vadd(vadd(fc, u), v), vadd(vsub(fc, u), v)};
                if (sg < 0) { V3 t = q[1]; q[1] = q[3]; q[3] = t; }
                Color c = shade_baked(d->col, vnorm(n));
                rlColor4ub(c.r, c.g, c.b, 255);
                rlVertex3f(q[0].x, q[0].y, q[0].z); rlVertex3f(q[1].x, q[1].y, q[1].z); rlVertex3f(q[2].x, q[2].y, q[2].z);
                rlVertex3f(q[0].x, q[0].y, q[0].z); rlVertex3f(q[2].x, q[2].y, q[2].z); rlVertex3f(q[3].x, q[3].y, q[3].z);
            }
    }
    rlEnd();
}

// ---- holes punched in walls
typedef struct { int bld; V3 p, n; float r; unsigned seed; Color rim; } Breach;
#define MAX_BREACH 300
static Breach breaches[MAX_BREACH];
static int breachHead, breachCount;
static void add_breach(const World *w, const BldEvent *e) {
    const Building *B = &w->bld[e->bld];
    Breach *b = &breaches[breachHead];
    breachHead = (breachHead + 1) % MAX_BREACH;
    if (breachCount < MAX_BREACH) breachCount++;
    b->bld = e->bld; b->n = e->n;
    b->r = fminf(0.5f + sqrtf(e->imp) / 110.0f, 4.0f);
    V3 p = e->p;                                               // onto the wall it hit, just proud of windows and signs
    if (e->n.x != 0) p.x = (e->n.x > 0 ? B->mx.x : B->mn.x) + e->n.x * 0.09f;
    else if (e->n.z != 0) p.z = (e->n.z > 0 ? B->mx.z : B->mn.z) + e->n.z * 0.09f;
    else p.y = B->mx.y + 0.09f;
    b->p = p; b->seed = (unsigned)(drnd() * 1e9f);
    b->rim = bld_palette(e->bld);
}
static void draw_breaches(const World *w) {
    rlBegin(RL_TRIANGLES);
    for (int k = 0; k < breachCount; k++) {
        const Breach *b = &breaches[k];
        const Building *B = &w->bld[b->bld];
        if (B->collapsed) continue;
        V3 u = b->n.y != 0 ? v3(1, 0, 0) : v3(-b->n.z, 0, b->n.x), v = b->n.y != 0 ? v3(0, 0, 1) : v3(0, 1, 0);
        V3 lo = vsub(B->mn, v3(0.2f, 0.2f, 0.2f)), hi = vadd(B->mx, v3(0.2f, 0.2f, 0.2f));
        unsigned sd = b->seed;
        #define BR() ((sd = sd * 1664525u + 1013904223u) >> 8) / 16777216.0f
        V3 in[12], out[12];
        for (int i = 0; i < 12; i++) {
            float a = 6.2831853f * (i + 0.3f * BR()) / 12, r0 = b->r * (0.7f + 0.4f * BR()), r1 = r0 * (1.12f + 0.25f * BR());
            V3 dir = vadd(vscale(u, cosf(a)), vscale(v, sinf(a) * 0.85f));
            in[i] = vadd(b->p, vscale(dir, r0)); out[i] = vadd(vadd(b->p, vscale(dir, r1)), vscale(b->n, -0.02f));
            for (int q = 0; q < 2; q++) {                       // keep it on the wall
                V3 *P = q ? &out[i] : &in[i];
                if (b->n.x == 0) P->x = clampf(P->x, lo.x, hi.x);
                if (b->n.y == 0) P->y = fminf(P->y, hi.y);
                if (b->n.z == 0) P->z = clampf(P->z, lo.z, hi.z);
            }
        }
        #undef BR
        Color dark = shade_baked((Color){30, 27, 24, 255}, b->n), rim = shade_baked(b->rim, b->n);
        for (int i = 0; i < 12; i++) {
            int j = (i + 1) % 12;
            rlColor4ub(rim.r, rim.g, rim.b, 255);           // broken edge
            rlVertex3f(in[i].x, in[i].y, in[i].z); rlVertex3f(out[i].x, out[i].y, out[i].z); rlVertex3f(out[j].x, out[j].y, out[j].z);
            rlVertex3f(in[i].x, in[i].y, in[i].z); rlVertex3f(out[j].x, out[j].y, out[j].z); rlVertex3f(in[j].x, in[j].y, in[j].z);
            rlColor4ub(dark.r, dark.g, dark.b, 255);        // the dark inside
            rlVertex3f(b->p.x, b->p.y, b->p.z); rlVertex3f(in[i].x, in[i].y, in[i].z); rlVertex3f(in[j].x, in[j].y, in[j].z);
        }
    }
    rlEnd();
}

// ---- collapse: the building sinks into its dust, the rubble pile rises
typedef struct { Model anim, rubble; int hasAnim, hasRubble; } BldFx;
static BldFx bfx[MAX_BLD];

static void blank_range(Model *m, VRange r) {
    if (r.e <= r.s || !m->meshCount) return;
    int n = r.e - r.s;
    float *zeros = MemAlloc(n * 3 * sizeof(float));             // MemAlloc clears: degenerate triangles draw nothing
    UpdateMeshBuffer(m->meshes[0], 0, zeros, n * 3 * sizeof(float), r.s * 3 * sizeof(float));
    memcpy(m->meshes[0].vertices + r.s * 3, zeros, n * 3 * sizeof(float));
    MemFree(zeros);
}
// A lamp that has just been knocked down goes dark and leaves the baked city mesh.
static void refresh_poles(const World *w) {
    static int lastDown = -1;
    if (w->treesDown == lastDown) return;
    lastDown = w->treesDown;
    for (int i = 0; i < nPoles; i++) {
        Pole *P = &poles[i];
        if (P->gone || P->tree < 0 || !w->tree[P->tree].broken) continue;
        blank_range(&city, P->c); blank_range(&cityGlow, P->g); blank_range(&cityPool, P->p);
        P->gone = 1;
    }
}
static Model model_from_range(const Model *src, VRange r) {
    Mesh mesh = {0};
    int n = r.e - r.s;
    mesh.vertexCount = n; mesh.triangleCount = n / 3;
    mesh.vertices = MemAlloc(n * 3 * sizeof(float));
    mesh.colors = MemAlloc(n * 4);
    memcpy(mesh.vertices, src->meshes[0].vertices + r.s * 3, n * 3 * sizeof(float));
    memcpy(mesh.colors, src->meshes[0].colors + r.s * 4, n * 4);
    UploadMesh(&mesh, false);
    return LoadModelFromMesh(mesh);
}
// A box of rubble (centre, half-sizes, yaw and tilt) into a mesh.
static void mb_chunk(MeshB *m, V3 c, V3 h, float yaw, float tilt, Color col) {
    Matrix R = MatrixMultiply(MatrixRotateX(tilt), MatrixRotateY(yaw));
    V3 ax[3];
    for (int a = 0; a < 3; a++) {
        Vector3 e = Vector3Transform((Vector3){a == 0, a == 1, a == 2}, R);
        ax[a] = vscale(v3(e.x, e.y, e.z), a == 0 ? h.x : a == 1 ? h.y : h.z);
    }
    for (int a = 0; a < 3; a++)
        for (int sg = -1; sg <= 1; sg += 2) {
            V3 n = vscale(ax[a], (float)sg), u = ax[(a + 1) % 3], v = ax[(a + 2) % 3], fc = vadd(c, n);
            Color k = shade_baked(col, vnorm(n));
            mb_quad(m, vsub(vsub(fc, u), v), vsub(vadd(fc, u), v), vadd(vadd(fc, u), v), vadd(vsub(fc, u), v), k, c);
        }
}
static Model build_rubble(const World *w, int bi) {
    const Building *B = &w->bld[bi];
    MeshB m = {0};
    mbFlat = 1;
    float x0 = B->mn.x - 0.8f, x1 = B->mx.x + 0.8f, z0 = B->mn.z - 0.8f, z1 = B->mx.z + 0.8f;
    int nx = (int)clampf((x1 - x0) / 1.2f, 4, 48), nz = (int)clampf((z1 - z0) / 1.2f, 4, 48);
    Color dust = {138, 130, 118, 255};
    // The pile's surface, at full height (it is drawn lowered while it rises).
    #define RY(x, z) (lth(x, z) + building_mound(w, bi, x, z) + 0.03f)
    for (int i = 0; i < nx; i++)
        for (int j = 0; j < nz; j++) {
            float xa = lerpf(x0, x1, (float)i / nx), xb = lerpf(x0, x1, (float)(i + 1) / nx);
            float za = lerpf(z0, z1, (float)j / nz), zb = lerpf(z0, z1, (float)(j + 1) / nz);
            V3 a = v3(xa, RY(xa, za), za), b = v3(xb, RY(xb, za), za), c = v3(xb, RY(xb, zb), zb), d = v3(xa, RY(xa, zb), zb);
            float vb = 0.86f + 0.16f * drnd();                    // dusty, with a little variation (chunks carry the colour)
            Color col = {(unsigned char)(dust.r * vb), (unsigned char)(dust.g * vb), (unsigned char)(dust.b * vb), 255};
            V3 n = vnorm(vcross(vsub(c, a), vsub(b, a)));
            if (n.y < 0) n = vscale(n, -1);
            Color k = shade_baked(col, n);
            mb_quad(&m, a, b, c, d, k, v3((xa + xb) * 0.5f, -1e4f, (za + zb) * 0.5f));
        }
    // Slabs, blocks and (on the big ones) beams strewn over it, half buried.
    float area = (x1 - x0) * (z1 - z0);
    int nChunks = (int)clampf(area / 5.0f, 10, 220);
    int steel = B->kind == BLD_TOWER || B->kind == BLD_APARTMENT || B->kind == BLD_TERMINAL || B->kind == BLD_HANGAR || B->kind == BLD_WEDGE || B->kind == BLD_ATC || B->kind == BLD_CONCOURSE;
    for (int k = 0; k < nChunks; k++) {
        float x = lerpf(x0 + 0.5f, x1 - 0.5f, drnd()), z = lerpf(z0 + 0.5f, z1 - 0.5f, drnd());
        float sz = 0.3f + 1.4f * drnd() * drnd() + 0.08f * B->moundH;
        V3 h = v3(sz, sz * (0.15f + 0.3f * drnd()), sz * (0.4f + 0.6f * drnd()));
        Color col = bld_palette(bi);
        if (steel && drnd() < 0.15f) { h = v3(1.5f + 3.0f * drnd(), 0.12f, 0.12f); col = (Color){70, 66, 62, 255}; }
        mb_chunk(&m, v3(x, RY(x, z) + h.y * 0.3f, z), h, drnd() * 6.28f, (drnd() - 0.5f) * 0.9f, col);
    }
    #undef RY
    mbFlat = 0;
    return mb_model(&m);
}

static void destruction_reset(void) {
    for (int i = 0; i < MAX_BLD; i++) {
        if (bfx[i].hasAnim) UnloadModel(bfx[i].anim);
        if (bfx[i].hasRubble) UnloadModel(bfx[i].rubble);
        bfx[i].hasAnim = bfx[i].hasRubble = 0;
    }
    for (int i = 0; i < MAX_DEBRIS; i++) debris[i].alive = 0;
    breachCount = breachHead = 0;
}

// Dust rolling out from the foot of the building (and a taller cloud for tall buildings).
static void collapse_dust(const Building *B, float n, int big) {
    float Hb = B->mx.y - B->ground;
    for (int k = (int)n + (frand() < n - (int)n); k > 0; k--) {
        float side = frand();
        V3 p = side < 0.5f ? v3(lerpf(B->mn.x, B->mx.x, frand()), 0, frand() < 0.5f ? B->mn.z : B->mx.z) : v3(frand() < 0.5f ? B->mn.x : B->mx.x, 0, lerpf(B->mn.z, B->mx.z, frand()));
        V3 c = vscale(vadd(B->mn, B->mx), 0.5f);
        V3 out = vnorm(v3(p.x - c.x, 0, p.z - c.z));
        p.y = B->ground + 0.5f + (big ? frand() * Hb * 0.4f : 0.0f);
        float sp = 2.0f + 5.0f * frand();
        fx_emit(frand() < 0.75f ? FX_DUST : FX_SMOKE, p, vadd(vscale(out, sp), v3(0, 1.0f + 2.5f * frand(), 0)), 4.0f + 5.0f * frand(), 3.0f + 4.0f * frand() + 0.05f * Hb);
    }
}

static void start_collapse(const World *w, int bi) {
    const Building *B = &w->bld[bi];
    BldFx *f = &bfx[bi];
    if (rngCity[bi].e > rngCity[bi].s) { f->anim = model_from_range(&city, rngCity[bi]); f->anim.materials[0].shader = post_city_shader(); f->hasAnim = 1; }
    blank_range(&city, rngCity[bi]);
    blank_range(&cityGlow, rngGlow[bi]);
    blank_range(&cityPool, rngPool[bi]);
    blank_range(&cityPool, rngScreenPool[bi]);
    if (hasScreens) blank_range(&screens, rngScreen[bi]);
    f->rubble = build_rubble(w, bi); f->hasRubble = 1;
    float per = 2.0f * ((B->mx.x - B->mn.x) + (B->mx.z - B->mn.z));
    collapse_dust(B, fminf(per * 1.5f, 400.0f), 1);
}

// Each frame: what the physics reported, and the collapses in progress.
static void update_destruction(World *w, float dt) {
    for (int k = 0; k < w->nbev; k++) {
        const BldEvent *e = &w->bev[k];
        if (e->collapse) {
            const Building *B = &w->bld[e->bld];
            audio_play(SND_COLLAPSE, clampf(0.45f + (B->mx.y - B->ground) / 60.0f, 0.45f, 1.0f), e->p.x, B->ground + 3.0f, e->p.z);
            start_collapse(w, e->bld); continue;
        }
        audio_play(SND_BREACH, clampf(e->imp / 15000.0f, 0.25f, 1.0f), e->p.x, e->p.y, e->p.z);
        add_breach(w, e);
        int n = (int)clampf(e->imp / 900.0f, 3, 40);
        float sz = clampf(0.12f + sqrtf(e->imp) / 900.0f, 0.12f, 0.5f);
        for (int i = 0; i < n; i++)
            debris_spawn(vadd(e->p, vadd(vscale(e->n, 0.4f), v3((drnd() - 0.5f) * 1.5f, drnd() * 1.2f, (drnd() - 0.5f) * 1.5f))),
                         vadd(vscale(e->n, 1.5f + 4.0f * drnd()), v3((drnd() - 0.5f) * 4.0f, 1.0f + 4.0f * drnd(), (drnd() - 0.5f) * 4.0f)), sz * (0.5f + drnd()), bld_palette(e->bld));
        for (int i = 0; i < n; i++) fx_emit(FX_DUST, vadd(e->p, vscale(e->n, 0.6f)), vadd(vscale(e->n, 1.0f + 2.0f * frand()), frand3(1.2f)), 2.0f + 2.0f * frand(), 1.0f + 1.5f * frand());
    }
    w->nbev = 0;
    if (dt <= 0) return;
    for (int bi = 0; bi < w->nbld; bi++) {
        const Building *B = &w->bld[bi];
        BldFx *f = &bfx[bi];
        if (!f->hasAnim) continue;
        if (B->collapseT >= 1.0f) { UnloadModel(f->anim); f->hasAnim = 0; collapse_dust(B, 60, 0); continue; }
        float Hb = B->mx.y - B->ground, t = B->collapseT;
        collapse_dust(B, dt * (30.0f + 0.6f * Hb), 0);
        // Masonry coming off the top edge as it goes down.
        float top = B->ground + Hb * (1.0f - t * t) + 0.5f;
        float n = dt * clampf(Hb * 1.2f, 10, 60);
        V3 c = vscale(vadd(B->mn, B->mx), 0.5f);
        for (int k = (int)n + (drnd() < n - (int)n); k > 0; k--) {
            V3 p = drnd() < 0.5f ? v3(lerpf(B->mn.x, B->mx.x, drnd()), top, drnd() < 0.5f ? B->mn.z - 0.3f : B->mx.z + 0.3f)
                                 : v3(drnd() < 0.5f ? B->mn.x - 0.3f : B->mx.x + 0.3f, top, lerpf(B->mn.z, B->mx.z, drnd()));
            V3 out = vnorm(v3(p.x - c.x, 0, p.z - c.z));
            debris_spawn(p, vadd(vscale(out, 1.0f + 3.0f * drnd()), vscale(B->fallDir, 2.0f * drnd())), 0.15f + 0.35f * drnd(), bld_palette(bi));
        }
    }
}

// ---- helicopter: rotor wash and blade strikes
static int heliStruck[MAX_PLANES];
static void heli_fx(const World *w, float dt) {
    if (dt <= 0) return;
    for (int ai = 0; ai < w->nplanes; ai++) {
        const Airframe *A = &w->air[ai];
        if (A->kind != AC_HELI) continue;
        if (A->strikeT < 0) heliStruck[ai] = 0;
        // Downwash: dust (or spray over the bay) blown out in a ring under the rotor, the lower the more.
        float k = A->rpm * A->rpm * fminf(A->lift, 1.2f) * (1.0f - smoothk(2.0f, 14.0f, A->agl));
        if (k > 0.02f && !A->rotorBroken) {
            V3 hub = A->c.n[A->mast[1]].p;
            float n = 70.0f * k * dt;
            for (int j = (int)n + (frand() < n - (int)n); j > 0; j--) {
                float a = frand() * 6.2831853f, r = 2.5f + 5.5f * frand();
                V3 d = v3(cosf(a), 0, sinf(a));
                V3 p = v3(hub.x + d.x * r, 0, hub.z + d.z * r);
                float g = lth(p.x, p.z), sea = lsea(p.x, p.z) > 0 && g < AP_SEA_Y - 0.2f;
                p.y = (sea ? AP_SEA_Y : g) + 0.3f;
                V3 v = vadd(vscale(d, 7.0f + 9.0f * frand() * k), v3(0, 0.6f + 1.2f * frand(), 0));
                if (sea) fx_emit(FX_SPLASH, p, vscale(v, 0.6f), 0.8f + 0.6f * frand(), 0.6f + 0.8f * frand());
                else fx_emit(FX_DUST, p, v, 1.0f + 1.2f * frand(), 0.8f + 1.0f * frand());
            }
        }
        // The moment the blades hit something: they shatter outward, with sparks.
        if (A->strikeT >= 0 && !heliStruck[ai]) {
            heliStruck[ai] = 1;
            V3 hub = A->c.n[A->mast[1]].p;
            audio_play(SND_ROTOR, 1.0f, hub.x, hub.y, hub.z);
            for (int b = 0; b < 14; b++) {
                float a = frand() * 6.2831853f;
                V3 d = vadd(vscale(A->fwd, cosf(a)), vscale(A->right, sinf(a)));
                V3 p = vadd(hub, vscale(d, 1.0f + 4.0f * frand()));
                debris_spawn(p, vadd(vadd(vscale(d, 18.0f + 30.0f * frand()), v3(0, 3.0f + 6.0f * frand(), 0)), A->vel), 0.12f + 0.25f * frand(), (Color){52, 54, 58, 255});
            }
            for (int q = 0; q < 60; q++) fx_emit(FX_SPARK, vadd(hub, frand3(3.0f)), vadd(A->vel, frand3(14.0f)), 0.3f + 0.5f * frand(), 0.08f + 0.08f * frand());
            for (int q = 0; q < 20; q++) fx_emit(FX_DUST, vadd(hub, frand3(4.0f)), frand3(3.0f), 1.5f + frand(), 1.5f + 1.5f * frand());
        }
    }
}

static void draw_collapses(const World *w, float time) {
    for (int bi = 0; bi < w->nbld; bi++) {
        const Building *B = &w->bld[bi];
        BldFx *f = &bfx[bi];
        float t = B->collapseT, k = t * t * (3.0f - 2.0f * t);
        if (f->hasRubble) {
            f->rubble.transform = MatrixTranslate(0, -(1.0f - k) * (B->moundH * 1.3f + 0.3f), 0);
            DrawModel(f->rubble, (Vector3){0, 0, 0}, 1.0f, WHITE);
        }
        if (f->hasAnim) {
            float Hb = B->mx.y - B->ground;
            V3 c = v3((B->mn.x + B->mx.x) * 0.5f, B->ground, (B->mn.z + B->mx.z) * 0.5f);
            float sink = t * t * (Hb + 2.0f), lean = 0.12f * powf(t, 1.5f), shake = 0.10f * (1.0f - t) * sinf(time * 47.0f);
            V3 axis = vcross(v3(0, 1, 0), B->fallDir);
            Matrix M = MatrixTranslate(-c.x, -c.y, -c.z);
            if (vlen(axis) > 1e-3f) M = MatrixMultiply(M, MatrixRotate((Vector3){axis.x, axis.y, axis.z}, lean));
            M = MatrixMultiply(M, MatrixTranslate(c.x + shake * B->fallDir.z, c.y - sink, c.z + shake * B->fallDir.x));
            f->anim.transform = M;
            DrawModel(f->anim, (Vector3){0, 0, 0}, 1.0f, WHITE);
        }
    }
}

// ------------------------------------------------------------------- HUD ----

static Font hudFont;
static const Color HUD_ORANGE = {255, 140, 32, 255}, HUD_BG = {10, 12, 16, 200}, HUD_DIM = {160, 166, 176, 255}, HUD_LINE = {255, 255, 255, 28};

static void hud_load_font(void) {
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
static void txt(const char *s, float x, float y, float size, Color c) { DrawTextEx(hudFont, s, (Vector2){x, y}, size, size * 0.06f, c); }
static float txtw(const char *s, float size) { return MeasureTextEx(hudFont, s, size, size * 0.06f).x; }
static void slash(float x, float y, float w, float h, Color c) {       // slanted accent bar
    Vector2 A = {x + h * 0.4f, y}, B = {x + h * 0.4f + w, y}, C = {x + w, y + h}, D = {x, y + h};
    DrawTriangle(A, D, C, c); DrawTriangle(A, C, B, c);
}
static void hud_panel(float x, float y, float w, float h) {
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

static char footPrompt[64];                     // "[F] GET IN ..." when something is close enough
static void draw_foot_hud(const World *w, int help) {
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    const char *zn = zone_name(me.p);
    hud_panel(16, 16, 74 + txtw(zn, 20), 40);
    slash(26, 26, 5, 20, HUD_ORANGE); slash(35, 26, 5, 20, HUD_ORANGE);
    txt(zn, 58, 26, 20, RAYWHITE);
    const char *tr = TextFormat("%s [M]   %s [L]   %s [O]     %d FPS", place_name(me.p), ENV->name, WEATHER_NAME[weather], game_fps());
    txt(tr, sw - 22 - txtw(tr, 15), 22, 15, HUD_DIM);
    float px = 16, py = sh - 96, pw = 430, ph = 80;
    hud_panel(px, py, pw, ph);
    slash(px + 12, py + 16, 4, 26, HUD_ORANGE);
    txt(me.down > 0 ? "KNOCKED DOWN" : me.swim ? "SWIMMING" : "ON FOOT", px + 30, py + 14, 28, me.down > 0 ? (Color){240, 60, 50, 255} : RAYWHITE);
    txt("W/S walk   A/D turn   SHIFT run   SPACE jump   F get in", px + 30, py + 52, 14, HUD_DIM);
    float kmh = sqrtf(me.v.x * me.v.x + me.v.z * me.v.z) * 3.6f;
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
static void draw_hud(const Car *pc, const World *w, float vF, Controls ctl, int slowmo, int paused, int help) {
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
static void draw_flight_hud(const Airframe *A, const World *w, int slowmo, int paused, int help) {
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
static void draw_heli_hud(const Airframe *A, const World *w, int slowmo, int paused, int help) {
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

// -------------------------------------------------------- vehicle picker ----

static int pickerOpen, pickerSel;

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

static void draw_picker(void) {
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

// ---------------------------------------------------------------- main ----

static const V3 PALETTE[] = {{0.71f, 0.72f, 0.74f},   // bare stainless for the player
                             {0.10f, 0.35f, 0.85f}, {0.95f, 0.75f, 0.10f}, {0.15f, 0.65f, 0.30f},
                             {0.92f, 0.92f, 0.92f}, {0.55f, 0.20f, 0.75f}, {0.95f, 0.45f, 0.10f}, {0.20f, 0.20f, 0.22f}};

static int playerType = VEH_PICKUP;
static V3 player_paint(void) { return vehicle_def(playerType)->paint; }

// Start: facing the ramp on Default; facing up 7th Avenue toward Times Square on New York.
static float sndHush;                   // sound: the player's car was just replaced, so its jump in speed is not a crash
// Places to start and to teleport to: a region (or -1 for the world), a spot in its frame, a heading
// (degrees: 0 east, 90 north), in the right-hand lane wherever there is one.
typedef struct { const char *name; int reg; float x, z, hdg; } Dest;
static const Dest DESTS[] = {
    {"THE TOWN  -  PROVING GROUND", REG_TOWN, -20, 3.5f, 0},
    {"THE TOWN  -  MAIN AVENUE", REG_TOWN, -100, 50, 0},
    {"NEW YORK  -  TIMES SQUARE", REG_NEWYORK, -4, 15, 90},
    {"NEW YORK  -  UPTOWN", REG_NEWYORK, -4, 196, 90},
    {"THE AIRPORT  -  TERMINAL", REG_AIRPORT, -3.5f, 16, 90},
    {"THE AIRPORT  -  RUNWAY 09/27", REG_AIRPORT, 300, 177, 0},
    {"THE AIRPORT  -  CAUSEWAY", REG_AIRPORT, 900, 177, 0},
    {"LAGUARDIA  -  TERMINAL B", REG_LGA, -100, 165, 0},
    {"LAGUARDIA  -  RUNWAY 13/31", REG_LGA, -340, 485, 0},
    {"LAGUARDIA  -  RUNWAY 4/22 PIER", REG_LGA, 615, 140, 90},
    {"THE HIGHWAY  -  OUT IN THE COUNTRY", -1, 450, -3.5f, 180},
};
#define NDESTS ((int)(sizeof DESTS / sizeof DESTS[0]))
static const int MAP_START[MAP_COUNT] = {0, 2, 4, 7};      // where each card on the title menu starts you
static int startDest;                                       // R puts you back here
static V3 dest_pos(int d) {
    const Dest *D = &DESTS[d];
    float ox = D->reg >= 0 ? region_get(D->reg)->ox : 0, oz = D->reg >= 0 ? region_get(D->reg)->oz : 0;
    return v3(D->x + ox, 0, D->z + oz);
}
static void spawn_player(World *w) {
    onFoot = 0;
    skids_forget(0);
    sndHush = 0.3f;
    V3 p = dest_pos(startDest);
    float hr = DESTS[startDest].hdg * PI / 180.0f;
    car_build_vehicle(&w->cars[0], playerType, v3(p.x, terrain_height(p.x, p.z) + vehicle_def(playerType)->spawnH, p.z), -hr, player_paint());
}

static const V3 TAXI = {0.96f, 0.74f, 0.08f};

// ---------------------------------------------------------------- rubber ducks ----
static unsigned char duckFound[MAX_DUCKS];     // found this session

// An ellipsoid in the duck's frame (x forward, y up, z right; yaw about y), smooth-shaded.
static void duck_blob(V3 base, float cy, float sy, V3 c, V3 r, Color col, float gloss, V3 eye) {
    enum { SL = 12, ST = 7 };
    V3 P[ST + 1][SL + 1], N[ST + 1][SL + 1];
    for (int i = 0; i <= ST; i++) {
        float th = PI * i / ST, s = sinf(th), y = cosf(th);
        for (int j = 0; j <= SL; j++) {
            float ph = 2 * PI * j / SL, x = s * cosf(ph), z = s * sinf(ph);
            V3 l = v3(c.x + r.x * x, c.y + r.y * y, c.z + r.z * z), ln = vnorm(v3(x / r.x, y / r.y, z / r.z));
            P[i][j] = vadd(base, v3(l.x * cy - l.z * sy, l.y, l.x * sy + l.z * cy));
            N[i][j] = v3(ln.x * cy - ln.z * sy, ln.y, ln.x * sy + ln.z * cy);
        }
    }
    for (int i = 0; i < ST; i++)
        for (int j = 0; j < SL; j++) {
            int q[6][2] = {{i, j}, {i + 1, j}, {i + 1, j + 1}, {i, j}, {i + 1, j + 1}, {i, j + 1}};
            for (int k = 0; k < 6; k++) {
                V3 p = P[q[k][0]][q[k][1]];
                Color cc = shade_paint(col, N[q[k][0]][q[k][1]], p, eye, gloss);
                rlColor4ub(cc.r, cc.g, cc.b, cc.a);
                rlVertex3f(p.x, p.y, p.z);
            }
        }
}
static void draw_ducks(const World *w, V3 eye, float time) {
    const Color yel = {255, 204, 26, 255}, org = {255, 112, 18, 255}, blk = {20, 20, 22, 255};
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < w->nduck; i++) {
        const Duck *d = &w->duck[i];
        if (d->found) continue;
        V3 b = duck_pos(w, d, time);
        float dx = b.x - eye.x, dz = b.z - eye.z;
        if (dx * dx + dz * dz > 160.0f * 160.0f) continue;
        float yaw = d->yaw + (d->water ? 0.25f * sinf(time * 0.4f + (float)i) : 0.0f), cy = cosf(yaw), sy = sinf(yaw);
        duck_blob(b, cy, sy, v3(0, 0.17f, 0), v3(0.27f, 0.15f, 0.2f), yel, 0.7f, eye);           // body
        duck_blob(b, cy, sy, v3(-0.21f, 0.25f, 0), v3(0.09f, 0.08f, 0.1f), yel, 0.7f, eye);      // tail
        duck_blob(b, cy, sy, v3(0.13f, 0.39f, 0), v3(0.12f, 0.12f, 0.12f), yel, 0.7f, eye);      // head
        duck_blob(b, cy, sy, v3(0.26f, 0.365f, 0), v3(0.08f, 0.028f, 0.07f), org, 0.6f, eye);    // beak
        for (int s = -1; s <= 1; s += 2) duck_blob(b, cy, sy, v3(0.21f, 0.43f, 0.065f * s), v3(0.025f, 0.03f, 0.025f), blk, 0.9f, eye);
    }
    rlEnd();
}

static int duckInReach;                                    // an unfound duck is close enough to collect with Y
static char toastMsg[64];
static float toastT;
static void hud_toast(const char *s) { snprintf(toastMsg, sizeof toastMsg, "%s", s); toastT = 2.8f; }

// Duck count (top centre, once you have found one) and the last message.
static void draw_duck_hud(const World *w, float dt) {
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
    if (duckInReach) {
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

// ---------------------------------------------------------------- sound ----
// Each frame: tell the synthesiser (audio.c) what every engine, the wind and the tyres are doing, and
// turn sudden stops and newly snapped beams into crash sounds. Other events (glass, explosions,
// buildings, rotor strikes, ducks) play from where they happen in the code.
static int soundOff;
static float sndRev[MAX_CARS]; static int sndGear[MAX_CARS];
typedef struct { V3 pos, vel; int broken; float cool; } HitTrack;
static HitTrack hitCar[MAX_CARS], hitAir[MAX_PLANES];
static int sndTrees = -1;

// Engine speed 0..1 from road speed through made-up gears (the physics has no gearbox).
static float car_rev(int i, const Car *c, float dt) {
    static const float PET[5] = {13, 24, 36, 48, 62}, DSL[8] = {4, 7, 11, 15, 20, 26, 33, 41};
    float v = fabsf(vdot(c->vel, c->fwd)), want;
    if (c->type == VEH_PICKUP) want = v / 58.0f;
    else {
        const float *top = c->type == VEH_SEMI ? DSL : PET; int ng = c->type == VEH_SEMI ? 8 : 5, g = sndGear[i] < ng ? sndGear[i] : ng - 1;
        float r = v / top[g];
        if (r > 0.93f && g < ng - 1) g++; else if (r < 0.42f && g > 0) g--;
        sndGear[i] = g; r = v / top[g];
        if (g == 0) r = fmaxf(r, 0.4f * c->ctl.throttle);                // slipping the clutch off the line
        want = r;
    }
    int spin = 0;
    for (int k = 0; k < c->nw; k++) spin |= c->w[k].contact && c->w[k].slip > 0.3f;
    if (spin && c->ctl.throttle > 0.5f) want += 0.25f;                   // wheelspin lets it rev
    sndRev[i] += (clampf(want, 0, 1) - sndRev[i]) * fminf(1.0f, dt * (c->type == VEH_SEMI ? 5.0f : 9.0f));
    return sndRev[i];
}

// A sudden change of velocity, or beams snapping, is a crash. Returns its loudness (0 = none).
static float hit_track(HitTrack *h, V3 pos, V3 vel, int broken, float simdt, float dt) {
    float out = 0;
    h->cool -= dt;
    V3 dp = vsub(pos, h->pos), dv = vsub(vel, h->vel);
    int jumped = vdot(dp, dp) > 16.0f || broken < h->broken;            // respawned or swapped: not a crash
    if (!jumped && simdt > 0 && h->cool <= 0) {
        float a = vlen(dv) / simdt;
        if (a > 55.0f && vlen(dv) > 0.5f) out = clampf((a - 40.0f) / 420.0f, 0.12f, 1.0f);
        if (broken > h->broken) out = fmaxf(out, clampf(0.2f + 0.07f * (broken - h->broken), 0, 1));
        if (out > 0) h->cool = 0.09f;
    }
    if (simdt > 0 || jumped) { h->pos = pos; h->vel = vel; h->broken = broken; }
    return out;
}

static void sound_frame(World *w, Camera3D cam, int flying, const Airframe *ap, int inside, int paused, int slowmo, float simdt, float dt) {
    V3 eye = v3(cam.position.x, cam.position.y, cam.position.z);
    V3 right = vnorm(vcross(vsub(v3(cam.target.x, cam.target.y, cam.target.z), eye), v3(cam.up.x, cam.up.y, cam.up.z)));
    audio_listener(eye.x, eye.y, eye.z, right.x, right.y, right.z);
    AudioParams P = {0};
    P.master = soundOff || paused ? 0.0f : 0.85f;
    P.rate = slowmo ? 0.5f : 1.0f;
    const Car *pc = &w->cars[0];
    // Engines: the player's car on voice 0, the nearest moving others on the rest.
    for (int k = 0; k < AUD_CARS; k++) P.car[k].id = -1;
    float best[AUD_CARS]; for (int k = 0; k < AUD_CARS; k++) best[k] = 0;
    for (int i = 0; i < w->ncars; i++) {
        const Car *c = &w->cars[i];
        if (!c->active || c->exploded) continue;
        float rev = car_rev(i, c, dt), sp = vlen(c->vel);
        float load = fmaxf(c->ctl.throttle, vdot(c->vel, c->fwd) < -0.3f ? c->ctl.brake : 0.0f);
        int running = i == 0 ? !flying && !onFoot : (sp > 0.5f || c->ctl.throttle > 0.02f);    // parked cars are switched off
        float eng = car_engine_health(c);
        if (!running || eng <= 0) continue;                 // a dead engine makes no sound
        load *= eng; rev *= 0.5f + 0.5f * eng;              // a hurt one labours
        float gl, gr;
        audio_spatial(c->pos.x, c->pos.y, c->pos.z, 7.0f, &gl, &gr);
        if (i == 0 && inside) gl = gr = 0.75f;
        AudCar v = {i, c->type == VEH_PICKUP ? ENG_ELECTRIC : c->type == VEH_SEMI ? ENG_DIESEL : ENG_PETROL, rev, load, gl, gr};
        if (i == 0) { P.car[0] = v; continue; }
        float g = gl + gr;
        for (int k = 1; k < AUD_CARS; k++)                              // keep the loudest three, loudest first
            if (g > best[k]) {
                for (int m = AUD_CARS - 1; m > k; m--) { P.car[m] = P.car[m - 1]; best[m] = best[m - 1]; }
                P.car[k] = v; best[k] = g; break;
            }
    }
    // Keep each car on the voice it already has, so engines do not swap pitch when the order changes.
    static int slot[AUD_CARS] = {-1, -1, -1, -1};
    AudCar keep[AUD_CARS]; int used[AUD_CARS] = {0};
    for (int k = 1; k < AUD_CARS; k++) { keep[k].id = -1; keep[k].gl = keep[k].gr = 0; }
    for (int k = 1; k < AUD_CARS; k++)
        for (int m = 1; m < AUD_CARS; m++) if (P.car[m].id >= 0 && P.car[m].id == slot[k]) { keep[k] = P.car[m]; used[m] = 1; }
    for (int m = 1; m < AUD_CARS; m++) {
        if (P.car[m].id < 0 || used[m]) continue;
        for (int k = 1; k < AUD_CARS; k++) if (keep[k].id < 0) { keep[k] = P.car[m]; break; }
    }
    for (int k = 1; k < AUD_CARS; k++) { P.car[k] = keep[k]; slot[k] = keep[k].id; }

    // Wind and tyres, for whatever the listener is riding in.
    V3 yv = flying && ap ? ap->vel : onFoot ? me.v : pc->vel;
    float sp = vlen(yv);
    P.wind = fminf(1.0f, powf(sp / 80.0f, 1.6f)) * (inside ? 0.45f : 0.7f) + 0.02f;
    if (!flying) {
        int nc = 0; float slip = 0;
        for (int k = 0; k < pc->nw; k++) if (pc->w[k].contact) { nc++; slip = fmaxf(slip, pc->w[k].slip); }
        int paved = lroad(pc->pos.x, pc->pos.z) != 0;
        float fr = pc->nw ? (float)nc / pc->nw : 0.0f;
        P.road = fr * fminf(1.0f, powf(sp / 45.0f, 1.2f)) * (paved ? 0.45f : 0.7f);
        P.skid = sp > 2.0f ? clampf((slip - 0.12f) / 0.6f, 0, 1) * (paved ? 1.0f : 0.15f) * (weather == 3 ? 0.15f : weather ? 0.7f : 1.0f) : 0.0f;
    } else if (ap && ap->kind == AC_AIRLINER && ap->onGround) P.road = fminf(1.0f, sp / 70.0f) * 0.6f;
    P.rain = weather == 2 ? (inside ? 0.7f : 1.0f) : 0.0f;
    // Scraping: aircraft sliding on the ground (from emit_crash_fx), cars on their roof or side.
    P.scrape = sndScrape;
    for (int i = 0; i < w->ncars; i++) {
        const Car *c = &w->cars[i];
        if (!c->active || c->up.y > 0.35f || vlen(c->vel) < 2.5f || c->pos.y > lth(c->pos.x, c->pos.z) + 2.0f) continue;
        float gl, gr;
        audio_spatial(c->pos.x, c->pos.y, c->pos.z, 10.0f, &gl, &gr);
        P.scrape = fmaxf(P.scrape, 0.5f * (gl + gr) * fminf(1.0f, vlen(c->vel) / 15.0f));
    }
    for (int i = 0; i < w->ncars; i++) {                    // the nearest siren
        const Car *c = &w->cars[i];
        if (!c->active || !c->siren) continue;
        float gl, gr;
        audio_spatial(c->pos.x, c->pos.y, c->pos.z, 28.0f, &gl, &gr);
        if (i == 0 && inside && !flying) gl = gr = 0.45f;
        if (gl + gr > P.sirenL + P.sirenR) { P.sirenL = gl; P.sirenR = gr; }
    }
    for (int ai = 0; ai < w->nplanes; ai++) {
        if (fireT[ai] <= 0) continue;
        float gl, gr;
        audio_spatial(w->air[ai].pos.x, w->air[ai].pos.y, w->air[ai].pos.z, 18.0f, &gl, &gr);
        P.fire = fmaxf(P.fire, 0.5f * (gl + gr) * fminf(1.0f, fireT[ai] / 20.0f));
    }
    // Helicopter and the airliner you can fly.
    if (w->heli >= 0) {
        const Airframe *A = &w->air[w->heli];
        P.heliRpm = A->rotorBroken ? fminf(A->rpm, 0.5f) : A->rpm; P.heliLoad = A->thr; P.heliTail = A->tailBroken ? 0.0f : 1.0f;
        audio_spatial(A->pos.x, A->pos.y, A->pos.z, 26.0f, &P.heliL, &P.heliR);
        if (flying == 2 && inside) P.heliL = P.heliR = 0.6f;
    }
    if (w->flyable >= 0) {
        const Airframe *A = &w->air[w->flyable];
        P.jetN1 = A->wrecked ? 0.0f : A->pilot ? 0.22f + 0.78f * A->thr : A->thr > 0.02f ? 0.22f + 0.78f * A->thr : 0.0f;
        audio_spatial(A->pos.x, A->pos.y, A->pos.z, 45.0f, &P.jetL, &P.jetR);
        if (flying == 1 && inside) P.jetL = P.jetR = 0.4f;
    }
    audio_set(&P);

    // Crashes.
    if (sndHush > 0) { hitCar[0].cool = sndHush; sndHush = 0; }
    for (int i = 0; i < w->ncars; i++) {
        const Car *c = &w->cars[i];
        if (!c->active) { hitCar[i].cool = 0.3f; continue; }
        float g = hit_track(&hitCar[i], c->pos, c->vel, c->brokenBeams, simdt, dt);
        if (g > 0) audio_play(SND_CRASH, fminf(1.0f, g * (c->type == VEH_SEMI ? 1.3f : 1.0f)), c->pos.x, c->pos.y, c->pos.z);
    }
    for (int ai = 0; ai < w->nplanes; ai++) {
        const Airframe *A = &w->air[ai];
        if (A->asleep) { hitAir[ai].pos = A->pos; hitAir[ai].vel = A->vel; hitAir[ai].broken = A->nbroken; continue; }
        float g = hit_track(&hitAir[ai], A->pos, A->vel, A->nbroken, simdt, dt);
        if (g > 0) audio_play(SND_CRASH, fminf(1.0f, g * 1.4f), A->pos.x, A->pos.y, A->pos.z);
    }
    // Trees going over.
    if (sndTrees > w->treesDown) sndTrees = -1;
    if (sndTrees >= 0 && w->treesDown > sndTrees)
        for (int i = 0; i < w->ntree; i++) {
            const Tree *T = &w->tree[i];
            if (T->broken && T->tilt < 0.12f) audio_play(T->kind == TREE_POLE ? SND_CRASH : SND_TREE, clampf(T->h / 12.0f, 0.4f, 1.0f), T->x, T->y + 1.0f, T->z);
        }
    sndTrees = w->treesDown;
}

// Build a map: world, meshes, road data for the renderer, player and parked vehicles.
static int trafficOn = 1;
#define TRAFFIC_CARS 8

// ----------------------------------------------------------- the police ----
// Hit another car and you are expected to stay put. Drive off and it is a hit-and-run: every patrol
// car in traffic comes after you with its siren on (traffic.c does the driving). It ends when they
// box you in at a standstill, or when you get far enough away for long enough.
enum { LAW_CLEAR, LAW_AT_SCENE, LAW_WANTED };
static int lawState;
static V3 lawScene;
static float lawT, lawHeld, lawLost, lawPrevSpeed, lawGrace;
static float lawDmg[MAX_CARS]; static int lawBroken[MAX_CARS];
static void law_reset(World *w) { lawState = LAW_CLEAR; lawT = lawHeld = lawLost = 0; lawGrace = 1.0f; traffic_pursue(w, 0); }
static void law_frame(World *w, float dt, int flying) {
    const Car *pc = &w->cars[0];
    float speed = vlen(pc->vel);
    V3 you = onFoot ? me.p : pc->pos;                   // where the player is (out of the car, on foot)
    float yourSpeed = onFoot ? vlen(me.v) : speed;
    // Did the player's car just hit someone? Another car close by took damage while the player was moving.
    int hit = 0, hitPolice = 0;
    for (int j = 1; j < w->ncars; j++) {
        const Car *c = &w->cars[j];
        int hurt = c->active && (c->brokenBeams > lawBroken[j] || c->damage > lawDmg[j] + 0.2f);
        lawDmg[j] = c->active ? c->damage : 0; lawBroken[j] = c->active ? c->brokenBeams : 0;
        if (!hurt || lawGrace > 0 || flying || vlen(vsub(c->pos, pc->pos)) > 8.0f || fmaxf(speed, lawPrevSpeed) < 2.0f) continue;
        if (traffic_is_police(j)) { if (!traffic_pursuing()) hitPolice = 1; continue; }    // a patrol car ramming you is not your offence
        hit = 1;
    }
    lawPrevSpeed = speed;
    if (lawGrace > 0) lawGrace -= dt;
    if (getenv("BEAMLITE_WANTED") && lawState != LAW_WANTED && lawGrace <= 0) hitPolice = 1;     // scripted runs: start wanted
    if (flying || (!pc->active && !onFoot)) { if (lawState != LAW_CLEAR) law_reset(w); return; }
    if (lawState == LAW_CLEAR && hit) {
        lawState = LAW_AT_SCENE; lawScene = you; lawT = 0;
        hud_toast(traffic_police_dist(w, you) < 1e8f ? "YOU HIT A CAR: STAY AT THE SCENE" : "YOU HIT A CAR");
    } else if (lawState == LAW_AT_SCENE) {
        lawT += dt;
        if (hit) { lawScene = you; lawT = 0; }
        if (vlen(vsub(you, lawScene)) > 30.0f) hitPolice = 1;                  // drove off
        else if (lawT > 12.0f) { lawState = LAW_CLEAR; hud_toast("DETAILS EXCHANGED: FREE TO GO"); }
    }
    if (hitPolice && lawState != LAW_WANTED) {
        if (traffic_police_dist(w, you) > 1e8f) { lawState = LAW_CLEAR; return; }      // no police about (traffic is off)
        lawState = LAW_WANTED; lawHeld = lawLost = 0;
        traffic_pursue(w, 1);
        hud_toast("HIT AND RUN: POLICE IN PURSUIT");
    }
    if (lawState == LAW_WANTED) {
        float d = traffic_police_dist(w, you);
        lawHeld = d < 15.0f && yourSpeed < 1.5f ? lawHeld + dt : 0;
        lawLost = d > 95.0f ? lawLost + dt : 0;
        if (lawHeld > 3.0f) { law_reset(w); hud_toast("BUSTED"); }
        else if (lawLost > 12.0f) { law_reset(w); hud_toast("YOU LOST THEM"); }
    }
}
static void draw_law_hud(void) {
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

static int ducksOn;                 // "Find the ducks!" on the map menu: off unless the player ticks it
// Road rectangles for the wet-road reflections: the nearest few to where the player is.
static void set_road_rects(V3 p) {
    float rr[32][4]; int nh;
    int n = road_rects(rr, 32, &nh, p.x, p.z);
    post_set_roads((const float (*)[4])rr, n, nh);
}
// Cars parked about the world: by the town's side streets, cabs on 7th Avenue and at both airports'
// kerbs, and a Port Authority police SUV at LaGuardia.
static void park_cars(World *w) {
    struct { int reg, type; float x, z, yaw; V3 col; } P[] = {
        {REG_TOWN, VEH_HATCH, -5.8f, 26, PI / 2, PALETTE[1]}, {REG_TOWN, VEH_PICKUP, 5.8f, 30, -PI / 2, PALETTE[2]},
        {REG_NEWYORK, VEH_HATCH, -6.8f, 24, -PI / 2, TAXI}, {REG_NEWYORK, VEH_HATCH, 6.8f, 58, PI / 2, TAXI}, {REG_NEWYORK, VEH_PICKUP, -6.8f, 114, -PI / 2, PALETTE[1]},
        {REG_AIRPORT, VEH_HATCH, -20, 47, 0, TAXI}, {REG_AIRPORT, VEH_HATCH, -12, 47, 0, TAXI}, {REG_AIRPORT, VEH_PICKUP, 60, 47, 0, PALETTE[2]},
        {REG_LGA, VEH_HATCH, -60, 171.5f, 0, TAXI}, {REG_LGA, VEH_HATCH, -48, 171.5f, 0, TAXI}, {REG_LGA, VEH_POLICE, 120, 171.5f, 0, vehicle_def(VEH_POLICE)->paint},
    };
    w->ncars = 1;
    for (int i = 0; i < (int)(sizeof P / sizeof P[0]) && w->ncars < MAX_CARS; i++) {
        float x = P[i].x + region_get(P[i].reg)->ox, z = P[i].z + region_get(P[i].reg)->oz;
        Car *c = &w->cars[w->ncars++];
        car_build_vehicle(c, P[i].type, v3(x, terrain_height(x, z) + vehicle_def(P[i].type)->spawnH, z), P[i].yaw, P[i].col);
        c->ctl = (Controls){0, 0.6f, 0, 1};
    }
}
// Build the world (once), and put the player at the start.
static void load_world(World *w, int *nextSlot) {
    destruction_reset();
    traffic_clear(w);
    law_reset(w);
    world_init(w, 0);
    place_poles(w);
    build_world_meshes(w);
    const Region *ny = region_get(REG_NEWYORK);
    post_set_broadway(TS_X + ny->ox - BW_DX * (TS_Z + ny->oz), BW_DX, BW_HALF * sqrtf(1 + BW_DX * BW_DX), 0, CITY_Z0 + ny->oz, CITY_Z1 + ny->oz);
    for (int i = 0; i < MAX_CARS; i++) skids_forget(i);
    skidCount = skidHead = 0; shardCount = 0; dropsInit = 0;
    for (int i = 0; i < MAX_SPRAY; i++) spray[i].life = 0;
    fx_clear();
    spawn_player(w);
    park_cars(w);
    set_road_rects(w->cars[0].pos);
    for (int i = 0; i < w->nduck; i++) w->duck[i].found = duckFound[i];   // ducks stay found for the session
    if (!ducksOn && !getenv("BEAMLITE_PROF")) w->nduck = 0;               // no duck hunt unless it was ticked on the menu
    if (trafficOn) traffic_init(w, TRAFFIC_CARS, w->cars[0].pos);
    *nextSlot = w->ncars;
}
// Move the player to destination d: a fresh car there, the traffic redealt around it, any chase over.
static void teleport(World *w, int d, int *nextSlot) {
    startDest = d;
    spawn_player(w);
    law_reset(w);
    if (trafficOn) { traffic_clear(w); traffic_init(w, TRAFFIC_CARS, w->cars[0].pos); }
    *nextSlot = w->ncars;
    set_road_rects(w->cars[0].pos);
    hud_toast(DESTS[d].name);
}

// The teleport menu (M): every destination, with a strip map of the world showing where each is.
static int teleOpen, teleSel;
static void draw_teleport(const World *w) {
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    DrawRectangle(0, 0, (int)sw, (int)sh, (Color){0, 0, 0, 140});
    float pw = fminf(980, sw - 40), x0 = sw * 0.5f - pw * 0.5f, y0 = fmaxf(20, sh * 0.5f - 300);
    hud_panel(x0, y0, pw, 600);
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
    for (int d = 0; d < NDESTS; d++) {
        V3 p = dest_pos(d);
        DrawCircle((int)MX(p.x), (int)MY(p.z), d == teleSel ? 6 : 3.5f, d == teleSel ? HUD_ORANGE : (Color){255, 214, 60, 255});
    }
    V3 pp = w->cars[0].pos;
    DrawCircle((int)MX(pp.x), (int)MY(pp.z), 5, RAYWHITE); DrawCircleLines((int)MX(pp.x), (int)MY(pp.z), 8, RAYWHITE);
    #undef MX
    #undef MY
    // The list.
    float ly = my0 + mh + 20, colw = (pw - 48) * 0.5f;
    for (int d = 0; d < NDESTS; d++) {
        float lx = x0 + 24 + (d >= 6 ? colw : 0), yy = ly + (d % 6) * 40;
        int sel = d == teleSel;
        if (sel) DrawRectangle((int)lx - 6, (int)yy - 6, (int)colw - 8, 34, (Color){255, 140, 32, 50});
        txt(TextFormat("%d", (d + 1) % 10), lx, yy, 20, d < 10 ? (sel ? HUD_ORANGE : HUD_DIM) : (Color){0, 0, 0, 0});
        txt(DESTS[d].name, lx + 30, yy, 20, sel ? RAYWHITE : HUD_DIM);
    }
    const char *hint = "UP / DOWN  choose      ENTER  go      1-9, 0  go straight there      ESC  back";
    txt(hint, sw * 0.5f - txtw(hint, 16) * 0.5f, y0 + 600 - 34, 16, HUD_DIM);
}


// ------------------------------------------------------------- front end ----
// The splash (logo over a picture, two seconds) and the map menu. The pictures are frames from the
// game itself, kept in assets/; a missing file just leaves a plain backdrop.
static Texture2D feSplash, feMap[MAP_COUNT];
static const char *MAP_TITLE[MAP_COUNT] = {"THE TOWN", "NEW YORK CITY", "THE AIRPORT", "LAGUARDIA"};
static const char *MAP_BLURB[MAP_COUNT] = {
    "Where it all starts. A small town at a crossroads, forest on the hills, and the proving ground: launch ramp, washboard and crash wall.",
    "Midtown at full height. Eleven avenues and nine streets of towers, the screens of Times Square, yellow cabs and steaming manholes.",
    "A bayside airfield with a runway out on a causeway. Fly the airliner or the helicopter, with kilometres of sky in every direction.",
    "After LaGuardia: two runways crossing by the water, out on piers into the bay, glass concourses full of airliners, and Queens.",
};
static const char *MAP_TAGS[MAP_COUNT][3] = {{"PROVING GROUND", "TOWN", "HILLS"}, {"TIMES SQUARE", "290 BUILDINGS", "TRAFFIC"}, {"AIRLINER", "HELICOPTER", "THE BAY"}, {"TWO RUNWAYS", "GATES", "QUEENS"}};
static const char *FE_COPYRIGHT = "2026 J&J STUDIO";

static Texture2D fe_load(const char *name) {
    const char *dirs[] = {GetApplicationDirectory(), "", "../"};
    for (int i = 0; i < 3; i++) {
        const char *path = TextFormat("%sassets/%s", dirs[i], name);
        if (!FileExists(path)) continue;
        Image im = LoadImage(path);
        if (!im.data) continue;
        Texture2D t = LoadTextureFromImage(im);
        UnloadImage(im);
        GenTextureMipmaps(&t);
        SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
        return t;
    }
    return (Texture2D){0};
}
static void fe_init(void) {
    const char *files[MAP_COUNT] = {"map_town.png", "map_newyork.png", "map_airport.png", "map_lga.png"};
    feSplash = fe_load("splash.png");
    for (int i = 0; i < MAP_COUNT; i++) feMap[i] = fe_load(files[i]);
}
// Fill a rectangle with a picture, cropping whatever doesn't fit. zoom > 1 pushes in on the centre.
static void fe_cover(Texture2D t, Rectangle d, float zoom, Color tint) {
    if (!t.id) { DrawRectangleGradientV((int)d.x, (int)d.y, (int)d.width, (int)d.height, (Color){34, 40, 56, tint.a}, (Color){10, 12, 18, tint.a}); return; }
    float ta = (float)t.width / t.height, da = d.width / d.height;
    float w = ta > da ? t.height * da : t.width, h = ta > da ? t.height : t.width / da;
    w /= zoom; h /= zoom;
    DrawTexturePro(t, (Rectangle){(t.width - w) * 0.5f, (t.height - h) * 0.5f, w, h}, d, (Vector2){0, 0}, 0, tint);
}
static float fe_sat(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static Color fe_a(Color c, float a) { c.a = (unsigned char)(c.a * fe_sat(a)); return c; }
// The copyright line with its sign drawn by hand (the HUD font is loaded as plain ASCII). align: 0 left, 1 centre, 2 right.
static void fe_copyright(float x, float y, float size, int align, Color c) {
    float r = size * 0.44f, w = 2 * r + size * 0.32f + txtw(FE_COPYRIGHT, size);
    x -= align == 1 ? w * 0.5f : align == 2 ? w : 0;
    Vector2 o = {x + r, y + size * 0.47f};
    DrawRing(o, r - size * 0.075f, r, 0, 360, 40, c);
    DrawRing(o, r * 0.36f, r * 0.36f + size * 0.085f, 50, 310, 24, c);
    txt(FE_COPYRIGHT, x + 2 * r + size * 0.32f, y, size, c);
}
// The wordmark, centred on cx with its top at y.
static void fe_logo(float cx, float y, float size, float alpha) {
    float wb = txtw("BEAM", size), wl = txtw("LITE", size), gap = size * 0.04f, x = cx - (wb + gap + wl) * 0.5f;
    txt("BEAM", x + size * 0.03f, y + size * 0.04f, size, fe_a((Color){0, 0, 0, 170}, alpha));
    txt("LITE", x + wb + gap + size * 0.03f, y + size * 0.04f, size, fe_a((Color){0, 0, 0, 170}, alpha));
    txt("BEAM", x, y, size, fe_a(WHITE, alpha));
    txt("LITE", x + wb + gap, y, size, fe_a(HUD_ORANGE, alpha));
    slash(x, y + size * 0.93f, wb + gap + wl - size * 0.1f, size * 0.055f, fe_a(HUD_ORANGE, alpha));
    slash(x - size * 0.32f, y + size * 0.93f, size * 0.2f, size * 0.055f, fe_a(WHITE, alpha));
}
// Greedy word wrap; returns the y below the last line.
static float fe_wrap(const char *s, float x, float y, float w, float size, Color c) {
    char line[256] = "", word[64];
    while (*s) {
        int n = 0;
        while (*s && *s != ' ' && n < 63) word[n++] = *s++;
        word[n] = 0;
        while (*s == ' ') s++;
        char tryl[256];
        snprintf(tryl, sizeof tryl, "%s%s%s", line, line[0] ? " " : "", word);
        if (line[0] && txtw(tryl, size) > w) { txt(line, x, y, size, c); y += size * 1.28f; snprintf(line, sizeof line, "%s", word); }
        else snprintf(line, sizeof line, "%s", tryl);
    }
    if (line[0]) { txt(line, x, y, size, c); y += size * 1.28f; }
    return y;
}
static void fe_shot(const char *what) {             // BEAMLITE_FE_SHOT=<prefix>: save this screen (for checking the front end)
    Image im = LoadImageFromScreen();
    ExportImage(im, TextFormat("%s.%s.png", getenv("BEAMLITE_FE_SHOT"), what));
    UnloadImage(im);
}

static void fe_draw_splash(float t) {
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight(), u = sh / 900.0f;
    ClearBackground(BLACK);
    fe_cover(feSplash, (Rectangle){0, 0, sw, sh}, 1.0f + 0.03f * t, fe_a(WHITE, t / 0.2f));
    DrawRectangleGradientV(0, 0, (int)sw, (int)(sh * 0.45f), (Color){0, 0, 0, 150}, (Color){0, 0, 0, 0});
    DrawRectangleGradientV(0, (int)(sh * 0.5f), (int)sw, (int)(sh * 0.5f) + 1, (Color){0, 0, 0, 0}, (Color){0, 0, 0, 235});
    float k = fe_sat((t - 0.25f) / 0.22f), ease = 1 - (1 - k) * (1 - k) * (1 - k);
    if (k > 0) {                                     // the logo lands, a touch oversized, and settles
        float size = 190 * u * (1.45f - 0.45f * ease);
        float pulse = 0.5f + 0.5f * sinf((t - 0.25f) * 9.0f);
        fe_logo(sw * 0.5f, sh * 0.70f - size * 0.5f, size, ease);
        const char *tag = "SOFT-BODY DRIVING SANDBOX";
        float ts = 30 * u, tw = txtw(tag, ts) + ts * 0.9f * 24;
        float a2 = fe_sat((t - 0.55f) / 0.3f), x = sw * 0.5f - tw * 0.5f;
        for (const char *c = tag; *c; c++) { char one[2] = {*c, 0}; txt(one, x, sh * 0.70f + 118 * u, ts, fe_a((Color){235, 238, 245, 255}, a2 * (0.82f + 0.18f * pulse))); x += txtw(one, ts) + ts * 0.9f; }
        BeginBlendMode(BLEND_ADDITIVE);              // a glint runs along the underline
        float gx = sw * 0.5f + (fe_sat((t - 0.6f) / 0.9f) - 0.5f) * 900 * u;
        DrawRectangleGradientH((int)(gx - 260 * u), (int)(sh * 0.70f + 80 * u), (int)(260 * u), (int)(5 * u), (Color){255, 200, 120, 0}, (Color){255, 230, 190, 230});
        DrawRectangleGradientH((int)gx, (int)(sh * 0.70f + 80 * u), (int)(260 * u), (int)(5 * u), (Color){255, 230, 190, 230}, (Color){255, 200, 120, 0});
        DrawRectangle(0, 0, (int)sw, (int)sh, fe_a((Color){255, 236, 210, 255}, 0.75f * (1 - fe_sat((t - 0.25f) / 0.32f))));   // the flash as it lands
        EndBlendMode();
    }
    fe_copyright(sw * 0.5f, sh - 56 * u, 23 * u, 1, fe_a((Color){200, 205, 214, 255}, (t - 0.4f) / 0.4f));
    DrawRectangle(0, 0, (int)sw, (int)sh, fe_a(BLACK, (t - 1.75f) / 0.25f));        // out to black
}
// Two seconds of logo. Any key or click moves on early.
static void fe_splash(void) {
    double t0 = GetTime();
    int shot = 0;
    while (!WindowShouldClose()) {
        float t = (float)(GetTime() - t0);
        if (getenv("BEAMLITE_FE_SHOT")) t = 1.1f;
        if (t >= 2.0f || (t > 0.3f && (GetKeyPressed() || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)))) break;
        BeginDrawing();
        fe_draw_splash(t);
        EndDrawing();
        if (getenv("BEAMLITE_FE_SHOT") && ++shot == 20) { fe_shot("splash"); break; }
    }
}

static void fe_loading(int map) {
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight(), u = sh / 900.0f;
    BeginDrawing();
    ClearBackground(BLACK);
    fe_cover(feMap[map], (Rectangle){0, 0, sw, sh}, 1.0f, (Color){255, 255, 255, 110});
    DrawRectangleGradientV(0, (int)(sh * 0.4f), (int)sw, (int)(sh * 0.6f) + 1, (Color){0, 0, 0, 0}, (Color){0, 0, 0, 230});
    txt(MAP_TITLE[map], 70 * u, sh - 170 * u, 84 * u, WHITE);
    slash(70 * u, sh - 84 * u, 120 * u, 6 * u, HUD_ORANGE);
    txt("LOADING", 70 * u, sh - 66 * u, 24 * u, HUD_DIM);
    EndDrawing();
}

// The map menu. Returns the map picked, or -1 when it is left without picking (only if `cancel`).
static int fe_pick_map(int sel, int cancel) {
    float shown = (float)sel, age = 0;
    int frames = 0, ducksWas = ducksOn;
    if (getenv("BEAMLITE_FE_DUCKS")) ducksOn = 1;
    if (getenv("BEAMLITE_FE_SEL")) sel = atoi(getenv("BEAMLITE_FE_SEL")) % MAP_COUNT;
    while (!WindowShouldClose()) {
        float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight(), u = fminf(sh / 900.0f, sw / 1440.0f), dt = getenv("BEAMLITE_FE_SHOT") ? 1.0f / 60.0f : fminf(GetFrameTime(), 0.05f);
        age += dt;
        float gap = 24 * u, cw = fminf(410 * u, (sw - 120 * u - (MAP_COUNT - 1) * gap) / MAP_COUNT), ih = cw * 9.0f / 16.0f, ch = ih + 235 * u;
        float x0 = sw * 0.5f - (MAP_COUNT * cw + (MAP_COUNT - 1) * gap) * 0.5f, y0 = sh * 0.5f - ch * 0.5f + 56 * u, ts = fminf(42 * u, cw * 0.1f);
        Vector2 m = GetMousePosition();
        int hover = -1, go = 0;
        for (int i = 0; i < MAP_COUNT; i++)
            if (CheckCollisionPointRec(m, (Rectangle){x0 + i * (cw + gap), y0 - 14 * u, cw, ch + 14 * u})) hover = i;
        Vector2 md = GetMouseDelta();
        if (hover >= 0 && (md.x != 0 || md.y != 0)) sel = hover;
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) sel = (sel + 1) % MAP_COUNT;
        if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) sel = (sel + MAP_COUNT - 1) % MAP_COUNT;
        for (int i = 0; i < MAP_COUNT; i++) if (IsKeyPressed(KEY_ONE + i)) { sel = i; go = 1; }
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_SPACE)) go = 1;
        if (hover >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { sel = hover; go = 1; }
        // The duck hunt: off unless ticked. It takes effect when a map is picked.
        const char *dlabel = "Find the ducks!", *dhint = "40 rubber ducks are hidden around the world, ten in each place. Drive up to one and press Y.";
        float bs = 26 * u, dls = 26 * u, dhs = 17 * u, dw = bs + 14 * u + txtw(dlabel, dls) + 22 * u + txtw(dhint, dhs);
        Rectangle drow = {sw * 0.5f - dw * 0.5f - 12 * u, y0 + ch + 22 * u, dw + 24 * u, bs + 20 * u};
        int dhover = CheckCollisionPointRec(m, drow);
        if (IsKeyPressed(KEY_F) || (dhover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))) ducksOn = !ducksOn;
        if (cancel && (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_M)) && age > 0.2f) { ducksOn = ducksWas; return -1; }
        shown += (sel - shown) * fminf(1.0f, dt * 10.0f);

        BeginDrawing();
        ClearBackground((Color){8, 10, 14, 255});
        for (int i = 0; i < MAP_COUNT; i++) {            // backdrop: the picked map's picture, dimmed
            float a = 1 - fabsf(shown - i);
            if (a > 0.01f) fe_cover(feMap[i], (Rectangle){0, 0, sw, sh}, 1.25f, fe_a((Color){255, 255, 255, 70}, a));
        }
        DrawRectangleGradientV(0, 0, (int)sw, (int)sh, (Color){8, 10, 14, 120}, (Color){8, 10, 14, 235});
        float in = fe_sat(age / 0.35f);
        fe_logo(sw * 0.5f, y0 - 190 * u, 44 * u, in);
        const char *head = "ONE WORLD: WHERE TO START?";
        txt(head, sw * 0.5f - txtw(head, 58 * u) * 0.5f, y0 - 112 * u, 58 * u, fe_a(WHITE, in));
        for (int i = 0; i < MAP_COUNT; i++) {
            float f = fe_sat(1 - fabsf(shown - i)), lift = 14 * u * f, rise = (1 - fe_sat((age - 0.06f * i) / 0.3f)) * 30 * u;
            float x = x0 + i * (cw + gap), y = y0 - lift + rise, a = fe_sat((age - 0.06f * i) / 0.3f);
            DrawRectangle((int)(x + 6 * u), (int)(y + 10 * u), (int)cw, (int)ch, fe_a((Color){0, 0, 0, 120}, a));
            DrawRectangle((int)x, (int)y, (int)cw, (int)ch, fe_a((Color){16, 19, 26, 240}, a));
            unsigned char dim = (unsigned char)(150 + 105 * f);
            fe_cover(feMap[i], (Rectangle){x, y, cw, ih}, 1.0f + 0.05f * f, fe_a((Color){dim, dim, dim, 255}, a));
            DrawRectangleGradientV((int)x, (int)(y + ih * 0.6f), (int)cw, (int)(ih * 0.4f) + 1, (Color){16, 19, 26, 0}, fe_a((Color){16, 19, 26, 255}, a));
            txt(TextFormat("%d", i + 1), x + 18 * u, y + 12 * u, 30 * u, fe_a(f > 0.5f ? HUD_ORANGE : (Color){255, 255, 255, 190}, a));
            float ty = y + ih + 4 * u;
            txt(MAP_TITLE[i], x + 22 * u, ty, ts, fe_a(WHITE, a));
            slash(x + 22 * u, ty + ts + 4 * u, 60 * u + 60 * u * f, 4 * u, fe_a(HUD_ORANGE, a * (0.35f + 0.65f * f)));
            fe_wrap(MAP_BLURB[i], x + 22 * u, ty + ts + 22 * u, cw - 44 * u, fminf(19.5f * u, cw * 0.048f), fe_a((Color){206, 211, 220, 255}, a));
            Color tc = fe_a(f > 0.5f ? HUD_ORANGE : HUD_DIM, a);
            for (int k = 0, tx = (int)(x + 22 * u); k < 3; k++) {
                if (k) { DrawCircle(tx + (int)(8 * u), (int)(y + ch - 26 * u), 2.2f * u, tc); tx += (int)(17 * u); }
                txt(MAP_TAGS[i][k], (float)tx, y + ch - 34 * u, fminf(15.5f * u, cw * 0.037f), tc);
                tx += (int)txtw(MAP_TAGS[i][k], fminf(15.5f * u, cw * 0.037f));
            }
            Color line = f > 0.5f ? HUD_ORANGE : (Color){255, 255, 255, 36};
            DrawRectangleLinesEx((Rectangle){x, y, cw, ch}, f > 0.5f ? 3 * u : 1, fe_a(line, a));
        }
        {
            float bx = drow.x + 12 * u, by = drow.y + 10 * u;
            if (dhover) DrawRectangleRec(drow, fe_a((Color){255, 255, 255, 14}, in));
            DrawRectangle((int)bx, (int)by, (int)bs, (int)bs, fe_a((Color){16, 19, 26, 240}, in));
            DrawRectangleLinesEx((Rectangle){bx, by, bs, bs}, 2 * u, fe_a(ducksOn || dhover ? HUD_ORANGE : (Color){255, 255, 255, 120}, in));
            if (ducksOn) {
                DrawLineEx((Vector2){bx + bs * 0.20f, by + bs * 0.52f}, (Vector2){bx + bs * 0.42f, by + bs * 0.74f}, 3.5f * u, fe_a(HUD_ORANGE, in));
                DrawLineEx((Vector2){bx + bs * 0.42f, by + bs * 0.74f}, (Vector2){bx + bs * 0.82f, by + bs * 0.24f}, 3.5f * u, fe_a(HUD_ORANGE, in));
            }
            float tx = bx + bs + 14 * u;
            txt(dlabel, tx, by, dls, fe_a(ducksOn ? HUD_ORANGE : WHITE, in));
            txt(dhint, tx + txtw(dlabel, dls) + 22 * u, by + 6 * u, dhs, fe_a(HUD_DIM, in));
        }
        const char *keys = cancel ? "LEFT / RIGHT  choose      ENTER  drive      F  ducks      ESC  back to the game" : "LEFT / RIGHT  choose      ENTER  drive      F  ducks      or click a place      (M teleports in the game)";
        txt(keys, 70 * u, sh - 52 * u, 20 * u, fe_a(HUD_DIM, in));
        fe_copyright(sw - 70 * u, sh - 52 * u, 20 * u, 2, fe_a(HUD_DIM, in));
        EndDrawing();
        if (getenv("BEAMLITE_FE_SHOT") && ++frames == 60) { fe_shot("menu"); return sel; }
        if (go) return sel;
    }
    return cancel ? -1 : sel;
}

static float wrap_pi(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }

int main(void) {
    set_env(getenv("BEAMLITE_PROF") ? 0 : 1);       // a sunny day (scripted runs start at dusk and wet, as they always have)
    if (getenv("BEAMLITE_PROF")) weather = 1;
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE | ((getenv("BEAMLITE_PROF") && !getenv("BEAMLITE_PROF_VSYNC")) ? 0 : FLAG_VSYNC_HINT));
    InitWindow(1440, 900, "BeamLite — soft-body driving");
    if (getenv("BEAMLITE_PROF") || getenv("BEAMLITE_FE_SHOT")) SetRandomSeed(1);
    SetExitKey(KEY_NULL);
    SetTargetFPS(120);

    const char *profEnv = getenv("BEAMLITE_PROF");
    hud_load_font();
    if (!profEnv) { fe_init(); BeginDrawing(); fe_draw_splash(0); EndDrawing(); }
    post_init();
    init_spray();

    static World world;
    int nextSlot = 3;
    if (profEnv) load_world(&world, &nextSlot);                 // profiling and scripted runs go straight in
    else {                                                       // the logo, then the player picks where to start
        fe_splash();
        int m = fe_pick_map(MAP_DEFAULT, 0);
        if (getenv("BEAMLITE_FE_SHOT")) { CloseWindow(); return 0; }
        if (!WindowShouldClose()) fe_loading(m);
        startDest = MAP_START[m];
        load_world(&world, &nextSlot);
    }

    Camera3D cam = {0};
    cam.up = (Vector3){0, 1, 0};
    cam.fovy = 62;
    cam.projection = CAMERA_PERSPECTIVE;
    float camHeading = 0, camYawOff = 0, camPitch = 0.28f, camDist = 10.5f, idleOrbit = 0;
    int camMode = 0, beamView = 0, paused = 0, slowmo = 0, help = 1, fancy = 1;
    Vector3 camPos = {-10, 4, 0};

    const float H = 1.0f / SIM_HZ;
    float acc = 0;

    double profEnd = profEnv ? atof(profEnv) : 0, profT0 = GetTime(), pt = 0;
    #define PMARK(i) do { if (profEnv) { double n_ = GetTime(); if (pt) prof_acc[prof_sel][i] += n_ - pt; pt = n_; } } while (0)
    if (profEnv && getenv("BEAMLITE_MAP")) {            // BEAMLITE_MAP=<n>, BEAMLITE_WEATHER=<n>: the map and weather for screenshots
        if (getenv("BEAMLITE_PROF_DAY")) set_env(1);
        if (getenv("BEAMLITE_WEATHER")) weather = atoi(getenv("BEAMLITE_WEATHER"));
        teleport(&world, MAP_START[atoi(getenv("BEAMLITE_MAP")) % MAP_COUNT], &nextSlot);
        help = 0;
    }
    int profDrive = profEnv && getenv("BEAMLITE_DRIVE");    // BEAMLITE_DRIVE=<vehicle>,<x>,<z>,<heading deg>,<km/h>: the player cruises straight from there
    if (profDrive) {
        int dv = 0; float dx = 0, dz = 0, dh = 0, kmh = 40;
        sscanf(getenv("BEAMLITE_DRIVE"), "%d,%f,%f,%f,%f", &dv, &dx, &dz, &dh, &kmh);
        float hr = dh * PI / 180.0f;
        playerType = dv % VEH_COUNT;
        car_build_vehicle(&world.cars[0], playerType, v3(dx, lth(dx, dz) + vehicle_def(playerType)->spawnH, dz), -hr, player_paint());
        for (int i = 0; i < world.cars[0].nn; i++) world.cars[0].n[i].v = v3(cosf(hr) * kmh / 3.6f, 0, sinf(hr) * kmh / 3.6f);
    }
    int profFly = profEnv && getenv("BEAMLITE_PROF_FLY");
    if (profFly) { if (world.flyable >= 0) { flying = 1; world.air[world.flyable].pilot = 1; world.air[world.flyable].flaps = 0.5f; } }
    int profHeli = profEnv && getenv("BEAMLITE_PROF_HELI");     // scripted helicopter flight: spool up, lift off, fly east
    if (profHeli) { help = 0; if (world.heli >= 0) { flying = 2; world.air[world.heli].pilot = 1; } }
    if (profEnv && !getenv("BEAMLITE_PROF_VSYNC")) SetTargetFPS(0);
    if (profEnv && getenv("BEAMLITE_PROF_DAY")) set_env(1);
    if (profEnv && getenv("BEAMLITE_FOOT")) {             // scripted runs: start out of the car, beside it
        Car *c0 = &world.cars[0];
        onFoot = 1; me_place(&world, vadd(c0->pos, vscale(c0->right, -(c0->def->beltHalf + 0.8f))), atan2f(c0->fwd.z, c0->fwd.x));
        float fx, fz;                                    // BEAMLITE_FOOT_AT=<x>,<z>: somewhere else
        if (getenv("BEAMLITE_FOOT_AT") && sscanf(getenv("BEAMLITE_FOOT_AT"), "%f,%f", &fx, &fz) == 2) me_place(&world, v3(fx, 0, fz), 0);
    }
    if (profEnv && getenv("BEAMLITE_TELEMENU")) { teleOpen = 1; teleSel = startDest; }   // scripted runs: show the teleport menu
    if (!profEnv || getenv("BEAMLITE_PROF_SOUND")) audio_init();        // profiling runs are silent unless asked
    if (getenv("BEAMLITE_PROF_SOUND") && !strcmp(getenv("BEAMLITE_PROF_SOUND"), "mute")) soundOff = 1;   // everything runs, nothing is heard
    // BEAMLITE_PROF_CRASH=<map>,<building kind>,<vehicle>,<km/h>: the player is launched at a building's side wall.
    int profCrash = profEnv && getenv("BEAMLITE_PROF_CRASH");
    if (profCrash) {
        int cm = 0, ck = 0, cv = 0; float kmh = 120;
        sscanf(getenv("BEAMLITE_PROF_CRASH"), "%d,%d,%d,%f", &cm, &ck, &cv, &kmh);
        int creg = region_of_map(cm);
        help = 0;
        for (int b = 0, done = 0; b < world.nbld && !done; b++) {
            const Building *B = &world.bld[b];
            if (B->kind != ck || B->mx.z - B->mn.z < 4 || region_at(B->mn.x, B->mn.z) != creg) continue;
            for (int sd = 0; sd < 2 && !done; sd++) {
                float nx = sd ? -1.0f : 1.0f, x = sd ? B->mn.x - 30.0f : B->mx.x + 30.0f, z = 0.5f * (B->mn.z + B->mx.z);
                int clear = 1;
                for (float d = 1.0f; d < 30.0f && clear; d += 1.5f) clear = !world_point_solid(&world, v3(x - nx * (30.0f - d) * 0 - nx * d, lth(x - nx * d, z) + 1.0f, z));
                if (!clear) continue;
                car_build_vehicle(&world.cars[0], cv, v3(x, lth(x, z) + vehicle_def(cv)->spawnH, z), nx > 0 ? PI : 0.0f, PALETTE[0]);
                for (int i = 0; i < world.cars[0].nn; i++) world.cars[0].n[i].v = v3(-nx * kmh / 3.6f, 0, 0);
                printf("crash run: from x %.1f z %.1f towards %s, wall at x %.1f\n", x, z, nx > 0 ? "-x" : "+x", sd ? B->mn.x : B->mx.x);
                done = 1;
            }
        }
    }
    if (profEnv) printf("display %d Hz, window %dx%d (render %dx%d), vsync %s\n", GetMonitorRefreshRate(GetCurrentMonitor()), GetScreenWidth(), GetScreenHeight(), GetRenderWidth(), GetRenderHeight(), getenv("BEAMLITE_PROF_VSYNC") ? "on" : "off");   // uncapped; vsync is off via config in profile runs

    while (!WindowShouldClose()) {
        if (profEnv) {                            // BEAMLITE_PROF_FRAMES=<n>: stop after that many frames instead
            pt = GetTime();
            const char *nf = getenv("BEAMLITE_PROF_FRAMES");
            if (nf ? prof_frames[0] + prof_frames[1] >= atoi(nf) : pt - profT0 > profEnd) break;
            prof_frames[prof_sel]++;
        }
        float dt = fminf(GetFrameTime(), 1.0f / 20.0f);
        if (profEnv) dt = 1.0f / 120.0f;      // the target: a 120 Hz frame is 10 physics substeps
        Car *pc = &world.cars[0];
        Airframe *air = world.flyable >= 0 ? &world.air[world.flyable] : NULL, *hel = world.heli >= 0 ? &world.air[world.heli] : NULL;
        if ((flying == 1 && !air) || (flying == 2 && !hel)) flying = 0;

        // ---- input
        if (IsKeyPressed(KEY_TAB) && (air || hel) && !pickerOpen) {      // car -> airliner on the runway -> helicopter on the pad -> car
            if (flying == 1) { air->pilot = 0; air->thr = 0; air->pitch = air->roll = air->yaw = 0; air->brake = 1; }
            if (flying == 2) hel->pilot = 0;          // it slows to a hover and lets itself down
            do flying = (flying + 1) % 3; while ((flying == 1 && !air) || (flying == 2 && !hel));
            onFoot = 0;
            if (flying == 1) air->pilot = 1;
            if (flying == 2) hel->pilot = 1;
            camYawOff = 0;
        }
        Airframe *ap = flying == 2 ? hel : air;
        if (IsKeyPressed(KEY_R)) {
            if (flying == 1) { world_respawn_plane(&world); ap->thr = 0; }
            else if (flying == 2) world_respawn_heli(&world);
            else spawn_player(&world);
        }
        if (IsKeyPressed(KEY_Q) && !flying && !onFoot) {       // recover: upright where you are, keep heading, fresh car
            float hdg = atan2f(pc->fwd.z, pc->fwd.x);
            V3 p = pc->pos;
            skids_forget(0);
            sndHush = 0.3f;
            car_build_vehicle(pc, playerType, v3(p.x, lth(p.x, p.z) + vehicle_def(playerType)->spawnH + 0.2f, p.z), -hdg, player_paint());
        }
        if (IsKeyPressed(KEY_N) && !flying) {       // drop a parked truck ahead, side-on (unless that's inside a building)
            float hdg = atan2f(pc->fwd.z, pc->fwd.x);
            V3 p = vadd(pc->pos, vscale(vnorm(v3(pc->fwd.x, 0, pc->fwd.z)), 20.0f));
            p.y = lth(p.x, p.z);
            if (!world_point_solid(&world, vadd(p, v3(0, 1.0f, 0)))) {
                int slot = world.ncars < MAX_CARS ? world.ncars++ : nextSlot;
                if (slot == nextSlot) nextSlot = nextSlot + 1 >= MAX_CARS ? 1 : nextSlot + 1;
                int ty = slot % VEH_COUNT;
                traffic_forget_slot(slot);
                skids_forget(slot);
                car_build_vehicle(&world.cars[slot], ty, v3(p.x, p.y + vehicle_def(ty)->spawnH + 0.1f, p.z), -hdg + PI / 2, PALETTE[slot % 8]);
                world.cars[slot].ctl = (Controls){0, 0.6f, 0, 1};
            }
        }
        if (IsKeyPressed(KEY_X)) { traffic_clear(&world); law_reset(&world); trafficOn = 0; world.ncars = 1; nextSlot = 1; }
        if (IsKeyPressed(KEY_J)) {
            trafficOn = !trafficOn;
            if (trafficOn) traffic_init(&world, TRAFFIC_CARS, pc->pos); else traffic_clear(&world);
            law_reset(&world);
            nextSlot = world.ncars;
        }
        if (teleOpen) {                                 // the teleport menu is up: it takes the keys
            int go = -1;
            if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) teleSel = (teleSel + 1) % NDESTS;
            if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) teleSel = (teleSel + NDESTS - 1) % NDESTS;
            if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) teleSel = teleSel < 6 ? fminf(teleSel + 6, NDESTS - 1) : teleSel;
            if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) teleSel = teleSel >= 6 ? teleSel - 6 : teleSel;
            for (int d = 0; d < NDESTS && d < 10; d++) if (IsKeyPressed(d == 9 ? KEY_ZERO : KEY_ONE + d)) go = d;
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) go = teleSel;
            if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_M)) teleOpen = 0;
            else if (go >= 0) {
                if (flying == 1) { air->pilot = 0; air->thr = 0; air->brake = 1; }
                if (flying == 2) hel->pilot = 0;
                flying = 0; teleOpen = 0;
                teleport(&world, go, &nextSlot);
            }
        } else if (IsKeyPressed(KEY_M) && !pickerOpen) { teleOpen = 1; teleSel = startDest; }
        if (IsKeyPressed(KEY_U)) {                      // rebuild every knocked-down building
            int n = world_reset_buildings(&world);
            if (n > 0) { destruction_reset(); build_city_meshes(&world); audio_play_ui(SND_CHIME, 0.8f); }
            hud_toast(n ? TextFormat("%d BUILDING%s REBUILT", n, n == 1 ? "" : "S") : "NOTHING TO REBUILD");
        }
        if (IsKeyPressed(KEY_Z)) { soundOff = !soundOff; hud_toast(soundOff ? "SOUND OFF" : "SOUND ON"); }
        if (profEnv && getenv("BEAMLITE_SIREN")) pc->siren = pc->type == VEH_POLICE && !pc->exploded;   // scripted runs: siren on
        if (IsKeyPressed(KEY_I) && !flying && !onFoot) {       // lights and siren, if this is the police car
            if (pc->type == VEH_POLICE && !pc->exploded) { pc->siren = !pc->siren; hud_toast(pc->siren ? "SIREN ON" : "SIREN OFF"); }
            else hud_toast("NO SIREN ON THIS VEHICLE");
        }
        if (IsKeyPressed(KEY_B)) beamView = !beamView;
        if (IsKeyPressed(KEY_C)) camMode = !camMode;
        if (IsKeyPressed(KEY_P)) paused = !paused;
        if (IsKeyPressed(KEY_T)) slowmo = !slowmo;
        if (IsKeyPressed(KEY_H) || IsKeyPressed(KEY_F1)) help = !help;
        if (IsKeyPressed(KEY_F2)) fancy = !fancy;           // sun shadows + ambient occlusion
        if (IsKeyPressed(KEY_K)) { skidCount = 0; skidHead = 0; }
        if (IsKeyPressed(KEY_G) && !flying && !onFoot) car_pop_tailgate(pc);
        {   // F: get out of whatever you are in, or into whatever you are standing beside.
            int near = -1, nearKind = 0; float nd = 1e9f;      // kind: 0 car, 1 airliner, 2 helicopter
            footPrompt[0] = 0;
            if (onFoot && !flying) {
                for (int i = 0; i < world.ncars; i++) {
                    const Car *c = &world.cars[i];
                    if (!c->active || c->exploded) continue;
                    float dx = fmaxf(fmaxf(c->bmin.x - me.p.x, me.p.x - c->bmax.x), 0), dz = fmaxf(fmaxf(c->bmin.z - me.p.z, me.p.z - c->bmax.z), 0), d = sqrtf(dx * dx + dz * dz);
                    if (d < 1.4f && d < nd) { nd = d; near = i; nearKind = 0; }
                }
                const Airframe *cand[2] = {air, hel};
                for (int k = 0; k < 2; k++) {
                    const Airframe *A = cand[k];
                    if (!A || A->c.exploded) continue;
                    float dx = fmaxf(fmaxf(A->c.bmin.x - me.p.x, me.p.x - A->c.bmax.x), 0), dz = fmaxf(fmaxf(A->c.bmin.z - me.p.z, me.p.z - A->c.bmax.z), 0), d = sqrtf(dx * dx + dz * dz);
                    if (d < (k ? 2.0f : 3.0f) && d < nd) { nd = d; near = k; nearKind = k + 1; }
                }
                if (near >= 0) snprintf(footPrompt, sizeof footPrompt, "[F]  GET IN %s", nearKind == 1 ? "THE AIRLINER" : nearKind == 2 ? "THE HELICOPTER" : near == 0 ? "YOUR CAR" : vehicle_def(world.cars[near].type)->name);
            }
            int fKey = IsKeyPressed(KEY_F);
            if (profEnv && getenv("BEAMLITE_FKEY")) {           // BEAMLITE_FKEY=<frame>,<frame>,...: scripted presses of F
                char buf[128]; snprintf(buf, sizeof buf, "%s", getenv("BEAMLITE_FKEY"));
                int fr = prof_frames[0] + prof_frames[1];
                for (char *t = strtok(buf, ","); t; t = strtok(NULL, ",")) if (atoi(t) == fr) fKey = 1;
                if (fKey) printf("frame %d: F (on foot %d, flying %d)\n", fr, onFoot, flying);
            }
            if (fKey && !teleOpen && !pickerOpen) {
                if (flying) {                                   // out of an aircraft: only once it is down and stopped
                    if (ap->onGround && ap->airspeed < 3.0f && ap->agl < 1.0f) {
                        V3 l = vscale(ap->right, -1.0f);
                        V3 at = flying == 2 ? vadd(ap->pos, vscale(l, 2.8f)) : vadd(vsub(ap->c.n[ap->noseNode].p, vscale(ap->fwd, 6.0f)), vscale(l, 4.5f));
                        ap->pilot = 0; ap->thr = 0;
                        if (flying == 1) { ap->brake = 1; ap->pitch = ap->roll = ap->yaw = 0; }
                        flying = 0; onFoot = 1; camMode = 0;
                        me_place(&world, at, atan2f(l.z, l.x));
                    } else hud_toast(flying == 2 ? "LAND FIRST" : "STOP ON THE GROUND FIRST");
                } else if (!onFoot) {                           // out of the car, on the driver's side if there is room
                    if (fabsf(vdot(pc->vel, pc->fwd)) > 4.0f) hud_toast("SLOW DOWN TO GET OUT");
                    else {
                        float side = pc->def->beltHalf + 0.75f;
                        V3 seat = car_local_to_world(pc, v3(pc->def->seat.x, pc->def->seat.y, 0));
                        V3 at = vadd(seat, vscale(pc->right, -side));
                        if (me_blocked(&world, at.x, at.z, lth(at.x, at.z))) at = vadd(seat, vscale(pc->right, side));
                        at.y = lth(at.x, at.z);
                        onFoot = 1; camMode = 0;
                        me_place(&world, at, atan2f(pc->fwd.z, pc->fwd.x));
                        pc->siren = 0;
                    }
                } else if (near >= 0) {                         // in: a car (it becomes yours), or one of the aircraft
                    if (nearKind == 0) {
                        if (near != 0) {
                            static Car tmp;
                            tmp = world.cars[0]; world.cars[0] = world.cars[near]; world.cars[near] = tmp;
                            traffic_forget_slot(near);
                            skids_forget(near);
                            world.cars[near].ctl = (Controls){0, 0.6f, 0, 1};
                            world.cars[near].siren = 0;
                        }
                        skids_forget(0);
                        sndHush = 0.3f;
                        playerType = world.cars[0].type;
                        onFoot = 0;
                    } else {
                        flying = nearKind;
                        Airframe *A = nearKind == 1 ? air : hel;
                        A->pilot = 1;
                        if (nearKind == 1) A->brake = 1;
                        onFoot = 0; camYawOff = 0;
                    }
                } else hud_toast("NOTHING TO GET INTO HERE");
            }
        }
        if (IsKeyPressed(KEY_O)) {
            int was = weather == 3;
            weather = (weather + 1) % WEATHER_COUNT;
            dropsInit = 0;                               // reseed precipitation for the new weather
            if ((weather == 3) != was) { snowCover = weather == 3 ? 1.0f : 0.0f; build_world_meshes(&world); }
        }
        if (IsKeyPressed(KEY_V) && !flying && !teleOpen && !onFoot) { pickerOpen = !pickerOpen; pickerSel = playerType; }
        else if (pickerOpen) {
            if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) pickerSel = (pickerSel + VEH_COUNT - 1) % VEH_COUNT;
            if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) pickerSel = (pickerSel + 1) % VEH_COUNT;
            if (IsKeyPressed(KEY_ESCAPE)) pickerOpen = 0;
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {      // swap in place, keeping the heading
                playerType = pickerSel; pickerOpen = 0;
                float hdg = atan2f(pc->fwd.z, pc->fwd.x);
                V3 p = pc->pos;
                skids_forget(0);
                sndHush = 0.3f;
            car_build_vehicle(pc, playerType, v3(p.x, lth(p.x, p.z) + vehicle_def(playerType)->spawnH + 0.2f, p.z), -hdg, player_paint());
            }
        }
        if (IsKeyPressed(KEY_L)) { set_env((envIdx + 1) % (int)(sizeof ENVS / sizeof ENVS[0])); build_world_meshes(&world); }

        int up = IsKeyDown(KEY_W) || IsKeyDown(KEY_UP);
        int down = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);
        int left = IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT);
        int right = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT);
        float vF = vdot(pc->vel, pc->fwd);
        Controls ctl = {0, 0, (float)(left - right), IsKeyDown(KEY_SPACE)};
        if (profEnv && !profCrash) { ctl.throttle = 0.5f; ctl.steer = 0.3f * sinf((prof_frames[0] + prof_frames[1]) / 120.0f); }
        if (profDrive) { ctl.throttle = getenv("BEAMLITE_GAS") ? (float)atof(getenv("BEAMLITE_GAS")) : 0.3f; ctl.steer = 0; }
        if (up) { if (vF < -1.0f) ctl.brake = 1; else ctl.throttle = 1; }
        if (down) { if (vF > 1.0f) ctl.brake = 1; else ctl.throttle = -1; }
        if (pickerOpen || teleOpen) ctl = (Controls){0, 0, 0, 1};
        if (flying == 2) {
            // Cyclic, pedals and collective go to the helicopter.
            ctl = (Controls){0, 0, 0, 1};
            ap->pitch = (float)(down - up);
            ap->roll = (float)(right - left);
            ap->yaw = (float)(IsKeyDown(KEY_E) - IsKeyDown(KEY_Q));
            ap->thr = fminf(fmaxf(ap->thr + 0.35f * dt * (float)((IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) - (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL))), 0.0f), 1.0f);
            if (profHeli) {
                float tt = (prof_frames[0] + prof_frames[1]) / 120.0f;
                ap->thr = tt < 7.0f ? 0.0f : ap->agl < 12.0f ? 0.68f : fminf(fmaxf(ap->thr - ap->vel.y * 0.02f, 0), 1);
                ap->pitch = ap->agl > 10.0f ? -0.7f : 0.0f;
                ap->yaw = tt > 7.0f && tt < 9.0f ? 0.4f : 0.0f;
                prof_sel = ap->agl > 2.0f;
            }
            if (ap->c.exploded) world_respawn_heli(&world);
        } else if (flying) {
            // Stick, rudder, throttle lever, flaps and brakes go to the airframe; the car waits with its handbrake on.
            ctl = (Controls){0, 0, 0, 1};
            ap->pitch = (float)(down - up);
            ap->roll = (float)(right - left);
            ap->yaw = (float)(IsKeyDown(KEY_E) - IsKeyDown(KEY_Q));
            ap->thr = fminf(fmaxf(ap->thr + 0.5f * dt * (float)((IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) - (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL))), 0.0f), 1.0f);
            if (IsKeyPressed(KEY_G)) ap->flaps = ap->flaps < 0.25f ? 0.5f : ap->flaps < 0.75f ? 1.0f : 0.0f;
            ap->brake = IsKeyDown(KEY_SPACE) ? 1.0f : 0.0f;
            if (profFly) { ap->thr = 1; ap->pitch = ap->airspeed > 72.0f ? -0.35f : 0; ap->brake = 0; }
            if (profFly) prof_sel = ap->agl > 2.0f;
            if (ap->c.exploded) { world_respawn_plane(&world); ap->thr = 0; }
        }
        if (onFoot && !flying) {                        // walking: the car waits with its handbrake on
            float turn = (float)(right - left), walk = (float)(up - down);
            if (profEnv && getenv("BEAMLITE_FOOT")) { walk = 1; turn = 0.35f * sinf((prof_frames[0] + prof_frames[1]) / 150.0f); }
            if (pickerOpen || teleOpen) turn = walk = 0;
            me_update(&world, paused ? 0.0f : dt * (slowmo ? 0.2f : 1.0f), turn, walk, IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT), IsKeyPressed(KEY_SPACE));
            ctl = (Controls){0, 0.6f, 0, 1};
        }
        pc->ctl = ctl;
        V3 playerAt = flying ? ap->pos : onFoot ? me.p : pc->pos;

        traffic_update(&world, paused ? 0.0f : dt * (slowmo ? 0.2f : 1.0f), playerAt);
        {   // Driving into another region: say where, and deal the traffic (and any chase) there.
            static int lastReg = -2; static float roadT;
            V3 at = playerAt;
            int reg = region_at(at.x, at.z);
            if (reg >= 0 && reg != lastReg && lastReg != -2 && !teleOpen) hud_toast(region_get(reg)->name);
            if (reg >= 0) lastReg = reg; else if (lastReg == -2) lastReg = -1;
            if (trafficOn && !flying && reg >= 0 && reg != traffic_region()) {
                if (profEnv) printf("into %s at x %.0f: traffic redealt there\n", region_get(reg)->name, at.x);
                traffic_clear(&world);
                traffic_init(&world, TRAFFIC_CARS, at);
                if (lawState == LAW_WANTED) traffic_pursue(&world, 1);
                nextSlot = world.ncars;
            }
            if ((roadT -= dt) <= 0) { roadT = 1.0f; set_road_rects(at); }
        }
        if (!paused) law_frame(&world, dt * (slowmo ? 0.2f : 1.0f), flying);

        PMARK(0);
        // ---- physics (fixed substeps)
        if (!paused) acc += dt * (slowmo ? 0.2f : 1.0f);
        int steps = 0;
        double subT0 = profEnv ? GetTime() : 0;
        while (acc >= H && steps < 80) { world_substep(&world, H); acc -= H; steps++; }
        if (profEnv) { prof_sub += GetTime() - subT0; prof_substeps += steps; }
        if (steps >= 80) acc = 0;
        for (int i = 0; i < world.ncars; i++) {
            Car *c = &world.cars[i];
            car_update_frame(c);
            car_update_damage(c);
            if (c->exploded && c->active) {
                audio_play(SND_EXPLODE, 0.9f, c->pos.x, c->pos.y, c->pos.z);
                if (i == 0 && onFoot) c->active = 0;            // your empty car is gone; you are fine
                else if (i == 0) spawn_player(&world);
                else c->active = 0;
            }
        }
        for (int i = 0; i < world.ncars; i++)
            if (world.cars[i].glassNew) {
                int np = 0; for (unsigned m = world.cars[i].glassNew; m; m &= m - 1) np++;
                audio_play(SND_GLASS, fminf(1.0f, 0.45f + 0.15f * np), world.cars[i].pos.x, world.cars[i].pos.y, world.cars[i].pos.z);
                spawn_glass(&world.cars[i], world.cars[i].glassNew); world.cars[i].glassNew = 0;
            }
        update_destruction(&world, paused ? 0.0f : dt * (slowmo ? 0.2f : 1.0f));
        update_debris(&world, paused ? 0.0f : dt * (slowmo ? 0.2f : 1.0f));
        {                                               // rubber ducks: get up to one in whatever you are driving or flying, press Y
            const Car *you = flying && ap ? &ap->c : &world.cars[0];
            int di = -1;
            if (onFoot && !flying) {
                float bd = 2.0f * 2.0f;
                for (int i = 0; i < world.nduck; i++) {
                    if (world.duck[i].found) continue;
                    V3 q = duck_pos(&world, &world.duck[i], 0), d = vsub(q, me.p);
                    float h = d.x * d.x + d.z * d.z;
                    if (h < bd && fabsf(d.y - 0.3f) < 2.0f) { bd = h; di = i; }
                }
            } else di = duck_near(&world, you);
            if (di >= 0 && !duckInReach) { V3 q = duck_pos(&world, &world.duck[di], 0); audio_play(SND_QUACK, 0.45f, q.x, q.y, q.z); }   // it greets you
            duckInReach = di >= 0;
            if (di >= 0 && IsKeyPressed(KEY_Y) && !pickerOpen) {
                audio_play_ui(SND_QUACK, 0.9f);
                world.duck[di].found = 1;
                duckFound[di] = 1;
                int nf = 0; for (int i = 0; i < world.nduck; i++) nf += world.duck[i].found;
                V3 q = duck_pos(&world, &world.duck[di], (float)game_time());
                for (int k = 0; k < 24; k++) fx_emit(FX_SPARK, vadd(q, v3(0, 0.3f, 0)), vadd(frand3(3.0f), v3(0, 3.0f + 2.0f * frand(), 0)), 0.3f + 0.3f * frand(), 0.25f + 0.3f * frand());
                hud_toast(nf == world.nduck ? TextFormat("ALL %d DUCKS FOUND!", nf) : TextFormat("RUBBER DUCK  %d / %d", nf, world.nduck));
            }
        }
        update_shards(paused ? 0.0f : dt * (slowmo ? 0.2f : 1.0f));
        if (steps) update_skids(&world);
        refresh_tree_patches(&world);
        refresh_poles(&world);
        for (int i = 0; i < world.ncars; i++) world.cars[i].grip = weather_grip();
        snowTracks = weather == 3;
        {
            float sdt = paused ? 0.0f : dt * (slowmo ? 0.2f : 1.0f);
            if (weather >= 2) update_rain(v3(camPos.x, camPos.y, camPos.z), sdt);
            emit_spray(&world, sdt);
            update_spray(sdt);
            emit_crash_fx(&world, sdt);
            const Region *nyR = region_get(REG_NEWYORK);
            if (sdt > 0 && fabsf(camPos.x - nyR->ox) < 600 && camPos.z > -300 && camPos.z < 600)   // steam from the stacks and manholes
                for (int k = 0; k < NY_VENTS; k++) {
                    float n = (NY_VENT[k][2] > 0.5f ? 9.0f : 5.0f) * sdt;
                    for (int q = (int)n + (frand() < n - (int)n); q > 0; q--)
                        fx_emit(FX_STEAM, v3(NY_VENT[k][0] + nyR->ox + (frand() - 0.5f) * 0.3f, NY_VENT[k][2] > 0.5f ? 3.0f : 0.1f, NY_VENT[k][1] + nyR->oz + (frand() - 0.5f) * 0.3f),
                                v3((frand() - 0.5f) * 0.5f, 1.2f + 0.8f * frand(), (frand() - 0.5f) * 0.5f), 3.5f + 2.5f * frand(), 0.5f + 0.4f * frand());
                }
            heli_fx(&world, sdt);
            update_fx(sdt);
        }

        PMARK(1);
        // ---- camera
        Vector2 md = GetMouseDelta();
        int dragging = IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
        if (dragging) { camYawOff -= md.x * 0.006f; camPitch = fminf(fmaxf(camPitch + md.y * 0.004f, 0.02f), 1.4f); idleOrbit = 0; }
        else if ((idleOrbit += dt) > 2.5f) camYawOff *= 1.0f - fminf(dt * 1.5f, 1.0f);
        camDist = fminf(fmaxf(camDist * (1.0f - GetMouseWheelMove() * 0.08f), 3.5f), 40.0f);

        V3 tgt = vadd(pc->pos, v3(0, 0.8f, 0));
        float hdg = atan2f(pc->fwd.z, pc->fwd.x);
        float hRate = fminf(1.0f, dt * (2.0f + fabsf(vF) * 0.08f));
        if (onFoot && !flying) {
            tgt = vadd(me.p, v3(0, 1.25f, 0));
            hdg = me.hdg;
            hRate = fminf(1.0f, dt * 3.0f);
        }
        if (flying) {
            airframe_update_frame(ap);
            tgt = vadd(ap->pos, v3(0, flying == 2 ? 1.2f : 2.5f, 0));
            hdg = atan2f(ap->fwd.z, ap->fwd.x);
            hRate = fminf(1.0f, dt * 3.0f);
        }
        camHeading += wrap_pi(hdg - camHeading) * hRate;
        if (flying && camMode) {                         // nose camera (the helicopter: the pilot's seat, front right)
            V3 eye = flying == 2 ? vadd(ap->pos, vadd(vadd(vscale(ap->fwd, 1.05f), vscale(ap->up, 0.42f)), vscale(ap->right, 0.36f)))
                                 : vadd(ap->c.n[ap->noseNode].p, vadd(vscale(ap->up, 1.3f), vscale(ap->fwd, 0.4f)));
            V3 look = vrot(ap->fwd, ap->up, camYawOff);
            look = vrot(look, vnorm(vcross(look, ap->up)), -(camPitch - 0.28f) * 0.8f);
            cam.position = RV(eye);
            cam.target = RV(vadd(eye, vscale(look, 10.0f)));
            cam.up = RV(ap->up);
            camPos = cam.position;
        } else if (flying) {                             // chase: well back, rigidly behind (no lag at 250 kt)
            float a = camHeading + PI + camYawOff, dist = camDist * (flying == 2 ? 1.5f : 4.6f);
            V3 want = vadd(tgt, v3(cosf(a) * cosf(camPitch) * dist, sinf(camPitch) * dist, sinf(a) * cosf(camPitch) * dist));
            float gh = fmaxf(lth(want.x, want.z), AP_SEA_Y) + 1.0f;
            if (want.y < gh) want.y = gh;
            camPos = RV(want);
            cam.position = camPos;
            cam.target = RV(tgt);
            cam.up = (Vector3){0, 1, 0};
        } else if (onFoot && camMode) {                 // first person: the walker's eyes
            V3 eye = vadd(me.p, v3(0, me.down > 0 ? 0.4f : 1.62f, 0));
            V3 look = vrot(me_fwd(), v3(0, 1, 0), camYawOff);
            look = vrot(look, vnorm(vcross(look, v3(0, 1, 0))), -(camPitch - 0.28f) * 0.8f);
            cam.position = RV(eye); cam.target = RV(vadd(eye, vscale(look, 10.0f))); cam.up = (Vector3){0, 1, 0};
            camPos = cam.position;
        } else if (camMode == 0) {
            float a = camHeading + PI + camYawOff, cd = onFoot ? fmaxf(camDist * 0.42f, 2.6f) : camDist;
            V3 want = vadd(tgt, v3(cosf(a) * cosf(camPitch) * cd, sinf(camPitch) * cd + (onFoot ? 0.3f : 0.8f), sinf(a) * cosf(camPitch) * cd));
            float gh = lth(want.x, want.z) + 0.5f;
            if (want.y < gh) want.y = gh;
            // Don't let buildings get between the camera and the truck.
            V3 dir = vsub(want, tgt);
            float L = vlen(dir), k = fminf(1.0f, dt * 10.0f);
            for (float d = 0.8f; d < L; d += 0.4f)
                if (world_point_solid(&world, vadd(tgt, vscale(dir, d / L)))) {
                    want = vadd(tgt, vscale(dir, fmaxf(d - 0.7f, 1.5f) / L));
                    k = fminf(1.0f, dt * 25.0f);
                    break;
                }
            camPos = (Vector3){camPos.x + (want.x - camPos.x) * k, camPos.y + (want.y - camPos.y) * k, camPos.z + (want.z - camPos.z) * k};
            cam.position = camPos;
            cam.target = RV(tgt);
            cam.up = (Vector3){0, 1, 0};
        } else {                                         // dash cam: the driver's eye point, fixed to the body
            V3 eye = car_local_to_world(pc, pc->def->seat);
            V3 look = vrot(pc->fwd, pc->up, camYawOff);       // mouse drag looks around the cabin
            look = vrot(look, vnorm(vcross(look, pc->up)), -(camPitch - 0.28f) * 0.8f - 0.05f);
            cam.position = RV(eye);
            cam.target = RV(vadd(eye, vscale(look, 10.0f)));
            cam.up = RV(pc->up);
            camPos = cam.position;
        }
        cam.fovy = camMode ? 72.0f : 62.0f;
        if (profEnv && getenv("BEAMLITE_CAM")) {        // BEAMLITE_CAM=x,y,z,tx,ty,tz: a fixed camera for screenshots
            float q[6] = {0};
            sscanf(getenv("BEAMLITE_CAM"), "%f,%f,%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3], &q[4], &q[5]);
            cam.position = (Vector3){q[0], q[1], q[2]}; cam.target = (Vector3){q[3], q[4], q[5]}; cam.up = (Vector3){0, 1, 0};
            camPos = cam.position;
        }

        if (profEnv && getenv("BEAMLITE_CAM_SIDE")) {   // BEAMLITE_CAM_SIDE=<right>,<up>,<ahead>[,<aim height>]: a camera riding alongside the player's vehicle
            float q[4] = {10, 1.6f, 0, 1.1f};           // ... and optionally the height it aims at
            sscanf(getenv("BEAMLITE_CAM_SIDE"), "%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3]);
            V3 f = vnorm(v3(pc->fwd.x, 0, pc->fwd.z)), r = v3(-f.z, 0, f.x);
            V3 e = vadd(vadd(pc->pos, vscale(r, q[0])), vadd(vscale(f, q[2]), v3(0, q[1], 0)));
            cam.position = RV(e); cam.target = RV(vadd(pc->pos, v3(0, q[3], 0))); cam.up = (Vector3){0, 1, 0};
            camPos = cam.position;
        }

        PMARK(2);
        // ---- sun shadow map: the casters, seen from the sun
        post_set_quality(fancy, fancy);
        post_set_city(ENV, (float)game_time());
        post_set_terrain(ENV, (float)game_time());
        if (post_shadow_begin(RV(playerAt), ENV, RV(AMB), RV(SUNC))) {
            depthOnly = 1;
            DrawModel(city, (Vector3){0, 0, 0}, 1.0f, WHITE);
            draw_collapses(&world, (float)game_time());
            draw_trees(&world, cam.position);
            V3 eyeS = v3(cam.position.x, cam.position.y, cam.position.z);
            V3 focus = playerAt;                         // (the walker stays out of the sun's shadow map: at 6 cm a texel,
                                                         //  its 8-20 cm limbs would shadow themselves in stripes)
            for (int i = 0; i < world.nplanes; i++) if (airframe_near(&world.air[i], focus, 110.0f)) draw_airframe(&world.air[i], 0, eyeS);
            for (int i = 0; i < world.ncars; i++) if (world.cars[i].active && vlen(vsub(world.cars[i].pos, focus)) < 140.0f) draw_car(&world.cars[i], 0, eyeS, 0);
            depthOnly = 0;
            post_shadow_end();
        }

        PMARK(3);
        // ---- draw the world into the HDR buffer
        post_begin_scene();
        BeginMode3D(cam);
        post_capture_camera(cam);
        draw_chunks(cam);
        if (hasFar) DrawModel(farTerrain, (Vector3){0, 0, 0}, 1.0f, WHITE);
        if (hasScenery) {                                // far roads lie on the coarse ground: bias them clear of it
            rlDrawRenderBatchActive();
            glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-4.0f, -4.0f);
            DrawModel(scRoads, (Vector3){0, 0, 0}, 1.0f, WHITE);
            rlDrawRenderBatchActive();
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
        if (hasMarkings) DrawModel(markings, (Vector3){0, 0, 0}, 1.0f, WHITE);
        rlDisableBackfaceCulling();
        post_begin_objects();
        if (hasSea) {                                    // the sea
            post_water_begin(ENV, RV(AMB), RV(SUNC), (float)game_time());
            DrawModel(seaModel, (Vector3){0, 0, 0}, 1.0f, WHITE);
            post_water_end();
        }
        DrawModel(city, (Vector3){0, 0, 0}, 1.0f, WHITE);
        draw_collapses(&world, (float)game_time());
        draw_breaches(&world);
        draw_debris(cam.position);
        if (hasScreens) { post_set_billboards((float)game_time(), 1.4f + 1.6f * ENV->lights); DrawModel(screens, (Vector3){0, 0, 0}, 1.0f, WHITE); }
        draw_trees(&world, cam.position);
        if (hasScenery) { DrawModel(scTown, (Vector3){0, 0, 0}, 1.0f, WHITE); for (int i = 0; i < nScTrees; i++) DrawModel(scTrees[i], (Vector3){0, 0, 0}, 1.0f, WHITE); }
        post_end_objects();
        rlDrawRenderBatchActive();
        rlDisableDepthMask();                      // see-through decals: no depth writes, so overlaps just add up
        draw_skids();
        draw_tree_shadows(cam.position);
        if (onFoot && !flying) draw_walker_shadow();
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
        post_begin_objects();
        if (!beamView) { post_paint_begin(ENV, RV(AMB), RV(SUNC), (float)game_time()); pbrOn = 1; }
        rlTexCoord2f(0, 0);
        for (int i = 0; i < world.nplanes; i++) if (airframe_in_view(&world.air[i], cam)) draw_airframe(&world.air[i], beamView, v3(cam.position.x, cam.position.y, cam.position.z));
        for (int i = 0; i < world.ncars; i++) if (world.cars[i].active && (i == 0 || car_in_view(&world.cars[i], cam, 900.0f))) draw_car(&world.cars[i], beamView, v3(cam.position.x, cam.position.y, cam.position.z), camMode && i == 0);
        draw_ducks(&world, v3(cam.position.x, cam.position.y, cam.position.z), (float)game_time());
        if (onFoot && !flying && !(camMode && me.down <= 0)) draw_walker();
        if (pbrOn) { pbrOn = 0; post_paint_end(); }
        rlNormal3f(0, 0, 1);
        post_end_objects();
        draw_shards();
        rlDrawRenderBatchActive();
        rlDisableDepthMask();
        draw_spray(cam);
        draw_fx(cam, 0);
        BeginBlendMode(BLEND_ADDITIVE);
        draw_fx(cam, 1); draw_fx(cam, 1);                 // twice over: bright enough to bloom
        EndBlendMode();
        if (weather == 2) draw_rain(v3(cam.position.x, cam.position.y, cam.position.z));
        if (weather == 3) draw_snow(cam);
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
        // Things that glow, then additive light pools (no depth writes so they don't occlude).
        int lightsOn = ENV->lights > 0.01f;
        if (lightsOn) { post_set_emissive(0.6f + 2.2f * ENV->lights); DrawModel(cityGlow, (Vector3){0, 0, 0}, 1.0f, WHITE); }
        if (!beamView) draw_all_car_lights(&world, lightsOn);
        if (camMode && !beamView) { post_emissive_begin(0.6f + 1.4f * ENV->lights); draw_gauges(pc); post_emissive_end(); }
        post_emissive_begin(3.5f); draw_signal_lamps(1); post_emissive_end();
        if (world.flyable >= 0 && !beamView) draw_airliner_lights(&world.air[world.flyable], (float)game_time(), lightsOn || flying == 1);
        if (world.heli >= 0 && !beamView) draw_heli_lights(&world.air[world.heli], (float)game_time(), lightsOn || flying == 2);
        post_emissive_begin(0.5f); draw_signal_lamps(0); post_emissive_end();
        if (lightsOn) {
            rlDrawRenderBatchActive();
            rlDisableDepthMask();
            BeginBlendMode(BLEND_ADDITIVE);
            post_set_emissive(ENV->lights);
            DrawModel(cityPool, (Vector3){0, 0, 0}, 1.0f, WHITE);
            post_emissive_begin(ENV->lights);
            draw_headlights(pc);
            for (int i = 0; i < world.ncars; i++) if (world.cars[i].active && world.cars[i].siren) draw_beacon_spill(&world.cars[i]);
            post_emissive_end();
            EndBlendMode();
            rlEnableDepthMask();
        }
        rlEnableBackfaceCulling();
        EndMode3D();
        post_end_scene();
        PMARK(4);
#ifdef __APPLE__
        if (profEnv) { glFinish(); PMARK(5); }
#endif

        sound_frame(&world, cam, flying, flying ? ap : NULL, camMode, paused, slowmo, steps * H, dt);

        // ---- grade it onto the screen, then the HUD
        BeginDrawing();
        Env env = *ENV;
        if (weather == 3) {                              // overcast: flatter, greyer sky and thicker haze
            float day = 1.0f - ENV->lights;
            Vector3 grey = {0.16f + 0.48f * day, 0.18f + 0.50f * day, 0.24f + 0.50f * day};
            env.zenith = Vector3Lerp(env.zenith, Vector3Scale(grey, 0.75f), 0.7f);
            env.horizon = Vector3Lerp(env.horizon, grey, 0.75f);
            env.horizonAway = Vector3Lerp(env.horizonAway, grey, 0.75f);
            env.fogCol = Vector3Lerp(env.fogCol, Vector3Scale(grey, 0.9f), 0.8f);
            env.sunCol = Vector3Scale(env.sunCol, 0.35f);
            env.fogDensity *= 2.2f;
        }
        env.fogDensity *= 0.5f;                                      // one big world: you can see the next place along
        post_present(&env, (float)game_time(), weather_wet(), weather_rain());
#ifdef __APPLE__
        if (profEnv && getenv("BEAMLITE_PROF_GPU")) { PMARK(6); glFinish(); PMARK(5); }   // GPU time of the post chain is booked with the GPU wait
#endif
        int noHud = profEnv && getenv("BEAMLITE_NOHUD");     // clean frames for screenshots
        if (noHud) ;
        else if (flying == 2) draw_heli_hud(ap, &world, slowmo, paused, help);
        else if (flying) draw_flight_hud(ap, &world, slowmo, paused, help);
        else if (onFoot) draw_foot_hud(&world, help);
        else draw_hud(pc, &world, vF, pickerOpen ? (Controls){0} : ctl, slowmo, paused, help);
        if (!noHud) { draw_law_hud(); draw_duck_hud(&world, dt); }
        if (pickerOpen) draw_picker();
        if (teleOpen) draw_teleport(&world);
        PMARK(6);
        EndDrawing();
        PMARK(7);
        if (profEnv && getenv("BEAMLITE_SHOT")) {        // BEAMLITE_SHOT=path.png, BEAMLITE_SHOT_FRAMES=120,300 (default 120): one file per frame, numbered
            const char *fl = getenv("BEAMLITE_SHOT_FRAMES"), *q = fl ? fl : "120";
            int fr = prof_frames[0] + prof_frames[1];
            while (*q) {
                int want = atoi(q);
                if (want == fr) {
                    Image im = LoadImageFromScreen();
                    ExportImage(im, fl ? TextFormat("%s.%d.png", getenv("BEAMLITE_SHOT"), want) : getenv("BEAMLITE_SHOT"));
                    UnloadImage(im);
                }
                while (*q && *q != ',') q++;
                if (*q == ',') q++;
            }
        }
    }
    if (profEnv) {
        for (int k = 0; k < 2; k++) {
            if (!prof_frames[k]) continue;
            double tot = 0; for (int i = 0; i < 8; i++) tot += prof_acc[k][i];
            printf("[%s] frames %d, avg frame %.2f ms (%.0f fps), %d cars, %d planes\n", k ? "airborne" : "ground", prof_frames[k], 1000 * tot / prof_frames[k], prof_frames[k] / tot, world.ncars, world.nplanes);
            for (int i = 0; i < 8; i++) printf("  %-22s %6.2f ms  %4.1f%%\n", PROF_NAMES[i], 1000 * prof_acc[k][i] / prof_frames[k], 100 * prof_acc[k][i] / tot);
        }
        if (getenv("BEAMLITE_PROF_SOUND")) printf("sounds played: crash %u, glass %u, explosion %u, collapse %u, breach %u, tree %u, splash %u, duck %u, rotor %u\n", audio_played(SND_CRASH), audio_played(SND_GLASS),
                                                  audio_played(SND_EXPLODE), audio_played(SND_COLLAPSE), audio_played(SND_BREACH), audio_played(SND_TREE), audio_played(SND_SPLASH), audio_played(SND_QUACK), audio_played(SND_ROTOR));
        { int down = 0; for (int i = 0; i < nPoles; i++) down += poles[i].tree >= 0 && world.tree[poles[i].tree].broken;
          printf("lamp poles: %d standing, %d knocked down, %d not solid; player at x %.1f, %.0f km/h\n", nPoles - down, down, nPoles - (int)({ int k = 0; for (int i = 0; i < nPoles; i++) k += poles[i].tree >= 0; k; }), world.cars[0].pos.x, 3.6f * vlen(world.cars[0].vel)); }
        if (profEnv) printf("on foot %d: walker at x %.1f z %.1f, %.1f m/s, heading %.0f deg, down %d; driving a %s at x %.0f z %.0f\n", onFoot, me.p.x, me.p.z, vlen(me.v), me.hdg * 57.3f, me.down > 0, vehicle_def(world.cars[0].type)->name, world.cars[0].pos.x, world.cars[0].pos.z);
        for (int i = 1; i < world.ncars && i < 4; i++) printf("parked car %d: ground %.2f m, height above it %.2f m, damage %.0f%%\n", i, lth(world.cars[i].pos.x, world.cars[i].pos.z), world.cars[i].pos.y - lth(world.cars[i].pos.x, world.cars[i].pos.z), (car_update_damage(&world.cars[i]), world.cars[i].damage));
        { float worst = 0; for (int i = 1; i < world.ncars; i++) { car_update_damage(&world.cars[i]); if (world.cars[i].damage > worst) worst = world.cars[i].damage; } printf("other cars: %d, worst damage %.0f%%\n", world.ncars - 1, worst); }
        for (int i = 0, k = 0; i < nPoles && k < 3; i++) if (poles[i].sig >= 0) { printf("signal post %d at x %.1f z %.1f, down %d\n", poles[i].sig, poles[i].x, poles[i].z, signal_down(poles[i].sig)); k++; }
        if (prof_substeps) printf("substeps only: %.2f ms per frame (%.1f substeps/frame, %.0f us each)\n", 1000 * prof_sub / (prof_frames[0] + prof_frames[1]), (double)prof_substeps / (prof_frames[0] + prof_frames[1]), 1e6 * prof_sub / prof_substeps);
        if (world.flyable >= 0) printf("plane end state: airspeed %.0f m/s, agl %.0f m, x %.0f\n", world.air[world.flyable].airspeed, world.air[world.flyable].agl, world.air[world.flyable].pos.x);
        fflush(stdout);
    }

    for (int k = 0; k < nChunks; k++) { UnloadModel(chunkM[chunkAt[k]]); UnloadModel(chunkLo[chunkAt[k]]); }
    UnloadModel(city); UnloadModel(cityGlow); UnloadModel(cityPool);
    for (int v = 0; v < TREE_VARIANTS; v++) { UnloadModel(treeModel[0][v]); UnloadModel(treeModel[1][v]); UnloadModel(pineModel[v]); } UnloadModel(stumpModel);
    audio_shutdown();
    post_shutdown();
    CloseWindow();
    return 0;
}
