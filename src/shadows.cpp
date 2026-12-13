// Shadows of the sun (cascaded shadow maps) and of lamps (6 faces per point light, 1 per spot light).
//
// The sun's shadow atlas holds 4 cascades side by side (2 x 2): a sharp one close to the camera and
// bigger, blurrier ones further away. The lamp atlas holds 6 faces for each of LAMP_SHADOWS lamps
// (one row per lamp). The mesh shader in renderer.cpp builds the same projections to read them.
#include "profiler.h"
#include "renderer.h"
#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdio>

namespace {

// a depth texture that can be compared in a shader (sampler2DShadow)
GLuint makeDepthTexture(int w, int h) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}

bool attachDepth(GLuint fbo, GLuint tex) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, tex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

// the projection a lamp face uses: looks along A, 'k' = 1 / tan(half the field of view).
// Must match lampShadow() in the mesh shader.
mat4 lampProjection(const vec3& p, const vec3& A, float k, float nearZ, float farZ) {
    vec3 U0 = std::fabs(A.y) > 0.5f ? vec3(0, 0, 1) : vec3(0, 1, 0);
    vec3 R = normalize(cross(U0, A));
    vec3 U = cross(A, R);
    float a = (farZ + nearZ) / (farZ - nearZ), b = -2.0f * farZ * nearZ / (farZ - nearZ);
    mat4 m;
    for (float& v : m.m) v = 0;
    // rows: k*R, k*U, a*A (+b), A ; stored column by column
    m.m[0] = k * R.x; m.m[4] = k * R.y; m.m[8] = k * R.z;  m.m[12] = -k * dot(R, p);
    m.m[1] = k * U.x; m.m[5] = k * U.y; m.m[9] = k * U.z;  m.m[13] = -k * dot(U, p);
    m.m[2] = a * A.x; m.m[6] = a * A.y; m.m[10] = a * A.z; m.m[14] = -a * dot(A, p) + b;
    m.m[3] = A.x;     m.m[7] = A.y;     m.m[11] = A.z;     m.m[15] = -dot(A, p);
    return m;
}

const vec3 FACES[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};

}  // namespace

bool Renderer::initShadows() {
    glGenFramebuffers(1, &shadowFbo);
    ensureShadowAtlas();
    // lamps: 6 faces x LAMP_SHADOWS rows
    lampTex = makeDepthTexture(LAMP_TILE * 6, LAMP_TILE * LAMP_SHADOWS);
    glGenFramebuffers(1, &lampFbo);
    lampReady = attachDepth(lampFbo, lampTex);
    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
    if (!shadowReady) std::fprintf(stderr, "Shadow framebuffer is not supported, shadows disabled\n");
    if (!lampReady) std::fprintf(stderr, "Lamp shadows are not supported\n");
    return shadowReady;
}

void Renderer::ensureShadowAtlas() {
    int want = highQuality ? 2048 : 1024;
    if (want == shadowTile && shadowTex) return;
    if (shadowTex) glDeleteTextures(1, &shadowTex);
    shadowTile = want;
    shadowTex = makeDepthTexture(shadowTile * 2, shadowTile * 2);
    shadowReady = attachDepth(shadowFbo, shadowTex);
    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
}

void Renderer::beginShadowPass(const Camera& c, const Light& l) {
    casters.clear();
    shadowPassDone = true;
    ensureShadowAtlas();
    sunShadowsOn = l.shadows && shadowReady;

    // the sun: 4 boxes in front of the camera, each bigger than the last
    static const float RADII[CASCADES] = {8.0f, 22.0f, 60.0f, 160.0f};
    vec3 f = c.forward();
    vec3 up = std::fabs(l.sunDir.y) > 0.98f ? vec3(0, 0, 1) : vec3(0, 1, 0);
    for (int i = 0; i < CASCADES; ++i) {
        float r = RADII[i];
        cascadeRadius[i] = r;
        vec3 center = c.pos + f * (r * 0.6f);
        mat4 view = mat4::lookAt(center + l.sunDir * 300.0f, center, up);
        // snap to whole texels so the shadows don't shimmer when the camera moves
        float texel = r * 2.0f / (float)shadowTile;
        vec3 lc = view.transformPoint(center);
        view.m[12] -= lc.x - std::floor(lc.x / texel) * texel;
        view.m[13] -= lc.y - std::floor(lc.y / texel) * texel;
        cascadeVP[i] = mat4::ortho(-r, r, -r, r, 1.0f, 600.0f) * view;
    }

    // lamps: the closest ones that cast shadows
    lampSlotOf.assign(l.points.size(), -1);
    lampCount = 0;
    if (!lampReady) return;
    std::vector<int> cand;
    for (size_t i = 0; i < l.points.size(); ++i) {
        const PointLight& p = l.points[i];
        if (p.shadows && length(p.pos - c.pos) - p.range < 60.0f) cand.push_back((int)i);
    }
    std::sort(cand.begin(), cand.end(), [&](int a, int b) {
        return length(l.points[a].pos - c.pos) - l.points[a].range < length(l.points[b].pos - c.pos) - l.points[b].range;
    });
    for (int i : cand) {
        if (lampCount >= LAMP_SHADOWS) break;
        const PointLight& p = l.points[i];
        LampSlot& s = lampSlots[lampCount];
        s.pos = p.pos;
        s.range = std::max(p.range, 0.5f);
        s.spot = p.spot;
        s.dir = normalize(p.dir);
        float fov = std::min(clampf(p.angle, 1, 170) + 10.0f, 170.0f) * (3.14159265f / 180.0f);
        s.k = 1.0f / std::tan(fov * 0.5f);
        lampSlotOf[i] = lampCount++;
    }
}

