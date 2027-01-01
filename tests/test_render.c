// A picture must not depend on where in the world it is taken. This draws one small scene (road, posts,
// a wall, a car-sized box, and their shadows) at the origin and again kilometres away, through the real
// shadow, occlusion and atmosphere passes, and compares the two. Positions rebuilt from the depth
// buffer once lost enough precision far from the origin to speckle shadows and break up lit surfaces.
// Needs a graphics context (it opens a hidden window): make test-render, or
// ./build/test_render <folder> to keep the pictures.
#include "raylib.h"
#include "rlgl.h"
#include "raymath.h"
#include "gfx/render.h"
#include "gfx/env.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define W 960
#define H 600
#define LEVELS 10                   // a channel may differ by this much (rounding)
#define FLAT 6                      // a pixel is "on a flat patch" if nothing within 2 pixels differs from it by more
// How many pixels may differ, per million. Flat patches must match. Edges and the dithered rims of
// soft shadows legitimately move a little with rounding, so overall the bar is looser.
#define ALLOWED_FLAT 100
#define ALLOWED_ALL 2000

static void block(Vector3 o, float x, float y, float z, float sx, float sy, float sz, Color c) {
    DrawCube((Vector3){o.x + x, o.y + y, o.z + z}, sx, sy, sz, c);
}
static void scene(Vector3 o) {
    block(o, 0, -0.1f, 0, 90, 0.2f, 90, (Color){96, 98, 104, 255});              // the road: its top is at y = 0
    for (int i = 0; i < 5; i++) block(o, -2 + 5.0f * i, 2.5f, 3.2f, 0.35f, 5, 0.35f, (Color){150, 152, 160, 255});     // posts
    block(o, 8, 3, 7, 22, 6, 0.6f, (Color){170, 160, 140, 255});                 // a wall that shades the road
    block(o, 4, 4.6f, 1.0f, 3, 0.25f, 5, (Color){140, 140, 150, 255});           // a canopy overhead
    block(o, -2, 0.75f, -0.4f, 4.6f, 0.9f, 2.0f, (Color){200, 202, 206, 255});   // something car-sized
    block(o, -2.4f, 1.45f, -0.4f, 2.2f, 0.5f, 1.8f, (Color){60, 80, 120, 255});
}

static Image render(const Env *e, Vector3 o) {
    Camera3D cam = {0};
    cam.position = Vector3Add(o, (Vector3){-9.0f, 3.4f, -2.2f});
    cam.target = Vector3Add(o, (Vector3){2.0f, 0.8f, 0.8f});
    cam.up = (Vector3){0, 1, 0};
    cam.fovy = 62;
    cam.projection = CAMERA_PERSPECTIVE;
    Vector3 amb = {AMB.x, AMB.y, AMB.z}, sun = {SUNC.x, SUNC.y, SUNC.z};
    Image im = {0};
    for (int frame = 0; frame < 3; frame++) {       // the shadow map refreshes every other frame
        if (post_shadow_begin(cam.target, e, amb, sun)) { scene(o); post_shadow_end(); }
        post_begin_scene();
        BeginMode3D(cam);
        post_capture_camera(cam);
        scene(o);
        EndMode3D();
        post_end_scene();
        BeginDrawing();
        post_present(e, 0.0f, 0.0f, 0.0f);          // dry, and the clock stopped: wet roads ripple by world position
        rlDrawRenderBatchActive();
        if (frame == 2) im = LoadImageFromScreen();
        EndDrawing();
    }
    return im;
}

static int diff(Color a, Color b) {
    int d = abs(a.r - b.r), g = abs(a.g - b.g), bl = abs(a.b - b.b);
    if (g > d) d = g;
    return bl > d ? bl : d;
}
static int flat_at(const Color *a, int w, int h, int x, int y) {
    for (int j = y - 2; j <= y + 2; j++)
        for (int i = x - 2; i <= x + 2; i++)
            if (i < 0 || j < 0 || i >= w || j >= h || diff(a[j * w + i], a[y * w + x]) > FLAT) return 0;
    return 1;
}

// The nearest position to (x, z) that is a whole number of shadow-map texels from the origin, so the
// shadows fall on exactly the same pixels there.
static Vector3 on_texels(const Env *e, float x, float z) {
    Vector3 L = Vector3Normalize(e->sunDir);
    Vector3 rx = Vector3Normalize(Vector3CrossProduct((Vector3){0, 1, 0}, L)), ry = Vector3CrossProduct(L, rx);
    double t = 2.0 * SHADOW_HALF / SHADOW_RES;
    double n = round((rx.x * x + rx.z * z) / t) * t, m = round((ry.x * x + ry.z * z) / t) * t;
    double det = (double)rx.x * ry.z - (double)rx.z * ry.x;
    return (Vector3){(float)((n * ry.z - rx.z * m) / det), 0, (float)((rx.x * m - n * ry.x) / det)};
}

