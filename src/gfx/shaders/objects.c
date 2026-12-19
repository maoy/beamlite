// Shaders for glowing things, billboards and vehicle paint.
#include "gfx/shaders/objects.h"
#include "gfx/shaders/common.h"

const char *EMISSIVE_FS = GLSL
    "uniform float intensity;\n"
    "void main() { vec4 c = fragColor * colDiffuse; finalColor = vec4(c.rgb * intensity, c.a); }\n";

// Animated LED billboards. Original abstract content only: no real brands. Per-vertex data:
// texcoord = position on the screen in metres (x across, y up); colour r = seed, g = style,
// b = width / 64, a = height / 64. Each screen cycles through "spots" every 6-9 seconds.
const char *BILLBOARD_FS = GLSL
    "uniform float time, intensity;\n"
    "float h1(float n) { return fract(sin(n * 12.9898) * 43758.5453); }\n"
    "float h2(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }\n"
    "vec3 pal(float t) { return 0.55 + 0.45 * cos(6.2831 * (t + vec3(0.0, 0.33, 0.67))); }\n"
    // A blocky 3x5 glyph, so rows of them read as text from a distance.
    "float glyph(vec2 c, float id) {\n"
    "  if (c.x < 0.12 || c.x > 0.88 || c.y < 0.1 || c.y > 0.9) return 0.0;\n"
    "  vec2 g = floor(vec2((c.x - 0.12) / 0.76 * 3.0, (c.y - 0.1) / 0.8 * 5.0));\n"
    "  return step(0.45, h2(g + id * 7.13));\n"
    "}\n"
    "float textRow(vec2 m, float h, float speed, float seed, float t) {\n"   // a row of glyphs of height h
    "  vec2 q = vec2(m.x + t * speed, m.y) / vec2(h * 0.62, h);\n"
    "  float id = floor(q.x) + seed * 31.0;\n"
    "  if (h2(vec2(id, seed)) < 0.18) return 0.0;\n"            // word gaps
    "  return glyph(fract(q), id);\n"
    "}\n"
    "void main() {\n"
    "  vec2 m = fragTexCoord;\n"
    "  float seed = floor(fragColor.r * 255.0 + 0.5), style = floor(fragColor.g * 255.0 + 0.5);\n"
    "  float W = fragColor.b * 64.0, H = fragColor.a * 64.0;\n"
    "  vec2 uv = m / vec2(W, H);\n"
    "  float t = time + seed * 3.7;\n"
    "  float period = 6.0 + 3.0 * h1(seed);\n"
    "  float spot = floor(t / period), ph = fract(t / period);\n"
    "  float k = h1(seed * 1.7 + spot * 3.1);\n"
    "  vec3 a = pal(k), b = pal(k + 0.3 + 0.2 * h1(spot)), col;\n"
    "  if (style < 0.5) {\n"                                    // brand spot: gradient, big shape, slogan
    "    col = mix(a * 0.35, b, uv.y);\n"
    "    vec2 c = vec2(0.30 + 0.40 * h1(spot + seed), 0.62);\n"
    "    vec2 d = (uv - c) * vec2(W / H, 1.0);\n"
    "    float shape = h1(spot * 5.0 + seed) < 0.5 ? length(d) - 0.24 : max(abs(d.x), abs(d.y)) - 0.2;\n"
    "    col = mix(col, vec3(1.0), smoothstep(0.02, -0.02, shape) * (0.75 + 0.25 * sin(t * 3.0)));\n"
    "    if (uv.y < 0.26) col = mix(vec3(0.03), b * 1.2, textRow(m, H * 0.16, 0.0, seed + spot, 0.0));\n"
    "  } else if (style < 1.5) {\n"                             // ticker: scrolling rows of text
    "    float row = floor(uv.y * 3.0);\n"
    "    vec3 inkc = row < 1.0 ? vec3(1.0, 0.75, 0.2) : row < 2.0 ? vec3(0.4, 1.0, 0.6) : vec3(0.9);\n"
    "    float on = textRow(vec2(m.x, mod(m.y, H / 3.0)), H / 3.0 * 0.7, 6.0 + row * 2.0, seed + row, t);\n"
    "    col = mix(vec3(0.02, 0.02, 0.05), inkc, on);\n"
    "  } else if (style < 2.5) {\n"                             // video wall: tiles of colour cycling and wiping
    "    vec2 tile = floor(m / 1.6);\n"
    "    float n = h2(tile + spot);\n"
    "    col = pal(n + t * 0.05) * (0.4 + 0.6 * step(0.5, fract(uv.x * 0.5 + uv.y * 0.3 - ph * 1.5)));\n"
    "    col = mix(col, a, 0.4);\n"
    "  } else {\n"                                               // product spot: sweeping diagonal bands and a flash
    "    float band = sin((uv.x * W + uv.y * H) * 0.35 - t * 2.5);\n"
    "    col = mix(a, b, 0.5 + 0.5 * band);\n"
    "    col *= 0.6 + 0.4 * smoothstep(0.6, 0.9, abs(band));\n"
    "    col += vec3(1.0) * smoothstep(0.96, 1.0, fract(t / period * 2.0)) * 0.8;\n"
    "    if (uv.y > 0.78) col = mix(col * 0.2, vec3(1.0), textRow(m - vec2(0.0, H * 0.78), H * 0.14, 0.0, seed * 2.0 + spot, 0.0));\n"
    "  }\n"
    "  vec2 px = fract(m * 3.0);\n"                                // LED pixel grid, and a dark bezel
    "  col *= 0.82 + 0.18 * step(0.25, px.x) * step(0.25, px.y);\n"
    "  float bez = step(0.15, m.x) * step(0.15, m.y) * step(m.x, W - 0.15) * step(m.y, H - 0.15);\n"
    "  finalColor = vec4(col * intensity * bez + vec3(0.02) * (1.0 - bez), 1.0);\n"
    "}\n";

