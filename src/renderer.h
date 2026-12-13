// SLC Engine - rendering (shaders, meshes, sky, lines, 2D and font)
#pragma once
#include "gl.h"
#include "kmath.h"
#include <vector>
#include <string>
#include <unordered_map>

struct Vertex {
    vec3  pos;
    vec3  normal;
    vec3  color;
    float u = 0, v = 0;   // texture coordinates
};

struct Mesh {
    GLuint vao = 0, vbo = 0, ebo = 0;
    GLsizei indexCount = 0;
    vec3 bmin{-0.5f, -0.5f, -0.5f}, bmax{0.5f, 0.5f, 0.5f};   // bounds of the vertices
};

Mesh meshUpload(const std::vector<Vertex>& verts, const std::vector<unsigned>& idx);
Mesh meshBox();                  // 1x1x1 cube centered at the origin
Mesh meshSphere(int segments);   // sphere with diameter 1
Mesh meshCylinder(int segments); // cylinder with diameter 1 and height 1
Mesh meshPyramid();              // 1x1x1 pyramid
Mesh meshRamp();                 // 1x1x1 wedge (ramp), rises towards -Z
void meshFree(Mesh& m);

struct Camera {
    vec3  pos{0, 1.6f, 0};
    float yaw = 0;      // turn left/right (radians)
    float pitch = 0;    // up/down
    float fov = 70.0f * PI / 180.0f;

    vec3 forward() const {
        return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
    }
    vec3 right() const { return {std::cos(yaw), 0, std::sin(yaw)}; }
};

struct PointLight {
    vec3  pos;
    vec3  color;          // color * brightness
    float range = 10.0f;
    bool  spot = false;   // a cone instead of all directions
    vec3  dir{0, -1, 0};  // spot: where it points
    float angle = 60.0f;  // spot: width of the cone in degrees
    bool  shadows = false;
};

constexpr int MAX_POINT_LIGHTS = 16;

struct Light {
    vec3 sunDir     = normalize(vec3(0.4f, 0.8f, 0.3f)); // direction TO the sun
    vec3 sunColor   = {1.0f, 0.95f, 0.85f};
    vec3 ambient    = {0.38f, 0.42f, 0.50f};
    vec3 skyTop     = {0.30f, 0.52f, 0.85f};
    vec3 skyHorizon = {0.78f, 0.85f, 0.92f};
    vec3 fogColor   = {0.75f, 0.82f, 0.90f};
    float fogDensity = 0.012f;
    bool  flashlight = false;
    bool  sunDisc = true;
    bool  shadows = true;
    float shadowStrength = 0.85f;           // 0 = no darkening, 1 = full shadow
    float shadowSoftness = 0.25f;           // 0 = sharp, 1 = very soft edges
    float sunRays = 0.5f;                   // light shafts from the sun
    float bounceLight = 0.5f;               // light bouncing off surfaces (screen-space GI)
    float contactShadows = 0.6f;            // small sharp shadows where things touch
    std::vector<PointLight> points;        // the closest MAX_POINT_LIGHTS are used
    // the camera's picture (post-processing)
    bool  post = true;                     // false: drawn straight to the window (faster, simpler)
    float exposure = 1.0f;
    float bloom = 0.6f;                    // glow around bright things
    float ao = 0.8f;                       // ambient occlusion: dark corners and contact shadows
    bool  reflections = true;              // screen-space reflections on smooth surfaces
    float contrast = 1.05f;
    float saturation = 1.05f;
    float temperature = 0.0f;              // + warm, - cold
    float vignette = 0.25f;                // darker edges
    bool  antiAliasing = true;
};

struct DrawParams {
    vec3  tint{1, 1, 1};
    float checker = 0.0f;   // 0 = no checker, otherwise tiles per meter
    float emissive = 0.0f;  // 1 = glows (not affected by lighting)
    float alpha = 1.0f;
    GLuint tex = 0;         // texture (0 = none)
    int   texMode = 0;      // 0 none, 1 mesh UVs, 2 box mapping (tiles per meter)
    float texScale = 1.0f;  // box mapping: tiles per meter
    vec3  objScale{1, 1, 1};
    float roughness = 0.5f;  // 0 mirror-smooth, 1 matte
    float metalness = 0.0f;  // 1 = metal
    int   material = 0;      // the pattern: see Material in scene.h
    GLuint normalTex = 0;    // normal map (0 = none), mapped like tex
    float glowPower = 1.0f;  // how bright glowing things are (above 1 = bloom)
};

