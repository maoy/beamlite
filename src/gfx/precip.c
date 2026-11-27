// Falling rain and snow.
#include "gfx/precip.h"
#include "core/clock.h"
#include "core/util.h"
#include "gfx/mesh.h"
#include "gfx/weather.h"

#define MAX_DROPS 2600
static V3 drops[MAX_DROPS];
int dropsInit;
static const V3 RAIN_VEL = {1.4f, -11.0f, 0.9f};

static void respawn_drop(V3 *d, V3 cam, int anywhere) {
    float span = weather == 3 ? 30.0f : 56.0f;         // snow: keep the flakes close, where you can see them
    d->x = cam.x + (frand() - 0.5f) * span;
    d->z = cam.z + (frand() - 0.5f) * span;
    if (weather == 3) d->y = cam.y + (anywhere ? (frand() - 0.35f) * 16.0f : 5.0f + frand() * 6.0f);   // flakes fall slowly: start close
    else d->y = cam.y + (anywhere ? (frand() - 0.4f) * 30.0f : 14.0f + frand() * 6.0f);
}

void update_rain(V3 cam, float dt) {
    if (!dropsInit) { for (int i = 0; i < MAX_DROPS; i++) respawn_drop(&drops[i], cam, 1); dropsInit = 1; }
    float t = (float)game_time();
    for (int i = 0; i < MAX_DROPS; i++) {
        V3 *d = &drops[i];
        if (weather == 3)                                // flakes: slow fall, each drifting on its own wobble
            *d = vadd(*d, vscale(v3(0.5f + 0.6f * sinf(t * 0.9f + i * 1.7f), -1.1f - 0.4f * ((i * 37) % 10) / 10.0f, 0.3f + 0.6f * cosf(t * 0.7f + i * 2.3f)), dt));
        else *d = vadd(*d, vscale(RAIN_VEL, dt));
        float lim = weather == 3 ? 16.0f : 30.0f;
        if (d->y < lth(d->x, d->z) || fabsf(d->x - cam.x) > lim || fabsf(d->z - cam.z) > lim || d->y < cam.y - 14)
            respawn_drop(d, cam, 0);
    }
}

// Thin camera-facing streaks along the fall direction.
void draw_rain(V3 cam) {
    V3 dir = vnorm(RAIN_VEL);
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < MAX_DROPS; i++) {
        V3 a = drops[i], b = vadd(a, vscale(dir, 0.55f));
        V3 side = vscale(vnorm(vcross(dir, vsub(a, cam))), 0.011f);
        unsigned char al = (unsigned char)(40 + (i * 37 % 50));
        rlColor4ub(170, 185, 210, al);
        rlVertex3f(a.x - side.x, a.y - side.y, a.z - side.z); rlVertex3f(b.x - side.x, b.y - side.y, b.z - side.z); rlVertex3f(b.x + side.x, b.y + side.y, b.z + side.z);
        rlVertex3f(a.x - side.x, a.y - side.y, a.z - side.z); rlVertex3f(b.x + side.x, b.y + side.y, b.z + side.z); rlVertex3f(a.x + side.x, a.y + side.y, a.z + side.z);
    }
    rlEnd();
}

// Snowflakes: small soft sprites (softTex is created with the spray, below).
Texture2D softTex;
void draw_snow(Camera3D cam) {
    for (int i = 0; i < MAX_DROPS; i++) {
        float sz = 0.07f + 0.07f * ((i * 53) % 10) / 10.0f;
        DrawBillboard(cam, softTex, RV(drops[i]), sz, (Color){240, 244, 252, 230});
    }
}
