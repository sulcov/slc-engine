// SLC Engine - post-processing: the 3D view is drawn into an HDR buffer (color + normals + depth),
// then ambient occlusion, screen-space reflections, bloom, exposure / tone mapping, color grading,
// vignette and FXAA turn it into the final picture.
#include "renderer.h"
#include <algorithm>
#include <string>
#include <cmath>
#include <cstdio>

static const char* FULL_VS = R"(#version 330 core
out vec2 vUV;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vUV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

static const char* COMMON = R"(
uniform mat4 uProj;
uniform mat4 uInvProj;
uniform mat4 uView;
vec3 viewPos(sampler2D depth, vec2 uv) {
    float d = texture(depth, uv).r;
    vec4 p = uInvProj * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
    return p.xyz / p.w;
}
float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
)";

static const char* SSAO_FS = R"(
in vec2 vUV;
uniform sampler2D uDepth;
uniform sampler2D uNormal;
uniform float uRadius;
out vec4 fragColor;
void main() {
    vec4 nb = texture(uNormal, vUV);
    if (dot(nb.xyz, nb.xyz) < 0.01 || texture(uDepth, vUV).r >= 1.0) { fragColor = vec4(1.0); return; }
    vec3 P = viewPos(uDepth, vUV);
    vec3 N = normalize(mat3(uView) * (nb.xyz * 2.0 - 1.0));
    float ang = hash12(gl_FragCoord.xy) * 6.2831853;
    vec3 rnd = vec3(cos(ang), sin(ang), 0.0);
    vec3 Tr = rnd - N * dot(rnd, N);
    if (dot(Tr, Tr) < 1e-4) Tr = cross(N, abs(N.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0));   // rnd along the normal
    vec3 T = normalize(Tr);
    vec3 B = cross(N, T);
    float radius = uRadius * clamp(-P.z * 0.08 + 0.6, 0.6, 2.5);
    float occ = 0.0;
    const int COUNT = 14;
    for (int i = 0; i < COUNT; ++i) {
        float fi = float(i);
        float h1 = fract(sin(fi * 12.9898) * 43758.5453), h2 = fract(sin(fi * 78.233) * 43758.5453);
        float h3 = fract(sin(fi * 39.425) * 43758.5453);
        vec3 s = normalize(vec3(h1 * 2.0 - 1.0, h2 * 2.0 - 1.0, h3 * 0.9 + 0.1));
        float scale = (fi + 1.0) / float(COUNT);
        s *= mix(0.1, 1.0, scale * scale) * radius;
        vec3 sp = P + T * s.x + B * s.y + N * s.z;
        vec4 c = uProj * vec4(sp, 1.0);
        vec2 suv = c.xy / c.w * 0.5 + 0.5;
        if (suv.x < 0.0 || suv.x > 1.0 || suv.y < 0.0 || suv.y > 1.0) continue;
        float sz = viewPos(uDepth, suv).z;
        float range = smoothstep(0.0, 1.0, radius / max(abs(P.z - sz), 1e-4));
        occ += (sz >= sp.z + 0.025 ? 1.0 : 0.0) * range;
    }
    float ao = 1.0 - occ / float(COUNT);
    fragColor = vec4(vec3(ao), 1.0);
}
)";

static const char* BLUR_FS = R"(
in vec2 vUV;
uniform sampler2D uSrc;
uniform vec2 uTexel;
out vec4 fragColor;
void main() {
    float s = 0.0;
    for (int x = -2; x < 2; ++x)
        for (int y = -2; y < 2; ++y) s += texture(uSrc, vUV + (vec2(x, y) + 0.5) * uTexel).r;
    fragColor = vec4(vec3(s / 16.0), 1.0);
}
)";