// Vehicle paint: per-pixel lighting for everything drawn between post_paint_begin/end. Vertex colour
// rgb is the albedo; its alpha selects the material (the shader always writes alpha 1):
//   255 unlit (colour as given)   250 clear-coated paint   245 flame livery over the paint
//   240 chrome   235 glass   230 satin trim   225 matte (rubber, cloth)   220 brushed stainless
//   215 gloss paint (airliners)
// Diffuse light matches the baked vertex lighting of the world (ambient + sun, display space); on top
// come a Fresnel reflection of the procedural sky and ground and a sun highlight.
const char *PAINT_VS =
    "#version 330\n"
    "in vec3 vertexPosition; in vec2 vertexTexCoord; in vec3 vertexNormal; in vec4 vertexColor;\n"
    "uniform mat4 mvp;\n"
    "out vec2 fragTexCoord; out vec4 fragColor; out vec3 fragPos; out vec3 fragNormal;\n"
    "void main() { fragTexCoord = vertexTexCoord; fragColor = vertexColor; fragPos = vertexPosition; fragNormal = vertexNormal;\n"
    "  gl_Position = mvp * vec4(vertexPosition, 1.0); }\n";
const char *PAINT_FS = GLSL SKY_GLSL
    "in vec3 fragPos; in vec3 fragNormal;\n"
    "uniform vec3 bakeAmb, bakeSun, groundCol;\n"
    "uniform float lampGlow;\n"
    "vec3 envAt(vec3 r) {\n"                                    // what a mirror sees: sky above, the ground below
    "  vec3 up = sky(normalize(vec3(r.x, max(r.y, 0.0), r.z)), 0.0);\n"
    "  vec3 dn = mix(groundCol * 0.7, groundCol * 1.25 + horizonCol(r) * 0.22, smoothstep(-0.45, 0.0, r.y));\n"
    "  vec2 gp = r.xz / max(-r.y, 0.04);\n"                     // where the ray meets the ground: mottle it like road and verge
    "  dn *= 0.72 + 0.56 * noise(gp * 0.9 + 3.0) * smoothstep(0.0, -0.08, r.y);\n"
    "  float az = atan(r.z, r.x);\n"                             // a dark skyline (trees, roofs) along the horizon
    "  float skyline = 0.035 + 0.075 * noise(vec2(az * 9.0, 1.7)) + 0.05 * step(0.62, noise(vec2(az * 23.0, 8.3)));\n"
    "  up = mix(groundCol * 0.45, up, smoothstep(skyline - 0.012, skyline + 0.012, r.y));\n"
    "  dn += vec3(1.0, 0.72, 0.42) * lampGlow * (0.10 + 0.25 * smoothstep(0.90, 1.0, sin(r.x * 23.0) * sin(r.z * 19.0))) * smoothstep(-0.30, -0.02, r.y);\n"
    "  return mix(dn, up, smoothstep(-0.02, 0.03, r.y)); }\n"
    "vec3 envRough(vec3 r, float rough) {\n"
    "  vec3 a = envAt(r);\n"
    "  if (rough < 0.12) return a;\n"
    "  vec3 avg = mix(groundCol, 0.5 * (zenith + horizonAway), smoothstep(-0.6, 0.6, r.y));\n"
    "  return mix(a, avg, clamp(rough * 1.6, 0.0, 1.0)); }\n"
    "vec3 flames(vec2 t, vec3 base) {\n"                        // t.x: metres behind the nose; t.y: height around the body
    "  float s = t.x + 0.10 * sin(t.y * 7.0 + t.x * 2.3);\n"
    "  float w = t.y * 2.3 + 0.30 * sin(t.x * 1.3 + t.y * 2.0);\n"
    "  float id = floor(w), lane = fract(w);\n"
    "  float tri = 1.0 - abs(lane * 2.0 - 1.0);\n"
    "  float len = 1.2 + 3.0 * hash(vec2(id, 7.3));\n"
    "  float d = 0.70 + len * pow(tri, 0.75) - s;\n"            // > 0 inside a tongue of flame
    "  vec3 fl = mix(vec3(0.95, 0.36, 0.05), vec3(0.74, 0.04, 0.03), smoothstep(0.0, 1.3, d));\n"
    "  vec3 c = mix(base, fl, smoothstep(0.0, 0.025, d));\n"
    "  float w2 = t.y * 3.1 + 1.7 + 0.25 * sin(t.x * 1.9);\n"   // ghost flames further back, tone on tone
    "  float d2 = 2.2 + (1.0 + 2.5 * hash(vec2(floor(w2), 3.1))) * pow(1.0 - abs(fract(w2) * 2.0 - 1.0), 0.8) - s;\n"
    "  c = mix(c, c * 1.5 + vec3(0.02, 0.03, 0.10), smoothstep(0.0, 0.03, d2) * (1.0 - smoothstep(0.0, 0.025, d)) * 0.55);\n"
    "  return mix(c, vec3(1.0, 0.72, 0.22), smoothstep(0.022, 0.006, abs(d - 0.012)) * 0.85); }\n"
    "void main() {\n"
    "  float m = fragColor.a * 255.0;\n"
    "  if (m > 252.5) { finalColor = vec4(fragColor.rgb, 1.0); return; }\n"
    "  vec3 N = normalize(fragNormal), V = normalize(camPos - fragPos);\n"
    "  if (dot(N, V) < 0.0) N = -N;\n"
    "  vec3 alb = fragColor.rgb;\n"
    "  float metal = 0.0, rough = 0.6, coat = 0.0, f0 = 0.04;\n"
    "  if (m > 247.5) { coat = 1.0; f0 = 0.05; }\n"
    "  else if (m > 242.5) { alb = flames(fragTexCoord, alb); coat = 1.0; f0 = 0.06; }\n"
    "  else if (m > 237.5) { metal = 1.0; rough = 0.04; }\n"
    "  else if (m > 232.5) { coat = 1.0; f0 = 0.09; }\n"
    "  else if (m > 227.5) { coat = 0.30; rough = 0.5; }\n"
    "  else if (m > 222.5) { coat = 0.0; }\n"
    "  else if (m > 217.5) { metal = 1.0; rough = 0.30; }\n"
    "  else { coat = 0.60; }\n"
    "  float ndl = max(dot(N, sunDir), 0.0), ndv = max(dot(N, V), 0.0);\n"
    "  vec3 light = bakeAmb + 0.10 * max(N.y, 0.0) * vec3(1.0, 1.0, 1.2) + bakeSun * ndl;\n"
    "  vec3 lin = pow(alb * light, vec3(2.2)) * (1.0 - metal);\n"
    "  vec3 R = reflect(-V, N);\n"
    "  float fr = pow(1.0 - ndv, 5.0);\n"
    "  vec3 H = normalize(V + sunDir);\n"
    "  float ndh = max(dot(N, H), 0.0);\n"
    "  if (metal > 0.5) {\n"
    "    vec3 tint = mix(pow(alb, vec3(2.2)), vec3(1.0), fr);\n"
    "    float shin = mix(900.0, 40.0, clamp(rough * 3.0, 0.0, 1.0));\n"
    "    lin = envRough(R, rough) * tint * (rough > 0.12 ? 0.80 : 0.92) + sunCol * tint * pow(ndh, shin) * (rough > 0.12 ? 0.30 : 6.0) * step(0.0, sunDir.y + 0.2);\n"
    "  } else {\n"
    "    float F = (f0 + (1.0 - f0) * fr) * coat;\n"
    "    lin = lin * (1.0 - F) + envRough(R, coat > 0.9 ? 0.0 : 0.35) * F;\n"
    "    lin += sunCol * (pow(ndh, 420.0) * 2.2 * coat + pow(ndh, 24.0) * 0.05) * ndl;\n"
    "  }\n"
    "  finalColor = vec4(pow(max(lin, 0.0), vec3(1.0 / 2.2)), 1.0);\n"
    "}\n";

