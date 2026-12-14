// Bakes the static world models and rebuilds them.
#include "gfx/city.h"
#include "gfx/mesh.h"
#include "gfx/terrain_mesh.h"
#include "gfx/buildings.h"
#include "gfx/glow.h"
#include "gfx/props.h"
#include "gfx/scene_newyork.h"
#include "gfx/markings.h"
#include "gfx/screens.h"
#include "gfx/scene_airport.h"
#include "gfx/scene_lga.h"
#include "gfx/trees.h"
#include "gfx/scenery.h"
#include "gfx/tree_field.h"
#include "gfx/stations.h"
#include "regions/region_info.h"

int cityMap;                             // the map build_city is working on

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
    for (int k = 0; k < NREGIONS; k++) {                 // each region's own dressing
        int r = REGION_ORDER[k];
        const RegionInfo *info = &REGION_INFO[region_get(r)->map];
        if (info->dressing) { region_frame(r); info->dressing(&m, w); }
    }
    region_frame(-1);
    stations_dressing(&m, w);                           // the filling stations along the highway
    build_screens(w);                                   // also adds the screens' street glow to POOL
    *glow = mb_model(&GLOW);
    *pool = mb_model(&POOL);
    // Crash wall, pillars and barriers are boxes too (not buildings): plain concrete.
    for (int b = 0; b < w->nbox; b++) {
        int isB = 0;
        for (int i = 0; i < w->nbld && !isB; i++) isB = w->bld[i].mn.x == w->box[b].mn.x && w->bld[i].mn.z == w->box[b].mn.z;
        if (!isB && w->box[b].bld != BOX_DRESSED) box_shell(&m, w->box[b].mn, w->box[b].mx, (Color){175, 172, 165, 255}, (Color){190, 188, 182, 255});
    }
    return mb_model(&m);
}

Model city, cityGlow, cityPool;
static int meshesBuilt;

// The buildings, lamps, signals and street dressing (rebuilt on their own when knocked-down buildings come back).
static int cityBuilt;
void build_city_meshes(const World *w) {
    if (cityBuilt) { UnloadModel(city); UnloadModel(cityGlow); UnloadModel(cityPool); }
    city = build_city(w, &cityGlow, &cityPool);
    city.materials[0].shader = post_city_shader();
    cityGlow.materials[0].shader = post_emissive_shader();
    cityPool.materials[0].shader = post_emissive_shader();
    cityBuilt = 1;
}
void build_world_meshes(const World *w) {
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

void blank_range(Model *m, VRange r) {
    if (r.e <= r.s || !m->meshCount) return;
    int n = r.e - r.s;
    float *zeros = MemAlloc(n * 3 * sizeof(float));             // MemAlloc clears: degenerate triangles draw nothing
    UpdateMeshBuffer(m->meshes[0], 0, zeros, n * 3 * sizeof(float), r.s * 3 * sizeof(float));
    memcpy(m->meshes[0].vertices + r.s * 3, zeros, n * 3 * sizeof(float));
    MemFree(zeros);
}
Model model_from_range(const Model *src, VRange r) {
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