// light that bounces off nearby surfaces: rays in view space, the color where they hit the screen
static const char* GI_FS = R"(
in vec2 vUV;
uniform sampler2D uDepth;
uniform sampler2D uNormal;
uniform sampler2D uColor;
out vec4 fragColor;
void main() {
    vec4 nb = texture(uNormal, vUV);
    if (dot(nb.xyz, nb.xyz) < 0.01) { fragColor = vec4(0.0); return; }
    vec3 P = viewPos(uDepth, vUV);
    vec3 N = normalize(mat3(uView) * (nb.xyz * 2.0 - 1.0));
    float ang = hash12(gl_FragCoord.xy) * 6.2831853;
    vec3 rnd = vec3(cos(ang), sin(ang), 0.0);
    vec3 T = normalize(rnd - N * dot(rnd, N));
    vec3 B = cross(N, T);
    float radius = 2.2 * clamp(-P.z * 0.06 + 0.5, 0.5, 3.0);
    vec3 sum = vec3(0.0);
    const int COUNT = 12;
    for (int i = 0; i < COUNT; ++i) {
        float fi = float(i);
        float a = (fi + hash12(gl_FragCoord.xy + fi)) / float(COUNT) * 6.2831853 * 2.618;
        float r = sqrt((fi + 0.5) / float(COUNT));
        vec3 dir = normalize(T * cos(a) * r + B * sin(a) * r + N * sqrt(max(1.0 - r * r, 0.05)));
        vec3 sp = P + dir * radius * (0.25 + 0.75 * hash12(gl_FragCoord.yx + fi * 7.0));
        vec4 c = uProj * vec4(sp, 1.0);
        if (c.w <= 0.0) continue;
        vec2 suv = c.xy / c.w * 0.5 + 0.5;
        if (suv.x < 0.0 || suv.x > 1.0 || suv.y < 0.0 || suv.y > 1.0) continue;
        vec4 qn = texture(uNormal, suv);
        if (dot(qn.xyz, qn.xyz) < 0.01) continue;             // the sky is already in the ambient light
        vec3 Q = viewPos(uDepth, suv);
        vec3 D = Q - P;
        float dist = length(D);
        if (dist < 0.05 || dist > radius * 1.5) continue;
        D /= dist;
        vec3 nq = qn.xyz * 2.0 - 1.0;
        if (dot(nq, nq) < 1e-4) continue;
        vec3 NQ = normalize(mat3(uView) * nq);
        float w = max(dot(N, D), 0.0) * max(dot(NQ, -D), 0.0) / (1.0 + dist * dist * 0.5);
        vec3 col = texture(uColor, suv).rgb;
        if (any(isnan(col)) || any(isinf(col))) continue;
        sum += clamp(col, vec3(0.0), vec3(8.0)) * w;
    }
    vec3 gi = sum / float(COUNT) * 2.0;
    if (any(isnan(gi)) || any(isinf(gi))) gi = vec3(0.0);   // one bad pixel would turn into a black square after the blur
    fragColor = vec4(gi, 1.0);
}
)";

static const char* BLUR_RGB_FS = R"(
in vec2 vUV;
uniform sampler2D uSrc;
uniform vec2 uTexel;
out vec4 fragColor;
void main() {
    vec3 s = vec3(0.0);
    for (int x = -2; x < 2; ++x)
        for (int y = -2; y < 2; ++y) s += texture(uSrc, vUV + (vec2(x, y) + 0.5) * uTexel * 1.5).rgb;
    fragColor = vec4(s / 16.0, 1.0);
}
)";

static const char* BLOOM_PRE_FS = R"(
in vec2 vUV;
uniform sampler2D uSrc;
uniform vec2 uTexel;
uniform float uThreshold;
out vec4 fragColor;
vec3 tap(vec2 o) { vec3 c = texture(uSrc, vUV + o * uTexel).rgb; return any(isnan(c)) ? vec3(0.0) : min(c, vec3(40.0)); }
void main() {
    vec3 c = (tap(vec2(-1, -1)) + tap(vec2(1, -1)) + tap(vec2(-1, 1)) + tap(vec2(1, 1))) * 0.25;
    float b = max(c.r, max(c.g, c.b));
    float knee = uThreshold * 0.5;
    float soft = clamp(b - uThreshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee + 1e-4);
    float contrib = max(soft, b - uThreshold) / max(b, 1e-4);
    fragColor = vec4(c * contrib, 1.0);
}
)";

