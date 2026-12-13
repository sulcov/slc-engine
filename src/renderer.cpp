#include "renderer.h"
#include <cstdio>
#include <cstring>
#include <algorithm>
#include "image.h"
#include "fonts_embedded.h"
#include "../third_party/stb/stb_image.h"
#include <cmath>
#include <vector>

// ---------------------------------------------------------------- shaders

static const char* MESH_VS = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in vec2 aUV;
uniform mat4 uModel;
uniform mat4 uNormalMat;
uniform mat4 uViewProj;
uniform mat4 uLightVP;
uniform vec3 uObjScale;
out vec3 vWorld;
out vec3 vNormal;
out vec3 vColor;
out vec2 vUV;
out vec3 vObjPos;
out vec3 vObjNormal;
out vec4 vShadow;
void main() {
    vec4 w = uModel * vec4(aPos, 1.0);
    vWorld = w.xyz;
    vNormal = mat3(uNormalMat) * aNormal;
    vColor = aColor;
    vUV = aUV;
    vObjPos = aPos * uObjScale;
    vObjNormal = aNormal;
    vShadow = uLightVP * w;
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
in vec4 vShadow;
uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform vec3 uAmbient;
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform vec3 uTint;
uniform float uChecker;
uniform float uEmissive;
uniform float uAlpha;
uniform float uFlashOn;
uniform vec3 uFlashDir;
uniform float uShadowOn;
uniform float uShadowStrength;
uniform float uShadowTexel;
uniform sampler2DShadow uShadowMap;
uniform int uPointCount;
uniform vec3 uPointPos[MAX_POINTS];
uniform vec3 uPointColor[MAX_POINTS];
uniform float uPointRange[MAX_POINTS];
uniform sampler2D uTex;
uniform int uTexMode;
uniform float uTexScale;
out vec4 fragColor;

float sunShadow(vec3 n) {
    if (uShadowOn < 0.5) return 1.0;
    vec3 p = vShadow.xyz / vShadow.w * 0.5 + 0.5;
    if (p.x <= 0.0 || p.x >= 1.0 || p.y <= 0.0 || p.y >= 1.0 || p.z >= 1.0) return 1.0;
    float bias = max(0.0022 * (1.0 - dot(n, uSunDir)), 0.0006);
    float sum = 0.0;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            sum += texture(uShadowMap, vec3(p.xy + vec2(x, y) * uShadowTexel, p.z - bias));
    return sum / 9.0;
}

vec3 sampleTexture() {
    if (uTexMode == 1) return texture(uTex, vUV).rgb;
    // box mapping: project the texture from the three axes of the object
    vec3 w = abs(normalize(vObjNormal));
    w = pow(w, vec3(4.0));
    w /= (w.x + w.y + w.z);
    vec3 p = vObjPos * uTexScale;
    return texture(uTex, p.zy).rgb * w.x + texture(uTex, p.xz).rgb * w.y + texture(uTex, p.xy).rgb * w.z;
}

void main() {
    vec3 n = normalize(vNormal);
    vec3 albedo = vColor * uTint;
    if (uTexMode > 0) albedo *= sampleTexture();

    if (uChecker > 0.0) {
        vec3 p = floor(vWorld * uChecker + 0.001);
        float c = mod(p.x + p.y + p.z, 2.0);
        albedo *= mix(0.82, 1.0, c);
    }

    float diff = max(dot(n, uSunDir), 0.0);
    float sh = diff > 0.0 ? sunShadow(n) : 1.0;
    sh = mix(1.0, sh, uShadowStrength);
    float hemi = 0.5 + 0.5 * n.y;
    vec3 light = uAmbient * mix(0.55, 1.0, hemi) + uSunColor * diff * sh;

    for (int i = 0; i < uPointCount; ++i) {
        vec3 d = uPointPos[i] - vWorld;
        float dist = length(d);
        float r = max(uPointRange[i], 0.01);
        if (dist >= r) continue;
        vec3 L = d / max(dist, 0.0001);
        float fall = clamp(1.0 - pow(dist / r, 4.0), 0.0, 1.0);
        float att = fall * fall / (1.0 + dist * dist * 0.15);
        float nd = max(dot(n, L), 0.0) * 0.85 + 0.15;
        light += uPointColor[i] * att * nd;
    }

    vec3 toFrag = vWorld - uCamPos;
    float dist = length(toFrag);
    if (uFlashOn > 0.5) {
        vec3 L = toFrag / max(dist, 0.0001);
        float cone = smoothstep(0.86, 0.96, dot(L, uFlashDir));
        float atten = 1.0 / (1.0 + 0.09 * dist + 0.03 * dist * dist);
        light += vec3(1.0, 0.92, 0.75) * cone * atten * max(dot(n, -L), 0.0) * 3.0;
    }

    vec3 color = mix(albedo * light, albedo, uEmissive);
    float fog = 1.0 - exp(-pow(dist * uFogDensity, 1.6));
    color = mix(color, uFogColor, clamp(fog, 0.0, 1.0));
    color = pow(color, vec3(1.0 / 1.1));
    fragColor = vec4(color, uAlpha);
}
)";

