// GLSL shared by the shaders.
#pragma once
#include "gfx/gfx_internal.h"

#define GLSL "#version 330\nin vec2 fragTexCoord;\nin vec4 fragColor;\nuniform sampler2D texture0;\nuniform vec4 colDiffuse;\nout vec4 finalColor;\n"
// Shared by the atmosphere and reflection passes.
#define SKY_GLSL \
    "uniform sampler2D depthTex;\n" \
    "uniform mat4 invVP, VP;\n" \
    "uniform vec3 camPos, sunDir, sunCol, zenith, horizon, horizonAway, fogCol;\n" \
    "uniform float fogDensity, fogFalloff, time;\n" \
    "float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n" \
    "float noise(vec2 p) { vec2 i = floor(p), f = fract(p); vec2 u = f * f * (3.0 - 2.0 * f);\n" \
    "  return mix(mix(hash(i), hash(i + vec2(1, 0)), u.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), u.x), u.y); }\n" \
    "float fbm(vec2 p) { float a = 0.5, s = 0.0; for (int i = 0; i < 5; i++) { s += a * noise(p); p = p * 2.03 + vec2(1.7, 9.2); a *= 0.5; } return s; }\n" \
    "vec3 horizonCol(vec3 r) {\n" \
    "  vec2 a = normalize(r.xz + 1e-5), b = normalize(sunDir.xz + 1e-5);\n" \
    "  return mix(horizonAway, horizon, pow(dot(a, b) * 0.5 + 0.5, 3.0)); }\n" \
    "vec3 sky(vec3 r, float detail) {\n" \
    "  float sd = max(dot(r, sunDir), 0.0);\n" \
    "  vec3 hz = horizonCol(r);\n" \
    "  vec3 c = mix(hz, zenith, pow(clamp(r.y, 0.0, 1.0), 0.5));\n" \
    "  c += sunCol * (pow(sd, 6.0) * 0.30 + pow(sd, 90.0) * 0.9);\n" \
    "  c += sunCol * smoothstep(0.99935, 0.9997, sd) * 10.0;\n" \
    "  if (r.y > 0.0) {\n" \
    "    vec2 p = r.xz / (r.y + 0.10) * 1.4 + vec2(time * 0.006, time * 0.002);\n" \
    "    float n = fbm(p);\n" \
    "    float cl = smoothstep(0.42, 0.80, n) * smoothstep(0.0, 0.18, r.y);\n" \
    "    float lit = pow(sd, 2.5);\n" \
    "    vec3 cc = mix(zenith * 1.3 + hz * 0.25, sunCol * 1.1 + hz * 0.5, lit) * (0.55 + 0.7 * (detail > 0.5 ? fbm(p * 2.3 + 5.0) : 0.5));\n" \
    "    c = mix(c, cc, cl * 0.9);\n" \
    "  } else c = mix(hz, fogCol, clamp(-r.y * 5.0, 0.0, 1.0));\n" \
    "  return c; }\n" \
    "vec3 worldAt(vec2 uv, float d) { vec4 w = invVP * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); return w.xyz / w.w; }\n"
