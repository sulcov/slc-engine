#include "renderer.h"
#include "profiler.h"
#include <cstdio>
#include <cstring>
#include <algorithm>
#include "image.h"
#include "fonts_embedded.h"
#include "../third_party/stb/stb_image.h"
#include <cmath>
#include <vector>

// ---------------------------------------------------------------- shaders

// every object is an instance: its matrix and material come with it (many objects in one draw call)
static const char* MESH_VS = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in vec2 aUV;
layout(location = 4) in vec4 iModel0;
layout(location = 5) in vec4 iModel1;
layout(location = 6) in vec4 iModel2;
layout(location = 7) in vec4 iModel3;
layout(location = 8) in vec3 iNormal0;
layout(location = 9) in vec3 iNormal1;
layout(location = 10) in vec3 iNormal2;
layout(location = 11) in vec3 iTint;
layout(location = 12) in vec3 iObjScale;
layout(location = 13) in vec4 iParams0;   // checker, emissive, glow power, alpha
layout(location = 14) in vec4 iParams1;   // roughness, metalness, material, texture scale
uniform mat4 uViewProj;
out vec3 vWorld;
out vec3 vNormal;
out vec3 vColor;
out vec2 vUV;
out vec3 vObjPos;
out vec3 vObjNormal;
flat out vec3 vTint;
flat out vec3 vObjScale;
flat out vec4 vParams0;
flat out vec4 vParams1;
void main() {
    mat4 model = mat4(iModel0, iModel1, iModel2, iModel3);
    vec4 w = model * vec4(aPos, 1.0);
    vWorld = w.xyz;
    vNormal = mat3(iNormal0, iNormal1, iNormal2) * aNormal;
    vColor = aColor;
    vUV = aUV;
    vObjPos = aPos * iObjScale;
    vObjNormal = aNormal;
    vTint = iTint;
    vObjScale = iObjScale;
    vParams0 = iParams0;
    vParams1 = iParams1;
    gl_Position = uViewProj * w;
}
)";

static const char* MESH_FS = R"(#version 330 core
#define MAX_POINTS 16
in vec3 vWorld;
in vec3 vNormal;
in vec3 vColor;
in vec2 vUV;
in vec3 vObjPos;
in vec3 vObjNormal;
flat in vec3 vTint;
flat in vec3 vObjScale;
flat in vec4 vParams0;
flat in vec4 vParams1;
#define uTint vTint
#define uObjScale vObjScale
#define uChecker vParams0.x
#define uEmissive vParams0.y
#define uGlowPower vParams0.z
#define uAlpha vParams0.w
#define uRoughness vParams1.x
#define uMetalness vParams1.y
#define uMaterial int(vParams1.z + 0.5)
#define uTexScale vParams1.w
uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform vec3 uAmbient;
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform float uFlashOn;
uniform vec3 uFlashDir;
uniform float uShadowOn;
uniform float uShadowStrength;
uniform float uShadowTexel;          // 1 / size of one cascade
uniform sampler2DShadow uShadowMap;  // 2 x 2 cascades
uniform mat4 uCascadeVP[4];
uniform vec4 uCascadeRadius;
uniform float uShadowSoft;           // blur radius in meters
uniform int uPointCount;
uniform vec3 uPointPos[MAX_POINTS];
uniform vec3 uPointColor[MAX_POINTS];
uniform float uPointRange[MAX_POINTS];
uniform vec3 uPointDir[MAX_POINTS];
uniform vec2 uPointSpot[MAX_POINTS];  // cos of the outer and inner edge; x < -1.5 = all directions
uniform int uPointShadow[MAX_POINTS]; // shadow slot or -1
uniform sampler2DShadow uLampMap;     // 6 faces x 4 lamps
uniform vec4 uLampInfo[4];            // position, range
uniform vec3 uLampDir[4];             // spot direction
uniform float uLampK[4];              // spot: 1 / tan(half the field of view); 0 = point light
uniform sampler2D uTex;
uniform int uTexMode;
uniform sampler2D uNormalTex;
uniform int uHasNormal;
uniform vec3 uSkyTop;
uniform vec3 uSkyHorizon;
uniform int uDirect;          // 1: no post-processing, tone map here
uniform float uExposure;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 fragNormal;   // world normal (0..1), roughness + 2 * metal

const float PI = 3.14159265;

vec3 lin(vec3 c) { return pow(max(c, vec3(0.0)), vec3(2.2)); }

float hash(vec3 p) {
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}
float noise(vec3 x) {
    vec3 i = floor(x);
    vec3 f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(hash(i), hash(i + vec3(1, 0, 0)), f.x), mix(hash(i + vec3(0, 1, 0)), hash(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(hash(i + vec3(0, 0, 1)), hash(i + vec3(1, 0, 1)), f.x), mix(hash(i + vec3(0, 1, 1)), hash(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}
float fbm(vec3 p) {
    float a = 0.5, s = 0.0;
    for (int i = 0; i < 4; ++i) { s += a * noise(p); p = p * 2.03 + vec3(1.7, 9.2, 3.1); a *= 0.5; }
    return s;
}

// bumps from a height pattern, without tangents (screen-space derivatives)
vec3 bump(vec3 N, vec3 pos, float h, float strength) {
    vec3 dpdx = dFdx(pos), dpdy = dFdy(pos);
    float dhdx = dFdx(h) * strength, dhdy = dFdy(h) * strength;
    vec3 r1 = cross(dpdy, N), r2 = cross(N, dpdx);
    float det = dot(dpdx, r1);
    vec3 grad = sign(det) * (dhdx * r1 + dhdy * r2);
    return normalize(abs(det) * N - grad);
}

mat3 cotangentFrame(vec3 N, vec3 p, vec2 uv) {
    vec3 dp1 = dFdx(p), dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-12));
    return mat3(T * invmax, B * invmax, N);
}

const vec2 POISSON[12] = vec2[](
    vec2(-0.326, -0.406), vec2(-0.840, -0.074), vec2(-0.696, 0.457), vec2(-0.203, 0.621),
    vec2(0.962, -0.195), vec2(0.473, -0.480), vec2(0.519, 0.767), vec2(0.185, -0.893),
    vec2(0.507, 0.064), vec2(0.896, 0.412), vec2(-0.322, -0.933), vec2(-0.792, -0.598));

float ign() { return fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); }

// one cascade of the sun's shadow: 1 = lit. inside = how far from the cascade's edge (0 = at the edge)
float cascadeShadow(int i, vec3 n, out float inside) {
    float r = uCascadeRadius[i];
    float texelW = 2.0 * r * uShadowTexel;
    float NdotL = clamp(dot(n, uSunDir), 0.0, 1.0);
    vec3 wp = vWorld + n * texelW * (1.0 + 1.5 * (1.0 - NdotL));   // normal offset: no shadow acne
    vec4 q = uCascadeVP[i] * vec4(wp, 1.0);
    vec3 p = q.xyz * 0.5 + 0.5;
    float kr = max(uShadowSoft / (2.0 * r), 1.2 * uShadowTexel);
    vec2 e = abs(p.xy - 0.5) * 2.0;
    inside = 1.0 - max(e.x, e.y) - kr * 2.0;
    if (inside <= 0.0 || p.z >= 1.0) return 1.0;
    vec2 tile = vec2(float(i - (i / 2) * 2), float(i / 2));
    float a = ign() * 6.2831853;
    mat2 rot = mat2(cos(a), sin(a), -sin(a), cos(a));
    float sum = 0.0;
    float hb = uShadowTexel * 0.5;
    for (int k = 0; k < 12; ++k) {
        vec2 uv = clamp(p.xy + rot * POISSON[k] * kr, vec2(hb), vec2(1.0 - hb));
        sum += texture(uShadowMap, vec3((tile + uv) * 0.5, p.z - 0.0002));
    }
    return sum / 12.0;
}

float sunShadow(vec3 n) {
    if (uShadowOn < 0.5) return 1.0;
    for (int i = 0; i < 4; ++i) {
        float inside;
        float s = cascadeShadow(i, n, inside);
        if (inside <= 0.0) continue;
        // blend into the next cascade near the edge, so there is no visible line
        if (inside < 0.12) {
            if (i == 3) return mix(1.0, s, inside / 0.12);
            float inside2;
            float s2 = cascadeShadow(i + 1, n, inside2);
            if (inside2 > 0.0) return mix(s2, s, inside / 0.12);
        }
        return s;
    }
    return 1.0;
}

// a lamp's shadow: d = from the lamp to this point. 1 = lit
float lampShadow(int slot, vec3 d, vec3 n) {
    vec4 info = uLampInfo[slot];
    float dist = length(d);
    vec3 A; float k;
    if (uLampK[slot] > 0.0) { A = uLampDir[slot]; k = uLampK[slot]; }
    else {
        vec3 a = abs(d);
        k = 1.0;
        if (a.x >= a.y && a.x >= a.z) A = vec3(sign(d.x), 0.0, 0.0);
        else if (a.y >= a.z) A = vec3(0.0, sign(d.y), 0.0);
        else A = vec3(0.0, 0.0, sign(d.z));
    }
    int face = 0;
    if (uLampK[slot] <= 0.0) face = A.x > 0.5 ? 0 : A.x < -0.5 ? 1 : A.y > 0.5 ? 2 : A.y < -0.5 ? 3 : A.z > 0.5 ? 4 : 5;
    vec3 U0 = abs(A.y) > 0.5 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
    vec3 R = normalize(cross(U0, A));
    vec3 U = cross(A, R);
    vec3 off = d + n * (0.03 + dist * 0.015);
    float z = dot(off, A);
    if (z <= 0.05) return 1.0;
    float nearZ = 0.05, farZ = info.w;
    vec2 ndc = vec2(dot(off, R), dot(off, U)) * k / z;
    if (abs(ndc.x) > 1.0 || abs(ndc.y) > 1.0) return 1.0;
    float zn = ((farZ + nearZ) / (farZ - nearZ) - 2.0 * farZ * nearZ / ((farZ - nearZ) * z)) * 0.5 + 0.5;
    vec2 uv = ndc * 0.5 + 0.5;
    float t = 1.0 / float(512);
    float sum = 0.0;
    for (int k2 = 0; k2 < 5; ++k2) {
        vec2 o = k2 == 0 ? vec2(0.0) : POISSON[k2 * 2] * 1.6 * t;
        vec2 u = clamp(uv + o, vec2(t), vec2(1.0 - t));
        sum += texture(uLampMap, vec3((vec2(float(face), float(slot)) + u) / vec2(6.0, 4.0), zn - 0.00005));
    }
    return sum / 5.0;
}

)"
// Split the shader literal for MSVC's per-literal length limit.
R"(// the texture coordinates used for box mapping: the face that points most along the normal
vec2 boxUV(out float w) {
    vec3 a = abs(normalize(vObjNormal));
    vec3 p = vObjPos * uTexScale;
    if (a.x >= a.y && a.x >= a.z) { w = a.x; return p.zy; }
    if (a.y >= a.z) { w = a.y; return p.xz; }
    w = a.z;
    return p.xy;
}