static const char* SHADOW_VS = R"(#version 330 core
layout(location = 0) in vec3 aPos;
uniform mat4 uLightVP;
uniform mat4 uModel;
void main() { gl_Position = uLightVP * uModel * vec4(aPos, 1.0); }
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
out vec4 fragColor;
void main() {
    vec4 far = uInvVP * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(far.xyz / far.w - uCam);
    float t = clamp(dir.y, 0.0, 1.0);
    vec3 col = mix(uHorizon, uTop, pow(t, 0.6));
    if (dir.y < 0.0) col = uHorizon * 0.92;
    float s = max(dot(dir, uSun), 0.0);
    col += uDisc * vec3(1.0, 0.9, 0.7) * (pow(s, 600.0) * 3.0 + pow(s, 12.0) * 0.18);
    fragColor = vec4(col, 1.0);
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
    glBindVertexArray(0);
    m.indexCount = (GLsizei)idx.size();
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
    fragColor = vec4(vColor.rgb, a);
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

    uModel      = glGetUniformLocation(meshProg, "uModel");
    uNormalMat  = glGetUniformLocation(meshProg, "uNormalMat");
    uViewProj   = glGetUniformLocation(meshProg, "uViewProj");
    uCamPos     = glGetUniformLocation(meshProg, "uCamPos");
    uSunDir     = glGetUniformLocation(meshProg, "uSunDir");
    uSunColor   = glGetUniformLocation(meshProg, "uSunColor");
    uAmbient    = glGetUniformLocation(meshProg, "uAmbient");
    uFogColor   = glGetUniformLocation(meshProg, "uFogColor");
    uFogDensity = glGetUniformLocation(meshProg, "uFogDensity");
    uTint       = glGetUniformLocation(meshProg, "uTint");
    uChecker    = glGetUniformLocation(meshProg, "uChecker");
    uEmissive   = glGetUniformLocation(meshProg, "uEmissive");
    uAlpha      = glGetUniformLocation(meshProg, "uAlpha");
    uFlashOn    = glGetUniformLocation(meshProg, "uFlashOn");
    uFlashDir   = glGetUniformLocation(meshProg, "uFlashDir");
    uShadowOn   = glGetUniformLocation(meshProg, "uShadowOn");
    uShadowMap  = glGetUniformLocation(meshProg, "uShadowMap");
    uLightVP    = glGetUniformLocation(meshProg, "uLightVP");
    uShadowStrength = glGetUniformLocation(meshProg, "uShadowStrength");
    uShadowTexel = glGetUniformLocation(meshProg, "uShadowTexel");
    uPointCount = glGetUniformLocation(meshProg, "uPointCount");
    uPointPos   = glGetUniformLocation(meshProg, "uPointPos");
    uPointColor = glGetUniformLocation(meshProg, "uPointColor");
    uPointRange = glGetUniformLocation(meshProg, "uPointRange");
    uTex        = glGetUniformLocation(meshProg, "uTex");
    uTexMode    = glGetUniformLocation(meshProg, "uTexMode");
    uTexScale   = glGetUniformLocation(meshProg, "uTexScale");
    uObjScale   = glGetUniformLocation(meshProg, "uObjScale");
    uShadowVP   = glGetUniformLocation(shadowProg, "uLightVP");
    uShadowModel = glGetUniformLocation(shadowProg, "uModel");

    glUseProgram(meshProg);
    glUniform1i(uTex, 0);
    glUniform1i(uShadowMap, 1);

    // shadow map: a depth texture rendered from the sun
    glGenTextures(1, &shadowTex);
    glBindTexture(GL_TEXTURE_2D, shadowTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, shadowSize, shadowSize, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &shadowFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    bool fboOk = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
    if (!fboOk) std::fprintf(stderr, "Shadow framebuffer is not supported, shadows disabled\n");
    shadowReady = fboOk;
    glBindTexture(GL_TEXTURE_2D, 0);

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
    glUseProgram(meshProg);
}

void Renderer::shutdown() {
    releaseTextures();
    if (shadowTex) glDeleteTextures(1, &shadowTex);
    if (shadowFbo) glDeleteFramebuffers(1, &shadowFbo);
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

void Renderer::beginShadowPass(const Camera& c, const Light& l) {
    // the shadow area follows the camera: a box around the point in front of it
    vec3 f = c.forward();
    vec3 center = c.pos + vec3(f.x, 0, f.z) * 18.0f;
    const float radius = 42.0f;
    vec3 up = std::fabs(l.sunDir.y) > 0.98f ? vec3(0, 0, 1) : vec3(0, 1, 0);
    mat4 view = mat4::lookAt(center + l.sunDir * 120.0f, center, up);
    // snap to whole shadow-map texels so the shadows don't shimmer when the camera moves
    float texel = radius * 2.0f / shadowSize;
    vec3 lc = view.transformPoint(center);
    view.m[12] -= lc.x - std::floor(lc.x / texel) * texel;
    view.m[13] -= lc.y - std::floor(lc.y / texel) * texel;
    mat4 proj = mat4::ortho(-radius, radius, -radius, radius, 1.0f, 260.0f);
    lightVP = proj * view;

    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
    glViewport(0, 0, shadowSize, shadowSize);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);
    glUseProgram(shadowProg);
    glUniformMatrix4fv(uShadowVP, 1, GL_FALSE, lightVP.m);
}

void Renderer::shadowMesh(const Mesh& mesh, const mat4& model) {
    if (!mesh.vao) return;
    glUniformMatrix4fv(uShadowModel, 1, GL_FALSE, model.m);
    glBindVertexArray(mesh.vao);
    glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
}

void Renderer::endShadowPass() {
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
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

    glViewport(x, winH - y - h, w, h);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glDisable(GL_BLEND);

    mat4 proj = mat4::perspective(c.fov, (float)w / (float)h, 0.05f, 1000.0f);
    mat4 view = mat4::lookAt(c.pos, c.pos + c.forward(), {0, 1, 0});
    viewProj = proj * view;

    glUseProgram(meshProg);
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

    bool sh = l.shadows && shadowReady;
    glUniform1f(uShadowOn, sh ? 1.0f : 0.0f);
    glUniform1f(uShadowStrength, l.shadowStrength);
    glUniform1f(uShadowTexel, 1.0f / shadowSize);
    glUniformMatrix4fv(uLightVP, 1, GL_FALSE, lightVP.m);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, sh ? shadowTex : 0);
    glActiveTexture(GL_TEXTURE0);

    // point lights: the closest ones to the camera
    std::vector<PointLight> pts = l.points;
    if ((int)pts.size() > MAX_POINT_LIGHTS) {
        std::partial_sort(pts.begin(), pts.begin() + MAX_POINT_LIGHTS, pts.end(),
                          [&](const PointLight& a, const PointLight& b) {
                              return length(a.pos - c.pos) - a.range < length(b.pos - c.pos) - b.range;
                          });
        pts.resize(MAX_POINT_LIGHTS);
    }
    float pos[MAX_POINT_LIGHTS * 3], col[MAX_POINT_LIGHTS * 3], rng[MAX_POINT_LIGHTS];
    for (size_t i = 0; i < pts.size(); ++i) {
        pos[i * 3] = pts[i].pos.x; pos[i * 3 + 1] = pts[i].pos.y; pos[i * 3 + 2] = pts[i].pos.z;
        col[i * 3] = pts[i].color.x; col[i * 3 + 1] = pts[i].color.y; col[i * 3 + 2] = pts[i].color.z;
        rng[i] = pts[i].range;
    }
    glUniform1i(uPointCount, (GLint)pts.size());
    if (!pts.empty()) {
        glUniform3fv(uPointPos, (GLsizei)pts.size(), pos);
        glUniform3fv(uPointColor, (GLsizei)pts.size(), col);
        glUniform1fv(uPointRange, (GLsizei)pts.size(), rng);
    }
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

void Renderer::drawMesh(const Mesh& mesh, const mat4& model, const DrawParams& p) {
    // normal matrix = inverse transpose of the model matrix (correct lighting with non-uniform scale)
    mat4 inv = model.inverse();
    mat4 nm;
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) nm.m[c * 4 + r] = inv.m[r * 4 + c];
    glUseProgram(meshProg);
    glUniformMatrix4fv(uModel, 1, GL_FALSE, model.m);
    glUniformMatrix4fv(uNormalMat, 1, GL_FALSE, nm.m);
    glUniform3f(uTint, p.tint.x, p.tint.y, p.tint.z);
    glUniform1f(uChecker, p.checker);
    glUniform1f(uEmissive, p.emissive);
    glUniform1f(uAlpha, p.alpha);
    glUniform1i(uTexMode, p.tex ? p.texMode : 0);
    glUniform1f(uTexScale, p.texScale);
    glUniform3f(uObjScale, p.objScale.x, p.objScale.y, p.objScale.z);
    glBindTexture(GL_TEXTURE_2D, p.tex);
    if (p.alpha < 1.0f) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    glBindVertexArray(mesh.vao);
    glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
    if (p.alpha < 1.0f) glDisable(GL_BLEND);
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
