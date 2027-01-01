// HDR post-processing: render targets, per-pass uniforms, sun shadows and the passes to the screen.
#include "gfx/gfx_internal.h"
#include "gfx/shaders/objects.h"
#include "gfx/shaders/ground.h"
#include "gfx/shaders/city.h"
#include "gfx/shaders/screen.h"

#define NEAR_PLANE 0.1
#define FAR_PLANE 9000.0

enum { U_DEPTH, U_INVVP, U_VP, U_CAM, U_SUNDIR, U_SUNCOL, U_ZEN, U_HOR, U_HORAWAY, U_FOG, U_FOGD, U_FOGF, U_TIME, U_COUNT };
static const char *SKY_UNIFORMS[U_COUNT] = {"depthTex", "invRel", "VP", "camPos", "sunDir", "sunCol", "zenith", "horizon", "horizonAway",
                                            "fogCol", "fogDensity", "fogFalloff", "time"};

static Shader shBillboard;
static int locBbTime, locBbInt;
static Shader shEmissive, shCityLight, shAtmos, shSSR, shComposite, shBright, shBlur, shFinal;
static int locIntensity, locCityIntensity, locAtmos[U_COUNT], locSSR[U_COUNT], locWet, locRain, locRoads, locNRoads, locNHighway, locRefl;
static int locBrightTexel, locBrightThr, locBlurStep, locFinal[6];
static RenderTexture2D scene, hdr, hdr2, refl[2], bl[3][2], aoRT[2];
static Shader shMarkings;
static Shader shPaint, shDepth, shAO, shWater, shCity, shTerrain, shFoliage;
static int locTerrain[U_COUNT], locTerrainTint;
static int locCity[U_COUNT], locCityNight;
static int locWater[U_COUNT], locWaterCol;
static int locPaint[U_COUNT], locPaintAmb, locPaintSun, locPaintGround, locPaintLamp, locAO[U_COUNT];
static int locShMap, locShVP, locShAmb, locShSun, locShOn, locShTexel, locAoTex, locAoOn;
static RenderTexture2D shadowRT;
static Matrix lightVP;
static float zNear = NEAR_PLANE;          // post_set_near
static int shadowReady, shadowDrawn, aoEnabled = 1, shadowsEnabled = 1;
static Vector3 shadowAmb, shadowSun;
static int curW, curH;
static Matrix invRel, VP;     // invRel: clip space back to camera-relative world space
static Vector3 camPos;
static float roadRects[32 * 4];
static float bwParams[4], bwZ[2];
static int nRoadRects, nHighwayRects;

