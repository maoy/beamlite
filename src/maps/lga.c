// The LaGuardia region.
#include "maps/lga.h"
#include "maps/roads.h"
#include "maps/build.h"
#include "maps/blocks.h"

// LaGuardia (see physics.h): two terminals with glass concourses, the tower, the Marine Air Terminal,
// hangars, airliners at the gates, and a few streets of Queens across the parkway.
void build_lga(World *w) {
    add_building(w, (Rect){LG_TB_X0, LG_TB_X1, LG_TERM_Z0, LG_TERM_Z1}, BLD_TERMINAL, 20.0f, 3);     // Terminal B
    add_building(w, (Rect){LG_TC_X0, LG_TC_X1, LG_TERM_Z0, 210.0f}, BLD_TERMINAL, 16.0f, 3);          // Terminal C
    for (int i = 0; i < 3; i++) add_building(w, (Rect){LG_CONC[i][0], LG_CONC[i][1], LG_CONC[i][2], LG_CONC[i][3]}, BLD_CONCOURSE, i == 2 ? 11.0f : 12.5f, 2);
    add_building(w, (Rect){255, 265, 188, 198}, BLD_ATC, 68.0f, 3);                                   // the tower
    add_building(w, (Rect){LG_MAT_X - LG_MAT_R, LG_MAT_X + LG_MAT_R, LG_MAT_Z - LG_MAT_R, LG_MAT_Z + LG_MAT_R}, BLD_ROTUNDA, 13.0f, 3);
    for (int i = 0; i < 2; i++) add_building(w, (Rect){LG_HANGAR[i][0], LG_HANGAR[i][1], 280, 325}, BLD_HANGAR, LG_HANGAR[i][2], 2);
    add_building(w, (Rect){450, 535, 300, 360}, BLD_WAREHOUSE, 10.0f, 1);                             // cargo shed on the east apron
    for (int g = 0; g < LG_NGATES; g++) add_plane(w, LG_GATES[g][0], LG_GATES[g][1], LG_GATES[g][2], LG_GATES[g][3]);
    const Block queens[] = {{{-400, -222, -148, -68}, 2}, {{-192, -14, -148, -68}, 1}, {{14, 200, -148, -68}, 2}, {{220, 472, -148, -68}, 2},
                            {{-400, -222, -44, -14}, 1}, {{-192, -14, -44, -14}, 2}, {{14, 200, -44, -14}, 1}, {{220, 472, -44, -14}, 2}};
    for (int i = 0; i < NELEM(queens); i++) fill_block(w, &queens[i]);
}