// The airport fire station has red doors 2 cm in front of pale trim. Bake both
// layers in world coordinates like the city mesh and view them from a moving car.
static int check_facade(void) {
    Mesh mesh = {.vertexCount = 6, .triangleCount = 2};
    mesh.vertices = MemAlloc(6 * sizeof(Vector3));
    mesh.colors = MemAlloc(6 * sizeof(Color));
    for (int i = 0; i < 6; i++) {
        mesh.vertices[3*i] = -2006 + (i % 3 - 1) * (i < 3 ? 6.15f : 6.0f);
        mesh.vertices[3*i + 1] = i % 3 == 1 ? 8 : 0;
        mesh.vertices[3*i + 2] = i < 3 ? 229.97f : 229.95f;
        ((Color *)mesh.colors)[i] = i < 3 ? WHITE : RED;
    }
    UploadMesh(&mesh, false);
    Model door = LoadModelFromMesh(mesh);
    door.materials[0].shader = post_city_shader();
    RenderTexture2D rt = LoadRenderTexture(128, 128);
    int bad = 0;
    for (int i = 0; i < 12; i++) {
        Camera3D cam = {{-2054 + i * 1.37f, 3.7f, 192.3f}, {-2006, 3, 230}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
        BeginTextureMode(rt);
        ClearBackground(BLACK);
        BeginMode3D(cam);
        DrawModel(door, (Vector3){0}, 1, WHITE);
        EndMode3D();
        EndTextureMode();
        Image im = LoadImageFromTexture(rt.texture);
        for (int y = 62; y < 66; y++) for (int x = 62; x < 66; x++) {
            Color c = GetImageColor(im, x, y);
            bad += c.r < 180 || c.g > 80;
        }
        UnloadImage(im);
    }
    UnloadRenderTexture(rt);
    UnloadModel(door);
    printf("render airport door: %d incorrect pixels  %s\n", bad, bad ? "FAIL" : "ok");
    return bad != 0;
}

int main(int argc, char **argv) {
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(W, H, "render test");
    if (!IsWindowReady()) { printf("render test: no graphics context (is the display awake?)\n"); return 2; }
    post_init();
    set_env(1);                                      // a sunny day: hard shadows
    post_set_quality(1, 1);

    const struct { const char *name; float x, z; } PLACE[] = {
        {"the airport, 2 km west", -2000, 40}, {"LaGuardia, 3 km east and 1 km north", 3000, 1000}};
    Image here = render(ENV, (Vector3){0, 0, 0});
    if (argc > 1) ExportImage(here, TextFormat("%s/origin.png", argv[1]));
    Color *a = LoadImageColors(here);
    long n = (long)here.width * here.height;
    int w = here.width, h = here.height;             // high-resolution displays give more pixels than W x H
    unsigned char *flat = malloc((size_t)n);
    long nflat = 0;
    for (long i = 0; i < n; i++) nflat += flat[i] = (unsigned char)flat_at(a, w, h, (int)(i % w), (int)(i / w));

    // The picture itself must be a real one, or two blank frames would pass.
    int lo = 255, hi = 0;
    for (long i = 0; i < n; i++) { int v = a[i].g; if (v < lo) lo = v; if (v > hi) hi = v; }
    if (hi - lo < 60 || nflat < n / 2) { printf("render test: FAIL, not the expected picture (levels %d..%d, %ld flat pixels)\n", lo, hi, nflat); return 1; }

    int bad = check_facade();
    for (int p = 0; p < (int)(sizeof PLACE / sizeof PLACE[0]); p++) {
        Image there = render(ENV, on_texels(ENV, PLACE[p].x, PLACE[p].z));
        if (argc > 1) ExportImage(there, TextFormat("%s/far%d.png", argv[1], p + 1));
        Color *b = LoadImageColors(there);
        long off = 0, offFlat = 0; int worst = 0;
        for (long k = 0; k < n; k++) {
            int d = diff(a[k], b[k]);
            if (d > worst) worst = d;
            off += d > LEVELS;
            offFlat += d > LEVELS && flat[k];
            b[k] = d > LEVELS ? (Color){255, 0, 255, 255} : (Color){(unsigned char)(a[k].r / 3), (unsigned char)(a[k].g / 3), (unsigned char)(a[k].b / 3), 255};
        }
        if (argc > 1) {                              // where they differ, in magenta
            Image dm = {b, there.width, there.height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            ExportImage(dm, TextFormat("%s/diff%d.png", argv[1], p + 1));
        }
        double ppm = off * 1e6 / n, ppmFlat = offFlat * 1e6 / nflat;
        int fail = ppm > ALLOWED_ALL || ppmFlat > ALLOWED_FLAT;
        printf("render %-37s differs from the origin, per million pixels: flat %6.0f (allowed %d), all %6.0f (allowed %d), worst %d  %s\n",
               PLACE[p].name, ppmFlat, ALLOWED_FLAT, ppm, ALLOWED_ALL, worst, fail ? "FAIL" : "ok");
        bad |= fail;
        UnloadImageColors(b); UnloadImage(there);
    }
    free(flat); UnloadImageColors(a); UnloadImage(here);
    post_shutdown();
    CloseWindow();
    return bad;
}
