// Headless physics checks + wireframe snapshots (PPM) — not part of the game build.
#include "../src/sim/physics.h"
#include "../src/sim/traffic.h"
#include "../src/maps/stations.h"
#include "check.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static World W;
#define R_AIRFIELD(r) (region_get(r)->map == MAP_AIRPORT || region_get(r)->map == MAP_LGA)
static const float H = 1.0f / SIM_HZ;

static void run(float secs, Controls ctl) {
    int steps = (int)(secs * SIM_HZ);
    for (int i = 0; i < steps; i++) { W.cars[0].ctl = ctl; world_substep(&W, H); }
    for (int c = 0; c < W.ncars; c++) { car_update_frame(&W.cars[c]); car_update_damage(&W.cars[c]); }
}

#define IW 900
#define IH 520
static unsigned char img[IH][IW][3];
static void px(int x, int y, int r, int g, int b) { if (x >= 0 && y >= 0 && x < IW && y < IH) { img[y][x][0] = r; img[y][x][1] = g; img[y][x][2] = b; } }
static void line(int x0, int y0, int x1, int y1, int r, int g, int b) {
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (int n = 0; n < 4000; n++) { px(x0, y0, r, g, b); if (x0 == x1 && y0 == y1) break; int e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; } }
}
// Two views of car c: side (car-local x/y) on top, plan (x/z) below.
static void snapshot(const char *path, Car *c) {
    memset(img, 30, sizeof img);
    car_update_frame(c);
    for (int view = 0; view < 2; view++) {
        int oy = view == 0 ? 150 : 390;
        for (int i = 0; i < c->nb; i++) {
            Beam *B = &c->b[i];
            if (B->broken) continue;
            V3 pa = vsub(c->n[B->a].p, c->pos), pb = vsub(c->n[B->b].p, c->pos);
            float ax = vdot(pa, c->fwd), bx = vdot(pb, c->fwd);
            float ay = view == 0 ? vdot(pa, c->up) : vdot(pa, c->right);
            float by = view == 0 ? vdot(pb, c->up) : vdot(pb, c->right);
            float d = fabsf(B->rest - B->rest0) / B->rest0;
            int r = (int)fminf(255, 80 + d * 2000), g = (int)fmaxf(40, 220 - d * 2000);
            line(IW / 2 + (int)(ax * 110), oy - (int)(ay * 110), IW / 2 + (int)(bx * 110), oy - (int)(by * 110), r, g, 60);
        }
    }
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    fprintf(f, "P6 %d %d 255\n", IW, IH);
    fwrite(img, 1, sizeof img, f);
    fclose(f);
}

// The player's car: forward speed in km/h, and the checks every undamaged, parked car should pass.
static float kmh_of(const Car *c) { return vdot(c->vel, c->fwd) * 3.6f; }
static void check_parked(const char *who) {
    const Car *c = &W.cars[0];
    CHECK(c->damage < 0.5f && !c->exploded && c->up.y > 0.98f && fabsf(kmh_of(c)) < 1.0f, "%s should rest undamaged: damage %.1f%%, %.1f km/h, up %.2f", who, c->damage, kmh_of(c), c->up.y);
}
static float lowest_node(const Car *c) { float lo = 1e9f; for (int i = 0; i < c->nn; i++) lo = fminf(lo, c->n[i].p.y); return lo; }

static void report(const char *tag) {
    Car *c = &W.cars[0];
    static const char *TG[] = {"latched", "open", "hanging", "gone", "none"};
    printf("%-26s pos=(%7.1f %5.2f %6.1f) v=%6.1f km/h  up.y=%.2f  dmg=%5.1f%%  broken=%d  glass=%d  tg=%s  expl=%d\n",
           tag, c->pos.x, c->pos.y, c->pos.z, vdot(c->vel, c->fwd) * 3.6f, c->up.y, c->damage, c->brokenBeams,
           c->glassBrokenCount, TG[c->tailgate], c->exploded);
}