vec3 sampleTexture() {
    if (uTexMode == 1) return texture(uTex, vUV).rgb;
    vec3 w = abs(normalize(vObjNormal));
    w = pow(w, vec3(4.0));
    w /= (w.x + w.y + w.z);
    vec3 p = vObjPos * uTexScale;
    return texture(uTex, p.zy).rgb * w.x + texture(uTex, p.xz).rgb * w.y + texture(uTex, p.xy).rgb * w.z;
}

// 2D coordinates on the face (meters), for patterns like bricks
vec2 faceCoords() {
    vec3 a = abs(normalize(vObjNormal));
    if (a.x >= a.y && a.x >= a.z) return vObjPos.zy;
    if (a.y >= a.z) return vObjPos.xz;
    return vObjPos.xy;
}

vec3 skyColor(vec3 d) {
    vec3 top = lin(uSkyTop), hor = lin(uSkyHorizon);
    if (d.y < 0.0) return mix(hor * 0.55, lin(uAmbient) * 0.35, clamp(-d.y * 3.0, 0.0, 1.0));   // the ground
    return mix(hor, top, pow(clamp(d.y, 0.0, 1.0), 0.6));
}

vec3 brdf(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 diffuseColor, vec3 F0, float rough) {
    float NdotL = dot(N, L);
    if (NdotL <= 0.0) return vec3(0.0);
    vec3 H = normalize(L + V);
    float NdotV = clamp(dot(N, V), 1e-4, 1.0);
    float NdotH = clamp(dot(N, H), 0.0, 1.0);
    float VdotH = clamp(dot(V, H), 0.0, 1.0);
    float a = max(rough * rough, 0.006);
    float a2 = a * a;
    float dd = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / (PI * dd * dd);
    float k = (rough + 1.0) * (rough + 1.0) / 8.0;
    float G = NdotV / (NdotV * (1.0 - k) + k) * NdotL / (NdotL * (1.0 - k) + k);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - VdotH, 5.0);
    vec3 spec = D * G * F / (4.0 * NdotV * NdotL + 1e-4);
    vec3 kd = vec3(1.0) - F;
    return (kd * diffuseColor / PI + spec) * radiance * NdotL;
}