// one object of an instanced draw (see Renderer::drawInstances)
struct InstanceData {
    float model[16];
    float normal[9];      // the normal matrix (3 x 3, columns)
    float tint[3];
    float objScale[3];
    float params0[4];     // checker, emissive, glow power, alpha
    float params1[4];     // roughness, metalness, material, texture scale
};
InstanceData makeInstance(const mat4& model, const DrawParams& p);
GLuint instanceBuffer();

struct LineVert {
    vec3 pos;
    vec3 color;
};

// one corner of a particle quad (6 per particle, as two triangles)
struct ParticleVert {
    vec3  pos;
    float r, g, b, a;
    float u, v, look;   // look: 0 soft dot, 1 square, 2 spark
};

class Renderer {
public:
    bool init();
    void shutdown();

    void clear(int winW, int winH, const vec3& color);

    // shadows of the sun and the lamps: give every shadow caster between begin and end, before begin3D
    static constexpr int CASCADES = 4;
    static constexpr int LAMP_SHADOWS = 4;   // lamps with shadows at the same time (the closest ones)
    void beginShadowPass(const Camera& cam, const Light& light);
    void shadowMesh(const Mesh& mesh, const mat4& model);
    void endShadowPass();

    // textures loaded from image files (PNG, JPG, BMP, TGA), cached by path
    GLuint texture(const std::string& path);
    GLuint targetFbo = 0;  // where frames are drawn (0 = the window); the MCP server draws off-screen
    void   releaseTextures();
    void   forgetTexture(const std::string& path);     // reload it next time (the file changed)
    static bool textureSize(GLuint t, int& w, int& h);
    // pixels of a window area (y from the top), rows bottom first
    void   readPixels(int x, int y, int w, int h, int winH, std::vector<unsigned char>& rgb);

    // 3D into a window rectangle (x, y = top-left corner in pixels)
    void begin3D(int x, int y, int w, int h, int winH, const Camera& cam, const Light& light);
    void drawSky();
    void drawMesh(const Mesh& mesh, const mat4& model, const DrawParams& p = {});
    // many objects with the same mesh and textures in one draw call
    void drawInstances(const Mesh& mesh, const InstanceData* inst, int count, GLuint tex, int texMode, GLuint normalTex, bool blend);
    void drawLines(const std::vector<LineVert>& lines, bool depthTest);
    // particles: no depth writes; additive = glowing (light adds up), otherwise normal blending
    void drawParticles(const std::vector<ParticleVert>& verts, bool additive);
    const Camera& camera() const { return cam; }
    void setDepthTest(bool on);
    const mat4& viewProjection() const { return viewProj; }
    // post-processing: begin3D draws into an HDR buffer when the Light asks for it; endScene turns it
    // into the final picture in the window (what is drawn after it goes straight to the window)
    void endScene();
    bool postAvailable() const { return postReady; }
    float farPlane = 1000.0f;  // how far the camera sees (meters)
    static bool highQuality;   // false: no post-processing at all (settings: GRAPHICS LOW, and the automatic tests)