int main(int argc, char **argv) {
    (void)argv;
    if (argc > 1) goto pursuit;                 // any argument: just the police pursuit
    Controls idle = {0, 0, 0, 0}, gas = {1, 0, 0, 0}, brake = {0, 1, 0, 0};
    printf("nodes per truck / beams / tris: ");
    world_init(&W); W.ncars = 1;
    car_build(&W.cars[0], v3(0, terrain_height(0, 0) + CAR_SPAWN_H, 0), 0, v3(1, 0, 0));
    printf("%d / %d / %d\n", W.cars[0].nn, W.cars[0].nb, W.cars[0].nt);

    run(3, idle); report("settle 3s");
    float bottom = 1e9f; for (int i = 0; i < W.cars[0].nn; i++) bottom = fminf(bottom, W.cars[0].n[i].p.y);
    printf("  ride height (lowest node above ground) = %.3f m\n", bottom);
    check_parked("pickup after settling");
    BETWEEN(bottom, 0.35f, 0.52f);

    // Acceleration and braking on flat ground, heading -x.
    world_init(&W); W.ncars = 1;
    car_build(&W.cars[0], v3(60, CAR_SPAWN_H, -60), 3.14159f, v3(1, 0, 0)); // facing -x on flat ground
    run(1, idle);
    float t = 0; int hit100 = 0;
    for (int i = 0; i < 100; i++) {
        run(0.1f, gas); t += 0.1f;
        if (!hit100 && vdot(W.cars[0].vel, W.cars[0].fwd) * 3.6f >= 100) { printf("  0-100 km/h: %.1f s\n", t); hit100 = 1; break; }
    }
    report("after accel");
    CHECK(hit100, "the pickup never reached 100 km/h");
    BETWEEN(t, 3.5f, 6.0f);                          // 0-100 km/h, s
    float brakeFrom = W.cars[0].pos.x;
    run(4, brake); report("after 4s braking");
    CHECK(fabsf(kmh_of(&W.cars[0])) < 2.0f, "pickup still moving after 4 s of braking: %.1f km/h", kmh_of(&W.cars[0]));
    BETWEEN(fabsf(W.cars[0].pos.x - brakeFrom), 25.0f, 55.0f);

    // Cornering
    world_init(&W); W.ncars = 1;
    car_build(&W.cars[0], v3(0, CAR_SPAWN_H, -60), 3.14159f, v3(1, 0, 0));
    run(1, idle);
    run(3.0f, gas);
    report("before turn");
    Controls turn = {0.4f, 0, 1.0f, 0};
    for (int i = 0; i < 4; i++) { run(1.0f, turn); report("  turning"); }
    CHECK(W.cars[0].up.y > 0.9f && W.cars[0].damage < 1.0f, "cornering should not roll or hurt the pickup");
    BETWEEN(kmh_of(&W.cars[0]), 45.0f, 85.0f);
    CHECK(W.cars[0].pos.z > -25.0f, "full lock for 4 s should bring the pickup well round: z %.1f", W.cars[0].pos.z);

    // Tailgate drop while parked: should fold down level on its straps.
    world_init(&W); W.ncars = 1;
    car_build(&W.cars[0], v3(0, CAR_SPAWN_H, -60), 0, v3(1, 0, 0));
    run(1, idle); car_pop_tailgate(&W.cars[0]); run(3, idle); report("tailgate dropped");
    {
        Car *c = &W.cars[0];
        V3 tl = c->n[c->tgNode[0]].p, bl = c->n[c->tgNode[2]].p;
        printf("  tailgate top edge %.2f m behind / %.2f m above its hinge\n", -vdot(vsub(tl, bl), c->fwd), vdot(vsub(tl, bl), c->up));
        CHECK(c->tailgate == TG_OPEN, "the tailgate should be hanging open on its straps (state %d)", c->tailgate);
        BETWEEN(-vdot(vsub(tl, bl), c->fwd), 0.25f, 0.6f);
        BETWEEN(vdot(vsub(tl, bl), c->up), -0.1f, 0.1f);
    }

    // Wall crash at ~60 km/h
    world_init(&W); W.ncars = 1;
    car_build(&W.cars[0], v3(-30, CAR_SPAWN_H, 0), 3.14159f, v3(1, 0, 0));
    run(1, idle);
    while (vdot(W.cars[0].vel, W.cars[0].fwd) * 3.6f < 60 && W.cars[0].pos.x > -60) run(0.05f, gas);
    report("pre-impact");
    while (W.cars[0].pos.x > -67.5f && W.cars[0].pos.x < 0) run(0.05f, (Controls){0.3f, 0, 0, 0});
    run(2.0f, idle); report("after wall @60");
    BETWEEN(W.cars[0].damage, 25.0f, 80.0f);
    CHECK(W.cars[0].pos.x > -71.0f && fabsf(kmh_of(&W.cars[0])) < 15.0f, "the wall should stop the pickup: x %.1f, %.1f km/h", W.cars[0].pos.x, kmh_of(&W.cars[0]));
    CHECK(W.cars[0].brokenBeams > 0 && W.cars[0].glassBrokenCount > 0 && !W.cars[0].exploded, "a 60 km/h wall hit should tear beams and glass without exploding");
    snapshot("/tmp/crash_wall.ppm", &W.cars[0]);

    // Ramp jump
    world_init(&W); W.ncars = 1;
    car_build(&W.cars[0], v3(-40, CAR_SPAWN_H, 0), 0, v3(1, 0, 0));
    run(1, idle);
    float maxY = 0;
    for (int i = 0; i < 200; i++) { run(0.05f, gas); maxY = fmaxf(maxY, W.cars[0].pos.y); if (W.cars[0].pos.x > 140) break; }
    report("after ramp"); printf("  peak height %.1f m\n", maxY);
    BETWEEN(maxY, 4.0f, 12.0f);
    CHECK(W.cars[0].pos.x >= 140.0f && W.cars[0].up.y > 0.7f && W.cars[0].damage < 40.0f, "the ramp jump should land on its wheels: x %.1f, up %.2f, damage %.0f%%", W.cars[0].pos.x, W.cars[0].up.y, W.cars[0].damage);
    run(3, brake); report("  stopped");

    // T-bone another car
    world_init(&W); W.ncars = 2;
    car_build(&W.cars[0], v3(-30, CAR_SPAWN_H, -50), 0, v3(1, 0, 0));
    car_build(&W.cars[1], v3(0, CAR_SPAWN_H, -50), 3.14159f / 2, v3(0, 0, 1));
    W.cars[1].ctl = (Controls){0, 0.5f, 0, 1};
    run(1, idle);
    for (int i = 0; i < 80; i++) run(0.05f, gas);
    run(2, idle);
    report("T-bone striker");
    printf("  victim: pos=(%.1f %.2f %.1f) dmg=%.1f%% broken=%d expl=%d\n", W.cars[1].pos.x, W.cars[1].pos.y, W.cars[1].pos.z, W.cars[1].damage, W.cars[1].brokenBeams, W.cars[1].exploded);
    BETWEEN(W.cars[0].damage, 10.0f, 60.0f);
    CHECK(W.cars[1].pos.x > 3.0f && W.cars[1].damage > 0.5f && !W.cars[1].exploded, "the T-bone victim should be shoved and dented: x %.1f, damage %.1f%%", W.cars[1].pos.x, W.cars[1].damage);
    snapshot("/tmp/tbone_victim.ppm", &W.cars[1]);

    // Trees: a sapling snaps and the truck drives on; a mature trunk stops it.
    for (int big = 0; big < 2; big++) {
        world_init(&W); W.ncars = 1;
        int ti = world_add_tree(&W, 0, -60, big ? 14.0f : 4.5f, big ? TREE_CONIFER : TREE_BROADLEAF);
        world_build_grid(&W);
        car_build(&W.cars[0], v3(-45, CAR_SPAWN_H, -60), 0, v3(1, 0, 0));
        run(1, idle);
        while (W.cars[0].pos.x < -12) run(0.05f, gas);
        report(big ? "pre big tree" : "pre sapling");
        run(3, idle);
        report(big ? "  after big tree" : "  after sapling");
        printf("  tree r=%.2f m broken=%d tilt=%.0f deg\n", W.tree[ti].r, W.tree[ti].broken, W.tree[ti].tilt * 57.3f);
        if (!big) CHECK(W.tree[ti].broken && W.tree[ti].tilt > 0.7f && W.cars[0].pos.x > 20.0f && W.cars[0].damage < 15.0f, "a sapling should snap and let the truck through");
        else CHECK(!W.tree[ti].broken && W.cars[0].pos.x < 0.0f && W.cars[0].damage > 30.0f, "a mature trunk should stop the truck");
    }
    {   // Into a trunk or a lamp post at 120 km/h or more a car is torn in two; at 100 km/h it is not.
        // Head-on into a mature tree, and broadside (the car sliding sideways) into a lamp post.
        const struct { int type, pole, side; float kmh; int split; } C[] = {
            {VEH_HATCH, 0, 0, 125, 1}, {VEH_HATCH, 0, 0, 100, 0}, {VEH_PICKUP, 1, 1, 130, 1}, {VEH_POLICE, 1, 0, 140, 1}, {VEH_SEMI, 0, 0, 130, 0}};
        for (int k = 0; k < (int)(sizeof C / sizeof C[0]); k++) {
            world_init(&W); W.ncars = 1;
            int ti = world_add_tree(&W, 0, -60, C[k].pole ? 9.0f : 14.0f, C[k].pole ? TREE_POLE : TREE_CONIFER);
            world_build_grid(&W);
            Car *c = &W.cars[0];
            car_build_vehicle(c, C[k].type, C[k].side ? v3(-6, CAR_SPAWN_H + 0.3f, -60) : v3(-14, CAR_SPAWN_H + 0.3f, -60), C[k].side ? 3.14159f / 2 : 0, v3(0.6f, 0.1f, 0.1f));
            for (int i = 0; i < c->nn; i++) c->n[i].v = v3(C[k].kmh / 3.6f, 0, 0);
            run(3, idle);
            // Pieces: nodes joined by unbroken beams, 100 kg or more.
            static int up[MAX_NODES]; static float m[MAX_NODES];
            for (int i = 0; i < c->nn; i++) { up[i] = i; m[i] = 0; }
            for (int i = 0; i < c->nb; i++) {
                if (c->b[i].broken) continue;
                int a = c->b[i].a, b = c->b[i].b;
                while (up[a] != a) a = up[a]; while (up[b] != b) b = up[b];
                if (a != b) up[a] = b;
            }
            int pieces = 0;
            for (int i = 0; i < c->nn; i++) { int r = i; while (up[r] != r) r = up[r]; m[r] += c->n[i].m; }
            for (int i = 0; i < c->nn; i++) pieces += up[i] == i && m[i] >= 100.0f;
            printf("%s %s into a %s at %.0f km/h: split %d, %d pieces, damage %.0f%%, tree broken %d, exploded %d\n", vehicle_def(C[k].type)->name,
                   C[k].side ? "sideways" : "head-on", C[k].pole ? "lamp post" : "tree", C[k].kmh, c->split, pieces, c->damage, W.tree[ti].broken, c->exploded);
            CHECK(c->split == C[k].split && pieces == (C[k].split ? 2 : 1) && !c->exploded, "a car into a trunk or post at 120 km/h or more tears in two (and only then)");
            if (C[k].split) CHECK(!W.tree[ti].broken, "a post or trunk a car tore in two on should still stand");
        }
    }
    {   // A tuned copy of the hatch (the customize menu's way): more power, raised, ballast, grippier tyres.
        static VehicleDef T;
        T = *vehicle_def(VEH_HATCH);
        T.enginePower *= 1.5f; T.engineF *= 1.5f; T.suspRest += 0.06f; T.spawnH += 0.06f; T.mass += 300.0f; T.tyreGrip = 1.12f;
        float t100[2], ride[2];
        for (int k = 0; k < 2; k++) {
            world_init(&W); W.ncars = 1;
            const VehicleDef *D = k ? &T : vehicle_def(VEH_HATCH);
            car_build_def(&W.cars[0], D, VEH_HATCH, v3(60, D->spawnH, -60), 3.14159f, v3(1, 0, 0));
            run(2, idle);
            ride[k] = lowest_node(&W.cars[0]);
            if (k) check_parked("tuned hatch after settling");
            float tt = 0;
            for (int i = 0; i < 300; i++) { run(0.1f, gas); tt += 0.1f; if (kmh_of(&W.cars[0]) >= 100) break; }
            t100[k] = tt;
        }
        printf("tuned hatch: 0-100 %.1f s (stock %.1f), ride %.3f m (stock %.3f)\n", t100[1], t100[0], ride[1], ride[0]);
        CHECK(t100[1] < t100[0] - 0.8f, "50%% more power should get the hatch to 100 sooner: %.1f s vs %.1f s", t100[1], t100[0]);
        CHECK(ride[1] > ride[0] + 0.03f, "a 6 cm lift should raise the hatch: %.3f vs %.3f m", ride[1], ride[0]);
    }
    {   // The Sparrow hatchback: light, front-wheel drive, softer structure.
        const VehicleDef *hd = vehicle_def(VEH_HATCH);
        world_init(&W); W.ncars = 1;
        car_build_vehicle(&W.cars[0], VEH_HATCH, v3(0, hd->spawnH, -60), 0, v3(1, 0, 0));
        printf("hatch nodes / beams / tris: %d / %d / %d\n", W.cars[0].nn, W.cars[0].nb, W.cars[0].nt);
        run(3, idle); report("hatch settle 3s");
        float lo = 1e9f; for (int i = 0; i < W.cars[0].nn; i++) lo = fminf(lo, W.cars[0].n[i].p.y);
        printf("  ride height (lowest node above ground) = %.3f m\n", lo);
        check_parked("hatchback after settling");
        BETWEEN(lo, 0.07f, 0.16f);
        world_init(&W); W.ncars = 1;
        car_build_vehicle(&W.cars[0], VEH_HATCH, v3(60, hd->spawnH, -60), 3.14159f, v3(1, 0, 0));
        run(1, idle);
        float tt = 0;
        for (int i = 0; i < 300; i++) { run(0.1f, gas); tt += 0.1f; if (vdot(W.cars[0].vel, W.cars[0].fwd) * 3.6f >= 100) break; }
        printf("  hatch 0-100 km/h: %.1f s\n", tt);
        BETWEEN(tt, 6.5f, 10.5f);
        // Braking from 100 km/h on the flat (the acceleration run ends up in the hills).
        world_init(&W); W.ncars = 1;
        car_build_vehicle(&W.cars[0], VEH_HATCH, v3(60, hd->spawnH, -60), 3.14159f, v3(1, 0, 0));
        run(1, idle);
        for (int i = 0; i < W.cars[0].nn; i++) W.cars[0].n[i].v = vadd(W.cars[0].n[i].v, vscale(W.cars[0].fwd, 100 / 3.6f));
        car_update_frame(&W.cars[0]);
        float x0 = W.cars[0].pos.x;
        while (vdot(W.cars[0].vel, W.cars[0].fwd) > 0.3f) run(0.05f, brake);
        float dry = fabsf(W.cars[0].pos.x - x0);
        printf("  hatch 100-0 braking distance: %.1f m\n", fabsf(W.cars[0].pos.x - x0));
        BETWEEN(dry, 28.0f, 46.0f);
        report("  hatch stopped");
        // Same stop on snow (grip 0.5).
        world_init(&W); W.ncars = 1;
        car_build_vehicle(&W.cars[0], VEH_HATCH, v3(60, hd->spawnH, -60), 3.14159f, v3(1, 0, 0));
        W.cars[0].grip = 0.5f;
        run(1, idle);
        for (int i = 0; i < W.cars[0].nn; i++) W.cars[0].n[i].v = vadd(W.cars[0].n[i].v, vscale(W.cars[0].fwd, 100 / 3.6f));
        car_update_frame(&W.cars[0]);
        x0 = W.cars[0].pos.x;
        while (vdot(W.cars[0].vel, W.cars[0].fwd) > 0.3f) run(0.05f, brake);
        printf("  hatch 100-0 on snow: %.1f m\n", fabsf(W.cars[0].pos.x - x0));
        BETWEEN(fabsf(W.cars[0].pos.x - x0), 1.4f * dry, 90.0f);
        world_init(&W); W.ncars = 1;
        car_build_vehicle(&W.cars[0], VEH_HATCH, v3(0, hd->spawnH, -60), 3.14159f, v3(1, 0, 0));
        run(1, idle); run(4.0f, gas); report("hatch before turn");
        for (int i = 0; i < 3; i++) { run(1.0f, (Controls){0.4f, 0, 1.0f, 0}); report("  hatch turning"); }
        CHECK(W.cars[0].up.y > 0.9f && W.cars[0].damage < 1.0f && W.cars[0].pos.z > -40.0f, "the hatchback should corner flat and come round: up %.2f, z %.1f", W.cars[0].up.y, W.cars[0].pos.z);
        world_init(&W); W.ncars = 1;
        car_build_vehicle(&W.cars[0], VEH_HATCH, v3(-30, hd->spawnH, 0), 3.14159f, v3(1, 0, 0));
        run(1, idle);
        while (vdot(W.cars[0].vel, W.cars[0].fwd) * 3.6f < 50 && W.cars[0].pos.x > -64) run(0.05f, gas);
        report("hatch pre-impact");
        while (W.cars[0].pos.x > -68.0f && W.cars[0].pos.x < 0) run(0.05f, (Controls){0.3f, 0, 0, 0});
        run(2.0f, idle); report("hatch after wall @50");
        BETWEEN(W.cars[0].damage, 25.0f, 70.0f);
        CHECK(W.cars[0].pos.x > -71.0f && fabsf(kmh_of(&W.cars[0])) < 5.0f && !W.cars[0].exploded, "the wall should stop the hatchback: x %.1f", W.cars[0].pos.x);
        snapshot("/tmp/hatch_wall.ppm", &W.cars[0]);
    }
    // Buildings: hard hits breach walls and add up; past its strength a building collapses into a rubble mound.
    {
        const int kinds[3] = {BLD_HOUSE, BLD_WAREHOUSE, BLD_APARTMENT}, vehs[3] = {VEH_HATCH, VEH_SEMI, VEH_SEMI};
        const float kmh[3] = {140, 90, 100};
        const char *names[3] = {"hatch 140 km/h into a house", "semi 90 km/h into a warehouse", "semi 100 km/h into an apartment block"};
        for (int t = 0; t < 3; t++) {
            world_init(&W); W.ncars = 1;
            int done = 0;
            for (int b = 0; b < W.nbld && !done; b++) {
                Building *B = &W.bld[b];
                if (B->kind != kinds[t] || B->mx.z - B->mn.z < 4) continue;
                for (int sd = 0; sd < 2 && !done; sd++) {
                    float nx = sd ? -1.0f : 1.0f, x = sd ? B->mn.x - 7.0f : B->mx.x + 7.0f, z = 0.5f * (B->mn.z + B->mx.z);
                    if (world_point_solid(&W, v3(x, terrain_height(x, z) + 1, z)) || world_point_solid(&W, v3(x - nx * 3.5f, terrain_height(x, z) + 1, z))) continue;
                    car_build_vehicle(&W.cars[0], vehs[t], v3(x, terrain_height(x, z) + vehicle_def(vehs[t])->spawnH, z), nx > 0 ? 3.14159f : 0.0f, v3(1, 0, 0));
                    for (int i = 0; i < W.cars[0].nn; i++) W.cars[0].n[i].v = v3(-nx * kmh[t] / 3.6f, 0, 0);
                    run(4.0f, idle);
                    float cx = 0.5f * (B->mn.x + B->mx.x), cz = 0.5f * (B->mn.z + B->mx.z);
                    printf("%-38s damage %3.0f%% of %6.0f N s  %s  breaches %d  rubble %.1f m  car %4.1f km/h  expl=%d\n", names[t], 100 * B->damage / B->strength, B->strength,
                           B->collapsed ? "collapsed" : "standing ", W.nbev - B->collapsed, building_mound(&W, b, cx, cz), vlen(W.cars[0].vel) * 3.6f, W.cars[0].exploded);
                    CHECK(B->collapsed && B->damage >= B->strength && W.nbev - B->collapsed > 0, "%s: it should breach and then collapse", names[t]);
                    CHECK(building_mound(&W, b, cx, cz) > 0.4f && !W.cars[0].exploded, "%s: it should leave rubble, and the car should not explode", names[t]);
                    if (kinds[t] != BLD_WAREHOUSE) CHECK(vlen(W.cars[0].vel) * 3.6f < 20.0f, "%s: the building should stop the car", names[t]);
                    done = 1;
                }
            }
            CHECK(done, "%s: no such building to drive into", names[t]);
        }
    }
    for (int r = 0; r < NREGIONS; r++) {   // Traffic: 8 AI cars drive each region's junction grid for 90 s.
        const Region *R = region_get(r);
        int m = R->map;
        world_init(&W); W.ncars = 1;
        float px = R->ox - 30, pz = R->oz - 60;
        car_build(&W.cars[0], v3(px, terrain_height(px, pz) + CAR_SPAWN_H, pz), 0, v3(1, 0, 0));    // player parked out of the way
        W.cars[0].ctl = (Controls){0, 1, 0, 1};
        traffic_init(&W, 8, W.cars[0].pos);
        float dist[MAX_CARS] = {0}, stopped = 0, samples = 0;
        V3 last[MAX_CARS];
        for (int i = 0; i < W.ncars; i++) last[i] = W.cars[i].pos;
        for (int step = 0; step < 900; step++) {             // 0.1 s steps
            traffic_update(&W, 0.1f, W.cars[0].pos);
            int n = (int)(0.1f * SIM_HZ);
            for (int k = 0; k < n; k++) world_substep(&W, H);
            for (int i = 1; i < W.ncars; i++) {
                car_update_frame(&W.cars[i]); car_update_damage(&W.cars[i]);
                float d = vlen(vsub(W.cars[i].pos, last[i]));
                if (d < 20) dist[i] += d;                        // ignore respawn jumps
                last[i] = W.cars[i].pos;
                if (traffic_is_ai(i)) { samples++; if (vlen(W.cars[i].vel) < 0.5f) stopped++; }
            }
        }
        float total = 0; int moving = 0, wrecked = 0;
        for (int i = 1; i < W.ncars; i++) { total += dist[i]; if (dist[i] > 100) moving++; if (W.cars[i].damage > 20) wrecked++; }
        printf("traffic %-9s cars %d  moving %d  avg %.0f m in 90 s (%.0f km/h)  stopped %.0f%% of the time  respawns %d  damaged now %d\n",
               map_name(m), W.ncars - 1, moving, total / (W.ncars - 1), total / (W.ncars - 1) / 90 * 3.6f, 100 * stopped / samples, traffic_respawns(), wrecked);
        int why[4]; traffic_debug(why);
        printf("        respawn reasons: stuck %d, off route %d, flipped %d, damaged %d\n", why[0], why[1], why[2], why[3]);
        CHECK(W.ncars - 1 == 8 && moving >= 7, "traffic in %s: %d cars, %d of them getting anywhere", map_name(m), W.ncars - 1, moving);
        CHECK(total / (W.ncars - 1) > 150.0f && wrecked <= 1 && traffic_respawns() <= 3, "traffic in %s: average %.0f m, %d wrecked, %d respawns", map_name(m), total / (W.ncars - 1), wrecked, traffic_respawns());
        traffic_clear(&W);
    }
    {   // The long-nose semi: six wheels (tandem drive), 8.2 t.
        const VehicleDef *D = vehicle_def(VEH_SEMI);
        world_init(&W); W.ncars = 1;
        car_build_vehicle(&W.cars[0], VEH_SEMI, v3(-60, terrain_height(-60, 3.5f) + D->spawnH, 3.5f), 0, D->paint);
        printf("semi nodes / beams / tris / wheels: %d / %d / %d / %d\n", W.cars[0].nn, W.cars[0].nb, W.cars[0].nt, W.cars[0].nw);
        run(3, idle); report("semi settle 3s");
        check_parked("semi after settling");
        CHECK(W.cars[0].nw == 6, "the semi has six wheels, not %d", W.cars[0].nw);
        for (int i = 0; i < W.cars[0].nn; i++) W.cars[0].n[i].v = vadd(W.cars[0].n[i].v, v3(80 / 3.6f, 0, 0));
        car_update_frame(&W.cars[0]);
        float x0 = W.cars[0].pos.x; int k = 0;
        for (; k < 100 && vlen(W.cars[0].vel) > 0.3f; k++) run(0.1f, (Controls){0, 1, 0, 0});
        printf("  semi 80-0 braking distance: %.1f m, damage %.1f\n", W.cars[0].pos.x - x0, W.cars[0].damage);
        BETWEEN(W.cars[0].pos.x - x0, 30.0f, 65.0f);
        CHECK(W.cars[0].damage < 1.0f, "braking hard should not hurt the semi");
        world_init(&W); W.ncars = 1;
        car_build_vehicle(&W.cars[0], VEH_SEMI, v3(-50, terrain_height(-50, 0) + D->spawnH, 0), 3.14159f, D->paint);
        run(0.5f, idle);
        for (int i = 0; i < W.cars[0].nn; i++) W.cars[0].n[i].v = vadd(W.cars[0].n[i].v, v3(-60 / 3.6f, 0, 0));
        run(3, idle);
        printf("  semi into the wall at 60 km/h: damage %.0f%%, torn beams %d, glass %d/%d, exploded %d\n", W.cars[0].damage, W.cars[0].brokenBeams, W.cars[0].glassBrokenCount, W.cars[0].npanels, W.cars[0].exploded);
        BETWEEN(W.cars[0].damage, 15.0f, 60.0f);
        CHECK(!W.cars[0].exploded, "the semi should not explode against the wall");
    }
    {   // Airport: the parked airliners are soft bodies. Settled on their gear, they sleep; a pickup at
        // 100 km/h into an engine wakes one, stops dead, and dents and bends it without blowing up.
        world_init(&W);
        Airframe *A = &W.air[1];
        float g = terrain_height(W.planes[1].x, W.planes[1].z);
        printf("airliner: %d nodes, %d beams; settled nose %.2f m, tail %.2f m up; asleep %d\n", A->c.nn, A->c.nb,
               A->c.n[A->noseNode].p.y - g, A->c.n[A->tailNode].p.y - g, A->asleep);
        BETWEEN(A->c.n[A->noseNode].p.y - g, 2.5f, 3.5f);
        BETWEEN(A->c.n[A->tailNode].p.y - g, 3.8f, 5.2f);
        CHECK(A->asleep, "a parked airliner should be asleep");
        V3 e0 = A->c.n[A->eng[0][0][0]].p;
        W.ncars = 1;
        car_build_vehicle(&W.cars[0], VEH_PICKUP, v3(e0.x - 25, terrain_height(e0.x - 25, e0.z + 2) + CAR_SPAWN_H, e0.z + 2), 0, v3(.8f, .8f, .8f));
        for (int i = 0; i < W.cars[0].nn; i++) W.cars[0].n[i].v = v3(100 / 3.6f, 0, 0);
        car_update_frame(&W.cars[0]);
        run(4.0f, (Controls){0, 0, 0, 0});
        car_update_frame(&W.cars[0]); car_update_damage(&W.cars[0]);
        printf("airliner crash 100 km/h into an engine: truck %.1f km/h after, damage %.0f%%; airliner woke %d, deformed beams %d, engine pushed %.2f m, exploded %d\n",
               vlen(W.cars[0].vel) * 3.6f, W.cars[0].damage, !A->asleep, airframe_damaged_beams(A), vlen(vsub(A->c.n[A->eng[0][0][0]].p, e0)), A->c.exploded);
        CHECK(vlen(W.cars[0].vel) * 3.6f < 10.0f, "the engine should stop the truck");
        BETWEEN(W.cars[0].damage, 25.0f, 80.0f);
        BETWEEN(vlen(vsub(A->c.n[A->eng[0][0][0]].p, e0)), 0.2f, 3.0f);
        CHECK(!A->asleep && airframe_damaged_beams(A) > 0 && !A->c.exploded, "the airliner should wake, bend and hold together");
    }
    {   // Flying the airliner on the runway: full throttle, take-off flaps, rotate at 62 m/s, climb out;
        // then a steep dive into the bay, which should wreck it without the simulation blowing up.
        world_init(&W); W.ncars = 0;
        Airframe *A = &W.air[W.flyable];
        A->pilot = 1; A->thr = 1; A->flaps = 0.5f;
        float x0 = A->pos.x, liftoff = -1, vmax = 0;
        int t = 0;
        for (; t < (int)(40 * SIM_HZ); t++) {
            float pitch = asinf(A->fwd.y);
            A->pitch = A->airspeed > 62 ? fminf(fmaxf((0.14f - pitch) * 6.0f, -1), 1) : 0;
            world_substep(&W, H);
            if (liftoff < 0 && A->agl > 2.0f) liftoff = A->pos.x - x0;
            if (A->airspeed > vmax) vmax = A->airspeed;
        }
        printf("airliner flight: lift-off after %.0f m; 40 s in: %.0f m up, %.0f m/s, climbing %.1f m/s, bent beams %d, wrecked %d, blew up %d\n",
               liftoff, A->pos.y, A->airspeed, A->vel.y, airframe_damaged_beams(A), A->wrecked, A->blown);
        BETWEEN(liftoff, 300.0f, 900.0f);            // m of runway
        CHECK(A->pos.y > 150.0f && A->airspeed > 60.0f && A->vel.y > 0 && !A->wrecked && airframe_damaged_beams(A) < 10, "the airliner should climb out cleanly");
        CHECK(!A->blown, "rolling down the runway past 120 kt is not a crash");
        for (t = 0; t < (int)(25 * SIM_HZ) && !A->c.exploded; t++) {
            float pitch = asinf(A->fwd.y);
            A->thr = 0.3f; A->pitch = fminf(fmaxf((-0.9f - pitch) * 6.0f, -1), 1);
            world_substep(&W, H);
        }
        printf("airliner steep dive: wrecked %d, snapped beams %d, speed now %.1f m/s, lowest point %.1f m, exploded %d, blew up %d\n",
               A->wrecked, A->nbroken, A->airspeed, A->c.bmin.y, A->c.exploded, A->blown);
        CHECK(A->wrecked && A->nbroken > 20 && !A->c.exploded, "a steep dive should wreck it without the simulation blowing up");
        CHECK(A->blown, "diving in at well over 120 kt should set the fuel off");
    }
    {   // Over 120 kt, hitting something sets the fuel off; landing doesn't, nor does a hit below 120 kt.
        // A firm landing at 135 kt: dropped from 1.5 m, sinking 2 m/s, flaps out, nose up a little.
        world_init(&W); W.ncars = 0;
        Airframe *A = &W.air[W.flyable];
        A->pilot = 1; A->thr = 0.15f; A->flaps = 1;
        V3 f = A->fwd;
        for (int i = 0; i < A->c.nn; i++) { A->c.n[i].p.y += 1.5f; A->c.n[i].v = vadd(vscale(f, 69.5f), v3(0, -2.0f, 0)); }
        A->velLag = vadd(vscale(f, 69.5f), v3(0, -2.0f, 0)); A->lagT = 1;      // flying in, not dropped from rest
        float sinkMax = 0;
        for (int t = 0; t < (int)(8 * SIM_HZ); t++) {
            A->pitch = fminf(fmaxf((0.10f - asinf(A->fwd.y)) * 6.0f, -1), 1); A->brake = t > SIM_HZ * 3 ? 1 : 0;
            world_substep(&W, H);
            if (!A->onGround) sinkMax = fmaxf(sinkMax, -A->vel.y);
        }
        printf("airliner landing at 135 kt, sinking up to %.1f m/s: blew up %d, wrecked %d, bent beams %d, %.0f kt now\n", sinkMax, A->blown, A->wrecked, airframe_damaged_beams(A), A->airspeed * 1.944f);
        CHECK(!A->blown && !A->wrecked && !A->brokenUp, "a firm landing at 135 kt is not a crash");
        // A belly flop at 135 kt: dropped flat from 2 m, sinking 9 m/s. It breaks up; it does not go up.
        world_init(&W); W.ncars = 0;
        A = &W.air[W.flyable]; A->pilot = 1; A->thr = 0;
        f = A->fwd;
        for (int i = 0; i < A->c.nn; i++) { A->c.n[i].p.y += 2.0f; A->c.n[i].v = vadd(vscale(f, 69.5f), v3(0, -9.0f, 0)); }
        A->velLag = vadd(vscale(f, 69.5f), v3(0, -9.0f, 0)); A->lagT = 1;
        for (int t = 0; t < (int)(5 * SIM_HZ); t++) { A->pitch = 0; world_substep(&W, H); }
        printf("airliner belly flop at 135 kt, 9 m/s down: blew up %d, wrecked %d, broke up %d into %d pieces, damaged beams %d\n", A->blown, A->wrecked, A->brokenUp, airframe_pieces(A), airframe_damaged_beams(A));
        CHECK(!A->blown && airframe_damaged_beams(A) > 0, "a belly flop should break it, not blow it up");
        CHECK(A->brokenUp && airframe_pieces(A) >= 3 && airframe_pieces(A) <= 4, "a belly flop should break the hull into three or four pieces");
        {   // Diving past 280 kt from high up (level flight tops out near 260): it comes apart in the air, in four pieces.
            world_init(&W); W.ncars = 0;
            A = &W.air[W.flyable]; A->pilot = 1; A->thr = 1;
            // Pitched 40 degrees nose down about its centre, doing 230 kt along the nose.
            float ca = cosf(-0.7f), sa = sinf(-0.7f);
            V3 f0 = A->fwd, o = A->pos, d = vadd(vscale(f0, ca), vscale(v3(0, 1, 0), sa));
            for (int i = 0; i < A->c.nn; i++) {
                V3 r = vsub(A->c.n[i].p, o);
                float along = vdot(r, f0), upr = r.y;
                V3 side = vsub(r, vadd(vscale(f0, along), v3(0, upr, 0)));
                V3 rr = vadd(side, vadd(vscale(f0, along * ca - upr * sa), v3(0, along * sa + upr * ca, 0)));
                A->c.n[i].p = vadd(vadd(o, rr), v3(0, 2500.0f, 0)); A->c.n[i].v = vscale(d, 118.0f);
            }
            A->velLag = vscale(d, 118.0f); A->lagT = 1;
            float when = -1, vmax2 = 0, upNow = 0, vAt = 0;
            for (int t = 0; t < (int)(12 * SIM_HZ) && !A->c.exploded; t++) {
                A->pitch = fminf(fmaxf((-0.7f - asinf(A->fwd.y)) * 2.0f, -1), 1);
                world_substep(&W, H);
                vmax2 = fmaxf(vmax2, A->airspeed);
                if (A->brokenUp && when < 0) { when = t / (float)SIM_HZ; upNow = A->agl; vAt = A->airspeed; }
            }
            printf("airliner overspeed dive: broke up %d after %.1f s at %.0f kt, %.0f m up, top %.0f kt, %d pieces, exploded %d\n", A->brokenUp, when, vAt * 1.944f, upNow, vmax2 * 1.944f, airframe_pieces(A), A->c.exploded);
            CHECK(A->brokenUp && vAt > AC_VNE && when > 1.0f && upNow > 500.0f && airframe_pieces(A) == 4 && !A->c.exploded, "past 280 kt in a dive the airliner should come apart in the air, in four pieces");
        }
        // Rolling into a fuel truck parked across the runway at 130 kt and at 100 kt, and at 130 kt
        // into one parked under the wing.
        const float kt[3] = {130, 100, 130};
        for (int k = 0; k < 3; k++) {
            world_init(&W); W.ncars = 1;
            A = &W.air[W.flyable]; A->pilot = 1; A->thr = 0.5f;
            f = A->fwd;
            V3 at = vadd(vadd(A->pos, vscale(f, 90)), vscale(A->right, k == 2 ? 14.0f : 0.0f));
            const VehicleDef *D = vehicle_def(VEH_FUELTRUCK);
            car_build_vehicle(&W.cars[0], VEH_FUELTRUCK, v3(at.x, terrain_height(at.x, at.z) + D->spawnH, at.z), atan2f(f.x, f.z), D->paint);
            for (int i = 0; i < A->c.nn; i++) A->c.n[i].v = vscale(f, kt[k] / 1.944f);
            int t = 0;
            for (; t < (int)(4 * SIM_HZ) && !A->blown; t++) { A->pitch = 0; world_substep(&W, H); }
            printf("airliner into a fuel truck %s at %.0f kt: blew up %d after %.2f s, truck damage %.0f%%, snapped beams %d\n", k == 2 ? "under the wing" : "ahead", kt[k], A->blown, t / SIM_HZ, (car_update_damage(&W.cars[0]), W.cars[0].damage), A->nbroken);
            CHECK(A->blown == (k == 0), "into a truck %s at %.0f kt it should %s", k == 2 ? "under the wing" : "ahead", kt[k], k == 0 ? "blow up" : "not blow up");
        }
    }
    {   // The helicopter on the pad: spool up, lift off at ~70% collective, settle into a hover, fly
        // forward with the stick down, then let go (it slows and lets itself down). Separately: fly it
        // at the control tower (the blades strike and it falls), and land at increasing sink rates.
        world_init(&W); W.ncars = 0;
        Airframe *A = &W.air[W.heli];
        float M = 0; for (int i = 0; i < A->c.nn; i++) M += A->c.n[i].m;
        printf("helicopter: %d nodes, %d beams, %.0f kg; asleep on the pad %d\n", A->c.nn, A->c.nb, M, A->asleep);
        BETWEEN(M, 1700.0f, 2300.0f);
        CHECK(A->asleep, "the parked helicopter should be asleep");
        A->pilot = 1;
        for (int t = 0; t < (int)(8 * SIM_HZ); t++) world_substep(&W, H);
        float rpm = A->rpm;
        for (int t = 0; t < (int)(8 * SIM_HZ); t++) { A->thr = A->agl < 20 ? 0.72f : 0.52f; world_substep(&W, H); }
        for (int t = 0; t < (int)(8 * SIM_HZ); t++) { A->thr = fminf(fmaxf(A->thr - A->vel.y * 1.5f * H, 0), 1); world_substep(&W, H); }
        printf("helicopter hover: rotor %.0f%% after spool-up; %.1f m up, collective %.0f%%, drifting %.1f m/s, vertical %.2f m/s\n",
               100 * rpm, A->agl, 100 * A->thr, sqrtf(A->vel.x * A->vel.x + A->vel.z * A->vel.z), A->vel.y);
        BETWEEN(rpm, 0.95f, 1.05f);
        BETWEEN(A->agl, 10.0f, 40.0f);
        CHECK(sqrtf(A->vel.x * A->vel.x + A->vel.z * A->vel.z) < 3.0f && fabsf(A->vel.y) < 0.5f, "it should hold a hover");
        A->pitch = -1;
        for (int t = 0; t < (int)(20 * SIM_HZ); t++) { A->thr = fminf(fmaxf(A->thr - A->vel.y * 1.5f * H, 0), 1); world_substep(&W, H); }
        printf("helicopter forward 20 s: %.0f kt, nose %.0f deg, %.1f m up, collective %.0f%%\n", A->airspeed * 1.944f, asinf(A->fwd.y) * 57.3f, A->agl, 100 * A->thr);
        CHECK(A->airspeed * 1.944f > 60.0f && A->agl > 8.0f, "stick forward should fly it away: %.0f kt, %.0f m", A->airspeed * 1.944f, A->agl);
        A->pitch = 0; A->pilot = 0;
        int t = 0;
        for (; t < (int)(60 * SIM_HZ) && !A->onGround; t++) world_substep(&W, H);
        printf("helicopter let go: down after %.0f s at %.1f m/s, damaged beams %d, rotor broken %d\n", t / SIM_HZ, A->vel.y, airframe_damaged_beams(A), A->rotorBroken);
        CHECK(A->onGround && t / SIM_HZ < 40.0f && fabsf(A->vel.y) < 3.0f && airframe_damaged_beams(A) < 5 && !A->rotorBroken, "let go, it should let itself down gently");

        world_init(&W); W.ncars = 0;
        A = &W.air[W.heli]; A->pilot = 1;
        for (t = 0; t < (int)(8 * SIM_HZ); t++) world_substep(&W, H);
        A->thr = 0.62f;
        for (t = 0; t < (int)(6 * SIM_HZ); t++) world_substep(&W, H);
        for (t = 0; t < (int)(12 * SIM_HZ) && !A->rotorBroken; t++) {
            float e = atan2f(59 + region_get(REG_AIRPORT)->oz - A->pos.z, 119 + region_get(REG_AIRPORT)->ox - A->pos.x) - atan2f(A->fwd.z, A->fwd.x);
            while (e > 3.14159f) e -= 6.28318f;
            while (e < -3.14159f) e += 6.28318f;
            A->yaw = fminf(fmaxf(e * 2, -1), 1); A->pitch = fabsf(e) < 0.2f ? -0.6f : 0;
            A->thr = fminf(fmaxf(A->thr + ((A->pos.y < 25 ? 0.5f : -0.5f) - A->vel.y) * 1.5f * H, 0), 1);
            world_substep(&W, H);
        }
        float hitY = A->agl;
        for (t = 0; t < (int)(8 * SIM_HZ); t++) world_substep(&W, H);
        printf("helicopter into the tower: rotor strike %d at %.0f m; fell, now %.1f m up, snapped beams %d, exploded %d\n", A->rotorBroken, hitY, A->agl, A->nbroken, A->c.exploded);
        CHECK(A->rotorBroken && hitY > 5.0f && A->agl < 3.0f && !A->c.exploded, "hitting the tower should break the rotor and drop it");
        const float sink[3] = {2.0f, 4.0f, 7.0f};
        int deformed[3];
        for (int k = 0; k < 3; k++) {
            world_init(&W); W.ncars = 0;
            A = &W.air[W.heli]; A->asleep = 0;
            for (int i = 0; i < A->c.nn; i++) { A->c.n[i].p.y += 0.6f; A->c.n[i].v.y = -sink[k]; }
            for (t = 0; t < (int)(3 * SIM_HZ); t++) world_substep(&W, H);
            printf("helicopter landing at %.0f m/s: deformed beams %d, snapped %d\n", sink[k], airframe_damaged_beams(A), A->nbroken);
            deformed[k] = airframe_damaged_beams(A);
            CHECK(A->nbroken < 10 && (k > 0 || (A->nbroken == 0 && deformed[0] < 15)), "landing at %.0f m/s broke too much", sink[k]);
        }
        CHECK(deformed[2] > deformed[0], "a harder landing should bend more");
    }
    {   // Rebuilding: knock a building down, park a car on the rubble, stand it back up.
        world_init(&W); W.ncars = 1;
        int b = -1;
        for (int i = 0; i < W.nbld && b < 0; i++) if (W.bld[i].kind == BLD_HOUSE) b = i;
        Building *B = &W.bld[b];
        float cx = 0.5f * (B->mn.x + B->mx.x), cz = 0.5f * (B->mn.z + B->mx.z), g0 = terrain_height(cx, cz);
        B->damage = B->strength * 1.1f;
        car_build_vehicle(&W.cars[0], VEH_HATCH, v3(-30, vehicle_def(VEH_HATCH)->spawnH, 0), 0, v3(1, 0, 0));
        run(6.0f, idle);
        float gm = terrain_height(cx, cz);
        car_build_vehicle(&W.cars[0], VEH_HATCH, v3(cx, gm + vehicle_def(VEH_HATCH)->spawnH + 0.3f, cz), 0, v3(1, 0, 0));
        run(2.0f, idle);
        int down = W.bldDown, n = world_reset_buildings(&W);
        run(3.0f, idle);
        V3 p = W.cars[0].pos;
        int inside = p.x > B->mn.x && p.x < B->mx.x && p.z > B->mn.z && p.z < B->mx.z;
        printf("rebuild: %d down, %d rebuilt; mound %.1f m -> %.1f m; standing %d, solid %d; car on the pile moved out %d, damage %.0f%%\n",
               down, n, gm - g0, terrain_height(cx, cz) - g0, !B->collapsed, world_point_solid(&W, v3(cx, B->ground + 1, cz)), !inside, W.cars[0].damage);
        CHECK(down == 1 && n == 1 && gm - g0 > 0.4f && fabsf(terrain_height(cx, cz) - g0) < 0.05f, "rebuilding should clear the rubble");
        CHECK(!B->collapsed && world_point_solid(&W, v3(cx, B->ground + 1, cz)) && !inside && W.cars[0].damage < 5.0f, "the building should stand again and the car be moved out unhurt");
    }
    {   // Rubber ducks: hidden in every region, and found by touching one.
        for (int r = 0; r < NREGIONS; r++) {
            int m = region_get(r)->map;
            world_init(&W); W.ncars = 1;
            int roof = 0, water = 0, solid = 0, nd = 0;
            for (int i = 0; i < W.nduck; i++) {
                if (region_at(W.duck[i].p.x, W.duck[i].p.z) != r) continue;
                nd++; roof += W.duck[i].bld >= 0; water += W.duck[i].water; solid += world_point_solid(&W, vadd(W.duck[i].p, v3(0, 0.2f, 0)));
            }
            int gi = -1;
            for (int i = 0; i < W.nduck && gi < 0; i++) {     // a ground duck with a clear run-up from the west
                V3 d = W.duck[i].p; int clear = W.duck[i].bld < 0 && !W.duck[i].water && region_at(d.x, d.z) == r;
                for (float x = -8; x <= 0 && clear; x += 0.5f) for (float dz = -1.2f; dz <= 1.2f; dz += 0.6f) if (world_point_solid(&W, v3(d.x + x, terrain_height(d.x + x, d.z + dz) + 1.0f, d.z + dz))) clear = 0;
                if (clear) gi = i;
            }
            V3 q = W.duck[gi].p;
            car_build_vehicle(&W.cars[0], VEH_HATCH, v3(q.x - 6, q.y + vehicle_def(VEH_HATCH)->spawnH + 0.2f, q.z), 0, v3(1, 0, 0));
            int before = duck_near(&W, &W.cars[0]), got = -1;
            for (int k = 0; k < 60 && got < 0; k++) { run(0.05f, (Controls){0.5f, 0, 0, 0}); got = duck_near(&W, &W.cars[0]); }
            W.duck[gi].found = got == gi;                   // the player presses Y
            int after = duck_near(&W, &W.cars[0]);
            printf("ducks on %-8s %d (%d on roofs, %d afloat, %d inside something); drove up to #%d: in reach %d (not before %d), gone once collected %d\n",
                   map_name(m), nd, roof, water, solid, gi, got == gi, before < 0, after != gi);
            CHECK(nd == 10 && solid == 0, "%s: %d ducks, %d inside something", map_name(m), nd, solid);
            CHECK(!R_AIRFIELD(r) || water > 0, "%s: some ducks should be afloat", map_name(m));
            CHECK(got == gi && before < 0 && after != gi, "%s: a duck should come into reach, and go once collected", map_name(m));
        }
    }
    {   // Roof ducks: every one sits on a low roof, and driving into the building shakes it down to the ground.
        int roofs = 0, shaken = 0, low = 0;
        for (int i = 0; i < 40; i++) {
            world_init(&W); W.ncars = 1;
            if (i >= W.nduck || W.duck[i].bld < 0) continue;
            roofs++;
            const Building *B = &W.bld[W.duck[i].bld];
            low += B->mx.y - B->ground <= 9.0f;
            for (int sd = 0; sd < 4; sd++) {              // a wall with a clear run-up: from +x, -x, +z, -z
                float cx = 0.5f * (B->mn.x + B->mx.x), cz = 0.5f * (B->mn.z + B->mx.z);
                V3 dir = sd == 0 ? v3(-1, 0, 0) : sd == 1 ? v3(1, 0, 0) : sd == 2 ? v3(0, 0, -1) : v3(0, 0, 1);
                V3 wall = sd == 0 ? v3(B->mx.x, 0, cz) : sd == 1 ? v3(B->mn.x, 0, cz) : sd == 2 ? v3(cx, 0, B->mx.z) : v3(cx, 0, B->mn.z);
                V3 start = vsub(wall, vscale(dir, 14.0f));
                int clear = 1;
                for (float d = 1.0f; d < 13.5f && clear; d += 0.5f)
                    for (float o = -1.2f; o <= 1.2f && clear; o += 0.6f) {
                        V3 q = vadd(vsub(wall, vscale(dir, d)), v3(dir.z * o, 0, -dir.x * o));
                        if (world_point_solid(&W, v3(q.x, terrain_height(q.x, q.z) + 1.0f, q.z))) clear = 0;
                    }
                if (!clear) continue;
                const VehicleDef *hd = vehicle_def(VEH_HATCH);
                car_build_vehicle(&W.cars[0], VEH_HATCH, v3(start.x, terrain_height(start.x, start.z) + hd->spawnH, start.z), -atan2f(dir.z, dir.x), v3(1, 0, 0));
                for (int k = 0; k < W.cars[0].nn; k++) W.cars[0].n[k].v = vscale(dir, 30 / 3.6f);
                run(2.5f, (Controls){0.3f, 0, 0, 0});
                V3 q = W.duck[i].p;
                if (W.duck[i].bld < 0 && fabsf(q.y - terrain_height(q.x, q.z)) < 0.05f) shaken++;
                break;
            }
        }
        printf("roof ducks: %d, on roofs of 9 m or less %d, shaken down by a 30 km/h hit %d\n", roofs, low, shaken);
        CHECK(roofs > 0 && low == roofs, "roof ducks should only be on low roofs (%d of %d)", low, roofs);
        CHECK(shaken == roofs, "a hit on the wall should shake every roof duck down (%d of %d)", shaken, roofs);
    }
    {   // The generated map: buildings and trees exist and the test routes above are clear of them.
        world_init(&W);
        printf("world: %d buildings, %d trees, %d aircraft, %d ducks\n", W.nbld, W.ntree, W.nplanes, W.nduck);
        CHECK(W.nbld > 500 && W.ntree > 3000 && W.nplanes >= 10 && W.nduck == 40, "the world is missing things");
        CHECK(W.flyable >= 0 && W.heli >= 0, "there should be an airliner and a helicopter to fly");
    }
    snapshot("/tmp/tbone_striker.ppm", &W.cars[0]);
    // A damaged car has less drive: the same pickup, full throttle for 5 s from rest, at pinned damage levels.
    printf("engine vs damage (pickup, 5 s flat out):");
    static const float DMG[] = {0, 15, 30, 50, 60, 70, 90};
    float spd[7];
    for (int k = 0; k < 7; k++) {
        world_init(&W);
        W.ncars = 1;
        car_build_vehicle(&W.cars[0], VEH_PICKUP, v3(-20, CAR_SPAWN_H, 3.5f), 0, v3(0.8f, 0.8f, 0.8f));
        for (int i = 0; i < (int)(1.0f * SIM_HZ); i++) world_substep(&W, H);         // settle
        W.cars[0].damage = DMG[k];
        for (int i = 0; i < (int)(5.0f * SIM_HZ); i++) { W.cars[0].ctl = (Controls){1, 0, 0, 0}; world_substep(&W, H); }
        car_update_frame(&W.cars[0]);
        printf("  %.0f%% -> %.0f km/h (engine %.0f%%)", DMG[k], 3.6f * vlen(W.cars[0].vel), 100 * car_engine_health(&(Car){.damage = DMG[k]}));
        spd[k] = 3.6f * vlen(W.cars[0].vel);
    }
    printf("\n");
    BETWEEN(spd[0], 85.0f, 120.0f);
    CHECK(fabsf(spd[1] - spd[0]) < 3.0f, "15%% damage should cost nothing: %.0f vs %.0f km/h", spd[1], spd[0]);
    for (int k = 2; k < 7; k++) CHECK(spd[k] <= spd[k - 1] + 1.0f, "more damage should never mean more speed (%.0f%%)", DMG[k]);
    CHECK(spd[3] < 0.5f * spd[0] && spd[5] < 1.0f && spd[6] < 1.0f, "half wrecked should crawl, 70%% and over not move: %.0f, %.0f, %.0f km/h", spd[3], spd[5], spd[6]);

    // The police SUV: sits on its wheels undamaged, pulls hard, and its siren flag starts off.
    {
        const VehicleDef *D = vehicle_def(VEH_POLICE);
        world_init(&W);
        W.ncars = 1;
        car_build_vehicle(&W.cars[0], VEH_POLICE, v3(-20, D->spawnH, 3.5f), 0, D->paint);
        int sirenOff = !W.cars[0].siren;
        for (int i = 0; i < (int)(2.0f * SIM_HZ); i++) world_substep(&W, H);
        car_update_frame(&W.cars[0]);
        float low = 1e9f;
        for (int i = 0; i < W.cars[0].nBody; i++) low = fminf(low, W.cars[0].n[i].p.y - terrain_height(W.cars[0].n[i].p.x, W.cars[0].n[i].p.z));
        float dmg0 = W.cars[0].damage, rest = vlen(W.cars[0].vel);
        for (int i = 0; i < (int)(6.0f * SIM_HZ); i++) { W.cars[0].ctl = (Controls){1, 0, 0, 0}; world_substep(&W, H); }
        car_update_frame(&W.cars[0]);
        printf("police SUV: siren off at build %d, settled at %.2f m/s with %.0f%% damage, floor %.2f m up, 6 s flat out -> %.0f km/h (damage %.0f%%)\n",
               sirenOff, rest, dmg0, low, 3.6f * vlen(W.cars[0].vel), W.cars[0].damage);
        CHECK(sirenOff && rest < 0.2f && dmg0 < 0.5f, "the police SUV should start quiet, at rest and undamaged");
        BETWEEN(low, 0.12f, 0.3f);
        CHECK(3.6f * vlen(W.cars[0].vel) > 70.0f && W.cars[0].damage < 1.0f, "the police SUV should pull hard");
    }

pursuit:
    // A pursuit: the player sits parked on a street; the patrol cars must find their way there with sirens on,
    // and switch them off again when it is called off. Then the same with the player driving away.
    for (int run = 0; run < 2; run++) {
        world_init(&W);
        W.ncars = 1;
        const VehicleDef *hd = vehicle_def(VEH_HATCH);
        car_build_vehicle(&W.cars[0], VEH_HATCH, v3(-38, terrain_height(-38, 72) + hd->spawnH, 72), 3.14159f * 0.5f, v3(1, 0, 0));
        traffic_init(&W, 11, W.cars[0].pos);
        int npol = 0; for (int i = 1; i < W.ncars; i++) npol += traffic_is_police(i);
        for (int f = 0; f < 120; f++) { traffic_update(&W, 1 / 60.0f, W.cars[0].pos); for (int i = 0; i < 20; i++) world_substep(&W, H); }
        float d0 = traffic_police_dist(&W, W.cars[0].pos), best = 1e9f, tNear = -1, close = 0; int sirens = 0;
        traffic_pursue(&W, 1);
        for (int f = 0; f < 60 * 60; f++) {
            W.cars[0].ctl = run ? (Controls){0.35f, 0, 0, 0} : (Controls){0, 1, 0, 1};
            traffic_update(&W, 1 / 60.0f, W.cars[0].pos);
            for (int i = 0; i < 20; i++) world_substep(&W, H);
            for (int i = 0; i < W.ncars; i++) { car_update_frame(&W.cars[i]); car_update_damage(&W.cars[i]); }
            float d = traffic_police_dist(&W, W.cars[0].pos);
            if (d < best) best = d;
            if (d < 15.0f) { close += 1 / 60.0f; if (tNear < 0) tNear = f / 60.0f; }
            if (f == 30) for (int i = 1; i < W.ncars; i++) sirens += W.cars[i].siren;
            if (!run && tNear >= 0 && f / 60.0f > tNear + 5) break;
        }
        traffic_pursue(&W, 0);
        int after = 0; for (int i = 1; i < W.ncars; i++) after += W.cars[i].siren;
        printf("pursuit (%s): %d patrol cars, nearest %.0f m before; sirens on %d; first within 15 m after %.0f s (closest %.0f m, close for %.0f s); respawns %d; sirens after calling off %d; player damage %.0f%%\n",
               run ? "player driving off" : "player parked", npol, d0, sirens, tNear, best, close, traffic_respawns(), after, W.cars[0].damage);
        CHECK(npol >= 1 && sirens == npol && after == 0, "pursuit: %d patrol cars, %d sirens on, %d left on afterwards", npol, sirens, after);
        if (!run) CHECK(tNear >= 0 && tNear < 30.0f && W.cars[0].damage < 20.0f, "pursuit: the patrol should reach a parked player without ramming hard");
        traffic_clear(&W);
    }
    {   // Fuel: it goes with the throttle, an empty tank gives no drive, and the AI never runs dry.
        world_init(&W); W.ncars = 1;
        const VehicleDef *hd = vehicle_def(VEH_HATCH);
        car_build_vehicle(&W.cars[0], VEH_HATCH, v3(-30, hd->spawnH, -60), 0, v3(1, 0, 0));
        float f0 = W.cars[0].fuel;
        run(10.0f, (Controls){1, 0, 0, 0});
        float used = f0 - W.cars[0].fuel, want = 10.0f / hd->tankSecs;
        car_build_vehicle(&W.cars[0], VEH_HATCH, v3(-30, hd->spawnH, -60), 0, v3(1, 0, 0));
        W.cars[0].fuel = 0;
        run(1.0f, (Controls){0, 0, 0, 0});
        run(5.0f, (Controls){1, 0, 0, 0});
        car_update_frame(&W.cars[0]);
        float dry = vlen(W.cars[0].vel) * 3.6f;
        printf("fuel: full tank at build %.2f; 10 s flat out used %.1f%% (expected %.1f%%); empty tank, 5 s flat out -> %.1f km/h\n", f0, 100 * used, 100 * want, dry);
        CHECK(f0 == 1.0f && fabsf(used - want) < 0.2f * want, "fuel should burn with the throttle (used %.3f, expected %.3f)", used, want);
        CHECK(dry < 1.0f, "an empty tank should give no drive (%.1f km/h)", dry);
        for (int t = 0; t < VEH_COUNT; t++) CHECK(vehicle_def(t)->tankSecs > 120.0f, "%s: no tank", vehicle_def(t)->name);
        CHECK(vehicle_def(VEH_PICKUP)->electric, "the pickup is electric");
    }
    {   // Aircraft fuel: the airliner burns it at full throttle and gets no thrust when dry; a dry
        // helicopter's rotor will not spool up.
        world_init(&W); W.ncars = 0;
        Airframe *A = &W.air[W.flyable];
        A->pilot = 1; A->thr = 1; A->brake = 1;
        for (int t = 0; t < (int)(10 * SIM_HZ); t++) world_substep(&W, H);
        float used = 1.0f - A->fuel;
        world_init(&W); W.ncars = 0;
        A = &W.air[W.flyable];
        A->pilot = 1; A->thr = 1; A->fuel = 0;
        float x0 = A->pos.x;
        for (int t = 0; t < (int)(8 * SIM_HZ); t++) world_substep(&W, H);
        float rolled = fabsf(A->pos.x - x0);
        world_init(&W); W.ncars = 0;
        Airframe *Hc = &W.air[W.heli];
        Hc->pilot = 1; Hc->fuel = 0;
        for (int t = 0; t < (int)(5 * SIM_HZ); t++) world_substep(&W, H);
        printf("aircraft fuel: airliner 10 s at full throttle used %.2f%% (expected %.2f%%); dry, 8 s at full throttle it rolled %.1f m; dry helicopter rotor %.0f%%\n",
               100 * used, 100 * 10.0f / 1200.0f, rolled, 100 * Hc->rpm);
        CHECK(fabsf(used - 10.0f / 1200.0f) < 0.002f, "the airliner should burn fuel at full throttle (used %.4f)", used);
        CHECK(rolled < 2.0f, "a dry airliner should get no thrust (rolled %.1f m)", rolled);
        CHECK(Hc->rpm < 0.01f, "a dry helicopter's rotor should not spool up (%.2f)", Hc->rpm);
    }
    {   // Filling stations: a nudge leaves a pump standing, a knock smashes it, a hard hit blows the station up.
        const int st = 2;                                       // the town's
        V3 pump = station_part_pos(st, 1);                      // west island, east pump
        float res[3]; unsigned gone[3]; int blown[3];
        const float kmh[3] = {8, 22, 50};
        for (int k = 0; k < 3; k++) {
            world_init(&W); W.ncars = 1;
            const VehicleDef *D = vehicle_def(VEH_HATCH);
            float x0 = pump.x - 9.0f;
            car_build_vehicle(&W.cars[0], VEH_HATCH, v3(x0, terrain_height(x0, pump.z) + D->spawnH, pump.z), 0, v3(.5f, .5f, .5f));
            run(0.5f, (Controls){0, 0, 0, 1});
            for (int i = 0; i < W.cars[0].nn; i++) W.cars[0].n[i].v = v3(kmh[k] / 3.6f, 0, 0);
            // A parked car in the next lane, beside the same island, and one out on the highway well away.
            W.ncars = 3;
            float nx = STATION_X[st] - ST_ISLAND_DX, nz = ST_ISLAND_Z + 3.5f, fx = STATION_X[st] - 60.0f;
            car_build_vehicle(&W.cars[1], VEH_PICKUP, v3(nx, terrain_height(nx, nz) + vehicle_def(VEH_PICKUP)->spawnH, nz), 0, v3(.5f, .5f, .5f));
            car_build_vehicle(&W.cars[2], VEH_PICKUP, v3(fx, terrain_height(fx, -3.5f) + vehicle_def(VEH_PICKUP)->spawnH, -3.5f), 0, v3(.5f, .5f, .5f));
            for (int c = 1; c < 3; c++) W.cars[c].ctl = (Controls){0, 0.6f, 0, 1};
            run(0.2f, (Controls){0, 0, 0, 0});
            V3 far0 = W.cars[2].pos;
            run(3.0f, (Controls){0, 0, 0, 0});
            for (int c = 0; c < 3; c++) { car_update_frame(&W.cars[c]); car_update_damage(&W.cars[c]); }
            gone[k] = W.stn[st].gone; blown[k] = W.stn[st].blown; res[k] = W.cars[1].damage;
            if (k == 2) {
                int dead = 0, parts = 0, kiosk = -1;
                for (int b = 0; b < W.nbox; b++) if (W.box[b].stn == st + 1) { parts++; dead += W.box[b].dead; }
                for (int b = 0; b < W.nbld; b++) if (W.bld[b].kind == BLD_KIOSK && fabsf(0.5f * (W.bld[b].mn.x + W.bld[b].mx.x) - STATION_X[st]) < ST_HALF) kiosk = b;
                CHECK(parts == STN_PARTS && dead == parts, "a blown station should lose all its parts (%d of %d)", dead, parts);
                CHECK(kiosk >= 0 && W.bld[kiosk].collapsed, "a blown station's shop should come down");
                CHECK(W.cars[1].damage > 5.0f, "the blast should wreck a car beside the pumps (damage %.1f%%)", W.cars[1].damage);
                CHECK(vlen(vsub(W.cars[2].pos, far0)) < 0.5f && W.cars[2].damage < 1.0f, "the blast should not reach a car 60 m off (moved %.2f m, %.1f%%)", vlen(vsub(W.cars[2].pos, far0)), W.cars[2].damage);
                CHECK(W.stn[st].blownByPlayer, "the player's car set it off");
                for (int other = 0; other < NSTATIONS; other++) if (other != st) CHECK(!W.stn[other].blown && !W.stn[other].gone, "station %d should be untouched", other);
                int n = world_reset_buildings(&W);
                int live = 0;
                for (int b = 0; b < W.nbox; b++) if (W.box[b].stn == st + 1) live += !W.box[b].dead;
                CHECK(n >= 2 && !W.stn[st].blown && !W.stn[st].gone && live == STN_PARTS && !W.bld[kiosk].collapsed, "U should rebuild the station (%d parts standing)", live);
            }
        }
        printf("stations: hatchback into a pump at 8 km/h: parts gone %x, blown %d; at 22 km/h: %x, %d; at 50 km/h: %x, %d (car by the pumps %.0f%% damaged)\n",
               gone[0], blown[0], gone[1], blown[1], gone[2], blown[2], res[2]);
        CHECK(!gone[0] && !blown[0], "a nudge should leave the pump standing");
        CHECK((gone[1] & 15u) && !blown[1], "a knock at 22 km/h should smash the pump, not blow the station");
        CHECK(blown[2] && gone[2] == (1u << STN_PARTS) - 1, "a hit at 50 km/h should blow the station up");
        CHECK(res[0] < 1.0f && res[1] < 1.0f, "a car by the pumps should be unhurt unless the station blows");
    }
    return check_summary("physics");
}