vec3 aces(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main() {
    vec3 n = normalize(vNormal);
    if (!gl_FrontFacing) n = -n;
    vec3 tex = uTexMode > 0 ? sampleTexture() : vec3(1.0);
    vec3 albedo = lin(vColor * uTint * tex);
    float rough = uRoughness, metal = uMetalness;
    float alpha = uAlpha;
    float glow = uEmissive;
    vec3 op = vObjPos;

    if (uChecker > 0.0) {
        vec3 p = floor(vWorld * uChecker + 0.001);
        float c = mod(p.x + p.y + p.z, 2.0);
        albedo *= mix(0.68, 1.0, c);
    }

    // ---- materials (patterns made from noise, no textures needed)
    // detail finer than a pixel fades out (no sparkling far away)
    float px = max(length(fwidth(op)), 1e-5);
    #define DETAIL(freq) clamp(1.6 - px * (freq) * 2.0, 0.0, 1.0)
    float h = 0.0, bumpS = 0.0;
    if (uMaterial == 1) {          // metal: fine brushed lines along each face (no blotches on big surfaces)
        vec2 f = faceCoords();
        float lines = noise(vec3(f.x * 0.8, f.y * 160.0, 0.5)) * DETAIL(160.0);
        rough = clamp(rough * mix(0.92, 1.1, lines), 0.02, 1.0);
        albedo *= mix(0.97, 1.02, lines);
    } else if (uMaterial == 2) {   // wood: grain along the longest side
        vec3 q = op;
        if (uObjScale.x >= uObjScale.y && uObjScale.x >= uObjScale.z) q = op.yzx;
        else if (uObjScale.z >= uObjScale.y) q = op.yxz;
        float warp = fbm(q * vec3(1.5, 1.5, 0.25)) * 2.0;
        float rings = fract((q.x * 0.5 + q.y) * 6.0 + warp);
        float grain = smoothstep(0.0, 0.3, rings) * (1.0 - smoothstep(0.55, 1.0, rings));
        float fiber = noise(q * vec3(40.0, 40.0, 1.5)) * DETAIL(40.0);
        albedo *= mix(0.66, 1.06, grain) * mix(0.92, 1.04, fiber);
        h = grain * 0.7 + fiber * 0.3; bumpS = 0.0008;
        rough = mix(rough, rough * 0.8, grain);
    } else if (uMaterial == 3) {   // stone
        float big = fbm(op * 0.9), small = fbm(op * 4.0) * DETAIL(16.0);
        albedo *= mix(0.66, 1.15, big) * mix(0.88, 1.06, small);
        h = big * 0.6 + small * 0.4; bumpS = 0.025;
    } else if (uMaterial == 4) {   // concrete
        float blot = fbm(op * 1.8), speck = noise(op * 30.0) * DETAIL(30.0);
        albedo *= mix(0.84, 1.05, blot) * mix(0.93, 1.03, speck);
        h = speck * 0.5 + blot * 0.5; bumpS = 0.0015;
    } else if (uMaterial == 5) {   // brick
        vec2 f = faceCoords();
        float bw = 0.40, bh = 0.13, mortar = 0.016;
        float row = floor(f.y / bh);
        float u = f.x + mod(row, 2.0) * 0.5 * bw;
        float col = floor(u / bw);
        vec2 local = vec2(u - col * bw, f.y - row * bh);
        float edge = min(min(local.x, bw - local.x), min(local.y, bh - local.y));
        float m = 1.0 - smoothstep(mortar * 0.5, mortar, edge);   // 1 in the mortar
        float id = hash(vec3(col, row, 7.0));
        vec3 brick = albedo * mix(0.75, 1.12, id) * mix(0.9, 1.05, fbm(op * 6.0));
        albedo = mix(brick, lin(vec3(0.60, 0.58, 0.55)), m);
        h = (1.0 - m) * (1.0 - fbm(op * 9.0) * 0.3);
        bumpS = 0.006;
        rough = mix(rough, 0.95, m);
    } else if (uMaterial == 6) {   // glass: see-through, reflections at grazing angles
        rough = min(rough, 0.08);
    } else if (uMaterial == 7) {   // fabric: a fine weave
        vec2 f = faceCoords() * 120.0;
        float weave = (sin(f.x) * 0.5 + 0.5) * (sin(f.y) * 0.5 + 0.5) * DETAIL(40.0);
        albedo *= mix(0.88, 1.04, weave);
    } else if (uMaterial == 8) {   // neon: glows
        glow = 1.0;
    } else if (uMaterial == 9) {   // ice
        float c = fbm(op * 2.0);
        albedo *= mix(0.9, 1.08, c);
        h = c; bumpS = 0.004;
    } else if (uMaterial == 10) {  // grass (a ground)
        float patches = fbm(op * 0.35), tufts = fbm(op * 3.0) * DETAIL(12.0);
        albedo *= mix(vec3(0.80, 0.88, 0.66), vec3(1.1, 1.05, 0.9), patches) * mix(0.85, 1.08, tufts);
        h = tufts; bumpS = 0.008;
    } else if (uMaterial == 11) {  // sand
        float dunes = fbm(op * vec3(0.5, 0.2, 0.5)), grains = noise(op * 40.0) * DETAIL(40.0);
        albedo *= mix(0.9, 1.05, dunes) * mix(0.95, 1.03, grains);
        h = dunes; bumpS = 0.03;
    }

    vec3 N = n;
    if (bumpS > 0.0) N = bump(N, vWorld, h, bumpS);
    if (uHasNormal == 1) {
        vec2 uv = vUV;
        float w = 1.0;
        if (uTexMode != 1) uv = boxUV(w);
        vec3 tn = texture(uNormalTex, uv).xyz * 2.0 - 1.0;
        N = normalize(cotangentFrame(N, vWorld, uv) * tn);
    }

    vec3 V = normalize(uCamPos - vWorld);
    float NdotV = clamp(dot(N, V), 1e-4, 1.0);
    vec3 F0 = mix(vec3(0.04), albedo, metal);
    vec3 diffuseColor = albedo * (1.0 - metal);

    // the sun
    vec3 Lo = vec3(0.0);
    float sh = dot(n, uSunDir) > 0.0 ? sunShadow(n) : 1.0;
    sh = mix(1.0, sh, uShadowStrength);
    Lo += brdf(N, V, uSunDir, lin(uSunColor) * PI, diffuseColor, F0, rough) * sh;

    // lamps
    for (int i = 0; i < uPointCount; ++i) {
        vec3 d = uPointPos[i] - vWorld;
        float dist = length(d);
        float r = max(uPointRange[i], 0.01);
        if (dist >= r) continue;
        vec3 L = d / max(dist, 0.0001);
        float cone = 1.0;
        if (uPointSpot[i].x > -1.5) {
            cone = smoothstep(uPointSpot[i].x, uPointSpot[i].y, dot(-L, uPointDir[i]));
            if (cone <= 0.0) continue;
        }
        if (uPointShadow[i] >= 0 && dot(n, L) > -0.1) {
            cone *= lampShadow(uPointShadow[i], -d, n);
            if (cone <= 0.0) continue;
        }
        float fall = clamp(1.0 - pow(dist / r, 4.0), 0.0, 1.0);
        float att = fall * fall / (1.0 + dist * dist * 0.15) * cone;
        vec3 rad = lin(uPointColor[i]) * att * PI;
        float wrap = smoothstep(-0.1, 0.3, dot(n, L));   // a little wrap light, not on the far side
        Lo += brdf(N, V, L, rad, diffuseColor, F0, rough) + diffuseColor * rad * 0.04 * wrap;
    }

    // the flashlight
    vec3 toFrag = vWorld - uCamPos;
    float dist = length(toFrag);
    if (uFlashOn > 0.5) {
        vec3 L = toFrag / max(dist, 0.0001);
        float cone = smoothstep(0.86, 0.96, dot(L, uFlashDir));
        float atten = 1.0 / (1.0 + 0.09 * dist + 0.03 * dist * dist);
        Lo += brdf(N, V, -L, lin(vec3(1.0, 0.92, 0.75)) * cone * atten * 3.0 * PI, diffuseColor, F0, rough);
    }

    // light from the sky and the surroundings
    float hemi = 0.5 + 0.5 * N.y;
    vec3 irradiance = lin(uAmbient) * mix(0.55, 1.0, hemi);
    vec3 ambientDiffuse = diffuseColor * irradiance;
    vec3 R = reflect(-V, N);
    vec3 env = mix(skyColor(R), (lin(uSkyTop) + lin(uSkyHorizon)) * 0.5, clamp(rough * 1.2, 0.0, 1.0));
    env = mix(env, irradiance, 0.35) * mix(0.35, 1.0, hemi);   // reflections of the room, not only the sky
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 rr = rough * c0 + c1;
    float a004 = min(rr.x * rr.x, exp2(-9.28 * NdotV)) * rr.x + rr.y;
    vec2 AB = vec2(-1.04, 1.04) * a004 + rr.zw;
    vec3 specF = F0 * AB.x + AB.y;
    vec3 ambientSpec = env * specF;
    if (uMaterial == 7) ambientDiffuse += albedo * irradiance * pow(1.0 - NdotV, 4.0) * 0.6;   // fabric sheen
    if (uMaterial == 9) ambientDiffuse += albedo * irradiance * 0.25;                          // ice glows a bit inside

    vec3 color = Lo + ambientDiffuse + ambientSpec;
    if (uMaterial == 6) {          // glass: mostly see-through, more reflective at the edges
        float fres = 0.04 + 0.96 * pow(1.0 - NdotV, 5.0);
        alpha = clamp(mix(uAlpha, 1.0, fres) + length(Lo) * 0.05, 0.0, 1.0);
    }
    color = mix(color, albedo * uGlowPower, glow);

    float fog = 1.0 - exp(-pow(dist * uFogDensity, 1.6));
    color = mix(color, lin(uFogColor), clamp(fog, 0.0, 1.0));

    if (any(isnan(color)) || any(isinf(color))) color = vec3(0.0);
    color = min(color, vec3(60.0));   // keeps half floats finite (a mirror reflecting a lamp)
    if (uDirect == 1) color = pow(aces(color * uExposure), vec3(1.0 / 2.2));
    fragColor = vec4(color, alpha);
    fragNormal = vec4(N * 0.5 + 0.5, rough + (metal > 0.5 ? 2.0 : 0.0));
}
)";

static const char* SHADOW_VS = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 4) in vec4 iModel0;
layout(location = 5) in vec4 iModel1;
layout(location = 6) in vec4 iModel2;
layout(location = 7) in vec4 iModel3;
uniform mat4 uLightVP;
void main() { gl_Position = uLightVP * mat4(iModel0, iModel1, iModel2, iModel3) * vec4(aPos, 1.0); }
)";

static const char* SHADOW_FS = R"(#version 330 core
void main() {}
)";

static const char* SKY_VS = R"(#version 330 core
out vec2 vNdc;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    vNdc = p;
    gl_Position = vec4(p, 0.9999, 1.0);
}
)";

static const char* SKY_FS = R"(#version 330 core
in vec2 vNdc;
uniform mat4 uInvVP;
uniform vec3 uCam;
uniform vec3 uTop;
uniform vec3 uHorizon;
uniform vec3 uSun;
uniform float uDisc;
uniform int uDirect;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 fragNormal;
void main() {
    vec4 far = uInvVP * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(far.xyz / far.w - uCam);
    float t = clamp(dir.y, 0.0, 1.0);
    vec3 col = mix(uHorizon, uTop, pow(t, 0.6));
    if (dir.y < 0.0) col = uHorizon * 0.92;
    float s = max(dot(dir, uSun), 0.0);
    col = pow(max(col, vec3(0.0)), vec3(2.2));
    col += uDisc * vec3(1.0, 0.85, 0.6) * (pow(s, 600.0) * 14.0 + pow(s, 12.0) * 0.12);
    if (uDirect == 1) col = pow(clamp((col * (2.51 * col + 0.03)) / (col * (2.43 * col + 0.59) + 0.14), 0.0, 1.0), vec3(1.0 / 2.2));
    fragColor = vec4(col, 1.0);
    fragNormal = vec4(0.0);   // the sky: no normal (post-processing skips it)
}
)";

