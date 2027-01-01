// The building facade and surface shader.
#include "gfx/shaders/city.h"
#include "gfx/shaders/common.h"

// City facades. The city mesh is plain vertex-coloured boxes with the lighting baked in; a wall whose
// vertex alpha is below 250 carries a facade style, and this shader draws that facade on it per pixel:
// a storefront floor with sign bands, then bays of windows above (curtain wall, punched masonry,
// ribbons, piers), each pane reflecting the sky or, when someone is in, lit from inside. Position
// along the wall comes from the object-space position and a normal rebuilt from its derivatives, so no
// extra vertex data is needed and the pattern stays put on a building that is collapsing.
// Styles 200 and up are plain materials instead (brick, boards, sheet steel, tiles, glass...): see material().
// Transform to eye space before projecting. With a combined MVP kilometres from the
// origin, clip z and w lose different low bits and trim can win the depth test over
// a door just 2 cm in front of it. Glowing panes use this same transform.
const char *CITY_VS =
    "#version 330\n"
    "in vec3 vertexPosition; in vec4 vertexColor;\n"
    "uniform mat4 matView, matProjection, matModel;\n"
    "out vec2 fragTexCoord; out vec4 fragColor; out vec3 objPos; out vec3 fragPos;\n"
    "void main() { fragTexCoord = vec2(0.0); fragColor = vertexColor; objPos = vertexPosition;\n"
    "  fragPos = (matModel * vec4(vertexPosition, 1.0)).xyz; gl_Position = matProjection * (matView * vec4(fragPos, 1.0)); }\n";
