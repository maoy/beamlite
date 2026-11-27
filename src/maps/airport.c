// The airport region.
#include "maps/airport.h"
#include "maps/regions.h"
#include "maps/roads.h"
#include "maps/build.h"
#include "maps/blocks.h"

void build_airport(World *w) {
    add_building(w, (Rect){AP_TERM_X0, AP_TERM_X1, AP_TERM_Z0, AP_TERM_Z1}, BLD_TERMINAL, 16.0f, 3);
    for (int g = 0; g < AP_NGATES; g++) if (g != 2) add_plane(w, AP_GATES[g], AP_NOSE_Z, 0, 1);   // nose-in at the gates (one stand left free)
    add_building(w, (Rect){AP_ATC_X0, AP_ATC_X1, 55, 63}, BLD_ATC, 44.0f, 3);
    add_building(w, (Rect){-205, -160, 60, 108}, BLD_HANGAR, 18.0f, 2);
    add_building(w, (Rect){-150, -114, 66, 108}, BLD_HANGAR, 15.0f, 2);   // clear of the wing of the airliner parked outside
    // The maintenance row east of the tower, doors open onto the east apron; the big one takes an airliner.
    for (int i = 0; i < 3; i++) add_building(w, (Rect){AP_HANGARS[i][0], AP_HANGARS[i][1], AP_HANGAR_Z0, AP_EAPRON_Z0}, BLD_HANGAR, AP_HANGARS[i][2], 2);
    // The north row, doors facing the runway: hangars at either end, cargo sheds, the fire station and an office block between.
    for (int i = 0; i < AP_NHANGARS; i++) add_building(w, (Rect){AP_NHANGAR[i][0], AP_NHANGAR[i][1], AP_NAPRON_Z1 + 2, AP_NROW_Z1}, BLD_HANGAR, AP_NHANGAR[i][2], 3);
    add_building(w, (Rect){-82, -32, AP_NAPRON_Z1 + 6, AP_NROW_Z1}, BLD_WAREHOUSE, 10.0f, 3);   // cargo
    add_building(w, (Rect){-22, 10, AP_NAPRON_Z1 + 4, AP_NROW_Z1 - 8}, BLD_SHOP, 8.0f, 3);      // fire station
    add_building(w, (Rect){22, 46, AP_NAPRON_Z1 + 8, AP_NROW_Z1 - 4}, BLD_APARTMENT, 22.0f, 3); // operations offices
    add_building(w, (Rect){58, 116, AP_NAPRON_Z1 + 6, AP_NROW_Z1}, BLD_WAREHOUSE, 11.0f, 3);    // cargo
    add_plane(w, -128.0f, 130.0f, -1, 0);                                   // outside the west hangars
    add_plane(w, 0.5f * (AP_HANGARS[2][0] + AP_HANGARS[2][1]), 134.0f, 0, -1);   // pulled out of the big hangar, nose to the taxiway
    w->heli = w->nplanes;                                                    // on the helipad beside the tower, nose to the east
    if (w->nplanes < MAX_PLANES) w->planes[w->nplanes++] = (Plane){AP_HELI_X + g_ox, AP_HELI_Z + g_oz, -1, 0, (unsigned)(frnd() * 4294967040.0f), AC_HELI};
    w->flyable = w->nplanes;
    add_plane(w, AP_RWY_X0 + 46.0f, 0.5f * (AP_RWY_Z0 + AP_RWY_Z1), -1, 0);  // lined up on runway 09: the one you can fly
    Block ind = {{34, 74, -38, -14}, 3};                                     // warehouses (shared proving ground)
    fill_block(w, &ind);
}