static const char* UI_VS = R"(#version 330 core
uniform vec4 uRect;
uniform vec4 uXf;       // 2D transform in pixels: a, b, c, d (x' = a*x + c*y + tx, y' = b*x + d*y + ty)
uniform vec4 uXfT;      // tx, ty, screen width, screen height
out vec2 vUV;
void main() {
    vec2 c = vec2(gl_VertexID & 1, (gl_VertexID >> 1) & 1);
    vUV = c;
    vec2 ndc = uRect.xy + c * uRect.zw;
    vec2 px = vec2((ndc.x + 1.0) * 0.5 * uXfT.z, (1.0 - ndc.y) * 0.5 * uXfT.w);
    px = vec2(uXf.x * px.x + uXf.z * px.y + uXfT.x, uXf.y * px.x + uXf.w * px.y + uXfT.y);
    gl_Position = vec4(px.x / uXfT.z * 2.0 - 1.0, 1.0 - px.y / uXfT.w * 2.0, 0.0, 1.0);
}
)";

static const char* UI_FS = R"(#version 330 core
uniform vec4 uColor;
uniform int uUseTex;
uniform sampler2D uTex;
uniform vec4 uUV;     // x0, y0, x1, y1 of the image to show (for "cover" cropping)
in vec2 vUV;
out vec4 fragColor;
void main() {
    if (uUseTex == 1) fragColor = texture(uTex, mix(uUV.xy, uUV.zw, vUV)) * uColor;
    else fragColor = uColor;
}
)";

static const char* LINE_VS = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aColor;
uniform mat4 uViewProj;
out vec3 vColor;
void main() {
    vColor = aColor;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

static const char* LINE_FS = R"(#version 330 core
in vec3 vColor;
out vec4 fragColor;
void main() { fragColor = vec4(vColor, 1.0); }
)";

static GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader compile error:\n%s\n", log);
        return 0;
    }
    return s;
}

static GLuint program(const char* vs, const char* fs) {
    GLuint v = compile(GL_VERTEX_SHADER, vs);
    GLuint f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader link error:\n%s\n", log);
        return 0;
    }
    return p;
}

// ---------------------------------------------------------------- meshes

// the per-object data of instanced drawing: one buffer, refilled for every batch
static GLuint g_instanceVbo = 0;

GLuint instanceBuffer() {
    if (!g_instanceVbo) {
        glGenBuffers(1, &g_instanceVbo);
        glBindBuffer(GL_ARRAY_BUFFER, g_instanceVbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(InstanceData) * 256, nullptr, GL_STREAM_DRAW);
    }
    return g_instanceVbo;
}

static void bindInstanceAttribs() {
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer());
    const GLsizei st = sizeof(InstanceData);
    auto attr = [&](GLuint loc, int n, size_t off) {
        glEnableVertexAttribArray(loc);
        glVertexAttribPointer(loc, n, GL_FLOAT, GL_FALSE, st, (void*)off);
        glVertexAttribDivisor(loc, 1);
    };
    for (int c = 0; c < 4; ++c) attr(4 + c, 4, offsetof(InstanceData, model) + sizeof(float) * 4 * c);
    for (int c = 0; c < 3; ++c) attr(8 + c, 3, offsetof(InstanceData, normal) + sizeof(float) * 3 * c);
    attr(11, 3, offsetof(InstanceData, tint));
    attr(12, 3, offsetof(InstanceData, objScale));
    attr(13, 4, offsetof(InstanceData, params0));
    attr(14, 4, offsetof(InstanceData, params1));
}

Mesh meshUpload(const std::vector<Vertex>& verts, const std::vector<unsigned>& idx) {
    Mesh m;
    glGenVertexArrays(1, &m.vao);
    glBindVertexArray(m.vao);
    glGenBuffers(1, &m.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts.size() * sizeof(Vertex)), verts.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &m.ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * sizeof(unsigned)), idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, color));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, u));
    bindInstanceAttribs();
    glBindVertexArray(0);
    m.indexCount = (GLsizei)idx.size();
    if (!verts.empty()) {
        m.bmin = m.bmax = verts[0].pos;
        for (const Vertex& v : verts) {
            m.bmin = {std::min(m.bmin.x, v.pos.x), std::min(m.bmin.y, v.pos.y), std::min(m.bmin.z, v.pos.z)};
            m.bmax = {std::max(m.bmax.x, v.pos.x), std::max(m.bmax.y, v.pos.y), std::max(m.bmax.z, v.pos.z)};
        }
    }
    return m;
}

static const vec3 WHITE{1, 1, 1};

