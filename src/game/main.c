// The window, the frame loop and shutdown.
#include "app.h"
#include "gfx/city.h"
#include "gfx/env.h"
#include "gfx/spray.h"
#include "gfx/terrain_mesh.h"
#include "gfx/trees.h"
#include "game/camera.h"
#include "game/destinations.h"
#include "game/dev_hooks.h"
#include "game/draw.h"
#include "game/game.h"
#include "game/input.h"
#include "game/simulate.h"
#include "game/sound.h"
#include "game/state.h"
#include "game/world_flow.h"
#include "ui/frontend.h"
#include "ui/hud.h"
#include "regions/region_info.h"

// Open the window, show the title card and map menu (scripted runs go straight in), and load the world.
// Returns 0 if there is nothing left to do (the menu was only being photographed).
static int start_up(Game *g) {
    set_env(hooks.prof ? 0 : 1);            // a sunny day (scripted runs start at dusk and wet, as they always have)
    if (hooks.prof) weather = WEATHER_WET;
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE | hooks_window_flags());
    InitWindow(1440, 900, "BeamLite — soft-body driving");
    if (hooks.prof || hooks.menuShot) SetRandomSeed(1);
    SetExitKey(KEY_NULL);
    SetTargetFPS(120);
    hud_load_font();
    if (!hooks.prof) { fe_init(); BeginDrawing(); fe_draw_splash(0); EndDrawing(); }
    post_init();
    init_spray();

    g->nextSlot = 3;
    if (hooks.prof) load_world(&g->world, &g->nextSlot);
    else {                                  // the logo, then the player picks where to start
        fe_splash();
        int m = fe_pick_map(MAP_DEFAULT, 0);
        if (hooks.menuShot) return 0;
        if (!WindowShouldClose()) fe_loading(m);
        startDest = REGION_INFO[m].start;
        load_world(&g->world, &g->nextSlot);
    }
    g->cam = (Camera3D){.up = {0, 1, 0}, .fovy = 62, .projection = CAMERA_PERSPECTIVE};
    g->camPitch = 0.28f; g->camDist = 10.5f; g->camPos = (Vector3){-10, 4, 0};
    g->help = 1; g->fancy = 1;
    return 1;
}

static void frame(Game *g) {
    g->dt = fminf(GetFrameTime(), 1.0f / 20.0f);
    if (hooks.prof) g->dt = 1.0f / 120.0f;      // the target: a 120 Hz frame is 10 physics substeps
    World *w = &g->world;
    g->air = w->flyable >= 0 ? &w->air[w->flyable] : NULL;
    g->hel = w->heli >= 0 ? &w->air[w->heli] : NULL;
    if ((player.flying == 1 && !g->air) || (player.flying == 2 && !g->hel)) player.flying = 0;

    hooks_keys();
    input_keys(g);
    input_controls(g);
    simulate_frame(g);
    prof_mark(1);
    camera_update(g);
    prof_mark(2);
    draw_shadow_pass(g);
    prof_mark(3);
    draw_scene(g);
    prof_mark(4);
#ifdef __APPLE__
    if (hooks.prof) { glFinish(); prof_mark(5); }
#endif
    sound_frame(w, g->cam, player.flying, player.flying ? g->ap : NULL, g->camMode, g->paused, g->slowmo, g->steps * (1.0f / SIM_HZ), g->dt);
    draw_screen(g);
    prof_mark(6);
    EndDrawing();
    prof_mark(7);
    hooks_frame_end(g);
}

static void shut_down(void) {
    for (int k = 0; k < nChunks; k++) { UnloadModel(chunkM[chunkAt[k]]); UnloadModel(chunkLo[chunkAt[k]]); }
    UnloadModel(city); UnloadModel(cityGlow); UnloadModel(cityPool);
    for (int v = 0; v < TREE_VARIANTS; v++) { UnloadModel(treeModel[0][v]); UnloadModel(treeModel[1][v]); UnloadModel(pineModel[v]); } UnloadModel(stumpModel);
    audio_shutdown();
    post_shutdown();
}

int main(void) {
    static Game game;                       // the world inside it is far too big for the stack
    hooks_init();
    if (!start_up(&game)) { CloseWindow(); return 0; }
    hooks_start(&game);
    while (!WindowShouldClose() && hooks_frame_begin()) frame(&game);
    hooks_report(&game);
    shut_down();
    CloseWindow();
    return 0;
}