static RenderTexture2D make_rt(int w, int h, int depth) {
    RenderTexture2D t = {0};
    t.id = rlLoadFramebuffer();
    rlEnableFramebuffer(t.id);
    t.texture.id = rlLoadTexture(NULL, w, h, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, 1);
    t.texture.width = w; t.texture.height = h; t.texture.mipmaps = 1;
    t.texture.format = PIXELFORMAT_UNCOMPRESSED_R16G16B16A16;
    rlFramebufferAttach(t.id, t.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    if (depth) {
        t.depth.id = rlLoadTextureDepth(w, h, false);
        t.depth.width = w; t.depth.height = h; t.depth.mipmaps = 1;
        rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    }
    if (!rlFramebufferComplete(t.id)) TraceLog(LOG_WARNING, "post: framebuffer %dx%d incomplete", w, h);
    rlDisableFramebuffer();
    SetTextureFilter(t.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(t.texture, TEXTURE_WRAP_CLAMP);
    return t;
}

static void free_targets(void) {
    if (!curW) return;
    UnloadRenderTexture(scene); UnloadRenderTexture(hdr); UnloadRenderTexture(hdr2);
    UnloadRenderTexture(refl[0]); UnloadRenderTexture(refl[1]);
    UnloadRenderTexture(aoRT[0]); UnloadRenderTexture(aoRT[1]);
    for (int i = 0; i < 3; i++) { UnloadRenderTexture(bl[i][0]); UnloadRenderTexture(bl[i][1]); }
    curW = curH = 0;
}

#define MAX_INTERNAL_W 2160                     // render at most this wide, upscale to the screen

static void ensure_targets(void) {
    int w = GetRenderWidth(), h = GetRenderHeight();
    if (w > MAX_INTERNAL_W) { h = h * MAX_INTERNAL_W / w; w = MAX_INTERNAL_W; }
    if (w == curW && h == curH) return;
    free_targets();
    if (w < 8 || h < 8) return;
    scene = make_rt(w, h, 1);
    hdr = make_rt(w, h, 0);
    hdr2 = make_rt(w, h, 0);
    refl[0] = make_rt(w / 3, h / 3, 0);                // reflections are blurred anyway: 1/3 resolution
    refl[1] = make_rt(w / 3, h / 3, 0);
    aoRT[0] = make_rt(w / 2, h / 2, 0);
    aoRT[1] = make_rt(w / 2, h / 2, 0);
    for (int i = 0; i < 3; i++) {
        int d = 2 << i;
        bl[i][0] = make_rt(w / d, h / d, 0);
        bl[i][1] = make_rt(w / d, h / d, 0);
    }
    curW = w; curH = h;
}

void post_set_near(float n) {
    zNear = n;
    rlSetClipPlanes(zNear, FAR_PLANE);
    SetShaderValue(shAO, GetShaderLocation(shAO, "zNear"), &zNear, SHADER_UNIFORM_FLOAT);       // they turn depth back into distance
    SetShaderValue(shAtmos, GetShaderLocation(shAtmos, "zNear"), &zNear, SHADER_UNIFORM_FLOAT);
}
void post_init(void) {
    rlSetClipPlanes(NEAR_PLANE, FAR_PLANE);
    shEmissive = LoadShaderFromMemory(NULL, EMISSIVE_FS);
    // DrawModel supplies separate view and projection matrices. Immediate lights only get mvp.
    shCityLight = LoadShaderFromMemory(CITY_VS, EMISSIVE_FS);
    locCityIntensity = GetShaderLocation(shCityLight, "intensity");
    shBillboard = LoadShaderFromMemory(NULL, BILLBOARD_FS);
    locBbTime = GetShaderLocation(shBillboard, "time");
    locBbInt = GetShaderLocation(shBillboard, "intensity");
    shAtmos = LoadShaderFromMemory(NULL, ATMOS_FS);
    shSSR = LoadShaderFromMemory(NULL, SSR_FS);
    shComposite = LoadShaderFromMemory(NULL, COMPOSITE_FS);
    shBright = LoadShaderFromMemory(NULL, BRIGHT_FS);
    shBlur = LoadShaderFromMemory(NULL, BLUR_FS);
    shFinal = LoadShaderFromMemory(NULL, FINAL_FS);
    locIntensity = GetShaderLocation(shEmissive, "intensity");
    shPaint = LoadShaderFromMemory(PAINT_VS, PAINT_FS);
    shMarkings = LoadShaderFromMemory(MARKINGS_VS, MARKINGS_FS);
    shDepth = LoadShaderFromMemory(NULL, DEPTH_FS);
    shAO = LoadShaderFromMemory(NULL, AO_FS);
    shCity = LoadShaderFromMemory(CITY_VS, CITY_FS);
    locCityNight = GetShaderLocation(shCity, "night");
    for (int i = 0; i < U_COUNT; i++) locCity[i] = GetShaderLocation(shCity, SKY_UNIFORMS[i]);
    shFoliage = LoadShaderFromMemory(NULL, FOLIAGE_FS);
    shTerrain = LoadShaderFromMemory(PAINT_VS, TERRAIN_FS);
    for (int i = 0; i < U_COUNT; i++) locTerrain[i] = GetShaderLocation(shTerrain, SKY_UNIFORMS[i]);
    locTerrainTint = GetShaderLocation(shTerrain, "groundTint");
    shWater = LoadShaderFromMemory(PAINT_VS, WATER_FS);
    locWaterCol = GetShaderLocation(shWater, "waterCol");
    for (int i = 0; i < U_COUNT; i++) locWater[i] = GetShaderLocation(shWater, SKY_UNIFORMS[i]);
    locPaintAmb = GetShaderLocation(shPaint, "bakeAmb");
    locPaintSun = GetShaderLocation(shPaint, "bakeSun");
    locPaintGround = GetShaderLocation(shPaint, "groundCol");
    locPaintLamp = GetShaderLocation(shPaint, "lampGlow");
    locShMap = GetShaderLocation(shAtmos, "shadowMap");
    locShVP = GetShaderLocation(shAtmos, "lightVP");
    locShAmb = GetShaderLocation(shAtmos, "shadowAmb");
    locShSun = GetShaderLocation(shAtmos, "shadowSun");
    locShOn = GetShaderLocation(shAtmos, "shadowOn");
    locShTexel = GetShaderLocation(shAtmos, "shadowTexel");
    locAoTex = GetShaderLocation(shAtmos, "aoTex");
    locAoOn = GetShaderLocation(shAtmos, "aoOn");
    {   // shadow map: a depth texture (plus a token colour attachment so the framebuffer is complete)
        shadowRT.id = rlLoadFramebuffer();
        rlEnableFramebuffer(shadowRT.id);
        shadowRT.texture.id = rlLoadTexture(NULL, SHADOW_RES, SHADOW_RES, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE, 1);
        shadowRT.texture.width = shadowRT.texture.height = SHADOW_RES; shadowRT.texture.mipmaps = 1;
        shadowRT.texture.format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE;
        rlFramebufferAttach(shadowRT.id, shadowRT.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
        shadowRT.depth.id = rlLoadTextureDepth(SHADOW_RES, SHADOW_RES, false);
        shadowRT.depth.width = shadowRT.depth.height = SHADOW_RES; shadowRT.depth.mipmaps = 1;
        rlFramebufferAttach(shadowRT.id, shadowRT.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
        shadowReady = rlFramebufferComplete(shadowRT.id);
        if (!shadowReady) TraceLog(LOG_WARNING, "post: shadow framebuffer incomplete");
        rlDisableFramebuffer();
        SetTextureWrap(shadowRT.depth, TEXTURE_WRAP_CLAMP);
    }
    for (int i = 0; i < U_COUNT; i++) {
        locPaint[i] = GetShaderLocation(shPaint, SKY_UNIFORMS[i]);
        locAO[i] = GetShaderLocation(shAO, SKY_UNIFORMS[i]);
        locAtmos[i] = GetShaderLocation(shAtmos, SKY_UNIFORMS[i]);
        locSSR[i] = GetShaderLocation(shSSR, SKY_UNIFORMS[i]);
    }
    locWet = GetShaderLocation(shSSR, "wet");
    locRain = GetShaderLocation(shSSR, "rain");
    locRoads = GetShaderLocation(shSSR, "roads");
    locNRoads = GetShaderLocation(shSSR, "nRoads");
    locNHighway = GetShaderLocation(shSSR, "nHighway");
    locRefl = GetShaderLocation(shComposite, "reflTex");
    locBrightTexel = GetShaderLocation(shBright, "texel");
    locBrightThr = GetShaderLocation(shBright, "threshold");
    locBlurStep = GetShaderLocation(shBlur, "stepv");
    const char *fn[6] = {"bloom1", "bloom2", "bloom3", "texel", "exposure", "bloomStrength"};
    for (int i = 0; i < 6; i++) locFinal[i] = GetShaderLocation(shFinal, fn[i]);
    ensure_targets();
}

void post_set_broadway(float x0, float dxdz, float halfX, float z0, float zmin, float zmax) {
    bwParams[0] = x0; bwParams[1] = dxdz; bwParams[2] = halfX; bwParams[3] = z0; bwZ[0] = zmin; bwZ[1] = zmax;
}

void post_set_roads(const float (*rects)[4], int n, int nHighway) {
    if (n > 32) n = 32;
    for (int i = 0; i < n; i++) for (int k = 0; k < 4; k++) roadRects[i * 4 + k] = rects[i][k];
    nRoadRects = n; nHighwayRects = nHighway;
}

void post_begin_scene(void) {
    ensure_targets();
    BeginTextureMode(scene);
    ClearBackground(BLACK);
}

void post_capture_camera(Camera3D cam) {
    Matrix view = rlGetMatrixModelview(), proj = rlGetMatrixProjection();
    VP = MatrixMultiply(view, proj);
    view.m12 = view.m13 = view.m14 = 0;             // the same view with the camera at the origin
    invRel = MatrixInvert(MatrixMultiply(view, proj));
    camPos = cam.position;
}

void post_end_scene(void) { EndTextureMode(); }

// Everything except the ground: normal colour blending, but zero the buffer's alpha (= "not ground").
void post_begin_objects(void) {
    rlDrawRenderBatchActive();
    rlSetBlendFactorsSeparate(0x0302, 0x0303, 0, 0, 0x8006, 0x8006);   // SRC_ALPHA, ONE_MINUS_SRC_ALPHA | ZERO, ZERO
    rlSetBlendMode(BLEND_CUSTOM_SEPARATE);
}
void post_end_objects(void) { rlSetBlendMode(BLEND_ALPHA); }

void post_emissive_begin(float intensity) {
    BeginShaderMode(shEmissive);
    SetShaderValue(shEmissive, locIntensity, &intensity, SHADER_UNIFORM_FLOAT);
}
void post_emissive_end(void) { EndShaderMode(); }
Shader post_emissive_shader(void) { return shCityLight; }
void post_set_emissive(float intensity) { SetShaderValue(shCityLight, locCityIntensity, &intensity, SHADER_UNIFORM_FLOAT); }
Shader post_billboard_shader(void) { return shBillboard; }
void post_set_billboards(float time, float intensity) {
    SetShaderValue(shBillboard, locBbTime, &time, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shBillboard, locBbInt, &intensity, SHADER_UNIFORM_FLOAT);
}

// Draw src through shader sh into dst (render textures are stored flipped, hence -height).
static void blit(RenderTexture2D dst, Shader sh, Texture2D src) {
    BeginTextureMode(dst);
    BeginShaderMode(sh);
    DrawTexturePro(src, (Rectangle){0, 0, (float)src.width, -(float)src.height},
                   (Rectangle){0, 0, (float)dst.texture.width, (float)dst.texture.height}, (Vector2){0, 0}, 0, WHITE);
    EndShaderMode();
    EndTextureMode();
}

// Sky/fog/camera uniforms shared by the atmosphere and reflection shaders (call inside shader mode).
static void set_sky_uniforms(Shader sh, const int *loc, const Env *e, float time) {
    if (loc[U_DEPTH] >= 0) SetShaderValueTexture(sh, loc[U_DEPTH], scene.depth);
    SetShaderValueMatrix(sh, loc[U_INVVP], invRel);
    SetShaderValueMatrix(sh, loc[U_VP], VP);
    SetShaderValue(sh, loc[U_CAM], &camPos, SHADER_UNIFORM_VEC3);
    Vector3 sd = Vector3Normalize(e->sunDir);
    SetShaderValue(sh, loc[U_SUNDIR], &sd, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, loc[U_SUNCOL], &e->sunCol, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, loc[U_ZEN], &e->zenith, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, loc[U_HOR], &e->horizon, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, loc[U_HORAWAY], &e->horizonAway, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, loc[U_FOG], &e->fogCol, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, loc[U_FOGD], &e->fogDensity, SHADER_UNIFORM_FLOAT);
    SetShaderValue(sh, loc[U_FOGF], &e->fogFalloff, SHADER_UNIFORM_FLOAT);
    SetShaderValue(sh, loc[U_TIME], &time, SHADER_UNIFORM_FLOAT);
}

// Vehicle paint shader: wrap immediate-mode drawing whose vertices carry normals and a material alpha.
void post_paint_begin(const Env *e, Vector3 bakeAmb, Vector3 bakeSun, float time) {
    BeginShaderMode(shPaint);
    set_sky_uniforms(shPaint, locPaint, e, time);
    SetShaderValue(shPaint, locPaintAmb, &bakeAmb, SHADER_UNIFORM_VEC3);
    SetShaderValue(shPaint, locPaintSun, &bakeSun, SHADER_UNIFORM_VEC3);
    Vector3 sd = Vector3Normalize(e->sunDir);
    float up = sd.y > 0 ? sd.y : 0;
    // The ground as a mirror sees it: mid-grey asphalt/grass under the baked light, linear.
    Vector3 g = {powf(0.44f * (bakeAmb.x + bakeSun.x * up), 2.2f), powf(0.45f * (bakeAmb.y + bakeSun.y * up), 2.2f), powf(0.43f * (bakeAmb.z + bakeSun.z * up), 2.2f)};
    SetShaderValue(shPaint, locPaintGround, &g, SHADER_UNIFORM_VEC3);
    float lamp = e->lights * 0.25f;
    SetShaderValue(shPaint, locPaintLamp, &lamp, SHADER_UNIFORM_FLOAT);
}
void post_paint_end(void) { EndShaderMode(); }

// City facades: models whose material uses this shader need its uniforms set once a frame.
Shader post_city_shader(void) { return shCity; }
void post_set_city(const Env *e, float time) {
    BeginShaderMode(shCity);
    set_sky_uniforms(shCity, locCity, e, time);
    SetShaderValue(shCity, locCityNight, &e->lights, SHADER_UNIFORM_FLOAT);
    EndShaderMode();
}

Shader post_foliage_shader(void) { return shFoliage; }

// The ground shader: terrain models use it as their material; set its uniforms once a frame.
Shader post_terrain_shader(void) { return shTerrain; }
Shader post_markings_shader(void) { return shMarkings; }
void post_set_terrain(const Env *e, float time) {
    BeginShaderMode(shTerrain);
    set_sky_uniforms(shTerrain, locTerrain, e, time);
    Vector3 sd = Vector3Normalize(e->sunDir);
    float up = sd.y > 0 ? sd.y : 0;
    Vector3 t = Vector3Add(e->bakeAmbient, Vector3Scale(e->bakeSun, 0.35f + 0.65f * up));
    t = Vector3Scale(t, 1.0f / t.y);
    SetShaderValue(shTerrain, locTerrainTint, &t, SHADER_UNIFORM_VEC3);
    EndShaderMode();
}

// Water: draw the sea surface (world-space vertices) between these.
void post_water_begin(const Env *e, Vector3 bakeAmb, Vector3 bakeSun, float time) {
    BeginShaderMode(shWater);
    set_sky_uniforms(shWater, locWater, e, time);
    Vector3 sd = Vector3Normalize(e->sunDir);
    float up = sd.y > 0 ? sd.y : 0;
    float k = bakeAmb.y + bakeSun.y * up;
    Vector3 wc = {0.010f * k, 0.062f * k, 0.125f * k};
    SetShaderValue(shWater, locWaterCol, &wc, SHADER_UNIFORM_VEC3);
}
void post_water_end(void) { EndShaderMode(); }
Shader post_water_shader(void) { return shWater; }

// Sun shadow map: draw the shadow casters between these two. The map is an orthographic view down the
// sun's rays, SHADOW_HALF metres either side of `focus`, snapped to whole texels so it doesn't shimmer.
int post_shadow_begin(Vector3 focus, const Env *e, Vector3 bakeAmb, Vector3 bakeSun) {
    static int tick;
    static const Env *lastEnv;
    static Vector3 lastFocus;
    shadowAmb = bakeAmb; shadowSun = bakeSun;
    if (!shadowReady || !shadowsEnabled) { shadowDrawn = 0; return 0; }
    // Refresh the map every other frame while the focus is all but still; in between, the previous map
    // (and its matrix) still holds. Once it is moving, every frame: a map a frame old has the casters
    // where they were, so at flying speed (2 m a frame) the aircraft's shadow on itself and the shadows
    // round it would jump back and forth between two places, 30 times a second.
    int moved = Vector3Distance(focus, lastFocus) > 0.5f;
    if (shadowDrawn && lastEnv == e && !moved && (tick++ & 1)) return 0;
    lastEnv = e; lastFocus = focus;
    Vector3 L = Vector3Normalize(e->sunDir);
    Vector3 up = fabsf(L.y) > 0.95f ? (Vector3){1, 0, 0} : (Vector3){0, 1, 0};
    Vector3 rx = Vector3Normalize(Vector3CrossProduct(up, L)), ry = Vector3CrossProduct(L, rx);
    float texel = 2.0f * SHADOW_HALF / SHADOW_RES;
    float fx = floorf(Vector3DotProduct(focus, rx) / texel) * texel, fy = floorf(Vector3DotProduct(focus, ry) / texel) * texel;
    float fz = Vector3DotProduct(focus, L);
    Vector3 f = Vector3Add(Vector3Add(Vector3Scale(rx, fx), Vector3Scale(ry, fy)), Vector3Scale(L, fz));
    Camera3D lc = {0};
    lc.position = Vector3Add(f, Vector3Scale(L, 600.0f));
    lc.target = f;
    lc.up = up;
    lc.fovy = 2.0f * SHADOW_HALF;
    lc.projection = CAMERA_ORTHOGRAPHIC;
    BeginTextureMode(shadowRT);
    ClearBackground(WHITE);
    rlSetClipPlanes(1.0, 1500.0);                       // a short depth range keeps the shadow map precise
    BeginMode3D(lc);
    lightVP = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    rlDisableBackfaceCulling();
    BeginShaderMode(shDepth);
    shadowDrawn = 1;
    return 1;
}
void post_shadow_end(void) {
    EndShaderMode();
    rlEnableBackfaceCulling();
    EndMode3D();
    EndTextureMode();
    rlSetClipPlanes(zNear, FAR_PLANE);
}
int post_shadow_active(void) { return shadowDrawn; }
Shader post_depth_shader(void) { return shDepth; }
void post_set_quality(int shadows, int ao) { shadowsEnabled = shadows; aoEnabled = ao; }

static void blur_pass(RenderTexture2D a, RenderTexture2D b, float sx, float sy) {
    Vector2 tx = {1.0f / a.texture.width, 1.0f / a.texture.height};
    Vector2 h = {tx.x * sx, 0}, v = {0, tx.y * sy};
    SetShaderValue(shBlur, locBlurStep, &h, SHADER_UNIFORM_VEC2);
    blit(b, shBlur, a.texture);
    SetShaderValue(shBlur, locBlurStep, &v, SHADER_UNIFORM_VEC2);
    blit(a, shBlur, b.texture);
}

void post_present(const Env *e, float time, float wet, float rain) {
    if (!curW) return;
    Rectangle full = {0, 0, (float)curW, -(float)curH}, dst = {0, 0, (float)curW, (float)curH};

    // 0. Ambient occlusion at half resolution, blurred.
    if (aoEnabled) {
        BeginTextureMode(aoRT[0]);
        BeginShaderMode(shAO);
        set_sky_uniforms(shAO, locAO, e, time);
        DrawTexturePro(scene.texture, full, (Rectangle){0, 0, (float)aoRT[0].texture.width, (float)aoRT[0].texture.height}, (Vector2){0, 0}, 0, WHITE);
        EndShaderMode();
        EndTextureMode();
        blur_pass(aoRT[0], aoRT[1], 1.0f, 1.0f);
    }

    // 1. Atmosphere (alpha written as-is: it carries the ground mask), with sun shadows and AO.
    BeginTextureMode(hdr);
    rlSetBlendFactors(1, 0, 0x8006);
    rlSetBlendMode(BLEND_CUSTOM);
    BeginShaderMode(shAtmos);
    set_sky_uniforms(shAtmos, locAtmos, e, time);
    float shOn = shadowDrawn ? 1.0f : 0.0f, aoOn = aoEnabled ? 1.0f : 0.0f, shTexel = 1.0f / SHADOW_RES;
    SetShaderValueTexture(shAtmos, locShMap, shadowRT.depth);
    SetShaderValueTexture(shAtmos, locAoTex, aoRT[0].texture);
    SetShaderValueMatrix(shAtmos, locShVP, lightVP);
    SetShaderValue(shAtmos, locShAmb, &shadowAmb, SHADER_UNIFORM_VEC3);
    SetShaderValue(shAtmos, locShSun, &shadowSun, SHADER_UNIFORM_VEC3);
    SetShaderValue(shAtmos, locShOn, &shOn, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shAtmos, locShTexel, &shTexel, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shAtmos, locAoOn, &aoOn, SHADER_UNIFORM_FLOAT);
    DrawTexturePro(scene.texture, full, dst, (Vector2){0, 0}, 0, WHITE);
    EndShaderMode();
    rlSetBlendMode(BLEND_ALPHA);
    EndTextureMode();

    // 2-3. Wet surfaces: reflections at half resolution, streaky blur, composite.
    RenderTexture2D *lit = &hdr;
    if (wet > 0.0f) {
        BeginTextureMode(refl[0]);
        ClearBackground(BLANK);
        BeginShaderMode(shSSR);
        set_sky_uniforms(shSSR, locSSR, e, time);
        SetShaderValue(shSSR, locWet, &wet, SHADER_UNIFORM_FLOAT);
        SetShaderValue(shSSR, locRain, &rain, SHADER_UNIFORM_FLOAT);
        SetShaderValueV(shSSR, locRoads, roadRects, SHADER_UNIFORM_VEC4, nRoadRects);
        SetShaderValue(shSSR, locNRoads, &nRoadRects, SHADER_UNIFORM_INT);
        SetShaderValue(shSSR, locNHighway, &nHighwayRects, SHADER_UNIFORM_INT);
        SetShaderValue(shSSR, GetShaderLocation(shSSR, "broadway"), bwParams, SHADER_UNIFORM_VEC4);
        SetShaderValue(shSSR, GetShaderLocation(shSSR, "broadwayZ"), bwZ, SHADER_UNIFORM_VEC2);
        rlSetBlendFactors(1, 0, 0x8006);               // write rgba as-is (alpha carries wetness): ONE, ZERO, ADD
        rlSetBlendMode(BLEND_CUSTOM);
        DrawTexturePro(hdr.texture, full, (Rectangle){0, 0, (float)refl[0].texture.width, (float)refl[0].texture.height}, (Vector2){0, 0}, 0, WHITE);
        EndShaderMode();
        rlSetBlendMode(BLEND_ALPHA);
        EndTextureMode();
        rlSetBlendFactors(1, 0, 0x8006);
        rlSetBlendMode(BLEND_CUSTOM);
        blur_pass(refl[0], refl[1], 0.5f, 1.8f);       // wet asphalt stretches reflections vertically
        rlSetBlendMode(BLEND_ALPHA);

        BeginTextureMode(hdr2);
        BeginShaderMode(shComposite);
        SetShaderValueTexture(shComposite, locRefl, refl[0].texture);
        DrawTexturePro(hdr.texture, full, dst, (Vector2){0, 0}, 0, WHITE);
        EndShaderMode();
        EndTextureMode();
        lit = &hdr2;
    }

    // 4. Bloom: bright pass, then blur at 1/2, 1/4 and 1/8 resolution.
    Vector2 texel = {1.0f / curW, 1.0f / curH};
    float thr = 1.0f;
    SetShaderValue(shBright, locBrightTexel, &texel, SHADER_UNIFORM_VEC2);
    SetShaderValue(shBright, locBrightThr, &thr, SHADER_UNIFORM_FLOAT);
    blit(bl[0][0], shBright, lit->texture);
    Vector2 zero = {0, 0};
    for (int i = 0; i < 3; i++) {
        if (i > 0) { SetShaderValue(shBlur, locBlurStep, &zero, SHADER_UNIFORM_VEC2); blit(bl[i][0], shBlur, bl[i - 1][0].texture); }
        blur_pass(bl[i][0], bl[i][1], 2.1f, 2.1f);       // one pass at sqrt(2) the step = two passes at 1.5, half the draw calls
    }

    // 5. Present to the screen.
    BeginShaderMode(shFinal);
    SetShaderValueTexture(shFinal, locFinal[0], bl[0][0].texture);
    SetShaderValueTexture(shFinal, locFinal[1], bl[1][0].texture);
    SetShaderValueTexture(shFinal, locFinal[2], bl[2][0].texture);
    SetShaderValue(shFinal, locFinal[3], &texel, SHADER_UNIFORM_VEC2);
    SetShaderValue(shFinal, locFinal[4], &e->exposure, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shFinal, locFinal[5], &e->bloom, SHADER_UNIFORM_FLOAT);
    DrawTexturePro(lit->texture, full, (Rectangle){0, 0, (float)GetScreenWidth(), (float)GetScreenHeight()}, (Vector2){0, 0}, 0, WHITE);
    EndShaderMode();
}

void post_shutdown(void) {
    free_targets();
    UnloadShader(shEmissive); UnloadShader(shCityLight); UnloadShader(shBillboard); UnloadShader(shAtmos); UnloadShader(shSSR); UnloadShader(shComposite);
    UnloadShader(shBright); UnloadShader(shBlur); UnloadShader(shFinal);
    UnloadShader(shPaint); UnloadShader(shDepth); UnloadShader(shAO); UnloadShader(shWater);
    if (shadowReady) UnloadRenderTexture(shadowRT);
}
