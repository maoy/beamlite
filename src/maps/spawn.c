// Where vehicles are put (see spawn.h).
#include "maps/spawn.h"
#include "maps/region_def.h"
#include "maps/regions.h"

const V3 PALETTE[] = {{0.71f, 0.72f, 0.74f},   // bare stainless for the player
                   {0.10f, 0.35f, 0.85f}, {0.95f, 0.75f, 0.10f}, {0.15f, 0.65f, 0.30f},
                   {0.92f, 0.92f, 0.92f}, {0.55f, 0.20f, 0.75f}, {0.95f, 0.45f, 0.10f}, {0.20f, 0.20f, 0.22f}};
const V3 TAXI = {0.96f, 0.74f, 0.08f};

const Dest DESTS[NDESTS] = {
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
V3 dest_pos(int d) {
    const Dest *D = &DESTS[d];
    float ox = D->reg >= 0 ? region_get(D->reg)->ox : 0, oz = D->reg >= 0 ? region_get(D->reg)->oz : 0;
    return v3(D->x + ox, 0, D->z + oz);
}
const Hospital HOSPITALS[NHOSPITALS] = {
    {"TOWN GENERAL", REG_TOWN, -70, 50, 0},
    {"MIDTOWN MEDICAL CENTER", REG_NEWYORK, -4, 120, 90},
    {"AIRPORT MEDICAL", REG_AIRPORT, -3.5f, 34, 90},
    {"QUEENS HOSPITAL", REG_LGA, 40, 165, 0},
};
V3 hospital_pos(int h) {
    const Hospital *H = &HOSPITALS[h];
    return v3(H->x + region_get(H->reg)->ox, 0, H->z + region_get(H->reg)->oz);
}

int landing_clear(const World *w, V3 p, float r) {
    float g = terrain_height(p.x, p.z), lo = g, hi = g;
    for (int ring = 0; ring <= 3; ring++) {
        float rr = r * ring / 3.0f;
        for (int k = 0; k < (ring ? 8 + 4 * ring : 1); k++) {
            float a = k * 6.2831853f / (8 + 4 * ring);
            float x = p.x + cosf(a) * rr, z = p.z + sinf(a) * rr, y = terrain_height(x, z);
            if (sea_dist(x, z) > -2.0f) return 0;                       // the water, or right at its edge
            lo = fminf(lo, y); hi = fmaxf(hi, y);
            for (int lv = 0; lv < 3; lv++)
                if (world_point_solid(w, v3(x, y + 0.8f + lv * 3.5f, z))) return 0;
        }
    }
    if (hi - lo > 1.5f) return 0;
    for (int i = 0; i < w->ntree; i++) {                               // canopies and lamp heads reach out past the trunk
        const Tree *t = &w->tree[i];
        float dx = t->x - p.x, dz = t->z - p.z, reach = r + (t->kind == TREE_POLE ? 1.5f : 4.0f);
        if (!t->broken && dx * dx + dz * dz < reach * reach) return 0;
    }
    return 1;
}
static V3 padAt[NHOSPITALS];
static int padKnown[NHOSPITALS];
void hospital_helipads_forget(void) { for (int h = 0; h < NHOSPITALS; h++) padKnown[h] = 0; }
V3 hospital_helipad(const World *w, int h) {
    if (padKnown[h]) return padAt[h];
    V3 bay = hospital_pos(h), best = bay;
    int found = 0;
    for (int pass = 0; pass < 3 && !found; pass++)                     // open ground first, then off the traffic lanes, then anywhere
        for (float r = 20.0f; r <= 80.0f && !found; r += 5.0f)
            for (int k = 0; k < 24 && !found; k++) {
                float a = k * 0.2617994f + r * 0.05f;
                V3 q = v3(bay.x + cosf(a) * r, 0, bay.z + sinf(a) * r);
                int rd = road_at(q.x, q.z);
                if ((pass == 0 && rd != 0) || (pass == 1 && (rd == 1 || rd == 2))) continue;
                if (!landing_clear(w, q, 8.0f)) continue;
                best = q; found = 1;
            }
    best.y = terrain_height(best.x, best.z);
    padAt[h] = best; padKnown[h] = found;
    return best;
}

const AirSpot AIRSPOTS[NAIRSPOTS] = {
    // The airliner at either end of every runway, nose down the runway (the number is the heading it takes off on).
    {"THE AIRPORT  -  AIRLINER, RUNWAY 09", REG_AIRPORT, AC_AIRLINER, AP_RWY_X0 + 46.0f, 0.5f * (AP_RWY_Z0 + AP_RWY_Z1), -1, 0, 4},
    {"THE AIRPORT  -  AIRLINER, RUNWAY 27", REG_AIRPORT, AC_AIRLINER, AP_RWY_X1 - 46.0f, 0.5f * (AP_RWY_Z0 + AP_RWY_Z1), 1, 0, 4},
    {"LAGUARDIA  -  AIRLINER, RUNWAY 13", REG_LGA, AC_AIRLINER, LG_R1_X0 + 46.0f, 0.5f * (LG_R1_Z0 + LG_R1_Z1), -1, 0, 7},
    {"LAGUARDIA  -  AIRLINER, RUNWAY 31", REG_LGA, AC_AIRLINER, LG_R1_X1 - 46.0f, 0.5f * (LG_R1_Z0 + LG_R1_Z1), 1, 0, 7},
    {"LAGUARDIA  -  AIRLINER, RUNWAY 4", REG_LGA, AC_AIRLINER, 0.5f * (LG_R2_X0 + LG_R2_X1), LG_R2_Z0 + 46.0f, 0, -1, 7},
    {"LAGUARDIA  -  AIRLINER, RUNWAY 22", REG_LGA, AC_AIRLINER, 0.5f * (LG_R2_X0 + LG_R2_X1), LG_R2_Z1 - 46.0f, 0, 1, 7},
    {"THE AIRPORT  -  HELICOPTER, HELIPAD", REG_AIRPORT, AC_HELI, AP_HELI_X, AP_HELI_Z, -1, 0, 4},
    {"LAGUARDIA  -  HELICOPTER, APRON", REG_LGA, AC_HELI, LG_HELI_X, LG_HELI_Z, -1, 0, 7},
};
V3 airspot_pos(int s) {
    const Region *R = region_get(AIRSPOTS[s].reg);
    return v3(AIRSPOTS[s].x + R->ox, 0, AIRSPOTS[s].z + R->oz);
}
const char *tele_name(int i) { return i < NDESTS ? DESTS[i].name : AIRSPOTS[i - NDESTS].name; }
V3 tele_pos(int i) { return i < NDESTS ? dest_pos(i) : airspot_pos(i - NDESTS); }

void world_place_car(Car *c, int type, int d, V3 paint) {
    V3 p = dest_pos(d);
    float hr = DESTS[d].hdg * 3.14159265f / 180.0f;
    // On a slope, stand it clear of the highest ground under any part of it (it settles from there).
    const VehicleDef *D = vehicle_def(type);
    float g = terrain_height(p.x, p.z), nose = D->st[0].x, tail = D->st[D->nr - 1].x;
    for (int i = 0; i <= 4; i++)
        for (int side = -1; side <= 1; side++) {
            float along = lerpf(tail, nose, i * 0.25f), across = side * D->beltHalf;
            g = fmaxf(g, terrain_height(p.x + cosf(hr) * along - sinf(hr) * across, p.z + sinf(hr) * along + cosf(hr) * across));
        }
    car_build_vehicle(c, type, v3(p.x, g + D->spawnH, p.z), -hr, paint);
}

void world_park_cars(World *w) {
    w->ncars = 1;
    for (int k = 0; k < NREGIONS; k++) {
        const Region *R = &REGIONS[REGION_ORDER[k]];
        for (int i = 0; i < R->def->nparked && w->ncars < MAX_CARS; i++) {
            const ParkedCar *P = &R->def->parked[i];
            float x = P->x + R->ox, z = P->z + R->oz;
            V3 paint = P->paint == PARK_TAXI ? TAXI : P->paint == PARK_FACTORY ? vehicle_def(P->type)->paint : PALETTE[P->paint];
            Car *c = &w->cars[w->ncars++];
            car_build_vehicle(c, P->type, v3(x, terrain_height(x, z) + vehicle_def(P->type)->spawnH, z), P->yaw, paint);
            c->ctl = (Controls){0, 0.6f, 0, 1};
        }
    }
}