static void addQuad(std::vector<Vertex>& v, std::vector<unsigned>& idx, vec3 a, vec3 b, vec3 c, vec3 d, vec3 n) {
    unsigned base = (unsigned)v.size();
    v.push_back({a, n, WHITE}); v.push_back({b, n, WHITE});
    v.push_back({c, n, WHITE}); v.push_back({d, n, WHITE});
    idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

static void addTri(std::vector<Vertex>& v, std::vector<unsigned>& idx, vec3 a, vec3 b, vec3 c) {
    vec3 n = normalize(cross(b - a, c - a));
    unsigned base = (unsigned)v.size();
    v.push_back({a, n, WHITE}); v.push_back({b, n, WHITE}); v.push_back({c, n, WHITE});
    idx.insert(idx.end(), {base, base + 1, base + 2});
}

Mesh meshBox() {
    std::vector<Vertex> v;
    std::vector<unsigned> i;
    const float h = 0.5f;
    addQuad(v, i, {-h,-h, h}, { h,-h, h}, { h, h, h}, {-h, h, h}, { 0, 0, 1});
    addQuad(v, i, { h,-h,-h}, {-h,-h,-h}, {-h, h,-h}, { h, h,-h}, { 0, 0,-1});
    addQuad(v, i, { h,-h, h}, { h,-h,-h}, { h, h,-h}, { h, h, h}, { 1, 0, 0});
    addQuad(v, i, {-h,-h,-h}, {-h,-h, h}, {-h, h, h}, {-h, h,-h}, {-1, 0, 0});
    addQuad(v, i, {-h, h, h}, { h, h, h}, { h, h,-h}, {-h, h,-h}, { 0, 1, 0});
    addQuad(v, i, {-h,-h,-h}, { h,-h,-h}, { h,-h, h}, {-h,-h, h}, { 0,-1, 0});
    return meshUpload(v, i);
}

Mesh meshSphere(int seg) {
    std::vector<Vertex> v;
    std::vector<unsigned> idx;
    int rings = seg / 2;
    for (int r = 0; r <= rings; ++r) {
        float phi = PI * r / rings;
        for (int s = 0; s <= seg; ++s) {
            float th = 2 * PI * s / seg;
            vec3 n{std::sin(phi) * std::cos(th), std::cos(phi), std::sin(phi) * std::sin(th)};
            v.push_back({n * 0.5f, n, WHITE});
        }
    }
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < seg; ++s) {
            unsigned a = r * (seg + 1) + s, b = a + seg + 1;
            idx.insert(idx.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
    return meshUpload(v, idx);
}

Mesh meshCylinder(int seg) {
    std::vector<Vertex> v;
    std::vector<unsigned> idx;
    for (int s = 0; s < seg; ++s) {
        float a0 = 2 * PI * s / seg, a1 = 2 * PI * (s + 1) / seg;
        vec3 p0{std::cos(a0) * 0.5f, 0, std::sin(a0) * 0.5f};
        vec3 p1{std::cos(a1) * 0.5f, 0, std::sin(a1) * 0.5f};
        vec3 n0 = normalize(p0), n1 = normalize(p1);
        unsigned b = (unsigned)v.size();
        v.push_back({p0 + vec3(0, -0.5f, 0), n0, WHITE});
        v.push_back({p1 + vec3(0, -0.5f, 0), n1, WHITE});
        v.push_back({p1 + vec3(0, 0.5f, 0), n1, WHITE});
        v.push_back({p0 + vec3(0, 0.5f, 0), n0, WHITE});
        idx.insert(idx.end(), {b, b + 2, b + 1, b, b + 3, b + 2});
        addTri(v, idx, {0, 0.5f, 0}, p1 + vec3(0, 0.5f, 0), p0 + vec3(0, 0.5f, 0));
        addTri(v, idx, {0, -0.5f, 0}, p0 + vec3(0, -0.5f, 0), p1 + vec3(0, -0.5f, 0));
    }
    return meshUpload(v, idx);
}

Mesh meshPyramid() {
    std::vector<Vertex> v;
    std::vector<unsigned> i;
    const float h = 0.5f;
    vec3 top{0, h, 0};
    vec3 c[4] = {{-h, -h, h}, {h, -h, h}, {h, -h, -h}, {-h, -h, -h}};
    for (int k = 0; k < 4; ++k) addTri(v, i, c[k], c[(k + 1) % 4], top);
    addQuad(v, i, c[3], c[2], c[1], c[0], {0, -1, 0});
    return meshUpload(v, i);
}

Mesh meshRamp() {
    std::vector<Vertex> v;
    std::vector<unsigned> i;
    const float h = 0.5f;
    // low at the front (+Z), high at the back (-Z)
    vec3 slopeN = normalize(vec3(0, 1, 1));
    addQuad(v, i, {-h, -h, h}, {h, -h, h}, {h, h, -h}, {-h, h, -h}, slopeN);        // slope
    addQuad(v, i, {h, -h, -h}, {-h, -h, -h}, {-h, h, -h}, {h, h, -h}, {0, 0, -1});  // back wall
    addQuad(v, i, {-h, -h, -h}, {h, -h, -h}, {h, -h, h}, {-h, -h, h}, {0, -1, 0});  // bottom
    addTri(v, i, {h, -h, h}, {h, -h, -h}, {h, h, -h});                              // right side
    addTri(v, i, {-h, -h, -h}, {-h, -h, h}, {-h, h, -h});                           // left side
    return meshUpload(v, i);
}

void meshFree(Mesh& m) {
    if (m.vbo) glDeleteBuffers(1, &m.vbo);
    if (m.ebo) glDeleteBuffers(1, &m.ebo);
    if (m.vao) glDeleteVertexArrays(1, &m.vao);
    m = Mesh{};
}

static const char* PARTICLE_VS = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec3 aUV;
uniform mat4 uViewProj;
out vec4 vColor;
out vec3 vUV;
void main() {
    vColor = aColor;
    vUV = aUV;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

static const char* PARTICLE_FS = R"(#version 330 core
uniform int uDirect;
uniform float uBoost;
in vec4 vColor;
in vec3 vUV;
out vec4 fragColor;
void main() {
    vec2 p = vUV.xy * 2.0 - 1.0;
    float a = 1.0;
    if (vUV.z < 0.5) a = clamp(1.0 - dot(p, p), 0.0, 1.0);          // soft round dot
    else if (vUV.z > 1.5) a = clamp(1.0 - abs(p.x), 0.0, 1.0) * clamp(1.0 - p.y * p.y, 0.0, 1.0);  // spark
    a *= vColor.a;
    if (a < 0.003) discard;
    vec3 c = vColor.rgb;
    if (uDirect == 0) c = pow(max(c, vec3(0.0)), vec3(2.2)) * uBoost;   // linear light; glowing ones are bright (bloom)
    fragColor = vec4(c, a);
}
)";

// ---------------------------------------------------------------- renderer

bool Renderer::init() {
    meshProg = program(MESH_VS, MESH_FS);
    skyProg  = program(SKY_VS, SKY_FS);
    uiProg   = program(UI_VS, UI_FS);
    lineProg = program(LINE_VS, LINE_FS);
    shadowProg = program(SHADOW_VS, SHADOW_FS);
    particleProg = program(PARTICLE_VS, PARTICLE_FS);
    if (!meshProg || !skyProg || !uiProg || !lineProg || !shadowProg || !particleProg) return false;
    uParticleVP = glGetUniformLocation(particleProg, "uViewProj");

    uViewProj   = glGetUniformLocation(meshProg, "uViewProj");
    uCamPos     = glGetUniformLocation(meshProg, "uCamPos");
    uSunDir     = glGetUniformLocation(meshProg, "uSunDir");
    uSunColor   = glGetUniformLocation(meshProg, "uSunColor");
    uAmbient    = glGetUniformLocation(meshProg, "uAmbient");
    uFogColor   = glGetUniformLocation(meshProg, "uFogColor");
    uFogDensity = glGetUniformLocation(meshProg, "uFogDensity");
    uFlashOn    = glGetUniformLocation(meshProg, "uFlashOn");
    uFlashDir   = glGetUniformLocation(meshProg, "uFlashDir");
    uShadowOn   = glGetUniformLocation(meshProg, "uShadowOn");
    uShadowMap  = glGetUniformLocation(meshProg, "uShadowMap");
    uCascadeVP  = glGetUniformLocation(meshProg, "uCascadeVP");
    uCascadeRadius = glGetUniformLocation(meshProg, "uCascadeRadius");
    uShadowSoft = glGetUniformLocation(meshProg, "uShadowSoft");
    uLampMap    = glGetUniformLocation(meshProg, "uLampMap");
    uLampInfo   = glGetUniformLocation(meshProg, "uLampInfo");
    uLampDir    = glGetUniformLocation(meshProg, "uLampDir");
    uLampK      = glGetUniformLocation(meshProg, "uLampK");
    uPointDir   = glGetUniformLocation(meshProg, "uPointDir");
    uPointSpot  = glGetUniformLocation(meshProg, "uPointSpot");
    uPointShadow = glGetUniformLocation(meshProg, "uPointShadow");
    uShadowStrength = glGetUniformLocation(meshProg, "uShadowStrength");
    uShadowTexel = glGetUniformLocation(meshProg, "uShadowTexel");
    uPointCount = glGetUniformLocation(meshProg, "uPointCount");
    uPointPos   = glGetUniformLocation(meshProg, "uPointPos");
    uPointColor = glGetUniformLocation(meshProg, "uPointColor");
    uPointRange = glGetUniformLocation(meshProg, "uPointRange");
    uTex        = glGetUniformLocation(meshProg, "uTex");
    uTexMode    = glGetUniformLocation(meshProg, "uTexMode");
    uNormalTex  = glGetUniformLocation(meshProg, "uNormalTex");
    uHasNormal  = glGetUniformLocation(meshProg, "uHasNormal");
    uMeshSkyTop = glGetUniformLocation(meshProg, "uSkyTop");
    uMeshSkyHorizon = glGetUniformLocation(meshProg, "uSkyHorizon");
    uDirect     = glGetUniformLocation(meshProg, "uDirect");
    uExposure   = glGetUniformLocation(meshProg, "uExposure");
    uSkyDirect  = glGetUniformLocation(skyProg, "uDirect");
    uParticleDirect = glGetUniformLocation(particleProg, "uDirect");
    uParticleBoost = glGetUniformLocation(particleProg, "uBoost");
    uShadowVP   = glGetUniformLocation(shadowProg, "uLightVP");
    uShadowModel = glGetUniformLocation(shadowProg, "uModel");

    glUseProgram(meshProg);
    glUniform1i(uTex, 0);
    glUniform1i(uShadowMap, 1);
    glUniform1i(uNormalTex, 2);
    initPost();

    glUniform1i(uLampMap, 3);
    initShadows();

    uSkyInvVP   = glGetUniformLocation(skyProg, "uInvVP");
    uSkyCam     = glGetUniformLocation(skyProg, "uCam");
    uSkyTop     = glGetUniformLocation(skyProg, "uTop");
    uSkyHorizon = glGetUniformLocation(skyProg, "uHorizon");
    uSkySun     = glGetUniformLocation(skyProg, "uSun");
    uSkyDisc    = glGetUniformLocation(skyProg, "uDisc");

    uUiRect  = glGetUniformLocation(uiProg, "uRect");
    uUiColor = glGetUniformLocation(uiProg, "uColor");
    uUiUseTex = glGetUniformLocation(uiProg, "uUseTex");
    uUiUV    = glGetUniformLocation(uiProg, "uUV");
    uUiXf    = glGetUniformLocation(uiProg, "uXf");
    uUiXfT   = glGetUniformLocation(uiProg, "uXfT");
    glUseProgram(uiProg);
    glUniform1i(glGetUniformLocation(uiProg, "uTex"), 0);
    glUniform1i(uUiUseTex, 0);
    glUseProgram(0);
    uLineVP  = glGetUniformLocation(lineProg, "uViewProj");

    glGenVertexArrays(1, &emptyVao);

    glGenVertexArrays(1, &lineVao);
    glBindVertexArray(lineVao);
    glGenBuffers(1, &lineVbo);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVert), (void*)offsetof(LineVert, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(LineVert), (void*)offsetof(LineVert, color));
    glBindVertexArray(0);

    glGenVertexArrays(1, &particleVao);
    glBindVertexArray(particleVao);
    glGenBuffers(1, &particleVbo);
    glBindBuffer(GL_ARRAY_BUFFER, particleVbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ParticleVert), (void*)offsetof(ParticleVert, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(ParticleVert), (void*)offsetof(ParticleVert, r));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(ParticleVert), (void*)offsetof(ParticleVert, u));
    glBindVertexArray(0);
    return true;
}

