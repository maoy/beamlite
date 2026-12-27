// Drawing a frame: the sun's shadow map, the world into the HDR buffer, then the grade and the HUD.
#include "game/draw.h"
#include "core/clock.h"
#include "core/util.h"
#include "gfx/aircraft_draw.h"
#include "gfx/car_draw.h"
#include "gfx/stations.h"
#include "gfx/car_lights.h"
#include "gfx/city.h"
#include "gfx/crash_fx.h"
#include "gfx/destruction_fx.h"
#include "gfx/duck_draw.h"
#include "game/customize.h"
#include "game/rescue.h"
#include "gfx/env.h"
#include "gfx/markings.h"
#include "gfx/materials.h"
#include "gfx/precip.h"
#include "gfx/props.h"
#include "gfx/scenery.h"
#include "gfx/screens.h"
#include "gfx/shards.h"
#include "gfx/skids.h"
#include "gfx/spray.h"
#include "gfx/terrain_mesh.h"
#include "gfx/tree_field.h"
#include "gfx/walker_draw.h"
#include "game/dev_hooks.h"
#include "game/game.h"
#include "game/state.h"
#include "ui/hud.h"
#include "ui/picker.h"
#include "ui/teleport.h"

// The near clip plane for this frame's camera. The depth buffer's precision goes with it, and at the
// usual 0.1 m things a few centimetres apart (runway paint on the tarmac, trim on a wall) fight
// for the same depth beyond a few hundred metres and flicker as the camera moves. That is what you
// see from an aircraft. The chase cameras are tens of metres from anything, so the plane can go
// out to a few metres: never more than half the camera's height above the ground, so the ground
// just below stays in view.
static float frame_near(const Game *g) {
    if (!player.flying) return 0.1f;
    if (g->camMode) return player.flying == 1 ? 0.5f : 0.1f;       // the airliner's nose; the helicopter's seat is in a cockpit
    float h = g->cam.position.y - fmaxf(lth(g->cam.position.x, g->cam.position.z), AP_SEA_Y);
    return clampf(0.5f * h, 0.1f, player.flying == 1 ? 4.0f : 1.0f);
}

// The sun shadow map: the casters, seen from the sun.
void draw_shadow_pass(Game *g) {
    post_set_near(frame_near(g));
    post_set_quality(g->fancy, g->fancy);
    post_set_city(ENV, (float)game_time());
    post_set_terrain(ENV, (float)game_time());
    if (post_shadow_begin(RV(g->playerAt), ENV, RV(AMB), RV(SUNC))) {
        depthOnly = 1;
        DrawModel(city, (Vector3){0, 0, 0}, 1.0f, WHITE);
        draw_station_wrecks();
        draw_collapses(&g->world, (float)game_time());
        draw_trees(&g->world, g->cam.position);
        V3 eyeS = v3(g->cam.position.x, g->cam.position.y, g->cam.position.z);
        V3 focus = g->playerAt;                         // (the walker stays out of the sun's shadow map: at 6 cm a texel,
                                                     //  its 8-20 cm limbs would shadow themselves in stripes)
        for (int i = 0; i < g->world.nplanes; i++) if (airframe_near(&g->world.air[i], focus, 110.0f)) draw_airframe(&g->world.air[i], 0, eyeS);
        for (int i = 0; i < g->world.ncars; i++) if (g->world.cars[i].active && vlen(vsub(g->world.cars[i].pos, focus)) < 140.0f) draw_car(&g->world.cars[i], 0, eyeS, 0);
        depthOnly = 0;
        post_shadow_end();
    }
}