void Renderer::shadowMesh(const Mesh& mesh, const mat4& model) {
    if (!mesh.vao) return;
    vec3 lc = (mesh.bmin + mesh.bmax) * 0.5f, he = (mesh.bmax - mesh.bmin) * 0.5f;
    // radius of the bounding sphere after scaling
    float sx = length(vec3(model.m[0], model.m[1], model.m[2]));
    float sy = length(vec3(model.m[4], model.m[5], model.m[6]));
    float sz = length(vec3(model.m[8], model.m[9], model.m[10]));
    float r = length(vec3(he.x * sx, he.y * sy, he.z * sz));
    casters.push_back({&mesh, model, model.transformPoint(lc), r});
}

void Renderer::endShadowPass() {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glUseProgram(shadowProg);
    // casters with the same mesh are drawn together (instanced)
    std::sort(casters.begin(), casters.end(), [](const ShadowCaster& a, const ShadowCaster& b) { return a.mesh < b.mesh; });
    std::vector<InstanceData> batch;
    const Mesh* batchMesh = nullptr;
    auto flush = [&]() {
        if (batch.empty() || !batchMesh) return;
        glBindVertexArray(batchMesh->vao);
        glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer());
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof(InstanceData) * batch.size()), batch.data(), GL_STREAM_DRAW);
        glDrawElementsInstanced(GL_TRIANGLES, batchMesh->indexCount, GL_UNSIGNED_INT, nullptr, (GLsizei)batch.size());
        prof::countDraw();
        batch.clear();
    };
    auto draw = [&](const ShadowCaster& sc) {
        if (sc.mesh != batchMesh) { flush(); batchMesh = sc.mesh; }
        InstanceData d;
        std::memcpy(d.model, sc.model.m, sizeof(d.model));
        batch.push_back(d);
    };

    if (sunShadowsOn) {
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
        glViewport(0, 0, shadowTile * 2, shadowTile * 2);
        glClear(GL_DEPTH_BUFFER_BIT);
        glPolygonOffset(1.5f, 3.0f);
        for (int i = 0; i < CASCADES; ++i) {
            glViewport((i % 2) * shadowTile, (i / 2) * shadowTile, shadowTile, shadowTile);
            glUniformMatrix4fv(uShadowVP, 1, GL_FALSE, cascadeVP[i].m);
            float r = cascadeRadius[i];
            for (const ShadowCaster& sc : casters) {
                vec3 q = cascadeVP[i].transformPoint(sc.center);
                float m = 1.0f + sc.radius / r;
                if (std::fabs(q.x) > m || std::fabs(q.y) > m) continue;
                draw(sc);
            }
            flush();
        }
    }

    if (lampCount > 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, lampFbo);
        glViewport(0, 0, LAMP_TILE * 6, LAMP_TILE * LAMP_SHADOWS);
        glClear(GL_DEPTH_BUFFER_BIT);
        glPolygonOffset(2.0f, 4.0f);
        for (int s = 0; s < lampCount; ++s) {
            const LampSlot& ls = lampSlots[s];
            int faces = ls.spot ? 1 : 6;
            for (int f = 0; f < faces; ++f) {
                vec3 A = ls.spot ? ls.dir : FACES[f];
                float k = ls.spot ? ls.k : 1.0f;
                mat4 vp = lampProjection(ls.pos, A, k, 0.05f, ls.range);
                glViewport(f * LAMP_TILE, s * LAMP_TILE, LAMP_TILE, LAMP_TILE);
                glUniformMatrix4fv(uShadowVP, 1, GL_FALSE, vp.m);
                for (const ShadowCaster& sc : casters) {
                    vec3 d = sc.center - ls.pos;
                    if (length(d) > ls.range + sc.radius) continue;   // out of the lamp's reach
                    if (dot(d, A) < -sc.radius) continue;              // behind this face
                    draw(sc);
                }
                flush();
            }
        }
    }

    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
    casters.clear();
}