static const char* DOWN_FS = R"(
in vec2 vUV;
uniform sampler2D uSrc;
uniform vec2 uTexel;
out vec4 fragColor;
void main() {
    vec3 a = texture(uSrc, vUV + vec2(-1, -1) * uTexel).rgb, b = texture(uSrc, vUV + vec2(1, -1) * uTexel).rgb;
    vec3 c = texture(uSrc, vUV + vec2(-1, 1) * uTexel).rgb, d = texture(uSrc, vUV + vec2(1, 1) * uTexel).rgb;
    vec3 e = texture(uSrc, vUV).rgb;
    fragColor = vec4((a + b + c + d) * 0.125 + e * 0.5, 1.0);
}
)";

static const char* UP_FS = R"(
in vec2 vUV;
uniform sampler2D uSrc;
uniform vec2 uTexel;
out vec4 fragColor;
void main() {
    vec3 s = texture(uSrc, vUV).rgb * 4.0;
    s += (texture(uSrc, vUV + vec2(-1, 0) * uTexel).rgb + texture(uSrc, vUV + vec2(1, 0) * uTexel).rgb +
          texture(uSrc, vUV + vec2(0, -1) * uTexel).rgb + texture(uSrc, vUV + vec2(0, 1) * uTexel).rgb) * 2.0;
    s += texture(uSrc, vUV + vec2(-1, -1) * uTexel).rgb + texture(uSrc, vUV + vec2(1, -1) * uTexel).rgb +
         texture(uSrc, vUV + vec2(-1, 1) * uTexel).rgb + texture(uSrc, vUV + vec2(1, 1) * uTexel).rgb;
    fragColor = vec4(s / 16.0, 1.0);
}
)";

static const char* COMPOSITE_FS = R"(
in vec2 vUV;
uniform sampler2D uColor;
uniform sampler2D uNormal;
uniform sampler2D uDepth;
uniform sampler2D uAO;
uniform sampler2D uBloom;
uniform float uExposure;
uniform float uBloomAmt;
uniform float uAOAmt;
uniform float uContrast;
uniform float uSaturation;
uniform float uTemperature;
uniform float uVignette;
uniform int uSSR;
uniform int uHasBloom;
uniform sampler2D uGI;
uniform float uGIAmt;
uniform float uContact;        // contact shadows (0 = off)
uniform vec3 uSunView;         // direction to the sun in view space
uniform vec2 uSunUV;           // the sun on screen
uniform float uRays;           // sun rays (0 = off)
uniform vec3 uSunCol;
uniform float uAspect;
out vec4 fragColor;

vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }

vec3 reflection(vec3 c, vec4 nb) {
    float metal = nb.a >= 2.0 ? 1.0 : 0.0;
    float rough = nb.a - metal * 2.0;
    if (rough > 0.55) return c;
    vec3 P = viewPos(uDepth, vUV);
    vec3 N = normalize(mat3(uView) * (nb.xyz * 2.0 - 1.0));
    vec3 V = normalize(P);
    vec3 R = normalize(reflect(V, N));
    float stepLen = 0.08 + -P.z * 0.01;
    vec3 pos = P + N * 0.03;
    vec2 hit = vec2(-1.0);
    for (int i = 0; i < 40; ++i) {
        pos += R * stepLen;
        stepLen *= 1.09;
        vec4 cp = uProj * vec4(pos, 1.0);
        if (cp.w <= 0.0) break;
        vec2 suv = cp.xy / cp.w * 0.5 + 0.5;
        if (suv.x < 0.0 || suv.x > 1.0 || suv.y < 0.0 || suv.y > 1.0) break;
        float sz = viewPos(uDepth, suv).z;
        float diff = sz - pos.z;
        if (diff > 0.0 && diff < 0.35 + stepLen * 1.5) {
            // refine between the last two steps
            vec3 a = pos - R * stepLen / 1.09, b = pos;
            for (int k = 0; k < 5; ++k) {
                vec3 m = (a + b) * 0.5;
                vec4 cm = uProj * vec4(m, 1.0);
                vec2 muv = cm.xy / cm.w * 0.5 + 0.5;
                if (viewPos(uDepth, muv).z > m.z) b = m; else a = m;
            }
            vec4 cb = uProj * vec4(b, 1.0);
            hit = cb.xy / cb.w * 0.5 + 0.5;
            break;
        }
    }
    if (hit.x < 0.0) return c;
    if (dot(texture(uNormal, hit).xyz, texture(uNormal, hit).xyz) < 0.01) return c;   // the sky is already in the reflection
    vec2 e = abs(hit * 2.0 - 1.0);
    float edge = 1.0 - smoothstep(0.75, 1.0, max(e.x, e.y));
    float fres = metal > 0.5 ? 0.85 : 0.04 + 0.96 * pow(clamp(1.0 - dot(-V, N), 0.0, 1.0), 5.0);
    float amount = fres * edge * (1.0 - rough / 0.55) * 0.9;
    vec3 hc = texture(uColor, hit).rgb;
    if (metal > 0.5) hc *= clamp(c / max(max(c.r, max(c.g, c.b)), 1e-3), 0.0, 1.0) * 0.6 + 0.4;   // tinted by the metal
    return mix(c, hc, amount);
}

