// The New York region.
#include "maps/newyork.h"
#include "maps/roads.h"
#include "maps/build.h"
#include "maps/blocks.h"

// New York map: Times Square landmarks, Midtown blocks, then the warehouse district.
void build_newyork(World *w) {
    // Landmarks first, so the blocks pack around them: the screen-clad wedge tower in the south gore
    // of the bowtie (between Broadway and 7th Avenue), and the red grandstand steps on the Broadway
    // plaza north of the crossing.
    add_building(w, (Rect){-18.0f, -9.6f, 24.0f, 38.0f}, BLD_WEDGE, 112.0f, 2);
    float sx = broadway_x(92.0f);
    add_building(w, (Rect){sx - 3.2f, sx + 3.2f, 86.0f, 97.0f}, BLD_STEPS, 3.4f, 3);
    // Midtown blocks between the avenues and cross streets.
    const float xs[4][2] = {{-CITY_X + 1, -60}, {-48, -8}, {8, 48}, {60, CITY_X - 1}};
    const float zs[4][2] = {{14, 44}, {50, 72}, {78, 100}, {106, 124}};
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            Block b = {{xs[i][0], xs[i][1], zs[j][0], zs[j][1]}, 4};
            fill_block(w, &b);
        }
    Block ind = {{34, 74, -38, -14}, 3};
    fill_block(w, &ind);
    // The rest of the city: the same grid out to the edge of the map, so every street ends in buildings.
    const float cx[10][2] = {{-266, -224}, {-212, -170}, {-158, -116}, {-CITY_X + 1, -60}, {-48, -8}, {8, 48}, {60, CITY_X - 1}, {116, 158}, {170, 212}, {224, 266}};
    const float cz[9][2] = {{14, 44}, {50, 72}, {78, 100}, {106, 124}, {132, 156}, {162, 186}, {192, 216}, {222, 246}, {252, 276}};
    for (int i = 0; i < 10; i++)
        for (int j = 0; j < 9; j++) {
            if (i >= 3 && i <= 6 && j < 4) continue;                       // the Midtown core, done above
            Block b = {{cx[i][0], cx[i][1], cz[j][0], cz[j][1]}, 5};
            fill_block(w, &b);
        }
    for (int j = 0; j < 9; j++) {                                          // a wall of buildings along the east and west edges
        Block e = {{NY_GRID_X + 1, NY_EDGE, cz[j][0], cz[j][1]}, 5}, wv = {{-NY_EDGE, -NY_GRID_X - 1, cz[j][0], cz[j][1]}, 5};
        fill_block(w, &e); fill_block(w, &wv);
    }
    Block top = {{-NY_EDGE, NY_EDGE, NY_GRID_Z + 1, NY_EDGE}, 5};          // and across the top, closing the avenues
    fill_block(w, &top);
}
