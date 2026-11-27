// Road and runway paint shared by the regions.
#include "gfx/markings.h"
#include "gfx/mesh.h"
#include "gfx/scene_newyork.h"
#include "gfx/scene_airport.h"
#include "gfx/scene_lga.h"
#include "regions/region_info.h"

// Road paint: zebra crossings at every avenue/street junction and dashed lane lines.
Model markings; int hasMarkings;
void paint_rect(MeshB *m, float x0, float x1, float z0, float z1) {
    V3 a = v3(x0, 0, z0), b = v3(x1, 0, z0), c = v3(x1, 0, z1), d = v3(x0, 0, z1);
    a.y = lth(a.x, a.z) + 0.03f; b.y = lth(b.x, b.z) + 0.03f;
    c.y = lth(c.x, c.z) + 0.03f; d.y = lth(d.x, d.z) + 0.03f;
    mb_quad(m, a, b, c, d, (Color){222, 222, 214, 255}, v3((x0 + x1) * 0.5f, -10, (z0 + z1) * 0.5f));
}
void build_markings(const World *w) {
    (void)w;
    if (hasMarkings) { UnloadModel(markings); hasMarkings = 0; }
    MeshB m = {0};
    for (int r = 0; r < NREGIONS; r++) {
        const RegionInfo *info = &REGION_INFO[region_get(r)->map];
        if (info->markings) { region_frame(r); info->markings(&m); }
    }
    region_frame(-1);
    markings = mb_model(&m);
    hasMarkings = 1;
}

// Runway, taxiway, apron and car-park paint.
void paint_c(MeshB *m, float x0, float x1, float z0, float z1, Color c) {
    V3 a = v3(x0, 0, z0), b = v3(x1, 0, z0), cc = v3(x1, 0, z1), d = v3(x0, 0, z1);
    a.y = lth(a.x, a.z) + 0.03f; b.y = lth(b.x, b.z) + 0.03f; cc.y = lth(cc.x, cc.z) + 0.03f; d.y = lth(d.x, d.z) + 0.03f;
    mb_quad(m, a, b, cc, d, c, v3((x0 + x1) * 0.5f, -10, (z0 + z1) * 0.5f));
}