// small shadows where things touch: a short ray towards the sun through the depth buffer
float contactShadow(vec3 P, vec3 N) {
    float facing = clamp(dot(N, uSunView) * 4.0, 0.0, 1.0);
    if (facing <= 0.0) return 1.0;
    float len = 0.12 + -P.z * 0.008;
    vec3 pos = P + N * 0.01;
    float j = hash12(gl_FragCoord.xy);
    const int STEPS = 12;
    for (int i = 0; i < STEPS; ++i) {
        vec3 s = pos + uSunView * len * (float(i) + j) / float(STEPS);
        vec4 cp = uProj * vec4(s, 1.0);
        vec2 suv = cp.xy / cp.w * 0.5 + 0.5;
        if (suv.x < 0.0 || suv.x > 1.0 || suv.y < 0.0 || suv.y > 1.0) break;
        float d = viewPos(uDepth, suv).z - s.z;
        if (d > 0.005 && d < 0.25) {
            vec2 e = abs(suv * 2.0 - 1.0);
            return 1.0 - facing * (1.0 - smoothstep(0.8, 1.0, max(e.x, e.y)));
        }
    }
    return 1.0;
}

// light shafts: walk towards the sun on screen and count how much sky is visible on the way
vec3 sunRays() {
    vec2 delta = uSunUV - vUV;
    float dist = length(delta * vec2(uAspect, 1.0));
    float fall = 1.0 - smoothstep(0.0, 1.1, dist);
    if (fall <= 0.0) return vec3(0.0);
    const int STEPS = 32;
    vec2 stepUV = delta / float(STEPS);
    vec2 uv = vUV + stepUV * hash12(gl_FragCoord.xy);
    float sum = 0.0, w = 1.0, total = 0.0;
    for (int i = 0; i < STEPS; ++i) {
        uv += stepUV;
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) break;
        vec4 n = texture(uNormal, uv);
        sum += (dot(n.xyz, n.xyz) < 0.01 ? 1.0 : 0.0) * w;
        total += w;
        w *= 0.97;
    }
    if (total <= 0.0) return vec3(0.0);
    return uSunCol * (sum / total) * fall * fall;
}