void Renderer::drawParticles(const std::vector<ParticleVert>& v, bool additive) {
    if (v.empty()) return;
    glUseProgram(particleProg);
    glUniformMatrix4fv(uParticleVP, 1, GL_FALSE, viewProj.m);
    glUniform1f(uParticleBoost, additive ? 2.5f : 1.0f);
    if (postActive) { GLenum one = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &one); }
    glBindVertexArray(particleVao);
    glBindBuffer(GL_ARRAY_BUFFER, particleVbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(ParticleVert)), v.data(), GL_DYNAMIC_DRAW);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)v.size());
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
    if (postActive) { GLenum two[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1}; glDrawBuffers(2, two); }
    glUseProgram(meshProg);
}

bool Renderer::highQuality = true;

void Renderer::shutdown() {
    freePostTargets();
    releaseTextures();
    if (shadowTex) glDeleteTextures(1, &shadowTex);
    if (shadowFbo) glDeleteFramebuffers(1, &shadowFbo);
    if (lampTex) glDeleteTextures(1, &lampTex);
    if (lampFbo) glDeleteFramebuffers(1, &lampFbo);
    if (emptyVao) glDeleteVertexArrays(1, &emptyVao);
    if (lineVao) glDeleteVertexArrays(1, &lineVao);
    if (lineVbo) glDeleteBuffers(1, &lineVbo);
    if (particleVao) glDeleteVertexArrays(1, &particleVao);
    if (particleVbo) glDeleteBuffers(1, &particleVbo);
}

void Renderer::clear(int winW, int winH, const vec3& c) {
    glViewport(0, 0, winW, winH);
    glClearColor(c.x, c.y, c.z, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

GLuint Renderer::texture(const std::string& path) {
    if (path.empty()) return 0;
    auto it = textures.find(path);
    if (it != textures.end()) return it->second;
    int w = 0, h = 0;
    std::vector<unsigned char> px;
    GLuint t = 0;
    if (loadImageRGBA(path, px, w, h)) {
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glBindTexture(GL_TEXTURE_2D, 0);
    } else {
        std::fprintf(stderr, "Cannot load texture: %s\n", path.c_str());
    }
    textures[path] = t;  // failures are cached too, so we don't retry every frame
    return t;
}

void Renderer::forgetTexture(const std::string& path) {
    auto it = textures.find(path);
    if (it == textures.end()) return;
    if (it->second) glDeleteTextures(1, &it->second);
    textures.erase(it);
}

bool Renderer::textureSize(GLuint t, int& w, int& h) {
    w = h = 0;
    if (!t) return false;
    glBindTexture(GL_TEXTURE_2D, t);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
    glBindTexture(GL_TEXTURE_2D, 0);
    return w > 0 && h > 0;
}

void Renderer::image2D(float x, float y, float w, float h, GLuint tex, int texW, int texH, float alpha, const vec3& tint) {
    if (w <= 0 || h <= 0 || !tex) return;
    // "cover": fill the rectangle, crop what doesn't fit
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    if (texW > 0 && texH > 0) {
        float ra = w / h, ri = (float)texW / (float)texH;
        if (ri > ra) { float k = ra / ri; u0 = 0.5f - k * 0.5f; u1 = 0.5f + k * 0.5f; }
        else         { float k = ri / ra; v0 = 0.5f - k * 0.5f; v1 = 0.5f + k * 0.5f; }
    }
    float nx = x / width * 2.0f - 1.0f;
    float ny = 1.0f - (y + h) / height * 2.0f;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glUniform1i(uUiUseTex, 1);
    glUniform4f(uUiUV, u0, v0, u1, v1);
    glUniform4f(uUiRect, nx, ny, w / width * 2.0f, h / height * 2.0f);
    glUniform4f(uUiColor, tint.x, tint.y, tint.z, alpha);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDrawArrays(GL_TRIANGLES, 1, 3);
    glUniform1i(uUiUseTex, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Renderer::readPixels(int x, int y, int w, int h, int winH, std::vector<unsigned char>& rgb) {
    rgb.assign((size_t)w * h * 3, 0);
    if (w <= 0 || h <= 0) return;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(x, winH - y - h, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
}

void Renderer::releaseTextures() {
    for (auto& kv : textures)
        if (kv.second) glDeleteTextures(1, &kv.second);
    textures.clear();
}

void Renderer::begin3D(int x, int y, int w, int h, int winH, const Camera& c, const Light& l) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    cam = c;
    light = l;

    vpX = x;
    vpY = winH - y - h;
    postActive = l.post && highQuality && postReady && ensurePostTargets(w, h);
    if (postActive) {
        glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo);
        GLenum two[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, two);
        glViewport(0, 0, w, h);
        glClearColor(0, 0, 0, 0);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
        glViewport(x, winH - y - h, w, h);
    }
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glDisable(GL_BLEND);

    proj = mat4::perspective(c.fov, (float)w / (float)h, 0.05f, farPlane);
    view = mat4::lookAt(c.pos, c.pos + c.forward(), {0, 1, 0});
    viewProj = proj * view;

    int direct = postActive ? 0 : 1;
    glUseProgram(skyProg);
    glUniform1i(uSkyDirect, direct);
    glUseProgram(particleProg);
    glUniform1i(uParticleDirect, direct);
    glUseProgram(meshProg);
    glUniform1i(uDirect, direct);
    glUniform1f(uExposure, l.exposure);
    glUniform3f(uMeshSkyTop, l.skyTop.x, l.skyTop.y, l.skyTop.z);
    glUniform3f(uMeshSkyHorizon, l.skyHorizon.x, l.skyHorizon.y, l.skyHorizon.z);
    glUniformMatrix4fv(uViewProj, 1, GL_FALSE, viewProj.m);
    glUniform3f(uCamPos, c.pos.x, c.pos.y, c.pos.z);
    glUniform3f(uSunDir, l.sunDir.x, l.sunDir.y, l.sunDir.z);
    glUniform3f(uSunColor, l.sunColor.x, l.sunColor.y, l.sunColor.z);
    glUniform3f(uAmbient, l.ambient.x, l.ambient.y, l.ambient.z);
    glUniform3f(uFogColor, l.fogColor.x, l.fogColor.y, l.fogColor.z);
    glUniform1f(uFogDensity, l.fogDensity);
    vec3 f = c.forward();
    glUniform1f(uFlashOn, l.flashlight ? 1.0f : 0.0f);
    glUniform3f(uFlashDir, f.x, f.y, f.z);

    // sun shadows and lamp shadows (from the shadow pass of this frame)
    bool sh = sunShadowsOn && shadowPassDone;
    glUniform1f(uShadowOn, sh ? 1.0f : 0.0f);
    glUniform1f(uShadowStrength, l.shadowStrength);
    glUniform1f(uShadowTexel, shadowTile > 0 ? 1.0f / shadowTile : 0.0f);
    float cm[CASCADES * 16];
    for (int i = 0; i < CASCADES; ++i) std::memcpy(cm + i * 16, cascadeVP[i].m, sizeof(float) * 16);
    glUniformMatrix4fv(uCascadeVP, CASCADES, GL_FALSE, cm);
    glUniform4f(uCascadeRadius, cascadeRadius[0], cascadeRadius[1], cascadeRadius[2], cascadeRadius[3]);
    glUniform1f(uShadowSoft, 0.02f + clampf(l.shadowSoftness, 0, 1) * 0.35f);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, sh ? shadowTex : 0);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, lampReady ? lampTex : 0);
    glActiveTexture(GL_TEXTURE0);
    bool lamps = shadowPassDone && lampReady && lampCount > 0 && lampSlotOf.size() == l.points.size();
    float li[LAMP_SHADOWS * 4] = {}, ld[LAMP_SHADOWS * 3] = {}, lk[LAMP_SHADOWS] = {};
    for (int i = 0; lamps && i < lampCount; ++i) {
        const LampSlot& s = lampSlots[i];
        li[i * 4] = s.pos.x; li[i * 4 + 1] = s.pos.y; li[i * 4 + 2] = s.pos.z; li[i * 4 + 3] = s.range;
        ld[i * 3] = s.dir.x; ld[i * 3 + 1] = s.dir.y; ld[i * 3 + 2] = s.dir.z;
        lk[i] = s.spot ? s.k : 0.0f;
    }
    glUniform4fv(uLampInfo, LAMP_SHADOWS, li);
    glUniform3fv(uLampDir, LAMP_SHADOWS, ld);
    glUniform1fv(uLampK, LAMP_SHADOWS, lk);

    // point lights and spot lights: the closest ones to the camera
    std::vector<int> order(l.points.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = (int)i;
    if ((int)order.size() > MAX_POINT_LIGHTS) {
        std::partial_sort(order.begin(), order.begin() + MAX_POINT_LIGHTS, order.end(), [&](int a, int b) {
            const PointLight &pa = l.points[a], &pb = l.points[b];
            return length(pa.pos - c.pos) - pa.range < length(pb.pos - c.pos) - pb.range;
        });
        order.resize(MAX_POINT_LIGHTS);
    }
    float pos[MAX_POINT_LIGHTS * 3], col[MAX_POINT_LIGHTS * 3], rng[MAX_POINT_LIGHTS], dir[MAX_POINT_LIGHTS * 3], spot[MAX_POINT_LIGHTS * 2];
    int shs[MAX_POINT_LIGHTS];
    for (size_t j = 0; j < order.size(); ++j) {
        const PointLight& pl = l.points[order[j]];
        pos[j * 3] = pl.pos.x; pos[j * 3 + 1] = pl.pos.y; pos[j * 3 + 2] = pl.pos.z;
        col[j * 3] = pl.color.x; col[j * 3 + 1] = pl.color.y; col[j * 3 + 2] = pl.color.z;
        rng[j] = pl.range;
        vec3 d = normalize(pl.dir);
        dir[j * 3] = d.x; dir[j * 3 + 1] = d.y; dir[j * 3 + 2] = d.z;
        if (pl.spot) {
            float half = clampf(pl.angle, 1, 170) * 0.5f * (3.14159265f / 180.0f);
            spot[j * 2] = std::cos(half);
            spot[j * 2 + 1] = std::cos(half * 0.8f);
        } else {
            spot[j * 2] = -2.0f;
            spot[j * 2 + 1] = -2.0f;
        }
        shs[j] = lamps ? lampSlotOf[order[j]] : -1;
    }
    glUniform1i(uPointCount, (GLint)order.size());
    if (!order.empty()) {
        GLsizei n = (GLsizei)order.size();
        glUniform3fv(uPointPos, n, pos);
        glUniform3fv(uPointColor, n, col);
        glUniform1fv(uPointRange, n, rng);
        glUniform3fv(uPointDir, n, dir);
        glUniform2fv(uPointSpot, n, spot);
        glUniform1iv(uPointShadow, n, shs);
    }
    shadowPassDone = false;   // the next frame needs its own shadow pass
}

void Renderer::drawSky() {
    glUseProgram(skyProg);
    mat4 inv = viewProj.inverse();
    glUniformMatrix4fv(uSkyInvVP, 1, GL_FALSE, inv.m);
    glUniform3f(uSkyCam, cam.pos.x, cam.pos.y, cam.pos.z);
    glUniform3f(uSkyTop, light.skyTop.x, light.skyTop.y, light.skyTop.z);
    glUniform3f(uSkyHorizon, light.skyHorizon.x, light.skyHorizon.y, light.skyHorizon.z);
    glUniform3f(uSkySun, light.sunDir.x, light.sunDir.y, light.sunDir.z);
    glUniform1f(uSkyDisc, light.sunDisc ? 1.0f : 0.0f);
    glDepthMask(GL_FALSE);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDepthMask(GL_TRUE);
    glUseProgram(meshProg);
}

InstanceData makeInstance(const mat4& model, const DrawParams& p) {
    InstanceData d;
    std::memcpy(d.model, model.m, sizeof(d.model));
    // normal matrix = inverse transpose of the upper 3x3: for rotation * scale that is rotation / scale
    vec3 c0{model.m[0], model.m[1], model.m[2]}, c1{model.m[4], model.m[5], model.m[6]}, c2{model.m[8], model.m[9], model.m[10]};
    float l0 = dot(c0, c0), l1 = dot(c1, c1), l2 = dot(c2, c2);
    bool orthogonal = std::fabs(dot(c0, c1)) < 1e-4f * (l0 + l1) && std::fabs(dot(c0, c2)) < 1e-4f * (l0 + l2) && std::fabs(dot(c1, c2)) < 1e-4f * (l1 + l2);
    if (orthogonal && l0 > 1e-12f && l1 > 1e-12f && l2 > 1e-12f) {
        vec3 n0 = c0 * (1.0f / l0), n1 = c1 * (1.0f / l1), n2 = c2 * (1.0f / l2);
        float n[9] = {n0.x, n0.y, n0.z, n1.x, n1.y, n1.z, n2.x, n2.y, n2.z};
        std::memcpy(d.normal, n, sizeof(n));
    } else {
        mat4 inv = model.inverse();
        for (int c = 0; c < 3; ++c)
            for (int r = 0; r < 3; ++r) d.normal[c * 3 + r] = inv.m[r * 4 + c];
    }
    d.tint[0] = p.tint.x; d.tint[1] = p.tint.y; d.tint[2] = p.tint.z;
    d.objScale[0] = p.objScale.x; d.objScale[1] = p.objScale.y; d.objScale[2] = p.objScale.z;
    d.params0[0] = p.checker; d.params0[1] = p.emissive; d.params0[2] = p.glowPower; d.params0[3] = p.alpha;
    d.params1[0] = p.roughness; d.params1[1] = p.metalness; d.params1[2] = (float)p.material; d.params1[3] = p.texScale;
    return d;
}

void Renderer::drawMesh(const Mesh& mesh, const mat4& model, const DrawParams& p) {
    InstanceData d = makeInstance(model, p);
    drawInstances(mesh, &d, 1, p.tex, p.texMode, p.normalTex, p.alpha < 1.0f || p.material == 6);
}

void Renderer::drawInstances(const Mesh& mesh, const InstanceData* inst, int count, GLuint tex, int texMode, GLuint normalTex, bool blend) {
    if (count <= 0 || !mesh.vao) return;
    glUseProgram(meshProg);
    glUniform1i(uTexMode, tex ? texMode : 0);
    glUniform1i(uHasNormal, normalTex ? 1 : 0);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, normalTex);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    if (blend) {
        // see-through: blended over what is behind, without hiding other see-through things behind it
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        if (postActive) { GLenum one = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &one); }
    }
    glBindVertexArray(mesh.vao);
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer());
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof(InstanceData) * (size_t)count), inst, GL_STREAM_DRAW);   // a fresh buffer each batch
    glDrawElementsInstanced(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr, count);
    prof::countDraw();
    if (blend) {
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        if (postActive) { GLenum two[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1}; glDrawBuffers(2, two); }
    }
}