const char *CITY_FS = GLSL SKY_GLSL
    "in vec3 objPos; in vec3 fragPos;\n"
    "uniform float night;\n"
    "vec3 skyLite(vec3 r) {\n"
    "  float sd = max(dot(r, sunDir), 0.0);\n"
    "  return mix(horizonCol(r), zenith, pow(clamp(r.y, 0.0, 1.0), 0.5)) + sunCol * (pow(sd, 6.0) * 0.30 + pow(sd, 90.0) * 0.9); }\n"
    "float band(float f, float a, float b, float w) { return smoothstep(a - w, a + w, f) * (1.0 - smoothstep(b - w, b + w, f)); }\n"
    // Building materials (styles 200 and up): the wall or roof colour comes in already lit, and this
    // lays the surface on it in metres: brick courses, lapped boards, render, ribbed sheet, concrete
    // panels, tiles, slates, glass that mirrors the sky, plank doors. Each fades to its average colour
    // once its pattern is smaller than a pixel.
    "float lum(vec3 c) { return dot(c, vec3(0.30, 0.59, 0.11)); }\n"
    "vec3 material(float st, vec3 base) {\n"
    "  vec3 N = normalize(cross(dFdx(objPos), dFdy(objPos)));\n"
    "  vec3 V = normalize(fragPos - camPos);\n"
    "  if (dot(N, V) > 0.0) N = -N;\n"
    "  float up = abs(N.y);\n"
    "  vec2 p;\n"                                               // metres across the surface and up it
    "  if (up > 0.97) p = objPos.xz;\n"
    "  else { vec3 H = normalize(vec3(N.x, 0.0, N.z)); p = vec2(dot(objPos, vec3(-H.z, 0.0, H.x)), objPos.y / max(sqrt(1.0 - N.y * N.y), 0.25)); }\n"
    "  vec2 px = max(fwidth(p), vec2(1e-4));\n"
    "  float blot = fbm(p * 0.45 + st);\n"                      // weathering: broad patches
    "  float streak = noise(vec2(p.x * 1.2, p.y * 0.13) + st);\n"   // and runs down the wall
    "  vec3 col = base;\n"
    "  bool roofing = st > 202.5 && st < 203.5 || st > 204.5 && st < 206.5;\n"
    "  if (up > 0.5 && !roofing) {\n"                           // a flat roof: felt and grit
    "    col = base * (0.84 + 0.20 * noise(p * 9.0)) * (0.88 + 0.24 * blot);\n"
    "    col *= 1.0 - 0.12 * (1.0 - band(fract(p.x / 1.0), 0.03, 0.97, px.x));\n"
    "  } else if (st < 200.5) {\n"                              // brick, stretcher bond
    "    const vec2 B = vec2(0.29, 0.095);\n"
    "    float row = floor(p.y / B.y);\n"
    "    vec2 q = vec2(p.x / B.x + 0.5 * mod(row, 2.0), p.y / B.y), id = floor(q), f = fract(q), w = px / B;\n"
    "    float brick = band(f.x, 0.035, 0.965, w.x) * band(f.y, 0.11, 0.89, w.y);\n"
    "    vec3 bc = base * (0.78 + 0.44 * hash(id + st));\n"
    "    bc = mix(bc, bc * vec3(0.72, 0.68, 0.70), step(0.93, hash(id + 7.3)));\n"      // overburnt ones
    "    bc *= 0.93 + 0.14 * noise(p * 42.0);\n"
    "    vec3 mortar = base * 0.35 + vec3(lum(base)) * 0.80;\n"
    "    col = mix(mix(mortar, bc, brick), mix(mortar, base, 0.80), smoothstep(0.30, 1.2, w.y));\n"
    "    col *= (0.88 + 0.22 * blot) * (0.94 + 0.10 * streak);\n"
    "  } else if (st < 201.5) {\n"                              // lapped boards
    "    float q = p.y / 0.17, row = floor(q), f = fract(q), w = px.y / 0.17;\n"
    "    float k = (1.0 - 0.32 * smoothstep(0.70, 0.98, f)) * (1.0 + 0.07 * (1.0 - smoothstep(0.0, 0.14, f)));\n"
    "    k *= 0.95 + 0.10 * noise(vec2(p.x * 2.5 + row * 13.7, row));\n"
    "    k *= 1.0 - 0.25 * (1.0 - band(fract(p.x / 3.6 + hash(vec2(row, st))), 0.004, 0.996, px.x / 3.6));\n"   // butt joints
    "    col = base * mix(k, 0.93, smoothstep(0.30, 1.1, w)) * (0.94 + 0.10 * blot);\n"
    "  } else if (st < 202.5) {\n"                              // render
    "    col = base * (0.88 + 0.14 * fbm(p * 5.0) + 0.10 * blot) * (0.93 + 0.12 * streak);\n"
    "  } else if (st < 203.5) {\n"                              // ribbed steel sheet
    "    float a = p.x / 0.22, w = px.x / 0.22;\n"
    "    float k = 0.90 + 0.16 * sin(6.2831 * a) * (1.0 - smoothstep(0.22, 0.65, w));\n"
    "    k *= 0.95 + 0.10 * hash(vec2(floor(a / 4.0), floor(p.y / 2.6)) + st);\n"                                // sheet to sheet
    "    k *= 1.0 - 0.22 * (1.0 - band(fract(p.y / 2.6), 0.012, 0.988, px.y / 2.6));\n"                          // laps
    "    col = base * k * (0.90 + 0.16 * streak) * (0.95 + 0.08 * blot);\n"
    "  } else if (st < 204.5) {\n"                              // concrete panels
    "    const vec2 P = vec2(2.4, 1.35);\n"
    "    vec2 q = p / P, id = floor(q), f = fract(q), w = px / P;\n"
    "    float joint = 1.0 - band(f.x, 0.007, 0.993, w.x) * band(f.y, 0.012, 0.988, w.y);\n"
    "    vec2 t = (fract(q * 2.0) - 0.5) * P * 0.5;\n"
    "    float tie = (1.0 - smoothstep(0.025, 0.045, length(t))) * (1.0 - smoothstep(0.01, 0.04, px.y));\n"     // formwork tie holes
    "    col = base * (0.93 + 0.10 * hash(id + st)) * (0.88 + 0.20 * blot) * (0.96 + 0.07 * noise(p * 18.0)) * (0.90 + 0.16 * streak);\n"
    "    col *= (1.0 - 0.42 * joint) * (1.0 - 0.35 * tie);\n"
    "  } else if (st < 205.5) {\n"                              // clay pantiles
    "    const vec2 T = vec2(0.27, 0.33);\n"
    "    vec2 q = p / T, id = floor(q), f = fract(q), w = px / T;\n"
    "    float k = (0.80 + 0.26 * sin(3.14159 * f.x)) * (1.0 - 0.38 * smoothstep(0.72, 1.0, f.y));\n"
    "    k *= 0.82 + 0.34 * hash(id + st);\n"
    "    col = base * mix(k, 0.90, smoothstep(0.30, 1.1, max(w.x, w.y))) * (0.86 + 0.26 * blot);\n"
    "  } else if (st < 206.5) {\n"                              // slates
    "    const vec2 T = vec2(0.42, 0.26);\n"
    "    float row = floor(p.y / T.y);\n"
    "    vec2 q = vec2(p.x / T.x + 0.5 * mod(row, 2.0), p.y / T.y), id = floor(q), f = fract(q), w = px / T;\n"
    "    float k = band(f.x, 0.02, 0.98, w.x) * 0.25 + 0.75;\n"
    "    k *= (1.0 - 0.30 * smoothstep(0.80, 1.0, f.y)) * (0.84 + 0.30 * hash(id + st));\n"
    "    col = base * mix(k, 0.92, smoothstep(0.30, 1.1, max(w.x, w.y))) * (0.88 + 0.22 * blot);\n"
    "  } else if (st < 207.5) {\n"                              // window glass
    "    vec3 Nh = normalize(vec3(N.x, 0.0, N.z) + vec3(1e-5, 0.0, 0.0));\n"
    "    vec3 R = reflect(V, Nh);\n"
    "    vec3 refl = pow(skyLite(normalize(vec3(R.x, abs(R.y) * 0.7 + 0.04, R.z))), vec3(1.0 / 2.2));\n"
    "    float open = smoothstep(-0.10, 0.22, R.y + 0.22 * (noise(vec2(p.x * 0.6 + st, 2.0)) - 0.5));\n"        // sky above, the street's dark shapes below
    "    refl = mix(vec3(lum(refl)) * vec3(0.34, 0.38, 0.34), refl, open);\n"
    "    float F = clamp(0.14 + 0.86 * pow(1.0 - max(dot(-V, Nh), 0.0), 4.0), 0.0, 1.0);\n"
    "    col = mix(base * (0.55 + 0.25 * noise(p * 1.7)), refl * 0.9, F * 0.75 + 0.18);\n"
    "  } else {\n"                                              // plank door
    "    float q = p.x / 0.14, f = fract(q), w = px.x / 0.14;\n"
    "    col = base * (0.88 + 0.22 * hash(vec2(floor(q), st))) * (0.92 + 0.14 * noise(vec2(p.x * 70.0, p.y * 3.0)));\n"
    "    col *= 1.0 - 0.45 * (1.0 - band(f, 0.07, 0.93, w)) * (1.0 - smoothstep(0.3, 1.0, w));\n"
    "  }\n"
    "  return col;\n"
    "}\n"
    "void main() {\n"
    "  float st = floor(fragColor.a * 255.0 + 0.5);\n"
    "  vec3 base = fragColor.rgb;\n"
    "  if (st > 249.5) { finalColor = vec4(base, 1.0); return; }\n"
    "  if (st > 199.5) { finalColor = vec4(material(st, base), 1.0); return; }\n"
    "  vec3 N = normalize(cross(dFdx(objPos), dFdy(objPos)));\n"
    "  if (abs(N.y) > 0.5) { finalColor = vec4(base, 1.0); return; }\n"
    "  vec3 V = normalize(fragPos - camPos);\n"
    "  if (dot(N, V) > 0.0) N = -N;\n"
    "  N = normalize(vec3(N.x, 0.0, N.z));\n"
    "  vec3 T = vec3(-N.z, 0.0, N.x);\n"
    "  float u = dot(objPos, T), v = objPos.y;\n"
    "  float sid = st + dot(abs(N.xz), vec2(3.0, 7.0));\n"    // differs between a building's faces
    // Style: bay width, floor height, window width and height as fractions, glazing tint.
    "  float bay = 3.0, fl = 3.6, wx = 0.6, wy = 0.6, y0 = 0.2; vec3 tint = vec3(0.10, 0.13, 0.17);\n"
    "  if (st < 1.5) { bay = 1.6; fl = 3.9; wx = 0.90; wy = 0.76; y0 = 0.12; tint = vec3(0.16, 0.26, 0.38); }\n"        // blue curtain wall
    "  else if (st < 2.5) { bay = 2.7; fl = 3.3; wx = 0.44; wy = 0.54; y0 = 0.24; }\n"                                   // brick, punched windows
    "  else if (st < 3.5) { bay = 3.3; fl = 3.7; wx = 0.56; wy = 0.60; y0 = 0.20; }\n"                                   // limestone
    "  else if (st < 4.5) { bay = 1.4; fl = 4.0; wx = 0.78; wy = 0.90; y0 = 0.05; tint = vec3(0.05, 0.06, 0.08); }\n"    // dark piers, glass strips
    "  else if (st < 5.5) { bay = 6.0; fl = 3.5; wx = 0.96; wy = 0.50; y0 = 0.28; }\n"                                   // concrete, ribbon windows
    "  else { bay = 2.0; fl = 3.9; wx = 0.88; wy = 0.82; y0 = 0.09; tint = vec3(0.13, 0.26, 0.23); }\n"                  // green glass
    "  float shade = clamp(max(base.r, max(base.g, base.b)) * 1.5, 0.35, 1.0);\n"
    "  vec3 R = reflect(V, N);\n"
    "  vec3 refl = pow(skyLite(normalize(vec3(R.x, abs(R.y) * 0.7 + 0.04, R.z))), vec3(1.0 / 2.2));\n"
    "  refl *= mix(0.35, 1.0, smoothstep(6.0, 70.0, v));\n"   // low floors mirror the dark street canyon, not the sky
    "  float F = clamp(0.22 + 0.78 * pow(1.0 - max(dot(-V, N), 0.0), 4.0), 0.0, 1.0);\n"
    "  vec3 col;\n"
    "  const float GF = 5.4;\n"
    "  if (v < GF) {\n"                                         // street level: shopfronts under a sign band
    "    float shop = floor(u / 9.0 + sid);\n"
    "    float hs = hash(vec2(shop, sid));\n"
    "    float fu = fract(u / 4.5), w = fwidth(u / 4.5);\n"
    "    float pane = band(fu, 0.04, 0.96, w) * band(v, 0.55, 3.55, fwidth(v));\n"
    "    vec3 inside = mix(vec3(1.0, 0.80, 0.52), vec3(0.80, 0.90, 1.0), step(0.7, hs)) * (0.55 + 0.6 * hash(vec2(shop, 4.0)));\n"
    "    float open = step(0.25, hash(vec2(shop, 9.0)));\n"
    "    inside *= (0.30 + 0.70 * smoothstep(0.5, 3.4, v)) * (0.62 + 0.55 * hash(floor(vec2(u * 1.3, v * 1.6)) + shop));\n"   // shelves and displays
    "    vec3 glass = mix(tint * 0.5 * shade + inside * (0.16 + 0.08 * open), refl * 0.8, F * 0.7);\n"
    "    glass = mix(glass, inside * (0.70 + 0.75 * night), open * (0.45 + 0.50 * night) * (1.0 - F * 0.5));\n"
    "    vec3 sign = 0.5 + 0.5 * cos(6.2831 * (hs + vec3(0.0, 0.33, 0.67)));\n"
    "    sign = mix(sign, vec3(dot(sign, vec3(0.33))), 0.35) * (0.80 * shade + 1.3 * night * step(0.2, hs));\n"
    "    float sb = band(v, 3.95, 4.95, fwidth(v)) * band(fract(u / 9.0 + sid), 0.05, 0.95, fwidth(u / 9.0)) * step(0.15, hs);\n"
    "    col = mix(base * 0.80, glass, pane);\n"
    "    col = mix(col, sign, sb);\n"
    "    col *= 0.55 + 0.45 * smoothstep(0.0, 0.5, v);\n"      // grime at the pavement
    "  } else {\n"
    "    vec2 q = vec2(u / bay + sid * 0.37, (v - GF) / fl);\n"
    "    vec2 cell = floor(q), f = fract(q), w = fwidth(q);\n"
    "    float win = band(f.x, 0.5 - wx * 0.5, 0.5 + wx * 0.5, w.x) * band(f.y, y0, y0 + wy, w.y);\n"
    "    float r = hash(cell + sid);\n"
    "    vec3 glass = mix(tint * shade * (0.55 + 0.5 * hash(cell + 3.3)), refl, F);\n"
    "    glass *= 1.0 - 0.35 * step(0.80, hash(cell + 6.1)) * step(f.y, y0 + wy * (0.4 + 0.5 * hash(cell + 1.7)));\n"   // some blinds half down
    // Lit rooms: whole floors of offices tend to be on together; flats come on one by one.
    "    float office = step(st, 1.5) + step(3.5, st) * step(st, 4.5) + step(5.5, st);\n"
    "    float floorOn = hash(vec2(cell.y, sid));\n"
    "    float p = night * mix(0.34, 0.20 + 0.55 * step(0.45, floorOn), office) + (1.0 - night) * 0.03;\n"
    "    float on = step(1.0 - p, r);\n"
    "    vec3 lamp = mix(vec3(1.0, 0.76, 0.46), vec3(0.78, 0.90, 1.0), max(step(0.80, hash(cell + 9.1)), office * step(0.3, hash(cell + 2.9))));\n"
    "    float fy = clamp((f.y - y0) / wy, 0.0, 1.0);\n"
    "    vec3 room = lamp * (0.75 + 1.25 * hash(cell + 5.3)) * (0.45 + 0.55 * smoothstep(0.15, 0.95, fy)) * (0.7 + 0.3 * night);\n"
    "    room *= 1.0 - 0.45 * step(0.55, hash(cell + 7.7)) * step(fy, 0.42);\n"   // furniture against the glass
    "    glass = mix(glass, room, on * (1.0 - 0.35 * F));\n"
    "    vec3 wall = base * (1.0 - 0.10 * step(f.y, 0.05)) * (0.94 + 0.12 * hash(cell * 0.5 + 11.0));\n"   // floor lines, weathering
    "    col = mix(wall, glass, win);\n"
    // Far away the bays shrink below a pixel: fade to the facade's average instead of shimmering.
    "    float lod = clamp(1.6 - max(w.x, w.y) * 3.2, 0.0, 1.0);\n"
    "    vec3 avgGlass = mix(mix(tint * shade * 0.8, refl, F), lamp * 1.3, p * 0.85);\n"
    "    col = mix(mix(base, avgGlass, wx * wy * 0.95), col, lod);\n"
    "  }\n"
    "  finalColor = vec4(col, 1.0);\n"
    "}\n";