void main() {
    vec3 c = texture(uColor, vUV).rgb;
    if (any(isnan(c))) c = vec3(0.0);
    vec4 nb = texture(uNormal, vUV);
    bool sky = dot(nb.xyz, nb.xyz) < 0.01;
    if (!sky) {
        if (uGIAmt > 0.0) {
            // the bounced light takes the color of this surface (roughly: its hue)
            vec3 hue = clamp(c / max(max(c.r, max(c.g, c.b)), 1e-3), 0.0, 1.0);
            vec3 g = texture(uGI, vUV).rgb;
            if (!(any(isnan(g)) || any(isinf(g)))) c += clamp(g, vec3(0.0), vec3(8.0)) * uGIAmt * (0.15 + 0.6 * hue);
        }
        if (uContact > 0.0) {
            vec3 P = viewPos(uDepth, vUV);
            vec3 N = normalize(mat3(uView) * (nb.xyz * 2.0 - 1.0));
            float near = 1.0 - smoothstep(12.0, 25.0, -P.z);   // only close up: far away it is just noise
            if (near > 0.0) c *= mix(1.0, contactShadow(P, N), uContact * 0.75 * near);
        }
        c *= mix(1.0, texture(uAO, vUV).r, uAOAmt);
        if (uSSR == 1) c = reflection(c, nb);
    }
    if (uHasBloom == 1) {
        vec3 b = texture(uBloom, vUV).rgb;
        if (!(any(isnan(b)) || any(isinf(b)))) c += b * uBloomAmt;
    }
    if (any(isnan(c)) || any(isinf(c))) c = texture(uColor, vUV).rgb;
    if (uRays > 0.0) c += sunRays() * uRays;
    c = aces(c * uExposure);
    // white balance: warm (+) or cold (-)
    c *= vec3(1.0 + uTemperature * 0.12, 1.0 + uTemperature * 0.02, 1.0 - uTemperature * 0.12);
    vec3 g = pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
    g = clamp((g - 0.5) * uContrast + 0.5, 0.0, 1.0);
    float l = dot(g, vec3(0.299, 0.587, 0.114));
    g = clamp(mix(vec3(l), g, uSaturation), 0.0, 1.0);
    vec2 d = vUV - 0.5;
    g *= 1.0 - uVignette * smoothstep(0.25, 0.75, length(d * vec2(1.0, 0.8)) * 1.2);
    fragColor = vec4(g, dot(g, vec3(0.299, 0.587, 0.114)));
}
)";

static const char* FXAA_FS = R"(
in vec2 vUV;
uniform sampler2D uSrc;
uniform sampler2D uDepth;
uniform vec2 uTexel;
uniform int uAA;
out vec4 fragColor;
void main() {
    gl_FragDepth = texture(uDepth, vUV).r;   // so lines and the gizmo drawn afterwards still hide behind things
    vec4 m = texture(uSrc, vUV);
    if (uAA == 0) { fragColor = vec4(m.rgb, 1.0); return; }
    float lNW = texture(uSrc, vUV + vec2(-1, -1) * uTexel).a, lNE = texture(uSrc, vUV + vec2(1, -1) * uTexel).a;
    float lSW = texture(uSrc, vUV + vec2(-1, 1) * uTexel).a, lSE = texture(uSrc, vUV + vec2(1, 1) * uTexel).a;
    float lM = m.a;
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin < max(0.0312, lMax * 0.125)) { fragColor = vec4(m.rgb, 1.0); return; }
    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), ((lNW + lSW) - (lNE + lSE)));
    float reduce = max((lNW + lNE + lSW + lSE) * 0.25 * 0.125, 1.0 / 128.0);
    float rcpMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * rcpMin, vec2(-8.0), vec2(8.0)) * uTexel;
    vec3 a = 0.5 * (texture(uSrc, vUV + dir * (1.0 / 3.0 - 0.5)).rgb + texture(uSrc, vUV + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(uSrc, vUV - dir * 0.5).rgb + texture(uSrc, vUV + dir * 0.5).rgb);
    float lB = dot(b, vec3(0.299, 0.587, 0.114));
    fragColor = vec4((lB < lMin || lB > lMax) ? a : b, 1.0);
}
)";

static GLuint compileShader(GLenum type, const std::string& src) {
    GLuint s = glCreateShader(type);
    const char* c = src.c_str();
    glShaderSource(s, 1, &c, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Post shader error:\n%s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint postProgram(const char* fs) {
    std::string f = std::string("#version 330 core\n") + COMMON + fs;
    GLuint v = compileShader(GL_VERTEX_SHADER, FULL_VS), p = 0;
    GLuint ff = compileShader(GL_FRAGMENT_SHADER, f);
    if (v && ff) {
        p = glCreateProgram();
        glAttachShader(p, v);
        glAttachShader(p, ff);
        glLinkProgram(p);
        GLint ok = 0;
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) { std::fprintf(stderr, "Post shader link error\n"); p = 0; }
    }
    if (v) glDeleteShader(v);
    if (ff) glDeleteShader(ff);
    return p;
}

bool Renderer::initPost() {
    ssaoProg = postProgram(SSAO_FS);
    blurProg = postProgram(BLUR_FS);
    bloomPreProg = postProgram(BLOOM_PRE_FS);
    downProg = postProgram(DOWN_FS);
    upProg = postProgram(UP_FS);
    compositeProg = postProgram(COMPOSITE_FS);
    fxaaProg = postProgram(FXAA_FS);
    giProg = postProgram(GI_FS);
    giBlurProg = postProgram(BLUR_RGB_FS);
    postReady = ssaoProg && blurProg && bloomPreProg && downProg && upProg && compositeProg && fxaaProg && giProg && giBlurProg;
    if (!postReady) std::fprintf(stderr, "Post-processing is not available on this graphics card\n");
    return postReady;
}

static GLuint makeTex(GLint internal, GLenum format, GLenum type, int w, int h, bool linear) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

static GLuint makeFbo(GLuint color, GLuint color2, GLuint depth) {
    GLuint f = 0;
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    if (color) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    if (color2) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, color2, 0);
    if (depth) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
    if (color2) {
        GLenum bufs[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, bufs);
    }
    return f;
}