    // 2D overlay over the whole window, pixel coordinates
    void begin2D(int winW, int winH);
    void rect2D(float x, float y, float w, float h, const vec3& color, float alpha = 1.0f);
    void text2D(float x, float y, float size, const char* text, const vec3& color, float alpha = 1.0f);
    static float textWidth(const char* text, float size);
    // texW/texH > 0: crop to fill ("cover"); 0: stretch. tint multiplies the colors.
    void image2D(float x, float y, float w, float h, GLuint tex, int texW, int texH, float alpha = 1.0f,
                 const vec3& tint = vec3(1, 1, 1));
    void end2D();
    // the 2D transform for what is drawn next (pixels: x' = a*x + c*y + tx, y' = b*x + d*y + ty)
    void setTransform2D(float a, float b, float c, float d, float tx, float ty);
    const float* transform2D() const { return xf; }
    // part of a texture: u0,v0 = the rectangle's bottom-left, u1,v1 = top-right
    void image2DUV(float x, float y, float w, float h, GLuint tex, float u0, float v0, float u1, float v1, const vec3& tint, float alpha = 1.0f);
    // text in a GUI font: 0 = the pixel font, 1 Sans, 2 Bold, 3 Mono, 4 Title. A line is 9 * size pixels.
    void textFont2D(float x, float y, float size, const char* text, const vec3& color, int font, float alpha = 1.0f);
    static float textWidthFont(const char* text, float size, int font);

private:
    GLuint meshProg = 0, skyProg = 0, uiProg = 0, lineProg = 0;
    GLuint emptyVao = 0, lineVao = 0, lineVbo = 0;
    GLuint particleProg = 0, particleVao = 0, particleVbo = 0;
    GLint  uParticleVP = -1;
    GLint uModel = -1, uNormalMat = -1, uViewProj = -1, uCamPos = -1, uSunDir = -1, uSunColor = -1, uAmbient = -1;
    GLint uFogColor = -1, uFogDensity = -1, uTint = -1, uChecker = -1, uEmissive = -1, uAlpha = -1;
    GLint uFlashOn = -1, uFlashDir = -1;
    GLint uShadowOn = -1, uShadowMap = -1, uLightVP = -1, uShadowStrength = -1, uShadowTexel = -1;
    GLint uPointCount = -1, uPointPos = -1, uPointColor = -1, uPointRange = -1;
    GLint uTex = -1, uTexMode = -1, uTexScale = -1, uObjScale = -1;
    GLuint shadowProg = 0, shadowFbo = 0, shadowTex = 0;
    GLint uShadowVP = -1, uShadowModel = -1;
    int   shadowTile = 0;                 // size of one cascade in the sun's shadow atlas (2 x 2 cascades)
    bool  shadowReady = false;
    mat4  cascadeVP[CASCADES];
    float cascadeRadius[CASCADES] = {};
    GLuint lampFbo = 0, lampTex = 0;      // 6 faces x LAMP_SHADOWS lamps, 512 pixels each
    bool  lampReady = false;
    static constexpr int LAMP_TILE = 512;
    struct LampSlot { vec3 pos; vec3 dir; float range; float k; bool spot; };
    LampSlot lampSlots[LAMP_SHADOWS];
    int   lampCount = 0;
    std::vector<int> lampSlotOf;          // for every point in the Light: its shadow slot or -1
    bool  sunShadowsOn = false, shadowPassDone = false;
    struct ShadowCaster { const Mesh* mesh; mat4 model; vec3 center; float radius; };
    std::vector<ShadowCaster> casters;
    GLint uCascadeVP = -1, uCascadeRadius = -1, uShadowSoft = -1, uLampMap = -1, uLampInfo = -1, uLampDir = -1, uLampK = -1;
    GLint uPointDir = -1, uPointSpot = -1, uPointShadow = -1;
    bool initShadows();
    void ensureShadowAtlas();
    std::unordered_map<std::string, GLuint> textures;
    GLint uSkyInvVP = -1, uSkyTop = -1, uSkyHorizon = -1, uSkySun = -1, uSkyCam = -1, uSkyDisc = -1;
    GLint uUiRect = -1, uUiColor = -1, uUiUseTex = -1, uUiUV = -1, uUiXf = -1, uUiXfT = -1;
    float xf[6] = {1, 0, 0, 1, 0, 0};
    GLuint fontTex[8] = {};
    GLint uLineVP = -1;
    GLint uRoughness = -1, uMetalness = -1, uMaterial = -1, uNormalTex = -1, uHasNormal = -1, uGlowPower = -1;
    GLint uMeshSkyTop = -1, uMeshSkyHorizon = -1, uDirect = -1, uExposure = -1, uSkyDirect = -1, uParticleDirect = -1, uParticleBoost = -1;

    // post-processing
    static constexpr int BLOOM_LEVELS = 5;
    bool   postReady = false, postActive = false;
    int    postW = 0, postH = 0, vpX = 0, vpY = 0;
    GLuint hdrFbo = 0, hdrColor = 0, hdrNormal = 0, hdrDepth = 0;
    GLuint aoFbo = 0, aoTex = 0, aoBlurFbo = 0, aoBlurTex = 0, ldrFbo = 0, ldrTex = 0;
    GLuint giFbo = 0, giTex = 0, giBlurFbo = 0, giBlurTex = 0;
    GLuint bloomFbo[BLOOM_LEVELS] = {}, bloomTex[BLOOM_LEVELS] = {};
    int    bloomW[BLOOM_LEVELS] = {}, bloomH[BLOOM_LEVELS] = {};
    GLuint ssaoProg = 0, blurProg = 0, bloomPreProg = 0, downProg = 0, upProg = 0, compositeProg = 0, fxaaProg = 0, giProg = 0, giBlurProg = 0;
    mat4   proj = mat4::identity(), view = mat4::identity();
    bool initPost();
    bool ensurePostTargets(int w, int h);
    void freePostTargets();

    mat4   viewProj = mat4::identity();
    Camera cam;
    Light  light;
    int    width = 1, height = 1;  // 2D: window size
};