// The world into the HDR buffer.
void draw_scene(Game *g) {
    Car *pc = &g->world.cars[0];
    post_begin_scene();
    BeginMode3D(g->cam);
    post_capture_camera(g->cam);
    draw_chunks(g->cam);
    if (hasFar) DrawModel(farTerrain, (Vector3){0, 0, 0}, 1.0f, WHITE);
    if (hasScenery) {                                // far roads lie on the coarse ground: bias them clear of it
        rlDrawRenderBatchActive();
        glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-4.0f, -4.0f);
        DrawModel(scRoads, (Vector3){0, 0, 0}, 1.0f, WHITE);
        rlDrawRenderBatchActive();
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
    if (hasMarkings) {                               // blended by how much of a pixel a stripe covers; the ground's alpha (its "may be wet" flag) kept
        rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ZERO, RL_ONE, RL_FUNC_ADD, RL_FUNC_ADD);
        BeginBlendMode(BLEND_CUSTOM_SEPARATE);
        DrawModel(markings, (Vector3){0, 0, 0}, 1.0f, WHITE);
        EndBlendMode();
    }
    rlDisableBackfaceCulling();
    post_begin_objects();
    if (hasSea) {                                    // the sea
        post_water_begin(ENV, RV(AMB), RV(SUNC), (float)game_time());
        DrawModel(seaModel, (Vector3){0, 0, 0}, 1.0f, WHITE);
        post_water_end();
    }
    DrawModel(city, (Vector3){0, 0, 0}, 1.0f, WHITE);
    draw_station_wrecks();
    draw_collapses(&g->world, (float)game_time());
    draw_breaches(&g->world);
    draw_debris(g->cam.position);
    if (hasScreens) { post_set_billboards((float)game_time(), 1.4f + 1.6f * ENV->lights); DrawModel(screens, (Vector3){0, 0, 0}, 1.0f, WHITE); }
    draw_trees(&g->world, g->cam.position);
    if (hasScenery) { DrawModel(scTown, (Vector3){0, 0, 0}, 1.0f, WHITE); for (int i = 0; i < nScTrees; i++) DrawModel(scTrees[i], (Vector3){0, 0, 0}, 1.0f, WHITE); }
    post_end_objects();
    rlDrawRenderBatchActive();
    rlDisableDepthMask();                      // see-through decals: no depth writes, so overlaps just add up
    draw_skids();
    draw_tree_shadows(g->cam.position);
    if (player.onFoot && !player.flying) draw_walker_shadow();
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    post_begin_objects();
    if (!g->beamView) { post_paint_begin(ENV, RV(AMB), RV(SUNC), (float)game_time()); pbrOn = 1; }
    rlTexCoord2f(0, 0);
    for (int i = 0; i < g->world.nplanes; i++) if (airframe_in_view(&g->world.air[i], g->cam)) draw_airframe(&g->world.air[i], g->beamView, v3(g->cam.position.x, g->cam.position.y, g->cam.position.z));
    for (int i = 0; i < g->world.ncars; i++) if (g->world.cars[i].active && (i == 0 || car_in_view(&g->world.cars[i], g->cam, 900.0f))) draw_car(&g->world.cars[i], g->beamView, v3(g->cam.position.x, g->cam.position.y, g->cam.position.z), g->camMode && i == 0);
    draw_ducks(&g->world, v3(g->cam.position.x, g->cam.position.y, g->cam.position.z), (float)game_time());
    if (player.onFoot && !player.flying && !(g->camMode && player.walker.down <= 0)) draw_walker();
    if (pbrOn) { pbrOn = 0; post_paint_end(); }
    rlNormal3f(0, 0, 1);
    post_end_objects();
    rescue_draw_world(g);
    draw_shards();
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    draw_spray(g->cam);
    draw_fx(g->cam, 0);
    BeginBlendMode(BLEND_ADDITIVE);
    draw_fx(g->cam, 1); draw_fx(g->cam, 1);                 // twice over: bright enough to bloom
    EndBlendMode();
    if (weather == 2) draw_rain(v3(g->cam.position.x, g->cam.position.y, g->cam.position.z));
    if (weather == 3) draw_snow(g->cam);
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    // Things that glow, then additive light pools (no depth writes so they don't occlude).
    int lightsOn = ENV->lights > 0.01f;
    if (lightsOn) { post_set_emissive(0.6f + 2.2f * ENV->lights); DrawModel(cityGlow, (Vector3){0, 0, 0}, 1.0f, WHITE); }
    if (!g->beamView) draw_all_car_lights(&g->world, lightsOn);
    if (g->camMode && !g->beamView) { post_emissive_begin(0.6f + 1.4f * ENV->lights); draw_gauges(pc); post_emissive_end(); }
    post_emissive_begin(3.5f); draw_signal_lamps(1); post_emissive_end();
    if (g->world.flyable >= 0 && !g->beamView) draw_airliner_lights(&g->world.air[g->world.flyable], (float)game_time(), lightsOn || player.flying == 1);
    if (g->world.heli >= 0 && !g->beamView) draw_heli_lights(&g->world.air[g->world.heli], (float)game_time(), lightsOn || player.flying == 2);
    rescue_draw_glow(g);
    post_emissive_begin(0.5f); draw_signal_lamps(0); post_emissive_end();
    if (lightsOn) {
        rlDrawRenderBatchActive();
        rlDisableDepthMask();
        BeginBlendMode(BLEND_ADDITIVE);
        post_set_emissive(ENV->lights);
        DrawModel(cityPool, (Vector3){0, 0, 0}, 1.0f, WHITE);
        post_emissive_begin(ENV->lights);
        draw_headlights(pc);
        for (int i = 0; i < g->world.ncars; i++) if (g->world.cars[i].active && g->world.cars[i].siren) draw_beacon_spill(&g->world.cars[i]);
        post_emissive_end();
        EndBlendMode();
        rlEnableDepthMask();
    }
    rlEnableBackfaceCulling();
    EndMode3D();
    post_end_scene();
}

// Grade it onto the screen, then the HUD. Leaves the frame open for EndDrawing.
void draw_screen(Game *g) {
    Car *pc = &g->world.cars[0];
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
    hooks_after_post();
    int noHud = hooks.noHud;                             // clean frames for screenshots
    if (noHud) ;
    else if (player.flying == 2) draw_heli_hud(g->ap, &g->world, g->slowmo, g->paused, g->help);
    else if (player.flying) draw_flight_hud(g->ap, &g->world, g->slowmo, g->paused, g->help);
    else if (player.onFoot) draw_foot_hud(&g->world, g->help);
    else draw_hud(pc, &g->world, g->vF, pickerOpen ? (Controls){0} : g->ctl, g->slowmo, g->paused, g->help && !customOpen);
    if (!noHud) { draw_law_hud(); draw_duck_hud(&g->world, g->dt); rescue_draw_hud(g); }
    if (pickerOpen) draw_picker();
    if (teleOpen) draw_teleport(&g->world);
    customize_draw();

}