void Renderer::freePostTargets() {
    GLuint texs[] = {hdrColor, hdrNormal, hdrDepth, aoTex, aoBlurTex, ldrTex, giTex, giBlurTex};
    for (GLuint t : texs) if (t) glDeleteTextures(1, &t);
    GLuint fbos[] = {hdrFbo, aoFbo, aoBlurFbo, ldrFbo, giFbo, giBlurFbo};
    for (GLuint f : fbos) if (f) glDeleteFramebuffers(1, &f);
    for (int i = 0; i < BLOOM_LEVELS; ++i) {
        if (bloomTex[i]) glDeleteTextures(1, &bloomTex[i]);
        if (bloomFbo[i]) glDeleteFramebuffers(1, &bloomFbo[i]);
        bloomTex[i] = bloomFbo[i] = 0;
    }
    hdrColor = hdrNormal = hdrDepth = aoTex = aoBlurTex = ldrTex = 0;
    hdrFbo = aoFbo = aoBlurFbo = ldrFbo = 0;
    giTex = giBlurTex = giFbo = giBlurFbo = 0;
    postW = postH = 0;
}

bool Renderer::ensurePostTargets(int w, int h) {
    if (w == postW && h == postH && hdrFbo) return true;
    freePostTargets();
    postW = w;
    postH = h;
    hdrColor = makeTex(GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, true);
    hdrNormal = makeTex(GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, false);
    hdrDepth = makeTex(GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_FLOAT, w, h, false);
    hdrFbo = makeFbo(hdrColor, hdrNormal, hdrDepth);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    int aw = std::max(1, w / 2), ah = std::max(1, h / 2);
    aoTex = makeTex(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, aw, ah, true);
    aoFbo = makeFbo(aoTex, 0, 0);
    aoBlurTex = makeTex(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, aw, ah, true);
    aoBlurFbo = makeFbo(aoBlurTex, 0, 0);
    giTex = makeTex(GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, aw, ah, true);
    giFbo = makeFbo(giTex, 0, 0);
    giBlurTex = makeTex(GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, aw, ah, true);
    giBlurFbo = makeFbo(giBlurTex, 0, 0);
    int bw = w, bh = h;
    for (int i = 0; i < BLOOM_LEVELS; ++i) {
        bw = std::max(1, bw / 2);
        bh = std::max(1, bh / 2);
        bloomW[i] = bw;
        bloomH[i] = bh;
        bloomTex[i] = makeTex(GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, bw, bh, true);
        bloomFbo[i] = makeFbo(bloomTex[i], 0, 0);
    }
    ldrTex = makeTex(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, w, h, true);
    ldrFbo = makeFbo(ldrTex, 0, 0);
    ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
    if (!ok) {
        std::fprintf(stderr, "HDR framebuffers are not supported: no post-processing\n");
        freePostTargets();
        postReady = false;
    }
    return ok;
}

static void bindTex(int unit, GLuint t) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, t);
}

static void uni1i(GLuint p, const char* n, int v) { glUniform1i(glGetUniformLocation(p, n), v); }
static void uni1f(GLuint p, const char* n, float v) { glUniform1f(glGetUniformLocation(p, n), v); }
static void uni2f(GLuint p, const char* n, float a, float b) { glUniform2f(glGetUniformLocation(p, n), a, b); }
static void uniM(GLuint p, const char* n, const mat4& m) { glUniformMatrix4fv(glGetUniformLocation(p, n), 1, GL_FALSE, m.m); }

