// The ground and sea meshes.
#include "gfx/terrain_mesh.h"
#include "core/util.h"
#include "gfx/env.h"
#include "gfx/mesh.h"

unsigned char fineCell[FC_NZ][FC_NX];
Model chunkM[FC_NX * FC_NZ], chunkLo[FC_NX * FC_NZ];   // 2 m, and 10 m for far away
int chunkAt[FC_NX * FC_NZ], nChunks;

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
static int fine_at(float x, float z) {
    int i = (int)floorf((x - FC_X0) / CH_SIZE), j = (int)floorf((z - FC_Z0) / CH_SIZE);
    return i >= 0 && j >= 0 && i < FC_NX && j < FC_NZ && fineCell[j][i];
}
int fine_terrain(float x, float z, float m) {      // inside the finely meshed area (shrunk by m; m < 0 grows it)?
    if (m >= 0) return fine_at(x - m, z - m) && fine_at(x + m, z - m) && fine_at(x - m, z + m) && fine_at(x + m, z + m) && fine_at(x, z);
    m = -m;
    for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++) if (fine_at(x + a * m, z + b * m)) return 1;
    return 0;
}
// Which chunks are fine: around each region (LaGuardia's is larger; the airport's carries on along its
// causeway) and along the highway, leaving out open sea.
void fine_cells_init(void) {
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
float sc_hash(int x, int z) {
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
float forest_mask(float x, float z) {
    if (fine_terrain(x, z, -30.0f)) return 0;
    float sd = lsea(x, z);
    if (sd > -30.0f) return 0;
    float h = lth(x, z) - AP_SEA_Y;
    if (h < 1.5f) return 0;
    return smoothk(0.43f, 0.57f, sc_fbm(x * 0.0035f, z * 0.0035f)) * smoothk(-30.0f, -120.0f, sd) * smoothk(1.5f, 6.0f, h);
}
// Height of the coarse far-terrain sheet as it is actually drawn (flat triangles between 50 m posts).
float coarse_height(float x, float z) {
    float gx = (x + AP_FAR) / FAR_CELL, gz = (z + AP_FAR) / FAR_CELL;
    float x0 = floorf(gx) * FAR_CELL - AP_FAR, z0 = floorf(gz) * FAR_CELL - AP_FAR, fx = gx - floorf(gx), fz = gz - floorf(gz);
    float a = lth(x0, z0), b = lth(x0 + FAR_CELL, z0), c = lth(x0, z0 + FAR_CELL), d = lth(x0 + FAR_CELL, z0 + FAR_CELL);
    return fx + fz <= 1.0f ? a + (b - a) * fx + (c - a) * fz : d + (c - d) * (1 - fx) + (b - d) * (1 - fz);
}

Model build_terrain(float x0, float z0, int cells, float cell, int coarse) {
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
Model farTerrain;
int hasFar;

// The sea: a sheet at sea level over every 100 m square that has any sea in or near it.
Model seaModel;
int hasSea;
void build_sea(void) {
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
void draw_chunks(Camera3D cam) {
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