// Paint on the ground (gfx/markings.c). Its vertex alpha says how wide the stripe is and along which
// world axis: 1..126 across x, 129..254 across z, in 2 cm steps; 0, 128 and 255 (paint laid any other way) never fade. A stripe that
// covers less than a pixel and a half on screen is faded to what it covers, so distant runway lines
// thin out smoothly instead of landing on a pixel row one frame and between rows the next.
const char *MARKINGS_VS =
    "#version 330\n"
    "in vec3 vertexPosition; in vec4 vertexColor;\n"
    "uniform mat4 mvp;\n"
    "out vec4 fragColor; out vec3 fragPos;\n"
    "void main() { fragColor = vertexColor; fragPos = vertexPosition; gl_Position = mvp * vec4(vertexPosition, 1.0); }\n";
const char *MARKINGS_FS =
    "#version 330\n"
    "in vec4 fragColor; in vec3 fragPos;\n"
    "out vec4 finalColor;\n"
    "void main() {\n"
    "  float code = floor(fragColor.a * 255.0 + 0.5), cov = 1.0;\n"
    "  if (code > 0.5 && code < 254.5 && abs(code - 128.0) > 0.5) {\n"
    "    float a = code < 128.0 ? fragPos.x : fragPos.z, w = 0.02 * mod(code, 128.0);\n"
    "    float px = w / max(length(vec2(dFdx(a), dFdy(a))), 1e-6);\n"   // how many pixels the stripe spans
    "    cov = clamp(px / 1.5, 0.0, 1.0);\n"
    "  }\n"
    "  finalColor = vec4(fragColor.rgb, cov);\n"
    "}\n";