void Renderer::drawLines(const std::vector<LineVert>& lines, bool depthTest) {
    if (lines.empty()) return;
    if (!depthTest) glDisable(GL_DEPTH_TEST);
    glUseProgram(lineProg);
    glUniformMatrix4fv(uLineVP, 1, GL_FALSE, viewProj.m);
    glBindVertexArray(lineVao);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(lines.size() * sizeof(LineVert)), lines.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_LINES, 0, (GLsizei)lines.size());
    if (!depthTest) glEnable(GL_DEPTH_TEST);
    glUseProgram(meshProg);
}

void Renderer::setDepthTest(bool on) {
    if (on) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
}

void Renderer::begin2D(int winW, int winH) {
    width = winW > 0 ? winW : 1;
    height = winH > 0 ? winH : 1;
    glViewport(0, 0, width, height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(uiProg);
    glBindVertexArray(emptyVao);
    setTransform2D(1, 0, 0, 1, 0, 0);
}

void Renderer::setTransform2D(float a, float b, float c, float d, float tx, float ty) {
    xf[0] = a; xf[1] = b; xf[2] = c; xf[3] = d; xf[4] = tx; xf[5] = ty;
    glUniform4f(uUiXf, a, b, c, d);
    glUniform4f(uUiXfT, tx, ty, (float)width, (float)height);
}

void Renderer::image2DUV(float x, float y, float w, float h, GLuint tex, float u0, float v0, float u1, float v1, const vec3& tint, float alpha) {
    if (w <= 0 || h <= 0 || !tex) return;
    float nx = x / width * 2.0f - 1.0f;
    float ny = 1.0f - (y + h) / height * 2.0f;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(uUiUseTex, 1);
    glUniform4f(uUiUV, u0, v0, u1, v1);
    glUniform4f(uUiRect, nx, ny, w / width * 2.0f, h / height * 2.0f);
    glUniform4f(uUiColor, tint.x, tint.y, tint.z, alpha);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDrawArrays(GL_TRIANGLES, 1, 3);
    glUniform1i(uUiUseTex, 0);
}

// ---------------------------------------------------------------- smooth fonts

static int nextCodepoint(const char*& p) {
    unsigned char c = (unsigned char)*p++;
    if (c < 0x80) return c;
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    int cp = n == 3 ? c & 7 : n == 2 ? c & 15 : c & 31;
    if (n == 0) return '?';
    for (int i = 0; i < n; ++i) {
        unsigned char d = (unsigned char)*p;
        if ((d & 0xC0) != 0x80) return '?';
        cp = (cp << 6) | (d & 63);
        ++p;
    }
    return cp;
}

static const fonts::Glyph* findGlyph(const fonts::Font* f, int cp) {
    // the table is sorted by code point
    int lo = 0, hi = f->glyphCount - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (f->glyphs[mid].cp == cp) return &f->glyphs[mid];
        if (f->glyphs[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }
    return nullptr;
}

// a line of text is 9 * size pixels tall in every font; this is the em size of the smooth fonts
static float emOf(const fonts::Font* f, float size) {
    float lineEm = (float)(f->ascent + f->descent) / (float)f->px;   // line height in ems
    return 8.6f * size / std::max(1.0f, lineEm);
}

float Renderer::textWidthFont(const char* text, float size, int font) {
    const fonts::Font* f = fonts::get(font);
    if (!f) return textWidth(text, std::max(1.0f, std::round(size)));
    float scale = emOf(f, size) / (float)f->px, w = 0;
    for (const char* p = text; *p;) {
        int cp = nextCodepoint(p);
        const fonts::Glyph* g = findGlyph(f, cp);
        if (!g) g = findGlyph(f, '?');
        if (g) w += g->advance * scale;
    }
    return w;
}

void Renderer::textFont2D(float x, float y, float size, const char* text, const vec3& color, int font, float alpha) {
    const fonts::Font* f = fonts::get(font);
    if (!f) { text2D(x, y, std::max(1.0f, std::round(size)), text, color, alpha); return; }
    GLuint& tex = fontTex[font];
    if (!tex) {
        int w = 0, h = 0, n = 0;
        stbi_set_flip_vertically_on_load(0);   // the glyph table counts rows from the top
        unsigned char* px = stbi_load_from_memory(f->png, f->pngSize, &w, &h, &n, 1);
        if (!px) return;
        std::vector<unsigned char> rgba((size_t)w * h * 4, 255);
        for (size_t i = 0; i < (size_t)w * h; ++i) rgba[i * 4 + 3] = px[i];
        stbi_image_free(px);
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    float scale = emOf(f, size) / (float)f->px;
    float baseline = y + 7.0f * size;   // the same baseline as the pixel font
    float pen = x;
    float aw = (float)f->atlasW, ah = (float)f->atlasH;
    for (const char* p = text; *p;) {
        int cp = nextCodepoint(p);
        const fonts::Glyph* g = findGlyph(f, cp);
        if (!g) g = findGlyph(f, '?');
        if (!g) continue;
        if (g->w > 0) {
            float gx = pen + g->xoff * scale;
            float gy = baseline - (f->ascent - g->yoff) * scale;
            image2DUV(gx, gy, g->w * scale, g->h * scale, tex, g->x / aw, (g->y + g->h) / ah, (g->x + g->w) / aw, g->y / ah, color, alpha);
        }
        pen += g->advance * scale;
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Renderer::rect2D(float x, float y, float w, float h, const vec3& c, float a) {
    if (w <= 0 || h <= 0) return;
    float nx = x / width * 2.0f - 1.0f;
    float ny = 1.0f - (y + h) / height * 2.0f;
    float nw = w / width * 2.0f;
    float nh = h / height * 2.0f;
    glUniform4f(uUiRect, nx, ny, nw, nh);
    glUniform4f(uUiColor, c.x, c.y, c.z, a);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDrawArrays(GL_TRIANGLES, 1, 3);
}

// 5x7 font: each glyph = 7 rows of 5 bits (left to right)
static const unsigned char* glyph(char c) {
    static const unsigned char digits[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
        {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}};
    static const unsigned char letters[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C},
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x11,0x19,0x15,0x13,0x11,0x11},
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
        {0x11,0x11,0x11,0x15,0x15,0x15,0x0A}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
        {0x11,0x11,0x11,0x0A,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}};
    struct Sym { char c; unsigned char rows[7]; };
    static const Sym syms[] = {
        {':', {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}}, {'.', {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}},
        {'-', {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}}, {'/', {0x01,0x01,0x02,0x04,0x08,0x10,0x10}},
        {'!', {0x04,0x04,0x04,0x04,0x04,0x00,0x04}}, {'+', {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}},
        {',', {0x00,0x00,0x00,0x00,0x0C,0x04,0x08}}, {'_', {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}},
        {'(', {0x02,0x04,0x08,0x08,0x08,0x04,0x02}}, {')', {0x08,0x04,0x02,0x02,0x02,0x04,0x08}},
        {'%', {0x18,0x19,0x02,0x04,0x08,0x13,0x03}}, {'<', {0x02,0x04,0x08,0x10,0x08,0x04,0x02}},
        {'>', {0x08,0x04,0x02,0x01,0x02,0x04,0x08}}, {'=', {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}},
        {'?', {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}}, {'\'',{0x04,0x04,0x08,0x00,0x00,0x00,0x00}},
        {'#', {0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A}}, {'*', {0x00,0x04,0x15,0x0E,0x15,0x04,0x00}},
        {'[', {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}}, {']', {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}},
        {';', {0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08}}, {'"', {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00}},
        {'|', {0x04,0x04,0x04,0x04,0x04,0x04,0x04}}, {'&', {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}},
        {'{', {0x02,0x04,0x04,0x08,0x04,0x04,0x02}}, {'}', {0x08,0x04,0x04,0x02,0x04,0x04,0x08}},
        {'^', {0x04,0x0A,0x11,0x00,0x00,0x00,0x00}}, {'~', {0x00,0x00,0x08,0x15,0x02,0x00,0x00}},
        {'\\',{0x10,0x10,0x08,0x04,0x02,0x01,0x01}}, {'@', {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E}},
        {'$', {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}}, {'`', {0x08,0x04,0x02,0x00,0x00,0x00,0x00}},
    };
    // lowercase letters (code and names show as typed)
    static const unsigned char lower[26][7] = {
        {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F}, {0x10,0x10,0x16,0x19,0x11,0x11,0x1E},
        {0x00,0x00,0x0E,0x10,0x10,0x11,0x0E}, {0x01,0x01,0x0D,0x13,0x11,0x11,0x0F},
        {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E}, {0x06,0x09,0x08,0x1C,0x08,0x08,0x08},
        {0x00,0x0F,0x11,0x11,0x0F,0x01,0x0E}, {0x10,0x10,0x16,0x19,0x11,0x11,0x11},
        {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E}, {0x02,0x00,0x06,0x02,0x02,0x12,0x0C},
        {0x10,0x10,0x12,0x14,0x18,0x14,0x12}, {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E},
        {0x00,0x00,0x1A,0x15,0x15,0x11,0x11}, {0x00,0x00,0x16,0x19,0x11,0x11,0x11},
        {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E}, {0x00,0x00,0x1E,0x11,0x1E,0x10,0x10},
        {0x00,0x00,0x0D,0x13,0x0F,0x01,0x01}, {0x00,0x00,0x16,0x19,0x10,0x10,0x10},
        {0x00,0x00,0x0E,0x10,0x0E,0x01,0x1E}, {0x08,0x08,0x1C,0x08,0x08,0x09,0x06},
        {0x00,0x00,0x11,0x11,0x11,0x13,0x0D}, {0x00,0x00,0x11,0x11,0x11,0x0A,0x04},
        {0x00,0x00,0x11,0x11,0x15,0x15,0x0A}, {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11},
        {0x00,0x00,0x11,0x11,0x0F,0x01,0x0E}, {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F}};
    if (c >= 'a' && c <= 'z') return lower[c - 'a'];
    if (c >= '0' && c <= '9') return digits[c - '0'];
    if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
    for (const Sym& s : syms)
        if (s.c == c) return s.rows;
    return nullptr;
}

float Renderer::textWidth(const char* text, float size) {
    size_t n = std::strlen(text);
    return n > 0 ? (n * 6.0f - 1.0f) * size : 0.0f;
}

void Renderer::text2D(float x, float y, float size, const char* text, const vec3& color, float alpha) {
    float cx = x;
    for (const char* p = text; *p; ++p) {
        const unsigned char* g = glyph(*p);
        if (g) {
            for (int row = 0; row < 7; ++row) {
                int col = 0;
                while (col < 5) {
                    if (g[row] & (0x10 >> col)) {
                        int start = col;
                        while (col < 5 && (g[row] & (0x10 >> col))) ++col;
                        rect2D(cx + start * size, y + row * size, (col - start) * size, size, color, alpha);
                    } else {
                        ++col;
                    }
                }
            }
        }
        cx += 6 * size;
    }
}

void Renderer::end2D() {
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}
