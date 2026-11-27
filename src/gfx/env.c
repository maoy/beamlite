// Surroundings: lighting preset, the baked sun and ambient light, the weather and lying snow.
#include "gfx/env.h"

V3 SUN, AMB, SUNC;   // baked lighting: sun direction, ambient and sun multipliers

// Lighting presets (L cycles). Sky/fog colours are linear; bake* are vertex-light multipliers.
const Env ENVS[] = {
    {"DUSK", {-0.62f, 0.05f, 0.78f}, {1.5f, 0.66f, 0.28f}, {0}, {0.016f, 0.032f, 0.095f}, {0.62f, 0.30f, 0.14f}, {0.075f, 0.11f, 0.22f},
     {0.045f, 0.06f, 0.11f}, 0.0040f, 0.045f, 1.05f, 1.0f, 1.0f, {0.27f, 0.31f, 0.43f}, {0.50f, 0.31f, 0.18f}},
    {"DAY", {0.45f, 0.85f, 0.30f}, {1.5f, 1.4f, 1.25f}, {0}, {0.10f, 0.26f, 0.62f}, {0.66f, 0.74f, 0.84f}, {0.52f, 0.64f, 0.80f},
     {0.58f, 0.68f, 0.82f}, 0.0024f, 0.030f, 1.0f, 0.5f, 0.0f, {0.44f, 0.45f, 0.48f}, {0.64f, 0.62f, 0.58f}},
};
int envIdx = 0;
const Env *ENV = &ENVS[0];

void set_env(int i) {
    envIdx = i; ENV = &ENVS[i];
    SUN = vnorm(v3(ENV->sunDir.x, ENV->sunDir.y, ENV->sunDir.z));
    AMB = v3(ENV->bakeAmbient.x, ENV->bakeAmbient.y, ENV->bakeAmbient.z);
    SUNC = v3(ENV->bakeSun.x, ENV->bakeSun.y, ENV->bakeSun.z);
}

// Snow lying on the world (0..1). Baked into terrain, buildings and trees, so changing it rebuilds them.
float snowCover;
Color snow_over(Color c, float k) {          // blend toward fresh snow by k
    if (k <= 0) return c;
    const float sr = 228, sg = 233, sb = 242;
    return (Color){(unsigned char)(c.r + (sr - c.r) * k), (unsigned char)(c.g + (sg - c.g) * k), (unsigned char)(c.b + (sb - c.b) * k), c.a};
}
float smoothk(float e0, float e1, float x) { float t = fminf(fmaxf((x - e0) / (e1 - e0), 0.0f), 1.0f); return t * t * (3 - 2 * t); }

// Bake ambient + sun light into a colour for a face with normal n.
Color lit(Color c, V3 n, float k) {
    float d = fmaxf(vdot(n, SUN), 0.0f);
    float sky = 0.10f * fmaxf(n.y, 0.0f);
    float r = (AMB.x + sky + SUNC.x * d) * k, g = (AMB.y + sky + SUNC.y * d) * k, b = (AMB.z + sky * 1.2f + SUNC.z * d) * k;
    return (Color){(unsigned char)fminf(255, c.r * r), (unsigned char)fminf(255, c.g * g), (unsigned char)fminf(255, c.b * b), c.a};
}

// O cycles dry / wet / rain. Wet roads reflect (gfx/post.c) and cost ~12-20% tyre grip;
// rain adds falling streaks and ripples; any wet road throws spray off the tyres.

int weather = WEATHER_DRY;                        // 0 dry, 1 wet, 2 rain, 3 snow (scripted runs start wet, as they always have)
const char *WEATHER_NAME[] = {"DRY", "WET", "RAIN", "SNOW"};
float weather_wet(void) { return weather == 1 ? 0.75f : (weather == 2 ? 1.0f : 0.0f); }
float weather_rain(void) { return weather == 2 ? 1.0f : 0.0f; }
float weather_grip(void) { return weather == 3 ? 0.5f : (weather == 2 ? 0.8f : (weather == 1 ? 0.85f : 1.0f)); }