void Renderer::endScene() {
    if (!postActive) return;
    postActive = false;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glBindVertexArray(emptyVao);
    mat4 inv = proj.inverse();
    auto pass = [&](GLuint fbo, int w, int h, GLuint prog) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, w, h);
        glUseProgram(prog);
        uniM(prog, "uProj", proj);
        uniM(prog, "uInvProj", inv);
        uniM(prog, "uView", view);
    };
    // ambient occlusion (half size, then blurred)
    bool ao = light.ao > 0.01f;
    if (ao) {
        pass(aoFbo, std::max(1, postW / 2), std::max(1, postH / 2), ssaoProg);
        bindTex(0, hdrDepth); uni1i(ssaoProg, "uDepth", 0);
        bindTex(1, hdrNormal); uni1i(ssaoProg, "uNormal", 1);
        uni1f(ssaoProg, "uRadius", 0.55f);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        pass(aoBlurFbo, std::max(1, postW / 2), std::max(1, postH / 2), blurProg);
        bindTex(0, aoTex); uni1i(blurProg, "uSrc", 0);
        uni2f(blurProg, "uTexel", 2.0f / postW, 2.0f / postH);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    // bounced light (half size, then blurred)
    bool gi = light.bounceLight > 0.01f;
    if (gi) {
        pass(giFbo, std::max(1, postW / 2), std::max(1, postH / 2), giProg);
        bindTex(0, hdrDepth); uni1i(giProg, "uDepth", 0);
        bindTex(1, hdrNormal); uni1i(giProg, "uNormal", 1);
        bindTex(2, hdrColor); uni1i(giProg, "uColor", 2);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        pass(giBlurFbo, std::max(1, postW / 2), std::max(1, postH / 2), giBlurProg);
        bindTex(0, giTex); uni1i(giBlurProg, "uSrc", 0);
        uni2f(giBlurProg, "uTexel", 2.0f / postW, 2.0f / postH);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    // bloom: the bright parts, made smaller and smaller, then added back up
    bool bloom = light.bloom > 0.01f;
    if (bloom) {
        pass(bloomFbo[0], bloomW[0], bloomH[0], bloomPreProg);
        bindTex(0, hdrColor); uni1i(bloomPreProg, "uSrc", 0);
        uni2f(bloomPreProg, "uTexel", 1.0f / postW, 1.0f / postH);
        uni1f(bloomPreProg, "uThreshold", 1.0f);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        for (int i = 1; i < BLOOM_LEVELS; ++i) {
            pass(bloomFbo[i], bloomW[i], bloomH[i], downProg);
            bindTex(0, bloomTex[i - 1]); uni1i(downProg, "uSrc", 0);
            uni2f(downProg, "uTexel", 1.0f / bloomW[i - 1], 1.0f / bloomH[i - 1]);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        for (int i = BLOOM_LEVELS - 2; i >= 0; --i) {
            pass(bloomFbo[i], bloomW[i], bloomH[i], upProg);
            bindTex(0, bloomTex[i + 1]); uni1i(upProg, "uSrc", 0);
            uni2f(upProg, "uTexel", 1.0f / bloomW[i + 1], 1.0f / bloomH[i + 1]);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_BLEND);
    }
    // everything together, tone mapped and graded
    pass(ldrFbo, postW, postH, compositeProg);
    bindTex(0, hdrColor); uni1i(compositeProg, "uColor", 0);
    bindTex(1, hdrNormal); uni1i(compositeProg, "uNormal", 1);
    bindTex(2, hdrDepth); uni1i(compositeProg, "uDepth", 2);
    bindTex(3, ao ? aoBlurTex : 0); uni1i(compositeProg, "uAO", 3);
    bindTex(4, bloom ? bloomTex[0] : 0); uni1i(compositeProg, "uBloom", 4);
    uni1f(compositeProg, "uExposure", light.exposure);
    uni1f(compositeProg, "uBloomAmt", light.bloom * 0.35f);
    uni1f(compositeProg, "uAOAmt", ao ? light.ao : 0.0f);
    uni1f(compositeProg, "uContrast", light.contrast);
    uni1f(compositeProg, "uSaturation", light.saturation);
    uni1f(compositeProg, "uTemperature", light.temperature);
    uni1f(compositeProg, "uVignette", light.vignette);
    uni1i(compositeProg, "uSSR", light.reflections ? 1 : 0);
    uni1i(compositeProg, "uHasBloom", bloom ? 1 : 0);
    bindTex(5, gi ? giBlurTex : 0); uni1i(compositeProg, "uGI", 5);
    uni1f(compositeProg, "uGIAmt", gi ? light.bounceLight : 0.0f);
    {
        // the sun in view space and on screen
        bool sunUp = light.sunDir.y > -0.05f;
        vec3 sv = normalize(vec3(view.m[0] * light.sunDir.x + view.m[4] * light.sunDir.y + view.m[8] * light.sunDir.z,
                                 view.m[1] * light.sunDir.x + view.m[5] * light.sunDir.y + view.m[9] * light.sunDir.z,
                                 view.m[2] * light.sunDir.x + view.m[6] * light.sunDir.y + view.m[10] * light.sunDir.z));
        glUniform3f(glGetUniformLocation(compositeProg, "uSunView"), sv.x, sv.y, sv.z);
        uni1f(compositeProg, "uContact", light.shadows && sunUp ? light.contactShadows : 0.0f);
        // the sun far away in front of the camera: where is it on screen?
        float clip[4] = {0, 0, 0, 0};
        float in4[4] = {sv.x * 1000.0f, sv.y * 1000.0f, sv.z * 1000.0f, 1.0f};
        for (int r = 0; r < 4; ++r)
            for (int k = 0; k < 4; ++k) clip[r] += proj.m[k * 4 + r] * in4[k];
        float rays = 0.0f;
        float su = 0.5f, sv2 = 0.5f;
        if (sunUp && clip[3] > 0.0f && light.sunRays > 0.01f) {
            su = clip[0] / clip[3] * 0.5f + 0.5f;
            sv2 = clip[1] / clip[3] * 0.5f + 0.5f;
            float off = std::max(std::fabs(su - 0.5f), std::fabs(sv2 - 0.5f));
            rays = light.sunRays * 0.35f * (1.0f - clampf((off - 0.5f) / 0.8f, 0, 1));
        }
        uni2f(compositeProg, "uSunUV", su, sv2);
        uni1f(compositeProg, "uRays", rays);
        vec3 sc = light.sunColor;
        glUniform3f(glGetUniformLocation(compositeProg, "uSunCol"), std::pow(sc.x, 2.2f), std::pow(sc.y, 2.2f), std::pow(sc.z, 2.2f));
        uni1f(compositeProg, "uAspect", (float)postW / (float)std::max(1, postH));
    }
    glDrawArrays(GL_TRIANGLES, 0, 3);
    // anti-aliasing, into the window (with the depth, for what is drawn on top)
    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
    glViewport(vpX, vpY, postW, postH);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glDepthMask(GL_TRUE);
    glUseProgram(fxaaProg);
    bindTex(0, ldrTex); uni1i(fxaaProg, "uSrc", 0);
    bindTex(1, hdrDepth); uni1i(fxaaProg, "uDepth", 1);
    uni2f(fxaaProg, "uTexel", 1.0f / postW, 1.0f / postH);
    uni1i(fxaaProg, "uAA", light.antiAliasing ? 1 : 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDepthFunc(GL_LEQUAL);
    for (int u = 5; u >= 0; --u) bindTex(u, 0);
    // what comes next (lines, the gizmo) is drawn straight into the window
    glEnable(GL_CULL_FACE);
    glUseProgram(meshProg);
    glUniform1i(uDirect, 1);
    glUseProgram(particleProg);
    glUniform1i(glGetUniformLocation(particleProg, "uDirect"), 1);
    glUseProgram(skyProg);
    glUniform1i(glGetUniformLocation(skyProg, "uDirect"), 1);
    glUseProgram(meshProg);
}
