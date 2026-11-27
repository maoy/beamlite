// The static mesh builder: flat-shaded, vertex-coloured triangles with baked light, in a region frame.
#include "gfx/mesh.h"
#include "gfx/env.h"

// Region builders (street furniture, paint, lamps...) work in their region's own frame, as the maps
// always did: while one runs, (rgX, rgZ) is where that frame sits, mb_push moves what it makes into the
// world, and these look the world up for it. Everywhere else the offset is zero and they are plain lookups.
float rgX, rgZ;
float lth(float x, float z) { return terrain_height(x + rgX, z + rgZ); }
int lroad(float x, float z) { return road_at(x + rgX, z + rgZ); }
float lsea(float x, float z) { return sea_dist(x + rgX, z + rgZ); }
void region_frame(int r) { if (r < 0) { rgX = rgZ = 0; return; } rgX = region_get(r)->ox; rgZ = region_get(r)->oz; }
int mbFlat;                 // when set, mb_tri skips lighting (glowing surfaces)
int mbStyle;                // when set, goes in the vertex alpha: a facade style for the city shader

void mb_push(MeshB *m, V3 p, Color c) {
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
void mb_tri(MeshB *m, V3 a, V3 b, V3 c, Color col, V3 ref) {
    V3 n = vnorm(vcross(vsub(b, a), vsub(c, a)));
    V3 ctr = vscale(vadd(vadd(a, b), c), 1.0f / 3.0f);
    if (vdot(n, vsub(ctr, ref)) < 0) { V3 t = b; b = c; c = t; n = vscale(n, -1); }
    if (!mbFlat && snowCover > 0) col = snow_over(col, snowCover * 0.9f * smoothk(0.40f, 0.80f, n.y));
    Color s = mbFlat ? col : lit(col, n, 1.08f);
    s.a = 255;
    mb_push(m, a, s); mb_push(m, b, s); mb_push(m, c, s);
}
// Unlit triangle with per-vertex colours (glows and light pools).
void mb_tri3(MeshB *m, V3 a, V3 b, V3 c, Color ca, Color cb, Color cc) { mb_push(m, a, ca); mb_push(m, b, cb); mb_push(m, c, cc); }
void mb_quad(MeshB *m, V3 a, V3 b, V3 c, V3 d, Color col, V3 ref) {
    mb_tri(m, a, b, c, col, ref); mb_tri(m, a, c, d, col, ref);
}

Model mb_model(MeshB *m) {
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
